#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// Exercise actual input processing, controller, spring arm and final camera
// cache over game ticks. Hold both extremes long enough for visual inspection.
void AOrcenFighter::RunCameraTest()
{
    static int32 Frame = 0, Failures = 0;
    static double LastPitch = -13., MouseStep = 0., InvertedPitch = 0.;
    static double FreeYaw=0.;
    static bool bEased = false, bReversed = false, bInBounds = true;
    ++Frame;
    static const bool bScreenshots = FParse::Param(FCommandLine::Get(),TEXT("OrcenCameraScreenshots"));
    static const bool bLadderOnly = FParse::Param(FCommandLine::Get(),TEXT("OrcenLadderCameraTest"));
    if ((bScreenshots || bLadderOnly) && Frame < 8) return;
    if ((bScreenshots || bLadderOnly) && Frame == 8) Frame = 379;
    APlayerController* PC = CastChecked<APlayerController>(GetController());
    FOrcenTuning& T = OrcenTuning();
    const double Pitch = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
    const double VisiblePitch = FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Pitch);
    auto Expect = [Pitch, VisiblePitch](bool bOk, const TCHAR* Label)
    {
        if (!bOk)
        {
            ++Failures;
            UE_LOG(LogTemp, Error, TEXT("ORCEN_CAMERA_TEST FAIL %s frame %d control %.3f view %.3f"),
                Label, Frame, Pitch, VisiblePitch);
        }
        else UE_LOG(LogTemp, Display, TEXT("ORCEN_CAMERA_TEST ok %s (%.3f)"), Label, VisiblePitch);
    };
    auto CheckStop = [&](double Expected, const TCHAR* Clearance=TEXT("full spring arm and floor clearance at west gate"))
    {
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        const double Arm = FVector::DotProduct(GetActorLocation() + Boom->TargetOffset - Eye,
            PC->PlayerCameraManager->GetCameraRotation().Vector());
        UE_LOG(LogTemp, Display, TEXT("ORCEN_CAMERA_TEST frame %d pitch %.2f eye height %.2f cm arm %.2f cm"),
            Frame, VisiblePitch, Eye.Z, Arm);
        Expect(FMath::Abs(Pitch - Expected) < .02 && FMath::Abs(VisiblePitch - Expected) < .02,
            TEXT("controller and visible pitch hold at requested stop"));
        Expect(Eye.Z > Boom->ProbeSize && !Boom->IsCollisionFixApplied() && FMath::Abs(Arm - 350.) < .5,
            Clearance);
    };
    auto Send = [PC](FKey Key, float Value, EInputEvent Event = IE_Axis)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Value, 1));
    };

    if (Frame > 378)
    {
        enum class EConfined { Setup, Enter, Settle, Aim, Wall, Exit, Clear, Desk, DeskPitch, DeskLook, DeskExit, DeskClear,
            ReplaySetup, ReplaySettle, Replay, WalkSetup, WalkIn, WalkHold, WalkOut, WalkClear,
            LadderSetup, LadderMount, LadderHold, LadderClimb, LadderFightSetup, LadderFightMount,
            LadderFightRecenter, LadderFightBaseline, LadderFightView, Done };
        struct FCameraKey { float Time; double Yaw, Pitch; };
        // 12:38:54. Replay the control angles on both sides of the two
        // discontinuities, including their clear returns.
        static const FCameraKey FastTurn[] = {
            {0.f,-13.56,-13.79}, {.100f,-22.89,-13.79}, {.202f,-32.26,-13.79},
            {.304f,-41.33,-13.79}, {.506f,-48.96,-13.79}, {.808f,-48.96,-13.79},
            {1.214f,-48.96,-.61}, {1.920f,-48.95,-28.44}, {2.223f,-24.05,-28.94},
            {2.425f,-.63,-25.63}, {2.730f,15.76,-13.85}, {3.15f,15.76,-13.85}
        };
        static const FCameraKey SlowTurn[] = {
            {0.f,-12.64,-16.65}, {.101f,-14.24,-16.65}, {.202f,-15.85,-16.65},
            {.304f,-17.49,-16.65}, {.406f,-19.11,-16.65}, {.709f,-23.12,-16.65},
            // Take the same turn farther for a shorter desk footprint.
            {1.20f,-53.,-16.65}, {1.48f,-53.,-16.65}, {1.82f,-23.12,-16.65},
            {1.92f,-13.45,-16.37}, {2.02f,-1.11,-16.37}, {2.25f,16.35,-16.37}, {2.85f,16.35,-16.37}
        };
        // 13:44:26 and 13:44:37. A small downward tilt snapped the arm
        // inward by 269 cm and 282 cm at these stationary desk positions.
        static const FCameraKey DeskTilt[] = {
            {0.f,16.41,-15.56}, {.101f,14.12,-17.25}, {.202f,9.68,-19.28}, {.303f,6.40,-20.45},
            {.504f,6.40,-20.52}, {.604f,6.40,-24.36}, {.806f,8.50,-28.07}, {1.010f,17.94,-24.06},
            {1.110f,19.72,-16.40}, {1.314f,21.70,-6.45}, {1.922f,21.70,-5.40}
        };
        static const FCameraKey DeskTiltAndTurn[] = {
            {0.f,46.38,-5.71}, {.101f,44.17,-5.98}, {.192f,37.85,-8.30}, {.308f,25.63,-12.37},
            {.408f,18.66,-18.24}, {.509f,17.53,-25.63}, {.611f,17.47,-29.37}, {.915f,17.47,-29.37},
            {1.017f,17.47,-24.82}, {1.119f,17.88,-17.40}, {1.219f,17.88,-16.29}, {1.726f,17.88,-16.29}
        };
        static const FCameraKey DeskTiltAtSide[] = {
            {0.f,36.04,-23.27}, {.101f,46.34,-23.27}, {.201f,55.84,-23.27}, {.302f,61.85,-23.27},
            {.605f,61.85,-23.27}, {.707f,61.85,-24.44}, {.806f,61.85,-26.64}, {1.009f,61.85,-28.26},
            {1.213f,51.64,-24.14}, {1.315f,46.80,-17.39}, {1.415f,46.38,-9.75}, {1.820f,46.38,-5.71},
            {2.350f,17.88,-16.29}
        };
        // 18:26:40 capture, game time 23.119–25.239. A brief second nudge
        // past the panel corner took the settled view from 340 cm to 122 cm
        // of horizontal reach even though the player never moved.
        static const FCameraKey DeskCornerReturn[] = {
            {0.f,-14.82,-15.08}, {.100f,-16.03,-15.08}, {.202f,-21.66,-15.08},
            {.304f,-27.87,-15.08}, {.406f,-34.05,-15.08}, {.507f,-40.22,-15.08},
            {.607f,-46.23,-15.08}, {.707f,-49.05,-15.08}, {.808f,-49.28,-15.08},
            {1.110f,-49.28,-15.08}, {1.210f,-50.24,-15.08}, {1.311f,-55.35,-15.08},
            {1.412f,-55.93,-15.08}, {1.513f,-53.23,-15.08}, {1.614f,-43.65,-15.08},
            {1.714f,-33.76,-15.08}, {1.815f,-26.01,-14.48}, {1.917f,-25.98,-8.20},
            {2.018f,-25.98,-1.77}, {2.120f,-25.98,.26}
        };
        struct FCameraReplay
        {
            double X, WallClearance, Facing;
            TConstArrayView<FCameraKey> Keys;
            bool bCheckCornerReturn = false;
        };
        static const FCameraReplay Replays[] = {
            {-1972.29,49.792,98.91,FastTurn}, {-1977.326,39.001,102.6,SlowTurn},
            {-1933.001,68.850,11.77,DeskTilt}, {-1946.393,59.859,-161.30,DeskTiltAndTurn},
            {-1946.393,59.859,-161.30,DeskTiltAtSide},
            {-1933.004,63.294,1.03,DeskCornerReturn,true}
        };
        static EConfined Step = bLadderOnly ? EConfined::LadderFightSetup : EConfined::Setup;
        static float Started = 0.f;
        static bool bCrawledInside = false, bViewStayedUsable = true, bTunnelTilt = false, bCapturedCrawl = false;
        static int32 ReplayIndex = 0;
        static FVector ReplayPosition, PreviousReplayEye;
        static FRotator PreviousReplayAim;
        static float PreviousReplayTime = 0.f;
        static double WorstReplayJump = 0., WorstReplayAngle = 0., MinReplayReach = 0., MinNominalReach = 0.;
        static double WorstAimError = 0., ClosestSnapAngleError = 0., ReachAtSnap = 0.;
        static bool bReplayStable = true, bNominalObstructed = false, bReplayCaptured = false;
        struct FCornerReturn
        {
            double WorstCorrection = 0., TotalCorrection = 0.;
            bool bContinuous = true;
        };
        static FCornerReturn CornerReturn;
        struct FDeskWalk
        {
            FVector Eye, Pawn, HoldOffset;
            double WorstShift = 0., WorstHoldDrift = 0.;
            bool bContinuous = true, bEntered = false, bHeld = true, bExited = false;
        };
        static FDeskWalk DeskWalk;
        struct FLadderOrbit
        {
            FVector Grip;
            double LastControl = 0., LastView = 0., GripFacing = 0.;
            double MountControl = 0., MountView = 0., HoldControl = 0., HoldView = 0.;
            double ClimbControl = 0., ClimbView = 0., ExitView = 0.;
            float LastPhase = 0.f;
            bool bContinuous = true, bStill = true, bAscending = true, bAtTopStop = false, bAtBottomStop = false;
        };
        static FLadderOrbit Orbit;
        struct FLadderFightView
        {
            TWeakObjectPtr<AOrcenFighter> Above, Below;
            FVector Pawn, Eye;
            FRotator Aim, Control, Facing;
            float Phase = 0.f;
            double MaxShift = 0., MaxSteer = 0.;
            bool bStable = true;
        };
        static FLadderFightView FightView;
        UWorld* World = GetWorld();
        const float Now = World->GetTimeSeconds(), Age = Now-Started;
        const FVector Pos = GetActorLocation(), Eye = PC->PlayerCameraManager->GetCameraLocation();
        const FRotator Aim = PC->PlayerCameraManager->GetCameraRotation();
        const auto* Body = FindComponentByClass<UPoseableMeshComponent>();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenConfinedCameraTest),false,this);
        const auto Next = [Now](EConfined State) { Step = State; Started = Now; };
        const auto Capture = [](const TCHAR* Name)
        {
            if (!bScreenshots) return;
            const FString Directory = FPaths::ProjectSavedDir()/TEXT("Screenshots/OrcenCamera");
            IFileManager::Get().MakeDirectory(*Directory,true);
            FScreenshotRequest::RequestScreenshot(Directory/Name,false,true);
        };
        const auto Finish = [&]()
        {
            Send(EKeys::W,0.f,IE_Released);
            Send(EKeys::S,0.f,IE_Released);
            Send(EKeys::Gamepad_LeftX,0.f);
            Send(EKeys::Gamepad_LeftY,0.f);
            Send(EKeys::Gamepad_RightX,0.f);
            Send(EKeys::Gamepad_RightY,0.f);
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
        };
        const auto Place = [&](FVector At, FRotator Look)
        {
            ConsumeMovementInputVector();
            GetCharacterMovement()->StopMovementImmediately();
            SetActorLocationAndRotation(At,FRotator(0.,Look.Yaw,0.));
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            PC->SetControlRotation(Look);
        };
        const auto IsolateConfinedFixture = [&]()
        {
            T.bEnableAI = false;
            // The opening trials use the live roster. Its patrols can reach
            // the ladder before the frame-based opening ends at lower FPS.
            for (TActorIterator<AOrcenFighter> It(World); It; ++It)
                if (*It != this && It->Kind) It->Destroy();

            // Keep the normal HUD active during framing captures. A living
            // guard well outside the fixture prevents the victory overlay.
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            if (auto* Guard = World->SpawnActor<AOrcenFighter>(
                Pos+FVector(6000.,0.,0.),FRotator::ZeroRotator,Spawn))
            {
                Guard->InitializeEnemy(1,FVector::ZeroVector);
                Guard->SetActorHiddenInGame(true);
                Guard->SetActorEnableCollision(false);
                Guard->SetActorTickEnabled(false);
                Guard->GetCharacterMovement()->SetComponentTickEnabled(false);
            }
        };
        const auto ClearCamera = [&]()
        {
            const auto Probe = FCollisionShape::MakeSphere(FMath::Max(2.f,Boom->ProbeSize-1.f));
            return !World->OverlapBlockingTestByChannel(Eye,FQuat::Identity,ECC_Camera,Probe,Query);
        };
        struct FNominalArm { double Reach; bool bBlocked; };
        const auto NominalArm = [&]() -> FNominalArm
        {
            const FVector Pivot = Pos+Boom->TargetOffset;
            const FVector Desired = Pivot - Aim.Vector()*T.CameraDistance + Aim.RotateVector(Boom->SocketOffset);
            FHitResult Obstruction;
            const bool bBlocked = World->SweepSingleByChannel(Obstruction,Pivot,Desired,FQuat::Identity,Boom->ProbeChannel,
                FCollisionShape::MakeSphere(Boom->ProbeSize),Query);
            return {FVector::Dist2D(Pivot,Desired) * (bBlocked ? Obstruction.Time : 1.),bBlocked};
        };
        const auto VisibleBody = [&]() { return Body && Body->IsVisible() && !Body->bOwnerNoSee; };
        const auto SampleDeskWalk = [&]()
        {
            const double Shift = FVector::Dist(Eye-Pos,DeskWalk.Eye-DeskWalk.Pawn);
            const double Limit = 5. + 950.*World->GetDeltaSeconds();
            const auto Probe = FCollisionShape::MakeSphere(FMath::Max(2.f,Boom->ProbeSize-1.f));
            const bool bSweptClear = !World->SweepTestByChannel(DeskWalk.Eye,Eye,FQuat::Identity,ECC_Camera,Probe,Query);
            const bool bSmooth = ClearCamera() && bSweptClear && VisibleBody() && Shift <= Limit &&
                FVector::Dist2D(Pos,Eye) > 65.;
            if (DeskWalk.bContinuous && !bSmooth)
                UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk walk step %d at %s eye %s relative shift %.1f / %.1f clear sweep %d"),
                    int32(Step),*Pos.ToString(),*Eye.ToString(),Shift,Limit,bSweptClear);
            DeskWalk.WorstShift = FMath::Max(DeskWalk.WorstShift,Shift);
            DeskWalk.bContinuous &= bSmooth;
            DeskWalk.Pawn = Pos;
            DeskWalk.Eye = Eye;
        };
        const auto CrawlView = [&]()
        {
            return IsUnderLowCover() && FVector::Dist2D(Pos,Eye) > 65. && VisibleBody() && ClearCamera();
        };
        const auto PeripheralView = [&]()
        {
            // Sample off-center rays inside the view. Stop before the
            // freestanding reliquary farther east, past the whole desk.
            constexpr double CourtyardX = -1720.;
            int32 ClearRays = 0;
            for (const FRotator Offset : {FRotator(0.,-21.,0.),FRotator(0.,21.,0.),FRotator(15.,0.,0.)})
            {
                const FVector Ray = (Aim+Offset).Vector();
                const FVector BeyondDesk = Eye + Ray*((CourtyardX-Eye.X)/Ray.X);
                ClearRays += !World->LineTraceTestByChannel(Eye,BeyondDesk,ECC_Visibility,Query);
            }
            return ClearRays;
        };
        const auto SampleOrbit = [&](double& TotalControl, double& TotalView)
        {
            const double Control = PC->GetControlRotation().Yaw;
            const double ControlStep = FRotator::NormalizeAxis(Control-Orbit.LastControl);
            const double ViewStep = FRotator::NormalizeAxis(Aim.Yaw-Orbit.LastView);
            const double Expected = 165.*World->GetDeltaSeconds()*T.CameraSensitivity;
            const auto AtInputRate = [Expected](double Delta) { return FMath::Abs(Delta-Expected)<.25; };
            const bool bTracks = (Step==EConfined::LadderMount && Age<.045f) ||
                (AtInputRate(ControlStep) && AtInputRate(ViewStep));
            Orbit.bContinuous &= bTracks && Pitch<=T.LookUpLimit+.02 && Pitch>=-T.LookDownLimit-.02 &&
                VisiblePitch<=T.LookUpLimit+.02 && VisiblePitch>=-T.LookDownLimit-.02;
            Orbit.LastControl = Control;
            Orbit.LastView = Aim.Yaw;
            TotalControl += ControlStep;
            TotalView += ViewStep;
        };
        const auto LadderFacingHeld = [&]()
        {
            return FMath::Abs(FRotator::NormalizeAxis(GetActorRotation().Yaw-Orbit.GripFacing))<.2;
        };
        if (Step != EConfined::Setup && Step != EConfined::LadderFightSetup && Age > 5.f)
        {
            UE_LOG(LogTemp,Error,TEXT("Camera confined fixture timed out at step %d position %s eye %s"),
                int32(Step),*Pos.ToString(),*Eye.ToString());
            Expect(false,TEXT("confined camera test completes each movement step"));
            Finish();
            return;
        }
        switch (Step)
        {
        case EConfined::Setup:
            IsolateConfinedFixture();
            Place({-1935.,1160.,98.15},FRotator::ZeroRotator);
            Send(EKeys::C,1.f,IE_Pressed);
            Send(EKeys::C,0.f,IE_Released);
            Send(EKeys::W,1.f,IE_Pressed);
            Next(EConfined::Enter);
            break;
        case EConfined::Enter:
            if (!bTunnelTilt && Pos.X > -1740.)
            {
                PC->SetControlRotation(FRotator(-13.,0.,0.));
                bTunnelTilt = true;
            }
            if (Pos.X > -1740.)
            {
                bCrawledInside |= GetVelocity().X > T.CrouchSpeed*.8 && GetCharacterMovement()->IsMovingOnGround();
                bViewStayedUsable &= CrawlView() && Pos.X-Eye.X > 65.;
            }
            if (bScreenshots && !bCapturedCrawl && Pos.X > -1705. && Pos.X < -1670. && FMath::Abs(VisiblePitch+13.) < .1)
            {
                Capture(TEXT("TunnelCrawlDown"));
                bCapturedCrawl = true;
            }
            if (Pos.X < -1665.) break;
            Send(EKeys::W,0.f,IE_Released);
            PC->SetControlRotation(FRotator::ZeroRotator);
            Expect(bCrawledInside && bViewStayedUsable,TEXT("the third-person camera follows the player while crawling into the passage"));
            Next(EConfined::Settle);
            break;
        case EConfined::Settle:
            if (Age < .25f) break;
            Expect(CrawlView() && Eye.Z < 156.-Boom->ProbeSize+1. && Pos.X-Eye.X > 65.,
                TEXT("the low third-person follow view clears the passage ceiling and walls"));
            Capture(TEXT("TunnelFollow"));
            Next(EConfined::Aim);
            break;
        case EConfined::Aim:
            Send(EKeys::Gamepad_RightX,Age < .30f ? .5f : 0.f);
            Send(EKeys::Gamepad_RightY,Age < .30f ? .5f : 0.f);
            if (Age < .42f) break;
            Expect(IsUnderLowCover() && ClearCamera() && Aim.Yaw > 10. && VisiblePitch > 5. &&
                Aim.Equals(PC->GetControlRotation(),.1),TEXT("the passage camera follows independent yaw and pitch input without clipping"));
            PC->SetControlRotation(FRotator(0.,90.,0.));
            Send(EKeys::W,1.f,IE_Pressed);
            Next(EConfined::Wall);
            break;
        case EConfined::Wall:
            if (Age < .7f) break;
            Expect(IsUnderLowCover() && ClearCamera() && Pos.Y > 1190. && Pos.Y < 1220. &&
                FMath::Abs(GetVelocity().Y) < 5. && Eye.Y > 1072. && Eye.Y < 1248.,
                TEXT("the crawling player and third-person camera cannot cross the passage wall"));
            PC->SetControlRotation(FRotator::ZeroRotator);
            Next(EConfined::Exit);
            break;
        case EConfined::Exit:
            if (Pos.X < -1270.) break;
            Expect(bCrouchedStance && !IsUnderLowCover() && FVector::Dist2D(Pos,Eye) > 140. && VisibleBody() && ClearCamera(),
                TEXT("walking out restores the ordinary third-person follow distance"));
            Send(EKeys::W,0.f,IE_Released);
            Capture(TEXT("ClearThirdPerson"));
            Next(EConfined::Clear);
            break;
        case EConfined::Clear:
            if (Age < .20f) break;
            // 12:13:04. Look east across the desk from the recorded pause.
            Place({-1937.627,-868.787,98.15},FRotator(-13.,-5.,0.));
            Next(EConfined::Desk);
            break;
        case EConfined::Desk:
        {
            if (Age < .30f) break;
            const FVector Heading = FRotator(0.,Aim.Yaw,0.).Vector();
            const FVector TowardPlayer = (Pos-Eye).GetSafeNormal2D();
            const double Range = FVector::Dist2D(Pos,Eye);
            const int32 OutsideRays = PeripheralView();
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk eye %s aim %s range %.1f, %d clear peripheral rays"),
                *Eye.ToString(),*Aim.ToString(),Range,OutsideRays);
            Expect(IsUnderLowCover() && VisibleBody() && ClearCamera() && Range > 180. && Heading.Dot(TowardPlayer) > .95 &&
                FMath::Abs(VisiblePitch+13.) < .1 && OutsideRays > 0,
                TEXT("the recorded third-person view centers the visible player with peripheral sight past the smaller desk"));
            Capture(TEXT("DeskPastEast"));
            Next(EConfined::DeskPitch);
            break;
        }
        case EConfined::DeskPitch:
            Send(EKeys::Gamepad_RightY,Age >= .15f && Age < .45f ? -1.f : 0.f);
            if (Age < .57f) break;
            Expect(IsUnderLowCover() && VisibleBody() && ClearCamera() && FVector::Dist2D(Pos,Eye) > 25. &&
                VisiblePitch < -29. && Aim.Equals(PC->GetControlRotation(),.1),
                TEXT("the camera can look down freely while the boom clears the desk"));
            PC->SetControlRotation(FRotator(0.,-5.,0.));
            Next(EConfined::DeskLook);
            break;
        case EConfined::DeskLook:
            if (Age < .30f) break;
            Expect(IsUnderLowCover() && VisibleBody() && ClearCamera() && FVector::Dist2D(Pos,Eye) > 65. &&
                FMath::Abs(VisiblePitch) < .1,TEXT("level east-facing aim remains in third person without clipping"));
            PC->SetControlRotation(FRotator(0.,180.,0.));
            Send(EKeys::W,1.f,IE_Pressed);
            Next(EConfined::DeskExit);
            break;
        case EConfined::DeskExit:
            if (Pos.X > -2180.) break;
            Send(EKeys::W,0.f,IE_Released);
            PC->SetControlRotation(FRotator(-13.,0.,0.));
            Next(EConfined::DeskClear);
            break;
        case EConfined::DeskClear:
            if (Age < .30f) break;
            Expect(!IsUnderLowCover() && FVector::Dist2D(Pos,Eye) > 85. && Eye.Z < 270. && VisibleBody() && ClearCamera(),
                TEXT("leaving the desk restores the ordinary third-person follow view"));
            Capture(TEXT("DeskExitClear"));
            Next(EConfined::ReplaySetup);
            break;
        case EConfined::ReplaySetup:
        {
            if (Age < .20f) break;
            const FCameraReplay& Replay = Replays[ReplayIndex];
            const FCameraKey& Key = Replay.Keys[0];
            // The recording specifies how close each pawn was to the inside
            // panel. Sweep the real capsule radius at waist height so a
            // different desk width keeps both poses clear of the wall.
            const FVector Lane(Replay.X,-880.,98.15);
            const float Radius = GetCapsuleComponent()->GetScaledCapsuleRadius();
            FHitResult Panel;
            const bool bFoundPanel = World->SweepSingleByChannel(Panel,Lane,Lane+FVector(0,150,0),
                FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(Radius),Query) &&
                !Panel.bStartPenetrating && Panel.ImpactNormal.Y < -.99;
            if (!bFoundPanel)
            {
                Expect(false,TEXT("the desk replay can fit a pawn beside the actual inside panel"));
                Finish();
                break;
            }
            ReplayPosition = Lane;
            ReplayPosition.Y = Panel.Location.Y - FMath::Max(.10,Replay.WallClearance-Radius);
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk replay %d pawn %s inside panel Y %.2f"),
                ReplayIndex+1,*ReplayPosition.ToString(),Panel.ImpactPoint.Y);
            Place(ReplayPosition,FRotator(Key.Pitch,Key.Yaw,0.));
            SetActorRotation(FRotator(0.,Replay.Facing,0.));
            Next(EConfined::ReplaySettle);
            break;
        }
        case EConfined::ReplaySettle:
            if (Age < .75f) break;
            Expect(IsUnderLowCover() && VisibleBody() && ClearCamera() && (ReplayIndex>=2 || !NominalArm().bBlocked) &&
                FVector::Dist2D(Pos,Eye) > 275.,TEXT("the recorded desk replay starts with a clear third-person arm"));
            PreviousReplayEye = Eye;
            PreviousReplayAim = Aim;
            PreviousReplayTime = Now;
            WorstReplayJump = WorstReplayAngle = WorstAimError = ReachAtSnap = 0.;
            MinReplayReach = MinNominalReach = DBL_MAX;
            ClosestSnapAngleError = DBL_MAX;
            bReplayStable = true;
            bNominalObstructed = bReplayCaptured = false;
            CornerReturn = {};
            Next(EConfined::Replay);
            break;
        case EConfined::Replay:
        {
            const FCameraReplay& Replay = Replays[ReplayIndex];
            const auto Keys = Replay.Keys;
            const double Jump = FVector::Dist(PreviousReplayEye,Eye);
            const bool bTiltReplay = ReplayIndex >= 2;
            const double FrameBudget = bTiltReplay ? 4. + 900. * (Now-PreviousReplayTime) :
                30. + 1100. * (Now-PreviousReplayTime);
            const FVector Heading = FRotator(0.,Aim.Yaw,0.).Vector();
            const FVector TowardPlayer = (Pos-Eye).GetSafeNormal2D();
            const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Heading.Dot(TowardPlayer),-1.,1.)));
            const double Reach = FVector::Dist2D(Pos,Eye);
            const FRotator AimError = (Aim-PC->GetControlRotation()).GetNormalized();
            WorstAimError = FMath::Max(WorstAimError,FMath::Max3(
                FMath::Abs(AimError.Yaw),FMath::Abs(AimError.Pitch),FMath::Abs(AimError.Roll)));
            // Judge usable reach at the first recorded corner crossings.
            // The later extension deep into the obstruction has less room.
            const double SnapYaw = ReplayIndex == 0 ? -32.26 : -17.49;
            const double SnapAngleError = FMath::Abs(FRotator::NormalizeAxis(Aim.Yaw-SnapYaw));
            if (Age < .5f && SnapAngleError < ClosestSnapAngleError)
            {
                ClosestSnapAngleError = SnapAngleError;
                ReachAtSnap = Reach;
            }
            const FNominalArm Nominal = NominalArm();
            // The probe consumes part of the offset from the pawn to the
            // panel. Require the available reach, within collision tolerance,
            // instead of a fixed 35 cm when the desk cannot fit that much.
            const double MinimumReach = FMath::Min(35.,FMath::Max(0.,Nominal.Reach-3.));
            const bool bCovered = IsUnderLowCover(), bBodyVisible = VisibleBody(), bClear = ClearCamera();
            const bool bInFrame = Angle < T.CameraFOV*.5-4., bStill = Pos.Equals(ReplayPosition,1.);
            const bool bStable = bCovered && bBodyVisible && bClear && Jump <= FrameBudget &&
                bInFrame && Reach >= MinimumReach && bStill;
            if (bReplayStable && !bStable)
                UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk replay %d first failed sample %.3fs yaw %.2f pitch %.2f: "
                    "covered %d body %d clear %d still %d angle %.1f reach %.1f / %.1f (nominal %.1f) jump %.1f / %.1f eye %s"),
                    ReplayIndex+1,Age,Aim.Yaw,VisiblePitch,bCovered,bBodyVisible,bClear,bStill,Angle,Reach,MinimumReach,
                    Nominal.Reach,Jump,FrameBudget,*Eye.ToString());
            WorstReplayJump = FMath::Max(WorstReplayJump,Jump);
            WorstReplayAngle = FMath::Max(WorstReplayAngle,Angle);
            MinReplayReach = FMath::Min(MinReplayReach,Reach);
            MinNominalReach = FMath::Min(MinNominalReach,Nominal.Reach);
            bReplayStable &= bStable;
            bNominalObstructed |= Nominal.bBlocked;
            if (Replay.bCheckCornerReturn)
            {
                // Remove ordinary orbital motion, so a slow turn cannot hide
                // a large collision-driven move towards and away from the pawn.
                const FVector OrbitedEye = Pos+Aim.RotateVector(PreviousReplayAim.UnrotateVector(PreviousReplayEye-Pos));
                const double Correction = FVector::Dist(Eye,OrbitedEye);
                const double Limit = 2.+500.*(Now-PreviousReplayTime);
                const auto Probe = FCollisionShape::MakeSphere(FMath::Max(2.f,Boom->ProbeSize-1.f));
                const bool bSweptClear = !World->SweepTestByChannel(PreviousReplayEye,Eye,FQuat::Identity,ECC_Camera,Probe,Query);
                if (CornerReturn.bContinuous && (Correction > Limit || !bSweptClear))
                    UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk corner at %.3fs yaw %.2f corrected %.1f / %.1f cm clear sweep %d"),
                        Age,Aim.Yaw,Correction,Limit,bSweptClear);
                CornerReturn.bContinuous &= Correction <= Limit && bSweptClear;
                CornerReturn.WorstCorrection = FMath::Max(CornerReturn.WorstCorrection,Correction);
                if (Age >= 1.110f && Age <= 1.917f) CornerReturn.TotalCorrection += Correction;
                if (bScreenshots && !bReplayCaptured && Age >= 1.42f)
                {
                    Capture(TEXT("DeskPanelTurn"));
                    bReplayCaptured = true;
                }
            }
            if (bScreenshots && ReplayIndex < 2 && !bReplayCaptured && (ReplayIndex == 0
                ? Aim.Yaw < -31. && Aim.Yaw > -38. : Age > 1.36f && Aim.Yaw < -52.5))
            {
                Capture(ReplayIndex == 0 ? TEXT("DeskReplayFirstSnap") : TEXT("DeskReplayTightCorner"));
                bReplayCaptured = true;
            }
            PreviousReplayEye = Eye;
            PreviousReplayAim = Aim;
            PreviousReplayTime = Now;

            int32 Index = 1;
            while (Index+1 < Keys.Num() && Age > Keys[Index].Time) ++Index;
            const FCameraKey& A = Keys[Index-1];
            const FCameraKey& B = Keys[Index];
            const double Alpha = FMath::Clamp((Age-A.Time)/(B.Time-A.Time),0.f,1.f);
            PC->SetControlRotation(FRotator(FMath::Lerp(A.Pitch,B.Pitch,Alpha),FMath::Lerp(A.Yaw,B.Yaw,Alpha),0.));
            if (Age < Keys.Last().Time+.40f) break;
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk replay %d max frame shift %.1f cm player bearing %.1f degrees "
                "blocked %d minimum reach %.1f cm (nominal %.1f cm) return reach %.1f cm, "
                "reach at recorded snap %.1f cm within %.2f degrees, max controller aim error %.2f degrees"),
                ReplayIndex+1,WorstReplayJump,WorstReplayAngle,bNominalObstructed,MinReplayReach,MinNominalReach,Reach,
                ReachAtSnap,ClosestSnapAngleError,WorstAimError);
            if (Replay.bCheckCornerReturn)
            {
                UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk corner maximum frame correction %.1f cm, total during reversal %.1f cm"),
                    CornerReturn.WorstCorrection,CornerReturn.TotalCorrection);
                Expect(bNominalObstructed && bReplayStable && CornerReturn.bContinuous && !Nominal.bBlocked && Reach > 275.,
                    TEXT("the recorded desk corner turn and reversal keep a clear, continuous third-person view"));
                Expect(MinReplayReach > 175. && CornerReturn.TotalCorrection < 300.,
                    TEXT("the desk corner reversal preserves useful reach without pulling the camera in and out"));
            }
            else if (bTiltReplay)
                Expect(bReplayStable && !Nominal.bBlocked && Reach > 275.,
                    TEXT("tilting while still under the desk avoids a view cut and returns smoothly to a clear shoulder view"));
            else
            {
                Expect(bNominalObstructed && bReplayStable && !Nominal.bBlocked && Reach > 275.,
                    TEXT("panning across the desk corner avoids a camera snap and returns smoothly to a clear shoulder view"));
                Expect(ClosestSnapAngleError < 2.5 && ReachAtSnap > 140.,
                    TEXT("the camera retains a useful third-person distance at the recorded corner crossing"));
            }
            Expect(WorstAimError < .75,TEXT("the camera follows controller aim throughout the desk replay"));
            Next(++ReplayIndex < UE_ARRAY_COUNT(Replays) ? EConfined::ReplaySetup : EConfined::WalkSetup);
            break;
        }
        case EConfined::WalkSetup:
            if (Age < .20f) break;
            // 13:44:13, eastward approach along the oblique lane into the
            // desk. Reverse that lane with the same look to isolate exit.
            Place({-2158.342,-784.229,98.15},FRotator(-21.19,-23.56,0.));
            DeskWalk = {};
            Next(EConfined::WalkIn);
            break;
        case EConfined::WalkIn:
        {
            if (Age < .45f) break;
            if (DeskWalk.Eye.IsNearlyZero())
            {
                DeskWalk.Eye = Eye;
                DeskWalk.Pawn = Pos;
                Expect(bCrouchedStance && !IsUnderLowCover() && ClearCamera() && VisibleBody(),
                    TEXT("the recorded desk approach starts outside cover"));
            }
            SampleDeskWalk();
            DeskWalk.bEntered |= IsUnderLowCover() && GetVelocity().X > 80.;
            if (Pos.X < -1984.)
            {
                const FVector Forward = FRotator(0.,PC->GetControlRotation().Yaw,0.).Vector();
                const FVector Approach = Pos.X < -2090. ?
                    (FVector(-2084.329,-835.859,98.15)-Pos).GetSafeNormal2D() : Forward;
                Send(EKeys::Gamepad_LeftY,Approach.Dot(Forward));
                Send(EKeys::Gamepad_LeftX,Approach.Dot(FVector::CrossProduct(FVector::UpVector,Forward)));
                break;
            }
            Send(EKeys::Gamepad_LeftX,0.f);
            Send(EKeys::Gamepad_LeftY,0.f);
            Expect(DeskWalk.bEntered && IsUnderLowCover() && DeskWalk.bContinuous,
                TEXT("the third-person view eases smoothly as the player walks into the desk"));
            Next(EConfined::WalkHold);
            break;
        }
        case EConfined::WalkHold:
            SampleDeskWalk();
            DeskWalk.bHeld &= IsUnderLowCover();
            if (Age < .55f) break;
            if (DeskWalk.HoldOffset.IsNearlyZero()) DeskWalk.HoldOffset = Eye-Pos;
            DeskWalk.WorstHoldDrift = FMath::Max(DeskWalk.WorstHoldDrift,
                FVector::Dist(DeskWalk.HoldOffset,Eye-Pos));
            if (Age < 1.f) break;
            Expect(DeskWalk.bHeld && DeskWalk.bContinuous && DeskWalk.WorstHoldDrift < 2.,
                TEXT("the desk camera stays stable while the player holds still under cover"));
            Send(EKeys::S,1.f,IE_Pressed);
            Next(EConfined::WalkOut);
            break;
        case EConfined::WalkOut:
            SampleDeskWalk();
            DeskWalk.bExited |= !IsUnderLowCover() && GetVelocity().X < -80.;
            if (Pos.X > -2150.) break;
            Send(EKeys::S,0.f,IE_Released);
            Next(EConfined::WalkClear);
            break;
        case EConfined::WalkClear:
            SampleDeskWalk();
            if (Age < .55f) break;
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST desk walk max relative shift %.1f cm hold drift %.1f cm"),
                DeskWalk.WorstShift,DeskWalk.WorstHoldDrift);
            Expect(DeskWalk.bExited && DeskWalk.bContinuous && !IsUnderLowCover() &&
                FVector::Dist2D(Pos,Eye) > 140. && VisibleBody() && ClearCamera(),
                TEXT("backing out restores third-person distance smoothly without a view cut"));
            PC->FlushPressedKeys();
            Send(EKeys::Gamepad_LeftX,0.f);
            Send(EKeys::Gamepad_LeftY,0.f);
            SetCrouchedStance(false);
            Place(OrcenGallery::LadderFoot(),FRotator(0.,180.,0.));
            // Look into the formerly forbidden yaw range before taking the first grip.
            PC->SetControlRotation(FRotator(-13.,0.,0.));
            Next(EConfined::LadderSetup);
            break;
        case EConfined::LadderSetup:
            if (Age<.15f) break;
            Expect(Pos.Equals(OrcenGallery::LadderFoot(),.5) && GetCharacterMovement()->IsMovingOnGround() &&
                GetVelocity().IsNearlyZero() && MovementAxes(PC).IsNearlyZero(),
                TEXT("the ladder orbit starts stationary at the foot without movement input"));
            Expect(AvailableTraversal()==EOrcenTraversal::LadderUp,TEXT("ladder offers a mount while looking away from it"));
            Orbit.LastControl = PC->GetControlRotation().Yaw;
            Orbit.LastView = Aim.Yaw;
            Send(EKeys::SpaceBar,1.f,IE_Pressed);
            Send(EKeys::SpaceBar,0.f,IE_Released);
            Send(EKeys::Gamepad_RightX,1.f);
            Next(EConfined::LadderMount);
            break;
        case EConfined::LadderMount:
            SampleOrbit(Orbit.MountControl,Orbit.MountView);
            Send(EKeys::Gamepad_RightX,1.f);
            if (!IsOnLadder() || bLadderMounting) break;
            Orbit.Grip = Pos;
            Orbit.GripFacing = GetActorRotation().Yaw;
            Orbit.LastPhase = LadderPhase;
            Next(EConfined::LadderHold);
            break;
        case EConfined::LadderHold:
            SampleOrbit(Orbit.HoldControl,Orbit.HoldView);
            Orbit.bStill &= IsOnLadder() && Pos.Equals(Orbit.Grip,.2) && LadderFacingHeld() &&
                FMath::IsNearlyEqual(LadderPhase,Orbit.LastPhase,.001f);
            Orbit.bAtTopStop |= Pitch>=T.LookUpLimit-.12 && VisiblePitch>=T.LookUpLimit-.12;
            Orbit.bAtBottomStop |= Pitch<=-T.LookDownLimit+.12 && VisiblePitch<=-T.LookDownLimit+.12;
            Send(EKeys::Gamepad_RightX,1.f);
            Send(EKeys::Gamepad_RightY,Age<.8f ? 1.f : -1.f);
            if (Age<.22f+370.f/(165.f*T.CameraSensitivity)) break;
            Expect(Orbit.HoldControl>360. && Orbit.HoldView>360. && Orbit.bStill,
                TEXT("stick turns the actual view through 360 degrees on a stationary grip without steering the pawn"));
            Expect(Orbit.bAtTopStop && Orbit.bAtBottomStop,TEXT("the ladder view retains both pitch stops"));
            Send(EKeys::Gamepad_RightY,0.f);
            Send(EKeys::Gamepad_LeftY,.65f);
            Next(EConfined::LadderClimb);
            break;
        case EConfined::LadderClimb:
        {
            const double Before = Orbit.ClimbView;
            SampleOrbit(Orbit.ClimbControl,Orbit.ClimbView);
            if (LadderExit) Orbit.ExitView += Orbit.ClimbView-Before;
            if (IsOnLadder())
            {
                Orbit.bAscending &= LadderPhase>=Orbit.LastPhase-.001f && LadderFacingHeld() &&
                    FMath::Abs(Pos.Y-OrcenGallery::LadderY)<2. && Traversal()==EOrcenTraversal::LadderUp;
                Orbit.LastPhase = LadderPhase;
                Send(EKeys::Gamepad_RightX,1.f);
                Send(EKeys::Gamepad_LeftY,.65f);
                break;
            }
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CAMERA_TEST ladder yaw travel mount %.1f/%.1f, hold %.1f/%.1f, climb %.1f/%.1f, exit %.1f"),
                Orbit.MountControl,Orbit.MountView,Orbit.HoldControl,Orbit.HoldView,Orbit.ClimbControl,Orbit.ClimbView,Orbit.ExitView);
            Expect(Orbit.bContinuous && Orbit.MountControl>15. && Orbit.MountView>15. && Orbit.ExitView>30.,
                TEXT("mounting, holding, climbing, and dismounting follow full horizontal stick input"));
            Expect(Orbit.ClimbControl>360. && Orbit.ClimbView>360. && Orbit.bAscending &&
                Pos.Equals(OrcenGallery::LadderTop(),3.) && GetCharacterMovement()->IsMovingOnGround(),
                TEXT("a full camera orbit during ascent neither turns the pawn nor reverses the climb to the gallery"));
            Send(EKeys::Gamepad_RightX,0.f);
            Send(EKeys::Gamepad_LeftY,0.f);
            Next(EConfined::LadderFightSetup);
            break;
        }
        case EConfined::LadderFightSetup:
            if (bLadderOnly) IsolateConfinedFixture();
            Place(OrcenGallery::LadderFoot(),FRotator(-13.,180.,0.));
            Send(EKeys::SpaceBar,1.f,IE_Pressed);
            Send(EKeys::SpaceBar,0.f,IE_Released);
            Next(EConfined::LadderFightMount);
            break;
        case EConfined::LadderFightMount:
            if (!IsOnLadder() || bLadderMounting) break;
            if (Pos.Z < OrcenGallery::GalleryStandOffset+OrcenGallery::DeckZ*.5)
            {
                Send(EKeys::Gamepad_LeftY,.7f);
                break;
            }
            Send(EKeys::Gamepad_LeftY,0.f);
            Next(EConfined::LadderFightRecenter);
            break;
        case EConfined::LadderFightRecenter:
            if (Age < .15f) break;
            PC->FlushPressedKeys();
            for (const FKey& Key : {EKeys::MouseX,EKeys::MouseY,EKeys::Gamepad_RightX,EKeys::Gamepad_RightY,EKeys::Gamepad_LeftY})
            {
                if (FKeyState* State = PC->PlayerInput->GetKeyState(Key))
                    State->Value = State->RawValue = State->RawValueAccumulator = FVector::ZeroVector;
            }
            PC->SetControlRotation(FRotator(-13.,180.,0.));
            Next(EConfined::LadderFightBaseline);
            break;
        case EConfined::LadderFightBaseline:
        {
            if (Age < .35f) break;
            FightView.Pawn = Pos;
            FightView.Eye = Eye;
            FightView.Aim = Aim;
            FightView.Control = PC->GetControlRotation();
            FightView.Facing = GetActorRotation();
            FightView.Phase = LadderPhase;
            Expect(IsOnLadder() && !LadderExit && !bLadderMounting && ClearCamera() && VisibleBody() &&
                FMath::Abs(VisiblePitch+13.)<.15 && FVector::Dist2D(Pos,Eye)>160.,
                TEXT("the isolated ladder grip has a clear third-person view at normal pitch"));

            // Stage a nearly mounted opponent below and one beginning the
            // top transition, with room for all three climbing capsules.
            const auto StageFoe = [&](int32 EnemyKind, double Gap)
            {
                const FVector Contact = Pos+FVector(0.,0.,Gap);
                FActorSpawnParameters Spawn;
                Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                auto* Foe = World->SpawnActor<AOrcenFighter>(Contact,GetActorRotation(),Spawn);
                if (!Foe) return Foe;
                Foe->InitializeEnemy(EnemyKind,FVector::ZeroVector);
                Foe->SetActorTickEnabled(false);
                Foe->CommitClimb(ClimbPath);
                Foe->bLadderMounting = false;
                Foe->LadderPhase = .1f+.74f*float((Contact.Z-OrcenGallery::GalleryStandOffset)/
                    (OrcenGallery::DeckZ+OrcenGallery::LipClearance));
                return Foe;
            };
            FightView.Above = StageFoe(1,198.);
            FightView.Below = StageFoe(2,-198.);
            AOrcenFighter* Above = FightView.Above.Get();
            AOrcenFighter* Below = FightView.Below.Get();
            const bool bReachable = CanHitOnLadder(Above) && CanHitOnLadder(Below) && LadderTarget() &&
                Above->CanHitOnLadder(this) && Below->CanHitOnLadder(this);
            Expect(bReachable,TEXT("reachable ladder opponents bracket the stationary grip"));
            if (bReachable)
            {
                Above->BeginLadderAttack();
                Below->BeginLadderAttack();
                Above->AdvanceLadderFight(.20f);
                Below->AdvanceLadderFight(.20f);
            }
            Expect(bReachable && Above->LadderAttackDirection()<0 && Below->LadderAttackDirection()>0,
                TEXT("both opponents begin real attack windups toward the player"));
            Next(EConfined::LadderFightView);
            break;
        }
        case EConfined::LadderFightView:
        {
            const double Shift = FVector::Dist(Eye,FightView.Eye);
            const double Steer = (Aim-FightView.Aim).GetNormalized().GetManhattanDistance(FRotator::ZeroRotator);
            FightView.MaxShift = FMath::Max(FightView.MaxShift,Shift);
            FightView.MaxSteer = FMath::Max(FightView.MaxSteer,Steer);
            FightView.bStable &= Pos.Equals(FightView.Pawn,.2) && IsOnLadder() && !LadderExit &&
                FMath::IsNearlyEqual(LadderPhase,FightView.Phase,.001f) && GetActorRotation().Equals(FightView.Facing,.1) &&
                PC->GetControlRotation().Equals(FightView.Control,.1) && ClearCamera() && VisibleBody();
            if (Age < .32f) break;

            int32 Width = 0, Height = 0;
            PC->GetViewportSize(Width,Height);
            FCollisionQueryParams FramingQuery = Query;
            if (FightView.Above.IsValid()) FramingQuery.AddIgnoredActor(FightView.Above.Get());
            if (FightView.Below.IsValid()) FramingQuery.AddIgnoredActor(FightView.Below.Get());
            const bool bHasViewport = Width > 0 && Height > 0;
            const double Frustum = FMath::Tan(FMath::DegreesToRadians(PC->PlayerCameraManager->GetFOVAngle()*.5));
            const auto Project = [&](FVector Point,FVector2D& Screen)
            {
                if (bHasViewport)
                {
                    if (!PC->ProjectWorldLocationToScreen(Point,Screen,true)) return false;
                    Screen = FVector2D(Screen.X/Width,Screen.Y/Height);
                }
                else
                {
                    const FVector Local = Aim.UnrotateVector(Point-Eye);
                    if (Local.X <= 0.) return false;
                    // NullRHI has no viewport. Use a 16:9 frustum with the live horizontal FOV.
                    const double HalfWidth = Local.X*Frustum;
                    Screen = FVector2D(.5+.5*Local.Y/HalfWidth,.5-.5*Local.Z*(16./9.)/HalfWidth);
                }
                return Screen.X>=0. && Screen.X<=1. && Screen.Y>=0. && Screen.Y<=1.;
            };
            const auto LogFraming = [&](const TCHAR* Label,const AOrcenFighter* Fighter)
            {
                if (!Fighter) return false;
                const auto* FighterBody = Fighter->FindComponentByClass<UPoseableMeshComponent>();
                const FVector At = Fighter->GetActorLocation();
                const FVector Chest = FighterBody && FighterBody->DoesSocketExist(TEXT("spine_03")) ?
                    FighterBody->GetSocketLocation(TEXT("spine_03")) : At+FVector(0.,0.,35.);
                const FVector Head = FighterBody && FighterBody->DoesSocketExist(TEXT("head")) ?
                    FighterBody->GetSocketLocation(TEXT("head")) : At+FVector(0.,0.,60.);
                FVector2D ChestScreen(-1.,-1.), HeadScreen(-1.,-1.);
                const bool bChestInFrame = Project(Chest,ChestScreen), bHeadInFrame = Project(Head,HeadScreen);
                const bool bChestClear = !World->LineTraceTestByChannel(Eye,Chest,ECC_Visibility,FramingQuery);
                UE_LOG(LogTemp,Display,TEXT("Ladder framing %s distance %.1f cm, chest UV %s in frame %d clear %d, head UV %s in frame %d"),
                    Label,FVector::Dist(Eye,Chest),*ChestScreen.ToString(),bChestInFrame,bChestClear,*HeadScreen.ToString(),bHeadInFrame);
                return bChestInFrame && bChestClear;
            };
            const bool bUpperFramed = LogFraming(TEXT("upper"),FightView.Above.Get());
            LogFraming(TEXT("player"),this);
            const bool bLowerFramed = LogFraming(TEXT("lower"),FightView.Below.Get());
            UE_LOG(LogTemp,Display,TEXT("Ladder framing viewport %dx%d, eye offset %s, aim %s, largest combat shift %.2f cm / %.2f deg"),
                Width,Height,*(Eye-Pos).ToString(),*Aim.ToString(),FightView.MaxShift,FightView.MaxSteer);
            Expect(FightView.bStable && FightView.MaxShift < 1. && FightView.MaxSteer < .15,
                TEXT("reachable opponents and their windups do not shift the settled camera, aim, or grip"));
            Expect(bUpperFramed && bLowerFramed,
                TEXT("the settled default ladder view frames both opponents' torsos with clear sight"));
            Capture(TEXT("ladder-combat"));
            Next(EConfined::Done);
            break;
        }
        case EConfined::Done:
            if (Age < .15f) break;
            Finish();
            break;
        }
        return;
    }

    const double FullStep = 78. * GetWorld()->GetDeltaSeconds();
    if (Frame >= 5 && Frame <= 220)
    {
        bInBounds &= Pitch >= -40.01 && Pitch <= 15.01 && VisiblePitch >= -40.01 && VisiblePitch <= 15.01;
        if (LastPitch > 9. && Pitch < 14.99 && Pitch > LastPitch && Pitch - LastPitch < FullStep * .95)
            bEased = true;
        if (LastPitch >= 14.99 && FMath::Abs(Pitch - LastPitch + FullStep) < .02) bReversed = true;
    }
    // Axis samples are consumed on the next input tick. Always recenter after
    // a held sample so headless tests behave like a connected device.
    float Stick = Frame >= 5 && Frame <= 85 ? 1.f : Frame >= 86 && Frame <= 220 ? -1.f : 0.f;
    float Mouse = 0.f;
    switch (Frame)
    {
    case 4:
        Expect(FMath::Abs(VisiblePitch + 13.) < .02, TEXT("initial framing"));
        break;
    case 10:
        Expect(VisiblePitch > -13. && FMath::Abs(Pitch - LastPitch - FullStep) < .02, TEXT("stick up looks up"));
        break;
    case 75:
        CheckStop(15.);
        Expect(bEased, TEXT("stick eases near the upper stop"));
        break;
    case 210:
        CheckStop(-40.);
        Expect(bReversed, TEXT("stick reverses immediately at full speed"));
        Expect(bInBounds, TEXT("sustained stick input stays within limits"));
        break;
    case 226:
        PC->SetControlRotation(FRotator::ZeroRotator);
        break;
    case 229:
        Mouse = 20.f;
        break;
    case 232:
        MouseStep = Pitch;
        Expect(VisiblePitch > 0. && Pitch < 15., TEXT("mouse up looks up"));
        T.bInvertGamepadY = true;
        Mouse = 20.f;
        break;
    case 235:
        Expect(FMath::Abs(Pitch - 2. * MouseStep) < .02, TEXT("stick inversion leaves mouse unchanged"));
        T.bInvertMouseY = true;
        Mouse = 20.f;
        break;
    case 238:
        Expect(FMath::Abs(Pitch - MouseStep) < .02, TEXT("mouse inversion reverses pitch"));
        Stick = 1.f;
        break;
    case 241:
        InvertedPitch = Pitch;
        Expect(Pitch < MouseStep, TEXT("inverted stick up looks down"));
        T.bInvertGamepadY = false;
        Stick = 1.f;
        break;
    case 244:
        Expect(FMath::Abs(Pitch - InvertedPitch - FullStep) < .02, TEXT("mouse inversion leaves stick unchanged"));
        T.VerticalSensitivity *= .5f;
        Mouse = 20.f;
        break;
    case 247:
        Expect(FMath::Abs(Pitch - MouseStep * .5) < .02, TEXT("live vertical sensitivity scales mouse"));
        T.VerticalSensitivity *= 2.f;
        T.LookUpLimit = 8.f;
        T.LookDownLimit = 25.f;
        Mouse = -1200.f;
        Send(EKeys::MouseX, 20.f);
        break;
    case 250:
        Expect(FMath::Abs(VisiblePitch - 8.) < .02 && PC->GetControlRotation().Yaw > 0.,
            TEXT("large upward mouse delta respects tighter limit and preserves yaw"));
        Mouse = 2200.f;
        break;
    case 253:
        Expect(FMath::Abs(VisiblePitch + 25.) < .02, TEXT("large downward mouse delta respects tighter limit"));
        CameraKick = -1.8f;
        break;
    case 255:
        Expect(VisiblePitch >= -25.01, TEXT("impact kick stays inside the limit"));
        CameraKick = 0.f;
        T.bInvertMouseY = false;
        T.LookUpLimit = 15.f;
        T.LookDownLimit = 40.f;
        PC->SetControlRotation(FRotator(8., 0., 0.));
        break;
    case 258:
        Send(EKeys::Gamepad_LeftTrigger, 1.f, IE_Pressed);
        break;
    case 259:
        Send(EKeys::Gamepad_LeftTrigger, 0.f, IE_Released);
        break;
    case 338:
    {
        // The same 37 samples turn past 180 degrees at 30 Hz.
        const double ExpectedYaw = 37. * 165. * GetWorld()->GetDeltaSeconds() * T.CameraSensitivity;
        FreeYaw=FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Yaw);
        Expect(FMath::Abs(FRotator::NormalizeAxis(FreeYaw-ExpectedYaw))<.05 && FMath::Abs(VisiblePitch-15.)<.05,
            TEXT("right stick freely pans and tilts away from a visible guard after LT"));
        break;
    }
    case 348:
        Expect(FMath::Abs(FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Yaw-FreeYaw))<.05 &&
            FMath::Abs(VisiblePitch-15.)<.05,TEXT("releasing the stick holds framing without camera recentering"));
        // Back against the west gallery parapet, looking down the walkway's width.
        SetActorLocationAndRotation({-2043.1,-953.,518.15},FRotator(0.,180.,0.));
        PC->SetControlRotation(FRotator(-13.,180.,0.));
        break;
    case 363:
        CheckStop(-13.,TEXT("default camera clears the gallery rail behind the player"));
        PC->SetControlRotation(FRotator(0.,180.,0.));
        break;
    case 378:
        CheckStop(0.,TEXT("level camera clears the gallery rail behind the player"));
        break;
    default: break;
    }
    LastPitch = Pitch;
    if (Frame >= 264 && Frame <= 325) Stick = 1.f;
    if (Frame >= 264) Send(EKeys::Gamepad_RightX,Frame<=300 ? 1.f : 0.f);
    Send(EKeys::Gamepad_RightY, Stick);
    Send(EKeys::MouseY, Mouse);
}
#endif
