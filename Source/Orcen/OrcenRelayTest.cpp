#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace OrcenTrial
{
    void Watch(UWorld* World, FVector Focus, bool Wide);
    void Place(AOrcenFighter* Guard, FVector Point, double Yaw, FVector Patrol);
}

// Capture 123207. A body search formerly jumped from guard 2 to 3 to 6 to 4
// within one frame, before guard 3 had taken its first step toward the search.
void AOrcenFighter::RunRelayTest()
{
    static int32 Frame = 0, Failures = 0, PartyId = 0;
    static int32 Inherited = -1;
    static float Called = -1.f, Started = -1.f;
    static bool bWaited = true, bNoRelay = true, bSameSize = true;
    if (++Frame < 4) return;
    UWorld* World = GetWorld();
    const float Time = World->GetTimeSeconds();
    auto Check = [](bool bOk, const TCHAR* What)
    {
        if (!bOk) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_RELAY_TEST %s %s"),bOk ? TEXT("ok") : TEXT("FAIL"),What);
    };
    auto Finish = [&]()
    {
        const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
        Check(IFileManager::Get().MakeDirectory(*Dir,true) && OrcenRecorder::Save(World,Dir/TEXT("Relay")),
            TEXT("relay diagnostic capture saved"));
        UE_LOG(LogTemp,Display,TEXT("ORCEN_RELAY_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    AOrcenFighter* G[7] = {};
    for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        if (It->GuardId >= 1 && It->GuardId <= 6) G[It->GuardId] = *It;
    for (int32 I = 1; I <= 6; ++I)
        if (!G[I]) { Check(false,TEXT("all six guards present")); Finish(); return; }
    auto* Lead = G[2];
    auto* Heavy = G[3];
    auto* Sentry = G[6];
    auto* Caster = G[4];
    const FVector Body(-950,0,98.15), FirstCall(-1029.215,263.359,98.15), HeavyStart(363.714,1050,98.15);
    const auto& T = OrcenTuning();
    using OrcenTrial::Place;
    if (Frame == 4)
    {
        GetCharacterMovement()->DisableMovement();
        SetActorLocation(FVector(-3100,0,98));
        bCrouchedStance = true;
        Place(G[1],Body,0,FVector::ZeroVector);
        G[1]->Kill();
        Place(Lead,{-586.937,-905.962,98.15},112.,FVector::ZeroVector);
        Place(Heavy,HeavyStart,0.,FVector::ZeroVector);
        Place(Sentry,{1708.703,1060,98.15},0.,FVector::ZeroVector);
        Place(Caster,{1750,0,98.15},0.,FVector::ZeroVector);
        Place(G[5],{250,-1375,98.15},0.,FVector::ZeroVector);
        Check(Lead->GetDistanceTo(G[5]) < T.AlertRadius,TEXT("observer has an ally nearby on discovery"));
        OrcenTrial::Watch(World,FVector(0,0,80),true);
        return;
    }
    if (Time > 19.f)
    {
        Check(false,TEXT("relay scenario completed inside its original search budget"));
        Finish();
        return;
    }
    if (Inherited >= 0)
    {
        bNoRelay &= !Caster->SearchPartyId();
        if (!Sentry->bFanningOut) return;
        Check(bNoRelay && Sentry->IsSearchLeader() && Sentry->bInspecting &&
            FVector::Dist2D(Sentry->GetActorLocation(),Body) <= 30.1,
            TEXT("a travelling successor must reach the original report before it can relay"));
        // The helper may see its fallen teammates en route. Only those
        // discoveries can add time to the inherited deadline.
        const int32 Discovered = int32(Sentry->InvestigatedBodies.Contains(Heavy)) +
            int32(Sentry->InvestigatedBodies.Contains(Lead));
        const float Budget = T.SearchTime + Discovered * (T.SearchTime / 3.f);
        Check(Sentry->SearchCoverageCount() >= Inherited && Inherited > 0 &&
            FMath::Abs(Sentry->SearchSecondsLeft()+Time-Started-Budget) < .15f,
            TEXT("travelling successor retains observations and elapsed time with one extension per visible death"));
        Finish();
        return;
    }
    if (Started < 0.f)
    {
        bWaited &= !G[5]->SearchPartyId() && !Heavy->SearchPartyId();
        if (!Lead->bFanningOut) return;
        Started = Time;
        PartyId = Lead->SearchPartyId();
        Check(PartyId && Lead->IsBodySearch() && Lead->bInspecting && FVector::Dist2D(Lead->GetActorLocation(),Body) < 30.1,
            TEXT("lead physically reaches the body before inspecting it"));
        Check(bWaited,TEXT("discovery alone does not spread a body report"));
        // Recreate the recorded formation exactly after the real inspection.
        // The heavy must travel all the way to the search under its own control.
        Lead->SetActorLocation(FirstCall);
        Check(T.AlertRadius == 1600.f && Lead->GetDistanceTo(Heavy) < T.AlertRadius &&
            Heavy->GetDistanceTo(Sentry) < T.AlertRadius && Sentry->GetDistanceTo(Caster) < T.AlertRadius &&
            Lead->GetDistanceTo(Sentry) > 2800.,TEXT("recorded 2-3-6-4 chain fits each 16 m call"));
        Lead->CallNearby();
        Called = Time;
        Check(Heavy->SearchPartyId() == PartyId && Heavy->bSearching && !Heavy->bFanningOut,
            TEXT("late helper accepts the report without joining the sweep at a distance"));
        return;
    }
    bNoRelay &= !Sentry->SearchPartyId() && !Caster->SearchPartyId() && !G[5]->SearchPartyId();
    if (!Heavy->bFanningOut)
    {
        bSameSize &= Lead->CoverageRadius() == T.SearchRadius && Heavy->SearchPartyId() == PartyId;
        return;
    }
    const FVector Pos = Heavy->GetActorLocation();
    auto Near = [&](FVector Point)
    {
        return FVector::Dist2D(Pos,Point) <= 235. && OrcenRoutes::Clear(World,Pos,Point);
    };
    Check(bNoRelay,TEXT("incoming helper cannot chain a call to distant patrols"));
    Check(Time-Called > 1.f && FVector::Dist2D(HeavyStart,Pos) > 750. &&
        (Near(Body) || Near(Lead->GetActorLocation())),TEXT("heavy gets close to the report or search leader before taking a sector"));
    Check(bSameSize && FMath::IsNearlyEqual(Lead->CoverageRadius(),T.SearchRadius*FMath::Sqrt(2.f),1.f) &&
        FMath::Abs(Lead->SearchSecondsLeft() + Time - Started - T.SearchTime) < .15f,
        TEXT("only arrived participants enlarge coverage and the original deadline remains"));
    // Bring a patrol inside the helper's range only. The next patrol is close
    // to this new arrival, but out of range of both active searchers.
    bool bStaged = false;
    for (int32 I = 0; I < 36 && !bStaged; ++I)
    {
        const FVector Dir = FRotator(0,10.*I,0).Vector();
        const FVector A = Pos + Dir*1570., B = Pos + Dir*1780.;
        auto Fits = [&](FVector Point)
        {
            return FMath::Abs(Point.X)<2300. && FMath::Abs(Point.Y)<1550. &&
                FVector::Dist2D(Lead->GetActorLocation(),Point) > T.AlertRadius &&
                OrcenRoutes::Clear(World,Point,Point+Dir);
        };
        if (!Fits(A) || !Fits(B)) continue;
        Place(Sentry,A,10.*I,FVector::ZeroVector);
        Place(Caster,B,10.*I,FVector::ZeroVector);
        Heavy->CallNearby();
        Sentry->CallNearby();
        bStaged = true;
    }
    Check(bStaged && Sentry->SearchPartyId() == PartyId && !Sentry->bFanningOut && !Caster->SearchPartyId(),
        TEXT("arrived helper can recruit, but the next guard cannot immediately pass it on"));
    UE_LOG(LogTemp,Display,TEXT("Relay called %.3f s, heavy arrived %.3f s, travelled %.1f cm"),
        Called,Time,FVector::Dist2D(HeavyStart,Pos));
    if (Failures) { Finish(); return; }
    // Remove all searchers at the scene. The incoming sentry inherits the
    // report, but the caster beside it must still wait for a legitimate call.
    Heavy->Kill();
    Inherited = Lead->SearchCoverageCount();
    Lead->Kill();
    Sentry->CallNearby();
    Check(Sentry->IsSearchLeader() && !Sentry->bFanningOut && !Caster->SearchPartyId(),
        TEXT("inheriting leadership en route does not grant an immediate relay"));
}
#endif
