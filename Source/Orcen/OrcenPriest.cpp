#include "OrcenFighter.h"
#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVision.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/ScopeExit.h"

void AOrcenFighter::StopHealing()
{
    if (auto* Patient = HealingTarget())
        OrcenRecorder::Event(TEXT("heal_end"), *this, Patient, Priest.Restored);
    Priest.Patient.Reset();
    Priest.Restored = 0.f;
}

// Heal one visible patient at a time. A quiet priest can also walk to a
// wounded guard outside healing range, but cannot sense wounds through walls.
AOrcenFighter* AOrcenFighter::HealNearby(float Dt)
{
    const FOrcenTuning& T = OrcenTuning();
    AOrcenFighter* Patient = nullptr;
    AOrcenFighter* Approach = nullptr;
    if (T.PriestHealRate > 0.f && Action == EOrcenAction::Idle && !IsAirborne())
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            AOrcenFighter* Guard = *It;
            if (!Guard->IsGuard() || Guard->IsPriest() || !Guard->IsAlive() || Guard->IsHeld()) continue;
            const float Distance = GetDistanceTo(Guard);
            if (Distance > FMath::Max(T.PriestHealRange,T.PriestAidRange) ||
                Guard->HP >= Guard->MaxHP || !HasSight(Guard)) continue;
            if (Distance <= T.PriestHealRange)
            {
                // Keep the link stable as the two health bars change.
                if (Guard == HealingTarget()) { Patient = Guard; break; }
                if (!Patient || Guard->MaxHP-Guard->HP > Patient->MaxHP-Patient->HP) Patient = Guard;
            }
            else if (!Approach || Distance < GetDistanceTo(Approach)) Approach = Guard;
        }
    }
    if (Patient != HealingTarget())
    {
        StopHealing();
        Priest.Patient = Patient;
        if (Patient) OrcenRecorder::Event(TEXT("heal_start"), *this, Patient, T.PriestHealRate);
    }
    if (!Patient) return Approach;
    const float Before = Patient->HP;
    Patient->HP = FMath::Min(Patient->MaxHP, Before + Dt*T.PriestHealRate);
    Priest.Restored += Patient->HP - Before;
    if (Patient->HP >= Patient->MaxHP) StopHealing();
    return Patient;
}

void AOrcenFighter::BeginRally()
{
    Priest.bPending = true;
    Priest.PostTime = 0.f;
    Priest.PostGuard.Reset();
    Priest.UncheckedPosts.Reset();
    // Read duty assignments afresh, never the patrol's current position
    // or health. Only this priest's own sightings can rule out a guard.
    const auto Previous = MoveTemp(Priest.Posts);
    const double Now = GetWorld()->GetTimeSeconds();
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!It->IsGuard() || It->IsPriest() || HasSeenBody(*It)) continue;
        auto AddPost = [&](FVector Location, FVector Opposite)
        {
            const auto* Old = Previous.FindByPredicate([&](const FOrcenGuardPost& Post)
            {
                return Post.Guard.Get() == *It && Post.Location.Equals(Location) && Post.Opposite.Equals(Opposite);
            });
            const double RetryAt = Old && Old->RetryAt > Now ? Old->RetryAt : 0.;
            Priest.Posts.Add(FOrcenGuardPost{*It,Location,Opposite,RetryAt});
            if (RetryAt <= Now) Priest.UncheckedPosts.Add(Priest.Posts.Last());
        };
        AddPost(It->Home,It->PatrolEnd);
        if (!It->Home.Equals(It->PatrolEnd,1.)) AddPost(It->PatrolEnd,It->Home);
    }
}

void AOrcenFighter::RememberUnansweredPosts()
{
    const FVector Pos = GetActorLocation();
    const double Now = GetWorld()->GetTimeSeconds();
    const double Radius = OrcenTuning().AlertRadius;
    auto InEarshot = [&](const FOrcenGuardPost& Post)
    {
        return FVector::DistSquared(Pos,Post.Location) <= Radius * Radius;
    };
    for (auto& Post : Priest.Posts)
    {
        if (Post.RetryAt > Now || !InEarshot(Post)) continue;
        // A patroller has a chance to come back after walking both legs
        // and pausing at each end. Stationary guards have no patrol cycle.
        double Delay = OrcenTuning().SearchTime;
        if (!Post.Location.Equals(Post.Opposite,1.))
        {
            const double Out = OrcenGallery::TravelDistance(GetWorld(),Post.Location,Post.Opposite,PatrolSpeed);
            const double Back = OrcenGallery::TravelDistance(GetWorld(),Post.Opposite,Post.Location,PatrolSpeed);
            if (Out != DBL_MAX && Back != DBL_MAX) Delay = (Out + Back)/PatrolSpeed + 2.*PatrolDelay;
        }
        Post.RetryAt = Now + Delay;
    }
    Priest.UncheckedPosts.RemoveAll(InEarshot);
    // Go one metre inside earshot of the chosen post to catch anyone
    // standing just beside it, then keep moving to the next candidate.
    if (FVector::Dist(Pos,Priest.Goal) <= Radius - 100.) Priest.PostTime = 0.f;
}

void AOrcenFighter::ForgetGuardPosts(AOrcenFighter* Guard)
{
    auto BelongsToGuard = [Guard](const FOrcenGuardPost& Post){ return Post.Guard.Get() == Guard; };
    Priest.Posts.RemoveAll(BelongsToGuard);
    Priest.UncheckedPosts.RemoveAll(BelongsToGuard);
    if (Priest.PostGuard.Get() != Guard) return;
    Priest.PostGuard.Reset();
    Priest.PostTime = 0.f;
    if (SeekingGuards()) Priest.Goal = Home;
}

void AOrcenFighter::SeekGuardPost(float Dt)
{
    const float Speed = OrcenTuning().Enemies[4].PursuitSpeed;
    const FVector Pos = GetActorLocation();
    Priest.PostTime -= Dt;
    // Use only the assigned locations and this priest's personal sightings.
    // A guard can be away from a post without being known dead.
    if (Priest.PostTime <= 0.f || HasSeenBody(Priest.PostGuard.Get()) || FVector::Dist(Pos,Priest.Goal) < 30.)
    {
        int32 Best = INDEX_NONE;
        double Shortest = DBL_MAX;
        for (int32 I=0; I<Priest.UncheckedPosts.Num(); ++I)
        {
            const FOrcenGuardPost& Post = Priest.UncheckedPosts[I];
            if (HasSeenBody(Post.Guard.Get()) || FVector::Dist(Pos,Post.Location) < 30.) continue;
            const double Distance = PostDistance(Post.Location,Speed);
            if (Distance < Shortest)
            {
                Best = I;
                Shortest = Distance;
            }
        }
        ActivePassage = 0;
        RouteRefresh = 0.f;
        if (Best == INDEX_NONE)
        {
            Priest.bPending = false;
            Priest.bBodyRally = false;
            bAlerted = bHasContact;
            Priest.Goal = Home;
            return;
        }
        Priest.PostGuard = Priest.UncheckedPosts[Best].Guard;
        Priest.Goal = Priest.UncheckedPosts[Best].Location;
        Priest.UncheckedPosts.RemoveAtSwap(Best);
        Priest.PostTime = 5.f + 2.f * Shortest / FMath::Max(1.f,Speed);
        OrcenRecorder::Event(TEXT("priest_post"), *this);
    }
    GoTowards(Priest.Goal, Dt, Speed);
}

namespace
{
    constexpr float TravelSampleTime = .28f;

    FVector ShelterOffset(FVector Behind, FVector CurrentSide, double Distance,
        TFunctionRef<bool(FVector)> Suitable)
    {
        // At a wall, prefer the shoulder on the priest's current side.
        const double Side = FVector::CrossProduct(Behind,CurrentSide).Z < 0. ? -1. : 1.;
        for (double Angle : {0., 35., -35., 70., -70., 90., -90.})
        {
            const FVector Offset = Behind.RotateAngleAxis(Side*Angle,FVector::UpVector)*Distance;
            if (Suitable(Offset)) return Offset;
        }
        return FVector::ZeroVector;
    }
}

bool AOrcenFighter::ShelterAtLadder(const AOrcenFighter& Guard, float Dt, bool bTurn)
{
    using namespace OrcenGallery;
    const FVector Pos = GetActorLocation(), Ally = Guard.GetActorLocation();
    const bool bTop = Contains(Pos);
    const FVector Mount = bTop ? LadderTop() : LadderFoot();
    const bool bLocal = !Guard.IsOnLadder() && Contains(Ally)==bTop;
    const FVector Anchor = bLocal ? Ally : Mount;
    const FVector Away = (Anchor-LastKnown).GetSafeNormal2D();
    const FVector Behind = bLocal && !Away.IsNearlyZero() ? Away : FVector(bTop ? -1. : 1.,0.,0.);
    const double Reach = OrcenTuning().PriestHealRange;
    const double Danger = FMath::Max<double>(LadderStrikeReach,OrcenTuning().KnifeReach);
    const double Width = 2.*GetCapsuleComponent()->GetScaledCapsuleRadius();
    auto Safe = [&](FVector At, double Margin)
    {
        return FVector::Dist(At,LastKnown)>Danger+Margin && FVector::Dist(At,Mount)>Width+Margin &&
            FVector::Dist(At,Ally)<=Reach && (At-Anchor).Dot(Behind)>0.;
    };

    // Preserve a clear link, including to a patient on the rungs or
    // across the opening. Avoid taking an extra step to centre the pose.
    FVector Goal = Pos;
    if (!Safe(Pos,0.) || !HasSight(&Guard))
    {
        const auto Params = OrcenCoverage::SightQuery(GetWorld());
        const FCollisionQueryParams Stand(SCENE_QUERY_STAT(OrcenPriestShelter),false,this);
        const FVector Target = Ally+FVector(0,0,Guard.bCrouchedStance ? 0. : Ally.Z-Pos.Z>180. ? 58. : 32.);
        // Use the usual shelter fan. Try a closer shoulder when the
        // vertical distance uses up most of the available healing range.
        const double Horizontal = FMath::Sqrt(FMath::Max(0.,Reach*Reach-FMath::Square(Ally.Z-Pos.Z)));
        const double Separation = FMath::Min(210.,Horizontal-FVector::Dist2D(Ally,Anchor));
        if (Separation<Width) return false;
        auto Suitable = [&](FVector Offset)
        {
            const FVector At = Anchor+Offset;
            if (!Safe(At,35.) || !OrcenRoutes::Clear(GetWorld(),Anchor,At) ||
                GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,GetCapsuleComponent()->GetCollisionShape(),Stand) ||
                GetWorld()->LineTraceTestByChannel(At+FVector(0,0,50),Target,ECC_Visibility,Params)) return false;
            return TravelDistance(GetWorld(),Pos,At) < DBL_MAX;
        };
        FVector Offset = ShelterOffset(Behind,Pos-Anchor,Separation,Suitable);
        if (Offset.IsNearlyZero() && Separation>Width+35.)
            Offset = ShelterOffset(Behind,Pos-Anchor,Width+35.,Suitable);
        if (Offset.IsNearlyZero()) return false;
        Goal = Anchor+Offset;
    }

    Priest.SampleTime = TravelSampleTime;
    Priest.GuardSample = Ally;
    Priest.Goal = Goal;
    const double Gap = FVector::Dist(Pos,Goal);
    if (Gap>25.) GoTowards(Goal,Dt,FMath::Min<double>(OrcenTuning().Enemies[4].PursuitSpeed,FMath::Max(130.,Gap*2.)));
    else if (bTurn) Face(Mount-Pos,Dt);
    return true;
}

void AOrcenFighter::FollowProtector(AOrcenFighter& Guard, float Dt, bool bTurn)
{
    const FVector Pos = GetActorLocation();
    const FVector Anchor = Guard.GetActorLocation();
    const FVector Gap = Pos - Anchor;
    const double Distance = Gap.Size();
    if (Guard.IsOnLadder())
    {
        // The guard's moving hips are on neither floor. Route toward the
        // actual landing, keeping the entrance clear until a grip is free.
        const bool bTop = OrcenGallery::Contains(Pos);
        const FVector Mount = bTop ? OrcenGallery::LadderTop() : OrcenGallery::LadderFoot();
        const bool bTrailing = bTop == (Guard.Traversal() == EOrcenTraversal::LadderDown);
        const bool bStayClear = !bTrailing || (!Priest.bUnsafeLadder &&
            FVector::Dist(Pos,Mount) < 220. && !CanJoinLadder(bTop));
        Priest.Goal = bStayClear ? Mount + FVector(bTop ? -145. : 145.,0.,0.) : Guard.ClimbPath.Landing;
        Priest.SampleTime = TravelSampleTime;
        Priest.GuardSample = Anchor;
        if (FVector::Dist(Pos,Priest.Goal) > 35.)
            GoTowards(Priest.Goal,Dt,OrcenTuning().Enemies[4].PursuitSpeed);
        else if (bTurn) Face(Anchor-Pos,Dt);
        return;
    }
    Priest.SampleTime += Dt;
    if (Priest.SampleTime >= TravelSampleTime)
    {
        // Measure translation over a short walk. Looking around, including
        // a full search scan, must never rotate the priest's destination.
        const FVector Travel = Anchor - Priest.GuardSample;
        Priest.TravelSpeed = Travel.Size2D() / Priest.SampleTime;
        Priest.GuardSample = Anchor;
        Priest.SampleTime = 0.f;
        const bool bWalking = Priest.TravelSpeed > 80.f;
        const FVector FromThreat = Anchor - LastKnown;
        const bool bFight = !bSearching && (bHasContact || Guard.bHasContact || !bWalking) &&
            FromThreat.Size2D() > 60.;
        const FVector Side = Gap.GetSafeNormal2D();
        const FVector Behind = bFight ? FromThreat.GetSafeNormal2D() :
            bWalking ? -Travel.GetSafeNormal2D() : Side;
        const double Alignment = Side.Dot(Behind);
        const bool bNear = Distance < 310. && FMath::Abs(Gap.Z) < 85. && HasSight(&Guard);
        // Accept a wide area of useful cover. Once settled, small feints
        // shouldn't restart a move that just ended.
        const bool bCovered = bFight && Alignment > (Priest.bFollowing ? .80 : .55);
        Priest.bFollowing = !(bNear && Distance > 120. && (bCovered || (!bFight && !bWalking)));
        if (bNear && !bFight && bWalking && Alignment < 0.)
        {
            // A reversing guard is coming toward us. Let them pass before
            // falling in again, stepping aside only if directly in their way.
            const FVector Right = FVector::CrossProduct(Behind,FVector::UpVector);
            const double Lateral = Right.Dot(Gap);
            const FVector Aside = Pos + Right * ((Lateral<0. ? -125. : 125.) - Lateral);
            Priest.bFollowing = FMath::Abs(Lateral)<85. && OrcenRoutes::Clear(GetWorld(),Pos,Aside);
            Priest.Offset = Aside - Anchor;
            Priest.TravelSpeed = 0.f;
        }
        else if (Priest.bFollowing)
            Priest.Offset = ShelterOffset(Behind,Side,210.,[&](FVector Offset)
            {
                return OrcenRoutes::Clear(GetWorld(),Anchor,Anchor+Offset);
            });
        if (!Priest.bFollowing) Priest.Goal = Pos;
    }
    if (!Priest.bFollowing)
    {
        if (bTurn) Face(bSearching ? Anchor-Pos : LastKnown-Pos,Dt);
        return;
    }

    Priest.Goal = (Priest.TravelSpeed > 80.f ? Anchor : Priest.GuardSample) + Priest.Offset;
    const double Remaining = FVector::Dist(Pos,Priest.Goal);
    if (Remaining <= (Priest.Offset.IsNearlyZero() ? 175. : 35.)) return;
    // Match a moving escort, ease into a stationary spot, and only use
    // the full configured speed to close a genuine gap.
    const double Nearby = Priest.TravelSpeed > 80.f ?
        FMath::Clamp(Priest.TravelSpeed + (Remaining-55.)*1.5, 95., 310.) :
        FMath::Clamp(Remaining*2., 90., 220.);
    const double Limit = OrcenTuning().Enemies[4].PursuitSpeed;
    const double Speed = FMath::Lerp(FMath::Min(Nearby,Limit),Limit,FMath::SmoothStep(350.,700.,Distance));
    GoTowards(Priest.Goal,Dt,Speed);
}

void AOrcenFighter::UpdatePriest(float Dt, AOrcenFighter* Player, bool bUnconfirmedSight)
{
    AOrcenFighter* Patient = HealNearby(Dt);
    if (!bHasContact && SeekingGuards() && !Priest.bBodyRally) RelayPriestReport(Player);

    // A witness can see a ladder fight. A listener only has the reported
    // position and can check whether the entrance is busy when close to it.
    using namespace OrcenGallery;
    const FVector Pos = GetActorLocation();
    const bool bTop = Contains(Pos);
    const FVector Mount = bTop ? LadderTop() : LadderFoot();
    const FVector Far = bTop ? LadderFoot() : LadderTop();
    const bool bAtOpening = FVector::Dist(LastKnown,Mount)<=OrcenTuning().KnifeReach ||
        FVector::Dist(LastKnown,Far)<=OrcenTuning().KnifeReach;
    const bool bReport = bAlerted && Priest.bPlayerReport &&
        (bAtOpening || FVector::Dist2D(LastKnown,LadderFoot()) < LadderHalf);
    // Turning toward the stairs or retreating below the lip can itself
    // break sight. Check the remembered spot before assuming it cleared.
    // An unobstructed view during the retreat can clear it immediately.
    const auto CanCheckReport = [&]
    {
        const FVector Gap = LastKnown-Pos;
        if (OrcenVision::Evaluate(GetActorForwardVector(),Gap).Rate <= 0.f) return false;
        return !GetWorld()->LineTraceTestByChannel(Pos+FVector(0,0,50),
            LastKnown+FVector(0,0,Gap.Z>180. ? 58. : 32.),ECC_Visibility,OrcenCoverage::SightQuery(GetWorld()));
    };
    // A protector filling the first grip is ordinary traffic. Only the
    // spacing check in FollowProtector should delay joining that climb.
    const bool bEscort = PriestProtector() && PriestProtector()->IsOnLadder();
    Priest.bUnsafeLadder = bHasContact ? Player->IsOnLadder() || bAtOpening :
        bReport && ((Priest.bUnsafeLadder && !CanCheckReport()) ||
            (!IsOnLadder() && !bEscort && FVector::Dist(Pos,Mount)<LadderApproachRadius && !CanJoinLadder(bTop)));
    const bool bContested = Priest.bUnsafeLadder && !IsOnLadder() && !StairSide(Pos);

    // Only combatants are party members. The priest can follow a known
    // protector, but cannot claim a sector or become the next leader.
    if (auto* Escort = PriestProtector(); Escort && Escort->IsAlive() && Escort->Party &&
        GetDistanceTo(Escort) <= OrcenTuning().AlertRadius && !IsListening() && !bHasContact)
        Priest.Incident = Escort->Party;
    const TSharedPtr<FOrcenSearchParty> Incident = Priest.Incident.Pin();
    AOrcenFighter* Best = nullptr;
    AOrcenFighter* Local = nullptr;
    if (Incident)
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            AOrcenFighter* Guard = *It;
            if (!Guard->IsGuard() || !Guard->IsAlive() || Guard->IsHeld() || Guard->Party != Incident) continue;
            if (Guard != PriestProtector() && GetDistanceTo(Guard) > OrcenTuning().AlertRadius) continue;
            if (Guard->bSearching && Guard->IsSearchLeader()) { Best = Guard; break; }
            if (bContested && (Guard->IsOnLadder() || FVector::Dist(Guard->GetActorLocation(),Mount) < 350.) &&
                (!Local || Guard->MaxHP > Local->MaxHP ||
                    (Guard->MaxHP == Local->MaxHP && Guard == PriestProtector()))) Local = Guard;
            if (!Best || Guard->MaxHP > Best->MaxHP ||
                (Guard->MaxHP == Best->MaxHP && Guard == PriestProtector())) Best = Guard;
        }
        // A stronger guard on the other floor cannot screen a healer here.
        if (Local && Best && !Best->bSearching && Contains(Best->GetActorLocation()) != bTop) Best = Local;
    }
    if (Best != PriestProtector())
    {
        if (Best) OrcenRecorder::Event(TEXT("priest_cover"), *this, Best);
        else if (PriestProtector() && !PriestProtector()->IsAlive() && bAlerted &&
            Priest.bPlayerReport && !Priest.bBodyRally)
        {
            BeginRally();
            RelayPriestReport(Player);
        }
        Priest.Protector = Best;
        Glimpse = {};
        Priest.GuardSample = Best ? Best->GetActorLocation() : FVector::ZeroVector;
        Priest.SampleTime = TravelSampleTime;
        Priest.bFollowing = false;
        ActivePassage = 0;
        RouteRefresh = 0.f;
    }
    bSearching = Best && Best->bSearching && !bHasContact;
    bAlerted = !bSearching && (Best || bHasContact || (SeekingGuards() && !Priest.bBodyRally));
    if (bSearching)
    {
        if (ObserveGlimpse(Dt,bUnconfirmedSight ? Player : nullptr))
            TipProtectorAboutGlimpse(Player);
        RecordSearchCoverage(Dt);
    }
    else Glimpse = {};
    const bool bWatchGlimpse = bSearching && (bUnconfirmedSight || Glimpse.Remaining > 0.f);
    Glimpse.Remaining = FMath::Max(0.f,Glimpse.Remaining-Dt);
    if (Action != EOrcenAction::Idle || IsListening()) return;
    const bool bTurn = !bWatchGlimpse;
    const FVector LookAt = bUnconfirmedSight ? Player->GetActorLocation() : Glimpse.Goal;
    // While standing guard, turn toward a glimpse between escort moves.
    ON_SCOPE_EXIT
    {
        if (bWatchGlimpse && Action == EOrcenAction::Idle && GetPendingMovementInputVector().IsNearlyZero())
            Face(LookAt-Pos,Dt);
    };

    const float Speed = OrcenTuning().Enemies[4].PursuitSpeed;
    if (bReport && Best && Best->IsOnLadder() && (Best->IsLadderAttacking() || Best->LadderBlocked()) && HasSight(Best))
        Priest.bUnsafeLadder = true;
    if (Priest.bUnsafeLadder && !StairSide(Pos) && !SeekingGuards())
    {
        // Keep a useful line first. If the wall or vertical gap prevents
        // support, use normal route costs to reach the other side safely.
        if (Patient && ShelterAtLadder(*Patient,Dt,bTurn)) return;
        if (Best && Best!=Patient && (Best->IsOnLadder() ||
            FVector::Dist(Best->GetActorLocation(),Mount)<350. ||
            FVector::Dist(Best->GetActorLocation(),Far)<350.) && ShelterAtLadder(*Best,Dt,bTurn)) return;
    }
    if (SeekingGuards()) return SeekGuardPost(Dt);
    if (Best) return FollowProtector(*Best,Dt,bTurn);
    if (Patient)
    {
        Priest.Goal = Patient->GetActorLocation();
        if (GetDistanceTo(Patient)>OrcenTuning().PriestHealRange)
            GoTowards(Priest.Goal,Dt,Speed);
        else if (bTurn) Face(Priest.Goal-Pos,Dt);
    }
    else
    {
        if (bHeardBell && !bHasContact && !bUnconfirmedSight)
        {
            Priest.Goal = bHeadingHome ? Home : PatrolEnd;
            return UpdatePatrol(Dt);
        }
        Priest.Goal = Home;
        if (FVector::Dist(Pos,Home)>40.) GoTowards(Home,Dt,210.f);
        else if (bTurn) Face(bHasContact ? LastKnown-Pos : HomeFacing.Vector(),Dt);
    }
}
