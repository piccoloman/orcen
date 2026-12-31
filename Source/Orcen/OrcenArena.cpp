#include "OrcenArena.h"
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
    enum EFinish { Slate, Granite, Limestone, Iron, Claret, Brass, Amber, Azure, FinishCount };
    const FLinearColor Palette[] = {
        { .080f, .095f, .115f }, { .155f, .175f, .19f }, { .30f, .29f, .26f },
        { .027f, .025f, .03f }, { .32f, .018f, .018f }, { .63f, .36f, .10f }, { 4.f, 1.25f, .20f },
        { .022f, .095f, .17f }
    };
}

void BuildOrcenCourtyard(UWorld& World)
{
    AActor* Abbey = World.SpawnActor<AActor>();
    USceneComponent* Root = NewObject<USceneComponent>(Abbey);
    Abbey->SetRootComponent(Root);
    Root->RegisterComponent();

    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    UMaterialInterface* Stone = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    if (!ensure(Cube && Stone)) return;

    // Collision is limited to walls, floor and cover. Paving seams never catch a rolling player.
    UInstancedStaticMeshComponent* Groups[FinishCount][2] = {};
    auto Block = [&](EFinish Finish, FVector Center, FVector Size, bool Solid = false,
                     FRotator Rotation = FRotator::ZeroRotator)
    {
        UInstancedStaticMeshComponent*& Group = Groups[Finish][Solid];
        if (!Group)
        {
            Group = NewObject<UInstancedStaticMeshComponent>(Abbey);
            Group->SetupAttachment(Root);
            Group->SetStaticMesh(Cube);
            Group->SetCollisionProfileName(Solid ? TEXT("BlockAll") : TEXT("NoCollision"));
            Group->SetCanEverAffectNavigation(false);
            UMaterialInstanceDynamic* Surface = UMaterialInstanceDynamic::Create(Stone, Group);
            Surface->SetVectorParameterValue(TEXT("Color"), Palette[Finish]);
            Group->SetMaterial(0, Surface);
            Group->RegisterComponent();
        }
        Group->AddInstance(FTransform(Rotation, Center, Size / 100.));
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

    auto Tomb = [&](FVector At)
    {
        // The cap sits between crouched and standing sight lines. Trim stays inside its footprint.
        Block(Slate, At + FVector(0,0,10), {360,150,20}, true);
        Block(Limestone, At + FVector(0,0,24), {350,142,8});
        Block(Granite, At + FVector(0,0,65), {336,128,90}, true);
        Block(Iron, At + FVector(0,0,106), {348,140,9});
        Block(Limestone, At + FVector(0,0,117.5), {360,150,15}, true);
        Block(Slate, At + FVector(0,0,125), {312,112,1});
        Block(Brass, At + FVector(0,0,126), {220,8,1});
        Block(Brass, At + FVector(-57,0,126), {9,80,1});
        for (double D : {-1.,1.})
        {
            Block(Iron, At + FVector(D*170,0,66), {7,99,54});
            Block(Brass, At + FVector(D*175,0,65), {5,26,26}, false, FRotator(0,0,45));
            for (int32 I = -2; I <= 2; ++I)
            {
                const double X = I*63.;
                Block(Slate, At + FVector(X,D*65,66), {48,6,58});
                Block(Limestone, At + FVector(X,D*69,69), {24,6,24}, false, FRotator(45,0,0));
                Block(Brass, At + FVector(X,D*72,69), {12,4,12}, false, FRotator(45,0,0));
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

    // A stone prayer desk. The pale slab ends at 125 cm, matching the
    // tombs. The hanging cloth and the brass book clasps are flush trim.
    auto Desk = [&](FVector At)
    {
        Block(Slate, At + FVector(0,0,9), {240,96,18}, true);
        Block(Granite, At + FVector(0,0,63), {216,74,90}, true);
        Block(Iron, At + FVector(0,0,105), {230,84,8});
        Block(Limestone, At + FVector(0,0,116.5), {240,96,17}, true);
        Block(Claret, At + FVector(0,0,125), {72,96,2});
        for (double D : {-1.,1.})
        {
            Block(Claret, At + FVector(0,D*44,78), {72,8,90});
            Block(Brass, At + FVector(0,D*48,42), {72,2,4});
            Block(Brass, At + FVector(0,D*48,80), {5,2,52});
            Block(Brass, At + FVector(0,D*48,90), {31,2,5});
            Block(Iron, At + FVector(D*14,0,126), {26,40,2});
            Block(Brass, At + FVector(D*23,0,127), {3,40,2});
            for (double Side : {-1.,1.})
            {
                Block(Limestone, At + FVector(Side*96,D*40,62), {17,8,86});
                Block(Slate, At + FVector(Side*65,D*38,64), {32,6,52});
            }
        }
    };

    // Baptismal fonts have a wide stone lip, a narrower carved stem
    // and a dark, shallow basin.
    auto Font = [&](FVector At)
    {
        Block(Slate, At + FVector(0,0,10), {150,150,20}, true);
        Block(Limestone, At + FVector(0,0,28), {120,120,16}, true);
        Block(Granite, At + FVector(0,0,60), {88,88,48}, true);
        Block(Slate, At + FVector(0,0,90), {122,122,12}, true);
        Block(Limestone, At + FVector(0,0,107), {152,152,22}, true);
        Block(Iron, At + FVector(0,0,121.5), {152,152,7}, true);
        Block(Slate, At + FVector(0,0,125), {102,102,2});
        for (double D : {-1.,1.})
        {
            Block(Limestone, At + FVector(0,D*68,123), {152,16,10});
            Block(Limestone, At + FVector(D*68,0,123), {16,120,10});
            Block(Brass, At + FVector(D*55,0,125), {3,112,2});
            Block(Brass, At + FVector(0,D*55,125), {112,3,2});
        }
    };

    // Both faces of the shrines have a pointed niche and a gilded sun.
    // Quarter-turn the whole assembly to face the central side passage.
    auto Shrine = [&](FVector At, bool Across = false)
    {
        const FRotator Facing(0, Across ? 90. : 0., 0);
        auto Part = [&](EFinish Finish, FVector Offset, FVector Size, bool Solid = false, double Roll = 0.)
        {
            Block(Finish, At + Facing.RotateVector(Offset), Size, Solid, FRotator(0,Facing.Yaw,Roll));
        };
        Part(Slate, {0,0,14}, {140,180,28}, true);
        Part(Limestone, {0,0,33}, {132,172,10}, true);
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
    FRandomStream Wear(118);
    for (int I = -12; I < 12; ++I)
        for (int J = -11; J < 11; ++J)
        {
            const bool Aisle = J == -1 || J == 0;
            Block(Aisle ? Limestone : (Wear.FRand() < .75f ? Granite : Slate),
                  {I*200.+100., J*155.+77.5, -1.5}, {197,152,4});
        }

    for (double Sign : {-1., 1.})
    {
        Block(Brass, {0,Sign*160,1}, {4800,5,1});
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
    // Leave a clear circuit behind the corner desks. The lanterns sit
    // diagonally between these and the old tombs for two-way escapes.
    for (double End : {-1.,1.})
        for (double Side : {-1.,1.})
        {
            Desk({End*1740,Side*1240,0});
            Reliquary({End*1600,Side*875,0});
        }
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
        auto Deck = [&](double X, double Y, double Width, double Length)
        {
            Block(Granite, {X,Y,DeckZ-DeckDepth*.5}, {Width,Length,DeckDepth}, true);
        };
        // One continuous parapet collider per stretch. The gilt coping,
        // carved diamonds and panel joints cannot catch a vault or a blade.
        auto Rail = [&](FVector Start, FVector Along, FVector Out, double Length)
        {
            auto Piece = [&](EFinish Finish, double U, double V, double Z,
                double Width, double Depth, double H, bool Solid=false)
            {
                Block(Finish, Start+Along*U+Out*V+FVector(0,0,Z),
                    Along.GetAbs()*Width+Out.GetAbs()*Depth+FVector(0,0,H),Solid);
            };
            Piece(Slate,Length*.5,12.,57.5,Length,RailWidth,RailHeight,true);
            Piece(Iron,Length*.5,12.,13.,Length,28.,26.);
            Piece(Limestone,Length*.5,12.,104.,Length,30.,16.);
            Piece(Brass,Length*.5,12.,113.,Length,27.,5.);
            Piece(Limestone,Length*.5,12.,-25.,Length,30.,14.);
            const int32 Bays=FMath::Max(1,FMath::RoundToInt(Length/170.));
            const double Step=Length/Bays;
            for (int32 I=0; I<Bays; ++I)
            {
                const double U=Step*(I+.5);
                Piece(Granite,U,12.,60.,Step-18.,26.,62.);
                Piece(Iron,U,12.,60.,Step-32.,27.,48.);
                const FRotator Diamond(0,Out.Rotation().Yaw,45.);
                Block(Brass,Start+Along*U+Out*12.+FVector(0,0,60),{29,31,31},false,Diamond);
                Block(Slate,Start+Along*U+Out*12.+FVector(0,0,60),{30,21,21},false,Diamond);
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
                const double First=FMath::Max(A,-InnerX-RailWidth);
                const double Last=FMath::Min(B,InnerX+RailWidth);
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
            // The outside of the stairwell is a gallery wall. A lower
            // stepped parapet allows the player to see the stairs from below.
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
                Block(Slate,{U,Side*1437.5,(Z+90.)*.5},{Tread,15,Z+90.},true);
                Block(Limestone,{U,Side*1437.5,Z+82.},{Tread,19,14.});
                Block(Brass,{U,Side*1437.5,Z+90.},{Tread,18,3.});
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

    Block(Brass, {2290,0,1130}, {24,24,303});
    Block(Brass, {2290,0,1186}, {24,174,24});
    for (int I = 0; I < 16; ++I)
    {
        const double Angle = I*22.5;
        const double Radians = FMath::DegreesToRadians(Angle);
        Block(Limestone, {2320,197.*FMath::Cos(Radians),1130+197.*FMath::Sin(Radians)},
              {51,85,22}, false, FRotator(0,0,-Angle));
    }

    auto Sun = [&](FRotator Rotation, FLinearColor Tint, float Intensity, bool Shadows)
    {
        UDirectionalLightComponent* Light = NewObject<UDirectionalLightComponent>(Abbey);
        Light->SetupAttachment(Root);
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetRelativeRotation(Rotation);
        Light->SetLightColor(Tint);
        Light->SetIntensity(Intensity);
        Light->SetCastShadows(Shadows);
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
}
