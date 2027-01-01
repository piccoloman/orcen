#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenRecorder.h"
#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"

// Replay the occupied exit from 17:55:28, fight back down, then meet a
// descending sentry. The player always mounts and attacks via input.
void AOrcenFighter::RunLadderTest()
{
    using namespace OrcenGallery;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < .3) return;
    enum class EStep { Setup, Mount, Travel, Hold, Reverse, Duel, Strike, Exit, Sentry, Lip, Contest };
    static EStep Step = EStep::Setup;
    static int32 Trial = 0;
    static double Since = 0.;
    static float Before = 0.f, Rest = 0.f, EntryHP = 0.f;
    static bool bSwung = false, bThreat = false, bHit = false, bBolt = false;
    const bool bDown = Trial == 1;
    const bool bLip = Trial >= 3;
    const float Direction = bDown ? -1.f : 1.f;
    const FVector Pos = GetActorLocation();
    const float P = LadderProgress();
    auto* PC = CastChecked<APlayerController>(GetController());
    auto Drive = [PC](float Axis)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,Axis,1));
    };
    auto Tap = [PC](FKey Key)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
    };
    // Optional balance probe. Each variant starts a fresh encounter and
    // never restores health, stamina or position between attackers.
    static const bool bCamp = FParse::Param(FCommandLine::Get(),TEXT("OrcenCamp"));
    if (bCamp)
    {
        static const bool bDefend = !FParse::Param(FCommandLine::Get(),TEXT("OrcenNoParry"));
        static const bool bCaster = FParse::Param(FCommandLine::Get(),TEXT("OrcenWithCaster"));
        static const bool bMissFirst = FParse::Param(FCommandLine::Get(),TEXT("OrcenMissFirst"));
        static const bool bGround = FParse::Param(FCommandLine::Get(),TEXT("OrcenGroundParry"));
        static bool bEarly = bMissFirst;
        static const double Start = Now;
        static float Low = Stamina, LastHP[7] = {}, LastCounterTime = 0.f;
        static int32 Parries = 0, Counters = 0, Mounts = 0;
        static EOrcenAction LastAction = EOrcenAction::Idle;
        static bool bMounted[7] = {}, bLanded[7] = {}, bSwungOnDeck[7] = {};
        const double Age = Now-Start;
        AOrcenFighter* Group[7] = {};
        Group[0] = this;
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (!It->Kind) continue;
            if (It->GuardId<2 || It->GuardId>=UE_ARRAY_COUNT(Group) || (!bCaster && It->GuardId==4))
                It->Destroy();
            else Group[It->GuardId] = *It;
        }
        if (Age==0.)
        {
            const FVector Starts[] = {LadderTop(),{}, {-1894,-14,98.15},{-1807,-17,98.15},
                {-760,-100,98.15},{-1830,-285,98.15},{-1896,-160.5,98.15}};
            PC->SetControlRotation(FRotator::ZeroRotator);
            for (int32 I=0; I<7; ++I)
            {
                auto* F = Group[I];
                if (!F) continue;
                F->LeaveSearch();
                F->SetAction(EOrcenAction::Idle);
                F->ConsumeMovementInputVector();
                F->GetCharacterMovement()->StopMovementImmediately();
                F->SetActorLocationAndRotation(Starts[I],I ? (LadderFoot()-Starts[I]).Rotation() : FRotator::ZeroRotator);
                if (I) F->InitializeEnemy(F->Kind,FVector::ZeroVector);
                LastHP[I] = F->HP;
            }
            for (auto* F : Group)
                if (F && F->Kind) { F->bRecognizedPlayer=true; F->Alert(this); }
            return;
        }
        int32 Deaths = 0;
        bool bIncoming = false, bTelegraph = false;
        for (int32 I=0; I<7; ++I)
        {
            auto* F = Group[I];
            if (!F) continue;
            if (F->HP!=LastHP[I])
            {
                UE_LOG(LogTemp,Display,TEXT("Camp %.3fs #%d HP %.0f -> %.0f, stamina %.1f"),Age,I,LastHP[I],F->HP,Stamina);
                LastHP[I]=F->HP;
            }
            if (!I || I==4) continue;
            Deaths += !F->IsAlive();
            if (F->IsOnLadder() && !bMounted[I])
            {
                bMounted[I]=true;
                ++Mounts;
                UE_LOG(LogTemp,Display,TEXT("Camp %.3fs #%d mounted"),Age,I);
            }
            if (bMounted[I] && !bLanded[I] && F->IsAlive() && !F->IsOnLadder() && Contains(F->GetActorLocation()))
            {
                bLanded[I]=true;
                UE_LOG(LogTemp,Display,TEXT("Camp %.3fs #%d landed at %s HP %.0f"),Age,I,*F->GetActorLocation().ToString(),F->HP);
            }
            if (bLanded[I] && F->IsWindup())
            {
                if (!bSwungOnDeck[I])
                    UE_LOG(LogTemp,Display,TEXT("Camp %.3fs #%d first deck windup at %s"),Age,I,*F->GetActorLocation().ToString());
                bSwungOnDeck[I]=true;
                // Optional comparison against the original ladder-only
                // reaction. Send the same tap 110 ms before a ground strike.
                if (bGround && F->ActionRemaining() <= .11f) bIncoming = true;
            }
            bTelegraph |= F->IsLadderAttacking() && F->LadderAttackProgress()>=.18f;
            // Tap late in the visible windup. The first attack after a
            // deflection is a counter against the guard who was parried.
            if (F->IsLadderAttacking() && F->LadderAttackProgress() < F->LadderImpactFraction() &&
                F->LadderAttackProgress() >= F->LadderImpactFraction()-.10f)
                bIncoming = true;
        }
        Low = FMath::Min(Low,Stamina);
        if (CounterTime>LastCounterTime) ++Parries;
        LastCounterTime = CounterTime;
        if (Action==EOrcenAction::Counter && LastAction!=Action) ++Counters;
        LastAction = Action;
        if (!IsAlive() || Deaths==4 || Age>=30.)
        {
            const FString Variant = FString(bDefend ? TEXT("CampParry") : TEXT("CampKnife")) +
                (bCaster ? TEXT("Caster") : TEXT("")) + (bMissFirst ? TEXT("MissFirst") : TEXT("")) +
                (bGround ? TEXT("Ground") : TEXT(""));
            const FString Base = FPaths::ProjectSavedDir() / TEXT("TEST_Captures") / Variant;
            const bool bRecorded = IFileManager::Get().MakeDirectory(*FPaths::GetPath(Base),true) &&
                OrcenRecorder::Save(GetWorld(),Base);
            const bool Ok = bRecorded && Age<30. && Mounts>0 && Pos.Equals(LadderTop(),3.);
            UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST %s %s %.3fs HP %.0f stamina %.1f min %.1f guards dead %d/4 mounted %d parries %d counters %d"),
                Ok ? TEXT("PASS") : TEXT("FAIL"),*Variant,Age,HP,Stamina,Low,Deaths,Mounts,Parries,Counters);
            return FPlatformMisc::RequestExitWithStatus(false,Ok ? 0 : 1);
        }
        if (Action!=EOrcenAction::Idle) return;
        if (!bDefend)
        {
            if (FindMeleeTarget(OrcenTuning().KnifeReach)) Tap(EKeys::Gamepad_RightShoulder);
        }
        else if (GetCounterTarget())
        {
            if (CounterTime<=OrcenTuning().CounterWindow-.10f) Tap(EKeys::Gamepad_RightShoulder);
        }
        else if (bIncoming || (bEarly && bTelegraph))
        {
            bEarly=false;
            Tap(EKeys::Gamepad_LeftShoulder);
        }
        return;
    }
    auto Next = [Now](EStep Stage)
    {
        Step = Stage;
        Since = Now;
    };
    if (Trial >= 5)
    {
        enum class EOccupancy { Setup, MountPlayer, HoldPlayer, EnterBelow, AttackBoth, SendSecond, Yield,
            Sneak, Grab, ClearExit };
        static EOccupancy Phase = EOccupancy::Setup;
        enum class EAmbush { Interrupt, Survive, Kill, Complete };
        static EAmbush Ambush = EAmbush::Interrupt;
        static AOrcenFighter* Above = nullptr;
        static AOrcenFighter* Below = nullptr;
        static bool bHitFromAbove = false, bHitFromBelow = false, bYielded = false, bLeft = false;
        static float YieldProgress = 0.f;
        const float Dt = GetWorld()->GetDeltaSeconds();
        auto EndOccupancy = [&](bool bPass, const TCHAR* Reason)
        {
            UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST %s trial %d phase %d %s, top %s bottom %s"),
                bPass ? TEXT("PASS") : TEXT("FAIL"),Trial,int32(Phase),Reason,
                Above ? *Above->GetActorLocation().ToString() : TEXT("missing"),
                Below ? *Below->GetActorLocation().ToString() : TEXT("missing"));
            FPlatformMisc::RequestExitWithStatus(false,bPass ? 0 : 1);
        };
        auto Place = [](AOrcenFighter& Fighter, FVector At, FRotator Look)
        {
            Fighter.LeaveSearch();
            Fighter.SetAction(EOrcenAction::Idle);
            Fighter.ConsumeMovementInputVector();
            Fighter.GetCharacterMovement()->StopMovementImmediately();
            Fighter.SetActorLocationAndRotation(At,Look);
            Fighter.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        };
        auto Enter = [](AOrcenFighter& Fighter, bool bFromTop)
        {
            FOrcenClimb Path;
            if (!Fighter.FindGalleryMove(Fighter.GetActorLocation(),-FVector::ForwardVector,Path) ||
                Path.Mode != (bFromTop ? EOrcenTraversal::LadderDown : EOrcenTraversal::LadderUp)) return false;
            Fighter.CommitClimb(Path);
            return true;
        };
        auto Think = [&](AOrcenFighter& Enemy)
        {
            Enemy.UpdateEnemy(Dt,this);
            Enemy.Advance(Dt,this);
        };
        auto Overlap = [](const AOrcenFighter& A, const AOrcenFighter& B)
        {
            FVector Gap = A.GetActorLocation()-B.GetActorLocation();
            Gap.Z = FMath::Max(0.,FMath::Abs(Gap.Z)-114.);
            return Gap.Size()<77.8;
        };
        // Run the two mirrored encounters: the second climber on either end
        // is nearer their entrance, and must let the first climber through.
        const bool bFirstFromTop = Trial == 6;
        AOrcenFighter* First = bFirstFromTop ? Above : Below;
        AOrcenFighter* Second = bFirstFromTop ? Below : Above;
        const FRotator LookWest(0.,180.,0.);
        if (Phase == EOccupancy::Setup)
        {
            Drive(0.f);
            if (Trial == 5)
            {
                for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
                    if (It->Kind) It->Destroy();
                FActorSpawnParameters Params;
                Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
                Above = GetWorld()->SpawnActor<AOrcenFighter>(FVector(-2200.,-900.,DeckZ+GalleryStandOffset),
                    FRotator::ZeroRotator,Params);
                Below = GetWorld()->SpawnActor<AOrcenFighter>(FVector(-1100.,0.,GalleryStandOffset),
                    LookWest,Params);
                if (!Above || !Below) return EndOccupancy(false,TEXT("could not spawn the two climbers"));
                for (auto* Fighter : {Above,Below})
                {
                    Fighter->InitializeEnemy(1,FVector::ZeroVector);
                    Fighter->SetActorTickEnabled(false);
                }
                Place(*this,LadderFoot(),LookWest);
                PC->SetControlRotation(LookWest);
                HP = MaxHP;
                if (Ambush != EAmbush::Complete)
                {
                    Place(*Above,LadderTop(),LookWest);
                    Above->InitializeEnemy(Ambush==EAmbush::Survive ? 3 : 1,FVector::ZeroVector);
                    SetCrouchedStance(true);
                }
                Phase = EOccupancy::MountPlayer;
            }
            else
            {
                Place(*this,FVector(1000.,0.,GalleryStandOffset),FRotator::ZeroRotator);
                Place(*Above,LadderTop(),FRotator::ZeroRotator);
                Place(*Below,LadderFoot(),LookWest);
                if (!Enter(*First,bFirstFromTop)) return EndOccupancy(false,TEXT("first ally could not mount"));
                bYielded = bLeft = false;
                Phase = EOccupancy::SendSecond;
            }
            Since = Now;
            return;
        }
        if (Now-Since>9.) return EndOccupancy(false,TEXT("climbers did not resolve the encounter"));
        if (Phase == EOccupancy::MountPlayer)
        {
            if (Now-Since<.15) return;
            if (AvailableTraversal()!=EOrcenTraversal::LadderUp) return EndOccupancy(false,TEXT("player could not grip the ladder"));
            Tap(EKeys::Gamepad_FaceButton_Bottom);
            Phase = Ambush==EAmbush::Complete ? EOccupancy::HoldPlayer : EOccupancy::Sneak;
            return;
        }
        if (Phase == EOccupancy::Sneak)
        {
            Think(*Above);
            if (Above->bAlerted || Above->Awareness>0.f || !bCrouchedStance)
                return EndOccupancy(false,TEXT("quiet climb alerted a guard facing away"));
            Drive(1.f);
            if (!LadderBlocked())
            {
                if (P<LadderUpperGrip && GetStealthTarget())
                    return EndOccupancy(false,TEXT("offered a grab before reaching the final grip"));
                return;
            }
            Drive(0.f);
            Above->SetActorRotation(FRotator::ZeroRotator);
            if (GetStealthTarget() || LadderTarget()!=Above)
                return EndOccupancy(false,TEXT("a facing defender should only offer an ordinary strike"));
            Above->SetActorRotation(LookWest);
            Above->ThreatAwarenessLeft = ThreatAwarenessDuration;
            if (GetStealthTarget()) return EndOccupancy(false,TEXT("recent danger allowed a ladder ambush"));
            Above->ThreatAwarenessLeft = 0.f;
            if (GetStealthTarget()!=Above) return EndOccupancy(false,TEXT("no rear takedown from the upper grip"));
            Tap(EKeys::Gamepad_RightShoulder);
            Phase = EOccupancy::Grab;
            Since = Now;
            return;
        }
        if (Phase == EOccupancy::Grab)
        {
            Drive(0.f);
            if (!IsOnLadder() || P!=LadderUpperGrip || Overlap(*this,*Above) ||
                (Above->bRecognizedPlayer && Ambush!=EAmbush::Survive))
                return EndOccupancy(false,TEXT("ladder grab moved off the grip or gave the victim a sighting"));
            if (Now-Since<.1) return;
            if (IsLadderTakedown())
            {
                if (LadderAttackProgress()<TakedownImpactFraction && (!Above->IsHeld() || Above->HP!=Above->MaxHP))
                    return EndOccupancy(false,TEXT("ladder grab missed the hold or dealt early damage"));
                if (Ambush==EAmbush::Interrupt)
                {
                    ReceiveHit(Below,1.f);
                    if (IsLadderAttacking() || Above->IsHeld() || HeldTarget.IsValid() ||
                        Above->HP!=Above->MaxHP || !Above->bRecognizedPlayer)
                        return EndOccupancy(false,TEXT("interrupting the grab did not free and alert the victim"));
                    Ambush = EAmbush::Survive;
                    Phase = EOccupancy::Setup;
                    return;
                }
                if (LadderAttackProgress()>=TakedownImpactFraction && LadderAttackProgress()<TakedownImpactFraction+.03f)
                {
                    auto* Body = FindComponentByClass<UPoseableMeshComponent>();
                    const FVector Left = Body->GetSocketLocation(TEXT("hand_l"));
                    const FVector Right = Body->GetSocketLocation(TEXT("hand_r"));
                    if (FMath::Abs(Left.Z-DeckZ)>18. || FVector::Dist2D(Right,Above->GetActorLocation())>52.)
                        return EndOccupancy(false,TEXT("support hand left the bar or knife hand missed the defender"));
                }
                return;
            }
            if (Ambush==EAmbush::Survive)
            {
                if (!Above->IsAlive() || !Above->bSurvivedTakedown || !Above->bRecognizedPlayer ||
                    Above->HP!=Above->MaxHP-OrcenTuning().TakedownDamage || Above->IsHeld())
                    return EndOccupancy(false,TEXT("a heavy should survive one takedown and identify the climber"));
                Ambush = EAmbush::Kill;
                Phase = EOccupancy::Setup;
                return;
            }
            if (Above->IsAlive() || Now-Since<OrcenTuning().TakedownDuration-Dt)
                return EndOccupancy(false,TEXT("silent ladder takedown failed or skipped recovery"));
            Phase = EOccupancy::ClearExit;
        }
        if (Phase == EOccupancy::ClearExit)
        {
            if (IsOnLadder()) { Drive(1.f); return; }
            if (!Pos.Equals(LadderTop(),3.) || !bCrouchedStance)
                return EndOccupancy(false,TEXT("could not climb through the cleared exit quietly"));
            UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST ok quiet ascent, paired rear takedown and crouched exit"));
            Ambush = EAmbush::Complete;
            Phase = EOccupancy::Setup;
            return;
        }
        if (Phase == EOccupancy::HoldPlayer)
        {
            if (!IsOnLadder() && Now-Since<.40) return;
            if (!IsOnLadder()) return EndOccupancy(false,TEXT("player lost the ladder"));
            if (Pos.Z < 330.) { Drive(1.f); return; }
            Drive(0.f);
            Place(*Above,LadderTop(),FRotator::ZeroRotator);
            Above->bRecognizedPlayer = true;
            Above->Alert(this);
            if (!Enter(*Above,true)) return EndOccupancy(false,TEXT("the sentry could not start descending toward the witnessed player"));
            Phase = EOccupancy::EnterBelow;
            return;
        }
        if (Phase == EOccupancy::EnterBelow || Phase == EOccupancy::AttackBoth)
        {
            const float HPBeforeAbove = HP;
            Think(*Above);
            bHitFromAbove |= HP<HPBeforeAbove && Above->LadderAttackDirection()<0;
            if (Phase == EOccupancy::EnterBelow)
            {
                if (!Above->IsOnLadder()) return;
                Place(*Below,LadderFoot(),LookWest);
                if (!Below->CanJoinLadder(false)) return EndOccupancy(false,TEXT("descending guard reserved a physically free lower grip"));
                Below->bRecognizedPlayer = true;
                Below->Alert(this);
                Phase = EOccupancy::AttackBoth;
            }
            const float HPBeforeBelow = HP;
            if (Below->IsOnLadder()) Think(*Below);
            else
            {
                // Follow the existing report through normal routing so
                // the trial isolates entry clearance.
                Below->GoTowards(LadderTop(),Dt,OrcenTuning().Enemies[0].PursuitSpeed);
                Below->Advance(Dt,this);
            }
            bHitFromBelow |= HP<HPBeforeBelow && Below->LadderAttackDirection()>0;
            if (Overlap(*this,*Above) || Overlap(*this,*Below))
                return EndOccupancy(false,TEXT("a guard overlapped the player while entering from either end"));
            if (!IsOnLadder() || Above->IsYieldingOnLadder() || Below->IsYieldingOnLadder())
                return EndOccupancy(false,TEXT("guards yielded to each other across the player"));
            if (!bHitFromAbove || !bHitFromBelow || !Above->IsOnLadder() || !Below->IsOnLadder()) return;
            UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST ok both guards mount and strike from opposite sides of the player"));
            ++Trial;
            Phase = EOccupancy::Setup;
            return;
        }
        if (Phase == EOccupancy::SendSecond)
        {
            First->Advance(Dt,this);
            const double FirstHeight = First->GetActorLocation().Z;
            if (bFirstFromTop ? FirstHeight>385. : FirstHeight<205.) return;
            if (!Enter(*Second,!bFirstFromTop)) return EndOccupancy(false,TEXT("opposite ally could not enter the free grip"));
            Phase = EOccupancy::Yield;
            return;
        }
        if (Phase == EOccupancy::Yield)
        {
            First->Advance(Dt,this);
            Second->Advance(Dt,this);
            if (First->IsYieldingOnLadder() || Overlap(*First,*Second))
                return EndOccupancy(false,TEXT("the farther ally yielded or the climbers overlapped"));
            const bool bSecondFromTop = !bFirstFromTop;
            const int32 ReturnDirection = bSecondFromTop ? 1 : -1;
            if (Second->IsOnLadder())
            {
                if (Second->IsYieldingOnLadder() && !bYielded)
                {
                    bYielded = true;
                    YieldProgress = Second->LadderProgress();
                }
                if (bYielded && (!Second->IsYieldingOnLadder() ||
                    Second->LadderTravelDirection()!=ReturnDirection ||
                    (Second->LadderProgress()-YieldProgress)*ReturnDirection<-.002f))
                    return EndOccupancy(false,TEXT("the yielding ally reversed again instead of retreating"));
                YieldProgress = Second->LadderProgress();
            }
            else
            {
                if (!bYielded || Contains(Second->GetActorLocation())!=bSecondFromTop)
                    return EndOccupancy(false,TEXT("the nearer ally failed to dismount at their own end"));
                bLeft = true;
                // Clear the mouth on foot while the other ally continues.
                const FVector Side = (bSecondFromTop ? LadderTop() : LadderFoot()) + FVector(0.,175.,0.);
                Second->GoTowards(Side,Dt,240.f);
            }
            if (First->IsOnLadder()) return;
            if (!bLeft || Contains(First->GetActorLocation())==bFirstFromTop)
                return EndOccupancy(false,TEXT("the leading ally did not cross to the floor cleared by their teammate"));
            UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST ok nearer %s climber yields and lets the ally through"),
                bSecondFromTop ? TEXT("upper") : TEXT("lower"));
            if (Trial == 7) return EndOccupancy(true,TEXT("occupied ladder combat and head-on yielding in both directions"));
            ++Trial;
            Phase = EOccupancy::Setup;
        }
        return;
    }
    AOrcenFighter* Guard = nullptr;
    AOrcenFighter* Acolyte = nullptr;
    AOrcenFighter* Upper[2] = {};
    constexpr int32 Opponents[] = {4,3,1,5,6};
    const int32 Id = Opponents[Trial];
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (It->GuardId == Id) Guard = *It;
        if (It->GuardId == 2) Acolyte = *It;
        if (It->GuardId==5 || It->GuardId==6) Upper[It->GuardId-5]=*It;
        if (Step != EStep::Setup || Trial != 0 || !It->Kind) continue;
        if (It->IsPriest()) It->Destroy();
        else
        {
            It->SetActorTickEnabled(false);
            It->GetCharacterMovement()->StopMovementImmediately();
        }
    }
    auto Finish = [&](bool Ok, const TCHAR* Why)
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST %s %.3f s trial %d step %d %s. Player %s %.2f HP %.0f, guard %s %.2f HP %.0f"),
            Ok ? TEXT("PASS") : TEXT("FAIL"),Now,Trial,int32(Step),Why,*Pos.ToString(),P,HP,
            Guard ? *Guard->GetActorLocation().ToString() : TEXT("missing"),
            Guard ? Guard->LadderProgress() : 0.f,Guard ? Guard->HP : 0.f);
        FPlatformMisc::RequestExitWithStatus(false,Ok ? 0 : 1);
    };
    if (!Guard || !Acolyte || (Trial<=3 && (!Upper[0] || !Upper[1])) || Now > 55. || Now-Since > 7.)
        return Finish(false,TEXT("missing guard or no progress"));
    if (Acolyte->HP!=Acolyte->MaxHP) return Finish(false,TEXT("cut the wrong opponent"));
    if (Step == EStep::Setup)
    {
        Drive(0.f);
        HP = MaxHP;
        EntryHP = HP;
        bThreat = bHit = false;
        if (!Trial)
        {
            // There is enough room to stand here but not to pass a guard
            // occupying the very first rung. Keep the near-side sweep.
            SetActorLocationAndRotation({-1838.,LadderY,GalleryStandOffset},FRotator(0.,180.,0.));
            Guard->SetActorLocation({-1919.,LadderY,GalleryStandOffset});
            if (CanClimb() || !LadderBusy()) return Finish(false,TEXT("expected occupied near grip"));
            // Face the climb so the bolt trial exercises a normal cut.
            Guard->SetActorLocationAndRotation({-2045.,-210.,DeckZ+GalleryStandOffset},FRotator::ZeroRotator);
            const FRotator Facing(0.,-157.05,0.);
            SetActorLocationAndRotation({-1921.,-171.878,GalleryStandOffset},Facing);
            PC->SetControlRotation(Facing);
        }
        else if (bDown)
        {
            Guard->SetActorLocationAndRotation(LadderFoot(),FRotator(0.,180.,0.));
        }
        else if (bLip)
        {
            // 15:01:43, encounter two. Both gallery guards took every
            // upward cut without ever hitting the stationary climber.
            Acolyte->SetActorLocation({1300.,0.,GalleryStandOffset});
            SetActorLocationAndRotation(LadderFoot(),FRotator(0.,180.,0.));
            PC->SetControlRotation(GetActorRotation());
            Guard->LeaveSearch();
            Guard->SetActorLocationAndRotation(Trial==3 ? FVector(-2036.563,-208.116,518.15) :
                FVector(-2053.891,-170.913,518.15),FRotator(0.,Trial==3 ? 8.62 : -164.72,0.));
            Guard->InitializeEnemy(Guard->Kind,FVector::ZeroVector);
            // The rear approach must actually be quiet. An upright
            // climber can turn the sentry around before reaching the lip.
            if (Trial==4 && !bCrouchedStance) Tap(EKeys::Gamepad_FaceButton_Left);
        }
        else
        {
            // Start the sentry at the far end while the player approaches.
            SetActorLocation(LadderFoot()+FVector(190.,0.,0.));
            Guard->SetActorLocation(LadderTop());
            FOrcenClimb Path;
            if (!Guard->FindGalleryMove(LadderTop(),-FVector::ForwardVector,Path))
                return Finish(false,TEXT("sentry could not enter from above"));
            Guard->CommitClimb(Path);
            Guard->SetActorTickEnabled(true);
            Next(EStep::Sentry);
            return;
        }
        Next(EStep::Mount);
        return;
    }
    if (Step == EStep::Sentry)
    {
        if (Guard->LadderProgress()>.68f) return;
        // Hold the opposite grip to sample stop and reverse before combat.
        Guard->SetActorTickEnabled(false);
        SetActorLocation(LadderFoot());
        Next(EStep::Mount);
        return;
    }
    for (auto* Other : {Guard,Acolyte})
    {
        if (!Other->IsAlive()) continue;
        // Closest points of the two upright 39 x 96 cm capsule axes.
        FVector Gap = Pos - Other->GetActorLocation();
        Gap.Z = FMath::Max(0.,FMath::Abs(Gap.Z)-114.);
        if (Gap.Size()<77.9) return Finish(false,TEXT("living capsules overlap"));
    }
    if (Step == EStep::Mount)
    {
        if (Now-Since < .15) return;
        if (LadderBusy() || AvailableTraversal() != (bDown ? EOrcenTraversal::LadderDown : EOrcenTraversal::LadderUp))
            return Finish(false,TEXT("far occupant suppressed safe grip"));
        Tap(EKeys::Gamepad_FaceButton_Bottom);
        Next(EStep::Travel);
        return;
    }
    if (Step == EStep::Exit)
    {
        if (IsOnLadder()) { Drive(Direction); return; }
        Drive(0.f);
        if (IsAirborne() || !Pos.Equals(bDown ? LadderFoot() : LadderTop(),3.))
            return Finish(false,TEXT("failed to dismount after winning"));
        UE_LOG(LogTemp,Display,TEXT("ORCEN_LADDER_TEST ok trial %d fought through at %.3f s"),Trial,Now);
        Guard->Destroy();
        ++Trial;
        Next(EStep::Setup);
        return;
    }
    if (Step == EStep::Travel && !IsOnLadder() && Now-Since < .15) return;
    if (!IsOnLadder() || IsAirborne()) return Finish(false,TEXT("lost grip"));
    // 15:14:06 and 15:14:28. Hold the recorded heights in turn, with
    // both guards already tracking the player from the crowded opening.
    constexpr double Heights[] = {126.934,199.,317.297,350.};
    static int32 HoldIndex = 0;
    if (Trial==3 && HoldIndex<UE_ARRAY_COUNT(Heights))
    {
        Drive(0.f);
        if (bLadderMounting || LadderStaggerRemaining>0.f) return;
        auto Place = [](AOrcenFighter* Enemy,FVector At,double Yaw)
        {
            Enemy->SetActorTickEnabled(false);
            Enemy->LeaveSearch();
            Enemy->SetAction(EOrcenAction::Idle);
            Enemy->ConsumeMovementInputVector();
            Enemy->GetCharacterMovement()->StopMovementImmediately();
            Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Enemy->SetActorLocationAndRotation(At,FRotator(0.,Yaw,0.));
            Enemy->InitializeEnemy(Enemy->Kind,FVector::ZeroVector);
        };
        if (Step==EStep::Travel)
        {
            const double Height = Heights[HoldIndex];
            LadderPhase = .1f+.74f*(Height-GalleryStandOffset)/(DeckZ+6.);
            Elapsed = Duration*LadderPhase;
            SetActorLocation({-1917.,LadderY,Height});
            Place(Upper[0],{-2043.001,-280.12,518.15},36.28);
            Place(Upper[1],{-2059.835,-203.955,518.15},5.58);
            for (auto* Enemy : Upper)
            {
                Enemy->bRecognizedPlayer=true;
                Enemy->Alert(this);
                Enemy->SetActorTickEnabled(true);
            }
            bThreat=false;
            Next(EStep::Contest);
            return;
        }
        if (Upper[0]->IsOnLadder() && Upper[1]->IsOnLadder())
            return Finish(false,TEXT("both guards entered the same grip"));
        for (auto* Enemy : Upper)
        {
            FVector Gap = Pos-Enemy->GetActorLocation();
            Gap.Z=FMath::Max(0.,FMath::Abs(Gap.Z)-114.);
            if (Gap.Size()<77.9) return Finish(false,TEXT("descending guard overlapped the player"));
            if (Enemy->IsLadderAttacking() && Enemy->LadderAttackDirection()<0 &&
                LadderTarget()==Enemy) bThreat=true;
        }
        if (Now-Since>4.)
        {
            for (auto* Enemy : Upper)
                UE_LOG(LogTemp,Display,TEXT("Ladder stall #%d %s %s velocity %s, contact %d blocked %d progress %.3f"),
                    Enemy->GuardId,*Enemy->ActionName(),*Enemy->GetActorLocation().ToString(),*Enemy->GetVelocity().ToString(),
                    Enemy->bHasContact,Enemy->LadderBlocked(),Enemy->LadderProgress());
            return Finish(false,TEXT("tracked the waiting player but never attacked"));
        }
        if (HP==EntryHP) return;
        if (HoldIndex<3 && !bThreat) return Finish(false,TEXT("expected a descending opponent in reciprocal reach"));
        UE_LOG(LogTemp,Display,TEXT("Ladder hold Z %.1f challenged after %.2fs, shared %d, damage %.0f"),
            Pos.Z,Now-Since,bThreat,EntryHP-HP);
        HP=EntryHP;
        Place(Upper[0],{-2036.563,-208.116,518.15},8.62);
        Place(Upper[1],{-2155.,-900.,518.15},90.);
        ++HoldIndex;
        Next(EStep::Travel);
        return;
    }
    if (Step == EStep::Travel)
    {
        if (bLip && Pos.Z>=(Trial==3 ? 369. : 396.))
        {
            Drive(0.f);
            Guard->SetActorTickEnabled(true);
            Next(EStep::Lip);
            return;
        }
        if (Trial == 2 && P>=.26f)
        {
            Drive(0.f);
            Acolyte->SetActorLocationAndRotation({-1818.,LadderY,GalleryStandOffset},FRotator(0.,180.,0.));
            Next(EStep::Hold);
            return;
        }
        Drive(Direction);
        if (!LadderBlocked()) return;
        if (LadderTarget()!=Guard) return Finish(false,TEXT("cannot strike occupied exit"));
        if (!Trial)
        {
            // Same positions, but a real wall across the gap must block steel.
            auto* Wall = GetWorld()->SpawnActor<AActor>();
            auto* Box = NewObject<UBoxComponent>(Wall);
            Wall->SetRootComponent(Box);
            Box->SetBoxExtent({3.,150.,200.});
            Box->SetCollisionResponseToAllChannels(ECR_Block);
            Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Box->SetWorldLocation((Pos+Guard->GetActorLocation())*.5);
            Box->RegisterComponent();
            const bool bShielded = !CanHitOnLadder(Guard) && !LadderTarget();
            Wall->Destroy();
            if (!bShielded) return Finish(false,TEXT("attack through wall"));
        }
        else
        {
            Guard->SetActorTickEnabled(true);
            Guard->Alert(this);
        }
        Next(EStep::Duel);
        return;
    }
    if (Step == EStep::Lip)
    {
        Drive(0.f);
        const bool bFacing = Trial==3;
        if (Now-Since>.10 && Now-Since<.20 && (Guard->bHasContact || Guard->bRecognizedPlayer ||
            (Guard->Awareness>0.f)!=bFacing))
            return Finish(false,TEXT("close sight must still respect facing and detection time"));
        if (Now-Since<.65) return;
        if (Guard->bRecognizedPlayer!=bFacing || Guard->bHasContact!=bFacing ||
            !Guard->HasSight(this) || LadderTarget()!=Guard)
            return Finish(false,TEXT("only the guard facing the opening should spot a quiet player within reach"));
        if (bFacing)
        {
            // Step back beyond the close look-down radius. The exposed
            // head remains visible through the opening but not the rail.
            const FVector Close = Guard->GetActorLocation();
            Guard->SetActorLocation(Close-FVector(110.,0.,0.));
            Guard->UpdateEnemy(.01f,this);
            if (!Guard->HasSight(this) || !Guard->bHasContact || Guard->CanHitOnLadder(this))
                return Finish(false,TEXT("exposed climber should be visible beyond striking range"));
            Guard->SetActorLocation(Close-FVector(110.,500.,0.));
            Guard->UpdateEnemy(.01f,this);
            if (Guard->HasSight(this) || Guard->bHasContact || Guard->Awareness!=0.f)
                return Finish(false,TEXT("guard kept tracking through the solid railing"));
            Guard->SetActorLocation(Close);
            Guard->UpdateEnemy(.01f,this);
            if (!Guard->bHasContact) return Finish(false,TEXT("did not recognize a known player back in reach"));
        }
        bThreat=Guard->IsWindup();
        Next(EStep::Duel);
        return;
    }
    if (Step == EStep::Hold)
    {
        Drive(0.f);
        if (Now-Since < .12) { Rest=P; return; }
        if (!Guard->IsOnLadder() || Acolyte->CanJoinLadder(false) ||
            LadderInput()!=0.f || !FMath::IsNearlyEqual(P,Rest,.001f))
            return Finish(false,TEXT("shared grip drifted"));
        if (LadderTarget()!=Acolyte) return Finish(false,TEXT("neutral missed the nearer threat below"));
        if (Now-Since < .4) return;
        Next(EStep::Reverse);
    }
    if (Step == EStep::Reverse)
    {
        if (P>Rest-.05f) { Drive(-1.f); return; }
        Drive(0.f);
        Guard->SetActorTickEnabled(true);
        Next(EStep::Duel);
        return;
    }
    if (Step == EStep::Duel)
    {
        Drive(bLip ? 0.f : Direction);
        if (Trial && !bLip && !bHit)
        {
            if (Trial==2 && !bThreat && Guard->IsLadderAttacking())
            {
                const float Progress = Guard->LadderAttackProgress();
                Guard->ReceiveHit(this,OrcenTuning().KnifeDamage);
                if (!Guard->IsLadderAttacking() || Guard->LadderAttackProgress()!=Progress ||
                    Guard->HP!=Guard->MaxHP-OrcenTuning().KnifeDamage)
                    return Finish(false,TEXT("knife cancelled or reset a descending guard's attack"));
            }
            bThreat |= bDown ? Guard->IsWindup() : Guard->IsLadderAttacking() && Guard->LadderAttackDirection()<0;
            if (HP == EntryHP) return;
            if (!bThreat || Guard->IsOnLadder()==bDown || HP!=EntryHP-OrcenTuning().Enemies[Guard->Kind-1].Damage)
                return Finish(false,TEXT("expected one guard blow from the ground or rungs"));
            bHit = true;
            if (Trial==2)
            {
                // An observer at the opening sees both the victim and
                // the attacking player on lower rungs. No AI tick intervenes.
                Upper[0]->SetActorLocationAndRotation(LadderTop(),FRotator::ZeroRotator);
                Upper[0]->InitializeEnemy(2,FVector::ZeroVector);
            }
            Since = Now;
            return;
        }
        if (LadderStaggerRemaining>0.f || LadderTarget()!=Guard || IsLadderAttacking()) return;
        Before = Guard->HP;
        Tap(bDown ? EKeys::LeftMouseButton : EKeys::Gamepad_RightShoulder);
        bSwung = false;
        Next(EStep::Strike);
        return;
    }
    if (Step == EStep::Strike)
    {
        Drive(0.f);
        if (bLip && Guard->IsAlive())
        {
            bThreat |= Guard->IsWindup();
            const bool bExposed = Trial==3 || Guard->HP<Guard->MaxHP;
            // A cut from behind identifies the attacker immediately. The
            // defender still needs to turn before regaining visual contact.
            if (Guard->bRecognizedPlayer!=bExposed || (!bExposed && Guard->bHasContact))
                return Finish(false,TEXT("the guard facing away should identify the attacker on impact"));
        }
        if (IsLadderAttacking())
        {
            if (!Trial && !bBolt)
            {
                const float Progress = LadderAttackProgress();
                ReceiveHit(Guard,25.f,true);
                if (HP != EntryHP-25.f || !IsLadderAttacking() || LadderAttackProgress()!=Progress)
                    return Finish(false,TEXT("bolt cancelled or reset a climbing player's attack"));
                bBolt = true;
            }
            bSwung |= LadderAttackDirection()*Direction>0;
            return;
        }
        if (!bSwung && Now-Since < .12) return;
        if (!bSwung || Guard->HP!=FMath::Max(0.f,Before-OrcenTuning().KnifeDamage))
            return Finish(false,TEXT("expected exactly one directional knife hit"));
        if (Trial==2 && !Guard->IsAlive())
        {
            if (!Upper[0]->bRecognizedPlayer || !Upper[0]->bHasContact || !Upper[0]->HasSeenBody(Guard))
                return Finish(false,TEXT("observer at the opening missed a visible ladder kill"));
            Upper[0]->SetActorLocation({-2155.,-800.,518.15});
        }
        const bool bTurning = Trial==4 && Before==Guard->MaxHP;
        if (bLip && !bTurning && Guard->IsAlive() && (!Guard->bHasContact || !Guard->HasSight(this)))
            return Finish(false,TEXT("opponent lost sight between cuts while still within reach"));
        if (bLip && !Guard->IsAlive())
        {
            if (!bThreat || HP>=EntryHP) return Finish(false,TEXT("unanswered attacks from below the lip"));
            UE_LOG(LogTemp,Display,TEXT("Gallery opponent %d retaliated for %.0f HP at Z %.1f"),Id,EntryHP-HP,Pos.Z);
        }
        Next(Guard->IsAlive() ? EStep::Duel : EStep::Exit);
    }
}
#endif
