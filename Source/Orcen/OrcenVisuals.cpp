#include "OrcenVisuals.h"

#include "OrcenFighter.h"
#include "OrcenArena.h"
#include "OrcenGameMode.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesContainer.h"
#include "BonePose.h"
#include "TwoBoneIK.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

UOrcenVisuals::UOrcenVisuals()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

void UOrcenVisuals::BeginPlay()
{
    Super::BeginPlay();
    AOrcenFighter* Fighter = CastChecked<AOrcenFighter>(GetOwner());
    USkeletalMesh* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    if (!ensure(Manny)) return;

    Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle"));
    FallLoop = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Fall_Loop.MM_Fall_Loop"));
    Land = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jump/MM_Land.MM_Land"));
    SneakIdle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Resistance/Crouch_Idle.Crouch_Idle"));
    for (const TCHAR* Direction : { TEXT("Fwd"), TEXT("Bwd"), TEXT("Left"), TEXT("Right") })
    {
        const auto LoadClip = [Direction](const TCHAR* Prefix)
        {
            const FString Path = FString(Prefix) + Direction;
            return LoadObject<UAnimSequence>(nullptr, *(Path + TEXT(".") + FPaths::GetCleanFilename(Path)));
        };
        Walk.Add(LoadClip(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_")));
        Jog.Add(LoadClip(TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Jog/MF_Unarmed_Jog_")));
        SneakWalk.Add(LoadClip(TEXT("/Game/Characters/Resistance/Crouch_Walk_")));
    }
    Death = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Death/MM_Death_Front_01.MM_Death_Front_01"));
    Body = NewObject<UPoseableMeshComponent>(Fighter, TEXT("CharacterBody"));
    Body->SetupAttachment(Fighter->GetRootComponent());
    Body->SetSkinnedAssetAndUpdate(Manny);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Body->SetCanEverAffectNavigation(false);
    Body->SetRelativeLocationAndRotation(FVector(0, 0, -96), FRotator(0, -90, 0));
    Body->RegisterComponent();

    Knife = NewObject<UStaticMeshComponent>(Fighter, TEXT("Knife"));
    Knife->SetupAttachment(Body, TEXT("hand_r"));
    Knife->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Props/Knife/SM_Knife/StaticMeshes/SM_Knife.SM_Knife")));
    Knife->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Knife->SetCanEverAffectNavigation(false);
    Knife->SetRelativeLocation(FVector(-7.6, 2.4, 0));
    Knife->RegisterComponent();
    Outfit(Fighter->RosterKind());
    Animate(*Fighter, 0.f);
}

void UOrcenVisuals::Outfit(int32 Kind)
{
    SetCameraProximity(1.f);
    bCameraFadePrepared = false;
    BodyFadeSlots.Reset();
    KnifeFadeSlots.Reset();
    CurrentKind = Kind;
    static const FLinearColor Plate[] = {
        {0.09f, 0.30f, 0.37f}, {0.92f, 0.74f, 0.48f}, {0.86f, 0.12f, 0.045f},
        {0.24f, 0.21f, 0.20f}, {0.32f, 0.13f, 0.53f}, {0.045f, 0.68f, 0.32f},
        {0.53f, 0.26f, 0.16f}, {0.43f, 0.68f, 0.91f}, {0.59f, 0.60f, 0.16f},
        {0.96f, 0.43f, 0.045f}
    };
    const FLinearColor Color = Plate[FMath::Clamp(Kind,0,int32(UE_ARRAY_COUNT(Plate))-1)];
    for (int32 Slot = 0; Slot < Body->GetNumMaterials(); ++Slot)
    {
        UMaterialInstanceDynamic* Paint = Body->CreateDynamicMaterialInstance(Slot, Body->GetSkinnedAsset()->GetMaterials()[Slot].MaterialInterface);
        if (Paint)
        {
            Paint->SetVectorParameterValue(TEXT("Paint Tint"), Color);
            Paint->SetVectorParameterValue(TEXT("LogoTint"), Kind == 5 ? FLinearColor(1.f,.8f,.25f) : FLinearColor::Black);
        }
    }
    const float Width = Kind == 3 ? 1.32f : Kind == 2 ? .85f : 1.f;
    Body->SetRelativeScale3D(FVector(Width, 1.f, Kind == 3 ? 1.09f : 1.f));
    Knife->SetVisibility(Kind < 4);
    Knife->SetRelativeScale3D(FVector(1, 1, Kind == 3 ? 1.4f : 1.f));
    if (Kind == 5 && !Halo) MakePriestEffects();
    if (Halo)
    {
        Halo->SetVisibility(Kind == 5);
        ShowHealing(nullptr,0.f);
    }
}

void UOrcenVisuals::PrepareCameraFade()
{
    bCameraFadePrepared = true;
    auto AddSlot = [this](UMeshComponent& Mesh, int32 Index, UMaterialInterface* Variant,
        TArray<FOrcenCameraFadeSlot>& Slots)
    {
        auto& Slot = Slots.AddDefaulted_GetRef();
        Slot.Normal = Mesh.GetMaterial(Index);
        if (!Slot.Normal || !Variant) return;
        Slot.Fade = UMaterialInstanceDynamic::Create(Variant, this);
        if (Slot.Fade) Slot.Fade->CopyMaterialUniformParameters(Slot.Normal);
    };
    for (int32 Index = 0; Index < Body->GetNumMaterials(); ++Index)
    {
        const auto* Source = Body->GetSkinnedAsset()->GetMaterials()[Index].MaterialInterface.Get();
        const FString Name = Source ? Source->GetName() + TEXT("_CameraFade") : FString();
        auto* Variant = Name.IsEmpty() ? nullptr :
            LoadObject<UMaterialInterface>(nullptr, *FString::Printf(TEXT("/Game/CameraFade/%s.%s"), *Name, *Name));
        AddSlot(*Body, Index, Variant, BodyFadeSlots);
    }
    auto* Blade = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/CameraFade/M_KnifeCameraFade.M_KnifeCameraFade"));
    for (int32 Index = 0; Index < Knife->GetNumMaterials(); ++Index)
        AddSlot(*Knife, Index, Blade, KnifeFadeSlots);
}

void UOrcenVisuals::ApplyCameraFade(UMeshComponent& Mesh, const TArray<FOrcenCameraFadeSlot>& Slots, bool bSwitchMaterials)
{
    static const FName OpacityParameter(TEXT("CameraOpacity"));
    for (int32 Index = 0; Index < Slots.Num(); ++Index)
    {
        const auto& Slot = Slots[Index];
        if (!Slot.Fade) continue;
        if (CameraOpacity < 1.f) Slot.Fade->SetScalarParameterValue(OpacityParameter, CameraOpacity);
        if (bSwitchMaterials)
        {
            UMaterialInterface* Material = CameraOpacity < 1.f ? Slot.Fade.Get() : Slot.Normal.Get();
            Mesh.SetMaterial(Index, Material);
        }
    }
    // Leave each mesh's animation visibility alone, including ladder knife
    // stowing. Hiding the render primitive cannot affect the rig or its traces.
    Mesh.SetHiddenInGame(CameraOpacity <= 0.f);
}

void UOrcenVisuals::SetCameraProximity(float Opacity)
{
    if (!Body || !Knife) return;
    const auto* Fighter = CastChecked<AOrcenFighter>(GetOwner());
    if (Fighter->RosterKind() != 0 || !Fighter->IsLocallyControlled()) Opacity = 1.f;
    Opacity = FMath::Clamp(Opacity, 0.f, 1.f);
    if (CameraOpacity == Opacity) return;
    if (Opacity < 1.f && !bCameraFadePrepared) PrepareCameraFade();
    const bool bSwitchMaterials = (CameraOpacity < 1.f) != (Opacity < 1.f);
    CameraOpacity = Opacity;
    ApplyCameraFade(*Body, BodyFadeSlots, bSwitchMaterials);
    ApplyCameraFade(*Knife, KnifeFadeSlots, bSwitchMaterials);
}

void UOrcenVisuals::MakePriestEffects()
{
    auto Attach = [&](UStaticMeshComponent* Part, UStaticMesh* Shape, UMaterialInterface* Surface, FLinearColor Color)
    {
        Part->SetupAttachment(GetOwner()->GetRootComponent());
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetStaticMesh(Shape);
        if (auto* Paint = Part->CreateDynamicMaterialInstance(0,Surface))
            Paint->SetVectorParameterValue(TEXT("Color"),Color);
        Part->RegisterComponent();
    };
    // A thin circlet and four points distinguish the priest even between casts.
    auto* Ring = NewObject<UInstancedStaticMeshComponent>(GetOwner());
    Attach(Ring,LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")),
        LoadObject<UMaterialInterface>(nullptr,TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")),
        FLinearColor(3.f,1.65f,.26f));
    Halo = Ring;
    for (int32 I=0; I<24; ++I)
    {
        const FRotator Angle(0,15.*I,0);
        Ring->AddInstance(FTransform(Angle,Angle.Vector()*18.,FVector(.016,.052,.018)));
        if (I%6 == 0)
            Ring->AddInstance(FTransform(Angle,Angle.Vector()*19.,FVector(.033,.032,.068)));
    }

    auto* Glow = LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Engine/EngineDebugMaterials/LevelColorationUnlitMaterial.LevelColorationUnlitMaterial"));
    HealBeam = NewObject<UStaticMeshComponent>(GetOwner());
    Attach(HealBeam,LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cylinder.Cylinder")),
        Glow,FLinearColor(.12f,2.4f,.94f));
    auto* Sphere = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    for (int32 I=0; I<4; ++I)
    {
        auto* Light = NewObject<UStaticMeshComponent>(GetOwner());
        Attach(Light,Sphere,Glow,FLinearColor(1.8f,8.f,4.f));
        HealLights.Add(Light);
    }
}

void UOrcenVisuals::ShowHealing(const AOrcenFighter* Patient, float Time)
{
    // Real depth-tested geometry lets walls and other fighters occlude the spell.
    HealBeam->SetVisibility(Patient != nullptr);
    for (auto& Light : HealLights) Light->SetVisibility(Patient != nullptr);
    if (!Patient) return;
    const FVector Start = Body->GetSocketLocation(TEXT("hand_r"));
    const FVector End = Patient->GetActorLocation()+FVector(0,0,32.);
    const FVector Span = End-Start;
    const FQuat Aim = FRotationMatrix::MakeFromZ(Span).ToQuat();
    HealBeam->SetWorldTransform(FTransform(Aim,(Start+End)*.5,FVector(.019,.019,Span.Size()*.01)));
    HealLights[0]->SetWorldTransform(FTransform(FQuat::Identity,Start,FVector(.15+.02*FMath::Sin(Time*5.f))));
    for (int32 I=1; I<HealLights.Num(); ++I)
    {
        const float U = FMath::Frac(Time*.8f+(I-1)/3.f);
        const double Size = .04 + .034*FMath::Sin(U*UE_PI);
        HealLights[I]->SetWorldTransform(FTransform(Aim,Start+Span*U,FVector(Size,Size,2.*Size)));
    }
}

bool UOrcenVisuals::LowPose(FVector& Chest, FVector& Head) const
{
    if (!Body || CrouchAlpha < .05f) return false;
    Chest = Body->GetSocketLocation(TEXT("spine_05"));
    // Manny's head joint is just above the neck. Offset to the skull centre.
    Head = Body->GetSocketLocation(TEXT("head")) + FVector(0,0,6.);
    return true;
}

void UOrcenVisuals::TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Dt, TickType, TickFunction);
    if (!Body) return;
    const AOrcenFighter& Fighter = *CastChecked<AOrcenFighter>(GetOwner());
    if (Fighter.RosterKind() != CurrentKind) Outfit(Fighter.RosterKind());
    const bool bLocalPlayer = CurrentKind == 0 && Fighter.IsLocallyControlled();
    if (bLocalPlayer && !bCameraFadePrepared) PrepareCameraFade();
    if (!bLocalPlayer && CameraOpacity < 1.f) SetCameraProximity(1.f);
    Animate(Fighter, Dt);
}

void UOrcenVisuals::Sample(UAnimSequence* Clip, float Time, float Weight)
{
    if (!Clip || Weight <= 0.f) return;
    FMemMark Mark(FMemStack::Get());
    FBoneContainer& Bones = Body->RequiredBones;
    FCompactPose Pose;
    Pose.SetBoneContainer(&Bones);
    FBlendedCurve Curves;
    Curves.InitFrom(Bones);
    UE::Anim::FStackAttributeContainer Attributes;
    FAnimationPoseData Data(Pose, Curves, Attributes);
    Clip->GetAnimationPose(Data, FAnimExtractContext(static_cast<double>(Time), true));
    for (const FCompactPoseBoneIndex Index : Pose.ForEachBoneIndex())
    {
        const int32 MeshIndex = Bones.MakeMeshPoseIndex(Index).GetInt();
        if (MeshIndex <= 0 || !Body->BoneSpaceTransforms.IsValidIndex(MeshIndex)) continue;
        FTransform& Bone = Body->BoneSpaceTransforms[MeshIndex];
        Bone.BlendWith(Pose[Index], Weight);
    }
}

namespace OrcenPose
{
constexpr double MannyHeadPadding = 17.;

// Manny faces +Y in mesh space. Targets use centimeters relative to the feet.
struct FRig
{
    UPoseableMeshComponent& Mesh;
    TArray<FTransform>& Local;
    const FReferenceSkeleton& Ref;

    explicit FRig(UPoseableMeshComponent& In)
        : Mesh(In), Local(In.BoneSpaceTransforms), Ref(In.GetSkinnedAsset()->GetRefSkeleton()) {}

    FTransform At(int32 Bone) const
    {
        FTransform Result = Local[Bone];
        while ((Bone = Ref.GetParentIndex(Bone)) != INDEX_NONE) Result *= Local[Bone];
        return Result;
    }

    void Bend(FName Bone, double Forward, double Twist)
    {
        const int32 Index = Mesh.GetBoneIndex(Bone);
        const FQuat Parent = At(Ref.GetParentIndex(Index)).GetRotation();
        const FQuat Turn = FRotator(0, Twist, Forward).Quaternion();
        Local[Index].SetRotation((Parent.Inverse() * Turn * Parent * Local[Index].GetRotation()).GetNormalized());
    }

    void Arm(bool Right, FVector Target, double Weight, FVector Blade = FVector::ZeroVector)
    {
        if (Weight <= 0.) return;
        const int32 Hand = Mesh.GetBoneIndex(Right ? TEXT("hand_r") : TEXT("hand_l"));
        const int32 Elbow = Ref.GetParentIndex(Hand);
        const int32 Shoulder = Ref.GetParentIndex(Elbow);
        const FTransform Parent = At(Ref.GetParentIndex(Shoulder));
        FTransform Upper = Local[Shoulder] * Parent, Lower = Local[Elbow] * Upper, End = Local[Hand] * Lower;
        const FQuat HandRelative = Local[Hand].GetRotation();
        const FVector Pole(Right ? -60 : 60, -20, 74);
        AnimationCore::SolveTwoBoneIK(Upper, Lower, End, Pole, Target, false, 1., 1.);
        End.SetRotation(Lower.GetRotation() * HandRelative);
        if (!Blade.IsNearlyZero())
        {
            const FQuat Aim = FQuat::FindBetweenNormals(End.GetRotation().GetAxisZ(), Blade.GetSafeNormal());
            End.SetRotation((Aim * End.GetRotation()).GetNormalized());
        }
        Local[Shoulder].BlendWith(Upper.GetRelativeTransform(Parent), Weight);
        Local[Elbow].BlendWith(Lower.GetRelativeTransform(Upper), Weight);
        Local[Hand].BlendWith(End.GetRelativeTransform(Lower), Weight);
    }

    void Foot(bool Right, FVector Target, double Weight, const FVector* KneePole = nullptr)
    {
        if (Weight <= 0.) return;
        const int32 FootIndex = Mesh.GetBoneIndex(Right ? TEXT("foot_r") : TEXT("foot_l"));
        const int32 Knee = Ref.GetParentIndex(FootIndex);
        const int32 Hip = Ref.GetParentIndex(Knee);
        const FTransform Parent = At(Ref.GetParentIndex(Hip));
        FTransform Upper = Local[Hip] * Parent, Lower = Local[Knee] * Upper, End = Local[FootIndex] * Lower;
        const FQuat Sole = End.GetRotation();
        const FVector Pole = KneePole ? *KneePole : FVector(Right ? -34 : 34, 85, 11);
        AnimationCore::SolveTwoBoneIK(Upper, Lower, End, Pole, Target, false, 1., 1.);
        End.SetRotation(Sole);
        Local[Hip].BlendWith(Upper.GetRelativeTransform(Parent), Weight);
        Local[Knee].BlendWith(Lower.GetRelativeTransform(Upper), Weight);
        Local[FootIndex].BlendWith(End.GetRelativeTransform(Lower), Weight);
    }

    void FitCrouch(double Alpha, const UStaticMeshComponent* ArmedKnife, double HeadPadding)
    {
        const FTransform BodyTransform = Mesh.GetComponentTransform();
        const double ScaleZ = BodyTransform.GetScale3D().Z;
        // The mesh origin hovers just above the floor. Set the silhouette's
        // limit there and account for the head above Manny's joint.
        constexpr double CrouchedHeight = OrcenCover::CrouchedClearance - 3.;
        const double Limit = FMath::Lerp(184. * ScaleZ, CrouchedHeight, Alpha);
        double Top = (At(Mesh.GetBoneIndex(TEXT("head"))).GetLocation().Z + HeadPadding) * ScaleZ;
        if (ArmedKnife && ArmedKnife->GetStaticMesh())
        {
            const FTransform Wrist = At(Mesh.GetBoneIndex(TEXT("hand_r"))) * BodyTransform;
            const FBox Bounds = ArmedKnife->GetStaticMesh()->GetBoundingBox().TransformBy(ArmedKnife->GetRelativeTransform() * Wrist);
            Top = FMath::Max(Top, Bounds.Max.Z - BodyTransform.GetLocation().Z);
        }
        if (Top <= Limit) return;

        // Retain the stride's foot contacts and knee direction while lowering
        // the torso to fit the roof or keep a moving crouch at cover height.
        const FVector LeftFoot = At(Mesh.GetBoneIndex(TEXT("foot_l"))).GetLocation();
        const FVector RightFoot = At(Mesh.GetBoneIndex(TEXT("foot_r"))).GetLocation();
        const FVector LeftKnee = At(Mesh.GetBoneIndex(TEXT("calf_l"))).GetLocation();
        const FVector RightKnee = At(Mesh.GetBoneIndex(TEXT("calf_r"))).GetLocation();
        Local[0].AddToTranslation(FVector(0, 0, (Limit - Top) / ScaleZ));
        Foot(false, LeftFoot, 1., &LeftKnee);
        Foot(true, RightFoot, 1., &RightKnee);
    }

    void Pivot(FQuat Rotation, FVector Center, double Height)
    {
        const FVector Destination(Center.X, Center.Y, Height);
        Local[0] = FTransform(Rotation, Destination - Rotation.RotateVector(Center));
    }

    void Grip()
    {
        static const FName Knuckles[] = {
            TEXT("index_01_r"), TEXT("index_02_r"), TEXT("index_03_r"),
            TEXT("middle_01_r"), TEXT("middle_02_r"), TEXT("middle_03_r"),
            TEXT("ring_01_r"), TEXT("ring_02_r"), TEXT("ring_03_r"),
            TEXT("pinky_01_r"), TEXT("pinky_02_r"), TEXT("pinky_03_r")
        };
        static constexpr double Curl[] = {-73., -82., -49.};
        for (int32 I = 0; I < UE_ARRAY_COUNT(Knuckles); ++I)
        {
            FTransform& Phalanx = Local[Mesh.GetBoneIndex(Knuckles[I])];
            FRotator Angles = Phalanx.Rotator();
            Angles.Yaw = Curl[I%3];
            Phalanx.SetRotation(Angles.Quaternion());
        }
    }
};

static double Ease(double T) { return FMath::SmoothStep(0., 1., T); }

static void ClimbPose(FRig& Rig, const AOrcenFighter& Fighter, double T, double Blend = 1.)
{
    const FVector Lip = Rig.Mesh.GetComponentTransform().InverseTransformPosition(Fighter.ClimbEdge());
    const double Load = Ease(T/.19) * Ease((.9-T)/.24);
    const double Tuck = Ease((T-.22)/.35) * Ease((.87-T)/.23);
    // Let the hips trail the collision capsule as it clears the corner.
    // All effector targets remain in mesh component space, independent of
    // this root offset. The hands can bear weight on the stationary lip.
    Rig.Local[0].SetTranslation(FMath::Lerp(Rig.Local[0].GetTranslation(), FVector(0, Tuck*8., -25.*Tuck), Blend));
    Rig.Bend(TEXT("spine_02"), (15.*Load + 12.*Tuck)*Blend, -8.*Tuck*Blend);
    Rig.Bend(TEXT("neck_01"), -11.*Load*Blend, 5.*Tuck*Blend);
    Rig.Arm(false, Lip + FVector(22., 4., 5.), Ease(T/.16) * Ease((.79-T)/.14) * Blend);
    const double Right = Ease((T-.03)/.17) * Ease((.71-T)/.16);
    const FVector Ready(-28., 17., Rig.At(Rig.Mesh.GetBoneIndex(TEXT("upperarm_r"))).GetLocation().Z - 39.);
    Rig.Arm(true, FMath::Lerp(Ready, Lip + FVector(-22, 2, 8), Right),
        FMath::Lerp(Fighter.Kind == 4 ? 0. : .75, 1., Right) * Blend,
        FMath::Lerp(FVector(-.18,1,-.2), FVector(-1.,.2,.2), Right));

    // The right knee leads, then the left leg swings in underneath the hips.
    const double Plant = Ease((T-.515)/.235);
    const double Lead = Ease((T-.18)/.23) * Ease((.95-T)/.22);
    const double Trail = Ease((T-.23)/.18) * Ease((.93-T)/.14);
    // Wait for the hips to rise before bringing the ankle over the lip.
    // This keeps the knee forward through the deepest part of the pull.
    const double Ankle = 10. + 5.*FMath::Sin(Plant*UE_DOUBLE_PI) - 24.*(1.-Plant)*Tuck;
    Rig.Foot(true, FVector(-17., FMath::Lerp(-3., 38., Plant), Ankle), Lead*Blend);
    Rig.Foot(false, FVector(14., -24.*Tuck, 10. - 50.*Tuck), Trail*Blend);
}

constexpr double LadderPullEnd = .84f;

static void LadderPose(FRig& Rig, const AOrcenFighter& Fighter, double U, double Rest, double RestingRung, double Crouch)
{
    using namespace OrcenGallery;
    // U is the ascent phase. On descent we reverse the same contacts.
    const double Pull = Ease((U-LadderUpperGrip)/(LadderPullEnd-LadderUpperGrip));
    const double Rung = FMath::Clamp((U-.1)/.74, 0., 1.) * DeckZ / RungSpacing;
    const double Hold = Ease(U/.105) * Ease((.855-U)/.145);
    const double Sway = FMath::Sin(Rung*UE_DOUBLE_PI) * Hold * (1.-Rest);
    // Brace with the left hand and both feet. Twist the torso before
    // solving rung contacts so the supporting wrist stays on its bar.
    const double Swing = Fighter.LadderAttackProgress();
    const double Impact = Fighter.LadderImpactFraction();
    const double Draw = Ease(Swing / (Impact*.55));
    const double Cut = Ease((Swing-Impact*.55)/(Impact*.45));
    const double Recover = 1.-Ease((Swing-Impact)/(1.-Impact));
    const double Weight = Draw*Recover;
    const double Strike = Weight*Cut;
    const bool Up = Fighter.LadderAttackDirection()>0;
    const auto* Victim = Fighter.LadderTakedownTarget();
    constexpr double TopGripPhase = .62;
    const double Hang = Ease((U-.55)/(TopGripPhase-.55))*(1.-Pull);
    // Bring the shoulders under the raised wrists as the body hangs.
    Rig.Local[0].SetTranslation(FVector(4.*Sway, -7.*Hold + 12.*Hang*Crouch, -9.*Hold));
    if (Victim) Rig.Local[0].AddToTranslation(FVector(0.,19.,12.)*Strike);
    Rig.Bend(TEXT("spine_02"), 11.*Hold + (Victim ? 17. : Up ? -18. : 23.)*Strike, 8.*Sway + 26.*Weight - 40.*Strike);
    Rig.Bend(TEXT("neck_01"), -20.*Hold + (Up ? -9. : 34.)*Weight, -5.*Sway);
    const FTransform Mesh = Rig.Mesh.GetComponentTransform();
    const double StrikeLift = Ease(Swing/Impact)*Recover;
    const double Duck = Crouch*(1.-Pull)*(1.-StrikeLift);
    double Drop = 0.;
    if (Duck > 0.)
    {
        // Raise the torso through windup or pull-over and lower it during
        // strike recovery. The remaining tuck determines reachable rungs.
        const FVector Crown = Rig.At(Rig.Mesh.GetBoneIndex(TEXT("head"))).GetLocation() + FVector(0,0,MannyHeadPadding);
        const double AboveLip = Mesh.TransformPosition(Crown).Z - (DeckZ - 3. - 8.*Hang);
        Drop = FMath::Max(0.,AboveLip);
        Rig.Local[0].AddToTranslation(FVector(0,0,-Drop*Duck/Mesh.GetScale3D().Z));
    }
    const double LowerRungs = Drop / RungSpacing;
    const double Phase = FMath::Max(0., Rung - LowerRungs*Duck);
    const double RestPhase = .1 + .74*FMath::Clamp(RestingRung*RungSpacing/(DeckZ+LipClearance),0.,1.);
    // A planted hand or foot stays on its world-space rung through the
    // other side's step. Each moving limb arcs out around the next rung.
    for (bool Right : {false,true})
    {
        const double Side = Right ? 1. : -1.;
        for (bool Hand : {false,true})
        {
            const double Offset = (Right==Hand ? 0. : 1.) + (Hand ? .18 : .42);
            const double From = FMath::FloorToDouble((Phase+Offset)*.5)*2. - FMath::FloorToDouble(Offset);
            const double Reach = Ease((Phase-From+(Hand ? .18 : .42)-.88)/1.12);
            const double Step = From+2.*Reach+(Hand ? 5. : 0.);
            const double Lift = FMath::Sin(Reach*UE_DOUBLE_PI);
            const FVector Contact(LadderFace+(Hand ? 6. : 20.)+Lift*14.,
                LadderY-Side*(Hand ? 28. : 16.), FMath::Clamp(Step*RungSpacing,0.,DeckZ)+(Hand ? 4. : 14.));
            // While paused, set both wrists against a reachable bar and
            // plant the toes instead of freezing the mid-step lift arc.
            const double FootOrHandRung = RestingRung + (Hand ? 5. : .3);
            const double Bar = FMath::Clamp(FMath::RoundToDouble(FootOrHandRung)*RungSpacing,0.,DeckZ);
            const double LowBar = FMath::Clamp(FMath::RoundToDouble(FootOrHandRung-LowerRungs)*RungSpacing,0.,DeckZ);
            const FVector Planted(LadderFace+(Hand ? 8. : 19.),Contact.Y,FMath::Lerp(Bar,LowBar,Duck)+(Hand ? -2. : 14.));
            FVector Moving = Contact;
            FVector Still = Planted;
            double UpperGrip = 0.;
            if (Hand)
            {
                // Finish the leading hand's reach before releasing the
                // other hand. Both stances hold the top bar before pulling over.
                constexpr double UpperApproach = .50, LeadReach = .535, LeadGrip = .58;
                const double ReachStart = Right ? .585 : LeadReach;
                const double ReachEnd = Right ? TopGripPhase : LeadGrip;
                const FVector TopBar(LadderFace+8., Contact.Y, DeckZ-2.);
                const FVector PriorBar = TopBar-FVector(0,0,RungSpacing);
                const double ReachTop = Ease((U-ReachStart)/(ReachEnd-ReachStart));
                UpperGrip = Ease((U-UpperApproach)/(LeadReach-UpperApproach))*(1.-Pull);
                Moving = FMath::Lerp(Moving,FMath::Lerp(PriorBar,TopBar,ReachTop),UpperGrip);
                if (RestPhase >= (UpperApproach+LeadReach)*.5)
                    Still = FMath::Lerp(Still,RestPhase >= (ReachStart+ReachEnd)*.5 ? TopBar : PriorBar,1.-Pull);
            }
            const FVector Target = Mesh.InverseTransformPosition(FMath::Lerp(Moving,Still,Rest));
            if (Hand)
            {
                Rig.Arm(Right, Target, Hold, Right ? FVector(-1.,-.1,.3) : FVector::ZeroVector);
                const double PalmWeight = FMath::Max(Rest,UpperGrip)*Hold;
                if (PalmWeight > 0.)
                {
                    const int32 Wrist = Rig.Mesh.GetBoneIndex(Right ? TEXT("hand_r") : TEXT("hand_l"));
                    const FQuat Parent = Rig.At(Rig.Ref.GetParentIndex(Wrist)).GetRotation();
                    const FQuat Palm = FRotationMatrix::MakeFromXY(FVector(0,-.8,-.6)*Side,FVector(0,.6,-.8)*Side).ToQuat();
                    FTransform& HandPose = Rig.Local[Wrist];
                    HandPose.SetRotation(FQuat::Slerp(HandPose.GetRotation(),Parent.Inverse()*Palm,PalmWeight));
                }
            }
            else Rig.Foot(Right, Target, Hold);
        }
    }
    // Transition from the last two rungs onto the deck with a hand brace.
    if (Pull > 0.)
    {
        const double T = .61*Pull + .39*Ease((U-LadderPullEnd)/(1.-LadderPullEnd));
        ClimbPose(Rig,Fighter,T,Pull);
    }
    if (Victim)
    {
        // Keep the left hand on the bar and reach over the lip with the
        // knife. Aim at the near thigh even for an off-centre defender.
        const FVector Aim = Mesh.InverseTransformPosition(Victim->GetActorLocation()-FVector(0.,0.,29.));
        const FVector Edge = (Aim-FVector(-25.,24.,155.)).GetSafeNormal();
        Rig.Arm(true,FMath::Lerp(FVector(-41.,9.,141.),Aim-Edge*31.,Cut),Weight,
            FMath::Lerp(FVector(-.6,.25,.8),Edge,Cut));
    }
    else if (Fighter.IsLadderAttacking())
    {
        const FVector Drawn(-51.,-9.,Up ? 114. : 165.);
        const FVector Extended(-20.,25.,Up ? 208. : 63.);
        const FVector Edge = FMath::Lerp(FVector(-1.,.2,0.),FVector(.15,.3,Up ? 1. : -1.),Cut);
        Rig.Arm(true,FMath::Lerp(Drawn,Extended,Cut),Weight,Edge);
    }
}

// Explicit key poses keep gameplay hit windows authoritative even when timings change.
static void ActionPose(FRig& Rig, const AOrcenFighter& Fighter, EOrcenAction Previous, double Crouch, bool bCompact)
{
    using E = EOrcenAction;
    const E Action = Fighter.Action;
    const double T = Fighter.ActionProgress();
    const bool Recover = Action == E::Recovery;
    const E Motion = Recover ? Previous : Action;
    const double Return = Recover ? 1. - Ease(T) : 1.;
    if (Motion == E::Roll)
    {
        const double Tuck = Ease(T*5.) * Ease((1.-T)*5.);
        Rig.Bend(TEXT("spine_02"), 29.*Tuck, 10.*Tuck);
        Rig.Bend(TEXT("neck_01"), 21.*Tuck, 0.);
        Rig.Arm(true, FVector(-27, 33, 59), Tuck, FVector(-1, 0, 0));
        Rig.Arm(false, FVector(14, 33, 66), Tuck);
        const FVector Dir = Fighter.GetActorQuat().UnrotateVector(Fighter.RollDirection).GetSafeNormal2D();
        const FVector Axis = Dir.IsNearlyZero() ? FVector(-1, 0, 0) : FVector(-Dir.X, -Dir.Y, 0);
        const FQuat Spin(Axis, 2.*UE_DOUBLE_PI*Ease(T));
        Rig.Pivot(Spin, FVector(0, -7, 48), 48.);
        return;
    }

    double Lean = 0., Twist = 0., Weight = 0.;
    FVector Hand(-31, 17, 104), Edge(-.26, 1., -.25), Support(20, 34, 128);
    if (Motion == E::Parry)
    {
        Weight = Return * (Recover ? 1. : Ease(T*3.5));
        Hand = FVector(-15, 44, 145);
        Edge = FVector(.9, .08, .8);
        Support = FVector(8, 32, 135);
        Twist = -20.;
    }
    else if (Motion == E::Stealth)
    {
        // Catch the shoulder, drive the blade in, then draw back.
        constexpr double Impact = AOrcenFighter::TakedownImpactFraction;
        const double Drive = Ease((T - (Impact-.15))/.15);
        const double DrawBack = Ease((T - (Impact+.08))/.18);
        const double Reach = Drive * (1. - DrawBack);
        Weight = Ease((T-.12)/.27) * Ease((1.-T)/.19);
        if (bCompact)
        {
            // Keep the blade alongside the hip and thrust forward below the shoulder.
            Hand = FMath::Lerp(FVector(-37, 6, 91), FVector(-12, 52, 101), Reach);
            Edge = FMath::Lerp(FVector(-.6, .85, -.22), FVector(.15, 1., .08), Reach);
            Support = FMath::Lerp(FVector(16, 65, 114), FVector(31, 17, 101), DrawBack);
            Lean = 8. + 13.*Reach;
        }
        else
        {
            Hand = FMath::Lerp(FVector(-37, 5, 104), FVector(-12, 43, 111), Reach);
            Edge = FMath::Lerp(FVector(-.6, .85, .36), FVector(.15, 1., .14), Reach);
            Support = FMath::Lerp(FVector(16, 65, 147), FVector(32, 18, 121), DrawBack);
            Lean = 12. + 11.*Reach;
        }
        Twist = FMath::Lerp(18., -18., Reach);
    }
    else if (Motion == E::Held)
    {
        Weight = Ease((T-.27)/.18);
        Hand = bCompact ? FVector(-39, 30, 91) : FVector(-38, 25, 121);
        Edge = bCompact ? FVector(-.3, .9, -.65) : FVector(-.3, 1., -.5);
        Support = bCompact ? FVector(24, 31, 113) : FVector(17, 17, 148);
        Lean = bCompact ? FMath::Lerp(-7., 22., Ease((T-.43)/.17)) : -12.;
        Twist = bCompact ? -13. : 9.;
    }
    else if (Motion == E::Counter)
    {
        Weight = Return * (Recover ? 1. : Ease(T*6.));
        const double Reach = Ease(T * 2.7);
        Hand = FMath::Lerp(FVector(-35, 0, 134), FVector(-8, 69, 127), Recover ? 1. : Reach);
        Edge = FVector(.06, 1., 0.);
        Support = FVector(41, 7, 115);
        Lean = 21.;
        Twist = -23.;
    }
    else if (Motion == E::Stagger)
    {
        Weight = Ease(T*6.) * Ease((1.-T)*2.);
        Lean = bCompact ? 16. : -27.;
        Twist = 14.;
        Hand = bCompact ? FVector(-42, -8, 99) : FVector(-55, -12, 111);
        Support = bCompact ? FVector(29, 10, 101) : FVector(40, 5, 107);
    }
    else if (Motion == E::Windup || Motion == E::Strike)
    {
        const bool Casting = Fighter.Kind == 4;
        const bool Overhead = Fighter.Kind == 3;
        const bool Reverse = Fighter.bFollowup;
        const bool Start = Motion == E::Windup;
        // Contact is the first frame of Strike. The caster follows the orb's release.
        const double Swing = Casting ? (Start ? FMath::Clamp((T-.75)*4., 0., 1.) : 1.)
                           : Start ? .5 * Ease((T-.70)/.30) : Recover ? 1. : .5 + .5 * Ease(T);
        Weight = Start && !Reverse ? Ease(T*(Casting ? 4. : 1.7)) : Return;
        Twist = (Reverse ? -1. : 1.) * FMath::Lerp(32., -37., Swing);
        if (bCompact && !Casting)
        {
            // Wind beside the hip and extend into the cut at contact. The
            // heavy drives down from his shoulder without lifting the knife.
            const FVector Draw = Overhead ? FVector(-34, -10, 117)
                : Reverse ? FVector(18, 24, 106) : FVector(-48, -9, 108);
            const FVector Cut = Overhead ? FVector(-9, 40, 90)
                : Reverse ? FVector(-44, 30, 100) : FVector(24, 30, 98);
            Hand = FMath::Lerp(Draw, Cut, Swing);
            Hand.Y += 39. * FMath::Sin(Swing * UE_DOUBLE_PI);
            Edge = FMath::Lerp(FVector(Reverse ? 1. : -1., .4, -.04),
                FVector(Overhead ? .15 : Reverse ? -1. : 1., 1., Overhead ? -.55 : -.22), Swing);
            Support = FMath::Lerp(FVector(13, 28, 108), FVector(35, -7, 96), Swing);
            Lean = FMath::Lerp(6., Overhead ? 25. : 17., Swing);
        }
        else
        {
            const FVector Draw = Casting ? FVector(-30, 35, 180) : Overhead ? FVector(-15, 1, 195)
                                 : Reverse ? FVector(19, 31, 130) : FVector(-60, -16, 151);
            const FVector Cut = Casting ? FVector(-8, 65, 146) : Overhead ? FVector(-12, 57, 90)
                                : Reverse ? FVector(-56, 27, 121) : FVector(23, 36, 112);
            Hand = FMath::Lerp(Draw, Cut, Swing);
            Hand.Y += (Casting ? 0. : 57.) * FMath::Sin(Swing*UE_DOUBLE_PI);
            Edge = FMath::Lerp(Overhead ? FVector(0,-.4,1) : FVector(Reverse ? 1 : -1,.3,.48),
                               FVector(Overhead ? 0 : Reverse ? -1 : 1,1,-.43), Swing);
            Support = FMath::Lerp(FVector(5, 41, 142), FVector(45, -10, 104), Swing);
            Lean = FMath::Lerp(-6., Overhead ? 30. : 13., Swing);
        }
    }

    Rig.Bend(TEXT("spine_02"), Lean*Weight, Twist*Weight);
    Rig.Bend(TEXT("neck_01"), -.4*Lean*Weight, -.65*Twist*Weight);
    Rig.Arm(false, Support, Weight);
    const FVector Rest(-29, 18, Rig.At(Rig.Mesh.GetBoneIndex(TEXT("upperarm_r"))).GetLocation().Z-39.);
    const FVector LowBlade(-.18, 1., bCompact ? -.18 : Crouch*.55-.2);
    const double Ready = Fighter.Kind == 4 ? 0. : .75;
    Rig.Arm(true, FMath::Lerp(Rest, Hand, Weight), FMath::Lerp(Ready, 1., Weight), FMath::Lerp(LowBlade, Edge, Weight));
}
}

void UOrcenVisuals::Animate(const AOrcenFighter& Fighter, float Dt)
{
    if (!Body->RequiredBones.IsValid() || !Idle || !Death || !SneakIdle) return;
    using E = EOrcenAction;
    const E Action = Fighter.Action;
    if (static_cast<E>(PreviousAction) == E::Held && Action != E::Held)
    {
        HeldPose = Body->BoneSpaceTransforms;
        ReleaseTime = 0.f;
    }
    if (Action != E::Recovery) PreviousAction = static_cast<uint8>(Action);
    const FVector Location = Fighter.GetActorLocation();
    // Both takedowns and advancing blows move the capsule directly. Keep the
    // legs stepping underneath the attack pose, including the last lunge.
    const bool bMeleeStep = Fighter.Kind >= 1 && Fighter.Kind <= 3 &&
        (Action == E::Windup || Action == E::Strike);
    const FVector Travel = (Action == E::Stealth || bMeleeStep || Fighter.IsApproaching()) && Dt > SMALL_NUMBER
        ? (Location - PreviousLocation) / Dt : Fighter.GetVelocity();
    PreviousLocation = Location;
    const FVector Velocity = Fighter.GetActorQuat().UnrotateVector(Travel);
    const float Speed = Velocity.Size2D();
    Distance += Speed * Dt;
    const int32 Direction = FMath::Abs(Velocity.X) >= FMath::Abs(Velocity.Y) ?
        (Velocity.X >= 0 ? 0 : 1) : (Velocity.Y < 0 ? 2 : 3);
    const float Time = Fighter.GetWorld()->GetTimeSeconds();
    WalkAlpha = FMath::FInterpTo(WalkAlpha, FMath::Clamp(Speed/85.f, 0.f, 1.f), Dt, 18.f);
    SprintAlpha = FMath::FInterpTo(SprintAlpha, Fighter.bSprinting ? 1.f : 0.f, Dt, 10.f);
    const bool bUnderLowCover = Fighter.IsUnderLowCover();
    const bool bLowTakedown = Fighter.IsLowTakedown();
    const E Motion = static_cast<E>(PreviousAction);
    // Keep a low swing compact through recovery if its lunge clears the roof.
    bLowMelee = Fighter.Kind < 4 && Fighter.bCrouchedStance &&
        (Motion == E::Windup || Motion == E::Strike) && (bUnderLowCover || bLowMelee);
    // Keep the victim below the roof as the held pose gives way to the fall.
    bLowHeld = (Action == E::Held && bLowTakedown) || (Action == E::Dead && bLowHeld);
    const bool bCompact = bUnderLowCover || bLowMelee || bLowTakedown || bLowHeld;
    const bool bCrouchLocomotion = Fighter.bCrouchedStance &&
        (Action == E::Idle || Fighter.IsApproaching());
    float Crouch = bCrouchLocomotion || bLowTakedown || bLowHeld ? 1.f : 0.f;
    if (Action == E::Stealth && !bLowTakedown)
    {
        const float T = Fighter.ActionProgress();
        Crouch = 1.f - FMath::SmoothStep(.13f, .36f, T);
        if (Fighter.bCrouchedStance) Crouch += FMath::SmoothStep(.78f, 1.f, T);
    }
    const bool bLadder = Fighter.IsOnLadder();
    const float LadderStance = bLadder && Fighter.bCrouchedStance ? 1.f : 0.f;
    LadderCrouchAlpha = bOnLadderLastTick && bLadder ?
        FMath::FInterpConstantTo(LadderCrouchAlpha,LadderStance,Dt,1.f/.16f) : LadderStance;
    bOnLadderLastTick = bLadder;
    if (bLadder && Fighter.LadderInput()==0.f)
    {
        RestingRung = (Location.Z-98.15)/OrcenGallery::RungSpacing;
        LadderRest = FMath::Min(1.f,LadderRest+Dt/.14f);
    }
    else LadderRest = bLadder ? FMath::Max(0.f,LadderRest-Dt/.12f) : 0.f;
    const float U = bLadder ? Fighter.LadderProgress() : Fighter.ActionProgress();
    const float LadderCrouch = OrcenPose::Ease(LadderCrouchAlpha);
    if (bLadder)
        Crouch = LadderCrouch*FMath::Max(1.f-FMath::SmoothStep(0.f,.10f,U),FMath::SmoothStep(.78f,.955f,U));
    CrouchAlpha = bUnderLowCover || bLowMelee || (Action == E::Dead && bLowHeld)
        ? 1.f : FMath::FInterpTo(CrouchAlpha, Crouch, Dt, 16.f);
    if (Fighter.IsUsingHideBox())
    {
        const float T = Fighter.HideBoxProgress();
        // Duck to get a hand on the rim, then unfold along the length of the box.
        CrouchAlpha = FMath::Max(CrouchAlpha,FMath::SmoothStep(0.f,.22f,T)*(1.f-FMath::SmoothStep(.33f,.62f,T)));
    }
    const bool bArmed = !Fighter.IsUsingHideBox() && Fighter.Kind < 4 && (!bLadder || Fighter.IsLadderAttacking()) &&
        (!Fighter.IsBystander() || Fighter.IsBystanderRetaliating());
    if (Action != E::Dead) Knife->SetVisibility(bArmed);
    if (Action == E::Climb)
    {
        constexpr float UpperGrip = OrcenGallery::LadderUpperGrip;
        const float T = bLadder ? FMath::Clamp((U-UpperGrip)/(1.f-UpperGrip),0.f,1.f) : U;
        const float Brace = FMath::SmoothStep(0.f, .28f, T)*FMath::SmoothStep(0.f, .25f, 1.f-T);
        const double Reach = Fighter.ClimbEdge().Z - Location.Z + 96.;
        const float Squat = FMath::Lerp(.88f, .3f, FMath::SmoothStep(65.f, 118.f, float(Reach)));
        CrouchAlpha = FMath::Max(CrouchAlpha, Brace*Squat);
    }
    if (Action == E::Roll)
    {
        const float T = Fighter.ActionProgress();
        CrouchAlpha = FMath::SmoothStep(0.f, .17f, T) * FMath::SmoothStep(0.f, .17f, 1.f-T);
    }
    // Samples are distance-driven. Ignore the root track, since the capsule owns movement.
    Body->BoneSpaceTransforms[0] = FTransform::Identity;
    Sample(Idle, FMath::Fmod(Time, Idle->GetPlayLength()), 1.f);
    const auto Step = [this, Direction](const auto& Clips, float NominalSpeed, float Alpha)
    {
        if (UAnimSequence* Clip = Clips[Direction])
            Sample(Clip, FMath::Fmod(Distance / NominalSpeed, Clip->GetPlayLength()), Alpha);
    };
    Step(Walk, 300.f, WalkAlpha);
    Step(Jog, 600.f, WalkAlpha * FMath::Clamp((Speed-240.f)/165.f, 0.f, 1.f));
    Sample(SneakIdle, FMath::Fmod(Time, SneakIdle->GetPlayLength()), CrouchAlpha);
    Step(SneakWalk, 300.f, WalkAlpha*CrouchAlpha);
    if (Fighter.IsAirborne() && Action != E::Dead)
    {
        FallTime += Dt;
        LandingTime = 1.f;
        if (FallLoop) Sample(FallLoop, FMath::Fmod(FallTime, FallLoop->GetPlayLength()),
            FMath::SmoothStep(.06f, .18f, FallTime));
    }
    else
    {
        if (FallTime > .12f) LandingTime = 0.f;
        FallTime = 0.f;
        LandingTime += Dt;
        if (Action == E::Idle && !bUnderLowCover && LandingTime < .24f)
            Sample(Land, 1.5f*LandingTime, 1.f - FMath::SmoothStep(.035f,.24f,LandingTime));
    }
    OrcenPose::FRig Rig(*Body);
    if (bArmed) Rig.Grip();
    if (Action == E::Dead)
    {
        DeathTime = FMath::Min(DeathTime + Dt, 1.f);
        Sample(Death, .18f * DeathTime, FMath::Min(DeathTime*12.f, 1.f));
        const double Fall = OrcenPose::Ease((DeathTime-.08)/.63);
        const FVector Hip = Rig.At(Body->GetBoneIndex(TEXT("pelvis"))).GetLocation();
        Rig.Pivot(FQuat(FVector::YAxisVector, Fall*UE_DOUBLE_HALF_PI), Hip, FMath::Lerp(Hip.Z, 18., Fall));
        Knife->SetVisibility(Fighter.Kind < 4 && (!Fighter.IsBystander() || Knife->IsVisible()) && Fall < .45);
    }
    else if (Fighter.IsUsingHideBox())
    {
        const double T = Fighter.HideBoxProgress();
        const double Tuck = OrcenPose::Ease((T-.12)/.21)*OrcenPose::Ease((.59-T)/.21);
        const double Turn = OrcenPose::Ease((T-.27)/.34);
        const double Settle = OrcenPose::Ease((T-.54)/.20);
        const FVector Rim = Body->GetComponentTransform().InverseTransformPosition(
            Fighter.HideBoxApproach()+Fighter.GetActorForwardVector()*52.-FVector(0,0,23.));
        Rig.Bend(TEXT("spine_02"),16.*Tuck,10.*Tuck);
        Rig.Arm(false,Rim+FVector(24.,0.,0.),Tuck);
        Rig.Arm(true,Rim-FVector(24.,0.,0.),Tuck);
        Rig.Foot(true,FVector(-18.,22.,66.),Tuck);
        Rig.Foot(false,FVector(16.,-6.,52.),Tuck);
        const FVector Hip = Rig.At(Body->GetBoneIndex(TEXT("pelvis"))).GetLocation();
        const double Lift = FMath::Lerp(Hip.Z,130.,OrcenPose::Ease((T-.19)/.20));
        Rig.Pivot(FQuat(FVector::YAxisVector,Turn*UE_DOUBLE_HALF_PI),Hip,FMath::Lerp(Lift,42.,Settle));
    }
    else if (Action == E::Climb)
    {
        if (bLadder) OrcenPose::LadderPose(Rig, Fighter, U, OrcenPose::Ease(LadderRest), RestingRung, LadderCrouch);
        else
        {
            const bool bVault = Fighter.Traversal() == EOrcenTraversal::Vault;
            OrcenPose::ClimbPose(Rig, Fighter, U);
            if (bVault)
            {
                // Push off and open the arms for balance before the fall.
                const double Push = OrcenPose::Ease((U-.67)/.30);
                Rig.Bend(TEXT("spine_02"), 14.*Push, -9.*Push);
                Rig.Arm(false, FVector(69.,23.,124.), Push);
                Rig.Arm(true, FVector(-62.,-12.,120.), Push, FVector(-1.,0.,.24));
                Rig.Foot(false, FVector(16.,-25.,35.), Push);
                Rig.Foot(true, FVector(-17.,30.,26.), Push);
            }
        }
    }
    else
    {
        DeathTime = 0.f;
        if (SprintAlpha > .01f)
        {
            Rig.Bend(TEXT("spine_02"), (10. - 6.*CrouchAlpha)*SprintAlpha, 0.);
            Rig.Bend(TEXT("neck_01"), -5.*SprintAlpha, 0.);
        }
        if (bCompact) Rig.Bend(TEXT("spine_02"), 9., 0.);
        OrcenPose::ActionPose(Rig, Fighter, Motion, CrouchAlpha, bCompact);
    }
    const AOrcenFighter* Patient = Fighter.IsPriest() && Action == E::Idle ? Fighter.HealingTarget() : nullptr;
    if (Patient && !Patient->IsAlive()) Patient = nullptr;
    if (Fighter.IsPriest())
    {
        HealAlpha = FMath::FInterpTo(HealAlpha,Patient ? 1.f : 0.f,Dt,12.f);
        if (Action == E::Idle && HealAlpha > .01f)
        {
            // Keep the legs free to follow a protector. Cast from the right
            // palm, bringing the other hand to the chest in blessing.
            const double Pulse = FMath::Sin(Time*5.f);
            Rig.Bend(TEXT("spine_02"),-6.*HealAlpha,12.*HealAlpha);
            Rig.Arm(false,FVector(8,32,137),HealAlpha);
            Rig.Arm(true,FVector(-23,56+3*Pulse,148+4*Pulse),HealAlpha);
        }
    }
    if (Action == E::Idle && Fighter.BellPullProgress > 0.f)
    {
        const float Pull = Fighter.BellPullProgress;
        const auto* Game = Fighter.GetWorld()->GetAuthGameMode<AOrcenGameMode>();
        const FVector Hand = Game->BellPoint()+FVector(0,0,62.-30.*FMath::SmoothStep(.45f,1.f,Pull));
        const float Reach = FMath::SmoothStep(0.f,.45f,Pull);
        Rig.Bend(TEXT("spine_02"),9.*Pull,-12.*Reach);
        Rig.Arm(false,Body->GetComponentTransform().InverseTransformPosition(Hand),Reach);
    }
    if (HeldPose.Num())
    {
        ReleaseTime += Dt;
        const float Blend = 1.f - FMath::SmoothStep(0.f, .16f, ReleaseTime);
        for (int32 I = 0; I < HeldPose.Num(); ++I) Body->BoneSpaceTransforms[I].BlendWith(HeldPose[I], Blend);
        if (Blend <= 0.f) HeldPose.Reset();
    }
    if (bCompact || (bCrouchLocomotion && !Fighter.IsAirborne() && Action != E::Climb))
        Rig.FitCrouch(CrouchAlpha, bCompact && bArmed && Knife->IsVisible() ? Knife.Get() : nullptr,
            Fighter.IsPriest() && (bLowTakedown || bLowHeld) && Action != E::Dead ? 33. : OrcenPose::MannyHeadPadding);
    Body->RefreshBoneTransforms();
    if (Fighter.IsPriest() && Halo)
    {
        Halo->SetVisibility(Fighter.IsAlive());
        Halo->SetWorldLocation(Body->GetSocketLocation(TEXT("head")) + FVector(0,0,26.+HealAlpha*3.));
        ShowHealing(Patient,Time);
    }
}
