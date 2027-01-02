#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenSearchCoverage.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

void AOrcenFighter::RunCommunicationTest()
{
    static bool bFinished = false;
    if (bFinished || GetWorld()->GetTimeSeconds() < .25f) return;
    bFinished = true;

    int32 Failures = 0;
    auto Expect = [&](bool bPass, const TCHAR* Reason)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_COMMUNICATION_TEST %s %s"), bPass ? TEXT("ok") : TEXT("FAIL"),Reason);
    };

    // Keep every encounter within the open aisle. Tune the distances so
    // the same cover and navigation can support both sides of the range test.
    constexpr float Radius = 350.f;
    TGuardValue<float> TestRadius(OrcenTuning().SearchRadius,Radius);
    TGuardValue<float> TestRange(OrcenTuning().AlertRadius,700.f);
    const FVector Center(0.,0.,98.15);
    const FVector West = Center - FVector(490.,0.,0.);
    const FVector East = Center + FVector(490.,0.,0.);
    const FVector MeetWest = Center - FVector(300.,0.,0.);
    const FVector MeetEast = Center + FVector(300.,0.,0.);

    TArray<AOrcenFighter*> Actors;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (*It != this) Actors.Add(*It);
    auto Clear = [&]()
    {
        for (auto* Guard : Actors) Guard->Destroy();
        Actors.Reset();
    };
    auto Place = [](AOrcenFighter* Fighter, const FVector& Position)
    {
        auto* Movement = Fighter->GetCharacterMovement();
        Fighter->ConsumeMovementInputVector();
        Movement->StopMovementImmediately();
        Fighter->SetActorLocationAndRotation(Position,FRotator::ZeroRotator);
        Movement->SetMovementMode(MOVE_Walking);
    };
    auto Spawn = [&](const FVector& Position)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Guard = GetWorld()->SpawnActor<AOrcenFighter>(Position,FRotator::ZeroRotator,Params);
        check(Guard);
        Guard->InitializeEnemy(1,FVector::ZeroVector);
        Guard->SetActorTickEnabled(false);
        Place(Guard,Position);
        Actors.Add(Guard);
        return Guard;
    };
    auto Exchange = [](AOrcenFighter* A, AOrcenFighter* B)
    {
        constexpr float Step = .1f;
        for (int32 I = 0; I < 24; ++I)
        {
            A->UpdatePartyCommunication(Step);
            B->UpdatePartyCommunication(Step);
            A->AdvanceChaseCall(Step);
            B->AdvanceChaseCall(Step);
        }
    };
    auto Together = [](const AOrcenFighter* A, const AOrcenFighter* B)
    {
        return A->SearchPartyId() && A->SearchPartyId() == B->SearchPartyId();
    };
    auto SeeAndSearch = [&](AOrcenFighter* Guard, const FVector& Report)
    {
        Place(this,Report);
        Guard->Alert(this);
        Place(this,Center+FVector(0.,0.,4000.));
        Guard->bHasContact = false;
        Place(Guard,Report);
        Guard->BeginSweep();
    };
    auto SearchBody = [&](AOrcenFighter* Guard, const FVector& Report)
    {
        auto* Body = Spawn(Report);
        Body->Kill(nullptr);
        Guard->InvestigateBody(this,Body,Report);
        Place(Guard,Report);
        Guard->BeginSweep();
        return Body;
    };
    auto MarkCell = [](AOrcenFighter* Guard, const FVector& Nearby)
    {
        Guard->ResizeSearchCoverage();
        auto& Map = Guard->SearchCoverage;
        int32 Best = INDEX_NONE;
        double Distance = DBL_MAX;
        for (int32 I = 0; I < Map.Points.Num(); ++I)
        {
            const double Gap = FVector::DistSquared(Map.Points[I],Nearby);
            if (Map.Visible[I] != OrcenCoverage::Blocked && Gap < Distance)
            {
                Distance = Gap;
                Best = I;
            }
        }
        if (Best == INDEX_NONE) return TOptional<FVector>{};
        Map.Visible[Best] = Guard->GuardId;
        return TOptional<FVector>{Map.Points[Best]};
    };

    Clear();
    {
        auto* First = Spawn(West);
        auto* Witness = Spawn(East);
        const FVector OlderReport = Center - FVector(120.,0.,0.);
        const FVector NewerReport = Center + FVector(120.,0.,0.);
        Place(this,OlderReport);
        First->Alert(this);
        Place(this,NewerReport);
        Witness->Alert(this);
        Exchange(First,Witness);
        Expect(First->IsSearchLeader() && Witness->IsSearchLeader() && !Together(First,Witness) &&
            First->LastSeenLocation().Equals(OlderReport,1.) && Witness->LastSeenLocation().Equals(NewerReport,1.),
            TEXT("independent sightings outside shouting range keep separate parties and reports"));

        First->bHasContact = false;
        First->TimeUnseen = .5f;
        Place(First,MeetWest);
        Place(Witness,MeetEast);
        Exchange(First,Witness);
        Expect(Together(First,Witness) && First->SearchLeader() == Witness &&
            First->LastSeenLocation().Equals(NewerReport,1.),
            TEXT("communication joins two pursuits and the guard with contact leads"));
    }

    Clear();
    {
        auto* Listener = Spawn(West);
        auto* Witness = Spawn(East);
        SeeAndSearch(Listener,West);
        Place(this,East);
        Witness->Alert(this);
        Place(Witness,MeetEast);
        Place(Listener,MeetWest);
        Witness->UpdatePartyCommunication(OrcenTuning().ChaseCallInterval);
        Expect(Listener->IsListening() && !Together(Witness,Listener) && Listener->LastSeenLocation().Equals(West),
            TEXT("a routine sighting update leaves the previous plan intact during reaction"));
        Place(Witness,East);
        Place(this,Center);
        Witness->Alert(this);
        Listener->AdvanceChaseCall(OrcenTuning().ChaseReaction);
        Expect(Listener->bAlerted && !Together(Witness,Listener) && Listener->LastSeenLocation().Equals(East),
            TEXT("a departing witness leaves a spoken position without a remote connection"));
    }

    Clear();
    {
        auto* First = Spawn(Center);
        auto* Helper = Spawn(Center + FVector(130.,0.,0.));
        SeeAndSearch(First,Center);
        Exchange(First,Helper);
        if (!Helper->bFanningOut) Helper->ApproachReport(.1f);
        Expect(Together(First,Helper) && First->bFanningOut && Helper->bFanningOut &&
            FMath::IsNearlyEqual(First->CoverageRadius(),Radius*FMath::Sqrt(2.f),.1f),
            TEXT("nearby guards receive the same report and start sweeping together"));
        First->AdvanceSearchClock(2.f);
        const float Deadline = First->SearchSecondsLeft();
        const auto SharedCell = MarkCell(First,Center);

        Place(First,West);
        Place(Helper,East);
        Exchange(First,Helper);
        Expect(!Together(First,Helper) && First->IsSearchLeader() && Helper->IsSearchLeader() &&
            Deadline > 0.f && FMath::IsNearlyEqual(First->SearchSecondsLeft(),Deadline) &&
            FMath::IsNearlyEqual(Helper->SearchSecondsLeft(),Deadline) &&
            SharedCell && First->SearchCellSeen(*SharedCell) && Helper->SearchCellSeen(*SharedCell),
            TEXT("after separating both search groups remember the shared deadline and checked ground"));

        const auto NewCell = MarkCell(Helper,Center + FVector(100.,0.,0.));
        Expect(NewCell && !First->SearchCellSeen(*NewCell) && Helper->SearchCellSeen(*NewCell),
            TEXT("newly checked ground stays with the disconnected guard"));
        Place(First,MeetWest);
        Place(Helper,MeetEast);
        Exchange(First,Helper);
        Expect(Together(First,Helper) && SharedCell && NewCell &&
            First->SearchCellSeen(*SharedCell) && First->SearchCellSeen(*NewCell) &&
            FMath::IsNearlyEqual(First->SearchSecondsLeft(),Deadline),
            TEXT("communicating again reunites the searches and shares coverage without renewing their time"));
    }

    Clear();
    {
        auto* Bridge = Spawn(Center);
        auto* Left = Spawn(West);
        auto* Right = Spawn(East);
        Place(this,Center);
        Bridge->Alert(this);
        Exchange(Bridge,Left);
        Exchange(Bridge,Right);
        Expect(Together(Left,Right) && Together(Left,Bridge) &&
            Left->GetDistanceTo(Right)>OrcenTuning().AlertRadius,
            TEXT("a middle guard keeps two outlying listeners connected"));
        Place(Bridge,Center+FVector(0.,1050.,0.));
        Exchange(Left,Right);
        Expect(!Together(Left,Right) && !Together(Left,Bridge) && !Together(Right,Bridge),
            TEXT("moving the only intermediary away splits all three pursuits"));
        Place(Bridge,Center);
        Bridge->bHasContact = false;
        Exchange(Bridge,Left);
        Expect(Together(Left,Right) && Together(Left,Bridge),
            TEXT("a returning intermediary reconnects compatible local pursuits"));
    }

    Clear();
    {
        auto* A = Spawn(West);
        auto* B = Spawn(East);
        auto* Body = Spawn(Center);
        Body->Kill(nullptr);
        A->InvestigateBody(this,Body,Center);
        B->InvestigateBody(this,Body,Center);
        Exchange(A,B);
        Expect(A->IsBodySearch() && B->IsBodySearch() && !Together(A,B),
            TEXT("discovering the same body independently does not share an investigation"));

        Place(A,Center);
        A->BeginSweep();
        const float Deadline = A->SearchSecondsLeft();
        Exchange(A,B);
        Expect(Together(A,B) && A->SearchArea().AdditionalOrigins.IsEmpty() &&
            Deadline > 0.f && FMath::IsNearlyEqual(A->SearchSecondsLeft(),Deadline),
            TEXT("sharing the same body report keeps one search area and the original deadline"));
    }

    Clear();
    {
        auto* A = Spawn(West);
        auto* B = Spawn(East);
        auto* BodyA = SearchBody(A,West);
        auto* BodyB = SearchBody(B,East);
        Expect(A->IsBodySearch() && B->IsBodySearch() && A->IsSearchLeader() && B->IsSearchLeader() &&
            !Together(A,B),TEXT("out-of-range body investigations start separately"));
        const auto WestCell = MarkCell(A,MeetWest);
        const auto EastCell = MarkCell(B,MeetEast);
        A->AdvanceSearchClock(2.f);
        B->AdvanceSearchClock(1.f);
        const float Deadline = FMath::Max(A->SearchSecondsLeft(),B->SearchSecondsLeft());
        Place(A,MeetWest);
        Place(B,MeetEast);
        const auto& T = OrcenTuning();
        B->SetActorRotation(FRotator(0,180,0));
        auto StepBoth = [&](float Dt)
        {
            A->UpdatePartyCommunication(Dt);
            B->UpdatePartyCommunication(Dt);
        };
        StepBoth(T.ChaseCallInterval-.05f);
        Expect(!Together(A,B) && !A->IsCalling() && !B->IsCalling() && !A->InvestigatedBodies.Contains(BodyB),
            TEXT("even face to face the groups wait for the next periodic update"));
        StepBoth(.05f);
        StepBoth(T.ChaseReaction-.05f);
        Expect(A->IsCalling() && !Together(A,B) && !B->InvestigatedBodies.Contains(BodyA),
            TEXT("the call precedes the exchange of plans by a reaction pause"));
        Place(B,East);
        StepBoth(.05f);
        Expect(!Together(A,B) && !A->InvestigatedBodies.Contains(BodyB),
            TEXT("breaking contact during the pause cancels the exchange"));
        Place(B,MeetEast);
        StepBoth(T.ChaseCallInterval-T.ChaseReaction);
        StepBoth(T.ChaseReaction);
        const auto Area = A->SearchArea();
        Expect(Together(A,B) && A->IsBodySearch() && B->IsBodySearch() &&
            A->InvestigatedBodies.Contains(BodyB) && B->InvestigatedBodies.Contains(BodyA) &&
            Area.AdditionalOrigins.Num() == 1 && FMath::IsNearlyEqual(A->CoverageRadius(),Radius,.1f) &&
            Area.Contains(West,Radius) && Area.Contains(East,Radius) && !Area.Contains(Center,Radius),
            TEXT("body investigations combine distinct areas and divide the coverage budget between them"));
        Expect(WestCell && EastCell && A->SearchCellSeen(*WestCell) && A->SearchCellSeen(*EastCell) &&
            FMath::IsNearlyEqual(A->SearchSecondsLeft(),Deadline),
            TEXT("joining body investigations keeps checked ground and the later existing deadline"));
        auto* WestHelper = Spawn(West+FVector(0.,120.,0.));
        auto* EastHelper = Spawn(East+FVector(0.,120.,0.));
        Exchange(A,B);
        Expect(!WestHelper->SearchPartyId() && !EastHelper->SearchPartyId(),
            TEXT("periodic calls after a merge leave nearby patrols alone"));
        WestHelper->JoinSearch(A->Party);
        EastHelper->JoinSearch(B->Party);
        const float JointRadius = Radius*FMath::Sqrt(2.f);
        Expect(Together(WestHelper,EastHelper) && WestHelper->bFanningOut && EastHelper->bFanningOut &&
            FMath::IsNearlyEqual(A->CoverageRadius(),JointRadius,.1f) &&
            FMath::IsNearlyEqual(A->SearchSecondsLeft(),Deadline),
            TEXT("four searchers divide their coverage budget across two sites without extending the deadline"));
        int32 WestCount = 0;
        for (auto* Guard : {A,B,WestHelper,EastHelper}) WestCount += Guard->LastSeenLocation().Equals(West,1.);
        Expect(WestCount == 2,TEXT("sector assignment splits four searchers evenly across two bodies"));
    }

    Clear();
    {
        auto* Examiner = Spawn(West);
        auto* Witness = Spawn(East);
        auto* Body = SearchBody(Examiner,West);
        SeeAndSearch(Witness,East);
        Place(Examiner,MeetWest);
        Place(Witness,MeetEast);
        Exchange(Examiner,Witness);
        Expect(Together(Examiner,Witness) && !Examiner->IsBodySearch() &&
            Examiner->SearchArea().Origin.Equals(East,1.) && Witness->InvestigatedBodies.Contains(Body),
            TEXT("a player report takes priority while the group remembers the corpse"));
    }

    Clear();
    {
        auto* Older = Spawn(West);
        auto* Newer = Spawn(East);
        SeeAndSearch(Older,West);
        SeeAndSearch(Newer,East);
        Place(Older,MeetWest);
        Place(Newer,MeetEast);
        Exchange(Older,Newer);
        Expect(Together(Older,Newer) && Older->SearchArea().Origin.Equals(East,1.) &&
            Older->SearchArea().AdditionalOrigins.IsEmpty(),
            TEXT("when player searches join the newest sighting sets their objective"));
    }

    UE_LOG(LogTemp,Display,TEXT("ORCEN_COMMUNICATION_TEST %s (%d failures)"), Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
}
#endif
