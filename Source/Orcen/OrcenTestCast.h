#pragma once

#if !UE_BUILD_SHIPPING
#include "OrcenFighter.h"
#include "EngineUtils.h"

namespace OrcenTrial
{
    // Recorded incidents and isolated choreography trials need their original
    // cast. The full encounter, controller and cover tests include both patrols.
    inline void OriginalCast(UWorld* World, AOrcenFighter* (&Actors)[5])
    {
        for (TActorIterator<AOrcenFighter> It(World); It; ++It)
        {
            if (It->GuardId >= UE_ARRAY_COUNT(Actors)) It->Destroy();
            else Actors[It->GuardId] = *It;
        }
    }
}
#endif
