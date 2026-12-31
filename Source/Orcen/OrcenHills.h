#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace OrcenHills
{
    bool Enabled();
    double Height(FVector Point);
    void Build(UWorld& World);
}
