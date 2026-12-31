#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Reconstruct the two-acolyte overlap, then drive a chain through the
// player controller. Keep the targets still to isolate the facing changes.
void AOrcenFighter::RunKnifeTest()
{
    static int32 Stage=0, Errors=0;
    static bool bTurned=false, bCommitted=true, bTapStarted=false;
    static float Started=0.f, RecoveryRate=0.f;
    const float Now=GetWorld()->GetTimeSeconds();
    if (Now<.25f) return;
    auto Check=[](bool bOK,const TCHAR* Message)
    {
        if (!bOK) ++Errors;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_KNIFE_TEST %s %s"),bOK ? TEXT("ok") : TEXT("FAIL"),Message);
    };
    auto Finish=[]()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_KNIFE_TEST %s (%d failures)"),Errors ? TEXT("FAILED") : TEXT("PASS"),Errors);
        FPlatformMisc::RequestExitWithStatus(false,Errors ? 1 : 0);
    };
    auto* PC=CastChecked<APlayerController>(GetController());
    auto Send=[&](FKey Key,EInputEvent Event,float Value)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Value,1));
    };
    auto Tap=[&](FKey Key)
    {
        Send(Key,IE_Pressed,1.f);
        Send(Key,IE_Released,0.f);
    };
    AOrcenFighter* G[8]={};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->GuardId>=1 && It->GuardId<=7) G[It->GuardId]=*It;
    if (!G[1] || !G[2] || !G[3] || !G[5] || !G[7] || Now>10.f)
    {
        Check(false,TEXT("scripted chain completes in time"));
        Finish();
        return;
    }
    const FVector Origin(0,0,98.15);
    if (!Stage)
    {
        OrcenTuning().bEnableAI=false;
        for (auto* Guard : G)
        {
            if (!Guard) continue;
            Guard->SetActorLocation(FVector(2100,Guard->GuardId*160.,98.15));
            Guard->GetCharacterMovement()->StopMovementImmediately();
            Guard->bAlerted=true; // Ordinary melee opponents, even if approached from behind.
        }
        // Positions and starting yaw from 14:57:43. Three consecutive
        // strikes used to kill both opponents with a single contact each.
        SetActorLocationAndRotation(FVector(-1298.826,-706.673,98.15),FRotator(0,176.43,0));
        G[2]->SetActorLocation(FVector(-1443.059,-654.47,98.15));
        G[5]->SetActorLocation(FVector(-1366.09,-667.168,98.15));
        for (int32 I=0; I<3; ++I)
        {
            Attack();
            Advance(.17f,this);
            const float Left=G[5]->HP;
            Advance(.34f,this);
            Check(Contacts.Num()==1 && Contacts.Contains(G[5]) && G[2]->HP==G[2]->MaxHP &&
                Left==FMath::Max(0.f,G[5]->MaxHP-(I+1)*20.f) && G[5]->HP==Left,
                TEXT("one acolyte hit per swipe even during the killing stroke"));
        }
        Attack();
        Advance(.56f,this);
        Check(G[2]->HP==G[2]->MaxHP-20.f,TEXT("next stroke can reach the surviving guard"));

        SetActorLocationAndRotation(Origin,FRotator::ZeroRotator);
        G[1]->SetActorLocation(Origin+FVector(80,70,0));
        G[2]->SetActorLocation(Origin+FVector(145,0,0));
        G[2]->HP=G[2]->MaxHP;
        Attack();
        Advance(.51f,this);
        Check(Contacts.Contains(G[2]) && G[1]->HP==G[1]->MaxHP,
            TEXT("centred target wins over a peripheral opponent spawned earlier"));
        G[2]->SetActorLocation(Origin+FVector(150,0,0));
        G[1]->SetActorLocation(Origin+FVector(78,26,0));
        Attack();
        Advance(.51f,this);
        Check(Contacts.Num()==1 && Contacts.Contains(G[1]) && G[2]->HP==G[2]->MaxHP-20.f,
            TEXT("a closer guard wins the next cut when both are near the centre"));
        G[1]->HP=G[1]->MaxHP;
        G[1]->SetActorLocation(Origin+FVector(150,40,0));
        G[2]->SetActorLocation(Origin+FVector(76,0,0));
        // An unaware guard is in reach, but the counter has priority.
        G[2]->LeaveSearch();
        G[2]->SetAction(EOrcenAction::Idle);
        G[2]->SetActorRotation(FRotator::ZeroRotator);
        Check(GetStealthTarget()==G[2],TEXT("standing behind the nearer guard offers a takedown"));
        CounterTarget=G[1];
        CounterTime=.5f;
        Check(GetCounterTarget()==G[1] && !GetStealthTarget(),TEXT("counter takes priority over the rear prompt"));
        Attack();
        Advance(.55f,this);
        Check(Contacts.Num()==1 && Contacts.Contains(G[1]) && G[1]->HP==G[1]->MaxHP-45.f,
            TEXT("counter reaches the parried guard past a closer opponent"));
        Check(G[2]->HP==G[2]->MaxHP-20.f && !G[2]->IsHeld(),TEXT("nearby guard takes no counter damage"));
        G[2]->bAlerted=true;

        SetActorLocationAndRotation(FVector(-1420,144,98.15),FRotator(0,90,0));
        G[1]->SetActorLocation(FVector(-1420,249,218.15));
        Attack();
        Advance(.51f,this);
        Check(Contacts.IsEmpty(),TEXT("short horizontal distance cannot reach a higher tier"));
        OrcenTuning().KnifeReach=180.f;
        SetActorLocationAndRotation(FVector(-1035,1150,98.15),FRotator::ZeroRotator);
        G[1]->SetActorLocation(FVector(-865,1150,98.15));
        Attack();
        Advance(.51f,this);
        Check(Contacts.IsEmpty(),TEXT("stone screen blocks the blade"));
        OrcenTuning().KnifeReach=158.f;

        PC->SetControlRotation(FRotator(-13,0,0));
        SetActorLocationAndRotation(Origin,FRotator::ZeroRotator);
        G[1]->SetActorLocation(Origin+FVector(120,0,0));
        G[2]->SetActorLocation(Origin+FVector(0,120,0));
        G[3]->SetActorLocation(Origin+FVector(-120,0,0));
        for (int32 I : {1,2,3}) G[I]->HP=G[I]->MaxHP;
        Tap(EKeys::Gamepad_RightShoulder);
        Started=Now;
        Stage=1;
        return;
    }
    const float Age=Now-Started;
    if (Stage==1 && Action==EOrcenAction::Strike)
    {
        Check(GetActorForwardVector().X>.99 && G[1]->HP==G[1]->MaxHP-20.f,TEXT("opening cut connects straight ahead"));
        Stage=2;
    }
    if (Stage==2)
    {
        Send(EKeys::Gamepad_LeftX,IE_Axis,1.f);
        if (Action==EOrcenAction::Strike) bCommitted &= GetActorForwardVector().X>.99;
        if (Action==EOrcenAction::Recovery && ActionRemaining()<.085f)
        {
            Check(bCommitted,TEXT("active contact window stays committed"));
            Check(GetActorForwardVector().Y>.99,TEXT("stick redirects the fighter during recovery"));
            Tap(EKeys::Gamepad_RightShoulder);
            Stage=3;
        }
    }
    else if (Stage==3)
    {
        Send(EKeys::Gamepad_LeftX,IE_Axis,1.f);
        if (Action==EOrcenAction::Strike)
        {
            Check(G[2]->HP==G[2]->MaxHP-20.f && Contacts.Contains(G[2]) && FMath::Abs(Age-.66f)<.08f,
                TEXT("buffered controller swing hits a new guard with original cadence"));
            Stage=4;
        }
    }
    else if (Stage==4)
    {
        Send(EKeys::Gamepad_LeftX,IE_Axis,0.f);
        if (Action==EOrcenAction::Recovery && ActionRemaining()<.085f)
        {
            Tap(EKeys::LeftMouseButton);
            Stage=5;
        }
    }
    else if (Stage==5)
    {
        if (!bTurned && Action==EOrcenAction::Windup)
        {
            Send(EKeys::S,IE_Pressed,1.f);
            bTurned=true;
        }
        if (Action==EOrcenAction::Strike)
        {
            Send(EKeys::S,IE_Released,0.f);
            Check(bTurned && Contacts.Contains(G[3]) && GetActorForwardVector().X<-.99 &&
                G[3]->HP==G[3]->MaxHP-20.f && FMath::Abs(Age-1.16f)<.08f,
                TEXT("keyboard steering during windup redirects the third cut"));
            Check(FVector::Dist2D(Origin,GetActorLocation())<1.,TEXT("steering adds no free movement"));
            Stage=6;
        }
    }
    else if (Stage==6)
    {
        Send(EKeys::Gamepad_RightX,IE_Axis,1.f);
        if (Action==EOrcenAction::Recovery && ActionRemaining()<.045f)
        {
            Check(FMath::Abs(FRotator::NormalizeAxis(GetActorRotation().Yaw-PC->GetControlRotation().Yaw))<8.,
                TEXT("right stick can steer recovery without movement input"));
            const FString Dir=FPaths::ProjectSavedDir()/TEXT("TEST_Captures");
            FString Capture;
            const bool bSaved=IFileManager::Get().MakeDirectory(*Dir,true) &&
                OrcenRecorder::Save(GetWorld(),Dir/TEXT("Knife")) &&
                FFileHelper::LoadFileToString(Capture,*(Dir/TEXT("Knife.jsonl")));
            TArray<FString> Entries;
            Capture.ParseIntoArrayLines(Entries);
            int32 Count=0;
            for (const FString& Entry : Entries)
                if (Entry.Contains(TEXT("\"name\":\"knife_contact\"")) && Entry.Contains(TEXT("\"target_pos\":")))
                    ++Count;
            Check(bSaved && Count==10,TEXT("ten successful strokes record exactly ten targets"));
            Stage=7;
        }
    }
    else if (Stage==7)
    {
        // Unreal sums axis samples within a frame. Release the camera stick
        // on its own tick, after the final positive sample in stage six.
        Send(EKeys::Gamepad_RightX,IE_Axis,0.f);
        if (Action!=EOrcenAction::Idle) return;
        // The first sentry is 90 degrees right, outside an unsteered
        // parry. Deliver his swing on the tick the controller dispatches LB.
        SetActorLocationAndRotation(Origin,FRotator::ZeroRotator);
        PC->SetControlRotation(FRotator(-13.,0.,0.));
        G[1]->SetActorLocationAndRotation(Origin+FVector(0.,110.,0.),FRotator(0.,-90.,0.));
        G[2]->SetActorLocationAndRotation(Origin+FVector(110.,0.,0.),FRotator(0.,180.,0.));
        G[2]->HP=G[2]->MaxHP;
        // Isolate the costs from idle regeneration between presses.
        RecoveryRate=OrcenTuning().StaminaRecovery;
        OrcenTuning().StaminaRecovery=0.f;
        Stamina=MaxStamina;
        Send(EKeys::Gamepad_LeftX,IE_Axis,1.f);
        Send(EKeys::Gamepad_LeftShoulder,IE_Pressed,1.f);
        Stage=8;
    }
    else if (Stage==8)
    {
        Check(Action==EOrcenAction::Parry && Stamina==90.f && FMath::Abs(GetActorRotation().Yaw-30.)<.1,
            TEXT("same-frame left stick deflection and LB correct facing by 30 degrees before contact"));
        Parry();
        Check(Stamina==90.f,TEXT("another press during an active parry spends nothing"));
        G[1]->StartSwing();
        G[1]->Advance(.56f,this);
        Check(HP==MaxHP && GetCounterTarget()==G[1] && G[1]->Action==EOrcenAction::Stagger &&
            FMath::IsNearlyEqual(ParryChainLeft(),.60f,.001f) && ParryCooldownLeft()==0.f,
            TEXT("side attack is parried and opens a 600 ms chain without cooldown"));
        Send(EKeys::Gamepad_LeftX,IE_Axis,0.f);
        Send(EKeys::Gamepad_LeftShoulder,IE_Repeat,1.f);
        Send(EKeys::Gamepad_LeftShoulder,IE_Pressed,1.f);
        Started=Now;
        Stage=9;
    }
    else if (Stage==9 && Age>=.08f)
    {
        Check(Action==EOrcenAction::Idle,TEXT("held LB repeats cannot automatically parry a second attack"));
        Send(EKeys::Gamepad_LeftShoulder,IE_Released,0.f);
        Send(EKeys::RightMouseButton,IE_Pressed,1.f);
        Stage=10;
    }
    else if (Stage==10)
    {
        G[2]->StartSwing();
        G[2]->Advance(.36f,this);
        Check(HP==MaxHP && Stamina==80.f && G[2]->Action==EOrcenAction::Stagger && GetCounterTarget()==G[2] &&
            ParryChainLeft()==0.f && FMath::IsNearlyEqual(ParryCooldownLeft(),.60f,.001f),
            TEXT("second success on RMB switches the counter target and starts a 600 ms cooldown"));
        Tap(EKeys::Gamepad_LeftShoulder);
        Started=Now;
        Stage=11;
    }
    else if (Stage==11)
    {
        Check(Action==EOrcenAction::Idle && Stamina==80.f && ParryCooldownLeft()>0.f && GetCounterTarget()==G[2],
            TEXT("a fresh third press is denied without consuming stamina or the counter"));
        Roll();
        Check(Action==EOrcenAction::Roll && Stamina==55.f,TEXT("two parries and a roll spend 45 stamina"));
        OrcenTuning().StaminaRecovery=RecoveryRate;
        SetAction(EOrcenAction::Idle);
        Tap(EKeys::Gamepad_RightShoulder);
        Stage=12;
    }
    else if (Stage==12 && Age>=.55f)
    {
        Check(G[2]->HP==G[2]->MaxHP-45.f && ParryCooldownLeft()>0.f,
            TEXT("RB counters the latest attacker for full damage during cooldown"));
        Stage=13;
    }
    else if (Stage==13 && Age>=.61f)
    {
        Check(ParryCooldownLeft()==0.f && Action==EOrcenAction::Idle,TEXT("parry cooldown expires on the game clock"));
        Send(EKeys::RightMouseButton,IE_Repeat,1.f);
        Send(EKeys::RightMouseButton,IE_Pressed,1.f);
        Stage=14;
    }
    else if (Stage==14)
    {
        Check(Action==EOrcenAction::Idle,TEXT("holding RMB through cooldown never queues a parry"));
        Send(EKeys::RightMouseButton,IE_Released,0.f);
        SetActorRotation(FRotator::ZeroRotator);
        Tap(EKeys::RightMouseButton);
        Stage=15;
    }
    else if (Stage==15 && !bTapStarted)
    {
        Check(Action==EOrcenAction::Parry && FMath::IsNearlyEqual(Duration,.18f) && GetActorForwardVector().X>.999,
            TEXT("same-frame RMB press and release open a neutral 180 ms parry"));
        Send(EKeys::A,IE_Pressed,1.f);
        bTapStarted=true;
        Started=Now;
    }
    else if (Stage==15 && Action==EOrcenAction::Parry && Elapsed>=.07f)
    {
        Check(GetActorForwardVector().Equals(FRotator(0.,-30.,0.).Vector(),.001),
            TEXT("movement after the press can still steer the parry"));
        Send(EKeys::A,IE_Released,0.f);
        Send(EKeys::D,IE_Pressed,1.f);
        Stage=16;
    }
    else if (Stage==16 && Action==EOrcenAction::Recovery)
    {
        Send(EKeys::D,IE_Released,0.f);
        Check(Age<.23f && GetActorForwardVector().Equals(FRotator(0.,-30.,0.).Vector(),.001) &&
            FMath::IsNearlyEqual(Duration,.30f) &&
            ParryChainLeft()==0.f && ParryCooldownLeft()==0.f,
            TEXT("reversing direction cannot spend another 30 degrees and a miss only costs normal recovery"));
        Stage=17;
    }
    else if (Stage==17 && Action==EOrcenAction::Idle)
    {
        // 14:36:44. The heavy landed a fatal 36 damage 146.4 ms after
        // the accepted press, just beyond the old 140 ms window.
        SetActorLocationAndRotation({145.621,1095.682,98.15},FRotator(0.,53.79,0.));
        G[3]->SetActorLocationAndRotation({134.417,1172.878,98.15},FRotator(0.,-97.97,0.));
        HP=28.f;
        G[3]->StartSwing();
        G[3]->Advance(.7536f,this);
        Parry();
        Advance(.1464f,this);
        G[3]->Advance(.15f,this);
        Check(HP==28.f && GetCounterTarget()==G[3] && ParryChainLeft()>.59f && ParryCooldownLeft()==0.f,
            TEXT("a tap catches the recorded heavy swing 146 ms later and starts a fresh chain"));
        Started=Now;
        Stage=18;
    }
    else if (Stage==18 && Age>=.61f)
    {
        HP=MaxHP;
        Stamina=MaxStamina;
        Send(EKeys::Gamepad_LeftShoulder,IE_Pressed,1.f);
        Started=Now;
        Stage=19;
    }
    else if (Stage==19 && Age>=.11f)
    {
        // Simulated input may flush Unreal's key state without delivering
        // a physical button-up to our controller. LB is still held.
        PC->APlayerController::FlushPressedKeys();
        Stage=20;
    }
    else if (Stage==20 && Age>=.26f)
    {
        Check(IsHoldingParry() && Stamina<90.f,TEXT("holding LB extends a real press beyond the tap window"));
        G[3]->StartSwing();
        G[3]->Advance(.91f,this);
        Check(HP==MaxHP && GetCounterTarget()==G[3] && ParryChainLeft()>.59f && ParryCooldownLeft()==0.f &&
            !IsHoldingParry(),TEXT("a held deflection ends on contact and a late second success starts a new chain"));
        Send(EKeys::Gamepad_LeftShoulder,IE_Repeat,1.f);
        Send(EKeys::Gamepad_LeftShoulder,IE_Pressed,1.f);
        Started=Now;
        Stage=21;
    }
    else if (Stage==21 && Age>=.08f)
    {
        G[1]->SetActorLocationAndRotation(GetActorLocation()+FVector(110.,0.,0.),FRotator(0.,180.,0.));
        G[1]->StartSwing();
        G[1]->Advance(.56f,this);
        Check(HP==MaxHP-18.f && !IsHoldingParry() && ParryCooldownLeft()==0.f,
            TEXT("keeping LB down after success cannot parry a second incoming blow"));
        Send(EKeys::Gamepad_LeftShoulder,IE_Released,0.f);
        Stage=22;
    }
    else if (Stage>=22)
    {
        enum class ERun { Chase, Walk, Screen };
        static ERun Run=ERun::Chase;
        static FVector SwingStart;
        static TOptional<FVector> StrikeStart;
        static double RecoveryDrift=0.;
        static float StaminaAtPress=0.f, StaminaAtStrike=0.f, StaminaAtRecovery=0.f, LargestSwingTick=0.f;
        static bool bSawRecovery=false, bReleasedDuringWindup=false;
        auto* FleeingPriest=G[7];
        const auto& T=OrcenTuning();
        constexpr float FleeSpeed=450.f;
        const bool bScreen=Run==ERun::Screen;
        const float Dt=GetWorld()->GetDeltaSeconds();
        const FVector FleeStep=bScreen ? FVector::ZeroVector : FVector(FleeSpeed*Dt,0.,0.);
        if (Stage==22)
        {
            if (Action!=EOrcenAction::Idle) return;
            for (int32 I : {1,2,3}) G[I]->SetActorLocation(FVector(2100.,I*160.,98.15));
            FleeingPriest->SetActorTickEnabled(false);
            FleeingPriest->SetActorLocation(FVector(2100.,1120.,98.15));
            FleeingPriest->GetCharacterMovement()->StopMovementImmediately();
            FleeingPriest->SetAction(EOrcenAction::Idle);
            FleeingPriest->HP=FleeingPriest->MaxHP;
            FleeingPriest->bAlerted=true;
            SetActorLocationAndRotation(Origin,FRotator::ZeroRotator);
            GetCharacterMovement()->StopMovementImmediately();
            PC->SetControlRotation(FRotator(-13.,0.,0.));
            Stamina=MaxStamina;
            StrikeStart.Reset();
            RecoveryDrift=0.;
            bSawRecovery=false;
            bReleasedDuringWindup=false;
            Send(EKeys::W,IE_Pressed,1.f);
            if (Run!=ERun::Walk) Send(EKeys::LeftShift,IE_Pressed,1.f);
            Stage=23;
            return;
        }
        if (Stage==23)
        {
            const float Pace=Run==ERun::Walk ? T.WalkSpeed : T.SprintSpeed;
            if (GetVelocity().X<Pace*.99f) return;
            Check(bSprinting==(Run!=ERun::Walk),TEXT("actual movement input establishes the requested running pace"));
            // Stage only the obstacle case at the confessional screen,
            // keeping the measured sprint velocity at the attack press.
            if (bScreen) SetActorLocation(FVector(-1055.,1150.,98.15),false,nullptr,ETeleportType::TeleportPhysics);
            SwingStart=GetActorLocation();
            const FVector Target=bScreen ? FVector(-865.,1150.,98.15) : SwingStart+FVector(127.,0.,0.);
            FleeingPriest->SetActorLocation(Target,false,nullptr,ETeleportType::TeleportPhysics);
            // Start at the exact recorded gap after real input builds
            // speed. Attack is also the controller's normal entry point.
            if (Run==ERun::Walk) Stamina=MaxStamina*.65f;
            StaminaAtPress=Stamina;
            LargestSwingTick=Dt;
            Attack();
            Check(Action==EOrcenAction::Windup,TEXT("running attack starts a normal knife windup"));
            Send(EKeys::W,IE_Released,0.f);
            Send(EKeys::LeftShift,IE_Released,0.f);
            FleeingPriest->AddActorWorldOffset(FleeStep,true);
            Stage=24;
            return;
        }
        LargestSwingTick=FMath::Max(LargestSwingTick,Dt);
        if (Action==EOrcenAction::Windup && !PC->IsInputKeyDown(EKeys::LeftShift))
            bReleasedDuringWindup=true;
        if (Action==EOrcenAction::Strike && !StrikeStart.IsSet())
        {
            StrikeStart=GetActorLocation();
            StaminaAtStrike=Stamina;
        }
        if (Action==EOrcenAction::Recovery && !bSawRecovery)
        {
            bSawRecovery=true;
            StaminaAtRecovery=Stamina;
        }
        if (StrikeStart.IsSet())
            RecoveryDrift=FMath::Max(RecoveryDrift,FVector::Dist2D(GetActorLocation(),StrikeStart.GetValue()));
        if (Action!=EOrcenAction::Idle)
        {
            FleeingPriest->AddActorWorldOffset(FleeStep,true);
            return;
        }
        Check(StrikeStart.IsSet() && RecoveryDrift<1.,TEXT("the knife stops moving through strike and recovery"));
        const float StaminaRate=Run==ERun::Walk ? T.StaminaRecovery : -T.SprintDrain;
        // Action changes can land anywhere in the last frame of a phase.
        // Check the direction as well as magnitude so even a short phase
        // cannot pass with zero drain or regeneration.
        const float StaminaTolerance=FMath::Abs(StaminaRate)*LargestSwingTick+.03f;
        auto MatchesStaminaRate=[&](float Change,float Seconds)
        {
            return Change*StaminaRate>0.f && FMath::IsNearlyEqual(Change,StaminaRate*Seconds,StaminaTolerance);
        };
        const bool bPhaseStamina=StrikeStart.IsSet() && bSawRecovery &&
            MatchesStaminaRate(StaminaAtStrike-StaminaAtPress,T.KnifeWindup) &&
            MatchesStaminaRate(StaminaAtRecovery-StaminaAtStrike,.10f) &&
            MatchesStaminaRate(Stamina-StaminaAtRecovery,T.KnifeRecovery);
        Check(bReleasedDuringWindup && bPhaseStamina,Run==ERun::Walk ?
            TEXT("a walking knife swing regenerates stamina through windup, strike and recovery") :
            TEXT("a sprint knife swing drains stamina through windup, strike and recovery after releasing sprint"));
        UE_LOG(LogTemp,Display,TEXT("Knife stamina trial %d at press %.2f, strike %.2f, recovery %.2f, idle %.2f"),
            int32(Run),StaminaAtPress,StaminaAtStrike,StaminaAtRecovery,Stamina);
        const FVector Carry=StrikeStart.Get(GetActorLocation())-SwingStart;
        const float Damage=FleeingPriest->MaxHP-FleeingPriest->HP;
        UE_LOG(LogTemp,Display,TEXT("Knife momentum trial %d carried %s, strike/recovery drift %.2f, damage %.1f"),
            int32(Run),*Carry.ToString(),RecoveryDrift,Damage);
        if (Run==ERun::Chase)
        {
            Check(Carry.X>=60. && Carry.X<=82. && FMath::Abs(Carry.Y)<1. && GetActorForwardVector().X>.99 &&
                FMath::IsNearlyEqual(Damage,T.KnifeDamage),
                TEXT("a straight sprint carries the windup far enough to cut the fleeing priest"));
            Run=ERun::Walk;
        }
        else if (Run==ERun::Walk)
        {
            Check(Carry.Size2D()<1. && Damage==0.,TEXT("a walking knife attack plants the feet and misses the same fleeing priest"));
            Run=ERun::Screen;
        }
        else
        {
            Check(Carry.X>10. && Carry.X<40. && FMath::Abs(Carry.Y)<1. && Damage==0.,
                TEXT("the sprint windup stops at the stone screen and the blade cannot pass through it"));
            Finish();
            return;
        }
        Stage=22;
    }
}
#endif
