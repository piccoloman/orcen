#include "OrcenArena.h"
#include "OrcenHills.h"
#include "OrcenStairs.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

double OrcenGallery::ApproachSeconds(double Distance, double Speed, bool bLadder)
{
    if (Distance <= 0.) return 0.;
    if (!(Speed > 0.) || !FMath::IsFinite(Speed)) return DBL_MAX;
    const double Approach = FMath::Min(Distance, double(bLadder ? LadderApproachRadius : StairApproachRadius));
    const double Limit = bLadder ? LadderApproachSpeed : StairApproachSpeed;
    return (Distance-Approach)/Speed + Approach/FMath::Min(Speed,Limit);
}

double OrcenGallery::StairSeconds(FVector From, FVector To, double Speed)
{
    // Only include a flat landing when the segment actually extends
    // off the treads. The distance on the incline depends on both endpoints.
    const double Run = FVector::Dist2D(From,To);
    const double Rise = FMath::Abs(To.Z-From.Z);
    if (Run == 0. && Rise == 0.) return 0.;
    if (!(Speed > 0.) || !FMath::IsFinite(Speed)) return DBL_MAX;
    auto LandingRun = [](FVector Point)
    {
        const double Along = Point.Y < 0. ? -Point.X : Point.X;
        return FMath::Clamp(FMath::Max(StairStart-Along, Along-StairEnd), 0., StairLanding);
    };
    const double Flat = FMath::Min(Run, LandingRun(From)+LandingRun(To));
    const double Length = Flat + FMath::Sqrt(FMath::Square(Run-Flat) + Rise*Rise);
    return Length/FMath::Min(Speed,double(StairSpeedLimit));
}

double OrcenGallery::FCrossing::Seconds(double Speed) const
{
    if (const auto* Flight = OrcenStairs::Find(Id)) return Flight->Seconds(Foot,Top,Speed);
    if (!IsLadder()) return StairSeconds(Foot,Top,Speed);
    // All ladder mounts use the same grip offset from the foot. The
    // remaining horizontal span is the pull from the rungs to this deck.
    return LadderDuration(FMath::Abs(Top.Z-Foot.Z), FMath::Max(0., FVector::Dist2D(Foot,Top)-FootReach));
}

float OrcenGallery::StairMoveSpeed(float Speed, int32 Side, bool bOnTreads)
{
    // UE controls horizontal walking speed. Project only the inclined
    // segment onto the ground. The landing at either end stays level.
    if (!(Speed > 0.f) || !FMath::IsFinite(Speed)) return 0.f;
    if (!bOnTreads) return FMath::Min(Speed,StairSpeedLimit);
    const FVector Foot(StairStart*Side,StairY*Side,GalleryStandOffset);
    const FVector Top(StairEnd*Side,StairY*Side,GalleryStandOffset+DeckZ);
    return FVector::Dist2D(Foot,Top)/StairSeconds(Foot,Top,Speed);
}

namespace
{
    enum EFinish { Slate, Granite, Limestone, Iron, Claret, Brass, Amber, Azure, Oak, Emerald, FinishCount };
    enum EBlockCollision { Decorative, Solid, Overhead };
    const FLinearColor Palette[] = {
        { .080f, .095f, .115f }, { .155f, .175f, .19f }, { .30f, .29f, .26f },
        { .027f, .025f, .03f }, { .32f, .018f, .018f }, { .63f, .36f, .10f }, { 4.f, 1.25f, .20f },
        { .022f, .095f, .17f }, { .175f, .083f, .033f }, { .025f, .24f, .125f }
    };
}

void BuildOrcenCourtyard(UWorld& World)
{
    const bool bHills = OrcenHills::Enabled();
    AActor* Abbey = World.SpawnActor<AActor>();
    USceneComponent* Root = NewObject<USceneComponent>(Abbey);
    Abbey->SetRootComponent(Root);
    Root->RegisterComponent();

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Stone = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!ensure(Cube && Stone)) return;

    // Collision is limited to walls, floor and cover. Paving seams never catch a rolling player.
    auto MakeBlockGroup = [&](EFinish Finish, EBlockCollision Collision)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(Abbey);
        Group->SetupAttachment(Root);
        Group->SetStaticMesh(Cube);
        Group->SetCollisionProfileName(Collision == Decorative ? TEXT("NoCollision") : TEXT("BlockAll"));
        if (Collision == Overhead)
        {
            Group->SetCollisionObjectType(OrcenCover::LowRoof);
            Group->CanCharacterStepUpOn = ECB_No;
        }
        Group->SetCanEverAffectNavigation(false);
        UMaterialInstanceDynamic* Surface = UMaterialInstanceDynamic::Create(Stone, Group);
        Surface->SetVectorParameterValue(TEXT("Color"), Palette[Finish]);
        Group->SetMaterial(0, Surface);
        Group->RegisterComponent();
        return Group;
    };
    UInstancedStaticMeshComponent* Groups[FinishCount][2] = {};
    UInstancedStaticMeshComponent* StairGroups[FinishCount] = {};
    auto Block = [&](EFinish Finish, FVector Center, FVector Size, bool bSolid = false,
                     FRotator Rotation = FRotator::ZeroRotator, bool bStair = false)
    {
        UInstancedStaticMeshComponent*& Group = bStair ? StairGroups[Finish] : Groups[Finish][bSolid];
        if (!Group)
        {
            Group = MakeBlockGroup(Finish, bSolid ? Solid : Decorative);
            if (bStair) Group->ComponentTags.Add(TEXT("OrcenStair"));
        }
        Group->AddInstance(FTransform(Rotation, Center, Size / 100.));
    };
    auto LowRoof = [&](EFinish Finish, FVector Floor, double Length, double Width, double Clearance, double Thickness)
    {
        // Each roof keeps its own bounds for clearance checks, even when materials match.
        auto* Roof = MakeBlockGroup(Finish, Overhead);
        Roof->AddInstance(FTransform(FRotator::ZeroRotator, Floor + FVector(0,0,Clearance+Thickness*.5),
            FVector(Length,Width,Thickness) / 100.));
    };

    auto Lamp = [&](FVector Location)
    {
        UPointLightComponent* Light = NewObject<UPointLightComponent>(Abbey);
        Light->SetupAttachment(Root);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeLocation(Location);
        Light->SetLightColor(FLinearColor(1.f, .29f, .06f));
        Light->SetCastShadows(false);
        Light->SetAttenuationRadius(575.f);
        Light->SetIntensity(1450.f);
        Light->RegisterComponent();
        Block(Brass, Location - FVector(0,0,34), {44,44,14});
        Block(Amber, Location, {22,22,60});
        Block(Iron, Location + FVector(0,0,34), {36,36,8});
    };

    auto AddLighting = [&]()
    {
        auto Sun = [&](FRotator Rotation, FLinearColor Tint, float Intensity, bool Shadows)
        {
            UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(Abbey);
            Light->SetupAttachment(Root);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetRelativeRotation(Rotation);
            Light->SetLightColor(Tint);
            Light->SetIntensity(Intensity);
            Light->SetCastShadows(Shadows);
            // Use the key light for fog and translucent surfaces.
            Light->SetForwardShadingPriority(Shadows ? 1 : 0);
            Light->RegisterComponent();
        };
        Sun({-48,39,0}, {1.f,.80f,.62f}, 6.4f, true);
        Sun({-36,219,0}, {.54f,.70f,1.f}, 2.45f, false);
        // Soft bounce from the court keeps the player readable in the shade
        // under the gallery without erasing the strong afternoon shadows.
        Sun({-24,-18,0}, {.68f,.78f,1.f}, 1.35f, false);
        UExponentialHeightFogComponent* Fog = NewObject<UExponentialHeightFogComponent>(Abbey);
        Fog->SetupAttachment(Root);
        Fog->SetFogDensity(.034f);
        Fog->SetFogHeightFalloff(.08f);
        Fog->SetFogInscatteringColor({.24f,.29f,.36f});
        Fog->RegisterComponent();
    };

    auto AddChapelCrest = [&]()
    {
        Block(Brass, {2290,0,1130}, {24,24,303});
        Block(Brass, {2290,0,1186}, {24,174,24});
        for (int I = 0; I < 16; ++I)
        {
            const double Angle = I*22.5;
            const double Radians = FMath::DegreesToRadians(Angle);
            Block(Limestone, {2320,197.*FMath::Cos(Radians),1130+197.*FMath::Sin(Radians)},
                  {51,85,22}, false, FRotator(0,0,-Angle));
        }
    };

    auto Tomb = [&](FVector At)
    {
        constexpr double Top = OrcenCover::ObstacleHeight;
        constexpr double BodyHeight = Top-35.;
        Block(Slate, At + FVector(0,0,10), {360,150,20}, true);
        Block(Limestone, At + FVector(0,0,24), {350,142,8});
        Block(Granite, At + FVector(0,0,20.+BodyHeight*.5), {336,128,BodyHeight}, true);
        // Solid corner posts close the sightline under the projecting cap.
        for (double End : {-1.,1.})
            for (double Side : {-1.,1.})
                Block(Limestone, At + FVector(End*169.,Side*66.,20.+BodyHeight*.5), {22,18,BodyHeight}, true);
        Block(Iron, At + FVector(0,0,Top-19.), {348,140,9});
        Block(Limestone, At + FVector(0,0,Top-7.5), {360,150,15}, true);
        Block(Slate, At + FVector(0,0,Top), {312,112,1});
        Block(Brass, At + FVector(0,0,Top+1.), {220,8,1});
        Block(Brass, At + FVector(-57,0,Top+1.), {9,80,1});
        for (double D : {-1.,1.})
        {
            const double Z = 21.+BodyHeight*.5;
            Block(Iron, At + FVector(D*170,0,Z), {7,99,54});
            Block(Brass, At + FVector(D*175,0,Z-1.), {5,26,26}, false, FRotator(0,0,45));
            for (int32 I = -2; I <= 2; ++I)
            {
                const double X = I*63.;
                Block(Slate, At + FVector(X,D*65,Z), {48,6,58});
                Block(Limestone, At + FVector(X,D*69,Z+3.), {24,6,24}, false, FRotator(45,0,0));
                Block(Brass, At + FVector(X,D*72,Z+3.), {12,4,12}, false, FRotator(45,0,0));
            }
        }
    };

    auto Screen = [&](FVector At)
    {
        // A solid confessional screen. The five inset arches face both traversal directions.
        Block(Iron, At + FVector(0,0,134), {72,420,268}, true);
        Block(Granite, At + FVector(0,0,14), {80,420,28}, true);
        Block(Granite, At + FVector(0,0,254), {80,420,28}, true);
        Block(Brass, At + FVector(0,0,235), {78,420,4});
        for (double D : {-1.,1.})
        {
            for (int32 I = -2; I <= 2; ++I)
            {
                const double Y = I*78.;
                const EFinish Inset = I == 0 ? Claret : Slate;
                Block(Inset, At + FVector(D*37,Y,106), {5,58,132});
                Block(Inset, At + FVector(D*37,Y,171), {5,41,41}, false, FRotator(0,0,45));
                for (double Side : {-1.,1.})
                {
                    Block(Granite, At + FVector(D*40,Y+Side*34,107), {9,8,144});
                    Block(Limestone, At + FVector(D*40,Y+Side*17,193),
                        {10,52,6}, false, FRotator(0,0,Side*45.));
                }
                if (I == 0)
                {
                    Block(Brass, At + FVector(D*41,Y,119), {5,6,75});
                    Block(Brass, At + FVector(D*41,Y,136), {5,40,6});
                }
                else
                    for (int32 N = -1; N <= 1; ++N)
                        Block(Iron, At + FVector(D*40,Y+N*13,102), {4,4,124});
            }
        }
    };

    // A stone prayer desk with a hanging cloth and flush brass book clasps.
    auto Desk = [&](FVector At)
    {
        constexpr double Top = OrcenCover::ObstacleHeight;
        constexpr double BodyHeight = Top-35.;
        Block(Slate, At + FVector(0,0,9), {240,96,18}, true);
        Block(Granite, At + FVector(0,0,18.+BodyHeight*.5), {216,74,BodyHeight}, true);
        Block(Iron, At + FVector(0,0,Top-20.), {230,84,8});
        Block(Limestone, At + FVector(0,0,Top-8.5), {240,96,17}, true);
        Block(Claret, At + FVector(0,0,Top), {72,96,2});
        for (double D : {-1.,1.})
        {
            Block(Claret, At + FVector(0,D*44,Top-47.), {72,8,90});
            Block(Brass, At + FVector(0,D*48,Top-83.), {72,2,4});
            Block(Brass, At + FVector(0,D*48,Top-45.), {5,2,52});
            Block(Brass, At + FVector(0,D*48,Top-35.), {31,2,5});
            Block(Iron, At + FVector(D*14,0,Top+1.), {26,40,2});
            Block(Brass, At + FVector(D*23,0,Top+2.), {3,40,2});
            for (double Side : {-1.,1.})
            {
                Block(Limestone, At + FVector(Side*96,D*40,19.+BodyHeight*.5), {17,8,BodyHeight-4.});
                Block(Slate, At + FVector(Side*65,D*38,19.+BodyHeight*.5), {32,6,52});
            }
        }
    };

    // A writing desk with a west-facing knee opening and solid panels on the other three sides.
    auto WritingDesk = [&](FVector At)
    {
        constexpr double Length = 128., Width = 144.;
        constexpr double Clearance = OrcenCover::CrouchedClearance+3.;
        constexpr double TopThickness = 9., Top = Clearance+TopThickness;
        constexpr double SideThickness = 10., BackThickness = 12.;
        constexpr double HalfLength = Length*.5, HalfWidth = Width*.5;
        LowRoof(Oak, At, Length, Width, Clearance, TopThickness);
        Block(Oak, At + FVector(HalfLength-BackThickness*.5,0,Clearance*.5),
            {BackThickness,Width-2.*SideThickness,Clearance}, true);
        for (double Side : {-1.,1.})
        {
            const double Y = Side*(HalfWidth-SideThickness*.5);
            const double Face = Side*HalfWidth;
            Block(Oak, At + FVector(0,Y,Clearance*.5), {Length,SideThickness,Clearance}, true);
            Block(Iron, At + FVector(0,Y,9), {Length,SideThickness+.4,18});
            // Sink the metalwork into the panels, leaving a small surface reveal.
            Block(Iron, At + FVector(0,Face-Side*1.3,77), {Length-26.,3,94});
            Block(Brass, At + FVector(0,Face-Side*.6,77), {22,2,22}, false, FRotator(45,0,0));
            Block(Oak, At + FVector(0,Face-Side*.4,77), {14,2,14}, false, FRotator(45,0,0));
            Block(Iron, At + FVector(0,Face-Side*1.8,Top-7.), {Length-6.,4,5});
            Block(Brass, At + FVector(Side*HalfLength,0,Top-5.), {4,Width-4.,3});
        }
        for (double Y : {-39.,0.,39.})
        {
            Block(Iron, At + FVector(HalfLength,Y,78), {4,34,110});
            Block(Claret, At + FVector(HalfLength+3.,Y,78), {4,29,100});
            Block(Brass, At + FVector(HalfLength+6.,Y,78), {2,16,16}, false, FRotator(0,0,45));
            Block(Oak, At + FVector(HalfLength+8.,Y,78), {2,11,11}, false, FRotator(0,0,45));
        }
        Block(Claret, At + FVector(0,0,Top+1), {Length-6.,56,2});
        for (double Y : {-23.,23.})
            Block(Brass, At + FVector(0,Y,Top+2), {Length-8.,2.5,1});
        Block(Iron, At + FVector(16,0,Top+3.5), {34,36,3});
        Block(Limestone, At + FVector(15.5,0,Top+6), {32,34,2});
        Block(Claret, At + FVector(16,0,Top+8), {34,36,2});
        Block(Brass, At + FVector(18,0,Top+9.5), {3,19,1});
        Block(Brass, At + FVector(18,0,Top+9.5), {13,4,1});
    };

    // Mortared side walls and a continuous low lintel leave both mouths open.
    auto ServicePassage = [&](FVector At)
    {
        constexpr double Length = 330., OpeningWidth = 176., WallThickness = 32., Clearance = 156.;
        constexpr double WallCenter = (OpeningWidth+WallThickness)*.5;
        constexpr double RoofWidth = OpeningWidth+2.*WallThickness+12.;
        constexpr double RoofThickness = 66.;
        constexpr double Top = Clearance+RoofThickness;
        LowRoof(Granite, At, Length, RoofWidth, Clearance, RoofThickness);
        Block(Slate, At + FVector(0,0,Top+6), {316,224,12});
        Block(Limestone, At + FVector(0,0,Top+15), {296,200,6});
        for (double Side : {-1.,1.})
        {
            Block(Granite, At + FVector(0,Side*WallCenter,Clearance*.5),
                {Length,WallThickness,Clearance}, true);
            Block(Slate, At + FVector(0,Side*119,10), {Length,4,20});
            Block(Limestone, At + FVector(0,Side*122,Top-7), {Length,7,14});
            for (int32 Course = 0; Course < 4; ++Course)
            {
                const double Z = 34.+Course*36.;
                Block(Slate, At + FVector(0,Side*120,Z), {Length,1,2});
                for (int32 Joint = -1; Joint <= 1; ++Joint)
                    Block(Slate, At + FVector(Joint*94.+(Course%2 ? 47. : 0.),Side*120,Z+18.),
                        {2,1,36});
            }
            const double MouthX = Side*Length*.5;
            Block(Limestone, At + FVector(MouthX,0,Clearance+15), {4,RoofWidth,30});
            Block(Brass, At + FVector(MouthX+Side*2,0,Clearance+27), {2,124,3});
            Block(Iron, At + FVector(MouthX+Side*2,0,Top-18), {3,36,36}, false, FRotator(0,0,45));
            Block(Brass, At + FVector(MouthX+Side*4,0,Top-18), {2,19,19}, false, FRotator(0,0,45));
            for (double Jamb : {-1.,1.})
            {
                for (int32 Course = 0; Course < 4; ++Course)
                    Block(Course%2 ? Limestone : Slate,
                        At + FVector(MouthX,Jamb*WallCenter,(Course+.5)*Clearance*.25),
                        {4,WallThickness,Clearance*.25-2.});
                Block(Brass, At + FVector(MouthX+Side*3,Jamb*WallCenter,96), {3,12,56});
                Block(Amber, At + FVector(MouthX+Side*5,Jamb*WallCenter,101), {3,5,39});
            }
            Block(Slate, At + FVector(MouthX+Side*18,0,1), {10,OpeningWidth,2});
        }
    };

    // Baptismal fonts have a wide stone lip, a narrower carved stem
    // and a dark, shallow basin.
    auto Font = [&](FVector At)
    {
        constexpr double Top = OrcenCover::ObstacleHeight;
        constexpr double StemHeight = Top-77.;
        Block(Slate, At + FVector(0,0,10), {150,150,20}, true);
        Block(Limestone, At + FVector(0,0,28), {120,120,16}, true);
        Block(Granite, At + FVector(0,0,36.+StemHeight*.5), {88,88,StemHeight}, true);
        Block(Slate, At + FVector(0,0,Top-35.), {122,122,12}, true);
        Block(Limestone, At + FVector(0,0,Top-18.), {152,152,22}, true);
        Block(Iron, At + FVector(0,0,Top-3.5), {152,152,7}, true);
        Block(Slate, At + FVector(0,0,Top), {102,102,2});
        for (double D : {-1.,1.})
        {
            Block(Limestone, At + FVector(0,D*68,Top-2.), {152,16,10});
            Block(Limestone, At + FVector(D*68,0,Top-2.), {16,120,10});
            Block(Brass, At + FVector(D*55,0,Top), {3,112,2});
            Block(Brass, At + FVector(0,D*55,Top), {112,3,2});
        }
    };

    // Both faces of the shrines have a pointed niche and a gilded sun.
    // Quarter-turn the whole assembly to face the central side passage.
    auto* ShrinePlinth = bHills ? nullptr : MakeBlockGroup(Slate,Solid);
    auto* ShrineMolding = bHills ? nullptr : MakeBlockGroup(Limestone,Solid);
    for (auto* Footing : {ShrinePlinth,ShrineMolding})
    {
        if (!Footing) continue;
        // A capsule should slide along the foot of the shrine. The narrow
        // molding cannot support an ordinary walking step into the stem.
        Footing->CanCharacterStepUpOn = ECB_No;
        Footing->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable,0.f));
    }
    auto Shrine = [&](FVector At, bool Across = false)
    {
        const FRotator Facing(0, Across ? 90. : 0., 0);
        auto Part = [&](EFinish Finish, FVector Offset, FVector Size, bool Solid = false, double Roll = 0.)
        {
            Block(Finish, At + Facing.RotateVector(Offset), Size, Solid, FRotator(0,Facing.Yaw,Roll));
        };
        ShrinePlinth->AddInstance(FTransform(Facing,At+FVector(0,0,14),FVector(140,180,28)/100.));
        ShrineMolding->AddInstance(FTransform(Facing,At+FVector(0,0,33),FVector(132,172,10)/100.));
        Part(Granite, {0,0,120}, {118,156,164}, true);
        Part(Limestone, {0,0,208}, {140,180,12}, true);
        Part(Iron, {0,0,220}, {122,164,12}, true);
        Part(Slate, {0,0,233}, {84,130,14}, true);
        Part(Brass, {0,0,240}, {12,130,2});
        for (double D : {-1.,1.})
        {
            Part(Iron, {D*60,0,101}, {4,100,116});
            Part(Iron, {D*60,0,157}, {4,68,68}, false, 45.);
            Part(Claret, {D*62,0,104}, {3,74,96});
            Part(Claret, {D*62,0,151}, {3,52,52}, false, 45.);
            Part(Brass, {D*65,0,118}, {4,38,38}, false, 45.);
            Part(Brass, {D*65,0,118}, {4,38,38});
            Part(Iron, {D*67,0,118}, {3,25,25}, false, 45.);
            Part(Amber, {D*69,0,118}, {2,13,13}, false, 45.);
            for (double Side : {-1.,1.})
            {
                Part(Limestone, {D*62,Side*65,120}, {12,14,164});
                Part(Brass, {D*63,Side*24,179}, {4,70,5}, false, Side*45.);
            }
        }
    };

    // Iron reliquary lanterns. Narrow lit slits read from around a corner
    // without adding more dynamic lights to the courtyard.
    auto Reliquary = [&](FVector At)
    {
        Block(Granite, At + FVector(0,0,20), {128,136,40}, true);
        Block(Slate, At + FVector(0,0,64), {110,118,48}, true);
        Block(Brass, At + FVector(0,0,91), {116,124,6}, true);
        Block(Iron, At + FVector(0,0,129), {100,108,70}, true);
        Block(Slate, At + FVector(0,0,170), {128,136,12}, true);
        Block(Granite, At + FVector(0,0,183), {92,100,14}, true);
        for (double D : {-1.,1.})
        {
            for (int I=-1; I<=1; ++I)
            {
                Block(Amber, At + FVector(D*50,I*24.,129), {4,6,42});
                Block(Amber, At + FVector(I*24.,D*54,129), {6,4,42});
            }
            Block(Brass, At + FVector(D*52,0,129), {3,100,6});
            Block(Brass, At + FVector(0,D*56,129), {92,3,6});
        }
    };

    Block(Slate, {0,0,-50}, {5100,3700,100}, true);
    if (!bHills)
    {
        FRandomStream Wear(118);
        for (int I = -12; I < 12; ++I)
            for (int J = -11; J < 11; ++J)
            {
                const bool Aisle = J == -1 || J == 0;
                Block(Aisle ? Limestone : (Wear.FRand() < .75f ? Granite : Slate),
                      {I*200.+100., J*155.+77.5, -1.5}, {197,152,4});
            }
    }

    for (double Sign : {-1., 1.})
    {
        if (!bHills) Block(Brass, {0,Sign*160,1}, {4800,5,1});
        Block(Slate, {0,Sign*1750,210}, {4900,100,420}, true);
        Block(Granite, {Sign*2450,0,470}, {100,4300,940}, true);
        Block(Slate, {0,Sign*2150,680}, {4900,100,520}, true);
        Block(Limestone, {0,Sign*2120,943}, {4940,155,33});
        Block(Slate, {0,Sign*2110,463}, {4850,86,86});
        // The cloister arcade is decorative, keeping an open, continuous perimeter.
        for (int I = -6; I <= 6; ++I)
        {
            const double X = I*400.;
            Block(Granite, {X,Sign*2100,680}, {90,70,520});
            Block(Limestone, {X,Sign*2100,706}, {128,98,38});
            Block(Limestone, {X,Sign*2100,912}, {120,98,48});
            if (I < 6)
            {
                Block(Iron, {X+200,Sign*2095,618}, {294,20,380});
                for (double D : {-1.,1.})
                    Block(Granite, {X+200+D*83,Sign*2080,785}, {235,60,55}, false,
                          FRotator(-40.*D,0,0));
                if (I%2 == 0)
                {
                    Block(Sign > 0. ? Claret : Azure, {X+200,Sign*2070,627}, {110,11,355});
                    Block(Brass, {X+200,Sign*2060,637}, {9,10,205});
                    Block(Brass, {X+200,Sign*2060,684}, {72,10,10});
                }
            }
        }
        for (double Side : {-1.,1.})
        {
            if (!bHills)
            {
                Tomb({Sign*1400, Side*500, 0});
                Screen({Sign*950, Side*1150, 0});

                // Broad piers interrupt sight lines without blocking the center stealth route.
                FVector Pier(Sign*600, Side*520, 0);
                Block(Slate, Pier + FVector(0,0,245), {202,202,490}, true);
                Block(Granite, Pier + FVector(0,0,45), {234,234,90}, true);
                Block(Limestone, Pier + FVector(0,0,100), {225,225,18});
                Block(Limestone, Pier + FVector(0,0,446), {243,243,28});
                Block(Granite, Pier + FVector(0,0,495), {265,265,75});
                Block(Claret, Pier + FVector(-104,0,300), {10,95,278});
                Block(Brass, Pier + FVector(-112,0,311), {8,11,160});
                Block(Brass, Pier + FVector(-112,0,344), {8,60,10});
                Lamp(Pier + FVector(0,-Side*135,182));
            }

            FVector Tower(Sign*2540, Side*1175, 0);
            Block(Slate, Tower + FVector(0,0,738), {320,390,1476});
            Block(Limestone, Tower + FVector(0,0,1420), {375,450,54});
            for (int I=0; I<6; ++I)
                Block(Iron, Tower + FVector(0,0,1515+I*68), {350.-54*I,406.-62*I,68});
            for (int I=-1; I<=1; ++I)
                Block(Iron, Tower + FVector(-Sign*164,I*100,1130), {17,62,335});
        }
        // Tall folded portal, red doors and gilt ribs at the chapel end.
        Block(Claret, {2380,Sign*134,304}, {44,254,608});
        Block(Iron, {2360,Sign*297,336}, {130,70,672});
        Block(Limestone, {2358,Sign*360,345}, {149,71,690});
        Block(Brass, {2350,Sign*134,305}, {12,12,554});
        Block(Brass, {2350,Sign*134,390}, {12,180,12});
        Block(Granite, {2460,Sign*410,698}, {120,830,1210});
        Block(Limestone, {2340,Sign*182,798}, {136,64,460}, false, FRotator(0,0,Sign*-52.));
        Block(Granite, {2460,Sign*640,1360}, {165,1410,110}, false, FRotator(0,0,Sign*23.));
        for (int I = 0; I < 4; ++I)
            Block(Iron, {2385,Sign*(500+I*87),645}, {80,58,836});
        Lamp({2210, Sign*390, 215});
    }
    if (bHills)
    {
        OrcenHills::Build(World);
        AddChapelCrest();
        AddLighting();
        return;
    }

    // Keep the circuit around the chapel stairs open on both floors.
    for (double Side : {-1.,1.}) Reliquary({-1600,Side*875,0});
    Desk({1870,-1240,0});
    WritingDesk({-1946,-880,0});
    ServicePassage({-1650,1160,0});
    Shrine({-1930,-430,0});
    Shrine({-1970,570,0});
    Shrine({1930,430,0});
    Shrine({1960,-540,0});

    // A processional stair at the gate. One solid per tread keeps all
    // ornamental stonework and stitching out of the collision surface.
    {
        using namespace OrcenDais;
        auto Course = [&](double Left, double Right)
        {
            const double X = (Left + Right) * .5;
            const double Length = Right - Left;
            const double Z = Height({X,Center,0});
            Block(Granite, {X,Center,Z*.5}, {Length,2.*HalfWidth,Z}, true);
            Block(Slate, {X,Center,4}, {Length,2.*HalfWidth+1.,8});
            Block(Limestone, {X,Center,Z-4}, {Length,2.*HalfWidth+2.,9});
            Block(Claret, {X,Center,Z+1}, {Length-1.,65,1});
            Block(Brass, {Right-3,Center,Z+1.5}, {4,118,1});
            for (double D : {-1.,1.})
            {
                Block(Brass, {X,Center+D*28,Z+1.75}, {Length-1.,2.5,.5});
                Block(Iron, {X,Center+D*HalfWidth,Z-11}, {Length,2,5});
                if (Length <= Tread) continue;
                // Recessed panels on the flanks. Gilt four-point stars
                // repeat on the scarlet runner where there is room to land.
                for (int32 I = -1; I <= 1; ++I)
                {
                    const double U = X + I * Length / 3., V = Center + D * HalfWidth;
                    Block(Slate, {U,V,Z*.48}, {Length/3.-9.,2,Z-31.});
                    Block(Limestone, {U,V+D,Z*.48}, {29,2,29}, false, FRotator(45,0,0));
                    Block(Brass, {U,V+D*2,Z*.48}, {19,2,19}, false, FRotator(45,0,0));
                    Block(Iron, {U,V+D*3,Z*.48}, {8,2,8}, false, FRotator(45,0,0));
                }
            }
            if (Length > Tread)
            {
                Block(Brass, {X,Center,Z+1.75}, {30,30,.5}, false, FRotator(0,45,0));
                Block(Iron, {X,Center,Z+2}, {22,22,.5}, false, FRotator(0,45,0));
                Block(Brass, {X,Center,Z+2.25}, {52,4,.5});
                Block(Brass, {X,Center,Z+2.25}, {4,45,.5});
            }
        };
        Course(West, Landing-Tread);
        Course(Landing-Tread, Landing);
        Course(Landing, Stairs);
        for (double X = Stairs; X < East; X += Tread) Course(X, X+Tread);
        Block(Slate, {West,Center,35}, {2,118,56});
        Block(Brass, {West-1,Center,36}, {2,36,36}, false, FRotator(0,0,45));
        Block(Iron, {West-2,Center,36}, {2,26,26}, false, FRotator(0,0,45));
        Block(Amber, {West-3,Center,36}, {2,9,9}, false, FRotator(0,0,45));
    }

    // The central obstacles are offset, so the aisle stays open and the
    // side passages offer a choice between crouching and breaking sight.
    Shrine({-155,-540,0}, true);
    Desk({155,530,0});
    Desk({-105,-1230,0});
    Font({480,-1230,0});
    Font({-500,1230,0});
    Shrine({480,1300,0});

    {
        using namespace OrcenGallery;
        constexpr double CopingReveal=.2;
        auto Deck = [&](double X, double Y, double Width, double Length)
        {
            Block(Granite, {X,Y,DeckZ-DeckDepth*.5}, {Width,Length,DeckDepth}, true);
        };
        // One continuous parapet collider per stretch. The gilt coping,
        // carved diamonds and panel joints cannot catch a vault or a blade.
        auto* Rails = MakeBlockGroup(Slate,Solid);
        Rails->ComponentTags.Add(TEXT("OrcenVaultRail"));
        auto Rail = [&](FVector Start, FVector Along, FVector Out, double Length)
        {
            if (Length <= 0.) return;
            auto Piece = [&](EFinish Finish, double U, double V, double Z,
                double Width, double Depth, double H)
            {
                Block(Finish, Start+Along*U+Out*V+FVector(0,0,Z),
                    Along.GetAbs()*Width+Out.GetAbs()*Depth+FVector(0,0,H));
            };
            const FVector Mid = Start+Along*(Length*.5)+Out*(RailWidth*.5)+FVector(0,0,RailHeight*.5);
            const FVector Size = Along.GetAbs()*Length+Out.GetAbs()*RailWidth+FVector(0,0,RailHeight);
            Rails->AddInstance(FTransform(FRotator::ZeroRotator,Mid,Size/100.));
            Piece(Iron,Length*.5,12.,13.,Length,28.,26.);
            Piece(Limestone,Length*.5,12.,RailHeight-12.,Length,30.,16.);
            Piece(Brass,Length*.5,12.,RailHeight-2.5,Length,27.,5.);
            Piece(Limestone,Length*.5,12.,-25.,Length,30.,14.);
            if (Length < 52.) return;
            const int32 Bays=FMath::Max(1,FMath::RoundToInt(Length/170.));
            const double Step=Length/Bays;
            const double PanelHeight=RailHeight-53., CenterZ=29.+PanelHeight*.5;
            for (int32 I=0; I<Bays; ++I)
            {
                const double U=Step*(I+.5);
                Piece(Granite,U,12.,CenterZ,Step-18.,26.,PanelHeight);
                Piece(Iron,U,12.,CenterZ,Step-32.,27.,PanelHeight-14.);
                const FRotator Diamond(0,Out.Rotation().Yaw,45.);
                const FVector Center=Start+Along*U+Out*12.+FVector(0,0,CenterZ);
                Block(Brass,Center,{29,31,31},false,Diamond);
                Block(Slate,Center,{30,21,21},false,Diamond);
            }
        };
        for (double Side : {-1.,1.})
        {
            const FVector Along(Side,0,0), Out(0,Side,0);
            const EFinish Runner=Side>0. ? Claret : Azure;
            // Long gallery, split around a full-height stairwell. The
            // outer aisle stays open past the stair even at its narrow end.
            Deck(0,Side*(StairBack+OuterY)*.5,2.*OuterX,OuterY-StairBack);
            auto Span = [&](double A,double B)
            {
                Deck(Side*(A+B)*.5,Side*(InnerY+StairBack)*.5,B-A,StairBack-InnerY);
                // The side rail stops at the end rail. The paving below
                // extends the full width so players can turn the corner.
                double First=FMath::Max(A,-InnerX-RailWidth);
                const double Last=FMath::Min(B,InnerX+RailWidth);
                for (const OrcenStairs::FFlight& Flight : OrcenStairs::Flights())
                {
                    if (Flight.Top.Y*Side <= 0.) continue;
                    const double Mouth=Flight.Top.X*Side, Half=Flight.Width*.5;
                    if (Mouth+Half <= First || Mouth-Half >= Last) continue;
                    Rail({Side*First,Side*InnerY,DeckZ},Along,Out,FMath::Min(Mouth-Half,Last)-First);
                    First=FMath::Max(First,Mouth+Half);
                }
                Rail({Side*First,Side*InnerY,DeckZ},Along,Out,Last-First);
            };
            Span(-OuterX,StairStart);
            Span(StairEnd,OuterX);
            Deck(Side*(OuterX+InnerX)*.5,0,OuterX-InnerX,InnerY*2.);
            if (Side>0.)
                Rail({InnerX,-InnerY,DeckZ},Out,Along,InnerY*2.);
            else
            {
                Rail({-InnerX,-InnerY,DeckZ},-Out,Along,InnerY+LadderY-LadderHalf);
                Rail({-InnerX,LadderY+LadderHalf,DeckZ},-Out,Along,InnerY-LadderY-LadderHalf);
            }
            // The outside of the stairwell is a gallery wall. The inner
            // parapet follows the treads and screens the crouched silhouette.
            Rail({Side*StairStart,Side*InnerY,DeckZ},Out,-Along,StairBack-InnerY);
            Rail({Side*StairStart,Side*(StairY+StairHalf),DeckZ},Along,Out,StairEnd-StairStart);
            Block(Slate,{Side*(StairStart+StairEnd)*.5,Side*1687.5,DeckZ*.5},
                {StairEnd-StairStart,25,DeckZ},true);

            // The runner continues beyond the stairs to form a single
            // circuit. Crimson and blue identify the two sides at a glance.
            Block(Runner,{0,Side*1860,DeckZ+.5},{4340,130,1.});
            Block(Slate,{Side*2160,0,DeckZ+.5},{130,3600,1.});
            for (double Trim : {-55.,55.})
            {
                Block(Brass,{0,Side*(1860+Trim),DeckZ+1.25},{4340,4,1.});
                Block(Brass,{Side*(2160+Trim),0,DeckZ+1.25},{4,3600,1.});
                const FVector Rosette(Side*2160,FMath::Sign(Trim)*1860,DeckZ+1.3);
                for (double Angle : {0.,45.})
                {
                    Block(Brass,Rosette,{118,118,1.},false,FRotator(0,Angle,0));
                    Block(Iron,Rosette+FVector(0,0,.7),{97,97,1.},false,FRotator(0,Angle,0));
                }
                Block(Runner,Rosette+FVector(0,0,1.),{56,56,1.5},false,FRotator(0,45,0));
            }
            for (int32 Bay=-5; Bay<=5; ++Bay)
            {
                const double X=400.*Bay;
                if (X > StairStart-50. && X < StairEnd+50.) continue;
                Block(Slate,{X*Side,Side*1550,366},{66,235,50});
                Block(Limestone,{X*Side,Side*1610,320},{42,206,29},false,FRotator(-35,Side*90.,0));
                Block(Iron,{X*Side,Side*1674,187},{50,42,374});
                Block(Brass,{X*Side,Side*1650,230},{8,6,100});
            }
            // Mark the lower arch and upper landing. The light source sits
            // flush against the adjacent wall, outside the tread centre.
            Lamp({Side*(StairStart-130.),Side*1650,212.});
            Lamp({Side*300.,Side*2030,DeckZ+190.});
            Block(Iron,{Side*(StairStart-130.),Side*1678,246.},{12,60,9});
            Block(Iron,{Side*300.,Side*2065,DeckZ+224.},{12,80,9});
            Block(Runner,{Side*(StairStart-100.),Side*StairY,1.},{200,146,2.});
            Block(Runner,{Side*(StairEnd+73.),Side*StairY,DeckZ+.5},{146,146,1.});
            Block(Runner,{Side*(StairEnd+73.),Side*1708,DeckZ+.5},{146,150,1.});
            for (int32 Step=0; Step<3; ++Step)
                for (double Slope : {-1.,1.})
                    Block(Brass,{Side*(StairStart-140.+42.*Step),Side*(StairY+Slope*18),3.},
                        {7,47,2},false,FRotator(0,35.*Slope,0));
            for (double X=StairStart; X<StairEnd; X+=Tread)
            {
                const double U=(X+Tread*.5)*Side;
                const double Z=StairHeight({U,Side*StairY,0});
                Block(Granite,{U,Side*StairY,Z*.5},{Tread,2.*StairHalf,Z},true);
                Block(Limestone,{U,Side*StairY,Z-3.},{Tread,2.*StairHalf,7.});
                Block(Runner,{U,Side*StairY,Z+.8},{Tread,146,1.});
                Block(Runner,{U-Side*20.,Side*StairY,Z-9.},{2,146,20});
                Block(Brass,{U-Side*17.,Side*StairY,Z+1.5},{5,146,1.});
                // Carry the cover line up to the next tread before the riser.
                const double Lip=Z+(Z<DeckZ ? StairRailHeight : RailHeight);
                Rails->AddInstance(FTransform(FRotator::ZeroRotator,
                    FVector(U,Side*1437.5,Lip*.5),FVector(Tread,15,Lip)/100.));
                Block(Limestone,{U,Side*1437.5,Lip-10.},{Tread,19,14.});
                Block(Brass,{U,Side*1437.5,Lip-1.5+CopingReveal},{Tread,18,3.});
            }
        }

        constexpr double GuardWidth=16., RunnerWidth=116.;
        // Keep curved and turning flights grouped for ground routing,
        // while distinguishing the rails from the treads and pier.
        auto* StepRails = MakeBlockGroup(Slate,Solid);
        StepRails->ComponentTags.Add(TEXT("OrcenVaultRail"));
        StepRails->ComponentTags.Add(TEXT("OrcenStair"));
        auto Course = [&](EFinish Finish, FVector Start, FVector End, double Width,
            double Bottom, double Top, bool bSolid=false)
        {
            const FVector Along=End-Start;
            FVector Center=(Start+End)*.5;
            Center.Z=(Top+Bottom)*.5;
            Block(Finish,Center,{Along.Size2D(),Width,Top-Bottom},bSolid,Along.Rotation(),bSolid);
        };
        auto RunnerStrip = [&](EFinish Finish, FVector Start, FVector End)
        {
            const double Z=Start.Z;
            const FVector Out=FVector::CrossProduct(FVector::UpVector,(End-Start).GetSafeNormal());
            Course(Finish,Start,End,RunnerWidth,Z+.3,Z+1.3);
            for (double Side : {-1.,1.})
            {
                const FVector Offset=Out*(RunnerWidth*.5-5.)*Side;
                Course(Brass,Start+Offset,End+Offset,3.,Z+1.3,Z+2.);
            }
        };
        auto StepGuard = [&](FVector Start, FVector End, FVector Out, double Height)
        {
            const FVector Offset=Out*GuardWidth*.5;
            const double Lip=Start.Z+Height;
            FVector Mid = (Start+End)*.5+Offset;
            Mid.Z = Lip*.5;
            StepRails->AddInstance(FTransform((End-Start).Rotation(),Mid,
                FVector(FVector::Dist2D(Start,End),GuardWidth,Lip)/100.));
            Course(Limestone,Start+Offset,End+Offset,GuardWidth+5.,Lip-17.,Lip-3.);
            Course(Brass,Start+Offset,End+Offset,GuardWidth+3.,Lip-3.,Lip+CopingReveal);
        };
        auto PierCourse = [&](FVector Center, EFinish Finish, double Radius, double Bottom, double Top,
            bool bSolid=false)
        {
            // Six crossing blocks form twelve flat faces with no collision gaps.
            const double Face=2.*Radius*FMath::Tan(PI/12.);
            Center.Z=(Bottom+Top)*.5;
            for (int32 FaceIndex=0; FaceIndex<6; ++FaceIndex)
                Block(Finish,Center,{2.*Radius,Face,Top-Bottom},bSolid,FRotator(0,FaceIndex*30.,0),bSolid);
        };
        for (const OrcenStairs::FFlight& Flight : OrcenStairs::Flights())
        {
            const double Half=Flight.Width*.5;
            const EFinish Runner=Flight.bSpiral ? Emerald : Azure;
            const auto& First=Flight.Steps[0];
            const auto& Last=Flight.Steps.Last();
            const FVector GroundStart(First.Start.X,First.Start.Y,0.);
            const FVector Entrance(Flight.Foot.X,Flight.Foot.Y,0.);
            const FVector DeckEnd(Flight.Top.X,Flight.Top.Y,DeckZ);
            RunnerStrip(Runner,Entrance,GroundStart);
            RunnerStrip(Runner,Last.End,DeckEnd);

            if (Flight.bSpiral)
            {
                const double Radius=FVector::Dist2D(First.Start,Flight.Center);
                const double Inner=Radius-Half, Outer=Radius+Half;
                const double PierTop=DeckZ+RailHeight;
                PierCourse(Flight.Center,Slate,Inner+2.,0.,PierTop,true);
                PierCourse(Flight.Center,Limestone,Inner+8.,0.,13.);
                PierCourse(Flight.Center,Limestone,Inner+5.,25.,45.);
                for (double Z=62.; Z<PierTop-48.; Z+=52.)
                {
                    PierCourse(Flight.Center,Granite,Inner+2.4,Z,Z+47.);
                    PierCourse(Flight.Center,Iron,Inner+3.,Z+47.,Z+50.);
                }
                PierCourse(Flight.Center,Brass,Inner+5.,PierTop-40.,PierTop-32.);
                PierCourse(Flight.Center,Limestone,Inner+11.,PierTop-31.,PierTop-8.);
                PierCourse(Flight.Center,Slate,Inner+7.,PierTop-8.,PierTop+CopingReveal);
                Lamp(Flight.Center+FVector(0,0,PierTop+41.));

                for (const auto& Step : Flight.Steps)
                {
                    const double Z=Step.Start.Z;
                    if (Step.bLanding)
                    {
                        const FVector Along=(Step.End-Step.Start).GetSafeNormal();
                        const FVector Out=FVector::CrossProduct(FVector::UpVector,Along);
                        const FVector Start=Step.Start-Along*12., End=Step.End+Along;
                        Course(Granite,Start,End,Flight.Width,0.,Z,true);
                        Course(Limestone,Start,End,Flight.Width,Z-6.,Z+.3);
                        RunnerStrip(Runner,Start,End);
                        for (double Side : {-1.,1.})
                            StepGuard(Start+Out*Half*Side,End+Out*Half*Side,Out*Side,RailHeight);
                        continue;
                    }
                    const FVector Begin=(Step.Start-Flight.Center).GetSafeNormal2D();
                    const FVector Finish=(Step.End-Flight.Center).GetSafeNormal2D();
                    const FVector Radial=(Begin+Finish).GetSafeNormal2D();
                    const double Cos=FVector::DotProduct(Begin,Radial);
                    const double Tan=FMath::Sqrt(FMath::Max(0.,1.-FMath::Square(Cos)))/Cos;
                    const FRotator Facing(0.,Radial.Rotation().Yaw+90.,0.);
                    auto Wedge = [&](EFinish Material, double Near, double Far, double Bottom, double Top,
                        int32 Bands, bool bSolid=false)
                    {
                        // Taper the plan into short stone bands to follow the two radial nosings.
                        // A slight overlap closes the joints between treads and the adjoining bands.
                        for (int32 Band=0; Band<Bands; ++Band)
                        {
                            const double A=FMath::Lerp(Near,Far,double(Band)/Bands)*Cos;
                            const double B=FMath::Lerp(Near,Far,double(Band+1)/Bands)*Cos;
                            const FVector Center=Flight.Center+Radial*((A+B)*.5)+FVector(0,0,(Top+Bottom)*.5);
                            Block(Material,Center,{2.*B*Tan+.5,B-A+.15,Top-Bottom},bSolid,Facing,bSolid);
                        }
                    };
                    Wedge(Granite,Inner-2.,Outer,0.,Z,7,true);
                    Wedge(Limestone,Inner,Outer,Z-7.,Z+.3,9);
                    Wedge(Runner,Radius-RunnerWidth*.5,Radius+RunnerWidth*.5,Z+.4,Z+1.4,7);
                    for (double Side : {-1.,1.})
                    {
                        const double Strip=Radius+(RunnerWidth*.5-6.)*Side;
                        Wedge(Brass,Strip-1.5,Strip+1.5,Z+1.4,Z+2.,1);
                    }
                    const double Lip = Z+(Z<DeckZ ? StairRailHeight : RailHeight);
                    const FVector RailCenter = Flight.Center+Radial*((Outer+GuardWidth*.5)*Cos)+FVector(0,0,Lip*.5);
                    StepRails->AddInstance(FTransform(Facing,RailCenter,
                        FVector(2.*(Outer+GuardWidth)*Cos*Tan+.5,GuardWidth*Cos+.15,Lip)/100.));
                    Wedge(Limestone,Outer-2.,Outer+GuardWidth+3.,Lip-17.,Lip-3.,1);
                    Wedge(Brass,Outer-1.,Outer+GuardWidth+2.,Lip-3.,Lip+CopingReveal,1);
                    Wedge(Iron,Outer+GuardWidth,Outer+GuardWidth+1.,Z-21.,Z-16.,1);
                    const FVector Nosing=Flight.Center+Begin*Radius+
                        FVector::CrossProduct(FVector::UpVector,Begin)*4.+FVector(0,0,Z+1.8);
                    Block(Brass,Nosing,{5,RunnerWidth,1.},false,FRotator(0,Begin.Rotation().Yaw+90.,0));
                }
                const FVector Radial=(First.Start-Flight.Center).GetSafeNormal2D();
                Lamp(Flight.Center+Radial*(Outer+GuardWidth*.5)+FVector(0,0,First.Start.Z+StairRailHeight+37.));
                continue;
            }

            for (int32 Index=0; Index<Flight.Steps.Num(); ++Index)
            {
                const auto& Step=Flight.Steps[Index];
                const double Z=Step.Start.Z;
                const FVector Along=(Step.End-Step.Start).GetSafeNormal();
                const FVector Out=FVector::CrossProduct(FVector::UpVector,Along);
                if (Step.bLanding && Flight.Steps.IsValidIndex(Index+1) && Flight.Steps[Index+1].bLanding)
                {
                    // A full square keeps both sides of the turn open up to the inside corner.
                    const auto& Exit=Flight.Steps[++Index];
                    const FVector Away=(Exit.End-Exit.Start).GetSafeNormal();
                    const FVector Corner=Step.End;
                    Course(Granite,Corner-Along*Half,Corner+Along*Half,Flight.Width,0.,Z,true);
                    Course(Limestone,Corner-Along*Half,Corner+Along*Half,Flight.Width,Z-8.,Z+.3);
                    RunnerStrip(Runner,Step.Start,Corner);
                    RunnerStrip(Runner,Corner,Exit.End);
                    const FVector Outside=Corner+(Along-Away)*Half;
                    const FVector ExitEdge=Outside+Away*Flight.Width;
                    const FVector RiseStart=ExitEdge-Away*Tread;
                    StepGuard(Outside-Along*Flight.Width,Outside+Along*GuardWidth,-Away,RailHeight);
                    StepGuard(Outside-Away*GuardWidth,RiseStart,Along,RailHeight);
                    StepGuard(RiseStart,ExitEdge,Along,StairRailHeight);
                    Block(Runner,Corner+FVector(0,0,2.),{124,124,1.});
                    Block(Brass,Corner+FVector(0,0,3.),{67,67,1.},false,FRotator(0,45,0));
                    Block(Iron,Corner+FVector(0,0,4.),{53,53,1.},false,FRotator(0,45,0));
                    Block(Brass,Corner+FVector(0,0,5.),{44,5,1.});
                    Block(Brass,Corner+FVector(0,0,5.),{5,44,1.});
                    const FVector Post=Outside+(Along-Away)*GuardWidth*.5;
                    Block(Limestone,Post+FVector(0,0,RailHeight-8.),{28,28,24.});
                    Lamp(Post+FVector(0,0,RailHeight+37.));
                    continue;
                }
                const FVector End=Step.End+(Index==Flight.Steps.Num()-1 ? Along : FVector::ZeroVector);
                Course(Granite,Step.Start,End,Flight.Width,0.,Z,true);
                Course(Limestone,Step.Start,End,Flight.Width,Z-7.,Z+.3);
                RunnerStrip(Runner,Step.Start,End);
                if (!Step.bLanding)
                {
                    Block(Runner,Step.Start+FVector(0,0,-9.),{2,RunnerWidth,18.},false,Along.Rotation());
                    Block(Brass,Step.Start+Along*4.+FVector(0,0,1.8),{5,RunnerWidth,1.},false,Along.Rotation());
                }
                const bool bHasNext=Flight.Steps.IsValidIndex(Index+1);
                const bool bRises=bHasNext && Flight.Steps[Index+1].Start.Z>Z;
                FVector Turn=FVector::ZeroVector;
                if (bHasNext && Flight.Steps[Index+1].bLanding && Flight.Steps.IsValidIndex(Index+2) &&
                    Flight.Steps[Index+2].bLanding)
                    Turn=Flight.Steps[Index+2].End-Flight.Steps[Index+2].Start;
                for (double Side : {-1.,1.})
                {
                    const FVector Edge=Out*(Half*Side);
                    // The short inside edge can see across the elbow to the
                    // next flight, even though the landing itself is level.
                    const bool bInsideTurn=FVector::DotProduct(Out*Side,Turn)>0.;
                    StepGuard(Step.Start+Edge,End+Edge,Out*Side,bRises || bInsideTurn ? StairRailHeight : RailHeight);
                    const FVector Face=Out*((Half+GuardWidth+1.)*Side);
                    Course(Iron,Step.Start+Face,End+Face,2.,Z+9.,Z+16.);
                }
            }
        }
        // A narrow physical stop behind the rungs blocks actors. It leaves
        // the camera free to orbit near the gate without hitting each rung.
        auto* Ladder=NewObject<UBoxComponent>(Abbey);
        Ladder->SetupAttachment(Root);
        Ladder->SetBoxExtent({10.,52.5,DeckZ*.5});
        Ladder->SetRelativeLocation({LadderFace-10.,LadderY,DeckZ*.5});
        Ladder->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Ladder->SetCollisionResponseToAllChannels(ECR_Ignore);
        Ladder->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
        Ladder->SetCollisionResponseToChannel(ECC_PhysicsBody,ECR_Block);
        Ladder->SetCanEverAffectNavigation(false);
        Ladder->RegisterComponent();
        for (double Side : {-1.,1.})
        {
            const double Y=LadderY+Side*47.;
            Block(Iron,{LadderFace-9.,Y,DeckZ*.5},{16,12,DeckZ});
            Block(Brass,{LadderFace-1.,Y,DeckZ*.5},{3,7,DeckZ});
            Block(Brass,{-InnerX-10.,LadderY+Side*62.,DeckZ+47.},{10,10,94});
            Block(Amber,{-InnerX-10.,LadderY+Side*62.,DeckZ+99.},{12,12,14});
            Block(Brass,{-InnerX-12.,LadderY+Side*62.,DeckZ+93.},{22,10,10});
            Block(Amber,{LadderFace-1.,Y,66.},{4,8,46});
        }
        for (double Z=RungSpacing; Z<=DeckZ; Z+=RungSpacing)
            Block(Brass,{LadderFace-4.,LadderY,Z},{8,95,7});
        Lamp({-2025.,LadderY-116.,DeckZ-99.});
        Block(Iron,{-2025.,LadderY-116.,DeckZ-46.},{10,10,45});
        Block(Iron,{-InnerX-83.,LadderY,DeckZ+.5},{160,110,1.});
        for (double Z : {1.5,DeckZ+1.5})
            for (double Slope : {-1.,1.})
                Block(Brass,{Z<DeckZ ? LadderFace+76. : -InnerX-75.,LadderY+Slope*19,Z},
                    {8,52,1.},false,FRotator(0,Z<DeckZ ? -38.*Slope : 38.*Slope,0));
    }

    AddChapelCrest();
    AddLighting();
}
