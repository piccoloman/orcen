#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OrcenVisuals.generated.h"

class AOrcenFighter;
class UAnimSequence;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UMeshComponent;
class UPoseableMeshComponent;
class UStaticMeshComponent;

USTRUCT()
struct FOrcenCameraFadeSlot
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<UMaterialInterface> Normal;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Fade;
};

/** Samples locomotion clips and layers procedural attacks at the fighter's exact action time. */
UCLASS()
class ORCEN_API UOrcenVisuals : public UActorComponent
{
    GENERATED_BODY()
public:
    UOrcenVisuals();
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaSeconds, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    bool LowPose(FVector& Chest, FVector& Head) const;
    void SetCameraProximity(float Opacity);
    float CameraProximity() const { return CameraOpacity; }

private:
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> Body;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Knife;
    UPROPERTY() TArray<FOrcenCameraFadeSlot> BodyFadeSlots;
    UPROPERTY() TArray<FOrcenCameraFadeSlot> KnifeFadeSlots;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Halo;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HealBeam;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> HealLights;
    UPROPERTY() TObjectPtr<UAnimSequence> Idle;
    UPROPERTY() TObjectPtr<UAnimSequence> FallLoop;
    UPROPERTY() TObjectPtr<UAnimSequence> Land;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Walk;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Jog;
    UPROPERTY() TObjectPtr<UAnimSequence> Death;
    UPROPERTY() TObjectPtr<UAnimSequence> SneakIdle;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> SneakWalk;

    int32 CurrentKind = INDEX_NONE;
    float Distance = 0.f;
    uint8 PreviousAction = 0;
    float CrouchAlpha = 0.f;
    bool bLowMelee = false;
    bool bLowHeld = false;
    float DeathTime = 0.f;
    float FallTime = 0.f;
    float LandingTime = 1.f;
    float WalkAlpha = 0.f;
    float SprintAlpha = 0.f;
    float HealAlpha = 0.f;
    bool bOnLadderLastTick = false;
    float CameraOpacity = 1.f;
    bool bCameraFadePrepared = false;
    float LadderCrouchAlpha = 0.f;
    float LadderRest = 0.f;
    float RestingRung = 0.f;
    FVector PreviousLocation = FVector::ZeroVector;
    TArray<FTransform> HeldPose;
    float ReleaseTime = 0.f;

    void Outfit(int32 Kind);
    void PrepareCameraFade();
    void ApplyCameraFade(UMeshComponent& Mesh, const TArray<FOrcenCameraFadeSlot>& Slots, bool bSwitchMaterials);
    void MakePriestEffects();
    void ShowHealing(const AOrcenFighter* Patient, float Time);
    void Animate(const AOrcenFighter& Fighter, float Dt);
    void Sample(UAnimSequence* Clip, float Time, float Weight);
};
