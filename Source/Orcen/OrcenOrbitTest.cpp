#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenVisuals.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AOrcenFighter::RunOrbitTest(float Dt)
{
    using namespace OrcenGallery;
    static const bool bScreenshots = FParse::Param(FCommandLine::Get(), TEXT("OrcenOrbitScreenshots"));
    static const bool bWallOnly = FParse::Param(FCommandLine::Get(), TEXT("OrcenOrbitWallOnly"));
    enum class EReplay { Setup, DeskWarm, DeskApproach, LadderSetup, ReplayWarm, ReplayYaw, AscentWarm, Ascent, OpenWarm, OpenOrbit,
        WallWarm, WallOrbit, WallClose, Done };
    struct FDeskKey { float Time; FVector Pawn, Velocity; double Yaw, Pitch; };
    // 18:26:40 capture. Lead in past the shrine to reproduce the camera's
    // shoulder choice before the fixed-aim hit at the desk end.
    static const FDeskKey DeskKeys[] = {
        {14.8141f,{-1766.269,-422.779,98.15},{-63.093,-313.718,0.},-95.20,-13.00},
        {14.9158f,{-1776.457,-453.224,98.15},{-135.060,-284.538,0.},-95.20,-13.00},
        {15.0162f,{-1791.938,-480.657,98.15},{-168.710,-262.705,0.},-95.20,-13.00},
        {15.1169f,{-1809.994,-506.364,98.15},{-190.391,-250.840,0.},-95.20,-13.00},
        {15.2171f,{-1825.415,-532.384,98.15},{-100.873,-297.103,0.},-95.20,-13.00},
        {15.3176f,{-1843.156,-557.983,98.15},{-219.706,-228.745,0.},-95.20,-13.00},
        {15.4185f,{-1867.308,-579.085,98.15},{-252.343,-190.253,0.},-95.20,-13.00},
        {15.5200f,{-1893.581,-597.022,98.15},{-262.864,-169.305,0.},-95.20,-13.00},
        {15.6223f,{-1920.600,-614.159,98.15},{-264.582,-166.607,0.},-95.20,-13.00},
        {15.7230f,{-1947.252,-630.914,98.15},{-265.139,-166.583,0.},-95.20,-13.00},
        {15.8248f,{-1974.308,-648.613,98.15},{-259.922,-182.820,0.},-95.20,-13.00},
        {15.9269f,{-1999.964,-668.363,98.15},{-234.797,-207.448,0.},-95.20,-13.00},
        {16.0270f,{-2020.173,-691.965,98.15},{-163.289,-266.050,0.},-95.20,-13.00},
        {16.1275f,{-2032.945,-720.829,98.15},{-101.116,-303.604,0.},-95.20,-13.00},
        {16.2297f,{-2041.677,-752.334,98.15},{-75.194,-311.040,0.},-95.20,-13.00},
        {16.3313f,{-2048.641,-784.062,98.15},{-59.428,-313.664,0.},-95.20,-13.00},
        {16.4319f,{-2053.699,-815.727,98.15},{-38.970,-316.123,0.},-95.20,-13.00},
        {16.5320f,{-2055.848,-842.995,98.15},{30.321,-177.428,0.},-95.20,-13.00},
        {16.6342f,{-2045.399,-857.537,98.15},{140.483,-102.741,0.},-95.20,-13.00},
        {16.7350f,{-2032.195,-864.340,98.15},{77.441,-37.748,0.},-95.20,-13.00},
        {16.8348f,{-2029.263,-867.249,98.15},{17.051,-31.924,0.},-89.24,-13.00},
        {16.9373f,{-2024.684,-872.371,98.15},{84.523,-67.787,0.},-72.21,-13.00},
        {17.0383f,{-2013.699,-878.813,98.15},{124.402,-56.814,0.},-55.60,-13.00},
        {17.1406f,{-1999.896,-884.020,98.15},{135.790,-57.200,0.},-38.75,-12.98},
        {17.2414f,{-1985.933,-889.629,98.15},{140.491,-44.712,0.},-22.12,-12.85},
        {17.3442f,{-1971.883,-893.517,98.15},{135.458,-23.597,0.},-5.19,-12.68}
    };
    struct FOrbitEvent
    {
        FVector From, To, Pawn, Pivot;
        FHitResult Hit;
        double Error = 0., Travel = 0., Limit = 0., Expansion = 0., Yaw = 0., YawStep = 0.;
        float Time = 0.f;
    };
    struct FOrbitSamples
    {
        FVector LastEye, LastPawn;
        FOrbitEvent WorstJump, FirstClip, LongestStep;
        double LastYaw = 0., LastReach = 0., Turn = 0.;
        double MaxStep = 0., MaxExtension = 0., MaxAimError = 0.;
        double MinReach = UE_DOUBLE_BIG_NUMBER, MaxReach = 0.;
        float MinOpacity = 1.f, FarOpacity = 0.f;
        bool bStarted = false, bClear = true, bSmooth = true, bGrip = true, bSameSide = true;
        bool bBlockedRequest = false, bOpenRequest = false, bEnteredCover = false;
        float StillTime = 0.f;
    };
    static EReplay Phase = EReplay::Setup;
    static FOrbitSamples Samples;
    static float Started = 0.f;
    static int32 Failures = 0;
    constexpr double WallFace = RungX-47.;
    const FVector RecordedGrip(RungX,LadderY,269.765);
    constexpr float RecordedProgress = .3981f;
    constexpr double RecordedPitch = -13.02;
    UWorld* World = GetWorld();
    APlayerController* PC = CastChecked<APlayerController>(GetController());
    const float Clock = World->GetTimeSeconds(), Age = Clock-Started;
    const FVector PawnAt = GetActorLocation(), Eye = PC->PlayerCameraManager->GetCameraLocation();
    const FRotator Aim = PC->PlayerCameraManager->GetCameraRotation(), Control = PC->GetControlRotation();
    const auto* Visuals = FindComponentByClass<UOrcenVisuals>();
    const auto Probe = FCollisionShape::MakeSphere(FMath::Max(2.f,Boom->ProbeSize-1.f));
    const ECollisionChannel ProbeChannel = Boom->ProbeChannel;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenOrbitTest),false,this);
    const auto Axis = [PC](const FKey& Key, float Value)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Axis,Value,1));
    };
    const auto ReleaseLook = [PC]()
    {
        for (const FKey& Key : {EKeys::MouseX,EKeys::MouseY,EKeys::Gamepad_RightX,EKeys::Gamepad_RightY})
        {
            if (FKeyState* State = PC->PlayerInput->GetKeyState(Key))
                State->Value = State->RawValue = State->RawValueAccumulator = FVector::ZeroVector;
        }
    };
    const auto Next = [Clock](EReplay To)
    {
        Phase = To;
        Started = Clock;
        Samples = {};
    };
    const auto SetLook = [PC](double Yaw) { PC->SetControlRotation(FRotator(RecordedPitch,Yaw,0.)); };
    const auto Expect = [](bool bPassed,const TCHAR* Detail)
    {
        Failures += !bPassed;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_ORBIT_TEST %s %s"),bPassed ? TEXT("ok") : TEXT("FAIL"),Detail);
    };
    const auto Finish = [&]()
    {
        Axis(EKeys::Gamepad_RightX,0.f);
        Axis(EKeys::Gamepad_LeftY,0.f);
        UE_LOG(LogTemp,Display,TEXT("ORCEN_ORBIT_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    const auto Sample = [&](bool bWall = false)
    {
        const auto& Detail = GetCameraDiagnostics();
        const float SampleTime = Phase==EReplay::DeskApproach ? DeskKeys[0].Time+Age : Age;
        const bool bMatchedView = CameraFollow.Eye.Equals(Eye,.1);
        const FVector SamplePawn = bMatchedView ? CameraFollow.Pawn : PawnAt;
        const FVector NominalPivot = bMatchedView ?
            Detail.IntendedPosition-Detail.Aim.RotateVector(FVector(-Detail.IntendedDistance,0.,0.)+Boom->SocketOffset) :
            Boom->GetComponentLocation()+Boom->TargetOffset;
        const FVector Pivot = bMatchedView ? CameraFollow.Pivot : NominalPivot;
        const double ReachNow = FVector::Dist(Eye,Pivot);
        const FVector Requested = bMatchedView ? Detail.IntendedPosition :
            NominalPivot+Aim.RotateVector(FVector(-Boom->TargetArmLength,0.,0.)+Boom->SocketOffset);
        const bool bRequestedBlocked = World->SweepTestByChannel(NominalPivot,Requested,FQuat::Identity,ProbeChannel,Probe,Query);
        Samples.bBlockedRequest |= bRequestedBlocked;
        Samples.bOpenRequest |= !bRequestedBlocked;
        const bool bEmbedded = World->OverlapBlockingTestByChannel(Eye,FQuat::Identity,ProbeChannel,Probe,Query);
        FHitResult Transit;
        const double Travel = Samples.bStarted ? FVector::Dist(Samples.LastEye,Eye) : 0.;
        const bool bClipped = Travel>.1 && World->SweepSingleByChannel(Transit,
            Samples.LastEye,Eye,FQuat::Identity,ProbeChannel,Probe,Query);
        if (Samples.bClear && (bEmbedded || bClipped))
        {
            if (!bClipped) World->SweepSingleByChannel(Transit,Eye,Eye,FQuat::Identity,ProbeChannel,Probe,Query);
            Samples.FirstClip = {Samples.bStarted ? Samples.LastEye : Eye,Eye,SamplePawn,Pivot,Transit,
                0.,Travel,0.,0.,Aim.Yaw,0.,SampleTime};
        }
        Samples.bClear &= !bEmbedded && !bClipped;
        Samples.bGrip &= IsOnLadder() && !LadderExit && FMath::Abs(PawnAt.Y-LadderY)<1. &&
            FMath::Abs(FRotator::NormalizeAxis(GetActorRotation().Yaw-180.))<.2;
        Samples.bSameSide &= !bWall || Eye.X >= WallFace+Probe.GetSphereRadius()-.5;
        Samples.MinReach = FMath::Min(Samples.MinReach,ReachNow);
        Samples.MaxReach = FMath::Max(Samples.MaxReach,ReachNow);
        const float Opacity = Visuals ? Visuals->CameraProximity() : 1.f;
        Samples.MinOpacity = FMath::Min(Samples.MinOpacity,Opacity);
        if (ReachNow>Boom->TargetArmLength*.85)
            Samples.FarOpacity = FMath::Max(Samples.FarOpacity,Opacity);
        const FRotator Error = (Aim-Control).GetNormalized();
        Samples.MaxAimError = FMath::Max(Samples.MaxAimError,FMath::Max(FMath::Abs(Error.Pitch),FMath::Abs(Error.Yaw)));
        if (Samples.bStarted)
        {
            const double Expansion = ReachNow-Samples.LastReach;
            const double YawStep = FRotator::NormalizeAxis(Aim.Yaw-Samples.LastYaw);
            Samples.Turn += YawStep;
            Samples.MaxStep = FMath::Max(Samples.MaxStep,Travel);
            Samples.MaxExtension = FMath::Max(Samples.MaxExtension,Expansion);
            // Allow the requested orbit rate and the pawn's world movement.
            // Extra radial recovery must be gradual at any test frame rate.
            const double Arc = FMath::DegreesToRadians(FMath::Abs(YawStep))*FMath::Max(ReachNow,Samples.LastReach);
            const double Limit = Arc+FVector::Dist(Samples.LastPawn,SamplePawn)+1100.*Dt+9.;
            const double Excess = FMath::Max(Travel-Limit,Expansion-(900.*Dt+6.));
            Samples.bSmooth &= Excess<=0.;
            if (Travel>Samples.LongestStep.Travel)
                Samples.LongestStep = {Samples.LastEye,Eye,SamplePawn,Pivot,Detail.BlockingHit,
                    Excess,Travel,Limit,Expansion,Aim.Yaw,YawStep,SampleTime};
            if (Excess>Samples.WorstJump.Error)
                Samples.WorstJump = {Samples.LastEye,Eye,SamplePawn,Pivot,Detail.BlockingHit,
                    Excess,Travel,Limit,Expansion,Aim.Yaw,YawStep,SampleTime};
            Samples.StillTime = Travel <= .1+25.*Dt ? Samples.StillTime+Dt : 0.f;
        }
        Samples.LastEye = Eye;
        Samples.LastPawn = SamplePawn;
        Samples.LastReach = ReachNow;
        Samples.LastYaw = Aim.Yaw;
        Samples.bStarted = true;
    };
    const auto LogSamples = [&](const TCHAR* Label)
    {
        UE_LOG(LogTemp,Display,TEXT("Orbit %s: turn %.1f, reach %.1f..%.1f cm, max step %.1f, extension %.1f, aim %.2f deg, clear %d smooth %d grip %d same side %d blocked/open %d/%d, close/far opacity %.2f/%.2f"),
            Label,Samples.Turn,Samples.MinReach,Samples.MaxReach,Samples.MaxStep,Samples.MaxExtension,Samples.MaxAimError,
            Samples.bClear,Samples.bSmooth,Samples.bGrip,Samples.bSameSide,Samples.bBlockedRequest,Samples.bOpenRequest,
            Samples.MinOpacity,Samples.FarOpacity);
        const auto Describe = [](const TCHAR* Classification,const FOrbitEvent& Event)
        {
            UE_LOG(LogTemp,Display,TEXT("Orbit %s at %.3fs yaw %.1f (step %.1f), eye %s -> %s, pawn %s, pivot %s, travel %.1f / %.1f expansion %.1f, hit %s at %s normal %s start overlap %d"),
                Classification,Event.Time,Event.Yaw,Event.YawStep,*Event.From.ToString(),*Event.To.ToString(),
                *Event.Pawn.ToString(),*Event.Pivot.ToString(),Event.Travel,Event.Limit,Event.Expansion,
                *GetNameSafe(Event.Hit.GetComponent()),*Event.Hit.ImpactPoint.ToString(),
                *Event.Hit.ImpactNormal.ToString(),Event.Hit.bStartPenetrating);
        };
        if (!Samples.bClear) Describe(TEXT("first obstructed eye transit"),Samples.FirstClip);
        if (!Samples.bSmooth) Describe(TEXT("worst jump"),Samples.WorstJump);
        if (Phase==EReplay::DeskApproach) Describe(TEXT("largest desk approach step"),Samples.LongestStep);
    };
    const auto SafeView = []()
    {
        return Samples.bClear && Samples.bSmooth && Samples.bGrip && Samples.MaxAimError<.4;
    };
    const auto BuildWall = [&]()
    {
        auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        AActor* Barrier = World->SpawnActor<AActor>();
        if (!Cube || !Barrier) return false;
        auto* Wall = NewObject<UStaticMeshComponent>(Barrier);
        Barrier->SetRootComponent(Wall);
        Wall->SetStaticMesh(Cube);
        Wall->SetRelativeLocation({WallFace-25.,LadderY,550.});
        Wall->SetRelativeScale3D({.5,25.,11.});
        Wall->SetCollisionProfileName(TEXT("BlockAll"));
        Wall->RegisterComponent();
        FHitResult Hit;
        return Wall->LineTraceComponent(Hit,RecordedGrip,RecordedGrip-FVector(150.,0.,0.),Query);
    };
    struct FYawKey { float Time; double Yaw; };
    const auto ReplayLook = [&](TConstArrayView<FYawKey> Keys)
    {
        int32 End = 1;
        while (End<Keys.Num()-1 && Age>Keys[End].Time) ++End;
        const auto& From = Keys[End-1];
        const auto& To = Keys[End];
        SetLook(FMath::Lerp(From.Yaw,To.Yaw,double(FMath::Clamp((Age-From.Time)/(To.Time-From.Time),0.f,1.f))));
    };

    if (Phase!=EReplay::Setup && Age>6.f)
    {
        UE_LOG(LogTemp,Display,TEXT("Orbit timeout stage %d at %s and phase %.3f"),int32(Phase),*PawnAt.ToString(),LadderPhase);
        Expect(false,TEXT("the ladder orbit fixture completes each stage"));
        Finish();
        return;
    }

    switch (Phase)
    {
    case EReplay::Setup:
        if (Clock<.15f) return;
        OrcenTuning().bEnableAI = false;
        PC->FlushPressedKeys();
        GetCharacterMovement()->StopMovementImmediately();
        ConsumeMovementInputVector();
        if (bWallOnly)
        {
            Next(EReplay::LadderSetup);
            break;
        }
        SetActorLocationAndRotation(DeskKeys[0].Pawn,FRotator(0.,DeskKeys[0].Yaw,0.),false,nullptr,ETeleportType::TeleportPhysics);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        SetCrouchedStance(true);
        PC->SetControlRotation(FRotator(DeskKeys[0].Pitch,DeskKeys[0].Yaw,0.));
        // Drive the capsule from the capture while its recorded velocity
        // feeds the gameplay camera's lookahead.
        GetCharacterMovement()->SetComponentTickEnabled(false);
        Next(EReplay::DeskWarm);
        break;
    case EReplay::DeskWarm:
        if (Age<.55f) break;
        Expect(bCrouchedStance && !IsUnderLowCover(),TEXT("the recorded desk approach starts outside low cover"));
        Next(EReplay::DeskApproach);
        break;
    case EReplay::DeskApproach:
    {
        const float ReplayTime = DeskKeys[0].Time+Age;
        if (ReplayTime>=16.5320f)
        {
            Sample();
            Samples.bEnteredCover |= IsUnderLowCover();
        }
        constexpr int32 Last = UE_ARRAY_COUNT(DeskKeys)-1;
        int32 End = 1;
        while (End<Last && ReplayTime>DeskKeys[End].Time) ++End;
        const FDeskKey& From = DeskKeys[End-1];
        const FDeskKey& To = DeskKeys[End];
        const double Span = To.Time-From.Time;
        const double Alpha = FMath::Clamp((ReplayTime-From.Time)/Span,0.,1.);
        const FVector RecordedPawn = FMath::CubicInterp(From.Pawn,From.Velocity*Span,To.Pawn,To.Velocity*Span,Alpha);
        // Sweeping the pawn between sparse recording points can catch the
        // shrine corner at low frame rates. The camera still sweeps its own path.
        SetActorLocation(RecordedPawn,false,nullptr,ETeleportType::TeleportPhysics);
        GetCharacterMovement()->Velocity = FMath::Lerp(From.Velocity,To.Velocity,Alpha);
        PC->SetControlRotation(FRotator(FMath::Lerp(From.Pitch,To.Pitch,Alpha),FMath::Lerp(From.Yaw,To.Yaw,Alpha),0.));
        if (ReplayTime<DeskKeys[Last].Time+.10f) break;
        LogSamples(TEXT("recorded desk approach"));
        Expect(Samples.bEnteredCover && Samples.bBlockedRequest && Samples.bOpenRequest &&
            PawnAt.Equals(DeskKeys[Last].Pawn,.5),TEXT("the desk replay crosses into cover and turns into clear space"));
        Expect(Samples.MinReach<Boom->TargetArmLength*.75 && Samples.MaxReach-Samples.MinReach>60.,
            TEXT("the desk approach exercises a meaningful change in camera reach"));
        Expect(Samples.bClear && Samples.bSmooth && Samples.MaxAimError<.4,
            TEXT("the moving desk approach keeps aim and follows a continuous clear camera path"));
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->SetComponentTickEnabled(true);
        Next(EReplay::LadderSetup);
        break;
    }
    case EReplay::LadderSetup:
    {
        const FRotator Facing(0.,180.,0.);
        SetActorLocationAndRotation(LadderFoot(),Facing,false,nullptr,ETeleportType::TeleportPhysics);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        SetCrouchedStance(true);
        FOrcenClimb Path;
        if (!FindGalleryMove(LadderFoot(),Facing.Vector(),Path) || Path.Mode!=EOrcenTraversal::LadderUp)
        {
            Expect(false,TEXT("the demo ladder provides the recorded ascent route"));
            Finish();
            return;
        }
        CommitClimb(Path);
        SetActorLocation(RecordedGrip,false,nullptr,ETeleportType::TeleportPhysics);
        LadderPhase = RecordedProgress;
        LadderMotion = 0.f;
        bLadderMounting = false;
        SetLook(bWallOnly ? 0. : -61.);
        if (bWallOnly) Expect(BuildWall(),TEXT("the full wall physically blocks the camera behind the ladder"));
        Next(bWallOnly ? EReplay::WallClose : EReplay::ReplayWarm);
        break;
    }
    case EReplay::ReplayWarm:
        if (Age>=.55f) Next(EReplay::ReplayYaw);
        break;
    case EReplay::ReplayYaw:
    {
        // 17:55:20 capture, game 7.96 to 12.53. Sweep out from under the
        // gallery edge, swing back below it, and finish at the ascent yaw.
        static const FYawKey Keys[] = {{0.f,-61.},{.10f,-69.8},{.20f,-78.7},{.30f,-87.7},
            {.60f,-115.2},{1.01f,-153.},{1.21f,-164.3},{1.71f,-164.3},{1.92f,-152.5},
            {2.12f,-124.7},{2.43f,-83.},{2.53f,-69.2},{3.34f,13.4},{4.17f,-5.8}};
        Sample();
        Samples.bGrip &= PawnAt.Equals(RecordedGrip,.2);
        ReplayLook(Keys);
        if (Age<4.20f) break;
        LogSamples(TEXT("recorded yaw"));
        Expect(SafeView() && Samples.bBlockedRequest && Samples.bOpenRequest &&
            Samples.MaxReach-Samples.MinReach>100.,
            TEXT("the recorded turn crosses real gallery collision with smooth recovery and steady aim"));
        Next(EReplay::AscentWarm);
        break;
    }
    case EReplay::AscentWarm:
        if (Age<.25f) break;
        Axis(EKeys::Gamepad_LeftY,1.f);
        Next(EReplay::Ascent);
        break;
    case EReplay::Ascent:
    {
        // The same held pitch and real ladder stride pass the obstruction
        // vertically before turning outward at the final rung.
        static const FYawKey Keys[] = {{0.f,-5.8},{.62f,-5.8},{.72f,-7.6},{.82f,-19.7},
            {.92f,-36.4},{1.02f,-52.9},{1.12f,-69.3},{1.22f,-86.},{1.62f,-151.1},{1.72f,-154.6}};
        Sample();
        ReplayLook(Keys);
        const bool bLastGrip = LadderPhase>=LadderUpperGrip-.013f;
        Axis(EKeys::Gamepad_LeftY,bLastGrip ? 0.f : 1.f);
        if (Age<2.35f) break;
        LogSamples(TEXT("recorded ascent"));
        Expect(SafeView() && Samples.bBlockedRequest && Samples.bOpenRequest &&
            bLastGrip && PawnAt.Z-RecordedGrip.Z>150.,
            TEXT("the real climb past the recorded blocker reaches the last rung with a smooth clear view"));
        SetActorLocation(RecordedGrip,false,nullptr,ETeleportType::TeleportPhysics);
        LadderPhase = RecordedProgress;
        SetLook(180.);
        Next(EReplay::OpenWarm);
        break;
    }
    case EReplay::OpenWarm:
    case EReplay::WallWarm:
        if (Age<.65f) break;
        Axis(EKeys::Gamepad_RightX,1.f);
        Next(Phase==EReplay::OpenWarm ? EReplay::OpenOrbit : EReplay::WallOrbit);
        break;
    case EReplay::OpenOrbit:
    case EReplay::WallOrbit:
    {
        const bool bWall = Phase==EReplay::WallOrbit;
        Sample(bWall);
        Samples.bGrip &= PawnAt.Equals(RecordedGrip,.2);
        if (Samples.Turn<362.)
        {
            Axis(EKeys::Gamepad_RightX,1.f);
            break;
        }
        LogSamples(bWall ? TEXT("full wall turn") : TEXT("full open turn"));
        Expect(SafeView() && Samples.bSameSide && Samples.bBlockedRequest && Samples.bOpenRequest &&
            Samples.MaxReach > Boom->TargetArmLength*.85,
            bWall ? TEXT("a full wall-backed orbit follows aim and recovers third-person distance on the open side") :
                TEXT("a full open ladder orbit follows stick input without steering or geometry clipping"));
        if (bWall) Expect(Samples.MinOpacity<.85f && Samples.FarOpacity>.95f,
            TEXT("the close character fades by the wall and becomes fully visible as the view opens"));
        ReleaseLook();
        if (bWall)
        {
            SetLook(0.);
            Next(EReplay::WallClose);
        }
        else
        {
            Expect(BuildWall(),TEXT("the full wall physically blocks the camera behind the ladder"));
            SetLook(0.);
            Next(EReplay::WallWarm);
        }
        break;
    }
    case EReplay::WallClose:
        if (Age<.25f)
        {
            ReleaseLook();
            SetLook(0.);
        }
        if (Age<.30f) break;
        Sample(true);
        if (Age<.70f || (Age<3.f && (Samples.StillTime<.22f || Samples.LastReach>=105. ||
            !Visuals || Visuals->CameraProximity()>=.85f))) break;
        LogSamples(TEXT("wall lookback"));
        UE_LOG(LogTemp,Display,TEXT("Orbit settled wall eye %s, pivot %s, reach %.1f, steady %.2fs opacity %.2f"),
            *Eye.ToString(),*CameraFollow.Pivot.ToString(),Samples.LastReach,Samples.StillTime,Visuals ? Visuals->CameraProximity() : 1.f);
        Expect(SafeView() && Samples.bSameSide && Samples.bBlockedRequest && Samples.StillTime>=.22f && Samples.LastReach<105. &&
            FMath::Abs(FRotator::NormalizeAxis(Aim.Yaw))<.4 &&
            FMath::Abs(FRotator::NormalizeAxis(Aim.Pitch-RecordedPitch))<.4,
            TEXT("looking back against the wall keeps the camera close on the player side"));
        Expect(Visuals && Visuals->CameraProximity()<.85f,TEXT("the character fades at the obstructed close view"));
        if (bScreenshots)
        {
            const FString Directory = FPaths::ProjectSavedDir()/TEXT("Screenshots/OrcenOrbit");
            IFileManager::Get().MakeDirectory(*Directory,true);
            FScreenshotRequest::RequestScreenshot(Directory/TEXT("ladder-wall"),false,true);
        }
        Next(EReplay::Done);
        break;
    case EReplay::Done:
        if (Age>=.20f) Finish();
        break;
    }
}
#endif
