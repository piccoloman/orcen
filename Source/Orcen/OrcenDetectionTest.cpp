#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

// Step the actual observer once per game frame. Keep the other guards out
// of the sight test so a second witness cannot confirm on their behalf.
void AOrcenFighter::RunDetectionTest()
{
    static int32 Frame = 0, Failures = 0, Stage = 0;
    static float Exposure = 0.f;
    static bool bPrivate = true;
    static FVector Prior, AllyPrior;
    static TWeakObjectPtr<AOrcenFighter> FirstPlayer;
    if (++Frame < 4) return;
    AOrcenFighter* G[8] = {};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->GuardId > 0 && It->GuardId <= 7) G[It->GuardId] = *It;
    auto Check = [](bool bOK, const TCHAR* What)
    {
        if (!bOK) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_DETECTION_TEST %s %s"),bOK ? TEXT("ok") : TEXT("FAIL"),What);
    };
    auto Finish = []()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_DETECTION_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    for (int32 I = 1; I <= 7; ++I)
        if (!G[I])
        {
            Check(false,TEXT("seven enemies available"));
            Finish();
            return;
        }
    auto Place = [](AOrcenFighter* Guard, FVector Point, double Yaw)
    {
        Guard->SetAction(EOrcenAction::Idle);
        Guard->ConsumeMovementInputVector();
        Guard->GetCharacterMovement()->StopMovementImmediately();
        Guard->SetActorLocationAndRotation(Point,FRotator(0,Yaw,0));
    };
    if (Stage == 4)
    {
        if (FirstPlayer.Get() == this) return;
        SetActorLocation(G[1]->GetActorLocation()+FVector(110,0,0));
        G[1]->UpdateEnemy(.05f,this);
        Check(!G[1]->bRecognizedPlayer && !G[1]->bHasContact && G[1]->DetectionProgress() > 0.f,
            TEXT("a new encounter starts with no recognition"));

        // 15:14:57 at 94.70 s. The heavy was still out of range when
        // the caster died. Compare a witness, a guard looking away, one
        // behind the pier and observers who see only half of the pair.
        Place(this,{1480.531,-20.095,98.15},166.);
        GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        bCrouchedStance=true;
        Place(G[4],{1400.,0.,98.15},180.);
        G[4]->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Place(G[3],{352.416,1050.,98.15},0.);
        Place(G[2],{450.,1050.,98.15},0.);
        Place(G[1],{1100.,-300.,98.15},180.);
        Place(G[5],{300.,725.,98.15},-35.);
        Place(G[6],{850.,-150.,98.15},13.);
        Place(G[7],{1520.,210.,98.15},-36.);
        const auto InView = [](const AOrcenFighter* Guard, const AOrcenFighter* Target)
        {
            return OrcenVision::Evaluate(Guard->GetActorForwardVector(),Target->GetActorLocation()-Guard->GetActorLocation()).Rate>0.f;
        };
        Check(!InView(G[3],G[4]) && InView(G[2],G[4]) && !InView(G[2],this) &&
            !G[5]->HasSight(this) && G[6]->HasSight(this) && InView(G[7],this) && !InView(G[7],G[4]),
            TEXT("kill witnesses staged across the sight limit and behind the pier"));
        Attack();
        Advance(OrcenTuning().TakedownDuration*TakedownImpactFraction-.01f,this);
        Check(G[4]->IsHeld() && !G[6]->bRecognizedPlayer && !G[6]->bAlerted,
            TEXT("the hold alone does not skip recognition"));
        Advance(.02f,this);
        Check(!G[4]->IsAlive() && G[6]->bRecognizedPlayer && G[6]->bHasContact &&
            G[6]->LastKnown.Equals(GetActorLocation(),.1) && G[6]->HasSeenBody(G[4]),
            TEXT("a visible takedown identifies the killer on impact without a perception tick"));
        for (int32 I : {1,2,3,5,7})
            Check(!G[I]->bRecognizedPlayer && !G[I]->bHasContact,
                TEXT("an incomplete view or a report alone does not identify the killer"));
        Check(G[1]->bAlerted,TEXT("the witness still calls a guard facing away"));

        // The same heavy now sees a direct knife fight clearly. Step no
        // perception between the ordinary hit and the killing blow.
        Advance(1.f,this);
        Place(G[1],{1340.,-20.,98.15},0.);
        Place(G[3],{940.,300.,98.15},-30.);
        Place(G[7],{1100.,-150.,98.15},20.);
        G[7]->BeginRally();
        auto SentryPost = [&](const FOrcenGuardPost& Entry){ return Entry.Guard.Get()==G[1]; };
        G[1]->HP=2.f*OrcenTuning().KnifeDamage;
        Attack();
        Advance(.6f,this);
        Check(G[1]->HP==OrcenTuning().KnifeDamage && !G[3]->bRecognizedPlayer && !G[3]->bHasContact,
            TEXT("a nonlethal cut gives bystanders no instant recognition"));
        Check(G[7]->Priest.Posts.ContainsByPredicate(SentryPost) &&
            G[7]->Priest.UncheckedPosts.ContainsByPredicate(SentryPost),
            TEXT("the wounded sentry's duty posts remain candidates for a rally"));
        Attack();
        Advance(.2f,this);
        Check(!G[1]->IsAlive() && G[3]->bRecognizedPlayer && G[3]->bHasContact &&
            G[3]->LastKnown.Equals(GetActorLocation(),.1),
            TEXT("a visible fatal knife strike immediately confirms the attacker"));
        Check(G[7]->HasSeenBody(G[1]) && G[7]->bHasContact &&
            !G[7]->Priest.Posts.ContainsByPredicate(SentryPost) &&
            !G[7]->Priest.UncheckedPosts.ContainsByPredicate(SentryPost),
            TEXT("the priest removes a witnessed casualty's posts at impact before any later body scan"));
        Finish();
        return;
    }
    const FVector Close(-830,520,98.15), Covered(-375,520,98.15);
    if (Frame == 4)
    {
        FirstPlayer = this;
        Check(OrcenTuning().DetectTime == .5f && OrcenTuning().SearchDetectTime == .25f,
            TEXT("default first sight delays"));
        for (int32 I = 1; I <= 7; ++I)
        {
            G[I]->SetActorTickEnabled(false);
            Place(G[I],{2000.,I*110.,98.15},0.);
        }
        {
            using namespace OrcenVision;
            const FOrcenTuning Defaults;
            const auto Matches = [&](ECone Cone, float Distance, float Angle, float Rate)
            {
                const auto Values = GetCone(Cone,Defaults);
                return Values.Distance==Distance && Values.Angle==Angle && Values.Rate==Rate;
            };
            Check(Matches(ECone::Normal,1450.f,135.f,1.f) && Matches(ECone::Long,2400.f,10.f,.6f) &&
                Matches(ECone::Peripheral,500.f,160.f,.75f) && Matches(ECone::Close,150.f,180.f,1.f),
                TEXT("the four vision cones expose independent default ranges, angles and recognition rates"));
            const auto AimAt = [](double Distance, double Degrees) { return FRotator(0.,Degrees,0.).Vector()*Distance; };
            const auto IsView = [&](double Distance, double Degrees, float Rate, bool bFocused)
            {
                const auto View = Evaluate(FVector::ForwardVector,AimAt(Distance,Degrees),Defaults);
                return View.Rate==Rate && View.bFocused==bFocused;
            };
            Check(IsView(1449.,65.,1.f,true) && IsView(1451.,65.,0.f,false) && IsView(1200.,69.,0.f,false),
                TEXT("normal vision ends at its own distance and angle"));
            Check(IsView(2399.,5.,.6f,false) && IsView(2399.,-5.,.6f,false) && IsView(2401.,0.,0.f,false) &&
                IsView(1800.,5.1,0.f,false) && IsView(1800.,-5.1,0.f,false),
                TEXT("long vision stays narrow and detects more slowly beyond normal range"));
            Check(IsView(499.,79.,.75f,false) && IsView(501.,79.,0.f,false) && IsView(300.,81.,0.f,false),
                TEXT("peripheral vision extends wider than normal only at short range"));
            Check(IsView(149.,89.,1.f,true) && IsView(151.,89.,0.f,false) && IsView(120.,91.,0.f,false),
                TEXT("close focused vision reaches almost to either shoulder without seeing behind"));
            const FVector Above(0.,0.,100.);
            Check(Evaluate(FVector::ForwardVector,FVector(2200.,0.,800.),Defaults).Rate==.6f &&
                Evaluate(FVector::ForwardVector,FVector(2200.,0.,1100.),Defaults).Rate==0.f &&
                Evaluate(FVector::ForwardVector,AimAt(140.,89.)+Above,Defaults).Rate==0.f &&
                Evaluate(FVector::ForwardVector,AimAt(495.,79.)+Above,Defaults).Rate==0.f &&
                Evaluate(FVector::ForwardVector,AimAt(1449.,65.)+Above,Defaults).Rate==0.f,
                TEXT("vertical separation counts toward the actual three-dimensional cone range"));
            FOrcenTuning Tuned = Defaults;
            Tuned.SightRate = .4f;
            Tuned.CloseSightRate = .5f;
            Tuned.PeripheralSightRate = 1.4f;
            const auto Overlap = Evaluate(FVector::ForwardVector,AimAt(120.,0.),Tuned);
            Check(IsView(120.,0.,1.f,true) && Overlap.Rate==1.4f && Overlap.bFocused &&
                Evaluate(FVector::ForwardVector,AimAt(450.,75.),Tuned).Rate==1.4f &&
                !Evaluate(FVector::ForwardVector,AimAt(450.,75.),Tuned).bFocused,
                TEXT("overlapping cones take only the highest tuned rate and preserve independent focus"));
        }
        {
            // Use actual perception in the open central aisle, with the
            // observer in recovery so they don't turn into another cone.
            auto* Probe = G[3];
            const FTransform Saved = Probe->GetActorTransform();
            const FVector Eye(-1680.,0.,98.15), Long(220.,0.,98.15);
            const FVector Peripheral(-1380.,0.,98.15), Normal(-900.,0.,98.15), Near(-1560.,0.,98.15);
            const auto Observe = [&](FVector At, FVector Seen, double Yaw, float Dt)
            {
                Place(Probe,At,Yaw);
                Probe->SetAction(EOrcenAction::Recovery,2.f);
                Place(this,Seen,0.);
                Probe->UpdateEnemy(Dt,this);
            };
            const auto Progress = [&](float Expected)
            {
                return FMath::IsNearlyEqual(Probe->DetectionProgress(),Expected,.001f) &&
                    !Probe->bRecognizedPlayer && !Probe->bHasContact;
            };
            TGuardValue<float> NoCalls(OrcenTuning().AlertRadius,0.f);
            bCrouchedStance = false;
            Observe(Eye,Long,0.,.2f);
            Check(Probe->HasSight(this) && Progress(.24f),TEXT("an unobstructed long sighting builds partial recognition at 60 percent"));
            Observe({-780.,520.,98.15},{-420.,520.,98.15},0.,.05f);
            Check(!Probe->HasSight(this) && Progress(0.f),TEXT("a pier resets partial recognition even inside overlapping view cones"));
            Observe(Eye,Long,0.,.2f);
            const bool bLong = Progress(.24f);
            Observe(Eye,Peripheral,75.,.2f);
            const bool bPeripheral = Progress(.54f);
            Observe(Eye,Normal,52.,.1f);
            const bool bNormal = Progress(.74f);
            Observe(Eye,Near,86.,.05f);
            const bool bClose = Progress(.84f);
            Observe(Eye,Near,0.,.05f);
            Check(bLong && bPeripheral && bNormal && bClose && Progress(.94f),
                TEXT("recognition carries across all four cones without stacking in their shared area"));
            Observe(Eye,Near,0.,.031f);
            Check(Probe->bRecognizedPlayer && Probe->bHasContact && Probe->LastSeenLocation().Equals(Near,.1),
                TEXT("the accumulated live exposure eventually identifies the player"));
            Observe(Eye,Near,180.,.05f);
            Check(!Probe->bHasContact && Probe->bRecognizedPlayer && Probe->DetectionProgress()==0.f &&
                Probe->LastSeenLocation().Equals(Near,.1),TEXT("leaving every cone breaks visual contact and preserves only the last sighting"));
            Probe->EndSearch();
            Probe->bRecognizedPlayer = false;
            Probe->Awareness = 0.f;
            {
                TGuardValue<float> FasterLong(OrcenTuning().LongSightRate,1.4f);
                Observe(Eye,Normal,0.,.1f);
                Check(Progress(.28f),TEXT("live overlapping vision uses the faster customized rate only"));
            }
            Probe->EndSearch();
            Probe->Awareness = 0.f;
            constexpr double PeripheralYaw = 79.;
            constexpr float FirstLook = .0125f;
            const FVector PierEye(-780.,520.,98.15), PierHidden(-420.,520.,98.15);
            const auto FacingError = [&]() { return FMath::Abs(FRotator::NormalizeAxis(Probe->GetActorRotation().Yaw)); };
            const auto TurnedPartway = [&]()
            {
                const double Turn = PeripheralYaw-FacingError();
                return Turn > .25 && Turn <= FirstLook*Probe->GuardFacingRate()+.1;
            };
            {
                const FVector SavedHome = Probe->Home, SavedPatrolEnd = Probe->PatrolEnd;
                const FRotator SavedHomeFacing = Probe->HomeFacing;
                auto PausePatrol = [&](FVector At)
                {
                    Place(Probe,At,PeripheralYaw);
                    Probe->Home = Probe->PatrolEnd = At;
                    Probe->HomeFacing = Probe->GetActorRotation();
                };
                PausePatrol(Eye);
                Place(this,Peripheral,0.);
                Probe->UpdateEnemy(FirstLook,this);
                Check(Probe->HasSight(this) && TurnedPartway() && Progress(.75f*FirstLook/OrcenTuning().DetectTime),
                    TEXT("an idle patroller starts a bounded turn toward a peripheral glimpse without identifying the player"));
                PausePatrol(PierEye);
                Place(this,PierHidden,0.);
                Probe->UpdateEnemy(.05f,this);
                Check(!Probe->HasSight(this) && Progress(0.f) && FMath::IsNearlyEqual(FacingError(),PeripheralYaw,.1),
                    TEXT("losing the view behind stone resets patrol suspicion and gives no visual turn"));

                PausePatrol(Eye);
                Place(this,Peripheral,0.);
                float ExposureProgress = 0.f;
                bool bTimed = true, bFocused = false;
                for (int32 I=0; I<32 && !Probe->bHasContact; ++I)
                {
                    const auto View = OrcenVision::Evaluate(Probe->GetActorForwardVector(),Peripheral-Eye);
                    ExposureProgress += .02f*View.Rate/OrcenTuning().DetectTime;
                    bFocused |= View.bFocused;
                    Probe->UpdateEnemy(.02f,this);
                    if (ExposureProgress < .999f) bTimed &= Progress(ExposureProgress);
                }
                Check(bTimed && bFocused && ExposureProgress>=.999f && Probe->bHasContact && Probe->LastSeenLocation().Equals(Peripheral,.1),
                    TEXT("a patroller brings the glimpse into focus but still needs uninterrupted exposure to recognize a stranger"));
                Probe->EndSearch();
                Probe->Home = SavedHome;
                Probe->PatrolEnd = SavedPatrolEnd;
                Probe->HomeFacing = SavedHomeFacing;
                Probe->bRecognizedPlayer = false;
                Probe->Awareness = 0.f;
            }
            {
                auto* Lead = G[6];
                const FTransform LeadPost = Lead->GetActorTransform();
                TGuardValue<float> PartnerCallRange(OrcenTuning().AlertRadius,400.f);
                const FVector Report = Eye+FVector(175.,0.,0.);
                const FVector Lost = Eye-FVector(420.,0.,0.);
                // These frame-four poses stand on the aisle. The newly
                // spawned player can still carry falling movement mode.
                GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                struct FSearchSight { FVector Position; double Yaw; bool bFocused; };
                const FSearchSight Cases[] = {
                    {Long,0.,false}, {Peripheral,75.,false}, {Normal,52.,true}, {Near,86.,true}
                };
                const auto StartFamiliarSweep = [&]()
                {
                    Probe->LeaveSearch();
                    Lead->LeaveSearch();
                    Probe->bRecognizedPlayer = false;
                    Probe->Awareness = 0.f;
                    Place(Probe,Eye,0.);
                    Place(Lead,Report,0.);
                    Place(this,Report,0.);
                    Lead->Alert(this);
                    Observe(Eye,Report,0.,.51f);
                    Observe(Eye,Lost,0.,.05f);
                    Lead->UpdateEnemy(.30f,this);
                    return Lead->SearchPartyId();
                };
                for (const FSearchSight& Case : Cases)
                {
                    const int32 SweepId = StartFamiliarSweep();
                    const auto InCone = OrcenVision::Evaluate(FRotator(0.,Case.Yaw,0.).Vector(),Case.Position-Eye);
                    Check(SweepId>0 && Probe->bRecognizedPlayer && Probe->bFanningOut && Probe->SearchLeader()==Lead &&
                        Probe->LastSeenLocation().Equals(Report,.1) && Lead->LastSeenLocation().Equals(Report,.1) &&
                        InCone.Rate>0.f && InCone.bFocused==Case.bFocused,
                        TEXT("a familiar helper starts in a live shared sweep with the intended sight cone"));
                    if (InCone.Rate <= 0.f) continue;

                    if (Case.bFocused)
                    {
                        Observe(Eye,Case.Position,Case.Yaw,.005f);
                        Check(Probe->bHasContact && Probe->LastSeenLocation().Equals(Case.Position,.1) && !Probe->IsCheckingGlimpse(),
                            TEXT("a familiar target in focused normal or close vision confirms on the first clear frame"));
                        continue;
                    }
                    const auto SharedReportIsIntact = [&]()
                    {
                        return !Probe->bHasContact && Probe->bFanningOut && Probe->SearchLeader()==Lead &&
                            Probe->SearchPartyId()==SweepId && Probe->LastSeenLocation().Equals(Report,.1) &&
                            Lead->SearchPartyId()==SweepId && Lead->LastSeenLocation().Equals(Report,.1);
                    };
                    Observe(Eye,Case.Position,Case.Yaw,.10f);
                    const bool bGroundedBrief = GetCharacterMovement()->IsMovingOnGround();
                    const bool bBriefStayedPrivate = Probe->HasSight(this) && SharedReportIsIntact() && !Probe->IsCheckingGlimpse();
                    Observe(Eye,Lost,Case.Yaw,.01f);
                    const bool bReportPreserved = SharedReportIsIntact();
                    const FVector Goal = Probe->SearchDestination();
                    const bool bLostToPrivateGlimpse = bBriefStayedPrivate && bReportPreserved && Probe->DetectionProgress()==0.f &&
                        Probe->IsCheckingGlimpse() && Goal.Equals(Case.Position,.1);
                    if (!bLostToPrivateGlimpse)
                        UE_LOG(LogTemp,Display,TEXT("Outer-cone glimpse rate %.2f grounded %d private before loss %d report preserved %d "
                            "checking %d progress %.3f glimpse goal %s active destination %s expected %s"),
                            InCone.Rate,bGroundedBrief,bBriefStayedPrivate,bReportPreserved,Probe->IsCheckingGlimpse(),
                            Probe->DetectionProgress(),*Probe->Glimpse.Goal.ToString(),*Goal.ToString(),*Case.Position.ToString());
                    Check(bLostToPrivateGlimpse,
                        TEXT("losing a brief long or peripheral sighting sends only the familiar helper to check it"));
                    const float ConfirmDelay = OrcenTuning().SearchDetectTime/InCone.Rate;
                    Observe(Eye,Case.Position,Case.Yaw,ConfirmDelay-.02f);
                    Check(SharedReportIsIntact() && Probe->DetectionProgress()>0.f && Probe->DetectionProgress()<1.f,
                        TEXT("a familiar helper still needs uninterrupted outer-cone exposure after losing sight"));
                    Observe(Eye,Case.Position,Case.Yaw,.025f);
                    Check(Probe->bHasContact && Probe->LastSeenLocation().Equals(Case.Position,.1) && !Probe->IsCheckingGlimpse(),
                        TEXT("sustained long or peripheral vision confirms after the rate-adjusted search delay"));
                }
                const int32 TurningSweep = StartFamiliarSweep();
                Lead->AdvanceSearchClock(1.25f);
                Place(Probe,Eye,PeripheralYaw);
                Place(this,Peripheral,0.);
                Probe->UpdateEnemy(FirstLook,this);
                Check(TurningSweep>0 && Probe->bFanningOut && Probe->bRecognizedPlayer && !Probe->bHasContact &&
                    Probe->DetectionProgress()>0.f && TurnedPartway() && Lead->LastSeenLocation().Equals(Report,.1),
                    TEXT("a familiar searcher turns toward the peripheral clue without snapping or replacing the shared report"));

                Place(Probe,PierEye,PeripheralYaw);
                Place(this,PierHidden,0.);
                // Hold the planned search scan still to isolate steering
                // due to the obscured player, independently of route facing.
                Probe->bScanning = true;
                Probe->ScanYaw = PeripheralYaw;
                Probe->ScanFocus = 0.;
                Probe->ScanDuration = .5f;
                Probe->LegElapsed = 0.f;
                Probe->UpdateEnemy(.02f,this);
                Check(!Probe->HasSight(this) && !Probe->bHasContact && Probe->DetectionProgress()==0.f &&
                    FMath::IsNearlyEqual(FacingError(),PeripheralYaw,.1) && Probe->IsSearchLeader() &&
                    Probe->SearchPartyId()!=TurningSweep && Lead->SearchPartyId()==TurningSweep &&
                    Probe->LastSeenLocation().Equals(Report,.1) && Lead->LastSeenLocation().Equals(Report,.1),
                    TEXT("stone cuts off the searcher's visual turn and leaves the party report alone"));

                Probe->bScanning = false;
                Place(Probe,Eye,PeripheralYaw);
                Place(this,Peripheral,0.);
                bool bConfirmedInFocus = false;
                for (int32 I=0; I<16 && !Probe->bHasContact; ++I)
                {
                    const bool bWasFocused = OrcenVision::Evaluate(Probe->GetActorForwardVector(),Peripheral-Eye).bFocused;
                    Probe->UpdateEnemy(.02f,this);
                    bConfirmedInFocus = bWasFocused && Probe->bHasContact;
                }
                Check(bConfirmedInFocus && Probe->LastSeenLocation().Equals(Peripheral,.1),
                    TEXT("turning the familiar player into focused view permits a confirmed sighting"));
                Probe->LeaveSearch();
                Lead->LeaveSearch();
                Probe->bRecognizedPlayer = Lead->bRecognizedPlayer = false;
                Lead->Awareness = 0.f;
                Lead->SetAction(EOrcenAction::Idle);
                Lead->SetActorTransform(LeadPost);
            }
            Probe->SetAction(EOrcenAction::Idle);
            Probe->Awareness = 0.f;
            Probe->SetActorTransform(Saved);
        }
        // Listen from behind. The same 360 cm gap crosses an ally in the
        // aisle, then the western pier. Closer pairs straddle its corner.
        auto Heard = [&](FVector Ear, FVector Step, bool bRoll, bool bSneak=false)
        {
            G[2]->LeaveSearch();
            Place(G[2],Ear,(Ear-Step).Rotation().Yaw);
            Place(this,Step,0.);
            bCrouchedStance = bSneak;
            if (bRoll) SetAction(EOrcenAction::Roll,.5f);
            else GetCharacterMovement()->Velocity = FVector(220.,0.,0.);
            G[2]->UpdateEnemy(.01f,this);
            return G[2]->bSearching && !G[2]->bRecognizedPlayer && G[2]->LastKnown.Equals(Step);
        };
        const FVector Ear(-780.,520.,98.15), Step(-420.,520.,98.15);
        const FVector Corner(-762.,548.,98.15), Near(-628.,682.,98.15);
        Place(G[1],{-600.,0.,98.15},0.);
        Check(Heard({-780.,0.,98.15},{-420.,0.,98.15},false),
            TEXT("an intervening fighter does not muffle footsteps in the open aisle"));
        Check(!Heard(Ear,Step,false) && !Heard(Ear,Step,true),
            TEXT("solid stone muffles ordinary steps and rolls at 3.6 metres"));
        const FVector Mid(-570.,682.,98.15);
        Check(!Heard(Corner,Mid,false) && Heard(Corner,Mid,true),
            TEXT("a muffled roll still carries farther than a muffled footstep"));
        Check(Heard(Corner,Near,false) && !G[2]->HasSight(this) && !Heard(Corner,Near,false,true),
            TEXT("footsteps carry around the corner within two metres unless crouched"));
        G[2]->LeaveSearch();
        Place(G[2],{2000.,220.,98.15},0.);
        Place(this,Close,0.);
        bCrouchedStance = false;
        Place(G[1],{-950,520,98.15},0.);
        Place(G[4],{-1150,520,98.15},180.);
        SetActorLocation(Close);
        G[1]->UpdateEnemy(.2f,this);
        Check(!G[1]->bHasContact && !G[4]->bAlerted && !G[1]->IsWindup() &&
            FMath::IsNearlyEqual(G[1]->DetectionProgress(),.4f,.001f),TEXT("close glimpse stays local"));
        SetActorLocation(Covered);
        G[1]->UpdateEnemy(.01f,this);
        Check(!G[1]->HasSight(this) && G[1]->DetectionProgress() == 0.f && !G[1]->bRecognizedPlayer,
            TEXT("the pier interrupts a glimpse without teaching recognition"));
        SetActorLocation(Close);
    }
    static constexpr int32 Id[] = {1,4,2,5};
    static constexpr float Delay[] = {.5f,.25f,1.f,.5f};
    auto* Observer = G[Id[Stage]];
    auto* Ally = G[Stage == 0 ? 4 : Stage == 3 ? 6 : 1];
    const float Dt = GetWorld()->GetDeltaSeconds();
    if (Stage == 3)
    {
        static float CheckTime = 0.f, Remaining = 0.f;
        static FVector Assigned, Report;
        static int32 Incident = 0;
        if (Remaining == 0.f)
        {
            // Let the lead finish assigning sectors, then interrupt only
            // this helper with a crouched player vanishing behind a pier.
            Ally->AdvanceSearchClock(.5f);
            Place(Observer,{-1080.,520.,98.15},0.);
            SetActorLocation(Close);
            Observer->UpdateEnemy(.016f,this);
            SetActorLocation(Covered);
            Observer->UpdateEnemy(.016f,this);
            Check(!Observer->IsCheckingGlimpse(),TEXT("a single flicker does not redirect a searcher"));
            Assigned = Observer->SearchDestination();
            Report = Ally->LastSeenLocation();
            Incident = Ally->SearchPartyId();
            Remaining = Ally->SearchSecondsLeft();
            SetActorLocation(Close);
            Observer->UpdateEnemy(.10f,this);
            Check(Observer->DetectionProgress()>0.f && !Observer->IsCheckingGlimpse(),
                TEXT("partial sight alone waits for confirmation"));
            SetActorLocation(Covered);
            Observer->UpdateEnemy(.01f,this);
            Check(Observer->IsCheckingGlimpse() && Observer->SearchDestination().Equals(Close,1.) &&
                Observer->DetectionProgress()==0.f && !Ally->IsCheckingGlimpse(),
                TEXT("only the witness investigates the last visible position"));
            return;
        }
        if (CheckTime>=0.f)
        {
            Ally->AdvanceSearchClock(Dt);
            Observer->UpdateEnemy(Dt,this);
            CheckTime+=Dt;
            bPrivate &= Observer->bSearching && !Observer->bAlerted && !Observer->bRecognizedPlayer &&
                !Observer->bHasContact && Observer->LastSeenLocation().Equals(Report) &&
                Ally->LastSeenLocation().Equals(Report) && Observer->SearchLeader()==Ally &&
                Observer->SearchPartyId()==Incident && !Ally->IsCheckingGlimpse();
            if (Observer->IsCheckingGlimpse() && CheckTime<4.f) return;
            Check(bPrivate && CheckTime>=.6f && FVector::Dist2D(Observer->GetActorLocation(),Close)<110.,
                TEXT("helper walks to the glimpse and looks around without changing the party report"));
            Check(!Observer->IsCheckingGlimpse() && Observer->SearchDestination().Equals(Assigned) &&
                FMath::IsNearlyEqual(Observer->SearchSecondsLeft(),Remaining-CheckTime,.002f) &&
                Observer->SearchSecondsLeft()==Ally->SearchSecondsLeft(),
                TEXT("helper resumes its assignment on the original shared deadline"));
            CheckTime=-1.f;
            // Replay the distance and relative viewing angle from 12:32:07
            // down the open aisle. The old ray crosses the raised font.
            const FVector Eye(1120.,0.,98.15), Gap(-1212.822,794.478,0.);
            Place(Observer,Eye,180.+178.36-Gap.Rotation().Yaw);
            SetActorLocation(Eye-FVector(Gap.Size(),0.,0.));
            Check(FMath::IsNearlyEqual(Observer->GetDistanceTo(this),1449.87f,.2f) && bCrouchedStance,
                TEXT("recreate crouching at the outer edge of sight"));
        }
    }
    if (Exposure == 0.f)
    {
        Prior = Observer->LastSeenLocation();
        AllyPrior = Ally->LastSeenLocation();
        bPrivate = !Observer->bRecognizedPlayer && Observer->HasSight(this);
    }
    Observer->UpdateEnemy(Dt,this);
    Exposure += Dt;
    if (Exposure < Delay[Stage] - .00001f)
    {
        bPrivate &= !Observer->bRecognizedPlayer && !Observer->bHasContact && !Observer->IsWindup() &&
            Observer->DetectionProgress() > 0.f && Observer->DetectionProgress() < 1.f &&
            Observer->LastSeenLocation().Equals(Prior) && Ally->LastSeenLocation().Equals(AllyPrior);
        if (Stage == 3) bPrivate &= Observer->IsBodySearch() && Ally->IsBodySearch();
        if (Stage == 0) bPrivate &= !Ally->bAlerted;
        return;
    }
    UE_LOG(LogTemp,Display,TEXT("Detection trial %d guard %d after %.4f s"),Stage+1,Id[Stage],Exposure);
    Check(bPrivate,TEXT("no premature identification, attack or shared location"));
    Check(Observer->bHasContact && Observer->bRecognizedPlayer && Observer->LastSeenLocation().Equals(GetActorLocation()),
        TEXT("the threshold frame confirms the player"));
    if (Stage == 0)
    {
        Check(Observer->IsWindup() && Ally->bAlerted && !Ally->bHasContact && !Ally->bRecognizedPlayer,
            TEXT("close confirmation permits an attack and calls an unidentified helper"));
        SetActorLocation(Close+FVector(15,0,0));
        Observer->UpdateEnemy(.001f,this);
        const FVector Report = GetActorLocation();
        Check(Observer->LastSeenLocation().Equals(Report) && Ally->IsListening() &&
            Ally->LastSeenLocation().Equals(Close),TEXT("continuous tracking belongs to the observer alone"));
        SetActorLocation(Covered);
        Observer->UpdateEnemy(.01f,this);
        Check(!Observer->bHasContact && Observer->LastSeenLocation().Equals(Report),
            TEXT("recognition does not reveal a player behind cover"));
        SetActorLocation(Close);
        Observer->UpdateEnemy(.001f,this);
        Check(Observer->bHasContact && Ally->LastSeenLocation().Equals(Close),TEXT("same guard recognizes on first clear frame"));
        Place(Ally,{-1250,0,98.15},180.);
        SetActorLocation(FVector(-1780,0,98.15));
        // The observer is otherwise tick-disabled during the helper trial.
        Observer->SetActorLocation({-375.,520.,98.15});
        Observer->UpdateEnemy(.01f,this);
    }
    else if (Stage == 1)
    {
        Check(Ally->LastSeenLocation().Equals(AllyPrior) && !Ally->bHasContact,
            TEXT("a helper's new sighting cannot overwrite another guard's recent personal observation"));
        Observer->EndSearch();
        Place(Ally,Ally->Home,0.);
        SetActorLocation(Ally->Home-FVector(330,0,0));
        Ally->UpdateEnemy(.05f,this);
        Check(!Ally->bHasContact && !Ally->bSearching && !Ally->bAlerted && Ally->bRecognizedPlayer,
            TEXT("returning to patrol retains recognition but requires facing the player"));
        bCrouchedStance = true;
        SetActorLocation(Ally->Home+FVector(320,0,0));
        Ally->UpdateEnemy(.001f,this);
        Check(Ally->bHasContact,TEXT("familiar crouched player is recognized after returning to patrol"));
        Ally->EndSearch();
        // Begin every rear crossing with real, continuous visual contact.
        // The caster hears the original report but cannot see for the sentry.
        Place(Observer,{-970.,-440.,98.15},0.);
        const FVector Eye(-950.,0.,98.15), Front(-650.,0.,98.15);
        auto CrossBehind = [&](double Range, bool bCrouch, float Speed, bool bRoll=false, bool bSprint=false)
        {
            Ally->EndSearch();
            Place(Ally,Eye,0.);
            Place(this,Front,0.);
            bCrouchedStance = bCrouch;
            Ally->UpdateEnemy(.01f,this);
            const bool bSeen = Ally->bHasContact && Ally->LastKnown.Equals(Front);
            const FVector Shared = Observer->LastKnown;
            SetActorLocation(Eye-FVector(Range,0.,0.));
            GetCharacterMovement()->Velocity = FVector(-Speed,0.,0.);
            if (bRoll) SetAction(EOrcenAction::Roll,.5f);
            TGuardValue<bool> Sprint(bSprinting,bSprint);
            Ally->UpdateEnemy(.05f,this);
            return bSeen && !Ally->bHasContact && Ally->LastKnown.Equals(Front) &&
                Observer->LastKnown.Equals(Shared) && !Observer->bHasContact;
        };
        auto Turn = [&]() { return FMath::Abs(Ally->GetActorRotation().Yaw); };
        // The inner hearing circle is inclusive. An interrupted guard can
        // look at a point heard there, but cannot follow silent motion.
        for (double Range : {200.,201.})
        {
            Place(Ally,Eye,0.);
            Place(this,Front,0.);
            bCrouchedStance = false;
            Ally->UpdateEnemy(.01f,this);
            Ally->SetAction(EOrcenAction::Stagger,.05f);
            const FVector Step = Eye+FVector(0.,Range,0.);
            SetActorLocation(Step);
            GetCharacterMovement()->Velocity = FVector(250.,0.,0.);
            Ally->UpdateEnemy(.05f,this);
            Ally->Advance(.05f,this);
            const bool bStored = Ally->CombatStep.Point.IsSet() && Ally->CombatStep.Point->Equals(Step);
            const bool bStayed = Turn()<.01 && !Ally->bHasContact && Ally->LastKnown.Equals(Front);
            Place(this,Eye-FVector(0.,Range,0.),0.);
            bCrouchedStance = true;
            Ally->UpdateEnemy(.05f,this);
            Check(bStayed && !Ally->bHasContact && Ally->LastKnown.Equals(Front) &&
                (Range==200. ? bStored && FMath::IsNearlyEqual(Ally->GetActorRotation().Yaw,30.,.01) :
                    !bStored && Turn()<.01),
                TEXT("only the inner footstep survives stagger and the turn follows its sound, never the silent player"));
            Ally->EndSearch();
        }
        Check(CrossBehind(300.,false,0.f) && Turn()<1.,TEXT("losing the cone breaks even continuous tracking"));
        Check(CrossBehind(300.,true,220.f) && Turn()<1.,TEXT("crouched footsteps behind a pursuer stay quiet"));
        Check(CrossBehind(500.,false,300.f) && Turn()<1.,TEXT("walking at five metres leaves the report alone"));
        Check(CrossBehind(500.,false,300.f,false,true) && Turn()>10.,
            TEXT("standing sprint footsteps orient the pursuer beyond walking range"));
        Check(CrossBehind(541.,false,300.f,false,true) && Turn()<1.,
            TEXT("standing sprint footsteps stop past the 5.4 metre radius"));
        Check(CrossBehind(300.,true,300.f,false,true) && Turn()<1.,
            TEXT("crouch sprint remains quiet within walking range"));
        Check(CrossBehind(500.,false,0.f,true) && Turn()>10.,TEXT("a louder roll orients the pursuer at five metres"));
        Check(CrossBehind(300.,false,300.f) && FMath::IsNearlyEqual(Turn(),30.,.01),
            TEXT("close footsteps turn only the pursuer at 600 degrees per second without giving instant sight"));
        const int32 ChaseId = Ally->SearchPartyId();
        const bool bCalled = Observer->IsListening() && ChaseId && Observer->SearchPartyId()==ChaseId;
        Observer->UpdateEnemy(OrcenTuning().ChaseReaction,this);
        Check(bCalled && !Observer->IsListening() && !Observer->bHasContact &&
            Observer->LastKnown.Equals(Front) && Observer->SearchDestination().Equals(Front),
            TEXT("the helper finishes hearing the original sighting after the runner leaves the cone"));
        for (int32 I=0; I<12 && !Ally->bHasContact; ++I) Ally->UpdateEnemy(.05f,this);
        const auto FacingPlayer = OrcenVision::Evaluate(Ally->GetActorForwardVector(),GetActorLocation()-Ally->GetActorLocation());
        Check(Ally->bHasContact && Ally->LastKnown.Equals(GetActorLocation()) && Turn()>90. && FacingPlayer.Rate>0.f &&
            Ally->SearchPartyId()==ChaseId && !Ally->bSearching && !Ally->bFanningOut,
            TEXT("the pursuer recognizes a familiar target after looking back"));
        Ally->EndSearch();

        // A pier blocks sight even after a search leader faces the sound.
        Place(Ally,{-820.,520.,98.15},180.);
        Place(this,{-1080.,520.,98.15},0.);
        Ally->UpdateEnemy(.01f,this);
        Place(Ally,GetActorLocation(),180.);
        Place(this,{-460.,520.,98.15},0.);
        Ally->UpdateEnemy(.30f,this);
        const FVector Last = Ally->LastKnown, OtherLast = Observer->LastKnown;
        const float Remaining = Ally->SearchSecondsLeft();
        const int32 PartyId = Ally->SearchPartyId();
        Place(Ally,{-820.,520.,98.15},180.);
        GetCharacterMovement()->Velocity = FVector(220.,0.,0.);
        {
            TGuardValue<bool> Sprint(bSprinting,true);
            Check(!Ally->SensePlayer(this).bFootsteps,TEXT("the pier still muffles a distant sprint footstep"));
            TGuardValue<float> Loud(OrcenTuning().HearingDistance,600.f);
            Check(Ally->SensePlayer(this).bFootsteps,TEXT("an obstructed sprint is audible inside half its tuned radius"));
        }
        {
            TGuardValue<float> Loud(OrcenTuning().HearingDistance,800.f);
            Ally->UpdateEnemy(.05f,this);
            Check(Ally->bSearching && FMath::IsNearlyEqual(Turn(),164.,.01),
                TEXT("searchers still turn to a muffled footstep at 320 degrees per second"));
            for (int32 I=1; I<12; ++I) Ally->UpdateEnemy(.05f,this);
        }
        Check(!Ally->HasSight(this) && Turn()<1. && !Ally->bHasContact && Ally->LastKnown.Equals(Last) &&
            Observer->LastKnown.Equals(OtherLast) && Ally->SearchPartyId()==PartyId && PartyId &&
            FMath::IsNearlyEqual(Ally->SearchSecondsLeft(),Remaining-.60f,.002f),
            TEXT("audible muffled steps turn a searcher without changing the report or deadline"));
        Ally->EndSearch();
        GetCharacterMovement()->StopMovementImmediately();
        bCrouchedStance = true;
        Place(G[1],{2000,110,98.15},0.);
        Place(G[4],{2000,440,98.15},0.);
        Place(G[2],{-950,0,98.15},0.);
        SetActorLocation(FVector(-620,0,98.15));
    }
    else if (Stage == 2)
    {
        Observer->EndSearch();
        Place(G[2],{2000,220,98.15},0.);
        Place(G[3],{-950,0,98.15},0.);
        G[3]->Kill();
        Place(G[6],{-1080,0,98.15},0.);
        Place(G[5],{-950,-140,98.15},90.);
        G[6]->NoticeBody(this);
        Place(G[6],G[3]->GetActorLocation(),0.);
        G[6]->BeginSweep();
        Check(G[6]->IsBodySearch() && G[5]->IsBodySearch() && !G[6]->bRecognizedPlayer &&
            !G[5]->bRecognizedPlayer,TEXT("neither body discovery nor a search call identifies the player"));
    }
    else
    {
        Check(Ally->GetDistanceTo(Observer) > OrcenTuning().AlertRadius && Ally->IsBodySearch() &&
            Ally->IsSearchLeader() && !Ally->bAlerted && Ally->LastSeenLocation().Equals(AllyPrior) &&
            !Observer->IsBodySearch() && Observer->IsSearchLeader(),
            TEXT("a distant body investigation continues when the helper confirms the player"));
        Place(Ally,Observer->GetActorLocation()+FVector(190,0,0),0.);
        Observer->CallNearby();
        Check(!Ally->IsBodySearch() && Ally->bAlerted && !Ally->bRecognizedPlayer && Ally->IsListening() &&
            Ally->SearchLeader()==Observer && Ally->LastSeenLocation().Equals(GetActorLocation()),
            TEXT("the body investigator receives the sighting after entering call range"));
        UGameplayStatics::OpenLevel(this,FName(*UGameplayStatics::GetCurrentLevelName(this)));
    }
    ++Stage;
    Exposure = 0.f;
}
#endif
