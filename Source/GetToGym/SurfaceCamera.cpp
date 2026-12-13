#include "SurfaceCamera.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "Math/RotationMatrix.h"

void FSurfaceCamera::Update(USpringArmComponent& Arm, const FVector& Forward, const FVector& Up,
    bool bAttached, float DeltaSeconds)
{
    if (!bConfigured)
    {
        BoomRotation = Arm.GetRelativeRotation().Quaternion();
        PivotOffset = Arm.TargetOffset;
        SocketOffset = Arm.SocketOffset;
        // The spring arm's rotation substeps use Euler deltas, which flip at the poles.
        // Interpolate the whole surface frame below and keep the arm's positional lag.
        Arm.SetAbsolute(Arm.IsUsingAbsoluteLocation(), true, Arm.IsUsingAbsoluteScale());
        Arm.bEnableCameraRotationLag = false;
        bConfigured = true;
    }

    const FVector Normal = bAttached ? Up.GetSafeNormal() : FVector::UpVector;
    const FVector Heading = FVector::VectorPlaneProject(Forward, Normal).GetSafeNormal();
    if (Normal.IsNearlyZero() || Heading.IsNearlyZero())
    {
        return;
    }

    const FVector Origin = Arm.GetComponentLocation();
    const auto Clearance = [&Arm, &Origin](const FVector& Direction, double Range)
    {
        UWorld* World = Arm.GetWorld();
        if (!Arm.bDoCollisionTest || !World || Range <= UE_KINDA_SMALL_NUMBER)
        {
            return Range;
        }
        FHitResult Hit;
        const FCollisionQueryParams Params(SCENE_QUERY_STAT(SurfaceCamera), false, Arm.GetOwner());
        const bool bHit = World->SweepSingleByChannel(Hit, Origin, Origin + Direction * Range,
            FQuat::Identity, Arm.ProbeChannel, FCollisionShape::MakeSphere(Arm.ProbeSize), Params);
        return bHit ? FMath::Max(0.0, double(Hit.Distance) - 1.0) : Range;
    };

    FQuat Target = FRotationMatrix::MakeFromZX(Normal, Heading).ToQuat();
    const FVector Eye = PivotOffset + BoomRotation.RotateVector(
        SocketOffset - FVector::ForwardVector * Arm.TargetArmLength);
    const double Above = Clearance(Normal, Eye.Z);
    const double Back = bAttached ? Clearance(-Heading, -Eye.X) : -Eye.X;
    if (bAttached || Above < Eye.Z)
    {
        // A 5 m boom looking up a 3 m wall would go through the floor. Tilt towards
        // the rider instead, using the free space behind and above the contact.
        const double Tilt = FMath::Atan2(Above, Back) - FMath::Atan2(Eye.Z, -Eye.X);
        Target = Target * FQuat(FVector::RightVector, Tilt);
    }

    if (bSnap || Arm.CameraRotationLagSpeed <= 0.f)
    {
        ViewFrame = Target;
    }
    else
    {
        // Bound the initial swing on 90-degree joins and ease out near the target.
        const double Angle = FMath::Max(ViewFrame.AngularDistance(Target), UE_DOUBLE_SMALL_NUMBER);
        const double Alpha = 1.0 - FMath::Exp(-double(Arm.CameraRotationLagSpeed) * DeltaSeconds);
        const double MaxStep = FMath::DegreesToRadians(225.0) * DeltaSeconds;
        ViewFrame = FQuat::Slerp(ViewFrame, Target, FMath::Min(Alpha, MaxStep / Angle));
    }

    // Leave headroom for the boom itself, especially before a jump into a low
    // ceiling. Shift any unused pivot height into the socket to preserve framing.
    const FVector Offset = ViewFrame.RotateVector(PivotOffset);
    const double Height = Offset.Size();
    const FVector PivotDirection = Offset.GetSafeNormal();
    const double Allowed = PivotDirection.Equals(Normal) ? Above : Clearance(PivotDirection, Eye.Z);
    const double UpperLimit = FMath::Clamp(Back / FMath::Max(-Eye.X, 1.0), 0.0, 1.0);
    const double PivotFraction = FMath::Clamp(1.0 - (Eye.Z - Allowed) / FMath::Max(Height, 1.0),
        0.0, UpperLimit);
    const FVector NewPivot = Offset * PivotFraction;
    Arm.SocketOffset = SocketOffset + BoomRotation.UnrotateVector(PivotOffset * (1.0 - PivotFraction));
    // Lag the pawn's travel only. The pivot rotation has already been smoothed.
    Arm.PreviousDesiredLoc = bSnap ? Origin + NewPivot : Arm.PreviousDesiredLoc + NewPivot - Arm.TargetOffset;
    Arm.TargetOffset = NewPivot;
    Arm.SetWorldRotation(ViewFrame * BoomRotation);
    bSnap = false;
}
