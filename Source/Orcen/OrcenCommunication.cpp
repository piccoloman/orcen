#include "OrcenSearchParty.h"
#include "OrcenRecorder.h"
#include "EngineUtils.h"

namespace
{
    bool InEarshot(const AOrcenFighter& A, const AOrcenFighter& B)
    {
        return A.IsAlive() && B.IsAlive() && !A.IsHeld() && !B.IsHeld() &&
            A.GetDistanceTo(&B) <= OrcenTuning().AlertRadius;
    }

    // A newly separated group needs a local witness or an inspector on site.
    bool BetterLead(const AOrcenFighter& A, const AOrcenFighter& B)
    {
        if (A.IsHeld() != B.IsHeld()) return !A.IsHeld();
        if (A.bHasContact != B.bHasContact) return A.bHasContact;
        if (A.bFanningOut != B.bFanningOut) return A.bFanningOut;
        return FVector::DistSquared(A.GetActorLocation(),A.LastSeenLocation()) <
               FVector::DistSquared(B.GetActorLocation(),B.LastSeenLocation());
    }
}

void AOrcenFighter::SplitDisconnectedParty()
{
    const auto Original = Party;
    if (!Original || Original->Members.Num() < 2 || !Original->Player.IsValid()) return;

    AOrcenFighter* OldLead = Original->Leader();
    if (!OldLead || !Original->Members.ContainsByPredicate([OldLead](const auto& M)
        { return M.IsValid() && M.Get() != OldLead && !InEarshot(*OldLead,*M); })) return;

    // Flood from the current leader. A chain of nearby teammates can keep
    // a group together, but chase positions still travel by individual calls.
    auto Pending = Original->Members;
    Pending.RemoveAll([](const auto& M){ return !M.IsValid() || !M->IsAlive(); });
    bool bFirst = true;
    while (!Pending.IsEmpty())
    {
        TArray<TWeakObjectPtr<AOrcenFighter>> Component;
        Component.Add(Pending[0]);
        Pending.RemoveAt(0);
        for (int32 I=0; I<Component.Num(); ++I)
            for (int32 J=Pending.Num()-1; J>=0; --J)
                if (InEarshot(*Component[I],*Pending[J]))
                {
                    Component.Add(Pending[J]);
                    Pending.RemoveAtSwap(J);
                }
        if (bFirst && Pending.IsEmpty()) return;

        auto Local = bFirst ? Original : MakeShared<FOrcenSearchParty>(*Original);
        Local->Members = MoveTemp(Component);
        // Freeze knowledge immediately. Leave current assignments alone for
        // a short separation so stepping across the boundary doesn't cause a turn.
        Local->RebalanceDelay = OrcenTuning().ChaseCallInterval;
        if (!bFirst)
        {
            Local->Id = Original->Player->NextPartyId++;
            for (int32 I=0; I<Local->Members.Num(); ++I)
            {
                auto* Member = Local->Members[I].Get();
                Member->Party = Local;
                if (BetterLead(*Member,*Local->Members[0])) Local->Members.Swap(0,I);
            }
            AOrcenFighter* NewLead = Local->Leader();
            if (Local->Remaining > 0.f)
            {
                NewLead->SearchCoverage = OldLead->SearchCoverage;
                ++NewLead->SearchCoverage.Revision;
                NewLead->bCoordinating = false;
            }
            OrcenRecorder::Event(TEXT("party_split"),*NewLead,OldLead,Local->Id);
        }
        bFirst = false;
    }
}

void AOrcenFighter::MergeLocalParty(AOrcenFighter& Other)
{
    if (!Party || !Other.Party || Other.Party == Party || !InEarshot(*this,Other) ||
        IsListening() || Other.IsListening()) return;
    auto Keep = Party, Incoming = Other.Party;
    if (Keep->Player != Incoming->Player) return;
    auto* A = Keep->Leader();
    auto* B = Incoming->Leader();
    if (!A || !B) return;

    const bool bChase = Keep->IsPursuit();
    // Only a local sighting or its spoken relay can interrupt a sweep.
    // Deliver that through CallNearby, including the normal reaction delay.
    if (bChase != Incoming->IsPursuit()) return;
    // Keep an established leader for equal evidence. A new sighting
    // outranks any body investigation, even one with more time remaining.
    if (!bChase && Keep->Remaining <= 0.f && Incoming->Remaining <= 0.f) return;
    const auto PreferIncoming = [&]()
    {
        if (bChase)
        {
            if (A->bHasContact != B->bHasContact) return B->bHasContact;
            if (!A->bHasContact && A->Sighting != B->Sighting) return B->Sighting > A->Sighting;
        }
        else
        {
            if (Keep->Body.IsValid() != Incoming->Body.IsValid()) return Keep->Body.IsValid();
            if (Keep->SweepSighting != Incoming->SweepSighting) return Incoming->SweepSighting > Keep->SweepSighting;
            if (Keep->Remaining <= 0.f || Incoming->Remaining <= 0.f) return Incoming->Remaining > 0.f;
        }
        return Incoming->Id < Keep->Id;
    };
    if (PreferIncoming()) Swap(Keep,Incoming);
    auto* Lead = Keep->Leader();
    auto* JoiningLead = Incoming->Leader();
    OrcenRecorder::Event(TEXT("party_merge"),*Lead,JoiningLead,Keep->Id);
    const bool bJointBodies = Keep->Body.IsValid() && Incoming->Body.IsValid();
    if (bJointBodies)
    {
        auto AddSite = [&](const FVector& Site)
        {
            if (!Keep->Point.Equals(Site,1.)) Keep->Area.AdditionalOrigins.AddUnique(Site);
        };
        AddSite(Incoming->Point);
        for (const auto& Site : Incoming->Area.AdditionalOrigins) AddSite(Site);
    }

    Keep->Remaining = FMath::Max(Keep->Remaining,Incoming->Remaining);
    Keep->ExtraSearchTime = FMath::Max(Keep->ExtraSearchTime,Incoming->ExtraSearchTime);
    if (!Keep->Messenger.IsValid()) Keep->Messenger = Incoming->Messenger;
    const bool bReunion = Keep->RebalanceDelay > 0.f && Incoming->RebalanceDelay > 0.f &&
        Keep->Point.Equals(Incoming->Point,1.) && Keep->SweepSighting == Incoming->SweepSighting;
    Keep->RebalanceDelay = 0.f;
    auto Coverage = MoveTemp(JoiningLead->SearchCoverage);
    auto Members = MoveTemp(Incoming->Members);
    for (const auto& Entry : Members)
    {
        AOrcenFighter* Guard = Entry.Get();
        if (!Guard) continue;
        Guard->Party = Keep;
        Keep->Members.Add(Guard);
        if (bChase || Guard->IsListening()) continue;
        const bool bKeepSector = Guard->bFanningOut &&
            (bJointBodies || Guard->LastKnown.Equals(Keep->Point,1.));
        if (!bKeepSector) Guard->PrepareSector();
        else
        {
            Guard->bInspecting = Guard->bCoordinating = false;
            Guard->Sighting = FMath::Max(Guard->Sighting,Keep->SweepSighting);
        }
    }
    TSet<TWeakObjectPtr<AOrcenFighter>> Known;
    for (const auto& Member : Keep->Members)
        if (Member.IsValid()) Known.Append(Member->InvestigatedBodies);
    for (const auto& Member : Keep->Members)
        if (Member.IsValid())
        {
            Member->InvestigatedBodies.Append(Known);
            Member->SearchRemaining = Keep->Remaining;
        }
    if (bChase) return;
    if (Lead->bFanningOut)
    {
        Keep->Radius = Keep->TeamRadius();
        for (const auto& Member : Keep->Members)
            if (Member.IsValid()) Member->SearchLimit = Keep->Radius;
        Lead->MergeSearchCoverage(Coverage);
        if (!bReunion) Lead->CoordinateSectors();
    }
}

void AOrcenFighter::UpdatePartyCommunication(float Dt)
{
    if (!Party) return;
    SplitDisconnectedParty();
    if (IsSearchLeader() && Party->RebalanceDelay > 0.f)
    {
        Party->RebalanceDelay -= Dt;
        if (Party->RebalanceDelay <= 0.f && bFanningOut &&
            !FMath::IsNearlyEqual(Party->Radius,Party->TeamRadius()))
            CoordinateSectors();
    }
    // A plan needs a two-way exchange. Cancel if the listener leaves,
    // either job changes, or a more urgent report interrupts the exchange.
    for (int32 I=PartyExchanges.Num()-1; I>=0; --I)
    {
        auto& Pending = PartyExchanges[I];
        auto* Listener = Pending.Listener.Get();
        if (Listener && InEarshot(*this,*Listener) && !IsListening() && !Listener->IsListening() &&
            Pending.SpeakerParty == SearchPartyId() && Pending.ListenerParty == Listener->SearchPartyId())
        {
            Pending.Remaining -= Dt;
            if (Pending.Remaining > UE_KINDA_SMALL_NUMBER) continue;
            Listener->SplitDisconnectedParty();
            if (Pending.ListenerParty == Listener->SearchPartyId()) MergeLocalParty(*Listener);
        }
        PartyExchanges.RemoveAtSwap(I);
    }

    // Calls run on the guard's own clock, independent of anyone arriving
    // in range. An eyewitness can also transmit a new chase position.
    const auto& T = OrcenTuning();
    PartyCallElapsed += Dt;
    if (PartyCallElapsed + UE_KINDA_SMALL_NUMBER < T.ChaseCallInterval) return;
    PartyCallElapsed = FMath::Fmod(FMath::Max(PartyCallElapsed,T.ChaseCallInterval),T.ChaseCallInterval);
    if (IsHeld() || IsListening()) return;
    if (bHasContact) CallNearby(Party,ECall::Periodic);
    for (TActorIterator<AOrcenFighter> It(GetWorld()); It; ++It)
    {
        if (*It == this || !It->Party || It->Party == Party || !InEarshot(*this,**It) ||
            It->IsListening() || Party->Player != It->Party->Player ||
            Party->IsPursuit() != It->Party->IsPursuit()) continue;
        if (!Party->IsPursuit() && Party->Remaining <= 0.f && It->Party->Remaining <= 0.f) continue;
        if (It->PartyExchanges.ContainsByPredicate([this](const auto& E)
            { return E.Listener.Get() == this; })) continue;
        It->SplitDisconnectedParty();
        PartyExchanges.Add({*It,SearchPartyId(),It->SearchPartyId(),T.ChaseReaction});
        CallCue = T.ChaseReaction;
        RecordCall(*It,LastKnown);
        OrcenRecorder::Event(TEXT("party_call"),*this,*It,T.ChaseReaction);
    }
}
