#pragma once

#include "CoreMinimal.h"
#include "OrcenHills.h"
#include "OrcenStairs.h"
#include "Engine/EngineTypes.h"

class UWorld;

namespace OrcenCover
{
    constexpr ECollisionChannel LowRoof = ECC_GameTraceChannel1;
    constexpr double CrouchedClearance = 145.;
    constexpr double CrouchedEyeOffset = 20.;
    // Cover a moving crouch while leaving the standing silhouette exposed.
    constexpr double ObstacleHeight = 146.;
}

// A pair of opposite flights wind around the two long sides. In stair
// coordinates the foot is always west of the top. Rotate by 180 degrees
// to place the second flight, including its entrance, landing and rails.
namespace OrcenGallery
{
    constexpr double DeckZ = 420., DeckDepth = 30.;
    constexpr double InnerX = 1980., InnerY = 1430., OuterX = 2400., OuterY = 2100.;
    constexpr double RailHeight = OrcenCover::ObstacleHeight, RailWidth = 24.;
    constexpr double LadderY = -190., LadderHalf = 70., LadderFace = -1960., RungSpacing = 30.;
    constexpr double GalleryStandOffset = 98.15; // Capsule half-height plus walking hover.
    constexpr double LadderFootX = LadderFace+64., RungX = LadderFace+43., LadderTopX = -InnerX-65.;
    constexpr double LipClearance = 6.;
    constexpr float LadderUpperGrip = .68f;
    inline FVector LadderTop() { return {LadderTopX, LadderY, DeckZ+GalleryStandOffset}; }
    inline FVector LadderFoot() { return {LadderFootX, LadderY, GalleryStandOffset}; }

    // A normal crossing moves onto the rung line, climbs clear of the lip,
    // then pulls onto the deck. Reverse the same path for descent. cm/s.
    constexpr double GripSpeed = 65., RungSpeed = 177., PullOverSpeed = 245.;
    constexpr double FootReach = LadderFootX-RungX, LipReach = RungX-LadderTopX;
    constexpr float FootSeconds = float(FootReach/GripSpeed), LipSeconds = float(LipReach/PullOverSpeed);
    constexpr float LadderDuration(double Rise, double PullOver = LipReach)
    {
        return FootSeconds + float((Rise+LipClearance)/RungSpeed) + float(PullOver/PullOverSpeed);
    }
    constexpr float LadderSeconds = LadderDuration(DeckZ);
    constexpr double StairStart = -660., StairEnd = 180., StairY = 1560., StairHalf = 115.;
    constexpr double Tread = 40., Riser = 20., StairBack = 1700.;
    constexpr double StairRailHeight = RailHeight+Riser;
    constexpr double StairLanding = 100.;
    inline FVector StairFoot(int32 Side)
    {
        if (const auto* Flight = OrcenStairs::Find(Side)) return Flight->Foot;
        return {(StairStart-StairLanding)*Side, StairY*Side, 98.};
    }
    inline FVector StairTop(int32 Side)
    {
        if (const auto* Flight = OrcenStairs::Find(Side)) return Flight->Top;
        return {(StairEnd+StairLanding)*Side, StairY*Side, DeckZ+98.};
    }

    constexpr int32 ViaLadder = 2;
    struct FCrossing
    {
        int32 Id;
        FVector Foot, Top;
        bool IsLadder() const { return Id == ViaLadder; }
        double Seconds(double Speed) const;
    };
    inline TConstArrayView<FCrossing> Crossings()
    {
        if (OrcenHills::Enabled()) return {};
        static const TArray<FCrossing> All = []()
        {
            TArray<FCrossing> Result = {{-1, StairFoot(-1), StairTop(-1)}, {1, StairFoot(1), StairTop(1)},
                {ViaLadder, LadderFoot(), LadderTop()}};
            for (const auto& F : OrcenStairs::Flights()) Result.Add({F.Id,F.Foot,F.Top});
            return Result;
        }();
        return All;
    }

    constexpr float LadderApproachRadius = 250.f, LadderApproachSpeed = 240.f;
    constexpr float StairApproachRadius = 255.f, StairApproachSpeed = 300.f;
    constexpr float StairSpeedLimit = 425.f; // Along the incline, before horizontal projection.
    double ApproachSeconds(double Distance, double Speed, bool bLadder);
    double StairSeconds(FVector From, FVector To, double Speed);
    float StairMoveSpeed(float Speed, int32 Side, bool bOnTreads = true);

    inline int32 StairSide(FVector Point)
    {
        if (OrcenHills::Enabled()) return 0;
        const int32 Side = Point.Y < 0. ? -1 : 1;
        const double X = Point.X * Side;
        if (const auto* F = OrcenStairs::At(Point)) return F->Id;
        return X >= StairStart && X < StairEnd && FMath::Abs(FMath::Abs(Point.Y) - StairY) <= StairHalf ? Side : 0;
    }
    inline double StairHeight(FVector Point)
    {
        const int32 Side = StairSide(Point);
        if (!Side) return 0.;
        if (const auto* F = OrcenStairs::Find(Side)) return F->Height(Point);
        return (1+FMath::FloorToInt((Point.X*Side-StairStart) / Tread))*Riser;
    }
    inline bool Contains(FVector Point)
    {
        if (OrcenHills::Enabled()) return false;
        const double X = FMath::Abs(Point.X), Y = FMath::Abs(Point.Y);
        const double Along = Point.Y < 0. ? -Point.X : Point.X;
        // The cut-out includes the walls on either side of the treads.
        if (Y < StairBack && Along >= StairStart && Along < StairEnd) return false;
        return Point.Z >= DeckZ+38. && Point.Z <= DeckZ+158. &&
            X <= OuterX && Y <= OuterY && (X >= InnerX || Y >= InnerY);
    }

    // Walking-equivalent centimetres. Only the preliminary search shortlist
    // may use the lower bound, which omits detours around cover.
    double TravelDistance(UWorld* World, FVector From, FVector To, double Speed = 300., bool bAllowLadder = true);
    double TravelLowerBound(FVector From, FVector To, double Speed = 300.);
}

// The choir dais is one obstacle from the aisle, with a walkable east stair.
// Keep the treads and the height samples used by the guards in lockstep.
namespace OrcenDais
{
    constexpr double West = -1790., Landing = -1540., Stairs = -1320., East = -1070.;
    constexpr double Center = 265., HalfWidth = 65., Tread = 50.;

    inline double Height(FVector Point)
    {
        if (OrcenHills::Enabled()) return 0.;
        if (Point.X < West || Point.X > East || FMath::Abs(Point.Y - Center) > HalfWidth) return 0.;
        if (Point.X < Landing - Tread) return 75.;
        if (Point.X < Landing) return 97.5;
        if (Point.X < Stairs) return 120.;
        return 100. - 20. * FMath::Min(4, FMath::FloorToInt((Point.X - Stairs) / Tread));
    }
}

// Coordinates are centimetres. The west gate faces the raised east chapel.
void BuildOrcenCourtyard(UWorld& World);
