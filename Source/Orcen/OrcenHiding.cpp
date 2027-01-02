#include "OrcenFighter.h"
#include "OrcenArena.h"
#include "OrcenHideBox.h"
#include "OrcenRecorder.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    FVector AtBox(const AOrcenHideBox& Box, double Along, double Across)
    {
        return Box.GetActorTransform().TransformPositionNoScale({Along,Across,OrcenGallery::GalleryStandOffset});
    }

    FVector Latch(const AOrcenHideBox& Box, double Along = 0.)
    {
        return AtBox(Box,Along,-AOrcenHideBox::HalfWidth-52.);
    }
}

AOrcenHideBox* AOrcenFighter::AvailableHideBox() const
{
    if (Kind || !IsAlive() || Action != EOrcenAction::Idle || IsUnderLowCover() ||
        !GetCharacterMovement()->IsMovingOnGround()) return nullptr;
    AOrcenHideBox* Best = nullptr;
    double Nearest = 100.;
    for (TActorIterator<AOrcenHideBox> It(GetWorld()); It; ++It)
    {
        const FVector At = Latch(**It);
        const double Distance = FVector::Dist(GetActorLocation(),At);
        if (Distance >= Nearest || !ClearStep(At)) continue;
        Nearest = Distance;
        Best = *It;
    }
    return Best;
}

FVector AOrcenFighter::HideBoxApproach() const
{
    return HideBox.IsValid() ? Latch(*HideBox) : GetActorLocation();
}

bool AOrcenFighter::FindBoxExit(FVector& Landing) const
{
    if (!HideBox.IsValid()) return false;
    const auto* Capsule = GetCapsuleComponent();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenBoxExit),false,this);
    Query.AddIgnoredActor(HideBox.Get());
    // Try both ends of the open side when a guard occupies the latch.
    for (double Along : {0.,-85.,85.})
    {
        const FVector At = Latch(*HideBox,Along);
        const FVector Edge = AtBox(*HideBox,Along,-AOrcenHideBox::HalfWidth);
        if (GetWorld()->SweepTestByChannel(Edge,At,FQuat::Identity,ECC_Pawn,Capsule->GetCollisionShape(),Query)) continue;
        FHitResult Floor;
        if (!GetWorld()->LineTraceSingleByChannel(Floor,At,At-FVector(0,0,104),ECC_Camera,Query) ||
            !GetCharacterMovement()->IsWalkable(Floor) ||
            FMath::Abs(Floor.ImpactPoint.Z-HideBox->GetActorLocation().Z)>2.) continue;
        Landing = At;
        return true;
    }
    return false;
}

bool AOrcenFighter::CanExitHideBox() const
{
    FVector Landing;
    return Action == EOrcenAction::Hidden && FindBoxExit(Landing);
}

void AOrcenFighter::WitnessBoxEntry(AOrcenFighter* Observer)
{
    if (Action != EOrcenAction::EnterBox || EntryWitnesses.Contains(Observer)) return;
    EntryWitnesses.Add(Observer);
    OrcenRecorder::Event(TEXT("box_witnessed"),*Observer,this);
}

bool AOrcenFighter::EntryWasSeen() const
{
    return EntryWitnesses.ContainsByPredicate([](const auto& Guard)
    {
        return Guard.IsValid() && Guard->IsAlive();
    });
}

bool AOrcenFighter::ConcealedFrom(const AOrcenFighter* Observer) const
{
    return Action == EOrcenAction::Hidden && !EntryWitnesses.ContainsByPredicate(
        [Observer](const auto& Guard){ return Guard.Get() == Observer; });
}

void AOrcenFighter::ToggleHideBox()
{
    if (Action == EOrcenAction::Hidden)
    {
        if (!FindBoxExit(BoxLanding)) return;
        SetActorHiddenInGame(false);
        SetAction(EOrcenAction::ExitBox,HideBox->ExitSeconds);
        return;
    }
    auto* Box = AvailableHideBox();
    if (!Box) return;
    HideBox = Box;
    BoxLanding = GetActorLocation();
    EntryWitnesses.Reset();
    SetAction(EOrcenAction::EnterBox,Box->EnterSeconds);
    GetCharacterMovement()->DisableMovement();
    // The chest now supplies the solid footprint. Keep the player queryable
    // for attacks, without leaving an invisible pawn in the aisle.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn,ECR_Ignore);
    SetActorRotation(Box->GetActorRightVector().Rotation());
}

float AOrcenFighter::HideBoxProgress() const
{
    if (Action == EOrcenAction::Hidden) return 1.f;
    if (Action == EOrcenAction::ExitBox) return 1.f-ActionProgress();
    return Action == EOrcenAction::EnterBox ? ActionProgress() : 0.f;
}

void AOrcenFighter::AdvanceHideBox(float Dt)
{
    if (auto* Box = HideBox.Get())
    {
        if (Action == EOrcenAction::Hidden) return;
        Elapsed = FMath::Min(Duration,Elapsed+Dt);
        const float T = HideBoxProgress();
        Box->SetOpenAmount(FMath::SmoothStep(0.f,.25f,T)*(1.f-FMath::SmoothStep(.75f,1.f,T)));
        const FVector Outside = Action == EOrcenAction::ExitBox ? BoxLanding :
            FMath::Lerp(BoxLanding,Latch(*Box),FMath::SmoothStep(0.f,.24f,T));
        SetActorLocation(FMath::Lerp(Outside,AtBox(*Box,0.,0.),FMath::SmoothStep(.25f,.68f,T)));
        if (ActionRemaining()>UE_KINDA_SMALL_NUMBER) return;
        // Check again before restoring the capsule. A guard may have stepped
        // into the landing during the exit animation.
        if (Action == EOrcenAction::EnterBox || !FindBoxExit(BoxLanding))
        {
            SetActorLocation(AtBox(*Box,0.,0.));
            SetAction(EOrcenAction::Hidden);
            SetActorHiddenInGame(true);
            return;
        }
    }
    SetActorHiddenInGame(false);
    SetActorLocation(BoxLanding);
    HideBox.Reset();
    EntryWitnesses.Reset();
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
    GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    SetAction(EOrcenAction::Idle);
}
