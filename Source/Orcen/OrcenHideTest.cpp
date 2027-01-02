#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenHideBox.h"
#include "OrcenGameMode.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

void AOrcenFighter::RunHideTest()
{
    static bool bFinished = false;
    UWorld* World = GetWorld();
    if (bFinished || World->GetTimeSeconds() < .25f) return;
    static int32 Failures = 0;
    auto Expect = [](bool bPass, const TCHAR* Label)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp, Display, TEXT("ORCEN_HIDE_TEST %s %s"), bPass ? TEXT("ok") : TEXT("FAIL"), Label);
    };
    auto Finish = [&]()
    {
        UE_LOG(LogTemp, Display, TEXT("ORCEN_HIDE_TEST %s (%d failures)"),
            Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
    };

    TActorIterator<AOrcenHideBox> Boxes(World);
    if (!Boxes)
    {
        Expect(false, TEXT("the abbey has a hide box"));
        Finish();
        return;
    }
    AOrcenHideBox* Box = *Boxes;
    const FTransform BoxSpace = Box->GetActorTransform();
    const FRotator TowardsBox = BoxSpace.TransformVectorNoScale(FVector::RightVector).Rotation();
    const FRotator AwayFromBox = BoxSpace.TransformVectorNoScale(-FVector::RightVector).Rotation();
    auto At = [&](double X, double Y) { return BoxSpace.TransformPosition(FVector(X, Y, 98.15)); };
    auto Place = [](AOrcenFighter* Fighter, const FVector& Position, const FRotator& Facing)
    {
        Fighter->ConsumeMovementInputVector();
        auto* Movement = Fighter->GetCharacterMovement();
        Movement->StopMovementImmediately();
        Fighter->SetActorLocationAndRotation(Position, Facing, false, nullptr, ETeleportType::TeleportPhysics);
        Movement->SetMovementMode(MOVE_Walking);
    };
    // Exercise real character movement, animation and camera ticks across
    // the transition before isolating the individual perception cases.
    static const bool bShots = FParse::Param(FCommandLine::Get(),TEXT("OrcenHideShots"));
    static int32 Stage = 0;
    static double Since = 0.;
    const double Now = World->GetTimeSeconds();
    auto Capture = [](const TCHAR* Name)
    {
        if (!bShots) return;
        const FString Directory = FPaths::ProjectSavedDir()/TEXT("Screenshots/OrcenHide");
        IFileManager::Get().MakeDirectory(*Directory,true);
        FScreenshotRequest::RequestScreenshot(Directory/Name,true,false);
    };
    if (Stage == 0)
    {
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
            if (*It != this) It->SetActorTickEnabled(false);
        Place(this, At(0.,-114.), TowardsBox);
        GetController()->SetControlRotation(FRotator(-25.,TowardsBox.Yaw+30.,0.));
        Since = Now;
        ++Stage;
        return;
    }
    if (Stage == 1 && Now-Since > .5)
    {
        Capture(TEXT("Latch.png"));
        ++Stage;
    }
    if (Stage == 2 && Now-Since > .7)
    {
        ToggleHideBox();
        ++Stage;
    }
    if (Stage == 3 && HideBoxProgress() >= .4f)
    {
        Capture(TEXT("Entry.png"));
        ++Stage;
    }
    if (Stage == 4 && Now-Since > .95+Box->EnterSeconds)
    {
        Expect(Action == EOrcenAction::Hidden && IsHidden() && GetActorLocation().Equals(At(0.,0.),1.),
            TEXT("the player stays inside the closed chest across world ticks"));
        Capture(TEXT("Hidden.png"));
        ++Stage;
    }
    if (Stage == 5 && Now-Since > 1.2+Box->EnterSeconds)
    {
        ToggleHideBox();
        ++Stage;
    }
    if (Now-Since < 1.55+Box->EnterSeconds+Box->ExitSeconds) return;
    bFinished = true;
    Expect(Stage == 6 && Action == EOrcenAction::Idle && !IsHidden() &&
        GetCharacterMovement()->IsMovingOnGround() && GetActorLocation().Equals(At(0.,-100.),3.),
        TEXT("the player returns to the latch after a live entry and exit"));
    TArray<AOrcenFighter*> ExistingFighters;
    for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        if (*It != this) ExistingFighters.Add(*It);
    for (AOrcenFighter* Fighter : ExistingFighters) Fighter->Destroy();

    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto SpawnGuard = [&](int32 Id, const FVector& Position, const FRotator& Facing)
    {
        auto* Guard = World->SpawnActor<AOrcenFighter>(Position, Facing, Params);
        check(Guard);
        Guard->GuardId = Id;
        Guard->InitializeEnemy(1, FVector::ZeroVector);
        Guard->SetActorTickEnabled(false);
        Place(Guard, Position, Facing);
        return Guard;
    };
    auto PlayerAdvance = [&](AOrcenFighter* Watching = nullptr)
    {
        constexpr float Step = .025f;
        for (int32 Frame = 0; Frame < 100; ++Frame)
        {
            if (Watching) Watching->UpdateEnemy(Step, this);
            Advance(Step, this);
        }
    };

    Place(this, At(0., -300.), TowardsBox);
    Expect(AvailableHideBox() == nullptr, TEXT("the box is outside use range from the aisle"));
    Place(this, At(0., -105.), TowardsBox);
    Expect(AvailableHideBox() == Box, TEXT("the box is usable from its front edge"));
    if (AvailableHideBox() != Box)
    {
        Finish();
        return;
    }

    auto* Guard = SpawnGuard(1, At(0., -300.), TowardsBox);
    auto* PC = CastChecked<AOrcenController>(GetController());
    auto Press = [PC](const FKey& Key)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f,1));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f,1));
    };
    Press(EKeys::E);
    Expect(Action == EOrcenAction::EnterBox && !PC->bGamepadHints, TEXT("E starts a timed entry"));
    // A brief view during entry should not count as recognition.
    Guard->UpdateEnemy(.01f, this);
    Guard->SetActorRotation(AwayFromBox);
    PlayerAdvance();
    Expect(Action == EOrcenAction::Hidden && !Guard->bHasContact, TEXT("entry ends in concealment"));
    Place(Guard, At(0., -200.), TowardsBox);
    Guard->UpdateEnemy(1.f, this);
    Expect(!Guard->HasSight(this) && !Guard->bHasContact, TEXT("a guard looking at the occupied box cannot see inside"));

    const FVector HideLocation = GetActorLocation();
    const bool bWasCrouched = bCrouchedStance;
    Attack();
    Roll();
    Parry();
    BeginClimb();
    ToggleCrouch();
    PlayerAdvance();
    Expect(Action == EOrcenAction::Hidden && GetActorLocation().Equals(HideLocation, 1.) &&
        GetCharacterMovement()->MovementMode == MOVE_None && bCrouchedStance == bWasCrouched,
        TEXT("concealment holds position and locks combat and traversal"));

    auto* Blocker = World->SpawnActor<AActor>(AActor::StaticClass(), At(0., -100.), TowardsBox, Params);
    check(Blocker);
    auto* Obstacle = NewObject<UBoxComponent>(Blocker);
    Blocker->SetRootComponent(Obstacle);
    Obstacle->SetBoxExtent(FVector(140., 40., 80.));
    Obstacle->SetCollisionProfileName(TEXT("BlockAll"));
    Obstacle->RegisterComponent();
    Blocker->SetActorLocationAndRotation(At(0., -100.), Box->GetActorRotation());
    ToggleHideBox();
    PlayerAdvance();
    Expect(Action == EOrcenAction::Hidden && GetActorLocation().Equals(HideLocation, 1.),
        TEXT("an obstructed exit leaves the player in the box"));
    Blocker->Destroy();

    Press(EKeys::Gamepad_FaceButton_Top);
    Expect(Action == EOrcenAction::ExitBox && PC->bGamepadHints, TEXT("Y starts a timed exit once the front is clear"));
    PlayerAdvance();
    // The idle guard has turned toward its post. Look back at the landing.
    Place(Guard, At(0., -200.), TowardsBox);
    Guard->UpdateEnemy(1.f, this);
    const FVector Landed = BoxSpace.InverseTransformPosition(GetActorLocation());
    Expect(Action == EOrcenAction::Idle && GetCharacterMovement()->IsMovingOnGround() &&
        FMath::IsNearlyEqual(Landed.Z, 98.15, 2.) && Landed.Y < -65. && Guard->bHasContact,
        TEXT("exit returns to walkable ground and exposes the player"));

    Place(Guard, At(0., -300.), TowardsBox);
    Place(this, At(0., -105.), TowardsBox);
    ToggleHideBox();
    PlayerAdvance(Guard);
    Expect(Action == EOrcenAction::Hidden && Guard->HasSight(this) && Guard->bHasContact,
        TEXT("a guard who confirms entry retains contact after the lid shuts"));

    auto* Listener = SpawnGuard(2, At(120., -270.), TowardsBox);
    Guard->UpdateEnemy(.05f, this);
    Listener->AdvanceChaseCall(OrcenTuning().ChaseReaction);
    Listener->UpdateEnemy(.05f, this);
    Expect(Listener->bAlerted && Listener->SearchPartyId() == Guard->SearchPartyId() &&
        !Listener->HasSight(this) && !Listener->bHasContact,
        TEXT("a guard receiving the player's location cannot see into the box"));

    Place(Guard, At(0., -105.), TowardsBox);
    Guard->SetAction(EOrcenAction::Idle);
    TGuardValue<bool> Vulnerable(OrcenTuning().bInvincible, false);
    const float BeforeHit = HP;
    for (int32 Frame = 0; Frame < 120 && HP == BeforeHit; ++Frame)
    {
        constexpr float Step = .025f;
        Guard->UpdateEnemy(Step, this);
        Guard->Advance(Step, this);
        Advance(Step, this);
    }
    Expect(HP < BeforeHit, TEXT("a guard who saw the entry can land a real melee hit on the occupant"));

    ToggleHideBox();
    PlayerAdvance();
    Expect(Action == EOrcenAction::Idle && GetDistanceTo(Guard)>78. &&
        FMath::Abs(BoxSpace.InverseTransformPosition(GetActorLocation()).X)>78.,
        TEXT("an occupied latch leaves room to climb out at the end of the box"));
    Place(Guard, At(0., -300.), AwayFromBox);
    Place(this, At(0., -105.), TowardsBox);
    ToggleHideBox();
    PlayerAdvance();
    Guard->SetActorRotation(TowardsBox);
    Guard->UpdateEnemy(1.f, this);
    Expect(Action == EOrcenAction::Hidden && !Guard->HasSight(this) && !Guard->bHasContact,
        TEXT("a fresh unseen entry clears the witness's knowledge of the previous hiding attempt"));
    Guard->Destroy();
    Listener->Destroy();
    auto* Caster = World->SpawnActor<AOrcenFighter>(At(0.,-420.),TowardsBox,Params);
    check(Caster);
    Caster->InitializeEnemy(4,FVector::ZeroVector);
    Caster->SetActorTickEnabled(false);
    const float BeforeBolt = HP;
    Caster->BoltLocation = At(0.,-300.)+FVector(0,0,30.);
    Caster->BoltVelocity = TowardsBox.Vector()*900.;
    Caster->BoltTime = 1.f;
    Caster->BoltDamage = 15.f;
    Caster->StepMagic(.5f);
    Expect(HP == BeforeBolt,TEXT("a stray bolt cannot hit an unseen occupant above the lid"));
    Caster->BoltTime = 0.f;
    ToggleHideBox();
    PlayerAdvance();
    ToggleHideBox();
    PlayerAdvance(Caster);
    for (int32 Frame = 0; Frame < 160 && HP == BeforeBolt; ++Frame)
    {
        constexpr float Step = .025f;
        Caster->UpdateEnemy(Step,this);
        Caster->Advance(Step,this);
        Caster->StepMagic(Step);
    }
    Expect(Action == EOrcenAction::Hidden && HP < BeforeBolt,
        TEXT("a caster who confirmed the entry can hit the occupied box"));
    Finish();
}
#endif
