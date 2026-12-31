#pragma once

#include "ProceduralMeshComponent.h"
#include "OrcenHillTerrainComponent.generated.h"

UCLASS()
class UOrcenHillTerrainComponent final : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    void SetCollisionSource(TConstArrayView<FVector> Vertices, TConstArrayView<int32> Triangles);
    virtual void GetMeshId(FString& OutMeshId) override { OutMeshId = CollisionMeshId; }

private:
    FString CollisionMeshId;
};
