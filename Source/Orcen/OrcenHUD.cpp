#include "OrcenGameMode.h"
#include "OrcenArena.h"
#include "OrcenFighter.h"
#include "OrcenHills.h"
#include "OrcenRecorder.h"
#include "OrcenSearchCoverage.h"
#include "OrcenVideo.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

void AOrcenHUD::Rect(float X, float Y, float Width, float Height, FLinearColor Color)
{
    DrawRect(Color,X*Scale,Y*Scale,Width*Scale,Height*Scale);
}

void AOrcenHUD::Label(const FString& Text, float X, float Y, FLinearColor Color, float Size, bool Center)
{
    float Left = X*Scale, Top = Y*Scale;
    UFont* Font = GEngine->GetMediumFont();
    if (Center)
    {
        float Width, Height;
        GetTextSize(Text,Width,Height,Font,Size*Scale);
        Left -= Width*.5f;
    }
    DrawText(Text,{0,0,0,.85f},Left+1,Top+1,Font,Size*Scale);
    DrawText(Text,Color,Left,Top,Font,Size*Scale);
}

void AOrcenHUD::DrawHUD()
{
    Super::DrawHUD();
    AOrcenFighter* Hero = Cast<AOrcenFighter>(PlayerOwner->GetPawn());
    if (!Hero || !Canvas || !Canvas->SizeX || !Canvas->SizeY) return;
    Scale = FMath::Min(Canvas->SizeX/1280.f, Canvas->SizeY/720.f);
    W = Canvas->SizeX / Scale;
    H = Canvas->SizeY / Scale;
    bool bVideoSaved = false;
    if (OrcenVideo::ConsumeResult(bVideoSaved))
    {
        const FString Result = bVideoSaved ? TEXT("Video saved") : TEXT("Video save failed");
        if (CaptureStatus.EndsWith(TEXT("Saving video")))
            CaptureStatus.ReplaceInline(TEXT("Saving video"),*Result);
        else CaptureStatus = Result;
        CaptureStatusUntil = FPlatformTime::Seconds() + 4.;
        if (bMenu) Notice = CaptureStatus;
    }
    if (bMenu) { DrawMenu(); return; }
    const bool Pad = CastChecked<AOrcenController>(PlayerOwner)->bGamepadHints;
    const FLinearColor Dark(.015f,.018f,.021f,.87f), Pearl(.97f,.92f,.80f), Gold(.96f,.66f,.21f);
    const FLinearColor Red(.76f,.06f,.035f), Amber(1.f,.40f,.055f), Cool(.34f,.76f,.78f);
    const FLinearColor Mint(.23f,1.f,.58f);
    const auto* Game = GetWorld()->GetAuthGameMode<AOrcenGameMode>();
    auto NameFor = [Game](const AOrcenFighter& Fighter)
    {
        if (Game)
            if (const FString* Name = Game->GuardNames().Find(Fighter.GuardId)) return *Name;
        return FString(AOrcenGameMode::KindName(Fighter.RosterKind()));
    };
    // Sample after actor movement, once per search. Draw the field beneath
    // combat labels so debug markers cannot hide a windup or health bar.
    OrcenCoverage::FDebugCounts Coverage;
    TArray<const AOrcenFighter*,TInlineAllocator<6>> Searches;
    const bool bVision = OrcenTuning().ShowVisionCones();
    if (bVision)
    {
        for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
        {
            if (!It->bFanningOut || !It->IsAlive()) continue;
            const auto* Lead = It->SearchLeader();
            if (Lead && Lead != *It) continue;
            Searches.Add(*It);
            const auto Group = OrcenCoverage::DebugCounts(**It,this);
            Coverage.Visible += Group.Visible;
            Coverage.Past += Group.Past;
            Coverage.Unchecked += Group.Unchecked;
        }
    }
    int32 Guards = 0, Living = 0, Alerted = 0, Suspicious = 0;
    bool Bolt = false, Spotted = false;
    const bool OnLadder = Hero->IsOnLadder();
    float WindupAbove = -1.f, WindupBelow = -1.f;
    auto AboveHero = [Hero](const AOrcenFighter* Other)
    {
        return Other->IsOnLadder() ? Other->LadderProgress() > Hero->LadderProgress() :
            Other->GetActorLocation().Z > OrcenGallery::DeckZ;
    };
    FVector Eye;
    FRotator View;
    PlayerOwner->GetPlayerViewPoint(Eye, View);
    // Place priests last so a shielding guard keeps the attack bar
    // over their head, regardless of the order in which they spawned.
    TArray<AOrcenFighter*,TInlineAllocator<2>> Priests, Patients;
    TArray<AOrcenFighter*,TInlineAllocator<7>> Roster;
    TArray<const AOrcenFighter*,TInlineAllocator<4>> RecognitionBars;
    TArray<FVector2D,TInlineAllocator<6>> GuardLabels;
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (It->IsPriest())
        {
            Priests.Add(*It);
            if (It->IsAlive() && It->HealingTarget()) Patients.Add(It->HealingTarget());
        }
        else if (It->IsGuard() || It->IsBystander()) Roster.Add(*It);
    }
    Roster.Append(Priests);
    for (AOrcenFighter* F : Roster)
    {
        const bool bGuard = F->IsGuard();
        const bool bBystander = F->IsBystander();
        Guards += bGuard;
        if (!F->IsAlive()) continue;
        Living += bGuard;
        const bool Windup = F->IsWindup() ||
            (F->IsLadderAttacking() && F->LadderAttackProgress()<F->LadderImpactFraction());
        const bool Healing = F->IsPriest() && F->HealingTarget() && F->HealingTarget()->IsAlive();
        const bool Receiving = Patients.Contains(F);
        Alerted += bGuard && F->bAlerted;
        const float Progress = F->DetectionProgress();
        const bool Recognizing = F->IsRecognizingPlayer();
        const bool Confirmed = F->bHasContact && Progress >= 1.f;
        Spotted |= (bGuard && F->bAlerted && F->bHasContact) || Confirmed;
        const bool Investigating = !F->bAlerted && (F->bSearching || Recognizing);
        Suspicious += Investigating;
        // A high landing can put the entire overhead marker above the camera.
        // Collect progress before projection, occlusion and distance culling.
        if (OrcenTuning().bDebugOverlays && (Recognizing || (Confirmed && F->IsCalling())))
            RecognitionBars.Add(F);
        Bolt |= F->Kind == 4 && Windup;
        if (!Healing && !Receiving && !Windup && !F->IsRunningToBell() && !F->bAlerted && !F->bSearching && !F->IsListening() && Progress <= 0.f &&
            FVector::DistSquared(F->GetActorLocation(), Hero->GetActorLocation()) > FMath::Square(1100.)) continue;
        // On a ladder an overhead label would cover the next climber.
        // Anchor the label beside the opponent's shoulder instead.
        const bool InReach = OnLadder && Hero->CanHitOnLadder(F);
        FVector2D Pixel = FVector2D::ZeroVector;
        const bool Projected = PlayerOwner->ProjectWorldLocationToScreen(
            F->GetActorLocation()+FVector(0,0,InReach ? 40. : 128.),Pixel);
        float X = Pixel.X/Scale;
        const float Y = Pixel.Y/Scale - 20;
        if (InReach)
            X += (X>W-220 || (Y>H-150 && X>W-730)) ? -145 : 145;
        bool ShowMarker = Projected && Y >= 30 && Y <= H-50 && X >= 66 && X <= W-66;
        if (ShowMarker && !bVision && (bBystander || Healing || Receiving ||
            FMath::Abs(F->GetActorLocation().Z-Hero->GetActorLocation().Z)>55.))
        {
            // The camera channel blocks on the actual floor and parapets.
            // Every fighter capsule ignores it, including nearby allies.
            const FVector Head = F->GetActorLocation()+FVector(0,0,F->Kind==3 ? 81. : 70.);
            ShowMarker = !GetWorld()->LineTraceTestByChannel(Eye,Head,ECC_Camera) ||
                !GetWorld()->LineTraceTestByChannel(Eye,Head-FVector(0,0,36.),ECC_Camera);
        }
        // Keep the two threats separate when a guard's tell is clipped,
        // hidden by the lip, or covered by a notification.
        if (InReach && Windup && (!ShowMarker || Y < 65 || Y > H-145 ||
            (Y<165 && FPlatformTime::Seconds()<CaptureStatusUntil)))
        {
            float& Fill = AboveHero(F) ? WindupAbove : WindupBelow;
            Fill = FMath::Max(Fill, F->IsLadderAttacking() ?
                F->LadderAttackProgress()/F->LadderImpactFraction() : F->ActionProgress());
        }
        if (!ShowMarker) continue;
        if (F->IsPriest())
        {
            // Include both status rows and the patient's plus sign. Look
            // for the nearest free space on either side of the group.
            auto Fits = [&](float Center)
            {
                if (Center < 66 || Center > W-66) return false;
                for (const FVector2D& Other : GuardLabels)
                    if (FMath::Abs(Y-Other.Y)<64. && FMath::Abs(Center-Other.X)<160.) return false;
                return true;
            };
            if (!Fits(X))
            {
                float Best = W, Shifted = X;
                for (const FVector2D& Other : GuardLabels)
                    for (float Side : {-162.f,162.f})
                    {
                        const float Center = Other.X+Side;
                        const float Distance = FMath::Abs(Center-X);
                        if (Distance < Best && Fits(Center)) { Best = Distance; Shifted = Center; }
                    }
                X = Shifted;
            }
        }
        GuardLabels.Emplace(X,Y);
        const FLinearColor Accent = Windup || F->bAlerted || Confirmed || F->IsBystanderRetaliating() ? Amber :
            Investigating ? Gold : bBystander ? Cool : Pearl;
        FString Name = NameFor(*F);
        if (Investigating) Name += F->bFanningOut ? TEXT("  ??") : TEXT("  ?");
        if (F->bAlerted || Confirmed) Name += F->bHasContact ? TEXT("  !!") : TEXT("  !");
        const TCHAR* Status = F->IsRunningToBell() ? TEXT("TO BELL") : Healing ? TEXT("HEALING") : F->IsCalling() ? TEXT("CALLING") :
            F->IsListening() ? TEXT("RESPONDING") : F->IsPriest() && F->SeekingGuards() ? TEXT("RALLYING") :
            F->IsBystanderRetaliating() ? TEXT("RETALIATING") : F->IsBystanderFleeing() ? TEXT("FLEEING") :
            F->IsBystanderSeekingHelp() ? TEXT("SEEKING HELP") : nullptr;
        if (Status)
        {
            Rect(X-55,Y-46,110,21,Dark);
            Label(Status,X,Y-45,Healing ? Mint : F->IsCalling() ? Amber : Gold,.9f,true);
        }
        float NameWidth, NameHeight;
        GetTextSize(Name,NameWidth,NameHeight,GEngine->GetMediumFont(),.91f*Scale);
        const float HalfWidth = FMath::Max(66.f,NameWidth/(2.f*Scale)+5.f);
        Rect(X-HalfWidth,Y-25,2.f*HalfWidth,37,Dark);
        Label(Name,X,Y-24,Accent,.91f,true);
        Rect(X-61,Y-3,122*FMath::Clamp(F->HP/F->MaxHP,0.f,1.f),5,Receiving ? Mint : bBystander ? Accent : Red);
        if (Receiving)
        {
            Rect(X+66,Y-10,20,21,Dark);
            Rect(X+70,Y-1,12,3,Mint);
            Rect(X+74.5f,Y-5.5f,3,12,Mint);
        }
        if (F->IsLadderAttacking())
        {
            const float T = F->LadderAttackProgress(), Impact = F->LadderImpactFraction();
            const float Fraction = Windup ? T/Impact : (1.f-T)/(1.f-Impact);
            Rect(X-61,Y+5,122*Fraction,4,Windup ? Amber : Cool);
        }
        else if (Windup)
            Rect(X-61,Y+5,122*F->ActionProgress(),4,Amber);
        else if (Recognizing)
            Rect(X-61,Y+5,122*Progress,4,Gold);
        else if (F->Action == EOrcenAction::Recovery || F->Action == EOrcenAction::Stagger)
            Rect(X-61,Y+5,122*(1.f-F->ActionProgress()),4,Cool);
        else if (OrcenTuning().bDebugOverlays && F->Stamina<F->MaxStamina)
        {
            Rect(X-61,Y+5,122,4,FLinearColor(.14f,.14f,.14f));
            Rect(X-61,Y+5,122*F->Stamina/F->MaxStamina,4,F->bExhausted ? Amber : Cool);
        }
    }

    Rect(30,28,285,63,Dark);
    Rect(30,28,3,63,Gold);
    const bool bHills = OrcenHills::Enabled();
    if (Game && Game->HasBellRung())
        Label(TEXT("BELL   /   HIGH ALERT"),47,35,Amber,1.1f);
    else Label(bHills ? TEXT("ABBEY   HILLS") : TEXT("THE   ABBEY"),47,35,Gold,1.1f);
    Label(FString::Printf(TEXT("Guards remaining    %d / %d"),Living,Guards),47,61,Pearl);
    if (bHills && bVision)
    {
        FVector Ground = Hero->GetActorLocation();
        Ground.Z = OrcenHills::Height(Ground);
        const FVector Probe(0.,0.,30.);
        FHitResult Floor;
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(OrcenHUDTerrain),false,Hero);
        const bool bWalkable = GetWorld()->LineTraceSingleByChannel(Floor,Ground+Probe,Ground-Probe,ECC_Camera,Query) &&
            Hero->GetCharacterMovement()->IsWalkable(Floor);
        const double Slope = bWalkable ?
            FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Floor.ImpactNormal.Z,0.,1.))) : 0.;
        Rect(325,28,188,63,Dark);
        Label(TEXT("HEIGHT  /  SLOPE"),341,35,Gold,.98f);
        Label(bWalkable ? FString::Printf(TEXT("%.2f m     %.1f deg"),Ground.Z*.01,Slope) :
            FString::Printf(TEXT("%.2f m     --"),Ground.Z*.01),341,61,Pearl);
    }
    if (Alerted || Suspicious)
    {
        Rect(30,94,285,32,Dark);
        Label(FString::Printf(TEXT("%d  alerted       %d  suspicious"), Alerted, Suspicious),
            47,102,Alerted ? Amber : Gold);
    }
    if (bVision)
    {
        const int32 Total = Coverage.Visible + Coverage.Past + Coverage.Unchecked;
        const int32 SearchRows = FMath::Clamp(FMath::FloorToInt((H-427.f)/24.f),0,Searches.Num());
        Rect(30,132,285,126+24*SearchRows,Dark);
        Label(TEXT("SEARCH  COVERAGE"),47,141,Gold,.98f);
        auto Key = [&](float Top, FColor Tint, const TCHAR* Title, int32 Count)
        {
            const FLinearColor Color = FLinearColor::FromSRGBColor(Tint);
            const float Radius = Tint == OrcenCoverage::PastColor ? 5.f : Tint == OrcenCoverage::VisibleColor ? 6.f : 7.f;
            Rect(54-Radius,Top+11-Radius,Radius*2,Radius*2,Color);
            if (Tint == OrcenCoverage::PastColor) Rect(52,Top+9,4,4,Dark);
            Label(Title,72,Top,Pearl);
            Label(Total ? FString::FromInt(Count) : TEXT("--"),273,Top,Color,1.f,true);
        };
        Key(171,OrcenCoverage::VisibleColor,TEXT("Visible now"),Coverage.Visible);
        Key(198,OrcenCoverage::PastColor,TEXT("Seen earlier"),Coverage.Past);
        Key(225,OrcenCoverage::UncheckedColor,TEXT("Unchecked"),Coverage.Unchecked);
        for (int32 I = 0; I < SearchRows; ++I)
        {
            const auto* Lead = Searches[I];
            const float Top = 253+24*I;
            if (I+1 == SearchRows && SearchRows < Searches.Num())
            {
                Label(FString::Printf(TEXT("+ %d more searches"),Searches.Num()-I),47,Top,Gold,.91f);
                break;
            }
            Label(NameFor(*Lead),47,Top,Gold,.91f);
            Label(FString::Printf(TEXT("%.1f m"),Lead->CoverageRadius()*.01f),191,Top,Pearl,.94f,true);
            Label(FString::Printf(TEXT("%.1f s"),Lead->SearchSecondsLeft()),273,Top,Pearl,.94f,true);
        }
    }
    if (OrcenTuning().bDebugOverlays)
    {
        Rect(W-239,28,209,63,Dark);
        Label(TEXT("Menu / F2    Tuning"),W-135,35,Gold,1.f,true);
        Label(FString::Printf(TEXT("F8    Save last %ds"),OrcenRecorder::WindowSeconds),W-135,61,Pearl,1.f,true);
        float Top = OrcenVideo::IsEnabled() ? 130.f : 97.f;
        for (const auto* Observer : RecognitionBars)
        {
            if (Top+38 > H-132) break;
            const float Fill = Observer->DetectionProgress();
            const int32 Percent = FMath::FloorToInt(100.f*Fill);
            Rect(W-340,Top,310,38,Dark);
            Label(NameFor(*Observer),W-330,Top+3,Pearl,.88f);
            Label(FString::Printf(TEXT("%d%%"),Percent),W-62,Top+3,Gold,.9f,true);
            Rect(W-330,Top+26,290,5,{.22f,.15f,.06f});
            Rect(W-330,Top+26,290*Fill,5,Gold);
            Top += 41.f;
        }
    }
    if (OrcenVideo::IsEnabled())
    {
        Rect(W-239,94,209,30,Dark);
        Rect(W-224,104,9,9,Red);
        Label(TEXT("VIDEO BUFFER ON"),W-200,98,Pearl,.93f);
    }
    if (FPlatformTime::Seconds() < CaptureStatusUntil)
    {
        Rect(W/2-325,108,650,38,Dark);
        Label(CaptureStatus,W/2,116,Gold,1.f,true);
    }

    Rect(30,H-126,305,98,Dark);
    const FString Health = Hero->HP > 0.f && Hero->HP < 1.f ? TEXT("<1") : FString::Printf(TEXT("%.0f"),Hero->HP);
    Label(FString::Printf(TEXT("%s  /  %.0f"),*Health,Hero->MaxHP),45,H-119,Pearl,1.1f);
    Label(Spotted ? TEXT("SPOTTED") : Alerted ? TEXT("HUNTED") : Suspicious ? TEXT("SUSPECTED") : TEXT("UNSEEN"),
          208,H-118,Spotted || Alerted ? Amber : Suspicious ? Gold : Cool);
    Rect(45,H-94,275,10,{.20f,.075f,.063f});
    Rect(45,H-94,275*FMath::Clamp(Hero->HP/Hero->MaxHP,0.f,1.f),10,Red);
    const float Cost = Hero->RollCost();
    const bool Affordable = Hero->CanAffordRoll();
    const bool RollDenied = !Affordable && Hero->RollDeniedTime > 0.f;
    const bool ParryDenied = Hero->ParryDeniedTime > 0.f && !Hero->CanAffordParry();
    const FLinearColor Energy = Hero->bExhausted || RollDenied || ParryDenied || Hero->IsHoldingParry() ? Amber : Cool;
    if (ParryDenied)
        Label(FString::Printf(TEXT("NEED %.0f TO PARRY"),Hero->ParryCost()),45,H-80,Amber,.93f);
    else if (RollDenied)
        Label(FString::Printf(TEXT("NEED %.0f TO ROLL"),Cost),45,H-80,Amber,.93f);
    else Label(Hero->bExhausted ? TEXT("EXHAUSTED") : TEXT("STAMINA"),45,H-80,Energy,.93f);
    // Avoid rounding up the counter while one more roll is still unaffordable.
    Label(FString::Printf(TEXT("%d  /  %.0f"),FMath::FloorToInt(Hero->Stamina+UE_KINDA_SMALL_NUMBER),
        Hero->MaxStamina),231,H-80,Pearl,.93f);
    Rect(45,H-58,275,8,{.055f,.12f,.12f});
    Rect(45,H-58,275*FMath::Clamp(Hero->Stamina/Hero->MaxStamina,0.f,1.f),8,Energy);
    if (Cost > 0.f)
    {
        const float X = 45+275*FMath::Clamp(Cost/Hero->MaxStamina,0.f,1.f);
        Rect(X-2,H-59,4,10,Dark);
        Rect(X-1,H-60,2,10,Affordable ? Pearl : Amber);
    }
    // Put the sprint restart mark below the bar so both marks remain visible
    // when the selected costs coincide, as they do at default settings.
    if (Hero->bExhausted)
        Rect(42+2.75f*OrcenTuning().SprintRestartPercent,H-49,6,3,Pearl);
    const bool Rolling = Hero->Action == EOrcenAction::Roll;
    const float DamageFraction = Hero->IncomingDamageMultiplier();
    const FLinearColor ProgressTint = FMath::Lerp(Cool,Gold,DamageFraction);
    if (!OnLadder && !Hero->IsHoldingParry() && Hero->Action != EOrcenAction::Idle)
    {
        Rect(45,H-42,275*Hero->ActionProgress(),4,ProgressTint);
    }
    if (Hero->IsHoldingParry())
    {
        Rect(30,H-161,196,32,Dark);
        Label(TEXT("Parry held"),45,H-154,Gold,1.f);
        Label(FString::Printf(TEXT("-%.0f/s"),Hero->ParryDrainRate()),185,H-154,Amber,1.f,true);
    }
    else if (Rolling)
    {
        // A single readout tracks the live roll, including any custom timing
        // captured when the roll began.
        Rect(30,H-161,196,32,Dark);
        Label(TEXT("Roll"),45,H-154,Pearl,1.05f);
        const int32 Percent = DamageFraction <= 0.f ? 0 : FMath::Max(1,FMath::RoundToInt(100*DamageFraction));
        Label(FString::Printf(TEXT("%d%% damage"),Percent),156,H-154,ProgressTint,1.f,true);
    }
    else if (OnLadder)
    {
        Rect(30,H-161,196,32,Dark);
        Label(Hero->bCrouchedStance ? TEXT("Silent climb") : TEXT("Normal climb"),
              45,H-154,Hero->bCrouchedStance ? Cool : Pearl,1.f);
    }
    else if (Hero->IsAirborne() || Hero->bSprinting || Hero->bCrouchedStance || Hero->Action != EOrcenAction::Idle)
    {
        Rect(30,H-161,158,32,Dark);
        Label(Hero->ActionName(),45,H-154,Gold,1.05f);
    }

    const bool bPlaying = Hero->IsAlive() && Living;
    const float ParryLeft = Hero->ParryCooldownLeft();
    if (bPlaying && ParryLeft > 0.f)
    {
        // Leave the action label and the counter prompt visible together.
        const float Fraction = FMath::Clamp(ParryLeft/FMath::Max(.01f,Hero->ParryCooldownDuration()),0.f,1.f);
        const int32 Tenths = FMath::CeilToInt(ParryLeft*10.f);
        Rect(229,H-161,106,32,Dark);
        Label(FString::Printf(TEXT("PARRY  %.1fs"),Tenths*.1f),282,H-157,Amber,.9f,true);
        Rect(239,H-136,86,3,{.27f,.16f,.08f});
        Rect(239,H-136,86*Fraction,3,Amber);
    }
    if (bPlaying) Rect(W-516,H-126,486,98,Dark);
    if (bPlaying && Hero->IsUsingHideBox())
    {
        const bool bInside = Hero->Action == EOrcenAction::Hidden;
        const bool bSeen = Hero->EntryWasSeen();
        Label(TEXT("HIDING PLACE"),W-499,H-117,Gold,1.05f);
        Label(bSeen ? TEXT("Entry spotted. You can still be hit.") :
            bInside ? TEXT("You are out of sight.") : TEXT("You are visible while the lid is open."),
            W-499,H-89,bSeen ? Amber : Pearl);
        if (bInside)
            Label(!Hero->CanExitHideBox() ? TEXT("Exit blocked") :
                Pad ? TEXT("Y    Climb out") : TEXT("E    Climb out"),W-499,H-61,Gold);
        else Rect(W-499,H-53,450*Hero->ActionProgress(),4,bSeen ? Amber : Gold);
    }
    else if (bPlaying && OnLadder)
    {
        // Height stays anchored to the same two ends when the player reverses.
        const float Height = Hero->LadderProgress(), Input = Hero->LadderInput();
        const bool Blocked = Hero->LadderBlocked();
        const FLinearColor Tint = Blocked ? Amber : Input == 0.f ? Cool : Gold;
        const FLinearColor Rail(.42f,.35f,.22f);
        Rect(W-494,H-113,3,72,Rail);
        Rect(W-474,H-113,3,72,Rail);
        for (int I=0; I<7; ++I) Rect(W-491,H-111+11*I,17,2,Rail);
        Rect(W-499,H-47-66*Height,33,6,Tint);
        Label(TEXT("LADDER"),W-448,H-117,Gold,1.05f);
        Label(Hero->IsLadderTakedown() ? TEXT("Takedown") :
              Hero->IsLadderAttacking() ? (Hero->LadderAttackDirection()>0 ? TEXT("Striking up") : TEXT("Striking down")) :
              Blocked ? TEXT("Blocked") : Input > 0.f ? TEXT("Climbing up") : Input < 0.f ? TEXT("Climbing down") : TEXT("Holding"),
              W-350,H-117,Tint,1.05f);
        Label(FString::Printf(TEXT("%d%%"),FMath::RoundToInt(100.f*Height)),W-77,H-117,Pearl,1.05f,true);
        Label(Pad ? TEXT("Stick up / down     X   Crouch")
                  : TEXT("W / S   Up / down     C / Ctrl   Crouch"),W-448,H-89,Pearl);
        const auto* Silent = Hero->GetStealthTarget();
        const auto* Target = Silent ? Silent : Hero->IsLadderAttacking() ? nullptr : Hero->LadderTarget();
        const TCHAR* Strike = Silent ? (Silent->SurvivesTakedown() ? TEXT("AMBUSH") : TEXT("SILENT KILL")) :
            Target ? (AboveHero(Target) ? TEXT("STRIKE UP") : TEXT("STRIKE DOWN")) : TEXT("Strike");
        Label(FString(Pad ? TEXT("RB   ") : TEXT("LMB   ")) + Strike,W-77,H-89,Target ? Gold : Pearl,1.f,true);
        if (WindupAbove>=0.f || WindupBelow>=0.f)
        {
            auto Threat = [&](float X, const TCHAR* Side, float Fill)
            {
                if (Fill<0.f) return;
                Label(Side,X,H-61,Amber);
                Rect(X+65,H-54,106,5,Rail);
                Rect(X+65,H-54,106*Fill,5,Amber);
            };
            Threat(W-448,TEXT("ABOVE"),WindupAbove);
            Threat(W-250,TEXT("BELOW"),WindupBelow);
        }
        else if (Silent && Silent->SurvivesTakedown())
            Label(FString::Printf(TEXT("Ambush deals %.0f damage. Target will survive."),OrcenTuning().TakedownDamage),W-448,H-61,Amber);
        else Label(Blocked ? TEXT("Strike the blocker or reverse direction.") :
                   TEXT("Release to hold. Keep moving to step off."),W-448,H-61,Pearl);
    }
    else if (bPlaying && Hero->IsUnderLowCover())
    {
        Label(TEXT("LOW CLEARANCE"),W-499,H-117,Gold);
        Label(Pad ? TEXT("RB    Strike / takedown") : TEXT("Left mouse    Strike / takedown"),W-499,H-89,Pearl);
        Label(Pad ? TEXT("Hold B    Crouch sprint") : TEXT("Hold Left Shift    Crouch sprint"),W-499,H-61,Pearl);
    }
    else if (bPlaying)
    {
        Label(Pad ? TEXT("X    Crouch       Hold B    Sprint")
                  : TEXT("Left Ctrl / C    Crouch       Hold Left Shift    Sprint"),W-499,H-117,Pearl);
        Label(Pad ? TEXT("RB   Strike / counter / takedown     LB   Tap or hold parry")
                  : TEXT("LMB   Strike / counter / takedown     RMB   Tap or hold parry"),W-499,H-89,Pearl);
        Label(Pad ? TEXT("Tap B    Roll       A    Climb / vault       F5    Restart")
                  : TEXT("Left Alt / Mouse 4    Roll       Space    Climb / vault       F5    Restart"),W-499,H-61,Pearl);
    }

    if (Bolt)
    {
        Rect(W/2-145,43,290,38,Dark);
        Label(TEXT("CASTER    /    INCOMING"),W/2,51,Amber,1.08f,true);
    }
    if (bPlaying && Hero->AvailableHideBox())
    {
        Rect(W/2-144,H*.70f,288,42,Dark);
        Label(Pad ? TEXT("Y   HIDE IN BOX") : TEXT("E   HIDE IN BOX"),W/2,H*.70f+9,Gold,1.17f,true);
    }
    else if (bPlaying && !OnLadder && !Hero->IsUsingHideBox())
    {
        const bool Counter = Hero->GetCounterTarget() != nullptr;
        const AOrcenFighter* Silent = Counter ? nullptr : Hero->GetStealthTarget();
        const auto Move = Hero->AvailableTraversal();
        const bool Climb = !Counter && !Silent && Move != EOrcenTraversal::None;
        if (Counter || Silent || Climb)
        {
            const FString Verb = Counter ? TEXT("COUNTER") :
                Silent ? (Silent->SurvivesTakedown() ?
                    FString::Printf(TEXT("AMBUSH   -%.0f HP"),OrcenTuning().TakedownDamage) : TEXT("SILENT KILL")) :
                Move == EOrcenTraversal::Vault ? TEXT("VAULT RAIL") :
                Move == EOrcenTraversal::LadderUp || Move == EOrcenTraversal::LadderDown ?
                    TEXT("GRAB LADDER") : TEXT("CLIMB");
            const TCHAR* Key = Climb ? (Pad ? TEXT("A   ") : TEXT("SPACE   ")) :
                (Pad ? TEXT("RB   ") : TEXT("LMB   "));
            Rect(W/2-144,H*.70f,288,42,Dark);
            Label(FString(Key) + Verb,W/2,H*.70f+9,Gold,1.17f,true);
        }
        else if (Hero->LadderBusy())
        {
            Rect(W/2-159,H*.70f,318,42,Dark);
            Label(TEXT("LADDER   /   ENTRY BLOCKED"),W/2,H*.70f+9,Amber,1.05f,true);
        }
    }
    else if (!bPlaying)
    {
        Rect(0,H/2-82,W,164,{.012f,.014f,.021f,.90f});
        Label(Hero->IsAlive() ? TEXT("THE  COURTYARD  FALLS") : TEXT("FALLEN"),
              W/2,H/2-50,Gold,2.2f,true);
        Label(Pad ? TEXT("A / F5    Restart encounter") : TEXT("F5    Restart encounter"),
              W/2,H/2+20,Pearl,1.2f,true);
    }
}
