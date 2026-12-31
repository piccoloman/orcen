#pragma once

#include "CoreMinimal.h"

class UWorld;
class AHUD;
class AOrcenFighter;
struct FCollisionQueryParams;

// Navigation and the search planner use the same clearance and cover corners.
namespace OrcenRoutes
{
    bool Clear(UWorld* World, FVector From, FVector To);
    const TArray<FVector>& GetCorners(UWorld* World, bool bGallery = false);
}

namespace OrcenCoverage
{
    constexpr int32 Blocked = INDEX_NONE;
    int32 SamplingStride(int32 Count);
    TArray<int32> MinimumAssignment(TConstArrayView<double> Costs, int32 Count);
    FCollisionQueryParams SightQuery(UWorld* World);
    bool OpenView(UWorld* World, const FVector& From, const FVector& To, const FCollisionQueryParams& Params);

    enum class EDebugMark : uint8 { Blocked, Visible, Past, Unchecked };
    struct FDebugCounts
    {
        int32 Visible = 0, Past = 0, Unchecked = 0, UncheckedGallery = 0;
    };
    inline const FColor VisibleColor(38,250,206), PastColor(97,145,206), UncheckedColor(255,170,28);

    // Passing the HUD draws the same classification as the counters. Both
    // queries are read-only and independent of the planner's sampling clock.
    FDebugCounts DebugCounts(const AOrcenFighter& Leader, AHUD* HUD = nullptr);
    EDebugMark DebugMarkAt(const AOrcenFighter& Leader, FVector Point);
}
