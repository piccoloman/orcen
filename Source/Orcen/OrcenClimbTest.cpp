#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenRecorder.h"
#include "OrcenArena.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// Climb the west shelf and the raised choir, then let a real sentry pursue.
// The only teleports are the initial positions of each independent trial.
void AOrcenFighter::RunClimbTest()
{
    static int32 Trial=0, Failures=0;
    static float Started=-1.f, Pressed=-1.f, Arrived=-1.f;
    static double FurthestX=-9999.;
    static bool bBlocked=false, bRequested=false, bDone=false, bTriedOtherActions=false;
    static bool bClean=true, bOnStairs=false, bContact=false, bGuardClimbed=false;
    static bool bFell=false, bInterrupted=false;
    static TWeakObjectPtr<AOrcenFighter> Sentry;
    UWorld* World=GetWorld();
    const float Time=World->GetTimeSeconds();
    if (Time<.25f) return;
    auto* PC=CastChecked<APlayerController>(GetController());
    auto Send=[PC](FKey Key,EInputEvent Event)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,Event,Event==IE_Pressed ? 1.f : 0.f,1));
    };
    auto Tap=[&](FKey Key){ Send(Key,IE_Pressed); Send(Key,IE_Released); };
    auto Check=[](bool Good,const TCHAR* Message)
    {
        if (!Good) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CLIMB_TEST %s %s"),Good ? TEXT("ok") : TEXT("FAIL"),Message);
    };
    auto Finish=[&]()
    {
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("TEST_Captures");
        FString Log;
        Check(IFileManager::Get().MakeDirectory(*Dir,true) && OrcenRecorder::Save(World,Dir/TEXT("Climb")) &&
            FFileHelper::LoadFileToString(Log,*(Dir/TEXT("Climb.jsonl"))) &&
            Log.Contains(TEXT("\"action\":\"climb\",\"pressed\":1,\"gamepad\":1")) &&
            Log.Contains(TEXT("\"action\":\"climb\",\"pressed\":1,\"gamepad\":0")) &&
            Log.Contains(TEXT("\"name\":\"climb\"")) && Log.Contains(TEXT("\"name\":\"climb_complete\"")) &&
            Log.Contains(TEXT("\"name\":\"climb_blocked\"")) && Log.Contains(TEXT("\"name\":\"land\"")) &&
            Log.Contains(TEXT("\"can_climb\":")) &&
            Log.Contains(TEXT("\"left_trigger\":")) && Log.Contains(TEXT("\"right_trigger\":")),
            TEXT("recorded both climb controls, events and movement state"));
        UE_LOG(LogTemp,Display,TEXT("ORCEN_CLIMB_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    auto PlacePlayer=[&](FVector Point, double Yaw)
    {
        PC->FlushPressedKeys();
        GetCharacterMovement()->StopMovementImmediately();
        ConsumeMovementInputVector();
        SetActorLocationAndRotation(Point,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(FRotator(-13,Yaw,0));
    };
    if (Started<0.f)
    {
        Started=Time;
        if (Trial==0)
        {
            for (TActorIterator<AOrcenFighter> It(World); It; ++It)
            {
                if (It->GuardId==1)
                {
                    Sentry=*It;
                    It->SetActorTickEnabled(false);
                    const FVector Here=GetActorLocation();
                    It->SetActorLocation(Here+FVector(120,0,78));
                    const bool bLowReach=HasMeleePath(*It);
                    It->SetActorLocation(Here+FVector(120,0,79));
                    Check(bLowReach && !HasMeleePath(*It),
                        TEXT("blade can reach 78 cm above a clear approach but not 79 cm"));
                    It->SetActorLocation(FVector(1900,0,98));
                }
                else if (It->Kind) It->Destroy();
            }
            Check(!CanClimb(),TEXT("open ground has no climb prompt"));
            Tap(EKeys::Gamepad_FaceButton_Bottom);
        }
        if (Trial==1) PlacePlayer({427,520,98.15},0.);
        if (Trial==2) PlacePlayer({-1690,144,98.15},90.);
        if (Trial==3)
        {
            PlacePlayer({-1420,144,98.15},90.);
            OrcenTuning().ClimbHeight=100.f;
        }
        return;
    }
    if (!Sentry.IsValid() || Time>30.f)
    {
        UE_LOG(LogTemp,Display,TEXT("Climb timeout trial %d at %s guard %s"),Trial,*GetActorLocation().ToString(),
            Sentry.IsValid() ? *Sentry->GetActorLocation().ToString() : TEXT("missing"));
        Check(false,TEXT("climb, pursuit and landing trials completed within 30 seconds"));
        Finish();
        return;
    }
    const float Age=Time-Started;
    const FVector Pos=GetActorLocation();
    if (Trial==4)
    {
        bGuardClimbed |= Sentry->IsClimbing();
        if (HP==MaxHP && Age<7.f) return;
        const FVector Top=Sentry->GetActorLocation();
        UE_LOG(LogTemp,Display,TEXT("Climb tomb sentry at %.3fs %s player %s HP %.2f"),
            Time,*Top.ToString(),*Pos.ToString(),HP);
        Check(HP<MaxHP && bGuardClimbed && Pos.Z>220. && Top.Z>220. && !Sentry->IsAirborne(),
            TEXT("guard finds a free place on an occupied tomb and attacks from the top"));
        Sentry->SetActorTickEnabled(false);
        Sentry->SetActorLocation(FVector(1900,0,98.15));
        HP=MaxHP;
        SetAction(EOrcenAction::Idle);
        PlacePlayer({-1420,249,218.15},-90.);
        Send(EKeys::W,IE_Pressed);
        Trial=5;
        Started=Time;
        return;
    }
    if (Trial==5)
    {
        if (!bFell && IsAirborne() && GetVelocity().Z < -100.)
        {
            bFell=true;
            Send(EKeys::W,IE_Released);
            Tap(EKeys::SpaceBar);
            Tap(EKeys::LeftAlt);
            Tap(EKeys::LeftMouseButton);
        }
        bClean &= Action==EOrcenAction::Idle && Stamina==MaxStamina;
        if ((!bFell || IsAirborne() || Age<.9f) && Age<2.f) return;
        Check(bFell && bClean && GetCharacterMovement()->IsMovingOnGround() &&
            FMath::Abs(Pos.Z-98.15)<2. && Pos.Y<160.,
            TEXT("walking off the high platform falls and lands without midair rolls, attacks or climbs"));
        PlacePlayer({-1420,120,98.15},90.);
        Trial=6;
        Started=Time;
        Pressed=-1.f;
        return;
    }
    if (Trial==6)
    {
        if (Pressed<0.f && Age>.2f)
        {
            Tap(EKeys::SpaceBar);
            Pressed=Time;
        }
        if (!bInterrupted && IsClimbing() && ActionProgress()>.42f)
        {
            bInterrupted=true;
            ReceiveHit(Sentry.Get(),11.f,true);
            Check(HP==MaxHP-11.f && !IsClimbing() && IsAirborne() && Action==EOrcenAction::Stagger && Pos.Z>140.,
                TEXT("a real hit interrupts the pull, removes health and restores gravity"));
        }
        if (Age<1.3f) return;
        Check(bInterrupted && Action==EOrcenAction::Idle && GetCharacterMovement()->IsMovingOnGround() &&
            FMath::Abs(Pos.Z-98.15)<2. && Pos.Y<160. && CanClimb(),
            TEXT("an interrupted climber lands safely on the original side and can retry"));
        Finish();
        return;
    }
    if (Trial<=1)
    {
        if (Trial==1 && !bBlocked)
        {
            Check(!CanClimb(),TEXT("an over-height stone pier has no climb prompt"));
            Tap(EKeys::SpaceBar);
            bBlocked=true;
        }
        bClean &= Action==EOrcenAction::Idle && !IsAirborne() && Pos.Z<101.;
        if (Age<.33f) return;
        Check(bClean,TEXT("climb on flat ground or tall wall cannot launch, roll or move vertically"));
        ++Trial;
        Started=-1.f;
        return;
    }
    auto& T=OrcenTuning();
    const FKey Key=Trial==2 ? EKeys::Gamepad_FaceButton_Bottom : EKeys::SpaceBar;
    const double Rise=Trial==2 ? 75. : 120.;
    if (!bRequested)
    {
        bRequested=true;
        if (Trial==2) Tap(EKeys::Gamepad_FaceButton_Left);
        else
        {
            Check(!CanClimb(),TEXT("lowering the height limit blocks the upper landing"));
            Tap(Key);
        }
        return;
    }
    if (Pressed<0.f)
    {
        if (Trial==3 && Age>.19f && T.ClimbHeight==100.f)
        {
            Check(Action==EOrcenAction::Idle && Pos.Z<101.,TEXT("limited climb makes no movement"));
            T.ClimbHeight=160.f;
            T.ClimbDuration=.95f;
            // Block the expected top with a real capsule.
            Sentry->SetActorLocation(FVector(-1420,265,218.15));
            Check(!CanClimb(),TEXT("occupied landing cannot be climbed"));
            Sentry->SetActorLocation(FVector(1900,0,98));
        }
        if (Age<.55f) return;
        Check(CanClimb(),TEXT("ledge with clearance offers a contextual climb"));
        if (Trial==2) Check(bCrouchedStance,TEXT("low approach starts crouched"));
        Send(Key,IE_Pressed);
        Pressed=Time;
        return;
    }
    if (Arrived<0.f)
    {
        if (IsClimbing())
        {
            bDone=true;
            bClean &= !CanClimb() && !IsInvulnerable() && FMath::Abs(ClimbTarget().Z-(98.+Rise))<4.;
            if (!bTriedOtherActions && ActionProgress()>.25f)
            {
                Tap(Trial==2 ? EKeys::SpaceBar : EKeys::Gamepad_FaceButton_Bottom);
                Tap(EKeys::Gamepad_FaceButton_Right);
                Tap(EKeys::Gamepad_LeftShoulder);
                Tap(EKeys::Gamepad_RightShoulder);
                bTriedOtherActions=true;
            }
        }
        if (Time-Pressed>1.6f)
        {
            Check(false,TEXT("input finishes a climb within the selected duration"));
            Finish();
            return;
        }
        if (!bDone || IsClimbing() || IsAirborne()) return;
        Arrived=Time;
        const float Expected=T.ClimbDuration*(.72f+.28f*Rise/150.);
        UE_LOG(LogTemp,Display,TEXT("Climb trial %d pressed %.3f s arrived %.3f s, actual %.3f target %.3f at %s"),
            Trial,Pressed,Arrived,Arrived-Pressed,Expected,*Pos.ToString());
        Check(bClean && bTriedOtherActions && Action==EOrcenAction::Idle && Stamina==MaxStamina &&
            FMath::Abs(Time-Pressed-Expected)<.10f,TEXT("one uninterrupted vulnerable climb with configured duration"));
        Check(!bCrouchedStance && FMath::Abs(Pos.Z-98.15-Rise)<3. && Pos.Y>200. && Pos.Y<330.,
            TEXT("standing on the actual elevated surface"));
    }
    if (Time-Arrived<.23f)
    {
        bClean &= !IsClimbing() && !IsAirborne();
        return;
    }
    if (bDone)
    {
        Check(bClean,TEXT("holding climb never repeats"));
        Send(Key,IE_Released);
        bDone=false;
        if (Trial==2)
        {
            ++Trial;
            Started=Pressed=Arrived=-1.f;
            bRequested=bTriedOtherActions=false;
            return;
        }
        T.ClimbDuration=.75f;
        Sentry->SetActorLocationAndRotation(FVector(-1380,0,98.15),FRotator(0,90,0));
        Sentry->SetActorTickEnabled(true);
    }
    const FVector GuardPos=Sentry->GetActorLocation();
    FurthestX=FMath::Max(FurthestX,GuardPos.X);
    bOnStairs |= GuardPos.X > -1320. && GuardPos.Z>115. && GuardPos.Z<207.;
    bContact |= Sentry->bHasContact;
    if (HP==MaxHP && Time-Arrived<12.f) return;
    UE_LOG(LogTemp,Display,TEXT("Climb sentry at %.3fs %s furthest X %.1f, player %s HP %.2f"),Time,*GuardPos.ToString(),FurthestX,*Pos.ToString(),HP);
    Check(bContact,TEXT("ground sentry detects player on raised choir"));
    Check(!IsAirborne() && Pos.Z>210. && bOnStairs && HP<MaxHP && FMath::Abs(Pos.Z-GuardPos.Z)<60.,
        TEXT("sentry reaches the upper tier by stairs before hitting the player"));
    Trial=4;
    Started=Time;
    HP=MaxHP;
    SetAction(EOrcenAction::Idle);
    PlacePlayer({1400,500,98.15+OrcenCover::ObstacleHeight},-90.);
    Sentry->LeaveSearch();
    Sentry->SetAction(EOrcenAction::Idle);
    Sentry->ConsumeMovementInputVector();
    Sentry->GetCharacterMovement()->StopMovementImmediately();
    Sentry->SetActorLocationAndRotation(FVector(1400,120,98.15),FRotator(0,90,0));
    Sentry->InitializeEnemy(1,FVector::ZeroVector);
}
#endif
