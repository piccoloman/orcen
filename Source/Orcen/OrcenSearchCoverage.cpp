#include "OrcenSearchCoverage.h"

#include "OrcenArena.h"
#include "OrcenFighter.h"
#include "OrcenRecorder.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include <numeric>

namespace OrcenCoverage
{
    constexpr double WalkSpeed = 235.;
    constexpr double ArrivalDistance = 38.;

    int32 SamplingStride(int32 Count)
    {
        // Visit every index once before repeating, even when the point
        // count or the remaining unchecked subset is a multiple of 73.
        int32 Stride = 73;
        while (Count > 0 && std::gcd(Stride, Count) != 1) ++Stride;
        return Stride;
    }

    float ScanTime(int32 Kind, int32 Leg)
    {
        return 1.40f + .15f * ((Kind + Leg) % 4);
    }

    // Each route surface supplies its own projection. The courtyard
    // includes the real step heights. Only the gallery footprint has a
    // second walkable sample in the same column.
    struct FSurface
    {
        bool bGallery;
        double (*Height)(FVector);
        FVector Project(FVector Point) const
        {
            Point.Z = 98. + Height(Point);
            return Point;
        }
    };
    static const FSurface Surfaces[] = {
        {false, [](FVector P) { return OrcenDais::Height(P) + OrcenGallery::StairHeight(P); }},
        {true, [](FVector) { return OrcenGallery::DeckZ; }}
    };

    struct FGrid
    {
        const AOrcenFighter& Leader;
        const FVector Origin;
        const double Step;
        explicit FGrid(const AOrcenFighter& Owner)
            : Leader(Owner), Origin(Owner.LastSeenLocation()),
              Step(Owner.BaseSearchRadius() / (Owner.SearchPartyId() ? 10. : 8.)) {}

        const FVector& Cell(int32 Index) const { return Leader.CoveragePoints()[Index]; }

        int32 IndexAt(FVector Point, double Radius) const
        {
            if (Step <= 0. || FVector::Dist(Origin, Point) > Radius + .001) return INDEX_NONE;
            Point.X = Origin.X + FMath::RoundToInt((Point.X-Origin.X)/Step)*Step;
            Point.Y = Origin.Y + FMath::RoundToInt((Point.Y-Origin.Y)/Step)*Step;
            // A rounded column can straddle a landing or stair edge. Never
            // answer from another surface on the opposite side of a drop.
            return Leader.CoveragePoints().IndexOfByPredicate([Point](const FVector& Sample)
            {
                return Point.X==Sample.X && Point.Y==Sample.Y && FMath::Abs(Point.Z-Sample.Z)<=60.;
            });
        }
    };

    bool CanStand(UWorld* World, FVector Point, bool bUpper)
    {
        // Exclude the exterior of the arena walls and the solid footprints of
        // screens, tombs and pillars. Camera collision ignores moving fighters.
        if (bUpper && !OrcenGallery::Contains(Point)) return false;
        if (!bUpper && FMath::Abs(Point.X-OrcenGallery::LadderFace+10.) < 50. &&
            FMath::Abs(Point.Y-OrcenGallery::LadderY) < 93.)
            return false;
        // A capsule on a tread can overlap the next 20 cm riser at its feet.
        const float HalfHeight = OrcenGallery::StairSide(Point) ? 76.f : 83.f;
        return FMath::Abs(Point.X) <= 2360. && FMath::Abs(Point.Y) <= (bUpper ? OrcenGallery::OuterY-40. : 1660.) &&
            !World->OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_Camera,
                FCollisionShape::MakeCapsule(39.f, HalfHeight));
    }

    FCollisionQueryParams SightQuery(UWorld* World)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(OrcenSearchSight), false);
        for (TActorIterator<AOrcenFighter> It(World); It; ++It) Params.AddIgnoredActor(*It);
        return Params;
    }

    bool OpenView(UWorld* World, const FVector& From, const FVector& To, const FCollisionQueryParams& Params)
    {
        // Match HasSight's eye height and use its lower, crouching target.
        return FVector::DistSquared2D(From, To) <= FMath::Square(OrcenTuning().SightDistance) &&
            !World->LineTraceTestByChannel(From + FVector(0,0,50), To, ECC_Visibility, Params);
    }
}

void AOrcenFighter::ResetSearchCoverage()
{
    SearchCoverage = {};
    SearchCoverage.Cursor = int64(GuardId)*41;
}

void AOrcenFighter::ResizeSearchCoverage()
{
    using namespace OrcenCoverage;
    const FGrid Grid(*this);
    auto& Map = SearchCoverage;
    if (Grid.Step<=0.) return;
    // Contract only the active mask. Map indices, original contributors
    // and every guard's sampling cursor survive a later expansion.
    for (int32 I=0; I<Map.Points.Num(); ++I)
    {
        const bool bInside = FVector::Dist(Map.Points[I],Grid.Origin)<=SearchLimit+.001;
        if (bInside && Map.Visible[I]==Blocked) Map.Visible[I] = Map.Archived[I];
        else if (!bInside && Map.Visible[I]!=Blocked)
        {
            Map.Archived[I] = Map.Visible[I];
            Map.Visible[I] = Blocked;
        }
    }
    if (SearchLimit <= Map.Extent) return;
    // Only probe newly reachable space, bounded by the arena and the
    // current sphere, independent of how many searchers arrive.
    const int32 Half = FMath::CeilToInt(SearchLimit/Grid.Step);
    const auto Bounds = [&](double Origin,double Extent)
    {
        return FIntPoint(FMath::Max(-Half,FMath::CeilToInt((-Extent-Origin)/Grid.Step)),
                         FMath::Min( Half,FMath::FloorToInt((Extent-Origin)/Grid.Step)));
    };
    const FIntPoint Xs = Bounds(Grid.Origin.X,OrcenGallery::OuterX);
    const FIntPoint Ys = Bounds(Grid.Origin.Y,OrcenGallery::OuterY);
    for (const FSurface& Surface : Surfaces)
        for (int32 Y=Ys.X; Y<=Ys.Y; ++Y)
            for (int32 X=Xs.X; X<=Xs.Y; ++X)
            {
                const FVector Point = Surface.Project(Grid.Origin + FVector(X*Grid.Step,Y*Grid.Step,0.));
                const double Distance = FVector::Dist(Point,Grid.Origin);
                if (Distance>SearchLimit+.001 || (Map.Extent>0.f && Distance<=Map.Extent+.001) ||
                    !CanStand(GetWorld(),Point,Surface.bGallery)) continue;
                Map.Points.Add(Point);
                Map.Visible.Add(0);
                Map.Archived.Add(0);
            }
    Map.Extent = SearchLimit;
    Map.Stride = SamplingStride(Map.Points.Num());
}

int32 AOrcenFighter::SearchCoverageCount() const
{
    const AOrcenFighter* Lead = SearchLeader();
    const auto& Cells = (Lead ? Lead : this)->SearchCoverage.Visible;
    int32 Seen = 0;
    for (int32 Mark : Cells) Seen += Mark && Mark != OrcenCoverage::Blocked;
    return Seen;
}

int32 AOrcenFighter::SearchCellCount() const
{
    const AOrcenFighter* Lead = SearchLeader();
    const auto& Cells = (Lead ? Lead : this)->SearchCoverage.Visible;
    int32 Available = 0;
    for (int32 Mark : Cells) Available += Mark != OrcenCoverage::Blocked;
    return Available;
}

bool AOrcenFighter::SearchCellSeen(FVector Point) const
{
    using namespace OrcenCoverage;
    const AOrcenFighter* Lead = SearchLeader();
    const AOrcenFighter& Owner = Lead ? *Lead : *this;
    const auto& Cells = Owner.SearchCoverage.Visible;
    const int32 Index = FGrid(Owner).IndexAt(Point, Owner.SearchLimit);
    return Cells.IsValidIndex(Index) && Cells[Index] && Cells[Index] != Blocked;
}

void AOrcenFighter::RecordSearchCoverage(float Dt)
{
    using namespace OrcenCoverage;
    // Ownership follows the incident leader. The cursor and sampling clock
    // stay local so one guard never consumes another's observation budget.
    AOrcenFighter* Lead = SearchLeader();
    AOrcenFighter& Owner = Lead ? *Lead : *this;
    TArray<int32>& Cells = Owner.SearchCoverage.Visible;
    if (Owner.SearchCoverage.Extent<=0.f) Owner.ResizeSearchCoverage();
    SearchCoverage.NextSample -= Dt;
    if (SearchCoverage.NextSample > 0.f) return;
    SearchCoverage.NextSample = bScanning ? .055f : .10f;
    const FVector Pos = GetActorLocation(), Forward = GetActorForwardVector();
    const auto Params = SightQuery(GetWorld());
    const FGrid Grid(Owner);
    const double CosHalf = FMath::Cos(FMath::DegreesToRadians(.5 * OrcenTuning().SightAngle));
    int32 Budget = 16;
    for (int32 I = 0; I < Cells.Num() && Budget > 0; ++I)
    {
        const int32 Index = SearchCoverage.Cursor % Cells.Num();
        SearchCoverage.Cursor = (Index + Owner.SearchCoverage.Stride) % Cells.Num();
        if (Cells[Index]) continue;
        const FVector Point = Grid.Cell(Index);
        if (FVector::DistSquared2D(Pos, Point) > FMath::Square(OrcenTuning().SightDistance)) continue;
        if (FVector::DotProduct(Forward, (Point - Pos).GetSafeNormal2D()) < CosHalf) continue;
        --Budget;
        if (OpenView(GetWorld(), Pos, Point, Params)) Cells[Index] = GuardId;
    }
}

namespace OrcenCoverage
{
    // Read the whole party after everyone has ticked. These observations are
    // strictly for display and must never advance a guard's sampling cursor.
    struct FPartyView
    {
        struct FObserver { FVector Position, Forward; };
        UWorld* World;
        FCollisionQueryParams Params;
        TArray<FObserver, TInlineAllocator<6>> Observers;
        const double CosHalf = FMath::Cos(FMath::DegreesToRadians(.5 * OrcenTuning().SightAngle));

        explicit FPartyView(const AOrcenFighter& Leader)
            : World(Leader.GetWorld()), Params(SightQuery(World))
        {
            for (TActorIterator<AOrcenFighter> It(World); It; ++It)
            {
                if (!It->bFanningOut || !It->IsAlive() || It->IsHeld()) continue;
                if (*It != &Leader && It->SearchLeader() != &Leader) continue;
                Observers.Add({It->GetActorLocation(), It->GetActorForwardVector()});
            }
        }

        EDebugMark Classify(int32 Recorded, const FVector& Point) const
        {
            if (Recorded == Blocked) return EDebugMark::Blocked;
            // A new point stays amber until the actual gameplay sample lands.
            // Visible + Past therefore always equals the recorded seen count.
            if (!Recorded) return EDebugMark::Unchecked;
            for (const FObserver& Guard : Observers)
            {
                const FVector ToCell = (Point - Guard.Position).GetSafeNormal2D();
                if (FVector::DotProduct(Guard.Forward, ToCell) >= CosHalf &&
                    OpenView(World, Guard.Position, Point, Params)) return EDebugMark::Visible;
            }
            return EDebugMark::Past;
        }
    };

    EDebugMark DebugMarkAt(const AOrcenFighter& Leader, FVector Point)
    {
        const auto& Cells = Leader.CoverageSamples();
        const FGrid Grid(Leader);
        const int32 Index = Grid.IndexAt(Point, Leader.CoverageRadius());
        if (!Leader.bFanningOut || !Cells.IsValidIndex(Index)) return EDebugMark::Blocked;
        return FPartyView(Leader).Classify(Cells[Index], Grid.Cell(Index));
    }

    FDebugCounts DebugCounts(const AOrcenFighter& Leader, AHUD* HUD)
    {
        FDebugCounts Counts;
        const auto& Cells = Leader.CoverageSamples();
        if (!Leader.bFanningOut || Cells.IsEmpty() || (Leader.SearchLeader() && !Leader.IsSearchLeader())) return Counts;
        const FPartyView View(Leader);
        const FGrid Grid(Leader);
        FVector Eye = FVector::ZeroVector;
        int32 Width = 0, Height = 0;
        if (HUD)
        {
            APlayerController* PC = HUD->GetOwningPlayerController();
            FRotator Rotation;
            PC->GetPlayerViewPoint(Eye, Rotation);
            PC->GetViewportSize(Width, Height);
        }
        const float Scale = FMath::Clamp(Height / 720.f, 1.f, 2.5f);
        const FLinearColor Outline(.005f, .009f, .015f, .95f);
        for (int32 I = 0; I < Cells.Num(); ++I)
        {
            if (Cells[I] == Blocked) continue;
            const FVector Point = Grid.Cell(I);
            const EDebugMark Mark = View.Classify(Cells[I], Point);
            if (Mark == EDebugMark::Visible) ++Counts.Visible;
            else if (Mark == EDebugMark::Past) ++Counts.Past;
            else
            {
                ++Counts.Unchecked;
                if (OrcenGallery::Contains(Point)) ++Counts.UncheckedGallery;
            }
            if (!HUD) continue;

            // The marker is at floor level. Camera occlusion is separate from
            // the guards' visibility test and cannot change the party totals.
            const FVector Floor(Point.X, Point.Y, Point.Z-91.);
            const FVector Pixel = HUD->Project(Floor);
            if (Pixel.Z <= 0. || Pixel.X < 0. || Pixel.Y < 0. || Pixel.X >= Width || Pixel.Y >= Height ||
                View.World->LineTraceTestByChannel(Eye, Floor, ECC_Visibility)) continue;
            auto Square = [&](float Size, FLinearColor Color)
            {
                const int32 HalfSize = FMath::RoundToInt(.5f * Size * Scale);
                HUD->DrawRect(Color, FMath::RoundToInt(Pixel.X) - HalfSize,
                    FMath::RoundToInt(Pixel.Y) - HalfSize, 2 * HalfSize, 2 * HalfSize);
            };
            const bool bPast = Mark == EDebugMark::Past;
            const FColor Color = bPast ? PastColor : Mark == EDebugMark::Visible ? VisibleColor : UncheckedColor;
            const float Size = bPast ? 6.f : Mark == EDebugMark::Visible ? 8.f : 10.f;
            Square(Size + (bPast ? 2.f : 4.f), Outline);
            Square(Size, FLinearColor::FromSRGBColor(Color));
            if (bPast) Square(2.f, Outline);
        }
        return Counts;
    }
}

bool AOrcenFighter::ChooseSearchPoint(bool bReassign)
{
    using namespace OrcenCoverage;
    const AOrcenFighter* Lead = SearchLeader();
    const bool bFirst = SearchLeg == INDEX_NONE;
    const bool bAssign = bFirst || bReassign;
    const bool bHelper = Lead && Lead != this;
    const bool bTrail = bAssign && Lead == this;
    const FVector Pos = GetActorLocation();
    const double Radius = SearchLimit;
    const double MinStep = FMath::Min(160., Radius * .30);
    const double Spacing = FMath::Min(225., Radius * .46);
    SearchVia = FVector::ZeroVector;
    // No one should reserve an abandoned waypoint while waiting for the
    // new assignment. If time runs out the guard scans where they stand.
    SearchGoal = Pos;
    const double TravelBudget = (SearchRemaining - (bAssign && bHelper ? .60 : .20)) * WalkSpeed + ArrivalDistance;
    if (TravelBudget < MinStep) return false;
    TArray<FVector, TInlineAllocator<12>> Reserved, Directions, Committed;
    struct FExit { FVector Point; double Clearance; };
    TArray<FExit, TInlineAllocator<2>> SharedExits;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (*It == this || !It->Kind || !It->IsAlive()) continue;
        Reserved.Add(It->GetActorLocation());
        if (!Lead || It->SearchLeader() != Lead || !It->bFanningOut) continue;
        if (It->bInspecting || It->bCoordinating) Directions.Add(It->SearchHeading);
        else
        {
            Reserved.Add(It->SearchGoal);
            Directions.Add((It->SearchGoal - LastKnown).GetSafeNormal2D());
            if (!It->bScanning && It->Glimpse.Remaining <= 0.f && !It->IsHeld() &&
                It->SearchLeg >= 0 && It->LegElapsed < It->SearchTravelLimit)
            {
                if (!bAssign) Committed.Add(It->SearchGoal);
                // A scan can stop short of its goal. Keep the actual
                // dismount free while a teammate uses this single-file
                // crossing, without reserving the ladder itself.
                if (It->IsOnLadder() || It->ActivePassage == OrcenGallery::ViaLadder)
                {
                    const bool bUp = It->IsOnLadder() ? It->Traversal()==EOrcenTraversal::LadderUp : It->bAscending;
                    SharedExits.Add({bUp ? OrcenGallery::LadderTop() : OrcenGallery::LadderFoot(), ArrivalDistance +
                        GetCapsuleComponent()->GetScaledCapsuleRadius() + It->GetCapsuleComponent()->GetScaledCapsuleRadius()});
                }
            }
        }
    }

    // Score likely viewpoints first. Forecasting only affects choices, never
    // the map. A sample is painted exclusively by RecordSearchCoverage.
    const AOrcenFighter& Owner = Lead ? *Lead : *this;
    const auto& Cells = Owner.SearchCoverage.Visible;
    const FGrid Grid(Owner);
    TArray<FVector, TInlineAllocator<200>> Unseen;
    for (int32 I = 0; I < Cells.Num(); ++I)
        if (!Cells[I]) Unseen.Add(Grid.Cell(I));
    // Compare all viewpoints against the same evenly spaced sample of the
    // unchecked map. Rotate the sample between guards and successive legs.
    const auto Params = SightQuery(GetWorld());
    struct FProbe { FVector Point; bool bClaimed; };
    TArray<FProbe, TInlineAllocator<16>> Probes;
    const int32 Count = FMath::Min(16, Unseen.Num());
    const int64 ProbeOffset = bAssign ? 0 : int64(GuardId)*41 + int64(SearchLeg)*SamplingStride(Unseen.Num());
    for (int32 I = 0; I < Count; ++I)
    {
        const FVector Point = Unseen[(I * Unseen.Num() / Count + ProbeOffset) % Unseen.Num()];
        // A teammate's planned view is only a preference for this decision.
        // Recompute it from live destinations without changing observations.
        const bool bClaimed = Committed.ContainsByPredicate([&](FVector Stop)
        {
            return FVector::DistSquared2D(Stop, Point) >= 80.*80. && OpenView(GetWorld(),Stop,Point,Params);
        });
        Probes.Add({Point, bClaimed});
    }

    // Extra guards expand the search area, not the weight of the heat map.
    // Bound its influence so large parties still respect their own sectors.
    const double Density = FMath::Square(8. * Grid.Step / Radius);
    const double IdealLeg = bAssign ? FMath::Min(.70 * Radius, 5.5 * WalkSpeed) : 360.;

    // A sighting on a flight has a natural continuation. Give its exit
    // priority over corners in the same compass direction under the deck.
    const int32 Flight = OrcenGallery::StairSide(ApproachPoint);
    const bool bFollowFlight = bTrail && Flight && FMath::Abs(SearchHeading.X) > .5;
    const FVector Exit = SearchHeading.X * Flight > 0. ?
        OrcenGallery::StairTop(Flight) : OrcenGallery::StairFoot(Flight);
    const bool bOnDeck = OrcenGallery::Contains(Pos);
    // Compare the new views per second of walking and looking around.
    // A guard can still spot a target before finishing the scan.
    const double Scan = ScanTime(Kind, SearchLeg + 1);
    auto CoverageValue = [Scan](double Gain, double Travel) { return Gain / (Scan + Travel / WalkSpeed); };
    struct FOption { FVector Point; double Score, Travel; bool bTransition; double Potential; };
    TArray<FOption, TInlineAllocator<96>> Options;
    auto Consider = [&](FVector Point, const FSurface& Surface, bool bCorner)
    {
        Point = Surface.Project(Point);
        const bool bUpper = Surface.bGallery;
        if (bUpper && !OrcenGallery::Contains(Point)) return;
        const FVector Offset = Point - LastKnown;
        const double Depth = Offset.Size();
        if (Depth > Radius || (bAssign && Depth < Radius * .26) || FVector::Dist(Pos, Point) < MinStep) return;
        const bool bTransition = bUpper != bOnDeck || OrcenGallery::StairSide(Pos) || OrcenGallery::StairSide(Point);
        const double Step = bTransition ? OrcenGallery::TravelLowerBound(Pos, Point, WalkSpeed) : FVector::Dist(Pos, Point);
        if (Step > TravelBudget) return;
        const FVector Direction = Offset.GetSafeNormal2D();
        const double Heading = FMath::Clamp(FVector::DotProduct(Direction, SearchHeading), -1., 1.);
        // Helper assignments start with the new bearing. Later decisions can
        // deviate to find unseen ground without running a fresh group split.
        const bool bSector = bAssign && bHelper;
        double Score = bSector ? -14. * FMath::RadiansToDegrees(FMath::Acos(Heading)) :
            Heading * (bTrail ? 1900. : bFirst ? 1150. : 95.);
        Score += (bCorner ? (bTrail ? 560. : bSector ? 110. : 205.) : 0.) + 105. * Depth / Radius;
        if (bFollowFlight && Point.Equals(Exit, 1.)) Score += 1200.;
        Score -= FMath::Abs(Step - IdealLeg) * .50;
        for (const FVector& Occupied : Reserved)
            if (FVector::Dist(Occupied, Point) < Spacing) return;
        for (const FVector& Assigned : Directions)
            Score -= FMath::Max(0., FVector::DotProduct(Direction, Assigned) - .50) * (bAssign ? 1300. : 550.);
        for (int32 I = 0; I < RecentGoals.Num(); ++I)
        {
            if (FVector::Dist(RecentGoals[I], Point) >= MinStep) continue;
            if (I >= RecentGoals.Num() - 2) return;
            Score -= 300.;
        }
        double Potential = 0.;
        if (bAssign)
        {
            for (const FVector& Sample : Unseen)
            {
                const double Near = 1. - FVector::DistSquared(Sample, Point) / FMath::Square(Radius * .38);
                if (Near > 0. && OrcenGallery::Contains(Sample) == bUpper)
                    Score += Near * Density * (bTrail || !Lead ? 5. : 24.);
            }
        }
        else for (const FProbe& Probe : Probes)
        {
            // Estimate nearby coverage before spending sight rays.
            if (Probe.bClaimed) continue;
            const FVector& Sample = Probe.Point;
            const double Range = FVector::Dist2D(Sample, Point);
            if (Range >= 80. && Range <= OrcenTuning().SightDistance && OrcenGallery::Contains(Sample) == bUpper)
                Potential += 1. + FMath::Max(0., 1. - Range / 450.);
        }
        Options.Add({Point, Score, Step, bTransition, CoverageValue(Potential, Step)});
    };
    for (const FSurface& Surface : Surfaces)
    {
        for (const FVector& Corner : OrcenRoutes::GetCorners(GetWorld(), Surface.bGallery)) Consider(Corner, Surface, true);
        for (int32 I = 0; I < 20; ++I)
        {
            const FVector Bearing = SearchHeading.RotateAngleAxis(I * 18., FVector::UpVector);
            for (double Depth : {.94, .68, .42}) Consider(LastKnown + Bearing * Radius * Depth, Surface, false);
        }
    }
    if (!bAssign)
    {
        // A narrow aisle may have no route corner or radial point in the
        // right place. Look for views beside each actual unchecked sample.
        for (const FProbe& Probe : Probes)
            for (const FVector& Axis : {FVector::ForwardVector, -FVector::ForwardVector,
                                       FVector::RightVector, -FVector::RightVector})
                Consider(Probe.Point + Axis * 150., Surfaces[OrcenGallery::Contains(Probe.Point) ? 1 : 0], false);
    }
    Options.Sort([](const FOption& A, const FOption& B)
    {
        return A.Potential != B.Potential ? A.Potential > B.Potential : A.Score > B.Score;
    });
    double Best = -DBL_MAX, BestCoverage = -DBL_MAX;
    int32 Checked = 0, Routes = 0;
    for (int32 Index = 0; Index < Options.Num(); ++Index)
    {
        if (bAssign && Checked >= 6) break;
        // If the best estimates all look into cover or a teammate's
        // sector, spread eight more checks across the remaining choices.
        if (Checked >= 16)
        {
            if (BestCoverage > 0. || Checked >= 24) break;
            Index += (Options.Num() - Index - 1) / (24 - Checked);
        }
        const FOption& Option = Options[Index];
        if (SharedExits.ContainsByPredicate([&](const FExit& Crossing)
            { return FVector::Dist(Crossing.Point, Option.Point) < Crossing.Clearance; })) continue;
        // Reassign from the guard's actual position. GoTowards uses the
        // corner graph if cover separates the guard from the new sector.
        const bool bUseStairs = OrcenDais::Height(Option.Point) > 0. && OrcenDais::Height(Pos) <= 0.;
        const bool bDirect = !Option.bTransition && !bUseStairs && OrcenRoutes::Clear(GetWorld(), Pos, Option.Point);
        if (!CanStand(GetWorld(), Option.Point, OrcenGallery::Contains(Option.Point))) continue;
        double Travel = Option.Travel;
        if (bUseStairs)
        {
            const FVector Foot(OrcenDais::East + 75., OrcenDais::Center, 98.);
            Travel = PostDistance(Foot, WalkSpeed) + FVector::Dist(Foot,Option.Point);
        }
        else if (!bDirect && (bAssign || Option.bTransition)) Travel = PostDistance(Option.Point,WalkSpeed);
        // Leave a second to round a corner instead of promising a blocked
        // straight-line route to a late arrival near the end of a search.
        if (!bDirect && Travel + WalkSpeed > TravelBudget) continue;
        double Score = Option.Score - (bDirect ? 0. : Option.bTransition ? 120. : 480.);
        FVector Via = FVector::ZeroVector;
        if (bAssign && bHelper && !Option.bTransition && FVector::Dist2D(Pos, LastKnown) > Spacing &&
            FVector2D::Distance(FVector2D(LastKnown), FMath::ClosestPointOnSegment2D(
                FVector2D(LastKnown), FVector2D(Pos), FVector2D(Option.Point))) < Spacing * .6)
        {
            // If swapping sides would send this helper back through the
            // gathering point, take a clear flank past the lead instead.
            const FVector Right = FVector::CrossProduct(FVector::UpVector, (Option.Point - Pos).GetSafeNormal2D());
            for (double Sign : {1., -1.})
            {
                const FVector Flank = Surfaces[bOnDeck ? 1 : 0].Project(LastKnown + Right * (Sign * Spacing));
                const double Length = FVector::Dist(Pos, Flank) + FVector::Dist(Flank, Option.Point);
                if (Length > TravelBudget || (!Via.IsZero() && Length >= Travel) ||
                    Reserved.ContainsByPredicate([&](const FVector& Other) { return FVector::Dist(Other, Flank) < 110.; }) ||
                    OrcenGallery::StairSide(Flank) || !CanStand(GetWorld(),Flank,bOnDeck) || !OrcenRoutes::Clear(GetWorld(), Pos, Flank) ||
                    !OrcenRoutes::Clear(GetWorld(), Flank, Option.Point)) continue;
                Via = Flank;
                Travel = Length;
            }
            Score -= Via.IsZero() ? 560. : 90.;
        }
        ++Checked;
        int32 Gain = 0;
        bool bShared = false;
        for (const FProbe& Probe : Probes)
        {
            const FVector& Sample = Probe.Point;
            if (!bAssign && FVector::DistSquared2D(Option.Point, Sample) < 80.*80.) continue;
            if (!OpenView(GetWorld(), Option.Point, Sample, Params)) continue;
            if (Probe.bClaimed) bShared = true;
            else ++Gain;
        }
        if (bAssign) Score += Gain * (bTrail ? 5. : 12.);
        // Any new view wins over a shared one, and a shared view is still
        // better than revisiting ground the party has actually checked.
        auto Value = [&](double Length)
        {
            if (bAssign) return 0.;
            return Gain ? CoverageValue(Gain, Length) : bShared ? 0. : -1.;
        };
        if (!bAssign && !bDirect && !bUseStairs && !Option.bTransition)
        {
            // Price detours around cover only for promising alternatives.
            // Floor changes have already been priced with the full route.
            if ((!Gain && !bShared) || Value(Travel) < BestCoverage || Routes >= (Checked > 16 ? 6 : 4)) continue;
            ++Routes;
            Travel = PostDistance(Option.Point, WalkSpeed);
            if (Travel + WalkSpeed > TravelBudget) continue;
        }
        Score -= .50 * (FMath::Abs(Travel - IdealLeg) - FMath::Abs(Option.Travel - IdealLeg));
        const double Coverage = Value(Travel);
        if (Coverage > BestCoverage || (Coverage == BestCoverage && Score > Best))
        {
            Best = Score;
            BestCoverage = Coverage;
            SearchGoal = Option.Point;
            SearchVia = Via;
            SearchTravelLimit = FMath::Max(3.5, Travel / WalkSpeed + (bDirect ? 1.5 : 3.));
        }
    }
    if (Best == -DBL_MAX) return false;
    if (!bAssign) ActivePassage = 0;
    if (RecentGoals.Num() >= 6) RecentGoals.RemoveAt(0);
    RecentGoals.Add(SearchGoal);
    ++SearchLeg;
    bScanning = false;
    LegElapsed = RouteRefresh = 0.f;
    OrcenRecorder::Event(TEXT("search_move"), *this, nullptr, SearchLeg);
    return true;
}

void AOrcenFighter::BalanceStairAssignments(TArrayView<AOrcenFighter*> Helpers)
{
    using namespace OrcenGallery;
    // Bearings alone cannot tell which floor a useful vantage point is on.
    // Once the actual goals are known, avoid sending helpers past one
    // another if trading sectors shortens both trips. Leave the lead's
    // trail, active scans, committed climbs and planned flanks intact.
    auto CanTrade = [](const AOrcenFighter& Guard)
    {
        return !Guard.bScanning && !Guard.IsClimbing() && Guard.SearchVia.IsZero() &&
            !Guard.RecentGoals.IsEmpty() && !StairSide(Guard.SearchGoal) && OrcenDais::Height(Guard.SearchGoal) == 0. &&
            (StairSide(Guard.GetActorLocation()) || Contains(Guard.GetActorLocation()) != Contains(Guard.SearchGoal));
    };
    auto Retarget = [](AOrcenFighter& Guard, double Distance)
    {
        Guard.RecentGoals.Last() = Guard.SearchGoal;
        Guard.ActivePassage = 0;
        Guard.SearchTravelLimit = FMath::Max(3.5, Distance / OrcenCoverage::WalkSpeed + 3.);
    };
    // Match opposite destinations in one pass. A zero-cost pairing just
    // leaves both assignments in place, including any unpaired helpers.
    struct FTrip { AOrcenFighter* Guard; double Distance; };
    TArray<FTrip> Up, Down;
    for (auto* Guard : Helpers)
    {
        if (!CanTrade(*Guard)) continue;
        const double Distance = Guard->PostDistance(Guard->SearchGoal, OrcenCoverage::WalkSpeed);
        if (Distance==DBL_MAX) continue;
        (Contains(Guard->SearchGoal) ? Up : Down).Add(FTrip{Guard,Distance});
    }
    if (Up.IsEmpty() || Down.IsEmpty()) return;
    const int32 Count = FMath::Max(Up.Num(),Down.Num());
    TArray<double> Costs;
    Costs.Init(0.,Count*Count);
    for (int32 I=0; I<Up.Num(); ++I)
        for (int32 J=0; J<Down.Num(); ++J)
        {
            const double SavedA = Up[I].Distance - Up[I].Guard->PostDistance(Down[J].Guard->SearchGoal, OrcenCoverage::WalkSpeed);
            const double SavedB = Down[J].Distance - Down[J].Guard->PostDistance(Up[I].Guard->SearchGoal, OrcenCoverage::WalkSpeed);
            if (SavedA>100. && SavedB>100.) Costs[I*Count+J] = -(SavedA+SavedB);
        }
    const auto Trades = OrcenCoverage::MinimumAssignment(Costs,Count);
    for (int32 I=0; I<Up.Num(); ++I)
    {
        const int32 J = Trades[I];
        if (Costs[I*Count+J]>=0.) continue;
        auto& A = *Up[I].Guard;
        auto& B = *Down[J].Guard;
        Swap(A.SearchGoal,B.SearchGoal);
        Swap(A.SearchHeading,B.SearchHeading);
        Retarget(A,A.PostDistance(A.SearchGoal,OrcenCoverage::WalkSpeed));
        Retarget(B,B.PostDistance(B.SearchGoal,OrcenCoverage::WalkSpeed));
        OrcenRecorder::Event(TEXT("search_trade"), A, &B, -Costs[I*Count+J]);
    }
}

void AOrcenFighter::BeginScan()
{
    using namespace OrcenCoverage;
    bScanning = true;
    SearchVia = FVector::ZeroVector;
    LegElapsed = RouteRefresh = 0.f;
    GetCharacterMovement()->StopMovementImmediately();
    ScanYaw = GetActorRotation().Yaw;
    if (bInspecting)
    {
        ScanDuration = 1.05f;
        RecordSearchCoverage(0.f);
        // Take the long way round to check both shoulders, ending on the
        // last observed direction of travel before committing to that route.
        ScanFocus = FMath::FindDeltaAngleDegrees(ScanYaw, SearchHeading.Rotation().Yaw);
        ScanFocus += ScanFocus > 0. ? -360. : 360.;
        OrcenRecorder::Event(TEXT("search_inspect"), *this);
        return;
    }
    ScanDuration = ScanTime(Kind, SearchLeg);
    ScanFocus = 0.;
    const AOrcenFighter* Lead = SearchLeader();
    const AOrcenFighter& Owner = Lead ? *Lead : *this;
    const auto& Cells = Owner.SearchCoverage.Visible;
    const FGrid Grid(Owner);
    const FVector Pos = GetActorLocation();
    const auto Params = SightQuery(GetWorld());
    FVector Aim = FVector::ZeroVector, FirstView = FVector::ZeroVector;
    int32 Budget = 24;
    for (int32 I = 0; I < Cells.Num() && Budget > 0; ++I)
    {
        const int32 Index = (I * Owner.SearchCoverage.Stride + SearchCoverage.Cursor) % Cells.Num();
        if (Cells[Index]) continue;
        const FVector Point = Grid.Cell(Index);
        if (FVector::DistSquared2D(Pos, Point) > FMath::Square(OrcenTuning().SightDistance)) continue;
        --Budget;
        if (!OpenView(GetWorld(), Pos, Point, Params)) continue;
        const FVector Direction = (Point - Pos).GetSafeNormal2D();
        if (FirstView.IsNearlyZero()) FirstView = Direction;
        Aim += Direction;
    }
    // Opposing pockets can average to a blind wall. Finish the scan
    // facing at least one genuine line of sight from the arrival point.
    if (Aim.IsNearlyZero() || FVector::DotProduct(Aim.GetSafeNormal2D(), FirstView) <
        FMath::Cos(FMath::DegreesToRadians(.5 * OrcenTuning().SightAngle))) Aim = FirstView;
    if (!Aim.IsNearlyZero()) ScanFocus = FMath::FindDeltaAngleDegrees(ScanYaw, Aim.Rotation().Yaw);
    OrcenRecorder::Event(TEXT("search_scan"), *this, nullptr, SearchLeg);
}

void AOrcenFighter::UpdateSweep(float Dt)
{
    RecordSearchCoverage(Dt);
    LegElapsed += Dt;
    if (!bScanning)
    {
        // Allow incoming guards enough time to reach their sector, but stop
        // pushing through a blocked route and reassess from the current spot.
        const double Distance = FVector::Dist(GetActorLocation(), SearchGoal);
        if (Distance < OrcenCoverage::ArrivalDistance || LegElapsed > SearchTravelLimit) BeginScan();
        else
        {
            if (!SearchVia.IsZero() && FVector::Dist(GetActorLocation(), SearchVia) < OrcenCoverage::ArrivalDistance)
            {
                SearchVia = FVector::ZeroVector;
                RouteRefresh = 0.f;
            }
            GoTowards(SearchVia.IsZero() ? SearchGoal : SearchVia, Dt, OrcenCoverage::WalkSpeed);
        }
        return;
    }
    const double Phase = FMath::Min(1.f, LegElapsed / ScanDuration);
    const double Arc = bInspecting ? 0. : ((Kind + SearchLeg) % 2 ? 70. : -70.);
    const double Turn = ScanFocus * Phase + Arc * FMath::Sin(2. * UE_DOUBLE_PI * Phase);
    SetActorRotation(FRotator(0., ScanYaw + Turn, 0.));
    if (Phase >= 1.)
    {
        bInspecting = false;
        if (!ChooseSearchPoint()) BeginScan();
    }
}
