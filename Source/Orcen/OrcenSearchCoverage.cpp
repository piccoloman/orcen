#include "OrcenSearchCoverage.h"

#include "OrcenArena.h"
#include "OrcenFighter.h"
#include "OrcenHills.h"
#include "OrcenRecorder.h"
#include "OrcenVision.h"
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

    FVector OnHillGround(FVector Point)
    {
        Point.Z = OrcenHills::Height(Point) + 98.;
        return Point;
    }

    bool OnGallery(FVector Point)
    {
        return !OrcenHills::Enabled() && OrcenGallery::Contains(Point);
    }

    int32 SamplingStride(int32 Count)
    {
        // Visit every index once before repeating, even when the point
        // count or the remaining unchecked subset is a multiple of 73.
        int32 Stride = 73;
        while (Count > 0 && std::gcd(Stride, Count) != 1) ++Stride;
        return Stride;
    }

    // The courtyard has both stair height and a separate gallery surface.
    // The hills supply a single continuous ground surface.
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
        {false, [](FVector P) { return OrcenHills::Enabled() ? OrcenHills::Height(P) :
            OrcenDais::Height(P) + OrcenGallery::StairHeight(P); }},
        {true, [](FVector) { return OrcenGallery::DeckZ; }}
    };

    TConstArrayView<FSurface> SearchSurfaces()
    {
        return MakeArrayView(Surfaces, OrcenHills::Enabled() ? 1 : 2);
    }

    bool FSearchArea::Contains(FVector Point, double Radius) const
    {
        const double Limit = FMath::Square(Radius + .001);
        if (FVector::DistSquared(Point,Origin) <= Limit) return true;
        for (const FVector& Center : AdditionalOrigins)
            if (FVector::DistSquared(Point,Center) <= Limit) return true;
        if (bGallery.IsSet() && OnGallery(Point) != bGallery.GetValue()) return false;
        const FVector Offset = Point - Exit;
        for (const FVector& Direction : Directions)
        {
            const double Forward = Offset.Dot(Direction);
            if (Forward <= 0.) continue;
            FVector Center = Exit + Direction * FMath::Min(Forward,Extension(Radius));
            if (OrcenHills::Enabled()) Center = OnHillGround(Center);
            if (FVector::DistSquared(Point, Center) <= Limit) return true;
        }
        return false;
    }

    FSearchArea MakeSearchArea(FVector Report, FVector Approach, FVector Heading)
    {
        FSearchArea Area;
        Area.Origin = Report;
        Area.Exit = Approach;
        Heading = Heading.GetSafeNormal2D();
        if (!Heading.IsZero())
        {
            Area.Directions.Add(Heading);
            if (!OrcenHills::Enabled() && !Report.Equals(Approach,1.)) Area.bGallery = OnGallery(Approach);
        }
        return Area;
    }

    struct FGrid
    {
        const AOrcenFighter& Leader;
        const FSearchArea Area;
        const FVector GridOrigin;
        const double Step;
        explicit FGrid(const AOrcenFighter& Owner)
            : Leader(Owner), Area(Owner.SearchArea()),
              GridOrigin(Owner.CoveragePoints().IsEmpty() ? Area.Origin : Owner.CoveragePoints()[0]),
              Step(Owner.BaseSearchRadius() / (Owner.SearchPartyId() ? 10. : 8.)) {}

        const FVector& Cell(int32 Index) const { return Leader.CoveragePoints()[Index]; }

        FIntPoint Column(FVector Point) const
        {
            return FIntPoint(FMath::RoundToInt((Point.X-GridOrigin.X)/Step),
                FMath::RoundToInt((Point.Y-GridOrigin.Y)/Step));
        }

        int32 IndexAt(FVector Point, double Radius) const
        {
            if (Step <= 0. || !Area.Contains(Point,Radius)) return INDEX_NONE;
            const bool bHills = OrcenHills::Enabled();
            if (bHills && FMath::Abs(Point.Z-OnHillGround(Point).Z) > 60.) return INDEX_NONE;
            const FIntPoint Target = Column(Point);
            Point.X = GridOrigin.X + Target.X*Step;
            Point.Y = GridOrigin.Y + Target.Y*Step;
            // A rounded column can straddle a landing or stair edge. Never
            // answer from another surface on the opposite side of a drop.
            return Leader.CoveragePoints().IndexOfByPredicate([Point,bHills](const FVector& Sample)
            {
                return FMath::IsNearlyEqual(Point.X,Sample.X,.001) && FMath::IsNearlyEqual(Point.Y,Sample.Y,.001) &&
                    (bHills || FMath::Abs(Point.Z-Sample.Z)<=60.);
            });
        }
    };

    bool CanOccupy(UWorld* World, FVector Point, bool bUpper)
    {
        // Exclude the exterior of the arena walls and the solid footprints of
        // screens, tombs and pillars. Camera collision ignores moving fighters.
        if (OrcenHills::Enabled())
            return !bUpper && FMath::Abs(Point.X) <= 2360. && FMath::Abs(Point.Y) <= 1660. &&
                OrcenRoutes::Clear(World, Point, Point, true);
        if (bUpper && !OnGallery(Point)) return false;
        if (!bUpper && FMath::Abs(Point.X-OrcenGallery::LadderFace+10.) < 50. &&
            FMath::Abs(Point.Y-OrcenGallery::LadderY) < 93.)
            return false;
        // A capsule on a tread can overlap the next 20 cm riser at its feet.
        const float HalfHeight = OrcenGallery::StairSide(Point) ? 76.f : 83.f;
        return FMath::Abs(Point.X) <= 2360. && FMath::Abs(Point.Y) <= (bUpper ? OrcenGallery::OuterY-40. : 1660.) &&
            (!World->OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_Camera,
                FCollisionShape::MakeCapsule(39.f, HalfHeight)) || OrcenRoutes::Clear(World, Point, Point, true));
    }

    FCollisionQueryParams SightQuery(UWorld* World)
    {
        FCollisionQueryParams Params(SCENE_QUERY_STAT(OrcenSearchSight), false);
        for (TActorIterator<AOrcenFighter> It(World); It; ++It) Params.AddIgnoredActor(*It);
        return Params;
    }

    bool OpenView(UWorld* World, const FVector& From, const FVector& To,
        const FCollisionQueryParams& Params, double EyeHeight)
    {
        // Match HasSight's eye height and use its lower, crouching target.
        return FVector::DistSquared(From, To) <= FMath::Square(OrcenVision::MaxRange()) &&
            !World->LineTraceTestByChannel(From + FVector(0,0,EyeHeight), To, ECC_Visibility, Params);
    }
}

void AOrcenFighter::ResetSearchCoverage()
{
    const uint64 Revision = SearchCoverage.Revision + 1;
    SearchCoverage = {};
    SearchCoverage.Revision = Revision;
    SearchCoverage.Cursor = int64(GuardId)*41;
    SearchObservation = {};
}

void AOrcenFighter::ResizeSearchCoverage()
{
    using namespace OrcenCoverage;
    const FGrid Grid(*this);
    auto& Map = SearchCoverage;
    if (Grid.Step<=0. || SearchLimit<=0.f) return;
    // Keep a common lattice across the whole union. Samples stay in place
    // when a radius changes or an area leaves and later rejoins the search.
    TSet<FIntVector> Sampled;
    Sampled.Reserve(Map.Points.Num());
    bool bChanged = false;
    for (int32 I=0; I<Map.Points.Num(); ++I)
    {
        const FVector& Point = Map.Points[I];
        const FIntPoint Column = Grid.Column(Point);
        Sampled.Add(FIntVector(Column.X,Column.Y,FMath::RoundToInt(Point.Z*1000.)));
        const bool bInside = Grid.Area.Contains(Point,SearchLimit);
        if (bInside && Map.Visible[I]==Blocked)
        {
            Map.Visible[I] = Map.Archived[I];
            bChanged = true;
        }
        else if (!bInside && Map.Visible[I]!=Blocked)
        {
            Map.Archived[I] = Map.Visible[I];
            Map.Visible[I] = Blocked;
            bChanged = true;
        }
    }
    const FVector& Origin = Grid.GridOrigin;
    FVector Min = Grid.Area.Origin, Max = Min;
    for (const FVector& Center : Grid.Area.AdditionalOrigins)
    {
        Min = Min.ComponentMin(Center);
        Max = Max.ComponentMax(Center);
    }
    for (const FVector& Direction : Grid.Area.Directions)
    {
        const FVector End = Grid.Area.Exit + Direction * Grid.Area.Extension(SearchLimit);
        Min = Min.ComponentMin(Grid.Area.Exit).ComponentMin(End);
        Max = Max.ComponentMax(Grid.Area.Exit).ComponentMax(End);
    }
    const auto Bounds = [&](double Center,double Lo,double Hi,double Extent)
    {
        return FIntPoint(FMath::CeilToInt((FMath::Max(-Extent,Lo-SearchLimit)-Center)/Grid.Step),
                         FMath::FloorToInt((FMath::Min(Extent,Hi+SearchLimit)-Center)/Grid.Step));
    };
    const FIntPoint Xs = Bounds(Origin.X,Min.X,Max.X,OrcenGallery::OuterX);
    const FIntPoint Ys = Bounds(Origin.Y,Min.Y,Max.Y,OrcenGallery::OuterY);
    for (const FSurface& Surface : SearchSurfaces())
        for (int32 Y=Ys.X; Y<=Ys.Y; ++Y)
            for (int32 X=Xs.X; X<=Xs.Y; ++X)
            {
                const FVector Point = Surface.Project(Origin + FVector(X*Grid.Step,Y*Grid.Step,0.));
                const FIntVector Key(X,Y,FMath::RoundToInt(Point.Z*1000.));
                if (Sampled.Contains(Key)) continue;
                if (!Grid.Area.Contains(Point,SearchLimit) || !CanOccupy(GetWorld(),Point,Surface.bGallery)) continue;
                Sampled.Add(Key);
                Map.Points.Add(Point);
                Map.Visible.Add(0);
                Map.Archived.Add(0);
                bChanged = true;
            }
    Map.Extent = SearchLimit;
    Map.Stride = SamplingStride(Map.Points.Num());
    if (bChanged)
    {
        Map.CompletedFrame.Reset();
        ++Map.Revision;
    }
}

void AOrcenFighter::MergeSearchCoverage(const FOrcenSearchCoverage& Other)
{
    using namespace OrcenCoverage;
    ResizeSearchCoverage();
    const FGrid Grid(*this);
    auto& Map = SearchCoverage;
    if (Grid.Step <= 0. || Map.Points.IsEmpty() || &Map == &Other) return;
    TMap<FIntPoint,TArray<int32,TInlineAllocator<2>>> Columns;
    Columns.Reserve(Map.Points.Num());
    for (int32 I=0; I<Map.Points.Num(); ++I) Columns.FindOrAdd(Grid.Column(Map.Points[I])).Add(I);
    for (int32 I=0; I<Other.Points.Num(); ++I)
    {
        const int32 Mark = Other.Visible[I] == Blocked ? Other.Archived[I] : Other.Visible[I];
        if (Mark <= 0) continue;
        const FVector& Point = Other.Points[I];
        const auto* Nearby = Columns.Find(Grid.Column(Point));
        if (!Nearby) continue;
        int32 Closest = INDEX_NONE;
        double HeightGap = 60.;
        for (int32 Index : *Nearby)
        {
            const FVector& Sample = Map.Points[Index];
            const double Gap = FMath::Abs(Point.Z-Sample.Z);
            if (Gap > HeightGap || OnGallery(Sample) != OnGallery(Point)) continue;
            HeightGap = Gap;
            Closest = Index;
        }
        if (Closest == INDEX_NONE) continue;
        int32& Current = Map.Visible[Closest] == Blocked ? Map.Archived[Closest] : Map.Visible[Closest];
        if (!Current) Current = Mark;
    }
    Map.CompletedFrame.Reset();
}

int32 AOrcenFighter::SearchCoverageCount() const
{
    const AOrcenFighter* Lead = SearchLeader();
    const auto& Cells = (Lead ? Lead : this)->SearchCoverage.Visible;
    int32 Seen = 0;
    for (int32 Mark : Cells) Seen += Mark && Mark != OrcenCoverage::Blocked;
    return Seen;
}

int32 AOrcenFighter::SearchCoveragePass() const
{
    const AOrcenFighter* Lead = IsPriest() && !Party ? EscortSearchLeader() : SearchLeader();
    const AOrcenFighter& Owner = Lead ? *Lead : *this;
    return Owner.bFanningOut ? Owner.SearchCoverage.Pass : 0;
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

AOrcenFighter* AOrcenFighter::EscortSearchLeader() const
{
    if (!IsPriest() || !bSearching || bHasContact || SeekingGuards() || !IsAlive() || IsHeld()) return nullptr;
    const AOrcenFighter* Guard = PriestProtector();
    if (!Guard || !Guard->IsAlive() || Guard->IsHeld() || GetDistanceTo(Guard) > OrcenTuning().AlertRadius || !Guard->Party || Guard->Party != Priest.Incident.Pin())
        return nullptr;
    AOrcenFighter* Lead = Guard->SearchLeader();
    return Lead && Lead->bFanningOut && Lead->SearchSecondsLeft() > 0.f ? Lead : nullptr;
}

int32 AOrcenFighter::SearchContribution() const
{
    if (!Kind || (!IsPriest() && !bFanningOut)) return 0;
    const AOrcenFighter* Lead = IsPriest() && !Party ? EscortSearchLeader() : SearchLeader();
    if (IsPriest() && !Lead) return 0;
    int32 Cells = 0;
    for (int32 Mark : (Lead ? Lead : this)->SearchCoverage.Visible)
        Cells += Mark == GuardId;
    return Cells;
}

void AOrcenFighter::RecordSearchCoverage(float Dt)
{
    using namespace OrcenCoverage;
    // Ownership follows the incident leader. The cursor and sampling clock
    // stay local so one observer never consumes another's observation budget.
    AOrcenFighter* Lead = IsPriest() && !Party ? EscortSearchLeader() : SearchLeader();
    if (IsPriest() && !Lead)
    {
        SearchObservation = {};
        return;
    }
    AOrcenFighter& Owner = Lead ? *Lead : *this;
    auto& Map = Owner.SearchCoverage;
    TArray<int32>& Cells = Map.Visible;
    if (Map.Extent<=0.f) Owner.ResizeSearchCoverage();
    auto& Observation = SearchObservation;
    if (Observation.Owner.Get() != &Owner || Observation.Revision != Map.Revision ||
        GFrameCounter - Observation.LastFrame > 1 || Dt > .25f)
    {
        Observation.Cells.Reset();
        Observation.Owner = &Owner;
        Observation.Revision = Map.Revision;
    }
    Observation.LastFrame = GFrameCounter;
    const bool bLive = Owner.bFanningOut && Owner.SearchSecondsLeft() > 0.f;
    if (!bLive) Observation.Cells.Reset();

    SearchCoverage.NextSample -= Dt;
    const bool bSample = SearchCoverage.NextSample <= 0.f;
    if (!bSample && Observation.Cells.IsEmpty()) return;
    if (bSample) SearchCoverage.NextSample = bScanning ? .055f : .10f;
    if (bSample && !Cells.Contains(0))
    {
        Observation.Cells.Reset();
        if (!bLive ||
            !Cells.ContainsByPredicate([](int32 Mark){ return Mark > 0; })) return;
        if (!Map.CompletedFrame) Map.CompletedFrame = GFrameCounter;
        if (*Map.CompletedFrame == GFrameCounter) return;
        // The complete pass stays available to every observer for that
        // frame. Clear old observations outside the current extent too so
        // a returning helper cannot restore marks from the previous pass.
        for (int32& Mark : Cells)
            if (Mark != Blocked) Mark = 0;
        for (int32& Mark : Map.Archived) Mark = 0;
        Map.CompletedFrame.Reset();
        Owner.ClearRecentSearchGoals();
        OrcenRecorder::Event(TEXT("search_pass_complete"),Owner,nullptr,Map.Pass);
        ++Map.Pass;
        ++Map.Revision;
        return;
    }
    // A party can expand after completing an inner area. New active samples
    // need to be seen before the shared pass can roll over.
    if (bSample) Map.CompletedFrame.Reset();
    const FVector Pos = GetActorLocation(), Forward = GetActorForwardVector();
    const double EyeHeight = bCrouchedStance ? OrcenCover::CrouchedEyeOffset : 50.;
    const auto Params = SightQuery(GetWorld());
    const FGrid Grid(Owner);
    bool bMarked = false;
    auto Mark = [&](int32 Index)
    {
        Cells[Index] = GuardId;
        bMarked = true;
    };
    const auto& T = OrcenTuning();
    const float CrouchExposure = 2.f * FMath::Clamp(T.SearchDetectTime,.05f,FMath::Max(.10f,T.DetectTime)-.05f) / RecognitionMultiplier;
    // Recheck these few cell rays every tick, independent of the rotating
    // sampler. A lost view discards all progress for that observer.
    Observation.Cells.RemoveAll([&](FOrcenSearchObservation::FCell& Cell)
    {
        if (!Cells.IsValidIndex(Cell.Index) || Cells[Cell.Index]) return true;
        const FVector Point = Grid.Cell(Cell.Index);
        const auto View = OrcenVision::Evaluate(Forward,Point-Pos,T);
        if (View.Rate <= 0.f || !OpenView(GetWorld(),Pos,Point,Params,EyeHeight)) return true;
        Cell.Exposure += Dt * View.Rate;
        if (!View.bFocused && Cell.Exposure < CrouchExposure) return false;
        Mark(Cell.Index);
        return true;
    });

    constexpr int32 PendingLimit = 8, WeakProbeLimit = 4;
    int32 FocusedBudget = 16, WeakBudget = WeakProbeLimit;
    for (int32 I = 0; bSample && I < Cells.Num() && FocusedBudget > 0; ++I)
    {
        const int32 Index = SearchCoverage.Cursor % Cells.Num();
        SearchCoverage.Cursor = (Index + Owner.SearchCoverage.Stride) % Cells.Num();
        if (Cells[Index]) continue;
        const FVector Point = Grid.Cell(Index);
        const auto View = OrcenVision::Evaluate(Forward,Point-Pos,T);
        if (View.Rate <= 0.f) continue;
        if (View.bFocused) --FocusedBudget;
        else
        {
            if (!bLive || WeakBudget <= 0 || Observation.Cells.Num() >= PendingLimit ||
                Observation.Cells.ContainsByPredicate([Index](const auto& Cell){ return Cell.Index == Index; })) continue;
            --WeakBudget;
        }
        if (OpenView(GetWorld(), Pos, Point, Params, EyeHeight))
        {
            if (View.bFocused) Mark(Index);
            else Observation.Cells.Add({Index});
        }
    }
    if (bMarked && !Cells.Contains(0)) Map.CompletedFrame = GFrameCounter;
}

namespace OrcenCoverage
{
    // Read the whole party after everyone has ticked. These observations are
    // strictly for display and must never advance a guard's sampling cursor.
    struct FPartyView
    {
        struct FObserver { FVector Position, Forward; double EyeHeight; };
        UWorld* World;
        FCollisionQueryParams Params;
        TArray<FObserver, TInlineAllocator<6>> Observers;

        explicit FPartyView(const AOrcenFighter& Leader)
            : World(Leader.GetWorld()), Params(SightQuery(World))
        {
            for (TActorIterator<AOrcenFighter> It(World); It; ++It)
            {
                if (!It->IsAlive() || It->IsHeld()) continue;
                if (It->IsPriest() && !It->SearchLeader())
                {
                    if (It->EscortSearchLeader() != &Leader) continue;
                }
                else if (!It->bFanningOut || (*It != &Leader && It->SearchLeader() != &Leader)) continue;
                Observers.Add({It->GetActorLocation(), It->GetActorForwardVector(),
                    It->bCrouchedStance ? OrcenCover::CrouchedEyeOffset : 50.});
            }
        }

        EDebugMark Classify(int32 Recorded, const FVector& Point, bool bShowUnchecked = true) const
        {
            if (Recorded == Blocked) return EDebugMark::Blocked;
            if (!Recorded && !bShowUnchecked) return EDebugMark::Unchecked;
            for (const FObserver& Guard : Observers)
            {
                if (OrcenVision::Evaluate(Guard.Forward,Point-Guard.Position).Rate > 0.f &&
                    OpenView(World, Guard.Position, Point, Params, Guard.EyeHeight))
                    return Recorded ? EDebugMark::Visible : EDebugMark::UncheckedVisible;
            }
            return Recorded ? EDebugMark::Past : EDebugMark::Unchecked;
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
            // Unchecked live sight is an overlay detail. The capture counts
            // can classify unchecked cells without tracing them.
            const EDebugMark Mark = View.Classify(Cells[I], Point, false);
            if (Mark == EDebugMark::Visible) ++Counts.Visible;
            else if (Mark == EDebugMark::Past) ++Counts.Past;
            else
            {
                ++Counts.Unchecked;
                if (OnGallery(Point)) ++Counts.UncheckedGallery;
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
            const EDebugMark DrawMark = Mark == EDebugMark::Unchecked ? View.Classify(0,Point) : Mark;
            const FColor Color = bPast ? PastColor : Mark == EDebugMark::Visible ? VisibleColor :
                DrawMark == EDebugMark::UncheckedVisible ? UncheckedVisibleColor : UncheckedColor;
            const float Size = bPast ? 6.f : Mark == EDebugMark::Visible ? 8.f : 10.f;
            Square(Size + (bPast ? 2.f : 4.f), Outline);
            Square(Size, FLinearColor::FromSRGBColor(Color));
            if (bPast) Square(2.f, Outline);
        }
        return Counts;
    }
}

namespace OrcenCoverage
{
    constexpr int32 NearProbeCount = 8, SpreadProbeCount = 16;
    struct FSearchProbe
    {
        FVector Point;
        bool bClaimed;
    };

    struct FSearchForecast
    {
        uint32 Seen = 0;
        FVector ViewHeading = FVector::ZeroVector;
        double Rate = -1.;
    };

    double ForecastEye(UWorld* World, FVector At, FVector Ahead)
    {
        if (OrcenHills::Enabled()) return 50.;
        if (OrcenGallery::StairSide(At)) return 50.;
        return !OrcenRoutes::Clear(World,At,At) ||
            (!OrcenRoutes::Clear(World,At,Ahead) && OrcenRoutes::Clear(World,At,Ahead,true)) ?
            OrcenCover::CrouchedEyeOffset : 50.;
    }

    void TrimArrival(TArray<FVector>& Path)
    {
        // Walking stops at the arrival threshold, so the destination does
        // not automatically grant a view from the other side of a lip.
        double Left = ArrivalDistance-3.;
        const bool bHills = OrcenHills::Enabled();
        while (Path.Num() > 1)
        {
            const FVector Start = Path[Path.Num()-2];
            const FVector End = Path.Last();
            const double Span = bHills ? FVector::Dist2D(Start,End) : FVector::Dist(Start,End);
            if (Span > Left)
            {
                Path.Last() = FMath::Lerp(Start,End,1.-Left/Span);
                if (bHills) Path.Last() = OnHillGround(Path.Last());
                return;
            }
            Left -= Span;
            Path.Pop();
        }
    }

    FSearchForecast ForecastView(UWorld* World, TConstArrayView<FVector> Path, TConstArrayView<FSearchProbe> Probes,
        const FCollisionQueryParams& Params, FVector Forward, double WalkTime, double TimeLeft, float TurnRate,
        double PlanCost)
    {
        FSearchForecast Opt;
        if (Path.IsEmpty() || Probes.IsEmpty()) return Opt;
        const double Range2 = FMath::Square(OrcenVision::MaxFocusedRange());
        const double TurnSpeed = FMath::Max(90.,double(TurnRate));
        auto Observe = [&](FVector At, FVector Facing, double Height)
        {
            for (int32 I = 0; I < Probes.Num(); ++I)
            {
                const uint32 Bit = uint32(1) << I;
                if ((Opt.Seen & Bit) || Probes[I].bClaimed) continue;
                const FVector Gap = Probes[I].Point-At;
                if (Gap.SizeSquared() > Range2 || !OrcenVision::Evaluate(Facing,Gap).bFocused) continue;
                if (OpenView(World,At,Probes[I].Point,Params,Height)) Opt.Seen |= Bit;
            }
        };

        if (Path.Num() > 1)
        {
            TArray<double,TInlineAllocator<32>> Along{0.};
            for (int32 I = 1; I < Path.Num(); ++I)
                Along.Add(Along.Last()+FVector::Dist(Path[I-1],Path[I]));
            const double Length = Along.Last();
            const int32 Samples = FMath::Clamp(FMath::CeilToInt(Length/245.)+1,2,8);
            int32 Leg = 1;
            for (int32 I = 0; I < Samples; ++I)
            {
                const double Distance = Length*I/(Samples-1);
                while (Leg+1 < Path.Num() && Distance > Along[Leg]) ++Leg;
                const double Span = Along[Leg]-Along[Leg-1];
                if (Span <= UE_SMALL_NUMBER) continue;
                FVector At = FMath::Lerp(Path[Leg-1],Path[Leg],(Distance-Along[Leg-1])/Span);
                if (OrcenHills::Enabled()) At = OnHillGround(At);
                const FVector Tangent = (Path[Leg]-Path[Leg-1]).GetSafeNormal2D();
                // The shaft moves vertically and its visibility is checked
                // from the adjoining actual landings, not from invented yaw.
                if (Tangent.IsNearlyZero()) continue;
                const FRotator Heading(0.,Tangent.Rotation().Yaw,0.);
                Forward = FMath::RInterpConstantTo(Forward.Rotation(),Heading,
                    I ? WalkTime/(Samples-1) : 0.,TurnSpeed).Vector();
                const FVector Ahead = At + (Path[Leg]-At).GetClampedToMaxSize(70.);
                Observe(At,Forward,ForecastEye(World,At,Ahead));
            }
            if (Opt.Seen) Opt.Rate = FMath::CountBits(Opt.Seen)/(FMath::Max(.15,WalkTime)+PlanCost);
        }

        // Spend turn time only if it buys views that the walk would miss.
        // Try a cone centered on each genuinely visible remaining point.
        const FVector At = Path.Last();
        const double Height = ForecastEye(World,At,At);
        FVector Bearings[NearProbeCount+SpreadProbeCount] = {};
        uint32 CanSee = 0;
        for (int32 I = 0; I < Probes.Num(); ++I)
        {
            const uint32 Bit = uint32(1) << I;
            if ((Opt.Seen & Bit) || Probes[I].bClaimed) continue;
            const FVector Gap = Probes[I].Point-At;
            const FVector Bearing = Gap.GetSafeNormal2D();
            if (Gap.SizeSquared() > Range2 || Bearing.IsNearlyZero() ||
                !OpenView(World,At,Probes[I].Point,Params,Height)) continue;
            Bearings[I] = Bearing;
            CanSee |= Bit;
        }
        const uint32 WalkSeen = Opt.Seen;
        for (int32 I = 0; I < Probes.Num(); ++I)
        {
            if (!(CanSee & (uint32(1) << I))) continue;
            const double Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Forward.Dot(Bearings[I]),-1.,1.)));
            const double Cost = WalkTime + .18 + Angle/TurnSpeed;
            if (Cost > TimeLeft) continue;
            uint32 AllSeen = WalkSeen;
            for (int32 J = 0; J < Probes.Num(); ++J)
                if ((CanSee & (uint32(1) << J)) && OrcenVision::Evaluate(Bearings[I],Probes[J].Point-At).bFocused)
                    AllSeen |= uint32(1) << J;
            const double Value = FMath::CountBits(AllSeen)/(Cost+PlanCost);
            if (Value > Opt.Rate) Opt = {AllSeen,Bearings[I],Value};
        }
        return Opt;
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
    const double MinStep = bAssign ? FMath::Min(160.,Radius*.30) : ArrivalDistance+12.;
    const double Spacing = FMath::Min(225., Radius * .46);
    SearchVia = FVector::ZeroVector;
    SearchExpected.Reset();
    SearchViewHeading = FVector::ZeroVector;
    // No one should reserve an abandoned waypoint while waiting for the
    // new assignment. If time runs out the guard scans where they stand.
    SearchGoal = Pos;
    const double TravelBudget = (SearchRemaining - (bAssign && bHelper ? .60 : .20)) * WalkSpeed + ArrivalDistance;
    if (SearchRemaining <= .18f || (bAssign && TravelBudget < MinStep)) return false;
    TArray<FVector, TInlineAllocator<12>> Reserved, Directions;
    TArray<const AOrcenFighter*,TInlineAllocator<8>> Committed;
    struct FExit { FVector Point; double Clearance; };
    TArray<FExit, TInlineAllocator<2>> SharedExits;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (*It == this || !It->Kind || !It->IsAlive()) continue;
        Reserved.Add(It->GetActorLocation());
        if (!Lead || It->SearchLeader() != Lead || !It->bFanningOut) continue;
        const bool bSameArea = It->LastKnown.Equals(LastKnown,1.);
        if (It->bInspecting || It->bCoordinating)
        {
            if (bSameArea) Directions.Add(It->SearchHeading);
        }
        else
        {
            Reserved.Add(It->SearchGoal);
            if (bSameArea) Directions.Add((It->SearchGoal - LastKnown).GetSafeNormal2D());
            if (!It->bScanning && It->Glimpse.Remaining <= 0.f && !It->IsHeld() &&
                It->SearchLeg >= 0 && It->LegElapsed < It->SearchTravelLimit)
            {
                if (!bAssign) Committed.Add(*It);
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
    FSearchArea AssignedArea = Grid.Area;
    if (!AssignedArea.AdditionalOrigins.IsEmpty())
    {
        AssignedArea.AdditionalOrigins.Reset();
        if (!LastKnown.Equals(AssignedArea.Origin,1.))
            AssignedArea = MakeSearchArea(LastKnown,LastKnown,FVector::ZeroVector);
    }
    TArray<FVector, TInlineAllocator<200>> Unseen;
    int32 DistantUnseen = 0;
    for (int32 I = 0; I < Cells.Num(); ++I)
    {
        if (Cells[I]) continue;
        const FVector Point = Grid.Cell(I);
        if (bAssign && !AssignedArea.Contains(Point,Radius)) continue;
        Unseen.Add(Point);
        DistantUnseen += FVector::DistSquared(Pos,Point) > FMath::Square(4.*Grid.Step);
    }
    const double Explore = bAssign ? 0. : FMath::SmoothStep(8.,96.,double(DistantUnseen));
    // When unchecked ground is widespread, prioritize a plan that carries
    // the guard somewhere useful before spending time on another decision.
    const double PlanCost = 1.1*Explore;
    const int32 NearbyCount = FMath::RoundToInt(FMath::Lerp(double(NearProbeCount),3.,Explore));
    // Keep the nearest unchecked dots in every comparison. A spread that
    // rotates between legs still puts distant lanes and floors in play.
    const auto Params = SightQuery(GetWorld());
    TArray<FSearchProbe,TInlineAllocator<NearProbeCount+SpreadProbeCount>> Probes;
    auto AddProbe = [&](const FVector& Point)
    {
        if (Probes.ContainsByPredicate([&](const FSearchProbe& Probe){ return Probe.Point == Point; })) return;
        const bool bClaimed = Committed.ContainsByPredicate([&](const AOrcenFighter* Guard)
            { return Guard->SearchExpected.Contains(Point); });
        Probes.Add({Point,bClaimed});
    };
    if (!bAssign)
    {
        TArray<FVector,TInlineAllocator<NearProbeCount>> Nearby;
        auto Closer = [&](const FVector& A,const FVector& B)
            { return FVector::DistSquared(Pos,A) < FVector::DistSquared(Pos,B); };
        for (const FVector& Point : Unseen)
        {
            if (Nearby.Num() == NearbyCount && !Closer(Point,Nearby.Last())) continue;
            Nearby.Add(Point);
            Nearby.Sort(Closer);
            if (Nearby.Num() > NearbyCount) Nearby.Pop();
        }
        for (const FVector& Point : Nearby) AddProbe(Point);
    }
    const int32 SpreadCount = bAssign ? SpreadProbeCount : SpreadProbeCount+NearProbeCount-NearbyCount;
    const int32 Count = FMath::Min(SpreadCount,Unseen.Num());
    const int64 ProbeOffset = bAssign ? 0 : int64(GuardId)*41 + int64(SearchLeg)*SamplingStride(Unseen.Num());
    for (int32 I = 0; I < Count; ++I)
        AddProbe(Unseen[(I * Unseen.Num() / Count + ProbeOffset) % Unseen.Num()]);

    // Extra guards expand the search area, not the weight of the heat map.
    // Bound its influence so large parties still respect their own sectors.
    const double Density = FMath::Square(8. * Grid.Step / Radius);
    const double IdealLeg = bAssign ? FMath::Min(.70 * Radius, 5.5 * WalkSpeed) : 360.;
    const double FocusedRange = OrcenVision::MaxFocusedRange();

    const bool bHills = OrcenHills::Enabled();
    const bool bOnDeck = OnGallery(Pos);
    // Compare the new views per second of walking and looking around.
    // A guard can still spot a target before finishing the scan.
    struct FOption { FVector Point; double Score, LowerBound; bool bTransition; double Potential; bool bStairContinuation, bLocal; };
    TArray<FOption, TInlineAllocator<96>> Options;
    auto Consider = [&](FVector Point, const FSurface& Surface, bool bCorner, bool bStairContinuation = false)
    {
        Point = Surface.Project(Point);
        const bool bUpper = Surface.bGallery;
        if (bUpper && !OnGallery(Point)) return;
        const bool bHomeArea = AssignedArea.Contains(Point,Radius);
        const FVector Offset = Point - (bHomeArea ? LastKnown : Pos);
        const double Depth = Offset.Size();
        // The chord to a landing can be short even when the walk around a
        // spiral is long. Keep the usual area and arrival checks.
        if ((bAssign ? !bHomeArea : !Grid.Area.Contains(Point,Radius)) ||
            (!bStairContinuation && bAssign && Depth < Radius * .26) ||
            FVector::Dist(Pos, Point) < (bStairContinuation ? ArrivalDistance : MinStep)) return;
        const bool bTransition = !bHills &&
            (bUpper != bOnDeck || OrcenGallery::StairSide(Pos) || OrcenGallery::StairSide(Point));
        const double Step = bTransition ? OrcenGallery::TravelLowerBound(Pos, Point, WalkSpeed) : FVector::Dist2D(Pos, Point);
        if (Step > TravelBudget) return;
        const FVector Direction = Offset.GetSafeNormal2D();
        const double Heading = FMath::Clamp(FVector::DotProduct(Direction, SearchHeading), -1., 1.);
        // Helper assignments start with the new bearing. Later decisions can
        // deviate to find unseen ground without running a fresh group split.
        const bool bSector = bAssign && bHelper;
        double Score = bSector ? -14. * FMath::RadiansToDegrees(FMath::Acos(Heading)) :
            Heading * (bTrail ? 1900. : bFirst ? 1150. : 95.);
        Score += (bCorner ? (bTrail ? 560. : bSector ? 110. : 205.) : 0.) + 105. * Depth / Radius;
        Score -= FMath::Abs(Step - IdealLeg) * .50;
        const bool bLocal = !bAssign && FVector::DistSquared(Pos,Point) < FMath::Square(280.);
        for (const FVector& Occupied : Reserved)
            if (FVector::Dist(Occupied, Point) < (bLocal ? 90. : Spacing)) return;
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
                if (Near > 0. && OnGallery(Sample) == bUpper)
                    Score += Near * Density * (bTrail || !Lead ? 5. : 24.);
            }
        }
        else for (const FSearchProbe& Probe : Probes)
        {
            // Estimate nearby coverage before spending sight rays.
            if (Probe.bClaimed) continue;
            const FVector& Sample = Probe.Point;
            const double Range = FVector::Dist(Sample, Point);
            if (Range <= FocusedRange && OnGallery(Sample) == bUpper)
                Potential += 1. + FMath::Max(0., 1. - Range / 450.);
        }
        if (bLocal && Options.ContainsByPredicate([&](const FOption& Other){ return Other.Point.Equals(Point,6.); })) return;
        Options.Add({Point,Score,Step,bTransition,Potential/(.30+Step/WalkSpeed+PlanCost),bStairContinuation,bLocal});
    };
    if (!bHills && bFirst && bTrail && Grid.Area.StairTrailExit)
    {
        const FVector Exit = *Grid.Area.StairTrailExit;
        Consider(Exit,Surfaces[OnGallery(Exit) ? 1 : 0],true,true);
    }
    for (const FSurface& Surface : SearchSurfaces())
    {
        for (const FVector& Corner : OrcenRoutes::GetCorners(GetWorld(), Surface.bGallery)) Consider(Corner, Surface, true);
        auto ConsiderAround = [&](FVector Center)
        {
            for (int32 I = 0; I < 20; ++I)
            {
                const FVector Bearing = SearchHeading.RotateAngleAxis(I * 18., FVector::UpVector);
                for (double Depth : {.94, .68, .42}) Consider(Center + Bearing * Radius * Depth, Surface, false);
            }
        };
        ConsiderAround(LastKnown);
        if (!bAssign && !Grid.Area.AdditionalOrigins.IsEmpty())
        {
            if (!Grid.Area.Origin.Equals(LastKnown,1.)) ConsiderAround(Grid.Area.Origin);
            for (const FVector& Center : Grid.Area.AdditionalOrigins)
                if (!Center.Equals(LastKnown,1.)) ConsiderAround(Center);
        }
        const auto& Area = bAssign ? AssignedArea : Grid.Area;
        for (const FVector& Route : Area.Directions)
        {
            for (double Fraction : {.35,.85})
            {
                const FVector Point = Area.Exit + Route * (Radius + Area.Extension(Radius) * Fraction);
                if (FVector::DistSquared(Surface.Project(Point),LastKnown) > FMath::Square(Radius))
                    Consider(Point,Surface,false);
            }
        }
    }
    if (!bAssign)
    {
        // A narrow aisle may have no route corner or radial point in the
        // right place. Check smaller offsets around nearby unchecked dots.
        for (const FSearchProbe& Probe : Probes)
        {
            const bool bNearby = FVector::DistSquared(Pos,Probe.Point) < FMath::Square(400.);
            const auto& Surface = Surfaces[OnGallery(Probe.Point) ? 1 : 0];
            // A point just beyond a crest can be useful on its own. A
            // fixed offset can put the observer back on the near slope.
            if (bHills && !Probe.bClaimed) Consider(Probe.Point,Surface,false);
            for (const FVector& Axis : {FVector::ForwardVector, -FVector::ForwardVector,
                                       FVector::RightVector, -FVector::RightVector})
            {
                Consider(Probe.Point + Axis * 150.,Surface,false);
                if (bNearby) Consider(Probe.Point + Axis * 65.,Surface,false);
            }
        }
        for (int32 I = 0; I < 8; ++I)
            Consider(Pos+FRotator(0.,45.*I,0.).Vector()*75.,Surfaces[bOnDeck ? 1 : 0],false);
    }
    Options.Sort([](const FOption& A, const FOption& B)
    {
        if (A.bStairContinuation != B.bStairContinuation) return A.bStairContinuation;
        return A.Potential != B.Potential ? A.Potential > B.Potential : A.Score > B.Score;
    });
    double Best = -DBL_MAX, BestCoverage = -DBL_MAX;
    FSearchForecast BestView;
    const FVector Forward = GetActorForwardVector();
    const float TurnRate = GuardFacingRate();
    if (!bAssign && (RecentGoals.IsEmpty() || !RecentGoals.Last().Equals(Pos,1.)))
    {
        const FVector Still[] = {Pos};
        const auto View = ForecastView(GetWorld(),Still,Probes,Params,Forward,0.,SearchRemaining,TurnRate,PlanCost);
        if (View.Seen)
        {
            BestView = View;
            BestCoverage = View.Rate;
            Best = 0.;
            SearchTravelLimit = 0.f;
        }
    }
    int32 Checked = 0, LocalChecked = 0, LocalPriced = 0, OtherPriced = 0;
    for (int32 Index = 0; Index < Options.Num(); ++Index)
    {
        if (bAssign ? (Checked >= 6 || OtherPriced >= 12) : (LocalPriced >= 12 && OtherPriced >= 12)) break;
        const FOption& Option = Options[Index];
        int32& Priced = Option.bLocal ? LocalPriced : OtherPriced;
        if (!bAssign && (Priced >= 12 || (Option.bLocal ? LocalChecked >= 8 : Checked-LocalChecked >= 10))) continue;
        if (SharedExits.ContainsByPredicate([&](const FExit& Crossing)
            { return FVector::Dist(Crossing.Point, Option.Point) < Crossing.Clearance; })) continue;
        // Reassign from the guard's actual position. GoTowards uses the
        // corner graph if cover separates the guard from the new sector.
        const bool bUseStairs = !bHills && OrcenDais::Height(Option.Point) > 0. && OrcenDais::Height(Pos) <= 0.;
        if (!CanOccupy(GetWorld(), Option.Point, OnGallery(Option.Point))) continue;
        ++Priced;
        const double Direct = !Option.bTransition && !bUseStairs ?
            OrcenRoutes::DirectCost(GetWorld(), Pos, Option.Point, WalkSpeed) : DBL_MAX;
        bool bDirect = Direct != DBL_MAX;
        double Travel = bDirect ? Direct : Option.LowerBound;
        // A standing straight line already attains the walking lower bound.
        // Cover or low clearance can make a longer walk faster instead.
        const bool bCompareRoute = !bDirect || Direct > Option.LowerBound;
        auto PriceRoute = [&]()
        {
            const double Route = PostDistance(Option.Point, WalkSpeed);
            if (bDirect && Route >= Travel) return;
            Travel = Route;
            bDirect = false;
        };
        if (bUseStairs)
        {
            const FVector Foot(OrcenDais::East + 75., OrcenDais::Center, 98.);
            Travel = PostDistance(Foot, WalkSpeed) + FVector::Dist(Foot, Option.Point);
        }
        else if (bCompareRoute) PriceRoute();
        double Score = Option.Score;
        FVector Via = FVector::ZeroVector;
        if (bAssign && bHelper && !Option.bTransition && !bUseStairs && FVector::Dist2D(Pos, LastKnown) > Spacing &&
            FVector2D::Distance(FVector2D(LastKnown), FMath::ClosestPointOnSegment2D(
                FVector2D(LastKnown), FVector2D(Pos), FVector2D(Option.Point))) < Spacing * .6)
        {
            // If swapping sides would send this helper back through the
            // gathering point, take a clear flank past the lead instead.
            const FVector Right = FVector::CrossProduct(FVector::UpVector, (Option.Point - Pos).GetSafeNormal2D());
            for (double Sign : {1., -1.})
            {
                const FVector Flank = Surfaces[bOnDeck ? 1 : 0].Project(LastKnown + Right * (Sign * Spacing));
                const double Limit = Via.IsZero() ? TravelBudget : Travel;
                const double MinLength = FVector::Dist2D(Pos, Flank) + FVector::Dist2D(Flank, Option.Point);
                if (MinLength > Limit ||
                    Reserved.ContainsByPredicate([&](const FVector& Other) { return FVector::Dist(Other, Flank) < 110.; }) ||
                    (!bHills && OrcenGallery::StairSide(Flank)) || !CanOccupy(GetWorld(), Flank, bOnDeck)) continue;
                const double In = OrcenRoutes::DirectCost(GetWorld(), Pos, Flank, WalkSpeed);
                if (In > Limit) continue;
                const double Out = OrcenRoutes::DirectCost(GetWorld(), Flank, Option.Point, WalkSpeed);
                const double Length = In + Out;
                if (Length > Limit || (!Via.IsZero() && Length >= Travel)) continue;
                Via = Flank;
                Travel = Length;
            }
            Score -= Via.IsZero() ? 560. : 90.;
        }
        // Leave a second for routes that still have to round cover.
        const double Buffer = bDirect || !Via.IsZero() ? 0. : WalkSpeed;
        if (Travel + Buffer > TravelBudget) continue;
        ++Checked;
        LocalChecked += Option.bLocal;
        TArray<FVector> Path;
        bool bForecast = false;
        if (Via.IsZero()) bForecast = OrcenRoutes::ForecastPath(GetWorld(),Pos,Option.Point,WalkSpeed,Path);
        else
        {
            TArray<FVector> Beyond;
            bForecast = OrcenRoutes::ForecastPath(GetWorld(),Pos,Via,WalkSpeed,Path) &&
                OrcenRoutes::ForecastPath(GetWorld(),Via,Option.Point,WalkSpeed,Beyond);
            if (bForecast)
            {
                Beyond.RemoveAt(0);
                Path.Append(Beyond);
            }
        }
        if (bForecast) TrimArrival(Path);
        const double Seconds = FMath::Max(0.,Travel-ArrivalDistance+3.)/WalkSpeed;
        const auto View = bForecast ? ForecastView(GetWorld(),Path,Probes,Params,Forward,Seconds,SearchRemaining,TurnRate,PlanCost) :
            FSearchForecast{};
        if (bAssign) Score += FMath::CountBits(View.Seen)*(bTrail ? 5. : 12.);
        Score -= bDirect ? 0. : Option.bTransition ? 120. : 480.;
        Score -= .50 * (FMath::Abs(Travel - IdealLeg) - FMath::Abs(Option.LowerBound - IdealLeg));
        const double Coverage = bAssign ? 0. : View.Rate;
        if (Coverage > BestCoverage || (Coverage == BestCoverage && Score > Best))
        {
            Best = Score;
            BestCoverage = Coverage;
            BestView = View;
            SearchGoal = Option.Point;
            SearchVia = Via;
            SearchTravelLimit = FMath::Max(3.5, Travel / WalkSpeed + (bDirect ? 1.5 : 3.));
            if (Option.bStairContinuation) break;
        }
    }
    if (Best == -DBL_MAX) return false;
    for (int32 I = 0; I < Probes.Num(); ++I)
        if (BestView.Seen & (uint32(1) << I)) SearchExpected.Add(Probes[I].Point);
    SearchViewHeading = BestView.ViewHeading;
    SearchPlanDelay = 0.f;
    SearchPlanReview = .2f;
    bSearchPlanInvalidated = false;
    SearchStallTime = 0.f;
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
    if (OrcenHills::Enabled()) return;
    using namespace OrcenGallery;
    // Bearings alone cannot tell which floor a useful vantage point is on.
    // Once the actual goals are known, avoid sending helpers past one
    // another if trading sectors shortens both trips. Leave the lead's
    // trail, active scans, committed climbs and planned flanks intact.
    auto CanTrade = [](const AOrcenFighter& Guard)
    {
        return !Guard.bScanning && !Guard.IsClimbing() && Guard.SearchVia.IsZero() &&
            Guard.SearchLeg >= 0 && !StairSide(Guard.SearchGoal) && OrcenDais::Height(Guard.SearchGoal) == 0. &&
            (StairSide(Guard.GetActorLocation()) || Contains(Guard.GetActorLocation()) != Contains(Guard.SearchGoal));
    };
    auto Retarget = [](AOrcenFighter& Guard, double Distance)
    {
        if (Guard.RecentGoals.IsEmpty()) Guard.RecentGoals.Add(Guard.SearchGoal);
        else Guard.RecentGoals.Last() = Guard.SearchGoal;
        Guard.SearchExpected.Reset();
        Guard.SearchViewHeading = FVector::ZeroVector;
        Guard.SearchPlanDelay = 0.f;
        Guard.SearchPlanReview = .2f;
        Guard.bSearchPlanInvalidated = false;
        Guard.SearchStallTime = 0.f;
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
    SearchVia = FVector::ZeroVector;
    LegElapsed = RouteRefresh = SearchPlanDelay = SearchStallTime = 0.f;
    bSearchPlanInvalidated = false;
    ConsumeMovementInputVector();
    GetCharacterMovement()->StopMovementImmediately();
    ScanYaw = GetActorRotation().Yaw;
    if (bInspecting)
    {
        bScanning = true;
        ScanDuration = InspectionDuration;
        RecordSearchCoverage(0.f);
        // Take the long way round to check both shoulders, ending on the
        // last observed direction of travel before committing to that route.
        ScanFocus = FMath::FindDeltaAngleDegrees(ScanYaw, SearchHeading.Rotation().Yaw);
        ScanFocus += ScanFocus > 0. ? -360. : 360.;
        OrcenRecorder::Event(TEXT("search_inspect"), *this);
        return;
    }
    const AOrcenFighter* Lead = SearchLeader();
    const AOrcenFighter& Owner = Lead ? *Lead : *this;
    const auto& Map = Owner.SearchCoverage;
    const FVector Pos = GetActorLocation();
    const FVector Forward = GetActorForwardVector();
    const double SightRange = OrcenVision::MaxFocusedRange();
    const double EyeHeight = bCrouchedStance ? OrcenCover::CrouchedEyeOffset : 50.;
    const bool bHasPlannedView = !SearchViewHeading.IsNearlyZero();
    struct FView { FVector Point; double Priority; };
    TArray<FView,TInlineAllocator<32>> Pending;
    for (int32 I = 0; I < Map.Points.Num(); ++I)
    {
        if (Map.Visible[I]) continue;
        const FVector Point = Map.Points[I];
        const FVector Gap = Point-Pos;
        const double Distance = Gap.Size();
        if (Distance > SightRange || !OrcenVision::Evaluate(Gap.GetSafeNormal2D(),Gap).bFocused) continue;
        const bool bInPlannedView = bHasPlannedView && OrcenVision::Evaluate(SearchViewHeading,Gap).bFocused;
        Pending.Add({Point,Distance * (bInPlannedView ? .55 : 1.)});
    }
    Pending.Sort([](const FView& A,const FView& B){ return A.Priority < B.Priority; });
    const auto Params = SightQuery(GetWorld());
    TArray<FVector,TInlineAllocator<24>> Visible;
    for (int32 I = 0; I < FMath::Min(24,Pending.Num()); ++I)
        if (OpenView(GetWorld(),Pos,Pending[I].Point,Params,EyeHeight))
            Visible.Add(Pending[I].Point);
    SearchExpected.Reset();
    SearchGoal = Pos;
    if (Visible.IsEmpty())
    {
        // No useful view from here. Let the planner move us elsewhere, or
        // wait briefly before retrying if the party has no viable plan.
        bScanning = false;
        SearchViewHeading = FVector::ZeroVector;
        SearchPlanDelay = .45f;
        return;
    }
    const auto InView = [&](FVector Point,FVector Heading)
    {
        return OrcenVision::Evaluate(Heading,Point-Pos).bFocused;
    };
    FVector Aim = SearchViewHeading;
    if (Aim.IsNearlyZero() || !Visible.ContainsByPredicate([&](FVector Point){ return InView(Point,Aim); }))
    {
        // Keep an already useful facing, otherwise aim at the nearest dot.
        Aim = Visible.ContainsByPredicate([&](FVector Point){ return InView(Point,Forward); }) ?
            Forward : (Visible[0]-Pos).GetSafeNormal2D();
    }
    for (const FVector& Point : Visible)
        if (InView(Point,Aim)) SearchExpected.Add(Point);
    bScanning = true;
    SearchViewHeading = Aim;
    SearchPlanReview = .10f;
    ScanFocus = FMath::FindDeltaAngleDegrees(ScanYaw,Aim.Rotation().Yaw);
    ScanDuration = float(FMath::Abs(ScanFocus)/FMath::Max(1.f,GuardFacingRate())) + SearchScanDwell;
    OrcenRecorder::Event(TEXT("search_scan"), *this, nullptr, SearchLeg);
}

void AOrcenFighter::UpdateSweep(float Dt)
{
    using namespace OrcenCoverage;
    if (IsClimbing()) return;
    RecordSearchCoverage(Dt);
    LegElapsed += Dt;
    if (!bInspecting && !SearchExpected.IsEmpty())
    {
        SearchPlanReview -= Dt;
        if (SearchPlanReview <= 0.f)
        {
            const AOrcenFighter* Lead = SearchLeader();
            const auto& Map = (Lead ? Lead : this)->SearchCoverage;
            SearchExpected.RemoveAll([&](const FVector& Point)
            {
                const int32 Index = Map.Points.IndexOfByKey(Point);
                return !Map.Visible.IsValidIndex(Index) || Map.Visible[Index] != 0;
            });
            bSearchPlanInvalidated |= SearchExpected.IsEmpty();
            SearchPlanReview = bScanning ? .10f : .20f;
        }
    }
    auto Replan = [&](bool bAllowScan = true)
    {
        bScanning = false;
        bSearchPlanInvalidated = false;
        SearchPlanDelay = SearchStallTime = 0.f;
        bInspecting = false;
        if (!ChooseSearchPoint())
        {
            if (bAllowScan) BeginScan();
            else SearchPlanDelay = .45f;
        }
    };
    if (bScanning)
    {
        const float TurnDuration = bInspecting ? ScanDuration : FMath::Max(0.f,ScanDuration-SearchScanDwell);
        const double Turn = ScanFocus * FMath::Clamp(LegElapsed / FMath::Max(TurnDuration,UE_KINDA_SMALL_NUMBER),0.f,1.f);
        SetActorRotation(FRotator(0.,ScanYaw+Turn,0.));
        if (LegElapsed >= ScanDuration || (!bInspecting && bSearchPlanInvalidated))
        {
            if (bInspecting) MeleeInspectionLeft = 0.f;
            Replan(bInspecting || bSearchPlanInvalidated);
        }
        return;
    }
    if (SearchPlanDelay > 0.f)
    {
        SearchPlanDelay -= Dt;
        if (SearchPlanDelay <= 0.f) Replan();
        return;
    }

    const FVector Pos = GetActorLocation();
    const bool bHills = OrcenHills::Enabled();
    const int32 Stair = bHills ? 0 : OrcenGallery::StairSide(Pos);
    const bool bOnCrossing = Stair && ActivePassage == Stair && OrcenGallery::StairSide(SearchGoal) != Stair;
    const double GoalDistance = bHills ? FVector::Dist2D(Pos,SearchGoal) : FVector::Dist(Pos,SearchGoal);
    const bool bArrived = GoalDistance < ArrivalDistance;
    const bool bFirstLeg = SearchLeg == 0 && LegElapsed < .35f;
    const bool bFollowingTrail = !bArrived && SearchLeg == 0 && IsSearchLeader() && StairTrailExit &&
        SearchGoal.Equals(*StairTrailExit,1.);
    if (bSearchPlanInvalidated && !bOnCrossing && !bFirstLeg && !bFollowingTrail)
    {
        Replan();
        return;
    }
    // Reconsider a stopped walk before its deadline. Let single-file
    // ladder queues use their route delay rather than treating them as walls.
    const bool bCanRetarget = !bOnCrossing && ActivePassage != OrcenGallery::ViaLadder;
    SearchStallTime = bCanRetarget && GetVelocity().SizeSquared2D() < FMath::Square(15.) ? SearchStallTime+Dt : 0.f;
    if (bArrived && SearchViewHeading.IsNearlyZero())
    {
        Replan();
        return;
    }
    if (bArrived || LegElapsed > SearchTravelLimit || SearchStallTime > .85f)
    {
        BeginScan();
        if (!bScanning && ChooseSearchPoint()) SearchPlanDelay = 0.f;
        return;
    }
    const double ViaDistance = bHills ? FVector::Dist2D(Pos,SearchVia) : FVector::Dist(Pos,SearchVia);
    if (!SearchVia.IsZero() && ViaDistance < ArrivalDistance)
    {
        SearchVia = FVector::ZeroVector;
        RouteRefresh = 0.f;
    }
    GoTowards(SearchVia.IsZero() ? SearchGoal : SearchVia,Dt,WalkSpeed);
}
