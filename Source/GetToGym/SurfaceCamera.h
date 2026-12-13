#pragma once

#include "CoreMinimal.h"

class USpringArmComponent;

/** Drives the existing disc pawn boom in the local frame of the riding surface. */
struct FSurfaceCamera
{
    void Update(USpringArmComponent& Arm, const FVector& Forward, const FVector& Up,
        bool bAttached, float DeltaSeconds);
    void Reset() { bSnap = true; }

private:
    FQuat ViewFrame = FQuat::Identity;
    FQuat BoomRotation = FQuat::Identity;
    FVector PivotOffset = FVector::ZeroVector;
    FVector SocketOffset = FVector::ZeroVector;
    bool bConfigured = false;
    bool bSnap = true;
};
