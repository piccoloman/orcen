#pragma once

#include "CoreMinimal.h"

namespace OrcenStairs
{
    // Start and End are the centre of the two edges at tread surface height.
    struct FStep
    {
        FVector Start, End;
        bool bLanding;
    };

    struct FFlight
    {
        int32 Id;
        bool bSpiral;
        double Width;
        FVector Center, Foot, Top;
        TArray<FStep> Steps;
        TArray<FVector> Path; // Actor centres from the lower approach to the gallery
        TArray<double> Lengths;
        FBox Bounds = FBox(ForceInit);

        void Finish(FVector Entry, FVector Exit);
        double Height(FVector At) const;
        double Progress(FVector At) const;
        FVector Point(double Along) const;
        FVector Ahead(FVector From, FVector To, double Distance) const;
        double Seconds(FVector From, FVector To, double Speed) const;
        double MoveSpeed(FVector From, FVector Toward, double Speed) const;
    };

    const TArray<FFlight>& Flights();
    const FFlight* Find(int32 Id);
    const FFlight* At(FVector Point);
}
