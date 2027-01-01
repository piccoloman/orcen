#include "OrcenFighter.h"
#include "OrcenArena.h"
#include "OrcenHills.h"
#include "OrcenRecorder.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
    constexpr double MinVaultAimedDrop = 80.; // Bound the launch speed toward high surfaces.

    FVector VaultRelease(const FOrcenClimb& Path)
    {
        return Path.Edge + Path.Forward*(OrcenGallery::RailWidth+64.) + FVector(0,0,OrcenGallery::GalleryStandOffset+12.);
    }

    struct FVaultTiming
    {
        double Brace, Lift;
        static constexpr double Cross = .22;

        explicit FVaultTiming(const FOrcenClimb& Path)
            : Brace(FVector::Dist2D(Path.Start,Path.Approach)/480.),
              Lift(FMath::Max(.20,(VaultRelease(Path).Z-Path.Start.Z)/760.))
        {}

        double Total() const { return Brace+Lift+Cross; }
    };
}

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
    if (OrcenHills::Enabled() || !IsAlive() || Action != EOrcenAction::Idle ||
        !Move->IsMovingOnGround() || IsUnderLowCover()) return false;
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
        LadderBlockedTime = 0.f;
        LadderYieldDirection = LadderReservedExit = 0;
        LadderDismountClearance.Reset();
        bReturningToMount = false;
        Priest.bReturningOnLadder = false;
        LadderAttackSign = 0;
        LadderAttackTime = LadderStaggerRemaining = 0.f;
        LadderVictim.Reset();
        LadderReleaseSamples = 0;
    }
    const float Seconds = bLadder ? OrcenGallery::LadderDuration(FMath::Abs(Rise)) : bVault ? float(FVaultTiming(Path).Total()) :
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
        (StepMode!=EOrcenTraversal::Vault && !Path.Landing.Equals(StepLanding,2.)) || !ClearStep(StepGoal)) return Cancel();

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
    constexpr float LowerGrip = .15f;
    using OrcenGallery::LadderUpperGrip;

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

    bool IsVaultRail(const UPrimitiveComponent* Component)
    {
        return Component && Component->ComponentHasTag(TEXT("OrcenVaultRail"));
    }

    bool IsVaultRailSide(const FHitResult& Wall)
    {
        if (!IsVaultRail(Wall.GetComponent()) || Wall.bStartPenetrating || FMath::Abs(Wall.ImpactNormal.Z)>.1)
            return false;
        // Reject the long direction of an individual rail box. Near a
        // joint, a probe can hit the end of a guard instead of its side.
        const auto* Rails = Cast<UInstancedStaticMeshComponent>(Wall.GetComponent());
        FTransform Instance;
        if (!Rails || !Rails->GetStaticMesh() || !Rails->GetInstanceTransform(Wall.Item,Instance,true)) return true;
        const FVector LocalNormal = Instance.InverseTransformVectorNoScale(Wall.ImpactNormal).GetAbs();
        const FVector Extent = Rails->GetStaticMesh()->GetBounds().BoxExtent*Instance.GetScale3D().GetAbs();
        const bool bAcrossX = LocalNormal.X>LocalNormal.Y;
        const double HalfThickness = bAcrossX ? Extent.X : Extent.Y;
        const double HalfLength = bAcrossX ? Extent.Y : Extent.X;
        return HalfThickness <= OrcenGallery::RailWidth && HalfThickness <= HalfLength+1.;
    }
}

bool AOrcenFighter::IsHidingOnLadder() const
{
    return IsOnLadder() && bCrouchedStance && LadderPhase <= LadderUpperGrip &&
        LadderExit <= 0 && !IsLadderAttacking();
}

int32 AOrcenFighter::LadderTravelDirection() const
{
    if (!IsOnLadder()) return 0;
    if (!Kind) return LadderMotion > 0.f ? 1 : LadderMotion < 0.f ? -1 : 0;
    if (LadderYieldDirection) return LadderYieldDirection;
    const int32 Crossing = Traversal() == EOrcenTraversal::LadderDown ? -1 : 1;
    return Priest.bReturningOnLadder ? -Crossing : Crossing;
}

float AOrcenFighter::LadderSecondsToEnd(bool bToTop) const
{
    if (!IsOnLadder()) return 0.f;
    const float FromFoot = LadderTimeAt(LadderPhase,Duration);
    return bToTop ? Duration-FromFoot : FromFoot;
}

bool AOrcenFighter::IsLadderExitReserved(bool bFromTop) const
{
    if (!Kind) return false;
    const int32 Exit = bFromTop ? 1 : -1;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->IsAlive() && It->IsOnLadder() && It->LadderReservedExit == Exit) return true;
    return false;
}

bool AOrcenFighter::CanJoinLadder(bool bFromTop, const AOrcenFighter** Opponent) const
{
    if (Opponent) *Opponent = nullptr;
    if (OrcenHills::Enabled() || IsOnLadder() || IsLadderExitReserved(bFromTop)) return false;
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
        if (IsPriest() && (It->LadderBlocked() || It->IsLadderAttacking())) return false;
    }
    if (IsPriest() && bAllies && (!PriestProtector() || !PriestProtector()->IsOnLadder())) return false;

    // Reserve only the local entry and first grip, regardless of the
    // direction of climbers farther along the ladder.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenLadderEntry),false,this);
    const FVector Base = RungOrigin();
    const FVector Above = Base + FVector(0,0,OrcenGallery::DeckZ+OrcenGallery::LipClearance);
    const FVector Entry = bFromTop ? Above : Base;
    const FCollisionShape Shape = GetCapsuleComponent()->GetCollisionShape();
    // A guard can commit to challenging a visible opponent at either
    // mouth. The moving capsule still stops on contact and fights there.
    if (Player && bHasContact)
    {
        if (Opponent) *Opponent = Player;
        Query.AddIgnoredActor(Player);
    }

    const FVector Grip = FMath::Lerp(Base,Above,VerticalFraction(bFromTop ? LadderUpperGrip : LowerGrip));
    return !GetWorld()->SweepTestByChannel(Entry,Grip,FQuat::Identity,ECC_Pawn,Shape,Query) &&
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
    if (OrcenHills::Enabled()) return false;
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

    if (Kind || bBusy || (!bOnSteps && (!bTop || !Contains(Pos)))) return false;
    const FVector Probe = Pos - FVector(0,0,bOnSteps ? GalleryStandOffset-GetCharacterMovement()->MaxStepHeight-1. : 30.);
    const double BraceDistance = Shape.GetCapsuleRadius()+7.;
    const double Reach = FMath::Max(110.,BraceDistance+StepAllowance());
    const double RiseLimit = StairRailHeight+GetCharacterMovement()->MaxStepHeight;
    const auto VaultShape = FCollisionShape::MakeCapsule(Shape.GetCapsuleRadius()-.25f,Shape.GetCapsuleHalfHeight());
    const auto ClearBrace = [&](FVector Near)
    {
        if (Pos.Equals(Near,.01)) return true;
        if (World->SweepTestByChannel(Pos,Near,FQuat::Identity,ECC_Pawn,VaultShape,Query)) return false;
        const double Tolerance = bOnSteps ? GetCharacterMovement()->MaxStepHeight : 6.;
        const int32 Samples = FMath::CeilToInt(FVector::Dist2D(Pos,Near)/30.);
        for (int32 I=1; I<=Samples; ++I)
        {
            const FVector At = FMath::Lerp(Pos,Near,double(I)/Samples);
            FHitResult Floor;
            if (!World->LineTraceSingleByChannel(Floor,At,At-FVector(0,0,GalleryStandOffset+Tolerance),ECC_Camera,Query) ||
                !GetCharacterMovement()->IsWalkable(Floor) || Floor.Distance<GalleryStandOffset-Tolerance) return false;
        }
        return true;
    };
    // An oblique approach or a seam can miss with the centre ray. Sample
    // nearby directions without crossing a rail the player is travelling
    // along or away from.
    TArray<FVector,TInlineAllocator<7>> Tried;
    for (double Angle : {0., 24., -24., 48., -48., 64., -64.})
    {
        FHitResult RailHit;
        const FVector Heading = Dir.RotateAngleAxis(Angle,FVector::UpVector);
        if (!World->LineTraceSingleByChannel(RailHit,Probe,Probe+Heading*Reach,ECC_Camera,Query) ||
            !IsVaultRailSide(RailHit)) continue;
        const FVector In = -RailHit.ImpactNormal.GetSafeNormal2D();
        const double Alignment = In.Dot(Dir);
        if (Alignment < .35) continue;
        FVector Lip = RailHit.ImpactPoint;
        if (Tried.ContainsByPredicate([&](FVector Other){ return FVector::DistSquared2D(Lip,Other)<FMath::Square(10.); }))
            continue;
        Tried.Add(Lip);
        Lip.Z = DeckZ+RailHeight;
        if (bOnSteps)
        {
            // The body can straddle more than one rise in the coping.
            const FVector Over = Lip+In*(RailWidth*.5);
            FHitResult Cap;
            if (!World->SweepSingleByChannel(Cap,FVector(Over.X,Over.Y,Pos.Z+RiseLimit+3.),
                FVector(Over.X,Over.Y,Pos.Z),FQuat::Identity,ECC_Camera,Shape,Query) ||
                Cap.bStartPenetrating || !IsVaultRail(Cap.GetComponent())) continue;
            Lip.Z = Cap.Location.Z-Shape.GetCapsuleHalfHeight();
            if (Lip.Z > Pos.Z-GalleryStandOffset+RiseLimit) continue;
        }
        FVector Near = Lip - In*FMath::Min((Lip-Pos).Dot(In),BraceDistance);
        Near.Z = Pos.Z;
        FOrcenClimb Plan = {Pos,Near,Lip,FVector::ZeroVector,In,GetActorQuat(),EOrcenTraversal::Vault};
        const FVector Release = VaultRelease(Plan);
        const FVector High(Near.X,Near.Y,Release.Z);
        if (!ClearBrace(Near) || World->SweepTestByChannel(Near,High,FQuat::Identity,ECC_Pawn,VaultShape,Query) ||
            World->SweepTestByChannel(High,Release,FQuat::Identity,ECC_Pawn,Shape,Query)) continue;

        const FVector AimedFall = Alignment < .90 ? FMath::Lerp(In,Dir,.45).GetSafeNormal2D() : In;
        // Estimate the height for the launch velocity. CharacterMovement
        // owns the fall after release, including contact with pawns and props.
        const auto EstimateLanding = [&](double Travel)
        {
            const FVector Above = Release+AimedFall*Travel;
            const FVector Below(Above.X,Above.Y,0.);
            const FVector Deck(Above.X,Above.Y,DeckZ+GalleryStandOffset);
            const double TreadZ = StairHeight(Below);
            double LandingZ = TreadZ+GalleryStandOffset;
            if (TreadZ<=0. && bOnSteps && Contains(Deck)) LandingZ = Deck.Z;
            FHitResult Floor;
            if (World->SweepSingleByChannel(Floor,Above,Below,FQuat::Identity,ECC_Pawn,Shape,Query) &&
                !Floor.bStartPenetrating && !Cast<APawn>(Floor.GetActor()) && GetCharacterMovement()->IsWalkable(Floor))
                LandingZ = Floor.Location.Z + (GalleryStandOffset-Shape.GetCapsuleHalfHeight());
            return FVector(Above.X,Above.Y,FMath::Min(LandingZ,Release.Z-1.));
        };
        Plan.Landing = EstimateLanding(110.);
        if (StairHeight(Plan.Landing)>0.)
        {
            // A stair rail can be taller than the tread directly behind it.
            // Prefer a clean path onto a tread along the same aim, keeping
            // the original launch if no such path is found.
            const auto ClearsTread = [&](const FVector& End)
            {
                const double TreadZ = StairHeight(End);
                if (TreadZ<=0. || Release.Z-End.Z<MinVaultAimedDrop ||
                    FMath::Abs(End.Z-GalleryStandOffset-TreadZ)>GetCharacterMovement()->MaxStepHeight) return false;
                FVector From = Release;
                for (int32 I=1; I<=12; ++I)
                {
                    const double T = I/12.;
                    FVector To = FMath::Lerp(Release,End,T);
                    To.Z = FMath::Lerp(Release.Z,End.Z,T*T);
                    if (World->SweepTestByChannel(From,To,FQuat::Identity,ECC_Pawn,Shape,Query)) return false;
                    From = To;
                }
                return true;
            };
            if (!ClearsTread(Plan.Landing))
            {
                for (double Travel : {172.,65.})
                {
                    const FVector End = EstimateLanding(Travel);
                    if (!ClearsTread(End)) continue;
                    Plan.Landing = End;
                    break;
                }
            }
        }
        Out = Plan;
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
    if (!IsLadderAttacking()) return 0.f;
    return LadderAttackTime / (IsLadderTakedown() ? LadderTakedownDuration : StrikeDuration(Kind));
}

float AOrcenFighter::LadderImpactFraction() const
{
    return IsLadderTakedown() ? TakedownImpactFraction : StrikeImpact(Kind) / StrikeDuration(Kind);
}

bool AOrcenFighter::ShouldClearLadder() const
{
    if (!IsGuard() || IsPriest() || LadderTravelDirection()!=1 ||
        HP <= OrcenTuning().KnifeDamage) return false;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->IsGuard() && It->LadderTravelDirection()==1 &&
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
    LadderTakedownDuration = 0.f;
    if (!Kind && CanAmbush(Target)) GrabForTakedown(Target);
    LadderVictim = Target;
    LadderAttackSign = StrikeDirection(*this,*Target);
    LadderMotion = LadderAttackTime = 0.f;
    OrcenRecorder::Event(IsLadderTakedown() ? TEXT("ladder_takedown") : TEXT("ladder_attack"), *this, Target, LadderAttackSign);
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
    const bool bTakedown = IsLadderTakedown();
    const float Seconds = bTakedown ? LadderTakedownDuration : StrikeDuration(Kind);
    const float Impact = bTakedown ? Seconds*TakedownImpactFraction : StrikeImpact(Kind);
    const float Before = LadderAttackTime;
    LadderAttackTime += Dt;
    if (bTakedown && Before < Impact)
    {
        AOrcenFighter* Target = HeldTarget.Get();
        if (!Target || !Target->IsHeld() || Target->HeldBy.Get()!=this || !CanHitOnLadder(Target) ||
            FVector::Dist2D(GetActorLocation(),Target->GetActorLocation()) > OrcenTuning().StealthReach)
        {
            CancelTakedown();
            return true;
        }
        Target->Elapsed = LadderAttackTime;
        if (LadderAttackTime >= Impact) ResolveTakedown(Target);
    }
    else if (!bTakedown && Before < Impact && LadderAttackTime >= Impact)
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
    if (LadderAttackTime >= Seconds)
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

void AOrcenFighter::ResolveLadderTraffic()
{
    if (!Kind || LadderReservedExit) return;
    TArray<AOrcenFighter*,TInlineAllocator<8>> Climbers;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!It->IsAlive() || !It->IsOnLadder()) continue;
        if (It->LadderReservedExit) return;
        Climbers.Add(*It);
    }
    if (Climbers.Num()<2) return;
    Climbers.Sort([](const AOrcenFighter& A, const AOrcenFighter& B)
    {
        if (A.LadderPhase != B.LadderPhase) return A.LadderPhase < B.LadderPhase;
        return A.GetActorLocation().Z < B.GetActorLocation().Z;
    });
    const int32 Index = Climbers.IndexOfByKey(this);
    const int32 Direction = LadderTravelDirection();
    const int32 Ahead = Index + Direction;
    if (!Climbers.IsValidIndex(Ahead)) return;
    AOrcenFighter* Opposing = Climbers[Ahead];
    if (!Opposing->Kind || Opposing->LadderTravelDirection() != -Direction) return;
    const auto* OwnCapsule = GetCapsuleComponent();
    const auto* OtherCapsule = Opposing->GetCapsuleComponent();
    const double Radius = OwnCapsule->GetScaledCapsuleRadius()+OtherCapsule->GetScaledCapsuleRadius();
    const FVector Gap = Opposing->GetActorLocation()-GetActorLocation();
    if (Gap.SizeSquared2D() >= FMath::Square(Radius)) return;
    // Cylinder lengths plus the rounded ends at the current horizontal
    // offset give the clearance for two actual climbing capsules.
    const double Clearance = OwnCapsule->GetScaledCapsuleHalfHeight()+OtherCapsule->GetScaledCapsuleHalfHeight()-
        Radius+FMath::Sqrt(FMath::Square(Radius)-Gap.SizeSquared2D());
    if (FMath::Abs(Gap.Z) > Clearance + OrcenGallery::RungSpacing) return;

    const int32 Lower = FMath::Min(Index,Ahead), Upper = FMath::Max(Index,Ahead);
    auto ClearTime = [&](int32 Front, int32 Exit)
    {
        double Seconds = 0.;
        const double HandOff = Exit > 0 ? OrcenGallery::LipSeconds : OrcenGallery::FootSeconds;
        for (int32 I = Front; Climbers.IsValidIndex(I); I += Exit)
        {
            const auto* Guard = Climbers[I];
            if (!Guard->Kind) return DBL_MAX;
            // The front takes longest to reverse through the shaft. Each
            // follower behind it must also clear the single-file dismount.
            Seconds = FMath::Max(Seconds,Guard->LadderSecondsToEnd(Exit > 0)+FMath::Abs(I-Front)*HandOff);
        }
        return Seconds;
    };
    const int32 Exit = ClearTime(Lower,-1) <= ClearTime(Upper,1) ? -1 : 1;
    const int32 First = Exit < 0 ? Lower : Upper;
    const int32 OtherFront = Exit < 0 ? Upper : Lower;
    // Drain both lines toward one end. The retreating line commits until
    // dismount, and the advancing line keeps the exit closed to new entry.
    for (int32 I = First; Climbers.IsValidIndex(I) && Climbers[I]->Kind; I += Exit)
    {
        auto* Guard = Climbers[I];
        Guard->LadderYieldDirection = Guard->LadderReservedExit = Exit;
        OrcenRecorder::Event(TEXT("ladder_yield"), *Guard, Climbers[OtherFront], Exit);
    }
    for (int32 I = OtherFront; Climbers.IsValidIndex(I) && Climbers[I]->Kind; I -= Exit)
        Climbers[I]->LadderReservedExit = Exit;
}

void AOrcenFighter::AdvanceLadder(float Dt)
{
    if (LadderDismountClearance)
    {
        const FVector Pos = GetActorLocation(), Goal = *LadderDismountClearance;
        const FVector Next = FMath::VInterpConstantTo(Pos,Goal,Dt,OrcenGallery::LadderApproachSpeed);
        Face(Goal-Pos,Dt);
        FHitResult Hit;
        SetActorLocation(Next,true,&Hit);
        if (Hit.bBlockingHit || Next.Equals(Goal,.1)) FinishLadderClimb();
        return;
    }
    if (AdvanceLadderFight(Dt)) return;
    const FOrcenClimb& Path = ClimbPath;
    const bool bDown = Path.Mode == EOrcenTraversal::LadderDown;
    const float MountSign = bDown ? -1.f : 1.f;
    // If the protector doubles back into our exit, give them the ladder.
    // Use the same swept reversal as the player, including mid-dismount.
    ResolveLadderTraffic();
    if (IsPriest() && bLadderBlocked && !LadderReservedExit && !Priest.bReturningOnLadder)
    {
        bool bFollower = false;
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
            if (It->Kind && It->IsOnLadder() && (LadderPhase - It->LadderPhase)*MountSign > 0.f)
                bFollower = true;
        if (!bFollower) Priest.bReturningOnLadder = true;
    }
    const FVector2D Intent = Kind ? FVector2D(0., LadderTravelDirection()) :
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
    const bool bCanReverse = bLadderBlocked || LadderYieldDirection != 0;
    if (bCanReverse && Axis*LadderExit<0.f) LadderExit = 0;
    if (bCanReverse && bLadderMounting && Axis*MountSign<0.f)
    {
        bLadderMounting = false;
        bReturningToMount = true;
        LadderExit = bDown ? 1 : -1;
        LadderReleaseSamples = 0;
    }
    bLadderBlocked = false;
    LadderMotion = bLadderMounting ? MountSign : LadderExit ? float(LadderExit) :
        LadderReleaseSamples ? 0.f : Axis;
    if (LadderMotion == 0.f)
    {
        LadderBlockedTime = 0.f;
        return;
    }
    const bool bUp = LadderMotion>0.f;
    const bool bExit = !bLadderMounting && (bUp ? LadderPhase>=LadderUpperGrip : LadderPhase<=LowerGrip);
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
        LadderBlockedTime += Dt;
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
    const float Limit = bLadderMounting ? (bUp ? LowerGrip : LadderUpperGrip) :
        bExit ? (bUp ? 1.f : 0.f) : (bUp ? LadderUpperGrip : LowerGrip);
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
            const FVector Grip = FMath::Lerp(Path.Approach,Above,VerticalFraction(LadderUpperGrip));
            Next = FMath::Lerp(Grip,Lift,FMath::SmoothStep(LadderUpperGrip,.84f,U));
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
    LadderBlockedTime = 0.f;
    LadderPhase = U;
    LadderContact(From,LadderExit && U==Limit ? 0 : bUp ? 1 : -1);
    if (U>=LowerGrip && U<=LadderUpperGrip) bReturningToMount = false;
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
    if (LadderReservedExit && Kind)
    {
        const FVector Away = bUp ? -FVector::ForwardVector : FVector::ForwardVector;
        const double Space = 2. * GetCapsuleComponent()->GetScaledCapsuleRadius() + 20.;
        for (const FVector& Direction : {Away,FVector::RightVector,-FVector::RightVector})
        {
            const FVector At = Next + Direction * Space;
            if (!ClearStep(At)) continue;
            LadderDismountClearance = At;
            return;
        }
    }
    FinishLadderClimb();
}

void AOrcenFighter::FinishLadderClimb()
{
    LadderDismountClearance.Reset();
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    OrcenRecorder::Event(TEXT("ladder_complete"), *this, nullptr, GetActorLocation().Z);
    SetAction(EOrcenAction::Idle);
}

void AOrcenFighter::AdvanceGalleryMove()
{
    const FOrcenClimb& Path = ClimbPath;
    const auto* Move = GetCharacterMovement();
    const FVector Release = VaultRelease(Path);
    const FVaultTiming Timing(Path);
    const double Time = ActionProgress()*Timing.Total();
    const double Drop = Release.Z-Path.Landing.Z;
    const double Seconds = FMath::Sqrt(2.*FMath::Max(Drop,MinVaultAimedDrop)/-Move->GetGravityZ());
    const FVector Drift = (Path.Landing-Release).GetSafeNormal2D() * (FVector::Dist2D(Release,Path.Landing)/Seconds);
    const double Brace = Timing.Brace>.001 ? FMath::SmoothStep(0.,Timing.Brace,Time) : 1.;
    const double Lift = FMath::SmoothStep(Timing.Brace,Timing.Brace+Timing.Lift,Time);
    const double Cross = FMath::Clamp((Time-Timing.Brace-Timing.Lift)/Timing.Cross,0.,1.);
    const double Run = FVector::Dist2D(Path.Approach,Release);
    // Give the pull-over a nonzero exit tangent, so it carries into the
    // fall instead of stopping at the instant the capsule is released.
    const double Tangent = FMath::Clamp(Drift.Dot(Path.Forward)*Timing.Cross/Run,0.,1.);
    FVector Next = FMath::Lerp(Path.Start,Path.Approach,Brace);
    Next.Z = FMath::Lerp(Path.Start.Z,Release.Z,Lift);
    Next = FMath::Lerp(Next,Release,Cross*Cross*((3.-Tangent)+(Tangent-2.)*Cross));
    SetActorRotation(FQuat::Slerp(Path.Facing, Path.Forward.Rotation().Quaternion(),
        FMath::SmoothStep(0.,FMath::Max(.10,Timing.Brace),Time)));
    FHitResult Hit;
    SetActorLocation(Next, true, &Hit);
    if (Hit.bBlockingHit && !Next.Equals(GetActorLocation(), .1))
    {
        SetAction(EOrcenAction::Idle);
        return;
    }
    if (ActionRemaining() > SMALL_NUMBER) return;
    GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    GetCharacterMovement()->Velocity = Drift;
    OrcenRecorder::Event(TEXT("vault_release"), *this, nullptr, Drop);
    SetAction(EOrcenAction::Idle);
}
