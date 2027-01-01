#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenVisuals.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVision.h"
#include "Components/BoxComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "InputKeyEventArgs.h"
#include "Misc/Paths.h"

void AOrcenFighter::RunGalleryTest()
{
    using namespace OrcenGallery;
    static int32 Frame = 0, Failures = 0, Stage = 0;
    static bool bFlight = false, bWalked = true;
    static float StartTime = -1.f, CrossingStart = -1.f;
    if (++Frame < 8) return;
    auto Check = [](bool bPass, const TCHAR* What)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_GALLERY_TEST %s %s"), bPass ? TEXT("ok") : TEXT("FAIL"),What);
    };
    AOrcenFighter* G[8] = {};
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (It->GuardId > 0 && It->GuardId <= 7) G[It->GuardId] = *It;
    auto Finish = []()
    {
        UE_LOG(LogTemp,Display,TEXT("ORCEN_GALLERY_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"), Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
    };
    if (!G[6]) { Check(false,TEXT("gallery sentry available")); Finish(); return; }
    auto* Visuals = FindComponentByClass<UOrcenVisuals>();
    auto Settle = [&](bool Duck)
    {
        bCrouchedStance = Duck;
        // These sight checks run between frames. Sample the new pose before tracing.
        Visuals->TickComponent(.25f,LEVELTICK_All,nullptr);
    };
    if (Frame == 8)
    {
        // 09:50:47, 7.04 s. Sentry II recognized the motionless player on
        // the west rungs from 3.05 m away, before a pull-over or strike.
        {
            auto* Sentry = G[6];
            const FTransform Post = Sentry->GetActorTransform();
            const FVector Distant(-2155.,.315,DeckZ+GalleryStandOffset);
            SetActorLocationAndRotation(LadderFoot(),FRotator(0.,180.,0.));
            GetCharacterMovement()->StopMovementImmediately();
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Settle(true);
            const bool bMounted = TryClimb(-FVector::ForwardVector) && IsOnLadder();
            Check(bMounted,TEXT("mount the west ladder for the captured concealment check"));
            if (bMounted)
            {
                auto Hold = [&](float Phase, double Z)
                {
                    bLadderMounting = false;
                    LadderPhase = Phase;
                    LadderMotion = 0.f;
                    SetActorLocation({RungX,LadderY,Z});
                    Settle(true);
                };
                auto LookFrom = [&](FVector From)
                {
                    Sentry->SetActorLocationAndRotation(From,(GetActorLocation()-From).GetSafeNormal2D().Rotation());
                };
                const auto* Body = FindComponentByClass<UPoseableMeshComponent>();
                auto CheckGrip = [&](double LowerBar, double UpperBar, const TCHAR* Reason)
                {
                    const FVector Left = Body ? Body->GetSocketLocation(TEXT("hand_l")) : FVector::ZeroVector;
                    const FVector Right = Body ? Body->GetSocketLocation(TEXT("hand_r")) : FVector::ZeroVector;
                    // The brass instance is 8 x 95 x 7 cm, with its front face
                    // at LadderFace. The wrist joint sits just out from the palm.
                    auto AtBar = [](FVector Wrist, double BarZ)
                    {
                        return Wrist.X >= LadderFace-4. && Wrist.X <= LadderFace+16. &&
                            FMath::Abs(Wrist.Y-LadderY) <= 47.5 && FMath::Abs(Wrist.Z-BarZ) <= 9.;
                    };
                    const double Crown = Body ? Body->GetSocketLocation(TEXT("head")).Z+17. : 0.;
                    UE_LOG(LogTemp,Display,TEXT("Ladder grip %.4f on bars %.0f / %.0f cm left %s right %s crown %.2f cm"),
                        LadderProgress(),LowerBar,UpperBar,*Left.ToString(),*Right.ToString(),Crown);
                    const bool bGripping = (AtBar(Left,LowerBar) && AtBar(Right,UpperBar)) ||
                        (AtBar(Left,UpperBar) && AtBar(Right,LowerBar));
                    Check(Body && bGripping && Left.Y > LadderY && Right.Y < LadderY && Crown <= DeckZ,Reason);
                };
                const float LowerHold = .50f;
                Hold(LowerHold,GalleryStandOffset+(DeckZ+LipClearance)*(LowerHold-.1)/.74);
                CheckGrip(DeckZ-RungSpacing,DeckZ-RungSpacing,TEXT("one rung down, both wrists can hold the penultimate bar"));
                Hold(.5446f,354.118);
                LookFrom(Distant);
                {
                    TGuardValue<float> Solo(OrcenTuning().AlertRadius,0.f);
                    Sentry->UpdateEnemy(2.f*OrcenTuning().DetectTime+.05f,this);
                }
                Check(!Sentry->HasSight(this) && !Sentry->bHasContact && !Sentry->bRecognizedPlayer && Sentry->Awareness==0.f,
                    TEXT("a crouched hold gives the recorded distant sentry neither sight nor suspicion"));
                Settle(false);
                Check(Sentry->HasSight(this),TEXT("standing on the same rung exposes the player from the recorded position"));
                Settle(true);
                LookFrom(LadderTop()-FVector(80.,0.,0.));
                Check(Sentry->HasSight(this),TEXT("a sentry close enough to look down the opening sees the crouched climber"));
                LookFrom(LadderFoot()+FVector(260.,0.,0.));
                Check(Sentry->HasSight(this),TEXT("the crouched rung hold stays visible from the unobstructed floor below"));
                Sentry->SetActorLocation(LadderFoot());
                FOrcenClimb Up;
                const bool bJoined = Sentry->FindGalleryMove(LadderFoot(),-FVector::ForwardVector,Up);
                if (bJoined)
                {
                    Sentry->CommitClimb(Up);
                    Sentry->AdvanceLadder(.8f);
                }
                Check(bJoined && Sentry->IsOnLadder() && Sentry->LadderProgress()>=.15f && Sentry->HasSight(this),
                    TEXT("two climbers can see each other on the same rungs"));
                Sentry->SetAction(EOrcenAction::Idle);
                Sentry->GetCharacterMovement()->SetMovementMode(MOVE_Walking);

                Hold(.5838f,376.67);
                CheckGrip(DeckZ-RungSpacing,DeckZ,TEXT("at the middle pause the wrists rest on adjacent bars"));
                Hold(.6241f,399.85);
                LookFrom(Distant);
                CheckGrip(DeckZ,DeckZ,TEXT("at the recorded pause both wrists grip the top bar and the crown stays below the deck"));
                Check(!Sentry->HasSight(this),TEXT("the top-bar hold at the recorded pause stays concealed"));
                const float UpperGrip = .68f;
                Hold(UpperGrip,GalleryStandOffset+(DeckZ+LipClearance)*(UpperGrip-.1)/.74);
                LookFrom(Distant);
                CheckGrip(DeckZ,DeckZ,TEXT("both wrists stay on the top bar through the last upper grip without lifting the crown"));
                Check(!Sentry->HasSight(this),TEXT("the last upper grip stays concealed before dismount or strike"));
                LookFrom(LadderTop());
                BeginLadderAttack();
                LookFrom(Distant);
                Check(IsLadderAttacking() && bCrouchedStance && Sentry->HasSight(this),
                    TEXT("beginning a ladder strike exposes the player before the impact"));
                if (IsLadderAttacking()) AdvanceLadderFight(1.f);

                auto* PC = CastChecked<APlayerController>(GetController());
                auto Drive = [PC](float Axis)
                {
                    PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::Gamepad_LeftY,IE_Axis,Axis,1));
                    // These two inputs are synthetic and run within one world tick.
                    PC->PlayerInput->ProcessInputStack({},.02f,false);
                };
                Drive(1.f);
                AdvanceLadder(.02f);
                Drive(0.f);
                Check(IsOnLadder() && LadderExit>0 && bCrouchedStance && Sentry->HasSight(this),
                    TEXT("committing to the upper dismount exposes the player before reaching the deck"));
            }
            Sentry->LeaveSearch();
            Sentry->Awareness = 0.f;
            Sentry->bRecognizedPlayer = false;
            Sentry->ConsumeMovementInputVector();
            Sentry->SetActorTransform(Post);
            SetAction(EOrcenAction::Idle);
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Settle(false);
        }
        // 21:20:45, 19.13–19.53 s. Acolyte II on the south gallery
        // glimpsed the moving player's crown across two solid rail spans.
        if (auto* Patrol = G[5])
        {
            const FTransform Saved = Patrol->GetActorTransform();
            const FVector South(-880.603,-1495.,518.15);
            const FVector West(-2043.224,-953.377,518.15);
            const FRotator Look(0.,155.02,0.);
            Patrol->SetActorLocationAndRotation(South,Look);
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            GetCharacterMovement()->StopMovementImmediately();
            SetActorLocationAndRotation(West,FRotator(0.,-36.81,0.));
            Settle(true);
            auto Hidden = [&](FVector At, FVector Velocity, double FacingYaw, float Dt)
            {
                SetActorLocationAndRotation(At,FRotator(0.,FacingYaw,0.));
                GetCharacterMovement()->Velocity = Velocity;
                Visuals->TickComponent(Dt,LEVELTICK_All,nullptr);
                Patrol->SetActorRotation(Look);
                const bool bClear = Patrol->HasSight(this);
                Patrol->UpdateEnemy(Dt,this);
                return !bClear && Patrol->Awareness==0.f && !Patrol->bHasContact && !Patrol->bRecognizedPlayer;
            };
            bool bCovered = Hidden({-2067.762,-935.010,518.15},{54.303,-40.646,0.},-47.68,.10f);
            bCovered &= Hidden({-2056.815,-943.204,518.15},{129.914,-97.241,0.},-36.81,.101f);
            bCovered &= Hidden(West,{137.583,-102.981,0.},-36.81,.100f);
            bCovered &= Hidden({-2043.003,-969.364,518.15},{0.,-171.568,0.},-36.81,.100f);
            bCovered &= Hidden({-2043.003,-983.697,518.15},{0.,-56.366,0.},-36.81,.102f);
            Check(bCovered,TEXT("recorded crouched approach along the west rail gives no glimpse across the courtyard"));
            for (bool Fast : {false,true})
            {
                bSprinting = Fast;
                const double Speed = Fast ? OrcenTuning().CrouchSprintSpeed : OrcenTuning().CrouchSpeed;
                const float Dt = GetWorld()->GetDeltaSeconds();
                bool bConcealed = true;
                for (double Y=-800.; Y>-1300.; Y-=Speed*Dt)
                    bConcealed &= Hidden({-2043.01,Y,518.15},{0.,-Speed,0.},-90.,Dt);
                Check(bConcealed, Fast ? TEXT("crouched sprint stays hidden along five metres of solid rail") :
                    TEXT("crouched walk stays hidden along five metres of solid rail"));
            }
            bSprinting = false;
            GetCharacterMovement()->StopMovementImmediately();
            SetActorLocation(West);
            Settle(true);
            Patrol->SetActorLocation({-2070.,-550.,518.15});
            Check(Patrol->HasSight(this),TEXT("same walkway without an intervening rail exposes the crouched player"));
            Patrol->SetActorLocationAndRotation(South,Look);
            Settle(false);
            Patrol->UpdateEnemy(.2f,this);
            Check(Patrol->HasSight(this) && Patrol->Awareness>0.f,
                TEXT("standing up at the recorded spot exposes the player across the courtyard"));
            Patrol->SetActorTransform(Saved);
            Patrol->ConsumeMovementInputVector();
            Patrol->Awareness = 0.f;
        }
        // 22:31:08 and 22:31:22 overlap as the acolyte sees movement
        // across the tomb, then identifies the player near its corner.
        if (auto* Guard = G[2])
        {
            const FTransform Saved = Guard->GetActorTransform();
            Guard->SetActorLocationAndRotation({-339.9,-933.7,98.15},FRotator(0.,163.8,0.));
            SetActorLocationAndRotation({-1619.,-562.,98.15},FRotator(0.,58.5,0.));
            Settle(true);
            Check(!Guard->HasSight(this),TEXT("the recorded pause at the tomb stays concealed"));
            Settle(false);
            Check(Guard->HasSight(this),TEXT("standing exposes a head over the same tomb"));
            for (bool Fast : {false,true})
            {
                bSprinting = Fast;
                const double Speed = Fast ? OrcenTuning().CrouchSprintSpeed : OrcenTuning().CrouchSpeed;
                const float Dt = GetWorld()->GetDeltaSeconds();
                Settle(true);
                bool bHidden = true;
                for (int32 FrameIndex=0; FrameIndex<100; ++FrameIndex)
                {
                    const double Phase = FrameIndex*Speed*Dt/20.;
                    const double Y = -526. + 20.*FMath::Sin(Phase);
                    SetActorLocationAndRotation({-1619.,Y,98.15},FRotator(0.,-31.55,0.));
                    GetCharacterMovement()->Velocity = FVector(0.,Speed*FMath::Cos(Phase),0.);
                    Visuals->TickComponent(Dt,LEVELTICK_All,nullptr);
                    bHidden &= !Guard->HasSight(this);
                }
                Check(bHidden,Fast ? TEXT("crouch sprint stays below the tomb cap") :
                    TEXT("crouch walking stays below the tomb cap"));
            }
            bSprinting = false;
            GetCharacterMovement()->StopMovementImmediately();
            Settle(false);
            Guard->SetActorTransform(Saved);
        }
        // Capture 16:11:31. Trace the same ground observer and gallery
        // positions at several heights independently of the AI policy.
        const auto Query=OrcenCoverage::SightQuery(GetWorld());
        auto RayCheck=[&](double Time,FVector Ground,FVector Standing)
        {
            const FVector Eye=Ground+FVector(0.,0.,50.);
            auto Trace=[&](int32 Height,FHitResult& Hit)
            {
                return GetWorld()->LineTraceSingleByChannel(Hit,Eye,Standing+FVector(0.,0.,Height),
                    ECC_Visibility,Query);
            };
            FHitResult Torso,Head,Probe;
            const bool Covered=Trace(0,Torso) && Trace(58,Head);
            int32 First=0;
            while (First<=120 && Trace(First,Probe)) ++First;
            UE_LOG(LogTemp,Display,TEXT("Gallery sight %.2f s: crouch hit %s standing +58 hit %s first clear +%d cm"),
                Time,*Torso.ImpactPoint.ToString(),*Head.ImpactPoint.ToString(),First);
            const double Fraction=(-InnerY-Eye.Y)/(Standing.Y-Eye.Y);
            const double Expected=Eye.Z+(DeckZ+RailHeight-Eye.Z)/Fraction-Standing.Z;
            Check(Covered && FMath::Abs(Head.ImpactPoint.Y+InnerY)<.5 && FMath::Abs(First-Expected)<=1.1 &&
                Trace(78,Probe),TEXT("a steep ground angle hides even the crown behind the solid coping"));
        };
        RayCheck(39.66,{168.606,-990.855,98.15},{-777.649,-1493.001,518.15});
        RayCheck(42.80,{-148.978,-955.171,98.15},{-960.061,-1493.001,518.15});
        RayCheck(46.45,{-519.198,-913.573,98.15},{-960.061,-1493.001,518.15});
        RayCheck(46.52,{-526.478,-912.755,98.15},{-960.061,-1493.001,518.15});
        if (G[2] && G[1] && G[4])
        {
            auto* Watcher=G[2];
            // West gallery, well clear of the ladder slot. The head is
            // visible above the coping but a whole bolt cannot clear it.
            const FVector Ground(-750.,80.,98.15), Balcony(-2043.01,80.,518.15);
            const FRotator Facing(0.,180.,0.);
            SetActorLocation(Balcony);
            // At 120 Hz the staged actor can still be falling from spawn
            // on frame eight. The recorded player was standing still.
            GetCharacterMovement()->StopMovementImmediately();
            GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Watcher->SetActorLocationAndRotation(Ground,Facing);
            Watcher->InitializeEnemy(2,FVector::ZeroVector);
            const FVector Prior=Watcher->LastSeenLocation();
            Watcher->UpdateEnemy(.75f,this);
            Check(!Watcher->HasSight(this) && !Watcher->HasMeleePath(this) &&
                FMath::IsNearlyEqual(Watcher->Awareness,.5f,.001f) && !Watcher->bHasContact &&
                !Watcher->bRecognizedPlayer && !G[1]->bAlerted && Watcher->LastSeenLocation().Equals(Prior),
                TEXT("upper head alone builds half suspicion in 0.75 s without identification or calling"));
            Settle(true);
            Watcher->UpdateEnemy(.05f,this);
            Check(Watcher->Awareness==0.f && !Watcher->bHasContact,TEXT("ducking behind the rail cancels the glimpse"));
            Settle(false);
            Watcher->UpdateEnemy(.6f,this);
            SetActorLocation(Balcony-FVector(120.,0,0));
            Watcher->UpdateEnemy(.05f,this);
            Check(Watcher->Awareness==0.f && !Watcher->bHasContact,TEXT("stepping away from the rail puts the entire head behind stone"));
            SetActorLocation(Balcony);
            Watcher->SetActorRotation(FRotator::ZeroRotator);
            Watcher->UpdateEnemy(.05f,this);
            Check(Watcher->Awareness==0.f,TEXT("the elevated sample never bypasses facing"));
            Watcher->SetActorRotation(Facing);
            Watcher->UpdateEnemy(1.49f,this);
            Check(!Watcher->bHasContact && !G[1]->bAlerted && Watcher->Awareness>.98f,
                TEXT("a sustained partial sighting stays private before threshold"));
            Watcher->UpdateEnemy(.01f,this);
            Check(Watcher->bHasContact && G[1]->bAlerted && !G[1]->bHasContact && Watcher->LastSeenLocation().Equals(Balcony),
                TEXT("1.5 seconds of uninterrupted head visibility identifies the player and issues a normal call"));
            Settle(true);
            Watcher->UpdateEnemy(.05f,this);
            Check(!Watcher->bHasContact && Watcher->Awareness==0.f,TEXT("recognition cannot follow a hidden player"));
            Settle(false);
            Watcher->SetActorRotation(Facing);
            Watcher->UpdateEnemy(.01f,this);
            Check(Watcher->bHasContact,TEXT("a known standing player can be recognized again immediately"));
            Watcher->EndSearch();
            Watcher->SetActorLocation({-526.478,-912.755,98.15});
            auto* Caster=G[4];
            Caster->SetActorLocationAndRotation(Ground,Facing);
            Caster->UpdateEnemy(1.51f,this);
            Check(Caster->bHasContact && !Caster->IsWindup() && !Caster->HasSight(this),
                TEXT("a glimpse over the solid rail cannot grant a shot without clearance for a whole bolt"));
            Caster->EndSearch();

            SetActorLocation({-1860.,0.,98.15});
            Caster->SetActorLocationAndRotation({-1260.,0.,98.15},FRotator(0.,180.,0.));
            Caster->UpdateEnemy(.55f,this);
            Caster->Advance(.75f,this);
            GetCharacterMovement()->Velocity={0.,150.,0.};
            Caster->UpdateEnemy(.10f,this);
            Caster->Advance(.10f,this);
            const FVector Lead=Caster->GetActorForwardVector();
            GetCharacterMovement()->Velocity={0.,-150.,0.};
            Caster->UpdateEnemy(.26f,this);
            Caster->Advance(.26f,this);
            Check(Lead.Y>.15 && Caster->BoltTime>0.f && Caster->BoltVelocity.GetSafeNormal().Equals(Lead,.001),
                TEXT("level aim leads a moving player and stays locked through a late reversal"));
            Caster->StepMagic(2.2f);
            GetCharacterMovement()->StopMovementImmediately();
            Caster->EndSearch();

            // Fire across the aisle. The upper bolt should meet the next
            // guard, whereas the lower one must hit the player first.
            const FVector SavedWatcher=Watcher->GetActorLocation();
            auto CheckLane = [&](FVector From, FVector To, FVector Between, const TCHAR* Reason)
            {
                SetActorLocation(To);
                Watcher->SetActorLocation(Between);
                Caster->SetActorLocationAndRotation(From,(To-From).GetSafeNormal2D().Rotation());
                Caster->SetAction(EOrcenAction::Idle);
                Caster->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                Caster->ConsumeMovementInputVector();
                Caster->UpdateEnemy(.6f,this);
                const bool bHeld = Caster->bHasContact && !Caster->IsWindup() && Caster->BoltTime<=0.f;
                const FVector Sidestep = Caster->GetPendingMovementInputVector();
                if (StairSide(From))
                    Check(Sidestep.IsNearlyZero(),TEXT("caster stays on the flight when a sidestep would cross the railing"));
                else
                    Check(FMath::Abs(Sidestep.GetSafeNormal2D().Y)>.99 &&
                        Caster->GetActorForwardVector().Dot(Sidestep.GetSafeNormal2D())>.99,
                        TEXT("caster turns to run into a clear lateral lane around an ally in the open aisle"));
                // With identical static geometry a clear lane must permit
                // the cast. Move the ally back in after the final lock.
                Watcher->SetActorLocation(SavedWatcher);
                Caster->EndSearch();
                Caster->ConsumeMovementInputVector();
                Caster->SetActorRotation((To-From).GetSafeNormal2D().Rotation());
                Caster->UpdateEnemy(.1f,this);
                Caster->Advance(.9f,this);
                const bool bCommitted = Caster->IsWindup() && Caster->ActionRemaining()<.3f;
                Watcher->SetActorLocation(Between);
                Caster->Advance(.21f,this);
                Check(bHeld && bCommitted && Caster->Action==EOrcenAction::Recovery &&
                    Caster->BoltTime<=0.f && Watcher->HP==Watcher->MaxHP && HP==MaxHP, Reason);
                Caster->EndSearch();
            };
            auto TreadPoint = [](double X)
            {
                const FVector At(X,-StairY,GalleryStandOffset);
                return At + FVector(0.,0.,StairHeight(At));
            };
            CheckLane(TreadPoint(560.),TreadPoint(-40.),TreadPoint(260.),
                TEXT("on stairs the caster holds a blocked shot and cancels a late friendly interception"));
            CheckLane({-1260.,0.,98.15},{-1860.,0.,98.15},{-1560.,0.,98.15},
                TEXT("in the aisle the caster holds a blocked shot and cancels a late friendly interception"));
            Watcher->SetActorLocation({-2050.,0.,98.15});
            const float Before=Watcher->HP, Damage=OrcenTuning().Enemies[3].Damage;
            auto Shoot=[&]()
            {
                Caster->SetActorRotation(FRotator(0.,180.,0.));
                Caster->SetAction(EOrcenAction::Idle);
                Caster->UpdateEnemy(1.1f,this);
                Caster->UpdateEnemy(.1f,this);
                Caster->Advance(1.11f,this);
                return Caster->BoltTime>0.f;
            };
            const bool bHigh=Shoot() && FMath::Abs(Caster->BoltVelocity.Z)<1.;
            ToggleCrouch();
            for (int I=0; I<10; ++I)
            {
                Visuals->TickComponent(.02f,LEVELTICK_All,nullptr);
                Caster->StepMagic(.02f);
            }
            Caster->StepMagic(1.f);
            Check(bHigh && HP==MaxHP && Watcher->HP==Before-Damage && Caster->BoltTime<=0.f,
                TEXT("ducking after release lets a level shot pass overhead and hit a guard"));
            const bool bLow=Shoot() && Caster->BoltVelocity.Z<0.;
            Caster->StepMagic(1.f);
            Check(bLow && HP==MaxHP-Damage && Watcher->HP==Before-Damage && Caster->BoltTime<=0.f,
                TEXT("a caster tracking the crouch instead hits the low player before the guard"));
            Watcher->SetActorLocation(SavedWatcher);
            Watcher->SetAction(EOrcenAction::Idle);
            Watcher->HP=Before;
            Caster->EndSearch();
            HP=MaxHP;
            SetAction(EOrcenAction::Idle);
            Settle(false);

            // 22:40:52, encounter two. The caster used to walk out of sight
            // trying to close to flat-ground range, then climb into the knife.
            const FVector WestGate(-711.581,-121.723,98.15), Landing(-2108.952,LadderY,518.15);
            auto CastUp=[&](FVector From, bool bDuck, bool bLong = false)
            {
                Caster->SetActorLocationAndRotation(From,(GetActorLocation()-From).GetSafeNormal2D().Rotation());
                Caster->InitializeEnemy(4,FVector::ZeroVector);
                Caster->SetAction(EOrcenAction::Idle);
                Caster->ConsumeMovementInputVector();
                const float Observation=OrcenTuning().DetectTime+.05f;
                Caster->UpdateEnemy(Observation,this);
                bool bAcquiredAtLongRate = true;
                if (bLong)
                {
                    const auto View=OrcenVision::Evaluate(Caster->GetActorForwardVector(),GetActorLocation()-From);
                    bAcquiredAtLongRate = View.Rate>0.f && !View.bFocused && !Caster->bHasContact &&
                        Caster->Awareness>0.f && !Caster->IsWindup() && Caster->GetPendingMovementInputVector().IsNearlyZero();
                    if (bAcquiredAtLongRate) Caster->UpdateEnemy(Observation/View.Rate-Observation,this);
                }
                const bool bHeldGround=Caster->IsWindup() && Caster->GetPendingMovementInputVector().IsNearlyZero();
                const float Dt=GetWorld()->GetDeltaSeconds();
                for (float T=0.f; T<2.f && Caster->IsWindup(); T+=Dt)
                {
                    if (bDuck && !bCrouchedStance && Caster->ActionRemaining()<=.30f) ToggleCrouch();
                    if (bDuck) Visuals->TickComponent(Dt,LEVELTICK_All,nullptr);
                    Caster->UpdateEnemy(Dt,this);
                    Caster->Advance(Dt,this);
                }
                const bool bUpward=Caster->BoltTime>0.f && Caster->BoltVelocity.Z>0.;
                for (float T=0.f; T<2.3f && Caster->BoltTime>0.f; T+=Dt) Caster->StepMagic(Dt);
                Caster->EndSearch();
                return bAcquiredAtLongRate && bHeldGround && bUpward && Caster->BoltTime<=0.f;
            };
            SetActorLocation({-2200.,LadderY,518.15});
            Check(CastUp({-1475.,LadderY,98.15},true) && bCrouchedStance && HP==MaxHP,
                TEXT("ducking during the final tell evades the committed high shot through the west opening"));
            SetActorLocation(Landing);
            Settle(false);
            Check(CastUp(WestGate,false,true) && HP==MaxHP-OrcenTuning().Enemies[3].Damage,
                TEXT("caster recognizes at the long vision rate and hits through the west opening without moving"));

            SetAction(EOrcenAction::Idle);
            HP=MaxHP;
            SetActorLocation(LadderTop());
            const bool bMounted=TryClimb(FVector::ForwardVector);
            for (int32 I=0; bMounted && I<33; ++I) AdvanceLadder(LadderSeconds*.01f);
            Watcher->SetActorLocation(LadderFoot());
            FOrcenClimb Up;
            if (Watcher->FindGalleryMove(LadderFoot(),-FVector::ForwardVector,Up))
            {
                Watcher->CommitClimb(Up);
                for (int32 I=0; I<20; ++I) Watcher->AdvanceLadder(.01f*LadderSeconds);
            }
            Caster->SetActorLocationAndRotation({RungX+90.,LadderY,GalleryStandOffset},FRotator(0.,180.,0.));
            Caster->SetAction(EOrcenAction::Idle);
            Caster->UpdateEnemy(.6f,this);
            Check(Watcher->IsOnLadder() && Watcher->LadderProgress()>.15f &&
                Caster->bHasContact && !Caster->IsWindup() && Caster->BoltTime<=0.f,
                TEXT("an ally climbing the lower rungs blocks a steep shot without hiding the player"));
            Caster->EndSearch();
            Watcher->SetAction(EOrcenAction::Idle);
            Watcher->SetActorLocation(SavedWatcher);
            Watcher->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Check(bMounted && IsOnLadder() && GetActorLocation().Z>420. && CastUp(LadderFoot(),false) &&
                !IsOnLadder() && HP==MaxHP-OrcenTuning().Enemies[3].Damage,
                TEXT("a near-vertical bolt from the foot hits and dislodges a lone climber on the upper rungs"));
            CameraKick=0.f;
        }
        for (double Side : {-1.,1.})
        {
            const FVector A(2180.*Side,1860.,DeckZ+98.), B(2180.,1860.*Side,DeckZ+98.);
            auto Open = [&](FVector From, FVector To)
            {
                return OrcenRoutes::Clear(GetWorld(), From, To) &&
                    !GetWorld()->SweepTestByChannel(From,To,FQuat::Identity,ECC_Camera,FCollisionShape::MakeCapsule(39.f,96.f));
            };
            Check(Open(A, FVector(A.X,-A.Y,A.Z)) && Open(B,FVector(-B.X,B.Y,B.Z)),
                TEXT("full-size capsule traverses gallery corners and outer walkway"));
        }
        Check(G[5] && Contains(G[5]->GetActorLocation()) && Contains(G[6]->GetActorLocation()),
            TEXT("two patrolling guards start on the gallery"));
        for (int32 I : {5,6})
        {
            if (!G[I]) continue;
            SetActorLocation(G[I]->GetActorLocation() - FVector(0.,0.,DeckZ));
            Check(!G[I]->HasSight(this) && !G[I]->HasMeleePath(this),TEXT("solid floor separates actors at matching coordinates"));
        }
        // The open interior of the south gallery is a long way around on
        // foot. A straight line across it still favors the ladder at East.
        auto* Scout = G[6];
        const FVector Origin(-1500.,-800.,98.15);
        const FVector West(-1300.,-1800.,DeckZ+GalleryStandOffset);
        const FVector East = West + FVector(400.,0.,0.);
        Scout->SetActorLocation(Origin);
        Scout->GetCharacterMovement()->StopMovementImmediately();
        auto Route = [&](FVector Goal, float Speed=300.f, float Dt=.01f)
        {
            Scout->GalleryRoute(Goal,Speed,Dt);
            return Scout->ActivePassage;
        };
        const double Around = TravelDistance(GetWorld(),Origin,East,300.);
        const double Direct = TravelLowerBound(Origin,East,300.);
        Check(!OrcenRoutes::Clear(GetWorld(),LadderTop(),East) && Around > Direct+300. && Around < 5000.,
            TEXT("cross-floor routes include the walk around the open courtyard"));
        Check(Route(West)==ViaLadder && Route(East)==-1 && Route(West)==ViaLadder,
            TEXT("a four metre target move switches between the ladder and the faster south stair"));

        // Locate the crossover with no velocity, then replay tiny changes
        // around it while moving toward the ladder. Turning around costs
        // time, but a larger saving must still prompt an immediate switch.
        FVector Left = West, Right = East;
        for (int32 I=0; I<10; ++I)
        {
            const FVector Mid = (Left+Right)*.5;
            if (Route(Mid)==ViaLadder) Left=Mid;
            else Right=Mid;
        }
        const bool bBoundary = Route(Right)==-1 && Route(Left)==ViaLadder;
        Scout->GetCharacterMovement()->Velocity = (LadderFoot()-Origin).GetSafeNormal2D()*300.;
        bool bStable = bBoundary;
        for (int32 I=0; I<8; ++I) bStable &= Route(I%2 ? Left : Right)==ViaLadder;
        Check(bStable && Route(East)==-1,TEXT("minor target jitter avoids a reversal but a worthwhile detour wins"));
        Scout->GetCharacterMovement()->StopMovementImmediately();

        const FVector Middle = FMath::Lerp(West,East,.25);
        Check(Route(Middle)==ViaLadder && Route(Middle,610.f)==-1,
            TEXT("a faster runner benefits more from the stairs at the same target"));
        const bool bSouth = Route(East)==-1;
        Scout->SetActorLocation({-1700.,-400.,98.15});
        Check(bSouth && Route(East,300.f,.30f)==ViaLadder,
            TEXT("a changed approach prompts periodic review even with a stationary target"));
        // Populate the normal landing paths first. Now block and reopen
        // the foot without giving the pursuer any new target information.
        auto* Wall = GetWorld()->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Wall);
        Wall->SetRootComponent(Box);
        Box->SetBoxExtent({35.,35.,100.});
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetWorldLocation(LadderFoot());
        Box->RegisterComponent();
        const bool bDiverted = Route(East,300.f,.30f)==-1;
        Wall->Destroy();
        Check(bDiverted && Route(East,300.f,.30f)==ViaLadder,
            TEXT("the same pursuit responds to an obstruction and a reopened ladder"));
        const FVector Foot = StairFoot(1), Top = StairTop(1);
        const double Normal = StairSeconds(Foot,Top,300.);
        Check(StairSeconds(Foot,Top+FVector(400.,0.,0.),300.) > Normal+1. &&
            StairSeconds(Foot,Top+FVector(0.,0.,240.),300.) > Normal &&
            StairSeconds(Foot,(Top+Foot)*.5,300.) < Normal*.6,
            TEXT("stair estimates reflect the run, rise and remaining flight"));
        const FCrossing Taller{ViaLadder,LadderFoot(),LadderTop()+FVector(0,0,RungSpeed)};
        const FCrossing Wider{ViaLadder,LadderFoot(),LadderTop()-FVector(PullOverSpeed,0,0)};
        Check(FMath::IsNearlyEqual(Taller.Seconds(300.)-LadderSeconds,1.,.001) &&
            FMath::IsNearlyEqual(Wider.Seconds(610.)-LadderSeconds,1.,.001),
            TEXT("added ladder height and pull-over distance use their own traversal speeds"));
        for (int32 I = 1; I <= 7; ++I) if (I!=6 && G[I]) G[I]->Destroy();
    }

    auto* Guard = G[6];
    const double Side = Stage == 2 || Stage == 3 ? -1. : 1.;
    const bool bUp = Stage % 2 == 0;
    const bool bLadder = Stage >= 6;
    const FVector Entrance = bUp ? LadderFoot() : LadderTop();
    const FVector Exit = bUp ? LadderTop() : LadderFoot();
    const FVector Away = bUp ? -FVector::ForwardVector : FVector::ForwardVector;
    const FVector High(350.*Side,1495.*Side,DeckZ+98.15), Low(350.*Side,500.*Side,98.15);
    const FVector Report(1450.,1850.,DeckZ+98.15);
    const float Now = GetWorld()->GetTimeSeconds();
    if (Stage == 11)
    {
        // The player is in reach beside the opening. The leader should
        // finish climbing and walk clear even if a swing is available.
        const FVector At = Guard->GetActorLocation();
        const double Opening = FVector::Dist2D(At,LadderTop());
        const bool bClear = !Guard->IsOnLadder() && Contains(At) && Opening >= 78.;
        bWalked &= !Guard->IsLadderAttacking() && !Guard->IsAirborne() &&
            (!Guard->IsWindup() || bClear) && FVector::Dist2D(At,GetActorLocation()) >= 77.9;
        if (!bClear && Now-StartTime < 3.f) return;
        UE_LOG(LogTemp,Display,TEXT("Gallery leader at %s after %.2fs, exit distance %.1f, follower %.3f"),
            *At.ToString(),Now-StartTime,Opening,G[3]->LadderProgress());
        Check(bWalked && bClear && G[3]->LadderProgress()>.45f,
            TEXT("a followed guard clears the landing before attacking a player beside the opening"));
        return Finish();
    }
    if (Stage >= 9)
    {
        // 17:38:59. Four pursuers converge on one opening after the player
        // has cleared it. Mirror the crowded foot on the upper landing.
        constexpr int32 Squad[] = {2,3,5,6};
        struct FPass
        {
            bool bEntered = false, bRungs = false, bExited = false;
            float Stall = 0.f;
        };
        static FPass Pass[8];
        static bool bShared, bSafe, bDirect, bCheckedMouth;
        static double Closest;
        if (StartTime < 0.f)
        {
            const FVector Starts[] = {{-1894,-14,98.15},{-1807,-17,98.15},{-1830,-285,98.15},{-1896,-160.5,98.15}};
            const FVector Above[] = {{-2050,-320,518.15},{-2055,-55,518.15},{-2200,-190,518.15},{-2045,-190,518.15}};
            Guard->EndSearch();
            SetAction(EOrcenAction::Idle);
            HP = MaxHP;
            GetCharacterMovement()->StopMovementImmediately();
            SetActorLocation(bUp ? FVector(-2150,-920,518.15) : FVector(-1100,-190,98.15));
            int32 Index = 0;
            for (int32 Id : Squad)
            {
                const FVector From = bUp ? Starts[Index] : Above[Index];
                ++Index;
                if (!G[Id]) G[Id] = GetWorld()->SpawnActor<AOrcenFighter>(From,FRotator::ZeroRotator);
                auto* F = G[Id];
                if (!F) { Check(false,TEXT("spawn ladder pursuers")); Finish(); return; }
                F->SetAction(EOrcenAction::Idle);
                F->ConsumeMovementInputVector();
                F->GetCharacterMovement()->StopMovementImmediately();
                F->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                F->SetActorLocationAndRotation(From,(Entrance-From).GetSafeNormal2D().Rotation());
                F->GuardId = Id;
                F->InitializeEnemy(Id == 6 ? 1 : Id == 3 ? 3 : 2,FVector::ZeroVector);
                F->bRecognizedPlayer = true;
                Pass[Id] = {};
            }
            for (int32 Id : Squad) G[Id]->Alert(this);
            StartTime = Now;
            Closest = 1000.;
            bShared = bCheckedMouth = false;
            bSafe = bDirect = true;
            return;
        }
        // Keep the chase alive when the first arrivals reach the player
        // before the last follower has dismounted.
        HP = MaxHP;
        auto Clearance = [](FVector Gap)
        {
            // Two upright capsules have 114 cm of combined axial half-length.
            Gap.Z = FMath::Max(0.,FMath::Abs(Gap.Z)-114.);
            return Gap.Size();
        };
        const FVector ExitMouth(RungX,LadderY,GalleryStandOffset+(bUp ? DeckZ+LipClearance : 0.));
        int32 Mounted = 0, Landed = 0;
        for (int32 Id : Squad)
        {
            auto* F = G[Id];
            auto& P = Pass[Id];
            const FVector Pos = F->GetActorLocation();
            if (F->IsOnLadder())
            {
                ++Mounted;
                if (!P.bEntered)
                    UE_LOG(LogTemp,Display,TEXT("Gallery group %d guard %d mounted at %.2fs"),Stage,Id,Now-StartTime);
                P.bEntered = true;
                P.bRungs |= Pos.Z > 220. && Pos.Z < 400.;
                P.Stall = F->LadderBlocked() ? P.Stall + GetWorld()->GetDeltaSeconds() : 0.f;
                bSafe &= P.Stall < 1.f && F->Traversal() == (bUp ? EOrcenTraversal::LadderUp : EOrcenTraversal::LadderDown);
                const bool bOccupiesExit = Clearance(Pos-ExitMouth) < 77.9;
                for (int32 Other : Squad)
                {
                    if (Other == Id) continue;
                    Closest = FMath::Min(Closest,Clearance(Pos-G[Other]->GetActorLocation()));
                    // Entering from the opposite end is unsafe while this
                    // climber's capsule actually occupies the rung mouth.
                    if (bOccupiesExit && !G[Other]->IsOnLadder())
                    {
                        bCheckedMouth = true;
                        bSafe &= !G[Other]->CanJoinLadder(bUp);
                    }
                }
            }
            else if (P.bRungs && FMath::Abs(Pos.Z-Exit.Z)<5.) P.bExited = true;
            if (!P.bEntered) bDirect &= FVector::Dist2D(Pos,Entrance)<450.;
            Landed += P.bExited;
        }
        bShared |= Mounted >= 2;
        if (Landed < 4 && Now-StartTime < 11.5f) return;
        UE_LOG(LogTemp,Display,TEXT("Gallery group %d landed %d after %.2fs, closest %.3f cm"),Stage,Landed,Now-StartTime,Closest);
        for (int32 Id : Squad)
            if (!Pass[Id].bExited)
                UE_LOG(LogTemp,Display,TEXT("Unfinished guard %d at %s via %s blocked %d"),Id,
                    *G[Id]->GetActorLocation().ToString(),*G[Id]->RoutePoint.ToString(),G[Id]->LadderBlocked());
        Check(bShared && bSafe && bCheckedMouth && Closest >= 77.9,
            TEXT("same-direction followers share clear rungs without overlap or a jam and block an occupied mouth"));
        Check(bDirect && Landed == 4,TEXT("all four pursuers take the ladder without diverting to the stairs"));
        if (Stage == 10)
        {
            // Use the actual entry sweep and climb path to put three bodies
            // on the lower grip, middle rungs and upper pull-over together.
            auto ResetClimbers = [&]()
            {
                SetActorLocation({-2150.,-920.,518.15});
                for (int32 Id : Squad)
                {
                    auto* F = G[Id];
                    F->SetAction(EOrcenAction::Idle);
                    F->ConsumeMovementInputVector();
                    F->GetCharacterMovement()->StopMovementImmediately();
                    F->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
                    F->SetActorLocation({-1100.,Id*125.,98.15});
                }
            };
            auto ClimbTo = [&](int32 Id, float Phase)
            {
                auto* F = G[Id];
                F->SetActorLocation(LadderFoot());
                FOrcenClimb Path;
                if (!F->FindGalleryMove(LadderFoot(),-FVector::ForwardVector,Path))
                {
                    UE_LOG(LogTemp,Display,TEXT("Gallery grip denied to guard %d"),Id);
                    return false;
                }
                F->CommitClimb(Path);
                for (int32 I=0; I<100 && F->LadderProgress()+.001f<Phase; ++I)
                {
                    F->AdvanceLadder(.01f*LadderSeconds);
                    if (!F->IsOnLadder() || F->LadderBlocked()) break;
                }
                UE_LOG(LogTemp,Display,TEXT("Gallery staged guard %d phase %.3f at %s blocked %d"),Id,
                    F->LadderProgress(),*F->GetActorLocation().ToString(),F->LadderBlocked());
                return F->IsOnLadder() && !F->LadderBlocked() && FMath::Abs(F->LadderProgress()-Phase)<.01f;
            };
            ResetClimbers();
            const bool bThree = ClimbTo(6,.92f) && ClimbTo(3,.50f) && ClimbTo(2,.15f);
            Check(bThree && Clearance(G[6]->GetActorLocation()-G[3]->GetActorLocation())>=77.9 &&
                Clearance(G[3]->GetActorLocation()-G[2]->GetActorLocation())>=77.9 && !G[5]->CanJoinLadder(false),
                TEXT("a third guard can climb into a free grip and occupies it against the next follower"));
            // The same grip and player position give a clean comparison
            // between a lone climber, a last-hit swing and a clear exit.
            auto Prepare = [&](bool bFollowed, float Health, double Offset)
            {
                ResetClimbers();
                if (!ClimbTo(6,.52f) || (bFollowed && !ClimbTo(3,.15f))) return false;
                SetActorLocation(LadderTop()+FVector(0.,Offset,0.));
                Guard->HP = Health;
                Guard->Alert(this);
                if (bFollowed) G[3]->Alert(this);
                return true;
            };
            auto TakesSwing = [&]()
            {
                for (int32 I=0; I<65 && Guard->IsOnLadder() && !Guard->IsLadderAttacking(); ++I)
                    Guard->AdvanceLadder(.01f*LadderSeconds);
                return Guard->IsLadderAttacking() && Guard->LadderAttackDirection()>0;
            };
            const float OneHit = OrcenTuning().KnifeDamage;
            Check(Prepare(false,Guard->MaxHP,90.) && TakesSwing(),TEXT("a lone climber still fights from the rungs"));
            Check(Prepare(true,OneHit,90.) && TakesSwing(),TEXT("one knife hit from death a followed climber can strike"));
            Check(Prepare(true,Guard->MaxHP,0.) && !TakesSwing() && !Guard->IsOnLadder() &&
                Contains(Guard->GetActorLocation()) && FVector::Dist2D(Guard->GetActorLocation(),LadderTop()) >= 78.,
                TEXT("a followed climber gets past a camper when a side landing is clear"));
            // A teammate can reach that spot during the pull-over. Occupy
            // the selected landing after takeoff and check every swept step.
            bool bSafeExit = Prepare(true,Guard->MaxHP,0.);
            for (int32 I=0; I<35 && bSafeExit && Guard->IsOnLadder() && Guard->LadderProgress()<.80f; ++I)
                Guard->AdvanceLadder(.01f*LadderSeconds);
            const FVector Chosen = Guard->ClimbTarget();
            bSafeExit &= Guard->LadderProgress()>=.80f && FVector::Dist2D(Chosen,LadderTop())>=78.;
            if (bSafeExit) G[2]->SetActorLocation(Chosen);
            for (int32 I=0; I<50 && bSafeExit && Guard->IsOnLadder(); ++I)
            {
                const FVector Before = Guard->GetActorLocation();
                Guard->AdvanceLadder(.01f*LadderSeconds);
                const FVector At = Guard->GetActorLocation();
                bSafeExit &= Clearance(At-Chosen)>=77.9 && Clearance(At-GetActorLocation())>=77.9 &&
                    FVector::Dist(Before,At)<60.;
            }
            Check(bSafeExit && !Guard->IsOnLadder() && Contains(Guard->GetActorLocation()) &&
                FVector::Dist2D(Guard->GetActorLocation(),Chosen)>=90.,
                TEXT("a late arrival on the chosen landing causes a swept step to another clear spot"));
            const bool bReady = Prepare(true,Guard->MaxHP,0.);
            G[2]->SetActorLocation(LadderTop()+FVector(0.,115.,0.));
            G[5]->SetActorLocation(LadderTop()-FVector(0.,115.,0.));
            Check(bReady && TakesSwing() && Guard->LadderBlocked(),TEXT("a blocked climber strikes when every landing is occupied"));
            for (int32 Id : {2,5}) G[Id]->SetActorTickEnabled(false);
            bWalked = Prepare(true,OneHit+1.f,90.);
            StartTime = Now;
            ++Stage;
            return;
        }
        ++Stage;
        StartTime = -1.f;
        return;
    }
    if (StartTime < 0.f)
    {
        StartTime = Now;
        CrossingStart = -1.f;
        bFlight = false;
        bWalked = true;
        Guard->LeaveSearch();
        for (auto* F : {this,Guard})
        {
            F->SetAction(EOrcenAction::Idle);
            F->ConsumeMovementInputVector();
            F->GetCharacterMovement()->StopMovementImmediately();
            F->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
        HP = MaxHP;
        if (bLadder)
        {
            // Let a real witness see the mount. The top approach runs along
            // the gallery and the bottom one crosses the west gate aisle.
            const FVector From = Entrance + (bUp ? FVector(1100.,0.,0.) : FVector(-100.,1050.,0.));
            SetActorLocationAndRotation(Entrance,Away.Rotation());
            Guard->SetActorLocationAndRotation(From,(Entrance-From).Rotation());
            Guard->InitializeEnemy(1,FVector::ZeroVector);
            Guard->UpdateEnemy(.55f,this);
            Check(Guard->bHasContact && TryClimb(Away) && IsOnLadder(),
                TEXT("sentry recognizes the player before they take the ladder"));
            return;
        }
        // From below, a standing head clears the gallery parapet. From above,
        // look down the flight toward the aisle just beyond its open foot.
        const FVector Overlook((StairEnd+45.)*Side,(StairY+30.)*Side,DeckZ+GalleryStandOffset);
        const FVector Aisle((StairStart-185.)*Side,(InnerY-20.)*Side,GalleryStandOffset);
        const FRotator Facing=bUp ? FRotator(0.,90.*Side,0.) : (Aisle-Overlook).GetSafeNormal2D().Rotation();
        Guard->SetActorLocationAndRotation(bUp ? Low : Overlook,Facing);
        Guard->InitializeEnemy(1,FVector::ZeroVector);
        SetActorLocation(bUp ? High : Aisle);
        if (Stage == 5)
        {
            const FVector From(2160.,950.,DeckZ+98.15);
            Guard->SetActorLocationAndRotation(From,(Report-From).Rotation());
            SetActorLocation(Report);
            OrcenTuning().SearchTime = 8.f;
            Guard->UpdateEnemy(1.55f,this);
            Check(Guard->bHasContact && !OrcenRoutes::Clear(GetWorld(), From, Report),
                TEXT("sees across the balcony corner but cannot walk through open air"));
            GetCharacterMovement()->DisableMovement();
            SetActorLocation(FVector(4100,0,98));
            return;
        }
        if (Stage == 4)
        {
            // Returning to patrol after losing a target directly below home
            // requires a real flight, even when the horizontal distance is zero.
            Guard->Home = Guard->PatrolEnd = High;
            Guard->SetActorLocation(High - FVector(0,0,DeckZ));
            GetCharacterMovement()->DisableMovement();
            SetActorLocation(FVector(3100,0,98));
            return;
        }
        Settle(true);
        if (bUp) Check(!Guard->HasSight(this),TEXT("crouching behind the parapet conceals the player"));
        Settle(false);
        Guard->UpdateEnemy(.10f,this);
        Check(Guard->Awareness>0.f, TEXT("a standing actor is visible from the opposing level"));
        return;
    }
    const FVector Position = Guard->GetActorLocation();
    if (Stage < 4 && StairSide(Position)==Side && CrossingStart==-1.f) CrossingStart = Now;
    if (Stage < 4 && CrossingStart>=0.f && !StairSide(Position))
    {
        const FVector A(StairStart*Side,StairY*Side,GalleryStandOffset);
        const FVector B(StairEnd*Side,StairY*Side,GalleryStandOffset+DeckZ);
        const double Estimate = StairSeconds(A,B,OrcenTuning().Enemies[0].PursuitSpeed);
        UE_LOG(LogTemp,Display,TEXT("Gallery treads %.3fs estimated %.3fs"),Now-CrossingStart,Estimate);
        Check(FMath::Abs(Now-CrossingStart-Estimate)<.15,TEXT("actual sentry speed matches the stair estimate"));
        CrossingStart = -2.f;
    }
    if (Stage == 5)
    {
        static bool bInspected = false, bPainted = false;
        bWalked &= Contains(Position) && !Guard->bHasContact && Guard->LastSeenLocation().Equals(Report,.1);
        if (Guard->bInspecting && FVector::Dist(Position,Report)<31.) bInspected = true;
        if (Guard->bFanningOut && Guard->SearchCoverageCount()>3)
        {
            bWalked &= Contains(Guard->SearchDestination());
            for (int32 X = -5; X <= 5; ++X)
                for (int32 Y = -3; Y <= 2; ++Y)
                {
                    const FVector Sample = Report + FVector(100.*X,100.*Y,0.);
                    if (Guard->SearchCellSeen(Sample) && !Guard->SearchCellSeen(Sample-FVector(0.,0.,DeckZ)))
                        bPainted = true;
                }
        }
        if (Guard->SearchPartyId() && Now - StartTime < 20.f) return;
        Check(bWalked && bInspected && bPainted && !Guard->SearchPartyId(),
            TEXT("rounds the corner, inspects, searches the upper level only and times out"));
        StartTime = -1.f;
        ++Stage;
        return;
    }
    if (bLadder)
    {
        if (Stage<8 && !IsOnLadder() && CrossingStart<0.f)
        {
            CrossingStart = Now;
            UE_LOG(LogTemp,Display,TEXT("Gallery ladder %.3fs estimated %.3fs"),Now-StartTime,LadderSeconds);
            Check(FMath::Abs(Now-StartTime-LadderSeconds)<4.f*GetWorld()->GetDeltaSeconds(),
                TEXT("swept ladder traversal agrees with the route estimate"));
        }
        const float Axis = bUp ? 1.f : -1.f;
        CastChecked<APlayerController>(GetController())->InputKey(FInputKeyEventArgs::CreateSimulated(
            EKeys::Gamepad_LeftY,IE_Axis,IsOnLadder() ? Axis : 0.f,1));
        static bool bObstruct = false, bChallenged = false;
        // In the last trial, step back into the exit after the sentry has
        // already started up. He should fight for the landing from the rungs.
        if (Stage == 8 && Guard->LadderProgress() > .35f) bObstruct = true;
        if (bObstruct)
        {
            if (GetActorLocation().X < Exit.X-30.) AddMovementInput(-Away);
            bChallenged |= Guard->IsOnLadder() && Guard->IsLadderAttacking();
        }
        // Leave actual ladder strike range so these pursuit trials still
        // require the guard to dismount and land a grounded melee hit.
        else if (!IsOnLadder() && FVector::Dist(GetActorLocation(),Exit)<245.) AddMovementInput(Away);
        // A fall through the opening or a snap to the other tier must not
        // pass as a climb. Observe the sentry actually moving on the rungs.
        bWalked &= !Guard->IsAirborne();
        if (IsOnLadder() && Guard->IsOnLadder())
        {
            // Each 39 x 96 capsule has a 114 cm centre segment.
            FVector Separation = GetActorLocation() - Position;
            Separation.Z = FMath::Max(0., FMath::Abs(Separation.Z) - 114.);
            bWalked &= Separation.Size() >= 77.9;
        }
        if (Stage == 8)
        {
            if (HP == MaxHP && Now-StartTime < 14.f) return;
            Check(bWalked && bChallenged && Guard->IsOnLadder() && HP < MaxHP && !IsOnLadder() &&
                FMath::Abs(GetActorLocation().Z-Exit.Z)<5.,
                TEXT("a pursuing guard attacks the player blocking the landing from the ladder"));
            ++Stage;
            StartTime = -1.f;
            return;
        }
        if (!bFlight && Guard->IsOnLadder() && Guard->LadderInput()*Axis > .5f &&
            Position.Z > 220. && Position.Z < 400. && FMath::Abs(Position.Y-LadderY)<2.)
        {
            bFlight = true;
            const FString Dir = FPaths::ProjectSavedDir()/TEXT("TEST_Captures");
            Check(IFileManager::Get().MakeDirectory(*Dir,true) &&
                OrcenRecorder::Save(GetWorld(),Dir/(bUp ? TEXT("GuardUp") : TEXT("GuardDown"))),
                TEXT("record guard mid-climb"));
        }
        if (HP == MaxHP && Now-StartTime < 14.f) return;
        UE_LOG(LogTemp,Display,TEXT("Ladder stage %d after %.2f s, guard %s via %s, report %s, player %s, HP %.1f"),
            Stage,Now-StartTime,*Position.ToString(),*Guard->RoutePoint.ToString(),
            *Guard->LastKnown.ToString(),*GetActorLocation().ToString(),HP);
        Check(bWalked && bFlight && !Guard->IsClimbing() && HP < MaxHP &&
            FMath::Abs(Position.Z-Exit.Z)<5. && FMath::Abs(GetActorLocation().Z-Exit.Z)<5.,
            bUp ? TEXT("follows up the ladder and hits on the gallery") :
                TEXT("follows down the ladder and hits in the courtyard"));
        StartTime = -1.f;
        ++Stage;
        return;
    }
    bFlight |= StairSide(Position) == Side && Position.Z > 220. && Position.Z < 400.;
    bWalked &= !Guard->IsClimbing() && Position.Z >= 95.;
    const bool bPatrol = Stage == 4;
    const bool bArrived = bPatrol ? FVector::Dist(Position, High) < 31. : HP < MaxHP;
    if (!bArrived && Now-StartTime < (bPatrol ? 30.f : 15.f)) return;
    UE_LOG(LogTemp,Display,TEXT("Gallery stage %d after %.2f s at %s via %s, contact %d, report %s, HP %.1f"),
        Stage, Now-StartTime,*Position.ToString(),*Guard->RoutePoint.ToString(),Guard->bHasContact,*Guard->LastKnown.ToString(),HP);
    Check(bArrived && bFlight && bWalked && FMath::Abs(Position.Z - (bUp ? High : Low).Z)<79.,
        bPatrol ? TEXT("returns to the gallery above the starting point") :
        bUp ? TEXT("pursues up the stair and hits on the gallery") : TEXT("pursues down the stair and hits on the floor"));
    StartTime = -1.f;
    ++Stage;
}
#endif
