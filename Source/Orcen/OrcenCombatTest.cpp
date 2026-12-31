#include "OrcenFighter.h"
#include "OrcenVisuals.h"

#if !UE_BUILD_SHIPPING

#include "OrcenRecorder.h"
#include "OrcenVision.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

namespace
{
    bool VerifyRollCapture(UWorld* World)
    {
        const FString Base = FPaths::ProjectSavedDir() / TEXT("TEST_Captures/Roll");
        if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Base),true) || !OrcenRecorder::Save(World,Base)) return false;
        TArray<FString> Rows;
        TSharedPtr<FJsonObject> Frame;
        if (!FFileHelper::LoadFileToStringArray(Rows,*(Base + TEXT(".jsonl"))) || Rows.IsEmpty() ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Rows.Last()),Frame)) return false;
        for (const auto& Actor : Frame->GetArrayField(TEXT("fighters")))
        {
            const auto& Fighter = Actor->AsObject();
            if (!Fighter->GetIntegerField(TEXT("id")))
                return Fighter->GetStringField(TEXT("state")) == TEXT("Roll") &&
                    Fighter->GetIntegerField(TEXT("invulnerable")) == 0 &&
                    FMath::Abs(Fighter->GetNumberField(TEXT("roll_damage_fraction")) - .5) < .001;
        }
        return false;
    }

    bool VerifySessionCapture(UWorld* World)
    {
        const FString Base = FPaths::ProjectSavedDir() / TEXT("TEST_Captures/Combat");
        if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Base), true) || !OrcenRecorder::Save(World, Base)) return false;
        TArray<FString> Rows;
        if (!FFileHelper::LoadFileToStringArray(Rows, *(Base + TEXT(".jsonl")))) return false;
        double Last = -15.;
        int32 Encounters = 0;
        TSet<FString> Events;
        TMap<int32,int32> ExposedTo;
        bool Frame = false, Tuning = false, RollFields = false;
        int32 AttackPresses = 0, AttackReleases = 0;
        int32 BPresses = 0, BReleases = 0;
        bool Version3 = false;
        int32 HeavyBolts = 0, AcolyteBolts = 0;
        for (const FString& Line : Rows)
        {
            TSharedPtr<FJsonObject> Object;
            if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Line), Object) || !Object) return false;
            const FString Type = Object->GetStringField(TEXT("type"));
            if (Type == TEXT("session"))
            {
                Version3 = Object->GetIntegerField(TEXT("version")) == 3 && Object->GetIntegerField(TEXT("window_s")) == 15;
                continue;
            }
            const double Time = Object->GetNumberField(TEXT("t"));
            if (Time < Last || Time > 0.) return false;
            Last = Time;
            if (Type == TEXT("frame"))
            {
                TMap<int32,int32> CastIds;
                for (const auto& Actor : Object->GetArrayField(TEXT("fighters")))
                {
                    const auto& Fighter = Actor->AsObject();
                    const int32 Id = Fighter->GetIntegerField(TEXT("id"));
                    CastIds.Add(Id,Fighter->GetIntegerField(TEXT("kind")));
                    if (Id==7 && (!Fighter->HasField(TEXT("healing_target")) ||
                        !Fighter->HasField(TEXT("priest_protector")) || !Fighter->HasField(TEXT("seeking_guards")) ||
                        !Fighter->HasField(TEXT("priest_goal")))) return false;
                    if (!Id && (Fighter->HasField(TEXT("lock")) || !Fighter->HasField(TEXT("counter")))) return false;
                    if (!Id) RollFields |= Fighter->GetNumberField(TEXT("roll_cost")) == 25. &&
                        Fighter->HasField(TEXT("roll_affordable")) && Fighter->HasField(TEXT("roll_denied"));
                }
                Frame |= CastIds.Num() == 8 && CastIds.FindRef(5) == 2 && CastIds.FindRef(6) == 1 &&
                    CastIds.FindRef(7) == 5;
            }
            if (Type == TEXT("tuning")) Tuning |= Object->GetNumberField(TEXT("KnifeDamage")) == 20. &&
                Object->GetNumberField(TEXT("RollStaminaCost")) == 25.;
            if (Type == TEXT("input"))
            {
                const FString Action = Object->GetStringField(TEXT("action"));
                if (Action == TEXT("lock") || Action == TEXT("stealth")) return false;
                if (Object->GetNumberField(TEXT("gamepad")) != 1.) continue;
                const bool Pressed = Object->GetNumberField(TEXT("pressed")) > 0.;
                if (Action == TEXT("attack")) ++(Pressed ? AttackPresses : AttackReleases);
                if (Action == TEXT("roll_sprint")) ++(Pressed ? BPresses : BReleases);
            }
            if (Type == TEXT("encounter")) ++Encounters;
            if (Type == TEXT("event"))
            {
                const FString Name = Object->GetStringField(TEXT("name"));
                if (Name == TEXT("bolt_hit") && Object->GetIntegerField(TEXT("other")) == 4)
                {
                    const int32 Victim = Object->GetIntegerField(TEXT("actor"));
                    if (Victim == 3 && Object->GetNumberField(TEXT("amount")) == 25.) ++HeavyBolts;
                    if (Victim == 5 && Object->GetNumberField(TEXT("amount")) == 31.) ++AcolyteBolts;
                }
                if (Name == TEXT("takedown_failed") && Object->GetIntegerField(TEXT("actor")) == 0)
                    ++ExposedTo.FindOrAdd(Object->GetIntegerField(TEXT("other")));
                if (Name == TEXT("guard_call") && Object->GetNumberField(TEXT("source")) == 1 &&
                    Object->GetNumberField(TEXT("recipient")) == 2) Events.Add(TEXT("sentry_to_acolyte"));
                Events.Add(Name);
            }
        }
        return Encounters == 2 && Frame && RollFields && Tuning &&
            AttackPresses == 2 && AttackReleases == 2 &&
            ExposedTo.Num() == 3 && ExposedTo.FindRef(2)==1 && ExposedTo.FindRef(3)==1 && ExposedTo.FindRef(6)==2 &&
            Version3 && BPresses == 3 && BReleases == 3 && HeavyBolts == 1 && AcolyteBolts == 2 &&
            Events.Contains(TEXT("roll_denied")) && Events.Contains(TEXT("roll_spent")) &&
            Events.Contains(TEXT("parry_exhausted")) && Events.Contains(TEXT("parry_spent")) &&
            Events.Contains(TEXT("parry_hold")) && Events.Contains(TEXT("parry_release")) &&
            Events.Contains(TEXT("exhausted")) && Events.Contains(TEXT("sprint_ready")) &&
            Events.Contains(TEXT("parry")) && Events.Contains(TEXT("sentry_to_acolyte")) &&
            Events.Contains(TEXT("dodge")) && Events.Contains(TEXT("alert")) && Events.Contains(TEXT("bolt_hit")) &&
            Events.Contains(TEXT("takedown")) && Events.Contains(TEXT("hit")) && Events.Contains(TEXT("search_started"));
    }
}

// Run against the default encounter with -game -nullrhi -benchmark -fps=30/60/120 -OrcenCombatTest.
// The initial frames intentionally feed real controller events through the gameplay input stack.
// Then step the same action logic at several frame rates and reload the level once.
void AOrcenFighter::RunCombatTest()
{
    static int32 Frame = 0;
    static int32 Failures = 0;
    static bool bReload = false;
    static TWeakObjectPtr<AOrcenFighter> FirstPlayer;
    static FVector FirstPosition, FirstPatrol;
    static float StaminaBeforeAttack = 0.f, HoldCheckStart = 0.f;
    auto Expect = [](bool bPassed, const TCHAR* Description)
    {
        if (!bPassed)
        {
            UE_LOG(LogTemp, Error, TEXT("ORCEN_COMBAT_TEST FAIL %s"), Description);
            ++Failures;
        }
        else UE_LOG(LogTemp, Display, TEXT("ORCEN_COMBAT_TEST ok %s"), Description);
    };
    auto Finish = []()
    {
        UE_LOG(LogTemp, Display, TEXT("ORCEN_COMBAT_TEST %s (%d failures)"), Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
    };

    AOrcenFighter* Fighters[8] = {};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->GuardId < 8) Fighters[It->GuardId] = *It;
    AOrcenFighter* Sentry = Fighters[1];
    AOrcenFighter* Acolyte = Fighters[2];
    AOrcenFighter* Heavy = Fighters[3];
    AOrcenFighter* Caster = Fighters[4];
    auto* OuterAcolyte = Fighters[5];
    auto* OuterSentry = Fighters[6];
    auto* Healer = Fighters[7];
    if (!Sentry || !Acolyte || !Heavy || !Caster || !OuterAcolyte || !OuterSentry || !Healer)
    {
        Expect(false, TEXT("all seven enemies spawned"));
        Finish();
        return;
    }
    // Let the spawn finish the short drop to the flagstones before pressing
    // a ground-only control or advancing the post-restart melee scenarios.
    if ((Frame == 0 || (bReload && FirstPlayer.Get() != this)) &&
        IsAirborne() && GetWorld()->GetTimeSeconds() < .25f) return;
    if (Frame == 0 || (bReload && FirstPlayer.Get() != this))
    {
        Expect(Healer->IsPriest() && Healer->IsAlive() && Healer->HP==OrcenTuning().Enemies[4].Health,
            TEXT("healthy priest keeps a separate id from the two outer guards"));
        Expect(OuterAcolyte->Kind == 2 && OuterSentry->Kind == 1 && OuterAcolyte->IsAlive() && OuterSentry->IsAlive(),
            TEXT("two additional guards spawned with distinct ids and matching archetypes"));
        const FVector Pos = GetActorLocation();
        Expect(FMath::IsNearlyEqual(Pos.X, -1800., .01) && FMath::IsNearlyZero(Pos.Y, .01) &&
            Pos.Z >= 97. && Pos.Z <= 104. && GetActorForwardVector().X > .999,
            bReload ? TEXT("restart at west gate facing the sentry") : TEXT("initial spawn at west gate facing the sentry"));
    }
    if (bReload)
    {
        if (FirstPlayer.Get() == this) return;
        Expect(HP == 100.f && Action == EOrcenAction::Idle && !GetCounterTarget(), TEXT("new player after restart"));
        Expect(Stamina == MaxStamina && !bExhausted, TEXT("retry restores sprint capacity"));
        Expect(Sentry->IsAlive() && !Heavy->bSurvivedTakedown && Caster->BoltTime <= 0.f, TEXT("enemies restored on restart"));
        const FVector S = Sentry->GetActorLocation();
        SetActorLocation(S + FVector(360,0,0));
        Sentry->UpdateEnemy(.20f, this);
        Expect(Sentry->Awareness > 0.f && !Acolyte->bAlerted, TEXT("ordinary suspicion stays local"));
        Sentry->UpdateEnemy(.45f, this);
        Expect(Sentry->bHasContact && Acolyte->bAlerted && !Acolyte->bHasContact &&
            Acolyte->LastKnown.Equals(GetActorLocation()) && !Heavy->bAlerted && !Caster->bAlerted &&
            OuterSentry->bAlerted && OuterSentry->IsListening() && !OuterSentry->bHasContact &&
            OuterSentry->LastKnown.Equals(GetActorLocation()) && !OuterAcolyte->bAlerted,
            TEXT("spawn sentry alerts only the nearby acolyte and west gallery sentry"));
        const FVector Report = Acolyte->LastKnown;
        Acolyte->SetActorRotation(FRotator(0,-40,0));
        SetActorLocation(S + FVector(110,0,0));
        Acolyte->UpdateEnemy(.1f, this);
        Expect(Acolyte->LastKnown.Equals(Report) && !Acolyte->bCanCall &&
            !Acolyte->bHasContact && Acolyte->GetActorRotation().Yaw != -40.,
            TEXT("reported guard turns toward last known point without tracking or relaying"));
        Sentry->UpdateEnemy(.05f, this);
        Expect(Sentry->IsWindup() && Acolyte->IsListening() && Acolyte->LastKnown.Equals(Report) &&
            Sentry->LastKnown.Equals(GetActorLocation()), TEXT("initial call stays frozen as the witness tracks a moving target"));
        // The west pier separates the arriving heavy from the player.
        Heavy->SetActorLocation(S + FVector(670,1100,0));
        Sentry->UpdateEnemy(.05f, this);
        Expect(Heavy->bAlerted && !Heavy->bCanCall && !Heavy->HasSight(this) && Sentry->IsWindup(),
            TEXT("newcomer behind cover hears ongoing melee windup"));
        Heavy->UpdateEnemy(3.1f, this);
        Expect(Heavy->bAlerted && !Heavy->bSearching && Heavy->SearchRemaining == 0.f,
            TEXT("travel to the reported position does not consume search time"));
        Sentry->UpdateEnemy(.05f, this);
        Expect(Heavy->bAlerted && !Heavy->IsListening() && Heavy->LastKnown.Equals(GetActorLocation()),
            TEXT("an unchanged sighting does not make a pursuing guard pause repeatedly"));
        const FVector Confirmed = Sentry->LastKnown;
        // Cross behind the west pier while still within the sentry's cone.
        SetActorLocation(S + FVector(595,900,0));
        Sentry->UpdateEnemy(.1f, this);
        Expect(OrcenVision::Evaluate(Sentry->GetActorForwardVector(),GetActorLocation()-S).bFocused &&
            !Sentry->HasSight(this) && !Sentry->bHasContact && Sentry->LastKnown.Equals(Confirmed),
            TEXT("a target hidden by the west pier is not tracked"));
        SetActorLocation(S + FVector(400,0,0));
        Sentry->UpdateEnemy(.1f, this);
        Expect(Sentry->bHasContact && Heavy->IsListening() && Heavy->LastKnown.Equals(Confirmed),
            TEXT("reacquisition calls out a fresh position before changing pursuit"));
        Heavy->UpdateEnemy(OrcenTuning().ChaseReaction, this);
        Expect(!Heavy->IsListening() && Heavy->LastKnown.Equals(GetActorLocation()),
            TEXT("the new report takes effect after the reaction"));
        Sentry->SetAction(EOrcenAction::Strike, .10f);
        Caster->SetActorLocation(S + FVector(-950,1000,0));
        Sentry->UpdateEnemy(.01f, this);
        Expect(Caster->bAlerted && !Caster->bCanCall, TEXT("guard entering during a strike gets a direct report"));
        Caster->UpdateEnemy(3.1f, this);
        Sentry->SetAction(EOrcenAction::Recovery, .7f);
        Sentry->UpdateEnemy(.01f, this);
        Expect(Caster->bAlerted && !Caster->bSearching && !Caster->IsListening() &&
            Caster->LastKnown.Equals(GetActorLocation()), TEXT("a guard summoned mid-strike keeps its destination during recovery"));
        Expect(OrcenRecorder::CheckWindow(), TEXT("recorder real-time 15s cutoff and memory bound"));
        Expect(VerifySessionCapture(GetWorld()), TEXT("recorded gameplay JSON, timestamps and restart markers"));
        Expect(RunPursuitTests(), TEXT("moving-target melee and active defense"));
        Finish();
        return;
    }

    APlayerController* PC = CastChecked<APlayerController>(GetController());
    UPoseableMeshComponent* Body = FindComponentByClass<UPoseableMeshComponent>();
    auto Send = [PC](FKey Key, EInputEvent Event, float Value = 1.f)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Value, 1));
    };
    // Let B reach its undilated hold threshold before moving, at any test rate.
    static double BDown = 0.;
    if (Frame == 5 && GetWorld()->GetRealTimeSeconds() - BDown < .2) return;
    // Keep discrete controller presses on separate ticks. The three long,
    // input-free waits during the takedown follow the original 60 Hz timeline
    // in game seconds so that the checks land on the same animation phases.
    if (Frame == 38 || Frame == 78 || Frame == 92)
    {
        const int32 Next = Frame == 38 ? 78 : Frame == 78 ? 92 : 123;
        if (GetWorld()->GetTimeSeconds() - HoldCheckStart + .0001f < (Next - 38) / 60.f) return;
        Frame = Next;
    }
    else ++Frame;
    switch (Frame)
    {
    case 3:
    {
        UStaticMeshComponent* Knife = nullptr;
        for (UStaticMeshComponent* Item : TInlineComponentArray<UStaticMeshComponent*>(this))
            if (Item->GetFName() == TEXT("Knife")) Knife = Item;
        Expect(Body && Body->GetSocketLocation(TEXT("head")).Z > GetActorLocation().Z + 45., TEXT("upright pose"));
        Expect(Body && Knife && Knife->GetStaticMesh() &&
            FVector::Dist(Body->GetSocketLocation(TEXT("hand_r")), Knife->GetComponentLocation()) < 18., TEXT("knife grip"));
        FirstPosition = GetActorLocation();
        FirstPatrol = Acolyte->GetActorLocation();
        FirstPlayer = this;
        Send(EKeys::Gamepad_FaceButton_Left, IE_Pressed);
        BDown = GetWorld()->GetRealTimeSeconds();
        Send(EKeys::Gamepad_FaceButton_Right, IE_Pressed);
        break;
    }
    case 5:
        Send(EKeys::Gamepad_FaceButton_Left, IE_Released, 0.f);
        Expect(bCrouchedStance, TEXT("X toggles crouch"));
        Expect(!bSprinting && Stamina == MaxStamina, TEXT("pressing B at rest costs nothing"));
        break;
    case 6:
        Expect(Action == EOrcenAction::Idle && !bSprinting && Stamina == MaxStamina,
            TEXT("holding B at rest neither rolls nor spends stamina"));
        break;
    case 15:
        Expect(bSprinting && GetCharacterMovement()->MaxWalkSpeed == 320.f && Stamina < MaxStamina,
            TEXT("holding B accelerates crouched movement and spends stamina"));
        OrcenTuning().CrouchSprintSpeed = 370.f;
        break;
    case 19:
        Expect(bSprinting && GetCharacterMovement()->MaxWalkSpeed == 370.f, TEXT("live crouch sprint tuning"));
        OrcenTuning().CrouchSprintSpeed = 320.f;
        Send(EKeys::Gamepad_FaceButton_Right, IE_Released, 0.f);
        break;
    case 22:
        Expect(Action == EOrcenAction::Idle && !bSprinting && GetCharacterMovement()->MaxWalkSpeed == 180.f,
            TEXT("releasing B returns to crouch speed without rolling"));
        Stamina = 25.f;
        break;
    case 24:
        Send(EKeys::Gamepad_LeftY, IE_Axis, 0.f);
        Expect(GetActorLocation().X > FirstPosition.X + 1., TEXT("left stick moves forward"));
        Expect(Acolyte->GetActorLocation().X < FirstPatrol.X - 1., TEXT("controller-free AI patrol movement"));
        Expect(Body && Body->GetSocketLocation(TEXT("head")).Z < GetActorLocation().Z + 45., TEXT("crouch locomotion pose"));
        StaminaBeforeAttack = Stamina;
        Send(EKeys::Gamepad_RightShoulder, IE_Pressed);
        break;
    case 26:
        Send(EKeys::Gamepad_RightShoulder, IE_Released, 0.f);
        Expect(IsWindup() && !bCrouchedStance, TEXT("RB starts knife swing"));
        Expect(Stamina > StaminaBeforeAttack, TEXT("stamina recharges during knife windup"));
        break;
    case 28:
        SetAction(EOrcenAction::Idle);
        Send(EKeys::LeftShift, IE_Pressed);
        break;
    case 31:
        Expect(bSprinting && !bCrouchedStance && GetCharacterMovement()->MaxWalkSpeed == 720.f, TEXT("Shift accelerates upright movement"));
        OrcenTuning().SprintSpeed = 900.f;
        Stamina = 24.f;
        Send(EKeys::Gamepad_FaceButton_Right, IE_Pressed);
        break;
    case 32:
        Send(EKeys::Gamepad_FaceButton_Right, IE_Released, 0.f);
        break;
    case 34:
        Expect(Action == EOrcenAction::Idle && !CanAffordRoll() && RollDeniedTime > 0.f &&
            Stamina > 20.f && Stamina < 24.f, TEXT("B below roll cost keeps the active sprint and only charges running"));
        Expect(bSprinting && GetCharacterMovement()->MaxWalkSpeed == 900.f, TEXT("live upright sprint tuning"));
        OrcenTuning().SprintSpeed = 720.f;
        Stamina = .01f;
        break;
    case 36:
        Expect(!bSprinting && bExhausted && FMath::IsNearlyEqual(GetCharacterMovement()->MaxWalkSpeed, 382.5f, .01f),
            TEXT("exhaustion ends the sprint and slows walking by fifteen percent"));
        Send(EKeys::LeftShift, IE_Released, 0.f);
        Send(EKeys::Gamepad_LeftY, IE_Axis, 0.f);
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocationAndRotation(Sentry->GetActorLocation() - FVector(110,0,0), FRotator::ZeroRotator);
        bCrouchedStance = true;
        GetCharacterMovement()->Velocity = FVector(320,0,0);
        Sentry->UpdateEnemy(.1f, this);
        GetCharacterMovement()->StopMovementImmediately();
        Expect(!Sentry->bSearching && !Sentry->bAlerted, TEXT("crouched sprint is silent"));
        Expect(GetStealthTarget() == Sentry, TEXT("rear takedown available"));
        Send(EKeys::Gamepad_RightShoulder, IE_Pressed);
        break;
    case 38:
        HoldCheckStart = GetWorld()->GetTimeSeconds();
        Send(EKeys::Gamepad_RightShoulder, IE_Released, 0.f);
        Expect(Sentry->IsAlive() && Sentry->IsHeld() && Action == EOrcenAction::Stealth &&
            GetDistanceTo(Sentry) > 107.f, TEXT("RB starts a hold without instant damage or teleport"));
        break;
    case 78:
        Expect(bExhausted && Stamina > 15.f && Stamina < 25.f, TEXT("exhaustion lockout below 25 percent"));
        Expect(Sentry->IsHeld() && Sentry->HP == Sentry->MaxHP && GetDistanceTo(Sentry) < 90.f,
            TEXT("approach reaches captive before impact"));
        break;
    case 92:
        Expect(!Sentry->IsAlive() && Action == EOrcenAction::Stealth && !Acolyte->bAlerted && !Heavy->bAlerted &&
            !Caster->bAlerted && !OuterSentry->bAlerted && !OuterAcolyte->bAlerted,
            TEXT("unobserved opening kill stays silent during recovery with AI enabled"));
        Expect(OuterSentry->GetActorLocation().Y < OuterSentry->Home.Y - 100. &&
            OuterAcolyte->GetActorLocation().X > OuterAcolyte->Home.X + 100. &&
            OuterAcolyte->GetActorLocation().Z > 510. && OuterSentry->GetActorLocation().Z > 510. &&
            !OuterSentry->bSearching && !OuterAcolyte->bSearching,
            TEXT("both new guards advance on their separate patrol routes"));
        break;
    case 123:
        Expect(!bExhausted && Stamina >= 25.f, TEXT("takedown recovery unlocks sprint"));
        Expect(Action == EOrcenAction::Idle && !Sentry->IsAlive(), TEXT("completed takedown returns control"));
        OrcenTuning().bEnableAI = false;
        Heavy->SetActorLocationAndRotation(GetActorLocation() + FVector(480,0,0), FRotator(0,180,0));
        PC->SetControlRotation(FRotator(5.,25.,0.));
        Send(EKeys::Gamepad_LeftTrigger, IE_Pressed);
        break;
    case 125:
        Send(EKeys::Gamepad_LeftTrigger, IE_Released, 0.f);
        Expect(PC->GetControlRotation().Equals(FRotator(5.,25.,0.),.05) && GetActorForwardVector().X>.99,
            TEXT("a visible heavy leaves the independent view and fighter heading unchanged"));
        Send(EKeys::Gamepad_LeftShoulder, IE_Pressed);
        break;
    case 127:
        Send(EKeys::Gamepad_LeftShoulder, IE_Released, 0.f);
        Expect(Action == EOrcenAction::Parry, TEXT("LB starts parry"));
        SetAction(EOrcenAction::Idle);
        Stamina = MaxStamina;
        Send(EKeys::Gamepad_FaceButton_Right, IE_Pressed);
        break;
    case 128:
        Expect(Action == EOrcenAction::Idle && Stamina == MaxStamina,TEXT("B waits for release before rolling"));
        Send(EKeys::Gamepad_FaceButton_Right, IE_Released, 0.f);
        break;
    case 129:
        Expect(Action == EOrcenAction::Roll && RollDirection.X < -.9, TEXT("B starts neutral back roll"));
        Expect(Stamina == 75.f && !bExhausted, TEXT("controller roll spends 25 once and pauses recovery"));
        break;
    default: break;
    }
    if ((Frame >= 6 && Frame < 24) || (Frame >= 28 && Frame < 36)) Send(EKeys::Gamepad_LeftY, IE_Axis);
    if (Frame != 130) return;

    const FVector Here(-1200,0,100);
    // Run the normal player tick sequence with no free idle frames between
    // rolls. Every input while rolling must preserve progress and stamina.
    FOrcenTuning& Tuning = OrcenTuning();
    Expect(Tuning.RollStaminaCost == 25.f && MaxStamina == 100.f, TEXT("default bar affords four rolls"));
    for (int32 FPS : {30,60,120})
    {
        SetActorLocationAndRotation(Here, FRotator::ZeroRotator);
        SetAction(EOrcenAction::Idle);
        Stamina = MaxStamina;
        bExhausted = false;
        bool bChain = true;
        const float Dt = 1.f / FPS;
        for (int32 I = 1; I <= 4; ++I)
        {
            const float After = MaxStamina - I*25.f;
            const FVector Start = GetActorLocation();
            Roll();
            bChain &= Action == EOrcenAction::Roll && Stamina == After && RollDeniedTime == 0.f;
            for (int32 Step = 0; Action == EOrcenAction::Roll && Step < FPS; ++Step)
            {
                const float Remaining = ActionRemaining();
                Roll();
                bChain &= ActionRemaining() == Remaining && Stamina == After;
                MoveAndLook(Dt);
                Advance(Dt,this);
                bChain &= Stamina == After;
            }
            bChain &= Action == EOrcenAction::Idle &&
                FMath::Abs(FVector::Dist2D(Start,GetActorLocation()) - Tuning.RollDistance) < 1.;
        }
        const FVector End = GetActorLocation();
        Roll();
        Advance(.12f,this);
        Expect(bChain && bExhausted && Stamina == 0.f && RollDeniedTime > 0.f &&
            Action == EOrcenAction::Idle && !IsInvulnerable() && GetActorLocation().Equals(End),
            *FString::Printf(TEXT("four paid rolls, busy presses ignored, fifth denied at %d FPS"),FPS));
    }
    bCrouchedStance = true;
    Parry();
    Expect(Action==EOrcenAction::Idle && Stamina==0.f && bCrouchedStance && !CanAffordParry() &&
        ParryCost()==10.f && ParryDeniedTime>0.f && RollDeniedTime==0.f,
        TEXT("empty bar denies parry without breaking crouch and replaces the roll warning"));
    Stamina = 9.99f;
    Parry();
    Expect(Action==EOrcenAction::Idle && Stamina==9.99f,TEXT("just under parry cost is denied without spending"));
    Stamina = 10.f;
    Parry();
    Expect(Action==EOrcenAction::Parry && Stamina==0.f && bExhausted && ParryDeniedTime==0.f,
        TEXT("exact parry cost works even before sprint unlocks"));
    MoveAndLook(.17f);
    Advance(.17f,this);
    Expect(Action==EOrcenAction::Parry && Stamina==0.f,TEXT("missed parry pays once with no active regeneration"));
    Advance(.02f,this);
    MoveAndLook(.28f);
    Advance(.28f,this);
    Expect(Action==EOrcenAction::Recovery && Stamina==0.f,TEXT("missed parry recovery does not refund stamina"));
    Advance(.02f,this);
    UpdateSprint(.96f,false);
    bCrouchedStance = true;
    Roll();
    Expect(bExhausted && Stamina == 24.f && bCrouchedStance && Action == EOrcenAction::Idle,
        TEXT("recovery resumes after roll and rejected input preserves crouch"));
    MoveAndLook(0.f);
    Expect(FMath::IsNearlyEqual(GetCharacterMovement()->MaxWalkSpeed, 153.f, .01f),
        TEXT("exhaustion slows crouch movement by fifteen percent"));
    Tuning.ExhaustedSlowdownPercent = 30.f;
    MoveAndLook(0.f);
    Expect(FMath::IsNearlyEqual(GetCharacterMovement()->MaxWalkSpeed, 126.f, .01f),
        TEXT("live tuning adjusts exhausted movement"));
    Tuning.ExhaustedSlowdownPercent = 15.f;
    MoveAndLook(.04f);
    Expect(!bExhausted && Stamina == 25.f && CanAffordRoll() && GetCharacterMovement()->MaxWalkSpeed == 180.f,
        TEXT("one second of recovery restores crouch speed and exactly one roll"));
    Roll();
    Expect(Action == EOrcenAction::Roll && Stamina == 0.f && bExhausted && RollDeniedTime == 0.f,
        TEXT("exact cost is accepted and clears the denial notice"));
    SetAction(EOrcenAction::Idle);
    bExhausted = false;
    Tuning.RollStaminaCost = 33.f;
    Stamina = 32.99f;
    Roll();
    Expect(Action == EOrcenAction::Idle && Stamina == 32.99f && !CanAffordRoll(),
        TEXT("just under the live custom roll cost is denied without spending"));
    Stamina = 80.f;
    Roll();
    Expect(Action == EOrcenAction::Roll && Stamina == 47.f, TEXT("live roll cost charges the configured amount"));
    SetAction(EOrcenAction::Idle);
    Stamina = MaxStamina;
    Tuning.MaxStamina = 20.f;
    Roll();
    Expect(Action == EOrcenAction::Roll && RollCost() == 20.f && MaxStamina == 20.f && Stamina == 0.f,
        TEXT("a full resized bar still funds one roll when cost exceeds capacity"));
    SetAction(EOrcenAction::Idle);
    Tuning.RollStaminaCost = 0.f;
    Tuning.ParryStaminaCost = 0.f;
    Parry();
    Expect(Action==EOrcenAction::Parry && Stamina==0.f,TEXT("zero parry cost permits practice with an empty bar"));
    SetAction(EOrcenAction::Idle);
    Tuning.ParryStaminaCost = 35.f;
    Stamina = MaxStamina;
    Parry();
    Expect(Action==EOrcenAction::Parry && ParryCost()==20.f && Stamina==0.f,
        TEXT("a full resized bar affords one parry even when configured cost exceeds capacity"));
    SetAction(EOrcenAction::Idle);
    Tuning.ParryStaminaCost = 10.f;
    Roll();
    Expect(Action == EOrcenAction::Roll && Stamina == 0.f, TEXT("zero cost permits free rolls for tuning"));
    SetAction(EOrcenAction::Idle);
    Tuning.RollStaminaCost = 25.f;
    Stamina = MaxStamina = Tuning.MaxStamina = 100.f;
    bExhausted = false;

    BeginParry(EKeys::RightMouseButton);
    Advance(.035f,this);
    EndParry(EKeys::RightMouseButton);
    Advance(.14f,this);
    Expect(Action==EOrcenAction::Parry && !IsHoldingParry() && Stamina==90.f &&
        FMath::IsNearlyEqual(ActionRemaining(),.005f,.0001f),TEXT("a quick tap keeps the full 180 ms for ten stamina"));
    Advance(.015f,this);
    Expect(Action==EOrcenAction::Recovery && Stamina==90.f && FMath::IsNearlyEqual(Duration,.30f),
        TEXT("releasing early adds no extension or drain"));
    Advance(.30f,this);
    BeginParry(EKeys::Gamepad_LeftShoulder);
    Advance(.17f,this);
    Expect(Stamina==80.f && !IsHoldingParry(),TEXT("a held press still pays only its initial cost during startup"));
    EndParry(EKeys::RightMouseButton);
    Advance(.26f,this);
    Expect(IsHoldingParry() && FMath::IsNearlyEqual(Stamina,72.5f,.001f),
        TEXT("only the 250 ms beyond the base window drain at 30 per second"));
    EndParry(EKeys::Gamepad_LeftShoulder);
    Expect(!IsHoldingParry() && Action==EOrcenAction::Recovery && FMath::IsNearlyEqual(Duration,.30f),
        TEXT("releasing the matching button ends the hold in normal recovery"));
    Advance(.31f,this);
    Stamina=13.f;
    BeginParry(EKeys::RightMouseButton);
    Advance(.30f,this);
    Expect(Stamina==0.f && bExhausted && !IsHoldingParry() && Action==EOrcenAction::Recovery,
        TEXT("a held parry ends when the last three stamina run out"));
    EndParry(EKeys::RightMouseButton);
    Advance(.31f,this);
    Stamina=MaxStamina;
    bExhausted=false;

    SetActorLocationAndRotation(Here, FRotator::ZeroRotator);
    Heavy->SetActorLocationAndRotation(Here + FVector(110,0,0), FRotator::ZeroRotator);
    SetAction(EOrcenAction::Idle);
    bCrouchedStance = true;
    Heavy->bSearching = true;
    Expect(GetStealthTarget() == Heavy && Heavy->SurvivesTakedown(), TEXT("a healthy heavy offers a nonlethal ambush"));
    Heavy->bSearching = false;
    OrcenTuning().TakedownDuration = 2.f;
    Attack();
    Advance(1.15f, this);
    Expect(Heavy->IsHeld() && Heavy->HP == Heavy->MaxHP, TEXT("custom takedown duration delays impact"));
    Advance(.1f, this);
    Expect(Heavy->MaxHP==140.f && Heavy->HP==40.f && Heavy->bSurvivedTakedown && Heavy->bAlerted &&
        !bCrouchedStance && Heavy->bHasContact && Heavy->bRecognizedPlayer && Heavy->LastKnown.Equals(GetActorLocation(),1.),
        TEXT("surviving heavy recognizes the attacker and reports the current position"));
    OrcenTuning().TakedownDuration = 1.35f;
    Heavy->SetActorRotation(FRotator(0,180,0));
    SetAction(EOrcenAction::Idle);
    for (int32 FPS : {30, 60, 120})
    {
        Heavy->HP = Heavy->MaxHP;
        Attack();
        for (int32 I = 0; I < FPS; ++I) Advance(1.f / FPS, this);
        Expect(Heavy->HP == Heavy->MaxHP - 20.f && Action == EOrcenAction::Idle,
            *FString::Printf(TEXT("one contact at %d FPS"), FPS));
    }
    Attack();
    Advance(.60f, this);
    Expect(Heavy->HP == Heavy->MaxHP - 40.f, TEXT("long frame spanning entire strike"));
    Parry();
    Heavy->StartSwing();
    Heavy->Advance(.95f, this);
    Expect(HP == MaxHP && GetCounterTarget() == Heavy && Heavy->Action == EOrcenAction::Stagger, TEXT("frontal parry opens counter"));
    Attack();
    Advance(.10f,this);
    ReceiveHit(Caster,25.f,true);
    Expect(HP == MaxHP-25.f && Action == EOrcenAction::Counter && CounterTarget.Get()==Heavy &&
        FMath::IsNearlyEqual(ActionRemaining(),.22f,.00001f),TEXT("bolt damages the player without cancelling the counter"));
    Advance(.60f, this);
    Expect(Heavy->HP == Heavy->MaxHP - 85.f, TEXT("counter damage"));
    HP = MaxHP;
    Roll();
    Advance(.10f, this);
    ReceiveHit(Heavy, 12.f);
    Expect(HP == MaxHP && IsInvulnerable(), TEXT("roll iframe prevents hit"));
    Advance(.20f, this);
    ReceiveHit(Heavy, 12.f);
    Expect(HP == MaxHP && IsInvulnerable() && Action == EOrcenAction::Roll, TEXT("roll still protected at 300 ms"));
    Advance(.16f, this);
    ReceiveHit(Heavy, 12.f);
    Expect(HP == MaxHP - 12.f && !IsInvulnerable(), TEXT("full damage returns after roll"));
    SetAction(EOrcenAction::Idle);
    Heavy->SetActorLocation(Heavy->Home);
    SetActorLocationAndRotation(Here, FRotator::ZeroRotator);

    SetActorRotation(FRotator(0,180,0));
    Parry();
    ReceiveHit(Heavy, 8.f);
    Expect(HP == MaxHP - 20.f && !GetCounterTarget(), TEXT("rear attack beats parry"));
    HP += 8.f;
    SetAction(EOrcenAction::Idle);
    SetActorRotation(FRotator::ZeroRotator);
    // The caster acts alone here. Do not inherit the prior heavy's party.
    for (auto* Enemy : {Heavy,Acolyte,Caster,OuterSentry,OuterAcolyte}) Enemy->LeaveSearch();
    // The attacks and rolls above advanced inside a single game frame.
    // Let the animated pose catch up before targeting the standing player.
    auto* Visuals = FindComponentByClass<UOrcenVisuals>();
    Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
    Caster->SetActorLocationAndRotation(Here + FVector(450,0,0), FRotator(0,180,0));
    Caster->UpdateEnemy(.3f, this);
    Expect(!Caster->bAlerted && Caster->Awareness > 0.f, TEXT("partial detection before alert"));
    Caster->UpdateEnemy(.4f, this);
    Expect(Caster->bAlerted && Caster->IsWindup(), TEXT("noticed player triggers casting"));
    Caster->SetActorLocation(Here + FVector(130,0,0));
    Caster->Advance(.30f,this);
    Attack();
    Advance(.60f,this);
    Caster->Advance(.60f,this);
    Expect(Caster->IsWindup() && FMath::IsNearlyEqual(Caster->ActionRemaining(),.2f,.00001f) &&
        Caster->HP == Caster->MaxHP-Tuning.KnifeDamage && Caster->BoltTime <= 0.f,
        TEXT("wounded caster keeps the original release time"));
    Caster->Advance(.21f,this);
    Expect(Caster->Action==EOrcenAction::Strike && Caster->BoltTime>0.f,TEXT("the cast still fires"));
    Parry();
    Caster->StepMagic(.50f);
    Expect(HP == MaxHP - 37.f && Caster->BoltTime <= 0.f, TEXT("caster projectile ignores parry"));
    SetAction(EOrcenAction::Idle);
    Caster->SetAction(EOrcenAction::Idle);
    Caster->SetActorLocation(FVector(-300,520,100));
    SetActorLocation(FVector(-900,520,100));
    Caster->UpdateEnemy(3.1f, this);
    Expect(!Caster->bFanningOut && Caster->bAlerted && Caster->LastKnown.Equals(Here),
        TEXT("lost sight sends caster to the last known position"));
    Caster->SetActorLocation(Here);
    SetActorLocation(FVector(1200,0,100));
    Caster->UpdateEnemy(.01f, this);
    Expect(Caster->bFanningOut && Caster->bSearching && Caster->bInspecting && Caster->IsSearchLeader(),
        TEXT("physical arrival starts the search clock and leader inspection"));
    const float CasterBudget = OrcenTuning().SearchTime + OrcenTuning().SearchTime / 3.f;
    Expect(Caster->InvestigatedBodies.Contains(Sentry) && Caster->SearchSecondsLeft() == CasterBudget,
        TEXT("caster saw the fallen sentry during pursuit and gets a single extension"));
    Caster->UpdateEnemy(CasterBudget + .1f, this);
    Expect(!Caster->bSearching && !Caster->bAlerted, TEXT("caster disengages at the end of the search budget"));
    Caster->SetActorLocationAndRotation(FVector(-300,520,100),FRotator(0,180,0));
    SetActorLocation(FVector(-900,520,100));
    Caster->StartSwing();
    Caster->Advance(1.15f, this);
    Caster->StepMagic(.80f);
    Expect(HP == MaxHP - 37.f && !Caster->HasSight(this) && Caster->BoltTime <= 0.f, TEXT("cover blocks sight and fast projectile"));

    Caster->SetActorLocation(FVector(-1400,850,98));
    SetActorLocation(FVector(-1400,150,98));
    bCrouchedStance = false;
    Expect(Caster->HasSight(this), TEXT("standing visible over low cover"));
    bCrouchedStance = true;
    Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
    Expect(!Caster->HasSight(this), TEXT("crouch concealed behind low cover"));
    SetActorLocation(FVector(-1400,-150,98));
    Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
    bool HeadOnly=false;
    Expect(!Caster->HasSight(this,false,&HeadOnly) && !HeadOnly, TEXT("the tomb also conceals a crouched head farther back"));
    // The old hiding mark at the south edge exposes the sneaking head.
    // Leave a few centimetres of clearance for variation in idle poses.
    Caster->SetActorLocation(FVector(-754.819,-678.973,98.15));
    SetActorLocationAndRotation({-2187.536,-490.,98.15},FRotator(0.,-90.,0.));
    Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
    Expect(Caster->HasSight(this),TEXT("leaning beyond the shrine's south edge exposes the player"));
    SetActorLocation({-2187.536,-430.,98.15});
    Expect(!Caster->HasSight(this),TEXT("crouching behind the centre hides the entire upper body"));
    Caster->SetActorLocation(FVector(-1200,1150,98));
    SetActorLocation(FVector(-700,1150,98));
    bCrouchedStance = false;
    Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
    Expect(!Caster->HasSight(this), TEXT("tall screen blocks upright sight"));
    SetActorLocationAndRotation(Here, FRotator::ZeroRotator);
    SetAction(EOrcenAction::Idle);
    bCrouchedStance = true;
    Acolyte->SetActorLocationAndRotation(Here + FVector(130,0,0), FRotator::ZeroRotator);
    Acolyte->LeaveSearch();
    Acolyte->bRecognizedPlayer = false;
    Attack();
    Advance(.45f, this);
    Expect(Acolyte->IsHeld(), TEXT("interruption fixture holds a living victim"));
    ReceiveHit(Heavy, 5.f);
    Advance(1.5f, this);
    Expect(Acolyte->IsAlive() && !Acolyte->IsHeld() && !HeldTarget.IsValid() && Acolyte->bAlerted &&
        !bCrouchedStance && Acolyte->bHasContact && Acolyte->bRecognizedPlayer && Acolyte->LastKnown.Equals(GetActorLocation(),1.),
        TEXT("damage interrupts the grab and its surviving victim recognizes the attacker"));

    // 21:54:47, 17.644 s before saving. The acolyte's second cut landed
    // 3.1 ms before the player's windup ended. Resolve both actual swings.
    SetActorLocationAndRotation({-551.417,-1349.803,98.15},FRotator(0.,62.84,0.));
    Acolyte->SetActorLocationAndRotation({-537.178,-1259.924,98.15},FRotator(0.,-99.,0.));
    HP = 88.f;
    Acolyte->HP = 35.f;
    Acolyte->StartSwing(true);
    Acolyte->Advance(.1931f,this);
    Attack();
    Advance(.1569f,this);
    Acolyte->Advance(.157f,this);
    Expect(HP==76.f && IsWindup() && FMath::IsNearlyEqual(ActionRemaining(),.0031f,.00001f),
        TEXT("recorded acolyte hit costs 12 HP and preserves the last 3.1 ms of windup"));
    Advance(.0464f,this);
    Expect(Acolyte->HP==15.f && Acolyte->Action==EOrcenAction::Strike && Acolyte->bFollowup &&
        Acolyte->Contacts.Contains(this) && Contacts.Contains(Acolyte),
        TEXT("the return cut trades 20 damage with the acolyte's active follow-up"));
    // The later guard pair caught a strike with 56.7 ms left.
    ReceiveHit(OuterAcolyte,12.f);
    Expect(HP==64.f && Action==EOrcenAction::Strike && FMath::IsNearlyEqual(ActionRemaining(),.0567f,.00001f),
        TEXT("the active strike finishes on its original timeline"));
    Acolyte->Advance(.11f,this);
    Advance(.08f,this);
    Expect(Acolyte->HP==15.f && HP==64.f && Action==EOrcenAction::Recovery,
        TEXT("neither attack gets an extra contact after taking damage"));
    ReceiveHit(OuterAcolyte,12.f);
    Expect(HP==52.f && Action==EOrcenAction::Stagger,TEXT("a blow during recovery still staggers"));
    Advance(.2f,this);
    Acolyte->StartSwing(true);
    Attack();
    Advance(.17f,this);
    Acolyte->Advance(.5f,this);
    Expect(!Acolyte->IsAlive() && HP==52.f,TEXT("a lethal knife hit ends the follow-up before contact"));

    // Resolve real hits through the action and damage code, including the
    // exact edges of the protected window and three points on the taper.
    auto BeginRoll = [&]()
    {
        SetActorLocationAndRotation(Here,FRotator::ZeroRotator);
        SetAction(EOrcenAction::Idle);
        HP = MaxHP;
        Stamina = MaxStamina;
        bExhausted = false;
        CameraKick = 0.f;
        Roll();
    };
    auto CheckHit = [&](float Age, float Expected, const TCHAR* Description)
    {
        BeginRoll();
        Advance(Age,this);
        ReceiveHit(Heavy,36.f);
        Expect(FMath::Abs(MaxHP - HP - Expected) < .001f &&
            (Expected > 0.f ? Action == EOrcenAction::Stagger :
                Action == EOrcenAction::Roll && IsInvulnerable() && CameraKick == 0.f), Description);
    };
    CheckHit(.049f,36.f,TEXT("full damage during roll startup"));
    CheckHit(.05f,0.f,TEXT("protection starts at 50 ms without stagger"));
    BeginRoll();
    for (int32 I = 0; I < 5; ++I) Advance(.01f,this);
    ReceiveHit(Heavy,36.f);
    Expect(HP == MaxHP && Action == EOrcenAction::Roll,TEXT("five 10 ms steps reach the protected boundary"));
    CheckHit(.36f,0.f,TEXT("protection lasts through 360 ms without stagger"));
    CheckHit(.3825f,9.f,TEXT("quarter damage early in recovery"));
    CheckHit(.4275f,27.f,TEXT("three quarter damage late in recovery"));
    CheckHit(.45f,36.f,TEXT("full damage at the end of the roll"));

    // Real melee contact at the midpoint. The same swing must not land
    // twice when more active frames follow the partially absorbed hit.
    BeginRoll();
    Advance(.405f,this);
    Expect(VerifyRollCapture(GetWorld()),TEXT("recording reports half damage at 405 ms"));
    Heavy->SetActorLocationAndRotation(GetActorLocation() + FVector(110,0,0),FRotator(0,180,0));
    Heavy->StartSwing();
    Heavy->Advance(.91f,this);
    Heavy->Advance(.08f,this);
    Expect(Heavy->Contacts.Contains(this) && Action == EOrcenAction::Stagger && FMath::Abs(HP - 82.f) < .001f,
        TEXT("a 36 damage strike at 405 ms deals 18 exactly once"));
    Heavy->SetActorLocation(Heavy->Home);

    // Roll toward the bolt. In the final 5 ms its 12 cm sphere enters
    // the player's 39 cm capsule. Check absorption and unrounded damage.
    for (float Age : {.30f,.405f})
    {
        BeginRoll();
        const float Range = 65.f + 12.f + 39.f + Age*(Tuning.BoltSpeed + Tuning.RollDistance/Tuning.RollDuration) - 3.f;
        Caster->SetActorLocationAndRotation(Here-FVector(Range,0,0),FRotator::ZeroRotator);
        Caster->StartSwing();
        Caster->Advance(1.11f,this);
        Advance(Age-.005f,this);
        Caster->StepMagic(Age-.005f);
        const bool InFlight = Caster->BoltTime > 0.f && HP == MaxHP;
        Advance(.005f,this);
        Caster->StepMagic(.005f);
        const bool Protected = Age < .36f;
        Expect(InFlight && Caster->BoltTime == 0.f && (Protected ?
            HP == MaxHP && Action == EOrcenAction::Roll && CameraKick == 0.f :
            FMath::Abs(HP - 87.5f) < .001f && Action == EOrcenAction::Stagger),
            Protected ? TEXT("roll consumes the bolt without damage or stagger") :
                TEXT("a 25 damage bolt at 405 ms deals 12.5"));
    }

    const FOrcenTuning Defaults = Tuning;
    Tuning.RollDuration = .30f;
    Tuning.InvulnStart = .08f;
    Tuning.InvulnEnd = .22f;
    CheckHit(.07f,36.f,TEXT("custom roll startup uses the configured delay"));
    BeginRoll();
    Tuning.InvulnEnd = .30f;
    Advance(.26f,this);
    ReceiveHit(Heavy,36.f);
    Expect(FMath::Abs(HP - 82.f) < .001f,TEXT("active short roll retains its original taper after live edits"));
    CheckHit(.299f,0.f,TEXT("protection through roll duration has no damage tail"));
    Tuning.InvulnEnd = .08f;
    CheckHit(.20f,36.f,TEXT("empty window disables protection and taper"));
    Tuning = Defaults;

    // Recorded 11:52:32 encounter. The heavy is stationary and the first
    // roll clips its capsule. Start the second at the recorded position
    // after the short movement between inputs, with 4 HP remaining.
    const FVector First(-992.402,91.070,98.150), Second(-992.676,110.959,98.150);
    Heavy->SetActorLocationAndRotation({-915.088,118.976,98.150},FRotator(0,176.86,0));
    Heavy->StartSwing();
    SetActorLocationAndRotation(First,FRotator(0,32.72,0));
    SetAction(EOrcenAction::Idle);
    HP = 4.f;
    Stamina = MaxStamina;
    CameraKick = 0.f;
    Roll();
    RollDirection = FVector::RightVector;
    Heavy->Advance(.11506f,this);
    // UE pulls back from capsule contact in proportion to sweep length.
    // Use the actual frame cadence instead of one 240 cm displacement.
    const float TickStep = FMath::Max(GetWorld()->GetDeltaSeconds(),.001f);
    for (int32 I = 0; I < 451 && Action == EOrcenAction::Roll; ++I)
    {
        const float Dt = FMath::Min(TickStep,ActionRemaining());
        Heavy->Advance(Dt,this);
        Advance(Dt,this);
    }
    const double Travel = FVector::Dist2D(First,GetActorLocation());
    UE_LOG(LogTemp,Display,TEXT("Recorded roll first travel %.3f cm at %.1f FPS"),Travel,1.f/TickStep);
    Expect(Action == EOrcenAction::Idle && FMath::Abs(Travel - 17.5) < 1.,
        TEXT("recorded first roll stops on the heavy capsule"));
    UpdateSprint(.03464f,false);
    Heavy->Advance(.03464f,this);
    SetActorLocationAndRotation(Second,FRotator(0,62.15,0));
    Roll();
    RollDirection = FVector::RightVector;
    Advance(.3003f,this);
    Roll(); // Duplicate button press at contact, while already rolling.
    Heavy->Advance(.3004f,this);
    Expect(Heavy->Contacts.Contains(this) && GetActorLocation().Equals(Second,1.) &&
        FMath::Abs(Stamina - 50.866f) < .01f && FMath::Abs(ActionRemaining() - .1497f) < .0001f &&
        HP == 4.f && Action == EOrcenAction::Roll && IsInvulnerable() && CameraKick == 0.f,
        TEXT("recorded blocked second roll survives heavy contact at 300.3 ms with all 4 HP"));
    Advance(.09f,this);
    Heavy->Advance(.09f,this);
    Expect(HP == 4.f && Action == EOrcenAction::Roll && !IsInvulnerable() && Heavy->Contacts.Num() == 1,
        TEXT("the protected contact cannot damage the player later in the same swing"));

    // 22:22:00. The gallery bolt reached the heavy about 369 ms after
    // release. Shift the entire encounter behind the taller stair rail
    // to preserve the relative positions and interception timing.
    const FVector Shift(0.,-120.,0.);
    const FVector Intercept = FVector(76.144,-1809.814,518.013)+Shift;
    const FVector OutsideShot = Intercept+FVector(0.,120.,0.);
    Caster->SetActorLocationAndRotation(FVector(-359.39,-1629.206,518.014)+Shift,FRotator(0.,-18.34,0.));
    SetActorLocation(FVector(207.011,-1846.822,518.15)+Shift);
    SetAction(EOrcenAction::Idle);
    HP = 76.f;
    Heavy->LeaveSearch();
    Heavy->SetActorLocationAndRotation(OutsideShot,FRotator(0.,-24.24,0.));
    Heavy->HP = Heavy->MaxHP;
    Heavy->StartSwing();
    Heavy->Advance(.289f,this);
    Caster->StartSwing();
    Caster->Advance(1.11f,this);
    Heavy->SetActorLocation(Intercept);
    Caster->StepMagic(.36f);
    Expect(Caster->BoltTime>0.f && Heavy->HP==140.f,TEXT("gallery shot remains in flight at 360 ms"));
    Caster->StepMagic(.02f);
    Caster->StepMagic(.5f);
    Expect(Caster->BoltTime<=0.f && Heavy->HP==115.f && HP==76.f && Heavy->IsWindup() &&
        FMath::IsNearlyEqual(Heavy->ActionRemaining(),.611f,.00001f),
        TEXT("heavy takes the full 25 instead of the player and keeps the swing timing"));
    Heavy->Advance(.62f,this);
    Expect(Heavy->Contacts.Contains(this) && HP==40.f,TEXT("the wounded heavy still connects"));
    Heavy->SetActorLocation(Heavy->Home);

    // Repeat on an unaware guard facing away from the player. The first
    // hit can stagger, but cannot give a sighting or call the other guards.
    OuterAcolyte->LeaveSearch();
    OuterAcolyte->SetActorLocationAndRotation(OutsideShot,FRotator(0.,180.,0.));
    OuterAcolyte->SetAction(EOrcenAction::Idle);
    OuterAcolyte->bRecognizedPlayer = false;
    OuterAcolyte->Awareness = 0.f;
    const FVector PriorReport = OuterAcolyte->LastKnown;
    auto Launch = [&]()
    {
        Caster->StartSwing();
        Caster->Advance(1.11f,this);
        Expect(Caster->BoltTime>0.f,TEXT("a clear lane at release allows the shot"));
    };
    Tuning.Enemies[3].Damage = 31.f;
    Launch();
    OuterAcolyte->SetActorLocation(Intercept);
    Caster->StepMagic(.8f);
    Expect(OuterAcolyte->HP==24.f && HP==40.f && OuterAcolyte->Action==EOrcenAction::Stagger &&
        !OuterAcolyte->bAlerted && !OuterAcolyte->bHasContact && !OuterAcolyte->bRecognizedPlayer &&
        !OuterAcolyte->SearchPartyId() && OuterAcolyte->Awareness==0.f && OuterAcolyte->LastKnown.Equals(PriorReport),
        TEXT("configured friendly damage conveys no player sighting or alert"));
    OuterAcolyte->Advance(.2f,this);
    OuterAcolyte->SetActorLocation(OutsideShot);
    Launch();
    OuterAcolyte->SetActorLocation(Intercept);
    SetAction(EOrcenAction::Idle);
    SetActorRotation(FRotator(0.,180.,0.));
    Attack();
    Expect(OuterAcolyte->IsHeld() && HeldTarget.Get()==OuterAcolyte,TEXT("player has a real rear grab before the second bolt"));
    Caster->StepMagic(.8f);
    Expect(!OuterAcolyte->IsAlive() && HP==40.f && Caster->BoltTime<=0.f &&
        !OuterAcolyte->bRecognizedPlayer && OuterAcolyte->Awareness==0.f && !OuterAcolyte->HeldBy.IsValid() &&
        !HeldTarget.IsValid() && Action==EOrcenAction::Idle,
        TEXT("a lethal friendly bolt stops at the captive and ends the grab without a call"));
    Tuning.Enemies[3].Damage = Defaults.Enemies[3].Damage;
    Launch();
    Caster->StepMagic(.8f);
    Expect(HP==15.f,TEXT("a later shot passes the fallen guard and hits the player"));

    // Finish the previously ambushed heavy, now out of pursuit. A lethal
    // takedown must not generate a second exposure to #3 in the capture.
    Tuning.AlertRadius = 0.f;
    SetActorLocationAndRotation(Here,FRotator::ZeroRotator);
    SetAction(EOrcenAction::Idle);
    bCrouchedStance = true;
    Heavy->SetActorLocationAndRotation(Here+FVector(110,0,0),FRotator::ZeroRotator);
    Heavy->SetAction(EOrcenAction::Idle);
    Heavy->HP = 100.f;
    Expect(Heavy->bSurvivedTakedown && GetStealthTarget()==Heavy && !Heavy->SurvivesTakedown(),
        TEXT("a heavy at exactly 100 HP offers a silent kill even after surviving an earlier grab"));
    Attack();
    Advance(1.4f,this);
    Expect(!Heavy->IsAlive() && bCrouchedStance && !Heavy->bAlerted && !Heavy->bHasContact,
        TEXT("the lethal threshold preserves stealth"));

    // Tune a sentry above the same threshold. Make him lose contact and
    // actually search his report before each subsequent rear attack.
    Caster->LeaveSearch();
    Tuning.Enemies[0].Health = 180.f;
    OuterSentry->LeaveSearch();
    OuterSentry->SetActorLocationAndRotation(Here+FVector(110,0,0),FRotator::ZeroRotator);
    OuterSentry->SetAction(EOrcenAction::Idle);
    OuterSentry->InitializeEnemy(1,FVector::ZeroVector);
    SetActorLocation(Here);
    Expect(GetStealthTarget()==OuterSentry && OuterSentry->SurvivesTakedown(),
        TEXT("a 180 HP sentry offers the same ambush as a healthy heavy"));
    auto Evade = [&]()
    {
        OuterSentry->Advance(.9f,this);
        Expect(OuterSentry->bHasContact && OuterSentry->bRecognizedPlayer && OuterSentry->bAlerted &&
            !bCrouchedStance && !GetStealthTarget(),TEXT("a survivor spots the attacker and prevents an immediate repeat"));
        SetActorLocation(FVector(1300,0,100));
        OuterSentry->SetActorLocation(OuterSentry->LastKnown);
        OuterSentry->UpdateEnemy(.35f,this);
        OuterSentry->SetActorRotation(FRotator::ZeroRotator);
        SetActorLocation(OuterSentry->GetActorLocation()-FVector(110,0,0));
        bCrouchedStance = true;
        Expect(OuterSentry->bSearching && GetStealthTarget()==OuterSentry,
            TEXT("losing sight and reaching the report permits another rear takedown"));
    };
    Attack();
    Advance(1.4f,this);
    Expect(OuterSentry->HP==80.f && !OuterSentry->SurvivesTakedown(),TEXT("ambush damage is independent of maximum HP"));
    Evade();
    Healer->SetActorLocation(Here+FVector(300,0,0));
    Healer->HealNearby(5.f);
    Expect(OuterSentry->HP==105.f && OuterSentry->SurvivesTakedown(),TEXT("healing above 100 HP changes the offer"));
    Tuning.TakedownDamage = 95.f;
    Attack();
    Advance(1.4f,this);
    Expect(OuterSentry->HP==10.f,TEXT("the next ambush uses the tuned damage and healed HP"));
    Evade();
    Attack();
    Advance(1.4f,this);
    Expect(!OuterSentry->IsAlive() && bCrouchedStance && !OuterSentry->bAlerted,
        TEXT("a low-health survivor can be finished silently after evading again"));
    Tuning = Defaults;

    // A quarter of 36 is lethal at 9 HP, even if float arithmetic
    // leaves a few millionths. Preserve a genuinely positive remainder.
    BeginRoll();
    HP = 9.01f;
    Advance(.3825f,this);
    ReceiveHit(Caster,36.f,true);
    Expect(IsAlive() && FMath::Abs(HP-.01f) < .0001f,TEXT("partial damage preserves a real fraction of health"));
    BeginRoll();
    HP = 9.f;
    Advance(.3825f,this);
    ReceiveHit(Caster,36.f,true);
    Expect(HP == 0.f && Action == EOrcenAction::Dead,TEXT("exactly lethal partial damage leaves no phantom HP"));

    OrcenTuning() = FOrcenTuning();
    bReload = true;
    UGameplayStatics::OpenLevel(this, FName(*UGameplayStatics::GetCurrentLevelName(this)));
}
#endif
