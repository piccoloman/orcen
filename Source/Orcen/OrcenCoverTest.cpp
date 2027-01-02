#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVisuals.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputKeyEventArgs.h"

// Drive low-cover movement, combat and route selection with normal player input.
// Stage the starts, the desk's sight lines and the tunnel investigation.
void AOrcenFighter::RunLowCoverTest()
{
    enum class ETrial
    {
        Setup, StandAtDesk, EnterDesk, InDesk, DeskPursuit, LeaveDesk,
        StandAtTunnel, EnterTunnel, InTunnel, ExitEast, StandEast, ReturnToTunnel,
        ExitWest, StandWest, SetTunnelFight, TunnelPursuit, TunnelKnife, ChaseOut, RouteThrough, RouteAround,
        DeskPanelAttack, DeskAmbush, TunnelAmbush, TunnelStandDenied, TunnelAmbushExit, TunnelStandClear,
        DeskSearch
    };
    static ETrial Trial = ETrial::Setup;
    static float Started = 0.f;
    static int32 Failures = 0;
    static int32 InputIndex = 0;
    static bool bClearStride = true;
    static bool bKeptCrouching = true;
    static bool bSawKnifeWindup = false;
    static bool bGuardEnteredTunnel = false;
    static bool bGuardDucked = false;
    static bool bSawLowHold = false;
    static bool bSawAmbushApproach = false;
    static double GuardLateralTravel = 0.;
    static float OriginalCrouchSpeed = 0.f;
    static TWeakObjectPtr<AOrcenFighter> Observer, Follower;
    struct FTunnelView
    {
        FVector Eye, Pawn;
        FRotator View;
        uint8 Crossings = 0;
        double LargestInsideShift = 0.;
        double ShortestFollow = DBL_MAX;
        bool bSampled = false, bClear = true, bStableInside = true;
        bool bRoomEastbound = false, bRoomWestbound = false;
    };
    static FTunnelView TunnelView;
    const FVector WestMouth(-1990.,1160.,98.15), EastMouth(-1300.,1160.,98.15);
    const FVector DeskCell(-1960.,-880.,98.), DeskApproach(-2108.,-765.,98.15);
    const FVector DeskEntryStart(-2150.,-880.,98.15);
    constexpr double TunnelEdges[] = {-1815.,-1485.};
    constexpr float InvestigationSpeed = 210.f, SlowCrouch = 60.f;

    UWorld* World = GetWorld();
    const float Time = World->GetTimeSeconds();
    if (Time < .25f) return;
    const float Age = Time - Started;
    const FVector Pos = GetActorLocation();
    const float Sneak = OrcenTuning().CrouchSpeed;
    APlayerController* PC = CastChecked<APlayerController>(GetController());
    auto Send = [PC](const FKey& Key, EInputEvent Event)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Event == IE_Pressed ? 1.f : 0.f, 1));
    };
    auto Tap = [&](const FKey& Key) { Send(Key,IE_Pressed); Send(Key,IE_Released); };
    auto Check = [](bool bGood, const TCHAR* Label)
    {
        if (!bGood) ++Failures;
        UE_LOG(LogTemp, Display, TEXT("ORCEN_LOWCOVER_TEST %s %s"), bGood ? TEXT("ok") : TEXT("FAIL"), Label);
    };
    auto Finish = []()
    {
        UE_LOG(LogTemp, Display, TEXT("ORCEN_LOWCOVER_TEST %s (%d failures)"),
            Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
    };
    auto Next = [Time](ETrial NextTrial)
    {
        Trial = NextTrial;
        Started = Time;
    };
    auto Place = [&](FVector Point, double Yaw = 0.)
    {
        PC->FlushPressedKeys();
        GetCharacterMovement()->StopMovementImmediately();
        ConsumeMovementInputVector();
        SetActorLocationAndRotation(Point,FRotator(0.,Yaw,0.),false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(FRotator(-13.,Yaw,0.));
    };
    auto PostGuard = [](AOrcenFighter& Guard, FVector Point, double Yaw)
    {
        Guard.LeaveSearch();
        Guard.SetAction(EOrcenAction::Idle);
        Guard.ConsumeMovementInputVector();
        Guard.GetCharacterMovement()->StopMovementImmediately();
        Guard.SetActorLocationAndRotation(Point,FRotator(0.,Yaw,0.));
        Guard.SetCrouchedStance(false);
        Guard.Home = Guard.PatrolEnd = Point;
        Guard.HomeFacing = Guard.GetActorRotation();
    };
    auto StartDeskEntry = [&]()
    {
        Observer->SetActorTickEnabled(false);
        PostGuard(*Observer,{-950.,0.,98.15},0.);
        Place(DeskEntryStart);
        Send(EKeys::W,IE_Pressed);
        Next(ETrial::StandAtDesk);
    };
    const bool bRouteTrial = Trial == ETrial::RouteThrough || Trial == ETrial::RouteAround;
    const float Timeout = bRouteTrial ? 12.f :
        (Trial == ETrial::DeskPursuit || Trial == ETrial::ChaseOut ? 7.f : 4.f);
    if (Age > Timeout && Trial != ETrial::Setup)
    {
        if (bRouteTrial) OrcenTuning().CrouchSpeed = OriginalCrouchSpeed;
        UE_LOG(LogTemp, Error, TEXT("Low cover trial %d timed out at %s"), int32(Trial), *Pos.ToString());
        if (Observer.IsValid())
            UE_LOG(LogTemp, Error, TEXT("Guard at %s with %s, HP %.1f, crouched %d, goal %s; player HP %.1f"),
                *Observer->GetActorLocation().ToString(), *Observer->ActionName(), Observer->HP,
                Observer->bCrouchedStance, *Observer->SearchDestination().ToString(), HP);
        Check(false, TEXT("the low-cover trial completed before timeout"));
        Finish();
        return;
    }

    const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
    const auto EyeProbe = FCollisionShape::MakeSphere(Boom->ProbeSize-1.f);
    const FVector EyeOffset = Eye-Pos;
    const FRotator CameraRotation = PC->PlayerCameraManager->GetCameraRotation();
    const FVector ViewForward = CameraRotation.Vector().GetSafeNormal2D();
    constexpr double FollowDistance = 70.;
    const double Behind = -EyeOffset.Dot(ViewForward);
    auto HasFollowRoom = [&]()
    {
        const FVector Pivot = Pos + FVector(0.,0.,OrcenCover::CrouchedEyeOffset);
        const FVector BehindPivot = Pivot - ViewForward*(FollowDistance+Boom->ProbeSize);
        return !World->SweepTestByChannel(Pivot,BehindPivot,FQuat::Identity,ECC_Camera,EyeProbe);
    };
    // Ignore the staged teleport into this trial. Then sample the actual
    // view continuously across both ends, including the reversals outside.
    if (Trial >= ETrial::StandAtTunnel && Trial <= ETrial::StandWest &&
        (Trial != ETrial::StandAtTunnel || Age >= .12f))
    {
        auto DeepInside = [&](FVector At)
        {
            return At.X >= TunnelEdges[0]+75. && At.X <= TunnelEdges[1]-75.;
        };
        const bool bOverlaps = World->OverlapBlockingTestByChannel(Eye,FQuat::Identity,ECC_Camera,EyeProbe);
        const bool bCrossesSolid = TunnelView.bSampled && !Eye.Equals(TunnelView.Eye,.01) &&
            World->SweepTestByChannel(TunnelView.Eye,Eye,FQuat::Identity,ECC_Camera,EyeProbe);
        if (TunnelView.bClear && (bOverlaps || bCrossesSolid))
            UE_LOG(LogTemp,Display,TEXT("Tunnel camera collision at %s from %s, player %s, overlaps %d swept %d"),
                *Eye.ToString(),*TunnelView.Eye.ToString(),*Pos.ToString(),bOverlaps,bCrossesSolid);
        TunnelView.bClear &= !bOverlaps && !bCrossesSolid;
        if (TunnelView.bSampled)
        {
            for (int32 I=0; I<UE_ARRAY_COUNT(TunnelEdges); ++I)
            {
                const bool bEast = Pos.X >= TunnelEdges[I];
                if (bEast != (TunnelView.Pawn.X >= TunnelEdges[I]))
                    TunnelView.Crossings |= uint8(1 << (2*I + (bEast ? 0 : 1)));
            }
            if (DeepInside(Pos) && DeepInside(TunnelView.Pawn))
            {
                const double Shift = FVector::Dist(EyeOffset,TunnelView.Eye-TunnelView.Pawn);
                const double Limit = 10. + 400.*World->GetDeltaSeconds();
                if (Shift > Limit && Shift > TunnelView.LargestInsideShift)
                    UE_LOG(LogTemp,Display,TEXT("Tunnel camera jump at %.3f s in trial %d: %.2f cm (limit %.2f); player %s -> %s; camera %s -> %s; view %s -> %s"),
                        Time,int32(Trial),Shift,Limit,*TunnelView.Pawn.ToString(),*Pos.ToString(),
                        *TunnelView.Eye.ToString(),*Eye.ToString(),*TunnelView.View.ToString(),*CameraRotation.ToString());
                TunnelView.LargestInsideShift = FMath::Max(TunnelView.LargestInsideShift,Shift);
                TunnelView.bStableInside &= Shift <= Limit;
            }
        }
        if (DeepInside(Pos) && bCrouchedStance && HasFollowRoom())
        {
            TunnelView.ShortestFollow = FMath::Min(TunnelView.ShortestFollow,Behind);
            TunnelView.bRoomEastbound |= GetVelocity().X > 80.;
            TunnelView.bRoomWestbound |= GetVelocity().X < -80.;
        }
        TunnelView.Eye = Eye;
        TunnelView.Pawn = Pos;
        TunnelView.View = CameraRotation;
        TunnelView.bSampled = true;
    }

    switch (Trial)
    {
    case ETrial::Setup:
    {
        AOrcenFighter* PassingSentry = nullptr;
        AOrcenFighter* FriendlyCaster = nullptr;
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        {
            if (It->GuardId == 1 || It->GuardId == 2)
            {
                (It->GuardId == 1 ? Observer : Follower) = *It;
                It->SetActorTickEnabled(false);
                It->GetCharacterMovement()->StopMovementImmediately();
            }
            else if (It->GuardId == 6)
            {
                PassingSentry = *It;
                It->SetActorTickEnabled(false);
            }
            else if (It->GuardId == 4)
            {
                FriendlyCaster = *It;
                It->SetActorTickEnabled(false);
            }
            else if (It->Kind) It->Destroy();
        }
        if (!Observer.IsValid() || !Follower.IsValid() || !PassingSentry || !FriendlyCaster)
        {
            Check(false,TEXT("the demo guards are available"));
            Finish();
            return;
        }
        // 13:44:37. The player stays crouched at the same point while
        // Sentry II passes the north panel, then looks through the opening.
        Place({-1946.393,-877.859,98.15},-161.3);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        SetCrouchedStance(true);
        auto* Visuals = FindComponentByClass<UOrcenVisuals>();
        Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
        FVector Chest, Head;
        if (IsUnderLowCover() && Visuals->LowPose(Chest,Head))
        {
            struct FPass
            {
                double Time;
                FVector Position, Velocity;
                double Yaw;
                bool bThroughOpening = false;
            };
            const FPass Pass[] = {
                {63.0343,{-1758.610,-660.118,98.15},{-222.499,75.626,0.},161.23},
                {63.1357,{-1781.166,-652.451,98.15},{-222.499,75.626,0.},161.23},
                {63.2356,{-1803.401,-644.893,98.15},{-222.499,75.626,0.},161.23},
                {65.0615,{-2130.122,-589.624,98.15},{72.133,-223.656,0.},-135.31},
                {65.5695,{-2098.484,-686.582,98.15},FVector::ZeroVector,-51.51,true}
            };
            const auto Params = OrcenCoverage::SightQuery(World);
            const FVector Crown = Head+FVector(0.,0.,10.);
            const auto HitsNorthPanel = [](const FHitResult& Hit)
            {
                return Hit.IsValidBlockingHit() && Hit.ImpactPoint.X >= -2010.5 && Hit.ImpactPoint.X <= -1881.5 &&
                    Hit.ImpactPoint.Y >= -818.5 && Hit.ImpactPoint.Y <= -807.5 &&
                    Hit.ImpactPoint.Z < OrcenCover::CrouchedClearance+3.;
            };
            const FOrcenTuning& VisionTuning = OrcenTuning();
            bool bPanelShielded = true;
            for (const FPass& Sample : Pass)
            {
                PostGuard(*PassingSentry,Sample.Position,Sample.Yaw);
                PassingSentry->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                PassingSentry->GetCharacterMovement()->Velocity = Sample.Velocity;
                PassingSentry->bSearching = PassingSentry->bFanningOut = true;
                PassingSentry->SearchRemaining = 4.f;
                const auto Perception = PassingSentry->SensePlayer(this);
                const FVector SentryEye = Sample.Position+FVector(0.,0.,50.);
                FHitResult ChestHit, CrownHit;
                const bool bChestBlocked = World->LineTraceSingleByChannel(ChestHit,SentryEye,Chest,ECC_Visibility,Params);
                const bool bCrownBlocked = World->LineTraceSingleByChannel(CrownHit,SentryEye,Crown,ECC_Visibility,Params);
                PassingSentry->UpdateEnemy(.1f,this);
                UE_LOG(LogTemp,Display,TEXT("Desk sight replay %.4f rate %.2f focused %d, chest %s, crown %s, awareness %.3f"),
                    Sample.Time,Perception.SightRate,Perception.bFocused,
                    bChestBlocked ? *ChestHit.ImpactPoint.ToString() : TEXT("clear"),
                    bCrownBlocked ? *CrownHit.ImpactPoint.ToString() : TEXT("clear"),PassingSentry->Awareness);
                if (Sample.bThroughOpening)
                {
                    Check(Perception.bFocused && Perception.bGlimpse && bChestBlocked && !bCrownBlocked &&
                        PassingSentry->Awareness > 0.f && PassingSentry->Awareness < 1.f && !PassingSentry->bHasContact,
                        TEXT("the player becomes a head-only sighting through the desk opening"));
                }
                else bPanelShielded &= FMath::IsNearlyEqual(Perception.SightRate,VisionTuning.PeripheralSightRate) &&
                    !Perception.bFocused && !Perception.IsVisible() && HitsNorthPanel(ChestHit) &&
                    HitsNorthPanel(CrownHit) && PassingSentry->Awareness == 0.f;
            }
            Check(bPanelShielded,TEXT("the north desk panel hides the player throughout the peripheral pass"));
        }
        else Check(false,TEXT("the captured crouched pose fits under the writing desk"));

        {
            // 15:05:42. Sentry II took four cuts without recognizing the
            // player or taking the open line around the desk's west corner.
            TGuardValue<float> NoCalls(OrcenTuning().AlertRadius,0.f);
            const FVector SentryPoint(-2042.036,-762.229,98.15);
            const FVector KnifePoint(-2000.524,-857.001,98.15), BehindPanel(-1946.,-857.001,98.15);
            constexpr double SentryYaw = -66.35, KnifeYaw = 93.54;
            const float HealthBeforeReplay = HP;
            const auto PlacePlayer = [&](FVector At)
            {
                Place(At,KnifeYaw);
                SetCrouchedStance(true);
                Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
            };
            PostGuard(*PassingSentry,SentryPoint,SentryYaw);
            PassingSentry->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            PassingSentry->HP = PassingSentry->MaxHP;
            PassingSentry->bRecognizedPlayer = false;
            PassingSentry->Awareness = 0.f;
            SetAction(EOrcenAction::Idle);
            PlacePlayer(KnifePoint);
            RecentAmbushTarget.Reset();
            Check(IsUnderLowCover() && !PassingSentry->IsUnderLowCover() &&
                PassingSentry->HasMeleePath(this) && GetDistanceTo(PassingSentry)<PassingSentry->Reach() &&
                !GetStealthTarget(),TEXT("the captured desk positions permit a normal cut across the open corner"));

            FriendlyCaster->BoltLocation = SentryPoint+FVector(-240.,0.,45.);
            FriendlyCaster->BoltVelocity = FVector(1000.,0.,0.);
            FriendlyCaster->BoltDamage = 8.f;
            FriendlyCaster->BoltTime = 1.f;
            FriendlyCaster->StepMagic(.30f);
            Check(FMath::IsNearlyEqual(PassingSentry->HP,PassingSentry->MaxHP-8.f) &&
                !PassingSentry->bRecognizedPlayer && !PassingSentry->bHasContact && !PassingSentry->bAlerted,
                TEXT("an actual friendly caster bolt wounds the sentry without identifying the player"));
            FriendlyCaster->Destroy();

            PostGuard(*PassingSentry,SentryPoint,SentryYaw);
            PassingSentry->HP = PassingSentry->MaxHP;
            PassingSentry->bRecognizedPlayer = false;
            PassingSentry->Awareness = 0.f;
            Attack();
            Advance(OrcenTuning().KnifeWindup+.025f,this);
            Check(PassingSentry->IsAlive() && FMath::IsNearlyEqual(PassingSentry->HP,PassingSentry->MaxHP-OrcenTuning().KnifeDamage) &&
                PassingSentry->bRecognizedPlayer && PassingSentry->Awareness==1.f && PassingSentry->bHasContact &&
                PassingSentry->LastSeenLocation().Equals(KnifePoint,.1) && IsUnderLowCover(),
                TEXT("a surviving sentry recognizes the actual knife hit before another perception tick"));

            PlacePlayer(BehindPanel);
            PassingSentry->Advance(.19f,this);
            PassingSentry->UpdateEnemy(.02f,this);
            Check(!PassingSentry->HasSight(this) && !PassingSentry->HasMeleePath(this) && PassingSentry->bRecognizedPlayer &&
                !PassingSentry->bHasContact && !PassingSentry->IsWindup() && PassingSentry->LastSeenLocation().Equals(KnifePoint,.1) &&
                HP==HealthBeforeReplay, TEXT("recognition does not track or attack the player through the desk panel"));

            PlacePlayer(KnifePoint);
            bool bBeganSwing = false, bStayedUnder = true;
            for (int32 I=0; I<50 && HP==HealthBeforeReplay; ++I)
            {
                PassingSentry->UpdateEnemy(.02f,this);
                bBeganSwing |= PassingSentry->IsWindup();
                PassingSentry->Advance(.02f,this);
                bStayedUnder &= bCrouchedStance && IsUnderLowCover();
            }
            UE_LOG(LogTemp,Display,TEXT("Desk retaliation guard %s position %s contact %d windup %d player HP %.1f -> %.1f"),
                *PassingSentry->ActionName(),*PassingSentry->GetActorLocation().ToString(),PassingSentry->bHasContact,
                bBeganSwing,HealthBeforeReplay,HP);
            Check(bBeganSwing && bStayedUnder && FMath::IsNearlyEqual(HP,HealthBeforeReplay-OrcenTuning().Enemies[0].Damage),
                TEXT("the sentry starts and lands a counterattack from open knife reach while the player stays beneath the desk"));
            HP = HealthBeforeReplay;
            SetAction(EOrcenAction::Idle);
            CameraKick = 0.f;
        }
        PassingSentry->Destroy();
        Place({2200.,1450.,98.15});
        SetCrouchedStance(false);

        // The captured guard stopped off-axis at the west opening. Give
        // the real coverage grid just one reachable dot beneath the desk.
        const FVector Rear(-1750.,-880.,98.15);
        PostGuard(*Observer,Rear,180.);
        Observer->Investigate(DeskCell);
        Observer->bFanningOut = true;
        Observer->SearchLimit = 340.f;
        Observer->SearchRemaining = 4.f;
        Observer->ResizeSearchCoverage();
        auto& Map = Observer->SearchCoverage;
        const int32 Missing = Map.Points.IndexOfByKey(DeskCell);
        Check(Missing != INDEX_NONE,TEXT("the writing desk has a walkable coverage cell beneath it"));
        if (Missing == INDEX_NONE)
        {
            StartDeskEntry();
            break;
        }
        for (int32& Cell : Map.Visible)
            if (Cell != OrcenCoverage::Blocked) Cell = Observer->GuardId;
        Map.Visible[Missing] = 0;

        const auto Sight = OrcenCoverage::SightQuery(World);
        Observer->RecordSearchCoverage(.12f);
        Check(!OrcenCoverage::OpenView(World,Rear,DeskCell,Sight) && !Observer->SearchCellSeen(DeskCell),
            TEXT("the rear panel hides the desk's last unseen search cell from a guard facing it"));
        Observer->SetActorLocationAndRotation(DeskApproach,FRotator(0.,90.,0.));
        Observer->RecordSearchCoverage(.12f);
        Check(OrcenCoverage::OpenView(World,DeskApproach,DeskCell,Sight) && !Observer->SearchCellSeen(DeskCell),
            TEXT("the off-axis opening has a clear ray but the guard must turn to see the cell"));

        Observer->SearchGoal = DeskApproach;
        Observer->SearchLeg = 0;
        Observer->SetActorTickEnabled(true);
        Next(ETrial::DeskSearch);
        break;
    }
    case ETrial::DeskSearch:
    {
        const bool bSeen = Observer->SearchCellSeen(DeskCell);
        if (!bSeen && Age < 1.5f) break;
        Check(bSeen && FVector::Dist2D(Observer->GetActorLocation(),DeskApproach) <= 90. &&
            OrcenCoverage::OpenView(World,Observer->GetActorLocation(),DeskCell,OrcenCoverage::SightQuery(World)),
            TEXT("live search clears the last desk cell with a turn or short adjustment at the opening"));
        StartDeskEntry();
        break;
    }
    case ETrial::StandAtDesk:
    {
        if (Age < .65f) break;
        const FVector UnderRoof(DeskCell.X,DeskEntryStart.Y,DeskEntryStart.Z);
        FHitResult Roof;
        const bool bRoofHit = World->SweepSingleByObjectType(Roof,DeskEntryStart,UnderRoof,FQuat::Identity,
            FCollisionObjectQueryParams(OrcenCover::LowRoof),GetCapsuleComponent()->GetCollisionShape());
        Check(bRoofHit && !Roof.bStartPenetrating && !bCrouchedStance &&
            FVector::Dist2D(Pos,Roof.Location) < 8. && FMath::Abs(GetVelocity().X) < 5.,
            TEXT("walking upright stops at the open side of the desk"));
        Tap(EKeys::C);
        Next(ETrial::EnterDesk);
        break;
    }
    case ETrial::EnterDesk:
        if (Pos.X < -1938.) break;
        Check(bCrouchedStance && IsUnderLowCover() && GetVelocity().X > Sneak * .8,
            TEXT("the player moves under the desk at ordinary crouch speed"));
        Send(EKeys::W,IE_Released);
        Next(ETrial::InDesk);
        break;
    case ETrial::InDesk:
        if (Age < .35f) break;
        for (const FVector& View : {FVector(-1750,-880,98.15), FVector(-1960,-1060,98.15), FVector(-1960,-700,98.15)})
        {
            Observer->SetActorLocationAndRotation(View, (Pos-View).GetSafeNormal2D().Rotation());
            Check(!Observer->HasSight(this) && !Observer->HasMeleePath(this),
                TEXT("a solid desk panel blocks sight and melee from a covered side"));
        }
        PostGuard(*Observer, {-2210,-880,98.15}, 0.);
        PostGuard(*Follower, {-2300,-930,98.15}, 0.);
        Check(Observer->HasSight(this),TEXT("a guard at the opening sees the crouched player"));
        Observer->SetActorTickEnabled(true);
        Follower->SetActorTickEnabled(true);
        Next(ETrial::DeskPursuit);
        break;
    case ETrial::DeskPursuit:
        if (HP == MaxHP) break;
        Check(Observer->LastSeenLocation().Equals(Pos,2.) && Observer->bCrouchedStance &&
            Observer->IsUnderLowCover() && Follower->bAlerted && bCrouchedStance && IsUnderLowCover(),
            TEXT("two guards pursue the stationary player and the lead ducks under the desk to land a hit"));
        Observer->SetActorTickEnabled(false);
        Observer->GetCharacterMovement()->StopMovementImmediately();
        Follower->SetActorTickEnabled(false);
        PostGuard(*Follower,{1700.,0.,98.15},0.);
        Observer->SetActorLocation({-1750,-880,98.15});
        SetAction(EOrcenAction::Idle);
        HP = MaxHP;
        Tap(EKeys::LeftControl);
        Send(EKeys::S,IE_Pressed);
        Next(ETrial::LeaveDesk);
        break;
    case ETrial::LeaveDesk:
        if (Age < .15f) break;
        if (!bCrouchedStance)
        {
            Check(false,TEXT("the player remains crouched after trying to stand beneath the desk"));
            Finish();
            return;
        }
        if (Pos.X > -2110.) break;
        Check(!IsUnderLowCover() && GetCharacterMovement()->IsMovingOnGround(),
            TEXT("the player backs out through the desk opening on foot"));
        Place({-1935,1160,98.15});
        Tap(EKeys::Gamepad_FaceButton_Left);
        Send(EKeys::W,IE_Pressed);
        Next(ETrial::StandAtTunnel);
        break;
    case ETrial::StandAtTunnel:
        if (Age < .65f) break;
        Check(!bCrouchedStance && Pos.X > -1885. && Pos.X < -1815. && FMath::Abs(GetVelocity().X) < 5.,
            TEXT("the west tunnel entrance blocks sustained upright movement"));
        Tap(EKeys::C);
        Next(ETrial::EnterTunnel);
        break;
    case ETrial::EnterTunnel:
        if (Pos.X > -1815.) bClearStride &= GetVelocity().X > Sneak * .8;
        if (Pos.X < -1650.) break;
        Check(bCrouchedStance && IsUnderLowCover() && bClearStride && GetCharacterMovement()->IsMovingOnGround(),
            TEXT("walking into the tunnel at regular crouch speed needs no jump or stop"));
        Send(EKeys::W,IE_Released);
        Next(ETrial::InTunnel);
        break;
    case ETrial::InTunnel:
    {
        bKeptCrouching &= bCrouchedStance && Action == EOrcenAction::Idle && Stamina == MaxStamina &&
            IsUnderLowCover() && GetCharacterMovement()->IsMovingOnGround();
        if (Age < .30f) break;
        static const FKey Keys[] = {EKeys::C,EKeys::RightMouseButton,EKeys::LeftAlt,EKeys::SpaceBar};
        static const TCHAR* Labels[] = {
            TEXT("standing is denied inside the tunnel"), TEXT("parrying is denied inside the tunnel"),
            TEXT("rolling is denied inside the tunnel"), TEXT("climbing is denied inside the tunnel")
        };
        if (InputIndex > 0) Check(bKeptCrouching,Labels[InputIndex-1]);
        if (InputIndex < UE_ARRAY_COUNT(Keys))
        {
            Tap(Keys[InputIndex++]);
            bKeptCrouching = true;
            Started = Time;
            break;
        }
        Check(HasFollowRoom() && Behind >= FollowDistance &&
            !World->OverlapBlockingTestByChannel(Eye,FQuat::Identity,ECC_Camera,EyeProbe),
            TEXT("the stationary tunnel view follows behind the crouched player without clipping into stone"));
        Check(!CanClimb(), TEXT("the tunnel ceiling does not offer a climb prompt from beneath"));
        Send(EKeys::W,IE_Pressed);
        Next(ETrial::ExitEast);
        break;
    }
    case ETrial::ExitEast:
        if (Pos.X < -1420.) break;
        Check(bCrouchedStance && !IsUnderLowCover(),TEXT("the player clears the east exit on foot"));
        Tap(EKeys::C);
        Next(ETrial::StandEast);
        break;
    case ETrial::StandEast:
        if (Pos.X < -1340.) break;
        Check(!bCrouchedStance && GetVelocity().X > Sneak * 1.25f,
            TEXT("standing restores normal walking after the east exit"));
        Send(EKeys::W,IE_Released);
        Send(EKeys::S,IE_Pressed);
        Next(ETrial::ReturnToTunnel);
        break;
    case ETrial::ReturnToTunnel:
        if (Age < .8f) break;
        Check(!bCrouchedStance && Pos.X < -1420. && Pos.X > -1485. && FMath::Abs(GetVelocity().X) < 5.,
            TEXT("the east tunnel entrance also blocks sustained upright movement"));
        Tap(EKeys::C);
        Send(EKeys::LeftShift,IE_Pressed);
        Next(ETrial::ExitWest);
        break;
    case ETrial::ExitWest:
        if (Pos.X < -1530. && Pos.X > -1790.)
            bClearStride &= bCrouchedStance && IsUnderLowCover() && bSprinting && GetVelocity().X < -Sneak * 1.25f;
        if (Pos.X > -1880.) break;
        Check(bClearStride && Stamina < MaxStamina && bCrouchedStance && !IsUnderLowCover() &&
            GetCharacterMovement()->IsMovingOnGround(), TEXT("the player crouch-sprints back through the tunnel"));
        Send(EKeys::LeftShift,IE_Released);
        Tap(EKeys::C);
        Next(ETrial::StandWest);
        break;
    case ETrial::StandWest:
        if (Pos.X > -1960.) break;
        Check(!bCrouchedStance && GetVelocity().X < -Sneak * 1.25f,
            TEXT("standing restores normal walking after the west exit"));
        UE_LOG(LogTemp,Display,TEXT("Tunnel camera transitions %u, shortest clear follow %.1f cm, largest deep offset change %.2f cm"),
            unsigned(TunnelView.Crossings),TunnelView.ShortestFollow==DBL_MAX ? -1. : TunnelView.ShortestFollow,
            TunnelView.LargestInsideShift);
        Check(TunnelView.Crossings==0xF && TunnelView.bClear,
            TEXT("the camera stays clear as the player crosses each tunnel opening in both directions"));
        Check(TunnelView.bRoomEastbound && TunnelView.bRoomWestbound &&
            TunnelView.ShortestFollow >= FollowDistance && TunnelView.bStableInside,
            TEXT("the moving third-person view follows at a stable distance where the tunnel has room"));
        Send(EKeys::S,IE_Released);
        Place({-1360,1160,98.15},180.);
        PostGuard(*Observer, {-1950,1160,98.15}, 0.);
        Tap(EKeys::C);
        Send(EKeys::W,IE_Pressed);
        Next(ETrial::SetTunnelFight);
        break;
    case ETrial::SetTunnelFight:
        if (Pos.X > -1578.) break;
        Send(EKeys::W,IE_Released);
        Check(IsUnderLowCover() && !Observer->bCrouchedStance && !Observer->IsUnderLowCover(),
            TEXT("the player enters the tunnel while the pursuing guard starts upright outside"));
        Observer->SetActorTickEnabled(true);
        Next(ETrial::TunnelPursuit);
        break;
    case ETrial::TunnelPursuit:
        if (HP == MaxHP || Action != EOrcenAction::Idle) break;
        Check(IsUnderLowCover() && Observer->IsUnderLowCover() && Observer->bCrouchedStance &&
            Observer->GetCharacterMovement()->IsMovingOnGround(),
            TEXT("the guard pursues the player on foot and lands a crouched attack inside the tunnel"));
        Tap(EKeys::LeftMouseButton);
        Next(ETrial::TunnelKnife);
        break;
    case ETrial::TunnelKnife:
        bSawKnifeWindup |= IsWindup() && IsUnderLowCover() && Observer->IsUnderLowCover();
        if (Observer->HP == Observer->MaxHP || Action != EOrcenAction::Idle) break;
        Check(bSawKnifeWindup && IsUnderLowCover() && Observer->IsUnderLowCover() &&
            FMath::IsNearlyEqual(Observer->MaxHP-Observer->HP, OrcenTuning().KnifeDamage),
            TEXT("normal attack input completes one knife hit while both fighters stay crouched beneath the ceiling"));
        Send(EKeys::S,IE_Pressed);
        Send(EKeys::LeftShift,IE_Pressed);
        Next(ETrial::ChaseOut);
        break;
    case ETrial::ChaseOut:
    {
        if (Pos.X < -1230.) break;
        Send(EKeys::S,IE_Released);
        Send(EKeys::LeftShift,IE_Released);
        if (Observer->GetActorLocation().X < -1430. || Observer->bCrouchedStance) break;
        Check(!IsUnderLowCover() && !Observer->IsUnderLowCover() && Observer->GetCharacterMovement()->IsMovingOnGround(),
            TEXT("the guard follows through the far exit and stands again on open floor"));
        OriginalCrouchSpeed = OrcenTuning().CrouchSpeed;
        const double Length = FVector::Dist2D(WestMouth,EastMouth);
        OrcenTuning().CrouchSpeed = SlowCrouch;
        for (bool bReverse : {false,true})
        {
            const FVector From = bReverse ? EastMouth : WestMouth;
            const FVector To = bReverse ? WestMouth : EastMouth;
            const double Cost = OrcenRoutes::DirectCost(World,From,To,InvestigationSpeed);
            const double CrouchedLength = (Cost - Length) / (InvestigationSpeed / SlowCrouch - 1.);
            FVector First;
            const double Detour = OrcenRoutes::WalkingDistance(World,From,To,InvestigationSpeed,&First);
            UE_LOG(LogTemp, Display, TEXT("Tunnel route %s %.1f cm crouched, %.1f through, %.1f around"),
                bReverse ? TEXT("westbound") : TEXT("eastbound"), CrouchedLength, Cost, Detour);
            // The 330 cm roof plus capsule clearance occupies about 400 cm.
            // A guard also slows down up to 70 cm before the capsule reaches it.
            Check(CrouchedLength > 440. && CrouchedLength < 510.,
                TEXT("a tunnel crossing charges crouch speed under the roof and on approach in either direction"));
            Check(Detour > Length && Detour < Cost && !First.Equals(To),
                TEXT("the standing detour is quicker in either direction with a slow crouch"));
        }
        const FVector Open(-2200.,1160.,98.15);
        Check(FMath::IsNearlyEqual(OrcenRoutes::DirectCost(World,Open,WestMouth,InvestigationSpeed),
            FVector::Dist2D(Open,WestMouth), .01),
            TEXT("a slow crouch does not change the cost of unobstructed floor"));
        const FVector UnderWest(-1720.,1160.,98.15), UnderEast(-1580.,1160.,98.15);
        Check(FMath::IsNearlyEqual(OrcenRoutes::DirectCost(World,UnderWest,UnderEast,InvestigationSpeed),
            FVector::Dist2D(UnderWest,UnderEast) * (InvestigationSpeed / SlowCrouch), .01),
            TEXT("a segment entirely under the roof is priced at crouch speed throughout"));

        // The reverse sweep starts under the roof and heads slightly down
        // to the graph node. That slope must not erase the covered stretch.
        const FVector Node(-1890.,1173.,98.);
        const double Partial = OrcenRoutes::DirectCost(World,Node,UnderEast,InvestigationSpeed);
        Check(FMath::IsNearlyEqual(Partial,FVector::Dist2D(Node,UnderEast)*InvestigationSpeed/SlowCrouch,1.),
            TEXT("walking to an occupied spot inside the tunnel includes the last partial crouch"));
        OrcenTuning().CrouchSpeed = InvestigationSpeed;
        FVector First;
        const double Through = OrcenRoutes::WalkingDistance(World,WestMouth,EastMouth,InvestigationSpeed,&First);
        Check(FMath::IsNearlyEqual(Through,Length,.01) && First.Equals(EastMouth),
            TEXT("raising crouch speed makes the direct tunnel crossing quickest"));
        Place({-2150.,-880.,98.15});
        PostGuard(*Observer,WestMouth,0.);
        Observer->Investigate(EastMouth);
        Next(ETrial::RouteThrough);
        break;
    }
    case ETrial::RouteThrough:
    case ETrial::RouteAround:
    {
        bGuardEnteredTunnel |= Observer->IsUnderLowCover();
        bGuardDucked |= Observer->bCrouchedStance;
        GuardLateralTravel = FMath::Max(GuardLateralTravel, FMath::Abs(Observer->GetActorLocation().Y-WestMouth.Y));
        if (!Observer->bFanningOut) break;
        const bool bReachedReport = FVector::Dist2D(Observer->GetActorLocation(),EastMouth) <= 111. &&
            Observer->GetCharacterMovement()->IsMovingOnGround();
        if (Trial == ETrial::RouteThrough)
        {
            Check(bReachedReport && bGuardEnteredTunnel && GuardLateralTravel < 20. && !Observer->bCrouchedStance,
                TEXT("a guard investigates through the tunnel and stands after the exit when crouching is fast"));
            OrcenTuning().CrouchSpeed = SlowCrouch;
            bGuardDucked = false;
            GuardLateralTravel = 0.;
            PostGuard(*Observer,WestMouth,0.);
            Observer->Investigate(EastMouth);
            Next(ETrial::RouteAround);
            break;
        }
        Check(bReachedReport && !bGuardDucked && GuardLateralTravel > 150.,
            TEXT("the same guard investigates the report by walking around the tunnel when crouching is slow"));
        OrcenTuning().CrouchSpeed = OriginalCrouchSpeed;
        // Keep the guard at its staged post while the attack timeline runs.
        Observer->SetActorTickEnabled(false);
        PostGuard(*Observer,{-1960.,-724.,98.15},90.);
        Observer->HP = Observer->MaxHP;
        Observer->bRecognizedPlayer = false;
        Observer->Awareness = 0.f;
        SetAction(EOrcenAction::Idle);
        Place({-1960.,-880.,98.15},90.);
        SetCrouchedStance(true);
        RecentAmbushTarget.Reset();
        Check(IsUnderLowCover() && !HasMeleePath(Observer.Get()) && !GetStealthTarget(),
            TEXT("a solid desk panel prevents a takedown offer against the unaware guard on the far side"));
        Tap(EKeys::LeftMouseButton);
        Next(ETrial::DeskPanelAttack);
        break;
    }
    case ETrial::DeskPanelAttack:
        if (Age < .65f || Action != EOrcenAction::Idle) break;
        Check(Observer->HP == Observer->MaxHP && !Observer->IsHeld() && !Observer->bAlerted &&
            !Observer->bRecognizedPlayer && IsUnderLowCover(),
            TEXT("attack input through the desk panel leaves the guard unharmed and unaware"));
        Place({-2042.,-880.,98.15});
        PostGuard(*Observer,{-1935.,-880.,98.15},0.);
        Observer->SetCrouchedStance(true);
        Observer->HP = OrcenTuning().TakedownDamage + 20.f;
        bKeptCrouching = true;
        Check(IsUnderLowCover() && Observer->IsUnderLowCover() && GetStealthTarget() == Observer.Get(),
            TEXT("an unaware crouched guard beneath the desk offers a takedown from behind"));
        Tap(EKeys::LeftMouseButton);
        Next(ETrial::DeskAmbush);
        break;
    case ETrial::DeskAmbush:
        bSawLowHold |= Action == EOrcenAction::Stealth && Observer->IsHeld() &&
            bCrouchedStance && Observer->bCrouchedStance && IsUnderLowCover() && Observer->IsUnderLowCover();
        bKeptCrouching &= bCrouchedStance && IsUnderLowCover();
        if (Age < .15f || Action != EOrcenAction::Idle) break;
        Check(bSawLowHold && bKeptCrouching && FMath::IsNearlyEqual(Observer->HP,20.f) && Observer->bSurvivedTakedown &&
            Observer->bRecognizedPlayer && Observer->bAlerted && Observer->IsUnderLowCover(),
            TEXT("a surviving guard takes takedown damage and identifies the player while both stay beneath the desk"));
        Place({-1778.,1160.,98.15});
        PostGuard(*Observer,{-1588.,1160.,98.15},0.);
        Observer->HP = FMath::Min(Observer->MaxHP, OrcenTuning().TakedownDamage);
        Observer->bRecognizedPlayer = false;
        Observer->bSurvivedTakedown = false;
        Observer->Awareness = 0.f;
        Observer->SetCrouchedStance(true);
        bSawLowHold = false;
        bKeptCrouching = true;
        Check(IsUnderLowCover() && Observer->IsUnderLowCover() &&
            GetDistanceTo(Observer.Get()) > OrcenTuning().StealthReach && GetStealthTarget() == Observer.Get(),
            TEXT("the tunnel offers a crouched takedown with a short step to reach the guard"));
        Tap(EKeys::LeftMouseButton);
        Next(ETrial::TunnelAmbush);
        break;
    case ETrial::TunnelAmbush:
        bSawAmbushApproach |= ApproachingStealth() && IsUnderLowCover();
        bSawLowHold |= Action == EOrcenAction::Stealth && Observer->IsHeld() &&
            bCrouchedStance && Observer->bCrouchedStance && IsUnderLowCover() && Observer->IsUnderLowCover();
        bKeptCrouching &= bCrouchedStance && IsUnderLowCover();
        if (Age < .15f || Action != EOrcenAction::Idle) break;
        Check(bSawAmbushApproach && bSawLowHold && bKeptCrouching && !Observer->IsAlive() &&
            !Observer->bRecognizedPlayer && !Observer->bAlerted,
            TEXT("attack input steps into a lethal tunnel takedown without standing or alerting the guard"));
        Tap(EKeys::C);
        Next(ETrial::TunnelStandDenied);
        break;
    case ETrial::TunnelStandDenied:
        if (Age < .15f) break;
        Check(bCrouchedStance && IsUnderLowCover(), TEXT("standing remains blocked after a takedown beneath the tunnel roof"));
        Send(EKeys::S,IE_Pressed);
        Next(ETrial::TunnelAmbushExit);
        break;
    case ETrial::TunnelAmbushExit:
        if (Pos.X > -1880.) break;
        Check(bCrouchedStance && !IsUnderLowCover(), TEXT("the player walks out of the tunnel crouched after the takedown"));
        Send(EKeys::S,IE_Released);
        Tap(EKeys::C);
        Next(ETrial::TunnelStandClear);
        break;
    case ETrial::TunnelStandClear:
        if (Age < .15f) break;
        Check(!bCrouchedStance && GetCharacterMovement()->IsMovingOnGround(),
            TEXT("standing works again after leaving the tunnel"));
        // Look for the fallen guard through the desk's solid side, then
        // from a crouch beneath the same low ceiling.
        Observer->SetActorLocation({-1935.,-880.,98.15});
        PostGuard(*Follower,{-1960.,-720.,98.15},-90.);
        Follower->NoticeBody(this,true);
        Check(!Follower->HasSeenBody(Observer.Get()),TEXT("a desk panel blocks body discovery"));
        PostGuard(*Follower,{-2035.,-880.,98.15},0.);
        Follower->SetCrouchedStance(true);
        Follower->NoticeBody(this,true);
        Check(Follower->IsUnderLowCover() && Follower->HasSeenBody(Observer.Get()),
            TEXT("a crouching observer sees the body under the same roof"));
        Finish();
        break;
    }
}

// Verify both the cover-corner network and open floor at one-metre intervals.
// Ignore fighters, as the runtime planner does, but sweep a full-size capsule.
static bool CourtyardConnected(UWorld* World, const TArray<FVector>& Corners)
{
    const FCollisionShape Capsule = FCollisionShape::MakeCapsule(39.f, 96.f);
    TArray<FVector> Connected = {FVector(0,0,98)};
    auto Reaches = [&](FVector Point)
    {
        return Connected.ContainsByPredicate([&](const FVector& Other)
        {
            return !World->SweepTestByChannel(Point,Other,FQuat::Identity,ECC_Camera,Capsule) ||
                OrcenRoutes::Clear(World, Point, Other, true);
        });
    };
    TArray<FVector> Pending = Corners;
    for (int32 Before = -1; Before != Pending.Num();)
    {
        Before = Pending.Num();
        for (int32 I = Before-1; I >= 0; --I)
            if (Reaches(Pending[I]))
            {
                Connected.Add(Pending[I]);
                Pending.RemoveAtSwap(I);
            }
    }
    int32 Samples = 0;
    for (int32 X = -2300; X <= 2300; X += 100)
        for (int32 Y = -1600; Y <= 1600; Y += 100)
        {
            const FVector Point(X,Y,98);
            if (World->OverlapBlockingTestByChannel(Point,FQuat::Identity,ECC_Camera,Capsule)) continue;
            // The floor under a solid stair is not a navigable aisle. Check
            // the actual surface when the entire capsule is inside a landing.
            if (const auto* Flight = OrcenStairs::At(Point))
            {
                const FVector Surface(X,Y,Flight->Height(Point));
                if (World->LineTraceTestByChannel(Surface+FVector(0,0,12),Surface-FVector(0,0,12),ECC_Camera))
                    continue;
            }
            if (!Reaches(Point))
            {
                UE_LOG(LogTemp,Error,TEXT("Disconnected point %s"),*Point.ToString());
                return false;
            }
            ++Samples;
        }
    UE_LOG(LogTemp,Display,TEXT("Cover connectivity %d floor samples, %d unlinked corners"),Samples,Pending.Num());
    return Pending.IsEmpty();
}

// Use the real courtyard collision, attack traces and movement component. Only
// the starts of the independent melee and investigation trials are staged.
void AOrcenFighter::RunCoverTest()
{
    static int32 Frame = 0, Failures = 0, Stage = 0;
    static float Started = 0.f;
    static double Detour = 0.;
    static const FVector West(-2200,-430,98), East(-1660,-430,98), Far(1980,720,98);
    if (++Frame < 4) return;
    const float Time = GetWorld()->GetTimeSeconds();
    AOrcenFighter* Guards[7] = {};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (It->GuardId < 7) Guards[It->GuardId] = *It;
    }
    AOrcenFighter* Heavy = Guards[3];
    auto Check = [](bool bOk, const TCHAR* Reason)
    {
        if (!bOk)
        {
            ++Failures;
            UE_LOG(LogTemp, Error, TEXT("ORCEN_COVER_TEST FAIL %s"), Reason);
        }
        else UE_LOG(LogTemp, Display, TEXT("ORCEN_COVER_TEST ok %s"), Reason);
    };
    auto Finish = []()
    {
        UE_LOG(LogTemp, Display, TEXT("ORCEN_COVER_TEST %s (%d failures)"), Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
    };
    auto Place = [](AOrcenFighter* Actor, FVector Point, double Yaw)
    {
        Actor->LeaveSearch();
        Actor->SetAction(EOrcenAction::Idle);
        Actor->ConsumeMovementInputVector();
        Actor->GetCharacterMovement()->StopMovementImmediately();
        Actor->SetActorLocationAndRotation(Point, FRotator(0,Yaw,0));
    };
    if (Frame == 4)
    {
        UWorld* World = GetWorld();
        auto* Caster = Guards[4];
        Check(OrcenRoutes::Clear(World, Guards[2]->Home, Guards[2]->PatrolEnd) &&
            OrcenRoutes::Clear(World, Heavy->Home, Heavy->PatrolEnd) &&
            OrcenRoutes::Clear(World, GetActorLocation(), Caster->Home),
            TEXT("the main aisle and inner patrol routes remain traversable"));
        Check(Guards[5] && Guards[6] && Guards[5]->Kind == 2 && Guards[6]->Kind == 1 &&
            OrcenRoutes::Clear(World, Guards[5]->Home, Guards[5]->PatrolEnd) &&
            OrcenRoutes::Clear(World, Guards[6]->Home, Guards[6]->PatrolEnd),
            TEXT("both outer patrol routes remain traversable"));
        const double Before = FPlatformTime::Seconds();
        const auto& Corners = OrcenRoutes::GetCorners(World);
        UE_LOG(LogTemp, Display, TEXT("Cover route graph %d corners, %.2f ms to access"),
            Corners.Num(), (FPlatformTime::Seconds()-Before)*1000.);
        Check(CourtyardConnected(World,Corners), TEXT("every route corner and sampled open floor joins the aisle"));

        Place(this, East, 180.);
        Place(Caster, West, 0.);
        Check(!Caster->HasSight(this) && !OrcenRoutes::Clear(World, West, East),
            TEXT("the west shrine blocks standing sight and walking"));
        Caster->StartSwing();
        Caster->Advance(1.15f,this);
        Check(Caster->BoltTime > 0.f, TEXT("test bolt launched"));
        Caster->StepMagic(.7f);
        Check(Caster->BoltTime <= 0.f && HP == MaxHP, TEXT("the shrine intercepts a live bolt"));
        for (int32 I : {1,2,4,5,6}) if (Guards[I]) Guards[I]->Destroy();

        // A diagonal across the corner puts both capsules within blade reach.
        Place(this, {-1923,-295,98}, -135.);
        Place(Heavy, {-2045,-417,98}, 45.);
        Heavy->StartSwing();
        Heavy->Advance(.98f,this);
        Check(Heavy->GetDistanceTo(this) < Heavy->Reach() && !Heavy->HasMeleePath(this) &&
            Heavy->GetActorLocation().Equals(FVector(-2045,-417,98),1.) && HP == MaxHP,
            TEXT("a committed swing cannot cross a shrine corner"));

        HP = MaxHP;
        // The eastern stone desk stays low enough to see over when standing.
        Place(this, {1870,-1010,98}, -90.);
        Place(Heavy, {1870,-1450,98}, 90.);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        bCrouchedStance = true;
        auto* Visuals = FindComponentByClass<UOrcenVisuals>();
        Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
        Check(!Heavy->HasSight(this), TEXT("prayer desk conceals crouched player"));
        bCrouchedStance = false;
        Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
        Check(Heavy->HasSight(this) && !Heavy->HasMeleePath(this),
            TEXT("standing player can be seen over the desk but not hit through it"));
        Started = Time;
        return;
    }
    const FVector Pos = Heavy->GetActorLocation();
    const float ElapsedTime = Time - Started;
    if (ElapsedTime > 24.5f || Time > 53.f)
    {
        UE_LOG(LogTemp, Error, TEXT("Guard stopped in stage %d at %s via %s"),Stage,*Pos.ToString(),*Heavy->RoutePoint.ToString());
        Check(false, TEXT("physical travel finished before timeout"));
        Finish();
        return;
    }
    if (Stage == 0)
    {
        Detour = FMath::Max(Detour, FMath::Abs(Pos.X - 1870.));
        if (HP == MaxHP && ElapsedTime < 8.f) return;
        Check(HP < MaxHP && Heavy->HasMeleePath(this) && Detour >= 155.,
            TEXT("heavy walks around desk and lands a real attack"));
        HP = MaxHP;
        Place(this, {-2220,1450,98}, 0.);
        bCrouchedStance = true;
        Place(Heavy, West, 0.);
        Heavy->Investigate(East);
        Stage = 1;
        Started = Time;
        Detour = 0.;
        return;
    }
    if (Stage == 1) Detour = FMath::Max(Detour, FMath::Abs(Pos.Y + 430.));
    if (Stage <= 2)
    {
        if (!Heavy->bFanningOut) return;
        const FVector Goal = Stage == 1 ? East : Far;
        UE_LOG(LogTemp, Display, TEXT("Cover route %d took %.2fs, stopped %.1f cm from goal"),Stage,ElapsedTime,FVector::Dist2D(Pos,Goal));
        Check(!Heavy->SearchPartyId() && FVector::Dist2D(Pos,Goal) <= 111. &&
            OrcenRoutes::Clear(GetWorld(),Pos,Goal), TEXT("guard reached the unobstructed side of the report"));
    }
    if (Stage == 1)
    {
        Check(Detour >= 125., TEXT("guard walked around solid shrine"));
        Check(!OrcenRoutes::Clear(GetWorld(),Pos,Far), TEXT("cross-room route requires further detours"));
        Heavy->LeaveSearch();
        Heavy->Investigate(Far);
        Started = Time;
        Stage = 2;
        return;
    }
    // 17:11:38, leg four. The recording gives counts, not individual cells.
    // Revisit the same aisle with five gaps, then a larger patch of 18.
    const FVector Report(-2087.787,-250.208,518.15);
    constexpr float Available = 21.809f;
    static int32 Walkable = 0;
    const int32 Gaps = Stage < 4 ? 5 : 18;
    if (Stage == 2 || Stage == 4)
    {
        Place(Heavy,Report,-19.13);
        Place(this,Report,0.);
        Heavy->Alert(this);
        Place(this,{2200,1450,98},0.);
        Heavy->SearchHeading = FVector(.945,-.328,0.).GetSafeNormal();
        const float NormalTime = OrcenTuning().SearchTime;
        OrcenTuning().SearchTime = Available;
        Heavy->UpdateEnemy(.3f,this);
        OrcenTuning().SearchTime = NormalTime;
        Heavy->SetActorLocationAndRotation(FVector(-2070.855,-302.743,98.15),FRotator(0,96.27,0));
        Heavy->bInspecting = false;
        Heavy->SearchLeg = 4;
        auto& Cells = Heavy->SearchCoverage.Visible;
        // Ground cover changes the number of reachable cells below the gallery.
        Walkable = Heavy->SearchCellCount();
        if (!Heavy->bFanningOut || Walkable <= Gaps)
        {
            Check(false,TEXT("solo gallery search must include other walkable cells beyond the gaps"));
            Finish();
            return;
        }
        for (int32& Cell : Cells)
            if (Cell != OrcenCoverage::Blocked) Cell = Heavy->GuardId;
        for (int32 Row = Gaps == 5 ? 5 : 4; Row <= 9; ++Row)
            for (int32 Column = 0; Column < (Gaps == 5 ? 1 : 3); ++Column)
            {
                const FVector Gap = Report-FVector(Column*100.,Row*100.,0.);
                const int32 I = Heavy->CoveragePoints().IndexOfByPredicate([Gap](FVector P){ return P.Equals(Gap,1.); });
                if (Cells.IsValidIndex(I)) Cells[I] = 0;
            }
        const auto Counts = OrcenCoverage::DebugCounts(*Heavy);
        Check(Heavy->SearchCoverageCount()==Walkable-Gaps && Counts.Unchecked==Gaps && Counts.UncheckedGallery==Gaps,
            Gaps==5 ? TEXT("only five gallery samples remain unchecked") :
                TEXT("only 18 gallery samples remain unchecked"));
        Heavy->SearchRemaining = 2.f;
        Check(!Heavy->ChooseSearchPoint() || !OrcenGallery::Contains(Heavy->SearchDestination()),
            TEXT("no gallery trip when the remaining time is shorter than a ladder climb"));
        Heavy->SearchRemaining = Available;
        Heavy->RecentGoals.Reset();
        Heavy->SearchLeg = 4;
        Check(Heavy->ChooseSearchPoint() && OrcenGallery::Contains(Heavy->SearchDestination()) &&
            Heavy->SearchCoverageCount()==Walkable-Gaps, TEXT("with time to climb the heavy targets the gallery without pre-marking it"));
        ++Stage;
        Started = Time;
        return;
    }
    if (Stage == 3 || Stage == 5)
    {
        static bool bClimbed = false;
        bClimbed |= Heavy->IsOnLadder();
        const bool bFirstPassComplete = Heavy->SearchCoveragePass() > 1 || Heavy->SearchCoverageCount()==Walkable;
        const bool bObservedFromGallery = bClimbed && OrcenGallery::Contains(Pos) && bFirstPassComplete;
        if (ElapsedTime < 14.f && !bObservedFromGallery) return;
        UE_LOG(LogTemp,Display,TEXT("Cover gallery %d gaps, %.2fs at %s toward %s, %d/%d seen, scanning=%d"),
            Gaps,ElapsedTime,*Pos.ToString(),*Heavy->SearchDestination().ToString(),Heavy->SearchCoverageCount(),Walkable,Heavy->bScanning);
        Check(bObservedFromGallery &&
            Heavy->LastSeenLocation().Equals(Report,1.) && !Heavy->bHasContact &&
            FMath::IsNearlyEqual(Heavy->SearchSecondsLeft()+ElapsedTime,Available,.1f),
            TEXT("heavy climbs and observes the remaining gallery cells on the original deadline"));
        if (Stage == 3)
        {
            bClimbed = false;
            Stage = 4;
            return;
        }
    }
    // Add one guard at a time. Compare real fixed points in the central
    // aisle, including an unchecked one near the checked part of the grid.
    FOrcenTuning& T = OrcenTuning();
    const float Base = T.SearchRadius;
    const FVector Center(0,0,98), Near(500,0,98), Unseen(700,0,98), Outer(1800,0,98);
    Place(Heavy, Center, 0.);
    Place(this, Center, 0.);
    Heavy->Alert(this);
    Place(this, {-2220,1450,98}, 0.);
    {
        TGuardValue<float> NormalRange(T.SightDistance,610.f);
        TGuardValue<float> LongRange(T.LongSightDistance,610.f);
        Heavy->UpdateEnemy(.3f,this);
        for (int32 I = 0; I < 24; ++I) Heavy->RecordSearchCoverage(.12f);
    }
    Check(Base == 1000.f && Heavy->CoverageRadius() == Base && Heavy->SearchCellSeen(Near) &&
        !Heavy->SearchCellSeen(Unseen),TEXT("solo starts at ten metres with real sight samples"));
    Heavy->AdvanceSearchClock(.6f);
    const float Remaining = Heavy->SearchSecondsLeft();
    const int32 Id = Heavy->SearchPartyId();
    TArray<AOrcenFighter*> Team = {Heavy};
    for (int32 GuardNumber : {2,1,4,5,6})
    {
        // A helper must reach the search site before taking a sector.
        // Use distinct points near the report without overlapping capsules.
        const FVector Around = FVector(175,0,0).RotateAngleAxis(60. * Team.Num(), FVector::UpVector);
        auto* Joiner = GetWorld()->SpawnActor<AOrcenFighter>(Center + Around, FRotator::ZeroRotator);
        if (!Joiner) { Check(false,TEXT("spawn test patrol")); Finish(); return; }
        Joiner->GuardId = GuardNumber;
        Joiner->InitializeEnemy(GuardNumber <= 4 ? GuardNumber : 7-GuardNumber, FVector::ZeroVector);
        Team.Add(Joiner);
        Joiner->JoinSearch(Heavy->Party);
        bool bValid = true;
        const float Expected = Base * FMath::Sqrt(float(Team.Num()));
        for (auto* Member : Team)
        {
            bValid &= Member->SearchLeader() == Heavy && Member->SearchPartyId() == Id &&
                FMath::IsNearlyEqual(Member->CoverageRadius(), Expected, .01f) &&
                Member->SearchSecondsLeft() == Remaining &&
                Member->SearchCellSeen(Near) && !Member->SearchCellSeen(Unseen);
        }
        UE_LOG(LogTemp,Display,TEXT("Cover party %d: %.2f cm, %d cells"),Team.Num(),Heavy->CoverageRadius(),Heavy->SearchCellCount());
        Check(bValid,TEXT("additional guard adds one solo area without moving checked ground or extending time"));
    }
    bool bSectors = true;
    for (auto* A : Team)
        for (auto* B : Team)
            if (A != B) bSectors &= FVector::DotProduct(A->InitialSearchHeading(),B->InitialSearchHeading()) < .501;
    Check(bSectors, TEXT("six guards including two sentries and two acolytes each have a 60 degree sector"));
    Check(!Heavy->SearchCellSeen(Outer),TEXT("new ground starts unchecked"));
    const FVector StartPoint = Team[5]->GetActorLocation();
    Team[5]->SetActorLocation({1400,0,98});
    for (int32 I = 0; I < 128; ++I) Team[5]->RecordSearchCoverage(.12f);
    Check(Heavy->SearchCellSeen(Outer) && Team[5]->SearchContribution() > 0 && Team[2]->SearchContribution() == 0,
        TEXT("a second sentry contributes independently in the outer ring"));
    Team[5]->SetActorLocation(StartPoint);
    for (int32 I = 5; I > 0; --I) Team[I]->LeaveSearch();
    Check(Heavy->CoverageRadius() == Base && Heavy->SearchCellSeen(Near) && !Heavy->SearchCellSeen(Outer),
        TEXT("losing helpers contracts the map without dropping interior observations"));
    for (int32 I=1; I<Team.Num(); ++I) Team[I]->JoinSearch(Heavy->Party,true);
    Heavy->CoordinateSectors();
    Check(Heavy->SearchCellSeen(Outer) && Heavy->SearchSecondsLeft() == Remaining,
        TEXT("returning helpers restore archived outer observations and original clock"));
    Heavy->Kill();
    auto* NewLead = Team[1]->SearchLeader();
    Check(NewLead && NewLead->SearchCellSeen(Outer) && NewLead->SearchPartyId() == Id &&
        FMath::IsNearlyEqual(NewLead->CoverageRadius(), Base*FMath::Sqrt(5.f),.01f) &&
        NewLead->SearchSecondsLeft() == Remaining, TEXT("handoff keeps observations at five-guard radius"));
    Team[1]->EndSearch();
    T.SearchRadius = 600.f;
    auto* Observer = Team[1];
    Observer->SetActorRotation(FRotator(0.,180.,0.));
    Observer->NoticeBody(this);
    Observer->SetActorLocation(Center);
    Observer->UpdateEnemy(.05f,this);
    Check(Observer->IsBodySearch() && FMath::IsNearlyEqual(Observer->CoverageRadius(),600.f*FMath::Sqrt(5.f),.01f),
        TEXT("body investigation scales from the tuned solo radius"));
    Observer->EndSearch();
    Observer->Investigate(Center);
    Observer->BeginSweep();
    Check(!Observer->SearchPartyId() && Observer->CoverageRadius()==340.f && Observer->SearchSecondsLeft()==4.f,
        TEXT("a footstep stays local and short"));
    Observer->EndSearch();
    T.SearchRadius = Base;

    // Thirteen live fighters. Scramble their bearing order so that keeping
    // the join order would send most helpers back through the report.
    const FVector Origin(500.,0.,98.);
    Place(Observer,Origin,0.);
    Place(this,Origin,0.);
    TArray<AOrcenFighter*> Large = {Observer};
    for (int32 I=1; I<=12; ++I)
    {
        const double Angle = 360.*((I*5)%13)/13.;
        const FVector At = Origin + FVector(190.,0.,0.).RotateAngleAxis(Angle,FVector::UpVector);
        auto* Guard = I<5 ? Team[I+1] : GetWorld()->SpawnActor<AOrcenFighter>(At,FRotator::ZeroRotator);
        if (!Guard) { Check(false,TEXT("spawn larger search party")); Finish(); return; }
        if (I>=5)
        {
            Guard->GuardId = I==12 ? 1000000007 : 250+I;
            Guard->InitializeEnemy(2,FVector::ZeroVector);
        }
        Place(Guard,At,Angle);
        Large.Add(Guard);
    }
    Observer->Alert(this);
    Place(this,{-2540.,0.,98.},0.);
    Observer->bHasContact = false;
    Observer->BeginSweep();
    const int32 LargeId = Observer->SearchPartyId();
    bool bAssigned = LargeId>0;
    for (auto* Guard : Large)
    {
        const FVector Direction = (Guard->GetActorLocation()-Origin).GetSafeNormal2D();
        bAssigned &= Guard->bFanningOut && Guard->SearchLeader()==Observer &&
            (Guard==Observer || Guard->InitialSearchHeading().Dot(Direction)>.99);
    }
    Check(bAssigned && FMath::IsNearlyEqual(Observer->CoverageRadius(),Base*FMath::Sqrt(13.f),.01f),
        TEXT("twelve helpers take their nearest distinct bearings regardless of roster order"));
    Observer->AdvanceSearchClock(.6f);
    const float Deadline = Observer->SearchSecondsLeft();
    const FVector Ground(-2200.,200.,98.), Deck = Ground+FVector(0.,0.,OrcenGallery::DeckZ);
    auto Observe = [&](AOrcenFighter* Guard, FVector Sample)
    {
        const FVector At = Guard->GetActorLocation();
        Guard->SetActorLocationAndRotation(Sample-FVector(0.,200.,0.),FRotator(0.,90.,0.));
        for (int32 I=0; I<128; ++I) Guard->RecordSearchCoverage(.12f);
        Guard->SetActorLocation(At);
    };
    Observe(Large[5],Ground);
    Check(Observer->SearchCellSeen(Ground) && !Observer->SearchCellSeen(Deck) && Large[5]->SearchContribution()>0,
        TEXT("guard 255 records outer ground beyond 2.5 radii without seeing through the gallery"));
    Observe(Large.Last(),Deck);
    const auto SavedPoints = Observer->CoveragePoints();
    const auto SavedMarks = Observer->CoverageSamples();
    Check(Observer->SearchCellSeen(Deck) && SavedMarks.Contains(255) && SavedMarks.Contains(1000000007),
        TEXT("large sparse guard IDs retain independent first sightings across stacked walkways"));
    Observer->Kill();
    auto* Successor = Large[1]->SearchLeader();
    if (!Successor) { Check(false,TEXT("large search succession")); Finish(); return; }
    for (int32 I=12; I>=7; --I) Large[I]->LeaveSearch();
    Check(!Successor->SearchCellSeen(Ground) && !Successor->SearchCellSeen(Deck) &&
        Successor->CoveragePoints()==SavedPoints, TEXT("shrink hides the outer ring without shifting point addresses"));
    for (int32 I=7; I<Large.Num(); ++I) Large[I]->JoinSearch(Successor->Party,true);
    Successor->CoordinateSectors();
    Check(Successor->SearchPartyId()==LargeId && Successor->SearchSecondsLeft()==Deadline &&
        Successor->CoveragePoints()==SavedPoints && Successor->SearchCellSeen(Ground) && Successor->SearchCellSeen(Deck) &&
        Large.Last()->SearchContribution()>0 && Successor->CoverageSamples().Contains(255),
        TEXT("rejoining restores both levels with original contributors, incident and deadline"));
    UE_LOG(LogTemp,Display,TEXT("Cover large party %d members, %d supported samples, stride %d"),Large.Num(),
        SavedPoints.Num(),Successor->SearchCoverage.Stride);
    for (int32 Count : {73,146,73*73*2})
    {
        const int32 Stride = OrcenCoverage::SamplingStride(Count);
        int32 Period = 1;
        while ((Period*Stride)%Count) ++Period;
        Check(Period==Count,TEXT("sampling and planner offsets cover every index even for multiples of 73"));
    }
    Finish();
}
#endif
