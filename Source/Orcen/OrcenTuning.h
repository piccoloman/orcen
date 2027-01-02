#pragma once

#include "CoreMinimal.h"

// All distances in cm, durations in seconds, angles in degrees.
struct FOrcenEnemyTuning
{
    float Health, Damage, Windup, Recovery;
    float PursuitSpeed = 600.f;
};

struct FOrcenTuning
{
    float PlayerHealth = 100.f;
    float WalkSpeed = 450.f;
    float CrouchSpeed = 180.f;
    float SprintSpeed = 720.f;
    float CrouchSprintSpeed = 320.f;
    float ClimbHeight = 160.f;
    float ClimbDuration = .75f;
    float MaxStamina = 100.f;
    float RollStaminaCost = 25.f;
    float SprintDrain = 20.f;
    float StaminaRecovery = 25.f;
    float SprintRestartPercent = 25.f;
    float ExhaustedSlowdownPercent = 15.f;
    float KnifeDamage = 20.f;
    float KnifeReach = 158.f;
    float KnifeWindup = .16f;
    float KnifeRecovery = .24f;
    float RollDistance = 240.f;
    float RollDuration = .45f;
    float InvulnStart = .05f;
    float InvulnEnd = .36f; // Full protection until the tuck opens, then taper to roll end.
    float ParryWindow = .18f;
    float ParryTurnDegrees = 30.f;
    float ParryCooldown = .60f;
    float ParryStaminaCost = 10.f;
    float ParryHoldDrain = 30.f;
    float CounterWindow = .60f;
    float CounterDamage = 45.f;
    float StealthReach = 150.f;
    float TakedownDuration = 1.35f;
    float TakedownDamage = 100.f;
    float SightDistance = 1450.f;
    float SightAngle = 135.f;
    float SightRate = 1.f;
    float LongSightDistance = 2400.f;
    float LongSightAngle = 10.f;
    float LongSightRate = .60f;
    float PeripheralSightDistance = 500.f;
    float PeripheralSightAngle = 160.f;
    float PeripheralSightRate = .75f;
    float CloseSightDistance = 150.f;
    float CloseSightAngle = 180.f;
    float CloseSightRate = 1.f;
    float AlertRadius = 1600.f;
    float ApproachDistance = 75.f;
    float ChaseCallInterval = 1.25f;
    float ChaseReaction = .30f;
    float CombatTurnRate = 600.f;
    float DetectTime = .50f;
    float SearchDetectTime = .25f;
    float HearingDistance = 400.f;
    float LadderHearingDistance = 600.f;
    float SearchTime = 18.f;
    float SearchRadius = 1000.f; // Solo radius in cm. Search area scales with party size.
    float BoltSpeed = 1000.f;
    float PriestHealRate = 5.f;
    float PriestHealRange = 600.f;
    float PriestAidRange = 1000.f;
    float CameraSensitivity = 1.f;
    float VerticalSensitivity = .65f;
    float LookUpLimit = 15.f;
    float LookDownLimit = 40.f;
    bool bInvertGamepadY = false;
    bool bInvertMouseY = false;
    float CameraDistance = 350.f;
    float CameraFOV = 80.f;
    float CameraKickScale = 1.f;
    bool bInvincible = false;
    bool bEnableAI = true;
    bool bDebugOverlays = true;
    bool bHitboxes = false;
    bool bVisionCones = false;
    bool ShowHitboxes() const { return bDebugOverlays && bHitboxes; }
    bool ShowVisionCones() const { return bDebugOverlays && bVisionCones; }
    FOrcenEnemyTuning Enemies[5] = {
        {70.f, 18.f, .55f, .70f, 610.f},
        {55.f, 12.f, .35f, .80f, 680.f},
        {140.f, 36.f, .90f, 1.10f, 565.f},
        {60.f, 25.f, 1.10f, 1.40f, 365.f},
        {50.f, 0.f, 0.f, 0.f, 450.f}
    };
};

inline FOrcenTuning& OrcenTuning()
{
    static FOrcenTuning Values;
    return Values;
}
