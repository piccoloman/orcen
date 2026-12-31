#include "OrcenFighter.h"
#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

FVector AOrcenFighter::ClimbDirection() const
{
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        const FVector Intent = ReadMovement(PC);
        if (!Intent.IsNearlyZero()) return Intent.GetSafeNormal2D();
    }
    return GetActorForwardVector();
}

bool AOrcenFighter::FindClimb(FVector WorldDir, FOrcenClimb& Out) const
{
    const auto* Move = GetCharacterMovement();
    if (!IsAlive() || Action != EOrcenAction::Idle || !Move->IsMovingOnGround() || IsUnderLowCover()) return false;
    const FVector Dir = WorldDir.GetSafeNormal2D();
    if (Dir.IsNearlyZero()) return false;
    const FVector Pos = GetActorLocation();
    if (FindClimbAt(Pos, Dir, Out)) return true;
    if (Kind || StepAllowance() <= 0.) return false;

    // Probe from the end of one short ground step. Leave room to brace
    // against the ledge and require the exact same climb as a close press.
    FHitResult Stop;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenStepProbe),false,this);
    const double Reach = StepAllowance() + 126.;
    if (!GetWorld()->SweepSingleByChannel(Stop,Pos,Pos+Dir*Reach,FQuat::Identity,
        ECC_Pawn,GetCapsuleComponent()->GetCollisionShape(),Query) || Stop.bStartPenetrating) return false;
    const double Step = FMath::Min(StepAllowance(),Stop.Distance-30.);
    if (Step <= 0.) return false;
    const FVector Goal = Pos + Dir*Step;
    if (!FindClimbAt(Goal, Dir, Out) || Out.Mode == EOrcenTraversal::LadderDown ||
        (Out.Mode == EOrcenTraversal::LadderUp && Dir.Dot(Out.Forward)<.55)) return false;
    return ClearStep(Goal);
}

bool AOrcenFighter::FindClimbAt(FVector Pos, FVector Dir, FOrcenClimb& Out) const
{
    if (!Kind && FindGalleryMove(Pos, Dir, Out)) return true;
    // A missed vault must never fall through to a mantle onto the thin rail.
    if (OrcenGallery::Contains(Pos)) return false;

    const auto* Move = GetCharacterMovement();
    const auto* Capsule = GetCapsuleComponent();
    const double Half = Capsule->GetScaledCapsuleHalfHeight();
    const double Radius = Capsule->GetScaledCapsuleRadius();
    // CharacterMovement holds the walking capsule 1.9–2.4 cm above its floor.
    constexpr double Hover = 2.15;
    const FVector Floor = Pos - FVector(0, 0, Half + Hover);
    const double Limit = FMath::Clamp(OrcenTuning().ClimbHeight, 50.f, 180.f);
    const FVector Trace = Floor + FVector(0, 0, Move->MaxStepHeight + 1.);
    const UWorld* World = GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenLedge), false, this);
    // Characters ignore the camera channel, so a guard can block a landing
    // but can never be mistaken for the wall or the surface to climb onto.
    FHitResult Wall;
    // A recessed pedestal can sit more than 30 cm behind its stone lip.
    // Measure the actual reach at the lip, not the narrow stem.
    if (!World->LineTraceSingleByChannel(Wall, Trace, Trace + Dir * 138., ECC_Camera, Query) ||
        Wall.bStartPenetrating || FMath::Abs(Wall.ImpactNormal.Z) > .2 ||
        (Wall.GetComponent() && Wall.GetComponent()->ComponentHasTag(TEXT("OrcenVaultRail")))) return false;
    const FVector In = -Wall.ImpactNormal.GetSafeNormal2D();
    if (In.Dot(Dir) < .45) return false;
    const FVector Along = FVector::CrossProduct(FVector::UpVector, In);
    const FCollisionShape Shape = Capsule->GetCollisionShape();
    auto Blocked = [&](FVector A, FVector B)
    {
        return World->SweepTestByChannel(A, B, FQuat::Identity, ECC_Pawn, Shape, Query);
    };

    // A guard can take a free section of the same ledge beside its quarry.
    // The player always goes straight to the indicated part of the ledge.
    for (const double Side : {0., 88., -88., 64., -64.})
    {
        if (!Kind && Side != 0.) break;
        FVector Lip = Wall.ImpactPoint + Along * Side;
        FVector Top = Lip + In * (Radius + 10.);
        Top.Z = Floor.Z + Limit + 5.;
        FHitResult Surface;
        if (!World->LineTraceSingleByChannel(Surface, Top, Top - FVector(0,0,Limit), ECC_Camera, Query) ||
            Surface.bStartPenetrating || !Move->IsWalkable(Surface)) continue;
        if (Surface.GetComponent()->GetCollisionObjectType() == OrcenCover::LowRoof) continue;
        const double Rise = Surface.ImpactPoint.Z - Floor.Z;
        if (Rise <= Move->MaxStepHeight || Rise > Limit + .3) continue;
        // Resolve the real lip at capstone height, including projecting trim.
        Lip.Z = Surface.ImpactPoint.Z - 3.;
        FHitResult Rim;
        if (!World->LineTraceSingleByChannel(Rim, Lip - In*38., Lip + In*30., ECC_Camera, Query) ||
            Rim.bStartPenetrating || !Rim.ImpactNormal.Equals(-In, .01)) continue;
        Lip = Rim.ImpactPoint;
        Lip.Z = Surface.ImpactPoint.Z;
        if (FVector::DistSquared2D(Pos, Lip - Along * Side) > 100.*100.) continue;

        // The last two guard probes leave room next to the player even on
        // a small font, with an additional support check at the new inset.
        FVector End = Lip + In * (FMath::Abs(Side) == 64. ? 17. : Radius + 10.);
        FHitResult Support;
        if (!World->LineTraceSingleByChannel(Support, End + FVector(0,0,3), End - FVector(0,0,3), ECC_Camera, Query) ||
            !Move->IsWalkable(Support)) continue;
        if (Support.GetComponent()->GetCollisionObjectType() == OrcenCover::LowRoof) continue;
        End.Z = Support.ImpactPoint.Z + Half + Hover;
        const FVector Across = End + FVector(0,0,5);
        const double Gap = (Lip - Pos).Dot(In);
        FVector Near = Lip - In * FMath::Min(Gap, Radius + 8.);
        Near.Z = Pos.Z;
        const FVector Lift(Near.X, Near.Y, Across.Z);
        if ((!Near.Equals(Pos, .01) && Blocked(Pos, Near)) || Blocked(Near, Lift) ||
            Blocked(Lift, Across) || Blocked(Across, End) ||
            World->OverlapBlockingTestByChannel(End, FQuat::Identity, ECC_Pawn, Shape, Query)) continue;
        Out = {Pos, Near, Lip, End, In, GetActorQuat()};
        return true;
    }
    return false;
}

bool AOrcenFighter::CanClimb() const
{
    return AvailableTraversal() != EOrcenTraversal::None;
}

EOrcenTraversal AOrcenFighter::AvailableTraversal() const
{
    FOrcenClimb Path;
    return FindClimb(ClimbDirection(), Path) ? Path.Mode : EOrcenTraversal::None;
}

FVector AOrcenFighter::ClimbTarget() const
{
    if (IsClimbing()) return ClimbPath.Landing;
    if (IsApproaching() && !ApproachingStealth()) return StepLanding;
    FOrcenClimb Path;
    return FindClimb(ClimbDirection(), Path) ? Path.Landing : FVector::ZeroVector;
}

void AOrcenFighter::BeginClimb()
{
    TryClimb(ClimbDirection());
}

bool AOrcenFighter::TryClimb(FVector WorldDir)
{
    FOrcenClimb Path;
    if (!FindClimb(WorldDir, Path)) return false;
    if (!Path.Start.Equals(GetActorLocation(),.01)) BeginApproach(Path.Start,nullptr,&Path);
    else CommitClimb(Path);
    return true;
}

void AOrcenFighter::CommitClimb(const FOrcenClimb& Path)
{
    ClimbPath = Path;
    const float Rise = ClimbPath.Landing.Z - ClimbPath.Start.Z;
    const float Scale = .72f + .28f * FMath::Min(Rise / 150.f, 1.f);
    BufferedStrike = 0.f;
    const bool bLadder = ClimbPath.Mode == EOrcenTraversal::LadderUp || ClimbPath.Mode == EOrcenTraversal::LadderDown;
    const bool bVault = ClimbPath.Mode == EOrcenTraversal::Vault;
    // Keep a crouched vault quiet during the drop as well as on landing.
    if (!bLadder && !bVault) SetCrouchedStance(false);
    if (bLadder)
    {
        RungDistanceLeft = 0.;
        HeldExitInput = FVector2D::ZeroVector;
        LadderPhase = Rise>0.f ? 0.f : 1.f;
        LadderMotion = Rise>0.f ? 1.f : -1.f;
        LadderExit = 0;
        bLadderMounting = true;
        bLadderBlocked = false;
        bReturningToMount = false;
        Priest.bReturningOnLadder = false;
        LadderAttackSign = 0;
        LadderAttackTime = LadderStaggerRemaining = 0.f;
        LadderVictim.Reset();
        LadderReleaseSamples = 0;
    }
    const float Seconds = bLadder ? OrcenGallery::LadderDuration(FMath::Abs(Rise)) : bVault ? .57f :
        Scale * FMath::Clamp(OrcenTuning().ClimbDuration, .35f, 1.4f);
    SetAction(EOrcenAction::Climb, Seconds);
    // Gravity is suspended only for the swept, preflighted movement below.
    GetCharacterMovement()->SetMovementMode(MOVE_Flying);
    OrcenRecorder::Event(bVault ? TEXT("vault") : bLadder ?
        (Rise > 0.f ? TEXT("ladder_up") : TEXT("ladder_down")) : TEXT("climb"), *this, nullptr, Rise);
}

bool AOrcenFighter::ClearStep(FVector End, bool bLowRoof) const
{
    const FVector Pos = GetActorLocation();
    if (FMath::Abs(End.Z-Pos.Z)>4.) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenGroundStep),false,this);
    const auto* Capsule = GetCapsuleComponent();
    const double Height = Capsule->GetScaledCapsuleHalfHeight();
    const bool bInPlace = Pos.Equals(End, .01);
    FCollisionResponseParams Response;
    if (bLowRoof)
    {
        // Keep the standing capsule against walls and pawns, with just the
        // low-roof channel tested using the actual crouched height.
        Response.CollisionResponse.SetResponse(OrcenCover::LowRoof, ECR_Ignore);
        const FCollisionObjectQueryParams Roofs(OrcenCover::LowRoof);
        const double Half = OrcenCover::CrouchedClearance * Capsule->GetShapeScale() * .5;
        const FVector Lower(0, 0, Half - Height);
        const FCollisionShape Low = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Half);
        if (bInPlace)
            return !GetWorld()->OverlapAnyTestByObjectType(Pos + Lower, FQuat::Identity, Roofs, Low, Query);
        if (GetWorld()->SweepTestByObjectType(Pos + Lower, End + Lower, FQuat::Identity, Roofs, Low, Query))
            return false;
    }
    if (bInPlace) return true;
    if (GetWorld()->SweepTestByChannel(Pos,End,FQuat::Identity,ECC_Pawn,Capsule->GetCollisionShape(),Query,Response))
        return false;
    // A clear capsule alone cannot distinguish a flat walk from a drop.
    const int32 Samples = FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(Pos,End)/30.));
    for (int32 I=1; I<=Samples; ++I)
    {
        const FVector Point = FMath::Lerp(Pos,End,double(I)/Samples);
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor,Point,Point-FVector(0,0,Height+6.),ECC_Camera,Query) ||
            !GetCharacterMovement()->IsWalkable(Floor) || Floor.Distance<Height-2.) return false;
    }
    return true;
}

void AOrcenFighter::BeginApproach(FVector End, AOrcenFighter* Victim, const FOrcenClimb* Path)
{
    if (!Victim && IsUnderLowCover()) return;
    bLowTakedown = Victim && NeedsLowTakedown(Victim);
    if (bLowTakedown) SetCrouchedStance(true);
    StepVictim = Victim;
    StepMode = Path ? Path->Mode : EOrcenTraversal::None;
    StepLanding = Path ? Path->Landing : FVector::ZeroVector;
    StepGoal = End;
    StepHeading = (End-GetActorLocation()).GetSafeNormal2D();
    // Allow a walking guard to take a few more steps, but never chase them
    // beyond the duration of this one approach.
    const double Speed = bCrouchedStance ? 330. : 390.;
    // Searchers sweep faster than the normal patrol. Estimate their actual
    // closing speed without extending the time budget or grab distance.
    const double DriftLimit = Victim && Victim->bSearching ? Speed-1. : 110.;
    const double Drift = Victim ? FMath::Clamp(Victim->GetVelocity().Dot(StepHeading),0.,DriftLimit) : 0.;
    // A guard ticking ahead of us can move a full frame on the last
    // partial step. Leave one frame of slack, still grabbing immediately
    // on entry to normal reach and never extending the assist radius.
    const double Seconds = FVector::Dist2D(End,GetActorLocation())/(Speed-Drift) +
        (Victim ? 1./30. : 0.);
    BufferedStrike = 0.f;
    SetAction(EOrcenAction::Approach, FMath::Clamp(float(Seconds),.06f,.42f));
    OrcenRecorder::Event(TEXT("approach"),*this,Victim,FVector::Dist2D(End,GetActorLocation()));
}

void AOrcenFighter::AdvanceApproach(float Dt)
{
    const FVector Pos = GetActorLocation();
    auto Cancel = [&] { SetAction(EOrcenAction::Idle); };
    if (!GetCharacterMovement()->IsMovingOnGround() || (!ApproachingStealth() && IsUnderLowCover())) return Cancel();
    AOrcenFighter* Target = StepVictim.Get();
    FOrcenClimb Path;
    if (ApproachingStealth())
    {
        if (!Target || !CanAmbush(Target)) return Cancel();
        if (!bLowTakedown && NeedsLowTakedown(Target))
        {
            bLowTakedown = true;
            SetCrouchedStance(true);
        }
        const FVector Gap = Target->GetActorLocation()-Pos;
        const double Distance = FMath::Max(0.,Gap.Size2D()-OrcenTuning().StealthReach+1.);
        if (Gap.GetSafeNormal2D().Dot(StepHeading)<.85 || Distance>StepAllowance()+6.) return Cancel();
        StepGoal = Pos + Gap.GetSafeNormal2D()*Distance;
    }
    else if (!FindClimbAt(StepGoal,StepHeading,Path) || Path.Mode!=StepMode ||
        !Path.Landing.Equals(StepLanding,2.) || !ClearStep(StepGoal)) return Cancel();

    const FVector Toward = (StepGoal-Pos).GetSafeNormal2D();
    Face(Toward,Dt);
    const double Distance = FVector::Dist2D(Pos,StepGoal);
    const double Step = FMath::Min(Distance,(bCrouchedStance ? 330. : 390.)*Dt);
    if (IsLowTakedown() && !ClearStep(Pos + Toward * Step, true)) return Cancel();
    FHitResult Hit;
    AddActorWorldOffset(Toward*Step,true,&Hit);
    if (Hit.bBlockingHit) return Cancel();
    if (Target)
    {
        if (FVector::Dist2D(GetActorLocation(),Target->GetActorLocation())<=OrcenTuning().StealthReach &&
            CanAmbush(Target)) return GrabForTakedown(Target);
    }
    else if (GetActorLocation().Equals(StepGoal,.05))
    {
        Path.Facing = GetActorQuat();
        return CommitClimb(Path);
    }
    if (ActionRemaining()<=SMALL_NUMBER) Cancel();
}

void AOrcenFighter::AdvanceClimb()
{
    if (Traversal() != EOrcenTraversal::Mantle)
    {
        AdvanceGalleryMove();
        return;
    }
    const auto& Path = ClimbPath;
    const double T = ActionProgress();
    const double Brace = FMath::SmoothStep(0., .19, T);
    const double Lift = FMath::SmoothStep(.19, .61, T);
    const double Pull = FMath::SmoothStep(.61, .92, T);
    const double Settle = FMath::SmoothStep(.85, 1., T);
    const FVector Across = Path.Landing + FVector(0,0,5);
    FVector Next = FMath::Lerp(Path.Start, Path.Approach, Brace);
    Next.Z = FMath::Lerp(Path.Start.Z, Across.Z, Lift);
    Next = FMath::Lerp(Next, Across, Pull);
    Next.Z -= 5. * Settle;
    SetActorRotation(FQuat::Slerp(Path.Facing, Path.Forward.Rotation().Quaternion(), Brace));
    FHitResult Impact;
    SetActorLocation(Next, true, &Impact);
    // Another pawn may have entered the path since the button press.
    if (Impact.bBlockingHit && !Next.Equals(GetActorLocation(), .1))
    {
        SetAction(EOrcenAction::Idle);
        return;
    }
    if (ActionRemaining() > SMALL_NUMBER) return;
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    OrcenRecorder::Event(TEXT("climb_complete"), *this, nullptr, Path.Landing.Z - Path.Start.Z);
    SetAction(EOrcenAction::Idle);
}

namespace
{
    // First planted feet and last two-hand grip, before pulling over the rim.
    constexpr float LowerGrip = .15f, UpperGrip = .68f;

    FVector RungOrigin()
    {
        return {OrcenGallery::RungX, OrcenGallery::LadderY, OrcenGallery::GalleryStandOffset};
    }

    // The pose curve puts the vertical run between 10% and 84%. Keep
    // both horizontal transitions at their own speeds as the rise changes.
    float LadderTimeAt(float Phase, float Total)
    {
        using namespace OrcenGallery;
        if (Phase <= .1f) return FootSeconds * (Phase/.1f);
        if (Phase >= .84f) return Total - LipSeconds * ((1.f-Phase)/.16f);
        return FootSeconds + (Total-FootSeconds-LipSeconds) * ((Phase-.1f)/.74f);
    }

    float LadderPoseAt(float Time, float Total)
    {
        using namespace OrcenGallery;
        if (Time <= FootSeconds) return .1f * (Time/FootSeconds);
        if (Time >= Total-LipSeconds) return 1.f - .16f * ((Total-Time)/LipSeconds);
        return .1f + .74f * ((Time-FootSeconds)/(Total-FootSeconds-LipSeconds));
    }

    float VerticalFraction(float Phase)
    {
        return FMath::Clamp((Phase-.1f)/.74f,0.f,1.f);
    }

    bool LadderPathBlocked(const UWorld* World, const FVector& A, const FVector& B,
        const FCollisionShape& Shape, const FCollisionQueryParams& Query)
    {
        // Pressing forward can put the walking capsule exactly tangent to
        // the ladder face. Match MoveComponent's handling of initial contact
        // when pulling out from it. Keep the full capsule against every pawn.
        if (B.X>A.X && FMath::Abs(A.X-OrcenGallery::LadderFace-Shape.GetCapsuleRadius())<.1)
        {
            FHitResult Hit;
            if (!World->SweepSingleByChannel(Hit,A,B,FQuat::Identity,ECC_Pawn,Shape,Query)) return false;
            if (Hit.Distance>=.01 || Hit.ImpactNormal.X<=.99 || Cast<APawn>(Hit.GetActor())) return true;
            FCollisionQueryParams Away = Query;
            Away.AddIgnoredComponent(Hit.GetComponent());
            return World->SweepTestByChannel(A,B,FQuat::Identity,ECC_Pawn,Shape,Away);
        }
        return World->SweepTestByChannel(A,B,FQuat::Identity,ECC_Pawn,Shape,Query);
    }

    FVector AboveRungs(const FOrcenClimb& Path)
    {
        return Path.Approach + FVector(0,0,OrcenGallery::DeckZ+OrcenGallery::LipClearance);
    }

    FVector VaultRelease(const FOrcenClimb& Path)
    {
        return Path.Edge + Path.Forward*(OrcenGallery::RailWidth+64.) + FVector(0,0,OrcenGallery::GalleryStandOffset+12.);
    }
}

bool AOrcenFighter::CanJoinLadder(bool bFromTop, const AOrcenFighter** Opponent) const
{
    if (Opponent) *Opponent = nullptr;
    if (IsOnLadder()) return false;
    // Grip clearance sets capacity. Allies travel in one direction so
    // they cannot meet head-on halfway up and block each other's exit.
    const AOrcenFighter* Player = nullptr;
    bool bAllies = false;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!Kind || !It->IsOnLadder()) continue;
        if (!It->Kind)
        {
            if (IsPriest()) return false;
            Player = *It;
            continue;
        }
        bAllies |= It->IsGuard();
        if ((It->Traversal() == EOrcenTraversal::LadderDown) != bFromTop ||
            It->Priest.bReturningOnLadder) return false;
        if (IsPriest() && (It->LadderBlocked() || It->IsLadderAttacking())) return false;
    }
    if (IsPriest() && bAllies && (!PriestProtector() || !PriestProtector()->IsOnLadder())) return false;

    // A guard looking down at the player can meet them between the
    // landing and the first grip. AdvanceLadder sweeps each actual step
    // and allows both fighters to strike if contact stops the descent.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenLadderEntry),false,this);
    if (Player && bFromTop && bHasContact)
    {
        if (Opponent) *Opponent = Player;
        Query.AddIgnoredActor(Player);
    }

    const FVector Base = RungOrigin();
    const FVector Above = Base + FVector(0,0,OrcenGallery::DeckZ+OrcenGallery::LipClearance);
    const FVector Grip = FMath::Lerp(Base,Above,VerticalFraction(bFromTop ? UpperGrip : LowerGrip));
    const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
    return !GetWorld()->SweepTestByChannel(bFromTop ? Above : Base,Grip,FQuat::Identity,ECC_Pawn,Shape,Query) &&
        !GetWorld()->OverlapBlockingTestByChannel(Grip,FQuat::Identity,ECC_Pawn,Shape,Query);
}

bool AOrcenFighter::LadderBusy() const
{
    if (!IsAlive() || Action!=EOrcenAction::Idle || !GetCharacterMovement()->IsMovingOnGround()) return false;
    FOrcenClimb Path;
    bool bBusy = false;
    FindGalleryMove(GetActorLocation(),ClimbDirection(),Path,&bBusy);
    return bBusy;
}

bool AOrcenFighter::FindGalleryMove(FVector Pos, FVector Dir, FOrcenClimb& Out, bool* bBusy) const
{
    using namespace OrcenGallery;
    const bool bTop = FMath::Abs(Pos.Z-DeckZ-GalleryStandOffset)<5.;
    const double StepZ = StairHeight(Pos);
    const bool bOnSteps = StepZ > 0. &&
        FMath::Abs(Pos.Z-GalleryStandOffset-StepZ) <= GetCharacterMovement()->MaxStepHeight;
    if (!bTop && !bOnSteps && FMath::Abs(Pos.Z-GalleryStandOffset)>5.) return false;
    const UWorld* World = GetWorld();
    const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenGalleryTraversal), false, this);
    const auto Clear = [&](const FVector& A, const FVector& B)
    {
        return !LadderPathBlocked(World,A,B,Shape,Query);
    };
    const auto Supported = [&](const FVector& End)
    {
        FHitResult Contact;
        return World->LineTraceSingleByChannel(Contact, End, End-FVector(0,0,GalleryStandOffset+3.), ECC_Camera, Query) &&
            GetCharacterMovement()->IsWalkable(Contact) && FMath::Abs(Contact.Distance-GalleryStandOffset)<3. &&
            !World->OverlapBlockingTestByChannel(End, FQuat::Identity, ECC_Pawn, Shape, Query);
    };

    if (FMath::Abs(Pos.Y-LadderY) < LadderHalf &&
        (bTop ? Pos.X <= -InnerX+8. && Pos.X >= -InnerX-125. :
                Pos.X >= LadderFace+36. && Pos.X <= LadderFace+125.))
    {
        // The top opening is narrow. Align with its centre before moving
        // through the gap, facing the rungs in either direction.
        const FVector Top = LadderTop();
        const FVector Foot = LadderFoot();
        const FVector RungBase = RungOrigin();
        const FVector Rim(-InnerX, LadderY, DeckZ);
        Out = {Pos, RungBase, Rim, bTop ? Foot : Top, -FVector::ForwardVector, GetActorQuat(),
               bTop ? EOrcenTraversal::LadderDown : EOrcenTraversal::LadderUp};
        const FVector Above = AboveRungs(Out);
        const FVector High = bTop ? Pos : Top;
        const FVector Low = bTop ? Foot : Pos;
        // Reserve the entry against bystanders even when challenging the
        // player. This query only validates the route before movement.
        const AOrcenFighter* Opponent;
        const bool bCanJoin = CanJoinLadder(bTop, &Opponent);
        if (Opponent) Query.AddIgnoredActor(Opponent);
        const bool bEntryClear = bCanJoin && Clear(Pos, bTop ? Above : RungBase);
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
        if (!Supported(Out.Landing) || !Clear(Low, RungBase) || !Clear(RungBase, Above) || !Clear(Above, High))
            return false;
        if (bBusy) *bBusy = !bEntryClear;
        return bEntryClear;
    }

    if (Kind || (!bOnSteps && (!bTop || !Contains(Pos)))) return false;
    FHitResult Wall;
    const FVector Probe = Pos - FVector(0,0,bOnSteps ? GalleryStandOffset-GetCharacterMovement()->MaxStepHeight-1. : 30.);
    constexpr double BraceDistance = 46.;
    const double Reach = bOnSteps ? FMath::Max(110.,BraceDistance+StepAllowance()) : 110.;
    if (!World->LineTraceSingleByChannel(Wall, Probe, Probe+Dir*Reach, ECC_Camera, Query) ||
        Wall.bStartPenetrating || FMath::Abs(Wall.ImpactNormal.Z)>.1 ||
        !Wall.GetComponent() || !Wall.GetComponent()->ComponentHasTag(TEXT("OrcenVaultRail"))) return false;
    const FVector In = -Wall.ImpactNormal.GetSafeNormal2D();
    if (In.Dot(Dir) < .55) return false;
    FVector Lip = Wall.ImpactPoint;
    Lip.Z = DeckZ+RailHeight;
    if (bOnSteps)
    {
        // A vault over a marked guard follows its cap, including the
        // neighboring section when the capsule straddles a riser.
        const FVector Over = Lip+In*(RailWidth*.5);
        const double Limit = StairRailHeight+GetCharacterMovement()->MaxStepHeight;
        FHitResult Cap;
        if (!World->SweepSingleByChannel(Cap,FVector(Over.X,Over.Y,Pos.Z+Limit+3.),
            FVector(Over.X,Over.Y,Pos.Z),FQuat::Identity,ECC_Camera,Shape,Query) ||
            Cap.bStartPenetrating || Cap.GetComponent()!=Wall.GetComponent()) return false;
        Lip.Z = Cap.Location.Z-Shape.GetCapsuleHalfHeight();
        if (Lip.Z > Pos.Z-GalleryStandOffset+Limit) return false;
    }

    FVector Near = Lip - In*FMath::Min((Lip-Pos).Dot(In), BraceDistance);
    Near.Z = Pos.Z;
    Out = {Pos, Near, Lip, FVector::ZeroVector, In, GetActorQuat(), EOrcenTraversal::Vault};
    const FVector Release = VaultRelease(Out);
    const FVector High(Near.X, Near.Y, Release.Z);
    if (!Clear(Pos, Near) || !Clear(Near, High) || !Clear(High, Release)) return false;
    // Predict the entire falling capsule, including shoulders passing stone
    // fixtures below the rail. A walking capsule may rest across two
    // treads, so measure its support rather than tracing only the centre.
    for (double Travel : {110., 172., 65.})
    {
        FVector End = Release + In*Travel;
        End.Z = GalleryStandOffset;
        const double TreadZ = StairHeight(End);
        if (TreadZ > 0.)
        {
            FHitResult Floor;
            const FVector Above(End.X,End.Y,Release.Z);
            if (!World->SweepSingleByChannel(Floor,Above,End-FVector(0,0,GalleryStandOffset),
                FQuat::Identity,ECC_Pawn,Shape,Query) || Floor.bStartPenetrating ||
                Cast<APawn>(Floor.GetActor()) || !GetCharacterMovement()->IsWalkable(Floor) ||
                FMath::Abs(Floor.ImpactPoint.Z-TreadZ) > GetCharacterMovement()->MaxStepHeight) continue;
            End.Z = Floor.Location.Z + (GalleryStandOffset - Shape.GetCapsuleHalfHeight());
        }
        else
        {
            const FVector Deck(End.X,End.Y,DeckZ+GalleryStandOffset);
            if (bOnSteps && Contains(Deck) && Deck.Z < Release.Z && Supported(Deck)) End = Deck;
            else if (!Supported(End)) continue;
        }
        if (End.Z >= Release.Z) continue;
        FVector A = Release;
        bool bClear = true;
        for (int32 J=1; J<=12; ++J)
        {
            const double T = J/12.;
            FVector B = FMath::Lerp(Release, End, T);
            B.Z = FMath::Lerp(Release.Z, End.Z, T*T);
            if (!Clear(A,B)) { bClear = false; break; }
            A = B;
        }
        if (!bClear) continue;
        Out.Landing = End;
        return true;
    }
    return false;
}

namespace
{
    int32 StrikeDirection(const AOrcenFighter& Climber, const AOrcenFighter& Other)
    {
        // The pull-over lifts the hips slightly above a standing guard.
        // The upper landing is still the "up" target throughout that move.
        if (Other.IsOnLadder()) return Other.LadderProgress() > Climber.LadderProgress() ? 1 : -1;
        return Other.GetActorLocation().Z > OrcenGallery::DeckZ ? 1 : -1;
    }

    float StrikeDuration(int32 Kind) { return Kind ? 1.1f : .5f; }
    float StrikeImpact(int32 Kind) { return Kind ? .58f : .16f; }
}

bool AOrcenFighter::CanHitOnLadder(const AOrcenFighter* Other) const
{
    if (!IsAlive() || !Other || !Other->IsAlive() || bool(Kind)==bool(Other->Kind) ||
        (!IsOnLadder() && !Other->IsOnLadder())) return false;
    const FVector From = GetActorLocation(), To = Other->GetActorLocation();
    const double Range = FVector::DistSquared(From,To);
    if (Range > 225.*225.) return false;
    if (Range > FMath::Square(LadderStrikeReach) && !(IsOnLadder() && Other->IsOnLadder()))
    {
        // A capsule on the far edge of the landing can still block the
        // entire dismount. Reach that opponent from the final grip.
        const FVector Standing = IsOnLadder() ? To : From;
        const FVector Exit = Standing.Z > OrcenGallery::DeckZ ? OrcenGallery::LadderTop() : OrcenGallery::LadderFoot();
        if (FVector::DistSquared2D(Standing,Exit) > 78.*78.) return false;
    }
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenLadderStrike),false,this);
    Query.AddIgnoredActor(Other);
    return !GetWorld()->LineTraceTestByChannel(From,To,ECC_Pawn,Query);
}

AOrcenFighter* AOrcenFighter::LadderTarget() const
{
    if (!IsOnLadder() || ((bLadderMounting || LadderExit) && !bLadderBlocked)) return nullptr;
    const double Input = Kind ? 0. : MovementAxes(Cast<APlayerController>(GetController())).Y;
    AOrcenFighter* Best = nullptr;
    double Nearest = TNumericLimits<double>::Max();
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!CanHitOnLadder(*It) || Input * StrikeDirection(*this,**It) < -.2) continue;
        const double Dist = FVector::DistSquared(GetActorLocation(),It->GetActorLocation());
        if (Dist < Nearest) { Best = *It; Nearest = Dist; }
    }
    return Best;
}

float AOrcenFighter::LadderAttackProgress() const
{
    return IsLadderAttacking() ? LadderAttackTime / StrikeDuration(Kind) : 0.f;
}

float AOrcenFighter::LadderImpactFraction() const
{
    return StrikeImpact(Kind) / StrikeDuration(Kind);
}

bool AOrcenFighter::ShouldClearLadder() const
{
    if (!IsGuard() || IsPriest() || Traversal()!=EOrcenTraversal::LadderUp ||
        HP <= OrcenTuning().KnifeDamage) return false;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->IsGuard() && !It->Priest.bReturningOnLadder && It->Traversal()==EOrcenTraversal::LadderUp &&
            It->LadderPhase < LadderPhase) return true;
    return false;
}

void AOrcenFighter::BeginLadderAttack()
{
    if (IsPriest() || (IsBystander() && !IsBystanderRetaliating()) ||
        IsLadderAttacking() || LadderStaggerRemaining > 0.f) return;
    AOrcenFighter* Target = LadderTarget();
    if (!Target) return;
    // Make room for a following fighter before attacking onto the deck.
    // A blocked exit or an opponent on the rungs still calls for a fight.
    if (!bLadderBlocked && !Target->IsOnLadder() && Target->GetActorLocation().Z>OrcenGallery::DeckZ &&
        ShouldClearLadder()) return;
    if (IsGuard() && !bHasContact)
    {
        // Two people grappling on the same rungs (or physically contesting
        // a dismount) can identify one another even outside the patrol cone.
        if (!Target->IsOnLadder() && !bLadderBlocked) return;
        Awareness = 1.f;
        bRecognizedPlayer = true;
        Alert(Target);
    }
    LadderVictim = Target;
    LadderAttackSign = StrikeDirection(*this,*Target);
    LadderMotion = LadderAttackTime = 0.f;
    OrcenRecorder::Event(TEXT("ladder_attack"), *this, Target, LadderAttackSign);
}

void AOrcenFighter::StaggerOnLadder()
{
    LadderVictim.Reset();
    LadderAttackSign = 0;
    LadderMotion = 0.f;
    LadderStaggerRemaining = .25f;
    OrcenRecorder::Event(TEXT("ladder_stagger"), *this, nullptr, LadderStaggerRemaining);
}

bool AOrcenFighter::AdvanceLadderFight(float Dt)
{
    if (LadderStaggerRemaining > 0.f)
    {
        LadderStaggerRemaining = FMath::Max(0.f,LadderStaggerRemaining-Dt);
        return true;
    }
    if ((IsGuard() || IsBystanderRetaliating()) && !IsLadderAttacking()) BeginLadderAttack();
    if (!IsLadderAttacking()) return false;
    const float Impact = StrikeImpact(Kind);
    const float Before = LadderAttackTime;
    LadderAttackTime += Dt;
    if (Before < Impact && LadderAttackTime >= Impact)
    {
        // A dodge, obstruction or change of level can spoil the committed
        // blow. Never redirect it to somebody else during the windup.
        AOrcenFighter* Target = LadderVictim.Get();
        const float OldHP = Target ? Target->HP : 0.f;
        if (CanHitOnLadder(Target) && StrikeDirection(*this,*Target)==LadderAttackSign)
        {
            const auto& T = OrcenTuning();
            Target->ReceiveHit(this,Kind ? T.Enemies[Kind-1].Damage : T.KnifeDamage);
        }
        const float Damage = Target ? OldHP-Target->HP : 0.f;
        OrcenRecorder::Event(Damage > 0.f ? TEXT("ladder_hit") : TEXT("ladder_miss"), *this, Target, Damage);
    }
    if (LadderAttackTime >= StrikeDuration(Kind))
    {
        LadderAttackSign = 0;
        LadderVictim.Reset();
    }
    return true;
}

bool AOrcenFighter::LadderSound(FVector& Point, int32& Direction) const
{
    if (!LadderNoise.IsSet() || bCrouchedStance || !IsAlive()) return false;
    Point = LadderNoisePoint;
    Direction = LadderNoise.GetValue();
    return true;
}

void AOrcenFighter::SilenceLadder()
{
    LadderNoise.Reset();
    RungDistanceLeft = 0.;
    if (LadderAudio.IsValid()) LadderAudio->Stop();
    LadderAudio.Reset();
}

void AOrcenFighter::LadderContact(const FVector& From, int32 Direction)
{
    if (Kind || bCrouchedStance) return;
    const double Travel = FVector::Dist(From,GetActorLocation());
    if (Direction && Travel <= UE_KINDA_SMALL_NUMBER) return;
    LadderNoise = Direction;
    LadderNoisePoint = GetActorLocation();

    // Perception tracks actual movement. Play one short contact per rung
    // of travel, with a softer footfall when the player steps onto stone.
    RungDistanceLeft -= Travel;
    if (Direction && RungDistanceLeft > 0.) return;
    RungDistanceLeft = OrcenGallery::RungSpacing + FMath::Fmod(RungDistanceLeft,OrcenGallery::RungSpacing);
    if (!GEngine || !GEngine->UseSound() || !GetWorld()->AllowAudioPlayback()) return;
    constexpr int32 Rate = 48000, Count = 4096;
    // Synthesize the two short transients once, independently of frame rate.
    auto ContactPCM = [](bool bBrass)
    {
        TArray<int16> Samples;
        Samples.Reserve(Count);
        FRandomStream Grain(8521);
        for (int32 I=0; I<Count; ++I)
        {
            const float Time = float(I)/Rate;
            const float Phase = UE_TWO_PI*Time;
            const float Knock = FMath::Sin(Phase*154.f) + .7f*FMath::Sin(Phase*263.f);
            const float Edge = (Grain.FRand()-.5f)*FMath::Exp(-235.f*Time);
            const float Metal = bBrass ? FMath::Sin(Phase*1397.f)*.34f : 0.f;
            Samples.Add(int16(5200.f*(Edge + Knock*FMath::Exp(-77.f*Time) + Metal*FMath::Exp(-52.f*Time))));
        }
        return Samples;
    };
    static const auto Brass = ContactPCM(true), Step = ContactPCM(false);
    const auto& PCM = Direction ? Brass : Step;
    auto* Wave = NewObject<USoundWaveProcedural>();
    Wave->SetSampleRate(Rate);
    Wave->NumChannels = 1;
    Wave->Duration = float(Count)/Rate;
    Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()),PCM.Num()*sizeof(int16));
    if (LadderAudio.IsValid()) LadderAudio->Stop();
    LadderAudio = UGameplayStatics::SpawnSound2D(this,Wave);
    // A procedural wave can otherwise keep requesting data after its buffer.
    if (LadderAudio.IsValid()) LadderAudio->StopDelayed(Wave->Duration);
}

void AOrcenFighter::AdvanceLadder(float Dt)
{
    if (AdvanceLadderFight(Dt)) return;
    const FOrcenClimb& Path = ClimbPath;
    const bool bDown = Path.Mode == EOrcenTraversal::LadderDown;
    const float MountSign = bDown ? -1.f : 1.f;
    // If the protector doubles back into our exit, give them the ladder.
    // Use the same swept reversal as the player, including mid-dismount.
    if (IsPriest() && bLadderBlocked && !Priest.bReturningOnLadder)
    {
        bool bFollower = false;
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
            if (It->Kind && It->IsOnLadder() && (LadderPhase - It->LadderPhase)*MountSign > 0.f)
                bFollower = true;
        if (!bFollower) Priest.bReturningOnLadder = true;
    }
    const FVector2D Intent = Kind ? FVector2D(0., Priest.bReturningOnLadder ? -MountSign : MountSign) :
        MovementAxes(Cast<APlayerController>(GetController()));
    const float Axis = FMath::Abs(Intent.Y)>.2 ? FMath::Clamp(float(Intent.Y),-1.f,1.f) : 0.f;
    // Backing into the ladder from the ground (or walking toward it on
    // the deck) is not a command to step right back onto that floor.
    // A single dropped key sample during a capture is not a release.
    // A genuine direction change is always effective on the first tick.
    if (Axis*MountSign>0.f) LadderReleaseSamples = 0;
    else if (Axis==0.f && LadderReleaseSamples) --LadderReleaseSamples;
    else if (Axis!=0.f && (bLadderMounting || LadderReleaseSamples)) LadderReleaseSamples = 2;
    // A blocked exit can be abandoned by reversing toward the ladder.
    if (bLadderBlocked && Axis*LadderExit<0.f) LadderExit = 0;
    if (bLadderBlocked && bLadderMounting && Axis*MountSign<0.f)
    {
        bLadderMounting = false;
        bReturningToMount = true;
        LadderExit = bDown ? 1 : -1;
        LadderReleaseSamples = 0;
    }
    bLadderBlocked = false;
    LadderMotion = bLadderMounting ? MountSign : LadderExit ? float(LadderExit) :
        LadderReleaseSamples ? 0.f : Axis;
    if (LadderMotion == 0.f) return;
    const bool bUp = LadderMotion>0.f;
    const bool bExit = !bLadderMounting && (bUp ? LadderPhase>=UpperGrip : LadderPhase<=LowerGrip);
    const FVector Above = AboveRungs(Path);
    const bool bEntry = bLadderMounting || bReturningToMount;
    const FVector Low = bEntry && !bDown ? Path.Start : OrcenGallery::LadderFoot();
    const FVector Top = OrcenGallery::LadderTop();
    const FVector High = bEntry && bDown ? Path.Start : Top;
    const FVector From = GetActorLocation();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenLadder), false, this);
    const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
    auto Blocked = [&](FVector A, FVector B)
    {
        return LadderPathBlocked(GetWorld(),A,B,Shape,Query);
    };
    auto Hold = [&]
    {
        bLadderBlocked = true;
        LadderMotion = 0.f;
    };
    const auto CanStand = [&](FVector At)
    {
        FHitResult Floor;
        return GetWorld()->LineTraceSingleByChannel(Floor,At,At-FVector(0,0,OrcenGallery::GalleryStandOffset+3.),ECC_Camera,Query) &&
            GetCharacterMovement()->IsWalkable(Floor) &&
            FMath::Abs(Floor.Distance-OrcenGallery::GalleryStandOffset)<3. &&
            !GetWorld()->OverlapBlockingTestByChannel(At,FQuat::Identity,ECC_Pawn,Shape,Query);
    };
    const double Peak = Top.Z + OrcenGallery::RailHeight + 12.;
    if (bExit && !LadderExit)
    {
        // A patrol may have walked into either dismount since the grab.
        // Check both parts before committing to the pull over the lip.
        const FVector End = bUp ? High : Low;
        const FVector Corner = bUp ? Above : Path.Approach;
        const bool bClear = !Blocked(From,Corner) && !Blocked(Corner,End) &&
            !GetWorld()->OverlapBlockingTestByChannel(End,FQuat::Identity,ECC_Pawn,Shape,Query);
        if (bUp && (!bClear || bHasContact) && ShouldClearLadder())
        {
            if (bClear)
            {
                // Carry the last stride onto the deck rather than planting
                // on the next climber's dismount to start a windup.
                for (FVector Offset : {FVector(-96,0,0),FVector(0,100,0),FVector(0,-100,0)})
                {
                    const FVector At = Top + Offset;
                    if (!CanStand(At) || Blocked(Top,At)) continue;
                    ClimbPath.Landing = At;
                    break;
                }
            }
            else
            {
                // A body in the narrow gate leaves no room to slip past.
                // Brace on the adjoining rail and clear it at full height.
                for (double Side : {-1.,1.})
                {
                    const FVector At = Top + FVector(-10,Side*116.,0);
                    const FVector Brace(-OrcenGallery::InnerX,OrcenGallery::LadderY+Side*86.,
                        OrcenGallery::DeckZ+OrcenGallery::RailHeight);
                    const FVector Lift(Above.X,Brace.Y,Peak), Across(At.X,At.Y,Peak);
                    if (!CanStand(At) || Blocked(From,Lift) || Blocked(Lift,Across) || Blocked(Across,At))
                        continue;
                    ClimbPath.Edge = Brace;
                    ClimbPath.Landing = At;
                    break;
                }
            }
        }
        if (!bClear && Path.Edge.Z<=OrcenGallery::DeckZ) return Hold();
        LadderExit = bUp ? 1 : -1;
        LadderMotion = float(LadderExit);
    }
    const float Limit = bLadderMounting ? (bUp ? LowerGrip : UpperGrip) :
        bExit ? (bUp ? 1.f : 0.f) : (bUp ? UpperGrip : LowerGrip);
    const float Wanted = LadderPoseAt(LadderTimeAt(LadderPhase,Duration) + LadderMotion*Dt,Duration);
    float U = bUp ? FMath::Min(Wanted,Limit) : FMath::Max(Wanted,Limit);
    FVector Next = FMath::Lerp(Low,Path.Approach,FMath::SmoothStep(0.f,.1f,U));
    Next = FMath::Lerp(Next,Above,VerticalFraction(U));
    Next = FMath::Lerp(Next,High,FMath::SmoothStep(.84f,1.f,U));
    if (LadderExit>0 && !bDown && !Path.Landing.Equals(Top))
    {
        if (Path.Edge.Z>OrcenGallery::DeckZ)
        {
            // A fighter can move onto the chosen landing during the lift.
            // Shift the brace along the coping before crossing or dropping.
            if (LadderPhase<.84f) U=FMath::Min(U,.84f);
            else if (!CanStand(Path.Landing))
            {
                for (double Side : {-1.,1.})
                {
                    const FVector Shift(0,Side*100.,0);
                    const FVector At=Path.Landing+Shift, Over(At.X,At.Y,From.Z);
                    if (!CanStand(At) || Blocked(From,From+Shift) ||
                        Blocked(From+Shift,Over) || Blocked(Over,At)) continue;
                    ClimbPath.Edge += Shift;
                    ClimbPath.Landing = At;
                    break;
                }
            }
            const FVector Lift(Above.X,Path.Edge.Y,Peak), Across(Path.Landing.X,Path.Landing.Y,Peak);
            const FVector Grip = FMath::Lerp(Path.Approach,Above,VerticalFraction(UpperGrip));
            Next = FMath::Lerp(Grip,Lift,FMath::SmoothStep(UpperGrip,.84f,U));
            Next = FMath::Lerp(Next,Across,FMath::SmoothStep(.84f,.92f,U));
            Next = FMath::Lerp(Next,Path.Landing,FMath::Square(FMath::Clamp((U-.92f)/.08f,0.f,1.f)));
            if (LadderPhase>=.84f && FMath::Abs(Next.Y-From.Y)>380.*Dt)
            {
                Next = From + FVector(0,FMath::Sign(Next.Y-From.Y)*380.*Dt,0);
                U = LadderPhase;
            }
        }
        else if (U>.84f && Path.Landing.Y==Top.Y) Next = FMath::Lerp(Above,Path.Landing,FMath::SmoothStep(.84f,1.f,U));
        else if (U>.84f)
        {
            Next = FMath::Lerp(Above,Top,FMath::SmoothStep(.84f,.93f,U));
            Next = FMath::Lerp(Next,Path.Landing,FMath::SmoothStep(.93f,1.f,U));
        }
    }
    if (Blocked(From,Next)) return Hold();
    FHitResult Hit;
    SetActorLocation(Next,true,&Hit);
    if (Hit.bBlockingHit && !Next.Equals(GetActorLocation(),.1)) return Hold();
    LadderPhase = U;
    LadderContact(From,LadderExit && U==Limit ? 0 : bUp ? 1 : -1);
    if (U>=LowerGrip && U<=UpperGrip) bReturningToMount = false;
    const float FromFoot = LadderTimeAt(U,Duration);
    Elapsed = bDown ? Duration-FromFoot : FromFoot;
    if (bLadderMounting)
    {
        const float Turn = FMath::SmoothStep(0.f,.1f,ActionProgress());
        SetActorRotation(FQuat::Slerp(Path.Facing,Path.Forward.Rotation().Quaternion(),Turn));
        if (U==Limit) bLadderMounting = false;
    }
    if (!LadderExit || U!=Limit) return;
    if (!Kind && Axis*LadderExit>0.f)
    {
        HeldExitInput = Intent.GetSafeNormal();
        LadderReleaseSamples = 2;
    }
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    OrcenRecorder::Event(TEXT("ladder_complete"), *this, nullptr, Next.Z);
    SetAction(EOrcenAction::Idle);
}

void AOrcenFighter::AdvanceGalleryMove()
{
    const FOrcenClimb& Path = ClimbPath;
    const double T = ActionProgress();
    const FVector Release = VaultRelease(Path);
    FVector Next = FMath::Lerp(Path.Start, Path.Approach, FMath::SmoothStep(0., .18, T));
    Next.Z = FMath::Lerp(Path.Start.Z, Release.Z, FMath::SmoothStep(.18, .58, T));
    Next = FMath::Lerp(Next, Release, FMath::SmoothStep(.58, 1., T));
    SetActorRotation(FQuat::Slerp(Path.Facing, Path.Forward.Rotation().Quaternion(),
        FMath::SmoothStep(0., .19, T)));
    FHitResult Hit;
    SetActorLocation(Next, true, &Hit);
    if (Hit.bBlockingHit && !Next.Equals(GetActorLocation(), .1))
    {
        SetAction(EOrcenAction::Idle);
        return;
    }
    if (ActionRemaining() > SMALL_NUMBER) return;
    auto* Move = GetCharacterMovement();
    const double Drop = Next.Z - Path.Landing.Z;
    const double Seconds = FMath::Sqrt(-2.*Drop / Move->GetGravityZ());
    Move->SetMovementMode(MOVE_Falling);
    Move->Velocity = Path.Forward * (FVector::Dist2D(Next,Path.Landing)/Seconds);
    OrcenRecorder::Event(TEXT("vault_release"), *this, nullptr, Drop);
    SetAction(EOrcenAction::Idle);
}
