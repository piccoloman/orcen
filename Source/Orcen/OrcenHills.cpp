#include "OrcenHills.h"
#include "OrcenHillTerrainComponent.h"

#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Hash/xxhash.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/StringBuilder.h"

namespace
{
    constexpr int32 ExtentX = 2400, ExtentY = 1700, Spacing = 20;
    constexpr int32 Columns = 2*ExtentX/Spacing+1, Rows = 2*ExtentY/Spacing+1;

    struct FHill
    {
        double X, Y, Peak, West, East, HalfWidth, Plateau;
        bool bRidge = false;
    };

    constexpr FHill Hills[] = {
        {-1000.,   0.,125.,600.,600.,520., 0.},
        {  720.,-760.,220.,590.,660.,620., 0.,true},
        {  760., 760.,315.,720.,720.,765.,.13}
    };

    double Profile(double X, double Y)
    {
        double Height = 0.;
        for (const FHill& Hill : Hills)
        {
            const double DX = X-Hill.X, DY = Y-Hill.Y;
            const double Run = DX<0. ? Hill.West : Hill.East;
            if (FMath::Abs(DX)>=Run || FMath::Abs(DY)>=Hill.HalfWidth) continue;
            const double Along = FMath::Abs(DX)/Run;
            // Stretch the ridge crest east-west within its existing shoulders.
            const double Radius = FMath::Sqrt(FMath::Square(Along)*(Hill.bRidge ? Along : 1.)+
                FMath::Square(DY/Hill.HalfWidth));
            Height = FMath::Max(Height,Hill.Peak*(1.-FMath::SmoothStep(Hill.Plateau,1.,Radius)));
        }
        return Height;
    }

    int32 Index(int32 X, int32 Y) { return Y*Columns+X; }

    const TArray<float>& Samples()
    {
        static const TArray<float> Heights = []()
        {
            TArray<float> Out;
            Out.SetNumUninitialized(Columns*Rows);
            for (int32 Y=0; Y<Rows; ++Y)
                for (int32 X=0; X<Columns; ++X)
                    Out[Index(X,Y)] = Profile(X*Spacing-ExtentX,Y*Spacing-ExtentY);
            return Out;
        }();
        return Heights;
    }

    FLinearColor GroundColor(FVector Point, FVector Normal)
    {
        const FVector2D At(Point.X,Point.Y);
        const float Pattern = .55f+.42f*FMath::PerlinNoise2D(At*.0045)+.15f*FMath::PerlinNoise2D(At*.017);
        const float Mottle = FMath::Clamp(Pattern,0.f,1.f);
        const FLinearColor Moss(.033f,.067f,.039f), Grass(.064f,.103f,.047f);
        const FLinearColor Earth(.090f,.066f,.045f), Stone(.117f,.103f,.082f);
        const float Slope = FMath::SmoothStep(.06f,.23f,float(1.-Normal.Z));
        const float High = FMath::SmoothStep(175.f,310.f,float(Point.Z));
        const double TrailY = 46.*FMath::Sin(Point.X*.003);
        const float Wear = 1.f-FMath::SmoothStep(32.f,160.f,float(FMath::Abs(Point.Y-TrailY)));
        const float Bare = FMath::Max(Slope*.74f,Wear*.54f);
        return FMath::Lerp(FMath::Lerp(Moss,Grass,Mottle),FMath::Lerp(Earth,Stone,High),Bare);
    }
}

void UOrcenHillTerrainComponent::SetCollisionSource(TConstArrayView<FVector> Vertices,
    TConstArrayView<int32> Triangles)
{
    // Body setup IDs cover simple geometry and flags. Complex terrain needs
    // its own key so changed triangles cannot reuse a prior Chaos cook.
    FXxHash128Builder Hash;
    const int32 VertexCount = Vertices.Num();
    Hash.Update(&VertexCount,sizeof(VertexCount));
    Hash.Update(Vertices.GetData(),Vertices.Num()*sizeof(FVector));
    Hash.Update(Triangles.GetData(),Triangles.Num()*sizeof(int32));
    TStringBuilder<64> Key;
    Key << TEXT("OrcenHills_") << Hash.Finalize();
    CollisionMeshId = Key.ToString();
}

bool OrcenHills::Enabled()
{
    static const bool bEnabled = FParse::Param(FCommandLine::Get(),TEXT("OrcenHills")) ||
        FParse::Param(FCommandLine::Get(),TEXT("OrcenHillsTest"));
    return bEnabled;
}

double OrcenHills::Height(FVector Point)
{
    if (!Enabled() || Point.ContainsNaN() || FMath::Abs(Point.X)>=ExtentX || FMath::Abs(Point.Y)>=ExtentY) return 0.;
    const double U = (Point.X+ExtentX)/Spacing;
    const double V = (Point.Y+ExtentY)/Spacing;
    const int32 X = FMath::Min(FMath::FloorToInt(U),Columns-2);
    const int32 Y = FMath::Min(FMath::FloorToInt(V),Rows-2);
    const double A = U-X, B = V-Y;
    const auto& Z = Samples();
    const double LowerLeft=Z[Index(X,Y)], LowerRight=Z[Index(X+1,Y)];
    const double UpperLeft=Z[Index(X,Y+1)], UpperRight=Z[Index(X+1,Y+1)];
    // Interpolate the same two triangles the renderer and Chaos use.
    if (A+B<=1.) return LowerLeft+A*(LowerRight-LowerLeft)+B*(UpperLeft-LowerLeft);
    return UpperRight+(1.-A)*(UpperLeft-UpperRight)+(1.-B)*(LowerRight-UpperRight);
}

void OrcenHills::Build(UWorld& World)
{
    if (!Enabled()) return;
    auto* Grounds = World.SpawnActor<AActor>();
    if (!Grounds) return;
    auto* Terrain = NewObject<UOrcenHillTerrainComponent>(Grounds,TEXT("HillTerrain"));
    Grounds->SetRootComponent(Terrain);
    Terrain->SetMobility(EComponentMobility::Static);
    Terrain->SetCollisionProfileName(TEXT("BlockAll"));
    Terrain->ComponentTags.Add(TEXT("OrcenHillTerrain"));
    Terrain->SetCanEverAffectNavigation(false);
    Terrain->bUseComplexAsSimpleCollision = true;
    // The game starts placement and floor queries as soon as Build returns.
    Terrain->bUseAsyncCooking = false;

    TArray<FVector> Vertices, DisplayVertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FLinearColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Triangles, CollisionTriangles;
    const auto& Z = Samples();
    Vertices.Reserve(Z.Num());
    DisplayVertices.Reserve(Z.Num());
    Normals.Reserve(Z.Num());
    UVs.Reserve(Z.Num());
    Colors.Reserve(Z.Num());
    Tangents.Reserve(Z.Num());
    for (int32 Y=0; Y<Rows; ++Y)
        for (int32 X=0; X<Columns; ++X)
        {
            const FVector Point(X*Spacing-ExtentX,Y*Spacing-ExtentY,Z[Index(X,Y)]);
            const double DX = (Z[Index(FMath::Min(X+1,Columns-1),Y)]-Z[Index(FMath::Max(X-1,0),Y)])/(2.*Spacing);
            const double DY = (Z[Index(X,FMath::Min(Y+1,Rows-1))]-Z[Index(X,FMath::Max(Y-1,0))])/(2.*Spacing);
            const FVector Normal = FVector(-DX,-DY,1.).GetSafeNormal();
            Vertices.Add(Point);
            // Lift only the visible skirt away from the coincident slab.
            // The collidable surface and height query keep their exact Z.
            DisplayVertices.Add(Point+FVector(0,0,.65*(1.-FMath::SmoothStep(0.,12.,Point.Z))));
            Normals.Add(Normal);
            UVs.Emplace(Point.X/120.,Point.Y/120.);
            Colors.Add(GroundColor(Point,Normal));
            Tangents.Emplace(FVector(1.,0.,DX).GetSafeNormal(),false);
        }

    const auto AddTriangle = [&](int32 A, int32 B, int32 C)
    {
        Triangles.Add(A);
        Triangles.Add(B);
        Triangles.Add(C);
        // Entirely flat triangles already have support from the courtyard floor.
        if (Z[A]<=0.f && Z[B]<=0.f && Z[C]<=0.f) return;
        CollisionTriangles.Add(A);
        CollisionTriangles.Add(B);
        CollisionTriangles.Add(C);
    };
    for (int32 Y=0; Y<Rows-1; ++Y)
        for (int32 X=0; X<Columns-1; ++X)
        {
            const int32 A = Index(X,Y), B = A+1, C = A+Columns, D = C+1;
            AddTriangle(A,C,B);
            AddTriangle(B,C,D);
        }

    auto* Material = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/EngineDebugMaterials/VertexColorMaterial.VertexColorMaterial"));
    if (Material) Terrain->SetMaterial(0,Material);
    Terrain->SetCollisionSource(Vertices,CollisionTriangles);
    Terrain->CreateMeshSection_LinearColor(0,DisplayVertices,Triangles,Normals,UVs,Colors,Tangents,false,false);
    Terrain->CreateMeshSection_LinearColor(1,Vertices,CollisionTriangles,{},{},{},{},true,false);
    Terrain->SetMeshSectionVisible(1,false);
    Terrain->RegisterComponent();
}
