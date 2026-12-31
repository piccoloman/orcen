#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

// Stage only the player at the chapel rail. The live witness reports the
// takedown, while the guard-only fixture tests the heavy's body discovery.
void AOrcenFighter::RunCasterTest()
{
    using namespace OrcenGallery;
    enum class EStep { Stage, Crouch, Vault, Walk, Attack, Wait };
    static EStep Step = EStep::Stage;
    static bool bVaulted = false, bFell = false, bHeld = false;
    static double PatrolTravel = 0.;
    static const bool bGuardFixture = FParse::Param(FCommandLine::Get(),TEXT("OrcenDemoRoster"));
    UWorld* World = GetWorld();
    const double Now = World->GetTimeSeconds();
    if (Now < .2) return;
    const FVector Pos = GetActorLocation();
    auto Finish = [&](bool Passed, const TCHAR* Reason)
    {
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
        const bool Saved = IFileManager::Get().MakeDirectory(*Dir,true) &&
            OrcenRecorder::Save(World,Dir/TEXT("Caster"));
        const bool Ok = Passed && Saved;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CASTER_TEST %s %.3fs %s, player %s, capture %d"),
            Ok ? TEXT("PASS") : TEXT("FAIL"),Now,Reason,*Pos.ToString(),Saved);
        FPlatformMisc::RequestExitWithStatus(false,Ok ? 0 : 1);
    };
    AOrcenFighter* Caster = nullptr;
    AOrcenFighter* Heavy = nullptr;
    AOrcenFighter* Witness = nullptr;
    AOrcenFighter* Cleric = nullptr;
    int32 Count = 0;
    bool bGuardAware = false;
    for (TActorIterator<AOrcenFighter> It(World); It; ++It)
    {
        if (It->Bystander == EOrcenBystander::Witness && It->IsAlive()) Witness = *It;
        if (!It->IsGuard()) continue;
        ++Count;
        if (It->GuardId == 4) Caster = *It;
        if (It->GuardId == 3) Heavy = *It;
        if (It->IsPriest() && It->IsAlive()) Cleric = *It;
        bGuardAware |= It->bHasContact || It->bRecognizedPlayer || It->bAlerted;
    }
    if (!Caster || !Heavy || Count != 7 || !OrcenTuning().bEnableAI || !Heavy->IsActorTickEnabled())
        return Finish(false,TEXT("expected the full live encounter"));
    if (!bGuardFixture && (!Witness || !Witness->IsActorTickEnabled()))
        return Finish(false,TEXT("expected a live witness"));
    if (bGuardAware && (bGuardFixture || Caster->IsAlive()))
        return Finish(false,TEXT("a guard was alerted before the expected discovery"));
    if (Now > 24.) return Finish(false,TEXT("route or discovery timed out"));
    PatrolTravel = FMath::Max(PatrolTravel,FVector::Dist2D(Heavy->Home,Heavy->GetActorLocation()));
    auto* PC = CastChecked<APlayerController>(GetController());
    auto Tap = [PC](FKey Key)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
    };
    if (Step == EStep::Stage)
    {
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocationAndRotation({InnerX+79.,0.,DeckZ+GalleryStandOffset},FRotator(0,180,0));
        PC->SetControlRotation(FRotator(-25,180,0));
        Tap(EKeys::Gamepad_FaceButton_Left);
        Step = EStep::Crouch;
        return;
    }
    if (Step == EStep::Crouch)
    {
        if (!bCrouchedStance) return;
        if (AvailableTraversal()!=EOrcenTraversal::Vault) return Finish(false,TEXT("no vault at chapel rail"));
        UE_LOG(LogTemp,Display,TEXT("Caster vault %.3fs from %s"),Now,*Pos.ToString());
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        Step = EStep::Vault;
        return;
    }
    const FVector Body = Caster->GetActorLocation();
    if ((Caster->IsAlive() || bGuardFixture) && (!bCrouchedStance || Pos.X <= Body.X))
        return Finish(false,TEXT("stood up or passed the caster"));
    if (Caster->IsAlive() && (Caster->bSearching || Heavy->bSearching))
        return Finish(false,TEXT("vault or approach drew attention"));
    if (Step == EStep::Vault)
    {
        bVaulted |= IsClimbing() && ClimbPath.Mode==EOrcenTraversal::Vault;
        bFell |= IsAirborne();
        if (!bFell || IsAirborne()) return;
        UE_LOG(LogTemp,Display,TEXT("Caster landing %.3fs at %s, rear gap %.1f cm"),Now,*Pos.ToString(),Pos.X-Body.X);
        if (!bVaulted || FMath::Abs(Pos.Z-GalleryStandOffset)>3. || GetActorForwardVector().X>-.99)
            return Finish(false,TEXT("expected a real vault landing facing west"));
        Step = EStep::Walk;
    }
    if (Step == EStep::Walk)
    {
        const bool Ready = GetStealthTarget()==Caster;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,Ready ? 0.f : 1.f,1));
        if (!Ready) return;
        UE_LOG(LogTemp,Display,TEXT("Caster RB %.3fs at %s, rear gap %.1f cm"),Now,*Pos.ToString(),Pos.X-Body.X);
        Tap(EKeys::Gamepad_RightShoulder);
        Step = EStep::Attack;
        return;
    }
    if (Step == EStep::Attack)
    {
        bHeld |= Caster->IsHeld() && Action==EOrcenAction::Stealth;
        if (Caster->IsAlive()) return;
        if (!bHeld) return Finish(false,TEXT("caster died without the paired takedown"));
        UE_LOG(LogTemp,Display,TEXT("Caster down %.3fs at %s"),Now,*Body.ToString());
        Step = EStep::Wait;
    }
    if (!bGuardFixture)
    {
        const FVector Report = Witness->LastSeenLocation();
        const bool bPriestHeardWitness = Cleric && Cleric->ReportSourceId() == Witness->GuardId &&
            !Cleric->bHasContact && !Cleric->bRecognizedPlayer && Cleric->LastSeenLocation().Equals(Report,1.);
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        {
            if (!It->IsGuard() || It->IsPriest() || !It->IsAlive() || !It->SearchPartyId() ||
                It->bHasContact || It->bRecognizedPlayer || !It->LastSeenLocation().Equals(Report,1.)) continue;
            const bool bRelayed = bPriestHeardWitness && It->ReportSourceId() == Cleric->GuardId;
            if (!bRelayed && It->ReportSourceId() != Witness->GuardId) continue;
            if (bRelayed)
            {
                UE_LOG(LogTemp,Display,TEXT("Caster witness #%d reported %s through priest #%d to guard #%d"),
                    Witness->GuardId,*Report.ToString(),Cleric->GuardId,It->GuardId);
            }
            else
            {
                UE_LOG(LogTemp,Display,TEXT("Caster witness #%d reported %s directly to guard #%d"),
                    Witness->GuardId,*Report.ToString(),It->GuardId);
            }
            return Finish(true,TEXT("quiet crouched vault and rear kill, witness reports the player to a guard"));
        }
        return;
    }
    if (!Heavy->InvestigatedBodies.Contains(Caster)) return;
    const FVector Watcher = Heavy->GetActorLocation(), Delta = Body-Watcher;
    const auto& T = OrcenTuning();
    const bool InView = Delta.Size2D()<=T.SightDistance &&
        Heavy->GetActorForwardVector().Dot(Delta.GetSafeNormal2D())>=FMath::Cos(FMath::DegreesToRadians(T.SightAngle*.5));
    const bool Clear = !World->LineTraceTestByChannel(Watcher+FVector(0,0,50),Body-FVector(0,0,70),
        ECC_Visibility,OrcenCoverage::SightQuery(World));
    UE_LOG(LogTemp,Display,TEXT("Caster discovery %.3fs heavy %s, gap %.1f cm, view %d clear %d"),
        Now,*Watcher.ToString(),Delta.Size2D(),InView,Clear);
    if (!InView || !Clear || PatrolTravel<300. || !Heavy->IsBodySearch() ||
        !Heavy->IsSearchLeader() || !Heavy->LastKnown.Equals(Body,1.))
        return Finish(false,TEXT("expected a clear direct sighting on the return patrol"));
    Finish(true,TEXT("crouched vault and rear kill, patrol investigates the fallen caster"));
}
#endif
