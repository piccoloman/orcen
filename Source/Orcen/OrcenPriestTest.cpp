#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenSearchCoverage.h"
#include "OrcenRecorder.h"
#include "OrcenVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"

// The priest moves, observes and heals on ordinary game ticks. Script the
// guards' positions and facing to isolate the priest's choices.
void AOrcenFighter::RunPriestTest()
{
    enum class EStep { Spawn, Chase, Hit, Mount, Support, Rejoin, Aid, Cap, Relay, Shelter, Hold, Flank, Up, Down, Search,
        Scan, Trail, Death, PatrolCycle, Shift, Overhead, Camp, Challenge, Reopen, Retreat, Retry, Defended };
    static EStep Step = EStep::Spawn;
    static float Since = 0.f, PreviousHP = 0.f;
    static bool bVisited = false, bHealing = false;
    static bool bShared = false, bMidway = false;
    static bool bTurned = false, bStay = false;
    static FVector PreviousPos = FVector::ZeroVector;
    static double Travel = 0.;
    UWorld* World = GetWorld();
    const float Now = World->GetTimeSeconds();
    if (Now < .35f) return;
    const float Dt = World->GetDeltaSeconds();
    auto& T = OrcenTuning();
    auto* PC = CastChecked<APlayerController>(GetController());
    auto Key = [PC](FKey Button, bool Down)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Button, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f));
    };
    AOrcenFighter* G[8] = {};
    for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        if (It->GuardId>=1 && It->GuardId<=7) G[It->GuardId] = *It;
    auto* Sentry = G[1];
    auto* Acolyte = G[2];
    auto* Heavy = G[3];
    auto* Healer = G[7];
    const FVector Pos = Healer ? Healer->GetActorLocation() : FVector::ZeroVector;
    Travel += FVector::Dist2D(Pos,PreviousPos);
    PreviousPos = Pos;
    const float Age = Now-Since;
    auto Finish = [&](bool Ok, const TCHAR* Why)
    {
        const FString Dir = FPaths::ProjectSavedDir()/TEXT("TEST_Captures");
        Ok &= IFileManager::Get().MakeDirectory(*Dir,true) && OrcenRecorder::Save(World,Dir/TEXT("Priest"));
        UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST %s %.2fs step %d %s, priest %s goal %s"),
            Ok ? TEXT("PASS") : TEXT("FAIL"),Now,int32(Step),Why,*Pos.ToString(),
            Healer ? *Healer->PriestGoal().ToString() : TEXT("none"));
        FPlatformMisc::RequestExitWithStatus(false,Ok ? 0 : 1);
    };
    auto Next = [Now](EStep State, const TCHAR* Why)
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST ok %.2f s %s"),Now,Why);
        Step = State;
        Since = Now;
        Travel = 0.;
    };
    auto Place = [](AOrcenFighter* Guard,FVector At)
    {
        Guard->LeaveSearch();
        Guard->SetAction(EOrcenAction::Idle);
        Guard->SetActorLocationAndRotation(At,FRotator(0.,180.,0.));
        Guard->ConsumeMovementInputVector();
        Guard->GetCharacterMovement()->StopMovementImmediately();
        Guard->InitializeEnemy(Guard->Kind,FVector::ZeroVector);
    };
    const FVector Hidden(-3400.,0.,98.15), Report(-1480.,0.,98.15), Post(-250.,0.,98.15);
    const FVector ScanPoint(-1165.83,1663.541,518.15);
    if (!Healer || !Sentry || !Acolyte || !Heavy || !Healer->IsPriest() || Age>10.f)
        return Finish(false,TEXT("missing cast or no progress"));
    if (Healer->IsWindup() || Healer->Action==EOrcenAction::Strike || Healer->SearchPartyId() || HP!=MaxHP)
        return Finish(false,TEXT("priest attacked or claimed a search sector"));
    if (Step==EStep::Spawn)
    {
        if (!Healer->IsActorTickEnabled() || !Healer->IsAlive() || Healer->IsAirborne() ||
            !Pos.Equals({390.,-645.,98.15},3.) || !OrcenRoutes::Clear(World,Pos,{390.,0.,98.15}) ||
            Healer->bAlerted || Healer->HealingTarget())
            return Finish(false,TEXT("expected reachable, quiet priest at the south pier"));
        for (int32 I=1; I<=6; ++I)
        {
            if (!G[I]) return Finish(false,TEXT("missing guard"));
            G[I]->SetActorTickEnabled(false);
            Place(G[I],{1800.,I*120.,98.15});
            G[I]->Home=G[I]->PatrolEnd={100.,1050.,98.15};
        }
        // Hold the protector still so a glimpse may change where the priest
        // looks without changing the route they are escorting.
        const FVector EscortPost(-1100.,0.,98.15), SearchPost(-920.,0.,98.15);
        enum class EHandoff { Nearby, Distant, OwnClue };
        struct FPeek { float Range, Yaw, Rate; const TCHAR* Name; EHandoff Handoff; };
        const FPeek Peeks[] = {
            {350.f,75.f,T.PeripheralSightRate,TEXT("peripheral"),EHandoff::Nearby},
            {1750.f,T.LongSightAngle*.4f,T.LongSightRate,TEXT("long"),EHandoff::Nearby},
            {350.f,75.f,T.PeripheralSightRate,TEXT("distant protector"),EHandoff::Distant},
            {350.f,75.f,T.PeripheralSightRate,TEXT("protector with own clue"),EHandoff::OwnClue}
        };
        for (const FPeek& Peek : Peeks)
        {
            Place(Sentry,SearchPost);
            Place(Acolyte,SearchPost+FVector(160.,0.,0.));
            Place(Healer,EscortPost);
            SetActorLocation(SearchPost);
            Sentry->Alert(this);
            SetActorLocation(Hidden);
            Sentry->bHasContact=false;
            Sentry->BeginSweep();
            Healer->UpdateEnemy(T.ChaseReaction+.01f,this);
            Acolyte->UpdateEnemy(T.ChaseReaction+.01f,this);
            Sentry->UpdateEnemy(InspectionDuration+.02f,this);
            Sentry->ConsumeMovementInputVector();
            Acolyte->ConsumeMovementInputVector();
            const int32 Search = Sentry->SearchPartyId();
            const float Deadline = Sentry->SearchSecondsLeft();
            if (!Search || Healer->EscortSearchLeader()!=Sentry || Acolyte->SearchLeader()!=Sentry || Sentry->bInspecting)
                return Finish(false,TEXT("expected an established escort search before testing glimpses"));
            const FVector PriorReport = Healer->LastSeenLocation();
            const FVector PriorGuardReport = Sentry->LastSeenLocation();
            const FVector PriorGoal = Healer->PriestGoal();
            if (Peek.Handoff==EHandoff::OwnClue)
            {
                SetActorLocation(SearchPost+FVector(250.,-160.,0.));
                Sentry->ObserveGlimpse(.08f,this);
                Sentry->ObserveGlimpse(.10f,nullptr);
                if (!Sentry->IsCheckingGlimpse())
                    return Finish(false,TEXT("expected the protector's own unconfirmed clue before priest handoff"));
            }
            const FVector OwnClue = Sentry->Glimpse.Goal;
            const float OwnClueTime = Sentry->Glimpse.Remaining;
            TGuardValue<float> ShoutRange(T.AlertRadius,Peek.Handoff==EHandoff::Distant ? 140.f : T.AlertRadius);
            Healer->bRecognizedPlayer = true;
            const FVector Bearing = FRotator(0.,Peek.Yaw,0.).Vector();
            const FVector Seen = EscortPost+Bearing*Peek.Range;
            const auto Cone = OrcenVision::Evaluate(FVector::ForwardVector,Seen-EscortPost,T);
            SetActorLocation(Seen);
            Healer->SetActorRotation(FRotator::ZeroRotator);
            bool bHeadOnly = false;
            if (Cone.bFocused || !FMath::IsNearlyEqual(Cone.Rate,Peek.Rate) ||
                !Healer->HasSight(this,false,&bHeadOnly) || bHeadOnly)
                return Finish(false,TEXT("expected a clear sight line in only the selected outer cone"));
            auto StillPrivate = [&]()
            {
                return Healer->bRecognizedPlayer && !Healer->bHasContact && !Healer->SeekingGuards() &&
                    Healer->PriestProtector()==Sentry &&
                    Healer->EscortSearchLeader()==(Peek.Handoff==EHandoff::Distant ? nullptr : Sentry) &&
                    Sentry->SearchPartyId()==Search &&
                    Sentry->SearchSecondsLeft()==Deadline && !Sentry->IsListening() && !Sentry->bHasContact &&
                    !Sentry->bRecognizedPlayer && Sentry->LastSeenLocation().Equals(PriorGuardReport,.1) &&
                    Acolyte->SearchPartyId()==Search && !Acolyte->IsListening() && !Acolyte->IsCheckingGlimpse() &&
                    !Acolyte->bHasContact && !Acolyte->bRecognizedPlayer &&
                    Healer->LastSeenLocation().Equals(PriorReport,.1) && Healer->PriestGoal().Equals(PriorGoal,.1) &&
                    Healer->GetPendingMovementInputVector().IsNearlyZero();
            };
            auto TurnedTowardGlimpse = [&]()
            {
                const double Error = FMath::FindDeltaAngleDegrees(Healer->GetActorRotation().Yaw,double(Peek.Yaw));
                return FMath::Abs(Error) < FMath::Abs(Peek.Yaw)-1.;
            };
            constexpr float FirstSample = .08f;
            Healer->UpdateEnemy(FirstSample,this);
            if (!StillPrivate() || Sentry->Glimpse.Remaining!=OwnClueTime ||
                Healer->DetectionProgress() <= 0.f || Healer->DetectionProgress() >= 1.f ||
                !TurnedTowardGlimpse())
                return Finish(false,TEXT("an outer-cone glimpse of the known player should only turn the priest"));
            SetActorLocation(Hidden);
            Healer->SetActorRotation(FRotator::ZeroRotator);
            Healer->UpdateEnemy(.10f,this);
            if (!StillPrivate() || Healer->DetectionProgress()!=0.f || !TurnedTowardGlimpse())
                return Finish(false,TEXT("a lost glimpse resets confirmation but briefly holds the priest's gaze"));
            if (Peek.Handoff==EHandoff::Distant)
            {
                if (Sentry->IsCheckingGlimpse()) return Finish(false,TEXT("a protector outside shout range should receive no clue"));
                UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST ok distant protector received no clue"));
                continue;
            }
            if (Peek.Handoff==EHandoff::OwnClue)
            {
                if (Sentry->Glimpse.bPriestTip || !Sentry->Glimpse.Goal.Equals(OwnClue,.1) ||
                    Sentry->Glimpse.Remaining!=OwnClueTime)
                    return Finish(false,TEXT("the priest's clue should not replace the protector's own"));
                UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST ok protector kept own clue"));
                continue;
            }
            if (!Sentry->IsCheckingGlimpse() || !Sentry->Glimpse.bPriestTip || !Sentry->SearchDestination().Equals(Seen,.1))
                return Finish(false,TEXT("the protector should investigate the lost glimpse as a local clue"));
            Sentry->CheckGlimpse(.10f);
            if (Sentry->GetPendingMovementInputVector().Dot((Seen-SearchPost).GetSafeNormal2D()) <= .5)
                return Finish(false,TEXT("the protector should take an actual step toward the unconfirmed clue"));
            const float Remaining = Sentry->Glimpse.Remaining;
            SetActorLocation(Seen);
            Healer->SetActorRotation(FRotator::ZeroRotator);
            Healer->UpdateEnemy(FirstSample,this);
            SetActorLocation(Hidden);
            Healer->UpdateEnemy(.10f,this);
            if (!StillPrivate() || Sentry->Glimpse.Remaining!=Remaining || !Sentry->SearchDestination().Equals(Seen,.1))
                return Finish(false,TEXT("repeated glimpses of the same spot should not renew the protector's clue"));

            // Reset facing between the samples to measure this cone's own
            // confirmation time independently of the preceding look.
            SetActorLocation(Seen);
            Healer->SetActorRotation(FRotator::ZeroRotator);
            Healer->UpdateEnemy(T.SearchDetectTime/Peek.Rate-.025f,this);
            if (!StillPrivate())
                return Finish(false,TEXT("a known player still needs the full outer-cone confirmation window"));
            Healer->SetActorRotation(FRotator::ZeroRotator);
            Healer->UpdateEnemy(.04f,this);
            if (!Healer->bHasContact || Healer->PriestProtector()!=Sentry ||
                Sentry->SearchPartyId()==Search || !Sentry->IsListening() || Sentry->bHasContact ||
                Sentry->ReportSourceId()!=Healer->GuardId || !Sentry->LastSeenLocation().Equals(Seen,.1))
                return Finish(false,TEXT("the priest should report the exact location only after confirmation"));
            UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST ok %s glimpse turned the escort and relayed only after confirmation"),Peek.Name);
        }
        Place(Sentry,{1800.,120.,98.15});
        Sentry->Home=Sentry->PatrolEnd={100.,1050.,98.15};
        Place(Acolyte,{1800.,240.,98.15});
        Acolyte->Home=Acolyte->PatrolEnd={100.,1050.,98.15};
        // Keep the heavy's two real posts. The other guards share a
        // nearby post, but are away on patrol during the initial call.
        Heavy->Home={450.,1050.,98.15};
        Heavy->PatrolEnd={-70.,1050.,98.15};
        // Stage the first sighting in the open lane beside the low passage.
        const FVector Start(-1720.,1350.,98.15);
        Place(Healer,Start);
        SetActorLocation({-1900.,Start.Y,98.15});
        Healer->UpdateEnemy(T.DetectTime+.01f,this);
        if (!Healer->SeekingGuards() || !Healer->PriestGoal().Equals(Heavy->PatrolEnd,1.))
            return Finish(false,TEXT("expected the nearer patrol endpoint first"));
        SetActorLocation(Hidden);
        Healer->SetActorLocation({-1450.,Start.Y,98.15});
        Healer->UpdateEnemy(.05f,this);
        if (Healer->bHasContact || !Healer->PriestGoal().Equals(Heavy->Home,1.))
            return Finish(false,TEXT("an unanswered call should also cover the adjacent post"));

        // A guard answers before the eastern endpoint gets within earshot.
        // Lose that protector outside both endpoints' calling radii.
        G[4]->SetActorLocation({-1050.,1050.,98.15});
        Healer->UpdateEnemy(.05f,this);
        if (Healer->PriestProtector()!=G[4] || Healer->SeekingGuards())
            return Finish(false,TEXT("a guard arriving mid-rally should hear the report"));
        Healer->SetActorLocation(Start);
        G[4]->Kill();
        Healer->UpdateEnemy(.05f,this);
        if (!Healer->SeekingGuards() || !Healer->PriestGoal().Equals(Heavy->Home,1.))
            return Finish(false,TEXT("protector loss should retry only the untested endpoint"));
        Healer->SetActorLocation({-500.,1050.,98.15});
        Healer->UpdateEnemy(.05f,this);
        if (Healer->SeekingGuards() || Healer->bAlerted || !Healer->PriestGoal().Equals(Start,1.))
            return Finish(false,TEXT("exhausting all unanswered posts should end the rally"));

        // 16:03:48 at 119.58s. Spotting the player again on the gallery
        // restarted the full trip to the heavy's home across the courtyard.
        Healer->SetActorLocationAndRotation({-1718.716,-1760.652,518.15},FRotator(0.,7.94,0.));
        SetActorLocation({-337.917,-1582.964,518.131});
        Healer->UpdateEnemy(.05f,this);
        if (!Healer->bHasContact || Healer->SeekingGuards() || !Healer->PriestGoal().Equals(Start,1.))
            return Finish(false,TEXT("reacquiring the player restarted a completed rally"));
        G[5]->SetActorLocation({-1250.,-1750.,518.15});
        Healer->UpdateEnemy(.05f,this);
        if (Healer->PriestProtector()!=G[5] || G[5]->ReportSourceId()!=7 ||
            !G[5]->LastKnown.Equals(GetActorLocation(),1.) || G[5]->bHasContact)
            return Finish(false,TEXT("post memory suppressed a live listener or granted it personal sight"));
        UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST ok unanswered posts survived protector loss and reacquisition, late listener heard"));
        // Release the listener's incident before Unreal defers destruction.
        G[5]->LeaveSearch();
        // One unanswered post serves several guards. Only the sentry
        // patrols the short 204 cm route, assigned after the priest spawns.
        T.AlertRadius = 600.f;
        for (int32 I=1; I<=6; ++I)
        {
            G[I]->Home = G[I]->PatrolEnd = {0.,0.,98.15};
            G[I]->SetActorLocation({1800.,I*120.,98.15});
        }
        G[4]->SetActorLocation({-1300.,0.,98.15});
        G[4]->PatrolEnd = {525.,0.,98.15};
        Place(Healer,{-350.,0.,98.15});
        Healer->SetActorRotation(FRotator::ZeroRotator);
        Sentry->SetActorLocation({0.,0.,98.15});
        Sentry->InitializeEnemy(1,{204.,0.,0.});
        Sentry->SetActorLocation({1800.,120.,98.15});
        SetActorLocation({-100.,0.,98.15});
        Healer->Alert(this);
        SetActorLocation({1550.,-1450.,98.15});
        Healer->UpdateEnemy(.02f,this);
        const auto& Posts = Healer->Priest.Posts;
        auto Retry = [&](AOrcenFighter* Guard,FVector At)
        {
            const auto* P = Posts.FindByPredicate([&](const FOrcenGuardPost& Entry)
            {
                return Entry.Guard.Get()==Guard && Entry.Location.Equals(At,1.);
            });
            return P ? P->RetryAt - Now : -1.;
        };
        // Two 2 s walks plus two 1.5 s pauses. Stationary posts instead
        // stay quiet for one normal search.
        if (!FMath::IsNearlyEqual(Retry(Sentry,Sentry->PatrolEnd),7.,.05) ||
            !FMath::IsNearlyEqual(Retry(Acolyte,Acolyte->Home),double(T.SearchTime),.05) ||
            Retry(G[4],G[4]->Home)<=0. || Healer->Priest.PostGuard.Get()!=G[4] || Healer->HasSeenBody(G[4]))
            return Finish(false,TEXT("shared posts need independent retry times from the latest duty assignments"));
        // Keep this rally alive across expiry without touching the game clock.
        Healer->SetActorTickEnabled(false);
        Healer->ConsumeMovementInputVector();
        Healer->GetCharacterMovement()->StopMovementImmediately();
        Next(EStep::PatrolCycle,TEXT("recorded one patrol cycle for unanswered endpoints and a longer stationary wait"));
        return;
    }
    if (Step==EStep::PatrolCycle)
    {
        if (Age<7.1f) return;
        Healer->SetActorTickEnabled(true);
        Healer->SetActorLocationAndRotation({-1000.,0.,98.15},FRotator(0.,180.,0.));
        Healer->UpdateEnemy(.05f,this);
        const auto Dead = [&](const FOrcenGuardPost& Entry){ return Entry.Guard.Get()==G[4]; };
        if (!Healer->HasSeenBody(G[4]) || Healer->Priest.Posts.ContainsByPredicate(Dead) ||
            Healer->Priest.UncheckedPosts.ContainsByPredicate(Dead) || Healer->Priest.PostGuard.Get()==G[4] ||
            Healer->SeekingGuards())
            return Finish(false,TEXT("death must remove that guard's unanswered and active posts without repeating the rally"));
        SetActorLocation({-1250.,0.,98.15});
        Healer->Alert(this);
        Healer->UpdateEnemy(.05f,this);
        if (!Healer->SeekingGuards() || Healer->Priest.PostGuard.Get()!=Sentry ||
            !Healer->PriestGoal().Equals(Sentry->Home,1.) || Healer->Priest.Posts.ContainsByPredicate(Dead))
            return Finish(false,TEXT("only the live patrol may be retried at the shared post on the next rally"));
        UE_LOG(LogTemp,Display,TEXT("ORCEN_PRIEST_TEST ok %.2fs expired patrol retried on a new rally, fallen guard forgotten"),Age);
        T.AlertRadius = 1600.f;
        for (int32 I=4; I<=6; ++I) G[I]->Destroy();
        // Give the priest five metres' lead along the open aisle. Sprint
        // to contact and swing while the priest is still running for help.
        Place(Sentry,{1860.,0.,98.15});
        Place(Acolyte,{1860.,190.,98.15});
        Place(Heavy,{1860.,-190.,98.15});
        Place(Healer,{-1100.,0.,98.15});
        SetActorLocationAndRotation({-1600.,0.,98.15},FRotator::ZeroRotator);
        PC->SetControlRotation(FRotator::ZeroRotator);
        Healer->Alert(this);
        Key(EKeys::W,true);
        Key(EKeys::LeftShift,true);
        Next(EStep::Chase,TEXT("reachable priest spotted player five metres behind"));
        return;
    }
    if (Step==EStep::Chase)
    {
        if (Age>2.1f || !Healer->SeekingGuards()) return Finish(false,TEXT("failed to catch fleeing priest"));
        if (GetDistanceTo(Healer)>81.f) return;
        if (!bSprinting || Stamina<55.f || Stamina>=MaxStamina ||
            !FMath::IsNearlyEqual(Healer->GetVelocity().X,double(T.Enemies[4].PursuitSpeed),1.) || GetStealthTarget())
            return Finish(false,TEXT("expected ordinary sprint against a full-speed alerted priest"));
        UE_LOG(LogTemp,Display,TEXT("Priest catch in %.2f s at %.1f cm/s, gap %.1f cm, stamina %.1f"),
            Age,Healer->GetVelocity().X,GetDistanceTo(Healer),Stamina);
        Key(EKeys::Gamepad_RightShoulder,true);
        Key(EKeys::Gamepad_RightShoulder,false);
        Key(EKeys::LeftShift,false);
        Key(EKeys::W,false);
        Next(EStep::Hit,TEXT("caught fleeing priest on the run"));
        return;
    }
    if (Step==EStep::Hit)
    {
        if (Age<.65f) return;
        if (Healer->HP!=Healer->MaxHP-T.KnifeDamage || Action!=EOrcenAction::Idle)
            return Finish(false,TEXT("expected one running priest hit after a normal windup"));
        // 15:01:34, second encounter. A priest pursuing an upstairs
        // protector stood 61 cm from the player and took three free cuts.
        SetActorLocation(OrcenGallery::LadderFoot());
        if (!TryClimb(-FVector::ForwardVector)) return Finish(false,TEXT("could not mount the ladder"));
        Key(EKeys::W,true);
        Next(EStep::Mount,TEXT("landed one cut on the fleeing priest"));
        return;
    }
    if (Step==EStep::Mount)
    {
        if (GetActorLocation().Z<256.) return;
        Key(EKeys::W,false);
        Place(Sentry,{-2190.,-190.,518.15});
        Place(Acolyte,{-1790.,-190.,98.15});
        Place(Healer,{-1200.,-190.,98.15});
        Acolyte->HP -= 30.f;
        Healer->Alert(this);
        if (!Sentry->bAlerted || !Acolyte->bAlerted) return Finish(false,TEXT("both floors need the same incident"));
        Next(EStep::Support,TEXT("blocked the priest's route to a stronger upstairs protector"));
        return;
    }
    if (Step==EStep::Support)
    {
        if (!IsOnLadder() || Healer->IsOnLadder() || CanHitOnLadder(Healer) || Pos.X>-1100. ||
            FMath::Abs(Pos.Y-OrcenGallery::LadderY)>400.)
            return Finish(false,TEXT("priest entered knife range or abandoned the contested ladder"));
        if (Age<3.5f) return;
        if (Healer->PriestProtector()!=Acolyte || Healer->HealingTarget()!=Acolyte ||
            Acolyte->HP<Acolyte->MaxHP-20.f || Healer->GetVelocity().Size2D()>5.)
            return Finish(false,TEXT("expected stable support for the wounded guard on this side"));
        UE_LOG(LogTemp,Display,TEXT("Priest supported from %.1f cm away horizontally"),Healer->GetHorizontalDistanceTo(this));
        // Make the old fixed spot 270 cm behind the ladder too far from
        // the patient. The priest needs a different angle to keep healing.
        T.PriestHealRange = 220.f;
        Acolyte->SetActorLocation({-1715.,-425.,98.15});
        PreviousHP = Acolyte->HP = Acolyte->MaxHP-35.f;
        Next(EStep::Shift,TEXT("healed the nearer ally outside the player's reach"));
        return;
    }
    if (Step==EStep::Shift)
    {
        if (!IsOnLadder() || Healer->IsOnLadder() || CanHitOnLadder(Healer))
            return Finish(false,TEXT("priest stepped into a knife attack while changing support positions"));
        if (Age<3.5f) return;
        if (Healer->HealingTarget()!=Acolyte || Acolyte->HP<PreviousHP+4.f ||
            Healer->GetDistanceTo(Acolyte)>T.PriestHealRange || !Healer->HasSight(Acolyte))
            return Finish(false,TEXT("failed to adjust cover for the shorter healing range"));
        T.PriestHealRange = 600.f;
        Place(Acolyte,{1860.,190.,98.15});
        Place(Sentry,{-2065.,-335.,518.15});
        Place(Healer,{-1680.,-190.,98.15});
        PreviousHP = Sentry->HP = Sentry->MaxHP-40.f;
        Healer->Alert(this);
        Healer->HealNearby(.2f);
        if (Healer->GetDistanceTo(Sentry)>T.PriestHealRange || Healer->HasSight(Sentry) ||
            Healer->HealingTarget() || Sentry->HP!=PreviousHP)
            return Finish(false,TEXT("an in-range gallery guard behind the rail must remain unhealed"));
        Sentry->SetActorLocation(OrcenGallery::LadderTop());
        PreviousPos = Healer->GetActorLocation();
        Next(EStep::Overhead,TEXT("adjusted to short reach and respected solid rail cover"));
        return;
    }
    if (Step==EStep::Overhead)
    {
        if (!IsOnLadder() || Healer->IsOnLadder() || Pos.Z>105. || CanHitOnLadder(Healer) ||
            (Age>Dt*1.5f && Healer->HealingTarget()!=Sentry) || !Healer->HasSight(Sentry) || Travel>75.)
            return Finish(false,TEXT("left safe ground or lost the healing link through the opening"));
        if (Age<2.f) return;
        if (Sentry->HP<PreviousHP+9.f || Sentry->HP>PreviousHP+10.5f)
            return Finish(false,TEXT("expected two seconds of real healing from below"));
        Key(EKeys::S,true);
        Next(EStep::Camp,TEXT("healed the upstairs guard from safe ground through the open lip"));
        return;
    }
    if (Step==EStep::Camp)
    {
        if (IsOnLadder()) return;
        Key(EKeys::S,false);
        GetCharacterMovement()->DisableMovement();
        // A player standing in the opening is just as dangerous as one
        // on the rungs. The wounded guard is still within 6 m of the priest.
        Sentry->SetActorLocation({-2110.,-240.,518.15});
        SetActorLocation(OrcenGallery::LadderTop());
        Place(Healer,{-1705.,-190.,98.15});
        Healer->UpdateEnemy(T.DetectTime+.01f,this);
        PreviousPos = Healer->GetActorLocation();
        PreviousHP = Sentry->HP;
        Next(EStep::Challenge,TEXT("player now defends the opening on foot"));
        return;
    }
    if (Step==EStep::Challenge)
    {
        if (Age<3.f)
        {
            if (Healer->IsOnLadder() || !Healer->bHasContact || (Age>Dt*1.5f && Healer->HealingTarget()!=Sentry) || Travel>75.)
                return Finish(false,TEXT("priest abandoned safe healing below a defended landing"));
            return;
        }
        if (Sentry->HP<PreviousHP+14.f) return Finish(false,TEXT("expected steady healing while player held the landing"));
        SetActorLocation(Hidden);
        Sentry->SetActorLocation({-2230.,-190.,518.15});
        Next(EStep::Reopen,TEXT("held a useful healing line until the player left the opening"));
        return;
    }
    if (Step==EStep::Reopen)
    {
        if (!Healer->IsOnLadder() || Pos.Z<275.) return;
        SetActorLocation(OrcenGallery::LadderTop());
        if (bStay)
        {
            Sentry->SetActorLocation({-2110.,-240.,518.15});
            PreviousHP = Sentry->HP = 20.f;
        }
        bTurned = false;
        Next(EStep::Retreat,TEXT("player returned to block the exit after the priest started climbing"));
        return;
    }
    if (Step==EStep::Retreat)
    {
        if (Healer->IsOnLadder())
        {
            if (Healer->HealingTarget() || (bTurned && Healer->LadderInput()>0.f))
                return Finish(false,TEXT("priest healed or turned around again while retreating on the ladder"));
            if (!bTurned && Healer->LadderInput()<0.f)
            {
                bTurned=true;
                if (!bStay) SetActorLocation(Hidden);
            }
            return;
        }
        if (!bTurned || Pos.Z>105.) return Finish(false,TEXT("blocked priest did not return to the ground"));
        if (bStay) Next(EStep::Defended,TEXT("priest retreated with the player still blocking the exit"));
        else Next(EStep::Retry,TEXT("priest finished a single reversal after the blocker left"));
        return;
    }
    if (Step==EStep::Retry)
    {
        if (Age>.5f) return Finish(false,TEXT("priest delayed a safe retry on the empty ladder"));
        if (!Healer->IsOnLadder()) return;
        bStay=true;
        Next(EStep::Reopen,TEXT("priest immediately took the reopened crossing"));
        return;
    }
    if (Step==EStep::Defended)
    {
        // The floor can mask the player from the very foot of the ladder.
        // Recheck from a safer spot instead of mounting the same blocked exit.
        if (Healer->IsOnLadder() || Pos.Z>105.)
            return Finish(false,TEXT("priest climbed back into the same defended opening"));
        if (Age<5.f) return;
        if (Healer->HealingTarget()!=Sentry || Sentry->HP<PreviousHP+10.f || Travel>400.)
            return Finish(false,TEXT("failed to settle into safe healing after the blocked climb"));
        SetActorLocation(Hidden);
        Sentry->SetActorLocation({-2230.,-190.,518.15});
        Next(EStep::Rejoin,TEXT("priest regained a healing line instead of repeatedly climbing into danger"));
        return;
    }
    if (Step==EStep::Rejoin)
    {
        static bool Crossed = false;
        Crossed |= Healer->IsOnLadder();
        if (Healer->IsOnLadder() && (Healer->LadderInput()<0.f || Healer->HealingTarget()))
            return Finish(false,TEXT("unexpected retreat or healing during the second ascent"));
        if (Healer->IsOnLadder() || !OrcenGallery::Contains(Pos)) return;
        if (!Crossed || Healer->PriestProtector()!=Sentry)
            return Finish(false,TEXT("priest failed to rejoin the stronger protector by ladder"));
        SetActorLocation(Hidden);
        Place(Sentry,{-1500.,0.,98.15});
        Place(Heavy,{1540.,0.,98.15});
        Place(Acolyte,{-820.,520.,98.15});
        Place(Healer,{-380.,520.,98.15});
        Acolyte->HP -= 20.f;
        Healer->UpdateEnemy(.2f,this);
        if (Healer->HasSight(Acolyte) || Healer->HealingTarget() || Acolyte->HP!=Acolyte->MaxHP-20.f)
            return Finish(false,TEXT("healed through stone"));
        Place(Healer,{0.,0.,98.15});
        Acolyte->SetActorLocation({-830.,0.,98.15});
        PreviousHP = Acolyte->HP;
        Next(EStep::Aid,TEXT("full roster, reachable spawn, stone blocks healing"));
        return;
    }
    if (Step==EStep::Aid || Step==EStep::Shelter)
    {
        auto* Patient = Step==EStep::Aid ? Acolyte : Heavy;
        const float Gain = Patient->HP-PreviousHP;
        if (Gain<0.f || Gain>Dt*T.PriestHealRate+.001f ||
            (Gain>0.f && (Healer->HealingTarget()!=Patient || Healer->GetDistanceTo(Patient)>T.PriestHealRange+5.)))
            return Finish(false,TEXT("healing exceeded rate, reach or wrong patient"));
        PreviousHP = Patient->HP;
        bHealing |= Gain>0.f;
    }
    if (Step==EStep::Aid)
    {
        if (Healer->bAlerted || Healer->PriestProtector()) return Finish(false,TEXT("idle aid started combat"));
        if (!bHealing || Acolyte->HP<Acolyte->MaxHP-15.f) return;
        if (Pos.X>-220. || Acolyte->HP>=Acolyte->MaxHP) return Finish(false,TEXT("expected approach and gradual healing"));
        Acolyte->HP = Acolyte->MaxHP-.01f;
        Next(EStep::Cap,TEXT("idle priest approached and healed over multiple ticks"));
        return;
    }
    if (Step==EStep::Cap)
    {
        if (Age<.25f) return;
        if (Acolyte->HP!=Acolyte->MaxHP || Healer->HealingTarget())
            return Finish(false,TEXT("healing failed to stop at full health"));
        // A nearby listener should pursue a live report, not start an
        // area sweep until the priest loses sight or leaves earshot.
        T.AlertRadius = 850.f;
        SetActorLocation(Acolyte->GetActorLocation());
        Healer->Alert(this);
        Acolyte->BeginSweep();
        if (Healer->SeekingGuards() || !Acolyte->IsSearchLeader() ||
            Acolyte->ReportSourceId()!=7 || Acolyte->bFanningOut)
            return Finish(false,TEXT("nearby priest sighting must keep the guard in pursuit"));
        Healer->SetActorLocation({460.,0.,98.15});
        Acolyte->BeginSweep();
        if (!Acolyte->bFanningOut) return Finish(false,TEXT("distant priest blocked local search"));

        // The courtyard sentry is closer in a straight line, but getting
        // there would cost an entire ladder descent and another walk.
        const FVector Lower(-1300.,-190.,98.15), Upper(-2155.,-1200.,518.15);
        Place(Sentry,Lower);
        Place(Acolyte,Upper);
        Place(Heavy,{1450.,110.,98.15});
        Place(Healer,OrcenGallery::LadderTop());
        SetActorLocation(Hidden);
        Healer->Alert(this);
        Healer->UpdateEnemy(.05f,this);
        if (Healer->GetDistanceTo(Sentry)>=Healer->GetDistanceTo(Acolyte) ||
            !Healer->SeekingGuards() || !Healer->PriestGoal().Equals(Upper,1.))
            return Finish(false,TEXT("failed to choose the shorter walk over a shorter straight-line distance"));

        // The first post is in earshot of the failed call. Only the far
        // patrol endpoint is worth trying until the priest sees the body.
        Place(Sentry,Post);
        Sentry->PatrolEnd={0.,0.,98.15};
        Sentry->Kill();
        Place(Acolyte,{1450.,-110.,98.15});
        Place(Heavy,{1450.,110.,98.15});
        // Both guards start beside a shared duty post, in equal earshot.
        Acolyte->Home = Acolyte->PatrolEnd = Heavy->Home = Heavy->PatrolEnd = {1450.,0.,98.15};
        Place(Healer,{-980.,0.,98.15});
        SetActorLocation(Report);
        Healer->UpdateEnemy(T.DetectTime+.05f,this);
        if (!Healer->SeekingGuards() || !Healer->PriestGoal().Equals(Sentry->PatrolEnd,1.) || Healer->HasSeenBody(Sentry) ||
            !Healer->bRecognizedPlayer || Acolyte->bAlerted || Heavy->bAlerted)
            return Finish(false,TEXT("failed call must skip the nearby post without knowing the guard is dead"));
        SetActorLocation(Hidden);
        Healer->SetActorRotation(FRotator::ZeroRotator);
        Healer->UpdateEnemy(.05f,this);
        if (!Healer->HasSeenBody(Sentry) || !Healer->PriestGoal().Equals(Heavy->Home,1.) || !Healer->SeekingGuards())
            return Finish(false,TEXT("seeing the fallen sentry must rule out the rest of that patrol"));
        Next(EStep::Relay,TEXT("chose the shorter walk, skipped an unanswered post and recognized the fallen guard"));
        return;
    }
    if (Step==EStep::Relay)
    {
        bVisited |= FVector::Dist2D(Pos,Post)<120.;
        if (Pos.X<-990.) return Finish(false,TEXT("chased the player instead of seeking help"));
        if (!Heavy->bAlerted && !Acolyte->bAlerted) return;
        if (!bVisited || Healer->SeekingGuards() || Healer->GetDistanceTo(Heavy)>T.AlertRadius+20. ||
            !Heavy->bAlerted || !Acolyte->bAlerted || Heavy->bHasContact || Heavy->bRecognizedPlayer ||
            Heavy->ReportSourceId()!=7 || !Heavy->LastKnown.Equals(Report,1.) || !Acolyte->LastKnown.Equals(Report,1.))
            return Finish(false,TEXT("expected a local report of the original sighting past the dead post"));
        Heavy->HP -= 45.f;
        PreviousHP = Heavy->HP;
        bHealing = false;
        Next(EStep::Shelter,TEXT("ran past the dead post and called two guards within earshot"));
        return;
    }
    if (Step==EStep::Shelter)
    {
        if (Healer->PriestProtector()!=Heavy || !bHealing || Heavy->HP<Heavy->MaxHP-40.f) return;
        const FVector Behind = (Heavy->GetActorLocation()-Report).GetSafeNormal2D();
        if ((Pos-Heavy->GetActorLocation()).Dot(Behind)<100.) return;
        if (Healer->GetDistanceTo(Heavy)>350.) return Finish(false,TEXT("not sheltering near the heavy"));
        if (Healer->GetVelocity().Size2D()>1.) return;
        Next(EStep::Hold,TEXT("took cover behind the heavy and healed during combat"));
        return;
    }
    if (Step==EStep::Hold)
    {
        // Small lateral feints and the heavy's changes of facing should
        // not send the priest dashing between shoulders.
        Heavy->SetActorRotation(FRotator(0.,Age*180.,0.));
        SetActorLocation(Heavy->GetActorLocation()+FVector(-600.,170.*FMath::Sin(5.*Age),0.));
        Healer->Alert(this);
        if (Healer->PriestProtector()!=Heavy || Pos.X<Heavy->GetActorLocation().X+100. || Travel>75.)
            return Finish(false,TEXT("gave up good cover to chase a small change in angle"));
        if (Age<2.5f) return;
        UE_LOG(LogTemp,Display,TEXT("Priest travelled %.1f cm during 2.5 s of feints"),Travel);
        SetActorLocation(Heavy->GetActorLocation()+FVector(475.,0.,0.));
        Healer->Alert(this);
        Next(EStep::Flank,TEXT("held combat cover while the heavy turned and the player feinted"));
        return;
    }
    if (Step==EStep::Flank)
    {
        const FVector Offset=Pos-Heavy->GetActorLocation();
        if (Healer->PriestProtector()!=Heavy || Healer->GetVelocity().Size2D()>360.)
            return Finish(false,TEXT("sprinted or lost the protector during a close reposition"));
        if (Offset.X>-115. || FMath::Abs(Offset.Y)>100. || Offset.Size2D()>325.) return;
        // 14:22:37 at 44.51 s. A report sent the heavy up the west
        // ladder, but the priest took the far stair and missed the search.
        Place(Acolyte,{1310.,0.,98.15});
        Place(Heavy,{-1872.936,-180.311,98.15});
        Place(Healer,{-1555.823,-58.274,98.15});
        Heavy->SetActorTickEnabled(true);
        Heavy->HP-=90.f;
        SetActorLocation({-2069.295,-302.27,518.15});
        Healer->Alert(this);
        SetActorLocation(Hidden);
        Next(EStep::Up,TEXT("changed sides to keep the heavy between priest and flanking player"));
        return;
    }
    if (Step==EStep::Up || Step==EStep::Down)
    {
        const bool bUp = Step==EStep::Up;
        const FVector Leader = Heavy->GetActorLocation();
        if (Pos.X>-1300. || FMath::Abs(Pos.Y-OrcenGallery::LadderY)>700. || Healer->IsLadderAttacking())
            return Finish(false,TEXT("priest detoured to the stairs or attacked on the ladder"));
        if (Healer->IsOnLadder())
        {
            if (Healer->HealingTarget()) return Finish(false,TEXT("priest healed while climbing"));
            bMidway |= Pos.Z>230. && Pos.Z<380. && FMath::Abs(Pos.Y-OrcenGallery::LadderY)<2.;
            if (Heavy->IsOnLadder())
            {
                bShared = true;
                FVector Gap = Leader-Pos;
                Gap.Z=FMath::Max(0.,FMath::Abs(Gap.Z)-114.);
                if (Gap.Size()<77.9 || (Leader.Z-Pos.Z)*(bUp ? 1. : -1.)<=0.)
                    return Finish(false,TEXT("priest overlapped or passed the heavy on shared rungs"));
            }
            return;
        }
        const FVector Landing = bUp ? OrcenGallery::LadderTop() : OrcenGallery::LadderFoot();
        if (FMath::Abs(Pos.Z-Landing.Z)>4. || Healer->IsAirborne() || Heavy->IsOnLadder()) return;
        if (!bShared || !bMidway || Healer->PriestProtector()!=Heavy || FMath::Abs(Leader.Z-Pos.Z)>5.)
            return Finish(false,TEXT("expected a shared ladder crossing behind the heavy"));
        if (Healer->HealingTarget()!=Heavy) return;
        if (bUp)
        {
            bShared=bMidway=false;
            SetActorLocation({-1550.,-190.,98.15});
            Heavy->Alert(this);
            SetActorLocation(Hidden);
            Next(EStep::Down,TEXT("priest trailed the heavy up the ladder and resumed healing on the gallery"));
            return;
        }
        Heavy->SetActorTickEnabled(false);
        // Start a new sweep on the gallery with an acolyte leading and
        // the heavy nearby. Stage everyone before sampling the new leader.
        Acolyte->LeaveSearch();
        Heavy->LeaveSearch();
        Place(Acolyte,ScanPoint);
        Place(Heavy,ScanPoint+FVector(240.,235.,0.));
        Healer->SetActorLocation(ScanPoint+FVector(390.,0.,0.));
        Healer->ConsumeMovementInputVector();
        Healer->GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(Acolyte->GetActorLocation());
        Acolyte->Alert(this);
        SetActorLocation(Hidden);
        Acolyte->bHasContact = false;
        Acolyte->BeginSweep();
        if (!Acolyte->IsSearchLeader() || !Acolyte->bFanningOut || Heavy->SearchLeader()!=Acolyte)
            return Finish(false,TEXT("expected a live acolyte-led sweep"));
        Next(EStep::Search,TEXT("priest trailed the heavy back down and resumed healing in the courtyard"));
        return;
    }
    if (Step==EStep::Search)
    {
        if (Healer->PriestProtector()!=Acolyte || Healer->GetDistanceTo(Acolyte)>350. ||
            Healer->GetVelocity().Size2D()>1.) return;
        // The stationary leader faces west. Sample a cell behind the guard
        // from the priest's position, using the actual escort update path.
        const FVector Cell = ScanPoint + FVector(100.,0.,0.);
        const int32 Index = Acolyte->CoveragePoints().IndexOfByPredicate([&](const FVector& Point)
            { return Point.Equals(Cell,1.); });
        if (Index == INDEX_NONE) return Finish(false,TEXT("missing gallery sample behind the search leader"));
        const float Radius = Acolyte->CoverageRadius(), Deadline = Acolyte->SearchSecondsLeft();
        const FRotator PreviousFacing = Healer->GetActorRotation(), TowardCell = (Cell-Pos).Rotation();
        for (int32 Batch = 0; Batch < 32 && !Acolyte->SearchCellSeen(Cell); ++Batch)
        {
            Healer->SetActorRotation(TowardCell);
            Healer->UpdateEnemy(.12f,this);
        }
        using OrcenCoverage::EDebugMark;
        Healer->SetActorRotation(TowardCell);
        const auto Looking = OrcenCoverage::DebugMarkAt(*Acolyte,Cell);
        Healer->SetActorRotation(TowardCell + FRotator(0.,180.,0.));
        const auto Turned = OrcenCoverage::DebugMarkAt(*Acolyte,Cell);
        Healer->SetActorRotation(PreviousFacing);
        if (Acolyte->CoverageSamples()[Index] != Healer->GuardId || Healer->SearchContribution() <= 0 ||
            Looking != EDebugMark::Visible || Turned != EDebugMark::Past)
            return Finish(false,TEXT("priest sight contributes live and historical coverage to the shared map"));
        if (Healer->bFanningOut || Healer->SearchPartyId() || !Healer->CoverageSamples().IsEmpty() ||
            Radius != Acolyte->CoverageRadius() || Deadline != Acolyte->SearchSecondsLeft())
            return Finish(false,TEXT("priest sight changed the party size, deadline, or sector ownership"));
        // 22:49:49, encounter two. Replay the stationary leader's 346°
        // scan on the gallery. The old priest ran 527 cm in 1.01 seconds.
        Acolyte->SetActorRotation(FRotator(0.,-147.,0.));
        Next(EStep::Scan,TEXT("followed the search leader and shared gallery coverage while escorting"));
        return;
    }
    if (Step==EStep::Scan)
    {
        Acolyte->SetActorRotation(FRotator(0.,-147.+346.*Age/1.01,0.));
        if (Age<1.01f) return;
        UE_LOG(LogTemp,Display,TEXT("Priest travelled %.1f cm during 346-degree scan"),Travel);
        if (Healer->PriestProtector()!=Acolyte || Travel>50.)
            return Finish(false,TEXT("circled the stationary search leader during a scan"));
        Next(EStep::Trail,TEXT("held station through a full search scan"));
        return;
    }
    if (Step==EStep::Trail)
    {
        // Move west at search speed while looking east. Follow the path
        // of the leader, even when their gaze points the other way.
        Acolyte->SetActorLocationAndRotation(ScanPoint-FVector(Age*235.,0.,0.),FRotator::ZeroRotator);
        if (Healer->GetVelocity().Size2D()>360.) return Finish(false,TEXT("sprinted behind a walking leader"));
        if (Age<2.f) return;
        const FVector Offset=Pos-Acolyte->GetActorLocation();
        UE_LOG(LogTemp,Display,TEXT("Priest trailed by %.1f cm after 2 s walking west"),Offset.X);
        if (Healer->PriestProtector()!=Acolyte || Offset.X<125. || Offset.X>340. || FMath::Abs(Offset.Y)>95.)
            return Finish(false,TEXT("followed facing instead of travel direction"));
        Acolyte->HP -= 20.f;
        Healer->UpdateEnemy(.2f,this);
        if (Healer->HealingTarget()!=Acolyte || Acolyte->HP<=Acolyte->MaxHP-20.f)
            return Finish(false,TEXT("did not heal while following the leader"));
        PreviousHP = Acolyte->HP;
        Healer->ReceiveHit(this,Healer->HP);
        Next(EStep::Death,TEXT("followed and healed the search leader instead of taking a sector"));
        return;
    }
    if (Age<.75f) return;
    return Finish(!Healer->IsAlive() && !Healer->HealingTarget() && Acolyte->HP==PreviousHP,
        TEXT("healing ends on death"));
}
#endif
