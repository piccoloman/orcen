#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

// Use actual input and game ticks. Only the start of each independent trial
// is staged. In particular, both ladder directions run back to back.
void AOrcenFighter::RunTraversalTest()
{
    using namespace OrcenGallery;
    using M = EOrcenTraversal;
    static int32 Trial=0, Failures=0;
    static double Start=-1.;
    static bool bStarted=false, bPressed=false, bFell=false, bInterrupted=false;
    static bool bSafe=true;
    static bool bLandingPawnClear=true;
    struct FVaultViewTrial
    {
        FRotator Chosen{4.,-116.,0.}, Reaimed = FRotator::ZeroRotator;
        double Began = -1.;
        bool bHeld = true, bReaimed = false, bObservedFall = false;
    };
    static FVaultViewTrial VaultView;
    static FVector Goal, Last;
    enum class EStage { Mount, Travel, Rest, Reverse, Exit, Blocked, Clear };
    static EStage Stage=EStage::Mount;
    static double Since=0., ExitTime=-1.;
    static float ArmBeforeBlockedExit=0.f;
    static FVector Rest;
    static float RestProgress=0.f;
    static int32 Keyboard=0;
    static bool bForward=false, bReverse=false, bStill=true;
    static TWeakObjectPtr<AOrcenFighter> Guard, Patrol, Caster, Listener;
    static TWeakObjectPtr<AActor> StairObstruction;
    static bool bQuietDescent=false, bQuiet=true, bRungAudio=false, bExitAudio=false;
    const bool bCheckAudio=FParse::Param(FCommandLine::Get(),TEXT("OrcenCheckAudio"));
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now<.25) return;
    const bool bStairVault=Trial>=9;
    const bool bSpiralVault=Trial==11;
    const bool bEndVault=Trial==12;
    const bool bStairTakeoff=Trial>=13;
    const int32 StairFlight=Trial==16 ? 4 : bSpiralVault || Trial==15 ? 3 : Trial==10 || Trial==14 ? 1 : -1;
    auto* PC=CastChecked<APlayerController>(GetController());
    auto Check=[](bool Pass,const TCHAR* Message)
    {
        if (!Pass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_TRAVERSAL_TEST %s %s"),Pass ? TEXT("ok") : TEXT("FAIL"),Message);
    };
    auto Finish=[]()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_TRAVERSAL_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    // Benchmark time can run much faster than the real-time recorder clock.
    // Check the explicit final sample instead of relying on a 10 Hz sample.
    auto Recorded=[this]()
    {
        const FString Base=FPaths::ProjectSavedDir()/TEXT("TEST_Captures/Traversal");
        if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Base),true) ||
            !OrcenRecorder::Save(GetWorld(),Base)) return false;
        TArray<FString> Rows;
        TSharedPtr<FJsonObject> Frame;
        if (!FFileHelper::LoadFileToStringArray(Rows,*(Base+TEXT(".jsonl"))) || Rows.IsEmpty() ||
            !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Rows.Last()),Frame) || !Frame) return false;
        for (const auto& Value : Frame->GetArrayField(TEXT("fighters")))
        {
            const auto& F=Value->AsObject();
            if (F->GetIntegerField(TEXT("id"))) continue;
            if (F->GetIntegerField(TEXT("on_ladder"))!=int32(IsOnLadder())) return false;
            if (!IsOnLadder()) return !F->HasField(TEXT("ladder_progress"));
            return FMath::Abs(F->GetNumberField(TEXT("ladder_progress"))-LadderProgress())<.0001 &&
                FMath::Abs(F->GetNumberField(TEXT("ladder_input"))-LadderInput())<.0001 &&
                F->GetIntegerField(TEXT("ladder_blocked"))==int32(LadderBlocked());
        }
        return false;
    };
    auto Tap=[PC](FKey Key)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
    };
    auto Drive=[PC](float Axis, float Side=0.f)
    {
        if (Trial!=1)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,Axis,1));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftX,IE_Axis,Side,1));
            return;
        }
        const int32 Next=int32(FMath::Sign(Axis));
        if (Keyboard==Next) return;
        if (Keyboard) PC->InputKey(FInputKeyEventArgs::CreateSimulated(Keyboard>0 ? EKeys::W : EKeys::S,IE_Released,0.f));
        if (Next) PC->InputKey(FInputKeyEventArgs::CreateSimulated(Next>0 ? EKeys::W : EKeys::S,IE_Pressed,1.f));
        Keyboard=Next;
    };
    auto Place=[&](FVector At,double Yaw)
    {
        PC->FlushPressedKeys();
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocationAndRotation(At,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(FRotator(-13,Yaw,0));
    };
    struct FCameraTravel
    {
        double Reach=-1., MinimumReach=DBL_MAX, LargestGrowth=0.;
        bool bSafePath=true, bSmoothReturn=true;
    };
    static FCameraTravel VaultCamera, WallCamera;
    auto SampleCamera=[&](FCameraTravel& Travel)
    {
        const FVector Pivot=CameraFollow.Pivot;
        const FVector Eye=PC->PlayerCameraManager->GetCameraLocation();
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenTraversalCamera),false,this);
        const auto Probe=FCollisionShape::MakeSphere(FMath::Max(1.f,Boom->ProbeSize-1.f));
        Travel.bSafePath &= !GetWorld()->OverlapBlockingTestByChannel(Eye,FQuat::Identity,Boom->ProbeChannel,Probe,Query) &&
            !GetWorld()->LineTraceTestByChannel(Pivot,Eye,Boom->ProbeChannel,Query);
        const double Reach=FVector::Dist(Eye,Pivot);
        if (Travel.Reach>=0.)
        {
            const double Growth=Reach-Travel.Reach;
            Travel.LargestGrowth=FMath::Max(Travel.LargestGrowth,Growth);
            Travel.bSmoothReturn &= Growth<6.+1100.*GetWorld()->GetDeltaSeconds();
        }
        Travel.MinimumReach=FMath::Min(Travel.MinimumReach,Reach);
        Travel.Reach=Reach;
    };
    if (Trial==17)
    {
        // 15:05:24, game time 19.1059. The crouch sprint hit the southeast
        // corner of the west shrine, rode 20 cm up its overlapping trim and
        // stayed there until the player changed to a nearly southward input.
        struct FInput { double Time; FVector Move; double Yaw; };
        static const FInput Inputs[] = {
            {0.,{-.835,-.480,0.},-98.68}, {.101,{-.829,-.559,0.},-98.68}, {.202,{-.792,-.594,0.},-98.68},
            {.504,{-.792,-.594,0.},-98.68}, {.606,{-.433,-.141,0.},-98.68}, {.706,{0.,0.,0.},-98.68},
            {.807,{-.107,.016,0.},-98.68}, {.908,{-.898,-.351,0.},-98.68}, {1.009,{-.650,-.729,0.},-98.49},
            {1.110,{.012,-.998,0.},-85.37}, {1.212,{.168,-.986,0.},-70.53}, {1.314,{-.580,-.787,0.},-69.88},
            {1.417,{-.928,-.368,0.},-69.88}, {1.517,{-.937,-.343,0.},-69.88}, {1.718,{-.937,-.343,0.},-69.88}
        };
        static double PeakHeight=0., Stall=0., LongestStall=0.;
        static bool bSprintApproach=false, bClearedWhileHeld=false, bCrouchedThroughout=true;
        const FVector Approach(-1800.031,-497.702,98.15);
        constexpr double SprintRelease = .568576;
        if (Start<0.)
        {
            Place(Approach,-150.12);
            SetAction(EOrcenAction::Idle);
            SetCrouchedStance(true);
            Stamina=MaxStamina;
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            GetCharacterMovement()->Velocity={-266.872,-154.282,0.};
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,IE_Pressed,1.f));
            Check(GetWorld()->LineTraceTestByChannel(Approach,FVector(-1930.,-430.,98.15),ECC_Camera),
                TEXT("the shrine still presents a solid face at the captured approach"));
            Start=Now;
        }

        const double Age=Now-Start;
        const FVector At=GetActorLocation();
        PeakHeight=FMath::Max(PeakHeight,At.Z);
        bSprintApproach |= Age<.2 && bSprinting && GetVelocity().Size2D()>260.;
        bCrouchedThroughout &= bCrouchedStance && !IsClimbing();
        if (Age>.15 && Age<.58)
        {
            Stall = GetVelocity().Size2D()<10. ? Stall+GetWorld()->GetDeltaSeconds() : 0.;
            LongestStall=FMath::Max(LongestStall,Stall);
        }
        if (Age<.62) bClearedWhileHeld |= At.Y < -553. && At.X < -1840.;
        if (Age>=SprintRelease && Age-GetWorld()->GetDeltaSeconds()<SprintRelease)
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftShift,IE_Released,0.f));
        if (Age>=Inputs[UE_ARRAY_COUNT(Inputs)-1].Time)
        {
            Drive(0.f);
            UE_LOG(LogTemp,Display,TEXT("Traversal shrine replay at %s, peak Z %.2f, longest stall %.3fs, cleared on held input %d"),
                *At.ToString(),PeakHeight,LongestStall,bClearedWhileHeld);
            Check(bSprintApproach && bCrouchedThroughout,TEXT("the recorded approach starts in a real crouch sprint and stays crouched"));
            Check(PeakHeight<=GalleryStandOffset+4. && LongestStall<.16 && bClearedWhileHeld,
                TEXT("held diagonal input clears the shrine corner without mounting the trim or stalling"));
            Check(GetCharacterMovement()->IsMovingOnGround() && At.X < -1900. && At.Y < -560.,
                TEXT("the recorded release and turn continue west on the courtyard floor"));
            ++Trial;
            Start=-1.;
            return;
        }
        int32 Index=1;
        while (Age>Inputs[Index].Time) ++Index;
        const FInput& A=Inputs[Index-1];
        const FInput& B=Inputs[Index];
        const double Alpha=(Age-A.Time)/(B.Time-A.Time);
        const FVector Push=FMath::Lerp(A.Move,B.Move,Alpha);
        const FRotator Aim(-17.21,FMath::Lerp(A.Yaw,B.Yaw,Alpha),0.);
        PC->SetControlRotation(Aim);
        const FVector Forward=Aim.Vector().GetSafeNormal2D();
        Drive(Push.Dot(Forward),Push.Dot(FVector::CrossProduct(FVector::UpVector,Forward)));
        return;
    }
    if (Trial==18)
    {
        // The 17:55:20 recording stopped at .68 with a sentry at the lip.
        // Keep the original ascent, sight, and audio fixture independent.
        enum class EPoseStage { Mount, Approach, Hold, Pull };
        static EPoseStage PoseStage=EPoseStage::Mount;
        static TWeakObjectPtr<AOrcenFighter> LipGuard;
        static const FName Bones[]={TEXT("head"),TEXT("pelvis"),TEXT("hand_l"),TEXT("hand_r"),TEXT("foot_l"),TEXT("foot_r")};
        static FVector PreviousPose[UE_ARRAY_COUNT(Bones)], StablePose[UE_ARRAY_COUNT(Bones)];
        static FVector HoldPosition, HoldPelvis;
        static double BlockedAt=0., ReleasedAt=0., StopJump=0., ToggleJump=0., PullJump=0., HoldDrift=0., PelvisArticulation=0.;
        static int32 PullFrames=0, ToggleCount=0;
        static bool bPoseSampled=false, bStableSampled=false, bPoseContinuous=true, bGripHeld=true, bOffSeen=false, bOnSeen=false;
        const auto* Body=FindComponentByClass<UPoseableMeshComponent>();
        if (Start<0.)
        {
            bool bSkeleton=Body && Body->IsVisible();
            for (FName Bone : Bones) bSkeleton &= Body && Body->GetBoneIndex(Bone)!=INDEX_NONE;
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            LipGuard=GetWorld()->SpawnActor<AOrcenFighter>(FVector(-2063.669,-265.313,518.15),FRotator(0.,27.18,0.),Spawn);
            Check(bSkeleton && LipGuard.IsValid(),TEXT("blocked ladder pose replay has a visible skeleton and the captured guard at the lip"));
            if (!bSkeleton || !LipGuard.IsValid()) { Finish(); return; }
            LipGuard->InitializeEnemy(1,FVector::ZeroVector);
            LipGuard->SetActorTickEnabled(false);
            Place(LadderFoot(),180.);
            SetCrouchedStance(true);
            Start=Now;
            bPressed=false;
            return;
        }
        if (Now-Start>9.)
        {
            UE_LOG(LogTemp,Display,TEXT("Blocked ladder pose timed out at stage %d, progress %.3f"),int32(PoseStage),LadderProgress());
            Check(false,TEXT("blocked ladder pose replay reaches and clears the occupied exit"));
            Finish();
            return;
        }
        if (PoseStage==EPoseStage::Mount)
        {
            if (!bPressed && Now-Start>.15) { Tap(EKeys::SpaceBar); bPressed=true; }
            if (!IsOnLadder() || bLadderMounting) return;
            PoseStage=EPoseStage::Approach;
        }

        const FVector At=GetActorLocation();
        const float Phase=LadderProgress();
        const float Dt=GetWorld()->GetDeltaSeconds();
        const bool bFirstStop=PoseStage==EPoseStage::Approach && LadderBlocked();
        if (bFirstStop)
        {
            PoseStage=EPoseStage::Hold;
            HoldPosition=At;
            BlockedAt=Now;
            Check(bPoseSampled && FMath::IsNearlyEqual(Phase,.68f,.006f) && bCrouchedStance,
                TEXT("crouched ascent reaches the captured blocked .68 handhold"));
        }
        const double BlockAge=Now-BlockedAt;
        if (Phase>=.58f || PoseStage==EPoseStage::Pull)
        {
            double PoseStep=0.;
            for (int32 I=0; I<UE_ARRAY_COUNT(Bones); ++I)
            {
                const FVector Point=Body->GetSocketLocation(Bones[I]);
                if (bPoseSampled) PoseStep=FMath::Max(PoseStep,FVector::Dist(Point,PreviousPose[I]));
                PreviousPose[I]=Point;
                if (bStableSampled && PoseStage==EPoseStage::Hold)
                    HoldDrift=FMath::Max(HoldDrift,FVector::Dist(Point,StablePose[I]));
            }
            bPoseSampled=true;
            if (PoseStage==EPoseStage::Hold)
            {
                if (ToggleCount==0) StopJump=FMath::Max(StopJump,PoseStep);
                else ToggleJump=FMath::Max(ToggleJump,PoseStep);
                bPoseContinuous &= PoseStep<=3.+900.*Dt;
            }
            if (PoseStage==EPoseStage::Pull)
            {
                PullJump=FMath::Max(PullJump,PoseStep);
                bPoseContinuous &= PoseStep<=5.+1500.*Dt;
                if (PoseStep>.75) ++PullFrames;
                PelvisArticulation=FMath::Max(PelvisArticulation,FVector::Dist(PreviousPose[1]-At,HoldPelvis-HoldPosition));
            }
        }
        if (PoseStage==EPoseStage::Hold)
        {
            bGripHeld &= IsOnLadder() && LadderBlocked() && LadderInput()==0.f && MovementAxes(PC).Y>.9 &&
                FMath::IsNearlyEqual(Phase,.68f,.006f) && At.Equals(HoldPosition,.2);
            if (ToggleCount==0 && BlockAge>.30)
            {
                Tap(EKeys::C);
                ++ToggleCount;
            }
            else if (ToggleCount==1)
            {
                bOffSeen |= !bCrouchedStance;
                if (BlockAge>.63) { Tap(EKeys::C); ++ToggleCount; }
            }
            else if (ToggleCount==2) bOnSeen |= bCrouchedStance;
            if (!bStableSampled && BlockAge>.99)
            {
                for (int32 I=0; I<UE_ARRAY_COUNT(Bones); ++I) StablePose[I]=PreviousPose[I];
                bStableSampled=true;
            }
            if (BlockAge>1.26)
            {
                const double NearestWrist=FMath::Min(FMath::Abs(PreviousPose[2].Z-DeckZ),FMath::Abs(PreviousPose[3].Z-DeckZ));
                Check(bOffSeen && bOnSeen && bGripHeld && bStableSampled && HoldDrift<7. &&
                    PreviousPose[0].Z<DeckZ && NearestWrist<18.,
                    TEXT("holding up through both stance toggles keeps the player on the same rung with a settled top grip"));
                HoldPelvis=PreviousPose[1];
                LipGuard->SetActorLocation({1550.,0.,98.15});
                ReleasedAt=Now;
                PoseStage=EPoseStage::Pull;
            }
        }
        if (PoseStage==EPoseStage::Pull && !IsOnLadder())
        {
            Drive(0.f);
            UE_LOG(LogTemp,Display,TEXT("Blocked ladder pose max frame displacement stop %.1f, toggles %.1f, pull %.1f, settled drift %.1f cm, pelvis articulation %.1f cm across %d moving frames"),
                StopJump,ToggleJump,PullJump,HoldDrift,PelvisArticulation,PullFrames);
            Check(bPoseContinuous,TEXT("first stop, crouch off and on, and release have continuous head, pelvis, wrist and foot poses"));
            Check(Now-ReleasedAt<2. && At.Equals(LadderTop(),3.) && GetCharacterMovement()->IsMovingOnGround() &&
                PullFrames>=10 && PelvisArticulation>12. && PreviousPose[1].X<-InnerX,
                TEXT("clearing the guard plays a visible pull-over and lands on the gallery"));
            ++Trial;
            Start=-1.;
            return;
        }
        Drive(1.f);
        return;
    }
    if (Trial==19)
    {
        static bool bTurning=true, bCorner=false, bFreeAim=true;
        static double BlockedReach=0., LastShoulder=0., MaxSideShift=0.;
        static bool bShoulderSampled=false, bSteadyShoulder=true;
        auto Look=[PC](float Axis)
        {
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightX,IE_Axis,Axis,1));
        };
        if (Start<0.)
        {
            Place({-1804.,-430.,98.15},90.);
            SetCrouchedStance(false);
            Start=Now;
            return;
        }
        const double Age=Now-Start;
        if (Age<.30) return;
        const FRotator Aim=PC->GetControlRotation(), Visible=PC->PlayerCameraManager->GetCameraRotation();
        const double Yaw=FRotator::NormalizeAxis(Aim.Yaw);
        const FVector At=GetActorLocation();
        SampleCamera(WallCamera);
        bFreeAim &= FMath::Abs(FRotator::NormalizeAxis(Visible.Yaw-Yaw))<1.+90.*GetWorld()->GetDeltaSeconds() &&
            FMath::Abs(FRotator::NormalizeAxis(Visible.Pitch-Aim.Pitch))<.5;
        if (bTurning)
        {
            Look(Yaw>2. ? -.5f : 0.f);
            if (Yaw<=2.) { bTurning=false; Since=Now; }
        }
        else if (!bCorner && Now-Since>.24)
        {
            bCorner=true;
            BlockedReach=WallCamera.Reach;
        }
        if (bCorner)
        {
            const FVector Right=FRotationMatrix(FRotator(0.,Yaw,0.)).GetUnitAxis(EAxis::Y);
            const double Shoulder=Right.Dot(PC->PlayerCameraManager->GetCameraLocation()-CameraFollow.Pivot);
            if (bShoulderSampled)
            {
                const double Shift=FMath::Abs(Shoulder-LastShoulder);
                MaxSideShift=FMath::Max(MaxSideShift,Shift);
                bSteadyShoulder &= Shift<6.+850.*GetWorld()->GetDeltaSeconds();
            }
            LastShoulder=Shoulder;
            bShoulderSampled=true;
        }
        if (bCorner && At.Y>-700.) Drive(0.f,-.85f);
        else Drive(0.f);
        const bool bRecovered=bCorner && At.Y<=-700. && WallCamera.Reach>OrcenTuning().CameraDistance*.85;
        if (!bRecovered && Age<5.) return;
        Look(0.f);
        UE_LOG(LogTemp,Display,TEXT("Foot corner camera from %.1f blocked to %.1f cm, largest extension %.1f and side shift %.1f cm/sample"),
            BlockedReach,WallCamera.Reach,WallCamera.LargestGrowth,MaxSideShift);
        Check(bRecovered && bFreeAim && WallCamera.bSafePath && WallCamera.bSmoothReturn && bSteadyShoulder &&
            BlockedReach<OrcenTuning().CameraDistance*.65 && WallCamera.Reach>BlockedReach+100.,
            TEXT("turning the camera into a solid wall and walking around its corner preserve free aim and recover a clear view smoothly"));
        Finish();
        return;
    }
    if (Start<0.)
    {
        if (!Trial)
        {
            for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
                if (It->Kind)
                {
                    if (It->GuardId==1)
                    {
                        Guard=*It;
                        It->SetActorTickEnabled(false);
                    }
                    else if (It->GuardId==2)
                    {
                        Listener=*It;
                        It->SetActorTickEnabled(false);
                        It->SetActorLocation({1350.,0.,98.15});
                    }
                    else if (It->GuardId==4)
                    {
                        Caster=*It;
                        It->SetActorTickEnabled(false);
                        It->SetActorLocationAndRotation({-InnerX-365.,LadderY,DeckZ+GalleryStandOffset},FRotator::ZeroRotator);
                        It->InitializeEnemy(4,FVector::ZeroVector);
                    }
                    else if (It->GuardId==6)
                    {
                        Patrol=*It;
                        It->GetCharacterMovement()->StopMovementImmediately();
                        It->SetActorTickEnabled(false);
                        // A paused guard can still witness the preceding
                        // takedown. Face away until this patrol's own trial.
                        It->SetActorRotation(It->HomeFacing+FRotator(0.,180.,0.));
                    }
                    else It->Destroy();
                }
            if (!Guard.IsValid() || !Caster.IsValid() || !Listener.IsValid())
                { Check(false,TEXT("test observers present")); Finish(); return; }
        }
        if (!Trial || Trial==4) Place({LadderFace+82.,LadderY,98.15},180.);
        if (bQuietDescent)
        {
            Place(LadderTop(),0.);
            Tap(EKeys::C);
        }
        if (Trial==2) Place({-InnerX-79.,0,DeckZ+98.15},0.);
        if (Trial==3)
        {
            Place({730.,InnerY+79.,DeckZ+98.15},-90.);
            PC->SetControlRotation(VaultView.Chosen);
        }
        if (Trial==5 || Trial==6)
        {
            const FVector Lower(-900.,0.,98.15), Upper(-InnerX-68.,0.,DeckZ+98.15);
            Place(Trial==5 ? Lower : Upper,Trial==5 ? 180. : 0.);
            Guard->SetActorLocation(Trial==5 ? Upper : Lower);
            Tap(EKeys::Gamepad_LeftTrigger);
        }
        if (Trial==7)
        {
            Place({LadderFace+82.,LadderY,98.15},180.);
            Guard->SetActorLocationAndRotation({-InnerX-185.,LadderY,DeckZ+98.15},FRotator::ZeroRotator);
            Guard->InitializeEnemy(1,FVector::ZeroVector);
            Guard->SetActorTickEnabled(true);
            Tap(EKeys::Gamepad_FaceButton_Left);
        }
        if (Trial==8)
        {
            if (!Patrol.IsValid()) { Check(false,TEXT("west patrol present")); Finish(); return; }
            Guard->Destroy();
            Place({LadderFace+82.,LadderY,98.15},180.);
            if (!bCrouchedStance) Tap(EKeys::Gamepad_FaceButton_Left);
            Patrol->SetActorRotation(Patrol->HomeFacing);
            Patrol->SetActorTickEnabled(true);
        }
        if (bStairTakeoff)
        {
            const double RailGap=Trial==13 ? StairHalf : 56.;
            FVector Facing(0.,-StairFlight,0.);
            FVector Pose((StairStart+12.*Tread+10.)*StairFlight,(StairY-StairHalf+RailGap)*StairFlight,0.);
            if (StairFlight==3 || StairFlight==4)
            {
                const auto* Flight=OrcenStairs::Find(StairFlight);
                if (!Flight) { Check(false,TEXT("curved stair flight present")); Finish(); return; }
                // The spiral opens toward the courtyard here. The lower
                // leg of the turning stairs clears the tomb on its south side.
                const auto& Step=Flight->Steps[Flight->bSpiral ? 10 : 6];
                Pose=FMath::Lerp(Step.Start,Step.End,.25);
                Facing=Flight->bSpiral ? (Pose-Flight->Center).GetSafeNormal2D() : FVector(0.,-1.,0.);
                Pose+=Facing*(Flight->Width*.5-RailGap);
            }
            Pose.Z=StairHeight(Pose)+GalleryStandOffset+35.;
            Place(Pose,Facing.Rotation().Yaw);
            GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        }
        else if (bEndVault) Place({723.01,-1559.907,DeckZ+GalleryStandOffset},176.11);
        else if (bSpiralVault) Place({1200.,InnerY+79.,DeckZ+GalleryStandOffset},-90.);
        else if (bStairVault)
        {
            // The final Ready frame in the failed gallery vault capture.
            const double Mirror=Trial==9 ? 0. : 180.;
            Place({-361.411*StairFlight,1738.005*StairFlight,DeckZ+GalleryStandOffset},74.4+Mirror);
            PC->SetControlRotation(FRotator(-4.67,164.4+Mirror,0.));
            if (bCrouchedStance) Tap(EKeys::C);
        }
        if (bStairVault) bSafe=true;
        Start=Now;
        Last=GetActorLocation();
        bPressed=bStarted=bFell=false;
        Stage=EStage::Mount;
        bForward=bReverse=false;
        bStill=true;
        ExitTime=-1.;
        return;
    }
    const double Age=Now-Start;
    const FVector Pos=GetActorLocation();
    FVector Sound;
    int32 Direction=0;
    const bool bNoise=LadderSound(Sound,Direction);
    const bool bPlaying=LadderAudio.IsValid() && LadderAudio->IsPlaying();
    if (bNoise && Direction) bRungAudio |= bPlaying;
    if (bNoise && !Direction) bExitAudio |= bPlaying;
    auto Listen=[&](FVector At, double Yaw)
    {
        Listener->LeaveSearch();
        Listener->SetActorLocationAndRotation(At,FRotator(0,Yaw,0));
        Listener->InitializeEnemy(2,FVector::ZeroVector);
        Listener->ConsumeMovementInputVector();
        Listener->GetCharacterMovement()->StopMovementImmediately();
        Listener->UpdateEnemy(GetWorld()->GetDeltaSeconds(),this);
        return Listener->bSearching && !Listener->bHasContact && !Listener->bRecognizedPlayer &&
            !Listener->IsListening() && Listener->Awareness==0.f && !Listener->SearchPartyId();
    };
    if (Trial==5 || Trial==6)
    {
        // Aim away from the guard across the gallery rail, then let go.
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightY,IE_Axis,
            Age<.48 ? (Trial==5 ? -1.f : 1.f) : 0.f,1));
        if (Age<.62) return;
        const double Pitch=FRotator::NormalizeAxis(PC->GetControlRotation().Pitch);
        Check((Trial==5 ? Pitch<-25. : Pitch>8.) &&
            Pitch<=OrcenTuning().LookUpLimit+.01 && Pitch>=-OrcenTuning().LookDownLimit-.01,
            TEXT("camera stays at the chosen pitch with an opponent on the other floor"));
        ++Trial;
        Start=-1.;
        return;
    }
    const M Expected = Trial==1 ? M::LadderDown : Trial==2 || Trial==3 || bStairVault ? M::Vault : M::LadderUp;
    if (Age>15. || (!bStairVault && Now>55.))
    {
        UE_LOG(LogTemp,Display,TEXT("Traversal trial %d stopped at %s"),Trial,*Pos.ToString());
        Check(false,TEXT("completed in time"));
        Finish();
        return;
    }
    if (!bPressed)
    {
        if (Trial==14 && Age>.32) Drive(1.f);
        if (Trial==15 && Age>.32 && !bCrouchedStance) Tap(EKeys::C);
        if (Age<.45) return;
        if (bStairTakeoff)
        {
            if (Trial==14) Drive(0.f);
            Goal=ClimbTarget();
            const bool bTakeoff=GetCharacterMovement()->IsMovingOnGround() && StairSide(Pos)==StairFlight &&
                Pos.Z>GalleryStandOffset+5. && Pos.Z<DeckZ+GalleryStandOffset &&
                AvailableTraversal()==M::Vault && !StairSide(Goal) &&
                FMath::IsNearlyEqual(Goal.Z,GalleryStandOffset,3.);
            Check(bTakeoff,StairFlight==3 ? TEXT("spiral tread offers a vault to the courtyard") :
                StairFlight==4 ? TEXT("turning stair tread offers a vault to the courtyard") :
                StairFlight<0 ? TEXT("south stair tread offers a vault to the courtyard") :
                TEXT("north stair tread offers a vault to the courtyard"));
            if (!bTakeoff)
            {
                UE_LOG(LogTemp,Display,TEXT("Stair trial %d from %s expected %s"),Trial,*Pos.ToString(),*Goal.ToString());
                ++Trial;
                Start=-1.;
                return;
            }
            Last=Pos;
        }
        else if (bStairVault && Stage==EStage::Mount)
        {
            Goal=ClimbTarget();
            const bool bTread=AvailableTraversal()==M::Vault && StairSide(Goal)==StairFlight &&
                Goal.Z>GalleryStandOffset+5. && Goal.Z<DeckZ+GalleryStandOffset &&
                FMath::IsNearlyEqual(Goal.Z,StairHeight(Goal)+GalleryStandOffset,GetCharacterMovement()->MaxStepHeight);
            Check(bTread,bEndVault ? TEXT("the end rail offers a vault onto the lower steps") :
                bSpiralVault ? TEXT("gallery position offers a vault onto a spiral stair tread") :
                Trial==9 ? TEXT("capture position offers a vault onto a south stair tread") :
                TEXT("mirrored position offers a vault onto a north stair tread"));
            if (!bTread)
            {
                ++Trial;
                Start=-1.;
                return;
            }
        }
        if ((Trial==9 || Trial==10) && Stage==EStage::Mount)
        {
            // Cover the landing zone on the first flight and the clearance
            // directly above the rail on the opposite flight.
            const bool bLanding=Trial==9;
            const FVector Center=bLanding ? FVector(Goal.X,StairY*StairFlight,Goal.Z) :
                FVector(Goal.X,(StairY+StairHalf+RailWidth*.5)*StairFlight,DeckZ+RailHeight+95.);
            auto* Blocker=GetWorld()->SpawnActor<AActor>();
            auto* Box=NewObject<UBoxComponent>(Blocker);
            Blocker->SetRootComponent(Box);
            Box->SetBoxExtent(bLanding ? FVector(45.,StairHalf,40.) : FVector(45.,12.,24.));
            Box->SetCollisionResponseToAllChannels(ECR_Ignore);
            Box->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
            Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Box->SetWorldLocation(Center);
            Box->RegisterComponent();
            if (bLanding)
            {
                Check(AvailableTraversal()==M::Vault,TEXT("a solid box over the stair landing still permits a vault"));
                Blocker->Destroy();
                Stage=EStage::Clear;
            }
            else
            {
                StairObstruction=Blocker;
                Check(!CanClimb(),TEXT("an obstructed rail arc suppresses the vault prompt"));
                Tap(EKeys::Gamepad_FaceButton_Bottom);
                Stage=EStage::Blocked;
                Since=Now;
                return;
            }
        }
        if (bStairVault && Stage==EStage::Blocked)
        {
            bSafe &= Action==EOrcenAction::Idle && GetCharacterMovement()->IsMovingOnGround() && Pos.Equals(Last,3.);
            if (Now-Since<.20) return;
            Check(bSafe,TEXT("vault input with a blocked route leaves the player on the gallery"));
            StairObstruction->Destroy();
            Stage=EStage::Clear;
        }
        Check(AvailableTraversal()==Expected,TEXT("context matches the nearby geometry"));
        Goal=ClimbTarget();
        if (!Trial)
        {
            Guard->SetActorLocation(Goal);
            Check(AvailableTraversal()==M::LadderUp,TEXT("occupied far exit still permits a safe first grip"));
            Guard->SetActorLocation({1550,0,98.15});
        }
        if (Trial==2)
        {
            Guard->SetActorLocation(Goal);
            bLandingPawnClear=true;
            Check(AvailableTraversal()==M::Vault,TEXT("a guard on the landing still permits a vault"));
        }
        Tap((Trial%2) ? EKeys::SpaceBar : EKeys::Gamepad_FaceButton_Bottom);
        Since=Now;
        bPressed=true;
        return;
    }
    if (bQuietDescent)
    {
        if (ExitTime<0.) bQuiet &= bCrouchedStance && !bNoise && !bPlaying;
        if (!IsOnLadder() && !bStarted) return;
        if (IsOnLadder())
        {
            // A witness last saw the player holding near the upper end.
            // Give it no opportunity to see or hear the descent itself.
            if (!bStarted)
            {
                if (Now-Since<1.3) return;
                TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
                Guard->SetActorLocationAndRotation(LadderFoot()+FVector(300.,0.,0.),FRotator(0.,180.,0.));
                Guard->Alert(this);
                Check(Guard->ApproachPoint.Equals(LadderTop()),TEXT("an upper hold predicts a gallery exit"));
                Guard->SetActorRotation(FRotator::ZeroRotator);
                bStarted=true;
            }
            Drive(-1.f);
            return;
        }
        if (ExitTime<0.)
        {
            Drive(0.f);
            Listen(LadderFoot()+FVector(220.,0.,0.),0.);
            Guard->UpdateEnemy(GetWorld()->GetDeltaSeconds(),this);
            Check(bQuiet && Pos.Equals(LadderFoot(),2.) && !Listener->bSearching &&
                !Guard->bHasContact && !Guard->IsCheckingLadderSound(),
                TEXT("crouched descent and step onto the courtyard are silent even at close range"));
            // Leave one inactive guard alive so the later controller
            // presses still mean vault rather than restart the encounter.
            Listener->SetActorLocation({2200.,0.,98.15});
            Tap(EKeys::C);
            ExitTime=Now;
            return;
        }
        if (GetVelocity().Size2D()<20.) { Drive(1.f); return; }
        Drive(0.f);
        const FVector Seen=Guard->LastKnown;
        Guard->UpdateEnemy(GetWorld()->GetDeltaSeconds(),this);
        Check(!bNoise && !bCrouchedStance && GetCharacterMovement()->IsMovingOnGround() &&
            !Guard->bHasContact && Guard->IsCheckingLadderSound() && Guard->SearchDestination().Equals(LadderFoot()) &&
            Guard->ApproachPoint.Equals(LadderTop()) && Guard->LastKnown.Equals(Seen),
            TEXT("only the later ordinary footstep privately corrects the guessed exit"));
        Guard->EndSearch();
        bQuietDescent=false;
        ++Trial;
        Start=-1.;
        return;
    }
    if (Trial==7)
    {
        // Hold with the head below deck, back down, then climb through
        // the previously hidden upper rungs once the sentry turns away.
        static bool Hidden=true, Quiet=true, Exposed=false, bSampledApproach=false;
        static int32 Phase=0;
        const float P=LadderProgress();
        if (Phase<5)
            Quiet &= bCrouchedStance && !bNoise && !bPlaying &&
                !Guard->bAlerted && !Guard->bSearching && !Guard->bRecognizedPlayer;
        if (Phase==0)
        {
            if (!IsOnLadder()) return;
            if (P<.49f) { Drive(1.f); return; }
            Drive(0.f);
            Since=Now;
            Phase=1;
        }
        else if (Phase==1)
        {
            Hidden &= !Guard->HasSight(this) && Guard->Awareness==0.f && IsOnLadder() && !GetStealthTarget();
            if (Now-Since<1.3) return;
            Check(Hidden && Quiet && LadderInput()==0.f,TEXT("crouched hold behind the lip stays hidden from a guard watching the opening"));
            Phase=2;
        }
        else if (Phase==2)
        {
            if (P>.41f) { Drive(-1.f); return; }
            Drive(0.f);
            Since=Now;
            Guard->HomeFacing=FRotator(0,180,0);
            Phase=3;
        }
        else if (Phase==3)
        {
            if (Now-Since<.95) return;
            Check(Quiet && Guard->Awareness==0.f && Guard->GetActorForwardVector().X<-.99,
                TEXT("backing down stays concealed while the guard turns away"));
            Phase=4;
        }
        else if (Phase==4)
        {
            if (IsOnLadder())
            {
                // The upper rungs are still concealed. The rear takedown is
                // possible because the sentry looks away during the pull-over.
                if (!LadderExit && FMath::Abs(Pos.Z-409.)<5.)
                {
                    bSampledApproach = true;
                    Hidden &= !Guard->HasSight(this) && bCrouchedStance;
                }
                if (LadderExit>0) Exposed |= Guard->HasSight(this) && bCrouchedStance;
                Drive(1.f);
                return;
            }
            Drive(0.f);
            Check(bSampledApproach && Hidden && Exposed && Quiet && Contains(Pos) &&
                GetDistanceTo(Guard.Get())<=OrcenTuning().StealthReach && GetStealthTarget()==Guard.Get(),
                TEXT("the upper rungs hide the climber until dismount, then the quiet exit offers a rear takedown"));
            Tap(EKeys::Gamepad_RightShoulder);
            Since=Now;
            Phase=5;
        }
        else if (Now-Since>OrcenTuning().TakedownDuration+.15f)
        {
            Check(!Guard->IsAlive() && !Guard->bRecognizedPlayer && Action==EOrcenAction::Idle,
                TEXT("one RB press after the quiet exit kills the unalerted sentry"));
            ++Trial;
            Start=-1.;
        }
        return;
    }
    if (Trial==8)
    {
        // The real west patrol has its ordinary speed, route and sight.
        // Time the final pull so the sentry has just passed on arrival.
        static bool Waiting=false, Rising=false, Quiet=true;
        if (ExitTime<0.)
        {
            Quiet &= bCrouchedStance && !bNoise && !bPlaying &&
                !Patrol->bAlerted && !Patrol->bSearching && !Patrol->bRecognizedPlayer;
            if (!IsOnLadder() && !Rising) return;
            if (!Waiting && LadderProgress()<.38f) { Drive(1.f); return; }
            Waiting=true;
            if (Patrol->GetActorLocation().Y>LadderY+90.) { Drive(0.f); return; }
            if (IsOnLadder()) { Rising=true; Drive(1.f); return; }
            Drive(0.f);
            ExitTime=Now;
            UE_LOG(LogTemp,Display,TEXT("Patrol passes ladder at %.3fs, exit gap %.1f cm, guard %s"),
                Age,GetDistanceTo(Patrol.Get()),*Patrol->GetActorLocation().ToString());
            Check(Quiet && Contains(Pos) && GetStealthTarget()==Patrol.Get(),
                TEXT("timed exit behind the actual moving gallery patrol offers a stealth kill"));
            Tap(EKeys::LeftMouseButton);
        }
        else if (Now-ExitTime>OrcenTuning().TakedownDuration+.5f)
        {
            Check(!Patrol->IsAlive() && !Patrol->bRecognizedPlayer,
                TEXT("the unmodified moving sentry can be ambushed from the ladder"));
            ++Trial;
            Start=-1.;
        }
        return;
    }
    const float Dt=GetWorld()->GetDeltaSeconds();
    bSafe &= FVector::Dist(Pos,Last)<1500.*Dt+4.;
    Last=Pos;
    if (Trial==3 && (IsClimbing() || (bStarted && IsAirborne())))
    {
        SampleCamera(VaultCamera);
        if (VaultView.Began<0.) VaultView.Began=Now;
        const double VaultAge=Now-VaultView.Began;
        const FRotator Control=PC->GetControlRotation();
        const FRotator Visible=PC->PlayerCameraManager->GetCameraRotation();
        const auto HeldAim = [&](const FRotator& ExpectedAim)
        {
            return FMath::Abs(FRotator::NormalizeAxis(Control.Yaw-ExpectedAim.Yaw))<.25 &&
                FMath::Abs(FRotator::NormalizeAxis(Control.Pitch-ExpectedAim.Pitch))<.25 &&
                FMath::Abs(FRotator::NormalizeAxis(Visible.Yaw-ExpectedAim.Yaw))<.25 &&
                FMath::Abs(FRotator::NormalizeAxis(Visible.Pitch-ExpectedAim.Pitch))<.25;
        };
        if (VaultAge<.12) VaultView.bHeld &= HeldAim(VaultView.Chosen);
        const float Stick=VaultAge>=.12 && VaultAge<.30 ? .5f : 0.f;
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightX,IE_Axis,Stick,1));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_RightY,IE_Axis,Stick,1));
        if (VaultAge>=.35)
        {
            if (!VaultView.bReaimed)
            {
                VaultView.Reaimed=Control;
                VaultView.bReaimed=true;
                Check(IsClimbing() && FRotator::NormalizeAxis(Control.Pitch-VaultView.Chosen.Pitch)>4. &&
                    FRotator::NormalizeAxis(Control.Yaw-VaultView.Chosen.Yaw)>8. && HeldAim(Control),
                    TEXT("look input changes visible pitch and yaw before release from the rail"));
            }
            VaultView.bHeld &= HeldAim(VaultView.Reaimed);
            VaultView.bObservedFall |= IsAirborne();
        }
    }
    if (Trial==2 && !bFell && (IsClimbing() || IsAirborne()))
    {
        const auto* PlayerCapsule=GetCapsuleComponent();
        const auto* GuardCapsule=Guard->GetCapsuleComponent();
        const double CombinedRadius=PlayerCapsule->GetScaledCapsuleRadius()+GuardCapsule->GetScaledCapsuleRadius();
        const double CombinedAxis=PlayerCapsule->GetScaledCapsuleHalfHeight()+GuardCapsule->GetScaledCapsuleHalfHeight()-CombinedRadius;
        FVector Gap=Pos-Guard->GetActorLocation();
        Gap.Z=FMath::Max(0.,FMath::Abs(Gap.Z)-CombinedAxis);
        bLandingPawnClear &= Gap.Size()>=CombinedRadius-.2;
    }
    if (IsClimbing())
    {
        if (bStairTakeoff && !bStarted)
        {
            const double TreadZ=StairHeight(ClimbPath.Start);
            Check(ClimbEdge().Z>=TreadZ+OrcenCover::ObstacleHeight-3.,
                TEXT("vault climbs over the full-height stair cover"));
        }
        bStarted=true;
        bSafe &= Traversal()==Expected && !CanClimb() && !IsInvulnerable() && Stamina==MaxStamina;
        if (Expected==M::Vault) return;
        const float Up=Trial==1 ? -1.f : 1.f;
        const float P=LadderProgress();
        const double InStage=Now-Since;
        bSafe &= IsOnLadder() && P>=0.f && P<=1.f;
        if (Trial<2)
        {
            // Observe the actual crossing in both directions. Step perception
            // separately so the cast cannot hit the player during descent.
            static bool Crest=false, Lost=false;
            const bool Over=Pos.Z+72.>DeckZ;
            if (Caster->HasSight(this)!=Over)
            {
                Check(false,TEXT("distant gallery sight changes when the head crosses deck height"));
                Finish();
                return;
            }
            if (!Trial && !Crest)
            {
                // This fixed-distance sight probe must not walk toward
                // the opening in response to the earlier rung sounds.
                TGuardValue<float> Quiet(OrcenTuning().LadderHearingDistance,0.f);
                TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
                Caster->UpdateEnemy(Dt,this);
                if (Caster->bRecognizedPlayer)
                {
                    Crest=true;
                    Check(Over && Pos.X>-InnerX && Caster->bHasContact && !Caster->IsWindup(),
                        TEXT("caster identifies the exposed climber but holds fire behind the sentry"));
                    // Keep the sight probe at its original distance until
                    // the blocker moves off the landing.
                    Caster->ConsumeMovementInputVector();
                }
                else bSafe &= !Caster->bHasContact && (Caster->Awareness>0.f)==Over;
            }
            if (Trial==1 && !Lost)
            {
                const FVector Seen=Caster->LastKnown;
                TGuardValue<float> Quiet(OrcenTuning().LadderHearingDistance,0.f);
                TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
                Caster->UpdateEnemy(Dt,this);
                if (!Over)
                {
                    Lost=true;
                    Check(Crest && Caster->bRecognizedPlayer && !Caster->bHasContact &&
                        Caster->Awareness==0.f && Caster->LastKnown.Equals(Seen,.01),
                        TEXT("dropping outside the lip breaks personal contact and stops tracking"));
                }
            }
            if (Trial==1 && Stage==EStage::Travel && P<=.43f)
                Check(Crest && Lost,TEXT("both gallery sight transitions sampled on the ladder"));
        }
        if (Stage==EStage::Mount)
        {
            if (InStage<1.3) return;
            Check(LadderInput()==0.f && FMath::Abs(P-(Trial==1 ? .68f : .15f))<.02f,
                TEXT("a tap reaches the nearest safe handhold and waits"));
            if (Trial==4)
            {
                // At the lowest grip a guard peering down the opening can
                // see the player but is too high to land a melee attack.
                TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
                Guard->SetActorLocationAndRotation(LadderTop(),FRotator::ZeroRotator);
                Guard->SetAction(EOrcenAction::Recovery,1.f);
                Guard->UpdateEnemy(OrcenTuning().DetectTime+.01f,this);
                Check(Guard->bHasContact && Guard->bRecognizedPlayer && !Guard->CanHitOnLadder(this),
                    TEXT("nearby gallery observer can see all the way down without extending melee reach"));
                Guard->LeaveSearch();
                Guard->SetAction(EOrcenAction::Idle);
            }
            PC->SetControlRotation(FRotator(-22.,Trial==1 ? -118. : 126.,0.));
            Stage=EStage::Travel;
        }
        if (Stage==EStage::Travel)
        {
            bForward |= LadderInput()*Up>.8f;
            if ((P-(Trial==4 ? .418f : .43f))*Up<0.) { Drive(Up); return; }
            Check(bForward && FMath::Abs(Pos.Y-LadderY)<1. && FMath::Abs(Pos.X-LadderFace-43.)<2.,
                TEXT("movement remains vertical with the camera turned away"));
            if (Trial<2)
            {
                Check(Recorded(),TEXT("capture records signed ladder movement and progress"));
                Check(bNoise && Direction==int32(Up) && Sound.Equals(Pos,.1),
                    TEXT("moving rungs emit a directional cue at the player's actual height"));
                const double Reach=OrcenTuning().LadderHearingDistance;
                Listen(LadderFoot()+FVector(Reach-35.,0.,0.),0.);
                Check(Listener->GetHorizontalDistanceTo(this)<Reach && Listener->GetDistanceTo(this)>Reach &&
                    !Listener->bSearching,TEXT("vertical separation puts the remote listener beyond rung hearing"));
                Check(Listen(LadderFoot()+FVector(440.,0.,0.),0.) &&
                    Listener->SearchDestination().Equals(Trial ? LadderFoot() : LadderTop(),1.),
                    TEXT("an idle listener facing away beyond footstep range investigates the audible exit"));
                Listener->LeaveSearch();
                if (!Trial)
                {
                    // One witness sees the ascent. A second searcher facing
                    // away should later check a reversal without sharing it.
                    TGuardValue<float> LocalCall(OrcenTuning().AlertRadius,210.f);
                    Guard->SetActorLocationAndRotation(LadderTop(),FRotator::ZeroRotator);
                    Listener->SetActorLocationAndRotation(LadderTop()-FVector(170.,0.,0.),FRotator(0,180,0));
                    Guard->Alert(this);
                    Guard->bHasContact=false;
                    Guard->BeginSweep();
                    Guard->AdvanceSearchClock(.5f);
                    Check(Listener->SearchLeader()==Guard.Get() && Listener->bFanningOut &&
                        Listener->ApproachPoint.Equals(LadderTop()),TEXT("the original approach predicts an upper exit"));
                }
            }
            Drive(0.f);
            if (Trial<2) Tap(!Trial ? EKeys::Gamepad_FaceButton_Left : EKeys::C);
            Stage=EStage::Rest;
            Since=Now;
            return;
        }
        if (Stage==EStage::Rest)
        {
            if (InStage<.12)
            {
                Rest=Pos;
                RestProgress=P;
                return;
            }
            bStill &= !bNoise && LadderInput()==0.f && Rest.Equals(Pos,.05) && FMath::Abs(P-RestProgress)<.0001f;
            if (InStage < (Trial==0 ? 4.2 : .55))
            {
                // Full sideways input and vertical stick noise must not move
                // the climber, even after the old automatic timer has elapsed.
                if (Trial==0 && InStage>2.) Drive(.08f,.95f);
                return;
            }
            Check(bStill,Trial==0 ? TEXT("neutral and stick drift hold the same rung past a full climb") :
                TEXT("releasing movement pauses partway without drifting"));
            if (Trial<2)
            {
                Check(Recorded(),TEXT("capture distinguishes a stationary hold"));
                Check(bCrouchedStance && !bSprinting && !LadderAudio.IsValid(),
                    Trial ? TEXT("C mutes the ladder mid-climb") : TEXT("X mutes the ladder mid-climb"));
            }
            if (Trial==4)
            {
                // Keep the later moving patrol out of this isolated sighting.
                TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
                // A witness arriving along the rail has lost contact and
                // wants to descend. Its first grip is occupied at Z ~284.
                Guard->SetActorLocationAndRotation({-2046.,-173.,518.15},FRotator(0.,-95.,0.));
                Guard->bAlerted=true;
                Guard->LastKnown=Guard->ApproachPoint=LadderFoot();
                Check(!Guard->CanJoinLadder(true) && !Guard->SensePlayer(this).IsVisible(),
                    TEXT("the witness starts blocked at the ladder with the player outside its view"));
                // Occupancy alone supplies no sighting. Follow the move
                // aside with the player still outside the normal cones.
                for (float T=0.f; T<.5f; T+=Dt)
                {
                    Guard->ConsumeMovementInputVector();
                    Guard->UpdateEnemy(Dt,this);
                }
                const FVector Aside = Guard->GetPendingMovementInputVector().GetSafeNormal2D();
                Check(!Guard->bHasContact && Guard->LastKnown.Equals(LadderFoot()) &&
                    Guard->GetActorForwardVector().Dot(Aside)>.99,
                    TEXT("a blocked guard faces the path aside without seeing a climber outside its cones"));
                // Same opening, same player, guard arriving facing the report.
                Guard->ConsumeMovementInputVector();
                Guard->SetActorRotation((Guard->LastKnown-Guard->GetActorLocation()).GetSafeNormal2D().Rotation());
                Check(!Guard->CanJoinLadder(true) && Guard->SensePlayer(this).IsVisible(),
                    TEXT("facing the report brings the lower hold into normal sight"));
                Guard->UpdateEnemy(Dt,this);
                Check(Guard->bHasContact && Guard->LastKnown.Equals(Pos,.1) && !Guard->CanHitOnLadder(this),
                    TEXT("a guard with a clear view reacquires the climber outside melee range"));
                Guard->ConsumeMovementInputVector();
                Guard->LeaveSearch();
                Guard->SetAction(EOrcenAction::Idle);
                Guard->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                Guard->SetActorLocation({LadderFace+168.,LadderY,98.15});
                Guard->SetActorRotation(FRotator(0.,180.,0.));
                Guard->InitializeEnemy(1,FVector::ZeroVector);
                Guard->UpdateEnemy(OrcenTuning().DetectTime+.01f,this);
                Check(Guard->HasSight(this) && Guard->bHasContact && !Guard->HasMeleePath(this),
                    TEXT("the lower guard recognizes the hanging player above ground-level melee"));
                Guard->LeaveSearch();
                ReceiveHit(Guard.Get(),9.f,true);
                bInterrupted=IsAirborne() && !IsClimbing() && !IsOnLadder() && HP==MaxHP-9.f;
                return;
            }
            Stage=EStage::Reverse;
        }
        if (Stage==EStage::Reverse)
        {
            static bool bMuted=false;
            bReverse |= LadderInput()*Up<-.8f;
            if (bReverse && !bMuted && (RestProgress-P)*Up>=.06f)
            {
                Check(bCrouchedStance && !bNoise && !bPlaying,
                    TEXT("movement after switching to crouch is silent on the rungs"));
                Tap(!Trial ? EKeys::Gamepad_FaceButton_Left : EKeys::C);
                bMuted=true;
            }
            if ((RestProgress-P)*Up<.12f) { Drive(-Up); return; }
            Check(bReverse && (Rest.Z-Pos.Z)*Up>45. && bNoise && Direction==-int32(Up),
                TEXT("reversing and standing restores the opposite rung cue without remounting"));
            bMuted=false;
            if (!Trial)
            {
                const FVector Report=Guard->LastKnown, Assignment=Guard->SearchDestination();
                const float Left=Guard->SearchSecondsLeft();
                TGuardValue<float> LocalCall(OrcenTuning().AlertRadius,210.f);
                // Compare two listeners at the same 3D distance from this
                // reversal. The first ray crosses the solid gallery deck.
                const double Gap=FVector::Dist(Listener->GetActorLocation(),Sound);
                const double Reach=OrcenTuning().LadderHearingDistance;
                Listener->UpdateEnemy(Dt,this);
                Check(Gap>Reach*.5 && Gap<Reach &&
                    GetWorld()->LineTraceTestByChannel(Listener->GetActorLocation(),Sound,ECC_Camera) &&
                    !Listener->IsCheckingLadderSound() && Listener->ApproachPoint.Equals(LadderTop()),
                    TEXT("the deck muffles a reversal outside half the rung hearing range"));
                const double Offset=FMath::Sqrt(FMath::Max(0.,Gap*Gap-FMath::Square(Sound.Z-LadderFoot().Z)));
                Listener->SetActorLocationAndRotation({Sound.X+Offset,LadderY,LadderFoot().Z},FRotator::ZeroRotator);
                Listener->ConsumeMovementInputVector();
                Listener->GetCharacterMovement()->StopMovementImmediately();
                Listener->UpdateEnemy(Dt,this);
                Check(!Listener->bHasContact && !Listener->bRecognizedPlayer && Listener->IsCheckingLadderSound() &&
                    Listener->SearchDestination().Equals(LadderFoot()) && Listener->ApproachPoint.Equals(LadderTop()) &&
                    Listener->LastKnown.Equals(Report) && !Listener->GetPendingMovementInputVector().IsNearlyZero(),
                    TEXT("hearing the reversal redirects the listener to the lower landing"));
                Check(!Guard->IsCheckingLadderSound() && Guard->SearchDestination().Equals(Assignment) &&
                    Guard->LastKnown.Equals(Report) && Guard->SearchSecondsLeft()==Left &&
                    Listener->IsSearchLeader() && Listener->SearchPartyId()!=Guard->SearchPartyId() &&
                    FMath::IsNearlyEqual(Listener->SearchSecondsLeft(),Left,2.f*Dt+.001f),
                    TEXT("the separated listener's private check preserves the report and original deadline"));
                Guard->EndSearch();
                Listener->LeaveSearch();
                Listener->SetActorLocation({1350.,0.,98.15});
            }
            Stage=EStage::Exit;
        }
        if (Stage==EStage::Exit && !Trial && P>.65f)
        {
            ArmBeforeBlockedExit=Boom->TargetArmLength;
            Stage=EStage::Blocked;
            Since=Now;
        }
        else if (Stage==EStage::Blocked && InStage>.80)
        {
            Check(LadderBlocked() && !bNoise && LadderInput()==0.f && P<.75f && Pos.X>LadderFace && GetDistanceTo(Guard.Get())>78.,
                TEXT("a newly occupied top exit holds the last safe rung without overlap"));
            Check(ArmBeforeBlockedExit>OrcenTuning().CameraDistance+5.f &&
                FMath::IsNearlyEqual(Boom->TargetArmLength,ArmBeforeBlockedExit,.5f),
                TEXT("an occupied dismount retains the wider settled ladder camera arm"));
            Check(Recorded(),TEXT("capture marks an occupied exit"));
            Guard->SetActorLocation({1550,0,98.15});
            TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
            Caster->UpdateEnemy(Dt,this);
            Check(Caster->bHasContact && Caster->IsWindup() && Pos.X>-InnerX,
                TEXT("the clear shot starts immediately while the player is still on the rungs"));
            Stage=EStage::Clear;
        }
        Drive(Up);
        return;
    }
    if (!bStarted) return;
    if (IsAirborne())
    {
        if (!bFell)
        {
            if (Trial==2)
            {
                Check(bLandingPawnClear,TEXT("vault takeoff and release clear the guard's capsule"));
                Guard->SetActorLocation({1550,0,98.15});
            }
            Tap(EKeys::LeftAlt);
            Tap(EKeys::SpaceBar);
        }
        bFell=true;
        bSafe &= !CanClimb() && Action!=EOrcenAction::Roll && Stamina==MaxStamina;
        return;
    }
    if (Trial==3 && bFell)
    {
        if (ExitTime<0.) ExitTime=Now;
        SampleCamera(VaultCamera);
        const bool bRecovered=VaultCamera.Reach>OrcenTuning().CameraDistance*.85;
        if (!bRecovered && Now-ExitTime<1.2) return;
        UE_LOG(LogTemp,Display,TEXT("Vault camera minimum %.1f, recovered %.1f cm, largest extension %.1f cm/sample"),
            VaultCamera.MinimumReach,VaultCamera.Reach,VaultCamera.LargestGrowth);
        Check(bRecovered && VaultCamera.bSafePath && VaultCamera.bSmoothReturn &&
            VaultCamera.MinimumReach<OrcenTuning().CameraDistance*.85,
            TEXT("vault release and landing keep the camera clear and restore the follow distance without a snap"));
    }
    if (Trial<2)
    {
        if (ExitTime<0.)
        {
            ExitTime=Now;
            const FVector End=Trial ? LadderFoot() : LadderTop();
            const FVector Side=Trial ? FVector(1,0,0) : FVector(-1,0,0);
            Listen(End+FVector(0.,470.,0.),90.);
            Check(!Listener->bSearching,TEXT("dismount uses the shorter footstep range"));
            Check(bNoise && !Direction && Sound.Equals(End,2.) && Listen(End+Side*160.,Trial ? 0. : 180.) &&
                Listener->SearchDestination().Equals(End,2.),
                TEXT("a nearby guard can hear the step onto the landing without seeing the player"));
            Listener->LeaveSearch();
            Listener->SetActorLocation({1350.,0.,98.15});
        }
        else bSafe &= !bNoise;
        if (Now-ExitTime<.25) { Drive(Trial==1 ? -1.f : 1.f); return; }
        Drive(0.f);
        Check(!IsOnLadder() && Stage==(Trial ? EStage::Exit : EStage::Clear),
            TEXT("manual traversal finishes after a reversal and held input cannot walk off"));
        if (Trial==1)
        {
            Check(!bFell && Pos.Equals(Goal,3.) && !Contains(Pos),TEXT("ladder delivers the player to the lower landing"));
            if (bCheckAudio) Check(bRungAudio && bExitAudio,TEXT("the audio mixer plays rung and step-off cues"));
            Caster->Destroy();
            bQuietDescent=true;
            Start=-1.;
            return;
        }
    }
    UE_LOG(LogTemp,Display,TEXT("Traversal %d at %.3fs to %s expected %s"),Trial,Now,*Pos.ToString(),*Goal.ToString());
    if (Trial==4)
    {
        Check(bInterrupted && bFell && FMath::Abs(Pos.Z-98.15)<3.,TEXT("ladder hit restores gravity and lands safely"));
        Check(Recorded(),TEXT("capture clears the ladder state after an interrupted climb"));
        Check(bSafe,TEXT("continuous vulnerable movement without repeated or midair actions"));
        ++Trial;
        Start=-1.;
        return;
    }
    if (bStairTakeoff)
    {
        if (Trial==15) Check(bCrouchedStance,TEXT("a crouched vault from the spiral stays quiet on landing"));
        Check(bFell && GetCharacterMovement()->IsMovingOnGround() && Pos.Equals(Goal,10.) &&
            !StairSide(Pos) && FMath::IsNearlyEqual(Pos.Z,GalleryStandOffset,3.),
            TEXT("vault from a stair tread lands on the courtyard floor"));
        Check(bSafe && Now-Since<2.,TEXT("vault from a tread preserves continuous vulnerable movement and the vault timing"));
    }
    else if (bStairVault)
    {
        Check(bFell && GetCharacterMovement()->IsMovingOnGround() && Pos.Equals(Goal,10.) &&
            StairSide(Pos)==StairFlight && Pos.Z>GalleryStandOffset+5.,
            TEXT("vault lands on the selected stair tread"));
        Check(bSafe && Now-Since<2.,TEXT("stair vault preserves continuous vulnerable movement and the vault timing"));
    }
    else if (Expected==M::Vault)
    {
        Check(bFell && Pos.Equals(Goal,10.) && !Contains(Pos),TEXT("rail vault releases into a real courtyard landing"));
        if (Trial==3)
            Check(VaultView.bHeld && VaultView.bReaimed && VaultView.bObservedFall,
                TEXT("the vault holds the chosen camera pitch and yaw through takeoff and after reaiming into the fall"));
    }
    else
        Check(!bFell && Pos.Equals(Goal,3.) && Contains(Pos)==(Trial==0),TEXT("ladder delivers the player to the other end"));
    ++Trial;
    Start=-1.;
}
#endif
