#include "OrcenSearchParty.h"
#include "OrcenArena.h"
#include "OrcenGameMode.h"
#include "OrcenHills.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

AOrcenFighter* AOrcenFighter::SearchLeader() const
{
    return Party ? Party->Leader() : nullptr;
}

int32 AOrcenFighter::SearchPartyId() const
{
    return Party ? Party->Id : 0;
}

float AOrcenFighter::BaseSearchRadius() const
{
    return Party ? Party->BaseRadius : SearchLimit;
}

OrcenCoverage::FSearchArea AOrcenFighter::SearchArea() const
{
    if (Party && Party->Remaining > 0.f) return Party->Area;
    OrcenCoverage::FSearchArea Area;
    Area.Origin = Area.Exit = LastKnown;
    return Area;
}

bool AOrcenFighter::IsBodySearch() const
{
    return Party && Party->Body.IsValid();
}

void AOrcenFighter::ClearRecentSearchGoals()
{
    auto StartFreshPass = [](AOrcenFighter& Guard)
    {
        Guard.RecentGoals.Reset();
        Guard.SearchExpected.Reset();
        Guard.SearchViewHeading = FVector::ZeroVector;
        Guard.SearchPlanDelay = Guard.SearchPlanReview = 0.f;
        Guard.bSearchPlanInvalidated = true;
    };
    if (!Party)
    {
        StartFreshPass(*this);
        return;
    }
    for (const auto& Member : Party->Members)
        if (Member.IsValid()) StartFreshPass(*Member);
}

void AOrcenFighter::ResetSweep()
{
    if (Glimpse.Remaining > 0.f) ActivePassage = 0;
    Glimpse = {};
    ReportProgress = {};
    CallCue = 0.f;
    bSearching = bFanningOut = bScanning = bInspecting = bCoordinating = false;
    bCanCall = false;
    SearchLeg = 0;
    SearchVia = FVector::ZeroVector;
    SearchGoal = RoutePoint = GetActorLocation();
    SearchTravelLimit = 4.5f;
    bSearchPlanInvalidated = false;
    SearchPlanDelay = SearchPlanReview = SearchStallTime = 0.f;
    SearchViewHeading = FVector::ZeroVector;
    ScanYaw = ScanFocus = 0.;
    ScanDuration = SearchLimit = 0.f;
    SearchRemaining = LegElapsed = RouteRefresh = 0.f;
    RecentGoals.Reset();
    SearchExpected.Reset();
    ResetSearchCoverage();
}

void AOrcenFighter::PromoteWitness()
{
    AOrcenFighter* Lead = SearchLeader();
    if (!Lead || Lead->bHasContact || Party->Remaining > 0.f) return;
    // Check both on sighting and on losing contact. A helper who ticked
    // first this frame can take over, but a stale contact cannot.
    const int32 Witness = Party->Members.IndexOfByPredicate([](const auto& Member)
    {
        return Member.IsValid() && Member->IsAlive() && !Member->IsHeld() &&
            Member->bHasContact && Member->LastContactFrame == GFrameCounter;
    });
    if (Witness <= 0) return;
    Party->Members.Swap(0,Witness);
    // This changes who can start the sweep, never anyone's personal report.
    OrcenRecorder::Event(TEXT("search_leader"), *Party->Members[0].Get(), Lead, Party->Id);
}

void AOrcenFighter::ClearPursuitReport()
{
    MotionSighting = 0;
    StairTrailExit.Reset();
    ChaseCall = {};
    bHasContact = false;
    TimeUnseen = 0.f;
}

void AOrcenFighter::LeaveSearch(bool bStranded)
{
    ChangeParty(nullptr,bStranded);
    ClearPursuitReport();
}

// Moving between groups leaves the fighter's own observations intact.
// Only accepting a different report should replace them.
void AOrcenFighter::ChangeParty(TSharedPtr<FOrcenSearchParty> Next, bool bStranded)
{
    RepositionLeft = 0.f;
    CombatStep = {};
    MeleeInspectionLeft = 0.f;
    if (Party)
    {
        const bool bWasLeader = !Party->Members.IsEmpty() && Party->Members[0].Get() == this;
        Party->Members.RemoveAll([this](const auto& Member) { return !Member.IsValid() || Member.Get() == this; });
        // Prefer a helper already on site. If everyone is still travelling,
        // the successor keeps the clock but must reach the report before calling.
        if (bWasLeader && Party->Remaining > 0.f)
        {
            const int32 Arrived = Party->Members.IndexOfByPredicate([](const auto& Member)
            {
                return Member->IsAlive() && Member->bFanningOut;
            });
            if (Arrived > 0) Party->Members.Swap(0, Arrived);
        }
        else if (bWasLeader)
        {
            // During pursuit prefer a witness to a listener with an old call.
            int32 Witness = Party->Members.IndexOfByPredicate([](const auto& Member)
            {
                return Member->IsAlive() && !Member->IsHeld() && Member->bHasContact;
            });
            if (bStranded && Witness == INDEX_NONE)
            {
                double Closest = DBL_MAX;
                for (int32 I = 0; I < Party->Members.Num(); ++I)
                {
                    const auto& Member = Party->Members[I];
                    if (!Member->IsAlive() || Member->IsHeld()) continue;
                    const double Gap = Member->PostDistance(Member->ApproachPoint, Member->Kind == 3 ? 335.f : 430.f);
                    if (Gap < Closest) { Closest = Gap; Witness = I; }
                }
            }
            if (Witness > 0) Party->Members.Swap(0, Witness);
        }
        AOrcenFighter* Lead = SearchLeader();
        Party.Reset();
        if (Lead)
        {
            if (bWasLeader)
            {
                const int64 Cursor = Lead->SearchCoverage.Cursor;
                const float NextSample = Lead->SearchCoverage.NextSample;
                const uint64 Revision = Lead->SearchCoverage.Revision + 1;
                Lead->SearchCoverage = MoveTemp(SearchCoverage);
                Lead->SearchCoverage.Cursor = Cursor;
                Lead->SearchCoverage.NextSample = NextSample;
                Lead->SearchCoverage.Revision = Revision;
                Lead->RouteRefresh = 0.f;
                OrcenRecorder::Event(TEXT("search_leader"), *Lead, this, Lead->SearchPartyId());
            }
            if (Lead->bFanningOut && bFanningOut) Lead->CoordinateSectors(bWasLeader);
        }
    }
    ResetSweep();
    PartyExchanges.Reset();
    PartyCallElapsed = 0.f;
    Party = MoveTemp(Next);
    bSearching = IsBodySearch();
    bAlerted = Party && !bSearching;
    if (!Party) return;
    Party->Members.Add(this);
    // Exchange past discoveries when groups meet. A late recruit can bring
    // news of an old investigation, but only a fresh sighting earns time.
    if (IsBodySearch()) InvestigatedBodies.Add(Party->Body);
    for (const auto& Member : Party->Members)
        if (Member.IsValid() && Member.Get() != this && GetDistanceTo(Member.Get()) <= OrcenTuning().AlertRadius)
        {
            InvestigatedBodies.Append(Member->InvestigatedBodies);
            Member->InvestigatedBodies.Append(InvestigatedBodies);
        }
}

void AOrcenFighter::BroadcastBellAlarm(AOrcenFighter& Player)
{
    const auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
    // The sound supplies a destination, never a sighting. Reuse the
    // current pursuit so witnesses and listeners keep their own reports.
    const auto Pursuit = PursuitFor(&Player,false);
    Pursuit->Point = Pursuit->Approach = Game->BellPoint();
    Pursuit->Direction = GetActorForwardVector();

    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!It->Kind || !It->IsAlive()) continue;
        It->bRunningToBell = false;
        It->BellPullProgress = 0.f;
        It->bHeardBell = true;
        It->UseSecondaryPatrol();
        It->RecognitionMultiplier = FMath::Max(1.f,Game->BellRecognitionMultiplier);
        It->bKnowsPlayerThreat = true;
        if (It->IsBystander())
        {
            It->BystanderState.bSeekingHelp = false;
            if (*It != this) continue;
        }

        // A priest or civilian can carry a personal observation without
        // holding a pursuit slot. Keep existing player searches local too.
        const bool bKeepReport = It->bHasContact || It->IsListening() ||
            (It->Party && !It->IsBodySearch()) || It->Priest.bPlayerReport ||
            (It->IsBystander() && It->bRecognizedPlayer);
        if (It->IsPriest())
        {
            It->StopHealing();
            It->Priest = {};
        }
        // Existing local chases keep their own leaders and their own reports.
        if (It->Party && It->Party->IsPursuit()) continue;
        if (bKeepReport) It->ChangeParty(Pursuit);
        else It->JoinSearch(Pursuit);
    }
    // The ringer starts in charge. Normal witness promotion takes over
    // as soon as a guard confirms sight.
    Pursuit->Members.Swap(0,Pursuit->Members.IndexOfByKey(this));
    SplitDisconnectedParty();
}

void AOrcenFighter::EndSearch()
{
    auto Finish = [](AOrcenFighter* Guard)
    {
        Guard->LeaveSearch();
        Guard->bHeadingHome = true;
        Guard->PatrolPause = 0.f;
        OrcenRecorder::Event(TEXT("search_ended"), *Guard);
    };
    if (!Party) { Finish(this); return; }
    // End the incident as a unit, without electing successors as members leave.
    auto Members = MoveTemp(Party->Members);
    for (const auto& Member : Members)
        if (Member.IsValid()) Finish(Member.Get());
}

void AOrcenFighter::JoinSearch(TSharedPtr<FOrcenSearchParty> Incident, bool bBatch, bool bReport)
{
    if (Party == Incident) return;
    ChangeParty(MoveTemp(Incident));
    ClearPursuitReport();
    LastKnown = Party->Point;
    ApproachPoint = Party->Approach;
    SearchHeading = Party->Direction;
    if (Party->Remaining > 0.f && !bReport)
    {
        PrepareSector();
        if (bFanningOut && !bBatch) SearchLeader()->CoordinateSectors();
    }
}

// Snapshot the approach while the subject is visible. Neither a confirmed
// report nor a glimpse follows the player after losing sight.
static FVector ObservedApproach(const AOrcenFighter& Player)
{
    if (Player.IsUsingHideBox()) return Player.HideBoxApproach();
    FVector Point = Player.GetActorLocation();
    if (OrcenHills::Enabled()) return OrcenCoverage::OnHillGround(Point);
    if (Player.IsOnLadder())
    {
        const bool bUp = Player.LadderInput() == 0.f ?
            Point.Z > 98. + OrcenGallery::DeckZ * .5 : Player.LadderInput() > 0.f;
        return bUp ? OrcenGallery::LadderTop() : OrcenGallery::LadderFoot();
    }
    if (Player.IsAirborne() || Player.IsClimbing())
    {
        FHitResult Floor;
        if (Player.GetWorld()->SweepSingleByChannel(Floor, Point, Point - FVector(0,0,1000), FQuat::Identity,
            ECC_Camera, FCollisionShape::MakeCapsule(39.f,96.f)) && !Floor.bStartPenetrating)
            Point.Z = Floor.Location.Z + 2.;
    }
    return Point;
}

static TOptional<FVector> ObservedStairExit(const AOrcenFighter& Player, FVector Point, FVector Motion)
{
    if (OrcenHills::Enabled()) return {};
    const auto* Movement = Player.GetCharacterMovement();
    if (!Movement->IsMovingOnGround() || Player.IsClimbing() || Motion.SizeSquared2D() <= 100.) return {};
    const int32 Side = OrcenGallery::StairSide(Point);
    if (!Side) return {};
    const double TreadOffset = Point.Z-OrcenGallery::GalleryStandOffset-OrcenGallery::StairHeight(Point);
    // The walking capsule can ride a neighboring higher riser while its
    // centre still projects onto a lower tread. Allow a step above, with
    // a tighter check below so courtyard walkers never count as stair users.
    if (TreadOffset < -OrcenGallery::Riser*.75 || TreadOffset > Movement->MaxStepHeight) return {};
    FVector Ascent(Side,0.,0.);
    if (const auto* Flight = OrcenStairs::Find(Side))
    {
        const double Along = Flight->Progress(Point);
        Ascent = (Flight->Point(Along+40.)-Flight->Point(Along-40.)).GetSafeNormal2D();
    }
    const double Travel = Motion.GetSafeNormal2D().Dot(Ascent);
    if (FMath::Abs(Travel) <= .5) return {};
    return Travel > 0. ? OrcenGallery::StairTop(Side) : OrcenGallery::StairFoot(Side);
}

TSharedPtr<FOrcenSearchParty> AOrcenFighter::PursuitFor(AOrcenFighter* Player, bool bLocalCall)
{
    if (Party && Party->IsPursuit()) return Party;
    // A new witness may coordinate with a pursuer in earshot. Accepting
    // their position is a separate, delayed decision in HearChaseCall.
    if (bLocalCall)
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (*It == this || !It->IsGuard() || !It->IsAlive() || It->IsHeld() || !It->Party ||
                !It->Party->IsPursuit() || It->Party->Player != Player ||
                GetDistanceTo(*It) > OrcenTuning().AlertRadius) continue;
            It->SplitDisconnectedParty();
            if (IsGuard() && !IsPriest()) RecordCall(*It,Player->GetActorLocation());
            return It->Party;
        }
    }
    auto Pursuit = MakeShared<FOrcenSearchParty>();
    Pursuit->Id = Player->NextPartyId++;
    Pursuit->Player = Player;
    return Pursuit;
}

void AOrcenFighter::RememberBystanderSighting(AOrcenFighter* Player, bool bNewContact)
{
    if (!CanReportViolence()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Seen = Player->GetActorLocation();
    const FVector Approach = ObservedApproach(*Player);
    const FVector Motion = Player->GetVelocity();
    const auto StairExit = ObservedStairExit(*Player,Seen,Motion);
    const bool bCurrent = BystanderReportTime >= 0. && Now-BystanderReportTime <= BystanderReportLifetime;
    BystanderReportTime = Now;
    // Refresh a visible observation without making nearby guards restart
    // their sweep for small movements or a stationary target.
    if (!bNewContact && bCurrent && StairTrailExit == StairExit && FVector::DistSquared(LastKnown,Seen) < FMath::Square(100.) &&
        FVector::DistSquared(ApproachPoint,Approach) < FMath::Square(100.)) return;

    LastKnown = Seen;
    ApproachPoint = Approach;
    StairTrailExit = StairExit;
    Sighting = ++Player->Sighting;
    const bool bMoving = Motion.SizeSquared2D() > 100.;
    SearchHeading = bMoving ? Motion.GetSafeNormal2D() : (Seen-GetActorLocation()).GetSafeNormal2D();
    MotionSighting = bMoving ? Sighting : 0;
    if (Player->IsOnLadder())
    {
        SearchHeading = Approach.Z > OrcenGallery::DeckZ ? -FVector::ForwardVector : FVector::ForwardVector;
        MotionSighting = 0;
    }
}

void AOrcenFighter::DeliverBystanderReport(AOrcenFighter* Player, bool bRequested)
{
    if (!IsAlive() || IsHeld() ||
        !CanReportViolence() ||
        (!bRequested && bBystanderReportDelivered) || BystanderReportTime < 0. ||
        GetWorld()->GetTimeSeconds()-BystanderReportTime > BystanderReportLifetime) return;

    bool bInformedGuardNearby = false;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        AOrcenFighter* Listener = *It;
        if (!Listener->IsGuard() || !Listener->IsAlive() || Listener->IsHeld() ||
            GetDistanceTo(Listener) > OrcenTuning().AlertRadius) continue;
        const bool bPriest = Listener->IsPriest();
        const bool bWitnessNow = Listener->bHasContact && Listener->LastContactFrame == GFrameCounter &&
            Listener->LastKnown.Equals(LastKnown,100.);
        bInformedGuardNearby |= !bPriest && (Listener->Sighting >= Sighting || bWitnessNow) &&
            (Listener->bAlerted || Listener->bSearching || Listener->IsListening()) &&
            FMath::Abs(Listener->GetActorLocation().Z-GetActorLocation().Z) <= 120.;
        if (bPriest && Listener->SeekingGuards() && !Listener->Priest.bBodyRally) continue;
        const auto Local = bPriest ? Listener->Priest.Incident.Pin() : Listener->Party;
        const bool bFirst = !Local || !Local->IsPursuit();
        if (!Listener->CanHearReport(*this,bFirst)) continue;
        // A listener starts the pursuit. The caller stays a civilian and
        // contributes only the sighting saved at the time of observation.
        CallNearby(PursuitFor(Player),ECall::Relay);
        bBystanderReportDelivered = true;
        return;
    }
    if (IsCollaborator() && bInformedGuardNearby)
        bBystanderReportDelivered = true;
}

void AOrcenFighter::AskBystander(AOrcenFighter* Player)
{
    if (!IsGuard() || IsPriest() || !bFanningOut || IsListening() || bHasContact) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const double Range = FMath::Min(OrcenTuning().AlertRadius,OrcenTuning().HearingDistance);
    AOrcenFighter* Best = nullptr;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        AOrcenFighter* Candidate = *It;
        if (!Candidate->IsCollaborator() || !Candidate->IsAlive() || Candidate->IsHeld() ||
            Candidate->BystanderReportTime < 0. || Now-Candidate->BystanderReportTime > BystanderReportLifetime ||
            (Best && Best->Sighting >= Candidate->Sighting) || GetDistanceTo(Candidate) > Range ||
            !CanHearReport(*Candidate,true) || !HasSight(Candidate)) continue;
        Best = Candidate;
    }
    if (!Best) return;
    OrcenRecorder::Event(TEXT("bystander_ask"), *this, Best);
    Best->DeliverBystanderReport(Player,true);
    if (IsListening() && ChaseCall.Speaker.Get() == Best)
        OrcenRecorder::Event(TEXT("bystander_answer"), *Best, this);
}

void AOrcenFighter::Alert(AOrcenFighter* Player)
{
    if (!IsGuard()) return;
    SplitDisconnectedParty();
    bKnowsPlayerThreat = true;
    Sighting = ++Player->Sighting;
    const bool bNewContact = !bAlerted;
    const bool bContinuous = bHasContact;
    // A witness owns the observation. The party only needs a common point
    // at the start of a sweep. Even two witnesses can lose sight separately.
    const FVector Seen = Player->GetActorLocation();
    const FVector Motion = Player->GetVelocity();
    FVector Heading = SearchHeading;
    uint64 Observed = MotionSighting;
    if (Motion.SizeSquared2D() > 100. || (bContinuous && FVector::DistSquared2D(Seen, LastKnown) > 1.))
    {
        Heading = (Motion.SizeSquared2D() > 100. ? Motion : Seen - LastKnown).GetSafeNormal2D();
        Observed = Sighting;
    }
    else if (!bContinuous && !(bAlerted && !IsListening() && Observed && LastKnown.Equals(Seen)))
    {
        Heading = (Seen - GetActorLocation()).GetSafeNormal2D();
        Observed = 0;
    }
    if (Heading.IsNearlyZero()) Heading = GetActorForwardVector();
    const FVector Approach = ObservedApproach(*Player);
    const auto StairExit = ObservedStairExit(*Player,Seen,Motion);
    if (Player->IsOnLadder())
    {
        Heading = Approach.Z > OrcenGallery::DeckZ ? -FVector::ForwardVector : FVector::ForwardVector;
        Observed = 0;
    }
    if (IsPriest())
    {
        if (Party) LeaveSearch();
        LastKnown = Seen;
        ApproachPoint = Approach;
        StairTrailExit = StairExit;
        SearchHeading = Heading;
        MotionSighting = Observed;
        TimeUnseen = 0.f;
        ChaseCall = {};
        bAlerted = bHasContact = true;
        bSearching = false;
        // Keep the same finite list of posts if the messenger sees the
        // player while carrying news of a body. Deliver the sighting first.
        Priest.bPlayerReport = true;
        Priest.bBodyRally = Priest.bStartBodyRally = false;
        if (bNewContact)
        {
            if (!SeekingGuards()) BeginRally();
            OrcenRecorder::Event(TEXT("alert"), *this, Player);
        }
        RelayPriestReport(Player);
        if (!bContinuous) BeginBellRun();
        return;
    }
    const bool bReacquired = bSearching;
    JoinSearch(PursuitFor(Player));
    CombatStep.Point.Reset();
    CombatStep.DegreesLeft = 180.f;
    if (FVector::DistSquared2D(GetActorLocation(), Seen) > FMath::Square(Reach()))
        MeleeInspectionLeft = 0.f;
    if (IsCheckingLadderSound()) Glimpse = {};
    ChaseCall = {};
    LastKnown = SearchGoal = Seen;
    ApproachPoint = Approach;
    StairTrailExit = StairExit;
    SearchHeading = Heading;
    MotionSighting = Observed;
    TimeUnseen = 0.f;
    bAlerted = bHasContact = bCanCall = true;
    LastContactFrame = GFrameCounter;
    ReportProgress = {};

    if (bReacquired) OrcenRecorder::Event(TEXT("search_reacquired"), *this, Player, Party->Id);
    else if (bNewContact) OrcenRecorder::Event(TEXT("alert"), *this, Player);
    PromoteWitness();
    CallNearby(Party,bContinuous ? ECall::Continuous : ECall::Alert);
    // Only a fresh personal confirmation can start a run. A call can
    // recruit a listener into the pursuit without supplying that sighting.
    if (!bContinuous) BeginBellRun();
}

void AOrcenFighter::RelayPriestReport(AOrcenFighter* Player)
{
    if (!Priest.bPlayerReport || Priest.bBodyRally) return;
    // A messenger cannot open or reset an incident until someone hears it.
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!It->IsGuard() || It->IsPriest() || !It->IsAlive() || It->IsHeld() ||
            GetDistanceTo(*It) > OrcenTuning().AlertRadius) continue;
        const auto Live = PursuitFor(Player);
        // The listener receives the saved point and walkable approach,
        // never the player's current position after sight was lost.
        Live->Messenger = this;
        Priest.Incident = Live;
        CallNearby(Live);
        Priest.bPending = false;
        ReportBodies(Player);
        return;
    }
    // Actual listeners always take precedence, including at a previously
    // unanswered station.
    if (SeekingGuards()) RememberUnansweredPosts();
}

bool AOrcenFighter::CanHearReport(const AOrcenFighter& Speaker, bool bFirst) const
{
    // A shout can arrive over several routes. Keep the first copy, and
    // never let an older one undo a newer observation or interrupt a call.
    if (bHasContact || IsListening() || Sighting >= Speaker.Sighting || (!bFirst && bSearching)) return false;
    if (bFirst && !bAlerted) return true;
    return TimeUnseen >= .45f && ChaseCall.Cooldown <= 0.f &&
        (FVector::DistSquared(LastKnown, Speaker.LastKnown) >= 100. * 100. ||
         FVector::DistSquared(ApproachPoint, Speaker.ApproachPoint) >= 100. * 100.);
}

void AOrcenFighter::HearChaseCall(AOrcenFighter* Speaker, bool bFirst, bool bRelay)
{
    CombatStep = {};
    MeleeInspectionLeft = 0.f;
    const FOrcenTuning& T = OrcenTuning();
    Sighting = Speaker->Sighting;
    ChaseCall.IncomingPartyId = 0;
    ChaseCall.bRelay = bRelay;
    ChaseCall.Speaker = Speaker;
    ChaseCall.SourceId = Speaker->GuardId;
    ChaseCall.Point = Speaker->LastKnown;
    ChaseCall.Approach = Speaker->ApproachPoint;
    ChaseCall.Direction = Speaker->SearchHeading;
    ChaseCall.StairTrailExit = Speaker->StairTrailExit;
    ChaseCall.MotionSighting = Speaker->MotionSighting;
    ChaseCall.Remaining = T.ChaseReaction;
    ChaseCall.Cooldown = T.ChaseCallInterval;
    Speaker->CallCue = T.ChaseReaction;
    TimeUnseen = 0.f;
    if (bFirst)
    {
        // A newly recruited guard has no previous chase to finish.
        LastKnown = SearchGoal = ChaseCall.Point;
        ApproachPoint = ChaseCall.Approach;
        SearchHeading = ChaseCall.Direction;
        StairTrailExit = ChaseCall.StairTrailExit;
        MotionSighting = ChaseCall.MotionSighting;
        RouteRefresh = 0.f;
    }
    if (Action == EOrcenAction::Idle && !IsAirborne())
    {
        ConsumeMovementInputVector();
        GetCharacterMovement()->StopMovementImmediately();
    }
    OrcenRecorder::Event(TEXT("chase_call"), *Speaker, this, ChaseCall.Remaining);
}

void AOrcenFighter::AdvanceChaseCall(float Dt)
{
    if (!IsListening()) return;
    ChaseCall.Remaining -= Dt;
    if (ChaseCall.Remaining > UE_KINDA_SMALL_NUMBER) return;
    ChaseCall.Remaining = 0.f;
    // A routine update to another group is a spoken snapshot. The
    // listener finishes reacting before changing jobs or passing it on.
    if (ChaseCall.IncomingPartyId && Party && Party->Player.IsValid())
    {
        auto* Speaker = ChaseCall.Speaker.Get();
        if (Speaker && Speaker->IsAlive() && !Speaker->IsHeld() &&
            Speaker->SearchPartyId() == ChaseCall.IncomingPartyId &&
            GetDistanceTo(Speaker) <= OrcenTuning().AlertRadius)
        {
            Speaker->SplitDisconnectedParty();
            if (Speaker->Party != Party) ChangeParty(Speaker->Party);
        }
        else
        {
            // The shout was audible, but the speaker can no longer
            // exchange plans. Follow only the position already heard.
            auto* Player = Party->Player.Get();
            ChangeParty(nullptr);
            ChangeParty(PursuitFor(Player,false));
        }
        ChaseCall.IncomingPartyId = 0;
    }
    if (IsCheckingLadderSound()) Glimpse = {};
    ReportProgress = {};
    LastKnown = SearchGoal = ChaseCall.Point;
    ApproachPoint = ChaseCall.Approach;
    SearchHeading = ChaseCall.Direction;
    StairTrailExit = ChaseCall.StairTrailExit;
    MotionSighting = ChaseCall.MotionSighting;
    if (IsPriest())
    {
        Priest.bPlayerReport = true;
        const AOrcenFighter* Speaker = ChaseCall.Speaker.Get();
        if (Speaker && Speaker->IsBystander() && !Priest.Incident.IsValid()) BeginRally();
    }
    RouteRefresh = 0.f;
    OrcenRecorder::Event(TEXT("chase_update"), *this, ChaseCall.Speaker.Get());
    if (ChaseCall.bRelay && Party)
    {
        // One shout from here, with exactly the point, entrance and bearing
        // just heard. The caller may have moved, lost contact or died.
        ChaseCall.bRelay = false;
        OrcenRecorder::Event(TEXT("chase_relay"), *this, ChaseCall.Speaker.Get(), Sighting);
        CallNearby(Party,ECall::Relay);
    }
    // The lead may have reached the report during the reaction. Finish
    // hearing (and any onward shout) before accepting a sweep assignment.
    if (Party && Party->Remaining > 0.f)
    {
        const float Cue = CallCue;
        PrepareSector();
        if (bFanningOut) SearchLeader()->CoordinateSectors();
        CallCue = Cue;
    }
}

void AOrcenFighter::CallNearby(TSharedPtr<FOrcenSearchParty> Incident, ECall Call)
{
    if (!Incident) Incident = Party;
    if (!Incident || !IsAlive()) return;
    if (Call != ECall::Relay && !bHasContact && !(SeekingGuards() && Incident->IsPursuit())) return;
    const FOrcenTuning& T = OrcenTuning();
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        AOrcenFighter* Ally = *It;
        if (!Ally->IsGuard() || Ally == this || !Ally->IsAlive() || Ally->IsHeld() ||
            GetDistanceTo(Ally) > T.AlertRadius) continue;
        const bool bPriest = Ally->IsPriest();
        const bool bFirst = (bPriest ? Ally->Priest.Incident.Pin() : Ally->Party) != Incident;
        if (bPriest && Ally->SeekingGuards() && !Ally->Priest.bBodyRally) continue;
        const bool bEncounter = bFirst && Ally->Party && !bPriest;
        if ((Call == ECall::Continuous && bEncounter) ||
            (Call == ECall::Periodic && !bEncounter)) continue;
        if (!Ally->CanHearReport(*this,bFirst)) continue;
        // Eligibility belongs to the listener's old job, before joining
        // this pursuit clears its sweep. Travelling recruits cannot chain.
        const bool bPassOn = Ally->bFanningOut && !bPriest;
        if (bPriest)
        {
            if (Ally->Party) Ally->LeaveSearch();
            Ally->Priest.bBodyRally = Ally->Priest.bStartBodyRally = Ally->Priest.bPending = false;
            Ally->Priest.bPlayerReport = false;
            Ally->Priest.Incident = Incident;
            Ally->bAlerted = true;
            Ally->bSearching = false;
        }
        // A returning pursuer still has a destination during the
        // reaction pause. Only a new recruit needs the point immediately.
        const bool bUpdating = !bPriest && Ally->Party && Ally->Party->IsPursuit();
        if (Call != ECall::Periodic && !bPriest && bFirst)
        {
            if (bUpdating) Ally->ChangeParty(Incident);
            else Ally->JoinSearch(Incident,true,true);
        }
        Ally->HearChaseCall(this,bFirst && !bUpdating && Call != ECall::Periodic,bPassOn);
        if (Call == ECall::Periodic) Ally->ChaseCall.IncomingPartyId = Incident->Id;
        if (!bFirst) continue;
        RecordCall(Ally,LastKnown);
    }
}

// Only a new observation can bring idle guards into a sweep. Existing
// groups exchange their plans separately on the normal communication clock.
void AOrcenFighter::CallForBody(AOrcenFighter* Body, FVector Point)
{
    bool bChanged = false;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        AOrcenFighter* Ally = *It;
        if (!Ally->IsGuard() || Ally == this || !Ally->IsAlive() || Ally->IsHeld() ||
            GetDistanceTo(Ally) > OrcenTuning().AlertRadius || Ally->Party || Ally->bAlerted ||
            Ally->IsListening() || Ally->InvestigatedBodies.Contains(Body) ||
            (Party->SweepSighting && Party->SweepSighting < Ally->Sighting)) continue;
        if (Ally->IsPriest())
        {
            if (Ally->SeekingGuards() || Ally->Priest.Incident.IsValid()) continue;
            Ally->Priest.Incident = Party;
            Ally->Priest.bPlayerReport = false;
            Ally->InvestigatedBodies.Add(Body);
        }
        else
        {
            Ally->JoinSearch(Party,true);
            bChanged |= Ally->bFanningOut;
        }
        RecordCall(Ally,Point,Body);
    }
    if (bChanged) SearchLeader()->CoordinateSectors();
}

void AOrcenFighter::RecordCall(AOrcenFighter* Ally, FVector Point, AOrcenFighter* Body)
{
    OrcenRecorder::GuardCall(*this,*Ally,Point,Body);
    if (!OrcenTuning().ShowVisionCones()) return;
    Ally->DebugCallFrom = GetActorLocation();
    Ally->DebugCallTo = Ally->GetActorLocation();
    Ally->DebugCallUntil = GetWorld()->GetTimeSeconds() + 1.1f;
}

void AOrcenFighter::NoticeBody(AOrcenFighter* Player, bool bObserveOnly)
{
    if (!IsGuard()) return;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        AOrcenFighter* Body = *It;
        if (!Body->IsGuard() || Body->IsAlive()) continue;
        // Reports can resolve an investigation, but never confer personal
        // identification. A priest can recognize the body without a search.
        const bool bInvestigate = !bObserveOnly && !IsPriest() && !InvestigatedBodies.Contains(Body);
        const bool bFirstSight = !HasSeenBody(Body);
        if (!bFirstSight && !bInvestigate) continue;
        if (!CanSeeCasualty(*Body)) continue;
        if (bFirstSight)
        {
            SeenBodies.Add(Body);
            if (IsPriest())
            {
                ForgetGuardPosts(Body);
                if (!InvestigatedBodies.Contains(Body))
                {
                    Priest.Reports.Add(FOrcenBodyReport{Body,Body->GetActorLocation()});
                    if (!SeekingGuards() && !bHasContact) Priest.bStartBodyRally = true;
                }
            }
            OrcenRecorder::Event(TEXT("body_seen"), *this, Body);
        }
        if (bInvestigate) InvestigateBody(Player,Body,Body->GetActorLocation());
    }
    if (IsPriest() && (!bObserveOnly || bHasContact)) ReportBodies(Player);
}

void AOrcenFighter::InvestigateBody(AOrcenFighter* Player, AOrcenFighter* Body, FVector Point, bool bReported)
{
    const FOrcenTuning& T = OrcenTuning();
    if (InvestigatedBodies.Contains(Body)) return;
    if (Party)
    {
        SplitDisconnectedParty();
        // A new death adds time once. Only body investigations add a site.
        if (IsBodySearch() && !Party->Point.Equals(Point,1.))
            Party->Area.AdditionalOrigins.AddUnique(Point);
        const float Extra = T.SearchTime / 3.f;
        if (Party->Remaining > 0.f) Party->Remaining += Extra;
        else Party->ExtraSearchTime += Extra;
        for (const auto& Member : Party->Members)
        {
            if (!Member.IsValid()) continue;
            Member->InvestigatedBodies.Add(Body);
            if (Party->Remaining > 0.f) Member->SearchRemaining = Party->Remaining;
        }
        if (IsBodySearch() && SearchLeader()->bFanningOut) SearchLeader()->CoordinateSectors();
        OrcenRecorder::Event(TEXT("search_extended"), *this, Body, Extra);
        if (!bReported && Party->Remaining > 0.f) CallForBody(Body,Point);
        return;
    }
    // Guards outside the party still need to see or hear a report.
    TSharedPtr<FOrcenSearchParty> Incident;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!It->IsAlive() || It->IsHeld() || !It->Party || It->Party->Body != Body ||
            GetDistanceTo(*It) > T.AlertRadius) continue;
        Incident = It->Party;
        if (!bReported) RecordCall(*It,Point,Body);
        break;
    }
    if (!Incident)
    {
        Incident = MakeShared<FOrcenSearchParty>();
        Incident->Id = Player->NextPartyId++;
        Incident->Body = Body;
        Incident->bCallOnInspection = !bReported;
        Incident->Point = Point;
        Incident->Approach = OrcenHills::Enabled() ? OrcenCoverage::OnHillGround(Point) : Point;
        Incident->Direction = (Incident->Point - GetActorLocation()).GetSafeNormal2D();
        Incident->Player = Player;
    }
    JoinSearch(Incident);
    OrcenRecorder::Event(TEXT("body_found"), *this, Body, Incident->Id);
}

// A priest can carry several observations on one trip. Only an actual
// listener can open a search, and the corpse position is the one observed.
void AOrcenFighter::ReportBodies(AOrcenFighter* Player)
{
    if (Priest.Reports.IsEmpty() || (SeekingGuards() && !Priest.bBodyRally)) return;
    TArray<AOrcenFighter*,TInlineAllocator<6>> Listeners;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->IsGuard() && !It->IsPriest() && It->IsAlive() && !It->IsHeld() &&
            GetDistanceTo(*It) <= OrcenTuning().AlertRadius) Listeners.Add(*It);
    if (Listeners.IsEmpty())
    {
        if (Priest.bStartBodyRally)
        {
            BeginRally();
            Priest.bBodyRally = true;
            Priest.bStartBodyRally = false;
        }
        if (Priest.bBodyRally) RememberUnansweredPosts();
        return;
    }

    for (const auto& Report : Priest.Reports)
    {
        AOrcenFighter* Body = Report.Body.Get();
        if (!Body || InvestigatedBodies.Contains(Body)) continue;
        InvestigatedBodies.Add(Body);
        // A fresh report can reach patrols even alongside an active search.
        // A guard who already knows this death can acknowledge it instead.
        const bool bAnswered = Listeners.ContainsByPredicate([Body](const AOrcenFighter* Guard)
        {
            return Guard->InvestigatedBodies.Contains(Body);
        });
        for (AOrcenFighter* Guard : Listeners)
        {
            if (Guard->InvestigatedBodies.Contains(Body)) continue;
            if (!Guard->Party && bAnswered)
                Guard->InvestigatedBodies.Add(Body);
            else Guard->InvestigateBody(Player,Body,Report.Point,true);
            RecordCall(Guard,Report.Point,Body);
        }
        if (!bHasContact && !Priest.Incident.IsValid())
        {
            for (AOrcenFighter* Guard : Listeners)
                if (Guard->IsBodySearch() && Guard->Party->Body.Get()==Body)
                {
                    Priest.Incident = Guard->Party;
                    Priest.bPlayerReport = false;
                    break;
                }
        }
    }
    Priest.Reports.Reset();
    if (Priest.bBodyRally) Priest.bPending = false;
    Priest.bBodyRally = Priest.bStartBodyRally = false;
}

void AOrcenFighter::Investigate(FVector Point)
{
    if (bAlerted || bSearching || !IsAlive()) return;
    bSearching = true;
    LastKnown = Point;
    ApproachPoint = OrcenHills::Enabled() ? OrcenCoverage::OnHillGround(Point) : Point;
    SearchHeading = (Point - GetActorLocation()).GetSafeNormal2D();
    TimeUnseen = 0.f;
    SearchRemaining = 0.f;
    OrcenRecorder::Event(TEXT("investigate_sound"), *this);
}

void AOrcenFighter::BeginSweep()
{
    const FOrcenTuning& T = OrcenTuning();
    if (!Party)
    {
        PrepareSector();
        return;
    }
    SplitDisconnectedParty();
    if (Party->Remaining > 0.f || Party->HasWitness() || !AtSearchSite()) return;
    // The witness led the chase. Whoever physically reached the report
    // first now inspects it and coordinates the same incident.
    if (AOrcenFighter* Lead = SearchLeader(); Lead != this)
    {
        const int32 Index = Party->Members.IndexOfByKey(this);
        if (!Lead || Index <= 0) return;
        Party->Members.Swap(0,Index);
        OrcenRecorder::Event(TEXT("search_leader"), *this, Lead, Party->Id);
    }
    // The inspector owns the search, but a nearby witness may have seen
    // movement where the inspector only saw a stationary player.
    if (!IsBodySearch())
    {
        AOrcenFighter* Best = this;
        for (const auto& Member : Party->Members)
        {
            if (!Member.IsValid() || !Member->IsAlive() || Member->IsHeld() || Member->IsListening() ||
                Member->MotionSighting <= Best->MotionSighting || GetDistanceTo(Member.Get()) > T.AlertRadius ||
                !Member->LastKnown.Equals(LastKnown) || !Member->ApproachPoint.Equals(ApproachPoint)) continue;
            Best = Member.Get();
        }
        if (Best != this)
        {
            SearchHeading = Best->SearchHeading;
            StairTrailExit = Best->StairTrailExit;
            OrcenRecorder::Event(TEXT("search_direction"), *this, Best);
        }
    }
    Party->Point = LastKnown;
    Party->Approach = ApproachPoint;
    Party->Direction = SearchHeading;
    Party->SweepSighting = !IsBodySearch() ? Sighting : 0;
    Party->Remaining = T.SearchTime + Party->ExtraSearchTime;
    Party->ExtraSearchTime = 0.f;
    Party->CoordinationRemaining = 0.f;
    Party->BaseRadius = T.SearchRadius;
    Party->Radius = Party->BaseRadius;
    const bool bTravelClue = HasObservedHeading() ||
        (!OrcenHills::Enabled() && !Party->Point.Equals(Party->Approach,1.));
    FVector Travel = bTravelClue && !IsBodySearch() ?
        Party->Direction : FVector::ZeroVector;
    if (StairTrailExit)
    {
        const FVector ToExit = (*StairTrailExit-Party->Point).GetSafeNormal2D();
        if (!ToExit.IsZero()) Travel = ToExit;
    }
    auto Sites = MoveTemp(Party->Area.AdditionalOrigins);
    Party->Area = OrcenCoverage::MakeSearchArea(Party->Point,Party->Approach,Travel);
    Party->Area.AdditionalOrigins = MoveTemp(Sites);
    Party->Area.StairTrailExit = StairTrailExit;
    // An active relayer finishes delivering its call before taking a sector.
    const auto Roster = Party->Members;
    for (const auto& Member : Roster)
    {
        if (!Member.IsValid() || (Member->IsListening() && Member->ChaseCall.bRelay)) continue;
        Member->PrepareSector();
    }
    CoordinateSectors();
    if (Party->bCallOnInspection && IsBodySearch())
    {
        Party->bCallOnInspection = false;
        CallForBody(Party->Body.Get(),Party->Point);
    }
}

namespace
{
    bool ClearReportApproach(UWorld* World, FVector From, FVector To)
    {
        // A full capsule sweep can catch on the next riser even when a
        // guard is standing on the reported tread. The flight has no
        // internal obstacles, but its side walls still block the centre ray.
        const int32 Side = OrcenHills::Enabled() ? 0 : OrcenGallery::StairSide(From);
        if (Side && Side == OrcenGallery::StairSide(To))
            return !World->LineTraceTestByChannel(From, To, ECC_Camera);
        return OrcenRoutes::Clear(World, From, To, true);
    }

    double ReportFloorGap(FVector From, FVector To)
    {
        return OrcenHills::Enabled() ? 0. : FMath::Abs(From.Z-To.Z);
    }
}

void AOrcenFighter::BeginGlimpseCheck(FVector Goal, bool bPriestTip)
{
    Glimpse.Goal = Goal;
    Glimpse.bLadderSound = Glimpse.bLooking = false;
    Glimpse.bPriestTip = bPriestTip;
    Glimpse.Remaining = IsPriest() ? .6f : 3.6f;
    if (!IsPriest())
    {
        ActivePassage = 0;
        RouteRefresh = 0.f;
    }
}

bool AOrcenFighter::ObserveGlimpse(float Dt, const AOrcenFighter* VisiblePlayer)
{
    // Ignore a flicker at a corner. Recognition itself still uses the
    // full, uninterrupted detection window and resets on loss of sight.
    constexpr float MinimumView = .06f;
    if (VisiblePlayer)
    {
        Glimpse.SeenFor += Dt;
        if (Glimpse.SeenFor >= MinimumView) Glimpse.Goal = ObservedApproach(*VisiblePlayer);
        return false;
    }
    const bool bLostGlimpse = Glimpse.SeenFor >= MinimumView;
    if (bLostGlimpse)
    {
        BeginGlimpseCheck(Glimpse.Goal);
        OrcenRecorder::Event(TEXT("search_glimpse"), *this, nullptr, Glimpse.SeenFor);
    }
    Glimpse.SeenFor = 0.f;
    return bLostGlimpse;
}

void AOrcenFighter::TipProtectorAboutGlimpse(const AOrcenFighter* Player)
{
    AOrcenFighter* Guard = PriestProtector();
    const float Range = OrcenTuning().AlertRadius;
    if (!Player || !Player->IsAlive() || !Guard || !Guard->IsAlive() || Guard->IsHeld() ||
        !Guard->bSearching || !Guard->bFanningOut || Guard->bAlerted || Guard->bHasContact || Guard->IsListening() ||
        Range <= 0.f || GetDistanceTo(Guard) > Range ||
        Guard->Glimpse.Remaining > 0.f || Guard->Glimpse.SeenFor > 0.f ||
        Guard->IsThreatAware() || Guard->CombatStep.Point.IsSet()) return;
    if (!Guard->Party || Guard->Party != Priest.Incident.Pin() ||
        Guard->Party->Remaining <= 0.f || Guard->Party->HasWitness()) return;
    const auto Perception = Guard->SensePlayer(Player);
    if (Perception.IsVisible() || Perception.HeardMovement()) return;
    Guard->BeginGlimpseCheck(Glimpse.Goal,true);
    OrcenRecorder::Event(TEXT("priest_glimpse_tip"), *this, Guard);
}

void AOrcenFighter::HearLadder(FVector Landing)
{
    if (!bSearching && !bAlerted)
    {
        Investigate(Landing);
        return;
    }
    if (IsCheckingLadderSound() && Glimpse.Goal.Equals(Landing)) return;
    if (!bFanningOut && !Party)
    {
        // A solo sound investigation has no confirmed report to preserve.
        // An audible reversal can change the destination before arrival.
        if (!ApproachPoint.Equals(Landing))
        {
            LastKnown = ApproachPoint = Landing;
            SearchHeading = (Landing-GetActorLocation()).GetSafeNormal2D();
            RouteRefresh = 0.f;
        }
        return;
    }
    if (!bFanningOut && ApproachPoint.Equals(Landing))
    {
        // Already going there, or the next audible movement agrees with
        // the original report again. Let the ordinary approach proceed.
        if (IsCheckingLadderSound()) Glimpse = {};
        return;
    }
    Glimpse = {};
    Glimpse.bLadderSound = true;
    Glimpse.Goal = Landing;
    // Budget this detour from the current walk and crossing, independently
    // of the party deadline. Repeated noise at this exit never refreshes it.
    const float Speed = Kind == 3 ? 285.f : 350.f;
    const FVector Start = IsOnLadder() ? ClimbPath.Landing : GetActorLocation();
    const double Cost = OrcenGallery::TravelDistance(GetWorld(),Start,Landing,Speed);
    Glimpse.Remaining = Cost == DBL_MAX ? 3.6f : FMath::Max(3.6f, float(Cost/Speed)+1.1f);
    RouteRefresh = 0.f;
    OrcenRecorder::Event(TEXT("ladder_heard"), *this, nullptr, Landing.Z);
}

void AOrcenFighter::CheckGlimpse(float Dt)
{
    // Suspend this guard's leg. The shared deadline, recruitment and
    // coverage continue, and a confirmed sighting supersedes this check.
    if (bFanningOut) RecordSearchCoverage(Dt);
    const FVector Pos = GetActorLocation();
    const FVector Gap = Glimpse.Goal - Pos;
    constexpr float LookTime = .6f;
    const double Arrival = OrcenRoutes::Clear(GetWorld(), Glimpse.Goal, Glimpse.Goal) ? 95. : 30.;
    if (!Glimpse.bLooking && Glimpse.Remaining > LookTime &&
        (Gap.Size2D() > Arrival || ReportFloorGap(Pos,Glimpse.Goal) > 40. ||
            !ClearReportApproach(GetWorld(),Pos,Glimpse.Goal)))
    {
        GoTowards(Glimpse.Goal, Dt, Kind == 3 ? 285.f : 350.f);
        Glimpse.Remaining -= Dt;
        return;
    }
    if (!Glimpse.bLooking)
    {
        Glimpse.bLooking = true;
        Glimpse.Remaining = LookTime;
        GetCharacterMovement()->StopMovementImmediately();
    }
    const double Angle = 35. * FMath::Sin(2. * UE_DOUBLE_PI * Glimpse.Remaining / LookTime);
    const FVector Aim = Glimpse.bLadderSound ?
        FVector(OrcenGallery::RungX-Pos.X,OrcenGallery::LadderY-Pos.Y,0.) : Gap;
    Face(Aim.RotateAngleAxis(Angle,FVector::UpVector),Dt);
    Glimpse.Remaining -= Dt;
    if (Glimpse.Remaining > 0.f) return;
    Glimpse = {};
    ActivePassage = 0;
    RouteRefresh = 0.f;
    if (bScanning)
    {
        // Resume the interrupted scan from this heading without snapping.
        const double Finish = ScanYaw + ScanFocus;
        ScanYaw = GetActorRotation().Yaw;
        ScanFocus = FMath::FindDeltaAngleDegrees(ScanYaw,Finish);
        ScanDuration = FMath::Max(.4f,ScanDuration-LegElapsed);
        LegElapsed = 0.f;
    }
}

bool AOrcenFighter::AtSearchSite() const
{
    const FVector Pos = GetActorLocation();
    auto Near = [&](FVector Point, double Range)
    {
        return ReportFloorGap(Pos,Point) < 110. && FVector::DistSquared(Pos, Point) <= Range * Range &&
            ClearReportApproach(GetWorld(), Pos, Point);
    };
    const AOrcenFighter* Lead = SearchLeader();
    if (Lead == this || (Party && Party->Remaining <= 0.f)) return ReportFloorGap(Pos,ApproachPoint) <= 40. &&
        FVector::DistSquared2D(Pos, ApproachPoint) <= 30. * 30. && ClearReportApproach(GetWorld(), Pos, ApproachPoint);
    return Lead && Lead->bFanningOut && (Near(ApproachPoint, 220.) || Near(Lead->GetActorLocation(), 220.));
}

void AOrcenFighter::PrepareSector()
{
    ResetSweep();
    ChaseCall = {};
    bAlerted = bHasContact = bCanCall = false;
    bSearching = true;
    SearchRemaining = Party ? Party->Remaining : FMath::Min(OrcenTuning().SearchTime, 4.f);
    SearchLimit = Party ? Party->Radius : FMath::Min(OrcenTuning().SearchRadius, 340.f);
    SearchLeg = INDEX_NONE;
    SearchGoal = ApproachPoint;
    if (Party)
    {
        Sighting = FMath::Max(Sighting,Party->SweepSighting);
        LastKnown = Party->Point;
        ApproachPoint = SearchGoal = Party->Approach;
        for (const FVector& Site : Party->Area.AdditionalOrigins)
            if (FVector::DistSquared(GetActorLocation(),Site) < FVector::DistSquared(GetActorLocation(),ApproachPoint))
            {
                LastKnown = Site;
                ApproachPoint = SearchGoal = OrcenHills::Enabled() ? OrcenCoverage::OnHillGround(Site) : Site;
            }
        SearchHeading = Party->Direction;
        StairTrailExit = Party->Area.StairTrailExit;
    }
    if (SearchHeading.IsNearlyZero()) SearchHeading = GetActorForwardVector();
    if (!Party || AtSearchSite()) StartSector();
}

void AOrcenFighter::StartSector()
{
    // An incoming guard can inherit a dead leader's map while travelling.
    // Start work on arrival without clearing that map or resetting the clock.
    bFanningOut = true;
    OrcenRecorder::Event(TEXT("search_started"), *this);
    if (IsSearchLeader())
    {
        bInspecting = true;
        BeginScan();
    }
    else if (!Party && !ChooseSearchPoint()) BeginScan();
    // Helpers are assigned together after the entire roster is ready.
}

// Hungarian assignment for a square, row-major cost matrix. Each row
// receives a distinct column. Column zero is the augmenting path's root.
TArray<int32> OrcenCoverage::MinimumAssignment(TConstArrayView<double> Costs, int32 Count)
{
    check(Costs.Num() == int64(Count)*Count);
    TArray<int32> Matched, Parent, Result;
    TArray<double> RowPrice, ColumnPrice, Slack;
    TArray<bool> Used;
    Matched.Init(0,Count+1);
    Parent.SetNumUninitialized(Count+1);
    RowPrice.Init(0.,Count+1);
    ColumnPrice.Init(0.,Count+1);
    for (int32 Row=1; Row<=Count; ++Row)
    {
        Matched[0] = Row;
        int32 Column = 0;
        Slack.Init(DBL_MAX,Count+1);
        Used.Init(false,Count+1);
        do
        {
            Used[Column] = true;
            const int32 Current = Matched[Column];
            double Delta = DBL_MAX;
            int32 Next = 0;
            for (int32 J=1; J<=Count; ++J)
            {
                if (Used[J]) continue;
                const double Cost = Costs[(Current-1)*Count+J-1] - RowPrice[Current] - ColumnPrice[J];
                if (Cost < Slack[J]) { Slack[J]=Cost; Parent[J]=Column; }
                if (Slack[J] < Delta) { Delta=Slack[J]; Next=J; }
            }
            for (int32 J=0; J<=Count; ++J)
            {
                if (!Used[J]) Slack[J] -= Delta;
                else { RowPrice[Matched[J]] += Delta; ColumnPrice[J] -= Delta; }
            }
            Column = Next;
        } while (Matched[Column]);
        do
        {
            const int32 Prior = Parent[Column];
            Matched[Column] = Matched[Prior];
            Column = Prior;
        } while (Column);
    }
    Result.SetNumUninitialized(Count);
    for (int32 J=1; J<=Count; ++J) Result[Matched[J]-1] = J-1;
    return Result;
}

void AOrcenFighter::CoordinateSectors(bool bNewLeader)
{
    if (!IsSearchLeader() || !bFanningOut) return;
    const float PreviousRadius = Party->Radius;
    Party->RebalanceDelay = 0.f;
    Party->Radius = Party->TeamRadius();
    if (!FMath::IsNearlyEqual(Party->Radius, PreviousRadius))
    {
        for (const auto& Member : Party->Members)
            if (Member.IsValid()) Member->SearchLimit = Party->Radius;
        ResizeSearchCoverage();
    }
    TArray<AOrcenFighter*, TInlineAllocator<3>> Helpers;
    for (const auto& Member : Party->Members)
        if (Member.IsValid() && Member.Get() != this && Member->IsAlive() && Member->bFanningOut && !Member->IsClimbing())
            Helpers.Add(Member.Get());

    // Reserve the escape bearing for the lead. Minimize the helpers'
    // combined travel, turn and reassignment costs in cubic time.
    const bool bHills = OrcenHills::Enabled();
    const int32 Count = Helpers.Num();
    const int32 SiteCount = 1+Party->Area.AdditionalOrigins.Num();
    if (SiteCount > 1)
    {
        LastKnown = Party->Point;
        ApproachPoint = Party->Approach;
    }
    TArray<FVector> Bearings, Targets, Starts, Sites;
    for (int32 I=0; I<Count; ++I)
    {
        const double Angle = 360. * (I + 1) / (Count + 1);
        Bearings.Add(Party->Direction.RotateAngleAxis(Angle, FVector::UpVector));
        // Spread the available guards evenly across the evidence sites.
        // Slot zero belongs to the inspector at the primary site.
        const int32 Site = (I+1) % SiteCount;
        Sites.Add(Site ? Party->Area.AdditionalOrigins[Site-1] : Party->Point);
        const FVector Point = Sites[I] + Bearings[I] * (SearchLimit * .68);
        Targets.Add(bHills ? OrcenCoverage::OnHillGround(Point) : Point);
        Starts.Add(Helpers[I]->GetActorLocation());
    }
    TArray<double> Costs;
    Costs.Reserve(Count*Count);
    for (int32 I=0; I<Count; ++I)
    {
        const auto& Guard = *Helpers[I];
        for (int32 J=0; J<Count; ++J)
        {
            const FVector To = Targets[J] - Starts[I];
            double Cost = (bHills ? To.Size() : To.Size2D()) +
                65. * (1. - Guard.GetActorForwardVector().Dot(To.GetSafeNormal2D()));
            if (Guard.SearchLeg>=0) Cost += 125. * (1. - Guard.SearchHeading.Dot(Bearings[J]));
            Costs.Add(Cost);
        }
    }
    TArray<int32> Best = OrcenCoverage::MinimumAssignment(Costs,Count);
    // Crossings depend on two assignments, so they cannot be a single
    // matrix entry. One pairwise pass accepts only net improvements,
    // counting all crossings affected by the exchange.
    auto Crosses = [&](int32 A, int32 ToA, int32 B, int32 ToB)
    {
        FVector Crossing;
        return int32(FMath::SegmentIntersection2D(Starts[A],Targets[ToA],Starts[B],Targets[ToB],Crossing));
    };
    for (int32 I=0; I<Count; ++I)
        for (int32 J=I+1; J<Count; ++J)
        {
            const int32 A = Best[I], B = Best[J];
            int32 Removed = Crosses(I,A,J,B)-Crosses(I,B,J,A);
            for (int32 K=0; K<Count; ++K)
            {
                if (I==K || J==K) continue;
                Removed += Crosses(I,A,K,Best[K]) + Crosses(J,B,K,Best[K])
                         - Crosses(I,B,K,Best[K]) - Crosses(J,A,K,Best[K]);
            }
            const double Extra = Costs[I*Count+B]+Costs[J*Count+A]-Costs[I*Count+A]-Costs[J*Count+B];
            if (Extra < 400.*Removed) Swap(Best[I],Best[J]);
        }

    // Publish the new bearings together so the waypoint planner never has
    // to avoid a teammate's obsolete destination.
    for (int32 I = 0; I < Count; ++I)
    {
        if (SiteCount > 1)
        {
            Helpers[I]->LastKnown = Sites[Best[I]];
            Helpers[I]->ApproachPoint = bHills ? OrcenCoverage::OnHillGround(Sites[Best[I]]) : Sites[Best[I]];
        }
        Helpers[I]->SearchHeading = Bearings[Best[I]];
        Helpers[I]->bCoordinating = true;
    }
    if (!IsClimbing() && (bNewLeader || (!bScanning && !Party->Area.Contains(SearchGoal,SearchLimit))))
    {
        bCoordinating = false;
        SearchHeading = Party->Direction;
        if (!ChooseSearchPoint(true)) BeginScan();
    }
    if (!Count) { Party->CoordinationRemaining = 0.f; return; }

    // A second arrival during the pause uses the same release time. Even a
    // very late recruit gets most of the remaining search time for movement.
    if (Party->CoordinationRemaining <= 0.f)
        Party->CoordinationRemaining = FMath::Min(.4f, Party->Remaining * .25f);
    for (AOrcenFighter* Guard : Helpers)
    {
        Guard->ConsumeMovementInputVector();
        Guard->GetCharacterMovement()->StopMovementImmediately();
        Guard->bCoordinating = false; // later choices reserve this new goal
        if (!Guard->ChooseSearchPoint(Guard->SearchLeg >= 0)) Guard->BeginScan();
    }
    BalanceStairAssignments(Helpers);
    for (AOrcenFighter* Guard : Helpers) Guard->bCoordinating = true;
    OrcenRecorder::Event(TEXT("search_coordinate"), *this, nullptr, Count);
}

bool AOrcenFighter::ReportStalled(float Dt, float Speed)
{
    // Count only time spent trying to reach this report. A valid detour
    // can increase straight-line distance. Use the best remaining route
    // so oscillating around one corner cannot buy unlimited retries.
    constexpr float Timeout = 24.f;
    const bool bFirstCheck = ReportProgress.Stalled == 0.f;
    ReportProgress.Stalled += Dt;
    ReportProgress.NextCheck -= Dt;
    if (ReportProgress.NextCheck <= 0.f || ReportProgress.Stalled >= Timeout)
    {
        ReportProgress.NextCheck = 1.f;
        const double Remaining = PostDistance(ApproachPoint, Speed);
        if (Remaining + 25. < ReportProgress.Best)
        {
            if (!bFirstCheck) ReportProgress.Stalled = 0.f;
            ReportProgress.Best = Remaining;
        }
    }
    return ReportProgress.Stalled >= Timeout;
}

void AOrcenFighter::ApproachReport(float Dt)
{
    const FVector Pos = GetActorLocation();
    const double Distance = FVector::Dist2D(Pos, ApproachPoint);
    const float Speed = Party ? (Kind == 3 ? 335.f : 430.f) : 210.f;
    AOrcenFighter* Lead = SearchLeader();
    const bool bNearby = Distance <= 165. && ReportFloorGap(Pos,ApproachPoint) < 60. &&
        ClearReportApproach(GetWorld(), Pos, ApproachPoint);
    if (Party && Party->Remaining > 0.f && AtSearchSite())
    {
        StartSector();
        Lead->CoordinateSectors();
        return;
    }
    const bool bHelper = Lead && Lead != this;
    bool bCanInspect = !bHelper;
    if (bHelper && Party->Remaining <= 0.f && !Party->HasWitness() && !Lead->IsListening())
    {
        // A last glimpse can be too short for a normal chase update.
        // Close the gap with a local call to existing pursuers only.
        if (bAlerted && Sighting < Lead->Sighting && GetDistanceTo(Lead) <= OrcenTuning().AlertRadius &&
            (!ApproachPoint.Equals(Lead->ApproachPoint) || !LastKnown.Equals(Lead->LastKnown)))
        {
            HearChaseCall(Lead,false,false);
            Lead->RecordCall(this,Lead->LastKnown);
            return;
        }
        bCanInspect = ApproachPoint.Equals(Lead->ApproachPoint) && LastKnown.Equals(Lead->LastKnown);
    }
    const bool bArrived = bNearby && (!bCanInspect ||
        (Distance <= (Party ? 30. : 110.) && ReportFloorGap(Pos,ApproachPoint) <= 40.));
    if (bArrived) ReportProgress = {};
    else if ((!Party || Party->Remaining <= 0.f) && ReportStalled(Dt, Speed))
    {
        // An unreachable approach belongs to one guard. A helper can
        // inherit leadership and still inspect the report they received.
        OrcenRecorder::Event(TEXT("report_unreachable"), *this);
        LeaveSearch(true);
        bHeadingHome = true;
        PatrolPause = 0.f;
        return;
    }
    if (!bCanInspect)
    {
        // A report on the other floor does not describe our final approach.
        // Let the actual stair or ladder entrance handle passing traffic.
        if (Lead->bFanningOut || (!OrcenHills::Enabled() &&
            OrcenGallery::Contains(Pos) != OrcenGallery::Contains(ApproachPoint)))
        {
            GoTowards(ApproachPoint, Dt, Speed);
            return;
        }
        // The witness needs a clear final approach. Yield laterally if we are
        // on that line, otherwise wait outside the centre until the split.
        const FVector FromLead = Pos - Lead->GetActorLocation();
        const FVector Approach = (LastKnown - Lead->GetActorLocation()).GetSafeNormal2D();
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Approach);
        const double Side = FVector::DotProduct(FromLead, Right);
        if ((Distance < 100. && ReportFloorGap(Pos,ApproachPoint) < 110.) || (FromLead.Size() < 175. &&
            FVector::DotProduct(FromLead, Approach) > 0. && FMath::Abs(Side) < 85.))
        {
            for (double Sign : {1., -1.})
            {
                const FVector Aside = Pos + Right * (Sign * (Side < 0. ? -140. : 140.));
                if (!OrcenRoutes::Clear(GetWorld(), Pos, Aside)) continue;
                GoTowards(Aside, Dt, Speed);
                return;
            }
        }
        if (bNearby) Face(LastKnown - Pos, Dt);
        else GoTowards(ApproachPoint, Dt, Speed);
        return;
    }
    if (!bArrived) GoTowards(ApproachPoint, Dt, Speed);
    else if (bAlerted && (TimeUnseen < .25f || (Party && Party->HasWitness())))
        Face(LastKnown - Pos, Dt);
    else BeginSweep();
}

bool AOrcenFighter::AdvanceSearchClock(float Dt)
{
    if (Party ? (!IsSearchLeader() || Party->Remaining <= 0.f) : !bFanningOut) return false;
    SearchRemaining -= Dt;
    if (SearchRemaining <= 0.f)
    {
        EndSearch();
        return true;
    }
    if (Party)
    {
        Party->Remaining = SearchRemaining;
        Party->CoordinationRemaining = FMath::Max(0.f, Party->CoordinationRemaining - Dt);
        if (Party->CoordinationRemaining <= KINDA_SMALL_NUMBER) Party->CoordinationRemaining = 0.f;
        for (const auto& Member : Party->Members)
        {
            if (!Member.IsValid()) continue;
            Member->SearchRemaining = SearchRemaining;
            if (Party->CoordinationRemaining == 0.f) Member->bCoordinating = false;
        }
    }
    return false;
}
