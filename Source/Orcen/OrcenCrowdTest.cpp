#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace OrcenTrial
{
    void Watch(UWorld* World, FVector Focus, bool Wide);
}

// Stage one witnessed escape in the aisle. From the call onward, all six
// guards use normal AI and movement ticks against the full courtyard.
void AOrcenFighter::RunCrowdTest()
{
    struct FTrack
    {
        FVector Previous, Anchor, LegStart;
        double Travel = 0., Furthest = 0., AnchorYaw = 0.;
        float AnchorTime = 0.f, Stall = 0.f;
        int32 Scans = 0, ScannedLeg = INDEX_NONE, Added = 0;
        int32 ProductiveLegs = 0, Leg = INDEX_NONE, LegStartingCoverage = 0;
        bool bLegCounted = false;
    };
    static FTrack Tracks[7];
    static int32 Frame = 0, Id = 0, Seen = 0, Total = 0, PriestAdded = 0;
    static float Started = -1.f;
    static bool bShared = true, bAllArrived = false;
    if (++Frame < 4) return;
    const float Time = GetWorld()->GetTimeSeconds();
    const FVector Report(0,0,98);
    auto SaveCapture = [this]
    {
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
        return IFileManager::Get().MakeDirectory(*Dir,true) && OrcenRecorder::Save(GetWorld(),Dir/TEXT("CROWD"));
    };
    AOrcenFighter* Guards[7] = {};
    AOrcenFighter* Healer = nullptr;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (It->IsPriest()) Healer = *It;
        else if (It->GuardId >= 1 && It->GuardId <= 6) Guards[It->GuardId] = *It;
    }
    for (int32 I = 1; I <= 6; ++I)
        if (!Guards[I] || !Guards[I]->IsAlive() || !Healer || !Healer->IsAlive() || Time > 36.f)
        {
            UE_LOG(LogTemp,Error,TEXT("ORCEN_CROWD_TEST FAIL incomplete roster or search timeout"));
            SaveCapture();
            FPlatformMisc::RequestExitWithStatus(false,1);
            return;
        }
    AOrcenFighter* Lead = Guards[1];
    if (Frame == 4)
    {
        // This dense formation measures one shared map over a 49 m diameter.
        OrcenTuning().AlertRadius = 5000.f;
        const FVector Positions[] = {Report, {-390,0,98}, {-900,700,98}, {170,-865,98},
            {930,0,98}, {-880,-855,98}, {350,910,98}};
        for (int32 I = 1; I <= 6; ++I)
        {
            auto* Guard = Guards[I];
            Guard->SetActorLocationAndRotation(Positions[I], (Report - Positions[I]).Rotation());
            Guard->GetCharacterMovement()->StopMovementImmediately();
            Guard->ConsumeMovementInputVector();
        }
        SetActorLocation(Report);
        GetCharacterMovement()->Velocity = FVector(450,0,0);
        Lead->UpdateEnemy(.7f,this);
        Id = Lead->SearchPartyId();
        // Behind the west wall, out of sight even at maximum search range.
        SetActorLocation(FVector(-2540,0,98));
        GetCharacterMovement()->StopMovementImmediately();
        OrcenTrial::Watch(GetWorld(),Report,true);
        return;
    }
    if (Lead->bFanningOut)
    {
        const bool bStart = Started < 0.f;
        if (bStart)
        {
            Started = Time;
        }
        int32 Active = 0;
        for (int32 I = 1; I <= 6; ++I) Active += Guards[I]->bFanningOut ? 1 : 0;
        bAllArrived |= Active == 6;
        Total = Lead->SearchCellCount();
        bShared &= Id > 0 && Lead->SearchCoverageCount() >= Seen;
        Seen = Lead->SearchCoverageCount();
        // First sightings stay on the shared map if the priest stops escorting.
        PriestAdded = 0;
        for (int32 Mark : Lead->CoverageSamples()) PriestAdded += Mark == Healer->GuardId;
        bShared &= !Healer->SearchPartyId() && !Healer->bFanningOut;
        for (int32 I = 1; I <= 6; ++I)
        {
            auto* G = Guards[I];
            auto& T = Tracks[I];
            const FVector Pos = G->GetActorLocation();
            bShared &= G->SearchLeader() == Lead && G->SearchPartyId() == Id &&
                G->LastSeenLocation().Equals(Report,.1);
            if (G->bFanningOut)
                bShared &= G->SearchCoverageCount() == Seen &&
                    FMath::IsNearlyEqual(G->CoverageRadius(), 1000.f * FMath::Sqrt(float(Active)), .01f) &&
                    FMath::Abs(G->SearchSecondsLeft() - Lead->SearchSecondsLeft()) < .1f;
            if (!bStart) T.Travel += FVector::Dist2D(T.Previous, Pos);
            T.Previous = Pos;
            T.Furthest = FMath::Max(T.Furthest, FVector::Dist2D(Pos, Report));
            T.Added = G->SearchContribution();
            if (T.Leg != G->SearchLeg)
            {
                T.Leg = G->SearchLeg;
                T.LegStart = Pos;
                T.LegStartingCoverage = T.Added;
                T.bLegCounted = false;
            }
            const bool bArrived = FVector::Dist2D(Pos,G->SearchDestination()) < 90.;
            const bool bObservedOnTheMove = FVector::Dist2D(Pos,T.LegStart) >= 90. && T.Added > T.LegStartingCoverage;
            if (G->bFanningOut && T.Leg >= 0 && !T.bLegCounted && (bArrived || bObservedOnTheMove))
            {
                ++T.ProductiveLegs;
                T.bLegCounted = true;
            }
            const double Yaw = G->GetActorRotation().Yaw;
            const bool bTurningToObserve = G->bScanning && FMath::Abs(FMath::FindDeltaAngleDegrees(T.AnchorYaw,Yaw)) > 20.;
            // The vertical rungs keep XY fixed for over two seconds of a normal climb.
            if (bStart || G->bInspecting || G->bCoordinating || bTurningToObserve || FVector::Dist(Pos,T.Anchor) > 20.)
            {
                T.Anchor = Pos;
                T.AnchorYaw = Yaw;
                T.AnchorTime = Time;
            }
            else T.Stall = FMath::Max(T.Stall, Time - T.AnchorTime);
            if (G->bScanning && T.Leg >= 0 && T.Leg != T.ScannedLeg && bArrived)
            {
                T.ScannedLeg = T.Leg;
                ++T.Scans;
            }
        }
        return;
    }
    if (Started < 0.f) return;
    bool bOK = bAllArrived && bShared && FMath::Abs(Time - Started - 18.f) < .1f && Total > 900 && Seen >= .7 * Total;
    int32 Contributions = PriestAdded;
    for (int32 I = 1; I <= 6; ++I)
    {
        const auto& T = Tracks[I];
        UE_LOG(LogTemp,Display,TEXT("Crowd guard %d moved %.1f m, reached %.1f m, %d productive legs, %d scans, %.2f s max stall, %d first sightings"),
            I,T.Travel/100.,T.Furthest/100.,T.ProductiveLegs,T.Scans,T.Stall,T.Added);
        Contributions += T.Added;
        bOK &= !Guards[I]->SearchPartyId() && !Guards[I]->bSearching &&
            T.Travel > 700. && T.Furthest > 900. && T.ProductiveLegs >= 2 && T.Stall < 2.f;
    }
    UE_LOG(LogTemp,Display,TEXT("Crowd priest %d first sightings, %d total first sightings"),PriestAdded,Contributions);
    bOK &= Contributions == Seen;
    bOK &= SaveCapture();
    UE_LOG(LogTemp,Display,TEXT("ORCEN_CROWD_TEST %s %.2f s, %d / %d cells, shared %d"),bOK ? TEXT("PASS") : TEXT("FAIL"),
        Time-Started,Seen,Total,bShared);
    FPlatformMisc::RequestExitWithStatus(false,bOK ? 0 : 1);
}
#endif
