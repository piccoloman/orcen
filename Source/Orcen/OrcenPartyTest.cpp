#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenTestCast.h"
#include "OrcenVision.h"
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
    struct FChecks
    {
        const TCHAR* Name;
        int32 Failures = 0;

        void Check(bool bOK, const TCHAR* Reason)
        {
            if (!bOK)
            {
                ++Failures;
                UE_LOG(LogTemp,Error,TEXT("ORCEN_%s_TEST FAIL %s"),Name,Reason);
            }
            else UE_LOG(LogTemp,Display,TEXT("ORCEN_%s_TEST ok %s"),Name,Reason);
        }

        void Finish(UWorld* World)
        {
            const FString Dir = FPaths::ProjectSavedDir() / TEXT("TEST_Captures");
            Check(IFileManager::Get().MakeDirectory(*Dir,true) && OrcenRecorder::Save(World,Dir/Name),
                TEXT("isolated diagnostic capture saved"));
            UE_LOG(LogTemp,Display,TEXT("ORCEN_%s_TEST %s (%d failures)"),Name,Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
        }
    };

    void Watch(UWorld* World, FVector Focus, bool Wide = false)
    {
        if (!FParse::Param(FCommandLine::Get(),TEXT("OrcenSearchDebug"))) return;
        OrcenTuning().bVisionCones = true;
        const FVector Eye = Focus + (Wide ? FVector(0.,420.,4150.) : FVector(690.,-120.,2200.));
        ACameraActor* Lens = World->SpawnActor<ACameraActor>(Eye,(Focus-Eye).Rotation());
        Lens->GetCameraComponent()->SetFieldOfView(74.f);
        World->GetFirstPlayerController()->SetViewTarget(Lens);
    }

    void Place(AOrcenFighter* Guard, FVector Point, double Yaw, FVector Patrol = FVector::ZeroVector)
    {
        Guard->SetActorLocationAndRotation(Point,FRotator(0,Yaw,0));
        Guard->ConsumeMovementInputVector();
        Guard->GetCharacterMovement()->StopMovementImmediately();
        Guard->InitializeEnemy(Guard->Kind,Patrol);
    }
}

// South screen regression. The two sight samples and the first hidden sample
// reconstruct the turn around the screen. Normal game ticks drive the
// inspection and sweep, including the arrival of a staged late responder.
void AOrcenFighter::RunPartyTest()
{
    using namespace OrcenTrial;
    static FChecks QA{TEXT("PARTY")};
    static int32 Frame = 0, Id = 0, Seen = 0, Cells = 0, Added = 0;
    static float Arrived = -1.f, FirstMove = -1.f, Assigned = -1.f, Joined = -1.f, Expired = -1.f;
    static bool bMonotone = true, bShared = true, bStayedLost = true, bWalked = false, bRecruitMoved = false;
    static FVector RecruitArrival;
    static const FVector Point(-716.592,-867.663,98.15), Escape(265.109,-657.720,0.);
    const float Time = GetWorld()->GetTimeSeconds();
    if (++Frame < 4) return;
    AOrcenFighter* Guard[5] = {};
    OriginalCast(GetWorld(),Guard);
    auto* Lead = Guard[2];
    auto* Recruit = Guard[3];
    if (Frame == 4)
    {
        Guard[1]->Destroy();
        Guard[4]->Destroy();
        Place(Lead,{-1025.059,-950.480,104.22},15.04);
        Place(Recruit,{970,-780,98},180.,{-1090,0,0});
        Recruit->PatrolPause = 2.f;
        SetActorLocationAndRotation(FVector(-719.979,-857.462,98.15),FRotator(0,-68,0));
        GetCharacterMovement()->Velocity = Escape;
        Lead->SetAction(EOrcenAction::Recovery,.8f);
        Lead->UpdateEnemy(.7f,this);
        SetActorLocation(Point);
        Lead->UpdateEnemy(.015f,this);
        Id = Lead->SearchPartyId();
        QA.Check(Lead->bHasContact && Lead->LastSeenLocation().Equals(Point,.1),
            TEXT("acolyte saw the last point past the corner of the screen"));
        QA.Check(Id > 0 && Lead->IsSearchLeader() && !Recruit->SearchPartyId(),
            TEXT("first witness leads without recruiting a distant patrol"));
        SetActorLocation(FVector(-721.639,-928.171,98.15));
        GetCharacterMovement()->Velocity = FVector(-278.958,-663.732,0);
        Lead->UpdateEnemy(.05f,this);
        QA.Check(!Lead->bHasContact && !Lead->HasSight(this) && Lead->LastSeenLocation().Equals(Point,.1),
            TEXT("crossing behind the screen freezes the report"));
        bCrouchedStance = true;
        // Stay beyond sight even when the helper expands the sweep.
        SetActorLocation(FVector(2130,1450,98));
        GetCharacterMovement()->StopMovementImmediately();
        Watch(GetWorld(),FVector(-425,-855,85));
        return;
    }
    if (Time > 34.f)
    {
        QA.Check(false,TEXT("search lifecycle completed on time"));
        QA.Finish(GetWorld());
        return;
    }
    if (Expired > 0.f)
    {
        if (Time - Expired < 3.f) return;
        QA.Check(!Lead->SearchPartyId() && !Recruit->SearchPartyId() && !Lead->bSearching && !Recruit->bSearching,
            TEXT("reports do not echo after expiry"));
        QA.Finish(GetWorld());
        return;
    }
    if (Lead->SearchPartyId())
        bStayedLost &= Lead->LastSeenLocation().Equals(Point,.1) && !Lead->bHasContact && Lead->SearchPartyId() == Id;
    if (Arrived < 0.f && Lead->bFanningOut)
    {
        Arrived = Time;
        const double Distance = FVector::Dist2D(Lead->GetActorLocation(),Point);
        UE_LOG(LogTemp,Display,TEXT("Party arrival %.2fs, %.2f cm from last sighting"),Time,Distance);
        QA.Check(Distance <= 30.1 && Lead->bInspecting,
            TEXT("leader reaches the actual point and inspects it"));
        QA.Check(Lead->SearchSecondsLeft() >= 17.9f,TEXT("pursuit and travel did not spend the search budget"));
        QA.Check(FVector::DotProduct(Lead->InitialSearchHeading(),Escape.GetSafeNormal2D()) > .9,
            TEXT("lead remembers visible motion rather than the later hidden turn"));
    }
    if (Lead->bFanningOut)
    {
        bMonotone &= Lead->SearchCoverageCount() >= Seen;
        Seen = Lead->SearchCoverageCount();
        Cells = Lead->SearchCellCount();
        if (FirstMove < 0.f && !Lead->bInspecting)
        {
            FirstMove = Time;
            const FVector Direction = (Lead->SearchDestination()-Point).GetSafeNormal2D();
            UE_LOG(LogTemp,Display,TEXT("Party first leg %.2fs toward %s"),Time,*Lead->SearchDestination().ToString());
            QA.Check(Time-Arrived >= .85f && Time-Arrived < 1.4f,TEXT("one brief look around before moving"));
            QA.Check(FVector::DotProduct(Direction,Escape.GetSafeNormal2D()) > .65,
                TEXT("first destination follows the visible escape direction"));
            // Verify the exact grid columns by real rays. The scan has a
            // fixed sample budget, so allow one step within the open patch.
            const FVector Open(Point.X+200.,Point.Y-400.,98.);
            const FVector Hidden(Point.X-400.,Point.Y-300.,98.);
            const auto Query = OrcenCoverage::SightQuery(GetWorld());
            const FVector EyeBase = Lead->GetActorLocation();
            QA.Check(OrcenCoverage::OpenView(GetWorld(),EyeBase,Open,Query) &&
                !OrcenCoverage::OpenView(GetWorld(),EyeBase,Hidden,Query) &&
                !Lead->SearchCellSeen(Hidden) &&
                Lead->CoveragePoints().ContainsByPredicate([&](FVector P)
                {
                    return FVector::Dist(P,Open)<=100. && Lead->SearchCellSeen(P) &&
                        OrcenCoverage::OpenView(GetWorld(),EyeBase,P,Query);
                }),
                TEXT("scan covers open ground but cannot see through the screen"));
        }
        if (FirstMove > 0.f && Lead->SearchLeg == 0)
            bWalked |= FVector::DotProduct(Lead->GetActorLocation()-Point,Escape.GetSafeNormal2D()) > 150.;
        if (Assigned < 0.f && FirstMove > 0.f && Time > FirstMove &&
            Lead->GetDistanceTo(Recruit) <= OrcenTuning().AlertRadius)
        {
            Assigned = Time;
            Lead->CallNearby();
            QA.Check(!Recruit->SearchPartyId(),TEXT("a passing patrol stays idle during a player sweep"));
            Recruit->JoinSearch(Lead->Party);
            QA.Check(!Recruit->bFanningOut && Recruit->LastSeenLocation().Equals(Point,.1),
                TEXT("a distant recruit approaches the report before the split"));
        }
        if (Joined < 0.f && Recruit->bFanningOut)
        {
            Joined = Time;
            // Keep the pair in contact across the expanded sweep so this test
            // measures accumulated coverage without an intentional split.
            OrcenTuning().AlertRadius = 3000.f;
            RecruitArrival = Recruit->GetActorLocation();
            const double Distance = FMath::Min(FVector::Dist2D(RecruitArrival,Point),
                FVector::Dist2D(Lead->GetActorLocation(),RecruitArrival));
            UE_LOG(LogTemp,Display,TEXT("Party joined %.2fs at %.1f cm"),Time,Distance);
            QA.Check(Assigned > 0.f && Time > Assigned && Distance <= 235.,
                TEXT("recruit reaches the report or leader before starting to search"));
            QA.Check(Recruit->SearchLeader() == Lead && !Recruit->bHasContact && Recruit->bFanningOut,
                TEXT("recruit inherits the original leader and starts searching"));
            QA.Check(FVector::Dist2D(Lead->SearchDestination(),Recruit->SearchDestination()) > 160.,
                TEXT("late recruit chooses a separate area"));
        }
        if (Joined > 0.f && Lead->SearchSecondsLeft() > .15f)
        {
            Added = Recruit->SearchContribution();
            bShared &= Recruit->SearchPartyId() == Id && Recruit->SearchCoverageCount() == Seen &&
                FMath::Abs(Recruit->SearchSecondsLeft() - Lead->SearchSecondsLeft()) < .1f &&
                Recruit->LastSeenLocation().Equals(Point,.1) && !Recruit->bHasContact;
            const FVector RecruitPos = Recruit->GetActorLocation();
            bRecruitMoved |= Recruit->bFanningOut && Recruit->SearchLeg >= 0 &&
                FVector::Dist2D(RecruitPos,RecruitArrival) > 90. &&
                FVector::Dist2D(RecruitPos,Point) < Recruit->CoverageRadius()+1.;
        }
    }
    else if (Arrived > 0.f)
    {
        Expired = Time;
        UE_LOG(LogTemp,Display,TEXT("Party coverage %d / %d cells, %d first seen by late recruit"),Seen,Cells,Added);
        QA.Check(Added >= 5,TEXT("late patrol adds new cells to the leader's map"));
        QA.Check(bWalked,TEXT("leader physically follows the last observed heading"));
        QA.Check(bStayedLost,TEXT("hidden player never changes the search report"));
        QA.Check(Joined > 0.f && bShared && bRecruitMoved,
            TEXT("recruit shares time and visible ground while moving through its sector"));
        QA.Check(Cells > 50 && Seen > Cells*.5 && Seen <= Cells && bMonotone,
            TEXT("shared visible coverage accumulates without resets"));
        QA.Check(FMath::Abs(Time-Arrived-18.f) < .12f,TEXT("joining does not renew the deadline"));
    }
}

// The same body is first occluded, then behind the observer, then in plain
// sight. After the search, both participants walk back past the same body.
void AOrcenFighter::RunBodyTest()
{
    using namespace OrcenTrial;
    static FChecks QA{TEXT("BODY")};
    static int32 Frame = 0, Id = 0;
    static float Arrived = -1.f, Ended = -1.f;
    static bool bRemembered = true, bShared = true, bSplit = false;
    const float Time = GetWorld()->GetTimeSeconds();
    static const FVector Fallen(-950,520,98);
    if (++Frame < 4) return;
    // First use the full roster. Only the messenger sees the death. A real
    // listener must take over the trip before anyone starts a search clock.
    static bool bMessengerChecked = false;
    if (!bMessengerChecked)
    {
        AOrcenFighter* G[8] = {};
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
            if (It->GuardId > 0 && It->GuardId < 8) G[It->GuardId] = *It;
        auto* Healer = G[7];
        auto* Responder = G[2];
        const FVector From(-300.,100.,98.), BodyPoint(110.,0.,98.);
        auto& T = OrcenTuning();
        if (Frame == 4)
        {
            T.AlertRadius = 500.f;
            SetActorLocation(FVector(2130,-1450,98));
            bCrouchedStance = true;
            for (int32 I=1; I<=7; ++I) G[I]->SetActorTickEnabled(false);
            Place(G[1],{1500,900,98},0.);
            Place(Responder,{-1100,0,98},180.);
            Place(G[3],{1600,0,98},0.);
            Place(G[4],{-1210,180,98},180.);
            Place(G[5],BodyPoint,0.);
            Place(G[6],{1600,500,98},0.);
            Place(Healer,From,180.);
            G[5]->Kill();
            Healer->UpdateEnemy(.05f,this);
            QA.Check(!Healer->HasSeenBody(G[5]) && !Healer->SeekingGuards(),
                TEXT("a priest does not report an unseen death behind them"));
            Healer->SetActorRotation(FRotator::ZeroRotator);
            Healer->UpdateEnemy(.05f,this);
            QA.Check(Healer->HasSeenBody(G[5]) && Healer->SeekingGuards() && !Healer->bHasContact &&
                Healer->PriestGoal().Equals(Responder->Home,1.) && !Responder->SearchPartyId(),
                TEXT("an unanswered death report sends the priest to a living guard post"));
            Responder->SetActorLocation(FVector(-750,0,98));
            Healer->UpdateEnemy(.05f,this);
            Responder->CallNearby();
            QA.Check(!Healer->SeekingGuards() && !Healer->SearchPartyId() && !Healer->bRecognizedPlayer &&
                Responder->IsBodySearch() && Responder->IsSearchLeader() && !Responder->HasSeenBody(G[5]) &&
                !Responder->bHasContact && !Responder->bRecognizedPlayer && Responder->LastKnown.Equals(BodyPoint,1.) &&
                !Responder->SearchSecondsLeft() && Responder->GetDistanceTo(G[4]) < T.AlertRadius && !G[4]->SearchPartyId(),
                TEXT("a local listener leads at the corpse without player knowledge or a patrol relay"));
            // Enter earshot at the body after the priest has already called.
            Place(G[3],{110,170,98},0.);
            Responder->SetActorTickEnabled(true);
            return;
        }
        if (!Responder->bFanningOut && Time < 7.f) return;
        QA.Check(Responder->bInspecting && Responder->GetDistanceTo(G[5]) <= 31.f &&
            Responder->SearchSecondsLeft() >= T.SearchTime-.1f && !G[4]->SearchPartyId(),
            TEXT("the listener walks to the priest's report before inspection and the full sweep"));

        QA.Check(Responder->GetDistanceTo(G[3]) < T.AlertRadius && !G[3]->SearchPartyId(),
            TEXT("the responder does not repeat the priest's call on arrival"));
        G[3]->JoinSearch(Responder->Party);
        const int32 Incident = Responder->SearchPartyId();
        const float Remaining = Responder->SearchSecondsLeft();
        const FVector Goal = Responder->SearchDestination();
        Place(G[6],{375,0,98},0.);
        G[6]->Kill();
        Healer->SetActorRotation(FRotator::ZeroRotator);
        Healer->UpdateEnemy(.05f,this);
        Healer->UpdateEnemy(.05f,this);
        QA.Check(Healer->HasSeenBody(G[6]) && Responder->InvestigatedBodies.Contains(G[6]) &&
            !Responder->HasSeenBody(G[6]) && G[3]->InvestigatedBodies.Contains(G[6]),
            TEXT("both searchers hear the priest without seeing the second body"));
        Responder->SetActorRotation(FRotator::ZeroRotator);
        Responder->NoticeBody(this);
        QA.Check(Incident && G[3]->SearchPartyId() == Incident && Responder->SearchPartyId() == Incident &&
            Responder->HasSeenBody(G[6]) && Responder->SearchDestination().Equals(Goal) &&
            Responder->LastKnown.Equals(BodyPoint,1.) && FMath::IsNearlyEqual(G[3]->SearchSecondsLeft(),Remaining+6.f),
            TEXT("one new death adds six seconds once across the call and subsequent direct sight"));
        Responder->EndSearch();

        // Recreate a first sighting with the listeners' existing memories.
        auto ResetMessenger = [&]()
        {
            Healer->LeaveSearch();
            Healer->InvestigatedBodies.Reset();
            Place(Healer,From,0.);
            Healer->UpdateEnemy(.05f,this);
        };
        G[6]->SetActorLocation(FVector(1600,500,98));
        ResetMessenger();
        QA.Check(Healer->HasSeenBody(G[5]) && !Healer->SeekingGuards() &&
            !Responder->SearchPartyId() && !G[3]->SearchPartyId(),
            TEXT("previous investigators acknowledge the report without reopening it"));
        Place(Responder,{-1100,0,98},180.);
        Place(G[3],{1600,0,98},0.);
        ResetMessenger();
        QA.Check(Healer->SeekingGuards(),TEXT("a new messenger carries an unanswered report"));
        SetActorLocation(FVector(-100,100,98));
        Healer->SetActorRotation(FRotator::ZeroRotator);
        Healer->UpdateEnemy(T.DetectTime*2.f+.05f,this);
        G[4]->SetActorLocation(FVector(-650,100,98));
        Healer->UpdateEnemy(.05f,this);
        QA.Check(Healer->bHasContact && G[4]->bAlerted && !G[4]->bHasContact && !G[4]->bRecognizedPlayer &&
            !G[4]->IsBodySearch() && G[4]->LastKnown.Equals(GetActorLocation(),1.) &&
            G[4]->InvestigatedBodies.Contains(G[5]),
            TEXT("a live sighting takes priority and carries the earlier death into the pursuit"));
        for (int32 I=1; I<=4; ++I)
        {
            G[I]->LeaveSearch();
            G[I]->bHeadingHome = false;
            G[I]->InvestigatedBodies.Reset();
            G[I]->SetActorTickEnabled(true);
        }
        T.AlertRadius = 1600.f;
        bMessengerChecked = true;
        Frame = 4;
    }
    AOrcenFighter* Guards[5] = {};
    OriginalCast(GetWorld(),Guards);
    auto* Observer = Guards[2];
    auto* Ally = Guards[3];
    if (Frame == 4)
    {
        // The caster misses the first body report and joins a later incident.
        Guards[4]->SetActorTickEnabled(false);
        Place(Guards[4],{2100,1450,98},0);
        SetActorLocation(FVector(2130,-1450,98));
        bCrouchedStance = true;
        Place(Guards[1],Fallen,0);
        Guards[1]->Kill();
        Place(Observer,{-250,520,98},180.);
        Place(Ally,{-1320,-120,98},-90.);
        Watch(GetWorld(),FVector(-920,395,80));
        return;
    }
    if (Frame == 22)
    {
        QA.Check(!Observer->SearchPartyId() && !Ally->SearchPartyId() && !Observer->HasSeenBody(Guards[1]),
            TEXT("pier blocks sight of a fallen sentry"));
        Place(Observer,{-950,-180,98},-90.);
        return;
    }
    if (Frame == 38)
    {
        QA.Check(!Observer->SearchPartyId() && !Observer->HasSeenBody(Guards[1]),TEXT("body behind the observer is ignored"));
        Observer->SetActorRotation(FRotator(0,90,0));
        Observer->HomeFacing = Observer->GetActorRotation();
        return;
    }
    if (Frame < 39) return;
    if (Id == 0 && Observer->SearchPartyId())
    {
        Id = Observer->SearchPartyId();
        QA.Check(Observer->IsBodySearch() && Observer->IsSearchLeader() && !Observer->bHasContact &&
            Observer->HasSeenBody(Guards[1]) && FVector::Dist2D(Observer->LastSeenLocation(),Fallen) < 1.,
            TEXT("first guard seeing the body leads an investigation at the body"));
    }
    if (Time > 37.f)
    {
        QA.Check(false,TEXT("body search completed within the test budget"));
        QA.Finish(GetWorld());
        return;
    }
    if (Ended > 0.f)
    {
        bRemembered &= !Observer->SearchPartyId() && !Ally->SearchPartyId() &&
            !Observer->bSearching && !Ally->bSearching;
        if (Time < Ended+3.f) return;
        QA.Check(bRemembered,TEXT("neither participant restarts an investigation after seeing the same body again"));

        // The 16:49:43 pursuit. Multiple guards see acolyte II fall before
        // the timed sweep starts. Repeated player sightings keep the report live.
        auto* Caster = Guards[4];
        const FVector Report(-950,0,98);
        auto* Acolyte = GetWorld()->SpawnActor<AOrcenFighter>(FVector(-950,340,98),FRotator::ZeroRotator);
        if (!Acolyte) { QA.Check(false,TEXT("spawn second acolyte")); QA.Finish(GetWorld()); return; }
        Acolyte->GuardId = 5;
        Acolyte->InitializeEnemy(2,FVector::ZeroVector);
        Place(Observer,Report,90.);
        Place(Ally,{-950,160,98},90.);
        SetActorLocation(Report);
        Observer->Alert(this);
        const int32 Pursuit = Observer->SearchPartyId();
        Acolyte->Kill();
        Ally->NoticeBody(this);
        QA.Check(Ally->HasSeenBody(Acolyte) && Observer->InvestigatedBodies.Contains(Acolyte) &&
            !Observer->HasSeenBody(Acolyte),TEXT("sharing a death does not confer personal recognition"));
        Observer->NoticeBody(this);
        QA.Check(Observer->HasSeenBody(Acolyte),TEXT("a listener can later recognize the same body in person"));
        Observer->Alert(this);
        Observer->Alert(this);
        QA.Check(Pursuit && Ally->SearchPartyId() == Pursuit && Observer->bHasContact &&
            !Ally->bHasContact && Observer->SearchSecondsLeft() == 0.f &&
            Ally->InvestigatedBodies.Contains(Acolyte) && Observer->InvestigatedBodies.Contains(Acolyte) &&
            !Caster->SearchPartyId() && Caster->InvestigatedBodies.IsEmpty(),
            TEXT("the pursuit shares a death without starting the clock or alerting a distant patrol"));
        SetActorLocation(FVector(2130,-1450,98));
        Observer->UpdateEnemy(.3f,this);
        QA.Check(Observer->SearchPartyId() == Pursuit && !Observer->IsBodySearch() && Observer->bInspecting &&
            Observer->LastKnown.Equals(Report) && Observer->SearchSecondsLeft() == 24.f && Ally->SearchSecondsLeft() == 24.f,
            TEXT("two sightings during pursuit add six seconds once at the original report"));

        // In the 16:50:01 capture the late caster noticed the original sentry.
        // It must learn both earlier reports without adding either one again.
        Observer->AdvanceSearchClock(5.f);
        Place(Caster,{-1075,0,98},80.);
        Observer->CallNearby();
        QA.Check(!Caster->SearchPartyId(),TEXT("the caster can pass the pursuit sweep without receiving old reports"));
        Caster->JoinSearch(Observer->Party);
        QA.Check(Caster->InvestigatedBodies.Contains(Acolyte) && !Caster->HasSeenBody(Acolyte),
            TEXT("late joiners inherit reports without inheriting a witness's memory"));
        Caster->NoticeBody(this);
        QA.Check(Caster->SearchPartyId() == Pursuit && Caster->InvestigatedBodies.Contains(Guards[1]) &&
            Caster->InvestigatedBodies.Contains(Acolyte) && Caster->HasSeenBody(Acolyte) && Caster->SearchSecondsLeft() == 19.f,
            TEXT("a late guard inherits known bodies and the running clock"));

        Ally->Kill();
        Observer->RecordSearchCoverage(.12f);
        const auto Before = Observer->SearchCoverage;
        const FVector Goal = Caster->SearchDestination();
        const float Radius = Observer->CoverageRadius();
        Caster->NoticeBody(this);
        Observer->NoticeBody(this);
        Caster->NoticeBody(this);
        QA.Check(Caster->InvestigatedBodies.Contains(Ally) && Observer->InvestigatedBodies.Contains(Ally) &&
            Observer->SearchSecondsLeft() == 25.f && Caster->SearchSecondsLeft() == 25.f &&
            Observer->SearchPartyId() == Pursuit && Caster->SearchLeader() == Observer &&
            Observer->LastKnown.Equals(Report) && Caster->SearchDestination().Equals(Goal) &&
            Observer->CoverageRadius() == Radius && Observer->SearchCoverageCount() > 0 &&
            Before.Visible == Observer->SearchCoverage.Visible && Before.Cursor == Observer->SearchCoverage.Cursor,
            TEXT("another death extends the running clock once without moving the search or changing coverage"));
        Observer->AdvanceSearchClock(24.9f);
        QA.Check(Observer->bSearching && Caster->bSearching,TEXT("the extended deadline is shared"));
        Observer->AdvanceSearchClock(.2f);
        Observer->NoticeBody(this);
        Caster->NoticeBody(this);
        QA.Check(!Observer->SearchPartyId() && !Caster->SearchPartyId(),
            TEXT("no second investigation starts at expiry even with the bodies still in view"));
        Caster->Kill();
        Observer->SetActorRotation(FRotator(0,180,0));
        Observer->UpdateEnemy(.05f,this);
        QA.Check(Observer->IsBodySearch() && Observer->IsSearchLeader() &&
            FVector::Dist(Observer->LastSeenLocation(),Caster->GetActorLocation()) < 1.,
            TEXT("a new death after expiry still triggers a standalone investigation"));
        QA.Finish(GetWorld());
        return;
    }
    if (Arrived < 0.f && Observer->bFanningOut)
    {
        Arrived = Time;
        QA.Check(Observer->bInspecting && FVector::Dist2D(Observer->GetActorLocation(),Fallen) <= 30.1,
            TEXT("body inspection starts on physical arrival"));
        QA.Check(Observer->SearchSecondsLeft() >= 17.9,TEXT("body grants full confirmed search budget"));
    }
    if (Arrived < 0.f) return;
    if (Observer->bFanningOut)
    {
        bShared &= Observer->IsBodySearch() && Ally->IsBodySearch() && Ally->SearchPartyId() == Id &&
            Ally->SearchLeader() == Observer && !Observer->bHasContact && !Ally->bHasContact;
        if (!Observer->bInspecting && Ally->bFanningOut && Observer->SearchLeg >= 0 && Ally->SearchLeg >= 0)
            bSplit |= FVector::Dist2D(Observer->GetActorLocation(),Ally->GetActorLocation()) > 265.;
        return;
    }
    QA.Check(bShared,TEXT("a guard called to the body shares the original investigation"));
    QA.Check(bSplit,TEXT("body searchers fan out into separate areas"));
    QA.Check(FMath::Abs(Time-Arrived-18.f) < .12f && !Ally->SearchPartyId(),TEXT("body investigation expires once for everyone"));
    Ended = Time;
    Place(Observer,{-950,0,98},90.);
    Place(Ally,{-950,815,98},-90.);
}

// The responding guard starts closer to the report than the witness. Two
// staged responders exercise new sector assignments as they arrive.
void AOrcenFighter::RunCoordinationTest()
{
    using namespace OrcenTrial;
    static FChecks QA{TEXT("COORDINATION")};
    static int32 Frame = 0, Id = 0, GroupSize = 0, Seen = 0;
    static int32 FreshWitnessId = 0, FreshInspectorId = 0;
    static float Start = 0.f, Pause = -1.f;
    static float FullGroup = -1.f, Restart = -1.f;
    static FVector FreshPoint;
    static bool bFreshHeading = false, bSharedAgain = true;
    static FVector InitialGoal, RevisedGoal, RevisedHeading, PreviousLeadGoal;
    static TArray<FVector> RevisedTargets;
    static FVector AtPause[5];
    static bool bConsistent = true, bStationary = true, bTurned = false, bMoved = false;
    if (++Frame < 4) return;
    const float Time = GetWorld()->GetTimeSeconds();
    const FVector Center(0.,0.,98.);
    AOrcenFighter* G[5] = {};
    OriginalCast(GetWorld(),G);
    constexpr int32 ReporterId = 1, LeadId = 2;
    auto* Reporter = G[ReporterId];
    auto* Lead = G[LeadId];
    if (Frame == 4)
    {
        // Keep the example compact enough to see all arrivals in one shot.
        OrcenTuning().AlertRadius = 600.f;
        Place(Reporter,{-390,0,98},0.);
        Place(Lead,{-135,110,98},180.);
        Place(G[3],{950,-130,98},180.,{-750,0,0});
        Place(G[4],{-780,1500,98},-90.,{0,-1430,0});
        G[4]->PatrolPause = 5.f;
        SetActorLocation(Center);
        GetCharacterMovement()->Velocity = FVector(450,0,0);
        Reporter->UpdateEnemy(.7f,this);
        Id = Reporter->SearchPartyId();
        QA.Check(Id && Reporter->IsSearchLeader() && Lead->SearchLeader() == Reporter &&
            !G[3]->SearchPartyId() && !G[4]->SearchPartyId(),
            TEXT("just one helper hears the initial call"));
        bCrouchedStance = true;
        // A helper scanning the western aisle can now see the far corner.
        // Keep the target outside the arena until the scripted sighting.
        SetActorLocation(FVector(3000,-1550,98));
        GetCharacterMovement()->DisableMovement();
        Watch(GetWorld(),Center,true);
        return;
    }
    // Keep the current formation connected as it expands. Return to
    // short shouts for the separate witness and subsequent explicit rally.
    if (!FreshWitnessId && Lead->bFanningOut && GroupSize >= 2 && Time-Start > 1.65f)
    {
        OrcenTuning().AlertRadius = GroupSize >= 3 ? 3500.f : 1400.f;
        auto* Responder = G[GroupSize >= 3 ? 4 : 3];
        if (GroupSize < 4 && !Responder->SearchPartyId() && Lead->GetDistanceTo(Responder) <= OrcenTuning().AlertRadius)
            Responder->JoinSearch(Lead->Party);
    }
    if (Time > 55.f)
    {
        QA.Check(false,TEXT("formation test finished within the time limit"));
        QA.Finish(GetWorld());
        return;
    }
    if (FreshWitnessId)
    {
        if (!FreshInspectorId)
        {
            auto* Inspector = G[FreshWitnessId]->SearchLeader();
            if (!Inspector || !Inspector->bFanningOut) return;
            for (int32 I = 1; I <= 4; ++I)
                if (G[I] == Inspector) FreshInspectorId = I;
            if (!FreshInspectorId) return;
            Restart = Time;
            UE_LOG(LogTemp,Display,TEXT("Formation reinspection %.2fs near %s"),Time,*FreshPoint.ToString());
            QA.Check(Inspector->bInspecting && FVector::Dist2D(Inspector->GetActorLocation(),FreshPoint) <= 30.1 &&
                Inspector->SearchSecondsLeft() > 17.9,TEXT("the first arrival starts a full inspection and search at the new report"));
        }
        auto* Inspector = G[FreshInspectorId];
        if (Inspector->bFanningOut)
        {
            Seen = Inspector->SearchCoverageCount();
            bFreshHeading |= Inspector->SearchLeg == 0 && !Inspector->bInspecting && Inspector->InitialSearchHeading().Y > .99 &&
                (Inspector->SearchDestination()-FreshPoint).GetSafeNormal2D().Y > .65;
            for (int32 I = 1; I <= 4; ++I)
                bSharedAgain &= G[I]->SearchLeader() == Inspector && G[I]->SearchPartyId() == Id &&
                    G[I]->LastSeenLocation().Equals(FreshPoint,.1) && G[I]->SearchCoverageCount() == Seen &&
                    FMath::Abs(G[I]->SearchSecondsLeft()-Inspector->SearchSecondsLeft()) < .1f;
        }
        else
        {
            QA.Check(bFreshHeading,TEXT("first renewed leg follows the new travel direction"));
            QA.Check(bSharedAgain && Seen > 45,TEXT("all four guards rebuilt and shared fresh coverage"));
            QA.Check(FMath::Abs(Time-Restart-OrcenTuning().SearchTime) < .1f && !Reporter->SearchPartyId() && !Lead->SearchPartyId() &&
                !G[3]->SearchPartyId() && !G[4]->SearchPartyId(),TEXT("new deadline expires once for the whole group"));
            QA.Finish(GetWorld());
        }
        return;
    }
    if (!Lead->bFanningOut)
    {
        if (Start <= 0.f) return;
        QA.Check(false,TEXT("two late joins and an independent sighting before the search expired"));
        QA.Finish(GetWorld());
        return;
    }
    int32 Members = 1;
    for (int32 I = 1; I <= 4; ++I)
    {
        if (I == LeadId || G[I]->SearchPartyId() != Id || !G[I]->bFanningOut) continue;
        ++Members;
        bConsistent &= G[I]->SearchLeader() == Lead && G[I]->SearchCoverageCount() == Lead->SearchCoverageCount() &&
            FMath::Abs(G[I]->SearchSecondsLeft()-Lead->SearchSecondsLeft()) < .1f;
    }
    bConsistent &= Lead->IsSearchLeader() && !Lead->bCoordinating && Lead->SearchPartyId() == Id &&
        Lead->SearchCoverageCount() >= Seen && Lead->InitialSearchHeading().X > .99 &&
        Lead->LastSeenLocation().Equals(Center,.1);
    Seen = Lead->SearchCoverageCount();
    if (GroupSize != Members)
    {
        GroupSize = Members;
        Pause = Time;
        bStationary = true;
        for (int32 I = 1; I <= Members; ++I)
        {
            AtPause[I] = G[I]->GetActorLocation();
            UE_LOG(LogTemp,Display,TEXT("Formation %.2fs group %d guard %d heading %.1f at %s goal %s"),
                Time,Members,I,G[I]->InitialSearchHeading().Rotation().Yaw,*AtPause[I].ToString(),
                *G[I]->SearchDestination().ToString());
        }
        if (Members == 2)
        {
            Start = Time;
            QA.Check(Lead->IsSearchLeader() && Reporter->SearchLeader() == Lead && Lead->bInspecting &&
                Lead->SearchPartyId() == Id && FVector::Dist2D(AtPause[LeadId],Center) <= 30.1 &&
                FVector::Dist2D(AtPause[ReporterId],Center) > 30.1,
                TEXT("the first responding guard takes over and inspects the original report"));
            InitialGoal = Reporter->SearchDestination();
            QA.Check(Reporter->InitialSearchHeading().X < -.99 && (InitialGoal-Center).GetSafeNormal2D().X < -.86,
                TEXT("single helper takes the opposite route"));
        }
        if (Members == 3)
        {
            RevisedGoal = Reporter->SearchDestination();
            RevisedHeading = Reporter->InitialSearchHeading();
            RevisedTargets = Reporter->SearchExpected;
            const FVector Other = G[3]->InitialSearchHeading();
            QA.Check(AtPause[ReporterId].X < -260. && AtPause[LeadId].X > 20.,
                TEXT("both guards already moving apart before late arrival"));
            QA.Check(FMath::Abs(RevisedHeading.X+.5)<.01 && FMath::Abs(Other.X+.5)<.01 && RevisedHeading.Y*Other.Y < -.7,
                TEXT("two helpers split to plus and minus 120 degrees"));
            QA.Check(FVector::Dist2D(InitialGoal,RevisedGoal) > 150. &&
                FVector::DotProduct((RevisedGoal-Center).GetSafeNormal2D(),RevisedHeading) > .86 &&
                FVector::DotProduct((G[3]->SearchDestination()-Center).GetSafeNormal2D(),Other) > .86,
                TEXT("new assignments change real destinations on both sides"));
            QA.Check(Lead->SearchDestination().Equals(PreviousLeadGoal,.1),
                TEXT("new helper does not reroute the moving leader"));
        }
        if (Members == 4)
        {
            QA.Check(bTurned,TEXT("original witness moved toward the revised sector and entered it or covered its targets"));
            int32 Mask = 0;
            bool bDirected = true;
            for (int32 I = 1; I <= 4; ++I)
            {
                if (I == LeadId) continue;
                const FVector H = G[I]->InitialSearchHeading();
                Mask |= H.Y > .99 ? 1 : H.Y < -.99 ? 2 : H.X < -.99 ? 4 : 0;
                bDirected &= FVector::DotProduct((G[I]->SearchDestination()-Center).GetSafeNormal2D(),H) > .86;
            }
            QA.Check(Mask == 7 && bDirected,TEXT("three helpers take distinct 90, 180 and 270 degree routes"));
        }
    }
    PreviousLeadGoal = Lead->SearchDestination();
    if (Pause > 0.f)
    {
        bool bAny = false, bAll = true;
        for (int32 I = 1; I <= GroupSize; ++I)
        {
            if (I == LeadId) continue;
            bAny |= G[I]->bCoordinating;
            bAll &= G[I]->bCoordinating;
            if (G[I]->bCoordinating)
                bStationary &= FVector::Dist2D(AtPause[I],G[I]->GetActorLocation()) < 15.;
        }
        if (Time-Pause < .30f) bStationary &= bAll;
        if (!bAny)
        {
            UE_LOG(LogTemp,Display,TEXT("Formation %d resumed after %.3fs"),GroupSize,Time-Pause);
            QA.Check(bStationary && Time-Pause > .32f && Time-Pause < .50f,
                TEXT("helpers pause together for about 0.4 seconds"));
            if (GroupSize == 3)
                QA.Check(FVector::Dist2D(Lead->GetActorLocation(),AtPause[LeadId]) > 45.,
                    TEXT("leader continues walking while helpers pause"));
            if (GroupSize == 4) FullGroup = Time;
            Pause = -1.f;
        }
    }
    if (GroupSize == 3 && Pause < 0.f)
    {
        const FVector Now = Reporter->GetActorLocation();
        const bool bOnAssignment = Reporter->SearchDestination().Equals(RevisedGoal,.1);
        bMoved |= bOnAssignment &&
            FVector::DotProduct(Now-AtPause[ReporterId],(RevisedGoal-AtPause[ReporterId]).GetSafeNormal2D()) > 140.;
        // A route can finish early when the team has seen every point it was meant to check.
        if (bMoved && !bTurned)
        {
            bTurned = FVector::DotProduct((Now-Center).GetSafeNormal2D(),RevisedHeading) > .86 ||
                (!RevisedTargets.IsEmpty() && !RevisedTargets.ContainsByPredicate(
                    [Lead](FVector Point) { return !Lead->SearchCellSeen(Point); }));
        }
    }
    if (FullGroup < 0.f || Time - FullGroup < 1.f) return;
    OrcenTuning().AlertRadius = 600.f;
    // Find an unobstructed sighting for a helper who is out of earshot of
    // the lead. Use the actual formation so frame-rate variation is harmless.
    const FVector Hideout = GetActorLocation();
    for (int32 I = 1; I <= 4; ++I)
    {
        if (I == LeadId) continue;
        auto* Witness = G[I];
        if (Witness->GetDistanceTo(Lead) <= OrcenTuning().AlertRadius) continue;
        for (const FVector& Spot : {FVector(-340,0,98),FVector(340,0,98),FVector(0,-430,98),FVector(0,430,98)})
        {
            const FVector ToSpot = Spot - Lead->GetActorLocation();
            // A helper heading for a stair can already be beyond detection
            // range even with an unobstructed sight line across the aisle.
            const FVector WitnessDelta = Spot-Witness->GetActorLocation();
            if (ToSpot.Size2D() < 300. || WitnessDelta.SizeSquared() < FMath::Square(230.) ||
                !OrcenVision::Evaluate(WitnessDelta.GetSafeNormal2D(),WitnessDelta).bFocused) continue;
            SetActorLocation(Spot);
            if (!Witness->HasSight(this) || (Lead->HasSight(this) &&
                OrcenVision::Evaluate(Lead->GetActorForwardVector(),ToSpot).Rate > 0.f)) continue;
            QA.Check(bConsistent && Seen > 0,TEXT("same leader, report and accumulated coverage through both joins"));
            QA.Check(FMath::Abs(Time-Start+Lead->SearchSecondsLeft()-OrcenTuning().SearchTime) < .1f,
                TEXT("membership changes did not restart or extend the first search"));
            FreshPoint = Spot;
            UE_LOG(LogTemp,Display,TEXT("Formation %.2fs guard %d saw player at %s, %.1f cm from leader"),
                Time,I,*FreshPoint.ToString(),Witness->GetDistanceTo(Lead));
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            GetCharacterMovement()->Velocity = FVector(0,380,0);
            Witness->SetActorRotation((Spot-Witness->GetActorLocation()).Rotation());
            const float Left = Lead->SearchSecondsLeft();
            // Losing a helper shrinks the outer radius. The old team's
            // checked cells in the central square should all survive.
            TArray<FVector> Checked;
            for (int32 X = -5; X <= 5; ++X)
                for (int32 Y = -5; Y <= 5; ++Y)
                {
                    const FVector Cell = Center + FVector(X*100.,Y*100.,0.);
                    if (Lead->SearchCellSeen(Cell)) Checked.Add(Cell);
                }
            // Give the separated helper enough time for a fresh sighting.
            Witness->UpdateEnemy(OrcenTuning().SearchDetectTime * 2.f,this);
            QA.Check(Witness->bHasContact && Witness->IsSearchLeader() && Witness->SearchPartyId() != Id,
                TEXT("the distant helper starts a separate pursuit on seeing the moving target"));
            Lead->AdvanceSearchClock(.12f);
            QA.Check(Lead->IsSearchLeader() && Lead->SearchPartyId() == Id && Lead->bFanningOut &&
                !Lead->bHasContact && !Lead->IsListening() && Lead->LastKnown.Equals(Center,.1) &&
                FMath::IsNearlyEqual(Lead->SearchSecondsLeft(),Left-.12f,.001f) && !Checked.IsEmpty() &&
                !Checked.ContainsByPredicate([Lead](FVector P){ return !Lead->SearchCellSeen(P); }),
                TEXT("the unheard lead keeps searching the old report with its original map and deadline"));
            // Put the full formation in earshot for a second, explicit
            // call, then let the original controllers regroup and inspect.
            OrcenTuning().AlertRadius = 3500.f;
            Witness->CallNearby();
            Id = Witness->SearchPartyId();
            FreshWitnessId = I;
            for (int32 J = 1; J <= 4; ++J)
                QA.Check(G[J]->SearchLeader() == Witness && G[J]->SearchPartyId() == Id &&
                    G[J]->bAlerted && !G[J]->bSearching && !G[J]->bCoordinating && !G[J]->bScanning &&
                    !G[J]->bFanningOut && !G[J]->bInspecting && G[J]->SearchCoverageCount() == 0 &&
                    G[J]->SearchSecondsLeft() == 0.f && G[J]->InitialSearchHeading().Y > .99 &&
                    (J == I || (G[J]->IsListening() && G[J]->ReportSourceId() == I)) &&
                    G[J]->LastSeenLocation().Equals(Spot,.1) && G[J]->SearchDestination().Equals(Spot,.1),
                    *FString::Printf(TEXT("guard %d joins the fresh pursuit in earshot of the witness"),J));
            // Isolate the expiry assertion from further genuine sightings.
            // A four-person sweep can now reach both ends of the courtyard.
            SetActorLocation(FVector(3000,-1550,98));
            GetCharacterMovement()->DisableMovement();
            return;
        }
    }
    SetActorLocation(Hideout);
}
#endif
