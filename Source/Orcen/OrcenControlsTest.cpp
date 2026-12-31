#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenGameMode.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"

// Drive the player controller through the normal gameplay and menu dispatch.
void AOrcenFighter::RunControlsTest()
{
    static int32 Frame=0, Failures=0, Restarts=0;
    static bool bRestartRequested=false;
    static TWeakObjectPtr<AOrcenFighter> First;
    auto Check=[](bool Good,const TCHAR* What)
    {
        if (!Good) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CONTROLS_TEST %s %s"),Good ? TEXT("ok") : TEXT("FAIL"),What);
    };
    auto Finish=[]()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CONTROLS_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    if (GetWorld()->GetTimeSeconds()<.2f) return;
    if (++Frame==1)
    {
        First=this;
        OrcenTuning().bEnableAI=false;
    }
    if (First.Get()!=this)
    {
        const bool Valid = bRestartRequested && IsAlive() && FVector::Dist2D(GetActorLocation(),{-1800,0,98})<1.;
        Check(Valid, Restarts==0 ? TEXT("F5 restarts the encounter at the west gate") :
            Restarts==1 ? TEXT("a fresh A press retries after defeat") : TEXT("a fresh A press retries after victory"));
        if (!Valid || ++Restarts==3) { Finish(); return; }
        First=this;
        Frame=1;
        bRestartRequested=false;
    }
    if (Frame>240)
    {
        Check(false,TEXT("requested restart completed"));
        Finish();
        return;
    }
    auto* PC=CastChecked<AOrcenController>(GetController());
    auto Send=[PC](FKey Key,EInputEvent Event,float Value)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Value,1));
    };
    auto Tap=[&](FKey Key){ Send(Key,IE_Pressed,1.f); Send(Key,IE_Released,0.f); };
    if (Restarts>0)
    {
        if (Frame==1)
        {
            // Holding a gameplay button across the result must leave the
            // result screen in place until the next deliberate press.
            Send(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed,1.f);
            if (Restarts==1) Kill();
            else
                for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
                    if (It->IsGuard()) It->Kill();
            Send(EKeys::Gamepad_FaceButton_Bottom,IE_Repeat,1.f);
            auto* HUD=PC->GetHUD<AOrcenHUD>();
            for (const FKey& Key : {EKeys::Gamepad_Special_Left,EKeys::Gamepad_DPad_Up,EKeys::Gamepad_FaceButton_Top})
                Check(!HUD->HandleMenuKey(Key,false),TEXT("result screen leaves the former debug button free"));
            Tap(EKeys::Gamepad_Special_Right);
            Check(HUD->IsMenuOpen() && UGameplayStatics::IsGamePaused(this),TEXT("Menu pauses on the result screen"));
            Tap(EKeys::F2);
            Check(!HUD->IsMenuOpen() && !UGameplayStatics::IsGamePaused(this),TEXT("F2 resumes the same result screen"));
        }
        if (Frame==2 || Frame==3)
            Send(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed,1.f);
        if (Frame==4)
        {
            if (Restarts==1) Send(EKeys::Gamepad_FaceButton_Bottom,IE_Released,0.f);
            else PC->FlushPressedKeys(); // Focus loss can swallow the release.
        }
        if (Frame==6)
        {
            Check(!UGameplayStatics::IsGamePaused(this) && IsAlive()==(Restarts==2),
                TEXT("holding A across the result ignores repeats and duplicate presses"));
            bRestartRequested=true;
            Tap(EKeys::Gamepad_FaceButton_Bottom);
        }
        return;
    }
    // Linux sends both analog samples and digital edges for the triggers.
    const FRotator Aim(7.,18.,0.);
    auto FreeView=[&] { return PC->GetControlRotation().Equals(Aim,.05) && Action==EOrcenAction::Idle; };
    if (Frame>=17 && Frame<=31)
        Send(EKeys::Gamepad_LeftTriggerAxis,IE_Axis,(Frame<20 || Frame==25 || (Frame>=27 && Frame<31)) ? .9f : 0.f);
    if (Frame>=15 && Frame<=17)
        Send(EKeys::Gamepad_RightTriggerAxis,IE_Axis,Frame<17 ? .9f : 0.f);
    static double BDown=0.;
    if (Frame>=39 && Frame<=63)
        Send(EKeys::Gamepad_LeftY,IE_Axis,(Frame<45 || (Frame>=48 && Frame<62)) ? -1.f : 0.f);
    switch (Frame)
    {
    case 1:
        Tap(EKeys::Gamepad_Special_Left);
        Tap(EKeys::R);
        Tap(EKeys::F);
        Tap(EKeys::SpaceBar);
        break;
    case 4:
        // A View-triggered level change would have replaced First by now.
        Check(First.Get()==this && !UGameplayStatics::IsGamePaused(this),
            TEXT("View leaves the current encounter running"));
        Check(!IsAirborne() && Action==EOrcenAction::Idle && Stamina==MaxStamina,
            TEXT("R and F are unbound, Space on flat ground does not roll or launch"));
        Tap(EKeys::C);
        break;
    case 6:
        Check(bCrouchedStance,TEXT("C crouches"));
        Tap(EKeys::LeftControl);
        break;
    case 8:
        Check(!bCrouchedStance,TEXT("Ctrl shares the crouch toggle"));
        PC->SetControlRotation(Aim);
        Tap(EKeys::Gamepad_FaceButton_Bottom); // Flat ground at the west gate.
        Tap(EKeys::Q);
        break;
    case 10:
        Check(FreeView() && PC->bGamepadHints,TEXT("Q leaves play, camera and controller prompts unchanged"));
        Tap(EKeys::MiddleMouseButton);
        break;
    case 12:
        Check(FreeView() && PC->bGamepadHints,TEXT("middle mouse leaves the free camera and prompts unchanged"));
        Send(EKeys::W,IE_Pressed,1.f);
        break;
    case 14:
        Tap(EKeys::Gamepad_LeftThumbstick);
        Tap(EKeys::Gamepad_RightThumbstick);
        Check(!PC->bGamepadHints,TEXT("stick clicks do not replace keyboard prompts"));
        break;
    case 15:
        Check(FreeView() && !bSprinting && !bCrouchedStance && GetVelocity().Size2D()>0.,
            TEXT("clicking either stick leaves the player walking with the same view"));
        Send(EKeys::Gamepad_RightTrigger,IE_Pressed,1.f);
        break;
    case 17:
        Check(FreeView() && !bSprinting,TEXT("RT leaves walking and camera input alone"));
        Send(EKeys::Gamepad_RightTrigger,IE_Released,0.f);
        Send(EKeys::Gamepad_LeftTrigger,IE_Pressed,1.f);
        break;
    case 18: Send(EKeys::Gamepad_LeftTrigger,IE_Pressed,1.f); break;
    case 19: Send(EKeys::Gamepad_LeftTrigger,IE_Repeat,1.f); break;
    case 20:
        Check(FreeView() && !bSprinting && !PC->bGamepadHints,TEXT("holding LT leaves walking, camera and keyboard hints unchanged"));
        Send(EKeys::Gamepad_LeftTrigger,IE_Released,0.f);
        break;
    case 25: Tap(EKeys::Gamepad_LeftTrigger); break;
    case 30:
        Check(FreeView() && !bSprinting && GetVelocity().Size2D()>0.,
            TEXT("LT taps and analog samples leave the view under player control"));
        PC->SetControlRotation(FRotator(-13,0,0));
        Send(EKeys::LeftShift,IE_Pressed,1.f);
        break;
    case 34:
        Check(bSprinting,TEXT("holding Shift sprints"));
        Send(EKeys::LeftShift,IE_Released,0.f);
        break;
    case 37:
        Check(!bSprinting,TEXT("releasing Shift returns to walking"));
        Send(EKeys::W,IE_Released,0.f);
        break;
    case 40:
        BDown=GetWorld()->GetRealTimeSeconds();
        Send(EKeys::Gamepad_FaceButton_Right,IE_Pressed,1.f);
        break;
    case 41: Send(EKeys::Gamepad_FaceButton_Right,IE_Pressed,1.f); break;
    case 42:
        Check(!bSprinting && Action==EOrcenAction::Idle,TEXT("a short B press waits for release"));
        Send(EKeys::Gamepad_FaceButton_Right,IE_Repeat,1.f);
        break;
    case 43:
        // Inputs are injected from the character tick before MoveAndLook.
        // Allow a tick for dispatch and another to observe the result.
        if (GetWorld()->GetRealTimeSeconds()-BDown < .15 + 2.*GetWorld()->GetDeltaSeconds())
        {
            --Frame;
            return;
        }
        Check(bSprinting && Action==EOrcenAction::Idle,TEXT("holding B through duplicate presses starts a sprint"));
        break;
    case 47: Check(!bSprinting,TEXT("neutral stick stops sprinting")); break;
    case 52:
        Check(bSprinting && GetVelocity().Size2D()>0.,TEXT("moving again while holding B resumes sprint"));
        Stamina=.01f;
        break;
    case 55:
        Check(bExhausted && !bSprinting,TEXT("exhaustion stops sprinting"));
        Stamina=MaxStamina;
        break;
    case 58:
        Check(!bExhausted && !bSprinting && GetVelocity().Size2D()>0.,
            TEXT("recovery while moving requires a fresh B hold"));
        Send(EKeys::Gamepad_FaceButton_Right,IE_Released,0.f);
        break;
    case 61:
        Check(Action==EOrcenAction::Idle && Stamina==MaxStamina,TEXT("releasing spent B never rolls"));
        break;
    case 66: Send(EKeys::LeftAlt,IE_Pressed,1.f); break;
    case 68:
        Check(Action==EOrcenAction::Roll,TEXT("Left Alt rolls before release"));
        Send(EKeys::LeftAlt,IE_Released,0.f);
        break;
    case 126: Send(EKeys::ThumbMouseButton,IE_Pressed,1.f); break;
    case 128:
        Check(Action==EOrcenAction::Roll,TEXT("Mouse 4 rolls before release"));
        Send(EKeys::ThumbMouseButton,IE_Released,0.f);
        break;
    case 185:
        Stamina=MaxStamina;
        Tap(EKeys::Gamepad_FaceButton_Right);
        break;
    case 187:
        Check(Action==EOrcenAction::Roll && Stamina==75.f,TEXT("same-frame B tap spends exactly one roll"));
        SetAction(EOrcenAction::Idle);
        PC->FlushPressedKeys();
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocationAndRotation(FVector(-1420,144,98.15),FRotator(0,90,0));
        PC->SetControlRotation(FRotator(-13,90,0));
        break;
    case 191:
        Check(CanClimb(),TEXT("valid ledge for menu isolation"));
        Send(EKeys::Gamepad_FaceButton_Right,IE_Pressed,1.f);
        Tap(EKeys::Gamepad_Special_Right);
        Check(UGameplayStatics::IsGamePaused(this),TEXT("Menu pauses play for tuning"));
        Send(EKeys::Gamepad_FaceButton_Bottom,IE_Pressed,1.f);
        break;
    case 192:
        Send(EKeys::Gamepad_FaceButton_Right,IE_Released,0.f);
        // The key that resumed the game remains held near a valid ledge.
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        break;
    case 196:
        Check(Action==EOrcenAction::Idle && !bSprinting,TEXT("opening tuning cancels a pending B roll"));
        Check(!UGameplayStatics::IsGamePaused(this) && CanClimb() && !IsClimbing() &&
            !PC->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom),TEXT("menu A resumes without climbing"));
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        break;
    case 198:
        Check(IsClimbing(),TEXT("a fresh A press climbs during play"));
        bRestartRequested=true;
        Tap(EKeys::F5);
        break;
    }
}
#endif
