#pragma once

#include "CoreMinimal.h"
#include "Engine/HitResult.h"
#include "GameFramework/Character.h"
#include "InputCoreTypes.h"
#include "OrcenTuning.h"
#include "OrcenFighter.generated.h"

class AOrcenHideBox;
class UAudioComponent;
class UCameraComponent;
class UPointLightComponent;
class USpringArmComponent;
class UStaticMeshComponent;
struct FOrcenSearchParty;

struct FOrcenGuardPost
{
    TWeakObjectPtr<class AOrcenFighter> Guard;
    FVector Location, Opposite;
    double RetryAt = 0.;
};

struct FOrcenBodyReport
{
    TWeakObjectPtr<class AOrcenFighter> Body;
    FVector Point;
};

struct FOrcenPriest
{
    // Observe an incident without becoming a witness in the search roster.
    TWeakPtr<FOrcenSearchParty> Incident;
    TWeakObjectPtr<class AOrcenFighter> Protector, Patient;
    // Unanswered stations can return on a later rally. This rally's
    // checklist only shrinks, even when a patrol completes another lap.
    TArray<FOrcenGuardPost> Posts, UncheckedPosts;
    TArray<FOrcenBodyReport> Reports;
    bool bBodyRally = false, bStartBodyRally = false, bPlayerReport = false;
    TWeakObjectPtr<class AOrcenFighter> PostGuard;
    FVector Goal = FVector::ZeroVector;
    float PostTime = 0.f, Restored = 0.f;
    bool bPending = false;
    FVector GuardSample = FVector::ZeroVector, Offset = FVector::ZeroVector;
    float SampleTime = 0.f, TravelSpeed = 0.f;
    bool bFollowing = false, bReturningOnLadder = false, bUnsafeLadder = false;
};

// A spoken sighting is immutable while the listener reacts. Never resolve
// a delayed report against the player's current position.
struct FOrcenChaseCall
{
    FVector Point = FVector::ZeroVector;
    FVector Approach = FVector::ZeroVector;
    FVector Direction = FVector::ForwardVector;
    TOptional<FVector> StairTrailExit;
    uint64 MotionSighting = 0;
    TWeakObjectPtr<class AOrcenFighter> Speaker;
    int32 IncomingPartyId = 0;
    int32 SourceId = 0;
    float Remaining = 0.f, Cooldown = 0.f;
    bool bRelay = false;
};

namespace OrcenCoverage { struct FSearchArea; }

struct FOrcenSearchCoverage
{
    // Append walkable samples as the radius grows. Their indices are stable
    // through joins, departures and succession until the incident ends.
    TArray<FVector> Points;
    TArray<int32> Visible, Archived;
    uint64 Revision = 0;
    int32 Pass = 1;
    TOptional<uint64> CompletedFrame;
    float Extent = 0.f;
    int32 Stride = 73;
    float NextSample = 0.f;
    int64 Cursor = 0;
};

struct FOrcenSearchObservation
{
    struct FCell { int32 Index; float Exposure = 0.f; };
    TArray<FCell,TInlineAllocator<8>> Cells;
    TWeakObjectPtr<class AOrcenFighter> Owner;
    uint64 Revision = 0, LastFrame = 0;
};

// An individual can briefly check a glimpse or a sound without changing
// the shared incident, report or sector assignment.
struct FOrcenGlimpse
{
    FVector Goal = FVector::ZeroVector;
    float SeenFor = 0.f, Remaining = 0.f;
    bool bLooking = false, bLadderSound = false, bPriestTip = false;
};

enum class EOrcenAction : uint8
{
    Idle, Windup, Strike, Recovery, Parry, Counter, Roll, Stagger, Stealth, Dead, Held, Climb, Approach, EnterBox, Hidden, ExitBox
};

enum class EOrcenTraversal : uint8
{
    None, Mantle, LadderUp, LadderDown, Vault
};

enum class EOrcenBystander : uint8 { None, Criminal, Witness, Collaborator, SuspiciousCollaborator };

struct FOrcenClimb
{
    FVector Start, Approach, Edge, Landing, Forward;
    FQuat Facing;
    EOrcenTraversal Mode = EOrcenTraversal::Mantle;
};

struct FOrcenCameraDiagnostics
{
    double GameTime = -1.;
    FVector IntendedPosition = FVector::ZeroVector, ActualPosition = FVector::ZeroVector;
    // Chosen shift in view coordinates (forward, right, up), in centimetres.
    FVector Offset = FVector::ZeroVector;
    FRotator Aim = FRotator::ZeroRotator, Rendered = FRotator::ZeroRotator;
    double IntendedDistance = 0., ActualDistance = 0.;
    FHitResult BlockingHit;
    float Fade = 0.f;
};

UCLASS()
class ORCEN_API AOrcenFighter : public ACharacter
{
    GENERATED_BODY()

public:
    AOrcenFighter();
    virtual void Tick(float DeltaSeconds) override;
    virtual void BeginPlay() override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void InitializeEnemy(int32 EnemyKind, FVector PatrolOffset);
    virtual void Landed(const FHitResult& Hit) override;
    virtual void CalcCamera(float Dt, FMinimalViewInfo& OutResult) override;
    const FOrcenCameraDiagnostics& GetCameraDiagnostics() const { return CameraDiagnostics; }
    AOrcenHideBox* AvailableHideBox() const;
    void ToggleHideBox();
    bool IsUsingHideBox() const { return HideBox.IsValid(); }
    float HideBoxProgress() const;
    FVector HideBoxApproach() const;
    bool EntryWasSeen() const;
    bool CanExitHideBox() const;
    bool IsAirborne() const;
    bool IsUnderLowCover() const;
    bool TryClimb(FVector WorldDir);
    bool CanClimb() const;
    bool IsClimbing() const { return Action == EOrcenAction::Climb; }
    bool IsOnLadder() const
    {
        return Traversal()==EOrcenTraversal::LadderUp || Traversal()==EOrcenTraversal::LadderDown;
    }
    float LadderProgress() const { return IsOnLadder() ? LadderPhase : 0.f; }
    float LadderInput() const { return IsOnLadder() ? LadderMotion : 0.f; }
    bool IsHidingOnLadder() const;
    // Latest completed player movement. +1 up, -1 down, 0 stepping onto the floor.
    bool LadderSound(FVector& Point, int32& Direction) const;
    bool LadderBlocked() const { return IsOnLadder() && bLadderBlocked; }
    float LadderBlockedSeconds() const { return LadderBlocked() ? LadderBlockedTime : 0.f; }
    int32 LadderTravelDirection() const;
    float LadderSecondsToEnd(bool bToTop) const;
    bool IsYieldingOnLadder() const { return IsOnLadder() && LadderYieldDirection != 0; }
    bool IsLadderExitReserved(bool bFromTop) const;
    bool LadderBusy() const;
    bool CanJoinLadder(bool bFromTop, const AOrcenFighter** Opponent = nullptr) const;
    bool CanHitOnLadder(const AOrcenFighter* Other) const;
    AOrcenFighter* LadderTarget() const;
    bool IsLadderAttacking() const { return IsOnLadder() && LadderAttackSign != 0; }
    bool IsLadderTakedown() const { return IsLadderAttacking() && LadderTakedownDuration > 0.f; }
    const AOrcenFighter* LadderTakedownTarget() const { return IsLadderTakedown() ? LadderVictim.Get() : nullptr; }
    float LadderAttackProgress() const;
    float LadderImpactFraction() const;
    int32 LadderAttackDirection() const { return IsLadderAttacking() ? LadderAttackSign : 0; }
    bool IsApproaching() const { return Action == EOrcenAction::Approach; }
    bool ApproachingStealth() const { return IsApproaching() && StepMode == EOrcenTraversal::None; }
    FVector ApproachTarget() const { return StepGoal; }
    EOrcenTraversal AvailableTraversal() const;
    EOrcenTraversal Traversal() const { return IsClimbing() ? ClimbPath.Mode : EOrcenTraversal::None; }
    FVector ClimbTarget() const;
    FVector ClimbEdge() const { return ClimbPath.Edge; }

    int32 Kind = 0;
    EOrcenBystander Bystander = EOrcenBystander::None;
    bool IsBystander() const { return Bystander != EOrcenBystander::None; }
    bool IsCollaborator() const
    {
        return Bystander == EOrcenBystander::Collaborator || Bystander == EOrcenBystander::SuspiciousCollaborator;
    }
    bool CanReportViolence() const { return Bystander == EOrcenBystander::Witness || IsCollaborator(); }
    bool IsGuard() const { return Kind && !IsBystander(); }
    int32 RosterKind() const { return IsBystander() ? int32(Bystander) + 5 : Kind; }
    bool IsBystanderFleeing() const { return BystanderState.FleeTime > 0.f || BystanderState.bCheckingEscape; }
    bool IsBystanderSeekingHelp() const { return BystanderState.bSeekingHelp; }
    bool IsBystanderRetaliating() const { return BystanderState.bRetaliating; }
    void BystanderWitness(AOrcenFighter* Attacker, const AOrcenFighter* Victim);
    void UpdateBystander(float Dt, AOrcenFighter* Player);
    void DeliverBystanderReport(AOrcenFighter* Player, bool bRequested = false);
    void AskBystander(AOrcenFighter* Player);
    bool IsPriest() const { return Kind == 5; }
    AOrcenFighter* HealingTarget() const { return Priest.Patient.Get(); }
    AOrcenFighter* PriestProtector() const { return Priest.Protector.Get(); }
    AOrcenFighter* EscortSearchLeader() const;
    bool SeekingGuards() const { return Priest.bPending; }
    FVector PriestGoal() const { return Priest.Goal; }
    bool HasSeenBody(const AOrcenFighter* Body) const { return SeenBodies.Contains(Body); }
    int32 GuardId = 0;
    bool bBellOnRecognition = false, bBellOnCasualty = false;
    bool bHeardBell = false;
    FVector SecondaryPostOffset = FVector::ZeroVector;
    FVector SecondaryPatrolOffset = FVector::ZeroVector;
    float BellPullProgress = 0.f;
    bool IsRunningToBell() const { return bRunningToBell && IsAlive(); }
    void BroadcastBellAlarm(AOrcenFighter& Player);
    void UseSecondaryPatrol();
    float HP = 100.f, MaxHP = 100.f, Awareness = 0.f;
    bool bAlerted = false, bSearching = false, bCrouchedStance = false;
    bool bSurvivedTakedown = false, bFollowup = false;
    bool bHasContact = false;
    bool bRecognizedPlayer = false;
    bool IsThreatAware() const { return IsAlive() && ThreatAwarenessLeft > 0.f; }
    bool IsListening() const { return ChaseCall.Remaining > 0.f; }
    bool IsCalling() const { return CallCue > 0.f; }
    int32 ReportSourceId() const { return ChaseCall.SourceId; }
    float DetectionProgress() const { return Awareness; }
    bool IsRecognizingPlayer() const { return Awareness > 0.f && Awareness < 1.f && !bHasContact; }
    bool bFanningOut = false;
    bool bScanning = false;
    bool bInspecting = false;
    bool bCoordinating = false;
    int32 SearchLeg = 0;
    AOrcenFighter* SearchLeader() const;
    bool IsSearchLeader() const { return SearchLeader() == this; }
    int32 SearchPartyId() const;
    bool IsBodySearch() const;
    FVector InitialSearchHeading() const { return SearchHeading; }
    bool HasObservedHeading() const { return MotionSighting != 0; }
    int32 SearchCoverageCount() const;
    int32 SearchCoveragePass() const;
    int32 SearchCellCount() const;
    bool SearchCellSeen(FVector Point) const;
    const TArray<int32>& CoverageSamples() const { return SearchCoverage.Visible; }
    const TArray<FVector>& CoveragePoints() const { return SearchCoverage.Points; }
    float CoverageRadius() const { return SearchLimit; }
    OrcenCoverage::FSearchArea SearchArea() const;
    float BaseSearchRadius() const;
    int32 SearchContribution() const;
    FVector LastSeenLocation() const { return LastKnown; }
    FVector RouteWaypoint() const { return RoutePoint; }
    bool IsCheckingGlimpse() const { return Glimpse.Remaining > 0.f && !Glimpse.bLadderSound; }
    bool IsCheckingLadderSound() const { return Glimpse.Remaining > 0.f && Glimpse.bLadderSound; }
    FVector SearchDestination() const { return !IsPriest() && Glimpse.Remaining > 0.f ? Glimpse.Goal : bFanningOut ? SearchGoal : ApproachPoint; }
    float SearchSecondsLeft() const { return SearchRemaining; }
    bool bSprinting = false;
    bool bExhausted = false;
    float Stamina = 100.f, MaxStamina = 100.f;
    float RollDeniedTime = 0.f, ParryDeniedTime = 0.f;
    float RollCost() const;
    bool CanAffordRoll() const;
    float ParryCost() const;
    bool CanAffordParry() const;
    void BeginParry(FKey Key);
    void EndParry(FKey Key);
    void CancelParryHold();
    bool IsHoldingParry() const { return bHoldingParry; }
    float ParryDrainRate() const { return FMath::Max(1.f,Swing.ParryHoldDrain); }
    void BeginRollSprint();
    void ReleaseRollSprint();
    void CancelRollSprint() { RollSprintStart = -1.; }
    static constexpr float TakedownImpactFraction = .60f;
    bool SurvivesTakedown() const { return HP > OrcenTuning().TakedownDamage; }
    bool IsHeld() const { return Action == EOrcenAction::Held; }
    bool IsLowTakedown() const
    {
        return bLowTakedown && (Action == EOrcenAction::Stealth || IsHeld() || ApproachingStealth());
    }
    FVector RollDirection = FVector::ZeroVector;
    EOrcenAction Action = EOrcenAction::Idle;
    AOrcenFighter* GetStealthTarget() const;
    AOrcenFighter* GetCounterTarget() const;
    static constexpr float ParryChainSeconds = .60f;
    float ParryChainLeft() const;
    float ParryCooldownLeft() const;
    float ParryCooldownDuration() const { return LastParryCooldown; }
    FString ActionName() const;
    float ActionRemaining() const { return bHoldingParry ? Stamina / ParryDrainRate() : FMath::Max(0.f, Duration - Elapsed); }
    float ActionProgress() const { return Duration > 0.f ? FMath::Clamp(Elapsed / Duration, 0.f, 1.f) : 0.f; }
    bool IsAlive() const { return HP > 0.f; }
    bool IsWindup() const { return Action == EOrcenAction::Windup; }
    float IncomingDamageMultiplier() const;
    bool IsInvulnerable() const { return IncomingDamageMultiplier() == 0.f; }

private:
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<USpringArmComponent> Boom;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Orb;
    UPROPERTY() TObjectPtr<UPointLightComponent> Halo;

    TWeakObjectPtr<AOrcenHideBox> HideBox;
    TArray<TWeakObjectPtr<AOrcenFighter>> EntryWitnesses;
    FVector BoxLanding = FVector::ZeroVector;
    void WitnessBoxEntry(AOrcenFighter* Observer);
    bool ConcealedFrom(const AOrcenFighter* Observer) const;
    bool FindBoxExit(FVector& Landing) const;
    void AdvanceHideBox(float Dt);
    TWeakObjectPtr<AOrcenFighter> CounterTarget;
    TWeakObjectPtr<AOrcenFighter> HeldTarget, HeldBy;
    TWeakObjectPtr<AOrcenFighter> RecentAmbushTarget;
    double AmbushOfferTime = 0.;
    static constexpr double TakedownHoldDistance = 83.;
    FVector TakedownStart = FVector::ZeroVector;
    bool bLowTakedown = false;
    TArray<TWeakObjectPtr<AOrcenFighter>> Contacts;
    FVector KnifeHeading = FVector::ZeroVector;
    struct FKnifeCarry
    {
        FVector Velocity = FVector::ZeroVector;
        double DistanceLeft = 0., Turn = 0.;
    } KnifeCarry;
    bool bSprintKnife = false;
    FVector CommittedStep = FVector::ZeroVector;
    float MeleeStepTime = 0.f;
    double MeleeStandOff() const { return Kind == 3 ? 136. : Kind == 2 ? 106. : 117.; }
    FOrcenTuning Swing;
    float Duration = 0.f, Elapsed = 0.f, BufferedStrike = 0.f, CounterTime = 0.f;
    double ParryChainUntil = 0., ParryCooldownUntil = 0., ParryTurnLeft = 0.;
    float LastParryCooldown = 0.f;
    bool bParryRecovery = false;
    FKey ParryKey;
    bool bHoldingParry = false;
    float ParryDrained = 0.f;
    float CameraKick = 0.f;
    FOrcenCameraDiagnostics CameraDiagnostics;
    float LadderViewBlend = 0.f;
    float LowCoverBlend = 0.f;
    TOptional<FBox> CoverCameraRoof;
    struct FCameraFollow
    {
        FVector Eye = FVector::ZeroVector;
        FVector Pivot = FVector::ZeroVector;
        FVector Pawn = FVector::ZeroVector;
        double Time = -1.;
        double Distance = 0.;
        double Shoulder = 0.;
        double ClearTime = 0.;
        bool bRetracted = false;
    } CameraFollow;
    bool bViewInitialized = false;
    static constexpr double SprintHoldSeconds = .15;
    double RollSprintStart = -1.;
    FVector TapDirection = FVector::ZeroVector;
    FOrcenClimb ClimbPath{};
    FVector ClimbDirection() const;
    bool FindClimb(FVector WorldDir, FOrcenClimb& Out) const;
    bool FindClimbAt(FVector Pos, FVector Dir, FOrcenClimb& Out) const;
    bool FindGalleryMove(FVector Pos, FVector Dir, FOrcenClimb& Out, bool* bBusy = nullptr) const;
    void CommitClimb(const FOrcenClimb& Path);
    static double StepAllowance() { return FMath::Clamp(OrcenTuning().ApproachDistance,0.f,100.f); }
    EOrcenTraversal StepMode = EOrcenTraversal::None;
    TWeakObjectPtr<AOrcenFighter> StepVictim;
    FVector StepGoal = FVector::ZeroVector, StepLanding = FVector::ZeroVector, StepHeading = FVector::ZeroVector;
    bool ClearStep(FVector End, bool bLowRoof = false) const;
    void BeginApproach(FVector End, AOrcenFighter* Victim, const FOrcenClimb* Path);
    void AdvanceApproach(float Dt);
    bool CanAmbush(const AOrcenFighter* Target) const;
    bool NeedsLowTakedown(const AOrcenFighter* Target) const;
    bool HasTakedownPath(const AOrcenFighter* Target, bool bLow) const;
    void GrabForTakedown(AOrcenFighter* Target);
    void ResolveTakedown(AOrcenFighter* Target);
    float LadderPhase = 0.f, LadderMotion = 0.f;
    TOptional<int32> LadderNoise;
    FVector LadderNoisePoint = FVector::ZeroVector;
    double RungDistanceLeft = 0.;
    TWeakObjectPtr<UAudioComponent> LadderAudio;
    void LadderContact(const FVector& From, int32 Direction);
    void SilenceLadder();
    bool bLadderMounting = false, bLadderBlocked = false;
    bool bReturningToMount = false;
    float LadderBlockedTime = 0.f;
    int32 LadderYieldDirection = 0, LadderReservedExit = 0;
    TOptional<FVector> LadderDismountClearance;
    void ResolveLadderTraffic();
    void FinishLadderClimb();
    static constexpr double LadderStrikeReach = 205.;
    TWeakObjectPtr<AOrcenFighter> LadderVictim;
    float LadderAttackTime = 0.f, LadderStaggerRemaining = 0.f, LadderTakedownDuration = 0.f;
    int32 LadderAttackSign = 0;
    bool ShouldClearLadder() const;
    void BeginLadderAttack();
    void StaggerOnLadder();
    bool AdvanceLadderFight(float Dt);
    uint8 LadderReleaseSamples = 0;
    int32 LadderExit = 0;
    FVector2D HeldExitInput = FVector2D::ZeroVector;
    static FVector2D MovementAxes(APlayerController* PC);
    void AdvanceLadder(float Dt);
    void AdvanceGalleryMove();
    void BeginClimb();
    void AdvanceClimb();
    FVector MoveDirection = FVector::ZeroVector;
    FVector Home = FVector::ZeroVector, PatrolEnd = FVector::ZeroVector, LastKnown = FVector::ZeroVector;
    FVector ApproachPoint = FVector::ZeroVector;
    bool bTurnAfterHit = false;
    // Personal hearing survives the transition from pursuit to a sweep.
    struct FCombatStep
    {
        TOptional<FVector> Point;
        float DegreesLeft = 0.f;
    } CombatStep;
    struct FPlayerPerception
    {
        FVector ToPlayer = FVector::ZeroVector, LadderSound = FVector::ZeroVector;
        double Range = 0., Highest = 58.;
        float SightRate = 0.f;
        int32 ClimbSign = 0;
        bool bFocused = false, bClear = false, bGlimpse = false, bAbove = false, bOverhead = false;
        bool bFootsteps = false, bLadderNoise = false;
        bool IsVisible() const { return bClear || bGlimpse; }
        bool HeardMovement() const { return bFootsteps || bLadderNoise; }
    };
    float FootstepHearingRadius() const;
    FPlayerPerception SensePlayer(const AOrcenFighter* Player) const;
    bool UpdateRecognition(float Dt, const AOrcenFighter* Player, const FPlayerPerception& Perception, bool bUnfocusedSearch = false);
    bool KnowsPlayerThreat() const { return bRecognizedPlayer || bKnowsPlayerThreat; }
    TOptional<FVector> NearbyThreatSound(const FPlayerPerception& Perception) const;
    void UpdateThreatAwareness(float Dt, const FPlayerPerception& Perception, bool bAllowVisualRefresh = true);
    static constexpr float ThreatAwarenessDuration = .6f;
    float ThreatAwarenessLeft = 0.f;
    bool bKnowsPlayerThreat = false;
    TOptional<FVector> RecentThreatSound;
    static constexpr float InspectionDuration = 1.05f;
    float MeleeInspectionLeft = 0.f;
    FVector ClimbFoot = FVector::ZeroVector, ClimbReport = FVector::ZeroVector;
    int32 ActivePassage = 0; // Gallery crossing ID, including the ladder.
    bool bAscending = false;
    FVector PassageGoal = FVector::ZeroVector;
    float PassageSpeed = 0.f;
    float PassageRefresh = 0.f;
    bool bLadderAllowed = true;
    bool GalleryRoute(FVector& Goal, float& Speed, float Dt);
    float NextClimbCheck = 0.f;
    FRotator HomeFacing = FRotator::ZeroRotator;
    static constexpr float PatrolSpeed = 102.f, PatrolDelay = 1.5f;
    bool bHeadingHome = false;
    float TimeUnseen = 0.f, SearchRemaining = 0.f, PatrolPause = 0.f;
    bool bRunningToBell = false;
    float RecognitionMultiplier = 1.f;
    bool CanSeeCasualty(const AOrcenFighter& Other) const;
    void BeginBellRun(const AOrcenFighter* Casualty = nullptr);
    bool UpdateBellRun(float Dt, AOrcenFighter& Player);
    void UpdateSearchMovement(float Dt, AOrcenFighter* Player);
    void UpdatePatrol(float Dt);
    struct FBystanderState
    {
        TOptional<FVector> FleeGoal, HelpGoal, RetaliationPoint;
        TWeakObjectPtr<AOrcenFighter> ReportedPlayer;
        FVector Danger = FVector::ZeroVector;
        TArray<FVector,TInlineAllocator<8>> UncheckedPosts;
        float FleeTime = 0.f, FleeReview = 0.f, HelpTime = 0.f, UnseenFor = 0.f;
        bool bCheckingEscape = false;
        bool bAttackedByPlayer = false, bRetaliating = false, bSeekingHelp = false;
    } BystanderState;
    static constexpr double BystanderReportLifetime = 12.;
    double BystanderReportTime = -1.;
    bool bBystanderReportDelivered = false;
    void RememberBystanderSighting(AOrcenFighter* Player, bool bNewContact = false);
    void ShoutBystanderReport(AOrcenFighter* Player, const AOrcenFighter* Victim = nullptr);
    void NotifyBystandersOfViolence(AOrcenFighter* Player) const;
    bool SeesViolence(const AOrcenFighter* Player, const AOrcenFighter* Victim) const;
    void BeginBystanderFlight(const AOrcenFighter& Attacker);
    TOptional<FVector> BystanderEscapeGoal(FVector Danger, float Speed) const;
    void FleeBystanderThreat(float Dt);
    void SeekBystanderHelp(float Dt);
    FOrcenPriest Priest;
    void BeginRally();
    void RememberUnansweredPosts();
    void ForgetGuardPosts(AOrcenFighter* Guard);
    void RelayPriestReport(AOrcenFighter* Player);
    void ReportBodies(AOrcenFighter* Player);
    void UpdatePriest(float Dt, AOrcenFighter* Player, bool bUnconfirmedSight);
    bool ShelterAtLadder(const AOrcenFighter& Guard, float Dt, bool bTurn);
    void FollowProtector(AOrcenFighter& Guard, float Dt, bool bTurn);
    void SeekGuardPost(float Dt);
    double PostDistance(FVector Goal, float Speed) const;
    AOrcenFighter* HealNearby(float Dt);
    void StopHealing();
    // A party shares the sweep, but each participant pursues a personal
    // sighting or an individual call. The subject retains only a weak lookup.
    FOrcenChaseCall ChaseCall;
    float CallCue = 0.f;
    // Monotonic per encounter on the player, latest accepted sighting on each guard.
    uint64 Sighting = 0;
    // Observation that supplied the travel direction, independent of
    // later sightings of a stationary target. Zero means an estimate.
    uint64 MotionSighting = 0;
    TOptional<FVector> StairTrailExit;
    bool CanHearReport(const AOrcenFighter& Speaker, bool bFirst) const;
    void HearChaseCall(AOrcenFighter* Speaker, bool bFirst, bool bRelay);
    void AdvanceChaseCall(float Dt);
    TSharedPtr<FOrcenSearchParty> Party;
    TSet<TWeakObjectPtr<AOrcenFighter>> InvestigatedBodies;
    TSet<TWeakObjectPtr<const AOrcenFighter>> SeenBodies;
    int32 NextPartyId = 1;
    uint64 LastContactFrame = 0;
    bool bCanCall = false;
    void PromoteWitness();
    void UpdatePartyCommunication(float Dt);
    void SplitDisconnectedParty();
    void MergeLocalParty(AOrcenFighter& Other);
    struct FPartyExchange
    {
        TWeakObjectPtr<AOrcenFighter> Listener;
        int32 SpeakerParty, ListenerParty;
        float Remaining;
    };
    TArray<FPartyExchange> PartyExchanges;
    float PartyCallElapsed = 0.f;
    void JoinSearch(TSharedPtr<FOrcenSearchParty> Incident, bool bBatch = false, bool bReport = false);
    void ClearPursuitReport();
    void ChangeParty(TSharedPtr<FOrcenSearchParty> Next, bool bStranded = false);
    void LeaveSearch(bool bStranded = false);
    void EndSearch();
    void NoticeBody(AOrcenFighter* Player, bool bObserveOnly = false);
    void InvestigateBody(AOrcenFighter* Player, AOrcenFighter* Body, FVector Point, bool bReported = false);
    void CallForBody(AOrcenFighter* Body, FVector Point);
    void RecordCall(AOrcenFighter* Ally, FVector Point, AOrcenFighter* Body = nullptr);
    bool AtSearchSite() const;
    void PrepareSector();
    void StartSector();
    void CoordinateSectors(bool bNewLeader = false);
    static void BalanceStairAssignments(TArrayView<AOrcenFighter*> Helpers);
    struct FReportProgress
    {
        double Best = DBL_MAX;
        float Stalled = 0.f, NextCheck = 0.f;
    } ReportProgress;
    bool ReportStalled(float Dt, float Speed);
    void ApproachReport(float Dt);
    FOrcenGlimpse Glimpse;
    int32 HeardLadderCue = 0;
    void HearLadder(FVector Landing);
    bool ObserveGlimpse(float Dt, const AOrcenFighter* VisiblePlayer);
    void BeginGlimpseCheck(FVector Goal, bool bPriestTip = false);
    void TipProtectorAboutGlimpse(const AOrcenFighter* Player);
    void CheckGlimpse(float Dt);
    bool AdvanceSearchClock(float Dt);
    enum class ECall { Alert, Relay, Continuous, Periodic };
    void CallNearby(TSharedPtr<FOrcenSearchParty> Incident = nullptr, ECall Call = ECall::Alert);
    TSharedPtr<FOrcenSearchParty> PursuitFor(AOrcenFighter* Player, bool bLocalCall = true);
    void BeginSweep();
    void ResetSweep();
    void UpdateSweep(float Dt);
    bool ChooseSearchPoint(bool bReassign = false);
    void BeginScan();
    FOrcenSearchCoverage SearchCoverage;
    FOrcenSearchObservation SearchObservation;
    FVector DebugCallFrom = FVector::ZeroVector, DebugCallTo = FVector::ZeroVector;
    float DebugCallUntil = 0.f;
    void DebugSightOutline() const;
    void RecordSearchCoverage(float Dt);
    void ResetSearchCoverage();
    void ClearRecentSearchGoals();
    void ResizeSearchCoverage();
    void MergeSearchCoverage(const FOrcenSearchCoverage& Other);
    FVector SearchGoal = FVector::ZeroVector, RoutePoint = FVector::ZeroVector;
    FVector SearchVia = FVector::ZeroVector;
    FVector SearchHeading = FVector::ForwardVector;
    FVector SearchViewHeading = FVector::ZeroVector;
    TArray<FVector> SearchExpected;
    TArray<FVector> RecentGoals;
    bool bSearchPlanInvalidated = false;
    float SearchLimit = 0.f, LegElapsed = 0.f, ScanDuration = 0.f;
    float SearchTravelLimit = 4.5f;
    float SearchPlanDelay = 0.f, SearchPlanReview = 0.f, SearchStallTime = 0.f;
    static constexpr float SearchScanDwell = .18f;
    double ScanYaw = 0., ScanFocus = 0.;
    float RouteRefresh = 0.f, RouteSpeed = 0.f, RouteCrouchSpeed = 0.f;
    void RunSearchTest();
    void RunCoverTest();
    void RunLowCoverTest();
    void RunStairTest();
    void RunHillsTest();
    TOptional<bool> RunHillSearchChecks(float Dt);
    void RunCrowdTest();
    void RunSprintTest();
    void RunOpeningTest();
    void RunCasterTest();
    void RunPriestTest();
    void RunHeavyTest();
    void RunCornerTest();
    void RunDetectionTest();
    void RunRelayTest();
    void RunClimbTest();
    void RunTraversalTest();
    void RunLadderTest();
    void RunGalleryTest();
    void RunChaseTest();
    void RunControlsTest();
    void RunKnifeTest();
    void RunApproachTest();
    void RunCommunicationTest();
    void RunHideTest();
    void RunPartyTest();
    void RunCoordinationTest();
    void RunBystanderTest();
    void RunBellTest();
    void RunBellSceneTest();
    void RunBodyTest();
    void RunCameraTest();
    void RunOrbitTest(float Dt);
    float BoltTime = 0.f, BoltDamage = 0.f;
    FVector CastingPosition = FVector::ZeroVector;
    float RepositionLeft = 0.f;
    FVector BoltVelocity = FVector::ZeroVector, BoltLocation = FVector::ZeroVector;
    double BoltPitch = 0., BoltOffset = 65., BoltAimDistance = 0.;

    void MoveAndLook(float Dt);
    float ScaledStamina() const;
    void SyncStaminaCapacity();
    void SpendStamina(float Amount);
    void UpdateSprint(float Dt, bool bRequested);
    void UpdateAIStamina(float Dt);
    float GroundSpeed(float Speed) const;
    FVector ReadMovement(APlayerController* PC) const;
    void ToggleCrouch();
    void SetCrouchedStance(bool bCrouched);
    void UpdateLowCoverCollision();
    virtual void OnMovementModeChanged(EMovementMode PreviousMode, uint8 PreviousCustomMode) override;
    void Attack();
    void TurnKnife(float Dt);
    void Parry() { BeginParry(FKey()); }
    void TurnParry();
    void Roll();
    void RollWithFallback(FVector Fallback);
    void FailTakedown(AOrcenFighter* Target);
    void AdvanceTakedown(float Dt);
    void CancelTakedown();
    float GuardFacingRate() const;
    void Face(FVector Direction, float Dt = 0.f);
    bool HasSight(const AOrcenFighter* Other, bool bWitness = false, bool* HeadOnly = nullptr) const;
    void SetAction(EOrcenAction Next, float Seconds = 0.f);
    void Advance(float Dt, AOrcenFighter* Player);
    void StartSwing(bool bSecond = false, bool bAtLadder = false);
    void AdvanceKnifeCarry(float Dt);
    void UpdateMelee(float Dt, AOrcenFighter* Player);
    void AdvanceMelee(float Previous, AOrcenFighter* Player);
    bool HasMeleePath(const AOrcenFighter* Target) const;
    bool CanStepIntoReach(const FVector& Gap) const;
    void TurnMelee(FVector Direction, float Dt);
    float Reach() const;
    AOrcenFighter* FindMeleeTarget(double Range) const;
    void HitTest();
    void ReceiveHit(AOrcenFighter* From, float Damage, bool bProjectile = false);
    void Kill(AOrcenFighter* Killer = nullptr);
    void Alert(AOrcenFighter* Player);
    void Investigate(FVector Point);
    void UpdateEnemy(float Dt, AOrcenFighter* Player);
    void GoTowards(FVector Goal, float Dt, float Speed);
    void StepMagic(float Dt);
    void DebugRender() const;
    void RunCombatTest();
    bool RunPursuitTests();
};
