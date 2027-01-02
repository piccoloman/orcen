#include "OrcenFighter.h"

#if !UE_BUILD_SHIPPING
#include "OrcenGameMode.h"
#include "Components/BoxComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "UnrealClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

void AOrcenFighter::RunBellTest()
{
    static bool bFinished = false;
    if (bFinished || GetWorld()->GetTimeSeconds() < .25f) return;
    bFinished = true;

    int32 Failures = 0;
    auto Check = [&](bool bPass, const TCHAR* What)
    {
        if (!bPass) ++Failures;
        UE_LOG(LogTemp,Display,TEXT("ORCEN_BELL_TEST %s %s"), bPass ? TEXT("ok") : TEXT("FAIL"), What);
    };
    auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
    if (!Game)
    {
        Check(false,TEXT("abbey game mode is available"));
        FPlatformMisc::RequestExitWithStatus(false,1);
        return;
    }

    const auto& T = OrcenTuning();
    const FVector Bell = Game->BellPoint();
    const FVector East = FVector::ForwardVector;
    constexpr float Dt = 1.f/60.f;

    TArray<AOrcenFighter*> Actors;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        if (*It != this) Actors.Add(*It);
    auto Clear = [&]()
    {
        for (auto* Actor : Actors) Actor->Destroy();
        Actors.Reset();
    };
    auto Place = [](AOrcenFighter* Pawn, const FVector& At, const FVector& Direction)
    {
        auto* Movement = Pawn->GetCharacterMovement();
        Pawn->ConsumeMovementInputVector();
        Movement->StopMovementImmediately();
        Pawn->SetActorLocationAndRotation(At,Direction.Rotation());
        Movement->SetMovementMode(MOVE_Walking);
    };
    auto Spawn = [&](int32 RosterKind, const FVector& At, const FVector& Direction)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Pawn = GetWorld()->SpawnActor<AOrcenFighter>(At,Direction.Rotation(),Params);
        check(Pawn);
        Pawn->InitializeEnemy(RosterKind,FVector::ZeroVector);
        Pawn->SetActorTickEnabled(false);
        Place(Pawn,At,Direction);
        Actors.Add(Pawn);
        return Pawn;
    };
    auto Update = [&](AOrcenFighter* Pawn, float Seconds)
    {
        if (Pawn->IsBystander()) Pawn->UpdateBystander(Seconds,this);
        else Pawn->UpdateEnemy(Seconds,this);
        Pawn->Advance(Seconds,this);
    };
    auto Recognize = [&](AOrcenFighter* Pawn)
    {
        for (int32 I = 0; I < 120 && !Pawn->bRecognizedPlayer; ++I) Update(Pawn,Dt);
    };
    auto Move = [](AOrcenFighter* Pawn)
    {
        auto* Movement = Pawn->GetCharacterMovement();
        Movement->TickComponent(Dt,LEVELTICK_All,&Movement->PrimaryComponentTick);
    };

    const FVector NearStart = Bell - East*960.;
    const FVector FarStart = Bell - East*2700.;
    for (int32 Role : {1,5})
    {
        Clear();
        Place(this,NearStart-East*425.,East);
        auto* Listener = Spawn(1,Bell-East*1400.+FVector(0.,280.,0.),East);
        auto* Runner = Spawn(Role,NearStart,-East);
        Recognize(Runner);
        Check(Runner->bRecognizedPlayer && Runner->IsRunningToBell() && !Runner->IsWindup() &&
            Listener->IsListening() && Listener->ReportSourceId() == Runner->GuardId,
            Role == 5 ? TEXT("a priest shares the normal alert and runs for the nearby bell") :
                TEXT("a guard shouts before running for the nearby bell"));
        Place(this,FarStart-East*500.,East);
        for (int32 I=0; I<30; ++I) Update(Listener,Dt);
        Check(!Listener->IsRunningToBell() && !Listener->bRecognizedPlayer && Listener->bAlerted,
            TEXT("a listener in range acts on the report without running to the bell"));
        Place(Listener,NearStart+FVector(0.,280.,0.),East);
        Place(this,Listener->GetActorLocation()+East*400.,-East);
        Recognize(Listener);
        Check(Listener->bRecognizedPlayer && Listener->IsRunningToBell(),
            TEXT("the listener can still run after confirming the player personally"));
    }

    // Follow a call into the radius after the witness has lost the player.
    // Neither the call nor an earlier personal sighting is current contact.
    for (int32 Role : {1,5})
    {
        Clear();
        auto* Listener = Spawn(Role,FarStart,East);
        auto* Speaker = Spawn(3,FarStart-East*500.,East);
        Place(this,FarStart-East*150.,East);
        Speaker->Alert(this);
        Place(this,FarStart-East*800.,East);
        Update(Listener,.35f);
        Place(Listener,NearStart,East);
        Update(Listener,Dt);
        Check(!Listener->IsRunningToBell() && !Listener->bHasContact && !Listener->bRecognizedPlayer,
            TEXT("entering bell range during a secondhand pursuit does not trigger a run"));
    }

    for (int32 Role : {1,9})
    {
        for (bool bConfigured : {false,true})
        {
            Clear();
            Place(this,FarStart-East*400.,East);
            auto* Observer = Spawn(Role,FarStart,-East);
            Observer->bBellOnRecognition = bConfigured;
            Recognize(Observer);
            Check(Observer->bRecognizedPlayer && Observer->IsRunningToBell() == bConfigured,
                bConfigured ? (Role == 9 ? TEXT("a suspicious collaborator can warn the map on recognition") :
                    TEXT("a recognition flag overrides the bell's normal alert radius")) :
                    TEXT("recognizing beyond alert range does not normally send an observer to the bell"));
            if (Role == 1 && !bConfigured)
            {
                Place(Observer,NearStart,East);
                Update(Observer,Dt);
                Check(Observer->bRecognizedPlayer && !Observer->bHasContact && !Observer->IsRunningToBell(),
                    TEXT("remembered identity alone cannot start a run after losing sight"));
            }
        }
    }

    for (bool bDead : {false,true})
    {
        for (bool bOccluded : {true,false})
        {
            Clear();
            Place(this,FarStart-East*500.,East);
            auto* Observer = Spawn(1,FarStart,East);
            auto* Casualty = Spawn(1,FarStart+East*420.,East);
            if (bDead) Casualty->Kill(nullptr);
            else Casualty->HP *= .5f;
            Observer->bBellOnCasualty = true;
            AActor* Wall = nullptr;
            if (bOccluded)
            {
                Wall = GetWorld()->SpawnActor<AActor>();
                auto* Cover = NewObject<UBoxComponent>(Wall);
                Wall->SetRootComponent(Cover);
                Cover->SetBoxExtent(FVector(25.,125.,175.));
                Cover->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                Cover->SetCollisionResponseToAllChannels(ECR_Ignore);
                Cover->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
                Cover->RegisterComponent();
                Wall->SetActorLocation(FarStart+East*210.);
            }
            Update(Observer,Dt);
            Check(Observer->IsRunningToBell() == !bOccluded && !Observer->bRecognizedPlayer,
                bOccluded ? TEXT("an occluded casualty gives the observer no bell report") :
                    bDead ? TEXT("a visible body can send its observer to the bell") :
                    TEXT("a visible injury can send its observer to the bell"));
            if (Wall) Wall->Destroy();
        }
    }

    Clear();
    {
        Place(this,FarStart-East*450.,East);
        auto* Observer = Spawn(8,FarStart,East);
        auto* Attacker = Spawn(4,FarStart+FVector(0.,400.,0.),-FVector::RightVector);
        Observer->bBellOnCasualty = true;
        Observer->ReceiveHit(Attacker,10.f,true);
        Update(Observer,Dt);
        const bool bStarted = Observer->IsRunningToBell();
        Observer->Kill(nullptr);
        Check(bStarted && !Observer->IsRunningToBell() && !Game->HasBellRung(),
            TEXT("a configured collaborator can rally over their own injury and be stopped on the way"));
    }

    Clear();
    {
        Place(this,Bell-East*400.,East);
        auto* Runner = Spawn(1,Bell-East*45.,East);
        Runner->ReceiveHit(this,10.f);
        Runner->Advance(.25f,this);
        Update(Runner,.15f);
        const bool bPulling = Runner->BellPullProgress > 0.f && !Game->HasBellRung();
        Runner->ReceiveHit(this,10.f);
        Update(Runner,.25f);
        Check(bPulling && Runner->BellPullProgress == 0.f && !Game->HasBellRung(),
            TEXT("stagger interrupts a pull before the alarm sounds"));
    }
    Clear();
    {
        Place(this,NearStart-East*425.,East);
        int32 Role = 1;
        FParse::Value(FCommandLine::Get(),TEXT("OrcenBellRinger="),Role);
        auto* Runner = Spawn(Role,NearStart,-East);
        Runner->bBellOnRecognition = Runner->IsBystander();
        auto* Witness = Spawn(7,Bell-East*3000.+FVector(0.,360.,0.),-East);
        Witness->SecondaryPostOffset = East*200.;
        const FVector NewPost = Witness->Home+Witness->SecondaryPostOffset;
        Recognize(Runner);
        const FVector Report = Runner->LastSeenLocation();
        Place(this,FVector(-1800.,0.,Bell.Z),-East);

        // This listener missed the original shout. In the guard case a
        // second witness is already fighting far out of earshot at the ring.
        auto* Distant = Spawn(2,Bell-East*350.+FVector(0.,-300.,0.),East);
        Distant->SecondaryPostOffset = -East*160.;
        const FVector GuardPost = Distant->Home+Distant->SecondaryPostOffset;
        Distant->SecondaryPatrolOffset = FVector(0.,-230.,0.);
        auto* Pursuer = Role == 1 ? Spawn(3,GetActorLocation()+East*180.,-East) : nullptr;
        if (Pursuer) Pursuer->Alert(this);
        const int32 LiveId = Pursuer ? Pursuer->SearchPartyId() : 0;
        int32 RingCount = 0;
        bool bCorrectRinger = false;
        const FDelegateHandle RingHandle = Game->OnBellRung.AddLambda([&](AOrcenFighter& Ringer)
        {
            ++RingCount;
            bCorrectRinger = &Ringer == Runner;
        });
        for (int32 I = 0; I < 600 && !Game->HasBellRung(); ++I)
        {
            Update(Runner,Dt);
            Move(Runner);
        }
        Check(Game->HasBellRung() && RingCount == 1 && bCorrectRinger &&
            FVector::Dist(Runner->GetActorLocation(),Bell) < 110.,
            TEXT("the guard traverses the aisle to the rope and broadcasts one bell event"));
        Check(Distant->bHeardBell && Witness->bHeardBell && Distant->SearchLeader() == Runner &&
            Distant->LastSeenLocation().Equals(Bell,1.) && Distant->SearchDestination().Equals(Bell,1.) &&
            !Distant->bRecognizedPlayer && !Witness->SearchPartyId() &&
            Runner->LastSeenLocation().Equals(Report,1.) && Distant->bAlerted && !Runner->bSearching &&
            Runner->SearchSecondsLeft() == 0.f,
            TEXT("the ringer leads pursuit with a personal lead while the bell alone reveals only its source"));

        Check(Distant->Home.Equals(GuardPost,1.) &&
            Distant->PatrolEnd.Equals(GuardPost+Distant->SecondaryPatrolOffset,1.) &&
            Witness->Home.Equals(NewPost,1.) && Witness->PatrolEnd.Equals(NewPost,1.) &&
            FVector::Dist(Witness->GetActorLocation(),NewPost)>150.,
            TEXT("the ring assigns a guard route and a civilian post without teleporting anyone"));
        for (int32 I=0; I<180; ++I)
        {
            Update(Witness,Dt);
            Move(Witness);
        }
        Check(FVector::Dist(Witness->GetActorLocation(),NewPost)<35. && !Witness->SearchPartyId() &&
            Runner->bAlerted,TEXT("the witness walks to the new post during pursuit"));

        if (Pursuer)
        {
            Check(Pursuer->bHasContact && Pursuer->LastSeenLocation().Equals(GetActorLocation(),1.) &&
                LiveId && LiveId != Distant->SearchPartyId() && LiveId == Pursuer->SearchPartyId(),
                TEXT("ringing during combat preserves the pursuit and the witness's current sighting"));
            Pursuer->Alert(this);
            Check(Pursuer->IsSearchLeader() && !Pursuer->AdvanceSearchClock(T.SearchTime+1.f) &&
                Pursuer->bHasContact,TEXT("a live witness takes over without starting the sweep clock"));

            // The bell listener can search locally without hearing the fight.
            Place(Runner,Pursuer->GetActorLocation()+East*350.,East);
            Place(Distant,Bell,East);
            Distant->UpdatePartyCommunication(Dt);
            Distant->TimeUnseen = T.ChaseCallInterval + 1.f;
            Distant->ApproachReport(Dt);
            Check(Distant->bFanningOut && Distant->SearchPartyId() != LiveId &&
                Distant->LastSeenLocation().Equals(Bell,1.),TEXT("an isolated listener searches at the bell"));
            Distant->AdvanceSearchClock(T.SearchTime+.1f);
            Check(!Distant->SearchPartyId() && !Distant->bAlerted && !Distant->bSearching &&
                Distant->bHeadingHome && Distant->Home.Equals(GuardPost,1.) && Pursuer->bHasContact,
                TEXT("a local searcher returns to the new post while the witness keeps chasing"));

            // The ringer hears a normal call before contact is lost.
            Runner->TimeUnseen = 1.f;
            Pursuer->Alert(this);
            Pursuer->UpdatePartyCommunication(T.ChaseCallInterval);
            Runner->AdvanceChaseCall(T.ChaseReaction+.1f);
            Check(Runner->LastSeenLocation().Equals(GetActorLocation(),1.) &&
                Distant->LastSeenLocation().Equals(Bell,1.),TEXT("only a nearby listener receives the updated position"));
            Pursuer->bHasContact = false;
            Place(Pursuer,GetActorLocation(),East);
            Pursuer->BeginSweep();
            Check(Pursuer->bSearching && Runner->bSearching, TEXT("losing contact starts the normal shared search"));
            Place(this,GetActorLocation()+East*120.,-East);
            Pursuer->Alert(this);
            Runner->AdvanceChaseCall(T.ChaseReaction+.1f);
            Check(Pursuer->SearchPartyId() != LiveId && Runner->SearchPartyId() == Pursuer->SearchPartyId() &&
                Runner->bAlerted && !Runner->bSearching && Pursuer->bHasContact,
                TEXT("every member can leave the sweep for a fresh pursuit"));
            Pursuer->bHasContact = false;
            Place(Pursuer,GetActorLocation(),East);
            Pursuer->BeginSweep();
        }
        else
        {
            for (int32 I = 0; I < 480 && Runner->SearchLeader() == Runner && !Runner->bFanningOut; ++I)
            {
                Update(Runner,Dt);
                Move(Runner);
            }
            Check(Runner->IsSearchLeader() && Runner->bFanningOut && Runner->bSearching,
                TEXT("the ringer returns to the observed location and begins the sweep"));
            const float Remaining = Runner->SearchSecondsLeft();
            if (Role == 5)
            {
                Runner->Kill(nullptr);
                Check(Distant->IsSearchLeader() &&
                    FMath::IsNearlyEqual(Distant->SearchSecondsLeft(),Remaining),
                    TEXT("a fallen priest hands over the search and its deadline"));
            }
        }
        auto* LastLeader = Pursuer ? Pursuer : Distant->SearchLeader();
        const float Remaining = LastLeader ? LastLeader->SearchSecondsLeft() : 0.f;
        if (Remaining > 0.f) LastLeader->AdvanceSearchClock(Remaining+.1f);
        Check(Remaining > 0.f && !LastLeader->SearchPartyId() && !Distant->SearchPartyId() &&
            !Distant->bSearching && Distant->PatrolEnd.Equals(Distant->Home+Distant->SecondaryPatrolOffset,1.),
            TEXT("ending the search preserves the post and route assigned at the ring"));

        Place(Distant,FVector(-200.,0.,Bell.Z),East);
        Place(this,FVector(200.,0.,Bell.Z),-East);
        const auto Perception = Distant->SensePlayer(this);
        const float Exposure = T.DetectTime*.2f;
        Distant->Awareness = 0.f;
        Distant->UpdateRecognition(Exposure,this,Perception);
        const float AlarmedProgress = Distant->Awareness;
        Distant->bHeardBell = Distant->bRecognizedPlayer = false;
        Distant->RecognitionMultiplier = 1.f;
        Distant->Awareness = 0.f;
        Distant->UpdateRecognition(Exposure,this,Perception);
        Check(Perception.bClear && AlarmedProgress > Distant->Awareness &&
            Distant->Awareness > 0.f,TEXT("bell suspicion speeds recognition even after the first search ends"));

        Place(this,Bell-East*600.,East);
        auto* Next = Runner->IsAlive() ? Runner : Distant;
        Place(Next,Bell,-East);
        for (int32 I = 0; I < 60; ++I) Update(Next,Dt);
        Check(RingCount == 1 && !Next->IsRunningToBell(),TEXT("fresh recognition cannot ring the same alarm twice"));
        Game->OnBellRung.Remove(RingHandle);
    }

    UE_LOG(LogTemp,Display,TEXT("ORCEN_BELL_TEST %s (%d failures)"),Failures ? TEXT("FAIL") : TEXT("PASS"),Failures);
    FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
}

// Exercise the live encounter, including all movement, AI and search ticks.
void AOrcenFighter::RunBellSceneTest()
{
    static bool bStarted = false, bRan = false, bPulled = false, bShared = false, bSwept = false, bDone = false;
    static double RangAt = -1.;
    const double Now = GetWorld()->GetTimeSeconds();
    if (bDone || Now < .25) return;
    auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
    const FVector Rope = Game->BellPoint();
    static const bool bShots = FParse::Param(FCommandLine::Get(),TEXT("OrcenBellShots"));
    auto Capture = [](const TCHAR* Name)
    {
        const FString Directory = FPaths::ProjectSavedDir()/TEXT("Screenshots/OrcenBell");
        IFileManager::Get().MakeDirectory(*Directory,true);
        FScreenshotRequest::RequestScreenshot(Directory/Name,false,false);
    };
    if (!bStarted)
    {
        bStarted = true;
        SetActorLocation(Rope-FVector(1200,0,0));
        if (bShots)
        {
            const FVector Eye = Rope+FVector(-415,-210,92);
            auto* Lens = GetWorld()->SpawnActor<ACameraActor>(Eye,(Rope+FVector(-45,0,82)-Eye).Rotation());
            Lens->GetCameraComponent()->SetFieldOfView(78.f);
            CastChecked<APlayerController>(GetController())->SetViewTarget(Lens);
        }
        return;
    }
    static TMap<int32,FVector> OriginalPosts;
    bool bAllHeard = true, bAllSwitched = true, bSearchingNow = false, bCiviliansArrived = true;
    AOrcenFighter* Lead = nullptr;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (!It->Kind || !It->IsAlive()) continue;
        if (!bRan && It->IsRunningToBell())
        {
            bRan = true;
            // Remove all new player cues for the rest of the scenario.
            GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            SetActorLocation(Rope+FVector(0,0,4000));
        }
        if (!bPulled && It->BellPullProgress >= .65f)
        {
            bPulled = true;
            if (bShots) Capture(TEXT("Pull.png"));
        }
        bAllHeard &= It->bHeardBell;
        if (!It->bHeardBell) OriginalPosts.Add(It->GuardId,It->Home);
        bAllSwitched &= It->bHeardBell && (!It->PatrolEnd.Equals(It->Home,1.) ||
            !It->Home.Equals(OriginalPosts.FindRef(It->GuardId),1.));
        if (It->IsBystander()) bCiviliansArrived &= FVector::Dist(It->GetActorLocation(),It->Home) < 40.;
        bSearchingNow |= It->SearchPartyId() != 0;
        if (!It->IsGuard()) continue;
        if (It->IsSearchLeader() && It->bFanningOut) bSwept = true;
        if (It->IsSearchLeader() && FVector::Dist(It->GetActorLocation(),Rope)<85.) Lead = *It;
        bAllHeard &= It->SearchLeader() != nullptr;
    }
    if (Game->HasBellRung() && RangAt < 0.)
    {
        RangAt = Now;
        bShared = bAllHeard && bAllSwitched && Lead && FVector::Dist(Lead->GetActorLocation(),Rope)<85.;
    }
    static bool bSwing = false;
    if (RangAt >= 0. && !bSwing && Now-RangAt >= .26)
    {
        bSwing = true;
        if (bShots) Capture(TEXT("Swing.png"));
    }
    if ((!bSwept || bSearchingNow || !bCiviliansArrived) && Now < 50.) return;
    bDone = true;
    const bool bPass = bRan && bPulled && bShared && bSwept && !bSearchingNow && bAllSwitched && bCiviliansArrived;
    UE_LOG(LogTemp,Display,TEXT("ORCEN_BELLSCENE_TEST %s run %d pull %d shared %d sweep %d active %d patrol %d civilians %d ring %.2f end %.2f"),
        bPass ? TEXT("PASS") : TEXT("FAIL"),bRan,bPulled,bShared,bSwept,bSearchingNow,bAllSwitched,bCiviliansArrived,RangAt,Now);
    FPlatformMisc::RequestExitWithStatus(false,bPass ? 0 : 1);
}
#endif
