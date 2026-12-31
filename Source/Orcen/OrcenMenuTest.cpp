#include "OrcenGameMode.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenFighter.h"
#include "OrcenRecorder.h"
#include "OrcenVideo.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"

// Exercise keyboard shortcuts and controller navigation through the normal input dispatch.
void RunOrcenMenuTest(AOrcenGameMode* Game)
{
    auto* PC = Cast<AOrcenController>(UGameplayStatics::GetPlayerController(Game,0));
    auto* HUD = PC ? PC->GetHUD<AOrcenHUD>() : nullptr;
    auto* Hero = PC ? Cast<AOrcenFighter>(PC->GetPawn()) : nullptr;
    static bool bRestarted = false;
    static int32 Failures = 0;
    static TWeakObjectPtr<AOrcenFighter> Previous;
    auto Expect = [](bool Condition, const TCHAR* Step)
    {
        if (!Condition)
        {
            ++Failures;
            UE_LOG(LogTemp,Error,TEXT("ORCEN_MENU_TEST FAIL %s"),Step);
        }
        else UE_LOG(LogTemp,Display,TEXT("ORCEN_MENU_TEST ok %s"),Step);
    };
    Expect(PC && HUD && Hero,TEXT("HUD and fighter ready"));
    int32 NextId = 1;
    if (PC && Hero)
    {
        // This suite uses the published roster, including custom entries.
        TSet<int32> Ids;
        TSet<FString> Labels;
        int32 Guards = 0, Bystanders = 0;
        bool bBystanderNames = true;
        for (TActorIterator<AOrcenFighter> It(Game->GetWorld()); It; ++It)
        {
            if (!It->IsGuard() && !It->IsBystander()) continue;
            Guards += It->IsGuard();
            Bystanders += It->IsBystander();
            Ids.Add(It->GuardId);
            if (const auto* Label = Game->GuardNames().Find(It->GuardId))
            {
                Labels.Add(*Label);
                if (It->IsBystander()) bBystanderNames &= Label->StartsWith(AOrcenGameMode::KindName(It->RosterKind()));
            }
        }
        while (Ids.Contains(NextId)) ++NextId;
        Expect(Game->InitialCount()==Guards && Guards+Bystanders==Ids.Num() && !Ids.Contains(0) &&
            Labels.Num()==Ids.Num() && Game->GuardNames().Num()==Ids.Num() && bBystanderNames,
            TEXT("configured actors have unique IDs and role names and only guards count toward the objective"));
        for (const auto& Entry : Game->DefaultBystanderRoster())
        {
            const double FloorZ=Entry.Start.Z-OrcenGallery::GalleryStandOffset;
            bool bAtPost = false;
            for (TActorIterator<AOrcenFighter> It(Game->GetWorld()); It; ++It)
            {
                if (It->RosterKind()!=Entry.Kind) continue;
                const FVector Position=It->GetActorLocation();
                if (FVector::DistSquared2D(Position,Entry.Start)>1.) continue;
                FHitResult Floor;
                bAtPost = It->GetCharacterMovement()->IsMovingOnGround() &&
                    FMath::IsNearlyEqual(Position.Z,Entry.Start.Z,3.) &&
                    Game->GetWorld()->LineTraceSingleByChannel(Floor,Position,Position-FVector(0,0,105.),ECC_Camera) &&
                    FMath::IsNearlyEqual(Floor.ImpactPoint.Z,FloorZ,1.);
                if (bAtPost) break;
            }
            Expect(bAtPost,*FString::Printf(TEXT("default %s spawned at its assigned ground or gallery post"),
                AOrcenGameMode::KindName(Entry.Kind)));
        }
        const FVector Gate(-1800.,0.,103.);
        const AActor* Start = Game->ChoosePlayerStart(PC);
        Expect(Start && Start->GetActorLocation().Equals(Gate,.01) && FVector::Dist2D(Gate,Hero->GetActorLocation()) < .01,
            bRestarted ? TEXT("menu retry uses the west gate") : TEXT("fresh game uses the west gate"));
    }
    if (PC && HUD && Hero && !bRestarted)
    {
        Expect(OrcenRecorder::CheckRetention(),TEXT("retain three complete capture groups and preserve unrelated files"));
        auto Press = [PC](FKey Key)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
        };
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
        auto Files = [&Dir](const TCHAR* Pattern)
        {
            TArray<FString> Result;
            IFileManager::Get().FindFiles(Result, *(Dir / Pattern), true, false);
            return Result;
        };
        const auto Existing = Files(TEXT("*.jsonl"));
        const auto Videos = Files(TEXT("*.avi"));
        const auto& V = OrcenTuning();
        Expect(V.bDebugOverlays && !V.ShowVisionCones() && !V.ShowHitboxes(),
            TEXT("debug shortcuts visible with optional overlays off by default"));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F3,IE_Pressed,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F3,IE_Repeat,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::F3,IE_Released,0.f));
        Expect(!V.bDebugOverlays && !HUD->IsMenuOpen(),TEXT("F3 hides overlays once per press"));
        Expect(!OrcenVideo::IsEnabled(),TEXT("video initially disabled"));
        Press(EKeys::F8);
        Expect(Files(TEXT("*.jsonl")).Num() == Existing.Num()+1,TEXT("F8 saves log"));
        // Runtime additions share the same identity and capture code. Keep
        // the first recording as the unmodified configured encounter.
        auto Spawn = [Game](int32 Kind, int32 Id=0)
        {
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Enemy = Game->GetWorld()->SpawnActor<AOrcenFighter>(FVector(0,0,1600),FRotator::ZeroRotator,Params);
            if (Enemy)
            {
                Enemy->GuardId = Id;
                Enemy->InitializeEnemy(Kind,FVector::ZeroVector);
                Enemy->SetActorTickEnabled(false);
            }
            return Enemy;
        };
        auto* First = Spawn(5);
        auto* Second = Spawn(5);
        auto* Extra = Spawn(1,1000000000);
        const auto& Names = Game->GuardNames();
        Expect(First && Second && Extra && First->GuardId==NextId &&
            Second->GuardId==First->GuardId+1 && Extra->GuardId==1000000000 &&
            Names.FindRef(Second->GuardId).StartsWith(TEXT("PRIEST ")) &&
            Names.FindRef(Second->GuardId)!=Names.FindRef(First->GuardId),
            TEXT("new priests get distinct labels and sparse IDs remain intact"));
        Press(EKeys::Gamepad_DPad_Up);
        Expect(!V.bDebugOverlays,TEXT("D-pad Up in play leaves debug visibility unchanged"));
        Press(EKeys::Gamepad_FaceButton_Top);
        Expect(Files(TEXT("*.jsonl")).Num() == Existing.Num()+1 &&
            Files(TEXT("*.avi")).Num() == Videos.Num(),TEXT("Y in play saves no capture"));
        auto Start = [PC](EInputEvent Event)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_Special_Right,Event,
                Event==IE_Released ? 0.f : 1.f));
        };
        Start(IE_Pressed);
        Expect(UGameplayStatics::IsGamePaused(Game) && HUD->IsMenuOpen(),TEXT("controller Menu opens tuning and pauses"));
        Start(IE_Repeat);
        Start(IE_Pressed);
        Start(IE_Released);
        Expect(UGameplayStatics::IsGamePaused(Game) && HUD->IsMenuOpen(),TEXT("a held Menu button does not resume"));
        Start(IE_Pressed);
        Start(IE_Repeat);
        Start(IE_Pressed);
        Start(IE_Released);
        Expect(!UGameplayStatics::IsGamePaused(Game) && !HUD->IsMenuOpen() && !PC->IsInputKeyDown(EKeys::Gamepad_Special_Right),
            TEXT("a fresh Menu press resumes exactly once"));
        Press(EKeys::F3);
        Expect(V.bDebugOverlays,TEXT("F3 restores debug visibility"));
        Press(EKeys::F8);
        Expect(Files(TEXT("*.jsonl")).Num() == Existing.Num()+2 &&
            Files(TEXT("*.avi")).Num() == Videos.Num(),TEXT("F8 saves a distinct log without video"));
        Expect(PC->bGamepadHints,TEXT("F3 and F8 preserve controller gameplay prompts"));
        Press(EKeys::F2);
        Press(EKeys::F2);
        Expect(PC->bGamepadHints && !HUD->IsMenuOpen() && !UGameplayStatics::IsGamePaused(Game),
            TEXT("F2 opens and closes tuning without switching controller prompts"));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
        Press(EKeys::F2);
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
        Expect(UGameplayStatics::IsGamePaused(Game) && HUD->IsMenuOpen(),TEXT("F2 opens tuning and pauses simulation"));
        const FOrcenTuning Defaults;
        struct FVisionRow { float FOrcenTuning::*Value; float Step; };
        const FVisionRow VisionRows[] = {
            {&FOrcenTuning::SightDistance,50.f}, {&FOrcenTuning::SightAngle,5.f}, {&FOrcenTuning::SightRate,.05f},
            {&FOrcenTuning::LongSightDistance,50.f}, {&FOrcenTuning::LongSightAngle,5.f}, {&FOrcenTuning::LongSightRate,.05f},
            {&FOrcenTuning::PeripheralSightDistance,25.f}, {&FOrcenTuning::PeripheralSightAngle,5.f}, {&FOrcenTuning::PeripheralSightRate,.05f},
            {&FOrcenTuning::CloseSightDistance,25.f}, {&FOrcenTuning::CloseSightAngle,5.f}, {&FOrcenTuning::CloseSightRate,.05f}
        };
        auto VisionMatches = [&](const FOrcenTuning& Expected, bool bAdjusted)
        {
            for (const auto& Row : VisionRows)
                if (!FMath::IsNearlyEqual(V.*Row.Value,Expected.*Row.Value+(bAdjusted ? Row.Step : 0.f),1.e-5f)) return false;
            return true;
        };
        auto DefaultVerticalLook = [&]()
        {
            return !V.bInvertMouseY && !V.bInvertGamepadY && V.VerticalSensitivity == Defaults.VerticalSensitivity &&
                V.LookUpLimit == Defaults.LookUpLimit && V.LookDownLimit == Defaults.LookDownLimit;
        };
        const FString Legacy = TEXT("Look_sensitivity=1.2\nCamera_arm___cm=360\nField_of_view___deg=85\n");
        const FString TestFile = FPaths::ProjectSavedDir() / TEXT("OrcenMenuTest.ini");
        FFileHelper::SaveStringToFile(Legacy,*TestFile);
        Press(EKeys::Gamepad_FaceButton_Top);
        Expect(V.CameraSensitivity == 1.2f && V.CameraDistance == 360.f && V.CameraFOV == 85.f &&
            DefaultVerticalLook(),TEXT("old camera presets preserve default Y settings"));
        Expect(V.RollStaminaCost == 25.f && Hero->RollCost() == 25.f,
            TEXT("old presets preserve the default stamina cost per roll"));
        Expect(V.ExhaustedSlowdownPercent == 15.f, TEXT("old presets preserve the default exhaustion slowdown"));
        Expect(V.InvulnStart == .05f && V.InvulnEnd == .36f && V.RollDuration == .45f,
            TEXT("default protection lasts from 50 to 360 ms with a 90 ms fade"));
        Expect(V.ParryTurnDegrees==30.f && V.ParryCooldown==.60f && V.ParryWindow==.18f &&
            V.ParryHoldDrain==30.f && Hero->ParryCost()==10.f,
            TEXT("older presets preserve the parry turn, cooldown and active window"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Left);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Expect(OrcenVideo::IsEnabled(),TEXT("enable video buffer"));
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        auto Captures = Files(TEXT("*.jsonl"));
        Expect(Captures.Num() == Existing.Num()+3,TEXT("paused menu capture"));
        bool bPaired = false;
        int32 ValidLogs = 0, ExpandedLogs = 0;
        for (const FString& File : Captures)
        {
            if (Existing.Contains(File)) continue;
            FString Body;
            FFileHelper::LoadFileToString(Body,*(Dir / File));
            if (Second && Extra && Body.Contains(*FString::Printf(TEXT("\"%s\"],\"additional_ids\":{\"%d\":\"%s\"}"),
                *Names.FindRef(Second->GuardId).ToLower(),Extra->GuardId,*Names.FindRef(Extra->GuardId).ToLower())))
                ++ExpandedLogs;
            if (Body.Contains(TEXT("\"type\":\"frame\"")) && Body.Contains(TEXT("\"window_s\":15,")) &&
                Body.Contains(TEXT("\"type\":\"session\"")) &&
                Body.Contains(TEXT("\"type\":\"tuning\"")) &&
                Body.Contains(TEXT("\"TakedownDamage\":100.0000")) &&
                Body.Contains(TEXT("\"SearchTime\":18.0000")) &&
                Body.Contains(TEXT("\"SearchRadius\":1000.0000")) &&
                Body.Contains(TEXT("\"LadderHearingDistance\":600.0000")) &&
                Body.Contains(TEXT("\"CombatTurnRate\":600.0000")) &&
                Body.Contains(TEXT("\"ClimbHeight\":160.0000")) && Body.Contains(TEXT("\"ClimbDuration\":0.7500")) &&
                Body.Contains(TEXT("\"airborne\":0")) &&
                Body.Contains(TEXT("\"SightDistance\":1450.0000,\"SightAngle\":135.0000,\"SightRate\":1.0000")) &&
                Body.Contains(TEXT("\"LongSightDistance\":2400.0000,\"LongSightAngle\":30.0000,\"LongSightRate\":0.6000")) &&
                Body.Contains(TEXT("\"PeripheralSightDistance\":500.0000,\"PeripheralSightAngle\":160.0000,\"PeripheralSightRate\":0.7500")) &&
                Body.Contains(TEXT("\"CloseSightDistance\":150.0000,\"CloseSightAngle\":180.0000,\"CloseSightRate\":1.0000")) &&
                Body.Contains(TEXT("\"DetectTime\":0.5000")) && Body.Contains(TEXT("\"SearchDetectTime\":0.2500")) &&
                Body.Contains(TEXT("\"detection_progress\":0.0000")) && Body.Contains(TEXT("\"has_identified\":0")) &&
                Body.Contains(TEXT("\"RollStaminaCost\":25.0000")) && Body.Contains(TEXT("\"roll_cost\":25.000")) &&
                Body.Contains(TEXT("\"ExhaustedSlowdownPercent\":15.0000")) &&
                Body.Contains(TEXT("\"roll_affordable\":1")) && Body.Contains(TEXT("\"roll_denied\":0")) &&
                Body.Contains(TEXT("\"InvulnEnd\":0.3600")) && Body.Contains(TEXT("\"roll_damage_fraction\":1.00000")) &&
                Body.Contains(TEXT("\"ParryTurnDegrees\":30.0000")) && Body.Contains(TEXT("\"ParryCooldown\":0.6000")) &&
                Body.Contains(TEXT("\"parry_chain_left\":")) && Body.Contains(TEXT("\"parry_cooldown_left\":")) &&
                Body.Contains(TEXT("\"ParryStaminaCost\":10.0000")) && Body.Contains(TEXT("\"parry_cost\":")) &&
                Body.Contains(TEXT("\"ParryHoldDrain\":30.0000")) && Body.Contains(TEXT("\"parry_held\":")) &&
                Body.Contains(TEXT("\"parry_affordable\":")) && Body.Contains(TEXT("\"parry_exhausted\":")) &&
                Body.Contains(TEXT("\"VerticalSensitivity\":")) &&
                Body.Contains(TEXT("\"LookUpLimit\":")) && Body.Contains(TEXT("\"LookDownLimit\":")) &&
                Body.Contains(TEXT("\"invert_gamepad_y\":0")) && Body.Contains(TEXT("\"invert_mouse_y\":0"))) ++ValidLogs;
            // The synthetic stream spans more than 15 seconds. Check the
            // exported AVI's frame interval, count and matching index.
            const FString Movie=FPaths::ChangeExtension(Dir/File,TEXT("avi"));
            TArray<uint8> Data;
            if (IFileManager::Get().FileExists(*Movie) && FFileHelper::LoadFileToArray(Data,*Movie) && Data.Num()>512 &&
                !FMemory::Memcmp(Data.GetData()+24,"avih",4))
            {
                uint32 Interval, Count;
                FMemory::Memcpy(&Interval,Data.GetData()+32,sizeof(Interval));
                FMemory::Memcpy(&Count,Data.GetData()+48,sizeof(Count));
                const int32 Index=Data.Num()-8-120*16;
                bPaired |= Interval==125000 && Count==120 && Index>0 && !FMemory::Memcmp(Data.GetData()+Index,"idx1",4);
            }
        }
        Expect(ValidLogs == 3,TEXT("each 15-second capture includes frames, tuning and session"));
        Expect(ExpandedLogs == 2,TEXT("captures include new guards by HUD name without allocating empty ID slots"));
        for (auto* ExtraGuard : {First,Second,Extra}) if (ExtraGuard) ExtraGuard->Destroy();
        Expect(bPaired && Files(TEXT("*.avi")).Num() == Videos.Num()+1,TEXT("matching video contains 15 seconds at 8 fps"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Expect(!OrcenVideo::IsEnabled(),TEXT("disable video buffer"));
        for (int32 I = 0; I < 4; ++I) Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Expect(V.ShowHitboxes() && V.ShowVisionCones(),TEXT("both debug layers selected in Session"));
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Expect(!V.ShowHitboxes() && !V.ShowVisionCones() && V.bHitboxes && V.bVisionCones,
            TEXT("Session master hides both layers without changing their settings"));
        Press(EKeys::E); // Next page remains available inside tuning.
        Press(EKeys::Gamepad_DPad_Right);
        Expect(OrcenTuning().bInvincible && OrcenTuning().PlayerHealth == 105.f &&
            FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(Game),.9f),TEXT("adjust speed, toggle, page, adjust health"));
        for (int32 I = 0; I < 3; ++I) Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        for (int32 I = 0; I < 26; ++I) Press(EKeys::Gamepad_DPad_Left);
        Expect(V.RollStaminaCost == 0.f && Hero->RollCost() == 0.f,TEXT("cost can be reduced to zero for debugging"));
        Press(EKeys::Gamepad_FaceButton_Left);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_FaceButton_Top);
        Expect(V.RollStaminaCost == 0.f,TEXT("zero roll cost survives preset reload"));
        for (int32 I = 0; I < 30; ++I) Press(EKeys::Gamepad_DPad_Right);
        Expect(V.RollStaminaCost == 30.f && Hero->RollCost() == 30.f,TEXT("movement page adjusts roll cost live"));
        for (int32 I = 0; I < 4; ++I) Press(EKeys::Gamepad_DPad_Down);
        for (int32 I = 0; I < 4; ++I) Press(EKeys::Gamepad_DPad_Left);
        Expect(FMath::IsNearlyEqual(V.InvulnEnd,.32f,1.e-6f) && FMath::IsNearlyEqual(V.RollDuration-V.InvulnEnd,.13f,1.e-6f),
            TEXT("changing invulnerable until on the movement page adjusts the remaining fade"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Left);
        Expect(V.ClimbHeight == 165.f && FMath::IsNearlyEqual(V.ClimbDuration,.70f,1.e-6f),
            TEXT("movement page adjusts climb height and duration"));
        Press(EKeys::Gamepad_RightShoulder);
        Press(EKeys::Gamepad_DPad_Right);
        for (int32 I = 0; I < 3; ++I)
        {
            Press(EKeys::Gamepad_DPad_Down);
            Press(EKeys::Gamepad_DPad_Right);
        }
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Expect(V.ExhaustedSlowdownPercent == 20.f,TEXT("stamina page adjusts the exhaustion slowdown"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Expect(V.bInvertGamepadY && !V.bInvertMouseY,TEXT("controller inversion is independent"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Left);
        Press(EKeys::Gamepad_RightShoulder);
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_DPad_Left);
        auto ParrySettings = [&]()
        {
            return V.ParryTurnDegrees==25.f && FMath::IsNearlyEqual(V.ParryCooldown,.65f,1.e-6f) &&
                V.ParryWindow==.18f && V.ParryHoldDrain==31.f && V.CounterWindow==.60f && Hero->ParryCost()==11.f;
        };
        Expect(ParrySettings(),TEXT("turn and cooldown adjust independently of active parry and counter windows"));
        Press(EKeys::Gamepad_RightShoulder);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Left);
        Expect(FMath::IsNearlyEqual(V.DetectTime,.55f,1.e-6f) && FMath::IsNearlyEqual(V.SearchDetectTime,.20f,1.e-6f),
            TEXT("first sight timing can be adjusted independently for patrol and search"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Down);
        for (int32 I = 0; I < 10; ++I) Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        for (int32 I = 0; I < 3; ++I)
        {
            Press(EKeys::Gamepad_DPad_Down);
            Press(EKeys::Gamepad_DPad_Right);
        }
        auto StepAndChase = [&]()
        {
            return V.ApproachDistance == 80.f && FMath::IsNearlyEqual(V.ChaseCallInterval,1.3f,1.e-6f) &&
                FMath::IsNearlyEqual(V.ChaseReaction,.35f,1.e-6f);
        };
        Expect(StepAndChase(),TEXT("step-in and chase settings respond to controller input"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Expect(V.TakedownDamage==101.f,TEXT("takedown damage adjusts in single hit points"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Left);
        Expect(V.LadderHearingDistance==575.f && V.HearingDistance==400.f,
            TEXT("ladder hearing adjusts separately from footsteps"));
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Expect(V.CombatTurnRate==610.f && V.SightAngle==Defaults.SightAngle,
            TEXT("combat turn speed changes without widening the guard's view"));
        Press(EKeys::Gamepad_RightShoulder);
        for (int32 I = 0; I < 4; ++I) Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_DPad_Right);
        Press(EKeys::Gamepad_RightShoulder);
        Press(EKeys::Gamepad_RightShoulder);
        for (int32 I = 0; I < 5; ++I)
        {
            if (I) Press(EKeys::Gamepad_DPad_Down);
            Press(EKeys::Gamepad_DPad_Right);
        }
        auto PriestSettings = [&]()
        {
            return V.Enemies[4].Health==Defaults.Enemies[4].Health+5 &&
                V.Enemies[4].PursuitSpeed==Defaults.Enemies[4].PursuitSpeed+5 &&
                V.PriestHealRate==Defaults.PriestHealRate+.5f && V.PriestHealRange==Defaults.PriestHealRange+25 &&
                V.PriestAidRange==Defaults.PriestAidRange+25;
        };
        Expect(PriestSettings(),TEXT("priest health, movement and healing respond to controller input"));
        Press(EKeys::Gamepad_RightShoulder);
        for (int32 I = 0; I < UE_ARRAY_COUNT(VisionRows); ++I)
        {
            if (I) Press(EKeys::Gamepad_DPad_Down);
            Press(EKeys::Gamepad_DPad_Right);
        }
        Expect(VisionMatches(Defaults,true),TEXT("all four cones adjust range, angle and detection multiplier independently"));
        Press(EKeys::Gamepad_LeftShoulder);
        Press(EKeys::Gamepad_FaceButton_Left);
        Press(EKeys::Gamepad_LeftShoulder);
        Press(EKeys::Gamepad_LeftShoulder);
        Press(EKeys::Q); // Previous page remains available inside tuning.
        for (int32 I = 0; I < 4; ++I) Press(EKeys::Gamepad_LeftShoulder);
        Press(EKeys::Gamepad_DPad_Up);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        Expect(!OrcenTuning().bInvincible && OrcenTuning().PlayerHealth == 100.f,TEXT("restore defaults"));
        Expect(V.bDebugOverlays && !V.bHitboxes && !V.bVisionCones,TEXT("restore default overlay settings"));
        Expect(V.RollStaminaCost == 25.f && Hero->RollCost() == 25.f,TEXT("reset restores default roll cost"));
        Expect(V.ExhaustedSlowdownPercent == 15.f,TEXT("reset restores the default exhaustion slowdown"));
        Expect(V.InvulnEnd == .36f,TEXT("reset restores the extended roll protection window"));
        Expect(V.ParryTurnDegrees==30.f && V.ParryCooldown==.60f && V.ParryHoldDrain==30.f && Hero->ParryCost()==10.f,
            TEXT("reset restores parry turn, cooldown and cost"));
        Expect(V.ClimbHeight == 160.f && V.ClimbDuration == .75f,TEXT("reset restores climb settings"));
        Expect(V.TakedownDamage==100.f,TEXT("reset restores default takedown damage"));
        Expect(V.LadderHearingDistance==600.f,TEXT("reset restores ladder hearing"));
        Expect(V.CombatTurnRate==600.f,TEXT("reset restores the default combat turn speed"));
        Expect(V.DetectTime == .50f && V.SearchDetectTime == .25f,TEXT("reset restores both detection times"));
        Expect(VisionMatches(Defaults,false),TEXT("reset restores all four vision cones"));
        Expect(V.ApproachDistance == 75.f && V.ChaseCallInterval == 1.25f && V.ChaseReaction == .3f,
            TEXT("step-in distance, call interval and reaction pause reset"));
        Expect(OrcenTuning().SearchTime == 18.f && OrcenTuning().SearchRadius == 1000.f,TEXT("reset guard search duration and radius"));
        Expect(DefaultVerticalLook(),TEXT("reset camera limits, sensitivity and inversion"));
        FString Saved;
        FFileHelper::LoadFileToString(Saved,*TestFile);
        Expect(Saved.Contains(TEXT("Search_radius___cm=1050")),TEXT("solo radius retains the legacy preset key"));
        Expect(Saved.Contains(TEXT("Invulnerable_until___s=")),TEXT("roll fade uses existing invulnerability preset key"));
        Expect(Saved.Contains(TEXT("Sight_range___cm=1500")) && Saved.Contains(TEXT("Sight_cone___deg=140")),
            TEXT("standard cone tuning saves with its original preset keys"));
        FFileHelper::SaveStringToFile(TEXT("Search_radius___cm=800\nInvulnerable_until___s=0.28\nTime_to_spot___s=0.60\n")
            TEXT("Sight_range___cm=1300\nSight_cone___deg=125\n"),*TestFile);
        Press(EKeys::Gamepad_FaceButton_Top);
        Expect(V.SearchRadius == 800.f,TEXT("older search presets retain the saved distance as the solo radius"));
        Expect(V.bDebugOverlays,TEXT("legacy presets keep debug shortcuts available"));
        Expect(V.TakedownDamage==100.f,TEXT("older presets keep default takedown damage"));
        Expect(V.LadderHearingDistance==600.f,TEXT("older presets keep default ladder hearing"));
        Expect(V.CombatTurnRate==600.f,TEXT("older presets keep the default combat turn speed"));
        Expect(V.PriestHealRate==Defaults.PriestHealRate && V.PriestAidRange==Defaults.PriestAidRange,
            TEXT("older presets preserve default healing and aid distance"));
        Expect(V.InvulnEnd == .28f,TEXT("legacy roll timing remains the beginning of the fade"));
        Expect(V.DetectTime == .60f && V.SearchDetectTime == .25f,
            TEXT("older presets retain their patrol detection time"));
        FOrcenTuning LegacyVision = Defaults;
        LegacyVision.SightDistance = 1300.f;
        LegacyVision.SightAngle = 125.f;
        Expect(VisionMatches(LegacyVision,false),TEXT("old sight keys load into the standard cone and keep new vision defaults"));
        FFileHelper::SaveStringToFile(TEXT("Time_to_spot___s=0\nSearch_detection___s=1.0\nStandard_detection___x=0\n")
            TEXT("Long_detection___x=-1\nPeripheral_detection___x=99\nClose_detection___x=0\n"),*TestFile);
        Press(EKeys::Gamepad_FaceButton_Top);
        Expect(V.DetectTime == .10f && V.SearchDetectTime == .05f,
            TEXT("loaded timings cannot bypass detection or slow searches below patrol speed"));
        Expect(V.SightRate == .05f && V.LongSightRate == .05f && V.PeripheralSightRate == 4.f && V.CloseSightRate == .05f,
            TEXT("preset vision rates are clamped to positive bounded multipliers"));
        FFileHelper::SaveStringToFile(Saved,*TestFile);
        Press(EKeys::Gamepad_FaceButton_Top);
        Expect(Files(TEXT("*.jsonl")).Num() == Existing.Num()+3,TEXT("Y in menu loads without recording"));
        Expect(OrcenTuning().bInvincible && OrcenTuning().PlayerHealth == 105.f,TEXT("load saved preset"));
        Expect(!V.bDebugOverlays && V.bHitboxes && V.bVisionCones,TEXT("preset restores hidden layers and selections"));
        Expect(StepAndChase(),TEXT("step-in distance, call interval and reaction pause reload"));
        Expect(V.TakedownDamage==101.f,TEXT("takedown damage reloads from a preset"));
        Expect(V.LadderHearingDistance==575.f && V.HearingDistance==400.f,
            TEXT("ladder hearing reloads independently from a preset"));
        Expect(V.CombatTurnRate==610.f,TEXT("combat turn speed reloads from a preset"));
        Expect(PriestSettings(),TEXT("priest tuning reloads from a preset"));
        Expect(ParrySettings(),TEXT("parry turn and cooldown reload from a preset"));
        Expect(V.RollStaminaCost == 30.f && Hero->RollCost() == 30.f,TEXT("reload custom roll cost"));
        Expect(V.ClimbHeight == 165.f && FMath::IsNearlyEqual(V.ClimbDuration,.70f,1.e-6f),
            TEXT("custom climb settings reload"));
        Expect(FMath::IsNearlyEqual(V.InvulnEnd,.32f,1.e-6f),TEXT("reload custom roll protection timing"));
        Expect(V.bInvertGamepadY && V.bInvertMouseY && V.CameraSensitivity == 1.2f &&
            FMath::IsNearlyEqual(V.VerticalSensitivity,Defaults.VerticalSensitivity+.05f) &&
            V.LookUpLimit == Defaults.LookUpLimit+5.f && V.LookDownLimit == Defaults.LookDownLimit-5.f,
            TEXT("both inversion switches, vertical sensitivity and limits reload"));
        Expect(V.SearchTime == Defaults.SearchTime+5.f && V.SearchRadius == Defaults.SearchRadius+50.f,
            TEXT("guard search duration and radius reload"));
        Expect(FMath::IsNearlyEqual(V.DetectTime,.55f,1.e-6f) && FMath::IsNearlyEqual(V.SearchDetectTime,.20f,1.e-6f),
            TEXT("patrol and search detection times reload independently"));
        Expect(VisionMatches(Defaults,true),TEXT("all four vision cones reload from a saved preset"));
        Expect(V.MaxStamina == Defaults.MaxStamina+5 && V.SprintDrain == Defaults.SprintDrain+1 &&
            V.StaminaRecovery == Defaults.StaminaRecovery+1 && V.SprintRestartPercent == Defaults.SprintRestartPercent+5 &&
            V.Enemies[0].PursuitSpeed == Defaults.Enemies[0].PursuitSpeed+5,TEXT("stamina and pursuit settings reload"));
        Expect(V.ExhaustedSlowdownPercent == 20.f,TEXT("custom exhaustion slowdown reloads"));
        Expect(V.SprintSpeed == Defaults.SprintSpeed+20 && V.CrouchSprintSpeed == Defaults.CrouchSprintSpeed+10 &&
            FMath::IsNearlyEqual(V.TakedownDuration,Defaults.TakedownDuration+.05f) && V.AlertRadius == Defaults.AlertRadius+50,
            TEXT("both sprint speeds, takedown duration and alarm radius persist"));
        Press(EKeys::Gamepad_FaceButton_Right);
        Expect(!UGameplayStatics::IsGamePaused(Game) && !HUD->IsMenuOpen() && !PC->bGamepadHints &&
            !PC->IsInputKeyDown(EKeys::W) && Hero->Action == EOrcenAction::Idle,TEXT("resume without held keys or attack"));
        Press(EKeys::Gamepad_DPad_Up);
        Expect(!V.ShowHitboxes() && !V.ShowVisionCones(),TEXT("D-pad Up stops navigating when the menu closes"));
        Press(EKeys::F3);
        Expect(V.ShowHitboxes() && V.ShowVisionCones(),TEXT("F3 restores both chosen overlays"));
        Press(EKeys::F3);
        Previous = Hero;
        bRestarted = true;
        Press(EKeys::F2);
        Press(EKeys::Gamepad_DPad_Down);
        Press(EKeys::Gamepad_FaceButton_Bottom);
        return;
    }
    Expect(!OrcenTuning().bDebugOverlays && OrcenTuning().bHitboxes && OrcenTuning().bVisionCones,
        TEXT("restart preserves the hidden overlay selection"));
    Expect(Hero && Previous.Get() != Hero && Hero->HP == 105.f && Hero->Stamina == 105.f &&
        Hero->RollCost() == 30.f && Hero->RollDeniedTime == 0.f && !UGameplayStatics::IsGamePaused(Game)
        && FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(Game),.9f),TEXT("retry preserves tuning and resets pawn"));
    UE_LOG(LogTemp,Display,TEXT("ORCEN_MENU_TEST %s"),Failures ? TEXT("FAILED") : TEXT("PASS"));
    FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}
#endif
