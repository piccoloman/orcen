#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrcenBellProp.generated.h"

class UAudioComponent;
class UWorld;

UCLASS(NotPlaceable, Transient)
class AOrcenBellProp : public AActor
{
    GENERATED_BODY()

public:
    AOrcenBellProp();
    virtual void Tick(float DeltaSeconds) override;
    void BuildGeometry();
    void Strike();

private:
    UPROPERTY() TObjectPtr<USceneComponent> BellPivot;
    UPROPERTY() TObjectPtr<USceneComponent> RopePivot;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> StrikeAudio;
    float StrikeAge = 0.f;
};

namespace OrcenBellProp
{
    // Floor is the floor point beneath the center of the hanging rope.
    AActor* Build(UWorld& World, FVector Floor);
    void Ring(AActor& Bell);
}
