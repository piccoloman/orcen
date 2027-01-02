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
    static TArray<int32> Inherited;
    static bool bInheritedSearch = false;
    static float Started = -1.f, Arrived = -1.f;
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
    const FVector Body(-950,0,98.15), HeavyStart(143.714,1050,98.15), SentryStart(90,-385,98.15);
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
        Place(Sentry,SentryStart,0.,FVector::ZeroVector);
        // Keep a second initial recruit en route for the leadership transfer below.
        Sentry->GetCharacterMovement()->DisableMovement();
        Place(Caster,{1320,100,98.15},0.,FVector::ZeroVector);
        Place(G[5],{250,-1375,98.15},0.,FVector::ZeroVector);
        Check(Lead->GetDistanceTo(G[5]) < T.AlertRadius,TEXT("observer has an ally nearby on discovery"));
        OrcenTrial::Watch(World,FVector(0,0,80),true);
        return;
    }
    if (Time > (Started < 0.f ? T.SearchTime : Started + T.SearchTime))
    {
        Check(false,TEXT("relay scenario completed inside its original search budget"));
        Finish();
        return;
    }
    if (bInheritedSearch)
    {
        bNoRelay &= !Caster->SearchPartyId();
        if (!Sentry->bFanningOut) return;
        Check(bNoRelay && Sentry->SearchPartyId() == PartyId && Sentry->IsSearchLeader() && Sentry->bInspecting &&
            FVector::Dist2D(Sentry->GetActorLocation(),Body) <= 30.1,
            TEXT("the travelling successor reaches the original report without recruiting a passerby"));
        // Losing helpers shrinks coverage. Marks outside the new boundary survive in the archive.
        const auto& Map = Sentry->SearchCoverage;
        const bool bKept = !Inherited.IsEmpty() && !Inherited.ContainsByPredicate([&](int32 I)
        {
            return !Map.Visible.IsValidIndex(I) || (Map.Visible[I] <= 0 && Map.Archived[I] <= 0);
        });
        Check(bKept && FMath::IsNearlyEqual(Sentry->CoverageRadius(),T.SearchRadius,.1f) &&
            FMath::Abs(Sentry->SearchSecondsLeft()+Time-Started-T.SearchTime) < .15f,
            TEXT("travelling successor retains observations and the original deadline"));

        // Put a fresh casualty in the successor's view. The caster faces away and can only hear it reported.
        auto* Casualty = G[5];
        Casualty->SetActorLocation(Body+FVector(250,0,0));
        Casualty->Kill();
        Sentry->SetActorRotation((Casualty->GetActorLocation()-Sentry->GetActorLocation()).Rotation());
        const float Before = Sentry->SearchSecondsLeft();
        Sentry->NoticeBody(this);
        Check(Sentry->HasSeenBody(Casualty) && Caster->SearchPartyId() == PartyId && !Caster->bFanningOut &&
            !Caster->HasSeenBody(Casualty) &&
            FMath::IsNearlyEqual(Sentry->SearchSecondsLeft()-Before,T.SearchTime/3.f,.01f),
            TEXT("a fresh discovery recruits an idle guard and extends the inherited search"));
        Sentry->NoticeBody(this);
        Check(FMath::IsNearlyEqual(Sentry->SearchSecondsLeft()-Before,T.SearchTime/3.f,.01f),
            TEXT("the same casualty adds time only once"));
        Finish();
        return;
    }
    if (Started < 0.f)
    {
        if (!Lead->bFanningOut)
        {
            bWaited &= !G[5]->SearchPartyId() && !Heavy->SearchPartyId() && !Sentry->SearchPartyId();
            return;
        }
        Started = Time;
        PartyId = Lead->SearchPartyId();
        Check(PartyId && Lead->IsBodySearch() && Lead->bInspecting && FVector::Dist2D(Lead->GetActorLocation(),Body) < 30.1,
            TEXT("lead physically reaches the body before inspecting it"));
        Check(bWaited,TEXT("discovery alone does not spread a body report"));
        Check(Lead->GetDistanceTo(Heavy) < T.AlertRadius && Lead->GetDistanceTo(Sentry) < T.AlertRadius &&
            Heavy->GetDistanceTo(Caster) < T.AlertRadius && Sentry->GetDistanceTo(Caster) < T.AlertRadius &&
            Lead->GetDistanceTo(Caster) > T.AlertRadius,TEXT("the caster is in earshot of both incoming helpers"));
        Check(Heavy->SearchPartyId() == PartyId && Heavy->bSearching && !Heavy->bFanningOut &&
            Sentry->SearchPartyId() == PartyId && Sentry->bSearching && !Sentry->bFanningOut,
            TEXT("the initial inspection calls both local helpers to the report"));
        return;
    }
    bNoRelay &= !Caster->SearchPartyId() && !G[5]->SearchPartyId();
    if (!Heavy->bFanningOut)
    {
        bSameSize &= Lead->CoverageRadius() == T.SearchRadius && Heavy->SearchPartyId() == PartyId;
        return;
    }
    if (Arrived < 0.f)
    {
        const FVector Pos = Heavy->GetActorLocation();
        auto Near = [&](FVector Point)
        {
            return FVector::Dist2D(Pos,Point) <= 235. && OrcenRoutes::Clear(World,Pos,Point);
        };
        Check(bNoRelay,TEXT("incoming helpers leave the idle caster alone"));
        Check(Time-Started > 1.f && FVector::Dist2D(HeavyStart,Pos) > 750. &&
            (Near(Body) || Near(Lead->GetActorLocation())),TEXT("heavy approaches the report before taking a sector"));
        Check(bSameSize && FMath::IsNearlyEqual(Lead->CoverageRadius(),T.SearchRadius*FMath::Sqrt(2.f),1.f) &&
            FMath::Abs(Lead->SearchSecondsLeft()+Time-Started-T.SearchTime) < .15f,
            TEXT("only arrived participants enlarge coverage and the original deadline remains"));
        Arrived = Time;
        Place(Caster,{-100,120,98.15},0.,FVector::ZeroVector);
        Check(Caster->GetDistanceTo(Lead) < T.AlertRadius && Caster->GetDistanceTo(Heavy) < T.AlertRadius,
            TEXT("the idle caster moves into earshot of both sweepers"));
        Lead->CallNearby();
        Heavy->CallNearby();
        return;
    }
    if (Time < Arrived + 2.f*T.ChaseCallInterval) return;
    Check(bNoRelay,TEXT("the active sweep leaves a nearby idle guard alone across two call intervals"));
    if (Failures) { Finish(); return; }

    // Put both deaths out of sight to isolate leadership transfer from fresh discoveries.
    for (int32 I=0; I<Lead->SearchCoverage.Visible.Num(); ++I)
        if (Lead->SearchCoverage.Visible[I] > 0) Inherited.Add(I);
    Heavy->Kill();
    Lead->Kill();
    Heavy->SetActorLocation({4000,100,98.15});
    Lead->SetActorLocation({4000,0,98.15});
    Sentry->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    bInheritedSearch = true;
    Sentry->CallNearby();
    Check(Sentry->SearchPartyId() == PartyId && Sentry->IsSearchLeader() && !Sentry->bFanningOut && !Caster->SearchPartyId(),
        TEXT("the incoming sentry inherits leadership while still travelling"));
}
#endif
