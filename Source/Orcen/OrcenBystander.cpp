#include "OrcenFighter.h"

#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace OrcenCombat
{
    bool WithinArc(FVector Forward, FVector Displacement, float HalfAngle);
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
    if (Bystander == EOrcenBystander::Criminal)
    {
        if (!bAttacked) return;
        if (!BystanderState.bRetaliating)
            OrcenRecorder::Event(TEXT("bystander_retaliates"), *this, Attacker);
        BystanderState.bRetaliating = bAlerted = bHasContact = true;
        LastKnown = ApproachPoint = Attacker->GetActorLocation();
        TimeUnseen = 0.f;
        return;
    }

    RememberBystanderSighting(Attacker);
    bBystanderReportDelivered = false;
    CallCue = OrcenTuning().ChaseReaction;
    OrcenRecorder::Event(TEXT("bystander_shout"), *this, Victim);
    DeliverBystanderReport(Attacker);
    if (bBystanderReportDelivered) BystanderState.bSeekingHelp = false;
    else if (Bystander == EOrcenBystander::Collaborator && !BystanderState.bSeekingHelp)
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
    if (bAttacked) BeginBystanderFlight(*Attacker);
}

void AOrcenFighter::BeginBystanderFlight(const AOrcenFighter& Attacker)
{
    OrcenRecorder::Event(TEXT("bystander_flees"), *this, &Attacker);
    BystanderState.Danger = Attacker.GetActorLocation();
    BystanderState.FleeGoal.Reset();
    BystanderState.FleeTime = 4.f;
    bAlerted = true;
}

TOptional<FVector> AOrcenFighter::BystanderEscapeGoal(FVector Danger) const
{
    const FVector Pos = GetActorLocation();
    FVector Away = (Pos-Danger).GetSafeNormal2D();
    if (Away.IsNearlyZero()) Away = -GetActorForwardVector();
    const bool bUpper = OrcenGallery::Contains(Pos);
    TOptional<FVector> Best;
    double BestScore = 0.;
    // Try several directions so walls and cover can turn the escape without
    // sending a frightened bystander back through the attacker.
    for (double Reach : {550., 275.})
    {
        for (double Turn : {0., -45., 45., -90., 90.})
        {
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
            const double Distance = PostDistance(Point,420.f);
            if (Distance == DBL_MAX) continue;
            const double Score = Separation - .25 * Distance;
            if (Score <= BestScore) continue;
            Best = Point;
            BestScore = Score;
        }
    }
    return Best;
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
    if (!IsBystander() || !IsAlive() || IsHeld()) return;
    CallCue = FMath::Max(0.f, CallCue-Dt);
    const FOrcenTuning& T = OrcenTuning();
    const FVector Pos = GetActorLocation();
    const FVector Gap = Player ? Player->GetActorLocation()-Pos : FVector::ZeroVector;
    const bool bInRange = Player && Player->IsAlive() && Gap.SizeSquared2D() <= FMath::Square(T.SightDistance);
    const bool bInCone = bInRange && OrcenCombat::WithinArc(GetActorForwardVector(), Gap, .5f*T.SightAngle);
    if (BystanderState.bRetaliating)
    {
        const bool bClose = bInRange && bHasContact && Gap.Size2D() < 200. && HasMeleePath(Player);
        bool bGlimpse = false;
        if ((bInCone || bClose) && HasSight(Player,false,&bGlimpse) && !bGlimpse)
        {
            TimeUnseen = 0.f;
            bHasContact = true;
            LastKnown = ApproachPoint = Player->GetActorLocation();
            if (Action == EOrcenAction::Idle) UpdateMelee(Dt,Player);
            return;
        }
        bHasContact = false;
        TimeUnseen += Dt;
        if (TimeUnseen < .25f) return;
        BystanderState.bRetaliating = bAlerted = false;
        LastKnown = ApproachPoint = Home;
        ActivePassage = 0;
        RouteRefresh = 0.f;
    }
    if (Bystander == EOrcenBystander::Collaborator && bInCone)
    {
        bool bGlimpse = false;
        if (HasSight(Player,false,&bGlimpse) && !bGlimpse) RememberBystanderSighting(Player);
    }
    if (IsBystanderSeekingHelp() && Player)
    {
        DeliverBystanderReport(Player);
        if (bBystanderReportDelivered || GetWorld()->GetTimeSeconds() - BystanderReportTime > BystanderReportLifetime)
            BystanderState.bSeekingHelp = false;
    }
    if (IsBystanderFleeing())
    {
        if (Action != EOrcenAction::Idle) return;
        BystanderState.FleeTime = FMath::Max(0.f, BystanderState.FleeTime-Dt);
        if (!BystanderState.FleeGoal.IsSet()) BystanderState.FleeGoal = BystanderEscapeGoal(BystanderState.Danger).Get(Pos);
        const FVector Goal = BystanderState.FleeGoal.GetValue();
        if (FVector::Dist(Pos,Goal) > 35.) GoTowards(Goal,Dt,420.f);
        bAlerted = IsBystanderFleeing();
        return;
    }
    if (IsBystanderSeekingHelp() && Player) return SeekBystanderHelp(Dt);
    if (Action != EOrcenAction::Idle) return;
    if (FVector::Dist(Pos,Home) > 30.) GoTowards(Home,Dt,135.f);
    else Face(HomeFacing.Vector(),Dt);
}
