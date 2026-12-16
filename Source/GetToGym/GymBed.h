#pragma once

#include "CoreMinimal.h"

class AActor;

namespace GymBed
{
    // Place once at the floor below the sitting pose. The rider gets up towards +X.
    void Create(AActor& Owner, const FTransform& FloorFrame);
}
