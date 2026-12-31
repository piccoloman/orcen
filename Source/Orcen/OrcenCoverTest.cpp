#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVisuals.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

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
            return !World->SweepTestByChannel(Point,Other,FQuat::Identity,ECC_Camera,Capsule);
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
        Place(this, {-1740,-1010,98}, -90.);
        Place(Heavy, {-1740,-1450,98}, 90.);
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
        Detour = FMath::Max(Detour, FMath::Abs(Pos.X + 1740.));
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
    const int32 Gaps = Stage < 4 ? 5 : 18;
    if (Stage == 2 || Stage == 4)
    {
        Place(Heavy,Report,-19.13);
        Place(this,Report,0.);
        Heavy->Alert(this);
        Place(this,{-2220,1450,98},0.);
        Heavy->SearchHeading = FVector(.945,-.328,0.).GetSafeNormal();
        const float NormalTime = OrcenTuning().SearchTime;
        OrcenTuning().SearchTime = Available;
        Heavy->UpdateEnemy(.3f,this);
        OrcenTuning().SearchTime = NormalTime;
        Heavy->SetActorLocationAndRotation(FVector(-2070.855,-302.743,98.15),FRotator(0,96.27,0));
        Heavy->bInspecting = false;
        Heavy->SearchLeg = 4;
        auto& Cells = Heavy->SearchCoverage.Visible;
        if (!Heavy->bFanningOut || Heavy->SearchCellCount()!=207)
        {
            Check(false,TEXT("recorded solo gallery search has 207 walkable samples"));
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
        Check(Heavy->SearchCoverageCount()==207-Gaps && Counts.Unchecked==Gaps && Counts.UncheckedGallery==Gaps,
            Gaps==5 ? TEXT("202 of 207 samples seen with all five gaps on the gallery") :
                TEXT("189 of 207 samples seen with all 18 gaps on the gallery"));
        Heavy->SearchRemaining = 2.f;
        Check(!Heavy->ChooseSearchPoint() || !OrcenGallery::Contains(Heavy->SearchDestination()),
            TEXT("no gallery trip when the remaining time is shorter than a ladder climb"));
        Heavy->SearchRemaining = Available;
        Heavy->RecentGoals.Reset();
        Heavy->SearchLeg = 4;
        Check(Heavy->ChooseSearchPoint() && OrcenGallery::Contains(Heavy->SearchDestination()) &&
            Heavy->SearchCoverageCount()==207-Gaps, TEXT("with time to climb the heavy targets the gallery without pre-marking it"));
        ++Stage;
        Started = Time;
        return;
    }
    if (Stage == 3 || Stage == 5)
    {
        static bool bClimbed = false;
        bClimbed |= Heavy->IsOnLadder();
        if (ElapsedTime < 14.f && !(Heavy->bScanning && Heavy->SearchCoverageCount()==207)) return;
        UE_LOG(LogTemp,Display,TEXT("Cover gallery %d gaps, %.2fs at %s toward %s, %d/207 seen"),
            Gaps,ElapsedTime,*Pos.ToString(),*Heavy->SearchDestination().ToString(),Heavy->SearchCoverageCount());
        Check(bClimbed && Heavy->bScanning && OrcenGallery::Contains(Pos) && Heavy->SearchCoverageCount()==207 &&
            Heavy->LastSeenLocation().Equals(Report,1.) && !Heavy->bHasContact &&
            FMath::IsNearlyEqual(Heavy->SearchSecondsLeft()+ElapsedTime,Available,.1f),
            TEXT("heavy climbs and scans the remaining gallery cells on the original deadline"));
        if (Stage == 3)
        {
            bClimbed = false;
            Stage = 4;
            return;
        }
    }
    // Recruit one guard at a time. Compare real fixed points in the central
    // aisle, including an unchecked one near the checked part of the grid.
    FOrcenTuning& T = OrcenTuning();
    const float Base = T.SearchRadius, Sight = T.SightDistance;
    const FVector Center(0,0,98), Near(500,0,98), Unseen(700,0,98), Outer(1800,0,98);
    Place(Heavy, Center, 0.);
    Place(this, Center, 0.);
    Heavy->Alert(this);
    Place(this, {-2220,1450,98}, 0.);
    T.SightDistance = 610.f;
    Heavy->UpdateEnemy(.3f,this);
    for (int32 I = 0; I < 24; ++I) Heavy->RecordSearchCoverage(.12f);
    T.SightDistance = Sight;
    Check(Base == 1000.f && Heavy->CoverageRadius() == Base && Heavy->SearchCellSeen(Near) &&
        !Heavy->SearchCellSeen(Unseen),TEXT("solo starts at ten metres with real sight samples"));
    Heavy->AdvanceSearchClock(.6f);
    const float Remaining = Heavy->SearchSecondsLeft();
    const int32 Id = Heavy->SearchPartyId();
    TArray<AOrcenFighter*> Team = {Heavy};
    for (int32 GuardNumber : {2,1,4,5,6})
    {
        // Only a physically present helper earns a new sector. Use distinct
        // points within joining distance without overlapping any capsules.
        const FVector Around = FVector(175,0,0).RotateAngleAxis(60. * Team.Num(), FVector::UpVector);
        auto* Joiner = GetWorld()->SpawnActor<AOrcenFighter>(Center + Around, FRotator::ZeroRotator);
        if (!Joiner) { Check(false,TEXT("spawn test patrol")); Finish(); return; }
        Joiner->GuardId = GuardNumber;
        Joiner->InitializeEnemy(GuardNumber <= 4 ? GuardNumber : 7-GuardNumber, FVector::ZeroVector);
        Team.Add(Joiner);
        Heavy->CallNearby();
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
    Heavy->CallNearby();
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
    Successor->CallNearby();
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
