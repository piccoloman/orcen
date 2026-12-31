#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenTestCast.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

// Real game ticks, including controller input, acceleration and stamina. Only
// the opening tell and the relative positions are staged between trials.
void AOrcenFighter::RunSprintTest()
{
    enum ERun { Walk, Sprint, Accelerate, Late, Spent, Cast };
    struct FTrial { ERun Run; bool Side; const TCHAR* Label; };
    static const FTrial Trials[] = {
        {Walk,false,TEXT("walk away")}, {Walk,true,TEXT("walk across")},
        {Sprint,false,TEXT("sprint away")}, {Sprint,true,TEXT("sprint across")},
        {Accelerate,false,TEXT("walk to sprint away")}, {Accelerate,true,TEXT("walk to sprint across")},
        {Late,false,TEXT("late close sprint")}, {Spent,false,TEXT("exhausted sprint")},
        {Cast,true,TEXT("sprint across bolt")}
    };
    constexpr int32 PerGuard = UE_ARRAY_COUNT(Trials) - 1;
    static int32 Frame = 0, Trial = 0, Failures = 0, Reset = 0;
    static bool bStarted = false, bHeld = false, bRan = false, bProtected = false, bFired = false;
    static bool bFollowed = false, bWalked = false;
    static double Peak = 0., Tell = 0.;
    static float Start = 0.f;
    if (++Frame < 4) return;
    const float Time = GetWorld()->GetTimeSeconds();
    APlayerController* PC = CastChecked<APlayerController>(GetController());
    auto Input = [PC](FKey Key, EInputEvent Event, float Value)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Value,1));
    };
    if (Reset > 0)
    {
        --Reset;
        Input(EKeys::Gamepad_LeftX,IE_Axis,0.f);
        Input(EKeys::Gamepad_LeftY,IE_Axis,0.f);
        return;
    }
    if (Trial > 3 * PerGuard)
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_SPRINT_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
        return;
    }
    const int32 Id = Trial / PerGuard + 1;
    const FTrial& T = Trials[Id == 4 ? PerGuard : Trial % PerGuard];
    const FVector Origin(-200,-290,98);
    AOrcenFighter* Guards[5] = {};
    OrcenTrial::OriginalCast(GetWorld(),Guards);
    auto* Attacker = Guards[Id];
    if (!Attacker) { FPlatformMisc::RequestExitWithStatus(false,1); return; }
    if (!bStarted)
    {
        for (int32 I = 1; I <= 4; ++I)
        {
            auto* G = Guards[I];
            G->SetActorTickEnabled(G == Attacker);
            G->LeaveSearch();
            G->SetAction(EOrcenAction::Idle);
            G->GetCharacterMovement()->StopMovementImmediately();
            G->ConsumeMovementInputVector();
            G->SetActorLocation(FVector(2200, 1400-I*180, 98));
        }
        HP = MaxHP;
        Stamina = T.Run == Spent ? 0.f : MaxStamina;
        bExhausted = T.Run == Spent;
        SetAction(EOrcenAction::Idle);
        ConsumeMovementInputVector();
        GetCharacterMovement()->StopMovementImmediately();
        PC->SetControlRotation(FRotator::ZeroRotator);
        SetActorLocationAndRotation(Origin,FRotator(0,180,0));
        const double Gap = Id == 4 ? 650. : T.Run == Late ? 90. : 130.;
        Attacker->SetActorLocationAndRotation(Origin-FVector(Gap,0,0),FRotator::ZeroRotator);
        // A real enemy must identify the player before starting a windup.
        // Stage that prerequisite on every trial, including the first one.
        Attacker->bRecognizedPlayer = true;
        Attacker->Alert(this);
        Attacker->StartSwing();
        Start = Time;
        bStarted = true;
        bRan = bProtected = bFired = bFollowed = bWalked = false;
        Peak = Tell = 0.;
    }
    const float Age = Time - Start;
    const float Windup = OrcenTuning().Enemies[Id-1].Windup;
    const float Transition = Id == 1 ? .30f : Id == 2 ? .15f : .45f;
    float PressAt = T.Run == Accelerate ? Transition : T.Run == Late ? Windup-(Id == 3 ? .15f : .12f) :
        T.Run == Cast ? Windup-.3f : 0.f;
    // Optional probe for measuring a delayed reaction from rest.
    if (T.Run == Sprint) FParse::Value(FCommandLine::Get(),TEXT("OrcenSprintDelay="),PressAt);
    if (T.Run != Walk && !bHeld && Age + .0001f >= PressAt)
    {
        // Shift starts at the exact attack phase being measured. Opening
        // and Controls exercise B's timed transition from walking to sprint.
        Input(EKeys::LeftShift,IE_Pressed,1.f);
        bHeld = true;
    }
    if (T.Run == Walk || T.Run == Accelerate || bHeld)
        Input(T.Side ? EKeys::Gamepad_LeftX : EKeys::Gamepad_LeftY,IE_Axis,1.f);
    bRan |= bSprinting;
    bWalked |= !bSprinting && GetVelocity().Size2D() > 430.;
    bProtected |= IsInvulnerable();
    bFired |= Attacker->BoltTime > 0.f;
    bFollowed |= Attacker->bFollowup;
    Peak = FMath::Max(Peak, GetVelocity().Size2D());
    if (Attacker->Action == EOrcenAction::Strike && Tell == 0.) Tell = GetDistanceTo(Attacker);
    // An escape must clear both acolyte swings. Allow the caster's straight
    // bolt time to cross the aisle. Other trials finish upon any actual hit.
    const float End = Id == 4 ? Windup+.95f : Id == 2 ? 2*Windup+.25f : Windup+.15f;
    if (Age < End && HP == MaxHP) return;
    const bool bEscape = T.Run == Sprint || T.Run == Accelerate || T.Run == Cast;
    const FOrcenTuning& Tuning = OrcenTuning();
    const double ExhaustedSpeed = Tuning.WalkSpeed * (1. - .01 * Tuning.ExhaustedSlowdownPercent);
    const bool bWalkedAtExpectedSpeed = T.Run == Spent ? FMath::IsNearlyEqual(Peak, ExhaustedSpeed, 2.) : Peak > 430.;
    const bool bOk = !bProtected && (bEscape ?
        HP == MaxHP && bRan && Stamina < MaxStamina && Peak > 690. &&
            (T.Run != Accelerate || bWalked) && (Id != 2 || bFollowed) &&
            (Id == 4 ? bFired : Attacker->Action == EOrcenAction::Recovery) :
        HP == MaxHP - Tuning.Enemies[Id-1].Damage &&
            (T.Run == Late ? bRan : !bRan && bWalkedAtExpectedSpeed));
    UE_LOG(LogTemp,Display,TEXT("ORCEN_SPRINT_TEST %s guard %d %s, HP %.0f, peak %.0f, strike gap %.1f cm, displacement %.1f cm"),
        bOk ? TEXT("ok") : TEXT("FAIL"),Id,T.Label,HP,Peak,Tell,FVector::Dist2D(Origin,GetActorLocation()));
    if (!bOk) ++Failures;
    if (bHeld) Input(EKeys::LeftShift,IE_Released,0.f);
    bHeld = bStarted = false;
    Reset = 3;
    ++Trial;
}

// Executed at the end of the combat test, after the ordinary encounter is verified.
// Step the real character controllers in the courtyard at several simulation rates.
bool AOrcenFighter::RunPursuitTests()
{
    AOrcenFighter* Guards[5] = {};
    OrcenTrial::OriginalCast(GetWorld(),Guards);
    for (auto* Guard : Guards)
    {
        if (Guard && Guard->Kind) Guard->SetActorLocation(FVector(2200, 1400 - Guard->Kind*180, 98));
    }
    bool Passed = true;
    auto Check = [&Passed](bool Ok, const FString& Case)
    {
        if (!Ok)
        {
            Passed = false;
            UE_LOG(LogTemp, Error, TEXT("ORCEN_PURSUIT_TEST FAIL %s"), *Case);
        }
        else UE_LOG(LogTemp, Display, TEXT("ORCEN_PURSUIT_TEST ok %s"), *Case);
    };
    auto Place = [this](AOrcenFighter* Guard, FVector From, FVector To)
    {
        for (AOrcenFighter* Fighter : {this, Guard})
        {
            Fighter->SetAction(EOrcenAction::Idle);
            Fighter->ConsumeMovementInputVector();
            Fighter->GetCharacterMovement()->StopMovementImmediately();
            Fighter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
        HP = MaxHP;
        SetActorLocationAndRotation(To, FRotator(0,180,0));
        Guard->SetActorLocationAndRotation(From, FRotator::ZeroRotator);
        Guard->Alert(this);
    };
    auto Move = [](AOrcenFighter* Fighter, float Dt)
    {
        UCharacterMovementComponent* Movement = Fighter->GetCharacterMovement();
        Movement->TickComponent(Dt, LEVELTICK_All, &Movement->PrimaryComponentTick);
    };

    for (int32 KindIndex = 1; KindIndex <= 3; ++KindIndex)
    {
        AOrcenFighter* Guard = Guards[KindIndex];
        if (!Guard) return false;
        for (int32 FPS : {30, 60, 120})
        for (bool Lateral : {false, true})
        {
            const float Dt = 1.f/FPS;
            // The new west stair occupies the old strafe lane. Keep the
            // four-second retreat in the aisle and strafe east of the pier.
            const FVector Start(Lateral ? 875 : -1900, 0, 98);
            const FVector WalkDirection = Lateral ? FVector::RightVector : FVector::ForwardVector;
            Place(Guard, Start, Start + FVector(Lateral ? 135 : 355, 0, 0));
            GetCharacterMovement()->MaxWalkSpeed = 450.f;
            GetCharacterMovement()->Velocity = WalkDirection * 450.f;
            bool WoundUp = false;
            bool InMotion = false;
            bool Bounded = true;
            for (int32 I = 0; I < 4*FPS && HP == MaxHP; ++I)
            {
                AddMovementInput(WalkDirection, 1.f, true);
                Move(this, Dt);
                const FVector Before = Guard->GetActorLocation();
                Guard->UpdateEnemy(Dt, this);
                WoundUp |= Guard->IsWindup();
                InMotion = GetVelocity().Size2D() > 440.;
                Guard->Advance(Dt, this);
                Move(Guard, Dt);
                Bounded &= FVector::Dist2D(Before, Guard->GetActorLocation()) <= 761.*Dt;
                if (WoundUp && (Guard->bFollowup || Guard->Action == EOrcenAction::Recovery)) break;
            }
            Check(WoundUp && InMotion && Bounded && HP == MaxHP - OrcenTuning().Enemies[KindIndex-1].Damage,
                FString::Printf(TEXT("guard %d hits %s on first swing at %d fps"), KindIndex,
                    Lateral ? TEXT("strafe") : TEXT("backpedal"), FPS));
        }
        Guard->SetActorLocation(FVector(2200, 1400 - KindIndex*180, 98));
    }

    AOrcenFighter* Guard = Guards[1];
    Place(Guard, {-1400, 0, 98}, {-1290, 0, 98});
    Guard->StartSwing();
    Guard->Advance(.44f, this);
    const FRotator Heading = Guard->GetActorRotation();
    Roll();
    RollDirection = FVector::RightVector;
    Advance(.1f, this);
    Guard->Advance(.16f, this);
    Check(HP == MaxHP && Guard->Contacts.Contains(this) && Heading.Equals(Guard->GetActorRotation(), .01f),
        TEXT("timed roll avoids a committed strike without redirecting it"));
    Guard->Advance(.1f, this);
    const FVector End = Guard->GetActorLocation();
    Guard->UpdateEnemy(.15f, this);
    Guard->Advance(.15f, this);
    Check(Guard->Action == EOrcenAction::Recovery && Guard->GetActorLocation().Equals(End),
        TEXT("recovery leaves the sentry planted"));

    // The western confessional is narrower than the heavy's reach.
    Guard = Guards[3];
    Place(Guard, {-1040, 1150, 98}, {-860, 1150, 98});
    const FVector BehindCover = Guard->GetActorLocation();
    Guard->StartSwing();
    Guard->Advance(.98f, this);
    Check(HP == MaxHP && Guard->GetActorLocation().Equals(BehindCover) && !Guard->HasMeleePath(this),
        TEXT("cover blocks pursuit steps and melee damage"));

    Guard = Guards[4];
    if (!Guard) return false;
    Place(Guard, {550, 0, 98}, {1000, -300, 98});
    Guard->StartSwing();
    GetCharacterMovement()->Velocity = FVector::RightVector * 450.;
    constexpr float Dt = 1.f / 60.f;
    for (int32 I = 0; I < 120 && HP == MaxHP; ++I)
    {
        AddMovementInput(FVector::RightVector, 1.f, true);
        Move(this, Dt);
        Guard->UpdateEnemy(Dt, this);
        Guard->Advance(Dt, this);
        Guard->StepMagic(Dt);
    }
    Check(HP == MaxHP - OrcenTuning().Enemies[3].Damage && GetActorLocation().Y > 250.,
        TEXT("cantor leads steady strafe before releasing a straight projectile"));
    return Passed;
}
#endif
