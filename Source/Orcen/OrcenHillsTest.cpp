#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenHills.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVisuals.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AOrcenFighter::RunHillsTest()
{
    struct FWalk
    {
        const TCHAR* Label;
        const TCHAR* Screenshot;
        FVector Start, Crest, End;
        double CrestHeight, MinimumSlope;
        bool bCrouch;
    };
    static const FWalk Walks[] = {
        {TEXT("west knoll"), TEXT("WestKnoll.png"), {-1950.,0.,0.}, {-1000.,0.,0.}, {-220.,0.,0.}, 125., 14., false},
        {TEXT("north hill"), TEXT("NorthHill.png"), {0.,760.,0.}, {760.,760.,0.}, {1700.,760.,0.}, 315., 29., false},
        {TEXT("south ridge"), TEXT("SouthRidge.png"), {1520.,-760.,0.}, {720.,-760.,0.}, {0.,-760.,0.}, 220., 22., true}
    };
    struct FWalkStats
    {
        FVector Previous;
        double Peak = 0., Uphill = 0., Downhill = 0., Air = 0., Stalled = 0.;
        bool bSmooth = true, bPrompt = false;
    };
    static FWalkStats Stats;
    struct FCrestView
    {
        double Reach = -1., Closest = DBL_MAX, MaxExtension = 0., Turn = 0.;
        bool bSafe = true, bFreeAim = true, bSmooth = true, bTerrainInPath = false;
    };
    static FCrestView CrestView;
    static int32 Failures = 0, WalkIndex = 0;
    static double Started = -1.;
    static bool bInitialized = false, bFinished = false;
    static const bool bScreenshots = FParse::Param(FCommandLine::Get(),TEXT("OrcenHillsScreenshots"));
    static const bool bOverview = FParse::Param(FCommandLine::Get(),TEXT("OrcenOverview"));
    static const bool bScreenshotDebug = bScreenshots && FParse::Param(FCommandLine::Get(),TEXT("OrcenSearchDebug"));
    static int32 SpawnFrames = 0, CrestFrames = 0;
    static bool bCrestCaptured = false;

    auto* World = GetWorld();
    const double Now = World->GetTimeSeconds();
    const float Dt = World->GetDeltaSeconds();
    if (bFinished || Now < .25) return;

    auto Check = [](bool bPass, const TCHAR* Message)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_HILLS_TEST %s %s"),bPass ? TEXT("ok") : TEXT("FAIL"),Message);
    };
    auto Finish = []()
    {
        bFinished = true;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_HILLS_TEST %s (%d failures)"),Failures ? TEXT("FAIL") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    auto Capture = [](const TCHAR* Name)
    {
        const FString Directory = FPaths::ProjectSavedDir()/TEXT("Screenshots/OrcenHills");
        IFileManager::Get().MakeDirectory(*Directory,true);
        FScreenshotRequest::RequestScreenshot(Directory/Name,false,false);
    };
    auto* PC = CastChecked<APlayerController>(GetController());
    if (bScreenshots && SpawnFrames<32)
    {
        if (bScreenshotDebug && SpawnFrames==0)
        {
            OrcenTuning().bDebugOverlays = true;
            OrcenTuning().bVisionCones = true;
            if (auto* HUD = PC->GetHUD()) HUD->bShowHUD = true;
        }
        if (++SpawnFrames==30) Capture(bOverview ? TEXT("Overview.png") : TEXT("Spawn.png"));
        return;
    }
    auto Drive = [PC](float Forward, float Side=0.f)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,Forward,1));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftX,IE_Axis,Side,1));
    };
    auto RawAxis = [PC](FKey Key, float Value)
    {
        FInputAxisProperties Properties;
        if (FMath::IsNearlyZero(Value) || !PC->PlayerInput->GetAxisProperties(Key,Properties)) return Value;
        const float Magnitude=FMath::Pow(FMath::Abs(Value)/Properties.Sensitivity,1.f/Properties.Exponent);
        return FMath::Sign(Value)*(Properties.bInvert ? -1.f : 1.f)*
            FMath::Lerp(Properties.DeadZone,1.f,FMath::Min(1.f,Magnitude));
    };
    auto Place = [](AOrcenFighter* Pawn, FVector At)
    {
        Pawn->ConsumeMovementInputVector();
        Pawn->GetCharacterMovement()->StopMovementImmediately();
        Pawn->SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
        Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    };
    auto OnSurface = [](FVector Point)
    {
        Point.Z = OrcenHills::Height(Point)+OrcenGallery::GalleryStandOffset;
        return Point;
    };

    if (!bInitialized)
    {
        bInitialized = true;
        Check(OrcenHills::Enabled(),TEXT("loads the hill scene"));
        if (!OrcenHills::Enabled()) { Finish(); return; }

        const FVector Start = GetActorLocation();
        Check(FVector::Dist2D(Start,Walks[0].Start)<30. &&
            FMath::Abs(Start.Z-OnSurface(Start).Z)<8. && GetActorForwardVector().X>.8,
            TEXT("the player starts on the west lane facing the first hill"));
        AOrcenFighter* Sentry = nullptr;
        int32 RosterMask = 0, GuardCount = 0;
        bool bGroundedPatrols = true;
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        {
            if (!It->Kind) continue;
            ++GuardCount;
            const bool bExpectedGuard = It->IsGuard() && It->IsAlive() &&
                It->GuardId>=1 && It->GuardId<=3 && It->Kind==It->GuardId;
            if (bExpectedGuard) RosterMask |= 1 << (It->GuardId-1);
            if (It->GuardId==1) Sentry = *It;
            const double HomeError = It->Home.Z-OnSurface(It->Home).Z;
            const double EndError = It->PatrolEnd.Z-OnSurface(It->PatrolEnd).Z;
            const double PatrolLength = FVector::Dist2D(It->Home,It->PatrolEnd);
            const double Relief = OrcenHills::Height(It->PatrolEnd)-OrcenHills::Height(It->Home);
            const bool bSettled = It->GetCharacterMovement()->IsMovingOnGround();
            const bool bValidPatrol = FMath::Abs(HomeError)<1. && FMath::Abs(EndError)<1. &&
                PatrolLength>300. && FMath::Abs(Relief)>25. && bSettled;
            bGroundedPatrols &= bValidPatrol;
            if (!bExpectedGuard || !bValidPatrol)
                UE_LOG(LogTemp,Display,TEXT("Hill guard %d kind %d at %s settled=%d, home %s offset %.2f, end %s offset %.2f, patrol %.1f, relief %.1f"),
                    It->GuardId,It->Kind,*It->GetActorLocation().ToString(),bSettled,*It->Home.ToString(),HomeError,
                    *It->PatrolEnd.ToString(),EndError,PatrolLength,Relief);
            It->SetActorTickEnabled(false);
        }
        if (GuardCount!=3 || RosterMask!=7)
            UE_LOG(LogTemp,Display,TEXT("Hill roster has %d NPCs and expected ID mask %d"),GuardCount,RosterMask);
        Check(GuardCount==3 && RosterMask==7 && bGroundedPatrols,
            TEXT("sentry, acolyte, and heavy start grounded with patrol endpoints projected onto the terrain"));

        const auto Query = OrcenCoverage::SightQuery(World);
        auto FloorHit = [&](FVector Point, FHitResult& Hit)
        {
            return World->LineTraceSingleByChannel(Hit,Point+FVector(0.,0.,500.),Point-FVector(0.,0.,20.),
                ECC_Visibility,Query);
        };
        bool bProfile = true;
        for (const FWalk& Walk : Walks)
        {
            FHitResult Summit, Slope, Lane;
            const FVector Flank = FMath::Lerp(Walk.Crest,Walk.End,.42);
            const double FlankHeight = OrcenHills::Height(Flank);
            const bool bCollisionMatches = FloorHit(Walk.Crest,Summit) && FloorHit(Flank,Slope) && FloorHit(Walk.End,Lane) &&
                FMath::IsNearlyEqual(Summit.ImpactPoint.Z,Walk.CrestHeight,2.) &&
                FMath::IsNearlyEqual(Slope.ImpactPoint.Z,FlankHeight,1.) &&
                Slope.ImpactPoint.Z>30. && Slope.ImpactPoint.Z<Walk.CrestHeight-30. &&
                Slope.ImpactNormal.Z>.70 && Slope.ImpactNormal.Z<.98 && FMath::Abs(Lane.ImpactPoint.Z)<2.;
            bProfile &= bCollisionMatches;
            if (!bCollisionMatches)
                UE_LOG(LogTemp,Display,TEXT("Hill profile %s has summit %.2f (expected %.2f), flank %s hits %.2f (height %.2f, normal Z %.3f), lane %.2f"),
                    Walk.Label,Summit.ImpactPoint.Z,Walk.CrestHeight,*Flank.ToString(),Slope.ImpactPoint.Z,
                    FlankHeight,Slope.ImpactNormal.Z,Lane.ImpactPoint.Z);
        }
        Check(bProfile,TEXT("collision has three distinct summit heights, sloped flanks, and flat lanes"));

        auto* Visuals = FindComponentByClass<UOrcenVisuals>();
        if (Sentry && Visuals)
        {
            auto FacePlayer = [this,Sentry]()
            {
                Sentry->SetActorRotation((GetActorLocation()-Sentry->GetActorLocation()).GetSafeNormal2D().Rotation());
            };
            Place(Sentry,OnSurface({-1650.,0.,0.}));
            Place(this,OnSurface({-350.,0.,0.}));
            FacePlayer();
            const auto OverKnoll = Sentry->SensePlayer(this);
            Check(OverKnoll.SightRate>0.f && OverKnoll.bClear,
                TEXT("sentry sees a standing player across the low west knoll from the opposite level lane"));

            Place(Sentry,OnSurface({0.,760.,0.}));
            Place(this,OnSurface({1490.,760.,0.}));
            FacePlayer();
            const auto AcrossCrest = Sentry->SensePlayer(this);
            FHitResult Obstruction;
            const bool bHitHill = World->LineTraceSingleByChannel(Obstruction,Sentry->GetActorLocation()+FVector(0.,0.,50.),
                GetActorLocation()+FVector(0.,0.,78.),ECC_Visibility,Query) && Obstruction.ImpactPoint.Z>125. &&
                Obstruction.GetComponent() && Obstruction.GetComponent()->ComponentHasTag(TEXT("OrcenHillTerrain"));
            Place(this,OnSurface({760.,760.,0.}));
            FacePlayer();
            Check(AcrossCrest.SightRate>0.f && !AcrossCrest.IsVisible() && bHitHill && Sentry->SensePlayer(this).IsVisible(),
                TEXT("high hill masks the far side inside the sight cone and exposes the player at the crest"));

            // Sample the far flank where the south ridge intersects a lower silhouette.
            Place(Sentry,OnSurface({720.,-1410.,0.}));
            bool bCrouchConceals = false;
            for (double Y=-300.; Y>=-520. && !bCrouchConceals; Y-=10.)
            {
                Place(this,OnSurface({720.,Y,0.}));
                SetActorRotation(FRotator(0.,90.,0.));
                FacePlayer();
                SetCrouchedStance(false);
                Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
                const bool bStandingVisible = Sentry->SensePlayer(this).IsVisible();
                SetCrouchedStance(true);
                Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
                FVector Chest, Head;
                bCrouchConceals = bStandingVisible && Visuals->LowPose(Chest,Head) &&
                    !Sentry->SensePlayer(this).IsVisible();
            }
            Check(bCrouchConceals,TEXT("the south ridge can hide the animated crouch while exposing standing at the same spot"));
        }
        else Check(false,TEXT("has sentry and player poses for sightline checks"));

        Place(this,OnSurface(OrcenGallery::LadderFoot()));
        FOrcenClimb Plan;
        Check(!FindClimb(FVector(-1.,0.,0.),Plan),TEXT("the former ladder location has no traversal prompt"));
        SetCrouchedStance(false);
        Place(this,Start);
        int32 ParkingSlot = 0;
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
            if (It->Kind) Place(*It,OnSurface({-500.+200.*ParkingSlot++, -1580.,0.}));
    }

    if (WalkIndex==UE_ARRAY_COUNT(Walks))
    {
        const TOptional<bool> Search = RunHillSearchChecks(Dt);
        if (Search.IsSet())
        {
            Check(Search.GetValue(),TEXT("guard search uses terrain occlusion and crosses the hill"));
            Finish();
        }
        return;
    }

    const FWalk& Walk = Walks[WalkIndex];
    const double Sign = FMath::Sign(Walk.End.X-Walk.Start.X);
    const bool bCrestCamera = WalkIndex==1 && !bScreenshots && !bOverview;
    if (Started<0.)
    {
        if (WalkIndex>0) Place(this,OnSurface(Walk.Start));
        SetCrouchedStance(Walk.bCrouch);
        PC->SetControlRotation(FRotator(bCrestCamera ? 8. : -13., Sign>0. ? 0. : 180., 0.));
        Stats = {};
        bCrestCaptured = false;
        Stats.Previous = GetActorLocation();
        Started = Now;
        Drive(1.f);
        return;
    }

    const FVector Pos = GetActorLocation();
    const FVector Step = Pos-Stats.Previous;
    Stats.Previous = Pos;
    if (CrestFrames>0)
    {
        Started += Dt;
        if (CrestFrames==3) Capture(Walk.Screenshot);
        if (--CrestFrames==0) Drive(1.f);
        return;
    }
    if (bScreenshots && !bOverview && !bCrestCaptured && FMath::Abs(Pos.X-Walk.Crest.X)<35.)
    {
        bCrestCaptured = true;
        CrestFrames = 32;
        Drive(0.f);
        return;
    }
    const auto* Move = GetCharacterMovement();
    const bool bGrounded = Move->IsMovingOnGround();
    Stats.Air = bGrounded ? 0. : Stats.Air+Dt;
    Stats.Stalled = Step.X*Sign>15.*Dt ? 0. : Stats.Stalled+Dt;
    Stats.Peak = FMath::Max(Stats.Peak,Pos.Z-GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if (bGrounded && Move->CurrentFloor.IsWalkableFloor())
    {
        const FVector Normal = Move->CurrentFloor.HitResult.ImpactNormal;
        if (Normal.Z>0.)
        {
            const double Grade = FMath::RadiansToDegrees(FMath::Atan(-Sign*Normal.X/Normal.Z));
            Stats.Uphill = FMath::Max(Stats.Uphill,Grade);
            Stats.Downhill = FMath::Max(Stats.Downhill,-Grade);
        }
    }
    const double HeightError = Pos.Z-OnSurface(Pos).Z;
    const bool bSmoothStep = Stats.Air<.15 && Stats.Stalled<.35 && Step.X*Sign>=-.5 &&
        Step.Size2D()<=Move->MaxWalkSpeed*Dt+7. && FMath::Abs(Step.Z)<=Move->MaxWalkSpeed*Dt+9. &&
        FMath::Abs(HeightError)<23. && FMath::Abs(Pos.Y-Walk.Start.Y)<30.;
    if (Stats.bSmooth && !bSmoothStep)
        UE_LOG(LogTemp,Display,TEXT("Hill walk %s first discontinuity at %s, delta %s, dt %.4f, speed cap %.0f, air %.3f, stall %.3f, surface Z error %.2f"),
            Walk.Label,*Pos.ToString(),*Step.ToString(),Dt,Move->MaxWalkSpeed,Stats.Air,Stats.Stalled,HeightError);
    Stats.bSmooth &= bSmoothStep;
    Stats.bPrompt |= CanClimb() || IsClimbing();
    if (bCrestCamera && Now-Started>.15)
    {
        const FVector Pivot=Boom->GetComponentLocation()+Boom->TargetOffset;
        const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
        const FRotator Aim=PC->GetControlRotation(), Visible=PC->PlayerCameraManager->GetCameraRotation();
        const FRotator AimError=(Visible-Aim).GetNormalized();
        const FCollisionQueryParams CameraQuery(SCENE_QUERY_STAT(OrcenHillCrestCamera),false,this);
        const auto Probe=FCollisionShape::MakeSphere(FMath::Max(1.f,Boom->ProbeSize-1.f));
        const FVector Nominal=Pivot-Aim.Vector()*OrcenTuning().CameraDistance+Aim.RotateVector(Boom->SocketOffset);
        FHitResult Obstruction;
        CrestView.bTerrainInPath |= World->SweepSingleByChannel(Obstruction,Pivot,Nominal,FQuat::Identity,
            Boom->ProbeChannel,Probe,CameraQuery) && Obstruction.GetComponent() &&
            Obstruction.GetComponent()->ComponentHasTag(TEXT("OrcenHillTerrain"));
        CrestView.bSafe &= !World->OverlapBlockingTestByChannel(Eye,FQuat::Identity,Boom->ProbeChannel,Probe,CameraQuery) &&
            !World->LineTraceTestByChannel(CameraFollow.Pivot,Eye,Boom->ProbeChannel,CameraQuery);
        CrestView.bFreeAim &= FMath::Abs(AimError.Yaw)<1.+90.*Dt && FMath::Abs(AimError.Pitch)<.5;
        CrestView.Turn=FMath::Max(CrestView.Turn,FMath::Abs(FRotator::NormalizeAxis(Visible.Yaw)));
        const double Reach=FVector::Dist(Eye,CameraFollow.Pivot);
        if (CrestView.Reach>=0.)
        {
            const double Growth=Reach-CrestView.Reach;
            CrestView.MaxExtension=FMath::Max(CrestView.MaxExtension,Growth);
            CrestView.bSmooth &= Growth<6.+1100.*Dt;
        }
        CrestView.Reach=Reach;
        CrestView.Closest=FMath::Min(CrestView.Closest,Reach);
    }
    const bool bReached = (Pos.X-Walk.End.X)*Sign>=0.;
    if (!bReached && Now-Started<14.)
    {
        if (bCrestCamera)
        {
            const double Across=Pos.X-Walk.Crest.X;
            const float Turn=FMath::Abs(Across)<145. ? (Across<0. ? .45f : -.45f) : 0.f;
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightX,IE_Axis,Turn,1));
            const double Yaw=FMath::DegreesToRadians(PC->GetControlRotation().Yaw);
            // Feed the raw stick values that Unreal maps to the desired world heading.
            Drive(RawAxis(EKeys::Gamepad_LeftY,FMath::Cos(Yaw)),RawAxis(EKeys::Gamepad_LeftX,-FMath::Sin(Yaw)));
        }
        else Drive(1.f);
        return;
    }

    Drive(0.f);
    if (bCrestCamera)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightX,IE_Axis,0.f,1));
        UE_LOG(LogTemp,Display,TEXT("Hill crest camera yaw %.1f deg, closest %.1f, recovered %.1f cm, largest extension %.1f cm/sample"),
            CrestView.Turn,CrestView.Closest,CrestView.Reach,CrestView.MaxExtension);
        Check(CrestView.bSafe && CrestView.bFreeAim && CrestView.bSmooth && CrestView.bTerrainInPath &&
            CrestView.Turn>12. && CrestView.Reach>OrcenTuning().CameraDistance*.85 && CrestView.Reach>CrestView.Closest+40.,
            TEXT("crest and descent keep aim responsive and restore a clear follow view after terrain obstruction"));
    }
    const bool bSmoothWalk = bReached && bGrounded && Stats.bSmooth && !Stats.bPrompt &&
        bCrouchedStance==Walk.bCrouch && FMath::Abs(Pos.Z-OnSurface(Walk.End).Z)<6. &&
        FMath::IsNearlyEqual(Stats.Peak,Walk.CrestHeight,9.) &&
        Stats.Uphill>=Walk.MinimumSlope && Stats.Downhill>=Walk.MinimumSlope;
    UE_LOG(LogTemp,Display,TEXT("Hill walk %s: %.2fs at %s, crest %.1f, grades %.1f/%.1f, smooth=%d prompt=%d"),
        Walk.Label,Now-Started,*Pos.ToString(),Stats.Peak,Stats.Uphill,Stats.Downhill,Stats.bSmooth,Stats.bPrompt);
    const FString Message = FString::Printf(TEXT("player %s continuously over the %s and back to level ground without a climb"),
        Walk.bCrouch ? TEXT("crouch-walks") : TEXT("walks"),Walk.Label);
    Check(bSmoothWalk,*Message);
    ++WalkIndex;
    Started = -1.;
    SetCrouchedStance(false);
}
#endif
