#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "OrcenHideBox.generated.h"

/** A funerary chest with its origin on the floor and its latch on the local -Y side. */
UCLASS()
class AOrcenHideBox : public AActor
{
    GENERATED_BODY()

public:
    AOrcenHideBox();

    static constexpr double HalfLength = 110.;
    static constexpr double HalfWidth = 48.;
    static constexpr double Height = 86.;

    UPROPERTY(EditAnywhere, Category="Hiding", meta=(ClampMin="0.1")) float EnterSeconds = 1.2f;
    UPROPERTY(EditAnywhere, Category="Hiding", meta=(ClampMin="0.1")) float ExitSeconds = .85f;
    void SetOpenAmount(float Alpha);

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY() TObjectPtr<USceneComponent> LidPivot;
};
