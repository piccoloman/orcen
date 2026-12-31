#pragma once

#include "CoreMinimal.h"

// Game-thread API. BasePath is the capture file stem, Now is FPlatformTime::Seconds().
namespace OrcenVideo
{
    void SetEnabled(bool bEnabled);
    bool IsEnabled();
    FString Save(const FString& BasePath, double Now);
    bool ConsumeResult(bool& bSucceeded);
    // Coalesce repeated capture requests into one cleanup after the active writer closes.
    void CleanupWhenIdle(TUniqueFunction<void()> Cleanup);
}
