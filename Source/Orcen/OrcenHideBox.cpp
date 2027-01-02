#include "OrcenHideBox.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    constexpr double HingeHeight = 73.;
    constexpr double HingeY = AOrcenHideBox::HalfWidth - 3.;
    constexpr float OpenRollDegrees = 108.f;

    enum EFinish { DarkOak, Oak, LightOak, Iron, Brass, Lining, FinishCount };
    const FLinearColor Finishes[] = {
        {.092f,.038f,.017f}, {.175f,.083f,.033f}, {.205f,.104f,.045f},
        {.039f,.036f,.041f}, {.63f,.36f,.10f}, {.28f,.031f,.044f}
    };
}

AOrcenHideBox::AOrcenHideBox()
{
    auto* Base = CreateDefaultSubobject<USceneComponent>(TEXT("FloorPivot"));
    SetRootComponent(Base);

    auto* Collision = CreateDefaultSubobject<UBoxComponent>(TEXT("ChestCollision"));
    Collision->SetupAttachment(Base);
    Collision->SetRelativeLocation({0.,0.,Height * .5});
    Collision->InitBoxExtent({HalfLength,HalfWidth,Height * .5});
    Collision->SetCollisionProfileName(TEXT("BlockAll"));
    Collision->CanCharacterStepUpOn = ECB_No;
    Collision->SetCanEverAffectNavigation(false);

    LidPivot = CreateDefaultSubobject<USceneComponent>(TEXT("LidHinge"));
    LidPivot->SetupAttachment(Base);
    LidPivot->SetRelativeLocation({0.,HingeY,HingeHeight});
}

void AOrcenHideBox::SetOpenAmount(float Alpha)
{
    LidPivot->SetRelativeRotation(FRotator(0.,0.,OpenRollDegrees * FMath::Clamp(Alpha,0.f,1.f)));
}

void AOrcenHideBox::BeginPlay()
{
    Super::BeginPlay();

    auto* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!ensure(Cube && Material)) return;

    UInstancedStaticMeshComponent* Groups[2][FinishCount] = {};
    auto AddBlock = [&](EFinish Finish, FVector Center, FVector Size, bool bLid)
    {
        auto*& Group = Groups[bLid][Finish];
        if (!Group)
        {
            Group = NewObject<UInstancedStaticMeshComponent>(this);
            Group->SetupAttachment(bLid ? LidPivot.Get() : GetRootComponent());
            Group->SetStaticMesh(Cube);
            Group->SetCollisionProfileName(TEXT("NoCollision"));
            Group->SetCanEverAffectNavigation(false);
            auto* Surface = UMaterialInstanceDynamic::Create(Material,Group);
            Surface->SetVectorParameterValue(TEXT("Color"),Finishes[Finish]);
            Group->SetMaterial(0,Surface);
            Group->RegisterComponent();
        }
        if (bLid) Center -= LidPivot->GetRelativeLocation();
        Group->AddInstance(FTransform(FRotator::ZeroRotator,Center,Size / 100.));
    };

    // The raised plinth, walls and rim leave a lined cavity under the lid.
    AddBlock(DarkOak,{0,0,4},{214,92,8},false);
    AddBlock(Iron,{0,0,10.5},{220,96,5},false);
    AddBlock(Lining,{0,0,15},{200,76,5},false);
    for (double Side : {-1.,1.})
    {
        AddBlock(Oak,{0,Side * 42.,40.5},{198,8,55},false);
        AddBlock(Oak,{Side * 103.,0,40.5},{8,92,55},false);
        AddBlock(Lining,{0,Side * 37.5,39},{198,1,44},false);
        AddBlock(Lining,{Side * 98.5,0,39},{1,75,44},false);
        AddBlock(DarkOak,{0,Side * 42.,68.5},{202,10,9},false);
        AddBlock(DarkOak,{Side * 105.5,0,68.5},{9,94,9},false);
        AddBlock(Iron,{0,Side * 47.,65},{206,2,3},false);
        AddBlock(Iron,{Side * 109.,0,65},{2,94,3},false);

        for (double Z : {26.,40.,54.})
        {
            AddBlock(DarkOak,{0,Side * 46.15,Z},{205,0.7,1.1},false);
            AddBlock(DarkOak,{Side * 107.15,0,Z},{0.7,91,1.1},false);
        }
        for (double X : {-87.,87.})
        {
            AddBlock(Iron,{X,Side * 46.75,39.5},{11,2.5,53},false);
            AddBlock(Iron,{X,Side * 43.5,78.5},{11,9,3},true);
            for (double Z : {19.,39.5,60.})
                AddBlock(Brass,{X,Side * 47.75,Z},{2.4,.5,2.4},false);
        }
    }

    // The latch plate stays with the lid. The catch and both hinge brackets stay with the chest.
    AddBlock(Iron,{0,-47,63},{16,2,14},false);
    AddBlock(Brass,{0,-47.25,64},{7,1.5,8},false);
    AddBlock(Iron,{0,-48,64.5},{1.5,.1,3},false);
    AddBlock(Brass,{0,-46.5,73},{11,3,10},true);
    for (double X : {-64.,64.})
    {
        AddBlock(Iron,{X,46.75,67},{14,2.5,12},false);
        AddBlock(Iron,{X,HingeY,73},{18,6,6},true);
        AddBlock(Brass,{X,47.5,73},{10,1,5},true);
    }

    // A stepped crown and a brass cross mark the lid from the gallery above.
    AddBlock(Iron,{0,0,75.5},{220,96,5},true);
    AddBlock(DarkOak,{0,0,79},{206,82,2},true);
    AddBlock(Oak,{0,0,81},{198,70,2},true);
    for (double Y : {-27.,-18.,-9.,0.,9.,18.,27.})
        AddBlock(Y == 0. || FMath::Abs(Y) == 18. ? LightOak : Oak,{0,Y,82.5},{193,8.2,1},true);

    for (double Side : {-1.,1.})
    {
        AddBlock(Brass,{0,Side * 37.,80.25},{198.5,1.5,.5},true);
        AddBlock(Brass,{Side * 100.,0,80.25},{1.5,75.5,.5},true);
        AddBlock(Iron,{Side * 84.,0,83.5},{7,69,1},true);
        for (double Y : {-27.,27.})
            AddBlock(Brass,{Side * 84.,Y,84.25},{2.5,2.5,.5},true);
    }

    AddBlock(Iron,{0,0,83.5},{111,10,1},true);
    AddBlock(Iron,{25,0,83.5},{10,53,1},true);
    AddBlock(Brass,{0,0,85},{106,6,2},true);
    AddBlock(Brass,{25,-13.25,85},{6,20.5,2},true);
    AddBlock(Brass,{25,13.25,85},{6,20.5,2},true);
}
