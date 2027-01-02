#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputKeyEventArgs.h"

// Initiate each action once outside ordinary reach. The ladder additionally
// needs forward input after the assisted step reaches its first handhold.
void AOrcenFighter::RunApproachTest()
{
    using namespace OrcenGallery;
    using M = EOrcenTraversal;
    static int32 Trial=-1, Failures=0;
    static double Start=-1., Press=-1., Commit=-1.;
    static bool bStepped=false, bChanged=false, bContinuous=true;
    static bool bClimbKey=false;
    static FVector Origin, Goal, PatrolStart;
    static TWeakObjectPtr<AOrcenFighter> Guard, Lead, Ally;
    const double Now=GetWorld()->GetTimeSeconds();
    if (Now<.25) return;
    auto* PC=CastChecked<APlayerController>(GetController());
    auto Check=[](bool Good,const TCHAR* Label)
    {
        if (!Good) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_APPROACH_TEST %s %s"),Good ? TEXT("ok") : TEXT("FAIL"),Label);
    };
    auto Finish=[]()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_APPROACH_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    auto Place=[&](FVector Point,double Yaw)
    {
        GetCharacterMovement()->StopMovementImmediately();
        SetActorLocationAndRotation(Point,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
        PC->SetControlRotation(FRotator(-13,Yaw,0));
    };
    if (!Guard.IsValid() && Trial<0)
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (It->GuardId==1) { Guard=*It; It->SetActorTickEnabled(false); }
            else if (It->GuardId==2 || It->GuardId==5)
            {
                (It->GuardId==2 ? Lead : Ally)=*It;
                It->SetActorTickEnabled(false);
                It->GetCharacterMovement()->StopMovementImmediately();
                It->SetActorLocation({2150.,It->GuardId*100.,DeckZ+98.15});
            }
            else if (It->Kind) It->Destroy();
        }
    }
    if (!Guard.IsValid() || !Lead.IsValid() || !Ally.IsValid() || Now>25.)
    {
        Check(false,TEXT("all trials complete in time"));
        Finish();
        return;
    }
    auto Tap=[PC](FKey Key)
    {
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Pressed,1.f));
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(Key,IE_Released,0.f));
    };
    auto ResetGuard=[](AOrcenFighter* G)
    {
        G->LeaveSearch();
        G->SetAction(EOrcenAction::Idle);
        G->bHeadingHome=G->bRecognizedPlayer=false;
        G->Awareness=0.f;
        G->HP=G->MaxHP;
    };
    if (Trial<0)
    {
        // A turn can invalidate the prompt just before the attack is processed.
        if (Start<0.)
        {
            Place({-1260.,0.,98.15},0.);
            Guard->SetActorLocationAndRotation({-1125.,0.,98.15},FRotator::ZeroRotator);
            bCrouchedStance=false;
            Start=Now;
            Tap(EKeys::Gamepad_FaceButton_Top);
            Tap(EKeys::E);
            return;
        }
        if (Press<0.)
        {
            if (Now-Start<.25) return;
            Check(GetStealthTarget()==Guard.Get() && !Guard->IsHeld() && !Guard->bAlerted,
                TEXT("Y and E leave an available standing takedown untouched"));
            Guard->SetActorRotation(FRotator(0,180,0));
            Check(!GetStealthTarget() && !Guard->bRecognizedPlayer,TEXT("a turn alone withdraws the offer without exposing the player"));
            Tap(EKeys::LeftMouseButton);
            Press=Now;
            return;
        }
        if (Now-Press<.075) return;
        Check(IsWindup() && Guard->HP==Guard->MaxHP && Guard->bRecognizedPlayer && Guard->bHasContact &&
            Guard->LastKnown.Equals(GetActorLocation(),1.),TEXT("a just-missed rear attack exposes the attacker before the ordinary slash lands"));
        SetAction(EOrcenAction::Idle);
        ResetGuard(Guard.Get());
        Start=Press=-1.;
        Trial=0;
        return;
    }
    if (Trial>=7)
    {
        // The first two trials start from a genuine lost-contact sweep. The
        // acolyte remembers us, but no guard currently has us in sight.
        static int32 PartyId=0;
        static float Remaining=0.f;
        auto Pose=[](AOrcenFighter* G,FVector At,double Yaw)
        {
            G->ConsumeMovementInputVector();
            G->GetCharacterMovement()->StopMovementImmediately();
            G->SetActorLocationAndRotation(At,FRotator(0,Yaw,0));
            G->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        };
        auto* Target=Trial==8 ? Lead.Get() : Ally.Get();
        if (Start<0.)
        {
            if (Trial<9)
            {
                Guard->SetActorLocation({2150.,700.,DeckZ+98.15});
                const FVector Report(-1643.502,-382.908,98.15);
                Pose(Lead.Get(),Report+FVector(0,300,0),-90.);
                Pose(Ally.Get(),{-900.,0.,98.15},0.);
                Place(Report,-90.);
                bCrouchedStance=true;
                Lead->UpdateEnemy(1.01f,this);
                Check(Lead->bHasContact && Ally->bAlerted && !Ally->bHasContact,
                    TEXT("a confirmed sighting recruits the second acolyte"));
                Place({2100.,0.,98.15},0.);
                Ally->UpdateEnemy(.35f,this);
                Pose(Lead.Get(),Report,-90.);
                Lead->UpdateEnemy(.3f,this);
                Lead->UpdateEnemy(1.1f,this);
                PartyId=Lead->SearchPartyId();
                Check(PartyId && Lead->bFanningOut && Lead->IsSearchLeader() && Lead->bRecognizedPlayer &&
                    !Lead->bHasContact && !Lead->Awareness && Ally->bSearching && Ally->SearchPartyId()==PartyId,
                    TEXT("the recognized player is out of sight and both acolytes are searching"));
                Pose(Ally.Get(),{-900.,0.,98.15},0.);
            }
            if (Trial==7)
            {
                Pose(Lead.Get(),{-700.,0.,98.15},180.);
                Place({-1120.,0.,98.15},0.);
            }
            else if (Trial==8)
            {
                // Capture 16:29:49, game time 13.5695. stealth was pressed 5 ms
                // after this sample while the lead was walking away.
                Place({-1659.104,-647.758,98.15},-136.17);
                Pose(Lead.Get(),{-1767.890,-734.215,98.15},-113.58);
                Pose(Ally.Get(),{369.055,-1377.911,98.15},-175.59);
                Lead->SearchGoal={-1935.,-1117.,98.};
                Lead->SearchVia=FVector::ZeroVector;
                Lead->GetCharacterMovement()->Velocity={-94.023,-215.371,0.};
                Check(FMath::Abs(GetDistanceTo(Lead.Get())-139.)<.1 && !Lead->bAlerted,
                    TEXT("recorded rear position is inside unaided knife range"));
                Remaining=Lead->SearchSecondsLeft();
                Ally->UpdatePartyCommunication(.01f);
                Check(Ally->IsSearchLeader() && Ally->SearchPartyId()!=PartyId &&
                    Ally->SearchSecondsLeft()==Remaining,TEXT("the distant helper keeps the existing deadline"));
                PartyId=Ally->SearchPartyId();
            }
            else
            {
                Place({2100.,0.,98.15},0.);
                Pose(Ally.Get(),Ally->ApproachPoint,-90.);
                Ally->UpdateEnemy(.05f,this);
                Ally->UpdateEnemy(1.1f,this);
                Check(Ally->bFanningOut && !Ally->bInspecting && !Ally->bScanning,
                    TEXT("the successor starts walking its inherited search"));
                Place({-1100.,0.,98.15},0.);
                Pose(Ally.Get(),{-930.,0.,98.15},0.);
                Ally->SearchGoal={-450.,0.,98.15};
                Ally->SearchVia=FVector::ZeroVector;
                Ally->GetCharacterMovement()->Velocity={235.,0.,0.};
            }
            Start=Now;
            PatrolStart=Target->GetActorLocation();
            Origin=GetActorLocation();
            Commit=-1.;
            bCrouchedStance=Trial!=8;
            bChanged=bStepped=false;
            bContinuous=true;
            if (Trial!=7)
            {
                Target->GetCharacterMovement()->MaxWalkSpeed=235.f;
                Target->AddMovementInput(Target->GetVelocity().GetSafeNormal2D(),1.f,true);
                Target->SetActorTickEnabled(true);
            }
            Check(Target->bSearching && GetStealthTarget()==Target,TEXT("rear prompt available on the searching acolyte"));
            Tap(Trial==8 ? EKeys::LeftMouseButton : EKeys::Gamepad_RightShoulder);
            return;
        }
        // Only the victim ticks in this replay. Advance the separated helper's clock too.
        if (Trial==8) Ally->AdvanceSearchClock(GetWorld()->GetDeltaSeconds());
        if (IsApproaching())
        {
            bStepped=true;
            bContinuous &= !Target->IsHeld() && Target->IsAlive() && !IsInvulnerable();
            if (Trial==7 && !bChanged && GetActorLocation().X>Origin.X+12.)
            {
                Lead->UpdateEnemy(.01f,this);
                bChanged=true;
                Check(Lead->bHasContact && Ally->IsListening() && Ally->bAlerted && !Ally->bHasContact,
                    TEXT("a new sighting warns the target during the step"));
            }
            return;
        }
        if (Trial==7)
        {
            if (Now-Start<.4) return;
            Check(bStepped && bChanged && bContinuous && Action==EOrcenAction::Idle &&
                !Ally->IsHeld() && Ally->IsAlive() && !GetStealthTarget() &&
                GetActorLocation().X<Origin.X+45.,TEXT("an incoming call aborts the step and pursuit still denies the grab"));
            Ally->UpdateEnemy(.35f,this);
            Check(Ally->bAlerted && !Ally->IsListening() && !GetStealthTarget(),
                TEXT("a blind pursuer cannot be ambushed after processing the call"));
            Lead->EndSearch();
            ResetGuard(Lead.Get());
            ResetGuard(Ally.Get());
        }
        else
        {
            if (Commit<0. && Action==EOrcenAction::Stealth)
            {
                Commit=Now;
                const double Travel=FVector::Dist2D(PatrolStart,Target->GetActorLocation());
                Check(Target->IsHeld() && GetDistanceTo(Target)<=OrcenTuning().StealthReach+.1 &&
                    (Trial==8 ? !bStepped : bStepped && Travel>25. && Commit-Start<.5),
                    Trial==8 ? TEXT("one standing mouse attack grabs the moving searcher inside ordinary reach") :
                    TEXT("RB catches the moving searcher only after the assisted step reaches ordinary range"));
            }
            if (Now-Start<2.1) return;
            Check(Commit>0. && bContinuous && !Target->IsAlive() && Action==EOrcenAction::Idle,
                TEXT("unseen rear attack completes on the searching acolyte"));
            if (Trial==8)
                Check(Ally->IsSearchLeader() && Ally->SearchPartyId()==PartyId && Ally->bSearching &&
                    !Ally->bHasContact && !Ally->bRecognizedPlayer && Ally->SearchSecondsLeft()>0.f && Ally->SearchSecondsLeft()<Remaining-.75f,
                    TEXT("the surviving helper inherits the same search without an automatic sighting"));
        }
        Start=-1.;
        if (++Trial>9) Finish();
        return;
    }
    const bool bKnife = Trial>=4;
    const bool bAbort = Trial==1 || Trial==4 || Trial==5;
    if (Start<0.)
    {
        Start=Now;
        bChanged=bStepped=false;
        Press=Commit=-1.;
        bCrouchedStance=bKnife;
        Guard->SetActorLocation({1700,0,98.15});
        if (Trial<=1) Place({-1420.,34.,98.15},90.);
        if (Trial==2) Place({LadderFace+190.,LadderY,98.15},180.);
        if (Trial==3)
        {
            Place({-InnerX-170.,LadderY,DeckZ+98.15},0.);
            Check(!CanClimb(),TEXT("no assisted step off the gallery at a ladder opening"));
            Place({-InnerX-RailWidth-165.,0.,DeckZ+98.15},0.);
        }
        if (bKnife)
        {
            Place({-1260.,0.,98.15},0.);
            if (Trial==4)
                Lead->SetActorLocationAndRotation({-650.,0.,98.15},FRotator::ZeroRotator);
            Guard->SetActorLocationAndRotation({Trial==6 ? -1075. : -1040.,0.,98.15},FRotator::ZeroRotator);
            if (Trial==6)
            {
                Guard->InitializeEnemy(1,{550,0,0});
                Guard->SetActorTickEnabled(true);
            }
        }
        return;
    }
    const FVector Pos=GetActorLocation();
    if (Press<0.)
    {
        if (Now-Start<.25) return;
        const auto Mode=Trial==2 ? M::LadderUp : Trial==3 ? M::Vault : M::Mantle;
        auto Offered=[&] { return bKnife ? GetStealthTarget()==Guard.Get() : AvailableTraversal()==Mode; };
        Check(Offered(),TEXT("prompt available one step outside ordinary reach"));
        auto& Assist=OrcenTuning().ApproachDistance;
        const float Saved=Assist;
        Assist=0.f;
        Check(!Offered(),TEXT("zero approach distance restores strict reach"));
        Assist=Saved;
        if (Trial==4)
        {
            const FVector Near=Guard->GetActorLocation();
            Guard->SetActorLocation(Pos+FVector(OrcenTuning().StealthReach+Assist+1.,0.,0.));
            Check(!Offered(),TEXT("one centimetre past the assisted reach never offers a takedown"));
            Guard->SetActorLocation(Near);
            Guard->bAlerted=true;
            Check(!Offered(),TEXT("extended reach cannot ambush an alerted guard"));
            Guard->bAlerted=false;
        }
        Goal=ClimbTarget();
        if (!Trial)
        {
            Guard->SetActorLocation(Goal);
            Check(!CanClimb(),TEXT("occupied ledge with room to approach still rejects the prompt"));
            Guard->SetActorLocation({1700,0,98.15});
        }
        Origin=Pos;
        PatrolStart=Guard->GetActorLocation();
        Press=Now;
        Tap(bKnife ? (Trial==5 ? EKeys::LeftMouseButton : EKeys::Gamepad_RightShoulder) :
            (Trial%2 ? EKeys::SpaceBar : EKeys::Gamepad_FaceButton_Bottom));
        return;
    }
    const double Travel=FVector::Dist2D(Pos,Origin);
    if (IsApproaching())
    {
        bStepped |= Travel>1.;
        bContinuous &= FMath::Abs(Pos.Z-Origin.Z)<3. && !IsInvulnerable() && !Guard->IsHeld() &&
            Travel<=(Now-Press)*395.+2. && ApproachingStealth()==bKnife;
        if (bAbort && !bChanged && Travel>15.)
        {
            bChanged=true;
            if (Trial==1) Guard->SetActorLocation(Goal);
            if (Trial==4) Guard->SetActorRotation(FRotator(0,180,0));
            if (Trial==5) ReceiveHit(Guard.Get(),9.f,true);
        }
        return;
    }
    if (bAbort)
    {
        if (Now-Press<.55) return;
        Check(bChanged && Action==EOrcenAction::Idle && Guard->IsAlive() && !Guard->IsHeld() &&
            Travel<45. && Pos.Z<101. && (Trial!=5 || HP==MaxHP-9.f),
            TEXT("blocked exit, turning target or incoming damage cancels the approach"));
        if (bKnife)
        {
            Check(!bCrouchedStance && Guard->bAlerted && Guard->bHasContact && Guard->bRecognizedPlayer &&
                Guard->LastKnown.Equals(Pos,1.) && !GetStealthTarget(),
                TEXT("surviving target recognizes the attacker at the failed step"));
            if (Trial==4)
            {
                Check(Lead->IsListening() && Lead->bAlerted && !Lead->bHasContact && !Lead->bRecognizedPlayer &&
                    Lead->SearchPartyId()==Guard->SearchPartyId() && Lead->LastKnown.Equals(Pos,1.) &&
                    !Ally->bAlerted && !Ally->bRecognizedPlayer,
                    TEXT("nearby guard receives the normal call without personal recognition"));
                Place({-1580.,0.,98.15},0.);
                Lead->UpdateEnemy(OrcenTuning().ChaseReaction+.01f,this);
                Check(!Lead->IsListening() && Lead->bAlerted && !Lead->bHasContact && !Lead->bRecognizedPlayer &&
                    Lead->LastKnown.Equals(Pos,1.),TEXT("listener follows the report without tracking the hidden player"));
                ResetGuard(Lead.Get());
                Lead->SetActorLocation({2150.,200.,DeckZ+98.15});
            }
            ResetGuard(Guard.Get());
        }
    }
    else
    {
        if (Commit<0. && (IsClimbing() || Action==EOrcenAction::Stealth))
        {
            Commit=Now;
            UE_LOG(LogTemp,Display,TEXT("Approach trial %d took %.3f s over %.1f cm"),Trial,Commit-Press,Travel);
            Check(Travel>35. && Travel<=(bKnife ? 108. : 76.) && Commit-Press<.45,
                TEXT("bounded step connects directly to the original action"));
            if (bKnife)
                Check(Guard->IsHeld() && GetDistanceTo(Guard.Get())<=OrcenTuning().StealthReach+.1 &&
                    Guard->GetActorLocation().X>PatrolStart.X+8. && ActionRemaining()>1.29f,
                    TEXT("moving guard patrols freely until held within ordinary takedown range"));
        }
        if (Trial==2 && Commit>0.)
        {
            if (!bClimbKey && Now-Commit>.85)
            {
                Check(IsOnLadder() && LadderInput()==0.f && LadderProgress()>.05f && LadderProgress()<.25f,
                    TEXT("assisted step reaches a low handhold and waits for movement"));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Pressed,1.f));
                bClimbKey=true;
            }
            if (bClimbKey && (!IsOnLadder() || Now-Press>=5.))
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W,IE_Released,0.f));
        }
        if (Now-Press<5. && (Commit<0. || Action!=EOrcenAction::Idle || IsAirborne())) return;
        Check(Commit>0. && (bKnife ? !Guard->IsAlive() : Pos.Equals(Goal,10.)),
            Trial==2 ? TEXT("forward input carries the assisted mount to the gallery") :
            TEXT("single early input completes the action"));
    }
    Check(bStepped && bContinuous,TEXT("visible swept movement without immunity or a premature hold"));
    Start=-1.;
    ++Trial;
}
#endif
