#include "GymDiscPawn.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Camera/CameraTypes.h"
#include "CollisionQueryParams.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GymBed.h"

namespace
{
    // The shaft is the origin. The transitions end with these offsets baked into
    // the pelvis, so changing the mesh origin between clips preserves the pose.
    const FVector GripStart(-85., 0., -50.);
    const FVector StandStep(42., 0., 0.);
    const FVector FallStep(55., 0., 0.);
    constexpr double ApproachLength = 150.;
    constexpr float WalkLength = 4.f * 40.f;
    const FVector BedEdge = GripStart - StandStep - FallStep - FVector::ForwardVector * (WalkLength + ApproachLength);
    constexpr float WalkSpeed = 50.f; // two 40 cm steps in 1.6 s
    constexpr float CrawlSpeed = 25.f;
    constexpr float TurnSpeed = 290.f;

    float ClipFraction(const USkeletalMeshComponent& Rider, const UAnimSequence& Clip)
    {
        return FMath::Clamp(Rider.GetPosition() / Clip.GetPlayLength(), 0.f, 1.f);
    }
}

void AGymDiscPawn::StartIntro()
{
    UAnimSingleNodeInstance* Anim = RiderVisual ? RiderVisual->GetSingleNodeInstance() : nullptr;
    if (!Anim || !Anim->GetCurrentAsset() || !BodyBox || !WakeAnimation || !WalkAnimation
        || !BuckleAnimation || !CrawlAnimation || !TakeBarAnimation) return;

    // Park the bar on the deck, independent of the spawn's wheel clearance.
    FHitResult Floor;
    const FVector Origin = GetActorLocation();
    if (!GetWorld()->LineTraceSingleByChannel(Floor, Origin, Origin - FVector::UpVector * 150.,
        ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(CrawlFloor), false, this))) return;
    SetActorLocation(Floor.ImpactPoint + FVector::UpVector * BodyBox->GetScaledBoxExtent().Z);
    if (!bEffectsTest)
    {
        // The bedroom already contains the bed. Retry at the parked bar before
        // the first checkpoint, without dropping from PlayerStart's spawn height.
        StageStart.SetLocation(GetActorLocation());
    }
    else if (!bBedPlaced)
    {
        GymBed::Create(*this, FTransform(GetActorQuat(), GetActorTransform().TransformPositionNoScale(BedEdge)));
        bBedPlaced = true;
    }
    RideAnimation = Anim->GetCurrentAsset();
    IntroPhase = EIntroPhase::Waking;
    IntroOffset = BedEdge;
    IntroDistance = MoveWeight = 0.f;
    RiderVisual->SetRelativeLocationAndRotation(IntroOffset, FQuat::Identity);
    RiderVisual->PlayAnimation(WakeAnimation, false);
}

void AGymDiscPawn::UpdateStepPose(float DeltaSeconds, const FVector& Before, float Speed, float Yaw)
{
    const float Travel = float(FVector::Dist2D(IntroOffset, Before));
    IntroDistance += Travel;
    const float Weight = FMath::Clamp(Travel / (Speed * DeltaSeconds), 0.f, 1.f);
    MoveWeight = FMath::FInterpConstantTo(MoveWeight, Weight, DeltaSeconds, 5.5f);
    RiderVisual->SetRelativeLocationAndRotation(IntroOffset, FRotator(0., Yaw, 0.));
    RiderVisual->GetSingleNodeInstance()->SetBlendSpacePosition(FVector(MoveWeight, 0., 0.));
}

void AGymDiscPawn::UpdateWalk(float DeltaSeconds, const FVector& Direction)
{
    float Yaw = float(RiderVisual->GetRelativeRotation().Yaw);
    const FVector Before = IntroOffset;
    if (IntroDistance < WalkLength - 0.01f && !Direction.IsNearlyZero())
    {
        Yaw = FMath::FixedTurn(Yaw, float(Direction.Rotation().Yaw), TurnSpeed * DeltaSeconds);
        const double Facing = FMath::Max(0., Direction.Dot(FRotator(0., Yaw, 0.).Vector()));
        IntroOffset += Direction * FMath::Min(double(WalkLength - IntroDistance), WalkSpeed * DeltaSeconds * Facing);
        IntroOffset.X = FMath::Max(BedEdge.X + 30., IntroOffset.X);
        IntroOffset.Y = FMath::Clamp(IntroOffset.Y, -85., 85.);
    }
    // Match the opening pose of the fall even after walking sideways.
    if (IntroDistance >= WalkLength - 0.01f)
    {
        Yaw = FMath::FixedTurn(Yaw, 0.f, TurnSpeed * DeltaSeconds);
    }
    UpdateStepPose(DeltaSeconds, Before, WalkSpeed, Yaw);
    IntroCue.SetOpacity(1.f - FMath::SmoothStep(35.f, 64.f, IntroDistance));
    if (IntroDistance >= WalkLength - 0.01f && MoveWeight == 0.f && FMath::IsNearlyZero(FRotator::NormalizeAxis(Yaw)))
    {
        IntroPhase = EIntroPhase::Buckling;
        RiderVisual->PlayAnimation(BuckleAnimation, false);
        IntroCue.ShowDialogue(*this, NSLOCTEXT("GymIntro", "LegDay", "아… 어제 하체를 너무 했나…"));
        IntroCue.SetOpacity(0.f);
    }
}

void AGymDiscPawn::UpdateIntro(float DeltaSeconds)
{
    if (IntroPhase == EIntroPhase::Waking)
    {
        if (!RiderVisual->IsPlaying())
        {
            IntroPhase = EIntroPhase::Walking;
            IntroOffset += StandStep;
            RiderVisual->SetRelativeLocation(IntroOffset);
            RiderVisual->PlayAnimation(WalkAnimation, true);
            RiderVisual->GetSingleNodeInstance()->SetBlendSpacePosition(FVector::ZeroVector);
            IntroCue.ShowKeys(*this);
        }
        return;
    }
    if (IntroPhase == EIntroPhase::Buckling)
    {
        const float Phase = ClipFraction(*RiderVisual, *BuckleAnimation);
        IntroCue.SetOpacity(FMath::SmoothStep(0.f, .12f, Phase) * (1.f - FMath::SmoothStep(.85f, 1.f, Phase)));
        if (!RiderVisual->IsPlaying())
        {
            IntroPhase = EIntroPhase::Crawling;
            IntroDistance = 0.f;
            CrawlTime = 0.f;
            DiscoveryTime = -1.f;
            IntroOffset += FallStep;
            RiderVisual->SetRelativeLocationAndRotation(IntroOffset, FQuat::Identity);
            RiderVisual->PlayAnimation(CrawlAnimation, true);
            RiderVisual->GetSingleNodeInstance()->SetBlendSpacePosition(FVector::ZeroVector);
            IntroCue.Hide();
        }
        return;
    }
    if (IntroPhase == EIntroPhase::TakingBar)
    {
        if (!RiderVisual->IsPlaying())
        {
            EndIntro();
            ResetDiscMotion();
            IntroCue.ShowMouse(*this);
            GuidedDriveDistance = 0.f;
            MouseHintFade = 0.f;
        }
        return;
    }

    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (!PC || DeltaSeconds <= UE_SMALL_NUMBER) return;
    FVector Direction(PC->IsInputKeyDown(EKeys::W) - PC->IsInputKeyDown(EKeys::S),
        PC->IsInputKeyDown(EKeys::D) - PC->IsInputKeyDown(EKeys::A), 0.);
    Direction.Normalize();
    if (IntroPhase == EIntroPhase::Walking)
    {
        UpdateWalk(DeltaSeconds, Direction);
        return;
    }
    float Yaw = float(RiderVisual->GetRelativeRotation().Yaw);
    const FVector Before = IntroOffset;
    if (IntroPhase == EIntroPhase::Crawling)
    {
        if (Direction.X > 0.)
        {
            // Guide forward input to the middle of the bar, even after a detour.
            const double Assist = FMath::SmoothStep(-165., -115., IntroOffset.X);
            Direction = FMath::Lerp(Direction, (GripStart - IntroOffset).GetSafeNormal2D(), Assist).GetSafeNormal2D();
        }
        if (!Direction.IsNearlyZero())
        {
            Yaw = FMath::FixedTurn(Yaw, float(Direction.Rotation().Yaw), TurnSpeed * DeltaSeconds);
            const double Facing = FMath::Max(0., Direction.Dot(FRotator(0., Yaw, 0.).Vector()));
            IntroOffset += Direction * (CrawlSpeed * Facing * DeltaSeconds);
            // Keep the player in the flat practice area, behind the plates.
            IntroOffset.X = FMath::Clamp(IntroOffset.X, BedEdge.X + 85., GripStart.X);
            IntroOffset.Y = FMath::Clamp(IntroOffset.Y, -110., 110.);
        }
        if (FVector::Dist2D(IntroOffset, GripStart) <= 9.)
            IntroPhase = EIntroPhase::Aligning;
    }
    else
    {
        // Let the last step settle to idle before the first wrist leaves the ground.
        Yaw = FMath::FixedTurn(Yaw, 0.f, TurnSpeed * DeltaSeconds);
        IntroOffset = FMath::VInterpConstantTo(IntroOffset, GripStart, DeltaSeconds, CrawlSpeed);
    }

    UpdateStepPose(DeltaSeconds, Before, CrawlSpeed, Yaw);
    UpdateApproach(DeltaSeconds);
    if (IntroPhase == EIntroPhase::Aligning && IntroOffset.Equals(GripStart) && MoveWeight == 0.f
        && FMath::IsNearlyZero(FRotator::NormalizeAxis(Yaw)))
    {
        IntroCue.Hide();
        IntroPhase = EIntroPhase::TakingBar;
        RiderVisual->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
        RiderVisual->PlayAnimation(TakeBarAnimation, false);
    }
}

void AGymDiscPawn::UpdateApproach(float DeltaSeconds)
{
    CrawlTime += DeltaSeconds;
    const float Remaining = float(FVector::Dist2D(IntroOffset, GripStart));
    const float Pulse = .65f + .35f * FMath::Sin(3.f * CrawlTime);
    SetBarLights(Pulse * FMath::SmoothStep(0.f, .6f, CrawlTime) * FMath::SmoothStep(12.f, 55.f, Remaining));

    // The line belongs to the first approach, even if the player backs away.
    if (DiscoveryTime < 0.f && Remaining <= 105.f)
    {
        DiscoveryTime = 0.f;
        IntroCue.ShowDialogue(*this, NSLOCTEXT("GymIntro", "FoundBar", "이거면 되겠군…"));
    }
    if (DiscoveryTime >= 0.f && DiscoveryTime < 1.95f)
    {
        DiscoveryTime += DeltaSeconds;
        IntroCue.SetOpacity(FMath::SmoothStep(0.f, .18f, DiscoveryTime)
            * (1.f - FMath::SmoothStep(1.65f, 1.95f, DiscoveryTime)));
        if (DiscoveryTime >= 1.95f) IntroCue.Hide();
    }
}

void AGymDiscPawn::UpdateMouseHint(const FTransform& BeforeMove, float DeltaSeconds)
{
    const auto* PC = Cast<APlayerController>(GetController());
    if (!PC || bRespawning)
    {
        GuidedDriveDistance = -1.f;
        SetBarLights(0.f);
        IntroCue.Hide();
        return;
    }

    // Trying either wheel is part of learning. Dismiss only after a forward roll.
    if (PC->IsInputKeyDown(EKeys::LeftMouseButton) && PC->IsInputKeyDown(EKeys::RightMouseButton))
    {
        const FVector Travel = GetActorLocation() - BeforeMove.GetLocation();
        GuidedDriveDistance += float(FMath::Max(0., Travel.Dot(BeforeMove.GetUnitAxis(EAxis::X))));
    }
    if (GuidedDriveDistance >= 160.f) MouseHintFade += DeltaSeconds;
    const float Opacity = 1.f - FMath::SmoothStep(0.f, .38f, MouseHintFade);
    IntroCue.SetOpacity(Opacity);
    SetBarLights(Opacity, true);
    if (Opacity <= 0.f)
    {
        GuidedDriveDistance = -1.f;
        IntroCue.Hide();
    }
}

void AGymDiscPawn::SetBarLights(float Strength, bool bDriving)
{
    // The same pair of small lights draws attention to the grip, then mirrors
    // the mouse input on the moving rims. No changes to the bar materials.
    const auto* PC = Cast<APlayerController>(GetController());
    for (int32 Index = 0; Index < 2; ++Index)
    {
        const bool bRight = Index == 1;
        const double Side = bRight ? 1. : -1.;
        const bool bPressed = PC && PC->IsInputKeyDown(bRight ? EKeys::RightMouseButton : EKeys::LeftMouseButton);
        auto& Light = GripLights[Index];
        if (Strength <= 0.f || (bDriving && !bPressed))
        {
            if (Light) Light->SetVisibility(false);
            continue;
        }
        if (!Light)
        {
            Light = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient);
            Light->SetupAttachment(BodyBox);
            Light->SetMobility(EComponentMobility::Movable);
            Light->SetCastShadows(false);
            Light->SetIntensityUnits(ELightUnits::Lumens);
            Light->SetSourceRadius(5.f);
            Light->SetAttenuationRadius(42.f);
            Light->RegisterComponent();
        }
        Light->SetRelativeLocation(bDriving ? FVector(-50., Side * 69., 24.) : FVector(-14., Side * 37., 10.));
        Light->SetLightColor(bDriving ? FLinearColor(1.f, .47f, .08f) : FLinearColor(.16f, 1.f, .72f));
        Light->SetIntensity(Strength * (bDriving ? 12.f : 5.f));
        Light->SetVisibility(true);
    }
}

void AGymDiscPawn::FrameIntro(FMinimalViewInfo& View) const
{
    // Arc around the foot of the bed while sitting up. End each shot at the
    // next phase's exact camera transform, including after a sideways walk.
    const double Clearance = FMath::SmoothStep(0., 115., IntroOffset.X - BedEdge.X - StandStep.X);
    const FVector WalkEye = FMath::Lerp(FVector(-161., -285., 216.), FVector(-277., -193., 170.), Clearance);
    const FVector WalkFocus = FMath::Lerp(FVector(103., 0., 84.), FVector(55., 0., 85.), Clearance);
    FVector Eye, Focus;
    float Fov = 66.f;
    if (IntroPhase == EIntroPhase::Waking)
    {
        const double T = ClipFraction(*RiderVisual, *WakeAnimation);
        const double Sit = FMath::SmoothStep(.11, .58, T);
        const double Rise = FMath::SmoothStep(.6, .94, T);
        const double Arc = FMath::SmoothStep(.21, 1., T);
        const double Yaw = FMath::Lerp(-32., WalkEye.Rotation().Yaw, Arc);
        const double Distance = FMath::Lerp(235., WalkEye.Size2D(), Arc);
        const FVector Pivot = FMath::Lerp(FVector(-39., 0., 0.), StandStep, FMath::SmoothStep(.29, .98, T));
        Eye = BedEdge + Pivot + FRotator(0., Yaw, 0.).Vector() * Distance;
        Eye.Z += FMath::Lerp(202., WalkEye.Z, Sit);
        Focus = BedEdge + FMath::Lerp(FVector(-37., 9., 69.), FVector(4., 0., 89.), Sit);
        Focus = FMath::Lerp(Focus, BedEdge + StandStep + WalkFocus, Rise);
    }
    else if (IntroPhase == EIntroPhase::Walking)
    {
        Eye = IntroOffset + WalkEye;
        Focus = IntroOffset + WalkFocus;
    }
    else
    {
        const bool bBuckle = IntroPhase == EIntroPhase::Buckling;
        const FVector Floor = bBuckle ? IntroOffset + FallStep : IntroOffset;
        // Keep the camera relative to the player. Discovering the bar should
        // never turn the camera, zoom in, or interrupt movement.
        Eye = Floor + FVector(-264., -110., 205.);
        Focus = Floor + FVector(28., 0., 38.);
        Fov = 69.f;
        if (bBuckle)
        {
            const float Sink = FMath::SmoothStep(.15f, .95f, ClipFraction(*RiderVisual, *BuckleAnimation));
            Eye = FMath::Lerp(IntroOffset + WalkEye, Eye, Sink);
            Focus = FMath::Lerp(IntroOffset + WalkFocus, Focus, Sink);
            Fov = FMath::Lerp(66.f, Fov, Sink);
        }
    }
    const FVector Camera = GetActorTransform().TransformPositionNoScale(Eye);
    const FVector Target = GetActorTransform().TransformPositionNoScale(Focus);
    const float Ride = IntroPhase == EIntroPhase::TakingBar ?
        FMath::SmoothStep(0.35f, 1.f, ClipFraction(*RiderVisual, *TakeBarAnimation)) : 0.f;
    const FVector RideTarget = View.Location + View.Rotation.Vector() * FVector::Dist(View.Location, Target);
    View.Location = FMath::Lerp(Camera, View.Location, Ride);
    View.Rotation = (FMath::Lerp(Target, RideTarget, Ride) - View.Location).Rotation();
    View.FOV = FMath::Lerp(Fov, View.FOV, Ride);
}

void AGymDiscPawn::EndIntro()
{
    IntroCue.Hide();
    GuidedDriveDistance = -1.f;
    SetBarLights(0.f);
    if (IntroPhase == EIntroPhase::Riding) return;
    IntroPhase = EIntroPhase::Riding;
    RiderVisual->SetRelativeLocationAndRotation(FVector::ZeroVector, FQuat::Identity);
    RiderVisual->PlayAnimation(RideAnimation, true);
    RiderVisual->GetSingleNodeInstance()->SetBlendSpacePosition(FVector::ZeroVector);
    RideAnimation = nullptr;
}
