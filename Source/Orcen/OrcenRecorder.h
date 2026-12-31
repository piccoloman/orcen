#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "InputCoreTypes.h"

class AOrcenFighter;
class UWorld;

// Game thread only. No disk writes until a capture is explicitly requested.
namespace OrcenRecorder
{
    constexpr int32 WindowSeconds = 15;

    void Encounter(UWorld* World);
    void Input(const FKey& Key, EInputEvent Event);
    void Tuning(UWorld* World);
    void Sample(UWorld* World, const FVector& MoveInput);
    void Event(const TCHAR* Name, const AOrcenFighter& Actor, const AOrcenFighter* Other = nullptr, float Amount = 0.f);
    void GuardCall(const AOrcenFighter& Source, const AOrcenFighter& Recipient, const FVector& LastKnown,
        const AOrcenFighter* Body = nullptr);
    bool Save(UWorld* World, const FString& BasePath, double Now = FPlatformTime::Seconds());
    void RetainRecentCaptures(const FString& LatestBase);
#if !UE_BUILD_SHIPPING
    bool CheckRetention();
    bool CheckWindow();
#endif
}
