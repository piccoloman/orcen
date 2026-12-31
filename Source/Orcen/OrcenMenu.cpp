#include "OrcenGameMode.h"
#include "OrcenFighter.h"
#include "OrcenTuning.h"
#include "OrcenRecorder.h"
#include "OrcenVideo.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace OrcenMenu
{
    static float Speed = 1.f;
    enum class ECommand { None, Resume, Save, Load, Reset, Retry, Capture, Video };
    struct FItem
    {
        FString Name;
        float* Value = nullptr;
        float Min = 0.f, Max = 1.f, Step = 1.f;
        bool* Toggle = nullptr;
        ECommand Command = ECommand::None;
        FString Key() const
        {
            // Before group scaling this was labelled "Search radius   cm".
            if (Value == &OrcenTuning().SearchRadius) return TEXT("Search_radius___cm");
            if (Value == &OrcenTuning().DetectTime) return TEXT("Time_to_spot___s");
            if (Value == &OrcenTuning().SightDistance) return TEXT("Sight_range___cm");
            if (Value == &OrcenTuning().SightAngle) return TEXT("Sight_cone___deg");
            return Name.Replace(TEXT(" "), TEXT("_"));
        }
        float Read() const { return Value ? *Value : Toggle && *Toggle ? 1.f : 0.f; }
        void Write(float V) const
        {
            if (Value) *Value = FMath::Clamp(V, Min, Max);
            if (Toggle) *Toggle = V > .5f;
        }
        FString Display() const
        {
            if (Command == ECommand::Video) return OrcenVideo::IsEnabled() ? TEXT("ON") : TEXT("OFF");
            if (Toggle) return *Toggle ? TEXT("ON") : TEXT("OFF");
            if (!Value) return TEXT("A  /  ENTER");
            return Step < 1.f ? FString::Printf(TEXT("%.2f"), *Value) : FString::Printf(TEXT("%.0f"), *Value);
        }
    };

    struct FPage { FString Title; TArray<FItem> Items; };

    const TArray<FPage>& Pages()
    {
        static const TArray<FPage> Data = []()
        {
            auto& V = OrcenTuning();
            TArray<FPage> P;
            auto Page = [&](const TCHAR* Title) { P.Add(FPage{Title,{}}); };
            auto Number = [&](FString Name, float& Value, float Min, float Max, float Step)
            {
                P.Last().Items.Add({MoveTemp(Name), &Value, Min, Max, Step});
            };
            auto Flag = [&](const TCHAR* Name, bool& Value)
            {
                P.Last().Items.Add({Name,nullptr,0,1,1,&Value});
            };
            auto Button = [&](FString Name, ECommand Command)
            {
                P.Last().Items.Add({MoveTemp(Name),nullptr,0,1,1,nullptr,Command});
            };
            Page(TEXT("Session"));
            Button(TEXT("Resume"), ECommand::Resume);
            Button(TEXT("Restart encounter"), ECommand::Retry);
            Number(TEXT("Simulation speed"),Speed,.1f,1,.1f);
            Flag(TEXT("Invincible"),V.bInvincible);
            Button(FString::Printf(TEXT("Save last %ds"),OrcenRecorder::WindowSeconds), ECommand::Capture);
            Button(TEXT("Video buffer"), ECommand::Video);
            Flag(TEXT("Enemy AI"),V.bEnableAI);
            Flag(TEXT("Debug overlays"),V.bDebugOverlays);
            Flag(TEXT("Draw hitboxes"),V.bHitboxes);
            Flag(TEXT("Draw vision cones"),V.bVisionCones);
            Button(TEXT("Save tuning"), ECommand::Save);
            Button(TEXT("Load tuning"), ECommand::Load);
            Button(TEXT("Restore defaults"), ECommand::Reset);
            Page(TEXT("Movement  /  roll"));
            Number(TEXT("Health"),V.PlayerHealth,5,500,5);
            Number(TEXT("Walk speed   cm/s"),V.WalkSpeed,100,1000,25);
            Number(TEXT("Crouch speed   cm/s"),V.CrouchSpeed,30,500,10);
            Number(TEXT("Sprint speed   cm/s"),V.SprintSpeed,150,1600,20);
            Number(TEXT("Crouch sprint   cm/s"),V.CrouchSprintSpeed,50,900,10);
            Number(TEXT("Roll stamina cost"),V.RollStaminaCost,0,500,1);
            Number(TEXT("Roll distance   cm"),V.RollDistance,40,600,10);
            Number(TEXT("Roll duration   s"),V.RollDuration,.15f,1.5f,.01f);
            Number(TEXT("Invulnerable from   s"),V.InvulnStart,0,1.5f,.01f);
            Number(TEXT("Invulnerable until   s"),V.InvulnEnd,0,1.5f,.01f);
            Number(TEXT("Climb height   cm"),V.ClimbHeight,50,180,5);
            Number(TEXT("Climb duration   s"),V.ClimbDuration,.35f,1.4f,.05f);
            Page(TEXT("Stamina  /  camera"));
            Number(TEXT("Stamina capacity"),V.MaxStamina,10,500,5);
            Number(TEXT("Sprint drain   per s"),V.SprintDrain,0,120,1);
            Number(TEXT("Regen   per s"),V.StaminaRecovery,1,120,1);
            Number(TEXT("Resume sprint at   %"),V.SprintRestartPercent,5,100,5);
            Number(TEXT("Exhaustion slowdown   %"),V.ExhaustedSlowdownPercent,0,50,5);
            Number(TEXT("Look sensitivity"),V.CameraSensitivity,.1f,4,.1f);
            Number(TEXT("Vertical sensitivity   x"),V.VerticalSensitivity,.1f,2,.05f);
            Flag(TEXT("Invert controller Y"),V.bInvertGamepadY);
            Flag(TEXT("Invert mouse Y"),V.bInvertMouseY);
            Number(TEXT("Look up limit   deg"),V.LookUpLimit,5,35,5);
            Number(TEXT("Look down limit   deg"),V.LookDownLimit,20,65,5);
            Number(TEXT("Camera arm   cm"),V.CameraDistance,140,800,10);
            Number(TEXT("Field of view   deg"),V.CameraFOV,50,115,1);
            Page(TEXT("Knife  /  parry"));
            Number(TEXT("Knife damage"),V.KnifeDamage,1,180,1);
            Number(TEXT("Knife reach   cm"),V.KnifeReach,80,300,5);
            Number(TEXT("Attack windup   s"),V.KnifeWindup,.03f,.8f,.01f);
            Number(TEXT("Attack recovery   s"),V.KnifeRecovery,.05f,1.4f,.01f);
            Number(TEXT("Parry window   s"),V.ParryWindow,.03f,.7f,.01f);
            Number(TEXT("Counter window   s"),V.CounterWindow,.1f,2,.05f);
            Number(TEXT("Counter damage"),V.CounterDamage,1,200,1);
            Number(TEXT("Impact kick"),V.CameraKickScale,0,2,.1f);
            Number(TEXT("Parry turn   deg"),V.ParryTurnDegrees,0,90,5);
            Number(TEXT("Parry cooldown   s"),V.ParryCooldown,.10f,2,.05f);
            Number(TEXT("Parry cost"),V.ParryStaminaCost,0,500,1);
            Number(TEXT("Parry drain   per s"),V.ParryHoldDrain,1,120,1);
            Page(TEXT("Stealth  /  awareness"));
            Number(TEXT("Takedown reach   cm"),V.StealthReach,80,300,5);
            Number(TEXT("Takedown duration   s"),V.TakedownDuration,.3f,3.f,.05f);
            Number(TEXT("Alarm radius   cm"),V.AlertRadius,0,3500,50);
            Number(TEXT("Patrol detection   s"),V.DetectTime,.10f,4,.05f);
            Number(TEXT("Search detection   s"),V.SearchDetectTime,.05f,3.95f,.05f);
            Number(TEXT("Hearing range   cm"),V.HearingDistance,0,1600,25);
            Number(TEXT("Search duration   s"),V.SearchTime,.5f,45,.5f);
            Number(TEXT("Solo search radius   cm"),V.SearchRadius,400,1200,50);
            Number(TEXT("Step-in range   cm"),V.ApproachDistance,0,100,5);
            Number(TEXT("Chase call interval   s"),V.ChaseCallInterval,.7f,3.f,.05f);
            Number(TEXT("Reaction pause   s"),V.ChaseReaction,.1f,.6f,.05f);
            Number(TEXT("Takedown damage"),V.TakedownDamage,1,500,1);
            Number(TEXT("Ladder hearing   cm"),V.LadderHearingDistance,0,1600,25);
            Number(TEXT("Combat turn   deg/s"),V.CombatTurnRate,320,850,10);
            auto Enemy = [&](FString Name, int32 Index)
            {
                auto& E = V.Enemies[Index];
                Number(Name + TEXT(" health"),E.Health,5,500,5);
                Number(Name + TEXT(" damage"),E.Damage,1,100,1);
                Number(Name + TEXT(" windup   s"),E.Windup,.1f,3,.05f);
                Number(Name + TEXT(" recovery   s"),E.Recovery,.1f,3,.05f);
                Number(Name + TEXT(" pursuit   cm/s"),E.PursuitSpeed,100,1300,5);
            };
            Page(TEXT("Sentry  /  acolyte"));
            Enemy(TEXT("Sentry"),0);
            Enemy(TEXT("Acolyte"),1);
            Page(TEXT("Heavy  /  caster"));
            Enemy(TEXT("Heavy"),2);
            Enemy(TEXT("Caster"),3);
            Number(TEXT("Bolt speed   cm/s"),V.BoltSpeed,200,2400,50);
            Page(TEXT("Priest"));
            Number(TEXT("Priest health"),V.Enemies[4].Health,5,500,5);
            Number(TEXT("Priest speed   cm/s"),V.Enemies[4].PursuitSpeed,100,1300,5);
            Number(TEXT("Healing   HP/s"),V.PriestHealRate,0,50,.5f);
            Number(TEXT("Healing range   cm"),V.PriestHealRange,100,2000,25);
            Number(TEXT("Idle aid range   cm"),V.PriestAidRange,100,2500,25);
            Page(TEXT("Vision cones"));
            auto Cone = [&](FString Name, float& Distance, float& Angle, float& Rate,
                            float MinDistance, float MaxDistance, float Step)
            {
                Number(Name + TEXT(" range   cm"),Distance,MinDistance,MaxDistance,Step);
                Number(Name + TEXT(" cone   deg"),Angle,10,260,5);
                Number(Name + TEXT(" detection   x"),Rate,.05f,4.f,.05f);
            };
            Cone(TEXT("Standard"),V.SightDistance,V.SightAngle,V.SightRate,100,3000,50);
            Cone(TEXT("Long"),V.LongSightDistance,V.LongSightAngle,V.LongSightRate,100,5000,50);
            Cone(TEXT("Peripheral"),V.PeripheralSightDistance,V.PeripheralSightAngle,V.PeripheralSightRate,50,3000,25);
            Cone(TEXT("Close"),V.CloseSightDistance,V.CloseSightAngle,V.CloseSightRate,25,1000,25);
            return P;
        }();
        return Data;
    }

    float RowHeight(int32 Count)
    {
        return FMath::Min(40.f,400.f/Count);
    }

    // Check the current encounter on a fresh A press. A held climb input
    // must not turn into a retry when the last guard or the player dies.
    bool EncounterEnded(APlayerController* Owner)
    {
        const auto* Hero = Cast<AOrcenFighter>(Owner->GetPawn());
        if (!Hero) return false;
        if (!Hero->IsAlive()) return true;
        for (TActorIterator<AOrcenFighter> It(Owner->GetWorld()); It; ++It)
            if (It->IsGuard() && It->IsAlive()) return false;
        return true;
    }

    void Validate()
    {
        FOrcenTuning& V = OrcenTuning();
        V.InvulnEnd = FMath::Min(V.InvulnEnd, V.RollDuration);
        V.InvulnStart = FMath::Min(V.InvulnStart, V.InvulnEnd);
        V.SearchDetectTime = FMath::Min(V.SearchDetectTime, V.DetectTime-.05f);
    }
}

void AOrcenHUD::Preset(bool bSave)
{
    using namespace OrcenMenu;
    FString Path;
    if (FParse::Param(FCommandLine::Get(),TEXT("OrcenMenuTest")))
        Path = FPaths::ProjectSavedDir() / TEXT("OrcenMenuTest.ini");
    else if (!FParse::Value(FCommandLine::Get(),TEXT("OrcenPreset="),Path))
        Path = FPaths::ProjectSavedDir() / TEXT("OrcenTuning.ini");
    FString Data;
    if (!bSave && !FFileHelper::LoadFileToString(Data,*Path))
    {
        Notice = TEXT("No saved tuning found");
        return;
    }
    TMap<FString, FString> SavedValues;
    if (!bSave)
    {
        TArray<FString> Lines;
        Data.ParseIntoArrayLines(Lines);
        for (const FString& Line : Lines)
        {
            FString Key, Value;
            if (Line.Split(TEXT("="), &Key, &Value)) SavedValues.Add(Key,Value);
        }
    }
    for (const FPage& P : Pages())
        for (const FItem& Item : P.Items)
        {
            if (Item.Command != ECommand::None) continue;
            FString Key = Item.Key();
            if (bSave)
                Data += Key + TEXT("=") + FString::SanitizeFloat(Item.Read()) + LINE_TERMINATOR;
            else if (const FString* Value = SavedValues.Find(Key); Value && Value->IsNumeric())
            {
                const float Number = FCString::Atof(**Value);
                if (FMath::IsFinite(Number)) Item.Write(Number);
            }
        }
    Validate();
    UGameplayStatics::SetGlobalTimeDilation(this,Speed);
    if (!bSave) OrcenRecorder::Tuning(GetWorld());
    Notice = bSave ? (FFileHelper::SaveStringToFile(Data,*Path) ? TEXT("Tuning saved") : TEXT("Save failed"))
                   : TEXT("Tuning loaded");
}

void AOrcenHUD::BeginPlay()
{
    Super::BeginPlay();
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("OrcenCoordinationTest")) &&
        FParse::Param(FCommandLine::Get(),TEXT("OrcenSearchDebug")) &&
        FParse::Param(FCommandLine::Get(),TEXT("OrcenSearchSlow")))
        OrcenMenu::Speed = .25f;
#endif
    UGameplayStatics::SetGlobalTimeDilation(this, OrcenMenu::Speed);
}

void AOrcenHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Reason != EEndPlayReason::LevelTransition) OrcenVideo::SetEnabled(false);
    Super::EndPlay(Reason);
}

void AOrcenHUD::SaveCapture()
{
    // Both streams use the same real-time cut even while simulation time is paused or slowed.
    const double Now = FPlatformTime::Seconds();
    FString Directory;
    if (FParse::Param(FCommandLine::Get(), TEXT("OrcenMenuTest")) ||
        FParse::Param(FCommandLine::Get(), TEXT("OrcenCombatTest")))
        Directory = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
    else if (!FParse::Value(FCommandLine::Get(), TEXT("OrcenCaptureDir="), Directory))
        Directory = FPaths::ProjectSavedDir() / TEXT("Captures");

    const FString Stem = TEXT("Orcen_") + FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S_"))
        + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const FString Base = FPaths::ConvertRelativePathToFull(Directory / Stem);
    const bool bSaved = IFileManager::Get().MakeDirectory(*Directory,true) &&
        OrcenRecorder::Save(GetWorld(),Base,Now);
    CaptureStatus = bSaved ? TEXT("Log saved to Saved/Captures") : TEXT("Log save failed");
    if (OrcenVideo::IsEnabled())
        CaptureStatus += TEXT("   /   ") + OrcenVideo::Save(Base,Now);
    if (bSaved)
        OrcenVideo::CleanupWhenIdle([Base]{ OrcenRecorder::RetainRecentCaptures(Base); });
    CaptureStatusUntil = FPlatformTime::Seconds() + 4.;
    if (bMenu) Notice = CaptureStatus;
    UE_LOG(LogTemp, Display, TEXT("Orcen | %s | %s"), *CaptureStatus,*Base);
}

void AOrcenHUD::ToggleMenu()
{
    bMenu = !bMenu;
    // Clear gameplay input while preserving held buttons across menu changes.
    PlayerOwner->APlayerController::FlushPressedKeys();
    UGameplayStatics::SetGamePaused(this,bMenu);
    PlayerOwner->bShowMouseCursor = bMenu;
    if (bMenu)
    {
        Page = Row = 0;
        Notice.Reset();
        PlayerOwner->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false));
    }
    else PlayerOwner->SetInputMode(FInputModeGameOnly());
}

void AOrcenHUD::Restart()
{
    if (bMenu) ToggleMenu();
    UGameplayStatics::OpenLevel(this,FName(TEXT("/Engine/Maps/Entry")));
}

void AOrcenHUD::ChangePage(int32 Direction)
{
    int32 Count = OrcenMenu::Pages().Num();
    Page = (Page+Count+Direction)%Count;
    Row = 0;
    Notice.Reset();
}

void AOrcenHUD::ChangeValue(int32 Direction)
{
    using namespace OrcenMenu;
    const FItem& Item = Pages()[Page].Items[Row];
    if (Direction && Item.Command != ECommand::None && Item.Command != ECommand::Video) return;
    Notice.Reset();
    switch (Item.Command)
    {
    case ECommand::Resume: ToggleMenu(); break;
    case ECommand::Retry: Restart(); break;
    case ECommand::Save: Preset(true); break;
    case ECommand::Capture: SaveCapture(); break;
    case ECommand::Video:
        OrcenVideo::SetEnabled(!OrcenVideo::IsEnabled());
        Notice = OrcenVideo::IsEnabled() ? TEXT("Video buffering   /   Save with F8")
                                        : TEXT("Video buffer off");
        break;
    case ECommand::Load: Preset(false); break;
    case ECommand::Reset:
        OrcenTuning() = FOrcenTuning{};
        Speed = 1.f;
        UGameplayStatics::SetGlobalTimeDilation(this,Speed);
        OrcenRecorder::Tuning(GetWorld());
        Notice = TEXT("Restored defaults");
        break;
    default:
        if (Item.Toggle) *Item.Toggle = !*Item.Toggle;
        else Item.Write(Item.Read() + (Direction ? Direction : 1)*Item.Step);
        Validate();
        UGameplayStatics::SetGlobalTimeDilation(this, Speed);
        OrcenRecorder::Tuning(GetWorld());
        break;
    }
}

bool AOrcenHUD::HandleMenuKey(const FKey& Key, bool bRepeat)
{
    if (Key == EKeys::F3)
    {
        // Consume repeats too, before Unreal's default F3 view-mode binding.
        if (!bRepeat)
        {
            auto& T = OrcenTuning();
            T.bDebugOverlays = !T.bDebugOverlays;
            OrcenRecorder::Tuning(GetWorld());
        }
        return true;
    }
    if (!bRepeat && Key == EKeys::F8)
    {
        SaveCapture();
        return true;
    }
    if (Key == EKeys::F2 || Key == EKeys::Gamepad_Special_Right)
    {
        if (!bRepeat) ToggleMenu();
        return true;
    }
    if (!bMenu)
    {
        if (!bRepeat && (Key == EKeys::F5 ||
            (Key == EKeys::Gamepad_FaceButton_Bottom && OrcenMenu::EncounterEnded(PlayerOwner))))
        {
            Restart();
            return true;
        }
        return false;
    }
    const int32 Count = OrcenMenu::Pages()[Page].Items.Num();
    if (Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Up) Row = (Row+Count-1)%Count;
    else if (Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Down) Row = (Row+1)%Count;
    else if (Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Right) ChangeValue(1);
    else if (Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Left) ChangeValue(-1);
    else if (bRepeat) return true;
    else if (Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Escape) ToggleMenu();
    else if (Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Enter) ChangeValue(0);
    else if (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Q) ChangePage(-1);
    else if (Key == EKeys::Gamepad_RightShoulder || Key == EKeys::E) ChangePage(1);
    else if (Key == EKeys::Gamepad_FaceButton_Left || Key == EKeys::X) Preset(true);
    else if (Key == EKeys::Gamepad_FaceButton_Top || Key == EKeys::Y) Preset(false);
    else if (Key == EKeys::LeftMouseButton)
    {
        float MX, MY;
        if (!PlayerOwner->GetMousePosition(MX,MY)) return true;
        const float X = MX / Scale - W/2;
        const float Y = MY / Scale - H/2;
        if (FMath::Abs(X) > 330.f) return true;
        if (Y >= -242.f && Y < -190.f) ChangePage(X > 0 ? 1 : -1);
        const int32 Index = FMath::FloorToInt((Y+180.f)/OrcenMenu::RowHeight(Count));
        if (Index >= 0 && Index < Count)
        {
            Row = Index;
            ChangeValue(OrcenMenu::Pages()[Page].Items[Row].Value ? (X < 199.f ? -1 : 1) : 0);
        }
    }
    return true;
}

void AOrcenHUD::DrawMenu()
{
    using namespace OrcenMenu;
    const FPage& P = Pages()[Page];
    const float X = W/2, Y = H/2;
    const FLinearColor Ink(.016f,.020f,.027f,.985f), Paper(.88f,.86f,.76f), Gold(.96f,.65f,.23f);
    Rect(0,0,W,H,{0,0,0,.65f});
    Rect(X-350,Y-309,700,618,Ink);
    Rect(X-350,Y-309,700,3,Gold);
    Label(TEXT("O R C E N    /    COMBAT TUNING"),X-318,Y-284,Gold,1.18f);
    Label(FString::Printf(TEXT("%d    /    %d"),Page+1,Pages().Num()),X+224,Y-283,Paper);
    Rect(X-325,Y-240,650,44,{.065f,.075f,.09f});
    Label(TEXT("<   LB / Q"),X-312,Y-228,Gold);
    Label(P.Title,X,Y-229,Paper,1.2f,true);
    Label(TEXT("RB / E   >"),X+215,Y-228,Gold);
    const float Spacing = RowHeight(P.Items.Num());
    for (int32 I = 0; I < P.Items.Num(); ++I)
    {
        const FItem& Item = P.Items[I];
        float Top = Y-180 + I*Spacing;
        const float TextY = Top + Spacing*.5f-11;
        if (I == Row)
        {
            Rect(X-325,Top,650,Spacing-1,{.18f,.108f,.043f});
            Rect(X-325,Top,4,Spacing-1,Gold);
        }
        Label(Item.Name,X-305,TextY,Paper,1.08f);
        if (Item.Toggle == &OrcenTuning().bDebugOverlays)
            Label(TEXT("F3"),X+12,TextY+1,Gold,.88f,true);
        if (!OrcenTuning().bDebugOverlays &&
            (Item.Toggle == &OrcenTuning().bHitboxes || Item.Toggle == &OrcenTuning().bVisionCones))
            Label(TEXT("Hidden"),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().ApproachDistance)
            Label(TEXT("Climb / takedown"),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().CombatTurnRate)
            Label(FString::Printf(TEXT("Half turn   %.2f s"),180.f / *Item.Value),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().ParryCooldown)
            Label(FString::Printf(TEXT("2 parries in %.2f s"),AOrcenFighter::ParryChainSeconds),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().ParryHoldDrain)
            Label(FString::Printf(TEXT("After %.2f s"),OrcenTuning().ParryWindow),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().PriestHealRange || Item.Value == &OrcenTuning().PriestAidRange)
            Label(FString::Printf(TEXT("%.2f m"),*Item.Value*.01f),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().SearchRadius)
        {
            int32 Count = 0;
            for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
                Count += It->IsGuard() && !It->IsPriest() && It->IsAlive();
            Label(FString::Printf(TEXT("%d %s   %.1f m"),Count, Count==1 ? TEXT("guard") : TEXT("guards"),
                *Item.Value*.01f*FMath::Sqrt(float(Count))),X+12,TextY+1,Gold,.88f,true);
        }
        if (Item.Value == &OrcenTuning().DetectTime || Item.Value == &OrcenTuning().SearchDetectTime)
            Label(FString::Printf(TEXT("1x sneak %.2fs"),*Item.Value*2.f),X+12,TextY+1,Gold,.88f,true);
        if (Item.Value == &OrcenTuning().RollStaminaCost || Item.Value == &OrcenTuning().ParryStaminaCost)
        {
            const bool Parry = Item.Value == &OrcenTuning().ParryStaminaCost;
            const float Cost = *Item.Value, Capacity = OrcenTuning().MaxStamina;
            FString Hint;
            if (Cost <= 0.f) Hint = Parry ? TEXT("Free parries") : TEXT("Free rolls");
            else if (Cost > Capacity) Hint = FString::Printf(TEXT("Capped at %.0f"),Capacity);
            else
            {
                const int32 Count = FMath::FloorToInt(Capacity / Cost);
                const TCHAR* Unit = Parry ? (Count == 1 ? TEXT("parry") : TEXT("parries")) :
                    (Count == 1 ? TEXT("roll") : TEXT("rolls"));
                Hint = FString::Printf(TEXT("%d %s at full"),Count,Unit);
            }
            Label(Hint,X+12,TextY+1,Gold,.88f,true);
        }
        if (Item.Value == &OrcenTuning().InvulnEnd)
        {
            const auto& V = OrcenTuning();
            FString Hint;
            if (V.InvulnEnd <= V.InvulnStart) Hint = TEXT("Protection off");
            else if (V.InvulnEnd >= V.RollDuration) Hint = TEXT("No fade");
            else Hint = FString::Printf(TEXT("Then fade for %.2f s"),V.RollDuration-V.InvulnEnd);
            Label(Hint,X+10,TextY+1,Gold,.88f,true);
        }
        Label(Item.Display(),X+198,TextY,Gold,1.08f,true);
        if (Item.Value || Item.Toggle || Item.Command == ECommand::Video)
        {
            Label(TEXT("<"),X+98,TextY,Paper,1.1f);
            Label(TEXT(">"),X+286,TextY,Paper,1.1f);
        }
    }
    Rect(X-325,Y+230,650,1,Gold);
    Label(TEXT("D-pad / arrows   Adjust      A / Enter   Select      B / Menu / F2   Close"),X,Y+244,Paper,1.f,true);
    Label(Notice.IsEmpty() ? TEXT("X   Save tuning          Y   Load tuning") : Notice,X,Y+272,Gold,1.f,true);
}
