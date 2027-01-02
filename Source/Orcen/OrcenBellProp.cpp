#include "OrcenBellProp.h"
#include "Components/AudioComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundWaveProcedural.h"

namespace
{
    constexpr float SoundSeconds = 5.4f;
    constexpr int32 SampleRate = 24000;

    // A turned cross-section, ordered from the outside of the lip up over
    // the shoulder and down the inside. Ascending edges face outwards.
    void Revolve(UProceduralMeshComponent& Mesh, int32 Section, TConstArrayView<FVector2D> Profile,
                 UMaterialInterface* Finish)
    {
        constexpr int32 Sides = 32;
        constexpr int32 Stride = Sides+1;
        TArray<FVector> Vertices, Normals;
        TArray<FVector2D> UV;
        TArray<int32> Triangles;
        for (int32 Ring = 0; Ring < Profile.Num(); ++Ring)
        {
            const FVector2D Point = Profile[Ring];
            const FVector2D Along = (Profile[FMath::Min(Ring+1,Profile.Num()-1)] -
                Profile[FMath::Max(0,Ring-1)]).GetSafeNormal();
            for (int32 Side = 0; Side <= Sides; ++Side)
            {
                const double Angle = 2.*PI*Side/Sides;
                const double X = FMath::Cos(Angle), Y = FMath::Sin(Angle);
                Vertices.Emplace(X*Point.X,Y*Point.X,Point.Y);
                Normals.Emplace(X*Along.Y,Y*Along.Y,-Along.X);
                UV.Emplace(double(Side)/Sides,double(Ring)/(Profile.Num()-1));
                if (Ring+1 < Profile.Num() && Side < Sides)
                {
                    const int32 A = Ring*Stride+Side;
                    Triangles.Append({A,A+Stride,A+1,A+1,A+Stride,A+Stride+1});
                }
            }
        }
        Mesh.CreateMeshSection_LinearColor(Section,Vertices,Triangles,Normals,UV,{},{},false);
        Mesh.SetMaterial(Section,Finish);
    }

    USoundWaveProcedural* MakeStrike(UObject* Outer)
    {
        // Each resonance rings down at a different rate. The high modes
        // give the clapper its hard attack and the low ones sustain the hum.
        struct FResonance { float Hz, Gain, Decay; };
        static constexpr FResonance Modes[] = {
            {123.2f,.28f,1.38f}, {247.9f,.37f,1.02f}, {292.4f,.23f,.92f},
            {373.6f,.14f,.76f}, {498.7f,.17f,.62f}, {751.2f,.11f,.40f},
            {1062.8f,.07f,.26f}, {1759.f,.12f,.13f}, {2585.f,.15f,.075f},
            {3890.f,.16f,.025f}
        };
        TArray<int16> PCM;
        PCM.SetNumUninitialized(FMath::RoundToInt(SampleRate*SoundSeconds));
        for (int32 Index = 0; Index < PCM.Num(); ++Index)
        {
            const float T = float(Index)/SampleRate;
            float Sample = 0.f;
            for (const FResonance& Mode : Modes)
                Sample += Mode.Gain*FMath::Sin(2.f*PI*Mode.Hz*T)*FMath::Exp(-T/Mode.Decay);
            const float Envelope = FMath::Min(1.f,T/.003f) *
                (1.f-FMath::SmoothStep(SoundSeconds-.5f,SoundSeconds,T));
            PCM[Index] = int16(32767.f*.55f*FMath::Clamp(Sample*Envelope,-1.f,1.f));
        }
        auto* Wave = NewObject<USoundWaveProcedural>(Outer);
        Wave->SetSampleRate(SampleRate);
        Wave->NumChannels = 1;
        Wave->Duration = SoundSeconds;
        Wave->bLooping = false;
        Wave->QueueAudio(reinterpret_cast<const uint8*>(PCM.GetData()),PCM.Num()*sizeof(int16));
        return Wave;
    }
}

AOrcenBellProp::AOrcenBellProp()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    auto* Base = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(Base);
    BellPivot = CreateDefaultSubobject<USceneComponent>(TEXT("Axle"));
    BellPivot->SetupAttachment(Base);
    BellPivot->SetRelativeLocation({0,0,331});
    RopePivot = CreateDefaultSubobject<USceneComponent>(TEXT("RopePivot"));
    RopePivot->SetupAttachment(BellPivot);
    RopePivot->SetRelativeLocation({0,0,-93});
    SetActorEnableCollision(false);
}

void AOrcenBellProp::BuildGeometry()
{
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!Cube || !Sphere || !Material) return;

    const auto Finish = [&](FLinearColor Color)
    {
        auto* Surface = UMaterialInstanceDynamic::Create(Material,this);
        Surface->SetVectorParameterValue(TEXT("Color"),Color);
        return Surface;
    };
    auto* Stone = Finish({.18f,.20f,.22f});
    auto* Oak = Finish({.14f,.065f,.028f});
    auto* Iron = Finish({.067f,.059f,.054f});
    auto* Bronze = Finish({.44f,.233f,.085f});
    auto* Gilt = Finish({.68f,.43f,.16f});
    auto* Hemp = Finish({.48f,.33f,.16f});
    const auto Piece = [&](USceneComponent& Parent, UStaticMesh* Shape, UMaterialInterface* Surface,
                           FVector Center, FVector Size, FRotator Rotation = FRotator::ZeroRotator)
    {
        auto* Part = NewObject<UStaticMeshComponent>(this);
        Part->SetupAttachment(&Parent);
        Part->SetRelativeTransform(FTransform(Rotation,Center,Size/100.));
        Part->SetStaticMesh(Shape);
        Part->SetMaterial(0,Surface);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->RegisterComponent();
    };
    auto& Base = *GetRootComponent();
    for (double Side : {-1.,1.})
    {
        Piece(Base,Cube,Stone,{0,Side*74.,9},{54,40,18});
        Piece(Base,Cube,Oak,{0,Side*74.,175},{20,19,322});
        Piece(Base,Cube,Oak,{0,Side*54.,302},{17,14,69},{0,0,-40.*Side});
        Piece(Base,Cube,Iron,{0,Side*74.,322},{23,22,27});
        Piece(Base,Sphere,Gilt,{-12,Side*74.,322},{6,9,9});
    }
    Piece(Base,Cube,Oak,{0,0,347},{31,194,24});
    Piece(Base,Cube,Iron,{0,0,363},{25,184,8});
    Piece(Base,Cube,Iron,{0,0,331},{11,168,11});

    auto* Casting = NewObject<UProceduralMeshComponent>(this);
    Casting->SetupAttachment(BellPivot);
    Casting->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Casting->SetCanEverAffectNavigation(false);
    static const FVector2D Body[] = {
        {54,-110},{55,-107},{54,-102},{51,-96},{46,-89},{40,-79},{37,-70},{33,-50},
        {30,-34},{27,-25},{21,-20},{12,-17},{10,-14},{10,-6},{6,-5},
        {5,-20},{12,-24},{20,-27},{24,-33},{27,-46},{30,-62},{33,-76},
        {39,-89},{46,-103},{48,-110},{54,-110}
    };
    static const FVector2D Lip[] = {{53.8,-108.5},{55.9,-107},{55.7,-104.5},{54.5,-102.5}};
    static const FVector2D Shoulder[] = {{34.1,-53},{33.9,-51},{33.6,-49},{33.0,-47}};
    Revolve(*Casting,0,MakeArrayView(Body),Bronze);
    Revolve(*Casting,1,MakeArrayView(Lip),Gilt);
    Revolve(*Casting,2,MakeArrayView(Shoulder),Gilt);
    Casting->RegisterComponent();
    Piece(*BellPivot,Cube,Iron,{0,0,-53},{5,5,103});
    Piece(*BellPivot,Sphere,Iron,{0,0,-113},{23,23,26});
    // The rope hangs from just inside the lip. Its end is at hand height.
    Piece(*RopePivot,Cube,Hemp,{0,0,-55},{3.3,3.3,110},{0,33,0});
    Piece(*RopePivot,Sphere,Hemp,{0,0,-110},{9,9,17});
}

void AOrcenBellProp::Strike()
{
    StrikeAge = 0.f;
    SetActorTickEnabled(true);
    if (IsValid(StrikeAudio)) StrikeAudio->Stop();
    StrikeAudio = nullptr;
    if (!GEngine || !GEngine->UseSound() || !GetWorld()->AllowAudioPlayback()) return;

    auto* Attenuation = NewObject<USoundAttenuation>(this);
    // Keep the bell directional nearby while it carries across the abbey.
    Attenuation->Attenuation.bSpatialize = true;
    Attenuation->Attenuation.AttenuationShapeExtents = FVector(1400.,0.,0.);
    Attenuation->Attenuation.FalloffDistance = 5500.f;
    StrikeAudio = UGameplayStatics::SpawnSoundAtLocation(this,MakeStrike(this),BellPivot->GetComponentLocation(),
        FRotator::ZeroRotator,1.25f,1.f,0.f,Attenuation);
}

void AOrcenBellProp::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    StrikeAge += DeltaSeconds;
    const float Swing = FMath::Sin(5.f*StrikeAge)*FMath::Exp(-.7f*StrikeAge) *
        (1.f-FMath::SmoothStep(3.4f,4.6f,StrikeAge));
    BellPivot->SetRelativeRotation({24.f*Swing,0,0});
    RopePivot->SetRelativeRotation({-32.f*Swing,0,0});
    if (StrikeAge >= SoundSeconds+.3f)
    {
        if (IsValid(StrikeAudio)) StrikeAudio->Stop();
        StrikeAudio = nullptr;
        SetActorTickEnabled(false);
    }
}

AActor* OrcenBellProp::Build(UWorld& World, FVector Floor)
{
    auto* Bell = World.SpawnActor<AOrcenBellProp>(Floor,FRotator::ZeroRotator);
    if (Bell) Bell->BuildGeometry();
    return Bell;
}

void OrcenBellProp::Ring(AActor& Actor)
{
    if (auto* Bell = Cast<AOrcenBellProp>(&Actor)) Bell->Strike();
}
