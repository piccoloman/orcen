#pragma once

#include "CoreMinimal.h"

class UWorld;
class AHUD;
class AOrcenFighter;
struct FCollisionQueryParams;

// Navigation and the search planner use the same clearance and cover corners.
namespace OrcenRoutes
{
    bool Clear(UWorld* World, FVector From, FVector To, bool bAllowCrouch = false);
    // Equivalent centimetres at Speed. Divide by Speed for elapsed seconds.
    double DirectCost(UWorld* World, FVector From, FVector To, double Speed);
    double WalkingDistance(UWorld* World, FVector From, FVector To, double Speed, FVector* First = nullptr);
    // Capsule-centre waypoints along the static route at Speed, including
    // both endpoints. Clears Out and returns false if no route is supported.
    bool ForecastPath(UWorld* World, FVector From, FVector To, double Speed, TArray<FVector>& Out);
    const TArray<FVector>& GetCorners(UWorld* World, bool bGallery = false);
}

namespace OrcenCoverage
{
    constexpr int32 Blocked = INDEX_NONE;
    struct FSearchArea
    {
        FVector Origin = FVector::ZeroVector;
        FVector Exit = FVector::ZeroVector;
        // Each additional lead keeps a separate region at the shared radius.
        TArray<FVector> AdditionalOrigins;
        TArray<FVector,TInlineAllocator<2>> Directions;
        TOptional<FVector> StairTrailExit;
        TOptional<bool> bGallery;

        double Extension(double Radius) const { return Directions.IsEmpty() ? 0. : Radius * .25; }
        bool Contains(FVector Point, double Radius) const;
    };
    FVector OnHillGround(FVector Point);
    FSearchArea MakeSearchArea(FVector Report, FVector Approach, FVector Heading);

    int32 SamplingStride(int32 Count);
    TArray<int32> MinimumAssignment(TConstArrayView<double> Costs, int32 Count);
    FCollisionQueryParams SightQuery(UWorld* World);
    bool OpenView(UWorld* World, const FVector& From, const FVector& To,
        const FCollisionQueryParams& Params, double EyeHeight = 50.);

    enum class EDebugMark : uint8 { Blocked, Visible, Past, Unchecked, UncheckedVisible };
    struct FDebugCounts
    {
        int32 Visible = 0, Past = 0, Unchecked = 0, UncheckedGallery = 0;
    };
    inline const FColor VisibleColor(38,250,206), PastColor(97,145,206), UncheckedColor(255,170,28);
    inline const FColor UncheckedVisibleColor(255,221,124);

    // Passing the HUD draws the same classification as the counters. Both
    // queries are read-only and independent of the planner's sampling clock.
    FDebugCounts DebugCounts(const AOrcenFighter& Leader, AHUD* HUD = nullptr);
    EDebugMark DebugMarkAt(const AOrcenFighter& Leader, FVector Point);
}
