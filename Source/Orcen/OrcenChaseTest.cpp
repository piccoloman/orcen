#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenVision.h"
#include "OrcenVisuals.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

// Replay the contact and separation from the 14:57:43 capture. The first
// checks use its positions. The second part tests the team's timing in ticks.
void AOrcenFighter::RunChaseTest()
{
    static int32 Frame = 0, Failures = 0;
    static float ElapsedCall = 0.f;
    static bool bPrivate = true;
    if (++Frame < 4) return;
    auto Check = [](bool bOK, const TCHAR* What)
    {
        if (!bOK) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CHASE_TEST %s %s"),bOK ? TEXT("ok") : TEXT("FAIL"),What);
    };
    auto Finish = []()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CHASE_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    AOrcenFighter* G[8] = {};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->GuardId > 0 && It->GuardId <= 7) G[It->GuardId] = *It;
    auto* Ground = G[2];
    auto* Above = G[5];
    if (!Ground || !Above) { Check(false,TEXT("both acolytes present")); Finish(); return; }
    auto Place = [](AOrcenFighter* Guard, FVector At, double Facing)
    {
        Guard->SetActorLocationAndRotation(At, FRotator(0,Facing,0));
        Guard->ConsumeMovementInputVector();
        Guard->GetCharacterMovement()->StopMovementImmediately();
        Guard->SetAction(EOrcenAction::Idle);
    };
    const FVector First(-1619.003,-468.022,98.15);
    const FVector Revision(-1154.828,-502.533,98.15);
    const FVector Later(-1151.392,-383.,98.15);
    const FOrcenTuning& T = OrcenTuning();
    if (Frame == 4)
    {
        for (int32 I = 1; I <= 7; ++I)
        {
            if (!G[I]) { Check(false,TEXT("full roster present")); Finish(); return; }
            G[I]->SetActorTickEnabled(false);
            Place(G[I], {2050.,I*100.,518.15}, 0.);
        }
        Check(T.ChaseReaction == .30f && T.ChaseCallInterval == 1.25f,TEXT("default reaction and spacing"));
        SetActorLocation(First);
        bCrouchedStance = true;
        // On frame four the original spawn drop can still be in progress.
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        GetCharacterMovement()->StopMovementImmediately();
        FindComponentByClass<UOrcenVisuals>()->TickComponent(.25f,LEVELTICK_All,nullptr);
        Place(Above, {-1011.,-1495.,518.15}, 120.);
        Check(!Above->HasSight(this),TEXT("the solid parapet blocks the old view into the courtyard"));
        Place(Above,{-2045.,-155.,518.15},-36.);
        Place(Ground,{-2150.,1000.,98.15},-124.);
        bool HeadOnly=false;
        const auto AboveVision = OrcenVision::Evaluate(Above->GetActorForwardVector(),First-Above->GetActorLocation(),T);
        const auto GroundVision = OrcenVision::Evaluate(Ground->GetActorForwardVector(),First-Ground->GetActorLocation(),T);
        Check(Above->HasSight(this,false,&HeadOnly) && !HeadOnly &&
            FMath::IsNearlyEqual(AboveVision.Rate,T.SightRate) && GroundVision.Rate <= 0.f &&
            Above->GetDistanceTo(Ground) < T.AlertRadius, TEXT("only the guard at the ladder gap can see the crouched player"));
        Above->UpdateEnemy(T.DetectTime*2.f-.01f,this);
        Check(!Ground->bAlerted && !Above->bHasContact,TEXT("an incomplete crouched sighting stays private"));
        Above->UpdateEnemy(.02f,this);
        Check(Above->bHasContact && Above->IsCalling() && Ground->IsListening() && Ground->ReportSourceId() == 5 &&
            Ground->LastKnown.Equals(First) && !Ground->bHasContact && !Ground->bRecognizedPlayer,
            TEXT("first call grants a fixed destination without visual recognition"));
        Ground->UpdateEnemy(1.4f,this);
        SetActorLocation({-1156.56,-475.223,98.15});
        Place(Above,{102.,-1146.,98.15},152.);
        Place(Ground,{-1640.,-620.,98.15},0.);
        Above->UpdateEnemy(.01f,this);
        Check(Above->bHasContact && Above->GetDistanceTo(Ground) > T.AlertRadius &&
            !Ground->IsListening() && Ground->LastKnown.Equals(First),TEXT("a second sighting 18 m away is out of earshot"));
        SetActorLocation(Revision);
        Place(Above,{-264.,-960.,98.15},152.);
        Place(Ground,{-1389.,-635.,98.15},0.);
        Above->UpdateEnemy(.01f,this);
        Check(!Ground->IsListening() && Above->SearchPartyId()!=Ground->SearchPartyId(),
            TEXT("moving into earshot does not itself send a new sighting"));
        Above->UpdatePartyCommunication(T.ChaseCallInterval);
        Check(Above->bHasContact && !Ground->HasSight(this) && Ground->IsListening() && Ground->LastKnown.Equals(First),
            TEXT("blind helper reacts to a fresh call while the tomb still blocks its view"));
        SetActorLocation(Later);
        return;
    }
    const float Dt = GetWorld()->GetDeltaSeconds();
    Above->UpdateEnemy(Dt,this);
    Ground->UpdateEnemy(Dt,this);
    ElapsedCall += Dt;
    if (ElapsedCall < T.ChaseReaction - .00001f)
    {
        bPrivate &= Ground->IsListening() && !Ground->bHasContact && Ground->LastKnown.Equals(First) &&
            Ground->GetPendingMovementInputVector().IsNearlyZero();
        return;
    }
    Check(bPrivate && !Ground->IsListening() && Ground->LastKnown.Equals(Revision) &&
        Above->LastKnown.Equals(Later) && !Ground->bRecognizedPlayer,
        TEXT("a brief pause delivers exactly the spoken location, never the caller's live position"));
    Ground->UpdateEnemy(.6f,this);
    Above->UpdateEnemy(.01f,this);
    Check(!Ground->IsListening() && Ground->LastKnown.Equals(Revision),TEXT("another update must wait for its interval"));
    Ground->UpdateEnemy(.4f,this);
    Above->UpdateEnemy(.01f,this);
    Check(Ground->IsListening(),TEXT("a changed position can be called again after the interval"));
    SetActorLocation({-1660.,-725.,98.15});
    Place(Ground,{-1830.,-725.,98.15},0.);
    Ground->bRecognizedPlayer = true;
    Ground->UpdateEnemy(.01f,this);
    const FVector Direct = GetActorLocation();
    Check(Ground->bHasContact && !Ground->IsListening() && Ground->ReportSourceId() == 0 &&
        Ground->LastKnown.Equals(Direct) && Ground->SearchLeader() == Above && Above->bHasContact,
        TEXT("personal contact supersedes an unfinished call without displacing a leader who still sees the player"));
    SetActorLocation(Revision);
    Place(Ground,{-1389.,-635.,98.15},0.);
    Ground->UpdateEnemy(.40f,this);
    Above->UpdateEnemy(.02f,this);
    Check(!Ground->bHasContact && !Ground->IsListening() && Ground->LastKnown.Equals(Direct) &&
        !Ground->GetPendingMovementInputVector().IsNearlyZero(),TEXT("after losing sight, head toward the last personal observation first"));
    Ground->UpdateEnemy(.06f,this);
    Above->UpdateEnemy(.01f,this);
    Check(Ground->IsListening() && Ground->LastKnown.Equals(Direct),TEXT("a caller may redirect a guard after its short pursuit"));
    SetActorLocation(Later);
    Above->UpdateEnemy(.01f,this);
    Above->Kill();
    Ground->UpdateEnemy(T.ChaseReaction,this);
    Check(Ground->IsSearchLeader() && Ground->LastKnown.Equals(Revision) && !Ground->bHasContact,
        TEXT("a fallen witness can only leave the report already sent"));
    SetActorLocation({2050.,0.,98.15});
    Place(Ground, Revision,0.);
    Ground->UpdateEnemy(.35f,this);
    Check(Ground->bInspecting && Ground->LastKnown.Equals(Revision) && Ground->InvestigatedBodies.Contains(Above) &&
        Ground->SearchSecondsLeft() == T.SearchTime + T.SearchTime / 3.f,
        TEXT("seeing the fallen witness extends the search at the location the survivor actually received"));
    Ground->EndSearch();
    auto* Heavy = G[3];
    // Put the new sighting beyond every cone of the former lead at its
    // old report. The new witness can still return within shouting range.
    const FVector OldSpot(-850.,0.,98.15), FarSpot(1700.,0.,98.15);
    Place(Ground,{-1150.,0.,98.15},0.);
    Place(Heavy,{-200.,0.,98.15},180.);
    SetActorLocation(OldSpot);
    Ground->UpdateEnemy(.02f,this);
    const int32 Chase = Ground->SearchPartyId();
    Check(Chase && Ground->IsSearchLeader() && Heavy->IsListening(),TEXT("a second chase starts with the acolyte leading"));
    Place(Ground,{-2050.,0.,98.15},0.);
    Place(Heavy,{900.,0.,98.15},0.);
    Place(G[1],{-1330.,-300.,98.15},180.);
    SetActorLocation(FarSpot);
    Ground->UpdateEnemy(.05f,this);
    Check(!Ground->bHasContact && Ground->IsSearchLeader(),TEXT("losing sight alone does not change leadership"));
    Heavy->UpdateEnemy(.6f,this);
    const int32 LocalChase = Heavy->SearchPartyId();
    Check(Heavy->IsSearchLeader() && Heavy->bHasContact && LocalChase && LocalChase != Chase &&
        Ground->IsSearchLeader() && !Ground->IsListening() && Ground->LastKnown.Equals(OldSpot) &&
        Ground->SearchDestination().Equals(OldSpot),TEXT("new witness leads a separate pursuit without updating an unheard report"));
    Place(Ground,OldSpot,0.);
    Ground->UpdateEnemy(1.35f,this);
    Ground->UpdateEnemy(.3f,this);
    Check(Heavy->IsSearchLeader() && Heavy->SearchPartyId() == LocalChase && Heavy->bHasContact &&
        Ground->bInspecting && Ground->SearchPartyId() == Chase && Ground->LastKnown.Equals(OldSpot) &&
        FVector::Dist(OldSpot,FarSpot) > OrcenVision::MaxRange(T) &&
        !Ground->bCanCall && !G[1]->bSearching && !G[1]->SearchPartyId(),
        TEXT("inspecting an old sighting leaves the nearby patrol alone"));
    Place(Heavy,{450.,0.,98.15},0.);
    Heavy->UpdateEnemy(.02f,this);
    Heavy->UpdatePartyCommunication(T.ChaseCallInterval);
    Check(Ground->SearchPartyId() == Chase && Ground->IsListening() && Ground->LastKnown.Equals(OldSpot),
        TEXT("a searcher keeps its own report while reacting to the periodic call"));
    Ground->AdvanceChaseCall(T.ChaseReaction);
    Check(Ground->SearchPartyId() == LocalChase && !Ground->IsListening() && !Ground->bHasContact &&
        Ground->LastKnown.Equals(FarSpot) && !Ground->bSearching && Ground->SearchCoverageCount() == 0,
        TEXT("after hearing the call the searcher rejoins the pursuit"));
    Ground->EndSearch();
    G[1]->LeaveSearch();
    // This time the new leader loses sight before the former lead arrives.
    // Keep the other guards outside both call radii.
    for (int32 I : {1,4,6,7})
    {
        // Ending a local search no longer clears the independent groups.
        G[I]->LeaveSearch();
        Place(G[I],{-900.+I*220.,1900.,518.15},180.);
    }
    Place(Ground,{-1800.,0.,98.15},0.);
    Place(Heavy,{-300.,0.,98.15},0.);
    SetActorLocation(OldSpot);
    Ground->Alert(this);
    const int32 Second = Ground->SearchPartyId();
    Place(Heavy,{900.,0.,98.15},0.);
    SetActorLocation(FarSpot);
    Ground->UpdateEnemy(.05f,this);
    Heavy->UpdateEnemy(.1f,this);
    Place(Heavy,FarSpot,0.);
    SetActorLocation({-2200.,-1800.,98.15});
    Heavy->UpdateEnemy(.35f,this);
    Ground->UpdateEnemy(.2f,this);
    Check(Heavy->IsSearchLeader() && Heavy->bInspecting && Heavy->SearchPartyId() != Second &&
        Heavy->LastKnown.Equals(FarSpot) && Ground->bAlerted && !Ground->bSearching &&
        Ground->SearchPartyId() == Second && !Ground->IsListening() && Ground->LastKnown.Equals(OldSpot) &&
        Ground->SearchDestination().Equals(OldSpot) && !Ground->GetPendingMovementInputVector().IsNearlyZero(),
        TEXT("starting the new sweep leaves a distant former lead en route to its own observation"));
    Ground->EndSearch();
    Heavy->EndSearch();

    const FVector Report(0.,0.,98.15);
    // One guard sees the player arriving. The other looks back along
    // the same path only after the player has stopped, then arrives first.
    for (bool bNearby : {true,false})
    {
        Place(Ground,{-600.,0.,98.15},0.);
        Place(Heavy,{1500.,0.,98.15},180.);
        SetActorLocation(Report);
        GetCharacterMovement()->Velocity = FVector(180.,0.,0.);
        Ground->UpdateEnemy(.05f,this);
        GetCharacterMovement()->StopMovementImmediately();
        Ground->UpdateEnemy(.05f,this);
        Place(Heavy,{500.,0.,98.15},180.);
        Heavy->UpdateEnemy(.05f,this);
        Check(Ground->bHasContact && Heavy->bHasContact && Ground->LastKnown.Equals(Heavy->LastKnown) &&
            Ground->SearchHeading.X > .99 && Heavy->SearchHeading.X < -.99 &&
            Ground->HasObservedHeading() && !Heavy->HasObservedHeading(),
            TEXT("a late stationary sighting can give the opposite bearing at the very same point"));
        SetActorLocation({0.,-2200.,98.15});
        if (!bNearby) Place(Ground,{-1800.,0.,98.15},0.);
        Ground->UpdateEnemy(.35f,this);
        Place(Heavy,Report,180.);
        Heavy->UpdateEnemy(.35f,this);
        Check(Heavy->bInspecting && Heavy->IsSearchLeader() &&
            (bNearby ? Heavy->SearchHeading.X > .99 : Heavy->SearchHeading.X < -.99),
            bNearby ? TEXT("the first arrival follows the movement its nearby teammate saw") :
                TEXT("a distant witness cannot silently correct the inspector's estimate"));
        Heavy->EndSearch();
        Ground->LeaveSearch();
    }

    // Feed the same 26 seconds of approach time to a pinned leader and a
    // helper making slow, steady progress. Both lose sight on the first step.
    Place(Ground,{-300.,0.,98.15},0.);
    Place(Heavy,{1250.,0.,98.15},180.);
    SetActorLocation(Report);
    Ground->Alert(this);
    Heavy->Alert(this);
    const int32 LongChase = Ground->SearchPartyId();
    SetActorLocation({0.,-2200.,98.15});
    bool bAdvancing = true, bPinned = true;
    for (int32 I = 1; I <= 52; ++I)
    {
        Place(Heavy,{1250.-18.*I,0.,98.15},180.);
        Heavy->UpdateEnemy(.5f,this);
        if (Ground->bAlerted) Ground->UpdateEnemy(.5f,this);
        if (I < 48) bPinned &= Ground->IsSearchLeader() && Ground->SearchPartyId() == LongChase;
        Ground->ConsumeMovementInputVector();
        bAdvancing &= Heavy->bAlerted && !Heavy->bSearching && Heavy->SearchPartyId() == LongChase &&
            Heavy->LastKnown.Equals(Report) && !Heavy->GetPendingMovementInputVector().IsNearlyZero();
    }
    Check(bPinned && !Ground->SearchPartyId() && Ground->bHeadingHome && Heavy->IsSearchLeader(),
        TEXT("24 seconds of no progress releases just the stranded leader"));
    Check(bAdvancing,TEXT("the approaching guard keeps moving to its report past 24 seconds"));
    Place(Heavy,Report,180.);
    Heavy->UpdateEnemy(.35f,this);
    Check(Heavy->bInspecting && Heavy->SearchPartyId() == LongChase && Heavy->SearchSecondsLeft() > 0.f,
        TEXT("the advancing successor can still start a full investigation on arrival"));

    // Two branches from the same sighting. An active sound searcher can
    // pass it to the heavy's former helper. The idle caster cannot pass it
    // to the sentry standing the same distance away on the opposite side.
    OrcenTuning().AlertRadius = 900.f;
    auto* Relay = G[1];
    auto* Idle = G[4];
    auto* Far = G[6];
    Place(Ground,{-120.,0.,98.15},180.);
    Ground->JoinSearch(Heavy->Party);
    Ground->UpdateEnemy(.05f,this);
    Heavy->RecordSearchCoverage(.12f);
    const float Left = Heavy->SearchSecondsLeft();
    Check(Ground->bFanningOut && Ground->SearchLeader() == Heavy && Heavy->SearchCoverageCount() > 0,
        TEXT("the returning acolyte joins the inspection before its leader sees the player again"));
    Place(Ground,{-1600.,0.,98.15},180.);
    Place(Relay,{-800.,0.,98.15},180.);
    Place(Idle,{800.,0.,98.15},0.);
    Place(Far,{1600.,0.,98.15},0.);
    Relay->Investigate(Relay->GetActorLocation());
    Relay->BeginSweep();
    Check(Relay->bFanningOut && !Relay->SearchPartyId() && !Idle->bSearching && !Far->bAlerted,
        TEXT("a separate sound search and an idle patrol are in earshot of the witness"));
    const FVector Spoken(370.,0.,98.15);
    SetActorLocation(Spoken);
    GetCharacterMovement()->Velocity = FVector(0,380,0);
    Heavy->SetActorRotation(FRotator::ZeroRotator);
    Heavy->Alert(this);
    const int32 Fresh = Heavy->SearchPartyId();
    Check(Fresh && Fresh != LongChase && Heavy->IsSearchLeader() && Relay->IsListening() &&
        Idle->IsListening() && Relay->ReportSourceId() == 3 && Idle->ReportSourceId() == 3 &&
        Relay->SearchPartyId() == Fresh && Idle->SearchPartyId() == Fresh,
        TEXT("the departing leader calls only the nearby searcher and patrol into a new pursuit"));
    const int32 Separated = Ground->SearchPartyId();
    Check(Ground->IsSearchLeader() && Separated && Separated != LongChase && Ground->bFanningOut &&
        Ground->LastKnown.Equals(Report) && Ground->SearchCoverageCount() > 0 && Ground->SearchSecondsLeft() == Left,
        TEXT("the distant helper inherits the old search map and deadline without receiving the sighting"));
    const FVector Moved(580.,0.,98.15);
    SetActorLocation(Moved);
    GetCharacterMovement()->Velocity = FVector(380,0,0);
    Heavy->Alert(this);
    GetCharacterMovement()->StopMovementImmediately();
    SetActorLocation({0.,-2200.,98.15});
    Relay->UpdateEnemy(T.ChaseReaction-.01f,this);
    Idle->UpdateEnemy(T.ChaseReaction,this);
    Idle->CallNearby();
    Check(Relay->IsListening() && !Ground->IsListening() && Ground->SearchPartyId() == Separated &&
        !Idle->IsListening() && !Far->SearchPartyId() && !Far->bAlerted,
        TEXT("no early second hop and no patrol relay after its reaction completes"));
    Relay->UpdateEnemy(.01f,this);
    Check(Heavy->LastKnown.Equals(Moved) && !Relay->IsListening() && Ground->IsListening() &&
        Ground->SearchPartyId() == Fresh && Ground->ReportSourceId() == 1 && Ground->LastKnown.Equals(Spoken) &&
        Ground->InitialSearchHeading().Y > .99 && !Ground->bHasContact,
        TEXT("the active searcher relays the original point and heading after one reaction"));
    Ground->UpdateEnemy(T.ChaseReaction-.01f,this);
    Check(Ground->IsListening() && Ground->GetPendingMovementInputVector().IsNearlyZero(),
        TEXT("the next listener pays its own full reaction delay"));

    // Bring the caster back in range with a newer first-hand observation.
    // Let the ordinary post-sighting grace lapse before the old relay arrives.
    Place(Idle,{-2220.,0.,98.15},0.);
    const FVector Newest(-2070.,0.,98.15);
    SetActorLocation(Newest);
    Idle->Alert(this);
    SetActorLocation({0.,-2200.,98.15});
    Idle->UpdateEnemy(.5f,this);
    Place(Far,{-1600.,760.,98.15},180.);
    Ground->UpdateEnemy(.01f,this);
    Check(!Ground->IsListening() && Far->IsListening() && Far->ReportSourceId() == 2 &&
        Far->LastKnown.Equals(Spoken) && Far->InitialSearchHeading().Y > .99 && !Far->bRecognizedPlayer,
        TEXT("the former helper relays only after its own reaction, preserving the observation"));
    Check(!Idle->bHasContact && !Idle->IsListening() && Idle->LastKnown.Equals(Newest) &&
        !Relay->IsListening() && Relay->ReportSourceId() == 3 && Relay->LastKnown.Equals(Spoken),
        TEXT("an old relay neither overrides newer evidence nor bounces to its sender"));
    Heavy->EndSearch();

    // A short pursuit can reach inspection before the first shout finishes.
    Place(Idle,{1750.,0.,98.15},180.);
    Place(Far,{2200.,0.,98.15},180.);
    Place(Heavy,{-150.,0.,98.15},0.);
    Place(Relay,{-800.,0.,98.15},180.);
    Place(Ground,{-1600.,0.,98.15},180.);
    Relay->Investigate(Relay->GetActorLocation());
    Relay->BeginSweep();
    SetActorLocation(Report);
    Heavy->Alert(this);
    Place(Heavy,Report,0.);
    SetActorLocation({0.,-2200.,98.15});
    Heavy->UpdateEnemy(.25f,this);
    Relay->UpdateEnemy(T.ChaseReaction-.01f,this);
    Check(Heavy->bInspecting && Relay->IsListening() && !Ground->SearchPartyId(),
        TEXT("arrival at the report preserves a reaction already underway"));
    Relay->UpdateEnemy(.01f,this);
    const int32 Sweep = Heavy->SearchPartyId();
    Check(Ground->IsListening() && Ground->ReportSourceId() == 1 && Ground->SearchPartyId() == Sweep &&
        Ground->LastKnown.Equals(Report) && !Ground->bHasContact,
        TEXT("a relay in flight reaches its own neighbors after inspection starts"));
    Ground->UpdateEnemy(T.ChaseReaction,this);
    Check(!Ground->IsListening() && Ground->bSearching && !Ground->bFanningOut &&
        Ground->SearchPartyId() == Sweep && Ground->SearchSecondsLeft() == Heavy->SearchSecondsLeft(),
        TEXT("the distant listener joins the running search after its own delay"));

    // A priest can rally the two eastern patrols without cancelling the
    // western team's search or taking command of the fresh pursuit.
    auto* Healer = G[7];
    Healer->LeaveSearch();
    Place(Healer,{2000.,0.,98.15},180.);
    SetActorLocation({1450.,0.,98.15});
    Healer->Alert(this);
    Check(Healer->bHasContact && !Healer->SearchPartyId() && Idle->IsListening() && Far->IsListening() &&
        Idle->ReportSourceId() == 7 && Far->ReportSourceId() == 7 && Idle->SearchPartyId() != Sweep &&
        Idle->SearchPartyId() == Far->SearchPartyId() && Heavy->SearchPartyId() == Sweep &&
        Heavy->bInspecting && Heavy->LastKnown.Equals(Report) && !Heavy->IsListening(),
        TEXT("a priest sighting starts a local pursuit while the distant inspection continues"));

    Ground->EndSearch();
    Idle->EndSearch();
    const FVector Corner(-2167.982,-1405.681,518.15);
    Place(Ground,Corner,0.);
    Ground->Face(FVector::RightVector,.05f);
    Check(FMath::IsNearlyEqual(Ground->GetActorRotation().Yaw,16.,.01),
        TEXT("an unalerted patrol keeps its 320 degree turn rate"));
    bCrouchedStance = false;
    Place(this,Corner+FVector(-90.,90.,0.),0.);
    Ground->SetActorRotation(FRotator(0.,75.,0.));
    Ground->bRecognizedPlayer = true;
    Ground->UpdateEnemy(.05f,this);
    Check(Ground->bHasContact && Ground->Action==EOrcenAction::Idle &&
        FMath::IsNearlyEqual(Ground->GetActorRotation().Yaw,119.,.01),
        TEXT("a free acolyte facing a visible attacker adds the combat bonus to its own rate"));
    Ground->StartSwing();
    SetActorLocation(Corner+FVector(-130.,0.,0.));
    Ground->Advance(.05f,this);
    Check(Ground->IsWindup() && FMath::IsNearlyEqual(Ground->GetActorRotation().Yaw,149.,.01),
        TEXT("the same acolyte still turns at 600 degrees per second while drawing the weapon"));

    // 21:25:54, second pass behind the gallery acolyte. Replay the end of
    // the parry stagger. The last two audible positions are behind the guard.
    // By the end of the stagger the player has already stopped for a swing.
    const FVector Seen(-2193.792,-1479.384,518.15), Stopped(-2245.974,-1403.285,518.15);
    const FVector Inspection(-2180.437,-1453.012,518.15);
    struct FPassSample { double Time; FVector GuardPos, PlayerPos; };
    const FPassSample Path[] = {
        {26.0015,Corner,Stopped},
        {26.0324,{-2168.081,-1407.427,518.15},Stopped},
        {26.1347,{-2175.441,-1439.731,518.15},Stopped},
        {26.1675,Inspection,Stopped},
        {26.4053,Inspection,Stopped}, // player recovery ends
        {26.4421,Inspection,{-2245.482,-1405.875,518.15}},
        {26.4925,Inspection,{-2248.767,-1415.386,518.15}} // grab input
    };
    for (bool bQuiet : {false,true})
    {
        bCrouchedStance = bQuiet;
        Ground->EndSearch();
        Place(Ground,Corner,-41.88);
        Place(this,Seen,70.29);
        // The first inspection records the heading observed at contact loss.
        GetCharacterMovement()->Velocity = FVector(-.952,.307,0.)*200.;
        Ground->Alert(this);
        Ground->StartSwing();
        Ground->SetAction(EOrcenAction::Stagger,.281f);
        auto Sample = [&](float Seconds, FVector Position, FVector Velocity)
        {
            SetActorLocation(Position);
            GetCharacterMovement()->Velocity = Velocity;
            Ground->UpdateEnemy(Seconds,this);
            Ground->Advance(Seconds,this);
        };
        Sample(.110f,{-2229.086,-1454.195,518.15},{-172.491,222.,0.});
        Sample(.075f,{-2242.822,-1427.825,518.15},{-53.983,265.576,0.});
        Sample(.097f,Stopped,FVector::ZeroVector);
        Check(Ground->Action==EOrcenAction::Idle && !Ground->bHasContact && Ground->LastKnown.Equals(Seen) &&
            FMath::IsNearlyEqual(Ground->GetActorRotation().Yaw,-41.88,.01),
            TEXT("the parry stagger prevents turning toward the runner"));

        // Compare audible and quiet movement on the same path. Stop on
        // contact because the real pursuit can diverge from that point.
        double FirstSight = -1.;
        int32 Segment = 1;
        for (double Now=Path[0].Time; Now<Path[UE_ARRAY_COUNT(Path)-1].Time; )
        {
            const double Next = FMath::Min(Now+Dt,Path[UE_ARRAY_COUNT(Path)-1].Time);
            while (Next>Path[Segment].Time) ++Segment;
            const auto& A = Path[Segment-1];
            const auto& B = Path[Segment];
            const double Alpha = (Next-A.Time)/(B.Time-A.Time);
            Ground->SetActorLocation(FMath::Lerp(A.GuardPos,B.GuardPos,Alpha));
            Sample(Next-Now,FMath::Lerp(A.PlayerPos,B.PlayerPos,Alpha),(B.PlayerPos-A.PlayerPos)/(B.Time-A.Time));
            if (Now==Path[0].Time)
                Check(!Ground->bHasContact && Ground->LastKnown.Equals(Seen) &&
                    FMath::IsNearlyEqual(Ground->GetActorRotation().Yaw,-41.88-(Next-Now)*600.,.01),
                    TEXT("after recovery the acolyte turns at the combat rate without instant contact"));
            if (Ground->bHasContact) { FirstSight = Next; break; }
            Now = Next;
        }
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CHASE_TEST 21:25:54 quiet %d step %.5f first sight %.4f (-1 unseen) searching %d yaw %.1f"),
            bQuiet,Dt,FirstSight,Ground->bSearching,Ground->GetActorRotation().Yaw);
        SetActorRotation(FRotator(0.,-90.42,0.));
        if (!bQuiet)
        {
            Attack();
            Check(FirstSight>26.0015 && Ground->bHasContact && IsWindup() && !Ground->IsHeld(),
                TEXT("the audible rear pass is spotted before it can become a takedown"));
        }
        else
        {
            Check(FirstSight<0. && Ground->bInspecting && !GetStealthTarget(),
                TEXT("a silent rear pass stays unseen but cannot ambush during the first post-melee inspection"));
            // Separate behind the parapet for the remainder of the inspection.
            // Stage a fresh, quiet approach on a later search leg.
            Place(this,{-1570.,-1020.,98.15},0.);
            bool bRemainedUnseen = !Ground->HasSight(this);
            for (float Away=0.f; Away<1.1f && Ground->bInspecting; Away+=Dt)
            {
                Ground->UpdateEnemy(Dt,this);
                bRemainedUnseen &= !Ground->bHasContact;
            }
            const FVector Ahead = Ground->GetActorForwardVector();
            Place(this,Ground->GetActorLocation()-Ahead*115.,Ahead.Rotation().Yaw);
            Check(bRemainedUnseen && !Ground->bInspecting && Ground->bSearching && GetStealthTarget()==Ground,
                TEXT("a fresh silent approach can still ambush after the first inspection ends"));
        }
    }

    // Circle with movement input, then stress the upper bound with a
    // full-speed sprint tangent even at capsule contact. Guards run their
    // actual attacks, including committed lunges, recovery and damage.
    Ground->EndSearch();
    auto Move = [Dt](AOrcenFighter* Fighter)
    {
        auto* Movement = Fighter->GetCharacterMovement();
        Movement->TickComponent(Dt,LEVELTICK_All,&Movement->PrimaryComponentTick);
    };
    struct FCircle { float Speed; bool bParried, bLimit=false, bTurnIn=false; };
    const FCircle Circles[] = {
        {T.WalkSpeed,false}, {T.WalkSpeed,true},
        {T.SprintSpeed,false}, {T.SprintSpeed,true},
        {T.SprintSpeed,false,true}, {T.SprintSpeed,true,true},
        {T.CrouchSprintSpeed,true}, {T.CrouchSprintSpeed,true,false,true}
    };
    for (AOrcenFighter* Guard : {Relay,Ground,Heavy})
        Place(Guard,{1700.,Guard->GuardId*120.,98.15},0.);
    const FVector Center(-850.,0.,98.15);
    for (AOrcenFighter* Guard : {Relay,Ground,Heavy})
    {
        int32 WalkHits=0, SprintMisses=0;
        for (double Sign : {-1.,1.})
        for (const auto& [Speed,bParried,bLimit,bTurnIn] : Circles)
        {
            const bool bQuiet = Speed==T.CrouchSprintSpeed;
            constexpr double Radius = 78.5;
            Place(Guard,Center,0.);
            Place(this,Center+FVector(Radius,0.,0.),180.);
            Guard->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            HP = MaxHP;
            Stamina = MaxStamina;
            bCrouchedStance = false;
            Guard->bRecognizedPlayer = true;
            Guard->Alert(this);
            Guard->StartSwing();
            if (bParried) Guard->SetAction(EOrcenAction::Stagger,T.CounterWindow+.22f);

            bool bLost=false, bRegained=false, bThreat=false;
            float FirstOffer=-1.f;
            double Arc=0., Peak=0.;
            int32 Strikes=0;
            for (float Now=0.f; Now<4.8f && IsAlive(); Now+=Dt)
            {
                const FVector Out = (GetActorLocation()-Guard->GetActorLocation()).GetSafeNormal2D();
                const bool bFree = Action==EOrcenAction::Idle;
                // Switch to sneak only after leaving the cone, while still
                // circling at close range. Log this separately from running.
                bCrouchedStance = bQuiet && bLost;
                UpdateSprint(Dt,bFree && (Speed==T.SprintSpeed || bCrouchedStance));
                const float Pace = bSprinting ? Speed : T.WalkSpeed;
                if (bLimit)
                {
                    const FVector Next = Out.RotateAngleAxis(Sign*FMath::RadiansToDegrees((bFree?Pace:0.)*Dt/Radius),FVector::UpVector);
                    SetActorLocationAndRotation(Guard->GetActorLocation()+Next*Radius,(-Next).Rotation());
                    GetCharacterMovement()->Velocity = FVector::CrossProduct(FVector::UpVector,Next)*(Sign*(bFree?Pace:0.));
                }
                else
                {
                    const FVector Tangent = FVector::CrossProduct(FVector::UpVector,Out)*Sign;
                    const FVector Input = bTurnIn && Now>=1.f && Now<1.3f ? -Out : (Tangent-Out*.65).GetSafeNormal2D();
                    GetCharacterMovement()->MaxWalkSpeed = Pace;
                    if (bFree)
                    {
                        AddMovementInput(Input,1.f,true);
                        Face(Input,Dt);
                    }
                    Move(this);
                }
                Peak=FMath::Max(Peak,GetVelocity().Size2D());
                Guard->UpdateEnemy(Dt,this);
                const EOrcenAction Before = Guard->Action;
                Guard->Advance(Dt,this);
                if (!bLimit) Move(Guard);
                Arc+=Sign*FMath::FindDeltaAngleDegrees(Out.Rotation().Yaw,(GetActorLocation()-Guard->GetActorLocation()).Rotation().Yaw);
                if (Before!=EOrcenAction::Strike && Guard->Action==EOrcenAction::Strike) ++Strikes;
                bLost |= !Guard->bHasContact;
                bRegained |= bLost && Guard->bHasContact;
                bThreat |= bRegained && Guard->IsWindup() && Guard->bHasContact;
                Advance(Dt,this);
                if (FirstOffer<0.f && GetStealthTarget()==Guard) FirstOffer=Now;
            }
            const int32 Hits = FMath::RoundToInt((MaxHP-HP)/T.Enemies[Guard->Kind-1].Damage);
            if (Speed==T.WalkSpeed) WalkHits+=Hits;
            if (Speed==T.SprintSpeed && !bLimit) SprintMisses+=Strikes-Hits;
            UE_LOG(LogTemp,Display,TEXT("ORCEN_CHASE_TEST orbit #%d speed %.0f sign %.0f parried %d limit %d inward %d arc %.0f peak %.0f strikes %d hits %d regained %d threat %d first offer %.3f"),
                Guard->GuardId,Speed,Sign,bParried,bLimit,bTurnIn,Arc,Peak,Strikes,Hits,bRegained,bThreat,FirstOffer);
            Check(FirstOffer<0.f && (!bLost || (bRegained && bThreat)) && Strikes>0 && Arc>360.,
                TEXT("a sustained circle cannot turn into a free rear grab and draws another attack"));
            Guard->EndSearch();
        }
        Check(WalkHits>0 && SprintMisses>0,TEXT("walking can be punished but a committed blow remains dodgeable"));
        Place(Guard,{1700.,Guard->GuardId*120.,98.15},0.);
    }
    Finish();
}
#endif
