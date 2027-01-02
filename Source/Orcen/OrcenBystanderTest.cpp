#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenGameMode.h"
#include "OrcenVision.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

void AOrcenFighter::RunBystanderTest()
{
    static bool bFinished = false;
    if (bFinished || GetWorld()->GetTimeSeconds() < .25f) return;
    bFinished = true;

    int32 Failures = 0;
    auto Check = [&](bool bPass, const TCHAR* What)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_BYSTANDER_TEST %s %s"),bPass ? TEXT("ok") : TEXT("FAIL"),What);
    };
    TArray<AOrcenFighter*> Actors;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (*It != this) Actors.Add(*It);
    auto Clear = [&]()
    {
        for (auto* Actor : Actors) Actor->Destroy();
        Actors.Reset();
        SetCrouchedStance(false);
    };
    auto Place = [](AOrcenFighter* Pawn, FVector At, FVector Look)
    {
        Pawn->ConsumeMovementInputVector();
        Pawn->GetCharacterMovement()->StopMovementImmediately();
        Pawn->SetActorLocationAndRotation(At,(Look-At).GetSafeNormal2D().Rotation());
        Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Pawn->SetAction(EOrcenAction::Idle);
    };
    auto Spawn = [&](int32 RosterKind, FVector At, FVector Look)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Pawn = GetWorld()->SpawnActor<AOrcenFighter>(At,(Look-At).GetSafeNormal2D().Rotation(),Params);
        check(Pawn);
        Pawn->InitializeEnemy(RosterKind,FVector::ZeroVector);
        Pawn->SetActorTickEnabled(false);
        Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        Actors.Add(Pawn);
        return Pawn;
    };
    auto AttackFrom = [&](FVector At, AOrcenFighter* Victim)
    {
        Place(this,At,Victim->GetActorLocation());
        Stamina = OrcenTuning().MaxStamina;
        Attack();
        Advance(.65f,this);
    };
    auto Quiet = [](const AOrcenFighter* Pawn)
    {
        return !Pawn->bAlerted && !Pawn->bHasContact && !Pawn->bSearching &&
            !Pawn->IsCalling() && !Pawn->SearchPartyId();
    };
    auto InView = [this](const AOrcenFighter* Observer)
    {
        return OrcenVision::Evaluate(Observer->GetActorForwardVector(),GetActorLocation()-Observer->GetActorLocation()).Rate > 0.f &&
            Observer->HasSight(this);
    };
    if (const auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>())
    {
        const auto DefaultCivilians = Game->DefaultBystanderRoster();
        if (!DefaultCivilians.IsEmpty())
        {
            auto FindPost = [&](EOrcenBystander Role)
            {
                for (const auto& Entry : DefaultCivilians)
                    for (auto* Actor : Actors)
                        if (Actor->Bystander == Role && Actor->RosterKind() == Entry.Kind &&
                            FVector::Dist2D(Actor->Home,Entry.Start) < 5.) return Actor;
                return static_cast<AOrcenFighter*>(nullptr);
            };
            AOrcenFighter* DemoCaster = nullptr;
            AOrcenFighter* UpperSentry = nullptr;
            for (auto* Actor : Actors)
            {
                Actor->SetActorTickEnabled(false);
                if (Actor->GuardId == 4 && Actor->RosterKind() == 4) DemoCaster = Actor;
                if (Actor->GuardId == 6 && Actor->RosterKind() == 1) UpperSentry = Actor;
            }
            auto* DemoWitness = FindPost(EOrcenBystander::Witness);
            auto* LadderObserver = FindPost(EOrcenBystander::Collaborator);
            auto* StairObserver = FindPost(EOrcenBystander::SuspiciousCollaborator);
            const bool bSafeStart = StairObserver && Quiet(StairObserver) && !StairObserver->SensePlayer(this).IsVisible();
            Place(this,OrcenGallery::StairTop(1),FVector::ZeroVector);
            Check(bSafeStart && StairObserver->SensePlayer(this).bClear,
                TEXT("the suspicious collaborator watches the red stair landing without seeing the starting gate"));
            auto ObserveKill = [&](AOrcenFighter* View, AOrcenFighter* Target, FVector Attacker, bool bTakedown)
            {
                if (!View || !Target) return false;
                Place(this,Attacker,Target->GetActorLocation());
                if (!Quiet(View) || !View->SeesViolence(this,Target)) return false;
                if (!bTakedown) Target->HP = OrcenTuning().KnifeDamage;
                Stamina = OrcenTuning().MaxStamina;
                Attack();
                if (bTakedown && !Target->IsHeld()) return false;
                Advance(bTakedown ? OrcenTuning().TakedownDuration : .65f,this);
                return !Target->IsAlive() && View->IsCalling() &&
                    View->LastSeenLocation().Equals(GetActorLocation(),1.);
            };
            const bool bBehindCaster = DemoCaster && DemoWitness &&
                (DemoWitness->GetActorLocation()-DemoCaster->GetActorLocation()).Dot(DemoCaster->GetActorForwardVector()) < 0.;
            Check(bBehindCaster && ObserveKill(DemoWitness,DemoCaster,DemoCaster->GetActorLocation()-FVector(110.,0.,0.),false),
                TEXT("the demo witness behind the caster sees the caster killed and shouts"));
            const FVector LadderMouth = OrcenGallery::LadderTop();
            const FVector PatrolAtLadder = LadderMouth+FVector(-110.,-160.,0.);
            const FVector LadderAttacker = PatrolAtLadder+FVector(0.,95.,0.);
            if (UpperSentry)
            {
                // The first demonstration can alert the distant west
                // sentry, whose relay reaches this independent fixture.
                UpperSentry->LeaveSearch();
                Place(UpperSentry,PatrolAtLadder,PatrolAtLadder-FVector(0.,100.,0.));
            }
            const bool bAboveLadder = LadderObserver && OrcenGallery::Contains(LadderObserver->GetActorLocation()) &&
                FVector::Dist2D(LadderObserver->GetActorLocation(),LadderMouth) < 400.;
            Check(bAboveLadder && ObserveKill(LadderObserver,UpperSentry,LadderAttacker,true),
                TEXT("the demo collaborator sees the ladder patrol taken down and shouts"));
        }
    }
    const FVector Player(-800.,0.,98.15), Victim(-690.,0.,98.15);
    const FVector Observer(-530.,170.,98.15), Ear(-1240.,0.,98.15), Away(-1800.,0.,98.15);
    Clear();

    auto* Guard = Spawn(1,Ear,Away);
    auto* Cleric = Spawn(5,Ear+FVector(0.,-130.,0.),Away);
    auto* Criminal = Spawn(6,Observer,Player);
    auto* Witness = Spawn(7,Observer+FVector(110.,0.,0.),Player);
    auto* Collaborator = Spawn(8,Observer+FVector(220.,0.,0.),Player);
    Place(this,Player,Victim);
    Check(Guard->IsGuard() && Cleric->IsGuard() && Criminal->IsBystander() &&
        Witness->IsBystander() && Collaborator->IsBystander() &&
        Criminal->RosterKind()==6 && Witness->RosterKind()==7 && Collaborator->RosterKind()==8,
        TEXT("the roster creates three distinct civilians and leaves priests among the guards"));
    GetCharacterMovement()->Velocity = FVector(150.,0.,0.);
    for (auto* Civilian : {Criminal,Witness,Collaborator}) Civilian->UpdateBystander(1.f,this);
    Check(InView(Criminal) && InView(Witness) && InView(Collaborator) &&
        Quiet(Criminal) && Quiet(Witness) && Quiet(Collaborator) && Quiet(Guard) && Quiet(Cleric),
        TEXT("all three ignore ordinary visible movement while the abbey is quiet"));
    Guard->Alert(this);
    Place(Guard,Player,Victim);
    Place(this,Away,Victim);
    Guard->bHasContact = false;
    Guard->BeginSweep();
    Check(Guard->bFanningOut && !Criminal->SearchPartyId() && !Witness->SearchPartyId() && !Collaborator->SearchPartyId(),
        TEXT("guard alerts and sweep invitations never recruit civilians"));

    // 11:22:01 capture. The upper marker was above the camera during the
    // crouched approach to the red stairs. Compare both observers in isolation.
    for (int32 Role : {1,9})
    {
        Clear();
        const FVector Post(530.,1560.,518.15);
        auto* Watcher = Spawn(Role,Post,Post+FRotator(0.,160.,0.).Vector());
        SetCrouchedStance(true);
        bool bTimed = true;
        for (int32 Step=1; Step<=10; ++Step)
        {
            const FVector At = FMath::Lerp(FVector(-845.,1568.,98.15),FVector(-617.,1545.,138.1),(Step-1)/9.);
            Place(this,At,Post);
            if (Watcher->IsGuard()) Watcher->UpdateEnemy(.1f,this);
            else Watcher->UpdateBystander(.1f,this);
            bTimed &= FMath::IsNearlyEqual(Watcher->DetectionProgress(),Step*.1f,.001f) &&
                Watcher->IsRecognizingPlayer()==(Step<10) && Watcher->bHasContact==(Step==10) &&
                Watcher->bRecognizedPlayer==(Step==10);
        }
        Check(bTimed && (Watcher->IsGuard() || Watcher->IsCalling()),
            Role==1 ? TEXT("a patrol fills the recognition bar in one second on the recorded stair approach") :
                TEXT("the suspicious collaborator matches the patrol bar through the shout at one second"));
    }

    // Walk around the exposed side of the red stair post after a guard
    // answers. The half-circle takes longer than the short threat memory.
    Clear();
    {
        const FVector Post(530.,1560.,518.15);
        const FVector Front = Post-FVector(125.,0.,0.);
        Guard = Spawn(1,Post+FVector(0.,400.,0.),Post);
        auto* Watcher = Spawn(9,Post,Front);
        Place(this,Front,Post);
        SetCrouchedStance(true);
        Watcher->UpdateBystander(2.f*OrcenTuning().DetectTime,this);
        const bool bAnswered = Guard->IsListening() && !Watcher->IsBystanderSeekingHelp();
        bool bTracked = true, bOfferedGrab = false;
        constexpr float Dt = 1.f/60.f;
        const double Step = OrcenTuning().CrouchSpeed*Dt/125.;
        for (double Angle=0.; Angle<UE_DOUBLE_PI; Angle+=Step)
        {
            const FVector Offset(-FMath::Cos(Angle),FMath::Sin(Angle),0.);
            Place(this,Post+125.*Offset,Post);
            Watcher->UpdateBystander(Dt,this);
            bTracked &= Watcher->bHasContact && Watcher->GetActorForwardVector().Dot(Offset)>.95;
            bOfferedGrab |= GetStealthTarget()==Watcher || CanAmbush(Watcher);
        }
        Check(bAnswered && bTracked && !bOfferedGrab && !Watcher->IsCalling() && !Watcher->SearchPartyId() &&
            Watcher->GetPendingMovementInputVector().IsNearlyZero(),
            TEXT("a suspicious collaborator keeps watching a crouched circle after reporting without chasing or offering a grab"));

        const FVector Rear = Post+FVector(125.,0.,0.);
        Place(this,Rear-FVector(0.,0.,OrcenGallery::DeckZ),Post);
        for (int32 I=0; I<60; ++I) Watcher->UpdateBystander(Dt,this);
        const bool bLost = !Watcher->HasSight(this) && !Watcher->bHasContact && !Watcher->IsThreatAware();
        Place(this,Rear,Post);
        Watcher->UpdateBystander(Dt,this);
        Check(bLost && Watcher->bRecognizedPlayer && GetStealthTarget()==Watcher,
            TEXT("breaking sight behind the gallery floor allows a later quiet rear approach"));
    }

    Clear();
    const FVector HiddenAttacker(-440.,520.,98.15), HiddenVictim(-330.,520.,98.15);
    const FVector BehindPier(-820.,520.,98.15);
    {
        TGuardValue<float> CallRange(OrcenTuning().AlertRadius,300.f);
        TGuardValue<float> Recognition(OrcenTuning().DetectTime,.8f);
        Guard = Spawn(1,Ear,Away);
        const FVector Visible(-980.,520.,98.15);
        auto* Suspicious = Spawn(9,BehindPier,Visible);
        Place(this,Visible,BehindPier);
        Suspicious->UpdateBystander(.4f,this);
        Check(Suspicious->RosterKind()==9 && Suspicious->IsCollaborator() && !Suspicious->IsGuard() &&
            FMath::IsNearlyEqual(Suspicious->DetectionProgress(),.5f) && !Suspicious->bRecognizedPlayer &&
            Quiet(Suspicious) && Quiet(Guard),TEXT("a quiet pass builds patrol recognition before any shout"));
        Place(this,HiddenAttacker,HiddenVictim);
        Place(Suspicious,BehindPier,HiddenAttacker);
        Suspicious->UpdateBystander(.1f,this);
        Check(!Suspicious->HasSight(this) && Suspicious->DetectionProgress()==0.f && Quiet(Suspicious),
            TEXT("breaking sight behind the pier clears unfinished recognition"));
        Place(this,Visible,BehindPier);
        Place(Suspicious,BehindPier,Visible);
        SetCrouchedStance(true);
        Suspicious->UpdateBystander(.8f,this);
        Check(FMath::IsNearlyEqual(Suspicious->DetectionProgress(),.5f) && Quiet(Suspicious),
            TEXT("crouching doubles the time to identify a quiet player"));
        SetCrouchedStance(false);
        const FVector Seen = GetActorLocation();
        Suspicious->UpdateBystander(.4f,this);
        Check(Suspicious->bRecognizedPlayer && Suspicious->bHasContact && Suspicious->IsCalling() &&
            Suspicious->IsBystanderSeekingHelp() && !Suspicious->GetPendingMovementInputVector().IsNearlyZero() &&
            Suspicious->GetActorForwardVector().Dot(Suspicious->GetPendingMovementInputVector().GetSafeNormal2D())>.99 &&
            !Suspicious->SearchPartyId() && Quiet(Guard),
            TEXT("the suspicious collaborator faces the route while running for an out-of-range guard"));
        Place(Guard,BehindPier+FVector(0.,-160.,0.),Away);
        Place(Suspicious,BehindPier,Seen);
        Suspicious->UpdateBystander(.05f,this);
        Check(Guard->IsListening() && Guard->ReportSourceId()==Suspicious->GuardId &&
            Guard->LastSeenLocation().Equals(Seen,1.) && !Guard->bRecognizedPlayer && !Guard->bHasContact &&
            Suspicious->IsCalling() && !Suspicious->IsBystanderSeekingHelp() && !Suspicious->SearchPartyId(),
            TEXT("the guard gets a secondhand sighting and the collaborator stops looking for help"));
        const uint64 Delivered = Guard->Sighting;
        Suspicious->UpdateBystander(OrcenTuning().ChaseReaction+.05f,this);
        Check(!Suspicious->IsCalling() && Suspicious->Sighting==Delivered && !Suspicious->IsBystanderSeekingHelp(),
            TEXT("continuous sight after delivery does not trigger another shout"));
        Place(this,HiddenAttacker,HiddenVictim);
        Suspicious->UpdateBystander(.5f,this);
        Check(!Suspicious->bHasContact && Suspicious->bRecognizedPlayer && Suspicious->DetectionProgress()==0.f,
            TEXT("losing contact clears the completed bar without forgetting the player"));
        Place(this,Visible,BehindPier);
        Place(Suspicious,BehindPier,Visible);
        Suspicious->UpdateBystander(.01f,this);
        Check(Suspicious->bHasContact && Suspicious->IsCalling(),
            TEXT("after losing sight the collaborator reports the recognized player immediately on return"));
    }
    Clear();
    Guard = Spawn(1,BehindPier+FVector(0.,-130.,0.),Away);
    Cleric = Spawn(5,BehindPier+FVector(-140.,0.,0.),Away);
    Criminal = Spawn(6,HiddenVictim,HiddenAttacker);
    Witness = Spawn(7,BehindPier,HiddenAttacker);
    Collaborator = Spawn(8,BehindPier+FVector(0.,65.,0.),HiddenAttacker);
    const float Before = Criminal->HP;
    AttackFrom(HiddenAttacker,Criminal);
    Check(Criminal->HP<Before && Criminal->IsAlive() && !Witness->HasSight(this) && !Collaborator->HasSight(this) &&
        Quiet(Witness) && Quiet(Collaborator) && Quiet(Guard) && Quiet(Cleric),
        TEXT("a criminal stays silent after a hit and the stone pier blocks both kinds of witness"));
    Place(this,HiddenAttacker,HiddenVictim);
    Criminal->SetAction(EOrcenAction::Idle);
    Criminal->SetActorRotation((HiddenAttacker-HiddenVictim).Rotation());
    Criminal->UpdateBystander(.1f,this);
    Check(Criminal->IsBystanderRetaliating() && Criminal->IsWindup() &&
        !Criminal->SearchPartyId() && Quiet(Guard) && Quiet(Cleric),
        TEXT("the struck criminal retaliates without bringing guards or priests into the fight"));
    Criminal->SetAction(EOrcenAction::Idle);
    const FVector RearFootfall = HiddenVictim+FVector(110.,0.,0.);
    Place(this,RearFootfall,HiddenVictim);
    GetCharacterMovement()->Velocity = FVector(-450.,0.,0.);
    Criminal->UpdateBystander(.02f,this);
    Check(Criminal->IsBystanderRetaliating() && Criminal->HasSight(this) && !Criminal->bHasContact &&
        Criminal->LastSeenLocation().Equals(HiddenAttacker,1.) && !Criminal->IsWindup() &&
        !Criminal->IsCalling() && !Criminal->SearchPartyId(),
        TEXT("a criminal in retaliation cannot track or attack from an audible rear step alone"));
    for (int32 I=0; I<24 && !Criminal->IsWindup(); ++I) Criminal->UpdateBystander(.02f,this);
    Check(Criminal->bHasContact && Criminal->LastSeenLocation().Equals(RearFootfall,1.) &&
        Criminal->GetActorForwardVector().X>.85 && Criminal->IsWindup() && !Criminal->IsCalling() && Quiet(Guard) && Quiet(Cleric),
        TEXT("once facing the attacker the criminal resumes the fight without calling for help"));
    Criminal->SetAction(EOrcenAction::Idle);
    Criminal->ConsumeMovementInputVector();
    Criminal->Home = HiddenVictim+FVector(175.,0.,0.);
    Place(this,Away,Victim);
    for (int32 I=0; I<30; ++I)
    {
        Criminal->ConsumeMovementInputVector();
        Criminal->UpdateBystander(.1f,this);
    }
    Check(!Criminal->IsBystanderRetaliating() && !Criminal->bHasContact && !Criminal->SearchPartyId() &&
        Criminal->GetPendingMovementInputVector().Dot(FVector::ForwardVector)>0.,
        TEXT("after losing the attacker the criminal walks home instead of searching"));

    for (int32 Role : {7,8,9})
    {
        Clear();
        Guard = Spawn(1,Ear,Away);
        Criminal = Spawn(6,Victim,Player);
        auto* Civilian = Spawn(Role,Observer,Player);
        auto* TurnedAway = Spawn(Role,Observer+FVector(150.,0.,0.),Observer+FVector(240.,0.,0.));
        if (Role != 7) Criminal->HP = OrcenTuning().KnifeDamage;
        const float Health = Criminal->HP;
        AttackFrom(Player,Criminal);
        Civilian->UpdateBystander(.1f,this);
        TurnedAway->UpdateBystander(.1f,this);
        Check(Criminal->HP<Health && (Role==7 ? Criminal->IsAlive() : !Criminal->IsAlive()) &&
            InView(Civilian) && Civilian->IsCalling() && !InView(TurnedAway) && Quiet(TurnedAway) &&
            Guard->bAlerted && !Guard->bHasContact && !Guard->bRecognizedPlayer &&
            Guard->LastSeenLocation().Equals(GetActorLocation(),1.) && !Civilian->SearchPartyId(),
            Role==7 ? TEXT("a visible assault makes the witness shout a secondhand alert") :
                Role==8 ? TEXT("a visible killing makes the collaborator report without identifying the attacker to the guard") :
                TEXT("witnessing a kill bypasses the suspicious collaborator's recognition delay"));
    }

    for (bool bLethal : {false,true})
    {
        Clear();
        TGuardValue<float> CallRange(OrcenTuning().AlertRadius,320.f);
        const FVector First(-1110.,520.,98.15), Struck(-1000.,520.,98.15);
        const FVector GuardPost(-1060.,390.,98.15), Reappeared(-1000.,270.,98.15);
        const FVector WitnessPost = BehindPier+FVector(0.,240.,0.);
        const FVector QuietPost = BehindPier+FVector(0.,-120.,0.);
        Guard = Spawn(1,GuardPost,Away);
        Criminal = Spawn(6,Struck,First);
        Witness = Spawn(7,WitnessPost,First);
        Collaborator = Spawn(8,BehindPier,First);
        auto* Unprovoked = Spawn(8,QuietPost,QuietPost+FVector(100.,0.,0.));
        auto* OtherCriminal = Spawn(6,WitnessPost+FVector(0.,105.,0.),First);
        if (bLethal) Criminal->HP = OrcenTuning().KnifeDamage;
        const float Health = Criminal->HP;
        AttackFrom(First,Criminal);
        Check(Criminal->HP < Health && Criminal->IsAlive()!=bLethal && Witness->IsCalling() &&
            Collaborator->IsCalling() && Guard->ReportSourceId()==Collaborator->GuardId && Guard->IsListening() &&
            Guard->LastSeenLocation().Equals(First,1.) && !Collaborator->IsBystanderSeekingHelp() && Quiet(Unprovoked),
            bLethal ? TEXT("the guard acknowledges the collaborator's report of a killing") :
                TEXT("the guard acknowledges the collaborator's report of an assault"));
        Guard->AdvanceChaseCall(OrcenTuning().ChaseReaction+.05f);
        const uint64 PriorSighting = Guard->Sighting;
        const uint64 WitnessSighting = Witness->Sighting;
        const FVector WitnessReport = Witness->LastSeenLocation();
        Collaborator->UpdateBystander(OrcenTuning().ChaseReaction+.05f,this);
        Witness->UpdateBystander(OrcenTuning().ChaseReaction+.05f,this);
        Check(Collaborator->HasSight(this) && !Collaborator->IsCalling() && Guard->Sighting==PriorSighting,
            TEXT("continuous sight of the assailant does not repeat the shout"));

        Place(this,HiddenAttacker,HiddenVictim);
        Place(Guard,Away,Away-FVector(100.,0.,0.));
        Guard->UpdateEnemy(OrcenTuning().ChaseCallInterval+.5f,this);
        Place(Collaborator,BehindPier,HiddenAttacker);
        Collaborator->UpdateBystander(1.f,this);
        Check(!Collaborator->HasSight(this) && !Collaborator->IsCalling() && !Collaborator->IsBystanderSeekingHelp() &&
            Guard->Sighting==PriorSighting && Collaborator->LastSeenLocation().Equals(First,1.),
            TEXT("the pier hides the assailant and nobody reports a position they cannot see"));

        Place(this,Reappeared,Struck);
        Place(Collaborator,BehindPier,Reappeared);
        Place(Unprovoked,QuietPost,Reappeared);
        Place(Witness,WitnessPost,Reappeared);
        Place(OtherCriminal,OtherCriminal->GetActorLocation(),Reappeared);
        for (auto* Civilian : {Collaborator,Unprovoked,Witness,OtherCriminal}) Civilian->UpdateBystander(.12f,this);
        Check(Collaborator->HasSight(this) && Collaborator->IsCalling() && Collaborator->IsBystanderSeekingHelp() &&
            Collaborator->LastSeenLocation().Equals(Reappeared,1.) && !Collaborator->GetPendingMovementInputVector().IsNearlyZero() &&
            Guard->Sighting==PriorSighting && Quiet(Unprovoked) && Quiet(OtherCriminal) &&
            Witness->bRecognizedPlayer && Witness->bHasContact && !Witness->IsCalling() && !Witness->IsBystanderSeekingHelp() &&
            !Witness->SearchPartyId() && Witness->Sighting==WitnessSighting && Witness->LastSeenLocation().Equals(WitnessReport,1.),
            TEXT("only the informed collaborator shouts at the new sighting and runs toward the post"));

        Place(Guard,GuardPost,Away);
        Collaborator->ConsumeMovementInputVector();
        Collaborator->UpdateBystander(.05f,this);
        Guard->AdvanceChaseCall(OrcenTuning().ChaseReaction+.05f);
        const uint64 NewSighting = Guard->Sighting;
        Check(NewSighting>PriorSighting && Guard->ReportSourceId()==Collaborator->GuardId &&
            Guard->LastSeenLocation().Equals(Reappeared,1.) && !Guard->bHasContact && !Collaborator->IsBystanderSeekingHelp() &&
            Collaborator->GetPendingMovementInputVector().IsNearlyZero(),
            TEXT("a reachable guard acknowledges the fresh location and the collaborator stops seeking help"));
        Place(this,Reappeared-FVector(130.,0.,0.),Struck);
        for (int32 I=0; I<8; ++I) Collaborator->UpdateBystander(.1f,this);
        Check(Collaborator->HasSight(this) && !Collaborator->IsCalling() && !Collaborator->IsBystanderSeekingHelp() &&
            Guard->Sighting==NewSighting && Guard->LastSeenLocation().Equals(Reappeared,1.),
            TEXT("continuing to see the moving assailant does not send repeated alerts"));
    }

    Clear();
    {
        // 11:36:49, 14.7–15.5 s. The collaborator sees a killing on the
        // west gallery, heads for help, and is overtaken from behind.
        TGuardValue<float> CallRange(OrcenTuning().AlertRadius,260.f);
        const FVector AtKill(-2310.,-415.,518.15), Attacker(-2165.72,-409.383,518.15);
        const FVector Struck(-2143.737,-484.229,518.15), Running(-2270.328,-615.919,518.15);
        const FVector Ahead = FRotator(0.,-78.83,0.).Vector();
        const FVector Post = Running+Ahead*600.;
        Guard = Spawn(1,Post,Post+Ahead);
        auto* Sentry = Spawn(1,Struck,Attacker);
        // The dead sentry was on patrol. Its assigned post is farther
        // south on the gallery, rather than back at the murder scene.
        Sentry->Home = Sentry->PatrolEnd = Post;
        Sentry->HP = OrcenTuning().KnifeDamage;
        Collaborator = Spawn(8,AtKill,AtKill+FRotator(0.,12.,0.).Vector());
        AttackFrom(Attacker,Sentry);
        const FVector Report = Collaborator->LastSeenLocation();
        const uint64 ReportSerial = Collaborator->Sighting;
        Check(!Sentry->IsAlive() && Collaborator->IsBystanderSeekingHelp() && Report.Equals(Attacker,1.) && Quiet(Guard),
            TEXT("the recorded gallery killing sends the collaborator toward a post without reaching a listener yet"));

        const FVector Rear = Running-Ahead*105.;
        Place(Collaborator,Running,Post);
        Place(this,Running-Ahead*(OrcenVision::MaxRange()+400.),Running);
        Collaborator->UpdateBystander(.7f,this);
        Place(this,Rear,Running);
        GetCharacterMovement()->Velocity = Ahead*450.;
        const bool bBlockedBeforeUpdate = !CanAmbush(Collaborator) && GetStealthTarget()!=Collaborator;
        const FVector Facing = Collaborator->GetActorForwardVector();
        Collaborator->ConsumeMovementInputVector();
        Collaborator->UpdateBystander(.05f,this);
        Check(bBlockedBeforeUpdate && !CanAmbush(Collaborator) && GetStealthTarget()!=Collaborator &&
            Collaborator->IsBystanderSeekingHelp() && Collaborator->GetActorForwardVector().Dot(Facing)>.99 &&
            Collaborator->GetPendingMovementInputVector().Dot(Ahead)>.8 && !Collaborator->IsCalling() &&
            Collaborator->LastSeenLocation().Equals(Report,1.) && Collaborator->Sighting==ReportSerial && Quiet(Guard),
            TEXT("a loud rear approach prevents a grab but the runner keeps heading for help without turning or updating the report"));

        const FVector Passed = Running+Ahead*165.;
        Place(this,Passed,Post);
        GetCharacterMovement()->Velocity = Ahead*450.;
        Collaborator->UpdateBystander(.15f,this);
        bool bHeadOnly = false;
        const bool bVisible = Collaborator->HasSight(this,false,&bHeadOnly) && !bHeadOnly;
        UE_LOG(LogTemp,Display,TEXT("Bystander gallery pass sight %d facing %.2f seeking %d report %s expected %s serial %llu / %llu"),
            bVisible,Collaborator->GetActorForwardVector().Dot(Ahead),Collaborator->IsBystanderSeekingHelp(),
            *Collaborator->LastSeenLocation().ToString(),*Passed.ToString(),Collaborator->Sighting,ReportSerial);
        Check(bVisible && Collaborator->LastSeenLocation().Equals(Passed,1.) &&
            Collaborator->Sighting>ReportSerial && Collaborator->IsBystanderSeekingHelp(),
            TEXT("the runner updates the report when the assailant passes into view"));

        Place(this,Rear,Running);
        SetCrouchedStance(true);
        GetCharacterMovement()->Velocity = Ahead*OrcenTuning().CrouchSpeed;
        Collaborator->UpdateBystander(.05f,this);
        const bool bRemembered = GetStealthTarget()!=Collaborator;
        GetCharacterMovement()->StopMovementImmediately();
        for (int32 I=0; I<9; ++I) Collaborator->UpdateBystander(.1f,this);
        const bool bAvailable = Collaborator->IsBystanderSeekingHelp() && GetStealthTarget()==Collaborator;
        Attack();
        Check(bRemembered && bAvailable && Collaborator->IsHeld() && Action==EOrcenAction::Stealth,
            TEXT("after the brief threat memory expires, a quiet rear approach can grab the collaborator while they still seek help"));
        CancelTakedown();
    }

    Clear();
    {
        Witness = Spawn(7,Observer,Player);
        const FVector Forward = Witness->GetActorForwardVector();
        const FVector Rear = Observer-Forward*105.;
        Place(this,Rear,Observer);
        GetCharacterMovement()->Velocity = Forward*450.;
        Witness->UpdateBystander(.05f,this);
        Check(Quiet(Witness) && CanAmbush(Witness),TEXT("a neutral witness ignores an ordinary footfall behind them"));
        Criminal = Spawn(6,Victim,Player);
        AttackFrom(Player,Criminal);
        const FVector Report = Witness->LastSeenLocation();
        const uint64 ReportSerial = Witness->Sighting;
        Check(Witness->IsCalling() && Report.Equals(Player,1.),TEXT("the witness first sees and reports an assault"));
        Place(this,Rear,Observer);
        GetCharacterMovement()->Velocity = Forward*450.;
        Witness->UpdateBystander(OrcenTuning().ChaseReaction+.05f,this);
        Check(!CanAmbush(Witness) && Witness->GetActorForwardVector().Dot(Forward)>.99 && !Witness->IsCalling() &&
            !Witness->IsBystanderFleeing() && !Witness->IsBystanderSeekingHelp() &&
            Witness->LastSeenLocation().Equals(Report,1.) && Witness->Sighting==ReportSerial,
            TEXT("a witness who saw violence hears the same rear footfall without reporting it or abandoning their post"));
    }

    for (int32 Role : {7,8,9})
    {
        Clear();
        auto* Civilian = Spawn(Role,Victim,Player);
        const float Health = Civilian->HP;
        AttackFrom(Player,Civilian);
        Civilian->Advance(.65f,this);
        Civilian->ConsumeMovementInputVector();
        Civilian->UpdateBystander(.1f,this);
        const FVector AwayFromAttacker = (Civilian->GetActorLocation()-GetActorLocation()).GetSafeNormal2D();
        Check(Civilian->HP<Health && Civilian->IsAlive() && Civilian->IsBystanderFleeing() &&
            !Civilian->IsWindup() && !Civilian->SearchPartyId() &&
            Civilian->GetPendingMovementInputVector().Dot(AwayFromAttacker)>.1,
            Role==7 ? TEXT("an attacked witness flees instead of fighting") :
                Role==8 ? TEXT("an attacked collaborator flees instead of fighting") :
                TEXT("an attacked suspicious collaborator flees instead of fighting"));
        // Hold the gap fixed within grab range. Silence must last the
        // whole run before the victim turns to check the old hit point.
        SetCrouchedStance(true);
        bool bRan = true, bChecked = false, bResumed = false;
        for (int32 I=0; I<55; ++I)
        {
            Civilian->ConsumeMovementInputVector();
            Civilian->UpdateBystander(.1f,this);
            if (I<4) continue;
            const FVector Motion = Civilian->GetPendingMovementInputVector();
            if (I<39) bRan &= Motion.X>.9 && Civilian->GetActorForwardVector().X>.99 && !Civilian->bHasContact;
            if (Civilian->BystanderState.bCheckingEscape) bChecked |= Motion.IsNearlyZero();
            if (bChecked && Civilian->bHasContact) bResumed |= Motion.X>.9;
            bRan &= !CanAmbush(Civilian);
        }
        Check(bRan && bChecked && bResumed && Civilian->IsBystanderFleeing(),
            TEXT("after a full quiet run the victim turns in place and spots a pursuer without offering a rear grab"));
        SetCrouchedStance(false);
        Place(this,Victim-FVector(180.,0.,0.),Victim);
        GetCharacterMovement()->Velocity = FVector(OrcenTuning().WalkSpeed,0.,0.);
        const uint64 BeforeSound = Civilian->Sighting;
        Civilian->ConsumeMovementInputVector();
        bool bLooksAhead = true;
        for (int32 I=0; I<45; ++I)
        {
            Civilian->UpdateBystander(.1f,this);
            bLooksAhead &= !Civilian->bHasContact && Civilian->GetActorForwardVector().X>.99;
        }
        Check(bLooksAhead && Civilian->BystanderState.Danger.Equals(GetActorLocation(),1.) &&
            Civilian->IsBystanderFleeing() && Civilian->GetPendingMovementInputVector().X>.5 && Civilian->Sighting==BeforeSound,
            TEXT("rear footsteps steer flight without triggering a turn or a visual report"));
        for (int32 I=0; I<45; ++I)
        {
            SetCrouchedStance(I%16<6);
            GetCharacterMovement()->Velocity.X = I%16>=8 && I%16<14 ? 0. : OrcenTuning().WalkSpeed;
            Civilian->ConsumeMovementInputVector();
            Civilian->UpdateBystander(.1f,this);
            bLooksAhead &= Civilian->GetPendingMovementInputVector().X>.9 && Civilian->GetActorForwardVector().X>.99;
        }
        Check(bLooksAhead && Civilian->IsBystanderFleeing(),
            TEXT("brief stops and crouches between footsteps cannot trigger repeated turns"));
        SetCrouchedStance(false);
        Place(this,Victim+FVector(OrcenVision::MaxRange()+100.,0.,0.),Victim);
        for (int32 I=0; I<50; ++I) Civilian->UpdateBystander(.1f,this);
        Check(!Civilian->IsBystanderFleeing() && !Civilian->bAlerted,
            TEXT("flight ends after the victim loses sight and sound of the attacker"));
        Place(this,Victim+Civilian->GetActorForwardVector()*110.,Victim);
        Civilian->UpdateBystander(.05f,this);
        Check(Civilian->IsBystanderFleeing() && Civilian->bHasContact,
            TEXT("seeing the attacker return restarts flight without a second hit"));
    }

    // 13:10:24. The Heavy was wedged between the post and the rail.
    // Try the approach, the actual collision, and its opposite direction.
    for (int32 Hz : {30,60,120})
    for (int32 Trial : {0,1,2})
    {
        Clear();
        const FVector Post(530.,1560.,518.15);
        const FVector Start = Trial == 0 ? FVector(312.,1555.,518.15) :
            FVector(Trial == 1 ? 490.046 : 569.954,1493.005,518.081);
        const FVector Waypoint(Trial == 2 ? 245. : 1568.,1530.,518.15);
        auto* Watcher = Spawn(9,Post,Start);
        auto* Heavy = Spawn(3,Start,Waypoint);
        auto* Movement = Heavy->GetCharacterMovement();
        const float Dt = 1.f/Hz;
        bool bClear = true;
        for (int32 I=0; I<2*Hz; ++I)
        {
            Heavy->GoTowards(Waypoint,Dt,335.f);
            Movement->TickComponent(Dt,LEVELTICK_All,&Movement->PrimaryComponentTick);
            bClear &= Heavy->GetDistanceTo(Watcher) >= 77.99f && OrcenGallery::Contains(Heavy->GetActorLocation());
        }
        const double Progress = (Heavy->GetActorLocation().X-Post.X)*(Trial == 2 ? -1. : 1.);
        Check(bClear && Progress > 140. && Watcher->GetActorLocation().Equals(Post,1.),
            *FString::Printf(TEXT("a heavy clears a stationary collaborator beside a rail at %d Hz, approach %d"),Hz,Trial));
    }

    constexpr float FlightDt = 1.f/60.f;
    auto Move = [](AOrcenFighter* Pawn)
    {
        auto* Movement = Pawn->GetCharacterMovement();
        Movement->TickComponent(FlightDt,LEVELTICK_All,&Movement->PrimaryComponentTick);
    };
    Clear();
    {
        // The outer gallery wall blocks the straight escape.
        const FVector Corner(2200.,1860.,518.15), Behind = Corner-FVector(110.,0.,0.);
        Collaborator = Spawn(8,Corner,Behind);
        AttackFrom(Behind,Collaborator);
        Collaborator->Advance(.65f,this);
        for (int32 I=0; I<90; ++I)
        {
            Collaborator->UpdateBystander(FlightDt,this);
            Move(Collaborator);
        }
        Check(Collaborator->IsBystanderFleeing() && OrcenGallery::Contains(Collaborator->GetActorLocation()) &&
            GetDistanceTo(Collaborator)>600. && Collaborator->GetVelocity().Size2D()>OrcenTuning().WalkSpeed,
            TEXT("a collaborator turns along the gallery wall and keeps running past the first escape point"));
    }

    // Keep a noisy pursuer close for a full run and recovery. Check the
    // actual speed, including acceleration after the restart threshold.
    Clear();
    {
        const auto& T = OrcenTuning();
        const FVector Start(-1900.,0.,98.15);
        auto* Runner = Spawn(8,Start+FVector(110.,0.,0.),Start);
        AttackFrom(Start,Runner);
        Runner->Advance(.65f,this);
        bool bDrained = false, bSlowed = false, bResumed = false, bFleeing = true;
        for (int32 I=0; I<400; ++I)
        {
            const FVector At = Runner->GetActorLocation();
            Place(this,At-FVector(180.,0.,0.),At);
            GetCharacterMovement()->Velocity.X = T.WalkSpeed;
            Runner->UpdateBystander(FlightDt,this);
            Move(Runner);
            bFleeing &= Runner->IsBystanderFleeing();
            const double Speed = Runner->GetVelocity().X;
            bDrained |= Runner->bSprinting && Runner->Stamina<Runner->MaxStamina*.5f;
            bSlowed |= Runner->bExhausted && Speed>0. && Speed<T.WalkSpeed;
            bResumed |= bSlowed && Runner->bSprinting && Speed>T.WalkSpeed;
        }
        Check(bFleeing && bDrained && bSlowed && bResumed,
            TEXT("sustained flight drains stamina, slows below a walk and resumes after recovery"));
    }

    // The same stamina limit applies to the priest carrying a report
    // and to a guard in pursuit. Only movement above a walk spends it.
    for (int32 Role : {1,5})
    {
        Clear();
        auto& T = OrcenTuning();
        TGuardValue<float> Speed(T.Enemies[Role-1].PursuitSpeed,T.SprintSpeed);
        const FVector Start(-1200.,0.,98.15);
        const FVector Seen = Start+FVector(Role==5 ? -300. : 1000.,0.,0.);
        auto* Runner = Spawn(Role,Start,Seen);
        if (Role==5) Spawn(1,FVector(1600.,0.,98.15),Start);
        Place(this,Seen,Start);
        Runner->Alert(this);
        auto* Movement = Runner->GetCharacterMovement();
        Runner->Stamina = T.SprintDrain*.5f;
        Movement->Velocity.X = T.WalkSpeed;
        Runner->UpdateEnemy(.1f,this);
        const bool bRecovered = Runner->Stamina>T.SprintDrain*.5f && !Runner->bSprinting;
        Movement->Velocity.X = T.SprintSpeed;
        Runner->UpdateEnemy(1.f,this);
        Check(bRecovered && Runner->bExhausted && Movement->MaxWalkSpeed<T.WalkSpeed &&
            (Role==5 ? Runner->SeekingGuards() : Runner->bHasContact),
            Role==5 ? TEXT("a fast priest rally uses the shared exhaustion limit") :
                TEXT("a pursuing guard recovers at walking speed and tires when running"));
    }

    // Run both character movement components down the open aisle.
    for (bool bSprint : {false,true})
    {
        Clear();
        const FVector Start(-1500.,0.,98.15);
        auto* Runner = Spawn(bSprint ? 9 : 7,Start+FVector(110.,0.,0.),Start);
        AttackFrom(Start,Runner);
        Runner->Advance(.65f,this);
        bool bKeptRunning = true;
        int32 Cuts = 0;
        double WalkGap = 0.;
        for (int32 I=0; I<270 && Runner->IsAlive(); ++I)
        {
            Runner->UpdateBystander(FlightDt,this);
            Move(Runner);
            if (I>15 && !Cuts) bKeptRunning &= Runner->IsBystanderFleeing() && Runner->GetVelocity().X>OrcenTuning().WalkSpeed;
            if (I>25) bKeptRunning &= Runner->GetActorForwardVector().X>.99;
            if (I==80) WalkGap = GetDistanceTo(Runner);
            UpdateSprint(FlightDt,bSprint && I>=80 && Action==EOrcenAction::Idle && GetVelocity().Size2D()>1.);
            if (Action==EOrcenAction::Idle)
            {
                GetCharacterMovement()->MaxWalkSpeed = GroundSpeed(bSprinting ? OrcenTuning().SprintSpeed : OrcenTuning().WalkSpeed);
                AddMovementInput(FVector::ForwardVector,1.f,true);
                Move(this);
                if (bSprinting && GetDistanceTo(Runner)<115.)
                {
                    Attack();
                    ++Cuts;
                }
            }
            Advance(FlightDt,this);
        }
        Check(bKeptRunning && WalkGap>OrcenTuning().KnifeReach &&
            (bSprint ? Cuts>1 && !Runner->IsAlive() && !bExhausted : GetDistanceTo(Runner)>WalkGap),
            bSprint ? TEXT("a sprint and repeated moving cuts catch a full-health collaborator before player exhaustion") :
                TEXT("a walking player falls behind a witness across multiple escape goals and the old timeout"));
        UpdateSprint(FlightDt,false);
        Place(this,Start,Victim);
    }

    Clear();
    auto* Caster = Spawn(4,Ear,Victim);
    Guard = Spawn(1,Observer,Away);
    Witness = Spawn(7,Victim,Player);
    Place(this,Victim+FVector(0.,-250.,0.),Victim);
    const float WitnessHealth = Witness->HP;
    const FVector WitnessReport = Witness->LastSeenLocation();
    Caster->BoltLocation = Ear+FVector(65.,0.,50.);
    Caster->BoltVelocity = FVector(OrcenTuning().BoltSpeed,0.,0.);
    Caster->BoltDamage = OrcenTuning().Enemies[3].Damage;
    Caster->BoltTime = 2.f;
    Caster->StepMagic(1.f);
    Witness->Advance(.65f,this);
    Witness->UpdateBystander(.1f,this);
    Check(Caster->BoltTime <= 0.f && Witness->HP < WitnessHealth && Witness->IsAlive() &&
        Witness->IsBystanderFleeing() && Witness->GetPendingMovementInputVector().X > .1 &&
        !Witness->IsCalling() && !Witness->bHasContact && Witness->LastSeenLocation().Equals(WitnessReport) &&
        Quiet(Guard),TEXT("a caster's bolt makes a passive witness flee without reporting the player"));

    Clear();
    {
        TGuardValue<float> CallRange(OrcenTuning().AlertRadius,300.f);
        Guard = Spawn(1,Ear,Away);
        Criminal = Spawn(6,Victim,Player);
        Witness = Spawn(7,Observer+FVector(0.,130.,0.),Player);
        Collaborator = Spawn(8,Observer,Player);
        AttackFrom(Player,Criminal);
        const FVector ReportedPoint = GetActorLocation();
        Place(this,FVector(-180.,0.,98.15),Victim);
        Collaborator->UpdateBystander(.1f,this);
        Check(Witness->IsCalling() && !Witness->IsBystanderSeekingHelp() && Quiet(Guard) &&
            Collaborator->IsBystanderSeekingHelp() && !Collaborator->GetPendingMovementInputVector().IsNearlyZero(),
            TEXT("out of shouting range only the collaborator goes looking for a guard"));
        Place(Guard,Observer+FVector(-180.,0.,0.),Away);
        Collaborator->ConsumeMovementInputVector();
        Collaborator->UpdateBystander(.1f,this);
        Check(Guard->IsListening() && Guard->LastSeenLocation().Equals(ReportedPoint,1.) &&
            Guard->ReportSourceId()==Collaborator->GuardId && !Collaborator->IsBystanderSeekingHelp() &&
            Collaborator->GetPendingMovementInputVector().IsNearlyZero(),
            TEXT("after finding a guard the collaborator delivers the saved report and stops seeking help"));
    }

    Clear();
    const FVector Interview(-650.,810.,98.15), VisiblePoint(-360.,520.,98.15), Lost(-305.,420.,98.15);
    Guard = Spawn(1,BehindPier,Interview);
    Collaborator = Spawn(8,Interview,VisiblePoint);
    Place(this,BehindPier,Victim);
    Guard->Alert(this);
    Place(this,VisiblePoint,Lost);
    Guard->bHasContact = false;
    Guard->BeginSweep();
    const FVector Prior = Guard->LastSeenLocation();
    Collaborator->UpdateBystander(.1f,this);
    const bool bPrivate = Guard->bFanningOut && !Guard->IsListening() && !Guard->HasSight(this) &&
        Collaborator->HasSight(this) && Guard->LastSeenLocation().Equals(Prior);
    Place(this,Lost,Victim);
    Place(Collaborator,HiddenAttacker,Lost);
    Guard->UpdateEnemy(.05f,this);
    Check(bPrivate && !Guard->HasSight(Collaborator) && !Guard->IsListening() && Guard->LastSeenLocation().Equals(Prior),
        TEXT("a searcher cannot question a collaborator on the other side of the pier"));
    Place(Collaborator,Interview,VisiblePoint);
    Place(Guard,BehindPier,Interview);
    Guard->UpdateEnemy(.05f,this);
    Check(Guard->IsListening() && Guard->ReportSourceId()==Collaborator->GuardId &&
        Guard->LastSeenLocation().Equals(VisiblePoint,1.) && !Guard->bHasContact &&
        !Guard->bRecognizedPlayer && !Collaborator->SearchPartyId(),
        TEXT("a searcher asks a nearby collaborator and receives the last visible position without identification"));
    Place(Guard,Guard->GetActorLocation()+FVector(-350.,0.,0.),Lost);
    Collaborator->ConsumeMovementInputVector();
    Collaborator->UpdateBystander(.2f,this);
    Check(!Collaborator->IsBystanderSeekingHelp() && Collaborator->GetPendingMovementInputVector().IsNearlyZero(),
        TEXT("after relaying a sighting the collaborator does not follow the searcher"));

    Clear();
    UE_LOG(LogTemp,Display,TEXT("ORCEN_BYSTANDER_TEST %s (%d failures)"),Failures ? TEXT("FAILED") : TEXT("PASS"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
}
#endif
