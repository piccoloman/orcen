#include "OrcenFighter.h"
#include "OrcenGameMode.h"
#include "OrcenArena.h"
#include "OrcenHideBox.h"
#include "OrcenHills.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVision.h"
#include "OrcenVisuals.h"
#include "Components/SkeletalMeshComponent.h"

#include "Algo/AllOf.h"
#include "Camera/CameraComponent.h"
#include "Camera/CameraTypes.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/InputComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"
#include "UObject/ConstructorHelpers.h"

namespace OrcenGallery
{
    constexpr double LadderLookDistance = 225.;
    constexpr double LadderHeadHeight = 72.; // Upright head, lowered by the rung pose.
}

namespace OrcenCombat
{
    constexpr float GuardTurnRate = 320.f;
    constexpr double BoltRadius = 12.;
    constexpr float BoltLifetime = 2.2f;
    // Trace the whole launch, including the short reach from the caster's
    // hand. Stop at the selected intercept rather than the full bolt lifetime.
    enum class ELane { Clear, Ally, Scenery };
    ELane BoltLane(const AOrcenFighter& Caster, const AOrcenFighter* Player,
        const FVector& Hand, const FVector& Launch, const FVector& End)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenBoltLane),false,&Caster);
        Query.AddIgnoredActor(Player);
        const auto Shape = FCollisionShape::MakeSphere(BoltRadius);
        FHitResult Hit;
        if (!Caster.GetWorld()->SweepSingleByChannel(Hit,Hand,Launch,FQuat::Identity,ECC_Visibility,Shape,Query) &&
            !Caster.GetWorld()->SweepSingleByChannel(Hit,Launch,End,FQuat::Identity,ECC_Visibility,Shape,Query))
            return ELane::Clear;
        const auto* Guard = Cast<AOrcenFighter>(Hit.GetActor());
        return Guard && Guard->Kind && Guard->IsAlive() ? ELane::Ally : ELane::Scenery;
    }
    bool WithinArc(FVector Forward, FVector Displacement, float HalfAngle)
    {
        return FVector::DotProduct(Forward, Displacement.GetSafeNormal2D()) >= FMath::Cos(FMath::DegreesToRadians(HalfAngle));
    }

    float HealthFor(int32 Kind)
    {
        return FMath::Max(1.f, Kind ? OrcenTuning().Enemies[Kind - 1].Health : OrcenTuning().PlayerHealth);
    }

    float StaminaCapacity()
    {
        return FMath::Max(1.f, OrcenTuning().MaxStamina);
    }
}

AOrcenFighter::AOrcenFighter()
{
    PrimaryActorTick.bCanEverTick = true;
    CreateDefaultSubobject<UOrcenVisuals>(TEXT("Visuals"));
    bUseControllerRotationYaw = false;
    AutoPossessAI = EAutoPossessAI::Disabled;
    GetCapsuleComponent()->InitCapsuleSize(39.f, 96.f);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    UCharacterMovementComponent* Move = GetCharacterMovement();
    Move->bRunPhysicsWithNoController = true;
    Move->BrakingDecelerationWalking = 3600.f;
    Move->MaxAcceleration = 4400.f;
    // Only step-offs use ballistic motion. Traversal is contextual.
    Move->GravityScale = 1750.f / 980.f;
    JumpMaxCount = 0;
    Move->AirControl = .38f;
    Move->AirControlBoostMultiplier = 1.f;
    Move->bOrientRotationToMovement = false;

    Boom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
    Boom->SetupAttachment(RootComponent);
    Boom->TargetArmLength = 350.f;
    Boom->TargetOffset = FVector(0, 0, 48);
    Boom->SocketOffset = FVector(0, 34, 0);
    Boom->bUsePawnControlRotation = true;
    Boom->bDoCollisionTest = false; // CalcCamera resolves the complete view path.
    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
    Camera->SetupAttachment(Boom, USpringArmComponent::SocketName);

    Orb = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SunBolt"));
    Orb->SetupAttachment(RootComponent);
    Orb->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Orb->SetCastShadow(false);
    Orb->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterial> Glow(TEXT("/Engine/EngineDebugMaterials/LevelColorationUnlitMaterial.LevelColorationUnlitMaterial"));
    Orb->SetStaticMesh(Sphere.Object);
    Orb->SetMaterial(0, Glow.Object);
    Halo = CreateDefaultSubobject<UPointLightComponent>(TEXT("SunLight"));
    Halo->SetupAttachment(Orb);
    Halo->SetVisibility(false);
    Halo->SetCastShadows(false);
}

void AOrcenFighter::BeginPlay()
{
    Super::BeginPlay();
    HP = MaxHP = OrcenCombat::HealthFor(Kind);
    Stamina = MaxStamina = OrcenCombat::StaminaCapacity();
}

void AOrcenFighter::InitializeEnemy(int32 EnemyKind, FVector PatrolOffset)
{
    switch (EnemyKind)
    {
    case 6: Bystander = EOrcenBystander::Criminal; break;
    case 7: Bystander = EOrcenBystander::Witness; break;
    case 8: Bystander = EOrcenBystander::Collaborator; break;
    case 9: Bystander = EOrcenBystander::SuspiciousCollaborator; break;
    default: Bystander = EOrcenBystander::None; break;
    }
    Kind = IsBystander() ? 1 : FMath::Clamp(EnemyKind, 1, 5);
    Stamina = MaxStamina = OrcenCombat::StaminaCapacity();
    bExhausted = bSprinting = false;
    bRunningToBell = bHeardBell = false;
    BellPullProgress = 0.f;
    RecognitionMultiplier = 1.f;
    BystanderState = {};
    BystanderReportTime = -1.;
    bBystanderReportDelivered = false;
    if (auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>()) Game->RegisterEnemy(*this);
    Awareness = 0.f;
    bRecognizedPlayer = false;
    bKnowsPlayerThreat = false;
    ThreatAwarenessLeft = 0.f;
    RecentThreatSound.Reset();
    bSurvivedTakedown = false;
    Glimpse = {};
    HeardLadderCue = 0;
    SeenBodies.Reset();
    HP = MaxHP = OrcenCombat::HealthFor(Kind);
    Home = GetActorLocation();
    PatrolEnd = Home + PatrolOffset;
    if (OrcenHills::Enabled())
    {
        Home.Z = OrcenHills::Height(Home)+OrcenGallery::GalleryStandOffset;
        PatrolEnd.Z = OrcenHills::Height(PatrolEnd)+OrcenGallery::GalleryStandOffset;
    }
    HomeFacing = GetActorRotation();
    LastKnown = ApproachPoint = Home;
    if (IsPriest())
    {
        Priest = {};
        Priest.Goal = Home;
    }
    ActivePassage = 0;
    RouteRefresh = 0.f;
    Camera->Deactivate();
    Boom->SetComponentTickEnabled(false);
    if (Kind == 4)
    {
        Orb->SetVectorParameterValueOnMaterials(TEXT("Color"), FVector(16.f, 6.f, .4f));
        Halo->SetLightColor(FLinearColor(1.f, .45f, .045f));
        Halo->SetAttenuationRadius(320.f);
        Halo->SetIntensity(4200.f);
    }
}

void AOrcenFighter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    Input->BindKey(EKeys::Gamepad_FaceButton_Left, IE_Pressed, this, &AOrcenFighter::ToggleCrouch);
    Input->BindKey(EKeys::LeftControl, IE_Pressed, this, &AOrcenFighter::ToggleCrouch);
    Input->BindKey(EKeys::C, IE_Pressed, this, &AOrcenFighter::ToggleCrouch);
    Input->BindKey(EKeys::Gamepad_RightShoulder, IE_Pressed, this, &AOrcenFighter::Attack);
    Input->BindKey(EKeys::LeftMouseButton, IE_Pressed, this, &AOrcenFighter::Attack);
    Input->BindKey(EKeys::LeftAlt, IE_Pressed, this, &AOrcenFighter::Roll);
    Input->BindKey(EKeys::ThumbMouseButton, IE_Pressed, this, &AOrcenFighter::Roll);
    Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &AOrcenFighter::BeginClimb);
    Input->BindKey(EKeys::Gamepad_FaceButton_Bottom, IE_Pressed, this, &AOrcenFighter::BeginClimb);
}

bool AOrcenFighter::IsAirborne() const
{
    return GetCharacterMovement()->IsFalling();
}

void AOrcenFighter::Landed(const FHitResult& Hit)
{
    Super::Landed(Hit);
    if (!IsAlive())
    {
        GetCharacterMovement()->DisableMovement();
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    if (GetVelocity().Z < -100.)
        OrcenRecorder::Event(TEXT("land"),*this,nullptr,-GetVelocity().Z);
}

float AOrcenFighter::GuardFacingRate() const
{
    // Free pursuit can turn faster. Casting, swinging and recoiling
    // retain their original tracking limits even with sight of the player.
    return Action == EOrcenAction::Idle && (bAlerted || bHasContact)
        ? OrcenTuning().CombatTurnRate : OrcenCombat::GuardTurnRate;
}

void AOrcenFighter::Face(FVector Direction, float Dt)
{
    if (Direction.IsNearlyZero()) return;
    const FRotator Goal(0, Direction.Rotation().Yaw, 0);
    SetActorRotation(Dt > 0.f ? FMath::RInterpConstantTo(GetActorRotation(), Goal, Dt, Kind ? GuardFacingRate() : 850.f) : Goal);
}

namespace OrcenCombat
{
    // Point just below the crown of the upright movement clips. Walking
    // lowers the head, and the sprint pose leans further into the stride.
    double StandingCrown(const AOrcenFighter& Player)
    {
        const double Speed = Player.GetVelocity().Size2D();
        const double Walk = FMath::Lerp(78.,71.,FMath::Clamp(Speed/100.,0.,1.));
        return Player.bSprinting ? 63. : FMath::Lerp(Walk,67.,FMath::Clamp((Speed-240.)/165.,0.,1.));
    }

    double EyeHeight(const AOrcenFighter& Fighter)
    {
        return Fighter.bCrouchedStance && !Fighter.IsClimbing() ? OrcenCover::CrouchedEyeOffset : 50.;
    }

    double CastingHeight(const AOrcenFighter& Fighter)
    {
        return Fighter.bCrouchedStance ? 0. : 50.;
    }

    // Sample the same blended pose for sight, aim and impacts. The player
    // leans forward and rises while moving, even at full crouch.
    struct FLowPose
    {
        FVector Chest, Head;
        static constexpr double SkullRadius = 11.;

        bool Read(const AOrcenFighter& Fighter)
        {
            if (Fighter.IsUsingHideBox() || Fighter.IsClimbing() || Fighter.Action == EOrcenAction::Roll) return false;
            const auto* Visuals = Fighter.FindComponentByClass<UOrcenVisuals>();
            return Visuals && Visuals->LowPose(Chest,Head);
        }

        bool Intercepts(const AOrcenFighter& Player, FVector Start, FVector End) const
        {
            if (FMath::PointDistToSegmentSquared(Head,Start,End) <= FMath::Square(SkullRadius+BoltRadius))
                return true;
            // From the shins to the shoulders. Leave the full-size root
            // capsule in place for stepping, floor contact and other pawns.
            constexpr double Width = 30.;
            const FVector Base = Player.GetActorLocation() -
                FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-Width);
            FVector OnPath, OnBody;
            FMath::SegmentDistToSegmentSafe(Start,End,Base,Chest-FVector(0,0,14.),OnPath,OnBody);
            return FVector::DistSquared(OnPath,OnBody) <= FMath::Square(Width+BoltRadius);
        }
    };
}

bool AOrcenFighter::HasSight(const AOrcenFighter* Other, bool bWitness, bool* HeadOnly) const
{
    if (HeadOnly) *HeadOnly = false;
    if (Other->ConcealedFrom(this)) return false;
    // Looking down depends on proximity to the opening, regardless of
    // which rung the player occupies. Apply the same view to a kill victim.
    const bool bOverLip = Kind && (!Other->Kind || bWitness) && Other->IsOnLadder() && !IsOnLadder() &&
        GetActorLocation().Z >= OrcenGallery::DeckZ && Other->GetActorLocation().X > -OrcenGallery::InnerX;
    const bool bLookDown = bOverLip && FVector::DistSquared2D(GetActorLocation(),Other->ClimbPath.Approach) <=
        FMath::Square(OrcenGallery::LadderLookDistance);
    if (bOverLip && !bLookDown)
    {
        if (Other->IsHidingOnLadder() ||
            Other->GetActorLocation().Z + OrcenGallery::LadderHeadHeight <= OrcenGallery::DeckZ) return false;
    }
    FCollisionQueryParams Params(SCENE_QUERY_STAT(OrcenVision), false, this);
    // The large movement capsules should not conceal a player from other guards.
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It) Params.AddIgnoredActor(*It);
    FVector Eye = GetActorLocation() + FVector(0,0,OrcenCombat::EyeHeight(*this));
    if (bLookDown)
    {
        // A direct ray to the lowest rungs cuts into the deck. Check both
        // the way to the open lip and the view down from just past its edge.
        const FVector Lip = Other->ClimbPath.Edge + FVector(1,0,60);
        if (GetWorld()->LineTraceTestByChannel(Eye,Lip,ECC_Visibility,Params)) return false;
        Eye = Lip;
    }
    OrcenCombat::FLowPose Pose;
    if (Pose.Read(*Other))
    {
        if (!GetWorld()->LineTraceTestByChannel(Eye,Pose.Chest,ECC_Visibility,Params)) return true;
        const FVector Crown = Pose.Head + FVector(0,0,Pose.SkullRadius-1.);
        if (GetWorld()->LineTraceTestByChannel(Eye,Crown,ECC_Visibility,Params)) return false;
        if (HeadOnly) *HeadOnly = true;
        return true;
    }
    const bool bAbove = Other->GetActorLocation().Z - GetActorLocation().Z > 180.;
    double Sample = bAbove ? 58. : 32.;
    if (bOverLip && !bLookDown)
    {
        // Trace to the exposed head, then return to the ordinary sample
        // as they pull onto the deck. The rail still blocks this ray.
        const double Pull = FMath::SmoothStep(.68f, .84f, Other->LadderProgress());
        Sample = FMath::Lerp(OrcenGallery::LadderHeadHeight, Sample, Pull);
    }
    const FVector Target = Other->GetActorLocation();
    if (!GetWorld()->LineTraceTestByChannel(Eye,Target+FVector(0,0,Sample),ECC_Visibility,Params)) return true;
    // Cover high enough for a moving crouch may hide a standing torso
    // while leaving the head visible. Keep the steep gallery angles separate.
    if (!Kind || Other->Kind || Other->Action!=EOrcenAction::Idle || !Other->GetCharacterMovement()->IsMovingOnGround() ||
        FMath::Abs(Target.Z - GetActorLocation().Z) > 180.) return false;
    const FVector Crown = Target+FVector(0,0,OrcenCombat::StandingCrown(*Other));
    if (GetWorld()->LineTraceTestByChannel(Eye,Crown,ECC_Visibility,Params)) return false;
    if (HeadOnly) *HeadOnly = true;
    return true;
}

void AOrcenFighter::BeginRollSprint()
{
    if (Action != EOrcenAction::Idle || IsAirborne() || RollSprintStart >= 0.) return;
    RollSprintStart = GetWorld()->GetRealTimeSeconds();
    TapDirection = MoveDirection;
}

void AOrcenFighter::ReleaseRollSprint()
{
    if (RollSprintStart < 0.) return;
    // A long hold is never a tap, even if a wall or low stamina prevented sprinting.
    const bool bTap = GetWorld()->GetRealTimeSeconds() - RollSprintStart < SprintHoldSeconds;
    CancelRollSprint();
    if (bTap) RollWithFallback(TapDirection);
}

void AOrcenFighter::ToggleCrouch()
{
    if (!IsOnLadder() && (Action != EOrcenAction::Idle || IsAirborne())) return;
    SetCrouchedStance(!bCrouchedStance);
}

bool AOrcenFighter::IsUnderLowCover() const
{
    if (!bCrouchedStance || !IsAlive() || !GetCharacterMovement()->IsMovingOnGround()) return false;
    return GetWorld()->OverlapAnyTestByObjectType(GetActorLocation(), GetActorQuat(),
        FCollisionObjectQueryParams(OrcenCover::LowRoof), GetCapsuleComponent()->GetCollisionShape(),
        FCollisionQueryParams(SCENE_QUERY_STAT(OrcenStandClearance), false, this));
}

void AOrcenFighter::SetCrouchedStance(bool bCrouched)
{
    if (!bCrouched && IsUnderLowCover()) return;
    if (bCrouched && !bCrouchedStance) SilenceLadder();
    bCrouchedStance = bCrouched;
    UpdateLowCoverCollision();
}

void AOrcenFighter::UpdateLowCoverCollision()
{
    auto* Capsule = GetCapsuleComponent();
    const auto* Move = GetCharacterMovement();
    ECollisionResponse Response = ECR_Block;
    if (GetWorld() && bCrouchedStance && IsAlive() && Move->IsMovingOnGround() &&
        (Action == EOrcenAction::Idle || Action == EOrcenAction::Stagger || Action == EOrcenAction::Windup ||
         Action == EOrcenAction::Strike || Action == EOrcenAction::Recovery || IsLowTakedown()))
    {
        // The root capsule stays at standing height so ground contact, the
        // animation origin and pawn collisions retain their existing offsets.
        const FVector Pos = GetActorLocation();
        const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
        const double Feet = Pos.Z - HalfHeight;
        // Look far enough ahead to include the next movement update, and low
        // enough to keep these same roof surfaces solid when approached from above.
        const double CrouchSpeed = FMath::Max3(double(OrcenTuning().CrouchSpeed),
            double(OrcenTuning().CrouchSprintSpeed), Move->Velocity.Size2D());
        const double Speed = IsLowTakedown() ? FMath::Max(CrouchSpeed, 330.) : CrouchSpeed;
        const double Reach = Capsule->GetScaledCapsuleRadius() + Speed * Move->MaxSimulationTimeStep *
            Move->MaxSimulationIterations;
        const double Bottom = Feet - Move->MaxStepHeight;
        const double Top = Pos.Z + HalfHeight + Move->MaxStepHeight;
        const FVector Probe(Pos.X, Pos.Y, (Bottom + Top) * .5);
        TArray<FOverlapResult> Nearby;
        GetWorld()->OverlapMultiByObjectType(Nearby, Probe, FQuat::Identity,
            FCollisionObjectQueryParams(OrcenCover::LowRoof),
            FCollisionShape::MakeBox(FVector(Reach, Reach, (Top - Bottom) * .5)),
            FCollisionQueryParams(SCENE_QUERY_STAT(OrcenCrouchClearance), false, this));

        const double Crown = Feet + OrcenCover::CrouchedClearance * Capsule->GetShapeScale();
        if (!Nearby.IsEmpty() && Algo::AllOf(Nearby, [Crown](const FOverlapResult& Hit)
        {
            const auto* Roof = Hit.GetComponent();
            return Roof && Roof->Bounds.Origin.Z - Roof->Bounds.BoxExtent.Z >= Crown;
        })) Response = ECR_Ignore;
    }
    if (Capsule->GetCollisionResponseToChannel(OrcenCover::LowRoof) != Response)
        Capsule->SetCollisionResponseToChannel(OrcenCover::LowRoof, Response);
}

void AOrcenFighter::OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(PreviousMode, PreviousCustomMode);
    UpdateLowCoverCollision();
}

FVector2D AOrcenFighter::MovementAxes(APlayerController* PC)
{
    if (!PC) return FVector2D::ZeroVector;
    const double Forward = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftY) + PC->IsInputKeyDown(EKeys::W) - PC->IsInputKeyDown(EKeys::S);
    const double Right = PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftX) + PC->IsInputKeyDown(EKeys::D) - PC->IsInputKeyDown(EKeys::A);
    return {Right,Forward};
}

FVector AOrcenFighter::ReadMovement(APlayerController* PC) const
{
    const FRotationMatrix Axes(FRotator(0, PC->GetControlRotation().Yaw, 0));
    const FVector2D Intent = MovementAxes(PC);
    const FVector Input = Axes.GetUnitAxis(EAxis::X) * Intent.Y + Axes.GetUnitAxis(EAxis::Y) * Intent.X;
    return Input.SizeSquared2D() < .01 ? FVector::ZeroVector : Input.GetClampedToMaxSize(1.);
}

float AOrcenFighter::ScaledStamina() const
{
    const float Capacity = OrcenCombat::StaminaCapacity();
    if (Capacity == MaxStamina) return Stamina;
    return Capacity * FMath::Clamp(Stamina / FMath::Max(1.f, MaxStamina), 0.f, 1.f);
}

void AOrcenFighter::SyncStaminaCapacity()
{
    // Input can arrive before the first movement tick after a live menu edit.
    Stamina = ScaledStamina();
    MaxStamina = OrcenCombat::StaminaCapacity();
}

float AOrcenFighter::RollCost() const
{
    return FMath::Clamp(OrcenTuning().RollStaminaCost, 0.f, OrcenCombat::StaminaCapacity());
}

bool AOrcenFighter::CanAffordRoll() const
{
    return ScaledStamina() + UE_KINDA_SMALL_NUMBER >= RollCost();
}

float AOrcenFighter::ParryCost() const
{
    return FMath::Clamp(OrcenTuning().ParryStaminaCost, 0.f, OrcenCombat::StaminaCapacity());
}

bool AOrcenFighter::CanAffordParry() const
{
    return ScaledStamina() + UE_KINDA_SMALL_NUMBER >= ParryCost();
}

void AOrcenFighter::SpendStamina(float Amount)
{
    if (Amount <= 0.f) return;
    Stamina = FMath::Max(0.f, Stamina - Amount);
    if (Stamina <= UE_KINDA_SMALL_NUMBER)
    {
        Stamina = 0.f;
        bSprinting = false;
        CancelRollSprint();
        if (!bExhausted)
        {
            bExhausted = true;
            OrcenRecorder::Event(TEXT("exhausted"), *this);
        }
    }
}

void AOrcenFighter::UpdateSprint(float Dt, bool bRequested)
{
    const FOrcenTuning& T = OrcenTuning();
    SyncStaminaCapacity();
    RollDeniedTime = FMath::Max(0.f, RollDeniedTime - Dt);
    ParryDeniedTime = FMath::Max(0.f, ParryDeniedTime - Dt);
    const bool bPauseStamina = Action == EOrcenAction::Roll || IsClimbing() || IsApproaching() ||
        Action == EOrcenAction::Parry || bParryRecovery || bSprintKnife;
    bSprinting = bRequested && !bExhausted && !bPauseStamina;
    if (bPauseStamina) return;
    if (bSprinting) SpendStamina(T.SprintDrain * Dt);
    else
    {
        Stamina = FMath::Min(MaxStamina, Stamina + T.StaminaRecovery * Dt);
        if (bExhausted && Stamina >= MaxStamina * T.SprintRestartPercent * .01f)
        {
            bExhausted = false;
            OrcenRecorder::Event(TEXT("sprint_ready"), *this);
        }
    }
}

void AOrcenFighter::UpdateAIStamina(float Dt)
{
    // Sample actual ground travel. Requesting a fast route while stuck
    // behind another pawn or waiting at a landing costs nothing.
    const bool bRunning = GetCharacterMovement()->IsMovingOnGround() &&
        GetVelocity().Size2D() > OrcenTuning().WalkSpeed + UE_KINDA_SMALL_NUMBER;
    UpdateSprint(Dt,bRunning);
}

float AOrcenFighter::GroundSpeed(float Speed) const
{
    if (!bExhausted || !GetCharacterMovement()->IsMovingOnGround()) return Speed;
    const auto& T = OrcenTuning();
    return FMath::Min(Speed,T.WalkSpeed) * (1.f - .01f * T.ExhaustedSlowdownPercent);
}

void AOrcenFighter::CalcCamera(float Dt, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(Dt,OutResult);
    if (!IsPlayerControlled() || !IsLocallyControlled())
    {
        CameraFollow = {};
        return;
    }

    UWorld* World = GetWorld();
    auto* Visuals = FindComponentByClass<UOrcenVisuals>();
    const FVector Pawn = GetActorLocation();
    const auto* Capsule = GetCapsuleComponent();
    const double Time = World->GetTimeSeconds();
    const double Step = FMath::Clamp(double(Dt),0.,.05);
    const bool bReset = CameraFollow.Time < 0. || Time-CameraFollow.Time > .25 ||
        FVector::DistSquared(Pawn,CameraFollow.Pawn) > FMath::Square(4.*Capsule->GetScaledCapsuleRadius());
    if (bReset) CameraFollow = {};

    const FRotator Aim = Boom->GetTargetRotation();
    OutResult.Rotation = (Aim.Quaternion()*Camera->GetRelativeRotation().Quaternion()).Rotator();
    const FVector NominalPivot = Boom->GetComponentLocation()+Boom->TargetOffset;
    const FVector Arm = Aim.RotateVector(FVector(-Boom->TargetArmLength,0.,0.)+Boom->SocketOffset);
    const double ProbeRadius = FMath::Max(1.f,Boom->ProbeSize-.5f);
    const auto Probe = FCollisionShape::MakeSphere(ProbeRadius);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenCameraFollow),false,this);
    const auto Trace = [&](FVector From, FVector To, FHitResult& Hit)
    {
        return World->SweepSingleByChannel(Hit,From,To,FQuat::Identity,Boom->ProbeChannel,Probe,Query);
    };
    const auto StopBefore = [](FVector From, FVector To, const FHitResult& Hit)
    {
        const double Fraction = FMath::Max(0.,double(Hit.Time)-.75/FMath::Max(1.,FVector::Dist(From,To)));
        return FMath::Lerp(From,To,Fraction);
    };
    const auto Clear = [&](FVector Eye)
    {
        return !World->OverlapBlockingTestByChannel(Eye,FQuat::Identity,Boom->ProbeChannel,Probe,Query);
    };
    const auto SafeEnd = [&](FVector From, FVector To, FHitResult& Hit)
    {
        return Trace(From,To,Hit) ? StopBefore(From,To,Hit) : To;
    };

    FVector Pivot = NominalPivot;
    const bool bLowRoof = CoverCameraRoof.IsSet() && LowCoverBlend > 0.f;
    const FBox Roof = bLowRoof ? CoverCameraRoof->ExpandBy(FVector(ProbeRadius+2.,ProbeRadius+2.,0.)) : FBox(ForceInit);
    const double Ceiling = Roof.Min.Z-ProbeRadius-2.;
    if (bLowRoof && Roof.IsInsideOrOnXY(Pivot) && Pivot.Z < Roof.Max.Z+ProbeRadius)
        Pivot.Z = FMath::Min(Pivot.Z,Ceiling);
    FHitResult Obstruction;
    // The capsule center is the first fallback if the raised boom pivot
    // enters a lintel, the wall behind a ladder, or an overhang during a fall.
    if (Clear(Pawn))
        Pivot = SafeEnd(Pawn,Pivot,Obstruction);
    else if (!Clear(Pivot) && !bReset && Clear(CameraFollow.Pivot))
        Pivot = CameraFollow.Pivot;

    const auto ReachAt = [&](double Shoulder, FHitResult& Hit)
    {
        FVector Offset = FQuat(FVector::UpVector,FMath::DegreesToRadians(Shoulder)).RotateVector(Arm);
        if (bLowRoof && Offset.Z > 0. && Pivot.Z <= Ceiling)
        {
            // Keep the lens below the canopy until the arm reaches an opening.
            double Enter = 0., Exit = 1.;
            for (int32 Axis = 0; Axis < 2; ++Axis)
            {
                if (FMath::IsNearlyZero(Offset[Axis]))
                {
                    if (Pivot[Axis] < Roof.Min[Axis] || Pivot[Axis] > Roof.Max[Axis]) Exit = 0.;
                    continue;
                }
                const double A = (Roof.Min[Axis]-Pivot[Axis])/Offset[Axis];
                const double B = (Roof.Max[Axis]-Pivot[Axis])/Offset[Axis];
                Enter = FMath::Max(Enter,FMath::Min(A,B));
                Exit = FMath::Min(Exit,FMath::Max(A,B));
            }
            if (Enter <= Exit && Exit > UE_SMALL_NUMBER)
                Offset.Z = FMath::Min(Offset.Z,(Ceiling-Pivot.Z)/Exit);
        }
        return SafeEnd(Pivot,Pivot+Offset,Hit);
    };
    FHitResult NominalHit;
    const FVector Center = ReachAt(0.,NominalHit);
    if (NominalHit.bBlockingHit) Obstruction = NominalHit;
    const double CenterReach = FVector::Dist2D(Pivot,Center);
    const double MaxShoulder = FMath::Clamp(OutResult.FOV*.5-10.,0.,24.);
    const bool bRoomForShoulder = !bLowRoof ||
        FMath::Max(Roof.GetSize().X,Roof.GetSize().Y) < 7.*Capsule->GetScaledCapsuleRadius();
    const double FrameAngle = OutResult.FOV*.5-4.;
    const double SocketBearing = FMath::FindDeltaAngleDegrees(Aim.Yaw,(-Arm).Rotation().Yaw);
    const double LeftShoulder = bLowRoof ? FMath::Clamp(-FrameAngle-SocketBearing+1.,-36.,0.) : -MaxShoulder;
    const double RightShoulder = bLowRoof ? FMath::Clamp(FrameAngle-SocketBearing-1.,0.,36.) : MaxShoulder;
    double ShoulderGoal = 0.;
    if (bRoomForShoulder && MaxShoulder > 0. && CenterReach < Arm.Size2D()-4.)
    {
        // Retain the clear bearing through small aim changes at a corner.
        // Account for the socket's existing bias when using the space
        // between that bearing and the edge of the frame.
        const double CarriedShoulder = bLowRoof && !bReset
            ? FMath::Clamp(CameraFollow.Shoulder+FMath::FindDeltaAngleDegrees(Aim.Yaw,CameraDiagnostics.Aim.Yaw),
                LeftShoulder,RightShoulder)
            : CameraFollow.Shoulder;
        const double Continuity = bLowRoof ? .8 : .4;
        double Best = CenterReach-Continuity*FMath::Abs(CarriedShoulder);
        const auto ConsiderShoulder = [&](double Side, double Scale)
        {
            // Ease through the center before considering a different side.
            if (FMath::IsNearlyZero(Side) || Side*CameraFollow.Shoulder < 0.) return;
            FHitResult SideHit;
            const double Reach = FVector::Dist2D(Pivot,ReachAt(Side,SideHit));
            const double Score = Reach-.65*FMath::Abs(Side)-Continuity*FMath::Abs(Side-CarriedShoulder);
            // At very close quarters, extra lateral room can uncover the
            // lens even on a broad wall that limits both shoulders equally.
            const double LateralRoom = bLowRoof ? 0. :
                FMath::Max(0.,65.-CenterReach)*FMath::Abs(Scale)*.5;
            if (Score+LateralRoom <= Best) return;
            Best = Score+LateralRoom;
            ShoulderGoal = Side;
        };
        if (bLowRoof)
        {
            ConsiderShoulder(CarriedShoulder,0.);
            for (double Scale : {1./6.,2./6.,3./6.,4./6.,5./6.,1.})
            {
                ConsiderShoulder(LeftShoulder*Scale,Scale);
                ConsiderShoulder(RightShoulder*Scale,Scale);
            }
        }
        else
        {
            for (double Scale : {-1.,-.5,.5,1.}) ConsiderShoulder(MaxShoulder*Scale,Scale);
        }
    }
    // Bound the lateral correction in world space so the same angular
    // change does not feel sharper when the boom is longer.
    const double ShoulderSpeed = bLowRoof
        ? FMath::Min(115.,FMath::RadiansToDegrees(480./FMath::Max(1.,Arm.Size2D()))) : 115.;
    CameraFollow.Shoulder = bReset ? ShoulderGoal :
        FMath::FInterpConstantTo(CameraFollow.Shoulder,ShoulderGoal,Step,ShoulderSpeed);
    FHitResult ShoulderHit;
    const FVector Goal = FMath::IsNearlyZero(CameraFollow.Shoulder) ? Center : ReachAt(CameraFollow.Shoulder,ShoulderHit);
    const double Reach = FVector::Dist(Pivot,Goal);
    double Available = Reach;
    const double SampleDelta = Time-CameraFollow.Time;
    if (!bReset && !bLowRoof && SampleDelta > UE_SMALL_NUMBER)
    {
        // A ray can graze an edge and lose metres of reach on the next
        // frame. Start retracting before the edge, using actual view and
        // pawn motion while leaving the displayed rotation immediate.
        const FRotator Turn = (Aim-CameraDiagnostics.Aim).GetNormalized();
        const double YawRate = FMath::Clamp(Turn.Yaw/SampleDelta,-240.,240.);
        const double PitchRate = FMath::Clamp(Turn.Pitch/SampleDelta,-150.,150.);
        const FVector PivotRate = ((Pivot-CameraFollow.Pivot)/SampleDelta).GetClampedToMaxSize(900.);
        if (FMath::Abs(YawRate)>2. || FMath::Abs(PitchRate)>2. || PivotRate.SizeSquared()>100.)
        {
            constexpr double PullRate = 740.;
            for (double Ahead = .045; Ahead*PullRate < Available && Ahead <= .81; Ahead += .045)
            {
                FHitResult Edge;
                const FVector FuturePivot = SafeEnd(Pivot,Pivot+PivotRate*Ahead,Edge);
                const FRotator FutureAim(Aim.Pitch+PitchRate*Ahead,Aim.Yaw+YawRate*Ahead+CameraFollow.Shoulder,Aim.Roll);
                const FVector FutureEye = FuturePivot+
                    FutureAim.RotateVector(FVector(-Boom->TargetArmLength,0.,0.)+Boom->SocketOffset);
                const FVector ClearEye = SafeEnd(FuturePivot,FutureEye,Edge);
                Available = FMath::Min(Available,FVector::Dist(FuturePivot,ClearEye)+Ahead*PullRate);
            }
        }
    }
    const double PullSpeed = 880.;
    // Keep the lens on the current bearing when moving in ahead of a
    // predicted edge. Current geometry can still demand an immediate pull.
    double Distance = !bReset && Available < CameraFollow.Distance
        ? FMath::Min(Reach,FMath::Max(Available,CameraFollow.Distance-PullSpeed*Step)) : Available;
    bool bRetracted = NominalHit.bBlockingHit || ShoulderHit.bBlockingHit || Available < Reach-1.;
    if (!bReset && CameraFollow.bRetracted)
    {
        if (Available < CameraFollow.Distance || (bRetracted && Available <= CameraFollow.Distance+2.))
            CameraFollow.ClearTime = 0.;
        else
        {
            CameraFollow.ClearTime += Step;
            const double Recovery = CameraFollow.ClearTime >= .06 ? 500.*Step : 0.;
            Distance = FMath::Min(Available,CameraFollow.Distance+Recovery);
        }
        bRetracted |= Distance < Reach-1.;
    }

    FVector Next = Pivot+(Goal-Pivot).GetClampedToMaxSize(Distance);
    if (!bReset && Clear(CameraFollow.Eye))
    {
        const FVector Previous = CameraFollow.Eye;
        const double Travel = (760.+GetVelocity().Size())*Step;
        FHitResult PathHit;
        // A safe point on the new arm alone does not guarantee a safe
        // route around the corner from the previous view.
        const bool bPathBlocked = Trace(Previous,Next,PathHit);
        const double FrameLimit = FMath::Cos(FMath::DegreesToRadians(FrameAngle));
        const auto IsLowRoof = [](const FHitResult& Hit)
        {
            const auto* Surface = Hit.GetComponent();
            return Surface && Surface->GetCollisionObjectType() == OrcenCover::LowRoof;
        };
        const auto Usable = [&](FVector Eye)
        {
            const FVector Bearing = (Pawn-Eye).GetSafeNormal2D();
            FHitResult Hit;
            if ((!Bearing.IsNearlyZero() && Bearing.Dot(Aim.Vector().GetSafeNormal2D()) <= FrameLimit) ||
                !Clear(Eye) || Trace(Previous,Eye,Hit)) return false;
            if (!Trace(Pivot,Eye,Hit)) return true;
            // When the boom rises on exiting low cover, the lens can
            // still slide under the lintel with a clear view of the body.
            return IsLowRoof(Hit) &&
                !Trace(Pawn+FVector(0.,0.,OrcenCover::CrouchedEyeOffset),Eye,Hit);
        };
        if (bPathBlocked ||
            (bLowRoof && FVector::DistSquared(Previous,Next) > FMath::Square(Travel)))
        {
            if (!Obstruction.bBlockingHit && bPathBlocked) Obstruction = PathHit;
            const FVector Desired = Previous+(Next-Previous).GetClampedToMaxSize(Travel);
            FHitResult Wall;
            FVector Slide = SafeEnd(Previous,Desired,Wall);
            if (Wall.bBlockingHit)
            {
                const double Left = FMath::Max(0.,Travel-FVector::Dist(Previous,Slide));
                const FVector AlongWall = FVector::VectorPlaneProject(Next-Slide,Wall.Normal).GetClampedToMaxSize(Left);
                FHitResult SlideHit;
                Slide = SafeEnd(Slide,Slide+AlongWall,SlideHit);
                if (FVector::DistSquared(Previous,Slide) < 1.)
                {
                    const FVector Retreat = Previous+(CameraFollow.Pivot-Previous).GetClampedToMaxSize(Travel);
                    Slide = SafeEnd(Previous,Retreat,SlideHit);
                }
            }
            if (Usable(Slide))
                Next = Slide;
            else
            {
                const FVector Retreat = Previous+(Pivot-Previous).GetClampedToMaxSize(Travel);
                if (Usable(Retreat)) Next = Retreat;
                else if (bLowRoof)
                {
                    // The descending pivot can lose its sight line around
                    // a corner before the eye has reached the opening.
                    // Move away from that obstruction while closing the gap.
                    FHitResult SightHit;
                    Next = SafeEnd(Previous,Slide,SightHit);
                    if (Trace(Pivot,Previous,SightHit))
                    {
                        const FVector Away = SightHit.Normal;
                        const FVector TowardArm = (Desired-Previous).GetSafeNormal();
                        for (const FVector Direction : {Away+TowardArm, Away})
                        {
                            const FVector Around = Previous+Direction.GetSafeNormal()*Travel;
                            if (!Usable(Around)) continue;
                            Next = Around;
                            break;
                        }
                    }
                }
                else if (IsLowRoof(PathHit) && Usable(Previous)) Next = Previous;
            }
            bRetracted = true;
        }
        else if (CameraFollow.bRetracted)
        {
            // Rejoin the arm smoothly after a collision slide. Allow the
            // full movement due to the latest aim, plus bounded catch-up.
            const double Turn = Aim.Quaternion().AngularDistance(CameraDiagnostics.Aim.Quaternion());
            const double Orbit = Turn*FMath::Max(Distance,CameraFollow.Distance);
            const double Budget = Orbit+FVector::Dist(Pivot,CameraFollow.Pivot)+900.*Step;
            if (FVector::DistSquared(Previous,Next) > FMath::Square(Budget))
            {
                const FVector Rejoin = Previous+(Next-Previous).GetClampedToMaxSize(Budget);
                if (Usable(Rejoin))
                {
                    Next = Rejoin;
                    bRetracted = true;
                }
            }
        }
    }

    OutResult.Location = Next;
    const FVector FromBody = Next-Pawn;
    const FVector View = OutResult.Rotation.Vector();
    const double AcrossView = FromBody.X*View.X+FromBody.Y*View.Y;
    const double LookAhead = FMath::Max(0.,-AcrossView/FMath::Max(.01,View.SizeSquared2D()));
    const FVector AcrossBody = FromBody+View*LookAhead;
    // Fade only when the nearby character occupies the center of the view.
    const double BodyClearance = FMath::Max(AcrossBody.Size2D()*.8,
        FMath::Max(0.,FMath::Abs(AcrossBody.Z)-Capsule->GetScaledCapsuleHalfHeight()*.65));
    const float Opacity = float(FMath::Max(FMath::SmoothStep(38.,69.,FromBody.Size2D()),
        FMath::SmoothStep(16.,34.,BodyClearance)));
    if (Visuals) Visuals->SetCameraProximity(Opacity);

    CameraFollow.Eye = Next;
    CameraFollow.Pivot = Pivot;
    CameraFollow.Pawn = Pawn;
    CameraFollow.Time = Time;
    CameraFollow.Distance = FVector::Dist(Pivot,Next);
    CameraFollow.bRetracted = bRetracted;
    if (!bRetracted) CameraFollow.ClearTime = 0.;

    CameraDiagnostics.GameTime = Time;
    CameraDiagnostics.IntendedPosition = NominalPivot+Arm;
    CameraDiagnostics.ActualPosition = Next;
    CameraDiagnostics.IntendedDistance = Boom->TargetArmLength;
    CameraDiagnostics.ActualDistance = (Pivot-Next).Dot(Aim.Vector());
    CameraDiagnostics.Offset = Aim.UnrotateVector(Next-NominalPivot);
    CameraDiagnostics.Offset.X += CameraDiagnostics.ActualDistance;
    CameraDiagnostics.Offset.Y -= Boom->SocketOffset.Y;
    CameraDiagnostics.Aim = Aim;
    CameraDiagnostics.Rendered = OutResult.Rotation;
    CameraDiagnostics.BlockingHit = Obstruction;
    CameraDiagnostics.Fade = 1.f-Opacity;
}

void AOrcenFighter::MoveAndLook(float Dt)
{
    bSprinting = false;
    APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC) return;
    const FOrcenTuning& T = OrcenTuning();
    // Clear the coping with the entire spring arm probe at level pitch.
    // Blend by altitude so walking past a gap never changes the framing.
    constexpr double BaseOffset = 48.;
    const double ExtraHeight = FMath::Max(0., OrcenGallery::RailHeight + Boom->ProbeSize + 2.
        - OrcenGallery::GalleryStandOffset - BaseOffset);
    const double DeckBlend = OrcenHills::Enabled() ? 0. : FMath::SmoothStep(OrcenGallery::DeckZ - OrcenGallery::RailHeight,
        OrcenGallery::DeckZ, GetActorLocation().Z - OrcenGallery::GalleryStandOffset);
    // Select cover from the moving capsule, independent of the aim. Only
    // anticipate nearby roof entry in the actual direction of travel.
    const auto* Capsule = GetCapsuleComponent();
    const FVector Pos = GetActorLocation();
    const FVector Travel = GetVelocity().GetClampedToMaxSize2D(320.)*.18;
    TArray<FOverlapResult> RoofHits;
    const auto FindRoof = [&](FVector At)
    {
        RoofHits.Reset();
        GetWorld()->OverlapMultiByObjectType(RoofHits,At,FQuat::Identity,FCollisionObjectQueryParams(OrcenCover::LowRoof),
            Capsule->GetCollisionShape(),FCollisionQueryParams(SCENE_QUERY_STAT(OrcenCoverCameraRoof),false,this));
    };
    if (bCrouchedStance && GetCharacterMovement()->IsMovingOnGround() && !IsClimbing())
    {
        FindRoof(Pos);
        if (RoofHits.IsEmpty() && Travel.SizeSquared2D() > 4.)
            FindRoof(Pos+FVector(Travel.X,Travel.Y,0.));
    }

    TOptional<FBox> RoofBounds;
    for (const FOverlapResult& Hit : RoofHits)
    {
        const auto* Component = Hit.GetComponent();
        if (!Component) continue;
        FBox Bounds = Component->Bounds.GetBox();
        FTransform Instance;
        if (const auto* Group = Cast<UInstancedStaticMeshComponent>(Component);
            Group && Group->GetStaticMesh() && Group->GetInstanceTransform(Hit.GetItemIndex(),Instance,true))
            Bounds = Group->GetStaticMesh()->GetBoundingBox().TransformBy(Instance);
        if (Bounds.Min.Z > Pos.Z && (!RoofBounds || Bounds.Min.Z < RoofBounds->Min.Z))
            RoofBounds = Bounds;
    }
    if (RoofBounds) CoverCameraRoof = RoofBounds;
    LowCoverBlend = FMath::FInterpConstantTo(LowCoverBlend,RoofBounds ? 1.f : 0.f,Dt,4.5f);
    if (LowCoverBlend <= 0.f) CoverCameraRoof.Reset();
    Boom->TargetOffset.Z = FMath::Lerp(BaseOffset+DeckBlend*ExtraHeight,
        4.,FMath::SmoothStep(0.,1.,double(LowCoverBlend)));

    // Widen the ladder view enough to frame either side of the player
    // at normal pitch. Blend by traversal state, independent of opponents.
    const float LadderView = IsOnLadder() ? 1.f : 0.f;
    LadderViewBlend = FMath::FInterpConstantTo(LadderViewBlend,LadderView,Dt,2.5f);
    const float FollowDistance = T.CameraDistance * FMath::Lerp(1.f,1.7f,FMath::SmoothStep(0.f,1.f,LadderViewBlend));
    if (ClimbPath.Mode != EOrcenTraversal::Vault) Boom->TargetArmLength = FollowDistance;
    else if (IsClimbing())
    {
        const float Alpha = FMath::SmoothStep(.2f, 1.f, ActionProgress());
        Boom->TargetArmLength = FMath::Lerp(FollowDistance,FMath::Min(240.f,FollowDistance),Alpha);
    }
    else if (IsAirborne())
    {
        // Move the camera through the opening above the parapet before the
        // fall takes it below rail height. Keep its swept sphere on the
        // courtyard side as the player drops past the underside of the deck.
        const FVector FromRim = GetActorLocation()-ClimbPath.Edge;
        const double Drop = FMath::Max(0.,110.15-FromRim.Z);
        const double Blend = FMath::SmoothStep(0.,1.,FMath::Sqrt(Drop/140.));
        const double Room = FromRim.Dot(ClimbPath.Forward) - OrcenGallery::RailWidth - Boom->ProbeSize - 5.;
        const double Pitch = FMath::DegreesToRadians(PC->GetControlRotation().Pitch);
        const double Horizontal = FMath::Sqrt(FMath::Max(0.,Room*Room - Boom->SocketOffset.Y*Boom->SocketOffset.Y));
        const double Inside = FMath::Clamp(Horizontal/FMath::Max(.7,FMath::Cos(Pitch)), 96., 200.);
        Boom->TargetArmLength = FMath::Min(double(FollowDistance),FMath::Lerp(240.,Inside,Blend));
    }
    else
    {
        Boom->TargetArmLength = FMath::FInterpConstantTo(Boom->TargetArmLength,FollowDistance,Dt,460.f);
        if (FMath::IsNearlyEqual(Boom->TargetArmLength,FollowDistance)) ClimbPath.Mode = EOrcenTraversal::None;
    }
    Camera->SetFieldOfView(T.CameraFOV);
    FRotator View = PC->GetControlRotation();
    // PlayerCameraManager may return a downward pitch wrapped into 0..360.
    View.Pitch = FRotator::NormalizeAxis(View.Pitch);
    if (!bViewInitialized)
    {
        View.Pitch = -13.f;
        bViewInitialized = true;
    }
    float DX, DY;
    PC->GetInputMouseDelta(DX, DY);
    View.Yaw += (DX + 165.f * Dt * PC->GetInputAnalogKeyState(EKeys::Gamepad_RightX)) * T.CameraSensitivity;
    if (!KnifeHeading.IsZero() && !FMath::IsNearlyZero(FRotator::NormalizeAxis(View.Yaw - PC->GetControlRotation().Yaw)))
        KnifeHeading = FRotator(0,View.Yaw,0).Vector();
    // Both axes report positive up. Mouse input is already a frame delta.
    const float MouseY = T.bInvertMouseY ? -DY : DY;
    const float StickY = PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY) * (T.bInvertGamepadY ? -1.f : 1.f);
    // Ease only toward the approaching stop. Reversing gets full speed immediately.
    const double Room = StickY > 0.f ? T.LookUpLimit - View.Pitch : T.LookDownLimit + View.Pitch;
    const double Ease = .3 + .7 * FMath::Clamp(Room / 6., 0., 1.);
    View.Pitch += (MouseY + 120.f * Dt * StickY * Ease) * T.CameraSensitivity * T.VerticalSensitivity;
    View.Pitch = FMath::Clamp(View.Pitch, -double(T.LookDownLimit), double(T.LookUpLimit));
    PC->SetControlRotation(View);
    // Keep hit feedback inside the same limits without changing aim or movement.
    const double Kick = FMath::Clamp(double(T.CameraKickScale * CameraKick),
        -T.LookDownLimit - View.Pitch, T.LookUpLimit - View.Pitch);
    Camera->SetRelativeRotation(FRotator(Kick, 0., Kick * -.35));
    CameraKick = FMath::FInterpTo(CameraKick, 0.f, Dt, 19.f);
    MoveDirection = ReadMovement(PC);
    if (!HeldExitInput.IsNearlyZero())
    {
        // Do not turn held climb input into a walk off the lip. A change
        // of direction (including strafing) gives control back immediately.
        const FVector2D Intent = MovementAxes(PC);
        if (Intent.SizeSquared()<=.01)
        {
            if (--LadderReleaseSamples==0) HeldExitInput = FVector2D::ZeroVector;
        }
        else if (Intent.GetSafeNormal().Dot(HeldExitInput)>.9)
        {
            MoveDirection = FVector::ZeroVector;
            LadderReleaseSamples = 2;
        }
        else HeldExitInput = FVector2D::ZeroVector;
    }
    const bool bMoving = !MoveDirection.IsNearlyZero();
    const bool bCanRun = Action == EOrcenAction::Idle && !IsAirborne() && bMoving;
    const bool bInMotion = GetVelocity().SizeSquared2D() > 1.;
    if (IsAirborne()) CancelRollSprint();
    const bool bHeld = RollSprintStart >= 0. && GetWorld()->GetRealTimeSeconds() - RollSprintStart >= SprintHoldSeconds;
    if (RollSprintStart >= 0. && !bHeld && bMoving) TapDirection = MoveDirection;
    UpdateSprint(Dt, bCanRun && bInMotion && (bHeld || PC->IsInputKeyDown(EKeys::LeftShift)));
    if (Action != EOrcenAction::Idle || (IsAirborne() && ClimbPath.Mode == EOrcenTraversal::Vault)) return;
    auto* Movement = GetCharacterMovement();
    const float Speed = bCrouchedStance
        ? (bSprinting ? T.CrouchSprintSpeed : T.CrouchSpeed)
        : (bSprinting ? T.SprintSpeed : T.WalkSpeed);
    Movement->MaxWalkSpeed = GroundSpeed(Speed);
    if (!bMoving) return;
    AddMovementInput(MoveDirection);
    Face(MoveDirection, Dt);
}

void AOrcenFighter::Tick(float Dt)
{
    Super::Tick(Dt);
    UpdateLowCoverCollision();
#if !UE_BUILD_SHIPPING
    static const bool bRunTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCombatTest"));
    if (bRunTest && !Kind && IsPlayerControlled()) RunCombatTest();
    static const bool bRunSearchTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenSearchTest"));
    if (bRunSearchTest && !Kind && IsPlayerControlled()) RunSearchTest();
    static const bool bRunCoverTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCoverTest"));
    if (bRunCoverTest && !Kind && IsPlayerControlled()) RunCoverTest();
    static const bool bRunStairTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenStairTest"));
    if (bRunStairTest && !Kind && IsPlayerControlled()) RunStairTest();
    static const bool bRunHillsTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenHillsTest"));
    if (bRunHillsTest && !Kind && IsPlayerControlled()) RunHillsTest();
    static const bool bRunLowCoverTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenLowCoverTest"));
    if (bRunLowCoverTest && !Kind && IsPlayerControlled()) RunLowCoverTest();
    static const bool bRunCrowdTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCrowdTest"));
    if (bRunCrowdTest && !Kind && IsPlayerControlled()) RunCrowdTest();
    static const bool bRunSprintTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenSprintTest"));
    if (bRunSprintTest && !Kind && IsPlayerControlled()) RunSprintTest();
    static const bool bRunOpeningTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenOpeningTest"));
    if (bRunOpeningTest && !Kind && IsPlayerControlled()) RunOpeningTest();
    static const bool bRunCasterTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCasterTest"));
    if (bRunCasterTest && !Kind && IsPlayerControlled()) RunCasterTest();
    static const bool bRunPriestTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenPriestTest"));
    if (bRunPriestTest && !Kind && IsPlayerControlled()) RunPriestTest();
    static const bool bRunHeavyTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenHeavyTest"));
    if (bRunHeavyTest && !Kind && IsPlayerControlled()) RunHeavyTest();
    static const bool bRunCornerTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCornerTest"));
    if (bRunCornerTest && !Kind && IsPlayerControlled()) RunCornerTest();
    static const bool bRunDetectionTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenDetectionTest"));
    if (bRunDetectionTest && !Kind && IsPlayerControlled()) RunDetectionTest();
    static const bool bRunRelayTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenRelayTest"));
    if (bRunRelayTest && !Kind && IsPlayerControlled()) RunRelayTest();
    static const bool bRunClimbTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenClimbTest"));
    if (bRunClimbTest && !Kind && IsPlayerControlled()) RunClimbTest();
    static const bool bRunTraversal = FParse::Param(FCommandLine::Get(), TEXT("OrcenTraversalTest"));
    if (bRunTraversal && !Kind && IsPlayerControlled()) RunTraversalTest();
    static const bool bRunLadder = FParse::Param(FCommandLine::Get(), TEXT("OrcenLadderTest"));
    if (bRunLadder && !Kind && IsPlayerControlled()) RunLadderTest();
    static const bool bRunGallery = FParse::Param(FCommandLine::Get(), TEXT("OrcenGalleryTest"));
    if (bRunGallery && !Kind && IsPlayerControlled()) RunGalleryTest();
    static const bool bRunChase = FParse::Param(FCommandLine::Get(), TEXT("OrcenChaseTest"));
    if (bRunChase && !Kind && IsPlayerControlled()) RunChaseTest();
    static const bool bRunControlsTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenControlsTest"));
    if (bRunControlsTest && !Kind && IsPlayerControlled()) RunControlsTest();
    static const bool bRunKnife = FParse::Param(FCommandLine::Get(), TEXT("OrcenKnifeTest"));
    if (bRunKnife && !Kind && IsPlayerControlled()) RunKnifeTest();
    static const bool bRunApproach = FParse::Param(FCommandLine::Get(), TEXT("OrcenApproachTest"));
    if (bRunApproach && !Kind && IsPlayerControlled()) RunApproachTest();
    static const bool bRunHideTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenHideTest"));
    if (bRunHideTest && !Kind && IsPlayerControlled()) RunHideTest();
    static const bool bRunCommunicationTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCommunicationTest"));
    if (bRunCommunicationTest && !Kind && IsPlayerControlled()) RunCommunicationTest();
    static const bool bRunPartyTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenPartyTest"));
    if (bRunPartyTest && !Kind && IsPlayerControlled()) RunPartyTest();
    static const bool bRunCoordinationTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCoordinationTest"));
    if (bRunCoordinationTest && !Kind && IsPlayerControlled()) RunCoordinationTest();
    static const bool bRunBystanderTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenBystanderTest"));
    if (bRunBystanderTest && !Kind && IsPlayerControlled()) RunBystanderTest();
    static const bool bRunBellTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenBellTest"));
    if (bRunBellTest && !Kind && IsPlayerControlled()) RunBellTest();
    static const bool bRunBellScene = FParse::Param(FCommandLine::Get(), TEXT("OrcenBellSceneTest"));
    if (bRunBellScene && !Kind && IsPlayerControlled()) RunBellSceneTest();
    static const bool bRunBodyTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenBodyTest"));
    if (bRunBodyTest && !Kind && IsPlayerControlled()) RunBodyTest();
    static const bool bRunCameraTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenCameraTest"));
    if (bRunCameraTest && !Kind && IsPlayerControlled()) RunCameraTest();
    static const bool bRunOrbitTest = FParse::Param(FCommandLine::Get(), TEXT("OrcenOrbitTest"));
    if (bRunOrbitTest && !Kind && IsPlayerControlled()) RunOrbitTest(Dt);
#endif
    if (!Kind && IsPlayerControlled()) OrcenRecorder::Sample(GetWorld(), MoveDirection);
    if (!IsAlive()) return;
    const float NewMax = OrcenCombat::HealthFor(Kind);
    if (NewMax != MaxHP)
    {
        HP *= NewMax / MaxHP;
        MaxHP = NewMax;
    }
    AOrcenFighter* Player = Kind ? Cast<AOrcenFighter>(UGameplayStatics::GetPlayerPawn(this, 0)) : this;
    if (Kind && (!OrcenTuning().bEnableAI || !Player || !Player->IsAlive()))
    {
        GetCharacterMovement()->StopMovementImmediately();
        DebugRender();
        return;
    }
    CounterTime = FMath::Max(0.f, CounterTime - Dt);
    if (IsBystander()) UpdateBystander(Dt, Player);
    else if (IsGuard()) UpdateEnemy(Dt, Player);
    else MoveAndLook(Dt);
    Advance(Dt, Player);
    // Sample the opportunity in gameplay, independent of the HUD and recorder.
    if (!Kind && Action == EOrcenAction::Idle)
    {
        if (auto* Target = GetStealthTarget())
        {
            RecentAmbushTarget = Target;
            AmbushOfferTime = GetWorld()->GetRealTimeSeconds();
        }
    }
    if (Kind == 4) StepMagic(Dt);
    DebugRender();
}

FString AOrcenFighter::ActionName() const
{
    switch (Action)
    {
    case EOrcenAction::EnterBox: return TEXT("Climbing in");
    case EOrcenAction::Hidden: return EntryWasSeen() ? TEXT("Spotted") : TEXT("Hidden");
    case EOrcenAction::ExitBox: return TEXT("Climbing out");
    case EOrcenAction::Windup: return Kind == 4 ? TEXT("Casting") : TEXT("Windup");
    case EOrcenAction::Strike: return TEXT("Strike");
    case EOrcenAction::Recovery: return TEXT("Recovery");
    case EOrcenAction::Parry: return TEXT("Parry");
    case EOrcenAction::Counter: return TEXT("Counter");
    case EOrcenAction::Roll: return TEXT("Roll");
    case EOrcenAction::Climb:
        if (Traversal() == EOrcenTraversal::Vault) return TEXT("Vaulting");
        if (IsLadderTakedown()) return TEXT("Ladder takedown");
        if (IsLadderAttacking()) return LadderAttackDirection()>0 ? TEXT("Strike up") : TEXT("Strike down");
        if (IsOnLadder())
            return LadderMotion>0.f ? TEXT("Ladder up") : LadderMotion<0.f ? TEXT("Ladder down") : TEXT("Holding ladder");
        return TEXT("Climbing");
    case EOrcenAction::Stagger: return TEXT("Stagger");
    case EOrcenAction::Stealth: return TEXT("Takedown");
    case EOrcenAction::Approach: return ApproachingStealth() ? TEXT("Closing in") : TEXT("Step up");
    case EOrcenAction::Held: return TEXT("Held");
    case EOrcenAction::Dead: return TEXT("Dead");
    default:
        if (IsAirborne()) return TEXT("Falling");
        if (IsRunningToBell()) return TEXT("To bell");
        if (bSearching && Party) return TEXT("Searching");
        if (IsPriest())
        {
            if (HealingTarget()) return TEXT("Healing");
            if (SeekingGuards()) return TEXT("Seeking guards");
            return PriestProtector() ? TEXT("Sheltering") : TEXT("Guarding");
        }
        if (IsBystanderFleeing()) return TEXT("Fleeing");
        if (IsBystanderRetaliating()) return TEXT("Retaliating");
        if (IsBystanderSeekingHelp()) return TEXT("Seeking guards");
        if (IsBystander()) return TEXT("Idle");
        if (Kind) return bAlerted ? TEXT("Pursuit") : bSearching ? TEXT("Searching") : TEXT("Guarding");
        if (bSprinting) return bCrouchedStance ? TEXT("Crouch sprint") : TEXT("Sprint");
        return bCrouchedStance ? TEXT("Sneak") : TEXT("Ready");
    }
}

float AOrcenFighter::IncomingDamageMultiplier() const
{
    if (Kind) return 1.f;
    if (OrcenTuning().bInvincible) return 0.f;
    if (Action != EOrcenAction::Roll || Elapsed >= Duration) return 1.f;

    // Use the window captured at roll start. An empty window disables the taper too.
    const float End = Swing.InvulnEnd;
    // Summed frame deltas can land a fraction of a microsecond either side of a boundary.
    constexpr float Rounding = 1.e-6f;
    if (End <= Swing.InvulnStart || Elapsed + Rounding < Swing.InvulnStart) return 1.f;
    if (Elapsed <= End + Rounding) return 0.f;
    // Only a positive-length tail reaches this point (End < Elapsed < Duration).
    return (Elapsed - End) / (Duration - End);
}

void AOrcenFighter::SetAction(EOrcenAction Next, float Seconds)
{
    if (Next != EOrcenAction::Idle) RepositionLeft = BellPullProgress = 0.f;
    if (IsPriest() && Next != EOrcenAction::Idle) StopHealing();
    if (IsApproaching())
    {
        if (Next != EOrcenAction::Stealth && Next != EOrcenAction::Climb)
        {
            OrcenRecorder::Event(TEXT("approach_blocked"),*this,StepVictim.Get());
            if (ApproachingStealth()) FailTakedown(StepVictim.Get());
        }
        StepVictim.Reset();
        StepMode = EOrcenTraversal::None;
    }
    if (((Action == EOrcenAction::Stealth || IsLadderTakedown()) && HeldTarget.IsValid()) ||
        (IsHeld() && HeldBy.IsValid()))
        CancelTakedown();
    if (IsClimbing() && GetCharacterMovement()->IsFlying())
    {
        GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        OrcenRecorder::Event(TEXT("climb_blocked"), *this);
        ClimbPath.Mode = EOrcenTraversal::None;
    }
    bSprinting = false;
    CancelRollSprint();
    KnifeCarry = {};
    if (Action == EOrcenAction::Parry)
    {
        if (bHoldingParry) OrcenRecorder::Event(TEXT("parry_release"), *this, nullptr, ParryDrained);
        ParryKey = FKey();
        bHoldingParry = false;
        ParryDrained = 0.f;
    }
    bParryRecovery = Action == EOrcenAction::Parry && Next == EOrcenAction::Recovery;
    bSprintKnife &= (Action == EOrcenAction::Windup && Next == EOrcenAction::Strike) ||
        (Action == EOrcenAction::Strike && Next == EOrcenAction::Recovery);
    bTurnAfterHit = false;
    Action = Next;
    if (!IsLowTakedown()) bLowTakedown = false;
    UpdateLowCoverCollision();
    if (Next != EOrcenAction::Windup && Next != EOrcenAction::Strike && Next != EOrcenAction::Recovery)
        KnifeHeading = FVector::ZeroVector;
    Duration = FMath::Max(0.f, Seconds);
    Elapsed = 0.f;
    if (Next != EOrcenAction::Idle)
    {
        RecentAmbushTarget.Reset();
        ConsumeMovementInputVector();
        if (!IsAirborne()) GetCharacterMovement()->StopMovementImmediately();
    }
    if (Next == EOrcenAction::Idle) bFollowup = false;
    OrcenRecorder::Event(TEXT("action"), *this);
}

void AOrcenFighter::StartSwing(bool bSecond, bool bAtLadder)
{
    if (IsPriest()) return;
    Swing = OrcenTuning();
    BoltPitch = 0.;
    BoltOffset = 65.;
    if (Kind == 4) BoltAimDistance = FMath::Max(0.,FVector::Dist(GetActorLocation(),LastKnown)-BoltOffset);
    CommittedStep = FVector::ZeroVector;
    bFollowup = bSecond;
    Contacts.Reset();
    const bool bFromSprint = !Kind && bSprinting && GetCharacterMovement()->IsMovingOnGround();
    const FVector Momentum = bFromSprint ? GetVelocity() * FVector(1.,1.,0.) : FVector::ZeroVector;
    if (!Kind) KnifeHeading = GetActorForwardVector();
    SetAction(EOrcenAction::Windup, Kind ? Swing.Enemies[Kind - 1].Windup : Swing.KnifeWindup);
    bSprintKnife = bFromSprint;
    if (!Momentum.IsNearlyZero())
    {
        KnifeCarry.Velocity = Momentum;
        KnifeCarry.DistanceLeft = 80.;
    }
    if (Kind >= 1 && Kind <= 3)
    {
        // At close range a shorter planted step leaves more of the same
        // windup for lining up the cut. Fix the timing before the dodge.
        const float FullStep = FMath::Min(Duration * .60f, Kind == 3 ? .40f : Kind == 2 ? .20f : .30f);
        const double Gap = FVector::Dist2D(GetActorLocation(),LastKnown);
        MeleeStepTime = bAtLadder ? FullStep :
            FMath::Clamp(float(FullStep*Gap/MeleeStandOff()), FMath::Min(.20f,FullStep), FullStep);
        if (IsGuard() && bHasContact && !bAtLadder) MeleeInspectionLeft = InspectionDuration;
    }
}

bool AOrcenFighter::HasMeleePath(const AOrcenFighter* Target) const
{
    // A horizontal cut can still catch the legs on the low step. The top
    // platform is above the blade's sweep from the aisle.
    if (FMath::Abs(Target->GetActorLocation().Z - GetActorLocation().Z) > 78.) return false;
    // A standing guard can see over a tomb, but cannot drive a knife through it.
    // The camera channel ignores fighter capsules while still blocking solid cover.
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation(), Target->GetActorLocation(),
        ECC_Camera, FCollisionQueryParams(SCENE_QUERY_STAT(OrcenMeleePath), false, this));
}

void AOrcenFighter::TurnMelee(FVector Direction, float Dt)
{
    if (Direction.IsNearlyZero() || Dt <= 0.f) return;
    const float Base = Kind == 2 ? 600.f : Kind == 3 ? 390.f : 510.f;
    const float Rate = Base + (GuardFacingRate() - OrcenCombat::GuardTurnRate);
    const FRotator Aim(0., Direction.Rotation().Yaw, 0.);
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Aim, Dt, Rate));
}

bool AOrcenFighter::CanStepIntoReach(const FVector& Gap) const
{
    const double Shortfall = Gap.Size2D() - Reach();
    if (Shortfall <= 0.) return true;
    // A blade can clear the corner while the guard's feet are blocked.
    // Probe just the horizontal step needed to reach, plus 1 cm for sweep pullback.
    const FVector Pos = GetActorLocation();
    const FVector Step = Gap.GetSafeNormal2D() * (Shortfall + 1.);
    const auto* Capsule = GetCapsuleComponent();
    const double Half = bCrouchedStance ? OrcenCover::CrouchedClearance * .5 : Capsule->GetScaledCapsuleHalfHeight();
    const FVector From = Pos + FVector(0,0,Half - Capsule->GetScaledCapsuleHalfHeight());
    return !GetWorld()->SweepTestByChannel(From, From + Step, FQuat::Identity, ECC_Camera,
        FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Half));
}

void AOrcenFighter::UpdateMelee(float Dt, AOrcenFighter* Player)
{
    const FVector Gap = Player->GetActorLocation() - GetActorLocation();
    const double Distance = Gap.Size2D();
    const float Engage = Kind == 3 ? 195.f : Kind == 2 ? 155.f : 175.f;
    const bool bLadder = Player->IsOnLadder();
    const double Contact = GetCapsuleComponent()->GetScaledCapsuleRadius() +
        Player->GetCapsuleComponent()->GetScaledCapsuleRadius() + 8.;
    const bool bEnteringCover = Player->IsUnderLowCover() && !IsUnderLowCover() &&
        Distance > FMath::Max(Contact,double(Reach()));
    const bool bInPosition = bLadder ? CanHitOnLadder(Player) :
        !bEnteringCover && Distance <= Engage && HasMeleePath(Player) && CanStepIntoReach(Gap);
    if (bInPosition && ((bLadder && Distance<39.) ||
        OrcenCombat::WithinArc(GetActorForwardVector(), Gap, 30.f)))
    {
        StartSwing(false,bLadder);
        return;
    }
    if (bInPosition) return TurnMelee(Gap, Dt);
    // A witness close to the ladder can climb to meet the player even
    // when the projected destination is on the witness's own floor.
    using namespace OrcenGallery;
    const FVector Pos = GetActorLocation();
    const bool bUpper = Contains(Pos);
    const FVector Mount = bUpper ? LadderTop() : LadderFoot();
    const bool bChallenge = bLadder && FVector::Dist(Pos,Mount)<285.;
    if (bChallenge && ActivePassage != OrcenGallery::ViaLadder) ActivePassage = 0;
    const FVector Goal = bChallenge ? (bUpper ? LadderFoot() : LadderTop()) : ApproachPoint;
    GoTowards(Goal, Dt, OrcenTuning().Enemies[Kind-1].PursuitSpeed);
}

void AOrcenFighter::AdvanceMelee(float Previous, AOrcenFighter* Player)
{
    // Plant and commit while the weapon is drawn. A shorter tuned windup
    // still leaves at least 40% of the tell to turn and close the gap.
    const float StepTime = MeleeStepTime;
    const float CommitAt = Duration - StepTime;
    if (Player && Player->IsOnLadder())
    {
        // Strike from planted feet instead of lunging off the open edge.
        CommittedStep = FVector::ZeroVector;
        if (Previous < CommitAt && bHasContact && CanHitOnLadder(Player))
            TurnMelee(Player->GetActorLocation()-GetActorLocation(), FMath::Min(Elapsed,CommitAt)-Previous);
        return;
    }
    if (Previous < CommitAt && bHasContact && Player && Player->IsAlive() &&
        Player->Action != EOrcenAction::Roll && GetDistanceTo(Player) <= Swing.SightDistance &&
        HasSight(Player) && HasMeleePath(Player))
    {
        const float FollowTime = FMath::Min(Elapsed, CommitAt) - Previous;
        const FVector Gap = Player->GetActorLocation() - GetActorLocation();
        // Predict only part of a walk. At default speeds a walker stays
        // within blade reach, but a runner can clear the fixed line or tip.
        const FVector Lead = Player->GetVelocity().GetClampedToMaxSize2D(300.) * StepTime;
        TurnMelee(Gap + Lead, FollowTime);
        const double StandOff = MeleeStandOff();
        if (Gap.Size2D() > StandOff && OrcenCombat::WithinArc(GetActorForwardVector(), Gap, 55.f))
        {
            const double Travel = FMath::Min(Gap.Size2D() - StandOff,
                double(Swing.Enemies[Kind-1].PursuitSpeed * FollowTime));
            AddActorWorldOffset(Gap.GetSafeNormal2D() * Travel, true);
        }
        if (Elapsed >= CommitAt)
        {
            const FVector Direction = GetActorForwardVector();
            const FVector AimPoint = Player->GetActorLocation() + Lead;
            const double Approach = FVector::DotProduct(AimPoint - GetActorLocation(), Direction) - 91.;
            CommittedStep = Direction * FMath::Clamp(Approach, 0., StepTime * 760.);
        }
    }
    if (Elapsed > CommitAt && StepTime > 0.f && !CommittedStep.IsNearlyZero())
    {
        const double Fraction = (Elapsed - FMath::Max(CommitAt, Previous)) / StepTime;
        FHitResult Block;
        AddActorWorldOffset(CommittedStep * Fraction, true, &Block);
        if (Block.bBlockingHit) CommittedStep = FVector::ZeroVector;
    }
}

AOrcenFighter* AOrcenFighter::GetCounterTarget() const
{
    if (IsApproaching() || IsClimbing() || IsAirborne() || IsUnderLowCover()) return nullptr;
    AOrcenFighter* Target = CounterTarget.Get();
    if (CounterTime <= 0.f || !Target || !Target->IsAlive() || !IsAlive()) return nullptr;
    if (Target->IsOnLadder()) return CanHitOnLadder(Target) ? Target : nullptr;
    return GetDistanceTo(Target) <= OrcenTuning().KnifeReach + 95.f && HasSight(Target) && HasMeleePath(Target) ? Target : nullptr;
}

void AOrcenFighter::Attack()
{
    if (IsOnLadder()) return BeginLadderAttack();
    if (IsAirborne()) return;
    if (Action != EOrcenAction::Idle)
    {
        if ((Action == EOrcenAction::Roll || Action == EOrcenAction::Recovery) && ActionRemaining() <= .12f)
            BufferedStrike = .12f;
        return;
    }
    if (const AOrcenFighter* Target = GetCounterTarget())
    {
        SetCrouchedStance(false);
        Face(Target->GetActorLocation() - GetActorLocation());
        CounterTime = 0.f;
        Contacts.Reset();
        Swing = OrcenTuning();
        SetAction(EOrcenAction::Counter, .32f);
        return;
    }
    if (AOrcenFighter* Target = GetStealthTarget())
    {
        const FVector Gap = Target->GetActorLocation()-GetActorLocation();
        const double Extra = Gap.Size2D()-OrcenTuning().StealthReach;
        if (Extra > 0.)
            BeginApproach(GetActorLocation()+Gap.GetSafeNormal2D()*(Extra+1.), Target, nullptr);
        else GrabForTakedown(Target);
        return;
    }
    // A guard turning at the last instant can hear the attempt even if the
    // ensuing knife swing misses. Require the same guard in the actual cut.
    if (auto* Target = RecentAmbushTarget.Get())
    {
        if (GetWorld()->GetRealTimeSeconds() - AmbushOfferTime <= .25 &&
            FindMeleeTarget(OrcenTuning().KnifeReach) == Target)
            FailTakedown(Target);
    }
    SetCrouchedStance(false);
    StartSwing();
}

void AOrcenFighter::TurnKnife(float Dt)
{
    // Accept new input while resetting and drawing the blade. The actual
    // contact window stays committed to the last windup direction.
    if (auto* PC = Cast<APlayerController>(GetController()))
    {
        const FVector Intent = ReadMovement(PC);
        if (!Intent.IsNearlyZero()) KnifeHeading = Intent;
    }
    // Enough time for a full reversal over the standard 160 ms windup.
    const FRotator Goal(0, KnifeHeading.Rotation().Yaw, 0);
    SetActorRotation(FMath::RInterpConstantTo(GetActorRotation(), Goal, Dt, 1150.f));
}

void AOrcenFighter::AdvanceKnifeCarry(float Dt)
{
    if (KnifeCarry.DistanceLeft <= 0. || Duration <= UE_SMALL_NUMBER || !GetCharacterMovement()->IsMovingOnGround()) return;
    if (!MoveDirection.IsNearlyZero())
    {
        const double Turn = FMath::FindDeltaAngleDegrees(KnifeCarry.Velocity.Rotation().Yaw,MoveDirection.Rotation().Yaw);
        // Aim can turn freely, but momentum cannot pivot into a retreat.
        if (FMath::Abs(Turn) >= 90.)
        {
            KnifeCarry.DistanceLeft = 0.;
            return;
        }
        KnifeCarry.Turn = FMath::FInterpConstantTo(KnifeCarry.Turn,FMath::Clamp(Turn,-40.,40.),Dt,250.);
    }
    const FVector Direction = KnifeCarry.Velocity.GetSafeNormal2D().RotateAngleAxis(KnifeCarry.Turn,FVector::UpVector);
    const double Start = FMath::Clamp(double(Elapsed-Dt)/Duration,0.,1.);
    const double End = FMath::Clamp(double(Elapsed)/Duration,0.,1.);
    // Integrate the slowdown over the tick so the same windup carries the
    // same distance at different frame rates.
    const double MeanSpeed = KnifeCarry.Velocity.Size2D() * (1. - (Start*Start + Start*End + End*End)/3.);
    double Travel = FMath::Min(KnifeCarry.DistanceLeft,MeanSpeed*Dt);
    while (Travel > UE_KINDA_SMALL_NUMBER)
    {
        const double Step = FMath::Min(10.,Travel);
        const FVector Goal = GetActorLocation() + Direction * Step;
        if (!ClearStep(Goal,bCrouchedStance))
        {
            KnifeCarry.DistanceLeft = 0.;
            return;
        }
        FHitResult Hit;
        SetActorLocation(Goal,true,&Hit);
        if (Hit.bBlockingHit)
        {
            KnifeCarry.DistanceLeft = 0.;
            return;
        }
        Travel -= Step;
        KnifeCarry.DistanceLeft -= Step;
    }
}

float AOrcenFighter::ParryChainLeft() const
{
    return FMath::Max(0., ParryChainUntil - GetWorld()->GetTimeSeconds());
}

float AOrcenFighter::ParryCooldownLeft() const
{
    return FMath::Max(0., ParryCooldownUntil - GetWorld()->GetTimeSeconds());
}

void AOrcenFighter::TurnParry()
{
    // Only movement intent can turn a parry. Spend a single angular budget
    // across the press and subsequent frames, including changes of direction.
    auto* PC = Cast<APlayerController>(GetController());
    if (!PC || ParryTurnLeft <= 0.) return;
    const FVector Intent = ReadMovement(PC);
    if (Intent.SizeSquared2D() < .04) return;
    const double Yaw = GetActorRotation().Yaw;
    const double Delta = FRotator::NormalizeAxis(Intent.Rotation().Yaw - Yaw);
    const double Turn = FMath::Clamp(Delta,-ParryTurnLeft,ParryTurnLeft);
    if (FMath::IsNearlyZero(Turn)) return;
    SetActorRotation(FRotator(0.,Yaw+Turn,0.));
    ParryTurnLeft -= FMath::Abs(Turn);
}

void AOrcenFighter::BeginParry(FKey Key)
{
    if (IsUnderLowCover()) return;
    const float Cooldown = ParryCooldownLeft();
    if (Cooldown > 0.f)
    {
        OrcenRecorder::Event(TEXT("parry_denied"), *this, nullptr, Cooldown);
        return;
    }
    if (Action != EOrcenAction::Idle || IsAirborne()) return;
    SyncStaminaCapacity();
    if (!CanAffordParry())
    {
        RollDeniedTime = 0.f;
        ParryDeniedTime = .8f;
        OrcenRecorder::Event(TEXT("parry_exhausted"), *this, nullptr, Stamina);
        return;
    }
    ParryDeniedTime = 0.f;
    const float Cost = ParryCost();
    SpendStamina(Cost);
    SetCrouchedStance(false);
    Swing = OrcenTuning();
    ParryKey = Key;
    ParryTurnLeft = Swing.ParryTurnDegrees;
    TurnParry();
    SetAction(EOrcenAction::Parry, Swing.ParryWindow);
    OrcenRecorder::Event(TEXT("parry_spent"), *this, nullptr, Cost);
}

void AOrcenFighter::EndParry(FKey Key)
{
    if (Key == ParryKey) CancelParryHold();
}

void AOrcenFighter::CancelParryHold()
{
    // A tap still gets its paid window. A sustained guard drops immediately.
    ParryKey = FKey();
    if (bHoldingParry) SetAction(EOrcenAction::Recovery,.30f);
}

void AOrcenFighter::Roll()
{
    RollWithFallback(FVector::ZeroVector);
}

void AOrcenFighter::RollWithFallback(FVector Fallback)
{
    if (Action != EOrcenAction::Idle || IsAirborne() || IsUnderLowCover()) return;
    SyncStaminaCapacity();
    const float Cost = RollCost();
    if (!CanAffordRoll())
    {
        ParryDeniedTime = 0.f;
        RollDeniedTime = .8f;
        OrcenRecorder::Event(TEXT("roll_denied"), *this, nullptr, Cost);
        return;
    }
    RollDeniedTime = 0.f;
    SpendStamina(Cost);
    SetCrouchedStance(false);
    Swing = OrcenTuning();
    if (APlayerController* PC = Cast<APlayerController>(GetController())) MoveDirection = ReadMovement(PC);
    if (MoveDirection.IsNearlyZero()) MoveDirection = Fallback;
    RollDirection = MoveDirection.IsNearlyZero() ? -GetActorForwardVector() : MoveDirection.GetSafeNormal2D();
    SetAction(EOrcenAction::Roll, Swing.RollDuration);
    OrcenRecorder::Event(TEXT("roll_spent"), *this, nullptr, Cost);
}

AOrcenFighter* AOrcenFighter::GetStealthTarget() const
{
    if (!Kind && IsOnLadder())
    {
        AOrcenFighter* Target = LadderTarget();
        return Target && CanAmbush(Target) ? Target : nullptr;
    }
    if (Kind || Action != EOrcenAction::Idle || IsAirborne() || GetCounterTarget()) return nullptr;
    AOrcenFighter* Target = nullptr;
    double Best = OrcenTuning().StealthReach + StepAllowance();
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        const double Gap = FVector::Dist2D(It->GetActorLocation(),GetActorLocation());
        if (Gap > Best || !CanAmbush(*It)) continue;
        if (Target && Gap == Best &&
            (Target->IsGuard() != It->IsGuard() ? Target->IsGuard() : Target->GuardId < It->GuardId)) continue;
        Best = Gap;
        Target = *It;
    }
    return Target;
}

bool AOrcenFighter::NeedsLowTakedown(const AOrcenFighter* Target) const
{
    if (IsOnLadder()) return false;
    if (IsUnderLowCover() || Target->IsUnderLowCover()) return true;
    if (!bCrouchedStance) return false;
    const FVector Pos = GetActorLocation();
    const FVector Gap = Target->GetActorLocation() - Pos;
    const double Step = Gap.Size2D() - TakedownHoldDistance;
    return Step > 0. && GetWorld()->SweepTestByObjectType(Pos, Pos + Gap.GetSafeNormal2D() * Step,
        GetActorQuat(), FCollisionObjectQueryParams(OrcenCover::LowRoof), GetCapsuleComponent()->GetCollisionShape(),
        FCollisionQueryParams(SCENE_QUERY_STAT(OrcenTakedownRoof), false, this));
}

bool AOrcenFighter::HasTakedownPath(const AOrcenFighter* Target, bool bLow) const
{
    if (IsOnLadder()) return CanHitOnLadder(Target);
    if (!HasMeleePath(Target)) return false;
    if (!bLow) return HasSight(Target);
    // Use the lowered contact height for both fighters, including the first frame
    // under a lintel before the visual pose has caught up with movement.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenLowTakedownSight), false, this);
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    const FVector Eye(0, 0, OrcenCover::CrouchedEyeOffset);
    return !GetWorld()->LineTraceTestByChannel(GetActorLocation() + Eye, Target->GetActorLocation() + Eye,
        ECC_Visibility, Query);
}

bool AOrcenFighter::CanAmbush(const AOrcenFighter* Target) const
{
    // Old reports and remembered identity alone leave room to reapproach.
    // A fresh private cue can be enough even if the target hasn't turned.
    if (!Target->Kind || !Target->IsAlive() || Target->IsAirborne() ||
        Target->Action != EOrcenAction::Idle ||
        Target->bHasContact || Target->IsListening() || Target->IsThreatAware() || Target->IsBystanderFleeing() ||
        (Target->IsGuard() && Target->bAlerted) || Target->CombatStep.Point.IsSet() ||
        (Target->bSearching && Target->MeleeInspectionLeft > 0.f))
        return false;
    const FVector Gap = Target->GetActorLocation() - GetActorLocation();
    if (!OrcenCombat::WithinArc(Target->GetActorForwardVector(),Gap,50.f) ||
        !OrcenCombat::WithinArc(GetActorForwardVector(),Gap,65.f)) return false;
    // Input can arrive before this observer has processed the latest step.
    if (Target->KnowsPlayerThreat() && Target->SensePlayer(this).HeardMovement()) return false;
    if (IsOnLadder())
        return !IsLadderAttacking() && LadderStaggerRemaining <= 0.f && !bLadderMounting && !LadderExit &&
            LadderPhase == OrcenGallery::LadderUpperGrip && Gap.Z > 0. &&
            Gap.Size2D() <= OrcenTuning().StealthReach && CanHitOnLadder(Target);
    if (FMath::Abs(Gap.Z)>34.) return false;
    const bool bLow = IsLowTakedown() || NeedsLowTakedown(Target);
    // A clear eye ray over a low obstacle is insufficient to reach the hold.
    return HasTakedownPath(Target, bLow) && ClearStep(GetActorLocation() +
        Gap.GetSafeNormal2D() * FMath::Max(0., Gap.Size2D() - TakedownHoldDistance), bLow);
}

void AOrcenFighter::FailTakedown(AOrcenFighter* Target)
{
    if (!Target || !Target->IsAlive()) return;
    const bool bLow = IsLowTakedown() || NeedsLowTakedown(Target);
    if (!bLow && !IsOnLadder()) SetCrouchedStance(false);
    // A moving guard can cross the step limit just before our next tick.
    // Allow one capsule radius of drift on a committed rush or grab, but
    // don't report the player's position across a wall or a sudden large gap.
    const FOrcenTuning& T = OrcenTuning();
    const double Range = Action == EOrcenAction::Idle ? T.KnifeReach :
        T.StealthReach + (ApproachingStealth() ? StepAllowance() : 0.) + Target->GetCapsuleComponent()->GetScaledCapsuleRadius();
    if (!IsAlive() || FVector::Dist2D(GetActorLocation(),Target->GetActorLocation()) > Range ||
        !HasTakedownPath(Target, bLow)) return;
    OrcenRecorder::Event(TEXT("takedown_failed"), *this, Target);
    const auto Perception = Target->SensePlayer(this);
    if (Action != EOrcenAction::Stealth && !IsLadderTakedown() && !Perception.bClear &&
        (Target->IsBystander() || Target->RecentThreatSound ||
            (Target->KnowsPlayerThreat() && Perception.HeardMovement()))) return;
    if (Target->IsBystander())
    {
        Target->BystanderWitness(this, Target);
        return;
    }
    // Only the intended victim identifies the player. Alert handles ordinary
    // calls and preserves each listener's own detection progress.
    Target->Awareness = 1.f;
    Target->bRecognizedPlayer = true;
    if (!Target->bHasContact) Target->Alert(this);
}

void AOrcenFighter::GrabForTakedown(AOrcenFighter* Target)
{
    bLowTakedown = IsLowTakedown() || NeedsLowTakedown(Target);
    if (bLowTakedown) SetCrouchedStance(true);
    Target->bLowTakedown = bLowTakedown;
    TakedownStart = GetActorLocation();
    HeldTarget = Target;
    Target->HeldBy = this;
    const float Seconds = FMath::Max(.1f, OrcenTuning().TakedownDuration);
    // Keep the climber's reversible traversal time and grip intact.
    if (IsOnLadder()) LadderTakedownDuration = Seconds;
    else SetAction(EOrcenAction::Stealth, Seconds);
    Target->SetAction(EOrcenAction::Held, Seconds);
}

void AOrcenFighter::CancelTakedown()
{
    if (AOrcenFighter* Attacker = HeldBy.Get())
    {
        Attacker->CancelTakedown();
        return;
    }

    AOrcenFighter* Target = HeldTarget.Get();
    HeldTarget.Reset();
    if (Target)
    {
        Target->HeldBy.Reset();
        if (Target->IsHeld() && Target->IsAlive()) Target->SetAction(EOrcenAction::Idle);
        FailTakedown(Target);
    }
    if (IsLadderTakedown())
    {
        LadderAttackSign = 0;
        LadderVictim.Reset();
    }
    else if (Action == EOrcenAction::Stealth && IsAlive()) SetAction(EOrcenAction::Idle);
}

void AOrcenFighter::AdvanceTakedown(float Dt)
{
    AOrcenFighter* Target = HeldTarget.Get();
    if (!Target || !Target->IsAlive() || !Target->IsHeld() || Target->HeldBy.Get() != this)
    {
        CancelTakedown();
        return;
    }
    // Approach from the selected rear angle. Sweeps keep both capsules on their side of cover.
    const FVector Guard = Target->GetActorLocation();
    const FVector Direction = (Guard - TakedownStart).GetSafeNormal2D();
    const float Approach = FMath::SmoothStep(0.f, .42f, ActionProgress());
    const double Distance = FMath::Max(0., (Guard - TakedownStart).Size2D() - TakedownHoldDistance);
    FVector Offset = TakedownStart + Direction * (Approach * Distance) - GetActorLocation();
    Offset.Z = 0.;
    if (IsLowTakedown() && !ClearStep(GetActorLocation() + Offset, true))
        return CancelTakedown();
    FHitResult Hit;
    AddActorWorldOffset(Offset, true, &Hit);
    if (IsLowTakedown() && Hit.bBlockingHit) return CancelTakedown();
    Face(Guard - GetActorLocation(), Dt);
    Target->Elapsed = Elapsed;
    if (Elapsed < Duration * TakedownImpactFraction) return;
    if (GetDistanceTo(Target) > 100.f || !HasTakedownPath(Target, IsLowTakedown()))
    {
        CancelTakedown();
        return;
    }

    ResolveTakedown(Target);
}

void AOrcenFighter::ResolveTakedown(AOrcenFighter* Target)
{
    // Detach before the victim changes state so the recovery plays to completion.
    HeldTarget.Reset();
    Target->HeldBy.Reset();
    const float Damage = OrcenTuning().TakedownDamage;
    OrcenRecorder::Event(TEXT("takedown"), *this, Target, FMath::Min(Target->HP, Damage));
    if (Target->SurvivesTakedown())
    {
        Target->HP -= Damage;
        Target->bSurvivedTakedown = true;
        FailTakedown(Target);
        Target->NotifyBystandersOfViolence(this);
        Target->SetAction(EOrcenAction::Stagger, .88f);
    }
    else Target->Kill(this);
}

float AOrcenFighter::Reach() const
{
    if (Kind) return Kind == 3 ? 195.f : Kind == 2 ? 136.f : 158.f;
    return Swing.KnifeReach + (Action == EOrcenAction::Counter ? 95.f : 0.f);
}

AOrcenFighter* AOrcenFighter::FindMeleeTarget(double Range) const
{
    AOrcenFighter* Best = nullptr;
    double BestScore = -DBL_MAX;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        AOrcenFighter* Victim = *It;
        if ((Kind == 0) == (Victim->Kind == 0) || !Victim->IsAlive()) continue;
        if (Action == EOrcenAction::Counter && CounterTarget.Get() != Victim) continue;
        const FVector Delta = Victim->GetActorLocation() - GetActorLocation();
        const double Distance = Delta.Size2D();
        if (Victim->IsOnLadder())
        {
            // Almost directly overhead, a few centimetres of offset should
            // not make a vertical cut require a full turn.
            if (!CanHitOnLadder(Victim) ||
                (Distance >= 39. && !OrcenCombat::WithinArc(GetActorForwardVector(), Delta, 60.f))) continue;
        }
        else if (Distance > Range || !OrcenCombat::WithinArc(GetActorForwardVector(), Delta, 60.f) ||
            !HasSight(Victim) || !HasMeleePath(Victim)) continue;
        if (Kind) { Best = Victim; break; }
        // Prefer a centred cut, with nearby opponents winning close calls.
        const double Score = GetActorForwardVector().Dot(Delta.GetSafeNormal2D()) - .25 * Distance / FMath::Max(1.,Range);
        if (!Best || Score > BestScore || (Score == BestScore &&
            (Victim->IsGuard() != Best->IsGuard() ? Victim->IsGuard() : Victim->GuardId < Best->GuardId)))
        {
            Best = Victim;
            BestScore = Score;
        }
    }
    return Best;
}

void AOrcenFighter::HitTest()
{
    // Spend the entire contact window on the first successful contact,
    // including when the first target dies or leaves the arc mid-swing.
    if (!Contacts.IsEmpty()) return;
    AOrcenFighter* Best = FindMeleeTarget(Reach());
    if (!Best) return;
    Contacts.Add(Best);
    const float Damage = Kind ? Swing.Enemies[Kind-1].Damage :
        Action == EOrcenAction::Counter ? Swing.CounterDamage : Swing.KnifeDamage;
    if (!Kind) OrcenRecorder::Event(TEXT("knife_contact"), *this, Best, Damage);
    Best->ReceiveHit(this, Damage);
}

void AOrcenFighter::ReceiveHit(AOrcenFighter* From, float Damage, bool bProjectile)
{
    if (!IsAlive() || !From || !From->IsAlive()) return;
    if (!bProjectile && Action == EOrcenAction::Parry &&
        OrcenCombat::WithinArc(GetActorForwardVector(), From->GetActorLocation() - GetActorLocation(), 70.f))
    {
        CounterTime = Swing.CounterWindow;
        CounterTarget = From;
        OrcenRecorder::Event(TEXT("parry"), *this, From, CounterTime);
        // Count successful deflections only. The second still earns a full
        // counter against its own attacker, and only another parry is gated.
        const double Now = GetWorld()->GetTimeSeconds();
        if (Now < ParryChainUntil)
        {
            ParryChainUntil = 0.;
            LastParryCooldown = Swing.ParryCooldown;
            ParryCooldownUntil = Now + LastParryCooldown;
            OrcenRecorder::Event(TEXT("parry_cooldown"), *this, From, LastParryCooldown);
        }
        else ParryChainUntil = Now + ParryChainSeconds;
        CameraKick = 1.6f;
        if (From->IsOnLadder()) From->StaggerOnLadder();
        else From->SetAction(EOrcenAction::Stagger, CounterTime + .22f);
        SetAction(EOrcenAction::Idle);
        DrawDebugSphere(GetWorld(), (From->GetActorLocation() + GetActorLocation()) * .5 + FVector(0,0,40),
            20.f, 8, FColor(255,240,150), false, .09f, 0, 2.f);
        return;
    }
    const float Multiplier = IncomingDamageMultiplier();
    if (Multiplier == 0.f)
    {
        OrcenRecorder::Event(OrcenTuning().bInvincible ? TEXT("invincible") : TEXT("dodge"), *this, From, Damage);
        return;
    }
    Damage *= Multiplier;
    if (Damage <= 0.f) return;
    // Kill releases a captive after HP reaches zero, so a fatal bolt
    // cannot make the victim identify the player and call for help.
    if (HeldTarget.IsValid() || (IsHeld() && Damage < HP)) CancelTakedown();
    if (!Kind) CameraKick = -1.8f * Multiplier;
    // A friendly bolt gives the guard no information about the player.
    else if (!From->Kind)
    {
        From->CameraKick = From->Action == EOrcenAction::Counter ? 1.5f : .7f;
        if (IsGuard())
        {
            // A surviving victim remembers who landed the knife hit.
            // Subsequent tracking still needs a clear view.
            if (From->IsOnLadder() || (!bProjectile && Damage < HP))
            {
                bRecognizedPlayer = true;
                Awareness = 1.f;
            }
            Alert(From);
            if (!bProjectile && !From->IsOnLadder() && !IsPriest()) MeleeInspectionLeft = InspectionDuration;
        }
    }
    HP = FMath::Max(0.f, HP - Damage);
    // A mathematically lethal fraction can leave a few millionths of a hit point.
    if (Multiplier < 1.f && HP <= UE_KINDA_SMALL_NUMBER) HP = 0.f;
    OrcenRecorder::Event(bProjectile ? TEXT("bolt_hit") : TEXT("hit"), *this, From, Damage);
    if (HP <= 0.f) { Kill(From); return; }
    // Taking damage must not strand the player halfway through the lid.
    if (IsUsingHideBox()) return;
    if (IsBystander()) BystanderWitness(From, this);
    if (!From->Kind && Kind) NotifyBystandersOfViolence(From);
    // A surviving attacker finishes the swing or cast, even on the first
    // frame of windup. Recovery is a separate action after contact ends.
    if (IsWindup() || Action == EOrcenAction::Strike || Action == EOrcenAction::Counter || IsLadderAttacking())
        return;
    if (IsOnLadder())
    {
        // A bolt can still knock a lone climber off. On shared rungs
        // keep the injured fighter on a grip instead of falling into another pawn.
        bool bKeepGrip = !bProjectile;
        if (bProjectile)
            for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
                if (*It != this && It->IsOnLadder()) { bKeepGrip = true; break; }
        if (bKeepGrip)
        {
            StaggerOnLadder();
            return;
        }
    }

    // Preserve each fighter's reaction to hits outside an attack.
    if (!Kind || Kind == 4 || IsClimbing() || (Kind != 3 && Action == EOrcenAction::Idle))
    {
        BufferedStrike = CounterTime = 0.f;
        SetCrouchedStance(false);
        SetAction(EOrcenAction::Stagger, Kind == 4 ? .38f : .18f);
        // A close hit gives a melee guard a direction to turn toward
        // during recoil. Parries and friendly bolts never supply that cue.
        bTurnAfterHit = IsGuard() && Kind <= 3 && !From->Kind && !bProjectile;
    }
}

bool AOrcenFighter::SeesViolence(const AOrcenFighter* Player, const AOrcenFighter* Victim) const
{
    if (!IsAlive() || IsHeld()) return false;
    auto Sees = [&](const AOrcenFighter* Subject)
    {
        const FVector Delta = Subject->GetActorLocation() - GetActorLocation();
        return OrcenVision::Evaluate(GetActorForwardVector(),Delta).Rate > 0.f && HasSight(Subject,true);
    };
    return Sees(Player) && Sees(Victim);
}

void AOrcenFighter::NotifyBystandersOfViolence(AOrcenFighter* Player) const
{
    if (!OrcenTuning().bEnableAI || !Player || Player->Kind || !Player->IsAlive()) return;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (*It == this || !It->CanReportViolence()) continue;
        if (It->SeesViolence(Player, this)) It->BystanderWitness(Player, this);
    }
}

void AOrcenFighter::Kill(AOrcenFighter* Killer)
{
    HP = Awareness = BoltTime = 0.f;
    if (IsBystander()) BystanderState = {};
    ParryChainUntil = ParryCooldownUntil = ParryTurnLeft = 0.;
    LastParryCooldown = CounterTime = 0.f;
    RollDeniedTime = ParryDeniedTime = 0.f;
    if (IsPriest())
    {
        StopHealing();
        Priest = {};
    }
    LeaveSearch();
    bAlerted = bSearching = false;
    // Check both participants at the instant of impact, before death clears
    // the victim's ladder pose. Hearing a call or finding a body later
    // never supplies a personal identification.
    if (OrcenTuning().bEnableAI && Kind && Killer && !Killer->Kind && Killer->IsAlive())
    {
        NotifyBystandersOfViolence(Killer);
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            AOrcenFighter* Observer = *It;
            if (!Observer->IsGuard() || !Observer->SeesViolence(Killer, this)) continue;
            Observer->Awareness = 1.f;
            Observer->bRecognizedPlayer = true;
            // Remember the death personally. NoticeBody still owns the
            // party's one-time search extension when it finds the body.
            if (IsGuard())
            {
                Observer->SeenBodies.Add(this);
                if (Observer->IsPriest()) Observer->ForgetGuardPosts(this);
            }
            OrcenRecorder::Event(TEXT("kill_witnessed"), *Observer, this);
            Observer->Alert(Killer);
        }
    }
    if (auto* Box = HideBox.Get())
    {
        Box->SetOpenAmount(0.f);
        HideBox.Reset();
        EntryWitnesses.Reset();
    }
    SetAction(EOrcenAction::Dead);
    if (IsAirborne())
    {
        // Keep floor collision until touchdown if the killing hit came mid-jump.
        GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
    }
    else
    {
        GetCharacterMovement()->DisableMovement();
        GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    Orb->SetVisibility(false);
    Halo->SetVisibility(false);
    CounterTarget.Reset();
}

// Slice the frame at action boundaries so even a long frame evaluates the contact window.
void AOrcenFighter::Advance(float Dt, AOrcenFighter* Player)
{
    // All listeners can sample the last completed movement until the next one.
    if (!Kind) LadderNoise.Reset();
    if (Action == EOrcenAction::EnterBox || Action == EOrcenAction::Hidden || Action == EOrcenAction::ExitBox)
        return AdvanceHideBox(Dt);
    // Ladder time is reversible and can remain fixed on a rung indefinitely.
    if (IsOnLadder()) return AdvanceLadder(Dt);
    // Both actors use the attacker's timeline, independent of pawn tick order.
    if (IsHeld())
    {
        if (!HeldBy.IsValid()) SetAction(EOrcenAction::Idle);
        return;
    }
    for (int32 Step = 0; Step < 8 && Dt > 0.f && Action != EOrcenAction::Idle && IsAlive(); ++Step)
    {
        if (bHoldingParry)
        {
            // Keep the blade at the end of the opening pose. Only charge
            // for time beyond the tap window, up to the instant of exhaustion.
            TurnParry();
            const float Slice = FMath::Min(Dt, ActionRemaining());
            const float BeforeDrain = Stamina;
            SpendStamina(Slice * ParryDrainRate());
            ParryDrained += BeforeDrain - Stamina;
            if (Stamina > 0.f) break;
            Dt -= Slice;
            CancelParryHold();
            continue;
        }
        const EOrcenAction Before = Action;
        const float Slice = FMath::Min(Dt, ActionRemaining());
        const float Previous = Elapsed;
        Elapsed += Slice;
        Dt -= Slice;
        // Charge only the committed action time, even when a frame also
        // reaches idle or starts a buffered swing.
        if (bSprintKnife && (!bExhausted || Stamina > 0.f))
            SpendStamina(OrcenTuning().SprintDrain * Slice);
        if (IsApproaching()) AdvanceApproach(Slice);
        else if (IsClimbing()) AdvanceClimb();
        else if (Action == EOrcenAction::Roll)
        {
            AddActorWorldOffset(RollDirection * (Swing.RollDistance * Slice / FMath::Max(.01f, Duration)), true);
        }
        else if (Action == EOrcenAction::Stealth && Previous < Duration * TakedownImpactFraction)
            AdvanceTakedown(Slice);
        else if (!KnifeHeading.IsZero() && (Action == EOrcenAction::Windup || Action == EOrcenAction::Recovery))
        {
            TurnKnife(Slice);
            if (Action == EOrcenAction::Windup) AdvanceKnifeCarry(Slice);
        }
        else if (Action == EOrcenAction::Parry) TurnParry();
        else if (Action == EOrcenAction::Stagger && bTurnAfterHit)
            TurnMelee(LastKnown-GetActorLocation(), Slice);
        else if (Action == EOrcenAction::Windup && Kind >= 1 && Kind <= 3)
            AdvanceMelee(Previous, Player);
        else if (Action == EOrcenAction::Strike && Kind != 4) HitTest();
        else if (Action == EOrcenAction::Counter)
        {
            // Close the extra counter reach before contact, stopping at the target's capsule.
            if (Previous < .12f && CounterTarget.IsValid() && !CounterTarget->IsOnLadder())
            {
                const FVector Gap = CounterTarget->GetActorLocation() - GetActorLocation();
                const double Travel = FMath::Min(FMath::Max(0., Gap.Size2D() - 100.), 95. * Slice / .12);
                AddActorWorldOffset(Gap.GetSafeNormal2D() * Travel, true);
            }
            if (Previous < .22f && Elapsed >= .12f) HitTest();
        }
        if (Before != Action || ActionRemaining() > SMALL_NUMBER) break;

        switch (Action)
        {
        case EOrcenAction::Windup:
            if (Kind == 4)
            {
                const FVector Hand = GetActorLocation() + FVector(0,0,OrcenCombat::CastingHeight(*this));
                BoltLocation = Hand + GetActorForwardVector() * BoltOffset;
                const FVector Direction = FRotator(BoltPitch,GetActorRotation().Yaw,0.).Vector();
                // Respect the final tell. A late obstruction can cancel the
                // release, never redirect it toward a player who dodged.
                if (OrcenCombat::BoltLane(*this,Player,Hand,BoltLocation,
                    BoltLocation+Direction*BoltAimDistance)==OrcenCombat::ELane::Ally)
                {
                    OrcenRecorder::Event(TEXT("bolt_withheld"), *this);
                    SetAction(EOrcenAction::Recovery,Swing.Enemies[3].Recovery);
                    break;
                }
                BoltVelocity = Direction * Swing.BoltSpeed;
                BoltDamage = Swing.Enemies[3].Damage;
                BoltTime = OrcenCombat::BoltLifetime;
                OrcenRecorder::Event(TEXT("bolt_fired"), *this, Player, Swing.BoltSpeed);
            }
            SetAction(EOrcenAction::Strike, .10f);
            break;
        case EOrcenAction::Strike:
            // Keep the committed miss, but don't queue another lunge into stone.
            // LastKnown is only refreshed by confirmed sightings.
            if (Kind == 2 && !bFollowup && Player && Player->IsAlive() &&
                CanStepIntoReach(LastKnown - GetActorLocation()))
                StartSwing(true,Player->IsOnLadder());
            else
            {
                // A corner picked before the attack may be behind us after the lunge.
                if (Kind && Kind != 4) RouteRefresh = 0.f;
                SetAction(EOrcenAction::Recovery, Kind ? Swing.Enemies[Kind-1].Recovery : Swing.KnifeRecovery);
            }
            break;
        case EOrcenAction::Parry:
            if (ParryKey.IsValid() && Stamina > 0.f)
            {
                bHoldingParry = true;
                OrcenRecorder::Event(TEXT("parry_hold"), *this, nullptr, ParryDrainRate());
            }
            else SetAction(EOrcenAction::Recovery, .30f);
            break;
        case EOrcenAction::Counter: SetAction(EOrcenAction::Recovery, .20f); break;
        default:
            SetAction(EOrcenAction::Idle);
            if (BufferedStrike > 0.f) { BufferedStrike = 0.f; Attack(); }
            break;
        }
    }
}

namespace OrcenRoutes
{
    // A guard ducks a stride before the leading lip and stands once the
    // trailing edge clears the capsule. Measure both directions because a
    // leg can start inside cover or end just beyond it.
    constexpr double DuckAhead = 70., WaypointReach = 35.;
    static FCollisionShape StandingShape() { return FCollisionShape::MakeCapsule(39.f,96.f); }

    static void AddPathPoint(TArray<FVector>& Path, FVector Point)
    {
        if (Path.IsEmpty() || Path.Last() != Point) Path.Add(Point);
    }

    static FVector HillCenter(FVector Point)
    {
        Point.Z = OrcenHills::Height(Point) + 98.;
        return Point;
    }

    static FVector HillDestination(FVector Point)
    {
        // Leave the fighter's footprint inside the courtyard walls.
        Point.X = FMath::Clamp(Point.X,-2350.,2350.);
        Point.Y = FMath::Clamp(Point.Y,-1660.,1660.);
        return HillCenter(Point);
    }

    static FCollisionQueryParams HillObstacleQuery(UWorld* World)
    {
        static TWeakObjectPtr<UWorld> CachedWorld;
        static TWeakObjectPtr<UPrimitiveComponent> Terrain;
        if (CachedWorld.Get() != World)
        {
            CachedWorld = World;
            Terrain.Reset();
            for (TActorIterator<AActor> It(World); It && !Terrain.IsValid(); ++It)
                for (UPrimitiveComponent* Component : TInlineComponentArray<UPrimitiveComponent*>(*It))
                    if (Component->ComponentHasTag(TEXT("OrcenHillTerrain")))
                    {
                        Terrain = Component;
                        break;
                    }
        }
        FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenHillObstacles),false);
        // The heightfield supplies the route's walkable surface. Still test
        // the real walls and other objects independently of that surface.
        if (Terrain.IsValid()) Query.AddIgnoredComponent(Terrain.Get());
        return Query;
    }

    static double HillWalk(UWorld* World, FVector From, FVector To, TArray<FVector>* Path = nullptr)
    {
        const auto Inside = [](FVector Point)
        {
            return !Point.ContainsNaN() && FMath::Abs(Point.X) <= 2362. && FMath::Abs(Point.Y) <= 1662.;
        };
        if (!Inside(From) || !Inside(To)) return DBL_MAX;
        const int32 Segments = FMath::Max(1,FMath::CeilToInt(FVector::Dist2D(From,To)/80.));
        TArray<FVector,TInlineAllocator<32>> GroundPath;
        GroundPath.Add(HillCenter(From));
        double Low = GroundPath[0].Z, High = Low;
        double Length = 0.;
        for (int32 I=1; I<=Segments; ++I)
        {
            const FVector Point = HillCenter(FMath::Lerp(From,To,double(I)/Segments));
            Length += FVector::Dist(GroundPath.Last(),Point);
            Low = FMath::Min(Low,Point.Z);
            High = FMath::Max(High,Point.Z);
            GroundPath.Add(Point);
        }
        if (World)
        {
            const auto Query = HillObstacleQuery(World);
            constexpr float Radius = 38.f, HalfHeight = 83.f;
            const auto Overlaps = [&](FVector A, FVector B, FCollisionShape Shape)
            {
                return A.Equals(B) ? World->OverlapBlockingTestByChannel(A,FQuat::Identity,ECC_Camera,Shape,Query) :
                    World->SweepTestByChannel(A,B,FQuat::Identity,ECC_Camera,Shape,Query);
            };
            // Most routes contain no obstacles. Use one swept envelope for
            // the whole path, checking its segments only near a possible hit.
            FVector A = From, B = To;
            A.Z = B.Z = (Low+High)*.5;
            if (Overlaps(A,B,FCollisionShape::MakeCapsule(Radius,HalfHeight+(High-Low)*.5)))
            {
                const auto Shape = FCollisionShape::MakeCapsule(Radius,HalfHeight);
                for (int32 I=1; I<GroundPath.Num(); ++I)
                    if (Overlaps(GroundPath[I-1],GroundPath[I],Shape)) return DBL_MAX;
            }
        }
        if (Path)
        {
            AddPathPoint(*Path,From);
            for (int32 I=1; I<Segments; ++I) AddPathPoint(*Path,GroundPath[I]);
            AddPathPoint(*Path,To);
        }
        return Length;
    }

    static double Slowdown(double Speed)
    {
        return FMath::Max(0., Speed / FMath::Max(1.f,OrcenTuning().CrouchSpeed) - 1.);
    }

    struct FWalk
    {
        double Length, Forward = 0., Reverse = 0.;
        double Cost(double Extra, bool bReverse = false) const
        {
            return Length + Extra*(bReverse ? Reverse : Forward);
        }
    };

    // Use the actual roof components, including rotated or adjoining pieces.
    // Sweeping from each end gives entry and exit even for partial crossings.
    static FWalk Measure(UWorld* World, FVector From, FVector To)
    {
        FWalk Walk{FVector::Dist2D(From,To)};
        if (!World || Walk.Length < UE_SMALL_NUMBER) return Walk;
        const FCollisionObjectQueryParams Roofs(OrcenCover::LowRoof);
        auto Sweep = [&](FVector A, FVector B, TArray<FHitResult>& Hits)
        {
            World->SweepMultiByObjectType(Hits,A,B,FQuat::Identity,Roofs,StandingShape());
            // Chaos can discard a penetrating start when movement is away
            // from the surface (even the small step down to a graph corner).
            // Restore those contacts at distance zero before joining spans.
            TArray<FOverlapResult> Initial;
            World->OverlapMultiByObjectType(Initial,A,FQuat::Identity,Roofs,StandingShape());
            for (const FOverlapResult& Touch : Initial)
            {
                if (Hits.ContainsByPredicate([&](const FHitResult& H)
                    { return H.Component == Touch.Component && H.Item == Touch.ItemIndex; })) continue;
                FHitResult Hit(0.f);
                Hit.Component = Touch.Component;
                Hit.Item = Touch.ItemIndex;
                Hits.Insert(Hit,0);
            }
        };
        TArray<FHitResult> In, Out;
        Sweep(From,To,In);
        if (In.IsEmpty()) return Walk;
        Sweep(To,From,Out);

        // A multi-sweep is ordered by entry time. Union overlapping ranges
        // before charging for crouching, including shared approach space.
        auto Covered = [&](const TArray<FHitResult>& Entries, const TArray<FHitResult>& Exits)
        {
            double Total = 0., Until = 0.;
            for (const FHitResult& Entry : Entries)
            {
                const FHitResult* Exit = Exits.FindByPredicate([&](const FHitResult& Hit)
                {
                    return Entry.Component == Hit.Component && Entry.Item == Hit.Item;
                });
                if (!Exit) continue;
                const double Start = FMath::Max(Until,Entry.Time*Walk.Length-DuckAhead);
                Until = FMath::Max(Until,(1.-Exit->Time)*Walk.Length);
                Total += FMath::Max(0.,Until-Start);
            }
            return Total;
        };
        Walk.Forward = Covered(In,Out);
        Walk.Reverse = Covered(Out,In);
        return Walk;
    }

    double DirectCost(UWorld* World, FVector From, FVector To, double Speed)
    {
        if (!(Speed>0.) || !FMath::IsFinite(Speed)) return DBL_MAX;
        if (OrcenHills::Enabled()) return HillWalk(World,From,To);
        if (World && !Clear(World,From,To,true)) return DBL_MAX;
        const double Extra = Slowdown(Speed);
        return Extra > 0. ? Measure(World,From,To).Cost(Extra) : FVector::Dist2D(From,To);
    }

    // The fighter retains its standing capsule against walls while ducking.
    // Check that footprint, then use the shorter profile for low roofs alone.
    static bool CrouchClear(UWorld* World, FVector From, FVector To, const FCollisionShape& Shape)
    {
        const FCollisionObjectQueryParams Roofs(OrcenCover::LowRoof);
        const FVector Lower(0, 0, OrcenCover::CrouchedClearance * .5 - 96.);
        const auto Low = FCollisionShape::MakeCapsule(Shape.GetCapsuleRadius(), OrcenCover::CrouchedClearance * .5);
        FCollisionResponseParams IgnoreRoof;
        IgnoreRoof.CollisionResponse.SetResponse(OrcenCover::LowRoof, ECR_Ignore);
        if (From.Equals(To))
            return !World->OverlapBlockingTestByChannel(From, FQuat::Identity, ECC_Camera, Shape,
                FCollisionQueryParams::DefaultQueryParam, IgnoreRoof) &&
                !World->OverlapAnyTestByObjectType(From + Lower, FQuat::Identity, Roofs, Low);
        return !World->SweepTestByChannel(From, To, FQuat::Identity, ECC_Camera, Shape,
            FCollisionQueryParams::DefaultQueryParam, IgnoreRoof) &&
            !World->SweepTestByObjectType(From + Lower, To + Lower, FQuat::Identity, Roofs, Low);
    }

    // The arena is built at runtime without a baked navmesh. Test the same solid
    // geometry used for movement and cache connections between cover corners.
    bool Clear(UWorld* World, FVector From, FVector To, bool bAllowCrouch)
    {
        if (OrcenHills::Enabled()) return HillWalk(World,From,To) != DBL_MAX;
        using namespace OrcenGallery;
        if (Contains(From) != Contains(To) && !StairSide(From) && !StairSide(To)) return false;
        if (Contains(From) && Contains(To))
        {
            // A clear horizontal sweep can cross the open stairwell or a gap
            // in the parapet. A route also needs actual walkway underneath.
            const int32 Segments = FMath::CeilToInt(FVector::Dist2D(From,To) / 40.);
            for (int32 I = 1; I < Segments; ++I)
                if (!Contains(FMath::Lerp(From,To,double(I)/Segments))) return false;
        }
        // The ladder allows the spawn camera through but blocks walking.
        // Include its actual collision when the segment passes the gate.
        const FBox Ladder(FVector(-InnerX-40.,LadderY-LadderHalf-40.,0.),
                          FVector(LadderFace+40.,LadderY+LadderHalf+40.,DeckZ+85.));
        const auto Shape = FCollisionShape::MakeCapsule(38.f, 83.f);
        if (FMath::LineBoxIntersection(Ladder, From, To, To-From) &&
            World->SweepTestByChannel(From, To, FQuat::Identity, ECC_PhysicsBody, Shape, OrcenCoverage::SightQuery(World)))
            return false;
        // Both endpoints are already projected onto supported surfaces.
        // Flattening elevated endpoints would place the sweep inside stone.
        From.Z = FMath::Max(98., From.Z);
        To.Z = FMath::Max(98., To.Z);
        const bool bBlocked = From.Equals(To) ?
            World->OverlapBlockingTestByChannel(From, FQuat::Identity, ECC_Camera, Shape) :
            World->SweepTestByChannel(From, To, FQuat::Identity, ECC_Camera, Shape);
        if (bBlocked) return bAllowCrouch && CrouchClear(World, From, To, Shape);
        if (bAllowCrouch) return true;
        // The shorter walk probe clears stair risers, but a low roof must
        // clear the fighter's full standing height before walking upright.
        const FCollisionObjectQueryParams Roofs(OrcenCover::LowRoof);
        return From.Equals(To) ?
            !World->OverlapAnyTestByObjectType(From,FQuat::Identity,Roofs,StandingShape()) :
            !World->SweepTestByObjectType(From,To,FQuat::Identity,Roofs,StandingShape());
    }

    struct FMap
    {
        TWeakObjectPtr<UWorld> Owner;
        TArray<FVector> Corners;
        struct FLink { int32 Index; FWalk Incoming; };
        TArray<TArray<FLink>> Links;
        struct FTree
        {
            FVector Goal;
            double Extra;
            bool bReverse;
            TArray<double> Cost;
            TArray<int32> Next;
        };
        TArray<FVector> Landings;
        TArray<FTree> CachedTrees;

        void RoofCorners(UWorld* World, const FBox& Roof)
        {
            const FVector Center = Roof.GetCenter();
            // Keep mouth waypoints outside the whole duck approach. A point
            // partway along it would split the slowdown across two legs and
            // make backtracking to the lip look cheaper than continuing.
            const double Approach = DuckAhead + StandingShape().GetCapsuleRadius();
            TArray<FVector, TInlineAllocator<5>> Candidates{Center};
            for (double Side : {-1.,1.})
            {
                Candidates.Add(Center + FVector(Side * (Roof.GetExtent().X + Approach), 0, 0));
                Candidates.Add(Center + FVector(0, Side * (Roof.GetExtent().Y + Approach), 0));
            }
            for (FVector Point : Candidates)
            {
                // Project each open side and the space below the roof onto
                // its floor. Solid panels are removed by the clearance check.
                Point.Z = Roof.Min.Z - 1.;
                FHitResult Floor;
                if (!World->LineTraceSingleByChannel(Floor, Point, Point - FVector(0,0,250.), ECC_Camera) ||
                    Floor.ImpactNormal.Z < .7) continue;
                Point.Z = Floor.ImpactPoint.Z + 98.;
                Corners.AddUnique(Point);
            }
        }

        void GroundCorners(UWorld* World)
        {
            using namespace OrcenGallery;
            TArray<FBox> Blocks;
            // Treads share a single footprint in the ground-level graph.
            Blocks.Emplace(FVector(OrcenDais::West, OrcenDais::Center-OrcenDais::HalfWidth, 0),
                FVector(OrcenDais::East, OrcenDais::Center+OrcenDais::HalfWidth, 120));
            for (TActorIterator<AActor> It(World); It; ++It)
            {
                if (It->IsA<AOrcenHideBox>()) Blocks.Add(It->GetComponentsBoundingBox());
                for (auto* Group : TInlineComponentArray<UInstancedStaticMeshComponent*>(*It))
                {
                    if (!Group->GetStaticMesh() || !Group->IsCollisionEnabled() || Group->ComponentHasTag(TEXT("OrcenStair"))) continue;
                    for (int32 I = 0; I < Group->GetInstanceCount(); ++I)
                    {
                        FTransform Pose;
                        if (!Group->GetInstanceTransform(I, Pose, true)) continue;
                        const FBox Box = Group->GetStaticMesh()->GetBoundingBox().TransformBy(Pose);
                        if (Group->GetCollisionObjectType() == OrcenCover::LowRoof) RoofCorners(World, Box);
                        if (Box.Max.Z < 10 || Box.Min.Z > 185 || Box.GetSize().GetMax() > 2000.) continue;
                        if (OrcenDais::Height(Box.GetCenter()) > 0.) continue;
                        const FVector Mid = Box.GetCenter();
                        const double Along = Mid.Y < 0. ? -Mid.X : Mid.X;
                        if (FMath::Abs(Mid.Y) >= InnerY-30. && Along >= StairStart-30. && Along <= StairEnd+30.) continue;
                        FBox* Existing = Blocks.FindByPredicate([&](const FBox& B)
                        {
                            return FVector::DistSquared2D(B.GetCenter(), Box.GetCenter()) < 1.;
                        });
                        if (Existing) *Existing += Box;
                        else Blocks.Add(Box);
                    }
                }
            }
            for (const FBox& B : Blocks)
                for (double X : {B.Min.X - 75., B.Max.X + 75.})
                    for (double Y : {B.Min.Y - 75., B.Max.Y + 75.})
                    {
                        // The dais leaves a 95 cm passage beside the old tomb.
                        // Centre its two waypoints so a full capsule fits.
                        constexpr double Edge = OrcenDais::Center + OrcenDais::HalfWidth;
                        if (X >= OrcenDais::West && X <= OrcenDais::East && Y > Edge && Y-Edge < 39.)
                            Y = (Edge + B.Min.Y) * .5;
                        Corners.Add(FVector(X,Y,98));
                    }
            // Both stair flights are solid from the courtyard. Route around
            // their ends, never select a tread as a ground-level shortcut.
            for (double Side : {-1.,1.})
            {
                Corners.Add(StairFoot(Side));
                for (double X : {StairStart - 90., StairEnd + 90.})
                    Corners.Add(FVector(X*Side, (InnerY-74.)*Side, 98.));
            }
            // Sample outside the stair envelopes instead of pathfinding
            // around each individual riser or wedge.
            for (const auto& F : OrcenStairs::Flights())
            {
                Corners.Add(F.Foot);
                const FBox Box = F.Bounds.ExpandBy(75.);
                for (double X : {Box.Min.X, Box.Max.X})
                    for (double Y : {Box.Min.Y, Box.Max.Y}) Corners.Add({X,Y,98.});
                if (F.bSpiral)
                    for (int32 I=0; I<12; ++I)
                    {
                        const FVector Dir = FRotator(0.,30.*I,0.).Vector();
                        Corners.Add(F.Center+Dir*(FVector::Dist2D(F.Center,F.Steps[0].Start)+F.Width*.5+75.)+FVector(0,0,98));
                    }
            }
            for (double X : {-InnerX-75., LadderFace+75.})
                for (double Y : {LadderY-LadderHalf-66.,LadderY+LadderHalf+66.})
                    Corners.Add(FVector(X,Y,98.));
        }

        void Build(UWorld* World, bool bGallery)
        {
            using namespace OrcenGallery;
            Owner = World;
            Corners.Reset();
            Links.Reset();
            if (!bGallery) GroundCorners(World);
            else
            {
                for (const auto& F : OrcenStairs::Flights()) Corners.Add(F.Top);
                // The outer aisle connects both sides of each stairwell.
                for (double Side : {-1.,1.})
                {
                    for (double X : {-2180.,2180.,StairStart-110.,StairEnd+110.})
                        Corners.Add(FVector(X*Side, (StairBack+168.)*Side, DeckZ+98.));
                    Corners.Add(StairTop(Side));
                    Corners.Add(FVector((StairStart-110.)*Side, StairY*Side, DeckZ+98.));
                }
            }
            Corners.RemoveAll([World](FVector Point)
            {
                const auto Shape = FCollisionShape::MakeCapsule(39.f,96.f);
                return World->OverlapBlockingTestByChannel(Point,FQuat::Identity,ECC_Camera,Shape) &&
                    !CrouchClear(World, Point, Point, Shape);
            });
            Links.SetNum(Corners.Num());
            for (int32 I = 0; I < Corners.Num(); ++I)
                for (int32 J = 0; J < I; ++J)
                    if (Clear(World, Corners[I], Corners[J], true))
                    {
                        FWalk Leg = Measure(World,Corners[J],Corners[I]);
                        Links[I].Add(FLink{J,Leg});
                        Swap(Leg.Forward,Leg.Reverse);
                        Links[J].Add(FLink{I,Leg});
                    }

            // Only fixed landings share trees. Reprice on a speed change
            // using stored geometry, without baking tuning into the graph.
            Landings.Reset();
            for (const FCrossing& Crossing : Crossings())
                Landings.Add(bGallery ? Crossing.Top : Crossing.Foot);
            CachedTrees.Reset();
        }

        FTree PathsTo(UWorld* World, FVector Goal, double Extra, bool bReverse, bool bRetestLinks = false) const
        {
            FTree Tree;
            Tree.Goal = Goal;
            Tree.Extra = Extra;
            Tree.bReverse = bReverse;
            Tree.Cost.Reserve(Corners.Num());
            Tree.Next.Init(INDEX_NONE,Corners.Num());
            for (const FVector& Corner : Corners)
                Tree.Cost.Add(Clear(World,Corner,Goal,true) ? Measure(World,Corner,Goal).Cost(Extra,bReverse) : DBL_MAX);
            TBitArray<> Done(false,Corners.Num());
            for (;;)
            {
                int32 I = INDEX_NONE;
                for (int32 J = 0; J < Corners.Num(); ++J)
                    if (!Done[J] && Tree.Cost[J] < (I == INDEX_NONE ? DBL_MAX : Tree.Cost[I])) I = J;
                if (I == INDEX_NONE || Tree.Cost[I] == DBL_MAX) return Tree;
                Done[I] = true;
                for (const FLink& Link : Links[I])
                {
                    const int32 J = Link.Index;
                    const double Via = Tree.Cost[I] + Link.Incoming.Cost(Extra,bReverse);
                    if (Via >= Tree.Cost[J] || (bRetestLinks && !Clear(World,Corners[J],Corners[I],true))) continue;
                    Tree.Cost[J] = Via;
                    Tree.Next[J] = I;
                }
            }
        }

        double BestWalk(UWorld* World, FVector From, FVector To, double Speed, double Direct, FVector* First,
            TArray<FVector>* Path)
        {
            check(Owner.Get() == World);
            // For departures from a fixed landing, solve back to that
            // landing using the opposite direction of every edge.
            const bool bReverse = !First && Landings.Contains(From) && !Landings.Contains(To);
            if (bReverse) Swap(From,To);
            const double Extra = Slowdown(Speed);
            FTree Local;
            FTree* Tree = &Local;
            if (Landings.Contains(To))
            {
                Tree = CachedTrees.FindByPredicate([&](const FTree& T)
                    { return T.Goal == To && T.bReverse == bReverse && T.Extra == Extra; });
                if (!Tree)
                {
                    // Bound the cache even when the debug sliders are moving.
                    if (CachedTrees.Num() >= 8*Landings.Num()) CachedTrees.Reset();
                    Tree = &CachedTrees.Add_GetRef(PathsTo(World,To,Extra,bReverse));
                }
            }
            else Local = PathsTo(World,To,Extra,bReverse);
            for (int32 Attempt=0; ; ++Attempt)
            {
                double Best = Direct;
                int32 Corner = INDEX_NONE;
                for (int32 I=0; I<Corners.Num(); ++I)
                {
                    const double Leg = FVector::Dist2D(From,Corners[I]);
                    if (Tree->Cost[I] + Leg >= Best || Leg < UE_SMALL_NUMBER) continue;
                    // Do not reselect a waypoint movement already considers
                    // reached when the next destination is accessible.
                    if (Direct != DBL_MAX && Leg < WaypointReach) continue;
                    // Never split a straight, traversable segment merely to
                    // shorten the measured duck approach at a waypoint.
                    if (Direct != DBL_MAX && FMath::IsNearlyEqual(Leg + FVector::Dist2D(Corners[I],To),
                        FVector::Dist2D(From,To),.01)) continue;
                    if (!Clear(World,From,Corners[I],true)) continue;
                    const double Via = Tree->Cost[I] + Measure(World,From,Corners[I]).Cost(Extra,bReverse);
                    if (Via < Best)
                    {
                        Best = Via;
                        Corner = I;
                    }
                }
                // Even a cached walk must still pass every sweep. If a new
                // obstruction appeared, solve again without the blocked links.
                int32 I = Corner;
                while (I != INDEX_NONE)
                {
                    const int32 J = Tree->Next[I];
                    if (!Clear(World,Corners[I],J==INDEX_NONE ? To : Corners[J],true)) break;
                    I = J;
                }
                if (I == INDEX_NONE || Attempt>0)
                {
                    if (I != INDEX_NONE || Best==DBL_MAX) return DBL_MAX;
                    if (First) *First = Corner==INDEX_NONE ? To : Corners[Corner];
                    if (Path)
                    {
                        TArray<int32,TInlineAllocator<16>> Route;
                        for (int32 At=Corner; At!=INDEX_NONE; At=Tree->Next[At]) Route.Add(At);
                        AddPathPoint(*Path,bReverse ? To : From);
                        for (int32 J=0; J<Route.Num(); ++J)
                            AddPathPoint(*Path,Corners[Route[bReverse ? Route.Num()-1-J : J]]);
                        AddPathPoint(*Path,bReverse ? From : To);
                    }
                    return Best;
                }
                Local = PathsTo(World,To,Extra,bReverse,true);
                Tree = &Local;
            }
        }
    };

    FMap& GetMap(UWorld* World, bool bGallery = false)
    {
        static FMap FloorMap, GalleryMap;
        FMap& Map = bGallery ? GalleryMap : FloorMap;
        if (Map.Owner.Get() != World) Map.Build(World,bGallery);
        return Map;
    }

    const TArray<FVector>& GetCorners(UWorld* World, bool bGallery)
    {
        if (OrcenHills::Enabled())
        {
            static const TArray<FVector> NoObstacles;
            return NoObstacles;
        }
        return GetMap(World,bGallery).Corners;
    }

    static double Walk(UWorld* World, FVector From, FVector To, double Speed, FVector* First, TArray<FVector>* Path)
    {
        if (First) *First = From;
        if (!(Speed > 0.) || !FMath::IsFinite(Speed)) return DBL_MAX;
        if (OrcenHills::Enabled())
        {
            const double Distance = HillWalk(World,From,To,Path);
            if (First && Distance != DBL_MAX) *First = HillCenter(To);
            return Distance;
        }
        const double Direct = DirectCost(World,From,To,Speed);
        if (!World || Direct <= FVector::Dist2D(From,To))
        {
            if (First) *First = To;
            if (Path && Direct != DBL_MAX)
            {
                AddPathPoint(*Path,From);
                AddPathPoint(*Path,To);
            }
            return Direct;
        }
        return GetMap(World,OrcenGallery::Contains(From)).BestWalk(World,From,To,Speed,Direct,First,Path);
    }

    double WalkingDistance(UWorld* World, FVector From, FVector To, double Speed, FVector* First)
    {
        return Walk(World,From,To,Speed,First,nullptr);
    }

    // A stationary target on a prayer desk or tomb may occupy the nearest
    // landing. Find room for a guard at the foot of one unobstructed edge.
    FVector FindClimbFoot(UWorld* World, FVector Pos, FVector Goal, FVector Previous)
    {
        double Best = DBL_MAX;
        FVector Choice = FVector::ZeroVector;
        for (FVector Out : {FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector, -FVector::RightVector})
        {
            for (double Distance = 52.; Distance <= 460.; Distance += 28.)
            {
                FVector Foot = Goal + Out * Distance;
                Foot.Z = 98.;
                if (World->OverlapBlockingTestByChannel(Foot, FQuat::Identity, ECC_Camera,
                    FCollisionShape::MakeCapsule(43.f,96.f))) continue;
                const FVector Probe(Foot.X,Foot.Y,Goal.Z-106.);
                if (!World->LineTraceTestByChannel(Probe, Probe-Out*90., ECC_Camera)) break;
                double Cost = FVector::Dist2D(Foot,Pos);
                if (!Clear(World,Pos,Foot)) Cost += 300.;
                if (FVector::Dist2D(Previous,Foot) < 50.) Cost += 600.;
                if (Cost < Best) { Best = Cost; Choice = Foot; }
                break;
            }
        }
        return Choice;
    }
}

namespace OrcenGallery
{
    struct FPassage
    {
        int32 Route;
        double Distance;
        FVector Approach;
    };

    double LadderCongestionSeconds(UWorld* World, const AOrcenFighter& Moving, bool bDescending, double ApproachTime)
    {
        const int32 Direction = bDescending ? -1 : 1;
        double Delay = 0.;
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        {
            const AOrcenFighter& Climber = **It;
            if (&Climber == &Moving || !Climber.IsAlive() || !Climber.IsOnLadder()) continue;
            const int32 OtherDirection = Climber.LadderTravelDirection();
            const double ToEntry = Climber.LadderSecondsToEnd(bDescending);
            const double Headway = (Moving.GetSimpleCollisionHalfHeight() + Climber.GetSimpleCollisionHalfHeight()) / RungSpeed;
            const bool bOpposing = OtherDirection == -Direction;
            // A following climber needs space behind the occupied rung.
            // Opposing traffic can cost a full wait for the entry to clear.
            double Occupied = bOpposing ? ToEntry + Headway : Headway - ToEntry;
            if (Climber.LadderBlocked() || Climber.IsLadderAttacking() || OtherDirection == 0)
            {
                // Estimate another wait based on how long movement has
                // already been stopped. Travel to the obstruction can run
                // in parallel for allies heading the same way.
                Occupied += Climber.LadderBlockedSeconds() + Headway;
            }
            Delay = FMath::Max(Delay,Occupied - ApproachTime);
        }
        return Delay;
    }

    // Approach and departure can have quite different detours. Walk both
    // endpoints toward their fixed landing so all guards reuse its paths.
    FPassage BestPassage(UWorld* World, FVector From, FVector To, double Speed, bool bAllowLadder,
        const AOrcenFighter* Moving = nullptr, int32 Current = 0)
    {
        const bool bDescending = Contains(From);
        FPassage Best{0, DBL_MAX, To};
        if (!(Speed > 0.) || !FMath::IsFinite(Speed)) return Best;
        for (const FCrossing& Crossing : Crossings())
        {
            if (!bAllowLadder && Crossing.IsLadder()) continue;
            const FVector Entry = bDescending ? Crossing.Top : Crossing.Foot;
            const FVector Exit = bDescending ? Crossing.Foot : Crossing.Top;
            FVector First;
            const double In = OrcenRoutes::WalkingDistance(World,From,Entry,Speed,&First);
            if (In == DBL_MAX) continue;
            // A report on a raised structure has a separate final climb.
            // Price the walk to its accessible edge, just as GoTowards does.
            FVector Approach = To;
            if (World && bDescending && To.Z > 110.)
            {
                if (OrcenDais::Height(To) > 0.) Approach = FVector(OrcenDais::East+75.,OrcenDais::Center,98.);
                else
                {
                    const FVector Foot = OrcenRoutes::FindClimbFoot(World,Exit,To,FVector::ZeroVector);
                    if (!Foot.IsZero()) Approach = Foot;
                }
            }
            const double Out = OrcenRoutes::WalkingDistance(World,Exit,Approach,Speed);
            if (Out == DBL_MAX) continue;
            const double ApproachTime = ApproachSeconds(In,Speed,Crossing.IsLadder());
            double Seconds = ApproachTime + Crossing.Seconds(Speed);
            if (Moving && Crossing.IsLadder())
                Seconds += LadderCongestionSeconds(World,*Moving,bDescending,ApproachTime);
            if (Moving && In>0.)
            {
                // Redirecting existing velocity costs acceleration time. At
                // rest there is no penalty for changing to a faster route.
                const FVector Velocity = Moving->GetVelocity();
                const double Forward = Velocity.Dot((First-From).GetSafeNormal2D());
                Seconds += FMath::Max(0.,Velocity.Size2D()-Forward) /
                    FMath::Max(1.f,Moving->GetCharacterMovement()->GetMaxAcceleration());
            }
            const double Cost = Seconds*Speed + Out + FVector::Dist(Approach,To);
            if (Cost < Best.Distance || (Crossing.Id==Current && FMath::IsNearlyEqual(Cost,Best.Distance)))
                Best = {Crossing.Id,Cost,Approach};
        }
        return Best;
    }

    double TravelDistance(UWorld* World, FVector From, FVector To, double Speed, bool bAllowLadder)
    {
        if (!(Speed > 0.) || !FMath::IsFinite(Speed)) return DBL_MAX;
        if (OrcenHills::Enabled()) return OrcenRoutes::WalkingDistance(World,From,To,Speed);
        const int32 Here = StairSide(From), There = StairSide(To);
        auto FlightTime = [Speed](int32 Id, FVector Start, FVector End)
        {
            if (const auto* F = OrcenStairs::Find(Id)) return F->Seconds(Start,End,Speed);
            return StairSeconds(Start,End,Speed);
        };
        if (Here && Here == There) return FlightTime(Here,From,To)*Speed;
        if (Here || There)
        {
            // Continue the flight already underfoot. A goal on the treads
            // only needs the portion between its entrance and that tread.
            const FVector A = Here ? (Contains(To) ? StairTop(Here) : StairFoot(Here)) : From;
            const FVector B = There ? (Contains(From) ? StairTop(There) : StairFoot(There)) : To;
            const double Walk = OrcenRoutes::WalkingDistance(World,A,B,Speed);
            if (Walk == DBL_MAX) return DBL_MAX;
            return (FlightTime(Here,From,A) + FlightTime(There,B,To) +
                (There ? ApproachSeconds(Walk,Speed,false) : Walk/Speed))*Speed;
        }
        if (Contains(From)==Contains(To)) return OrcenRoutes::WalkingDistance(World,From,To,Speed);
        return BestPassage(World,From,To,Speed,bAllowLadder).Distance;
    }

    double TravelLowerBound(FVector From, FVector To, double Speed)
    {
        return TravelDistance(nullptr,From,To,Speed);
    }
}

namespace OrcenRoutes
{
    static void AppendFlight(int32 Id, FVector From, FVector To, TArray<FVector>& Path)
    {
        using namespace OrcenGallery;
        AddPathPoint(Path,From);
        if (const auto* Flight = OrcenStairs::Find(Id))
        {
            const double Start = Flight->Progress(From), End = Flight->Progress(To);
            const bool bUp = End >= Start;
            const double Lower = FMath::Min(Start,End), Upper = FMath::Max(Start,End);
            if (Upper-Lower > UE_SMALL_NUMBER)
            {
                AddPathPoint(Path,Flight->Point(Start));
                for (int32 I=0; I<Flight->Path.Num(); ++I)
                {
                    const int32 Index = bUp ? I : Flight->Path.Num()-1-I;
                    if (Flight->Lengths[Index] > Lower && Flight->Lengths[Index] < Upper)
                        AddPathPoint(Path,Flight->Path[Index]);
                }
                AddPathPoint(Path,Flight->Point(End));
            }
        }
        else if (Id == ViaLadder)
        {
            const bool bUp = From.Z < To.Z;
            const FVector Rungs(RungX,LadderY,GalleryStandOffset);
            const FVector Rim = Rungs + FVector(0.,0.,DeckZ+LipClearance);
            AddPathPoint(Path,bUp ? Rungs : Rim);
            AddPathPoint(Path,bUp ? Rim : Rungs);
        }
        else
        {
            const double Start = From.X*Id, End = To.X*Id;
            const int32 Treads = FMath::RoundToInt((StairEnd-StairStart)/Tread);
            for (int32 I=0; I<Treads; ++I)
            {
                const int32 Index = End >= Start ? I : Treads-1-I;
                const double Along = StairStart+(Index+.5)*Tread;
                if (Along > FMath::Min(Start,End) && Along < FMath::Max(Start,End))
                    AddPathPoint(Path,FVector(Along*Id,StairY*Id,GalleryStandOffset+(Index+1)*Riser));
            }
        }
        AddPathPoint(Path,To);
    }

    bool ForecastPath(UWorld* World, FVector From, FVector To, double Speed, TArray<FVector>& Out)
    {
        using namespace OrcenGallery;
        Out.Reset();
        if (!World || !(Speed > 0.) || !FMath::IsFinite(Speed) || From.ContainsNaN() || To.ContainsNaN())
            return false;
        if (OrcenHills::Enabled()) return HillWalk(World,From,To,&Out) != DBL_MAX;
        const int32 Here = StairSide(From), There = StairSide(To);
        const bool bFromDeck = Contains(From), bToDeck = Contains(To);
        if (Here && Here == There)
        {
            AppendFlight(Here,From,To,Out);
            return true;
        }
        if (Here || There || bFromDeck == bToDeck)
        {
            const FVector Exit = Here ? (bToDeck ? StairTop(Here) : StairFoot(Here)) : From;
            const FVector Entry = There ? (bFromDeck ? StairTop(There) : StairFoot(There)) : To;
            if (Here) AppendFlight(Here,From,Exit,Out);
            if (Walk(World,Exit,Entry,Speed,nullptr,&Out) != DBL_MAX)
            {
                if (There) AppendFlight(There,Entry,To,Out);
                return true;
            }
        }
        else
        {
            const auto Passage = BestPassage(World,From,To,Speed,true);
            const FCrossing* Crossing = Crossings().FindByPredicate([&](const FCrossing& Candidate)
                { return Candidate.Id == Passage.Route; });
            if (Crossing && Passage.Approach == To)
            {
                const FVector Entry = bFromDeck ? Crossing->Top : Crossing->Foot;
                const FVector Exit = bFromDeck ? Crossing->Foot : Crossing->Top;
                if (Walk(World,From,Entry,Speed,nullptr,&Out) != DBL_MAX)
                {
                    AppendFlight(Crossing->Id,Entry,Exit,Out);
                    if (Walk(World,Exit,To,Speed,nullptr,&Out) != DBL_MAX) return true;
                }
            }
        }
        Out.Reset();
        return false;
    }
}

double AOrcenFighter::PostDistance(FVector Goal, float Speed) const
{
    return OrcenGallery::TravelDistance(GetWorld(),GetActorLocation(),Goal,Speed,!Priest.bUnsafeLadder);
}

// Returns true on the treads, where walking and step-up collision replace
// straight capsule sweeps. On either landing the relevant floor graph routes
// to the entrance, even when the final destination is directly overhead.
bool AOrcenFighter::GalleryRoute(FVector& Goal, float& Speed, float Dt)
{
    using namespace OrcenGallery;
    const FVector Pos = GetActorLocation();
    const int32 Here = StairSide(Pos), There = StairSide(Goal);
    const bool bUpper = Contains(Pos), bTargetUpper = Contains(Goal);
    const bool bUp = Here ? bTargetUpper : !bUpper;
    const bool bAllow = !Priest.bUnsafeLadder;
    PassageRefresh -= Dt;
    if (!Here && !There && bUpper == bTargetUpper)
    {
        if (ActivePassage) RouteRefresh = 0.f;
        ActivePassage = 0;
    }
    else if (Here || There || !ActivePassage || bUp != bAscending || PassageRefresh <= 0.f ||
        !Goal.Equals(PassageGoal) || Speed != PassageSpeed || bAllow != bLadderAllowed)
    {
        // Follow a flight already entered. Otherwise react to a changed
        // report immediately and periodically reprice the remaining walks.
        const int32 Route = Here ? Here : There ? There :
            BestPassage(GetWorld(),Pos,Goal,Speed,bAllow,this,ActivePassage).Route;
        if (Route != ActivePassage || bAscending != bUp)
        {
            RouteRefresh = 0.f;
            ActivePassage = Route;
            bAscending = bUp;
        }
        PassageGoal = Goal;
        PassageSpeed = Speed;
        bLadderAllowed = bAllow;
        PassageRefresh = .20f;
        if (!Route) Goal = Pos;
    }

    const FVector Mount = bUpper ? LadderTop() : LadderFoot();
    const double Distance = FVector::Dist(Pos, Mount);
    if (!ActivePassage) return false;
    if (ActivePassage == ViaLadder)
    {
        if (Distance < LadderApproachRadius) Speed = FMath::Min(Speed,LadderApproachSpeed);
        bool bWaitAside = false;
        // Keep this landing free for the guard making the mount or actively
        // backing out here. A climber farther up does not reserve the rungs.
        if (Distance < 180.)
        {
            bWaitAside = !CanJoinLadder(bUpper);
            const int32 ExitDirection = bUpper ? 1 : -1;
            const double ReachToRungs = FMath::Abs(Mount.X-RungX);
            for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
            {
                if (*It == this || !It->Kind || !It->IsAlive()) continue;
                if (It->IsOnLadder())
                {
                    // A capsule crossing the diagonal at this mouth can
                    // still be outside the sweep from the rungs to the grip.
                    const bool bMountingHere = It->bLadderMounting && It->LadderTravelDirection() == -ExitDirection;
                    const bool bDismountingHere = It->LadderExit == ExitDirection;
                    const double Clearance = ReachToRungs + GetSimpleCollisionRadius() + It->GetSimpleCollisionRadius();
                    if ((bMountingHere || bDismountingHere) &&
                        FVector::DistSquared(It->GetActorLocation(),Mount) <= FMath::Square(Clearance))
                        bWaitAside = true;
                    continue;
                }
                // Two approaching shoulders can pin each other just short
                // of the grab. Leave the last stride to the closer guard.
                if (It->ActivePassage == ViaLadder && It->Action == EOrcenAction::Idle)
                {
                    const double Other = FVector::Dist(It->GetActorLocation(),Mount);
                    if (Other < 105. && (Other < Distance || (Other == Distance && It->GuardId < GuardId)))
                        bWaitAside = true;
                }
            }
        }
        if (!bWaitAside && Distance < (bUpper ? 30. : 60.) && GetCharacterMovement()->IsMovingOnGround())
        {
            FOrcenClimb Path;
            if (FindGalleryMove(Pos, -FVector::ForwardVector, Path, &bWaitAside))
            {
                ActivePassage = 0;
                RouteRefresh = 0.f;
                RoutePoint = Path.Landing;
                CommitClimb(Path);
                return false;
            }
        }
        Goal = bWaitAside ?
            Mount + FVector(bUpper ? 0. : 20., Pos.Y < Mount.Y ? (bUpper ? -125. : -110.) : 135., 0) : Mount;
        return false;
    }
    const int32 Side = ActivePassage;
    const FVector Entrance = bUp ? StairFoot(Side) : StairTop(Side);
    if (const auto* Flight = OrcenStairs::Find(Side))
    {
        // Enter from the floor, then steer a short distance ahead around
        // the bends. A target partway up the same flight can reverse course.
        const double Gap = FVector::Dist2D(Pos,Entrance);
        const bool bAtMouth = Gap <= 65. ||
            (Gap < StairLanding+10. && FVector::Dist2D(Pos,Flight->Point(Flight->Progress(Pos))) < 42.);
        if (Here != Side && !bAtMouth)
        {
            Goal = Entrance;
            if (Gap < StairApproachRadius) Speed = FMath::Min(Speed,StairApproachSpeed);
            return false;
        }
        const FVector End = There == Side ? Goal : bUp ? Flight->Top : Flight->Foot;
        Goal = Flight->Ahead(Pos,End,86.);
        Speed = Flight->MoveSpeed(Pos,Goal,Speed);
        return true;
    }
    const double Along = Pos.X * Side;
    const bool bAligned = FMath::Abs(Pos.Y - Entrance.Y) < 52. &&
        (bUp ? Along <= StairStart && Along > StairStart-210. : Along >= StairEnd && Along < StairEnd+210.);
    if (!Here && !bAligned)
    {
        Goal = Entrance;
        if (FVector::Dist2D(Pos,Goal) < StairApproachRadius) Speed = FMath::Min(Speed,StairApproachSpeed);
        return false;
    }
    if (There != Side) Goal = bUp ? StairTop(Side) : StairFoot(Side);
    if (FMath::Abs(Goal.X-Pos.X) > 145.) Goal.Y = StairY * Side;
    Speed = StairMoveSpeed(Speed,Side,Here != 0);
    return true;
}

void AOrcenFighter::GoTowards(FVector Goal, float Dt, float Speed)
{
    const FVector Pos = GetActorLocation();
    const bool bHills = OrcenHills::Enabled();
    if (bHills)
    {
        // Character movement follows the walkable floor and sweeps against
        // walls. A higher destination is never a vault or a stair here.
        Goal = OrcenRoutes::HillDestination(Goal);
        ActivePassage = 0;
    }
    // The corner graph treats a raised structure as one solid footprint.
    // Approach the foot of its stairs on the floor, then follow the treads
    // using CharacterMovement's swept steps, keeping off the exposed edges.
    using namespace OrcenDais;
    bool bFollowSurface = bHills || GalleryRoute(Goal, Speed, Dt);
    if (IsOnLadder()) return;
    const bool bOnDais = Height(Pos) > 0. && Pos.Z > 110.;
    const bool bToDais = Height(Goal) > 0. && Goal.Z > 110.;
    if (!bFollowSurface && bToDais)
    {
        const FVector Foot(East + 75., Center, 98.);
        const bool bAtStairs = Pos.X >= East - 5. && Pos.X < Foot.X + 105. &&
            FMath::Abs(Pos.Y - Center) < HalfWidth - 20.;
        if (bOnDais || bAtStairs)
        {
            bFollowSurface = true;
            if (FMath::Abs(Goal.X - Pos.X) > 130.) Goal.Y = Center;
        }
        else
        {
            Goal = Foot;
            if (FVector::Dist2D(Pos, Foot) < 210.) Speed = FMath::Min(Speed, 325.f);
        }
    }
    else if (!bFollowSurface && Goal.Z - Pos.Z > 45. && !IsAirborne())
    {
        // Use the same swept, occupancy-checked climb as the player only
        // after finding a solid edge below the reported position.
        const float Now = GetWorld()->GetTimeSeconds();
        if (FVector::DistSquared(Goal, ClimbReport) > 40.*40. || Now >= NextClimbCheck)
        {
            const FVector Blocked = FVector::Dist2D(Pos, ClimbFoot) < 35. ? ClimbFoot : FVector::ZeroVector;
            ClimbReport = Goal;
            ClimbFoot = OrcenRoutes::FindClimbFoot(GetWorld(), Pos, Goal, Blocked);
            NextClimbCheck = Now + .55f;
        }
        if (!ClimbFoot.IsZero())
        {
            const double Remaining = FVector::Dist2D(Pos, ClimbFoot);
            if (Remaining < 25.)
            {
                const FVector Dir = (Goal - Pos).GetSafeNormal2D();
                Face(Dir,Dt);
                if (TryClimb(Dir))
                {
                    ClimbFoot = ClimbReport = FVector::ZeroVector;
                    RouteRefresh = 0.f;
                }
                return;
            }
            Goal = ClimbFoot;
            if (Remaining < 140.) Speed = FMath::Min(Speed, 335.f);
        }
    }
    else if (!bFollowSurface && Pos.Z - Goal.Z > 45. && !IsAirborne())
    {
        // Walk off a free edge rather than probing diagonally into the stone.
        const FVector Ahead = (Goal - Pos).GetSafeNormal2D() * FMath::Min(200., FVector::Dist2D(Pos,Goal));
        if (OrcenRoutes::Clear(GetWorld(), Pos, Pos + Ahead))
        {
            Goal = Pos + Ahead;
            bFollowSurface = true;
        }
    }
    // At a crowded opening, stopping a stride short can leave the
    // diagonal approach touching another guard. Line up with the rungs.
    if (ActivePassage == OrcenGallery::ViaLadder && FVector::Dist(Pos,Goal) < 30. && !IsPriest())
    {
        if (FVector::Dist2D(Pos, Goal) < 2.) return;
        Speed = FMath::Min(Speed, 100.f);
    }
    else if ((bHills ? FVector::Dist2D(Pos,Goal) : FVector::Dist(Pos,Goal)) < 25.) return;
    RouteRefresh -= Dt;
    if (bFollowSurface || OrcenRoutes::Clear(GetWorld(), Pos, Goal))
    {
        RoutePoint = Goal;
        RouteRefresh = 0.f;
    }
    else if (RouteRefresh <= 0.f || FVector::Dist2D(Pos, RoutePoint) < OrcenRoutes::WaypointReach ||
        Speed != RouteSpeed || OrcenTuning().CrouchSpeed != RouteCrouchSpeed ||
        !OrcenRoutes::Clear(GetWorld(),Pos,RoutePoint,true))
    {
        OrcenRoutes::WalkingDistance(GetWorld(),Pos,Goal,Speed,&RoutePoint);
        RouteSpeed = Speed;
        RouteCrouchSpeed = OrcenTuning().CrouchSpeed;
        RouteRefresh = .35f;
    }
    FVector Direction = (RoutePoint - Pos).GetSafeNormal2D();
    // Compare progress along the flight. Across a bend two guards may
    // be heading for one another even when their world headings agree.
    bool bPassing = false;
    if (bFollowSurface && ActivePassage && ActivePassage != OrcenGallery::ViaLadder)
    {
        const auto* Flight = OrcenStairs::Find(ActivePassage);
        const double Width = Flight ? Flight->Width : 2.*OrcenGallery::StairHalf;
        auto Progress = [&](FVector P) { return Flight ? Flight->Progress(P) : P.X*ActivePassage; };
        auto StairCenter = [&](double U)
        {
            return Flight ? Flight->Point(U) : FVector(U*ActivePassage,OrcenGallery::StairY*ActivePassage,Pos.Z);
        };
        const double Here = Progress(Pos);
        const double Along = FMath::Sign(Progress(RoutePoint)-Here);
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (*It == this || !It->IsAlive() || It->ActivePassage != ActivePassage) continue;
            const double Other = Progress(It->GetActorLocation());
            const double Gap = Along*(Other-Here);
            const double Clearance = GetSimpleCollisionRadius()+It->GetSimpleCollisionRadius();
            if (Width <= 2.*Clearance || Gap < -Clearance || Gap > 2.*Width ||
                Along*(Progress(It->RoutePoint)-Other) >= 0.) continue;
            // Aim into the right half of the path until both shoulders
            // have passed. Character movement still sweeps steps and rails.
            const double Ahead = Here + Along*Width*.25;
            const FVector Tangent = (StairCenter(Ahead+Along*20.)-StairCenter(Ahead-Along*20.)).GetSafeNormal2D();
            const FVector Right = FVector::CrossProduct(FVector::UpVector,Tangent);
            Direction = (StairCenter(Ahead) + Right*(Width*.25) - Pos).GetSafeNormal2D();
            bPassing = true;
            break;
        }
    }
    // Opposing guards each take their own right. Choosing the side solely by
    // lateral offset can send both into the same wall on converging routes.
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (bPassing) break;
        if (*It == this || !It->Kind || !It->IsAlive()) continue;
        const FVector Gap = It->GetActorLocation() - Pos;
        const double Ahead = FVector::DotProduct(Direction, Gap);
        if (Ahead <= 0. || Ahead > 150. || Gap.Size2D() > 155. || FMath::Abs(Gap.Z) > 180.) continue;
        const FVector Right = FVector::CrossProduct(FVector::UpVector, Direction);
        const double Lateral = FVector::DotProduct(Right, Gap);
        const double Clearance = GetCapsuleComponent()->GetScaledCapsuleRadius() +
            It->GetCapsuleComponent()->GetScaledCapsuleRadius() + 2.;
        const double Overlap = Clearance - FMath::Abs(Lateral);
        if (Overlap <= 0.) continue;
        const FVector OtherDirection = (It->RoutePoint - It->GetActorLocation()).GetSafeNormal2D();
        const bool bOpposing = FVector::DotProduct(Direction, OtherDirection) < -.4 && FMath::Abs(Lateral) < 42.;
        const double Sign = bOpposing || Lateral <= 0. ? 1. : -1.;
        const double Weight = 1.65 * FMath::Min(1., Overlap / 40.);
        const FVector Adjusted = (Direction + Right*Sign*Weight).GetSafeNormal2D();
        auto Clear = [&](FVector Step)
        {
            return OrcenRoutes::Clear(GetWorld(),Pos,Pos+Step,true);
        };
        // Check the space abreast of a stationary pawn. A diagonal
        // first step can fit even if the shoulder will hit a wall.
        if (!bFollowSurface && It->GetVelocity().SizeSquared2D() < 100.)
        {
            const FVector ToPawn = FVector(Gap.X,Gap.Y,0.);
            const FVector Offset = Right*Sign*Clearance;
            if (!Clear(ToPawn+Offset) && Clear(ToPawn-Offset))
            {
                // Turn along the capsule tangent. At contact this may
                // require stepping away from the route to get around it.
                const FVector Toward = ToPawn.GetSafeNormal2D();
                const FVector Tangent = FVector::CrossProduct(Toward,FVector::UpVector)*Sign;
                const double Sine = FMath::Min(1.,Clearance/ToPawn.Size());
                const FVector Pass = Toward*FMath::Sqrt(1.-Sine*Sine) + Tangent*Sine;
                if (Clear(Pass*FMath::Min(Ahead,85.)))
                {
                    Direction = Pass;
                    continue;
                }
            }
        }
        if (Clear(Adjusted*FMath::Min(Ahead,85.))) Direction = Adjusted;
    }
    if (GetCharacterMovement()->IsMovingOnGround())
    {
        const FVector Ahead = Pos + Direction * FMath::Min(OrcenRoutes::DuckAhead, FVector::Dist2D(Pos, RoutePoint));
        const bool bDuck = !bFollowSurface && !OrcenRoutes::Clear(GetWorld(), Pos, Ahead) &&
            OrcenRoutes::Clear(GetWorld(), Pos, Ahead, true);
        if (bDuck != bCrouchedStance) SetCrouchedStance(bDuck);
    }
    if (bCrouchedStance) Speed = FMath::Min(Speed, OrcenTuning().CrouchSpeed);
    Face(Direction, Dt);
    GetCharacterMovement()->MaxWalkSpeed = GroundSpeed(Speed);
    AddMovementInput(Direction, 1.f, true);
}

namespace OrcenCombat
{
    struct FTargetShot
    {
        double Pitch = 0., Offset = 0., Distance = 0.;
        bool bAllyInWay = false;
        FVector Aim;

        bool Find(const AOrcenFighter& Caster, const AOrcenFighter* Player,
            FVector From, FVector Gap, double Highest, float Speed,
            const FLowPose* Pose, FVector Lead=FVector::ZeroVector)
        {
            // Keep a near-vertical release on the near side of the target.
            Offset = FMath::Min(65., Gap.Size2D()*.5);
            const FVector Hand = From + FVector(0,0,CastingHeight(Caster));
            auto TryPoint = [&](FVector End)
            {
                Aim = End-From;
                const FVector Start = Hand + Aim.GetSafeNormal2D()*Offset;
                Distance = FVector::Dist(Start,End);
                if (Distance > Speed*BoltLifetime) return false;
                const auto Lane = BoltLane(Caster,Player,Hand,Start,End);
                bAllyInWay |= Lane == ELane::Ally;
                if (Lane != ELane::Clear) return false;
                Pitch = (End-Start).Rotation().Pitch;
                return true;
            };
            // Preserve level casts against a standing target. Try a second
            // body point only if the preferred line cannot clear the lane.
            if (Pose) return TryPoint(Pose->Chest+Lead) || TryPoint(Pose->Head+Lead);
            const FVector Target = From + Gap;
            if (FMath::Abs(Gap.Z)<=30. && TryPoint(FVector(Target.X,Target.Y,Hand.Z))) return true;
            return TryPoint(Target+FVector(0,0,26.)) || TryPoint(Target+FVector(0,0,58.)) ||
                (Highest>58. && TryPoint(Target+FVector(0,0,Highest)));
        }
    };
}

float AOrcenFighter::FootstepHearingRadius() const
{
    if (IsUsingHideBox() || IsOnLadder() || bCrouchedStance) return 0.f;
    const float WalkRadius = OrcenTuning().HearingDistance;
    if (Action == EOrcenAction::Roll) return WalkRadius*1.5f;
    return bSprinting ? WalkRadius*1.35f : WalkRadius;
}

AOrcenFighter::FPlayerPerception AOrcenFighter::SensePlayer(const AOrcenFighter* Player) const
{
    FPlayerPerception Sense;
    if (!Player || !Player->IsAlive()) return Sense;
    const FOrcenTuning& T = OrcenTuning();
    const FVector Seen = Player->GetActorLocation();
    const FVector Pos = GetActorLocation();
    Sense.ToPlayer = Seen-Pos;
    Sense.Range = Sense.ToPlayer.Size2D();
    Sense.bAbove = Kind == 4 && (Sense.ToPlayer.Z > 180. || (Player->IsOnLadder() && Sense.ToPlayer.Z > 30.));
    Sense.bOverhead = Sense.bAbove && Player->IsOnLadder() && Sense.Range < 39.;
    const auto View = OrcenVision::Evaluate(GetActorForwardVector(),Sense.ToPlayer,T);
    Sense.SightRate = View.Rate;
    Sense.bFocused = View.bFocused;
    // An alerted caster can still track a climber directly overhead.
    if (Sense.bOverhead && bAlerted && Sense.ToPlayer.SizeSquared() <= FMath::Square(double(T.SightDistance)))
        Sense.SightRate = FMath::Max(Sense.SightRate,T.SightRate);
    if (Sense.SightRate > 0.f && HasSight(Player,false,&Sense.bGlimpse)) Sense.bClear = !Sense.bGlimpse;
    if (!Player->IsOnLadder() && (!Sense.bClear || Sense.bAbove) && Sense.SightRate > 0.f && Sense.ToPlayer.Z > 180. &&
        (Player->Action == EOrcenAction::Idle || (Sense.bAbove && (Player->IsWindup() ||
            Player->Action == EOrcenAction::Strike || Player->Action == EOrcenAction::Recovery))) &&
        Player->GetCharacterMovement()->IsMovingOnGround() && OrcenGallery::Contains(Seen))
    {
        OrcenCombat::FLowPose Pose;
        if (!Pose.Read(*Player))
        {
            // Look for a visible crown above the parapet.
            Sense.Highest = OrcenCombat::StandingCrown(*Player);
            Sense.bGlimpse = !Sense.bClear && !GetWorld()->LineTraceTestByChannel(Pos+FVector(0,0,OrcenCombat::EyeHeight(*this)),
                Seen+FVector(0,0,Sense.Highest),ECC_Visibility,OrcenCoverage::SightQuery(GetWorld()));
        }
    }

    auto HearsMovement = [&](const FVector& Source, double Distance, float Radius)
    {
        if (Radius <= 0.f || Distance > Radius) return false;
        return Distance <= Radius*.5f || !GetWorld()->LineTraceTestByChannel(Pos,Source,ECC_Camera);
    };
    const bool bRolling = Player->Action == EOrcenAction::Roll;
    Sense.bFootsteps = FMath::Abs(Sense.ToPlayer.Z) < 210. &&
        (bRolling || Player->GetVelocity().SizeSquared2D() > 100.f) &&
        HearsMovement(Seen,Sense.Range,Player->FootstepHearingRadius());
    Sense.bLadderNoise = Player->LadderSound(Sense.LadderSound,Sense.ClimbSign) &&
        (Sense.ClimbSign ? HearsMovement(Sense.LadderSound,FVector::Dist(Pos,Sense.LadderSound),T.LadderHearingDistance) :
            FMath::Abs(Sense.LadderSound.Z-Pos.Z) < 210. &&
            HearsMovement(Sense.LadderSound,FVector::Dist2D(Pos,Sense.LadderSound),T.HearingDistance));
    return Sense;
}

TOptional<FVector> AOrcenFighter::NearbyThreatSound(const FPlayerPerception& Perception) const
{
    if (!KnowsPlayerThreat() || !Perception.HeardMovement()) return {};
    return Perception.bLadderNoise ? Perception.LadderSound : GetActorLocation()+Perception.ToPlayer;
}

void AOrcenFighter::UpdateThreatAwareness(float Dt, const FPlayerPerception& Perception, bool bAllowVisualRefresh)
{
    ThreatAwarenessLeft = FMath::Max(0.f,ThreatAwarenessLeft-Dt);
    if (bAllowVisualRefresh && KnowsPlayerThreat() && Perception.IsVisible())
    {
        ThreatAwarenessLeft = ThreatAwarenessDuration;
        RecentThreatSound.Reset();
    }
    else if (auto Heard = NearbyThreatSound(Perception))
    {
        ThreatAwarenessLeft = ThreatAwarenessDuration;
        RecentThreatSound = Heard;
    }
    else if (ThreatAwarenessLeft <= 0.f) RecentThreatSound.Reset();
}

bool AOrcenFighter::UpdateRecognition(float Dt, const AOrcenFighter* Player, const FPlayerPerception& Perception, bool bUnfocusedSearch)
{
    if (!Perception.IsVisible())
    {
        Awareness = 0.f;
        return false;
    }
    if (bRecognizedPlayer && !bUnfocusedSearch)
    {
        Awareness = 1.f;
        return true;
    }
    if (Awareness >= 1.f) Awareness = 0.f;
    const bool bSearchingForPlayer = IsGuard() && (bSearching || bAlerted);
    const FOrcenTuning& T = OrcenTuning();
    const float Normal = FMath::Max(.10f, T.DetectTime);
    const float Search = FMath::Clamp(T.SearchDetectTime, .05f, Normal - .05f);
    const float Seconds = (bSearchingForPlayer ? Search : Normal) *
        (Perception.bGlimpse ? 3.f : Player->bCrouchedStance ? 2.f : 1.f);
    Awareness += Dt * Perception.SightRate * RecognitionMultiplier / Seconds;
    if (Awareness < 1.f - UE_KINDA_SMALL_NUMBER) return false;
    Awareness = 1.f;
    bRecognizedPlayer = true;
    return true;
}

void AOrcenFighter::UpdateEnemy(float Dt, AOrcenFighter* Player)
{
    UpdateAIStamina(Dt);
    if (Party) UpdatePartyCommunication(Dt);
    if (IsHeld())
    {
        // The leader owns the shared deadline. A grab must not pause
        // the other guards' search or let this captive spot the player.
        AdvanceSearchClock(Dt);
        return;
    }
    CallCue = FMath::Max(0.f, CallCue - Dt);
    ChaseCall.Cooldown = FMath::Max(0.f, ChaseCall.Cooldown - Dt);
    const FOrcenTuning& T = OrcenTuning();
    ON_SCOPE_EXIT
    {
        if (bCrouchedStance && Action == EOrcenAction::Idle && GetPendingMovementInputVector().IsNearlyZero())
            SetCrouchedStance(false);
    };
    const FPlayerPerception Perception = SensePlayer(Player);
    const FVector& ToPlayer = Perception.ToPlayer;
    const FVector& Sound = Perception.LadderSound;
    const double Range = Perception.Range, Highest = Perception.Highest;
    const int32 ClimbSign = Perception.ClimbSign;
    const bool bAbove = Perception.bAbove, bOverhead = Perception.bOverhead;
    const bool bClear = Perception.bClear, bVisible = Perception.IsVisible();
    const bool bFootsteps = Perception.bFootsteps, bLadderNoise = Perception.bLadderNoise;
    const bool bHeard = Perception.HeardMovement();
    if (Glimpse.bPriestTip && (!bSearching || bHasContact || bVisible || bHeard || IsListening()))
    {
        Glimpse = {};
        ActivePassage = 0;
        RouteRefresh = 0.f;
    }
    OrcenCombat::FLowPose Pose;
    const bool bLow = Kind == 4 && Perception.SightRate > 0.f && Pose.Read(*Player);

    // Keep remembered identity separate from confirming the current view.
    // Once a search starts, a distant or peripheral view needs time again.
    const bool bUnfocusedSearch = bSearching && !bHasContact && !Perception.bFocused;
    const bool bConfirmedSight = UpdateRecognition(Dt,Player,Perception,bUnfocusedSearch);
    UpdateThreatAwareness(Dt,Perception,!bUnfocusedSearch || bConfirmedSight);
    if (bConfirmedSight)
    {
        Player->WitnessBoxEntry(this);
        Alert(Player);
    }
    else if (bAlerted || IsListening())
    {
        // Footsteps cannot change the last confirmed observation. Only a guard
        // with an actual sighting can update it via CallNearby.
        const bool bLostContact = bHasContact;
        bHasContact = bCanCall = false;
        if (bLostContact && LastContactFrame != GFrameCounter) PromoteWitness();
        TimeUnseen += Dt;
        AdvanceChaseCall(Dt);
    }

    if (AdvanceSearchClock(Dt)) return;
    // Only the leader has an inspection animation. A helper coming out
    // of its own melee stays on guard for the same time while searching.
    if (bSearching && !bInspecting && Action == EOrcenAction::Idle && MeleeInspectionLeft > 0.f)
        MeleeInspectionLeft = FMath::Max(0.f,MeleeInspectionLeft-Dt);
    if (bSearching && !IsPriest() && !bHasContact)
        ObserveGlimpse(Dt, bVisible ? Player : nullptr);
    // A busy or distracted guard can recognize a fallen ally without
    // starting a fresh investigation in the middle of another action.
    NoticeBody(Player, !Party && (Action != EOrcenAction::Idle || bVisible || IsListening()));
    if (UpdateBellRun(Dt,*Player)) return;
    if (IsPriest() && Party)
    {
        HealNearby(Dt);
        if (Action == EOrcenAction::Idle) UpdateSearchMovement(Dt,Player);
        return;
    }

    // Keep one close footfall through a committed action. Allow a half
    // turn of free facing and the next sight check, even if the party has
    // reached the report and started searching. Never delay its deadline.
    if (IsClimbing() || bLadderNoise) CombatStep = {};
    else if (!bVisible && !IsPriest() && !IsListening())
    {
        if (bFootsteps && (bAlerted || CombatStep.DegreesLeft > 0.f) &&
            Range <= T.HearingDistance*.5f && !Player->IsClimbing() && HasMeleePath(Player))
        {
            CombatStep.Point = Player->GetActorLocation();
            CombatStep.DegreesLeft = 180.f;
        }
        else
        {
            if (CombatStep.DegreesLeft <= 0.f || bFootsteps) CombatStep.Point.Reset();
            if (Action == EOrcenAction::Idle)
                CombatStep.DegreesLeft = FMath::Max(0.f,CombatStep.DegreesLeft - T.CombatTurnRate*Dt);
        }
    }

    // Sound can turn the listener. The next visual check still needs
    // the ordinary cone and a clear ray before the report can change.
    const bool bCheckingStep = CombatStep.Point.IsSet();
    const bool bPriestGlimpse = IsPriest() && bSearching && (Glimpse.SeenFor > 0.f || Glimpse.Remaining > 0.f);
    const bool bTurnToSound = (bHeard || bCheckingStep) && !bVisible && !bPriestGlimpse && RepositionLeft <= 0.f && (bAlerted || bSearching) &&
        Action == EOrcenAction::Idle && !IsListening();
    const FRotator BeforeTurn = GetActorRotation();
    const FVector HeardFrom = bLadderNoise ? Sound : bCheckingStep ? *CombatStep.Point : Player->GetActorLocation();
    const float SoundTurnRate = bCheckingStep ? T.CombatTurnRate : GuardFacingRate();
    ON_SCOPE_EXIT
    {
        if (bTurnToSound && Action == EOrcenAction::Idle)
        {
            // Check a conflicting footfall in place. Keep following a
            // ladder route even when the sound comes from across a wall.
            const FVector Motion = GetPendingMovementInputVector().GetSafeNormal2D();
            if (!Motion.IsNearlyZero())
            {
                if (IsPriest() || bLadderNoise || Motion.Dot((HeardFrom-GetActorLocation()).GetSafeNormal2D()) > .9) return;
                ConsumeMovementInputVector();
            }
            const FRotator Heard(0.,(HeardFrom-GetActorLocation()).Rotation().Yaw,0.);
            const FRotator Turn = FMath::RInterpConstantTo(BeforeTurn,Heard,Dt,SoundTurnRate);
            // Continue a scan from the new heading when the noise stops.
            if (bScanning) ScanYaw += FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,Turn.Yaw);
            SetActorRotation(Turn);
        }
    };
    if (IsPriest()) return UpdatePriest(Dt,Player,bVisible && !bConfirmedSight);
    // A climber can hear the other end, but must still finish the
    // committed traversal before checking it. A continuous run of the
    // same sound is one clue, even if an inspection expires meanwhile.
    int32 Cue = 0;
    if (bHeard && !bVisible && !IsListening() &&
        (Action==EOrcenAction::Idle || (IsOnLadder() && (bSearching || bAlerted))))
    {
        using namespace OrcenGallery;
        const FVector Source = bLadderNoise ? Sound : Player->GetActorLocation();
        const FVector Landing = (bLadderNoise && ClimbSign ? ClimbSign>0 : Contains(Source)) ?
            LadderTop() : LadderFoot();
        // A footstep by a known ladder can contradict the guessed exit.
        // Elsewhere footsteps keep their normal turn-only effect in a chase.
        const bool bByExit = bFootsteps && Player->GetCharacterMovement()->IsMovingOnGround() &&
            FVector::Dist(Source,Landing)<=LadderApproachRadius &&
            (IsCheckingLadderSound() || ApproachPoint.Equals(LadderTop(),1.) || ApproachPoint.Equals(LadderFoot(),1.));
        if (bLadderNoise || (bByExit && (bAlerted || bSearching)))
        {
            Cue = bLadderNoise && ClimbSign ? ClimbSign : Landing.Z>DeckZ ? 2 : -2;
            if (Cue != HeardLadderCue) HearLadder(Landing);
        }
        else if (!bAlerted && !bSearching) Investigate(Source);
    }
    HeardLadderCue = Cue;
    if (Action != EOrcenAction::Idle)
    {
        if (Kind == 4 && IsWindup() && ActionRemaining() > .30f && bHasContact && bVisible)
        {
            // Estimate where a steady walk will meet the bolt. Freeze the aim for
            // the final tell so a change of direction can still evade the shot.
            const FVector Velocity = Player->GetVelocity().GetClampedToMaxSize2D(450.);
            FVector Aim = ToPlayer;
            for (int32 I = 0; I < 4; ++I)
            {
                const double Flight = (Aim.Size2D() - 65.) / FMath::Max(1.f, Swing.BoltSpeed);
                Aim = ToPlayer + Velocity * FMath::Clamp(Flight + ActionRemaining(), 0., 1.6);
            }
            OrcenCombat::FTargetShot Shot;
            Aim.Z = ToPlayer.Z;
            if (!Shot.Find(*this,Player,GetActorLocation(),Aim,Highest,Swing.BoltSpeed,
                bLow ? &Pose : nullptr,Aim-ToPlayer)) return;
            BoltOffset = Shot.Offset;
            BoltPitch = Shot.Pitch;
            BoltAimDistance = Shot.Distance;
            Face(Shot.Aim, Dt);
        }
        return;
    }
    // Finish a short move to a firing position even when turning to run
    // takes the target out of view. Reacquire before aiming a new shot.
    constexpr float RepositionSpeed = 190.f;
    if (RepositionLeft > 0.f)
    {
        RepositionLeft = FMath::Max(0.f,RepositionLeft-Dt);
        if (RepositionLeft > 0.f && FVector::Dist2D(GetActorLocation(),CastingPosition) > 25. && ClearStep(CastingPosition))
            return GoTowards(CastingPosition,Dt,RepositionSpeed);
        RepositionLeft = 0.f;
        return Face(LastKnown-GetActorLocation(),Dt);
    }
    if (bHasContact)
    {
        if (Kind == 4)
        {
            auto Reposition = [&](FVector At)
            {
                CastingPosition = At;
                RepositionLeft = float(FVector::Dist2D(GetActorLocation(),At))/RepositionSpeed + .25f;
                GoTowards(At,Dt,RepositionSpeed);
            };
            if (!bAbove && Range < 300. && !Player->IsOnLadder() && !Player->IsUnderLowCover())
            {
                const FVector Away = GetActorLocation() - ToPlayer.GetSafeNormal2D() * 220.;
                if (ClearStep(Away)) return Reposition(Away);
            }
            if (!bAbove && (Range > 900. || (!bClear && !bLow)))
                return GoTowards(ApproachPoint, Dt, T.Enemies[3].PursuitSpeed);
            const bool bAimed = bOverhead || OrcenCombat::WithinArc(GetActorForwardVector(), ToPlayer, 22.f);
            if (bAimed && BoltTime <= 0.f)
            {
                // Closing to the usual 900 cm can put the caster under the
                // gallery and lose the only clear angle over the parapet.
                OrcenCombat::FTargetShot Shot;
                if (Shot.Find(*this,Player,GetActorLocation(),ToPlayer,Highest,T.BoltSpeed,bLow ? &Pose : nullptr))
                {
                    StartSwing();
                    BoltOffset = Shot.Offset;
                    BoltPitch = Shot.Pitch;
                    BoltAimDistance = Shot.Distance;
                }
                else if (!Shot.bAllyInWay)
                    return GoTowards(ApproachPoint, Dt, T.Enemies[3].PursuitSpeed);
                else if (GetCharacterMovement()->IsMovingOnGround())
                {
                    // Never step blind toward a drop. Check floor support
                    // along the entire sidestep and require a clear shot there.
                    const FVector Right = FVector::CrossProduct(FVector::UpVector,ToPlayer.GetSafeNormal2D());
                    for (double Side : {145.,-145.})
                    {
                        const FVector Shift = Right*Side;
                        const FVector At = GetActorLocation()+Shift;
                        if (Shift.IsNearlyZero() || !ClearStep(At) ||
                            !Shot.Find(*this,Player,At,ToPlayer-Shift,Highest,T.BoltSpeed,bLow ? &Pose : nullptr)) continue;
                        return Reposition(At);
                    }
                }
            }
            Face(ToPlayer, Dt);
        }
        else UpdateMelee(Dt, Player);
        return;
    }
    if (bVisible) { Face(ToPlayer, Dt); return; }
    if (IsListening())
    {
        Face(ChaseCall.Point - GetActorLocation(), Dt);
        return;
    }
    if (bAlerted || bSearching || Glimpse.Remaining > 0.f) return UpdateSearchMovement(Dt,Player);
    UpdatePatrol(Dt);
}

void AOrcenFighter::UpdateSearchMovement(float Dt, AOrcenFighter* Player)
{
    if (Glimpse.Remaining > 0.f && !bCoordinating) return CheckGlimpse(Dt);
    if ((bAlerted || bSearching) && !bFanningOut)
    {
        if (!bAlerted) TimeUnseen += Dt;
        ApproachReport(Dt);
        return;
    }
    if (bFanningOut)
    {
        if (bCoordinating)
        {
            const FVector Aim = SearchVia.IsZero() ? SearchGoal : SearchVia;
            Face(bScanning ? SearchHeading : Aim - GetActorLocation(), Dt);
            RecordSearchCoverage(Dt);
            return;
        }
        AskBystander(Player);
        if (bFanningOut) UpdateSweep(Dt);
        return;
    }
}

void AOrcenFighter::UpdatePatrol(float Dt)
{
    if (Home.Equals(PatrolEnd, 1.))
    {
        if (FVector::Dist(GetActorLocation(), Home) > 30.) GoTowards(Home, Dt, 135.f);
        else Face(HomeFacing.Vector(), Dt);
        return;
    }
    PatrolPause -= Dt;
    if (PatrolPause > 0.f) return;
    const FVector Waypoint = bHeadingHome ? Home : PatrolEnd;
    if (FVector::Dist(GetActorLocation(), Waypoint) < 30.)
    {
        bHeadingHome = !bHeadingHome;
        PatrolPause = PatrolDelay;
    }
    else GoTowards(Waypoint, Dt, PatrolSpeed);
}

void AOrcenFighter::StepMagic(float Dt)
{
    if (BoltTime > 0.f)
    {
        FHitResult Hit;
        const FVector Destination = BoltLocation + BoltVelocity * FMath::Min(Dt, BoltTime);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenBolt),false,this);
        auto* Player = Cast<AOrcenFighter>(UGameplayStatics::GetPlayerPawn(this,0));
        OrcenCombat::FLowPose Pose;
        const bool bLow = Player && Player->IsAlive() && Pose.Read(*Player);
        if (bLow || (Player && Player->ConcealedFrom(this))) Query.AddIgnoredActor(Player);
        // Clip the low-pose test at the first solid hit. This preserves
        // impact order even when a whole flight is advanced in one tick.
        const bool bBlocked = GetWorld()->SweepSingleByChannel(Hit, BoltLocation, Destination, FQuat::Identity,
            ECC_Visibility, FCollisionShape::MakeSphere(OrcenCombat::BoltRadius), Query);
        const bool bHitLow = bLow && Pose.Intercepts(*Player,BoltLocation,bBlocked ? Hit.Location : Destination);
        if (bBlocked || bHitLow)
        {
            auto* Target = bHitLow ? Player : Cast<AOrcenFighter>(Hit.GetActor());
            if (Target && Target->IsAlive()) Target->ReceiveHit(this, BoltDamage, true);
            else OrcenRecorder::Event(TEXT("bolt_blocked"), *this, Target);
            BoltTime = 0.f;
        }
        if (BoltTime > 0.f)
        {
            BoltTime -= Dt;
            BoltLocation = Destination;
            Orb->SetWorldLocation(BoltLocation);
            Orb->SetWorldScale3D(FVector(.24));
            DrawDebugLine(GetWorld(), BoltLocation, BoltLocation - BoltVelocity.GetSafeNormal() * 80.,
                FColor(255,164,20), false, 0.f, 0, 4.f);
        }
    }
    if (IsWindup())
    {
        const float Fraction = ActionProgress();
        const double Height = OrcenCombat::CastingHeight(*this);
        Orb->SetRelativeLocation(FMath::Lerp(FVector(35,30,Height+34.), FVector(BoltOffset,8,Height), FMath::Clamp((Fraction - .75f) * 4.f, 0.f, 1.f)));
        Orb->SetWorldScale3D(FVector(.07 + .24 * Fraction));
    }
    const bool bGlowing = IsWindup() || BoltTime > 0.f;
    Orb->SetVisibility(bGlowing);
    Halo->SetVisibility(bGlowing);
}

void AOrcenFighter::DebugSightOutline() const
{
    using namespace OrcenGallery;
    using OrcenVision::ECone;
    UWorld* World = GetWorld();
    const FVector Pos = GetActorLocation();
    const FVector Eye = Pos + FVector(0,0,OrcenCombat::EyeHeight(*this));
    const FVector Forward = GetActorForwardVector().GetSafeNormal2D();
    const auto Params = OrcenCoverage::SightQuery(World);
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this,0);
    const bool bHills = OrcenHills::Enabled();
    // Draw one slice where the player can walk. A guard on a different level
    // still loses range to height and needs an open ray through the masonry.
    const bool bGallery = !bHills && Contains(Player ? Player->GetActorLocation() : Pos);
    const double LevelZ = GalleryStandOffset+(bGallery ? DeckZ : 0.);
    const FVector FloorOffset(0.,0.,GalleryStandOffset-4.);
    auto Project = [&](FVector Point)
    {
        Point.Z = LevelZ;
        if (bHills) Point.Z += OrcenHills::Height(Point);
        else if (!bGallery) Point.Z += FMath::Max(OrcenDais::Height(Point),StairHeight(Point));
        return Point;
    };
    auto InBounds = [&](const FVector& Point)
    {
        return bGallery ? Contains(Point) : FMath::Abs(Point.X)<=OuterX && FMath::Abs(Point.Y)<=(bHills ? 1700. : 1750.);
    };
    const double SliceZ = Project(Player ? Player->GetActorLocation() : Pos).Z;
    constexpr struct { ECone Kind; FColor Color; } Styles[] = {
        {ECone::Long,{175,136,229}}, {ECone::Peripheral,{223,180,115}},
        {ECone::Normal,{144,188,234}}, {ECone::Close,{237,232,217}}
    };
    for (const auto& Style : Styles)
    {
        const auto Cone = OrcenVision::GetCone(Style.Kind);
        const double Radius = FMath::Max(0.,double(Cone.Distance)-.1);
        const auto ReachAt = [&](double Z)
        {
            return FMath::Sqrt(FMath::Max(0.,FMath::Square(Radius)-FMath::Square(Z-Pos.Z)));
        };
        const double Reach = bHills ? Radius : ReachAt(SliceZ);
        if (Reach<=1. || Cone.Angle<=0. || Cone.Rate<=0.) continue;
        const auto Rim = [&](double U)
        {
            const FVector Direction = Forward.RotateAngleAxis((U-.5)*Cone.Angle,FVector::UpVector);
            if (bHills)
            {
                // Intersect the three-dimensional sight range with the
                // changing grade in this direction.
                double Near = 0., Far = Radius;
                for (int32 I=0; I<10; ++I)
                {
                    const double Mid = (Near+Far)*.5;
                    if (FVector::DistSquared(Pos,Project(Pos+Direction*Mid)) <= FMath::Square(Radius)) Near = Mid;
                    else Far = Mid;
                }
                return Pos+Direction*Near;
            }
            const FVector End = Project(Pos+Direction*Reach);
            return Pos+Direction*ReachAt(End.Z);
        };
        const auto Visible = [&](const FVector& Point)
        {
            return InBounds(Point) && FVector::DistSquared(Pos,Point)<=FMath::Square(Cone.Distance) &&
                !World->LineTraceTestByChannel(Eye,Point,ECC_Visibility,Params);
        };
        const auto TraceEdge = [&](int32 Steps, const auto& PointAt)
        {
            FVector A = Project(PointAt(0.));
            bool bA = Visible(A);
            for (int32 I=1; I<=Steps; ++I)
            {
                const FVector B = Project(PointAt(double(I)/Steps));
                const bool bB = Visible(B);
                if ((bA || bB) && (bHills || FMath::Abs(A.Z-B.Z)<=45.))
                {
                    FVector Start = A, End = B;
                    if (bA!=bB)
                    {
                        // Refine just the visible end of an occlusion edge.
                        for (int32 J=0; J<2; ++J)
                        {
                            const FVector Mid = Project((Start+End)*.5);
                            if (Visible(Mid)==bA) Start = Mid;
                            else End = Mid;
                        }
                        if (bA) { End = Start; Start = A; }
                        else { Start = End; End = B; }
                    }
                    DrawDebugLine(World,Start-FloorOffset,End-FloorOffset,Style.Color);
                }
                A = B;
                bA = bB;
            }
        };
        // Cap sampling even at the largest tuning values. Traces along the
        // edges retain gaps where a tomb hides nearby ground but not the far rim.
        const int32 SideSteps = bHills ? FMath::Clamp(FMath::CeilToInt(Reach/65.),2,40) :
            FMath::Clamp(FMath::CeilToInt(Reach/105.),2,24);
        for (double Side : {0.,1.})
        {
            const FVector End = Rim(Side);
            TraceEdge(SideSteps,[&](double U) { return FMath::Lerp(Pos,End,U); });
        }
        const double Arc = Reach*FMath::DegreesToRadians(Cone.Angle);
        const int32 RimSteps = bHills ? FMath::Clamp(FMath::CeilToInt(Arc/65.),5,56) :
            FMath::Clamp(FMath::CeilToInt(Arc/85.),5,30);
        TraceEdge(RimSteps,Rim);
    }

    // Keep the heading marker on the guard's own level.
    FHitResult Hit;
    FVector Tip = Pos+Forward*105.;
    if (World->LineTraceSingleByChannel(Hit,Pos,Tip,ECC_Visibility,Params))
        Tip = Hit.Location-Forward*2.;
    const float Wing = FMath::Min(18.f,float(FVector::Dist2D(Pos,Tip))*.25f);
    if (Wing<=1.f) return;
    const FVector ArrowStart = (bHills ? Project(Pos) : Pos)-FloorOffset;
    const FVector ArrowTip = (bHills ? Project(Tip) : Tip)-FloorOffset;
    DrawDebugDirectionalArrow(World,ArrowStart,ArrowTip,FMath::Square(Wing),
        FColor(24,29,35),false,0.f,0,6.f);
    DrawDebugDirectionalArrow(World,ArrowStart+FVector(0,0,1.),ArrowTip+FVector(0,0,1.),
        FMath::Square(Wing),FColor::White,false,0.f,0,3.f);
}

// Trace the search area's intersection with both walking surfaces.
static void DrawSearchBoundary(UWorld* World, const OrcenCoverage::FSearchArea& Area, double Radius)
{
    using namespace OrcenGallery;
    const bool bHills = OrcenHills::Enabled();
    const FColor Edge(185,106,52);
    const FVector FloorOffset(0.,0.,93.);
    constexpr double Step = 40.;
    FBox Bounds(Area.Origin, Area.Origin);
    for (const FVector& Direction : Area.Directions)
    {
        Bounds += Area.Exit;
        Bounds += Area.Exit + Direction * Area.Extension(Radius);
    }
    Bounds = Bounds.ExpandBy(Radius + Step);
    const double MinX = FMath::Max(-OuterX, Bounds.Min.X), MaxX = FMath::Min(OuterX, Bounds.Max.X);
    const double MinY = FMath::Max(-OuterY, Bounds.Min.Y), MaxY = FMath::Min(OuterY, Bounds.Max.Y);
    const int32 Columns = FMath::CeilToInt((MaxX - MinX) / Step) + 1;
    const int32 Rows = FMath::CeilToInt((MaxY - MinY) / Step) + 1;
    if (Columns < 2 || Rows < 2) return;

    struct FSample { FVector Point; bool bInside; };
    for (const bool bGallery : {false, true})
    {
        if (bGallery && bHills) continue;
        auto Sample = [&](FVector Point)
        {
            Point.Z = 98. + (bHills ? OrcenHills::Height(Point) :
                bGallery ? DeckZ : OrcenDais::Height(Point) + StairHeight(Point));
            return FSample{Point, Area.Contains(Point, Radius)};
        };
        auto Supported = [&](const FVector& Point)
        {
            return bGallery ? Contains(Point) :
                FMath::Abs(Point.X) <= OuterX-40. && FMath::Abs(Point.Y) <= 1660.;
        };
        auto DrawContour = [&](const FSample& Odd, const FSample& A, const FSample& B)
        {
            auto Crossing = [&](FSample Other)
            {
                FSample Start = Odd;
                for (int32 I = 0; I < 4; ++I)
                {
                    const FSample Mid = Sample((Start.Point + Other.Point) * .5);
                    if (Mid.bInside == Start.bInside) Start = Mid;
                    else Other = Mid;
                }
                return Sample((Start.Point + Other.Point) * .5).Point;
            };
            const FVector From = Crossing(A), To = Crossing(B);
            if (FMath::Abs(From.Z - To.Z) <= 45. && Supported(From) && Supported(To))
                DrawDebugLine(World, From - FloorOffset, To - FloorOffset, Edge);
        };
        auto DrawTriangle = [&](const FSample& A, const FSample& B, const FSample& C)
        {
            if (A.bInside != B.bInside)
            {
                if (A.bInside == C.bInside) DrawContour(B,A,C);
                else DrawContour(A,B,C);
            }
            else if (A.bInside != C.bInside) DrawContour(C,A,B);
        };
        TArray<FSample> Previous, Current;
        Previous.SetNumUninitialized(Columns);
        Current.SetNumUninitialized(Columns);
        for (int32 Y = 0; Y < Rows; ++Y)
        {
            for (int32 X = 0; X < Columns; ++X)
                Current[X] = Sample(FVector(MinX + X * Step, MinY + Y * Step, 0.));
            if (Y > 0)
                for (int32 X = 1; X < Columns; ++X)
                {
                    DrawTriangle(Previous[X-1], Previous[X], Current[X-1]);
                    DrawTriangle(Current[X], Current[X-1], Previous[X]);
                }
            Swap(Previous, Current);
        }
    }
}

void AOrcenFighter::DebugRender() const
{
    if (Action == EOrcenAction::Hidden) return;
    const FVector Pos = GetActorLocation();
    const FVector Forward = GetActorForwardVector();
    const FOrcenTuning& T = OrcenTuning();
    if (T.ShowVisionCones() && (IsGuard() || Bystander == EOrcenBystander::SuspiciousCollaborator || bBellOnRecognition))
        DebugSightOutline();
    if (T.ShowVisionCones() && IsRunningToBell())
    {
        const auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
        DrawDebugDirectionalArrow(GetWorld(),Pos,Game->BellPoint(),60.f,FColor::Yellow,false,0.f,0,2.f);
    }
    if (T.ShowVisionCones() && IsGuard())
    {
        if (DebugCallUntil > GetWorld()->GetTimeSeconds())
            DrawDebugDirectionalArrow(GetWorld(),DebugCallFrom,DebugCallTo,50.f,FColor::Magenta,false,0.f,0,4.f);
        const bool bHills = OrcenHills::Enabled();
        auto Ground = [bHills](FVector Point)
        {
            // Reports and route points already include their surface height.
            Point.Z = bHills ? OrcenHills::Height(Point)+5. : Point.Z-93.;
            return Point;
        };
        auto Ring = [&](FVector At, double Radius, int32 Segments, FColor Color)
        {
            if (bHills)
            {
                const int32 Count = FMath::Max(Segments,FMath::CeilToInt(2.*UE_DOUBLE_PI*Radius/65.));
                FVector Previous = Ground(At+FVector(Radius,0.,0.));
                for (int32 I=1; I<=Count; ++I)
                {
                    const double Angle = 2.*UE_DOUBLE_PI*I/Count;
                    const FVector Next = Ground(At+FVector(FMath::Cos(Angle)*Radius,FMath::Sin(Angle)*Radius,0.));
                    DrawDebugLine(GetWorld(),Previous,Next,Color);
                    Previous = Next;
                }
                return;
            }
            DrawDebugCircle(GetWorld(), Ground(At), Radius, Segments, Color,
                false, 0.f, 0, 0.f, FVector::ForwardVector, FVector::RightVector, false);
        };
        if (Action == EOrcenAction::Idle && !IsListening() && (!IsPriest() || bAlerted || bSearching))
        {
            const auto* Player = Cast<AOrcenFighter>(UGameplayStatics::GetPlayerPawn(this,0));
            const float Radius = Player ? Player->FootstepHearingRadius() : T.HearingDistance;
            if (Radius > 0.f) Ring(Pos,Radius,48,FColor(64,134,153));
        }
        if (bCanCall)
            Ring(Pos, T.AlertRadius, 72, FColor(176,80,153));
        if (bAlerted || bSearching)
        {
            const FColor Route(98,198,111);
            if (IsListening())
            {
                const FColor Cue(240,164,255);
                Ring(ChaseCall.Point, 32., 12, Cue);
                if (const auto* Speaker = ChaseCall.Speaker.Get())
                    DrawDebugDirectionalArrow(GetWorld(),Speaker->GetActorLocation(),Pos,48.f,Cue,false,0.f,0,2.f);
            }
            // A pursuit has personal destinations. An area sweep has one centre.
            if (!Party || IsSearchLeader() || (bAlerted && !bHasContact))
            {
                Ring(LastKnown, 23., 16, FColor::Orange);
                if (bFanningOut) DrawSearchBoundary(GetWorld(), SearchArea(), CoverageRadius());
            }
            if (bFanningOut)
            {
                for (const FVector& Prior : RecentGoals)
                    if (!Prior.Equals(SearchGoal, 1.)) Ring(Prior, 9., 8, FColor(102,154,104));
            }
            if (!bHasContact)
            {
                const FVector Goal = SearchDestination();
                const bool bChecking = Glimpse.Remaining > 0.f;
                const FVector Via = !bChecking && !bScanning && !SearchVia.IsZero() ? SearchVia : Goal;
                const FVector Next = RouteRefresh > 0.f || ActivePassage ? RoutePoint : Via;
                if ((!bScanning || bChecking) && FVector::Dist(Pos, Next) > 20. && OrcenRoutes::Clear(GetWorld(), Pos, Next, true))
                    DrawDebugDirectionalArrow(GetWorld(), Ground(Pos), Ground(Next), FMath::Square(12.f),
                        Route, false, 0.f, 0, 2.5f);
                if (!Next.Equals(Via) && OrcenRoutes::Clear(GetWorld(), Next, Via, true))
                    DrawDebugLine(GetWorld(), Ground(Next), Ground(Via), Route);
                if (!Via.Equals(Goal) && OrcenRoutes::Clear(GetWorld(), Via, Goal, true))
                    DrawDebugLine(GetWorld(), Ground(Via), Ground(Goal), Route);
                if (bChecking || (bFanningOut && !bInspecting)) Ring(Goal, 17., 12, Route);
            }
        }
    }
    if (T.ShowHitboxes())
    {
        const float Multiplier = IncomingDamageMultiplier();
        const FColor CapsuleColor = Multiplier == 0.f ? FColor::Cyan :
            Multiplier < 1.f ? FColor(255,185,47) : FColor::Silver;
        DrawDebugCapsule(GetWorld(), Pos, 96.f, 39.f, FQuat::Identity, CapsuleColor);
        if (Kind != 4 && !IsPriest())
        {
            const bool bLive = Action == EOrcenAction::Strike || (Action == EOrcenAction::Counter && Elapsed >= .12f && Elapsed < .22f);
            DrawDebugCone(GetWorld(), Pos, Forward, !Kind && Action == EOrcenAction::Idle ? T.KnifeReach : Reach(),
                FMath::DegreesToRadians(60.f), .08f, 24, bLive ? FColor::Red : FColor::Orange);
        }
        else if (BoltTime > 0.f) DrawDebugSphere(GetWorld(), BoltLocation, 12.f, 12, FColor::Yellow);
    }
}
