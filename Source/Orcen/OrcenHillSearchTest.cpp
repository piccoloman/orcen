#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenHills.h"
#include "OrcenSearchCoverage.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

TOptional<bool> AOrcenFighter::RunHillSearchChecks(float Dt)
{
    struct FTrial
    {
        TWeakObjectPtr<AOrcenFighter> Lead, Helper;
        FVector FarDot = FVector::ZeroVector;
        FVector LeadStart = FVector::ZeroVector, HelperStart = FVector::ZeroVector;
        float Elapsed = 0.f, Deadline = 0.f;
        double Highest = 0., FloorError = 0.;
        int32 PartyId = 0, StartingCoverage = 0;
        bool bAutonomous = false, bHidden = true;
        bool bGrounded = true, bSameSearch = true, bPassed = true;
    };
    static FTrial Trial;
    const auto Check = [&](bool bPassed, const TCHAR* Detail)
    {
        Trial.bPassed &= bPassed;
        if (bPassed)
        {
            UE_LOG(LogTemp, Display, TEXT("ORCEN_HILLS_TEST ok %s"),Detail);
        }
        else
        {
            UE_LOG(LogTemp, Error, TEXT("ORCEN_HILLS_TEST FAIL %s"),Detail);
        }
    };
    const auto OnGround = [](FVector Point)
    {
        Point.Z = OrcenHills::Height(Point)+98.15;
        return Point;
    };
    const FVector Report = OnGround({120.,760.,0.});
    const FVector Crest = OnGround({760.,760.,0.});
    const auto SightQuery = OrcenCoverage::SightQuery(GetWorld());

    if (!Trial.PartyId)
    {
        const auto Place = [&](AOrcenFighter& Fighter,FVector Point,double Yaw)
        {
            Fighter.ConsumeMovementInputVector();
            Fighter.GetCharacterMovement()->StopMovementImmediately();
            Fighter.SetActorLocationAndRotation(Point,FRotator(0.,Yaw,0.),false,nullptr,ETeleportType::TeleportPhysics);
            Fighter.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Fighter.SetCrouchedStance(false);
            Fighter.SetAction(EOrcenAction::Idle);
        };
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (!It->IsGuard()) continue;
            It->SetActorTickEnabled(false);
            It->LeaveSearch();
            if (It->GuardId == 1) Trial.Lead = *It;
            else if (It->GuardId == 2) Trial.Helper = *It;
            else Place(**It,OnGround({-2160.,-1240.,0.}),0.);
        }
        AOrcenFighter* Lead = Trial.Lead.Get();
        AOrcenFighter* Helper = Trial.Helper.Get();
        if (!OrcenHills::Enabled() || !Lead || !Helper)
        {
            Check(false,TEXT("the hills encounter has a sentry and an acolyte"));
            return false;
        }
        FOrcenTuning& Tuning = OrcenTuning();
        TGuardValue<float> SearchRadius(Tuning.SearchRadius,Trial.bAutonomous ? Tuning.SearchRadius : 1300.f);
        Place(*Lead,OnGround({-75.,760.,0.}),0.);
        Place(*Helper,OnGround({82.,930.,0.}),145.);
        Place(*this,Report,0.);
        Lead->bRecognizedPlayer = false;
        Lead->Awareness = 0.f;
        // Keep the guards at their viewpoints while real perception and the
        // audible report establish the pursuit.
        Lead->SetAction(EOrcenAction::Stagger,2.f);
        for (int32 I=0; I<24 && !Lead->bHasContact; ++I) Lead->UpdateEnemy(.06f,this);
        const bool bSawPlayer = Lead->bHasContact && Lead->LastSeenLocation().Equals(Report,1.);
        const bool bHeardReport = Helper->IsListening() && !Helper->bHasContact &&
            Helper->Party == Lead->Party && Helper->LastSeenLocation().Equals(Report,1.);
        Check(bSawPlayer && bHeardReport,TEXT("a confirmed hillside sighting reaches the helper by call"));
        if (!bSawPlayer || !bHeardReport) return false;

        const FVector HidingPoint = Trial.bAutonomous ? FVector(2160.,1550.,0.) : FVector(2160.,-1520.,0.);
        Place(*this,OnGround(HidingPoint),0.);
        Place(*Lead,Report,0.);
        Helper->AdvanceChaseCall(2.f);
        Lead->UpdateEnemy(.3f,this);
        const bool bSearchStarted = !Lead->bHasContact && Lead->bFanningOut && Helper->bFanningOut &&
            Lead->SearchLeader()==Lead && Helper->SearchLeader()==Lead && Lead->LastSeenLocation().Equals(Report,1.);
        Check(bSearchStarted,TEXT("losing sight starts a shared sweep of the actual last report"));
        if (!bSearchStarted) return false;

        if (Trial.bAutonomous)
        {
            Check(GetWorld()->LineTraceTestByChannel(Lead->GetActorLocation()+FVector(0.,0.,50.),
                GetActorLocation()+FVector(0.,0.,32.),ECC_Visibility,SightQuery),
                TEXT("the hill intercepts sight from the report to the hiding place"));
            Trial.PartyId = Lead->SearchPartyId();
            Trial.Deadline = Lead->SearchSecondsLeft();
            Trial.LeadStart = Lead->GetActorLocation();
            Trial.HelperStart = Helper->GetActorLocation();
            Trial.StartingCoverage = Lead->SearchCoverageCount();
            Lead->SetActorTickEnabled(true);
            Helper->SetActorTickEnabled(true);
            return {};
        }

        const auto& Map = Lead->SearchCoverage;
        TSet<FVector2D> Columns;
        bool bProjected = !Map.Points.IsEmpty();
        double Lowest = UE_DOUBLE_BIG_NUMBER, Highest = 0.;
        int32 FarIndex = INDEX_NONE;
        const FVector FarSlope(1260.,760.,0.);
        const FVector LeadPos = Lead->GetActorLocation();
        for (int32 I=0; I<Map.Points.Num(); ++I)
        {
            const FVector& Point = Map.Points[I];
            const FVector2D Column(Point);
            bProjected &= !Columns.Contains(Column) && FMath::Abs(Point.Z-OnGround(Point).Z) < 1.;
            Columns.Add(Column);
            Lowest = FMath::Min(Lowest,Point.Z);
            Highest = FMath::Max(Highest,Point.Z);
            if (Point.X < 1080. || FMath::Abs(Point.Y-Report.Y)>100. ||
                OrcenCoverage::OpenView(GetWorld(),LeadPos,Point,SightQuery)) continue;
            if (FarIndex == INDEX_NONE ||
                FVector::DistSquared2D(Point,FarSlope)<FVector::DistSquared2D(Map.Points[FarIndex],FarSlope)) FarIndex = I;
        }
        Check(bProjected && Highest-Lowest > 200.,
            TEXT("search dots cover actual low and high terrain on one surface per column"));
        Check(FarIndex != INDEX_NONE,TEXT("the north crest hides a walkable dot on the east slope"));
        if (FarIndex == INDEX_NONE) return false;
        Trial.FarDot = Map.Points[FarIndex];
        for (int32 I=0; I<24; ++I)
        {
            Lead->RecordSearchCoverage(.12f);
            Helper->RecordSearchCoverage(.12f);
        }
        Check(Lead->SearchContribution()>0 && Helper->SearchContribution()>0 &&
            Lead->SearchCoverageCount()==Helper->SearchCoverageCount() &&
            Map.Visible[FarIndex]==0 && !Lead->SearchCellSeen(Trial.FarDot),
            TEXT("both guards check visible ground while terrain occlusion preserves the unseen dot"));

        constexpr double SearchSpeed = 235.;
        TArray<FVector> Path;
        const TArray<int32> BeforeForecast = Map.Visible;
        const bool bForecast = OrcenRoutes::ForecastPath(GetWorld(),LeadPos,Trial.FarDot,SearchSpeed,Path);
        Check(bForecast && Path.Num()>2 && Path.ContainsByPredicate([&](const FVector& Point)
            {
                return Point.Z >= Crest.Z-15. && FMath::Abs(Point.Z-OnGround(Point).Z)<2.;
            }) && Map.Visible==BeforeForecast,
            TEXT("the route forecast follows the crest without crediting any visibility"));

        // Assign this known far-slope dot to exercise a whole crest crossing.
        // The search and movement update own every step after assignment.
        Lead->bInspecting = Lead->bScanning = Lead->bCoordinating = false;
        Lead->SearchGoal = Trial.FarDot;
        Lead->SearchVia = Lead->SearchViewHeading = FVector::ZeroVector;
        Lead->SearchExpected.Reset();
        Lead->SearchPlanDelay = Lead->SearchStallTime = Lead->LegElapsed = Lead->RouteRefresh = 0.f;
        Lead->bSearchPlanInvalidated = false;
        Lead->SearchTravelLimit = 9.f;
        Trial.PartyId = Lead->SearchPartyId();
        Trial.Deadline = Lead->SearchSecondsLeft();
        return {};
    }

    AOrcenFighter* Lead = Trial.Lead.Get();
    AOrcenFighter* Helper = Trial.Helper.Get();
    if (!Lead || !Helper) return false;
    Trial.Elapsed += Dt;
    if (Trial.bAutonomous)
    {
        for (const AOrcenFighter* Guard : {Lead,Helper})
        {
            Trial.bSameSearch &= Guard->SearchPartyId()==Trial.PartyId && Guard->bFanningOut &&
                !Guard->bHasContact && Guard->LastSeenLocation().Equals(Report,1.);
            Trial.bHidden &= !Guard->SensePlayer(this).IsVisible();
            Trial.bGrounded &= Guard->GetCharacterMovement()->IsMovingOnGround() &&
                !Guard->IsClimbing() && !Guard->IsOnLadder() && Guard->ActivePassage==0;
            const FVector Location = Guard->GetActorLocation();
            Trial.FloorError = FMath::Max(Trial.FloorError,FMath::Abs(Location.Z-OnGround(Location).Z));
        }
        const FVector LeadTravel = Lead->GetActorLocation()-Trial.LeadStart;
        const FVector HelperTravel = Helper->GetActorLocation()-Trial.HelperStart;
        const bool bIndependent = LeadTravel.Size2D()>170. && HelperTravel.Size2D()>170. &&
            LeadTravel.GetSafeNormal2D().Dot(HelperTravel.GetSafeNormal2D())<.85 &&
            !Lead->SearchDestination().Equals(Helper->SearchDestination(),80.);
        const int32 Seen = Lead->SearchCoverageCount();
        const int32 LeadMarks = Lead->SearchContribution(), HelperMarks = Helper->SearchContribution();
        int32 SlopeMarks = 0;
        const auto& Map = Lead->SearchCoverage;
        for (int32 I=0; I<Map.Points.Num(); ++I)
        {
            if (Map.Visible[I] <= 0) continue;
            const FVector& Point = Map.Points[I];
            const double Ground = OrcenHills::Height(Point);
            const double SlopeX = FMath::Abs(OrcenHills::Height(Point+FVector(25.,0.,0.))-Ground);
            const double SlopeY = FMath::Abs(OrcenHills::Height(Point+FVector(0.,25.,0.))-Ground);
            SlopeMarks += Ground>40. && FMath::Max(SlopeX,SlopeY)>4. && FMath::Abs(Point.Z-Ground-98.)<1.;
        }
        const bool bProductive = Seen>=Trial.StartingCoverage+18 && LeadMarks>=3 && HelperMarks>=3 && SlopeMarks>=4;
        if ((!bIndependent || !bProductive) && Trial.Elapsed < 9.f) return {};

        UE_LOG(LogTemp, Display, TEXT("Autonomous hill search %.2fs, sentry %s -> %s (%d marks), acolyte %s -> %s (%d marks), slope marks %d, hidden %d"),
            Trial.Elapsed,*LeadTravel.ToString(),*Lead->SearchDestination().ToString(),LeadMarks,
            *HelperTravel.ToString(),*Helper->SearchDestination().ToString(),HelperMarks,SlopeMarks,Trial.bHidden);
        Check(bIndependent && Trial.bGrounded && Trial.FloorError<35.,
            TEXT("both searchers select and walk separate routes on the ground without test assignments"));
        Check(bProductive && Seen==LeadMarks+HelperMarks && Seen==Helper->SearchCoverageCount() &&
            Lead->SearchCoveragePass()==Helper->SearchCoveragePass() && Trial.bHidden && Trial.bSameSearch &&
            FMath::IsNearlyEqual(Lead->SearchSecondsLeft(),Trial.Deadline-Trial.Elapsed,.12f) &&
            FMath::IsNearlyEqual(Helper->SearchSecondsLeft(),Lead->SearchSecondsLeft(),.01f),
            TEXT("both autonomous guards add shared coverage including sloped terrain while the player stays concealed"));
        return Trial.bPassed;
    }

    Lead->UpdateEnemy(Dt,this);
    const FVector Pos = Lead->GetActorLocation();
    Trial.Highest = FMath::Max(Trial.Highest,Pos.Z);
    Trial.FloorError = FMath::Max(Trial.FloorError,FMath::Abs(Pos.Z-OnGround(Pos).Z));
    Trial.bGrounded &= Lead->GetCharacterMovement()->IsMovingOnGround() &&
        !Lead->IsClimbing() && !Lead->IsOnLadder() && Lead->ActivePassage==0;
    Trial.bSameSearch &= !Lead->bHasContact && Lead->SearchPartyId()==Trial.PartyId &&
        Helper->SearchPartyId()==Trial.PartyId && Lead->LastSeenLocation().Equals(Report,1.);
    const bool bCrossed = Pos.X > Crest.X+105. && Trial.Highest >= Crest.Z-15.;
    const bool bChecked = Lead->SearchCellSeen(Trial.FarDot) && Helper->SearchCellSeen(Trial.FarDot);
    if ((!bCrossed || !bChecked) && Trial.Elapsed < 8.f) return {};

    UE_LOG(LogTemp, Display, TEXT("Hill sweep at %s, peak Z %.1f, floor error %.1f, grounded %d, party %d, far dot %s seen %d"),
        *Pos.ToString(),Trial.Highest,Trial.FloorError,Trial.bGrounded,Lead->SearchPartyId(),*Trial.FarDot.ToString(),bChecked);
    Check(bCrossed && Trial.bGrounded && Trial.FloorError<35.,
        TEXT("the sentry walks the live search route over the crest without leaving the terrain"));
    const int32 FarIndex = Lead->CoveragePoints().IndexOfByKey(Trial.FarDot);
    Check(bChecked && Lead->CoverageSamples().IsValidIndex(FarIndex) && Lead->CoverageSamples()[FarIndex]==Lead->GuardId &&
        OrcenCoverage::OpenView(GetWorld(),Pos,Trial.FarDot,SightQuery) && Trial.bSameSearch &&
        Lead->SearchCoverageCount()==Helper->SearchCoverageCount() && Lead->SearchSecondsLeft()>0.f &&
        FMath::IsNearlyEqual(Lead->SearchSecondsLeft(),Trial.Deadline-Trial.Elapsed,.1f) &&
        FMath::IsNearlyEqual(Helper->SearchSecondsLeft(),Lead->SearchSecondsLeft(),.01f),
        TEXT("actual post-crest sight credits the sentry on the same shared map and deadline"));
    const bool bPassed = Trial.bPassed;
    Trial = {};
    Trial.bPassed = bPassed;
    Trial.bAutonomous = true;
    return {};
}
#endif
