#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputKeyEventArgs.h"

// Exercise actual input processing, controller, spring arm and final camera
// cache over game ticks. Hold both extremes long enough for visual inspection.
void AOrcenFighter::RunCameraTest()
{
    static int32 Frame = 0, Failures = 0;
    static double LastPitch = -13., MouseStep = 0., InvertedPitch = 0.;
    static double FreeYaw=0.;
    static bool bEased = false, bReversed = false, bInBounds = true;
    ++Frame;
    APlayerController* PC = CastChecked<APlayerController>(GetController());
    FOrcenTuning& T = OrcenTuning();
    const double Pitch = FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
    const double VisiblePitch = FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Pitch);
    auto Expect = [Pitch, VisiblePitch](bool bOk, const TCHAR* Label)
    {
        if (!bOk)
        {
            ++Failures;
            UE_LOG(LogTemp, Error, TEXT("ORCEN_CAMERA_TEST FAIL %s frame %d control %.3f view %.3f"),
                Label, Frame, Pitch, VisiblePitch);
        }
        else UE_LOG(LogTemp, Display, TEXT("ORCEN_CAMERA_TEST ok %s (%.3f)"), Label, VisiblePitch);
    };
    auto CheckStop = [&](double Expected, const TCHAR* Clearance=TEXT("full spring arm and floor clearance at west gate"))
    {
        const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
        const double Arm = FVector::DotProduct(GetActorLocation() + Boom->TargetOffset - Eye,
            PC->PlayerCameraManager->GetCameraRotation().Vector());
        UE_LOG(LogTemp, Display, TEXT("ORCEN_CAMERA_TEST frame %d pitch %.2f eye height %.2f cm arm %.2f cm"),
            Frame, VisiblePitch, Eye.Z, Arm);
        Expect(FMath::Abs(Pitch - Expected) < .02 && FMath::Abs(VisiblePitch - Expected) < .02,
            TEXT("controller and visible pitch hold at requested stop"));
        Expect(Eye.Z > Boom->ProbeSize && !Boom->IsCollisionFixApplied() && FMath::Abs(Arm - 350.) < .5,
            Clearance);
    };
    auto Send = [PC](FKey Key, float Value, EInputEvent Event = IE_Axis)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key, Event, Value, 1));
    };

    const double FullStep = 78. * GetWorld()->GetDeltaSeconds();
    if (Frame >= 5 && Frame <= 220)
    {
        bInBounds &= Pitch >= -40.01 && Pitch <= 15.01 && VisiblePitch >= -40.01 && VisiblePitch <= 15.01;
        if (LastPitch > 9. && Pitch < 14.99 && Pitch > LastPitch && Pitch - LastPitch < FullStep * .95)
            bEased = true;
        if (LastPitch >= 14.99 && FMath::Abs(Pitch - LastPitch + FullStep) < .02) bReversed = true;
    }
    // Axis samples are consumed on the next input tick. Always recenter after
    // a held sample so headless tests behave like a connected device.
    float Stick = Frame >= 5 && Frame <= 85 ? 1.f : Frame >= 86 && Frame <= 220 ? -1.f : 0.f;
    float Mouse = 0.f;
    switch (Frame)
    {
    case 4:
        Expect(FMath::Abs(VisiblePitch + 13.) < .02, TEXT("initial framing"));
        break;
    case 10:
        Expect(VisiblePitch > -13. && FMath::Abs(Pitch - LastPitch - FullStep) < .02, TEXT("stick up looks up"));
        break;
    case 75:
        CheckStop(15.);
        Expect(bEased, TEXT("stick eases near the upper stop"));
        break;
    case 210:
        CheckStop(-40.);
        Expect(bReversed, TEXT("stick reverses immediately at full speed"));
        Expect(bInBounds, TEXT("sustained stick input stays within limits"));
        break;
    case 226:
        PC->SetControlRotation(FRotator::ZeroRotator);
        break;
    case 229:
        Mouse = 20.f;
        break;
    case 232:
        MouseStep = Pitch;
        Expect(VisiblePitch > 0. && Pitch < 15., TEXT("mouse up looks up"));
        T.bInvertGamepadY = true;
        Mouse = 20.f;
        break;
    case 235:
        Expect(FMath::Abs(Pitch - 2. * MouseStep) < .02, TEXT("stick inversion leaves mouse unchanged"));
        T.bInvertMouseY = true;
        Mouse = 20.f;
        break;
    case 238:
        Expect(FMath::Abs(Pitch - MouseStep) < .02, TEXT("mouse inversion reverses pitch"));
        Stick = 1.f;
        break;
    case 241:
        InvertedPitch = Pitch;
        Expect(Pitch < MouseStep, TEXT("inverted stick up looks down"));
        T.bInvertGamepadY = false;
        Stick = 1.f;
        break;
    case 244:
        Expect(FMath::Abs(Pitch - InvertedPitch - FullStep) < .02, TEXT("mouse inversion leaves stick unchanged"));
        T.VerticalSensitivity *= .5f;
        Mouse = 20.f;
        break;
    case 247:
        Expect(FMath::Abs(Pitch - MouseStep * .5) < .02, TEXT("live vertical sensitivity scales mouse"));
        T.VerticalSensitivity *= 2.f;
        T.LookUpLimit = 8.f;
        T.LookDownLimit = 25.f;
        Mouse = -1200.f;
        Send(EKeys::MouseX, 20.f);
        break;
    case 250:
        Expect(FMath::Abs(VisiblePitch - 8.) < .02 && PC->GetControlRotation().Yaw > 0.,
            TEXT("large upward mouse delta respects tighter limit and preserves yaw"));
        Mouse = 2200.f;
        break;
    case 253:
        Expect(FMath::Abs(VisiblePitch + 25.) < .02, TEXT("large downward mouse delta respects tighter limit"));
        CameraKick = -1.8f;
        break;
    case 255:
        Expect(VisiblePitch >= -25.01, TEXT("impact kick stays inside the limit"));
        CameraKick = 0.f;
        T.bInvertMouseY = false;
        T.LookUpLimit = 15.f;
        T.LookDownLimit = 40.f;
        PC->SetControlRotation(FRotator(8., 0., 0.));
        break;
    case 258:
        Send(EKeys::Gamepad_LeftTrigger, 1.f, IE_Pressed);
        break;
    case 259:
        Send(EKeys::Gamepad_LeftTrigger, 0.f, IE_Released);
        break;
    case 338:
    {
        // The same 37 samples turn past 180 degrees at 30 Hz.
        const double ExpectedYaw = 37. * 165. * GetWorld()->GetDeltaSeconds() * T.CameraSensitivity;
        FreeYaw=FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Yaw);
        Expect(FMath::Abs(FRotator::NormalizeAxis(FreeYaw-ExpectedYaw))<.05 && FMath::Abs(VisiblePitch-15.)<.05,
            TEXT("right stick freely pans and tilts away from a visible guard after LT"));
        break;
    }
    case 348:
        Expect(FMath::Abs(FRotator::NormalizeAxis(PC->PlayerCameraManager->GetCameraRotation().Yaw-FreeYaw))<.05 &&
            FMath::Abs(VisiblePitch-15.)<.05,TEXT("releasing the stick holds framing without camera recentering"));
        // Back against the west gallery parapet, looking down the walkway's width.
        SetActorLocationAndRotation({-2043.1,-953.,518.15},FRotator(0.,180.,0.));
        PC->SetControlRotation(FRotator(-13.,180.,0.));
        break;
    case 363:
        CheckStop(-13.,TEXT("default camera clears the gallery rail behind the player"));
        PC->SetControlRotation(FRotator(0.,180.,0.));
        break;
    case 378:
        CheckStop(0.,TEXT("level camera clears the gallery rail behind the player"));
        UE_LOG(LogTemp, Display, TEXT("ORCEN_CAMERA_TEST %s (%d failures)"), Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
        return;
    default: break;
    }
    LastPitch = Pitch;
    if (Frame >= 264 && Frame <= 325) Stick = 1.f;
    if (Frame >= 264) Send(EKeys::Gamepad_RightX,Frame<=300 ? 1.f : 0.f);
    Send(EKeys::Gamepad_RightY, Stick);
    Send(EKeys::MouseY, Mouse);
}
#endif
