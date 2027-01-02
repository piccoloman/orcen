#pragma once

#include "OrcenFighter.h"
#include "OrcenSearchCoverage.h"

// A connected group owns its investigation. The subject has no global roster.
struct FOrcenSearchParty
{
    int32 Id = 0;
    uint64 SweepSighting = 0;
    TArray<TWeakObjectPtr<AOrcenFighter>> Members; // current leader, then helpers
    TWeakObjectPtr<AOrcenFighter> Player;
    TWeakObjectPtr<AOrcenFighter> Body;
    bool bCallOnInspection = false; // A priest has already called for a reported body.
    TWeakObjectPtr<AOrcenFighter> Messenger;
    FVector Point = FVector::ZeroVector;
    FVector Approach = FVector::ZeroVector;
    FVector Direction = FVector::ForwardVector;
    OrcenCoverage::FSearchArea Area;
    float Remaining = 0.f, BaseRadius = 0.f, Radius = 0.f;
    float CoordinationRemaining = 0.f;
    float ExtraSearchTime = 0.f; // Discoveries before the first inspection.
    float RebalanceDelay = 0.f;
    bool IsPursuit() const { return !Body.IsValid() && Remaining <= 0.f; }

    AOrcenFighter* Leader() const
    {
        for (const auto& Member : Members)
            if (Member.IsValid() && Member->IsAlive()) return Member.Get();
        return nullptr;
    }

    // Give every guard one solo search area's worth of ground. Only the
    // radius changes with the roster. The time budget is shared.
    float TeamRadius() const
    {
        int32 Count = 0;
        for (const auto& Member : Members)
            if (Member.IsValid() && Member->IsAlive() && Member->bFanningOut) ++Count;
        return BaseRadius * FMath::Sqrt(float(Count) / (1 + Area.AdditionalOrigins.Num()));
    }

    bool HearsMessenger(const AOrcenFighter* Listener) const
    {
        return Messenger.IsValid() && Messenger->IsAlive() && Messenger->bHasContact &&
            !Messenger->IsHeld() && Listener->GetDistanceTo(Messenger.Get()) <= OrcenTuning().AlertRadius;
    }

    bool HasWitness() const
    {
        for (const auto& Member : Members)
            if (Member.IsValid() && Member->IsAlive() &&
                (Member->bHasContact || HearsMessenger(Member.Get()))) return true;
        return false;
    }
};
