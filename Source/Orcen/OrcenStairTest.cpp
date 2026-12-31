#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenSearchCoverage.h"
#include "OrcenStairs.h"
#include "OrcenVisuals.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

void AOrcenFighter::RunStairTest()
{
    using namespace OrcenGallery;
    enum class ETrip { GuardUp, GuardDown, PlayerUp, PlayerDown, LostPursuit };
    static ETrip Trip = ETrip::GuardUp;
    static TWeakObjectPtr<AOrcenFighter> Guard, Acolyte, Caster, Second, Healer;
    static int32 FlightIndex = 0, NextPoint = 0, Failures = 0;
    static double Started = -1., AirTime = 0.;
    static FVector Previous;
    static int32 Bands = 0;
    static bool bContinuous = true, bFinished = false;
    constexpr float GuardSpeed = 300.f;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < .25 || bFinished) return;

    auto Check = [](bool bPass, const TCHAR* Stair, const TCHAR* Message)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_STAIR_TEST %s %s %s"),bPass ? TEXT("ok") : TEXT("FAIL"),Stair,Message);
    };
    auto Finish = []()
    {
        bFinished = true;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_STAIR_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    const auto& Flights = OrcenStairs::Flights();
    if (Flights.Num() != 2 || Flights[0].bSpiral == Flights[1].bSpiral)
    {
        Check(false,TEXT("gallery"),TEXT("has one spiral and one right-angle stair"));
        Finish();
        return;
    }
    if (!Guard.IsValid())
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (!It->Kind) continue;
            if (It->GuardId == 1 || It->GuardId == 2 || It->GuardId == 4 || It->GuardId == 5 || It->IsPriest())
            {
                if (It->GuardId == 1) Guard = *It;
                else if (It->GuardId == 2) Acolyte = *It;
                else if (It->GuardId == 4) Caster = *It;
                else if (It->GuardId == 5) Second = *It;
                else Healer = *It;
                // Drive the route follower and enemy updates explicitly while
                // the movement components continue to tick.
                It->SetActorTickEnabled(false);
                It->LeaveSearch();
                if (It->GuardId != 1)
                    It->SetActorLocation(FVector(-950.,600.+It->GuardId*100.,GalleryStandOffset));
            }
            else It->Destroy();
        }
        if (!Guard.IsValid() || !Acolyte.IsValid() || !Caster.IsValid() || !Second.IsValid() || !Healer.IsValid())
        {
            Check(false,TEXT("gallery"),TEXT("has the pursuing party and priest"));
            Finish();
            return;
        }
    }
    const auto& Flight = Flights[FlightIndex];
    const TCHAR* Name = Flight.bSpiral ? TEXT("spiral") : TEXT("right-angle");
    const auto& Path = Flight.Path;
    if (Path.Num() < 4)
    {
        Check(false,Name,TEXT("has a flight between distinct landings"));
        Finish();
        return;
    }
    const bool bPlayer = Trip == ETrip::PlayerUp || Trip == ETrip::PlayerDown;
    const bool bUp = Trip == ETrip::GuardUp || Trip == ETrip::PlayerUp;
    AOrcenFighter* Walker = bPlayer ? this : Guard.Get();
    UCharacterMovementComponent* Move = Walker->GetCharacterMovement();
    auto* PC = CastChecked<APlayerController>(GetController());
    const FVector Ground = Flight.Foot + (Flight.Foot - Path[1]).GetSafeNormal2D() * 110.;
    const FVector Goal = bUp ? Flight.Top : Ground;
    const FVector Parking(-750.,600.,GalleryStandOffset);
    auto Drive = [PC](FVector Input)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,Input.X,1));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftX,IE_Axis,Input.Y,1));
    };
    auto Place = [](AOrcenFighter* Pawn, FVector At)
    {
        Pawn->ConsumeMovementInputVector();
        Pawn->GetCharacterMovement()->StopMovementImmediately();
        Pawn->SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
        Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Pawn->ActivePassage = 0;
        Pawn->RouteRefresh = 0.f;
    };
    if (FlightIndex == 0 && Trip == ETrip::GuardUp && Started < 0.)
    {
        struct FRailSample
        {
            FVector Surface, Along, Out;
            double HalfWidth;
        };
        auto* Visuals = FindComponentByClass<UOrcenVisuals>();
        const auto Query = OrcenCoverage::SightQuery(GetWorld());
        auto CheckRail = [&](const TCHAR* Label, const TArray<FRailSample>& Samples, bool bExpectStandingSight)
        {
            int32 CoveredByRail = 0;
            bool bHidden = Visuals != nullptr, bStandingSight = false;
            if (!Visuals) { Check(false,Label,TEXT("has an animated pose to sample")); return; }
            for (const auto& Sample : Samples)
            {
                // Stand one capsule radius inside the parapet and sample both
                // a near, oblique view and a distant, shallower view.
                const FVector Along = Sample.Along.GetSafeNormal2D();
                const FVector At = Sample.Surface + Sample.Out*(Sample.HalfWidth-45.) +
                    FVector(0.,0.,GalleryStandOffset);
                for (double Range : {290.,630.})
                {
                    FVector Observer = At + Sample.Out*(Range+45.) + Along*(Range<400. ? 100. : 0.);
                    Observer.Z = GalleryStandOffset;
                    const FVector Eye = Observer + FVector(0.,0.,50.);
                    FHitResult Floor;
                    if (!GetWorld()->LineTraceSingleByChannel(Floor,Observer,Observer-FVector(0.,0.,120.),
                            ECC_Visibility,Query) || FMath::Abs(Floor.ImpactPoint.Z)>2. ||
                        GetWorld()->OverlapBlockingTestByChannel(Observer,FQuat::Identity,ECC_Camera,
                            FCollisionShape::MakeCapsule(38.,95.),Query)) continue;

                    Place(this,At);
                    Place(Guard.Get(),Observer);
                    Guard->SetActorRotation((At-Observer).GetSafeNormal2D().Rotation());
                    bool bBlockedByRail = false;
                    for (double Speed : {0.,double(OrcenTuning().CrouchSpeed),double(OrcenTuning().CrouchSprintSpeed)})
                    {
                        SetCrouchedStance(true);
                        bSprinting = Speed > OrcenTuning().CrouchSpeed;
                        GetCharacterMovement()->Velocity = Along*Speed;
                        SetActorRotation(Along.Rotation());
                        Visuals->TickComponent(.2f,LEVELTICK_All,nullptr);
                        FVector Chest, Head;
                        const bool bLowPose = Visuals->LowPose(Chest,Head);
                        FHitResult Hit;
                        const bool bRail = bLowPose && GetWorld()->LineTraceSingleByChannel(Hit,Eye,Head+FVector(0.,0.,10.),
                            ECC_Visibility,Query) && Hit.GetComponent() && Hit.GetComponent()->ComponentHasTag(TEXT("OrcenVaultRail"));
                        bBlockedByRail |= bRail;
                        if (bRail) ++CoveredByRail;
                        if (!bLowPose || Guard->HasSight(this))
                        {
                            bHidden = false;
                            UE_LOG(LogTemp,Display,TEXT("Stair sight %s from %s to %s at %.0f cm/s, crown %s"),
                                Label,*Observer.ToString(),*At.ToString(),Speed,bLowPose ? *Head.ToString() : TEXT("missing"));
                        }
                    }
                    if (bExpectStandingSight && bBlockedByRail && Sample.Surface.Z <= 100. && Range > 400.)
                    {
                        SetCrouchedStance(false);
                        bSprinting = false;
                        GetCharacterMovement()->StopMovementImmediately();
                        Visuals->TickComponent(.2f,LEVELTICK_All,nullptr);
                        bStandingSight |= Guard->HasSight(this);
                    }
                }
            }
            Check(bHidden && CoveredByRail >= 6,Label,TEXT("solid rails hide crouched idle, walk, and sprint poses"));
            if (CoveredByRail < 6)
                UE_LOG(LogTemp,Display,TEXT("Stair sight %s crossed the tagged parapet on %d samples"),Label,CoveredByRail);
            if (bExpectStandingSight)
                Check(bStandingSight,Label,TEXT("standing above a lower tread can expose the head from the courtyard"));
        };
        for (int32 Side : {-1,1})
        {
            TArray<FRailSample> Samples;
            const FVector Along(Side,0.,0.), In(0.,-Side,0.);
            for (int32 TreadIndex : {0,1,3,7,12,17,20})
                for (double Across : {.18,.82})
                    Samples.Add({FVector(Side*(StairStart+(TreadIndex+Across)*Tread),Side*StairY,(TreadIndex+1)*Riser),
                        Along,In,StairHalf});
            CheckRail(Side>0 ? TEXT("straight red rail") : TEXT("straight blue rail"),Samples,true);
        }
        for (const auto& BentFlight : Flights)
        {
            TArray<FRailSample> Outer, Inner, Landing;
            for (int32 I=0; I<BentFlight.Steps.Num(); ++I)
            {
                const auto& Step = BentFlight.Steps[I];
                const FVector Along = (Step.End-Step.Start).GetSafeNormal2D();
                const FVector Side = FVector::CrossProduct(FVector::UpVector,Along);
                const double Half = BentFlight.Width*.5;
                if (Step.bLanding && I+1 < BentFlight.Steps.Num())
                {
                    const FVector Exit = (BentFlight.Steps[I+1].End-Step.End).GetSafeNormal2D();
                    Landing.Add({Step.End,Along,-Exit,Half});
                    Landing.Add({Step.End,Exit,Along,Half});
                    Landing.Add({Step.End,Exit,(Along-Exit).GetSafeNormal2D(),Half*UE_SQRT_2});
                    ++I;
                    continue;
                }
                if (!Step.bLanding && I>2 && I%4 != 0) continue;
                for (double Across : {.18,.82})
                {
                    const FVector At = FMath::Lerp(Step.Start,Step.End,Across);
                    if (Step.bLanding)
                    {
                        Landing.Add({At,Along,Side,Half});
                        Landing.Add({At,Along,-Side,Half});
                    }
                    else if (BentFlight.bSpiral)
                        Outer.Add({At,Along,(At-BentFlight.Center).GetSafeNormal2D(),Half});
                    else
                    {
                        Outer.Add({At,Along,Side,Half});
                        Inner.Add({At,Along,-Side,Half});
                    }
                }
            }
            CheckRail(BentFlight.bSpiral ? TEXT("spiral outer rail") : TEXT("right-angle outer rail"),Outer,true);
            if (!BentFlight.bSpiral) CheckRail(TEXT("right-angle inner rail"),Inner,true);
            CheckRail(BentFlight.bSpiral ? TEXT("spiral bridge rails") : TEXT("right-angle landing rails"),Landing,false);
        }
        SetCrouchedStance(false);
        bSprinting = false;
        if (Visuals) Visuals->TickComponent(.2f,LEVELTICK_All,nullptr);
    }
    if (Trip == ETrip::LostPursuit)
    {
        // Repeat the five-person queue from the 23:11:56 recording at
        // each stair exit. On the original flight use the captured poses.
        static int32 Crossing = 0;
        while (Crossings().IsValidIndex(Crossing) && Crossings()[Crossing].IsLadder()) ++Crossing;
        if (!Crossings().IsValidIndex(Crossing)) { Finish(); return; }
        const auto& Route = Crossings()[Crossing];
        const auto* Curve = OrcenStairs::Find(Route.Id);
        const bool bCapture = Curve && !Curve->bSpiral;
        const TCHAR* Label = bCapture ? TEXT("right-angle") : Curve ? TEXT("spiral") :
            Route.Id > 0 ? TEXT("straight red") : TEXT("straight blue");
        auto Down = [&](double Distance)
        {
            FVector P = Curve ? Curve->Point(Curve->Lengths.Last()-StairLanding-Distance) :
                Route.Top + (Route.Foot-Route.Top).GetSafeNormal2D()*(StairLanding+Distance);
            P.Z = StairHeight(P)+GalleryStandOffset;
            return P;
        };
        const FVector SentryStart = bCapture ? FVector(1520.,-1244.,482.11) : Down(185.);
        const FVector CasterStart = bCapture ? FVector(1552.,-940.,335.14) : Down(565.);
        const FVector PriestStart = bCapture ? FVector(1516.,-1009.,368.82) : Down(470.);
        const FVector SentryReport = bCapture ? FVector(1557.66,-1394.43,518.05) : Down(55.);
        const FVector CasterReport = bCapture ? FVector(1567.05,-1488.07,518.05) : Route.Top;
        const FVector Hideout = bCapture ? FVector(1341.57,-1493.,518.15) : FVector(3300,0,98);
        AOrcenFighter* Chasers[] = {Caster.Get(), Second.Get(), Acolyte.Get(), Guard.Get()};
        static bool bReached, bStartedSweep, bFollowed, bRearMoved;
        if (Started < 0.)
        {
            bReached = bStartedSweep = bFollowed = bRearMoved = false;
            for (auto* Chaser : Chasers) Chaser->LeaveSearch();
            Place(Guard.Get(),SentryStart);
            Place(Acolyte.Get(),bCapture ? FVector(1520.,-1166.,444.72) : Down(280.));
            Place(Caster.Get(),CasterStart);
            Place(Second.Get(),bCapture ? FVector(1520.,-1087.,406.) : Down(375.));
            Place(Healer.Get(),PriestStart);
            const FVector Reports[] = {CasterReport, bCapture ? FVector(1565.,-1199.,458.) : Down(210.),
                bCapture ? FVector(1558.36,-1406.48,518.05) : Down(48.), SentryReport};
            for (int32 I=0; I<UE_ARRAY_COUNT(Chasers); ++I)
            {
                Place(this,Reports[I]);
                Chasers[I]->SetAction(EOrcenAction::Idle);
                Chasers[I]->SetActorRotation((Reports[I]-Chasers[I]->GetActorLocation()).GetSafeNormal2D().Rotation());
                Chasers[I]->bRecognizedPlayer = true;
                Chasers[I]->Alert(this);
            }
            Place(this,CasterReport);
            Caster->Alert(this);
            Healer->Priest = {};
            Healer->Priest.Incident = Guard->Party;
            Healer->Priest.bPlayerReport = true;
            Healer->LastKnown = bCapture ? FVector(1514.,-946.,337.) : Down(490.);
            Healer->bAlerted = true;
            SetCrouchedStance(true);
            Place(this,Hideout);
            GetCharacterMovement()->DisableMovement();
            Check(Guard->SearchLeader() == Caster.Get() && Guard->LastKnown.Equals(SentryReport,1.),
                Label,TEXT("the caster leads and the sentry retains its own report"));
            Started = Now;
            return;
        }
        const float Dt = GetWorld()->GetDeltaSeconds();
        for (AOrcenFighter* Chaser : Chasers) Chaser->UpdateEnemy(Dt,this);
        Healer->UpdateEnemy(Dt,this);
        if (GetActorLocation().Equals(Hideout,2.))
        {
            Check(!Guard->bHasContact && !Caster->bHasContact && Guard->LastKnown.Equals(SentryReport,1.) &&
                Caster->LastKnown.Equals(CasterReport,1.),Label,TEXT("losing sight preserves the individual reports"));
            SetActorLocation(FVector(3500.,0.,98.));
        }
        AOrcenFighter* Lead = Guard->SearchLeader();
        if (Lead && Lead->bFanningOut && !bStartedSweep)
        {
            bStartedSweep = true;
            bReached = Lead == Guard.Get() && Lead->LastKnown.Equals(CasterReport,1.) &&
                Lead->bInspecting && Contains(Lead->GetActorLocation()) &&
                FVector::Dist2D(Lead->GetActorLocation(),CasterReport) <= 30.1;
        }
        bFollowed |= Healer->GetActorLocation().Z > PriestStart.Z &&
            FVector::Dist(Healer->GetActorLocation(),PriestStart) > 100. && Healer->PriestProtector() == Guard.Get();
        bRearMoved |= Caster->GetActorLocation().Z > CasterStart.Z && FVector::Dist(Caster->GetActorLocation(),CasterStart) > 100.;
        const bool bSweeping = bStartedSweep && Lead && Lead->SearchCoverageCount() > 0;
        const bool bJoined = Caster->bFanningOut && Second->bFanningOut && Acolyte->bFanningOut;
        if ((bSweeping && bFollowed && bRearMoved && bJoined) || Now-Started > 8.)
        {
            Check(bReached,Label,TEXT("the first guard on scene leads at the caster's final sighting"));
            Check(bSweeping,Label,TEXT("the party records search coverage"));
            Check(bFollowed,Label,TEXT("the priest follows the new leader up the flight"));
            Check(bRearMoved,Label,TEXT("the caster behind the priest advances"));
            Check(bJoined,Label,TEXT("both acolytes and the caster reach the search and join it"));
            if (!bReached || !bSweeping || !bFollowed || !bRearMoved || !bJoined)
                for (auto* Chaser : {Caster.Get(), Healer.Get(), Second.Get(), Acolyte.Get(), Guard.Get()})
                    UE_LOG(LogTemp,Display,TEXT("Stair pursuit #%d at %s routing to %s via %s, lead=%d, contact=%d, sweeping=%d"),
                        Chaser->GuardId,*Chaser->GetActorLocation().ToString(),*Chaser->SearchDestination().ToString(),
                        *Chaser->RoutePoint.ToString(),Chaser->IsSearchLeader(),Chaser->bHasContact,Chaser->bFanningOut);
            ++Crossing;
            Started = -1.;
        }
        return;
    }
    if (Started < 0.)
    {
        if (Trip == ETrip::GuardUp)
        {
            Place(this,Parking);
            Place(Guard.Get(),Ground);
            FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenStairTreads),false,this);
            Query.AddIgnoredActor(Guard.Get());
            double Length = 0.;
            bool bSupported = true;
            for (int32 I=0; I<Path.Num(); ++I)
            {
                if (I > 0) Length += FVector::Dist(Path[I-1],Path[I]);
                const FVector Surface = Path[I] - FVector(0.,0.,GalleryStandOffset);
                FHitResult Hit;
                const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit,Surface+FVector(0.,0.,10.),
                    Surface-FVector(0.,0.,10.),ECC_Camera,Query);
                if (!bHit || FMath::Abs(Hit.ImpactPoint.Z-Surface.Z) > 5.)
                {
                    bSupported = false;
                    UE_LOG(LogTemp,Display,TEXT("Stair tread %d at %s has support %s"),
                        I,*Surface.ToString(),bHit ? *Hit.ImpactPoint.ToString() : TEXT("missing"));
                }
            }
            Check(bSupported,Name,TEXT("has solid support along the path up to the gallery"));
            const double Full = Flight.Seconds(Flight.Foot,Flight.Top,GuardSpeed);
            // Use an interior step on either side of the bend to exercise the
            // path projection and the navigation cost's same-flight fast path.
            int32 Lower = 1, Upper = Path.Num()-2;
            while (Lower < Upper && StairSide(Path[Lower]) != Flight.Id) ++Lower;
            while (Upper > Lower && StairSide(Path[Upper]) != Flight.Id) --Upper;
            const double Partial = Flight.Seconds(Path[Lower],Path[Upper],GuardSpeed);
            const double Travel = TravelDistance(GetWorld(),Path[Lower],Path[Upper],GuardSpeed,false);
            Check(FMath::IsNearlyEqual(Full*GuardSpeed,Length,Length*.08) &&
                Lower < Upper && Partial > 0. && Partial < Full &&
                FMath::IsNearlyEqual(Travel,Partial*GuardSpeed,1.),Name,
                TEXT("travel costs follow the bend and count only the remaining steps between treads"));
            const int32 LastTread = FMath::Min(Upper,Path.Num()-3);
            const FVector A = Path[Lower], B = Path[LastTread], Bend = Path[(Lower+LastTread)/2];
            TArray<FVector> Forecast;
            auto FollowsBend = [&](FVector From, FVector To)
            {
                if (!OrcenRoutes::ForecastPath(GetWorld(),From,To,GuardSpeed,Forecast) || Forecast.Num()<4 ||
                    !Forecast[0].Equals(From,.1) || !Forecast.Last().Equals(To,.1)) return false;
                double Distance = 0.;
                for (int32 I=1; I<Forecast.Num(); ++I) Distance += FVector::Dist(Forecast[I-1],Forecast[I]);
                return Distance > FVector::Dist(From,To)*1.1 &&
                    Forecast.ContainsByPredicate([&](FVector Point) { return Point.Equals(Bend,.1); });
            };
            Check(Lower < LastTread && (!Flight.bSpiral || !OrcenRoutes::Clear(GetWorld(),A,B,true)) &&
                FollowsBend(A,B) && FollowsBend(B,A),Name,TEXT("the forecast follows intermediate treads around the bend in both directions"));
            if (Flight.bSpiral)
            {
                const FVector Rungs(RungX,LadderY,GalleryStandOffset);
                const FVector Lip = Rungs + FVector(0.,0.,DeckZ+LipClearance);
                auto FollowsLadder = [&](FVector From, FVector To, FVector FirstGrip, FVector LastGrip)
                {
                    return OrcenRoutes::ForecastPath(GetWorld(),From,To,GuardSpeed,Forecast) && Forecast.Num()==4 &&
                        Forecast[0].Equals(From,.1) && Forecast[1].Equals(FirstGrip,.1) &&
                        Forecast[2].Equals(LastGrip,.1) && Forecast.Last().Equals(To,.1);
                };
                Check(FollowsLadder(LadderFoot(),LadderTop(),Rungs,Lip) &&
                    FollowsLadder(LadderTop(),LadderFoot(),Lip,Rungs),TEXT("ladder"),
                    TEXT("the forecast climbs the rung line between the two landings in either direction"));
            }
        }
        if (Trip == ETrip::PlayerUp)
        {
            Place(Guard.Get(),Parking);
            Place(this,Ground);
            PC->SetControlRotation(FRotator(-13.,0.,0.));
        }
        Previous = Walker->GetActorLocation();
        NextPoint = bUp ? 0 : Path.Num()-2;
        Started = Now;
        Bands = 0;
        AirTime = 0.;
        bContinuous = true;
        return;
    }

    const FVector Pos = Walker->GetActorLocation();
    const float Dt = GetWorld()->GetDeltaSeconds();
    AirTime = Move->IsMovingOnGround() ? 0. : AirTime+Dt;
    bContinuous &= !Walker->IsClimbing() && FVector::Dist2D(Previous,Pos) <= Move->MaxWalkSpeed*Dt + 10. &&
        FMath::Abs(Previous.Z-Pos.Z) <= Move->MaxStepHeight + 5. && AirTime < .2;
    Previous = Pos;
    if (StairSide(Pos) == Flight.Id)
    {
        const double Height = Pos.Z-Flight.Foot.Z;
        if (Height > 35. && Height < 145.) Bands |= 1;
        if (Height > 160. && Height < 275.) Bands |= 2;
        if (Height > 290. && Height < 390.) Bands |= 4;
    }
    const bool bReached = FVector::Dist(Pos,Goal) < 29. && Move->IsMovingOnGround() &&
        (bUp ? Contains(Pos) : Pos.Z < GalleryStandOffset+5.);
    const bool bTimedOut = Now-Started > 12.;
    if (bReached || bTimedOut)
    {
        const TCHAR* Description = Trip == ETrip::GuardUp ? TEXT("guard routes from the courtyard to the gallery")
            : Trip == ETrip::GuardDown ? TEXT("guard routes from the gallery back to the courtyard")
            : Trip == ETrip::PlayerUp ? TEXT("player walks from the courtyard to the gallery")
            : TEXT("player walks from the gallery back to the courtyard");
        Check(bReached && bContinuous && Bands == 7,Name,Description);
        if (!bReached || !bContinuous || Bands != 7)
            UE_LOG(LogTemp,Display,TEXT("Stair trial at %s heading to %s, movement continuous=%d, tread bands=%d, route=%d, waypoint=%s"),
                *Pos.ToString(),*Goal.ToString(),bContinuous,Bands,Walker->ActivePassage,*Walker->RoutePoint.ToString());
        if (bPlayer) Drive(FVector::ZeroVector);
        Started = -1.;
        if (Trip == ETrip::GuardUp && bReached)
            Trip = ETrip::GuardDown;
        else if (!bPlayer)
            Trip = ETrip::PlayerUp;
        else if (Trip == ETrip::PlayerUp && bReached)
            Trip = ETrip::PlayerDown;
        else if (FlightIndex == Flights.Num()-1)
            Trip = ETrip::LostPursuit;
        else
        {
            ++FlightIndex;
            Trip = ETrip::GuardUp;
        }
        return;
    }
    if (!bPlayer)
    {
        Walker->GoTowards(Goal,Dt,GuardSpeed);
        return;
    }
    // Drive ordinary movement input through successive tread centers. The
    // guard's navigator and the player's path control are independent.
    if (Path.IsValidIndex(NextPoint) && FVector::Dist2D(Pos,Path[NextPoint]) < 19.)
        NextPoint += bUp ? 1 : -1;
    const FVector Aim = Path.IsValidIndex(NextPoint) ? Path[NextPoint] : Goal;
    Drive((Aim-Pos).GetSafeNormal2D() * .65);
}
#endif
