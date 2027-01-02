#include "OrcenRecorder.h"
#include "OrcenArena.h"
#include "OrcenFighter.h"
#include "OrcenGameMode.h"
#include "OrcenHills.h"
#include "OrcenSearchCoverage.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "Containers/RingBuffer.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace OrcenRecorder
{
namespace
{
    constexpr int32 MaxRecords = 8192;
    struct FEntry
    {
        double Time;
        FString Fields;
    };

    struct FHistory
    {
        TRingBuffer<FEntry> Rows;

        void Trim(double Now)
        {
            while (Rows.Num() && Rows.First().Time < Now - WindowSeconds) Rows.PopFront();
        }

        void Append(double Now, FString Fields)
        {
            Trim(Now);
            if (Rows.Num() >= MaxRecords) Rows.PopFront();
            Rows.Add(FEntry{Now, MoveTemp(Fields)});
        }
    };

    FHistory History;
    TWeakObjectPtr<UGameInstance> Run;
    int32 EncounterIndex = 0;
    double NextFrame = 0., NextTuning = 0.;
    FString LastTuning;
    FVector LastMove = FVector::ZeroVector;

    // All variable strings originate from fixed gameplay labels. Never save raw key names,
    // console input, player names, machine paths, or clipboard data.
    FString Vec(const FVector& Value)
    {
        return FString::Printf(TEXT("[%.3f,%.3f,%.3f]"), Value.X, Value.Y, Value.Z);
    }

    int32 IdOf(const AOrcenFighter* Fighter)
    {
        return Fighter ? Fighter->GuardId : -1;
    }

    const TCHAR* CameraSurface(const FHitResult& Hit)
    {
        if (Cast<APawn>(Hit.GetActor())) return TEXT("pawn");
        if (const UPrimitiveComponent* Component = Hit.GetComponent())
        {
            if (Component->GetCollisionObjectType() == OrcenCover::LowRoof) return TEXT("low_roof");
            if (Component->ComponentHasTag(TEXT("OrcenVaultRail"))) return TEXT("rail");
            if (Component->ComponentHasTag(TEXT("OrcenStair"))) return TEXT("stair");
            if (Component->ComponentHasTag(TEXT("OrcenHillTerrain"))) return TEXT("terrain");
        }
        return TEXT("solid");
    }

    void AppendCameraDiagnostics(FString& S, const FOrcenCameraDiagnostics& Camera, FRotator Look)
    {
        const FRotator Rendered = Camera.Rendered.GetNormalized();
        const FRotator Aim = Camera.Aim.GetNormalized();
        S += FString::Printf(TEXT(",\"camera\":{\"game_s\":%.4f,\"intended_pos\":%s,")
            TEXT("\"intended_arm_cm\":%.1f,\"actual_arm_cm\":%.1f,\"offset\":%s,")
            TEXT("\"rendered_look\":[%.2f,%.2f,%.2f],\"fade\":%.3f"),
            Camera.GameTime, *Vec(Camera.IntendedPosition), Camera.IntendedDistance, Camera.ActualDistance,
            *Vec(Camera.Offset), Rendered.Yaw, Rendered.Pitch, Rendered.Roll, Camera.Fade);
        // The existing look field reports aim. Repeat it only when this
        // camera solve used an earlier aim than the outer frame sampled.
        if (!Aim.Equals(Look,.005))
            S += FString::Printf(TEXT(",\"aim\":[%.2f,%.2f]"), Aim.Yaw, Aim.Pitch);
        const FHitResult& Hit = Camera.BlockingHit;
        if (Hit.bBlockingHit || Hit.bStartPenetrating)
            S += FString::Printf(TEXT(",\"block\":{\"surface\":\"%s\",\"point\":%s,\"normal\":%s,\"initial_overlap\":%d}"),
                CameraSurface(Hit), *Vec(Hit.ImpactPoint), *Vec(Hit.ImpactNormal), Hit.bStartPenetrating);
        S += TEXT("}");
    }

    FString Settings(UWorld* World)
    {
        const FOrcenTuning& V = OrcenTuning();
        FString S = FString::Printf(TEXT("\"type\":\"tuning\",\"time_scale\":%.4f"), UGameplayStatics::GetGlobalTimeDilation(World));
#define ORCEN_VALUE(Field) S += FString::Printf(TEXT(",\"" #Field "\":%.4f"), V.Field)
        ORCEN_VALUE(PlayerHealth); ORCEN_VALUE(WalkSpeed); ORCEN_VALUE(CrouchSpeed);
        ORCEN_VALUE(SprintSpeed); ORCEN_VALUE(CrouchSprintSpeed); ORCEN_VALUE(TakedownDuration); ORCEN_VALUE(TakedownDamage);
        ORCEN_VALUE(AlertRadius);
        ORCEN_VALUE(ClimbHeight); ORCEN_VALUE(ClimbDuration);
        ORCEN_VALUE(ApproachDistance); ORCEN_VALUE(ChaseCallInterval); ORCEN_VALUE(ChaseReaction);
        ORCEN_VALUE(CombatTurnRate);
        ORCEN_VALUE(MaxStamina); ORCEN_VALUE(SprintDrain); ORCEN_VALUE(StaminaRecovery); ORCEN_VALUE(SprintRestartPercent);
        ORCEN_VALUE(ExhaustedSlowdownPercent);
        ORCEN_VALUE(KnifeDamage); ORCEN_VALUE(KnifeReach); ORCEN_VALUE(KnifeWindup); ORCEN_VALUE(KnifeRecovery);
        ORCEN_VALUE(RollStaminaCost); ORCEN_VALUE(RollDistance); ORCEN_VALUE(RollDuration);
        ORCEN_VALUE(InvulnStart); ORCEN_VALUE(InvulnEnd);
        ORCEN_VALUE(ParryWindow); ORCEN_VALUE(CounterWindow); ORCEN_VALUE(CounterDamage); ORCEN_VALUE(StealthReach);
        ORCEN_VALUE(ParryTurnDegrees); ORCEN_VALUE(ParryCooldown); ORCEN_VALUE(ParryStaminaCost);
        ORCEN_VALUE(ParryHoldDrain);
        ORCEN_VALUE(SightDistance); ORCEN_VALUE(SightAngle); ORCEN_VALUE(SightRate);
        ORCEN_VALUE(LongSightDistance); ORCEN_VALUE(LongSightAngle); ORCEN_VALUE(LongSightRate);
        ORCEN_VALUE(PeripheralSightDistance); ORCEN_VALUE(PeripheralSightAngle); ORCEN_VALUE(PeripheralSightRate);
        ORCEN_VALUE(CloseSightDistance); ORCEN_VALUE(CloseSightAngle); ORCEN_VALUE(CloseSightRate);
        ORCEN_VALUE(DetectTime);
        ORCEN_VALUE(SearchDetectTime); ORCEN_VALUE(HearingDistance); ORCEN_VALUE(LadderHearingDistance);
        ORCEN_VALUE(SearchTime); ORCEN_VALUE(SearchRadius); ORCEN_VALUE(BoltSpeed); ORCEN_VALUE(CameraSensitivity);
        ORCEN_VALUE(PriestHealRate); ORCEN_VALUE(PriestHealRange); ORCEN_VALUE(PriestAidRange);
        ORCEN_VALUE(VerticalSensitivity); ORCEN_VALUE(LookUpLimit); ORCEN_VALUE(LookDownLimit);
        ORCEN_VALUE(CameraDistance); ORCEN_VALUE(CameraFOV); ORCEN_VALUE(CameraKickScale);
#undef ORCEN_VALUE
        S += FString::Printf(TEXT(",\"invert_gamepad_y\":%d,\"invert_mouse_y\":%d"),
            V.bInvertGamepadY, V.bInvertMouseY);
        S += FString::Printf(TEXT(",\"invincible\":%d,\"ai\":%d,\"debug_overlays\":%d,\"hitboxes\":%d,\"vision_cones\":%d,\"enemies\":["),
            V.bInvincible, V.bEnableAI, V.bDebugOverlays, V.bHitboxes, V.bVisionCones);
        for (int32 I = 0; I < UE_ARRAY_COUNT(V.Enemies); ++I)
        {
            const FOrcenEnemyTuning& E = V.Enemies[I];
            S += FString::Printf(TEXT("%s{\"kind\":%d,\"hp\":%.3f,\"damage\":%.3f,\"windup\":%.3f,\"recovery\":%.3f,\"pursuit_speed\":%.3f}"),
                I ? TEXT(",") : TEXT(""), I + 1, E.Health, E.Damage, E.Windup, E.Recovery, E.PursuitSpeed);
        }
        return S + TEXT("]");
    }

    FString Frame(UWorld* World)
    {
        const bool bPaused = UGameplayStatics::IsGamePaused(World);
        FString S = FString::Printf(
            TEXT("\"type\":\"frame\",\"encounter\":%d,\"game_s\":%.4f,\"time_scale\":%.4f,\"paused\":%d,\"move\":%s,\"fighters\":["),
            EncounterIndex, World->GetTimeSeconds(), UGameplayStatics::GetGlobalTimeDilation(World),
            bPaused, *Vec(LastMove));
        bool First = true;
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        {
            const AOrcenFighter& F = **It;
            if (!First) S += TEXT(",");
            First = false;
            S += FString::Printf(TEXT("{\"id\":%d,\"kind\":%d,\"pos\":%s,\"vel\":%s,\"yaw\":%.2f,\"hp\":%.2f,\"max_hp\":%.2f,")
                TEXT("\"state\":\"%s\",\"progress\":%.3f,\"remaining\":%.3f,\"awareness\":%.3f,\"alert\":%d,\"search\":%d,\"wounded\":%d,\"followup\":%d"),
                F.GuardId, F.RosterKind(), *Vec(F.GetActorLocation()), *Vec(F.GetVelocity()), F.GetActorRotation().Yaw, F.HP, F.MaxHP,
                *F.ActionName(), F.ActionProgress(), F.ActionRemaining(), F.Awareness, F.bAlerted, F.bSearching, F.bSurvivedTakedown, F.bFollowup);
            S += FString::Printf(TEXT(",\"sprinting\":%d,\"stamina\":%.3f,\"max_stamina\":%.3f,\"exhausted\":%d"),
                F.bSprinting, F.Stamina, F.MaxStamina, F.bExhausted);
            if (F.Kind)
            {
                if (F.IsRunningToBell()) S += TEXT(",\"bell_run\":1");
                if (F.bHeardBell) S += TEXT(",\"heard_bell\":1,\"secondary_patrol\":1");
                // Keep requested movement separate from measured velocity. A guard
                // pushing against cover can still have a nonzero steering vector.
                const FVector Steering = F.GetLastMovementInputVector();
                if (F.IsPriest())
                {
                    S += FString::Printf(TEXT(",\"healing_target\":%d,\"priest_protector\":%d,\"seeking_guards\":%d,\"priest_goal\":%s"),
                        IdOf(F.HealingTarget()), IdOf(F.PriestProtector()), F.SeekingGuards(), *Vec(F.PriestGoal()));
                    if (const auto* Lead = F.EscortSearchLeader())
                        S += FString::Printf(TEXT(",\"escort_search_leader\":%d,\"first_seen_by_guard\":%d"),
                            IdOf(Lead), F.SearchContribution());
                }
                if (F.IsBystander())
                    S += FString::Printf(TEXT(",\"fleeing\":%d,\"seeking_help\":%d,\"retaliating\":%d"),
                        F.IsBystanderFleeing(), F.IsBystanderSeekingHelp(), F.IsBystanderRetaliating());
                if (F.IsAlive() && !Steering.IsNearlyZero())
                    S += FString::Printf(TEXT(",\"steering\":%s,\"route_point\":%s"),
                        *Vec(Steering), *Vec(F.RouteWaypoint()));
                S += FString::Printf(TEXT(",\"personal_contact\":%d,\"detection_progress\":%.4f,\"has_identified\":%d,\"fanning_out\":%d"),
                    F.bHasContact && F.IsAlive(), F.IsAlive() ? F.DetectionProgress() : 0.f,
                    F.bRecognizedPlayer, F.bFanningOut && F.IsAlive());
                if (F.IsThreatAware()) S += TEXT(",\"threat_aware\":1");
                if (F.SearchPartyId())
                    S += FString::Printf(TEXT(",\"party_id\":%d,\"search_leader\":%d,\"body_search\":%d"),
                        F.SearchPartyId(), IdOf(F.SearchLeader()), F.IsBodySearch());
                if (F.IsAlive() && (F.IsCalling() || F.IsListening() || F.ReportSourceId()))
                    S += FString::Printf(TEXT(",\"calling\":%d,\"listening\":%d,\"report_source\":%d"),
                        F.IsCalling(), F.IsListening(), F.ReportSourceId());
                if (F.IsCheckingLadderSound()) S += TEXT(",\"checking_ladder_sound\":1");
                if (F.IsGuard() && (F.bSearching || F.bAlerted))
                    S += FString::Printf(TEXT(",\"last_known\":%s,\"search_destination\":%s"),
                        *Vec(F.LastSeenLocation()), *Vec(F.SearchDestination()));
                if (F.IsGuard() && F.bAlerted && !F.bSearching)
                    S += FString::Printf(TEXT(",\"pursuit_heading\":%s,\"heading_from_motion\":%d"),
                        *Vec(F.InitialSearchHeading()), F.HasObservedHeading());
                if (F.bFanningOut && F.IsAlive())
                {
                    S += FString::Printf(TEXT(",\"search_leg\":%d,\"scanning\":%d,\"search_seconds_left\":%.3f,\"search_radius_cm\":%.3f,")
                        TEXT("\"inspecting\":%d,\"coordinating\":%d,\"search_heading\":%s,\"seen_cells\":%d,\"search_cells\":%d,\"first_seen_by_guard\":%d"),
                        F.SearchLeg, F.bScanning, F.SearchSecondsLeft(), F.CoverageRadius(), F.bInspecting, F.bCoordinating,
                        *Vec(F.InitialSearchHeading()), F.SearchCoverageCount(), F.SearchCellCount(), F.SearchContribution());
                    const auto Area = F.SearchArea();
                    const double Extension = Area.Extension(F.CoverageRadius());
                    if (Extension > 0.)
                    {
                        S += FString::Printf(TEXT(",\"search_extension_cm\":%.3f,\"search_extension_origin\":%s,\"search_extension_directions\":["),
                            Extension, *Vec(Area.Exit));
                        for (int32 I = 0; I < Area.Directions.Num(); ++I)
                        {
                            if (I > 0) S += TEXT(",");
                            S += Vec(Area.Directions[I]);
                        }
                        S += TEXT("]");
                        if (Area.bGallery.IsSet())
                            S += FString::Printf(TEXT(",\"search_extension_gallery\":%d"), Area.bGallery.GetValue());
                    }
                }
                if (OrcenTuning().bVisionCones && F.bFanningOut && F.IsAlive() &&
                    (!F.SearchLeader() || F.IsSearchLeader()))
                {
                    const auto Counts = OrcenCoverage::DebugCounts(F);
                    S += FString::Printf(TEXT(",\"visible_now\":%d,\"seen_earlier\":%d,\"unchecked\":%d,")
                        TEXT("\"unchecked_lower\":%d,\"unchecked_gallery\":%d"),
                        Counts.Visible, Counts.Past, Counts.Unchecked,
                        Counts.Unchecked - Counts.UncheckedGallery, Counts.UncheckedGallery);
                }
            }
            else
            {
                FVector SoundPoint;
                int32 Direction;
                if (F.LadderSound(SoundPoint,Direction))
                    S += FString::Printf(TEXT(",\"ladder_sound\":%d"),Direction);
                S += FString::Printf(TEXT(",\"parry_chain_left\":%.4f,\"parry_cooldown_left\":%.4f"),
                    F.ParryChainLeft(), F.ParryCooldownLeft());
                const bool bCanPayParry = F.CanAffordParry();
                S += FString::Printf(TEXT(",\"parry_cost\":%.3f,\"parry_affordable\":%d,\"parry_exhausted\":%d"),
                    F.ParryCost(), bCanPayParry, F.ParryDeniedTime > 0.f && !bCanPayParry);
                S += FString::Printf(TEXT(",\"parry_held\":%d,\"parry_drain\":%.3f"),
                    F.IsHoldingParry(), F.IsHoldingParry() ? F.ParryDrainRate() : 0.f);
                const auto Offer = F.AvailableTraversal();
                if (F.IsApproaching())
                    S += FString::Printf(TEXT(",\"approach\":\"%s\",\"approach_target\":%s"),
                        F.ApproachingStealth() ? TEXT("takedown") : TEXT("climb"), *Vec(F.ApproachTarget()));
                const TCHAR* Traversal = Offer == EOrcenTraversal::Vault ? TEXT("vault") :
                    Offer == EOrcenTraversal::LadderUp ? TEXT("ladder_up") :
                    Offer == EOrcenTraversal::LadderDown ? TEXT("ladder_down") :
                    Offer == EOrcenTraversal::Mantle ? TEXT("climb") : TEXT("none");
                S += FString::Printf(TEXT(",\"can_climb\":%d,\"traversal_prompt\":\"%s\""),
                    Offer != EOrcenTraversal::None,Traversal);
                const bool bAffordable = F.CanAffordRoll();
                S += FString::Printf(TEXT(",\"roll_cost\":%.3f,\"roll_affordable\":%d,\"roll_denied\":%d,\"roll_damage_fraction\":%.5f"),
                    F.RollCost(), bAffordable, F.RollDeniedTime > 0.f && !bAffordable, F.IncomingDamageMultiplier());
                const FRotator View = F.GetControlRotation().GetNormalized();
                const auto* PC = Cast<APlayerController>(F.GetController());
                if (PC && PC->IsLocalController() && PC->PlayerCameraManager)
                {
                    const auto& Camera = F.GetCameraDiagnostics();
                    const bool bSolvedView = Camera.GameTime >= 0. && PC->GetViewTarget() == &F;
                    const FVector Eye = bSolvedView ? Camera.ActualPosition : PC->PlayerCameraManager->GetCameraLocation();
                    S += FString::Printf(TEXT(",\"camera_pos\":%s"),*Vec(Eye));
                    if (bSolvedView) AppendCameraDiagnostics(S, Camera, View);
                }
                // Both axes are positive up here, before camera inversion or pitch limits.
                if (PC && F.IsAlive() && !bPaused)
                {
                    float MouseX, MouseY;
                    PC->GetInputMouseDelta(MouseX,MouseY);
                    S += FString::Printf(TEXT(",\"mouse_y\":%.4f,\"right_stick_y\":%.4f,\"left_trigger\":%.4f,\"right_trigger\":%.4f"),
                        MouseY, PC->GetInputAnalogKeyState(EKeys::Gamepad_RightY),
                        PC->GetInputAnalogKeyState(EKeys::Gamepad_LeftTriggerAxis),
                        PC->GetInputAnalogKeyState(EKeys::Gamepad_RightTriggerAxis));
                }
                S += FString::Printf(TEXT(",\"look\":[%.2f,%.2f],\"crouched\":%d,\"invulnerable\":%d,\"counter\":%d,\"stealth\":%d,\"roll\":%s"),
                    View.Yaw, View.Pitch, F.bCrouchedStance, F.IsInvulnerable(), IdOf(F.GetCounterTarget()),
                    IdOf(F.GetStealthTarget()), *Vec(F.RollDirection));
            }
            if (F.Kind && F.bCrouchedStance) S += TEXT(",\"crouched\":1");
            if (F.IsUnderLowCover()) S += TEXT(",\"low_cover\":1");
            S += FString::Printf(TEXT(",\"airborne\":%d,\"climbing\":%d,\"on_ladder\":%d"),
                F.IsAirborne(), F.IsClimbing(), F.IsOnLadder());
            if (F.IsOnLadder())
                S += FString::Printf(TEXT(",\"ladder_progress\":%.4f,\"ladder_input\":%.4f,\"ladder_blocked\":%d,")
                    TEXT("\"ladder_attack_direction\":%d,\"ladder_attack_progress\":%.4f"),
                    F.LadderProgress(), F.LadderInput(), F.LadderBlocked(), F.LadderAttackDirection(), F.LadderAttackProgress());
            if (F.IsUsingHideBox())
                S += FString::Printf(TEXT(",\"box_progress\":%.4f,\"entry_seen\":%d"), F.HideBoxProgress(),F.EntryWasSeen());
            if (F.IsClimbing()) S += FString::Printf(TEXT(",\"climb_target\":%s"), *Vec(F.ClimbTarget()));
            S += TEXT("}");
        }
        return S + TEXT("]");
    }
}

void Encounter(UWorld* World)
{
    // Keep history across OpenLevel, clear it when starting a new play session.
    if (!Run.IsValid() || Run.Get() != World->GetGameInstance())
    {
        History.Rows.Reset();
        EncounterIndex = 0;
        Run = World->GetGameInstance();
    }
    const double Now = FPlatformTime::Seconds();
    LastMove = FVector::ZeroVector;
    NextFrame = NextTuning = 0.;
    History.Append(Now, FString::Printf(TEXT("\"type\":\"encounter\",\"id\":%d"), ++EncounterIndex));
    Tuning(World);
}

void Input(const FKey& Key, EInputEvent EventType)
{
    if (EventType != IE_Pressed && EventType != IE_Released) return;
    const TCHAR* Action = nullptr;
    if (Key == EKeys::Gamepad_RightShoulder || Key == EKeys::LeftMouseButton) Action = TEXT("attack");
    else if (Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::RightMouseButton) Action = TEXT("parry");
    else if (Key == EKeys::Gamepad_FaceButton_Right) Action = TEXT("roll_sprint");
    else if (Key == EKeys::LeftAlt || Key == EKeys::ThumbMouseButton) Action = TEXT("roll");
    else if (Key == EKeys::Gamepad_FaceButton_Left || Key == EKeys::LeftControl || Key == EKeys::C) Action = TEXT("crouch");
    else if (Key == EKeys::LeftShift) Action = TEXT("sprint");
    else if (Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::SpaceBar) Action = TEXT("climb");
    if (Action) History.Append(FPlatformTime::Seconds(), FString::Printf(
        TEXT("\"type\":\"input\",\"action\":\"%s\",\"pressed\":%d,\"gamepad\":%d"), Action, EventType == IE_Pressed, Key.IsGamepadKey()));
}

void Event(const TCHAR* Name, const AOrcenFighter& Actor, const AOrcenFighter* Other, float Amount)
{
    FString Fields = FString::Printf(
        TEXT("\"type\":\"event\",\"name\":\"%s\",\"actor\":%d,\"other\":%d,\"amount\":%.3f,\"hp\":%.2f,\"state\":\"%s\",\"remaining\":%.4f,\"pos\":%s,\"yaw\":%.2f"),
        Name, Actor.GuardId, IdOf(Other), Amount, Actor.HP, *Actor.ActionName(), Actor.ActionRemaining(),
        *Vec(Actor.GetActorLocation()), Actor.GetActorRotation().Yaw);
    if (Actor.IsBystander() || (Other && Other->IsBystander()))
        Fields += FString::Printf(TEXT(",\"actor_kind\":%d,\"other_kind\":%d"),
            Actor.RosterKind(), Other ? Other->RosterKind() : -1);
    // The fade may fit between sampled frames. Preserve its exact fraction
    // on contact, before a stagger can interrupt the roll.
    if (!Actor.Kind && Actor.Action == EOrcenAction::Roll)
        Fields += FString::Printf(TEXT(",\"roll_damage_fraction\":%.5f"),Actor.IncomingDamageMultiplier());
    // Preserve the spoken point at both ends of the delay, even when it
    // falls between sampled frames or the caller has already moved on.
    if (FCString::Strcmp(Name,TEXT("chase_call"))==0 || FCString::Strcmp(Name,TEXT("chase_update"))==0)
        Fields += FString::Printf(TEXT(",\"reported_pos\":%s,\"party_id\":%d"),
            *Vec(Actor.LastSeenLocation()),Actor.SearchPartyId());
    if (FCString::Strcmp(Name,TEXT("search_extended"))==0)
        Fields += FString::Printf(TEXT(",\"party_id\":%d,\"during_sweep\":%d,\"search_seconds_left\":%.3f"),
            Actor.SearchPartyId(),Actor.SearchSecondsLeft()>0.f,Actor.SearchSecondsLeft());
    if (Other && FCString::Strcmp(Name,TEXT("knife_contact"))==0)
        Fields += FString::Printf(TEXT(",\"target_pos\":%s"),*Vec(Other->GetActorLocation()));
    History.Append(FPlatformTime::Seconds(),MoveTemp(Fields));
}

void GuardCall(const AOrcenFighter& Source, const AOrcenFighter& Recipient, const FVector& LastKnown,
    const AOrcenFighter* Body)
{
    FString Fields = FString::Printf(
        TEXT("\"type\":\"event\",\"name\":\"guard_call\",\"source\":%d,\"recipient\":%d,\"reported_pos\":%s,\"distance\":%.2f,")
        TEXT("\"party_id\":%d,\"body_search\":%d,\"source_in_sweep\":%d,\"source_has_contact\":%d,\"body_id\":%d"),
        Source.GuardId, Recipient.GuardId, *Vec(LastKnown), Source.GetDistanceTo(&Recipient),
        Body ? Recipient.SearchPartyId() : Source.SearchPartyId(), Body || Source.IsBodySearch(),
        Source.bFanningOut, Source.bHasContact, IdOf(Body));
    if (Source.IsBystander() || Recipient.IsBystander())
        Fields += FString::Printf(TEXT(",\"source_kind\":%d,\"recipient_kind\":%d"),
            Source.RosterKind(), Recipient.RosterKind());
    History.Append(FPlatformTime::Seconds(),MoveTemp(Fields));
}

void Tuning(UWorld* World)
{
    const double Now = FPlatformTime::Seconds();
    FString Current = Settings(World);
    if (Now < NextTuning && LastTuning == Current) return;
    LastTuning = Current;
    NextTuning = Now + 5.;
    History.Append(Now, MoveTemp(Current));
}

void Sample(UWorld* World, const FVector& MoveInput)
{
    const double Now = FPlatformTime::Seconds();
    LastMove = MoveInput;
    if (Now < NextFrame) return;
    NextFrame = Now + .1;
    History.Append(Now, Frame(World));
    Tuning(World);
}

bool Save(UWorld* World, const FString& BasePath, double Now)
{
    if (!World || BasePath.IsEmpty()) return false;
    History.Trim(Now);
    // Only expose a snapshot identifier, never the user's absolute project directory.
    FString Folder = FPaths::ProjectDir();
    FPaths::NormalizeDirectoryName(Folder);
    FString Build = FPaths::GetCleanFilename(Folder);
    if (Build.Len() != 20 || Build[8] != '-' || Build[15] != '-' ||
        !Build.Left(8).IsNumeric() || !Build.Mid(9, 6).IsNumeric())
        Build = TEXT("Orcen-dev");
    else
        Build = Build.Left(15);
    FString Output = FString::Printf(TEXT("{\"type\":\"session\",\"version\":3,\"build\":\"%s\",\"window_s\":%d,")
        TEXT("\"clock\":\"real seconds relative to capture\",\"units\":\"cm, degrees, seconds\",")
        TEXT("\"kinds\":[\"player\""), *Build, WindowSeconds);
    for (int32 Kind=1; Kind<=AOrcenGameMode::MaxRosterKind; ++Kind)
        Output += FString::Printf(TEXT(",\"%s\""),*FString(AOrcenGameMode::KindName(Kind)).ToLower());
    Output += TEXT("],\"ids\":[\"player\"");
    FString Sparse;
    if (auto* Game = World->GetAuthGameMode<AOrcenGameMode>())
    {
        const auto& Names = Game->GuardNames();
        int32 Next = 1;
        while (const FString* Name = Names.Find(Next))
        {
            Output += FString::Printf(TEXT(",\"%s\""),*Name->ToLower());
            ++Next;
        }
        // Scripted encounters may supply large, sparse IDs. Never pad
        // the legacy array with one empty entry per missing guard.
        for (const auto& Name : Names)
            if (Name.Key >= Next)
                Sparse += FString::Printf(TEXT("%s\"%d\":\"%s\""),Sparse.IsEmpty() ? TEXT("") : TEXT(","),
                    Name.Key,*Name.Value.ToLower());
    }
    Output += TEXT("]");
    if (!Sparse.IsEmpty()) Output += TEXT(",\"additional_ids\":{")+Sparse+TEXT("}");
    if (OrcenHills::Enabled()) Output += TEXT(",\"scene\":\"hills\"");
    Output += TEXT("}\n");
    for (const FEntry& Row : History.Rows)
        if (Row.Time <= Now) Output += FString::Printf(TEXT("{\"t\":%.6f,%s}\n"), Row.Time - Now, *Row.Fields);
    Output += FString::Printf(TEXT("{\"t\":0,%s}\n{\"t\":0,%s}\n"), *Settings(World), *Frame(World));
    return FFileHelper::SaveStringToFile(Output, *(BasePath + TEXT(".jsonl")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

namespace
{
    // Use exact filesystem names (including case), link status and sub-second mtimes.
    // Several F8 presses can land in the same wall-clock second.
    namespace FS = std::filesystem;
    bool IsCaptureName(const FString& Name)
    {
        if (Name.Len() != 60 || !Name.EndsWith(TEXT(".jsonl"), ESearchCase::CaseSensitive)) return false;
        FGuid Id;
        if (!FGuid::ParseExact(Name.Mid(22,32), EGuidFormats::Digits, Id) || !Id.IsValid()) return false;
        const auto At = [&Name](int32 I, int32 N = 2){ return FCString::Atoi(*Name.Mid(I,N)); };
        if (!FDateTime::Validate(At(6,4),At(10),At(12),At(15),At(17),At(19),0)) return false;
        const FDateTime Stamp(At(6,4),At(10),At(12),At(15),At(17),At(19));
        return Name.Equals(TEXT("Orcen_") + Stamp.ToString(TEXT("%Y%m%d_%H%M%S_")) +
            Id.ToString(EGuidFormats::Digits) + TEXT(".jsonl"), ESearchCase::CaseSensitive);
    }

    bool CompleteCapture(const FS::path& Path)
    {
        // Match the shared session header and final frame across capture versions.
        std::ifstream Log(Path, std::ios::binary);
        std::string Header;
        if (!std::getline(Log,Header)) return false;
        // Older checkpoints used a one-minute window. Count their complete
        // saves alongside current captures under the same three-save limit.
        static const std::string CurrentWindow = "\"window_s\":" + std::to_string(WindowSeconds) + ",";
        if (!Header.starts_with("{\"type\":\"session\",\"version\":") ||
            (Header.find(CurrentWindow) == std::string_view::npos &&
             Header.find("\"window_s\":60,") == std::string_view::npos)) return false;
        Log.seekg(0,std::ios::end);
        const std::streamoff Bytes = Log.tellg();
        if (Bytes <= 0) return false;
        // Both the ID list and the final frame grow with the roster.
        // Read only as far back as the previous newline in normal saves.
        std::string Tail;
        for (int64 Size=32768; ; Size*=2)
        {
            const auto Read = FMath::Min<int64>(Bytes,Size);
            Tail.resize(Read);
            Log.seekg(Bytes-Read);
            if (!Log.read(Tail.data(),Read) || !Tail.ends_with("]}\n")) return false;
            const auto Start = Tail.rfind('\n',Tail.size()-2);
            if (Start != std::string::npos)
                return std::string_view(Tail).substr(Start+1).starts_with("{\"t\":0,\"type\":\"frame\",");
            if (Read==Bytes) return false;
        }
    }

    void TrimCaptures(const FString& LatestBase)
    {
        const FS::path Latest(TCHAR_TO_UTF8(*(LatestBase + TEXT(".jsonl"))));
        const FS::path Dir = Latest.parent_path();
        std::error_code Error;
        if (!FS::is_directory(FS::symlink_status(Dir,Error)) ||
            !FS::is_directory(FS::symlink_status(Dir.parent_path(),Error))) return;
        struct FCapture { FS::path Path; FS::file_time_type Time; };
        TArray<FCapture> Captures;
        bool bFoundLatest = false;
        for (FS::directory_iterator It(Dir,Error); !Error && It != FS::directory_iterator(); It.increment(Error))
        {
            const FS::path& Path = It->path();
            if (!IsCaptureName(UTF8_TO_TCHAR(Path.filename().string().c_str())) ||
                !FS::is_regular_file(It->symlink_status(Error)) || !CompleteCapture(Path)) continue;
            FS::path Part = Path;
            if (FS::exists(Part.replace_extension(".avi.part"),Error) || Error) continue;
            Captures.Add({Path, It->last_write_time(Error)});
            if (Error) return;
            bFoundLatest |= Path == Latest;
        }
        if (Error || !bFoundLatest) return;
        Captures.Sort([&Latest](const FCapture& A, const FCapture& B)
        {
            if (A.Path == Latest || B.Path == Latest) return B.Path != Latest;
            return A.Time == B.Time ? A.Path > B.Path : A.Time > B.Time;
        });
        for (int32 I = 3; I < Captures.Num(); ++I)
        {
            const FS::path& Log = Captures[I].Path;
            FS::path Movie = Log;
            Movie.replace_extension(".avi");
            const auto Status = FS::symlink_status(Movie,Error);
            if (FS::is_regular_file(Status))
            {
                if (!FS::remove(Movie,Error)) continue;
            }
            else if (Status.type() != FS::file_type::not_found) continue;
            if (!FS::remove(Log,Error))
                UE_LOG(LogTemp, Warning, TEXT("Orcen could not remove old capture %s"), UTF8_TO_TCHAR(Log.filename().string().c_str()));
        }
    }
}

void RetainRecentCaptures(const FString& LatestBase)
{
    // play.sh shares the original Saved/Captures across Saved/Play/<checkpoint> projects.
    const FString Directory = FPaths::GetPath(LatestBase);
    const FString Local = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Captures"));
    FString Project = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir());
    FPaths::NormalizeDirectoryName(Project);
    const FString Play = FPaths::GetPath(Project);
    if (Directory.Equals(Local, ESearchCase::CaseSensitive) ||
        (Play.EndsWith(TEXT("/Saved/Play"), ESearchCase::CaseSensitive) &&
         Directory.Equals(FPaths::GetPath(Play) / TEXT("Captures"), ESearchCase::CaseSensitive)))
        TrimCaptures(LatestBase);
}

#if !UE_BUILD_SHIPPING
bool CheckRetention()
{
    IFileManager& Files = IFileManager::Get();
    const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("TEST_Captures") / FGuid::NewGuid().ToString());
    if (!Files.MakeDirectory(*Dir,true)) return false;
    const auto Base = [&Dir](int32 I) { return Dir / FString::Printf(TEXT("Orcen_20260101_01020%d_%032X"),I,uint32(I)); };
    const auto Write = [](const FString& Path, const FString& Data)
    {
        return FFileHelper::SaveStringToFile(Data,*Path,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
    };
    const auto Capture = [](int32 Version)
    {
        FString Ids, Actors;
        if (Version==3)
            for (int32 I=0; I<100; ++I)
            {
                Ids += FString::Printf(TEXT(",\"sentry %d\""),I+1);
                Actors += FString::Printf(TEXT("%s{\"id\":%d,\"sample\":\"%s\"}"),I ? TEXT(",") : TEXT(""),
                    I+1,*FString::ChrN(340,'x'));
            }
        return FString::Printf(TEXT("{\"type\":\"session\",\"version\":%d,\"window_s\":%d,\"build\":\"test\",\"ids\":[\"player\"%s]}\n")
            TEXT("{\"t\":0,\"type\":\"frame\",\"fighters\":[%s]}\n"), Version, Version < 3 ? 60 : WindowSeconds,*Ids,*Actors);
    };
    bool bOk = true;
    for (int32 I = 1; I <= 6; ++I)
        bOk &= Write(Base(I)+TEXT(".jsonl"),Capture((I+1)/2)) && Write(Base(I)+TEXT(".avi"),TEXT("movie"));
    bOk &= Write(Base(2)+TEXT(".avi.part"),TEXT("busy")) && Write(Base(7)+TEXT(".jsonl"),Capture(3).LeftChop(4)) &&
        Write(Dir / TEXT("Orcen_notes.jsonl"),Capture(3)) && Write(Base(8)+TEXT(".avi"),TEXT("unpaired"));
    RetainRecentCaptures(Base(6)); // The public entry point must ignore custom and test directories.
    TrimCaptures(Base(7)); // Incomplete newest write cannot evict an older recording.
    bOk &= Files.FileExists(*(Base(1)+TEXT(".jsonl")));
    TrimCaptures(Base(6));
    for (int32 I = 1; I <= 6; ++I)
        for (const TCHAR* Ext : {TEXT(".jsonl"),TEXT(".avi")})
            bOk &= Files.FileExists(*(Base(I)+Ext)) == (I == 2 || I >= 4);
    bOk &= Files.FileExists(*(Base(7)+TEXT(".jsonl"))) && Files.FileExists(*(Base(8)+TEXT(".avi"))) &&
        Files.FileExists(*(Dir / TEXT("Orcen_notes.jsonl"))) && Files.FileExists(*(Base(2)+TEXT(".avi.part")));
    return Files.DeleteDirectory(*Dir,false,true) && bOk;
}

bool CheckWindow()
{
    FHistory SampleRows;
    SampleRows.Append(9.999, TEXT("expired"));
    SampleRows.Append(10., TEXT("boundary"));
    SampleRows.Append(25., TEXT("now"));
    if (SampleRows.Rows.Num() != 2 || SampleRows.Rows.First().Time != 10.) return false;
    SampleRows.Trim(40.01);
    if (SampleRows.Rows.Num()) return false;
    for (int32 I = 0; I < MaxRecords + 5; ++I) SampleRows.Append(41., TEXT("event"));
    return SampleRows.Rows.Num() == MaxRecords;
}
#endif
}
