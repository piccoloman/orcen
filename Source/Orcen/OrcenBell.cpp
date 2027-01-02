#include "OrcenGameMode.h"
#include "OrcenArena.h"
#include "OrcenBellProp.h"
#include "OrcenFighter.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

FVector AOrcenGameMode::BellPoint() const
{
    return BellFloor + FVector(0,0,OrcenGallery::GalleryStandOffset);
}

void AOrcenGameMode::RingBell(AOrcenFighter& Ringer, AOrcenFighter& Player)
{
    if (!CanRingBell() || !Ringer.IsRunningToBell() || Ringer.BellPullProgress < 1.f) return;

    // Commit once, even if several runners arrive in the same tick.
    bBellRung = true;
    OrcenRecorder::Event(TEXT("bell_rung"),Ringer);
    OrcenBellProp::Ring(*Bell);
    Ringer.BroadcastBellAlarm(Player);
    OnBellRung.Broadcast(Ringer);
}

bool AOrcenFighter::CanSeeCasualty(const AOrcenFighter& Other) const
{
    if (!Other.Kind || Other.HP >= Other.MaxHP) return false;
    if (&Other == this) return true;
    const FVector Delta = Other.GetActorLocation() - GetActorLocation();
    if (!OrcenVision::Evaluate(GetActorForwardVector(),Delta).bFocused) return false;
    if (Other.IsAlive()) return HasSight(&Other,true);

    // The body lies close to the ground. A tomb can hide it completely.
    const FVector Eye = GetActorLocation() + FVector(0,0,bCrouchedStance ? OrcenCover::CrouchedEyeOffset : 50.);
    const FVector Chest = Other.GetActorLocation() - FVector(0,0,70.);
    return !GetWorld()->LineTraceTestByChannel(Eye,Chest,ECC_Visibility,OrcenCoverage::SightQuery(GetWorld()));
}

void AOrcenFighter::BeginBellRun(const AOrcenFighter* Casualty)
{
    if (bRunningToBell || bHeardBell || !IsAlive() || IsHeld()) return;
    const auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
    if (!Game || !Game->CanRingBell()) return;
    if (Casualty)
        OrcenRecorder::Event(TEXT("bell_casualty"),*this,Casualty);
    else if (!bRecognizedPlayer || (!bBellOnRecognition &&
        (!IsGuard() || FVector::Dist(GetActorLocation(),Game->BellPoint()) > OrcenTuning().AlertRadius))) return;

    bRunningToBell = true;
    if (IsPriest()) StopHealing();
    ActivePassage = 0;
    RouteRefresh = RepositionLeft = 0.f;
    OrcenRecorder::Event(TEXT("bell_run"),*this);
}

bool AOrcenFighter::UpdateBellRun(float Dt, AOrcenFighter& Player)
{
    if (bHeardBell || (!bRunningToBell && !bBellOnCasualty) || !IsAlive() || IsHeld()) return false;
    auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
    if (!Game || !Game->CanRingBell()) return false;
    if (!bRunningToBell)
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (!CanSeeCasualty(**It)) continue;
            BeginBellRun(*It);
            break;
        }
        if (!bRunningToBell) return false;
    }
    const FVector Rope = Game->BellPoint();
    // A hit, grab or traversal still has to finish. A runner can lose
    // sight on the way without losing the reason for raising the alarm.
    if (Action != EOrcenAction::Idle) return true;
    const FVector ToRope = Rope-GetActorLocation();
    if (ToRope.Size() <= 55. && !IsAirborne() &&
        !GetWorld()->LineTraceTestByChannel(GetActorLocation(),Rope,ECC_Camera))
    {
        ConsumeMovementInputVector();
        GetCharacterMovement()->StopMovementImmediately();
        Face(ToRope,Dt);
        if (ToRope.Size2D() < 1. || GetActorForwardVector().Dot(ToRope.GetSafeNormal2D()) > .95)
        {
            BellPullProgress = FMath::Min(1.f,BellPullProgress + Dt/.32f);
            if (BellPullProgress >= 1.f) Game->RingBell(*this,Player);
        }
        return true;
    }
    BellPullProgress = 0.f;
    const auto& T = OrcenTuning();
    GoTowards(Rope,Dt,FMath::Lerp(T.WalkSpeed,T.SprintSpeed,1.f/3.f));
    return true;
}

void AOrcenFighter::UseSecondaryPatrol()
{
    // Authored routes take priority. For an unassigned post, look for
    // a different, directly walkable beat on its own floor.
    FVector Post = SecondaryPostOffset;
    FVector Offset = SecondaryPatrolOffset;
    if (Post.IsNearlyZero() && Offset.IsNearlyZero())
    {
        const FVector Original = PatrolEnd - Home;
        const FVector Forward = Original.IsNearlyZero() ? HomeFacing.Vector() : Original.GetSafeNormal2D();
        for (double Distance : {650., 400., 200.})
        {
            for (double Angle : {90., -90., 180., 45., -45., 0.})
            {
                const FVector Step = Forward.RotateAngleAxis(Angle,FVector::UpVector)*Distance;
                const FVector End = Home+Step;
                if (Step.Equals(Original,50.) || !OrcenRoutes::Clear(GetWorld(),Home,End)) continue;
                FHitResult Hit;
                if (!GetWorld()->LineTraceSingleByChannel(Hit,End,End-FVector(0,0,120.),ECC_Camera) ||
                    FMath::Abs(Hit.Distance-OrcenGallery::GalleryStandOffset)>12.) continue;
                Offset = Step;
                break;
            }
            if (!Offset.IsNearlyZero()) break;
        }
        // Unassigned civilians move to a new post and stay there.
        if (IsBystander()) Swap(Post,Offset);
    }
    Home += Post;
    PatrolEnd = Home + Offset;
    bHeadingHome = true;
    PatrolPause = 0.f;
    OrcenRecorder::Event(TEXT("bell_patrol"),*this);
}
