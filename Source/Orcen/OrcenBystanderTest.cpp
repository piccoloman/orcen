#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenArena.h"
#include "OrcenGameMode.h"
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
        ActiveReportWeak.Reset();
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
            if (UpperSentry) Place(UpperSentry,PatrolAtLadder,PatrolAtLadder-FVector(0.,100.,0.));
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
    Check(Criminal->HasSight(this) && Witness->HasSight(this) && Collaborator->HasSight(this) &&
        Quiet(Criminal) && Quiet(Witness) && Quiet(Collaborator) && Quiet(Guard) && Quiet(Cleric),
        TEXT("all three ignore ordinary visible movement while the abbey is quiet"));
    Guard->Alert(this);
    Place(Guard,Player,Victim);
    Place(this,Away,Victim);
    Guard->bHasContact = false;
    Guard->BeginSweep();
    Check(Guard->bFanningOut && !Criminal->SearchPartyId() && !Witness->SearchPartyId() && !Collaborator->SearchPartyId(),
        TEXT("guard alerts and sweep invitations never recruit civilians"));

    Clear();
    const FVector HiddenAttacker(-440.,520.,98.15), HiddenVictim(-330.,520.,98.15);
    const FVector BehindPier(-820.,520.,98.15);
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

    for (int32 Role : {7,8})
    {
        Clear();
        Guard = Spawn(1,Ear,Away);
        Criminal = Spawn(6,Victim,Player);
        auto* Civilian = Spawn(Role,Observer,Player);
        auto* TurnedAway = Spawn(Role,Observer+FVector(150.,0.,0.),Observer+FVector(240.,0.,0.));
        if (Role == 8) Criminal->HP = OrcenTuning().KnifeDamage;
        const float Health = Criminal->HP;
        AttackFrom(Player,Criminal);
        Civilian->UpdateBystander(.1f,this);
        TurnedAway->UpdateBystander(.1f,this);
        Check(Criminal->HP<Health && (Role==7 ? Criminal->IsAlive() : !Criminal->IsAlive()) &&
            Civilian->HasSight(this) && Civilian->IsCalling() && Quiet(TurnedAway) &&
            Guard->bAlerted && !Guard->bHasContact && !Guard->bRecognizedPlayer &&
            Guard->LastSeenLocation().Equals(GetActorLocation(),1.) && !Civilian->SearchPartyId(),
            Role==7 ? TEXT("a visible assault makes the witness shout a secondhand alert") :
                TEXT("a visible killing makes the collaborator report without identifying the attacker to the guard"));
    }

    for (int32 Role : {7,8})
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
                TEXT("an attacked collaborator flees instead of fighting"));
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
