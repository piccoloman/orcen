#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"

namespace OrcenTrial
{
    void Watch(UWorld* World, FVector Focus, bool Wide);
}

// Play from the normal west gate, using only controller events. Leave the
// entire roster, their patrols, the player and the dead sentry in the world.
void AOrcenFighter::RunOpeningTest()
{
    static int32 Frame = 0, Failures = 0, Incident = 0, Members = 0;
    static float Press = -1.f, Killed = -1.f, Released = -1.f, Hidden = -1.f;
    static float Found = -1.f, Arrived = -1.f;
    static bool bUnseen = true, bShared = true, bCorner = false;
    const float Time = GetWorld()->GetTimeSeconds();
    const FVector Pos = GetActorLocation();
    if (!Frame && IsAirborne() && Time < .25f) return;
    if (++Frame < 4) return;
    auto Check = [](bool Good, const TCHAR* What)
    {
        if (!Good) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_OPENING_TEST %s %s"),Good ? TEXT("ok") : TEXT("FAIL"),What);
    };
    auto Finish = [&]()
    {
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
        Check(IFileManager::Get().MakeDirectory(*Dir,true) && OrcenRecorder::Save(GetWorld(),Dir/TEXT("OPENING")),
            TEXT("diagnostic capture saved"));
        UE_LOG(LogTemp,Display,TEXT("Opening RB %.2fs, impact %.2fs, released %.2fs, shrine %.2fs, body found %.2fs, arrival %.2fs, %d guards"),
            Press,Killed,Released,Hidden,Found,Arrived,Members);
        UE_LOG(LogTemp,Display,TEXT("ORCEN_OPENING_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    AOrcenFighter* G[8] = {};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->IsGuard() && It->GuardId > 0 && It->GuardId <= 7) G[It->GuardId] = *It;
    for (int32 I = 1; I <= 7; ++I)
        if (!G[I] || (I != 1 && !G[I]->IsAlive()) || !G[I]->IsActorTickEnabled())
        {
            Check(false,TEXT("full encounter present and ticking"));
            Finish();
            return;
        }
    auto* Sentry = G[1];
    auto* Patrol = G[2];
    const FVector Body = Sentry->GetActorLocation();
    const auto& T = OrcenTuning();
    auto* PC = CastChecked<APlayerController>(GetController());
    auto Send = [PC](FKey Key, EInputEvent Event, float Value)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Value,1));
    };
    if (Frame == 4)
    {
        Check(T.bEnableAI && FVector::Dist2D(Pos,{-1800,0,98}) < 1. &&
            Sentry->IsAlive() && FVector::Dist2D(Body,{-950,0,98}) < 1. && Sentry->GetActorForwardVector().X > .99,
            TEXT("ordinary west gate start behind the first sentry"));
        const FVector ToGate = Pos-Patrol->GetActorLocation();
        Check(OrcenVision::Evaluate(Patrol->GetActorForwardVector(),ToGate,T).Rate <= 0.f || !Patrol->HasSight(this),
            TEXT("the south patrol cannot see the idle player at the west gate"));
        OrcenTrial::Watch(GetWorld(),FVector(-980,0,80),true);
        Send(EKeys::Gamepad_FaceButton_Left, IE_Pressed,1.f);
        Send(EKeys::Gamepad_FaceButton_Right, IE_Pressed,1.f);
    }
    if (Frame == 5) Send(EKeys::Gamepad_FaceButton_Left, IE_Released,0.f);
    if (Press < 0.f && GetStealthTarget() == Sentry)
    {
        Press = Time;
        Check(bSprinting && bCrouchedStance,TEXT("holding B reaches the first sentry in a crouched sprint"));
        Send(EKeys::Gamepad_FaceButton_Right,IE_Released,0.f);
        Send(EKeys::Gamepad_RightShoulder,IE_Pressed,1.f);
    }
    else if (Press > 0.f && Time > Press && Action == EOrcenAction::Stealth && PC->IsInputKeyDown(EKeys::Gamepad_RightShoulder))
        Send(EKeys::Gamepad_RightShoulder,IE_Released,0.f);
    if (Killed < 0.f && !Sentry->IsAlive())
    {
        Killed = Time;
        Check(Press > 0.f && Time-Press > .75f && Action == EOrcenAction::Stealth && bCrouchedStance && bUnseen,
            TEXT("rear knife kill completes without an eyewitness"));
    }
    if (Killed > 0.f && Released < 0.f && Action == EOrcenAction::Idle)
    {
        Released = Time;
        Send(EKeys::Gamepad_FaceButton_Right,IE_Pressed,1.f);
    }
    // Retreat along the aisle, then turn behind the south-west shrine.
    if (Released > 0.f && Pos.X < -2160.) bCorner = true;
    // Stop behind its centre. The sneaking head leans past the capsule axis.
    if (bCorner && Hidden < 0.f && Pos.Y < -425.)
    {
        Hidden = Time;
        Send(EKeys::Gamepad_FaceButton_Right,IE_Released,0.f);
    }
    Send(EKeys::Gamepad_LeftY,IE_Axis, Press < 0.f ? 1.f : Released > 0.f && !bCorner ? -1.f : 0.f);
    Send(EKeys::Gamepad_LeftX,IE_Axis, bCorner && Hidden < 0.f ? -1.f : 0.f);
    for (int32 I = 2; I <= 7; ++I)
        bUnseen &= !G[I]->bAlerted && !G[I]->bHasContact && !G[I]->bRecognizedPlayer;
    if (Time > 18.f || !bUnseen || (Time > 5.f && Released < 0.f))
    {
        UE_LOG(LogTemp,Display,TEXT("Opening stopped %.2fs, player %s, patrol %s"),Time,*Pos.ToString(),*Patrol->GetActorLocation().ToString());
        Check(false,TEXT("player stays hidden through patrol arrival and inspection"));
        Finish();
        return;
    }
    if (Found < 0.f && Patrol->IsBodySearch())
    {
        Found = Time;
        Incident = Patrol->SearchPartyId();
        const FVector Guard = Patrol->GetActorLocation();
        const FVector Delta = Body - Guard;
        const bool InView = OrcenVision::Evaluate(Patrol->GetActorForwardVector(),Delta,T).Rate > 0.f;
        const bool Clear = !GetWorld()->LineTraceTestByChannel(Guard + FVector(0,0,50),Body - FVector(0,0,70),
            ECC_Visibility,OrcenCoverage::SightQuery(GetWorld()));
        UE_LOG(LogTemp,Display,TEXT("Opening discovery %.2fs, player %s, patrol %s, corpse %.1f cm away"),
            Found,*Pos.ToString(),*Guard.ToString(),Delta.Size());
        Check(Released > 0.f && Time - Released > 2.f && Time - Released < 8.f &&
            FVector::Dist2D(Guard,Patrol->Home) > 300.,TEXT("a moving patrol gives time to leave after recovery"));
        Check(Incident && Patrol->IsSearchLeader() && InView && Clear &&
            Patrol->LastSeenLocation().Equals(Body,1.) && Patrol->InvestigatedBodies.Contains(Sentry),
            TEXT("acolyte sees the fallen chest through an open sightline and reports that position"));
    }
    if (Found < 0.f) return;
    int32 Joined = 0;
    for (int32 I = 2; I <= 6; ++I)
    {
        if (!G[I]->IsBodySearch()) continue;
        ++Joined;
        // A responder can move out of earshot with its own copy of this report.
        bShared &= G[I]->SearchLeader() && G[I]->SearchLeader()->InvestigatedBodies.Contains(Sentry) &&
            FMath::IsNearlyEqual(G[I]->SearchSecondsLeft(),Patrol->SearchSecondsLeft(),.05f) &&
            G[I]->LastSeenLocation().Equals(Body,1.) && G[I]->InvestigatedBodies.Contains(Sentry);
    }
    Members = FMath::Max(Members,Joined);
    if (Arrived < 0.f && Patrol->bFanningOut)
    {
        Arrived = Time;
        Check(Patrol->bInspecting && Patrol->SearchSecondsLeft() > 17.9f &&
            FVector::Dist2D(Patrol->GetActorLocation(),Body) <= 30.1,
            TEXT("patrol physically reaches the body before starting the sweep"));
        Check(Hidden > 0.f && bCrouchedStance && !Patrol->HasSight(this),
            TEXT("player has reached real cover by the inspection"));
    }
    if (Arrived > 0.f && Time - Arrived > 1.5f)
    {
        Check(bShared && Patrol->SearchPartyId() == Incident && Patrol->InvestigatedBodies.Num() == 1 &&
            !Patrol->bInspecting && Patrol->SearchLeg >= 0 && Patrol->SearchCoverageCount() > 0,
            TEXT("one body report leads to an active sweep without duplicate sightings"));
        Finish();
    }
}
#endif
