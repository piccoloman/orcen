#include "OrcenGameMode.h"
#include "OrcenArena.h"
#include "OrcenBellProp.h"
#include "OrcenHideBox.h"
#include "OrcenRecorder.h"
#include "OrcenFighter.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerStart.h"
#include "InputKeyEventArgs.h"
#include "TimerManager.h"
#include "Kismet/GameplayStatics.h"

// The original scripted encounters exercise local calls and combat
// without civilian witnesses or a map-wide alarm.
static bool OriginalEncounter()
{
    return FParse::Param(FCommandLine::Get(),TEXT("OrcenDemoRoster"));
}

AOrcenGameMode::AOrcenGameMode()
{
    HideBoxes.Emplace(FRotator(0,180,0),FVector(-1000,-500,0));
    DefaultPawnClass = AOrcenFighter::StaticClass();
    HUDClass = AOrcenHUD::StaticClass();
    PlayerControllerClass = AOrcenController::StaticClass();
}

void AOrcenGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
#if !UE_BUILD_SHIPPING
    // Exercise the stock chapel independently of a custom playtest roster.
    if (FParse::Param(FCommandLine::Get(),TEXT("OrcenBellTest")) ||
        FParse::Param(FCommandLine::Get(),TEXT("OrcenBellSceneTest")))
    {
        bEnableBell = true;
        BellFloor = FVector(2160.,0.,0.);
        BellRecognitionMultiplier = 1.5f;
        bReplaceRoster = false;
        Roster.Reset();
    }
#endif
    BuildOrcenCourtyard(*GetWorld());
    if (!OrcenHills::Enabled() && !OriginalEncounter())
        for (const FTransform& Placement : HideBoxes)
            GetWorld()->SpawnActor<AOrcenHideBox>(Placement.GetLocation(),Placement.Rotator());
    if (bEnableBell && !OrcenHills::Enabled() && !OriginalEncounter())
        Bell = OrcenBellProp::Build(*GetWorld(),BellFloor);
    const FVector PlayerStart(OrcenHills::Enabled() ? -1950. : -1800.,0,103);
    WestGate = GetWorld()->SpawnActor<APlayerStart>(PlayerStart, FRotator::ZeroRotator);
}

AActor* AOrcenGameMode::ChoosePlayerStart_Implementation(AController* Player)
{
    // The engine Entry level also contains a valid start in the middle of the courtyard.
    return WestGate;
}

const TCHAR* AOrcenGameMode::KindName(int32 Kind)
{
    static const TCHAR* Types[] = {TEXT("PLAYER"),TEXT("SENTRY"),TEXT("ACOLYTE"),TEXT("HEAVY"),TEXT("CASTER"),
        TEXT("PRIEST"),TEXT("CRIMINAL"),TEXT("WITNESS"),TEXT("COLLABORATOR"),TEXT("SUSPICIOUS COLLABORATOR")};
    static_assert(UE_ARRAY_COUNT(Types) == MaxRosterKind+1);
    return Kind >= 0 && Kind <= MaxRosterKind ? Types[Kind] : TEXT("UNKNOWN");
}

void AOrcenGameMode::RegisterEnemy(AOrcenFighter& Enemy)
{
    // Keep names stable when a guard dies. Scripted fixtures may restore
    // an existing slot, but two living actors must never share an ID.
    int32& Id = Enemy.GuardId;
    if (auto* Previous = Registered.Find(Id))
    {
        if (!Previous->IsValid() || Previous->Get()==&Enemy)
        {
            *Previous = &Enemy;
            return;
        }
        Id = 0;
    }
    if (Id <= 0)
    {
        while (Registered.Contains(NextGuardId)) ++NextGuardId;
        Id = NextGuardId++;
    }
    Registered.Add(Id,&Enemy);
    const int32 Kind = Enemy.RosterKind();
    FString Label = KindName(Kind);
    const int32 Order = ++KindCounts.FindOrAdd(Kind);
    static const TCHAR* Suffix[] = {TEXT(""),TEXT(""),TEXT(" II"),TEXT(" III"),TEXT(" IV"),TEXT(" V"),
        TEXT(" VI"),TEXT(" VII"),TEXT(" VIII"),TEXT(" IX"),TEXT(" X")};
    Label += Order < UE_ARRAY_COUNT(Suffix) ? FString(Suffix[Order]) : FString::Printf(TEXT(" %d"),Order);
    Names.Add(Id,MoveTemp(Label));
}

TConstArrayView<FOrcenGuardSpawn> AOrcenGameMode::DefaultBystanderRoster() const
{
    if (OrcenHills::Enabled() || bReplaceRoster || OriginalEncounter()) return {};
    using namespace OrcenGallery;
    static const FOrcenGuardSpawn Bystanders[] =
    {
        {6, {-950,-1460,GalleryStandOffset}, 90},
        // Watch the caster's back from beside the chapel's center aisle.
        {7, {1660,245,GalleryStandOffset}, -135},
        // The west side of the upper gallery overlooks the ladder exit.
        {8, {-OuterX+90.,LadderY-225.,DeckZ+GalleryStandOffset}, 12},
        // Watch the red stair landing without blocking the gallery circuit.
        {9, {StairEnd+350.,StairY,DeckZ+GalleryStandOffset}, 160}
    };
    return Bystanders;
}

void AOrcenGameMode::BeginPlay()
{
    Super::BeginPlay();
    // The west pier hides the first kill. The upper sentry crosses the
    // ladder at ~9s and the heavy's return patrol can see the fallen caster.
    static const FOrcenGuardSpawn Abbey[] =
    {
        {1, {-950,0,100}, 0},
        {2, {250,-1000,100}, 180, {-890,100,0}},
        {3, {450,1050,100}, 180, {-520,0,0}},
        {4, {1400,0,100}, 180},
        {2, {-1780,-1495,OrcenGallery::DeckZ+100}, 0, {1340,0,0}},
        {1, {-2155,710,OrcenGallery::DeckZ+100}, -90, {0,-1910,0}},
        {5, {390,-645,100}, -160}
    };
    const bool bFixture = OriginalEncounter();
    auto Spawn = [this](const FOrcenGuardSpawn& Entry)
    {
        if (Entry.Kind<1 || Entry.Kind>MaxRosterKind || Entry.Start.ContainsNaN() ||
            Entry.PatrolOffset.ContainsNaN() || Entry.SecondaryPostOffset.ContainsNaN() ||
            Entry.SecondaryPatrolOffset.ContainsNaN() || !FMath::IsFinite(Entry.Yaw))
        {
            UE_LOG(LogTemp,Error,TEXT("Orcen invalid roster entry (kind %d)"),Entry.Kind);
            return;
        }
        if (auto* Fighter = GetWorld()->SpawnActor<AOrcenFighter>(Entry.Start,FRotator(0,Entry.Yaw,0)))
        {
            Fighter->InitializeEnemy(Entry.Kind,Entry.PatrolOffset);
            Fighter->SecondaryPostOffset = Entry.SecondaryPostOffset;
            Fighter->SecondaryPatrolOffset = Entry.SecondaryPatrolOffset;
            Fighter->bBellOnRecognition = Entry.bBellOnRecognition;
            Fighter->bBellOnCasualty = Entry.bBellOnCasualty;
            ExpectedGuards += Fighter->IsGuard();
        }
        else UE_LOG(LogTemp,Error,TEXT("Orcen could not spawn %s at %s"),KindName(Entry.Kind),*Entry.Start.ToString());
    };
    const bool bHills = OrcenHills::Enabled();
    if (bHills)
    {
        static const FOrcenGuardSpawn Hills[] =
        {
            {1, {-130,-450,0}, -18, {950,-310,0}},
            {2, {350,1120,0}, -35, {670,-460,0}},
            {3, {1600,-20,0}, 163, {-1020,320,0}}
        };
        for (auto Guard : Hills)
        {
            // Leave room for the uphill side of the capsule to settle.
            Guard.Start.Z = OrcenHills::Height(Guard.Start)+OrcenGallery::GalleryStandOffset+10.;
            Spawn(Guard);
        }
    }
    else
    {
        if (bFixture || !bReplaceRoster) for (const auto& Guard : Abbey) Spawn(Guard);
        if (!bFixture) for (const auto& Entry : Roster) Spawn(Entry);
        for (const auto& Bystander : DefaultBystanderRoster()) Spawn(Bystander);
    }
    OrcenRecorder::Encounter(GetWorld());
    UE_LOG(LogTemp, Display, TEXT("Orcen | %s encounter started"),bHills ? TEXT("Hills") : TEXT("Abbey courtyard"));
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("OrcenOverview")))
    {
        // A long lens keeps the outer walls from obscuring the side aisles.
        // The west gate is at screen left, the chapel doors at screen right.
        GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]()
        {
            auto* PC = GetWorld()->GetFirstPlayerController();
            if (!PC) return;
            auto* Lens = GetWorld()->SpawnActor<ACameraActor>(FVector(0,0,11850), FRotator(-90,-90,0));
            if (!Lens) return;
            Lens->GetCameraComponent()->SetFieldOfView(40.f);
            Lens->GetCameraComponent()->SetAspectRatio(16.f/9.f);
            Lens->GetCameraComponent()->SetConstraintAspectRatio(true);
            PC->SetViewTarget(Lens);
            if (auto* UI = PC->GetHUD()) UI->bShowHUD = false;
        }));
    }
    const bool bStealthTest = FParse::Param(FCommandLine::Get(),TEXT("OrcenStealthTest"));
    if (FParse::Param(FCommandLine::Get(),TEXT("OrcenMenuTest")))
    {
        extern void RunOrcenMenuTest(AOrcenGameMode*);
        FTimerHandle TestTimer;
        GetWorldTimerManager().SetTimer(TestTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
        {
            RunOrcenMenuTest(this);
        }), .18f, false);
    }
    else if (bStealthTest || FParse::Param(FCommandLine::Get(),TEXT("OrcenVideoTest")))
    {
        // Drive the real viewport recorder through the controller, without a synthetic video source.
        auto Press = [this](FKey Key)
        {
            auto* PC = GetWorld()->GetFirstPlayerController();
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
        };
        FTimerHandle Start, Walk, Stop, Save;
        GetWorldTimerManager().SetTimer(Start, FTimerDelegate::CreateWeakLambda(this,[this,Press,bStealthTest]()
        {
            Press(EKeys::F2);
            for (int32 I = 0; I < 5; ++I) Press(EKeys::Gamepad_DPad_Down);
            Press(EKeys::Gamepad_FaceButton_Bottom);
            Press(EKeys::Gamepad_FaceButton_Right);
            Press(EKeys::Gamepad_FaceButton_Left);
            if (bStealthTest) GetWorld()->GetFirstPlayerController()->InputKey(
                FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_FaceButton_Right,IE_Pressed,1.f));
        }), .1f, false);
        GetWorldTimerManager().SetTimer(Walk, FTimerDelegate::CreateWeakLambda(this,[this]()
        {
            GetWorld()->GetFirstPlayerController()->InputKey(
                FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,1.f,1));
        }), 1.f/30.f, true, .21f);
        auto ReleaseAxes = [this]()
        {
            auto* PC = GetWorld()->GetFirstPlayerController();
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,0.f,1));
        };
        GetWorldTimerManager().SetTimer(Stop, FTimerDelegate::CreateWeakLambda(this,[this,Press,Walk,bStealthTest,ReleaseAxes]() mutable
        {
            GetWorldTimerManager().ClearTimer(Walk);
            ReleaseAxes();
            if (bStealthTest)
            {
                GetWorld()->GetFirstPlayerController()->InputKey(
                    FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_FaceButton_Right,IE_Released,0.f));
                // Mirror a centered controller after the final movement sample. Unreal accumulates
                // simulated axes that arrive together on the last frame of movement.
                for (float Delay : {1.f/30.f, 2.f/30.f})
                {
                    FTimerHandle Center;
                    GetWorldTimerManager().SetTimer(Center, FTimerDelegate::CreateWeakLambda(this,ReleaseAxes),Delay,false);
                }
                Press(EKeys::Gamepad_RightShoulder);
            }
        }), bStealthTest ? 2.5f : 1.4f, false);
        GetWorldTimerManager().SetTimer(Save, FTimerDelegate::CreateWeakLambda(this,[Press]()
        {
            Press(EKeys::F8);
        }), bStealthTest ? 4.3f : 1.4f, false);
    }
#endif
}

void AOrcenController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::Gamepad_LeftShoulder, IE_Pressed, this, &AOrcenController::DispatchParry);
    InputComponent->BindKey(EKeys::RightMouseButton, IE_Pressed, this, &AOrcenController::DispatchParry);
}

void AOrcenController::DispatchParry(FKey Key)
{
    // The movement axes are now current, including a stick deflection on
    // the same frame as the press. A key already released gets a tap.
    if (!PendingParries.Remove(Key)) return;
    if (auto* Hero = GetPawn<AOrcenFighter>())
        Hero->BeginParry(HeldButtons.Contains(Key) ? Key : FKey());
}

void AOrcenController::FlushPressedKeys()
{
    // The viewport can lose focus before the matching releases arrive.
    HeldButtons.Reset();
    MenuPresses.Reset();
    PendingParries.Reset();
    if (auto* Hero = GetPawn<AOrcenFighter>())
    {
        Hero->CancelRollSprint();
        Hero->CancelParryHold();
    }
    Super::FlushPressedKeys();
}

bool AOrcenController::InputKey(const FInputKeyEventArgs& Params)
{
    // Unused stick clicks should not change gameplay hints or enter the recorder.
    if (Params.Key == EKeys::Gamepad_LeftThumbstick || Params.Key == EKeys::Gamepad_RightThumbstick)
        return true;
    const bool ParryKey = Params.Key == EKeys::Gamepad_LeftShoulder || Params.Key == EKeys::RightMouseButton;
    const bool Press = Params.Event == IE_Pressed || (ParryKey && Params.Event == IE_DoubleClick);
    // Some input sources resend Pressed every frame. A held toggle, menu
    // confirmation or climb must never turn into another action or a retry.
    if (Params.Key == EKeys::Gamepad_RightShoulder || Params.Key == EKeys::LeftMouseButton ||
        ParryKey ||
        Params.Key == EKeys::Gamepad_FaceButton_Right || Params.Key == EKeys::Gamepad_Special_Right ||
        Params.Key == EKeys::Gamepad_FaceButton_Left || Params.Key == EKeys::Gamepad_FaceButton_Top ||
        Params.Key == EKeys::Gamepad_FaceButton_Bottom || Params.Key == EKeys::E)
    {
        if (Params.Event == IE_Repeat || (Press && HeldButtons.Contains(Params.Key))) return true;
        if (Press) HeldButtons.Add(Params.Key);
        if (Params.Event == IE_Released) HeldButtons.Remove(Params.Key);
    }
    // A key-up for a menu button can arrive after it has already closed the menu.
    if (Params.Event == IE_Released && MenuPresses.Remove(Params.Key)) return true;
    if (Press) MenuPresses.Remove(Params.Key);
    if (AOrcenHUD* UI = GetHUD<AOrcenHUD>())
    {
        if ((Press || Params.Event == IE_Repeat) && UI->HandleMenuKey(Params.Key, !Press))
        {
            if (Press) MenuPresses.Add(Params.Key);
            // Keep the physical button latch across tuning. A held button
            // must not resolve a pending tap or re-arm a parry on resume.
            if (UI->IsMenuOpen())
            {
                PendingParries.Reset();
                if (auto* Hero = GetPawn<AOrcenFighter>())
                {
                    Hero->CancelRollSprint();
                    Hero->CancelParryHold();
                }
            }
            return true;
        }
        if (UI->IsMenuOpen()) return true;
    }
    if (Press && (Params.Key == EKeys::E || Params.Key == EKeys::Gamepad_FaceButton_Top))
    {
        if (auto* Hero = GetPawn<AOrcenFighter>(); Hero && (Hero->IsUsingHideBox() || Hero->AvailableHideBox()))
        {
            bGamepadHints = Params.Key.IsGamepadKey();
            Hero->ToggleHideBox();
            return true;
        }
    }
    // Unbound buttons leave the current gameplay prompts alone.
    if (Press && Params.Key != EKeys::Q && Params.Key != EKeys::MiddleMouseButton &&
        Params.Key != EKeys::E && Params.Key != EKeys::Gamepad_FaceButton_Top &&
        Params.Key != EKeys::Gamepad_LeftTrigger && Params.Key != EKeys::Gamepad_RightTrigger)
        bGamepadHints = Params.Key.IsGamepadKey();
    OrcenRecorder::Input(Params.Key, Press ? IE_Pressed : Params.Event);
    if (ParryKey)
    {
        // PlayerInput can synthesize releases while the physical button
        // remains down. Only a matching controller edge ends the hold.
        if (Press) PendingParries.Add(Params.Key);
        else if (Params.Event == IE_Released)
            if (auto* Hero = GetPawn<AOrcenFighter>()) Hero->EndParry(Params.Key);
    }
    // Resolve B from the physical edges. Unreal can dispatch queued actions
    // after opening and closing tuning, including synthetic releases.
    if (Params.Key == EKeys::Gamepad_FaceButton_Right)
    {
        if (auto* Hero = GetPawn<AOrcenFighter>())
        {
            if (Press) Hero->BeginRollSprint();
            else if (Params.Event == IE_Released) Hero->ReleaseRollSprint();
        }
    }
    return Super::InputKey(Params);
}
