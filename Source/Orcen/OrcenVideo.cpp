#include "OrcenVideo.h"
#include "OrcenRecorder.h"

#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "FrameGrabber.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "Misc/CoreDelegates.h"
#include "RenderingThread.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"

namespace OrcenVideo
{
namespace
{
constexpr int32 Rate = 8;
constexpr int32 Seconds = OrcenRecorder::WindowSeconds;
constexpr int32 MaxFrames = Rate * Seconds;
constexpr int64 MemoryLimit = 96 * 1024 * 1024;
using FJpeg = TSharedPtr<TArray64<uint8>, ESPMode::ThreadSafe>;
struct FSample
{
    double Time;
    FJpeg Data;
};

struct FBuffer
{
    TUniquePtr<FFrameGrabber> Grabber;
    TWeakPtr<FSceneViewport> Source;
    FIntPoint SourceSize = FIntPoint::ZeroValue;
    FIntPoint Size = FIntPoint::ZeroValue;
    TFuture<FSample> Encoding;
    TArray<FSample> Frames;
    int64 Bytes = 0;
    double NextSample = 0.;
    double Requested = 0.;
    bool bSynthetic = false;
    FTSTicker::FDelegateHandle Tick;

    void Prune(double Now)
    {
        int32 Drop = 0;
        while (Drop < Frames.Num() && (Frames[Drop].Time < Now - Seconds ||
               Frames.Num() - Drop > MaxFrames || Bytes > MemoryLimit))
            Bytes -= Frames[Drop++].Data->Num();
        if (Drop) Frames.RemoveAt(0, Drop, EAllowShrinking::No);
    }

    void Append(FSample Frame)
    {
        if (!Frame.Data || Frame.Data->IsEmpty()) return;
        Bytes += Frame.Data->Num();
        Frames.Add(MoveTemp(Frame));
        Prune(Frames.Last().Time);
    }

    void StopGrabber()
    {
        if (!Grabber) return;
        Grabber->StopCapturingFrames();
        FlushRenderingCommands();
        Grabber->Shutdown();
        Grabber.Reset();
        Source.Reset();
    }
};

TUniquePtr<FBuffer> Buffer;
TFuture<bool> Writing;
TUniqueFunction<void()> PendingCleanup;

FSample Compress(const TArray<FColor>& Pixels, FIntPoint From, FIntPoint To, double Time)
{
    FImage Scaled;
    FImageCore::ResizeImageAllocDest(FImageView(Pixels.GetData(), From.X, From.Y), Scaled, To.X, To.Y,
        ERawImageFormat::BGRA8, EGammaSpace::sRGB, FImageCore::EResizeImageFilter::Box);
    FJpeg Data = MakeShared<TArray64<uint8>, ESPMode::ThreadSafe>();
    if (!FImageUtils::CompressImage(*Data, TEXT("jpg"), Scaled, 76))
        Data.Reset();
    return {Time, MoveTemp(Data)};
}

// A single MJPEG stream. Write the small RIFF headers and seek table directly so
// saving an existing JPEG buffer needs neither transcoding nor a child process.
bool WriteMovie(const FString& Path, FIntPoint Size, TArray<FSample> Frames, double Now)
{
    const FString Temp = Path + TEXT(".part");
    IFileManager& Files = IFileManager::Get();
    TUniquePtr<FArchive> Out(Files.CreateFileWriter(*Temp));
    if (!Out) return false;
    const auto FourCC = [&Out](const ANSICHAR* Tag) { Out->Serialize(const_cast<ANSICHAR*>(Tag), 4); };
    const auto U32 = [&Out](uint32 V) { *Out << V; };
    const auto U16 = [&Out](uint16 V) { *Out << V; };
    const auto EndChunk = [&Out, &U32](int64 Start)
    {
        const int64 End = Out->Tell();
        Out->Seek(Start + 4);
        U32(End - Start - 8);
        Out->Seek(End);
    };
    const int32 Count = FMath::Clamp(FMath::CeilToInt((Now - Frames[0].Time) * Rate), 1, MaxFrames);
    const int32 RawBytes = Size.X * Size.Y * 3;
    FourCC("RIFF"); U32(0); FourCC("AVI ");
    FourCC("LIST"); U32(192); FourCC("hdrl");
    FourCC("avih"); U32(56);
    U32(1000000/Rate); U32(RawBytes*Rate); U32(0); U32(0x10); // AVIF_HASINDEX
    U32(Count); U32(0); U32(1); U32(RawBytes); U32(Size.X); U32(Size.Y);
    U32(0); U32(0); U32(0); U32(0);
    FourCC("LIST"); U32(116); FourCC("strl");
    FourCC("strh"); U32(56); FourCC("vids"); FourCC("MJPG");
    U32(0); U32(0); U32(0); U32(1); U32(Rate); U32(0);
    U32(Count); U32(RawBytes); U32(MAX_uint32); U32(0);
    U16(0); U16(0); U16(Size.X); U16(Size.Y);
    FourCC("strf"); U32(40); U32(40); U32(Size.X); U32(Size.Y);
    U16(1); U16(24); FourCC("MJPG"); U32(RawBytes);
    U32(0); U32(0); U32(0); U32(0);

    const int64 Movie = Out->Tell();
    FourCC("LIST"); U32(0); FourCC("movi");
    TArray<FIntPoint> Index;
    int32 Source = 0;
    // Duplicate the nearest preceding sample across skipped ticks to keep real time.
    for (int32 I = 0; I < Count; ++I)
    {
        const double At = Frames[0].Time + double(I)/Rate;
        while (Source+1 < Frames.Num() && Frames[Source+1].Time <= At + .001) ++Source;
        TArray64<uint8>& Data = *Frames[Source].Data;
        Index.Emplace(int32(Out->Tell() - Movie - 8), int32(Data.Num()));
        FourCC("00dc"); U32(Data.Num());
        Out->Serialize(Data.GetData(), Data.Num());
        if (Data.Num() & 1) { uint8 Pad = 0; *Out << Pad; }
    }
    EndChunk(Movie);
    FourCC("idx1"); U32(Count*16);
    for (FIntPoint Entry : Index)
    {
        FourCC("00dc"); U32(0x10); U32(Entry.X); U32(Entry.Y);
    }
    EndChunk(0);
    if (Out->Close() && !Out->IsError() && Files.Move(*Path, *Temp, false)) return true;
    Files.Delete(*Temp);
    return false;
}

bool Capture(float)
{
    if (!Buffer) return false;
    FBuffer& B = *Buffer;
    const double Now = FPlatformTime::Seconds();
    if (B.Encoding.IsValid())
    {
        if (!B.Encoding.IsReady()) return true;
        B.Append(B.Encoding.Get());
        B.Encoding = TFuture<FSample>();
    }
    B.Prune(Now);
    UGameViewportClient* Client = GEngine ? GEngine->GameViewport.Get() : nullptr;
    const auto Widget = Client ? Client->GetGameViewportWidget() : nullptr;
    if (!Widget || !FSlateApplication::IsInitialized()) return true;
    const auto Viewport = StaticCastSharedPtr<FSceneViewport>(Widget->GetViewportInterface().Pin());
    const auto Window = FSlateApplication::Get().FindWidgetWindow(Widget.ToSharedRef());
    if (!Viewport || !Window || Window->IsWindowMinimized()) return true;
    const FIntPoint Input = Viewport->GetSizeXY();
    if (Input.X < 16 || Input.Y < 16) return true;
    if (B.Source.Pin() != Viewport || B.SourceSize != Input)
    {
        B.StopGrabber();
        B.Source = Viewport;
        B.SourceSize = Input;
        if (!B.Size.X)
        {
            const double Scale = FMath::Min(1., 800. / FMath::Max(Input.X, Input.Y));
            B.Size = FIntPoint(FMath::Max(2, FMath::RoundToInt(Input.X*Scale) & ~1),
                               FMath::Max(2, FMath::RoundToInt(Input.Y*Scale) & ~1));
        }
        // The grabber crops the actual game viewport, including its Slate HUD.
        // One surface forces zero frame latency, including when users override
        // framegrabber.framelatency. A second presentation may never arrive.
        B.Grabber = MakeUnique<FFrameGrabber>(Viewport.ToSharedRef(), Input, PF_B8G8R8A8, 1);
        B.Grabber->StartCapturingFrames();
    }
    for (FCapturedFrameData& Frame : B.Grabber->GetCapturedFrames())
    {
        if (Frame.ColorBuffer.Num() != Input.X*Input.Y) continue;
        B.Encoding = Async(EAsyncExecution::ThreadPool,
            [Pixels = MoveTemp(Frame.ColorBuffer), Input, Output = B.Size, Stamp = B.Requested]
            {
                return Compress(Pixels, Input, Output, Stamp);
            });
        break;
    }
    // At most one pending viewport request, even if the window stops presenting.
    if (Now >= B.NextSample && !B.Grabber->HasOutstandingFrames())
    {
        B.Requested = Now;
        B.NextSample = FMath::Max(Now, B.NextSample + 1./Rate);
        if (B.NextSample == Now) B.NextSample += 1./Rate;
        B.Grabber->CaptureThisFrame(nullptr);
    }
    return true;
}
}

bool IsEnabled() { return Buffer.IsValid(); }

void CleanupWhenIdle(TUniqueFunction<void()> Cleanup)
{
    PendingCleanup = MoveTemp(Cleanup);
    if (!Writing.IsValid() || Writing.IsReady())
    {
        auto Run = MoveTemp(PendingCleanup);
        Run();
    }
}

bool ConsumeResult(bool& bSucceeded)
{
    if (!Writing.IsValid() || !Writing.IsReady()) return false;
    bSucceeded = Writing.Get();
    Writing = TFuture<bool>();
    if (PendingCleanup)
    {
        auto Run = MoveTemp(PendingCleanup);
        Run();
    }
    return true;
}

void SetEnabled(bool bEnabled)
{
    if (bEnabled == IsEnabled()) return;
    if (!bEnabled)
    {
        if (Buffer->Tick.IsValid()) FTSTicker::GetCoreTicker().RemoveTicker(Buffer->Tick);
        Buffer->StopGrabber();
        if (Buffer->Encoding.IsValid()) Buffer->Encoding.Wait();
        Buffer.Reset();
        return;
    }
    static const auto ExitHandle = FCoreDelegates::OnPreExit.AddLambda([]
    {
        SetEnabled(false);
        if (Writing.IsValid()) Writing.Wait();
        bool bSucceeded;
        ConsumeResult(bSucceeded);
    });
    (void)ExitHandle;
    FModuleManager::LoadModuleChecked<IModuleInterface>(TEXT("ImageWrapper"));
    Buffer = MakeUnique<FBuffer>();
#if !UE_BUILD_SHIPPING
    if (GUsingNullRHI && FParse::Param(FCommandLine::Get(), TEXT("OrcenMenuTest")))
    {
        Buffer->bSynthetic = true;
        Buffer->Size = FIntPoint(320, 180);
        FJpeg Samples[Rate];
        for (int32 I = 0; I < Rate; ++I)
        {
            TArray<FColor> Pixels;
            Pixels.Init(FColor(I*32, 46, 240-I*24), 640*360);
            Samples[I] = Compress(Pixels, FIntPoint(640,360), Buffer->Size, 0.).Data;
        }
        // Exercise pruning and export with a full buffer plus one extra second.
        const double Begin = FPlatformTime::Seconds() - (Seconds + 1) + .5/Rate;
        for (int32 I = 0; I < MaxFrames + Rate; ++I)
            Buffer->Append({Begin + double(I)/Rate, Samples[I%Rate]});
        return;
    }
#endif
    if (GUsingNullRHI) { Buffer.Reset(); return; }
    Buffer->Tick = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Capture));
}

FString Save(const FString& BasePath, double Now)
{
    if (!Buffer) return TEXT("Video off");
    if (Writing.IsValid() && !Writing.IsReady()) return TEXT("Video export busy");
    Buffer->Prune(Now);
    if (!Buffer->Frames.Num()) return TEXT("No recent video yet");
    const FString Path = BasePath + TEXT(".avi");
    if (Buffer->bSynthetic)
        return WriteMovie(Path, Buffer->Size, Buffer->Frames, Now) ? TEXT("Video saved") : TEXT("Video failed");
    Writing = Async(EAsyncExecution::ThreadPool, [Path, Frames = Buffer->Frames, Size = Buffer->Size, Now]() mutable
    {
        const bool bSaved = WriteMovie(Path, Size, MoveTemp(Frames), Now);
        if (bSaved)
        {
            UE_LOG(LogTemp, Display, TEXT("Orcen saved video %s"), *Path);
        }
        else
        {
            UE_LOG(LogTemp, Warning, TEXT("Orcen failed to save video %s"), *Path);
        }
        return bSaved;
    });
    return TEXT("Saving video");
}
}
