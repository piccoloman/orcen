#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "OrcenTestCast.h"
#include "OrcenSearchCoverage.h"
#include "OrcenStairs.h"
#include "OrcenVision.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

// Observe the full party in real game ticks. Only the final edge cases use
// synthetic time steps, after everyone has completed their normal sweep.
void AOrcenFighter::RunSearchTest()
{
    struct FSearchTrace
    {
        float Arrival = 0.f, BlockedSince = 0.f, LadderStall = 0.f;
        FVector FirstGoal, LastVisit, LegStart;
        double HomeDistance = 0., LongLeg = 0.;
        int32 Leg = INDEX_NONE, Visits = 0, Pass = 0, Contribution = 0, Coverage = 0, PeakContribution = 0;
        int32 LegStartCoverage = 0, LowerGain = 0, UpperGain = 0, OtherFloorGain = 0, LongLegGain = 0;
        bool bSpread = false, bDone = false, bVisitedLeg = false;
        bool bFrozen = true, bWithinRadius = true, bReturning = false, bAssigned = false;
        FString Points;
    };
    static int32 Frame = 0, Failures = 0;
    static FSearchTrace Traces[5];
    static float EdgeStart = -1.f, StairStartTime = -1.f, PassStartTime = -1.f;
    static int32 IncidentId = 0, FirstOnScene = 0, PreviousSeen = 0, PreviousPass = 0, PeakSeen = 0, Cells = 0;
    static float SweepStarted = 0.f;
    static float ReturnDeadline = 44.f;
    static bool bShared = true;
    static const FVector Report(-950, 520, 98);
    static const FVector PierStart(-350, 470, 98), PierReport(-800, 520, 98);
    static const FVector StairReport(507.864,-1609.092,197.349);
    static const FVector Upstairs(770,-1868,518), Downstairs(90,-1353,98);
    // Outside the combined range of the full party's 20 m search and vision.
    static const FVector Hideout(2240, -1550, 98);
    // Reproduce the crossing that jammed both patrollers at 30 fps, regardless
    // of the frame on which the sentry finished returning to its post.
    static const FVector AcolyteStart(-842, 522, 98), HeavyStart(-843, 443, 98);
    const float Clock = GetWorld()->GetTimeSeconds();
    AOrcenFighter* Guards[5] = {};
    OrcenTrial::OriginalCast(GetWorld(),Guards);
    auto Expect = [](bool Condition, const TCHAR* Reason, int32 Guard = 0)
    {
        if (!Condition)
        {
            ++Failures;
            UE_LOG(LogTemp, Error, TEXT("ORCEN_SEARCH_TEST FAIL %s (guard %d)"), Reason, Guard);
        }
        else UE_LOG(LogTemp, Display, TEXT("ORCEN_SEARCH_TEST ok %s (guard %d)"), Reason, Guard);
    };
    if (++Frame < 4) return;
    static int32 ReplayParty = 0, ReplayCells = 0;
    static float ReplayDeadline = 0.f, ReplayRadius = 0.f;
    static FVector ReplayLeadGoal, ReplayHelperGoal;
    const FVector ReplayCenter(0.,0.,98.15), RecheckedCell(100.,0.,98.);
    if (Frame == 4)
    {
        // Fill a small unobstructed map through real sight samples. Hold
        // both guards' automatic ticks until the next frame's sampling pass.
        auto* Lead = Guards[1];
        auto* Helper = Guards[2];
        for (int32 Id=1; Id<=4; ++Id)
        {
            Guards[Id]->LeaveSearch();
            Guards[Id]->SetActorTickEnabled(false);
            Guards[Id]->ConsumeMovementInputVector();
            Guards[Id]->GetCharacterMovement()->StopMovementImmediately();
            Guards[Id]->SetActorLocation(FVector(2100.,-1000.-Id*120.,98.15));
        }
        TGuardValue<float> CompactRadius(OrcenTuning().SearchRadius,250.f);
        Lead->SetActorLocationAndRotation(ReplayCenter,FRotator::ZeroRotator);
        SetActorLocation(ReplayCenter);
        GetCharacterMovement()->StopMovementImmediately();
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Lead->Alert(this);
        SetActorLocation(Hideout);
        Lead->UpdateEnemy(.3f,this);
        Helper->SetActorLocation(ReplayCenter+FVector(125.,0.,0.));
        Helper->JoinSearch(Lead->Party);
        Lead->AdvanceSearchClock(.75f);
        ReplayParty = Lead->SearchPartyId();
        ReplayDeadline = Lead->SearchSecondsLeft();
        ReplayRadius = Lead->CoverageRadius();
        ReplayCells = Lead->SearchCellCount();
        ReplayLeadGoal = Lead->SearchDestination();
        ReplayHelperGoal = Helper->SearchDestination();
        Lead->RecentGoals.Add(ReplayCenter+FVector(0.,-200.,0.));
        Helper->RecentGoals.Add(ReplayCenter+FVector(0.,200.,0.));
        for (int32 I=0; I<24; ++I) Lead->RecordSearchCoverage(.12f);
        Expect(ReplayParty && Helper->bFanningOut && Helper->SearchLeader()==Lead &&
            Lead->SearchCoveragePass()==1 && Lead->SearchCellSeen(RecheckedCell) &&
            Lead->SearchCoverageCount()>0 && Lead->SearchCoverageCount()<ReplayCells,
            TEXT("a partial sweep preserves shared sightings on its first pass"));
        Lead->SetActorLocation(ReplayCenter-FVector(125.,0.,0.));
        for (int32 Quadrant=0; Quadrant<4; ++Quadrant)
        {
            const FRotator Look(0.,90.*Quadrant,0.);
            Lead->SetActorRotation(Look);
            Helper->SetActorRotation(Look);
            for (int32 I=0; I<32; ++I)
            {
                Lead->RecordSearchCoverage(.12f);
                Helper->RecordSearchCoverage(.12f);
            }
        }
        Expect(Lead->SearchCoverageCount()==ReplayCells && ReplayCells>0 && Lead->SearchCoveragePass()==1 &&
            Helper->SearchCoverageCount()==ReplayCells && Lead->SearchSecondsLeft()==ReplayDeadline,
            TEXT("the entire first pass is visible to the party on its completion frame"));
        return;
    }
    if (Frame == 5)
    {
        auto* Lead = Guards[1];
        auto* Helper = Guards[2];
        Lead->SetActorLocation(FVector(2200.,-1200.,98.15));
        Lead->RecordSearchCoverage(.12f);
        Expect(Lead->SearchCoveragePass()==2 && Helper->SearchCoveragePass()==2 &&
            Lead->SearchCoverageCount()==0 && Helper->SearchCoverageCount()==0 &&
            Lead->SearchCellCount()==ReplayCells && Lead->SearchPartyId()==ReplayParty &&
            Helper->SearchLeader()==Lead && Lead->CoverageRadius()==ReplayRadius &&
            Lead->RecentGoals.IsEmpty() && Helper->RecentGoals.IsEmpty() &&
            Lead->SearchDestination().Equals(ReplayLeadGoal) && Helper->SearchDestination().Equals(ReplayHelperGoal) &&
            Lead->LastSeenLocation().Equals(ReplayCenter) && Lead->SearchSecondsLeft()==ReplayDeadline,
            TEXT("a new pass clears checked spots and previous destinations while preserving the search and assignments"));
        Helper->SetActorLocationAndRotation(ReplayCenter,FRotator::ZeroRotator);
        for (int32 I=0; I<24; ++I) Helper->RecordSearchCoverage(.12f);
        Lead->AdvanceSearchClock(.5f);
        Expect(Lead->SearchCellSeen(RecheckedCell) && Helper->SearchCellSeen(RecheckedCell) &&
            Helper->SearchContribution()>0 && Lead->SearchCoveragePass()==2 &&
            FMath::IsNearlyEqual(Helper->SearchSecondsLeft(),ReplayDeadline-.5f,.001f),
            TEXT("a teammate can recheck an old spot before the original deadline"));
        Helper->LeaveSearch();
        Lead->LeaveSearch();
        for (int32 Id=1; Id<=4; ++Id) Guards[Id]->SetActorTickEnabled(true);

        OrcenTuning().bVisionCones = FParse::Param(FCommandLine::Get(),TEXT("OrcenSearchDebug"));
        Expect(OrcenTuning().SearchTime == 18.f && OrcenTuning().SearchRadius == 1000.f,
            TEXT("default confirmed sweep lasts 18 seconds with a solo radius of 10 metres"));
        auto Place = [&](int32 I, FVector Spot)
        {
            Guards[I]->SetActorLocationAndRotation(Spot, FRotator(0,90,0));
            Guards[I]->GetCharacterMovement()->StopMovementImmediately();
        };
        Place(1, {-950,-250,98});
        Place(2, {-430,520,98});
        Place(3, {-200,960,98});
        Place(4, {-1120,-480,98});
        SetActorLocation(Report - FVector(0,160,0));
        Guards[1]->UpdateEnemy(.7f, this);
        Expect(Guards[1]->bHasContact && Guards[2]->bAlerted && !Guards[2]->HasSight(this),
            TEXT("one observer alerts an occluded ally"));
        IncidentId = Guards[1]->SearchPartyId();
        Guards[4]->LeaveSearch();
        Guards[4]->Investigate(Guards[4]->GetActorLocation());
        Guards[4]->BeginSweep();
        Expect(Guards[4]->bFanningOut, TEXT("separate sound investigation is underway"));
        Place(3, {800,-250,98});
        SetActorLocation(Report);
        Guards[1]->UpdateEnemy(.02f, this);
        Expect(Guards[3]->LastKnown.Equals(Report - FVector(0,160,0)) && Guards[3]->SearchPartyId() == IncidentId,
            TEXT("separation preserves the party without transmitting a new location"));
        Place(3, {-200,960,98});
        Guards[3]->SetActorRotation((Report-Guards[3]->GetActorLocation()).Rotation());
        Guards[3]->UpdateEnemy(.7f,this);
        Expect(Guards[3]->bHasContact && Guards[3]->SearchLeader() == Guards[1] &&
            Guards[3]->SearchPartyId() == IncidentId,TEXT("a second witness keeps the original leader"));
        Expect(Guards[4]->bAlerted && !Guards[4]->bFanningOut && !Guards[4]->bScanning &&
            Guards[4]->SearchSecondsLeft() <= 0.f && Guards[4]->SearchDestination().Equals(Report),
            TEXT("fresh sighting cancels a teammate's old sweep and redirects them"));
        Expect(Guards[2]->IsListening() && Guards[2]->LastKnown.Equals(Report - FVector(0,160,0)),
            TEXT("a second witness cannot overwrite a call in progress"));
        // Let the first call finish before the two witnesses give an update.
        Guards[2]->UpdateEnemy(1.3f, this);
        Guards[1]->UpdateEnemy(.01f, this);
        Expect(Guards[2]->IsListening(),TEXT("a nearby witness reports movement after the call interval"));
        Guards[2]->UpdateEnemy(OrcenTuning().ChaseReaction, this);
        for (int32 I = 1; I <= 4; ++I)
            Expect(Guards[I]->LastKnown.Equals(Report), TEXT("latest visual report heard or observed"), I);
        SetActorLocation(FVector(-780,520,98));
        GetCharacterMovement()->Velocity = FVector(430,0,0);
        Guards[2]->UpdateEnemy(.02f, this);
        Expect(!Guards[2]->HasSight(this) && Guards[2]->LastKnown.Equals(Report),
            TEXT("nearby running behind a pier does not rewrite the report"));
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(Hideout);
        bCrouchedStance = true;
        Guards[1]->UpdateEnemy(.1f, this);
        Expect(!Guards[1]->bHasContact, TEXT("observer loses sight"));
        Guards[2]->UpdatePartyCommunication(OrcenTuning().ChaseCallInterval);
        Expect(Guards[1]->LastKnown.Equals(Report) && Guards[1]->TimeUnseen > 0.f,
            TEXT("hearsay cannot refresh the original observer"));
        // Exercise one connected four-person sweep across the entire arena.
        // The communication suite separately splits and reunites a sweep.
        OrcenTuning().AlertRadius = 5000.f;
        return;
    }
    if (PassStartTime >= 0.f)
    {
        const float Age = Clock - PassStartTime;
        auto* Up = Guards[3];
        auto* Down = Guards[2];
        const FVector A = Up->GetActorLocation(), B = Down->GetActorLocation();
        static bool bSafe = true, bPassed = false, bUpper = false, bLower = false;
        bSafe &= FVector::Dist2D(A, B) >= 77. && !Up->IsAirborne() && !Down->IsAirborne();
        for (auto* F : {Up, Down})
            bSafe &= F->SearchPartyId() == IncidentId && F->SearchLeader() == Guards[4] &&
                FMath::Abs(F->SearchSecondsLeft() + Age - OrcenTuning().SearchTime) < .15f;
        bPassed |= Age < 3.f && OrcenGallery::StairSide(A) == -1 && OrcenGallery::StairSide(B) == -1 &&
            A.X < B.X && FMath::Abs(A.X-B.X) < 75.;
        bUpper |= FVector::Dist(A, Upstairs) < 40.;
        bLower |= FVector::Dist(B, Downstairs) < 40.;
        if (Age < 13.f && !(bUpper && bLower)) return;
        UE_LOG(LogTemp, Display, TEXT("ORCEN_SEARCH_TEST opposing stairs %.2fs heavy %s sentry %s"),
            Age,*A.ToString(),*B.ToString());
        Expect(bSafe && bPassed, TEXT("opposing searchers pass on the treads with clearance and the original deadline"));
        Expect(bUpper && bLower, TEXT("both searchers reach their assigned viewpoints before travel timeout"));
        UE_LOG(LogTemp, Display, TEXT("ORCEN_SEARCH_TEST %s (%d failures)"), Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
        return;
    }
    if (StairStartTime >= 0.f)
    {
        auto* Heavy = Guards[3];
        static bool bTrail = true, bClimbed = false;
        const FVector Pos = Heavy->GetActorLocation();
        const float ElapsedTime = Clock - StairStartTime;
        bTrail &= Heavy->bFanningOut && Heavy->SearchPartyId() == IncidentId && !Heavy->bHasContact &&
            Heavy->LastSeenLocation().Equals(StairReport,.1) &&
            FMath::Abs(ElapsedTime + Heavy->SearchSecondsLeft() - OrcenTuning().SearchTime) < .1f;
        if (Heavy->SearchLeg == 0) bTrail &= OrcenGallery::Contains(Heavy->SearchDestination());
        bClimbed |= OrcenGallery::StairSide(Pos) == -1 && Pos.Z > 300. && Pos.Z < 450.;
        const bool bArrived = OrcenGallery::Contains(Pos) && FVector::Dist(Pos,Heavy->SearchDestination()) < 45.;
        if (ElapsedTime < 9.f && !bArrived) return;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_SEARCH_TEST south stair %.2fs at %s toward %s"),
            ElapsedTime,*Pos.ToString(),*Heavy->SearchDestination().ToString());
        Expect(bTrail && bClimbed && bArrived && Heavy->SearchLeg == 0,
            TEXT("the heavy follows the lost trail to the gallery viewpoint on the original deadline"));
        // Capture 16:49:43 at 42.37 game seconds. The heavy joined at the
        // foot while the sentry was already close to the top of the flight.
        Heavy->EndSearch();
        auto* Sentry = Guards[2];
        auto* Lead = Guards[4];
        for (auto* F : {Heavy,Sentry,Lead})
        {
            F->LeaveSearch();
            F->SetActorTickEnabled(true);
            F->ConsumeMovementInputVector();
            F->GetCharacterMovement()->StopMovementImmediately();
            F->InvestigatedBodies.Add(Guards[1]);
        }
        Heavy->SetActorLocation(FVector(695.281,-1507.234,98.378));
        Sentry->SetActorLocation(FVector(-46.314,-1569.54,475.472));
        Sentry->InitializeEnemy(1,FVector::ZeroVector);
        Lead->SetActorLocationAndRotation(FVector(752,-1326,98),FRotator(0,90,0));
        SetActorLocation(FVector(759,-1297,98));
        Lead->Alert(this);
        // Keep the player out of the leader's sight on its eastern sweep.
        // A fresh sighting would correctly cancel the stair assignments.
        SetActorLocation(FVector(-2240.,1700.,98.));
        Lead->UpdateEnemy(.3f, this);
        IncidentId = Lead->SearchPartyId();
        if (!Sentry->bFanningOut) Sentry->StartSector();
        Lead->CoordinateSectors();
        auto Assign = [](AOrcenFighter* F, FVector Goal, FVector Heading, float Limit)
        {
            F->SearchHeading = Heading;
            F->SearchGoal = Goal;
            F->SearchVia = FVector::ZeroVector;
            F->SearchExpected.Reset();
            F->SearchViewHeading = FVector::ZeroVector;
            F->RecentGoals = {Goal};
            F->SearchTravelLimit = Limit;
            F->bScanning = F->bInspecting = false;
            F->SearchLeg = 0;
            F->LegElapsed = F->RouteRefresh = 0.f;
        };
        auto Cross = [&]
        {
            Assign(Heavy, Upstairs, -FVector::RightVector, 12.4f);
            Assign(Sentry, Downstairs, -FVector::ForwardVector, 9.8f);
        };
        Cross();
        AOrcenFighter* Helpers[] = {Heavy,Sentry};
        BalanceStairAssignments(Helpers);
        Expect(Heavy->SearchDestination().Equals(Downstairs) && Sentry->SearchDestination().Equals(Upstairs) &&
            Heavy->SearchHeading.X < -.99 && Sentry->SearchHeading.Y < -.99 &&
            Heavy->RecentGoals.Last().Equals(Downstairs) && Sentry->RecentGoals.Last().Equals(Upstairs),
            TEXT("helpers trade the two sectors to avoid reversing both routes on the same staircase"));
        // Force the original opposing routes to exercise physical passing
        // independently of the assignment optimization.
        Cross();
        PassStartTime = Clock;
        return;
    }
    if (EdgeStart >= 0.f)
    {
        AOrcenFighter* Guard = Guards[1];
        if (!Guard->bFanningOut && Clock - EdgeStart < 10.f) return;
        UE_LOG(LogTemp, Display, TEXT("ORCEN_SEARCH_TEST pier %.2fs sentry [%s] acolyte [%s] heavy [%s]"),
            Clock - EdgeStart, *Guard->GetActorLocation().ToString(),
            *Guards[2]->GetActorLocation().ToString(), *Guards[3]->GetActorLocation().ToString());
        Expect(Guards[2]->GetActorLocation().Y < AcolyteStart.Y - 100.,
            TEXT("acolyte clears crossing toward south patrol"));
        Expect(Guards[3]->GetActorLocation().Y > HeavyStart.Y + 100.,
            TEXT("heavy clears crossing toward north patrol"));
        Expect(Guard->bFanningOut && Guard->GetActorLocation().X < -717. &&
            FVector::Dist2D(Guard->GetActorLocation(), PierReport) <= 110.1,
            TEXT("guard reaches the far side of a pier to search a point beside cover"));
        Expect(!Guard->Party && Guard->SearchSecondsLeft() > 3.9f && Guard->SearchSecondsLeft() <= 4.f,
            TEXT("sound alone starts only a short investigation"));

        // Reappear west of the pier during that investigation, then hide again.
        Guard->SetActorRotation(FRotator(0., 180., 0.));
        const FVector NewReport = Guard->GetActorLocation() - FVector(320, 0, 0);
        SetActorLocation(NewReport);
        Guard->UpdateEnemy(.05f, this);
        Expect(Guard->bHasContact && Guard->bAlerted && !Guard->bSearching &&
            Guard->SearchDestination().Equals(NewReport), TEXT("real sighting overrides investigation"));

        FOrcenTuning& Tuning = OrcenTuning();
        const float OriginalTime = Tuning.SearchTime, OriginalRadius = Tuning.SearchRadius;
        Tuning.SearchTime = 2.5f;
        Tuning.SearchRadius = 400.f;
        Guard->SetActorLocation(NewReport);
        SetActorLocation(Hideout);
        Guard->UpdateEnemy(.3f, this);
        Expect(Guard->bFanningOut && Guard->bInspecting && Guard->SearchSecondsLeft() == 2.5f,
            TEXT("next confirmed sweep uses tuned time including inspection"));
        bool bMeasuredFirstLeg = false;
        for (int32 I = 0; I < 24; ++I)
        {
            Guard->UpdateEnemy(.1f,this);
            if (bMeasuredFirstLeg || Guard->bInspecting || Guard->SearchLeg != 0) continue;
            const FVector Goal = Guard->SearchDestination();
            const float Radius = Guard->CoverageRadius();
            Expect(FVector::Dist2D(Goal,NewReport) > 50. && Guard->SearchArea().Contains(Goal,Radius) &&
                Radius >= 400.f && Radius <= 800.f,TEXT("tuned search radius limits the first leg"));
            bMeasuredFirstLeg = true;
        }
        Expect(bMeasuredFirstLeg,TEXT("first leg is assigned under the shortened search budget"));
        Expect(Guard->bSearching, TEXT("tuned sweep stays active until deadline"));
        Guard->UpdateEnemy(.2f, this);
        Expect(!Guard->bSearching && !Guard->bFanningOut && !Guard->bScanning,
            TEXT("short budget ends even mid-leg"));
        Tuning.SearchTime = OriginalTime;
        Tuning.SearchRadius = OriginalRadius;
        // Park helpers beyond shouting distance of both the pier and tomb samples.
        for (int32 I = 1; I <= 4; ++I)
        {
            Guards[I]->LeaveSearch();
            Guards[I]->SetAction(EOrcenAction::Idle);
            Guards[I]->SetActorLocation(FVector(2200,-1100-I*105,98));
        }
        using OrcenCoverage::EDebugMark;
        auto SampleFrom = [&](FVector From, double Yaw)
        {
            Guard->LeaveSearch();
            Guard->SetActorLocationAndRotation(From,FRotator(0,Yaw,0));
            SetActorLocation(From);
            Guard->Alert(this);
            SetActorLocation(Hideout);
            Guard->UpdateEnemy(.3f,this);
            // Allow the planner's bounded batches to sample the whole cone
            // without rotating the observer between batches.
            for (int32 Step = 0; Step < 18; ++Step) Guard->RecordSearchCoverage(.12f);
        };
        auto Mark = [Guard](FVector Point) { return OrcenCoverage::DebugMarkAt(*Guard,Point); };
        SampleFrom({-950,520,98},0.);
        const FOrcenSearchCoverage Before = Guard->SearchCoverage;
        const auto Facing = OrcenCoverage::DebugCounts(*Guard);
        const FVector Open(-850,520,98), Obscured(-350,520,98);
        Expect(Mark(Open) == EDebugMark::Visible && Facing.Visible > 0 && Facing.Past == 0,
            TEXT("teal identifies checked ground still in view"));
        Expect(Mark({-650,520,98}) == EDebugMark::Blocked && Mark(Obscured) == EDebugMark::Unchecked &&
            Facing.Unchecked > 0 && Facing.Visible + Facing.Unchecked == Guard->SearchCellCount(),
            TEXT("pier removes solid cells and leaves ground behind it amber"));
        Guard->SetActorRotation(FRotator(0,180,0));
        const auto Turned = OrcenCoverage::DebugCounts(*Guard);
        // The 180-degree close cones share their perpendicular boundary.
        // Turning still changes the forward dot without erasing coverage.
        Expect(Mark(Open) == EDebugMark::Past && Turned.Past > Facing.Past &&
            Turned.Visible + Turned.Past == Guard->SearchCoverageCount() && Turned.Unchecked == Facing.Unchecked,
            TEXT("turning away moves checked ground from live to earlier sightings"));
        Guard->SetActorRotation(FRotator::ZeroRotator);
        Expect(Mark(Open) == EDebugMark::Visible && Before.Visible == Guard->SearchCoverage.Visible &&
            Before.NextSample == Guard->SearchCoverage.NextSample && Before.Cursor == Guard->SearchCoverage.Cursor,
            TEXT("debug classification leaves AI coverage and sampling state unchanged"));

        // Fill the active map except for a known gap, as though the rest of
        // the party has swept the area. Subsequent observations must be real.
        auto LeaveOneUnchecked = [&](FVector Dot)
        {
            bool bFound = false;
            auto& Map = Guard->SearchCoverage;
            for (int32 I = 0; I < Map.Points.Num(); ++I)
            {
                if (Map.Visible[I] == OrcenCoverage::Blocked) continue;
                const bool bDot = Map.Points[I].Equals(Dot,.1);
                Map.Visible[I] = bDot ? 0 : Guard->GuardId;
                bFound |= bDot;
            }
            return bFound;
        };
        auto AtLaterLeg = [&](FVector Pos)
        {
            Guard->SetActorLocationAndRotation(Pos,FRotator::ZeroRotator);
            Guard->ConsumeMovementInputVector();
            Guard->GetCharacterMovement()->StopMovementImmediately();
            Guard->bInspecting = Guard->bScanning = false;
            Guard->SearchLeg = 1;
            Guard->LegElapsed = Guard->RouteRefresh = Guard->SearchPlanDelay = Guard->SearchStallTime = 0.f;
            Guard->SearchPlanReview = .20f;
            Guard->bSearchPlanInvalidated = false;
            Guard->RecentGoals.Reset();
        };
        const FVector NearPier(-840,480,98), AroundPier(-450,320,98);
        AtLaterLeg(NearPier);
        const bool bOneGap = LeaveOneUnchecked(AroundPier);
        const auto Query = OrcenCoverage::SightQuery(GetWorld());
        const bool bOccluded = !OrcenCoverage::OpenView(GetWorld(),NearPier,AroundPier,Query);
        const bool bChoseShort = Guard->ChooseSearchPoint();
        const FVector ShortGoal = Guard->SearchDestination();
        const double ShortDistance = FVector::Dist(NearPier,ShortGoal);
        Expect(bOneGap && bOccluded && bChoseShort && ShortDistance > 35. && ShortDistance < 160. &&
            Guard->SearchExpected.Contains(AroundPier) && Mark(AroundPier) == EDebugMark::Unchecked,
            TEXT("the planner takes a short step to see the last dot beside a pier without prechecking it"));

        // That walking plan is no longer useful if a teammate checks its
        // intended dot. One unobserved point behind the guard still needs a turn.
        const FVector Behind(-1050,520,98);
        const bool bRemaining = LeaveOneUnchecked(Behind);
        const int32 OldLeg = Guard->SearchLeg;
        const float BeforeRetarget = Guard->SearchSecondsLeft();
        for (int32 Step = 0; Step < 9 && Guard->SearchLeg == OldLeg; ++Step) Guard->UpdateSweep(.05f);
        Expect(bRemaining && Guard->SearchLeg != OldLeg && !Guard->SearchDestination().Equals(ShortGoal,1.) &&
            Guard->GetActorLocation().Equals(NearPier,.1) && Guard->SearchSecondsLeft() == BeforeRetarget &&
            !Guard->SearchCellSeen(Behind),
            TEXT("a covered walking plan is abandoned before arrival without spending a full scan or changing the deadline"));
        if (bChoseShort && ShortDistance < 160.)
        {
            const bool bValidDot = LeaveOneUnchecked(AroundPier);
            Guard->SetActorLocationAndRotation(ShortGoal,(AroundPier-ShortGoal).GetSafeNormal2D().Rotation());
            Guard->RecordSearchCoverage(.12f);
            Expect(bValidDot && Guard->SearchCellSeen(AroundPier),TEXT("the short step gives real sight around the pier"));
        }
        AtLaterLeg(NearPier);
        const bool bStillUnchecked = LeaveOneUnchecked(Behind);
        Guard->SearchGoal = NearPier;
        // This arrival was planned to turn toward the unchecked point.
        Guard->SearchExpected = {Behind};
        Guard->SearchViewHeading = (Behind-NearPier).GetSafeNormal2D();
        Guard->UpdateSweep(.05f);
        Expect(bStillUnchecked && Guard->bScanning && Guard->ScanDuration < 1.f && Guard->SearchDestination().Equals(NearPier,.1) &&
            Guard->SearchExpected.Contains(Behind) && !Guard->SearchCellSeen(Behind),
            TEXT("one uncovered dot behind the guard warrants a short turn on arrival without forecasting a sighting"));
        for (int32 Step = 0; Step < 30 && !Guard->SearchCellSeen(Behind); ++Step) Guard->UpdateSweep(.05f);
        Expect(Guard->GetActorLocation().Equals(NearPier,.1) && Guard->SearchCellSeen(Behind),
            TEXT("a real turn and observation check the dot without moving the guard"));

        {
            // The pier blocks the straight route. Shorter sight range makes
            // some flank cells visible during the detour only.
            TGuardValue<float> ViewRange(Tuning.SightDistance,300.f);
            TGuardValue<float> LongRange(Tuning.LongSightDistance,300.f);
            TGuardValue<float> SideRange(Tuning.PeripheralSightDistance,300.f);
            TArray<FVector> Route;
            const FVector From(-950,520,98), To(-350,520,98);
            FVector Mid, Dot;
            bool bFoundIntermediate = false;
            const bool bDetour = OrcenRoutes::ForecastPath(GetWorld(),From,To,235.f,Route);
            for (int32 I = 1; I+1 < Route.Num() && !bFoundIntermediate; ++I)
            {
                Mid = Route[I];
                const FVector Along = (Route[I+1]-Mid).GetSafeNormal2D();
                for (const FVector& Sample : Guard->CoveragePoints())
                {
                    if (OrcenGallery::Contains(Sample) || Along.Dot((Sample-Mid).GetSafeNormal2D()) < .45 ||
                        !OrcenCoverage::OpenView(GetWorld(),Mid,Sample,Query) ||
                        OrcenCoverage::OpenView(GetWorld(),From,Sample,Query) ||
                        OrcenCoverage::OpenView(GetWorld(),To,Sample,Query)) continue;
                    Dot = Sample;
                    bFoundIntermediate = true;
                    break;
                }
            }
            Expect(bDetour && bFoundIntermediate && Route[0].Equals(From,.1) && Route.Last().Equals(To,.1) &&
                !OrcenRoutes::Clear(GetWorld(),From,To,true),
                TEXT("the real detour forecasts useful views that neither endpoint can see"));
            if (bFoundIntermediate)
            {
                const bool bValidDot = LeaveOneUnchecked(Dot);
                const int32 Pass = Guard->SearchCoveragePass();
                const auto BeforePath = Guard->CoverageSamples();
                OrcenRoutes::ForecastPath(GetWorld(),From,To,235.f,Route);
                Expect(bValidDot && Guard->CoverageSamples()==BeforePath && Guard->SearchCoveragePass()==Pass && !Guard->SearchCellSeen(Dot),
                    TEXT("forecasting a route preserves the unchecked dot and shared coverage pass"));
                Guard->SetActorLocationAndRotation(Mid,(Dot-Mid).GetSafeNormal2D().Rotation());
                Guard->RecordSearchCoverage(.12f);
                Expect(Guard->SearchCellSeen(Dot),TEXT("only the real intermediate viewpoint records the dot"));
            }
        }
        for (bool bUp : {true,false})
        {
            // Start and end at this flight's actual mouths, so competing
            // passages cannot legitimately win the crossing comparison.
            const FVector Bottom = OrcenGallery::StairFoot(-1), Top = OrcenGallery::StairTop(-1);
            const FVector From = bUp ? Bottom : Top, To = bUp ? Top : Bottom;
            TArray<FVector> Route;
            const bool bForecast = OrcenRoutes::ForecastPath(GetWorld(),From,To,235.f,Route);
            const bool bUsesTreads = Route.ContainsByPredicate([](const FVector& Point)
                { return OrcenGallery::StairSide(Point)==-1 && Point.Z>220. && Point.Z<460.; });
            UE_LOG(LogTemp,Display,TEXT("ORCEN_SEARCH_TEST south flight %s forecast %d waypoints %d treads %d"),
                bUp ? TEXT("up") : TEXT("down"),bForecast,Route.Num(),bUsesTreads);
            Expect(bForecast && Route.Num() > 2 && Route[0].Equals(From,.1) && Route.Last().Equals(To,.1) && bUsesTreads,
                TEXT("multi-floor forecasts follow the physical south stair treads in either direction"));
        }
        {
            const FVector Aisle(0.,0.,98.), Dot(300.,0.,98.);
            auto Observe = [&](FVector Eye, double Yaw)
            {
                Guard->SetActorLocationAndRotation(Eye,FRotator(0.,Yaw,0.));
                return OrcenVision::Evaluate(Guard->GetActorForwardVector(),Dot-Eye);
            };
            auto SampleDot = [&]()
            {
                for (int32 I=0; I<20 && !Guard->SearchCellSeen(Dot); ++I) Guard->RecordSearchCoverage(.06f);
                return Guard->SearchCellSeen(Dot);
            };
            for (bool bPeripheral : {true,false})
            {
                SampleFrom(Aisle,0.);
                const FVector Eye = bPeripheral ? Aisle : FVector(-1300.,0.,98.);
                const double Yaw = bPeripheral ? 75. : 0.;
                const auto View = Observe(Eye,Yaw);
                const bool bDot = LeaveOneUnchecked(Dot);
                Guard->RecordSearchCoverage(.12f);
                Expect(bDot && !View.bFocused && FMath::IsNearlyEqual(View.Rate,bPeripheral ? .75f : .60f,.001f) &&
                    OrcenCoverage::OpenView(GetWorld(),Eye,Dot,Query) && !Guard->SearchCellSeen(Dot),
                    bPeripheral ? TEXT("a clear peripheral glance does not check the dot") :
                        TEXT("a clear long-range glance does not check the dot"));
                if (bPeripheral)
                {
                    for (int32 I=0; I<7; ++I) Guard->RecordSearchCoverage(.06f);
                    auto* Screen = GetWorld()->SpawnActor<AActor>();
                    auto* Box = NewObject<UBoxComponent>(Screen);
                    Screen->SetRootComponent(Box);
                    Box->SetBoxExtent(FVector(12.,55.,95.));
                    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                    Box->SetCollisionResponseToAllChannels(ECR_Block);
                    Box->RegisterComponent();
                    Box->SetWorldLocation((Eye+Dot)*.5);
                    const bool bCovered = !OrcenCoverage::OpenView(GetWorld(),Eye,Dot,Query);
                    Guard->RecordSearchCoverage(.12f);
                    Screen->Destroy();
                    for (int32 I=0; I<7; ++I) Guard->RecordSearchCoverage(.06f);
                    Expect(bCovered && !Guard->SearchCellSeen(Dot),
                        TEXT("a sightline interruption discards time from the previous peripheral look"));
                }
                Expect(SampleDot(),bPeripheral ? TEXT("one uninterrupted peripheral look checks the dot") :
                    TEXT("one uninterrupted long-range look checks the dot"));
            }
            SampleFrom(Aisle,0.);
            const bool bDot = LeaveOneUnchecked(Dot);
            const FVector High(180.,0.,218.);
            const auto HighView = Observe(High,85.);
            Guard->RecordSearchCoverage(.12f);
            Expect(bDot && !HighView.bFocused && HighView.Rate==0. && !Guard->SearchCellSeen(Dot),
                TEXT("close sight measures three-dimensional distance to the dot"));
            const auto CloseView = Observe(FVector(180.,0.,98.),85.);
            Guard->RecordSearchCoverage(.12f);
            Expect(CloseView.bFocused && Guard->SearchCellSeen(Dot),
                TEXT("a close focused look immediately checks a dot outside the other cones"));
            const auto Overlap = Observe(Aisle,0.);
            const bool bResetDot = LeaveOneUnchecked(Dot);
            Guard->RecordSearchCoverage(.12f);
            Expect(bResetDot && Overlap.bFocused && FMath::IsNearlyEqual(Overlap.Rate,1.f,.001f) && Guard->SearchCellSeen(Dot),
                TEXT("long and peripheral overlap preserve immediate focused coverage"));
        }
        Tuning.SearchRadius = 1100.f;
        // Look across the northern tomb from the open lane below the spiral.
        SampleFrom({1400,750,98},-90.);
        Expect(Mark({1400,62.5,98}) == EDebugMark::Unchecked && Mark({1400,-350,98}) == EDebugMark::Unchecked &&
            Mark({850,337.5,98}) == EDebugMark::Visible,
            TEXT("the tomb hides both crouching samples while the open flank stays visible"));
        Guard->LeaveSearch();
        Tuning.SearchRadius = OriginalRadius;
        // A column under the west walkway has two independent sight samples.
        const FVector Below(-2200,0,98), Above = Below + FVector(0,0,OrcenGallery::DeckZ);
        const FVector Forward(0,200,0);
        SampleFrom(Below,90.);
        Expect(Mark(Below+Forward) == EDebugMark::Visible && Mark(Above+Forward) == EDebugMark::Unchecked &&
            Mark(Above+FVector(0,1000,0)) == EDebugMark::Blocked,
            TEXT("the deck occludes the sample above and vertical separation counts toward the radius"));
        auto* Helper = Guards[2];
        Helper->SetActorLocation(Above);
        Helper->JoinSearch(Guard->Party);
        Expect(Helper->SearchLeader() == Guard && !Helper->bFanningOut && Guard->CoverageRadius() == OriginalRadius,
            TEXT("a helper directly overhead must reach the reported floor before joining the sweep"));
        Helper->SetActorLocation(Below-FVector(0,140,0));
        Helper->UpdateEnemy(.1f,this);
        Helper->SetActorLocationAndRotation(Above, FRotator(0,90,0));
        for (int32 Step = 0; Step < 32; ++Step) Helper->RecordSearchCoverage(.12f);
        Expect(Helper->bFanningOut && Helper->SearchContribution() > 0 &&
            Mark(Above+Forward) == EDebugMark::Visible && Mark(Below+Forward) == EDebugMark::Visible,
            TEXT("a second observer on the gallery adds the upper layer to the shared map"));
        Guard->LeaveSearch();
        Expect(Helper->IsSearchLeader() && Helper->SearchCellSeen(Above+Forward) && Helper->SearchCellSeen(Below+Forward),
            TEXT("both observations survive a handoff and radius contraction"));
        Helper->LeaveSearch();
        Helper->SetActorLocation(FVector(2200,1310,98));
        const FVector Center(0,0,98);
        Guard->SetActorLocationAndRotation(Center,FRotator::ZeroRotator);
        SetActorLocation(Center);
        GetCharacterMovement()->Velocity = FVector(450,0,0);
        Guard->Alert(this);
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(Hideout);
        Guard->UpdateEnemy(.3f,this);
        const auto ForwardArea = Guard->SearchArea();
        const bool bAddedAhead = Guard->CoveragePoints().ContainsByPredicate([OriginalRadius](const FVector& Point)
        {
            return Point.X > OriginalRadius && FMath::Abs(Point.Y) <= 100.;
        });
        Expect(bAddedAhead && FMath::IsNearlyEqual(ForwardArea.Extension(OriginalRadius),OriginalRadius*.25) &&
            ForwardArea.Contains(Center + FVector(1.25,0,0)*OriginalRadius,OriginalRadius) &&
            !ForwardArea.Contains(Center + FVector(1.26,0,0)*OriginalRadius,OriginalRadius) &&
            ForwardArea.Contains(Center + FVector(-.9,0,0)*OriginalRadius,OriginalRadius) &&
            ForwardArea.Contains(Center + FVector(0,.9,0)*OriginalRadius,OriginalRadius) &&
            !ForwardArea.Contains(Center + FVector(-1.1,0,0)*OriginalRadius,OriginalRadius) &&
            !ForwardArea.Contains(Center + FVector(0,1.1,0)*OriginalRadius,OriginalRadius),
            TEXT("observed escape extends real coverage ahead while preserving lateral and rear search"));
        const FTransform HelperPost = Helper->GetActorTransform();
        Helper->SetActorLocation(Center - FVector(180,0,0));
        const float TimeBeforeJoin = Guard->SearchSecondsLeft();
        Helper->JoinSearch(Guard->Party);
        const double PartyRadius = Guard->CoverageRadius();
        const auto PartyArea = Guard->SearchArea();
        Expect(Helper->bFanningOut && FMath::IsNearlyEqual(PartyRadius,OriginalRadius*FMath::Sqrt(2.),.1) &&
            PartyArea.Contains(Center + FVector(1.25,0,0)*PartyRadius,PartyRadius) &&
            !PartyArea.Contains(Center + FVector(1.26,0,0)*PartyRadius,PartyRadius) &&
            Guard->SearchSecondsLeft() == TimeBeforeJoin,
            TEXT("party growth scales the forward extension without extending the deadline"));
        Helper->LeaveSearch();
        Helper->SetActorTransform(HelperPost);
        const auto ContractedArea = Guard->SearchArea();
        Expect(Guard->CoverageRadius() == OriginalRadius &&
            !ContractedArea.Contains(Center + FVector(1.26,0,0)*OriginalRadius,Guard->CoverageRadius()),
            TEXT("the escape extension contracts with the party"));
        Guard->LeaveSearch();

        // At the lower bend the uphill tangent points into the courtyard.
        // Reversing the same witnessed movement must reverse the first leg.
        const auto* Spiral = OrcenStairs::Flights().FindByPredicate([](const OrcenStairs::FFlight& Flight)
        {
            return Flight.bSpiral;
        });
        Expect(Spiral && Spiral->Steps.IsValidIndex(5),TEXT("the spiral has a lower bend to observe"));
        if (Spiral && Spiral->Steps.IsValidIndex(5))
        {
            using namespace OrcenGallery;
            Helper->SetActorLocation(FVector(-2200.,0.,GalleryStandOffset));
            const auto& Step = Spiral->Steps[5];
            const FVector TreadCenter = (Step.Start+Step.End)*.5 + FVector(0.,0.,GalleryStandOffset);
            const FVector Ascent = (Step.End-Step.Start).GetSafeNormal2D();
            for (bool bUp : {false,true})
            {
                Guard->LeaveSearch();
                Guard->ActivePassage = 0;
                const FVector Heading = bUp ? Ascent : -Ascent;
                // An ascending capsule can already be supported by the next
                // tread while its centre is over the lower tread in plan.
                const FVector ObservedTread = TreadCenter + FVector(0.,0.,bUp ? 1.25*Riser : 0.);
                Guard->SetActorLocationAndRotation(TreadCenter,Heading.Rotation());
                Guard->GetCharacterMovement()->StopMovementImmediately();
                Guard->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                SetActorLocation(ObservedTread);
                GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                GetCharacterMovement()->Velocity = Heading*300.;
                Guard->Alert(this);
                GetCharacterMovement()->StopMovementImmediately();
                SetActorLocation(Hideout);
                Guard->UpdateEnemy(.3f,this);
                const FVector Exit = bUp ? Spiral->Top : Spiral->Foot;
                const FVector Bearing = (Exit-ObservedTread).GetSafeNormal2D();
                const auto Area = Guard->SearchArea();
                const double Radius = Guard->CoverageRadius();
                Expect(Guard->bInspecting && Guard->LastSeenLocation().Equals(ObservedTread,1.) && Area.Origin.Equals(ObservedTread,1.) &&
                    Area.Directions.ContainsByPredicate([&](const FVector& Direction) { return Direction.Dot(Bearing) > .95; }) &&
                    FMath::IsNearlyEqual(Area.Extension(Radius),.25*Radius) &&
                    Area.Contains(ObservedTread+Bearing*(1.25*Radius),Radius) &&
                    !Area.Contains(ObservedTread+Bearing*(1.26*Radius),Radius),
                    TEXT("the spiral sweep inspects the sighting and extends up to 25 percent toward the inferred exit"));
                for (int32 StepIndex=0; StepIndex<90 && Guard->bInspecting; ++StepIndex)
                    Guard->UpdateEnemy(1.f/60.f,this);
                const FVector Goal = Guard->SearchDestination();
                Guard->UpdateEnemy(1.f/60.f,this);
                const double Progress = Spiral->Progress(Guard->RoutePoint)-Spiral->Progress(ObservedTread);
                Expect(Guard->bFanningOut && !Guard->bInspecting && !Guard->bScanning &&
                    !StairSide(Goal) && Contains(Goal)==bUp && Guard->ActivePassage==Spiral->Id &&
                    (bUp ? Progress > 10. : Progress < -10.) && Area.Contains(Goal,Radius),
                    bUp ? TEXT("the first uphill search leg follows the spiral around the bend to the gallery") :
                        TEXT("the first downhill search leg follows the spiral back to the courtyard"));
            }
            // A clear, later observation on the deck replaces the inferred route.
            const FVector OnDeck = Spiral->Top + FVector(-220.,180.,0.);
            const FVector DeckMotion(0.,230.,0.);
            Guard->SetActorLocationAndRotation(OnDeck-FVector(220.,0.,0.),FRotator::ZeroRotator);
            Guard->ConsumeMovementInputVector();
            SetActorLocation(OnDeck);
            GetCharacterMovement()->Velocity = DeckMotion;
            Guard->UpdateEnemy(.75f,this);
            Expect(Guard->bHasContact && !Guard->bFanningOut && Guard->LastSeenLocation().Equals(OnDeck,1.) &&
                Guard->SearchDestination().Equals(OnDeck,1.) && Guard->InitialSearchHeading().Dot(DeckMotion.GetSafeNormal2D()) > .95,
                TEXT("a clear deck sighting takes precedence over the earlier spiral direction"));
            GetCharacterMovement()->StopMovementImmediately();
            SetActorLocation(Hideout);
            Guard->LeaveSearch();
            Guard->ActivePassage = 0;
            Helper->SetActorTransform(HelperPost);
        }

        // Supply a ladder report and let the inspector start a normal sweep.
        auto* LadderGuard = Guards[3];
        const FTransform HeavyPost = LadderGuard->GetActorTransform();
        const FVector Landing = OrcenGallery::LadderFoot();
        const FVector LadderReport(OrcenGallery::RungX,OrcenGallery::LadderY,317.203);
        LadderGuard->SetActorLocationAndRotation(Landing,FRotator::ZeroRotator);
        LadderGuard->GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(LadderReport);
        ClimbPath.Mode = EOrcenTraversal::LadderDown;
        LadderMotion = -1.f;
        SetAction(EOrcenAction::Climb);
        LadderGuard->Alert(this);
        SetAction(EOrcenAction::Idle);
        ClimbPath = {};
        LadderMotion = 0.f;
        SetActorLocation(Hideout);
        LadderGuard->UpdateEnemy(.3f,this);
        const auto ExitArea = LadderGuard->SearchArea();
        Expect(LadderGuard->bInspecting && LadderGuard->LastSeenLocation().Equals(LadderReport,.1) &&
            ExitArea.Exit.Equals(Landing,.1) && LadderGuard->SearchSecondsLeft() >= OriginalTime-.3f,
            TEXT("heavy inspects the projected landing with the ladder report and normal search budget"));
        Expect(ExitArea.Contains(Landing + FVector(1.25,0,0)*OriginalRadius,OriginalRadius) &&
            !ExitArea.Contains(Landing + FVector(1.26,0,0)*OriginalRadius,OriginalRadius) &&
            !ExitArea.Contains(Landing + FVector(0,1.1,0)*OriginalRadius,OriginalRadius) &&
            !ExitArea.Contains(Landing + FVector(0,-1.1,0)*OriginalRadius,OriginalRadius),
            TEXT("ladder extension starts at the landing and follows the inferred heading for 25 percent"));
        LadderGuard->LeaveSearch();
        LadderGuard->SetActorTransform(HeavyPost);

        // Two witnesses see the target independently, beyond each other's
        // alarm radius. Remove the leader in mid-search and retain progress.
        bCrouchedStance = false;
        SetActorLocation(Center);
        // Start with the acolyte leading so the sentry who takes over is
        // the casualty in the subsequent coverage and body-memory checks.
        auto* Next = Guards[2];
        Swap(Guard,Next);
        Guard->SetActorLocationAndRotation(FVector(-930,0,98),FRotator::ZeroRotator);
        Next->SetActorLocationAndRotation(FVector(980,0,98),FRotator(0,180,0));
        Guard->UpdateEnemy(.7f,this);
        Expect(Guard->IsSearchLeader() && !Next->SearchPartyId(), TEXT("first witness starts beyond the other guard's call radius"));
        Next->UpdateEnemy(.7f,this);
        Expect(Next->bHasContact && Next->IsSearchLeader() && Guard->IsSearchLeader() && Next->SearchPartyId() != Guard->SearchPartyId(),
            TEXT("independent sightings stay separate beyond shout range"));
        SetActorLocation(Hideout);
        Next->UpdateEnemy(.3f,this);
        Next->SetActorLocation(FVector(200,0,98));
        Guard->bHasContact = false;
        Next->UpdatePartyCommunication(OrcenTuning().ChaseCallInterval);
        Next->UpdatePartyCommunication(OrcenTuning().ChaseReaction);
        Guard->SetActorLocation(Center);
        Guard->UpdateEnemy(.3f,this);
        Expect(Next->bCoordinating && Guard->bInspecting,TEXT("helper turns while leader inspects"));
        const FVector Revised(400,0,98);
        SetActorLocation(Revised);
        GetCharacterMovement()->Velocity = FVector(0,-450,0);
        Next->SetActorRotation(FRotator::ZeroRotator);
        Next->UpdateEnemy(.05f,this);
        Expect(Next->IsSearchLeader() && !Next->bCoordinating && !Guard->bInspecting && Next->bHasContact && Guard->bAlerted &&
            Guard->SearchDestination().Equals(Revised) && Guard->InitialSearchHeading().Y < -.99 &&
            Guard->SearchSecondsLeft() == 0.f && Guard->SearchCoverageCount() == 0,
            TEXT("the new witness takes over during coordination and interrupts the inspection"));
        Swap(Guard,Next);
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(Hideout);
        Guard->SetActorLocation(Revised);
        Next->SetActorLocation(FVector(200,0,98));
        Guard->bHasContact = false;
        Next->UpdatePartyCommunication(.2f);
        Next->UpdateEnemy(.3f,this);
        Guard->UpdateEnemy(.3f,this);
        Guard->UpdateEnemy(.45f,this);
        const int32 PriorId = Guard->SearchPartyId(), Covered = Guard->SearchCoverageCount();
        // Collect the seen samples which remain active at the solo size.
        TArray<FVector> Retained;
        const auto SoloArea = Guard->SearchArea();
        for (int32 I = 0; I < Guard->CoveragePoints().Num(); ++I)
        {
            const FVector Cell = Guard->CoveragePoints()[I];
            if (Guard->CoverageSamples()[I] > 0 && SoloArea.Contains(Cell,OriginalRadius)) Retained.Add(Cell);
        }
        const float Remaining = Guard->SearchSecondsLeft();
        Guard->Kill();
        Expect(Next->IsSearchLeader() && Next->SearchPartyId() == PriorId &&
            Remaining > 0.f && Remaining < OriginalTime && Next->SearchSecondsLeft() == Remaining &&
            Next->CoverageRadius() == OriginalRadius && !Retained.IsEmpty() && Covered >= Retained.Num() &&
            Next->SearchCoverageCount() == Retained.Num() &&
            !Retained.ContainsByPredicate([Next](FVector Point){ return !Next->SearchCellSeen(Point); }),
            TEXT("leader death transfers the original search deadline and visible area"));
        Guards[3]->SetActorLocation(Revised + FVector(180,0,0));
        Guards[3]->JoinSearch(Next->Party);
        Next->AdvanceSearchClock(.2f);
        Guards[4]->SetActorLocation(Revised + FVector(0,180,0));
        Guards[4]->JoinSearch(Next->Party);
        Expect(Guards[3]->bCoordinating && Guards[4]->bCoordinating && !Next->bCoordinating,
            TEXT("two quick arrivals share a helper pause"));
        Next->AdvanceSearchClock(.22f);
        Expect(!Guards[3]->bCoordinating && !Guards[4]->bCoordinating,
            TEXT("the second arrival does not extend the existing pause"));
        Guards[4]->LeaveSearch();
        Expect(Guards[3]->SearchLeader() == Next && Guards[3]->SearchPartyId() == PriorId &&
            FVector::DotProduct(Guards[3]->InitialSearchHeading(),Next->InitialSearchHeading()) < -.99 &&
            FMath::IsNearlyEqual(Guards[3]->SearchSecondsLeft(),Remaining-.42f,.001f),
            TEXT("remaining helper turns opposite after a departure without restarting the hunt"));
        // Recreate the last south-stair sighting in the 16:39:32 capture.
        // Keep the player out of range from now on so real movement and
        // sight sampling must follow the frozen report alone.
        Next->EndSearch();
        Guards[2]->SetActorTickEnabled(false);
        Guards[4]->SetActorTickEnabled(false);
        auto* Heavy = Guards[3];
        Heavy->SetActorLocationAndRotation(FVector(534.544,-1595.693,178.099), FRotator(0,-153.34,0));
        Heavy->GetCharacterMovement()->StopMovementImmediately();
        Heavy->ConsumeMovementInputVector();
        SetActorLocation(StairReport);
        GetCharacterMovement()->Velocity = FVector(-718,-84,0);
        Heavy->Alert(this);
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(FVector(2240.,1500.,98.));
        Heavy->UpdateEnemy(.3f,this);
        IncidentId = Heavy->SearchPartyId();
        StairStartTime = Clock;
        Expect(Heavy->bInspecting && OrcenCoverage::DebugMarkAt(*Heavy,StairReport) != EDebugMark::Blocked &&
            OrcenCoverage::DebugMarkAt(*Heavy,FVector(-92.136,-1809.092,518)) != EDebugMark::Blocked,
            TEXT("the last visible tread and the hidden gallery behind it are both searchable"));
        return;
    }
    bool Finished = true;
    int32 Searching = 0;
    for (int32 I = 1; I <= 4; ++I) Searching += Guards[I]->bFanningOut ? 1 : 0;
    if (Searching > 0 && FirstOnScene == 0)
    {
        // Several guards can start their sectors on the same tick. Find the
        // physical arrival independently of the party's leader and sector flags.
        FirstOnScene = 1;
        for (int32 I = 2; I <= 4; ++I)
            if (FVector::DistSquared(Guards[I]->GetActorLocation(), Report) <
                FVector::DistSquared(Guards[FirstOnScene]->GetActorLocation(), Report)) FirstOnScene = I;
        SweepStarted = Clock;
        const AOrcenFighter& Arrived = *Guards[FirstOnScene];
        Expect(FVector::Dist(Arrived.GetActorLocation(), Report) <= 30.1 &&
            Arrived.IsSearchLeader() && Arrived.bFanningOut && Arrived.bInspecting,
            TEXT("the first guard at the report leads the inspection"), FirstOnScene);
        Expect(FMath::Abs(Arrived.SearchSecondsLeft() - OrcenTuning().SearchTime) < .1f,
            TEXT("the first arrival starts the full search budget"), FirstOnScene);
    }
    if (Searching > 0)
    {
        const AOrcenFighter* Lead = Guards[FirstOnScene];
        const int32 Pass = Lead->SearchCoveragePass();
        bShared &= Pass >= PreviousPass && (Pass > PreviousPass || Lead->SearchCoverageCount() >= PreviousSeen);
        PreviousSeen = Lead->SearchCoverageCount();
        PreviousPass = Pass;
        PeakSeen = FMath::Max(PeakSeen,PreviousSeen);
        Cells = Lead->SearchCellCount();
        for (int32 I = 1; I <= 4; ++I)
            bShared &= Guards[I]->SearchLeader() == Lead && Guards[I]->SearchPartyId() == IncidentId &&
                Guards[I]->SearchCoverageCount() == PreviousSeen && Guards[I]->SearchCoveragePass() == Pass &&
                FMath::Abs(Guards[I]->SearchSecondsLeft() - Lead->SearchSecondsLeft()) < .1f;
    }
    for (int32 I = 1; I <= 4; ++I)
    {
        AOrcenFighter& Guard = *Guards[I];
        FSearchTrace& Trace = Traces[I];
        const FVector Pos = Guard.GetActorLocation();
        const double Distance = FVector::Dist2D(Pos, Report);
        const double DistanceHome = FVector::Dist2D(Pos, Guard.Home);
        if (Trace.bDone)
        {
            Trace.bReturning |= !Guard.bSearching && !Guard.bAlerted &&
                (DistanceHome < 60. || DistanceHome < Trace.HomeDistance - 200.);
            continue;
        }
        Trace.bFrozen &= Guard.LastSeenLocation().Equals(Report) && !Guard.bHasContact;
        // Two different gallery assignments can still jam the same ladder.
        if (!Guard.LadderBlocked()) Trace.BlockedSince = 0.f;
        else if (Trace.BlockedSince == 0.f) Trace.BlockedSince = Clock;
        else Trace.LadderStall = FMath::Max(Trace.LadderStall,Clock-Trace.BlockedSince);
        if (Guard.bFanningOut && Trace.Arrival == 0.f)
        {
            Trace.Arrival = Clock;
            Expect(Guard.LastKnown.Equals(Report), TEXT("all arriving guards use the same report"), I);
            Expect(FMath::Abs(Guard.SearchSecondsLeft() + Clock - SweepStarted - OrcenTuning().SearchTime) < .1f,
                TEXT("all arriving guards share the first arrival's deadline"), I);
        }
        if (Guard.bFanningOut && !Guard.bInspecting && !Trace.bAssigned)
        {
            Trace.bAssigned = true;
            Trace.FirstGoal = Guard.SearchDestination();
            for (int32 J = 1; J <= 4; ++J)
                if (J != I && Guards[J]->bFanningOut && !Guards[J]->bInspecting)
                    Expect(FVector::Dist2D(Trace.FirstGoal, Guards[J]->SearchDestination()) > 150.,
                        TEXT("new assignments stay distinct from current search destinations"), I);
        }
        if (Guard.bFanningOut && !Guard.bInspecting)
        {
            Trace.bSpread |= Distance > 265.;
            const int32 Contribution = Guard.SearchContribution();
            const int32 Pass = Guard.SearchCoveragePass();
            const int32 Gain = FMath::Max(0,Contribution - (Pass == Trace.Pass ? Trace.Contribution : 0));
            Trace.Contribution = Contribution;
            Trace.Pass = Pass;
            Trace.Coverage += Gain;
            Trace.PeakContribution = FMath::Max(Trace.PeakContribution,Contribution);
            if (!OrcenGallery::StairSide(Pos))
            {
                (OrcenGallery::Contains(Pos) ? Trace.UpperGain : Trace.LowerGain) += Gain;
                Trace.OtherFloorGain = FMath::Min(Trace.UpperGain,Trace.LowerGain);
            }

            const FVector Goal = Guard.SearchDestination();
            Trace.bWithinRadius &= FMath::IsNearlyEqual(Guard.CoverageRadius(),
                FMath::Sqrt(float(Searching)) * OrcenTuning().SearchRadius,.01f) &&
                Guard.SearchArea().Contains(Goal,Guard.CoverageRadius());
            if (Guard.SearchLeg >= 0)
            {
                if (Trace.Leg != Guard.SearchLeg)
                {
                    Trace.Leg = Guard.SearchLeg;
                    Trace.LegStart = Pos;
                    Trace.LegStartCoverage = Trace.Coverage;
                    Trace.bVisitedLeg = false;
                }
                const double Travel = FVector::Dist(Trace.LegStart,Pos);
                const int32 LegGain = Trace.Coverage-Trace.LegStartCoverage;
                if (LegGain >= 3 && Travel > Trace.LongLeg)
                {
                    Trace.LongLeg = Travel;
                    Trace.LongLegGain = LegGain;
                }
                const bool bArrived = FVector::Dist(Pos,Goal) < 90.;
                const bool bProductive = Travel >= 100. && LegGain >= 3;
                if (!Trace.bVisitedLeg && (bArrived || bProductive) &&
                    (Trace.Visits == 0 || FVector::Dist(Trace.LastVisit,Pos) > 80.))
                {
                    Trace.bVisitedLeg = true;
                    Trace.LastVisit = Pos;
                    ++Trace.Visits;
                    Trace.Points += FString::Printf(TEXT(" (%.0f,%.0f)"), Pos.X, Pos.Y);
                }
            }
        }
        if (Trace.Arrival > 0.f && !Guard.bSearching)
        {
            Trace.bDone = true;
            Trace.HomeDistance = DistanceHome;
            if (I == 1)
            {
                // The last viewpoint can be on another floor. Give the
                // sentry time to follow the return route at its post speed.
                constexpr float ReturnSpeed = 135.f;
                const double Remaining = Guard.PostDistance(Guard.Home,ReturnSpeed);
                if (Remaining < DBL_MAX)
                    ReturnDeadline = FMath::Max(ReturnDeadline,Clock+float(Remaining/ReturnSpeed)+3.f);
            }
            UE_LOG(LogTemp, Display, TEXT("ORCEN_SEARCH_TEST guard %d %.2fs, %d reached or productive viewpoints, %d new cells across floors, "
                "longest productive leg %.0f cm (%d new cells), %d personally checked, XY cm:%s"),
                I, Clock - Trace.Arrival, Trace.Visits, Trace.OtherFloorGain, Trace.LongLeg, Trace.LongLegGain,
                Trace.Coverage, *Trace.Points);
            Expect(Trace.bFrozen, TEXT("no hidden position updates throughout travel and sweep"), I);
            Expect(Trace.LadderStall < 2.f, TEXT("the search party keeps the ladder moving"), I);
            Expect(Trace.bWithinRadius, TEXT("all goals within radius as guards expand their coverage"), I);
            // A sweep can spend more of its fixed deadline reaching a
            // distant second viewpoint. Require actual new coverage for
            // that route to stand in for reaching a third viewpoint.
            const bool bProductiveLongLeg = Trace.LongLeg >= OrcenTuning().SearchRadius &&
                Trace.PeakContribution >= Cells*.10;
            Expect(Trace.Coverage >= 3 && (Trace.Visits >= 3 ||
                (Trace.Visits == 2 && (Trace.OtherFloorGain > 0 || bProductiveLongLeg))),
                TEXT("reached three viewpoints or covered new ground on both floors or on a long second leg"), I);
            Expect(!Guard.bAlerted && Trace.bSpread, TEXT("physically spread and disengaged"), I);
            Expect(FMath::Abs(Clock - SweepStarted - OrcenTuning().SearchTime) < .1f,
                TEXT("timer expired on the first arrival's schedule"), I);
        }
        Finished &= Trace.bDone;
    }
    const bool bPatrol = Traces[2].bReturning && Traces[3].bReturning;
    if (Clock < ReturnDeadline && (!Finished || !bPatrol || FVector::Dist(Guards[1]->GetActorLocation(), Guards[1]->Home) > 45.)) return;
    for (int32 I = 1; I <= 4; ++I)
        if (!Traces[I].bDone)
        {
            UE_LOG(LogTemp, Error, TEXT("Guard %d stuck at %s toward %s"), I,
                *Guards[I]->GetActorLocation().ToString(), *Guards[I]->RoutePoint.ToString());
            Expect(false, TEXT("completed full search"), I);
        }
    Expect(FVector::Dist(Guards[1]->GetActorLocation(), Guards[1]->Home) <= 45., TEXT("sentry returned to post"));
    Expect(bPatrol, TEXT("mobile guards moving back toward patrol routes"));
    UE_LOG(LogTemp,Display,TEXT("Four guards saw up to %d / %d cells in a pass"),PeakSeen,Cells);
    Expect(bShared && Cells > 50 && PeakSeen > Cells*.65 && PeakSeen <= Cells,
        TEXT("four guards share one visibility map, pass count and deadline"));
    const FString Base = FPaths::ProjectSavedDir() / TEXT("TEST_Captures/Search");
    Expect(IFileManager::Get().MakeDirectory(*FPaths::GetPath(Base), true) && OrcenRecorder::Save(GetWorld(), Base),
        TEXT("captured search party for diagnostics"));
    for (int32 I = 2; I <= 3; ++I)
    {
        AOrcenFighter& Patroller = *Guards[I];
        Patroller.SetActorLocation(I == 2 ? AcolyteStart : HeavyStart);
        Patroller.GetCharacterMovement()->StopMovementImmediately();
        Patroller.ConsumeMovementInputVector();
        Patroller.bHeadingHome = true;
        Patroller.RouteRefresh = Patroller.PatrolPause = 0.f;
    }
    OrcenTuning().AlertRadius = 1600.f;
    AOrcenFighter* Guard = Guards[1];
    // Take the south route around the pier while the patrollers cross to its west.
    Guard->SetActorLocation(PierStart);
    Guard->GetCharacterMovement()->StopMovementImmediately();
    Guard->ConsumeMovementInputVector();
    Guard->Investigate(FVector(-600,520,98));
    Guard->UpdateEnemy(25.f, this);
    Expect(!Guard->bSearching && !Guard->bAlerted, TEXT("unreachable point eventually abandoned"));
    Expect(!OrcenRoutes::Clear(GetWorld(), PierStart, PierReport) &&
        OrcenRoutes::Clear(GetWorld(), PierReport, PierReport), TEXT("sound report is reachable only around the pier"));
    Guard->Investigate(PierReport);
    EdgeStart = Clock;
}
#endif
