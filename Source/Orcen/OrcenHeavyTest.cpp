#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace OrcenTrial
{
    void Watch(UWorld* World, FVector Focus, bool Wide);
}

// Capture 121553 at 51.968 s and 97.175 s. Recreate the two missed swings
// from recovery, once with the heavy on the plinth and once with the last
// sighting on it. Repeat on the opposite corner of the other gate shrine.
void AOrcenFighter::RunHeavyTest()
{
    struct FIncident
    {
        FVector Guard, Seen, Hidden;
        double Yaw;
        float Recovery;
    };
    static const FIncident Incidents[] = {
        {{-1955.744,688.512,118.360}, {-2122.273,597.551,98.150}, {-1878.299,408.793,98.150}, -164.16, 1.089f},
        {{-1915.710,700.666,98.338}, {-2068.499,630.443,118.376}, {-1897.555,375.740,98.327}, -138.59, 1.052f}
    };
    static int32 Frame = 0, Trial = 0, Failures = 0;
    static float Started = -1.f;
    static bool bFinished = false;
    if (++Frame < 4) return;
    UWorld* World = GetWorld();
    AOrcenFighter* Heavy = nullptr;
    for (TActorIterator<AOrcenFighter> It(World); It; ++It)
    {
        if (It->GuardId == 3) Heavy = *It;
        else if (Frame == 4 && *It != this) It->Destroy();
    }
    if (!Heavy || !Heavy->IsAlive())
    {
        UE_LOG(LogTemp,Error,TEXT("ORCEN_HEAVY_TEST FAIL missing heavy"));
        FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    const float Time = World->GetTimeSeconds();
    const FIncident& Scene = Incidents[Trial % 2];
    auto Place = [](FVector P)
    {
        return Trial < 2 ? P : FVector(-3900. - P.X, 140. - P.Y, P.Z);
    };
    const FVector Report = Place(Scene.Seen);
    if (Started < 0.f)
    {
        Started = Time;
        bFinished = false;
        Heavy->LeaveSearch();
        Heavy->ConsumeMovementInputVector();
        Heavy->GetCharacterMovement()->StopMovementImmediately();
        Heavy->SetActorLocationAndRotation(Place(Scene.Guard), FRotator(0,Scene.Yaw + (Trial < 2 ? 0. : 180.),0));
        Heavy->SetAction(EOrcenAction::Recovery, Scene.Recovery);
        // Establish a real sighting, then put the player behind the shrine
        // at the captured hiding spot. All approach movement is normal AI.
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocation(Report);
        Heavy->UpdateEnemy(OrcenTuning().DetectTime, this);
        SetActorLocation(Place(Scene.Hidden));
        if (!Heavy->bHasContact || !Heavy->LastSeenLocation().Equals(Report,.01) || Heavy->HasSight(this))
        {
            ++Failures;
            UE_LOG(LogTemp,Error,TEXT("ORCEN_HEAVY_TEST FAIL trial %d must see report then lose player behind shrine"),Trial+1);
        }
        if (Trial % 2 == 0)
        {
            OrcenTrial::Watch(World,Place({-1970,570,90}),false);
            if (auto* Lens = Cast<ACameraActor>(World->GetFirstPlayerController()->GetViewTarget()))
                Lens->GetCameraComponent()->SetFieldOfView(28.f);
        }
        return;
    }
    const float TrialTime = Time - Started;
    if (!bFinished && (Heavy->bFanningOut || Heavy->bHasContact || TrialTime >= 3.5f))
    {
        bFinished = true;
        const FVector Pos = Heavy->GetActorLocation();
        const double Gap = FVector::Dist2D(Pos,Report);
        UE_LOG(LogTemp,Display,TEXT("Heavy trial %d t=%.3f after recovery=%.3f pos=%s report=%s remaining=%.1f cm"),
            Trial+1,Time,TrialTime-Scene.Recovery,*Pos.ToString(),*Report.ToString(),Gap);
        if (!Heavy->IsSearchLeader() || !Heavy->bInspecting || !Heavy->bFanningOut || Heavy->bHasContact ||
            !Heavy->LastSeenLocation().Equals(Report,.01) || Gap > 30.01 || TrialTime < Scene.Recovery - .05f)
        {
            ++Failures;
            UE_LOG(LogTemp,Error,TEXT("ORCEN_HEAVY_TEST FAIL trial %d must round the plinth and inspect the unchanged report"),Trial+1);
        }
    }
    if (TrialTime < 3.5f) return;
    Started = -1.f;
    if (++Trial < 4) return;
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
    if (!IFileManager::Get().MakeDirectory(*Dir,true) || !OrcenRecorder::Save(World,Dir/TEXT("Heavy")))
    {
        ++Failures;
        UE_LOG(LogTemp,Error,TEXT("ORCEN_HEAVY_TEST FAIL diagnostic capture"));
    }
    UE_LOG(LogTemp,Display,TEXT("ORCEN_HEAVY_TEST %s (%d failures)"), Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
}

// Pressure against the stone leaves the player in sight but blocks a straight
// step. The player must be reachable without having to move away from cover.
void AOrcenFighter::RunCornerTest()
{
    struct FScene
    {
        int32 GuardId;
        FVector Guard, Player;
        const TCHAR* Label;
        float Recovery = 0.f;
    };
    static const FScene Cases[] = {
        // Capture 123207, encounter 3 at 18.2993 s. The first strike is
        // ending and the player has stopped outside the acolyte's reach.
        {5, {-731.183,-673.369,98.15}, {-875.14,-564.878,98.15}, TEXT("blocked acolyte follow-up")},
        {1, {605,363.898,98.15}, {443.898,403,98.15}, TEXT("sentry at pier")},
        {2, {591,363.898,98.15}, {443.898,403,98.15}, TEXT("acolyte at pier")},
        {3, {713,363.898,98.15}, {443.898,411,98.15}, TEXT("heavy at pier")},
        {3, {-1872.896,471.272,117.18}, {-2068.102,488,117.83}, TEXT("raised shrine corners")},
        {3, {1400,385.898,98.15}, {1400,614.102,98.15}, TEXT("opposite sides of tomb")},
        // Capture 123207, encounter 2 at 36.91 s. Isolate the heavy after its
        // missed swing so the acolyte's finishing blow cannot end the chase.
        {3, {-1701.34,-795.764,98.15}, {-1426.445,-836.542,98.15}, TEXT("reliquary after miss"), .749f}
    };
    static int32 Frame = 0, Trial = 0, Failures = 0;
    static float Started = -1.f, Impact = -1.f;
    static bool bValidContact = false, bRecovered = false;
    if (++Frame < 4) return;
    UWorld* World = GetWorld();
    const FScene& Scene = Cases[Trial];
    AOrcenFighter* Guard = nullptr;
    for (TActorIterator<AOrcenFighter> It(World); It; ++It)
    {
        if (It->GuardId == Scene.GuardId) Guard = *It;
        else if (Frame == 4 && It->GuardId > 3) It->Destroy();
        else if (Frame == 4 && It->Kind)
        {
            It->SetActorTickEnabled(false);
            It->SetActorLocation(FVector(1650,It->GuardId * 300.,98));
        }
    }
    if (!Guard || !Guard->IsAlive())
    {
        UE_LOG(LogTemp,Error,TEXT("ORCEN_CORNER_TEST FAIL missing guard"));
        FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }
    const float Time = World->GetTimeSeconds();
    if (Started < 0.f)
    {
        Started = Time;
        Impact = -1.f;
        bRecovered = Scene.GuardId != 5;
        auto Place = [](AOrcenFighter* Actor, FVector Point, FRotator Facing)
        {
            Actor->ConsumeMovementInputVector();
            Actor->GetCharacterMovement()->StopMovementImmediately();
            Actor->SetActorLocationAndRotation(Point,Facing);
            Actor->SetAction(EOrcenAction::Idle);
        };
        Guard->LeaveSearch();
        Guard->SetActorTickEnabled(true);
        Place(this,Scene.Player,(Scene.Guard-Scene.Player).Rotation());
        Place(Guard,Scene.Guard,(Scene.Player-Scene.Guard).Rotation());
        HP = MaxHP;
        if (Scene.GuardId == 5)
        {
            Guard->SetActorRotation(FRotator(0,135.6,0));
            Guard->Swing = OrcenTuning();
            Guard->SetAction(EOrcenAction::Strike,.10f);
            Guard->Elapsed = .079f;
        }
        if (Scene.Recovery > 0.f)
        {
            Guard->SetActorRotation(FRotator(0,-11.36,0));
            Guard->SetAction(EOrcenAction::Recovery,Scene.Recovery);
        }
        bValidContact = Guard->HasSight(this) && !OrcenRoutes::Clear(World,Scene.Guard,Scene.Player)
            && FVector::Dist2D(Scene.Guard,Scene.Player) > Guard->Reach();
        Guard->UpdateEnemy(.7f,this);
        bValidContact &= Guard->bHasContact;
        const FVector Focus = (Scene.Guard+Scene.Player)*.5;
        OrcenTrial::Watch(World,Focus,false);
        if (auto* Lens = Cast<ACameraActor>(World->GetFirstPlayerController()->GetViewTarget()))
        {
            const FVector Offset(0,-400,1800);
            Lens->SetActorLocationAndRotation(Focus+Offset,(-Offset).Rotation());
            Lens->GetCameraComponent()->SetFieldOfView(22.f);
        }
        return;
    }
    const float Seconds = Time - Started;
    if (Impact < 0.f)
    {
        if (!bRecovered && Guard->Action != EOrcenAction::Strike)
        {
            bRecovered = Guard->Action == EOrcenAction::Recovery;
            bValidContact &= bRecovered && !Guard->bFollowup;
        }
        bValidContact &= FVector::Dist2D(GetActorLocation(),Scene.Player) < 2.;
        if (HP < MaxHP)
        {
            Impact = Seconds;
            bValidContact &= Guard->HasMeleePath(this) && Guard->HasSight(this)
                && FVector::Dist2D(Guard->GetActorLocation(),GetActorLocation()) <= Guard->Reach() + 1.;
        }
    }
    if (Seconds < 3.f) return;
    UE_LOG(LogTemp,Display,TEXT("Corner trial %s stationary impact %.3f s"),Scene.Label,Impact);
    if (!bValidContact || !bRecovered || Impact < 0.f)
    {
        ++Failures;
        UE_LOG(LogTemp,Error,TEXT("ORCEN_CORNER_TEST FAIL %s stationary player at %s, guard at %s"),
            Scene.Label,*GetActorLocation().ToString(),*Guard->GetActorLocation().ToString());
    }
    if (Scene.GuardId != 3) Guard->Destroy();
    Started = -1.f;
    if (++Trial < UE_ARRAY_COUNT(Cases)) return;
    UE_LOG(LogTemp,Display,TEXT("ORCEN_CORNER_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
}
#endif
