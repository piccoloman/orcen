#include "OrcenFighter.h"

#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace
{
    constexpr float FlightAfterContact = 4.f;
}

void AOrcenFighter::BystanderWitness(AOrcenFighter* Attacker, const AOrcenFighter* Victim)
{
    if (!IsBystander() || !IsAlive() || !Attacker || !Victim) return;
    const bool bAttacked = Victim == this;
    if (Attacker->Kind)
    {
        if (bAttacked && Bystander != EOrcenBystander::Criminal) BeginBystanderFlight(*Attacker);
        return;
    }
    if (Bystander == EOrcenBystander::Criminal && !bAttacked) return;
    Awareness = 0.f;
    bRecognizedPlayer = true;
    ThreatAwarenessLeft = ThreatAwarenessDuration;
    RecentThreatSound.Reset();
    if (Bystander == EOrcenBystander::Criminal)
    {
        if (!BystanderState.bRetaliating)
            OrcenRecorder::Event(TEXT("bystander_retaliates"), *this, Attacker);
        BystanderState.bRetaliating = bAlerted = bHasContact = true;
        LastKnown = ApproachPoint = Attacker->GetActorLocation();
        BystanderState.RetaliationPoint = LastKnown;
        if (bBellOnRecognition) BeginBellRun();
        TimeUnseen = 0.f;
        return;
    }

    ShoutBystanderReport(Attacker,Victim);
    if (bBellOnRecognition) BeginBellRun();
    if (bAttacked) BeginBystanderFlight(*Attacker);
}

void AOrcenFighter::ShoutBystanderReport(AOrcenFighter* Player, const AOrcenFighter* Victim)
{
    if (IsCollaborator())
    {
        BystanderState.ReportedPlayer = Player;
        BystanderState.UnseenFor = 0.f;
    }
    // A newly identified or returning player is news even at the same position.
    RememberBystanderSighting(Player,!Victim);
    bBystanderReportDelivered = false;
    CallCue = OrcenTuning().ChaseReaction;
    OrcenRecorder::Event(TEXT("bystander_shout"), *this, Victim ? Victim : Player);
    DeliverBystanderReport(Player);
    if (bBystanderReportDelivered) BystanderState.bSeekingHelp = false;
    else if (IsCollaborator() && !BystanderState.bSeekingHelp)
    {
        BystanderState.bSeekingHelp = true;
        BystanderState.HelpGoal.Reset();
        BystanderState.UncheckedPosts.Reset();
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (!It->IsGuard() || It->IsPriest()) continue;
            BystanderState.UncheckedPosts.AddUnique(It->Home);
            BystanderState.UncheckedPosts.AddUnique(It->PatrolEnd);
        }
    }
}

void AOrcenFighter::BeginBystanderFlight(const AOrcenFighter& Attacker)
{
    OrcenRecorder::Event(TEXT("bystander_flees"), *this, &Attacker);
    BystanderState.bAttackedByPlayer |= !Attacker.Kind;
    BystanderState.Danger = Attacker.GetActorLocation();
    BystanderState.FleeGoal.Reset();
    BystanderState.FleeReview = 0.f;
    BystanderState.bCheckingEscape = false;
    BystanderState.FleeTime = FlightAfterContact;
    bAlerted = true;
}

TOptional<FVector> AOrcenFighter::BystanderEscapeGoal(FVector Danger, float Speed) const
{
    const FVector Pos = GetActorLocation();
    FVector Away = (Pos-Danger).GetSafeNormal2D();
    if (Away.IsNearlyZero()) Away = -GetActorForwardVector();
    const bool bUpper = OrcenGallery::Contains(Pos);
    TOptional<FVector> Best;
    double BestScore = -DBL_MAX;
    // A wall can force a sideways run. Keep an exit along either wall
    // available in a corner, even if that costs some separation.
    for (double Reach : {550., 275.})
    {
        for (double Turn : {0., -45., 45., -90., 90., -135., 135.})
        {
            if (FMath::Abs(Turn)>90. && Best.IsSet()) continue;
            FVector Point = Pos + Reach * Away.RotateAngleAxis(Turn,FVector::UpVector);
            if (bUpper)
            {
                Point.Z = 98. + OrcenGallery::DeckZ;
                if (!OrcenGallery::Contains(Point)) continue;
            }
            else
            {
                if (FMath::Abs(Point.X) > OrcenGallery::OuterX-40. || FMath::Abs(Point.Y) > OrcenGallery::StairBack-40.)
                    continue;
                Point.Z = 98. + OrcenDais::Height(Point) + OrcenGallery::StairHeight(Point);
            }
            const double Separation = FVector::Dist2D(Point,Danger) - FVector::Dist2D(Pos,Danger);
            if (Separation <= BestScore || !OrcenRoutes::Clear(GetWorld(),Point,Point,true)) continue;
            const bool bDirect = OrcenRoutes::Clear(GetWorld(),Pos,Point);
            if (bDirect && Turn == 0. && Reach == 550.) return Point;
            const double Distance = bDirect ? Reach : PostDistance(Point,Speed);
            if (Distance == DBL_MAX) continue;
            const double Score = Separation - .25 * Distance - (bDirect ? 0. : 150.);
            if (Score <= BestScore) continue;
            Best = Point;
            BestScore = Score;
        }
    }
    return Best;
}

void AOrcenFighter::FleeBystanderThreat(float Dt)
{
    const auto& T = OrcenTuning();
    const float Speed = FMath::Lerp(T.WalkSpeed,T.SprintSpeed,1.f/3.f);
    const FVector Pos = GetActorLocation();
    auto& Goal = BystanderState.FleeGoal;
    BystanderState.FleeReview -= Dt;
    // Pick the next leg before braking at the old one. Periodic reviews
    // also let a runner change course if the attacker cuts them off.
    if (BystanderState.FleeReview <= 0.f || (Goal && FVector::Dist(Pos,*Goal) < 75.))
    {
        Goal = BystanderEscapeGoal(BystanderState.Danger,Speed);
        BystanderState.FleeReview = Goal ? .75f : .2f;
        RouteRefresh = 0.f;
    }
    if (Goal) GoTowards(*Goal,Dt,Speed);
}

void AOrcenFighter::SeekBystanderHelp(float Dt)
{
    constexpr float Speed = 345.f;
    const FVector Pos = GetActorLocation();
    BystanderState.HelpTime -= Dt;
    if (!BystanderState.HelpGoal.IsSet() || BystanderState.HelpTime <= 0.f ||
        FVector::Dist(Pos,BystanderState.HelpGoal.GetValue()) < 35.)
    {
        int32 Best = INDEX_NONE;
        double Shortest = DBL_MAX;
        for (int32 Index = 0; Index < BystanderState.UncheckedPosts.Num(); ++Index)
        {
            const FVector Post = BystanderState.UncheckedPosts[Index];
            if (FVector::Dist(Pos,Post) < 35.) continue;
            const double Distance = PostDistance(Post,Speed);
            if (Distance >= Shortest) continue;
            Best = Index;
            Shortest = Distance;
        }
        if (Best == INDEX_NONE)
        {
            BystanderState.bSeekingHelp = false;
            return;
        }
        BystanderState.HelpGoal = BystanderState.UncheckedPosts[Best];
        BystanderState.UncheckedPosts.RemoveAtSwap(Best);
        BystanderState.HelpTime = 5.f + 2.f * Shortest / Speed;
        ActivePassage = 0;
        RouteRefresh = 0.f;
        OrcenRecorder::Event(TEXT("bystander_post"), *this);
    }
    if (Action == EOrcenAction::Idle) GoTowards(BystanderState.HelpGoal.GetValue(),Dt,Speed);
}

void AOrcenFighter::UpdateBystander(float Dt, AOrcenFighter* Player)
{
    if (!IsBystander() || !IsAlive()) return;
    if (Party) UpdatePartyCommunication(Dt);
    if (AdvanceSearchClock(Dt) || IsHeld()) return;
    UpdateAIStamina(Dt);
    CallCue = FMath::Max(0.f, CallCue-Dt);
    const FVector Pos = GetActorLocation();
    const auto Perception = SensePlayer(Player);
    const bool bWatch = Bystander == EOrcenBystander::SuspiciousCollaborator || bBellOnRecognition;
    const bool bFirstRecognition = bWatch && !bRecognizedPlayer && UpdateRecognition(Dt,Player,Perception);
    UpdateThreatAwareness(Dt,Perception);
    bHasContact = bFirstRecognition || (bRecognizedPlayer && Perception.bClear);
    if (bHasContact && IsBystanderRetaliating()) Player->WitnessBoxEntry(this);
    if (bWatch && bRecognizedPlayer)
        Awareness = bHasContact ? 1.f : 0.f;
    if (bFirstRecognition)
    {
        if (CanReportViolence()) ShoutBystanderReport(Player);
        else LastKnown = ApproachPoint = Player->GetActorLocation();
        if (bBellOnRecognition) BeginBellRun();
    }
    if (Player && UpdateBellRun(Dt,*Player)) return;
    if (Party)
    {
        if (bHasContact || IsBystanderFleeing() || IsBystanderRetaliating())
        {
            const bool bContact = bHasContact;
            LeaveSearch();
            bHasContact = bContact;
            bAlerted = IsBystanderFleeing() || IsBystanderRetaliating();
        }
        else
        {
            if (bAlerted) TimeUnseen += Dt;
            if (Action == EOrcenAction::Idle) UpdateSearchMovement(Dt,Player);
            return;
        }
    }
    if (BystanderState.bRetaliating)
    {
        if (bHasContact)
        {
            TimeUnseen = 0.f;
            BystanderState.RetaliationPoint.Reset();
            LastKnown = ApproachPoint = Player->GetActorLocation();
            if (Action == EOrcenAction::Idle) UpdateMelee(Dt,Player);
            return;
        }
        // Give a rear hit one look back from where it landed after the
        // stagger. Only a real sighting can then sustain retaliation.
        const auto& RetaliationPoint = BystanderState.RetaliationPoint;
        if (RetaliationPoint && Action == EOrcenAction::Stagger) return;
        TimeUnseen += Dt;
        if (TimeUnseen < .25f)
        {
            const auto& Look = RetaliationPoint ? RetaliationPoint : RecentThreatSound;
            if (Action == EOrcenAction::Idle && Look)
            {
                const FRotator Toward(0.,(*Look-Pos).Rotation().Yaw,0.);
                SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(),Toward,Dt,OrcenTuning().CombatTurnRate));
            }
            return;
        }
        BystanderState.RetaliationPoint.Reset();
        BystanderState.bRetaliating = bAlerted = false;
        LastKnown = ApproachPoint = Home;
        ActivePassage = 0;
        RouteRefresh = 0.f;
    }
    if (IsCollaborator() && !bFirstRecognition)
    {
        constexpr float LostSightTime = .4f;
        const bool bKnowsPlayer = Player && BystanderState.ReportedPlayer.Get() == Player;
        if (Perception.bClear)
        {
            if (bKnowsPlayer && BystanderState.UnseenFor >= LostSightTime)
            {
                OrcenRecorder::Event(TEXT("bystander_reacquired"), *this, Player);
                ShoutBystanderReport(Player);
            }
            else RememberBystanderSighting(Player);
            BystanderState.UnseenFor = 0.f;
        }
        else if (bKnowsPlayer)
            BystanderState.UnseenFor = FMath::Min(LostSightTime,BystanderState.UnseenFor+Dt);
    }
    if (IsBystanderSeekingHelp() && Player)
    {
        DeliverBystanderReport(Player);
        if (bBystanderReportDelivered || GetWorld()->GetTimeSeconds() - BystanderReportTime > BystanderReportLifetime)
            BystanderState.bSeekingHelp = false;
    }
    // Only a personal attack makes later sightings frightening. Footsteps
    // can sustain an escape without supplying a sighting to the guards.
    const bool bSeesAttacker = BystanderState.bAttackedByPlayer && Perception.IsVisible();
    if (bSeesAttacker && !IsBystanderFleeing()) BeginBystanderFlight(*Player);
    if (IsBystanderFleeing())
    {
        if (Action != EOrcenAction::Idle) return;
        TOptional<FVector> Threat;
        if (bSeesAttacker) Threat = Pos+Perception.ToPlayer;
        else if (BystanderState.bAttackedByPlayer) Threat = NearbyThreatSound(Perception);
        if (Threat)
        {
            // A pursuer who gets past the runner cuts off the old escape.
            if ((BystanderState.Danger-Pos).Dot(*Threat-Pos) < 0.) BystanderState.FleeReview = 0.f;
            BystanderState.Danger = *Threat;
            BystanderState.FleeTime = FlightAfterContact;
            BystanderState.bCheckingEscape = false;
        }
        else BystanderState.FleeTime = FMath::Max(0.f,BystanderState.FleeTime-Dt);
        if (BystanderState.FleeTime > 0.f) return FleeBystanderThreat(Dt);

        // Brake after a full quiet run, then check the last known source
        // once. A new cue at any point commits us to another full run.
        BystanderState.bCheckingEscape = true;
        BystanderState.FleeGoal.Reset();
        if (GetVelocity().SizeSquared2D() > 100.) return;
        const FVector Back = (BystanderState.Danger-Pos).GetSafeNormal2D();
        if (!Back.IsNearlyZero() && GetActorForwardVector().Dot(Back) < .999)
            return Face(Back,Dt);
        BystanderState.bCheckingEscape = bAlerted = false;
    }
    if (IsBystanderSeekingHelp() && Player) return SeekBystanderHelp(Dt);
    if (Action != EOrcenAction::Idle) return;
    if (bHeardBell)
    {
        if (bWatch && Perception.IsVisible()) Face(Perception.ToPlayer,Dt);
        else UpdatePatrol(Dt);
    }
    else if (FVector::Dist(Pos,Home) > 30.) GoTowards(Home,Dt,135.f);
    else if (bWatch && Perception.IsVisible())
        Face(Perception.ToPlayer,Dt);
    else Face(HomeFacing.Vector(),Dt);
}
