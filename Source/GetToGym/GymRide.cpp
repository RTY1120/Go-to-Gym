#include "GymDiscPawn.h"

#include "Camera/CameraTypes.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "GymRideAudio.h"
#include "GymRideFX.h"

namespace
{
    constexpr float ImpactDuration = 0.42f;
    constexpr float LandDuration = 0.34f;

    // Smooth attack and release with a short, distinct impact peak.
    float Pulse(float Remaining, float Duration)
    {
        const float Phase = 1.f - Remaining / Duration;
        return FMath::SmoothStep(0.f, 0.26f, Phase) * (1.f - FMath::SmoothStep(0.26f, 1.f, Phase));
    }
}

void AGymDiscPawn::UpdateRide(float Seconds, double Speed, double UpSpeed, bool bSupported)
{
    const APlayerController* PC = Cast<APlayerController>(GetController());
    const bool bBraking = PC && PC->IsInputKeyDown(EKeys::SpaceBar);
    const bool bBoost = bRidingBoost || Speed > 360.0;
    const bool bToeDrag = bSupported && LegLift < 0.1 && RiderLift < 0.08;
    // A sweep also hits the front lip of a raised tile while stepping up.
    // Only react when the contact actually interrupts forward travel.
    const bool bStruckWall = bWallHit && !bWallAttached && RideSpeed > 70.0 && Speed < 0.85 * RideSpeed;
    bWallHit = false;

    ImpactTime = FMath::Max(0.f, ImpactTime - Seconds);
    BumpCooldown = FMath::Max(0.f, BumpCooldown - Seconds);
    LandingStrength = FMath::Max(0.f, LandingStrength - Seconds);
    if (bStruckWall && BumpCooldown <= 0.f)
    {
        BumpCooldown = 0.45f;
        ImpactTime = ImpactDuration;
        ImpactStrength = 1.f;
        RideAudio->PlayBump();
        RideFX->PlayBump();
    }
    else if (bSupported && bBraking && RideSpeed > 90.0 && Speed < RideSpeed && ImpactTime <= 0.f)
    {
        ImpactTime = ImpactDuration;
        ImpactStrength = FMath::Clamp(float(RideSpeed / 400.0), 0.35f, 0.9f);
    }

    if (!bSupported)
    {
        // A small step can produce a large vertical speed for one frame.
        // Wait for sustained upward travel before playing the launch sound.
        if (AirTime < 0.055f && AirTime + Seconds >= 0.055f && UpSpeed > 200.)
            RideAudio->PlayJump();
        AirTime += Seconds;
        DownSpeed = FMath::Max(DownSpeed, -UpSpeed);
    }
    else
    {
        if (AirTime > 0.12f && DownSpeed > 225.)
        {
            const float Strength = FMath::Clamp(float(DownSpeed / 600.), 0.3f, 1.f);
            LandingStrength = LandDuration;
            RideAudio->PlayLanding(Strength);
            RideFX->PlayLanding(Strength);
        }
        DownSpeed = 0.0;
        AirTime = 0.f;
    }
    IdleTime = bSupported && Speed < 3.0 ? IdleTime + Seconds : 0.f;
    AirPose = FMath::FInterpTo(AirPose, AirTime > 0.055f ? 1.f : 0.f, Seconds, 12.f);
    BoostPose = FMath::FInterpTo(BoostPose, bBoost ? 1.f : 0.f, Seconds, 8.f);
    const float Rush = 5.5f * FMath::SmoothStep(140.f, 315.f, float(Speed)) + 2.5f * BoostPose;
    SpeedFOV = FMath::Lerp(SpeedFOV, Rush, 1.f - FMath::Exp(-4.f * Seconds));
    RideAudio->UpdateRide(Seconds, float(Speed), bSupported, bToeDrag, bBraking, bRidingIce, bBoost, bWallAttached);
    RideFX->UpdateRide(Seconds, float(Speed), bSupported, bToeDrag, bBraking, bRidingIce, bBoost, bWallAttached);
    RideSpeed = Speed;
}

FVector AGymDiscPawn::GetRidePose() const
{
    // These are sample positions in BS_FrontBar. Each clip already solves
    // both wrists against the shaft, so switching states never restarts a grip.
    FVector Drive(LegLift + 0.5 * BoostPose, LegTurn * (1.0 - LegLift), 0);
    Drive = FMath::Lerp(Drive, FVector(-0.5, -1, 0), FMath::SmoothStep(2.f, 3.f, IdleTime));
    Drive = FMath::Lerp(Drive, FVector(0.5 + LegLift, 1, 0), AirPose);
    Drive = FMath::Lerp(Drive, FVector(0.5, -1, 0), Pulse(LandingStrength, LandDuration));
    return FMath::Lerp(Drive, FVector(-0.5, 0, 0), ImpactStrength * Pulse(ImpactTime, ImpactDuration));
}

void AGymDiscPawn::CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult)
{
    Super::CalcCamera(DeltaTime, OutResult);
    if (IntroPhase != EIntroPhase::Riding)
    {
        FrameIntro(OutResult);
        return;
    }
    // Relative to the Blueprint lens. Do not accumulate offsets or change the boom's up vector.
    OutResult.FOV += SpeedFOV;
    if (bRagdollActive && IsValid(RiderVisual))
    {
        const FVector Target = RiderVisual->GetSocketLocation(TEXT("pelvis"));
        const FQuat Look = FRotationMatrix::MakeFromXZ(Target - OutResult.Location, GetActorUpVector()).ToQuat();
        const double Weight = 0.66 * FMath::SmoothStep(0.f, 0.32f, ReactionDuration - ReactionTime);
        OutResult.Rotation = FQuat::Slerp(OutResult.Rotation.Quaternion(), Look, Weight).Rotator();
    }
    else
    {
        const float Dip = 2.5f * Pulse(LandingStrength, LandDuration) +
            1.5f * ImpactStrength * Pulse(ImpactTime, ImpactDuration);
        OutResult.Location -= GetActorUpVector() * Dip;
    }
}

void AGymDiscPawn::ResetRide()
{
    EndRagdoll();
    EndIntro();
    RideFX->StopRide();
    RideAudio->StopRide();
    RideSpeed = DownSpeed = LegLift = LegLiftRate = LegTurn = RiderLift = 0.;
    LandingTime = LandingStrength = AirTime = AirPose = IdleTime = 0.f;
    ImpactTime = ImpactStrength = BumpCooldown = SpeedFOV = BoostPose = 0.f;
    bWallHit = bRidingIce = bRidingBoost = false;
    if (IsValid(RiderVisual)) RiderVisual->SetRelativeRotation(FQuat::Identity);
}

void AGymDiscPawn::BeginRagdoll()
{
    if (!IsValid(RiderVisual) || !RiderVisual->GetPhysicsAsset()) return;
    // Start outside the overlap callback. Never turn the pawn's steering box
    // or the separate eye mesh into a simulated body.
    RiderVisual->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
    RiderVisual->SetCollisionProfileName(TEXT("Ragdoll"));
    RiderVisual->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    RiderVisual->SetCollisionResponseToAllChannels(ECR_Ignore);
    RiderVisual->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    RiderVisual->SetAllBodiesSimulatePhysics(true);
    RiderVisual->SetSimulatePhysics(true);
    RiderVisual->SetAllBodiesPhysicsBlendWeight(1.f);
    RiderVisual->WakeAllRigidBodies();
    const FVector Toss = bFallingOut
        ? GetActorForwardVector() * 65.0 - FVector::UpVector * 30.0
        : ImpactHeading * 315.0 + FVector::UpVector * 435.0 - GetActorForwardVector() * 80.0;
    RiderVisual->SetAllPhysicsLinearVelocity(Toss);
    RiderVisual->AddImpulse(FVector::UpVector * (bFallingOut ? 155.0 : 230.0), TEXT("spine_03"), true);
    bRagdollActive = true;
}

void AGymDiscPawn::EndRagdoll()
{
    if (!bRagdollActive || !IsValid(RiderVisual)) return;
    RiderVisual->SetAllPhysicsLinearVelocity(FVector::ZeroVector);
    RiderVisual->SetAllPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
    RiderVisual->SetSimulatePhysics(false);
    RiderVisual->SetAllBodiesSimulatePhysics(false);
    RiderVisual->SetAllBodiesPhysicsBlendWeight(0.f);
    RiderVisual->SetCollisionProfileName(TEXT("NoCollision"));
    RiderVisual->AttachToComponent(GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    RiderVisual->SetRelativeTransform(FTransform::Identity, false, nullptr, ETeleportType::TeleportPhysics);
    bRagdollActive = false;
}
