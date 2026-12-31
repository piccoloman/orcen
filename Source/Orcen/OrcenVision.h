#pragma once

#include "OrcenTuning.h"

namespace OrcenVision
{
    enum class ECone : uint8 { Normal, Long, Peripheral, Close };

    struct FCone
    {
        float Distance, Angle, Rate;
    };

    struct FView
    {
        float Rate = 0.f;
        bool bFocused = false;
    };

    inline FCone GetCone(ECone Cone, const FOrcenTuning& T = OrcenTuning())
    {
        switch (Cone)
        {
        case ECone::Long: return {T.LongSightDistance,T.LongSightAngle,T.LongSightRate};
        case ECone::Peripheral: return {T.PeripheralSightDistance,T.PeripheralSightAngle,T.PeripheralSightRate};
        case ECone::Close: return {T.CloseSightDistance,T.CloseSightAngle,T.CloseSightRate};
        default: return {T.SightDistance,T.SightAngle,T.SightRate};
        }
    }

    inline float MaxFocusedRange(const FOrcenTuning& T = OrcenTuning())
    {
        return FMath::Max(T.SightDistance,T.CloseSightDistance);
    }

    inline float MaxRange(const FOrcenTuning& T = OrcenTuning())
    {
        return FMath::Max3(MaxFocusedRange(T),T.LongSightDistance,T.PeripheralSightDistance);
    }

    inline FView Evaluate(FVector Forward, FVector Delta, const FOrcenTuning& T = OrcenTuning())
    {
        const double DistanceSquared = Delta.SizeSquared();
        if (DistanceSquared > FMath::Square(double(MaxRange(T)))) return {};
        const double Dot = Forward.X*Delta.X + Forward.Y*Delta.Y;
        const double Cross = Forward.X*Delta.Y - Forward.Y*Delta.X;
        // A target straight above or below has no horizontal bearing.
        if (Dot == 0. && Cross == 0.) return {};
        const double Angle = FMath::Atan2(FMath::Abs(Cross),Dot);
        FView View;
        for (ECone Type : {ECone::Normal,ECone::Long,ECone::Peripheral,ECone::Close})
        {
            const FCone Cone = GetCone(Type,T);
            if (Cone.Rate <= 0.f || DistanceSquared > FMath::Square(double(Cone.Distance)) ||
                Angle > FMath::DegreesToRadians(Cone.Angle*.5) + 1.e-12) continue;
            View.Rate = FMath::Max(View.Rate,Cone.Rate);
            View.bFocused |= Type == ECone::Normal || Type == ECone::Close;
        }
        return View;
    }
}
