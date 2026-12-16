#include "GymDiscPawn.h"

#include "Animation/AnimSingleNodeInstance.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "Math/RotationMatrix.h"

namespace
{
    const FName StickyTag(TEXT("Surface.Sticky"));
    constexpr double Skin = 0.5;        // cm between the box and a new face
    constexpr double ContactProbe = 3.0;

    bool IsSticky(const FHitResult& Hit)
    {
        return Hit.bBlockingHit && IsValid(Hit.GetActor()) && Hit.GetActor()->ActorHasTag(StickyTag);
    }

    // Project the oriented box onto the old surface normal. The wide axle makes
    // this clearance depend on steering as well as the slope of the new tile.
    double SupportRadius(const FVector& HalfSize, const FQuat& Rotation, const FVector& Normal)
    {
        return HalfSize.Dot(Rotation.UnrotateVector(Normal).GetAbs());
    }
}

void AGymDiscPawn::BeginPlay()
{
    Super::BeginPlay();
    BodyBox = Cast<UBoxComponent>(GetRootComponent());
    TInlineComponentArray<USkeletalMeshComponent*> Meshes(this);
    USkeletalMeshComponent* RiderFace = nullptr;
    for (USkeletalMeshComponent* Mesh : Meshes)
    {
        if (Mesh->GetFName() == TEXT("Rider"))
        {
            RiderVisual = Mesh;
            RiderVisual->AddTickPrerequisiteActor(this);
        }
        else if (Mesh->GetFName() == TEXT("RiderFace"))
        {
            RiderFace = Mesh;
        }
    }
    if (RiderVisual && RiderFace)
    {
        // The modular eyes should use the same head bones, even when a tick is skipped.
        RiderFace->SetLeaderPoseComponent(RiderVisual);
    }
    CameraArm = FindComponentByClass<USpringArmComponent>();
    StageStart = GetActorTransform();
    const FString MapPath = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
    bEffectsTest = MapPath == TEXT("/Game/Maps/EffectsTest");
    bStartsInBed = bEffectsTest || MapPath == TEXT("/Game/Maps/GoToGym");
    if (BodyBox)
    {
        BodyBox->SetGenerateOverlapEvents(true);
        if (bEffectsTest) SelectStation(EKeys::Nine);
        else
        {
            RestoreProgress();
            if (bStartsInBed && !ActiveCheckpoint.IsValid()) PlaceAtCheckpoint(true);
        }
    }
    SurfaceCamera.Reset();
}

void AGymDiscPawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    IntroCue.Hide();
    Super::EndPlay(EndPlayReason);
}

void AGymDiscPawn::Tick(float DeltaSeconds)
{
    const FTransform BeforeMove = GetActorTransform();
    bool bSupported = false;
    bRidingIce = bRidingBoost = false;
    // ReceiveTick in BP_DiscPawn computes wheel travel, including brake and boost.
    if (bRespawning)
    {
        UpdateRespawn(DeltaSeconds);
    }
    else if (IntroPhase != EIntroPhase::Riding)
    {
        // Don't run the wheel Blueprint or generate ride effects while the bar is parked.
        UpdateIntro(DeltaSeconds);
    }
    else
    {
        Super::Tick(DeltaSeconds);
        if (!bRespawning && BodyBox)
        {
            bSupported = CheckLanding();
        }
    }
    if (IntroPhase == EIntroPhase::Riding)
    {
        if (GuidedDriveDistance >= 0.f) UpdateMouseHint(BeforeMove, DeltaSeconds);
        UpdateRider(DeltaSeconds, BeforeMove, bSupported);
    }
    if (IsValid(CameraArm))
    {
        SurfaceCamera.Update(*CameraArm, GetActorForwardVector(), WallNormal, bWallAttached, DeltaSeconds);
    }
}

TOptional<double> AGymDiscPawn::FindToeFloor() const
{
    // Local positions in A_ToeDrag. Sample both sides of a tile seam, using
    // the higher contact so a raised pad doesn't intersect the nearer foot.
    TOptional<double> Height;
    const FVector Up = GetActorUpVector();
    const FCollisionQueryParams Params(SCENE_QUERY_STAT(RiderToeFloor), false, this);
    for (double Side : {-19.0, 19.0})
    {
        const FVector Toe = GetActorTransform().TransformPositionNoScale(
            FVector(-162.0, Side - 19.0 * LegTurn, -50.0));
        FHitResult Hit;
        if (GetWorld()->LineTraceSingleByChannel(Hit, Toe + Up * 10.0, Toe - Up * 10.0, ECC_Visibility, Params)
            && Hit.ImpactNormal.Dot(Up) > 0.95)
        {
            Height = FMath::Max(Height.Get(-10.0), (Hit.ImpactPoint - Toe).Dot(Up));
        }
    }
    return Height;
}

void AGymDiscPawn::UpdateRider(float DeltaSeconds, const FTransform& BeforeMove, bool bSupported)
{
    if (bRespawning && !bRepositioned) return;

    // The Blueprint moves the bar directly. Measure travel in the riding plane
    // so falling, a change of surface and respawn teleports cannot lift the feet.
    const FVector Bar = GetActorLocation();
    const FVector Up = GetActorUpVector();
    const FVector Delta = Bar - BeforeMove.GetLocation();
    TOptional<double> Floor;
    if (LegLift < 0.4 || !bSupported)
    {
        Floor = FindToeFloor();
        // At the edge the centre of the bar may be over a gap while one wheel still rolls.
        bSupported |= Floor.IsSet() && FMath::Abs(Delta.Dot(Up)) < DeltaSeconds;
    }
    if (bRespawning)
    {
        LegLift = LegLiftRate = LegTurn = 0.0;
        LandingTime = 0.f;
    }
    else if (DeltaSeconds > UE_SMALL_NUMBER && BeforeMove.GetUnitAxis(EAxis::Z).Dot(Up) > 0.999)
    {
        const FVector Travel = FVector::VectorPlaneProject(Delta, Up);
        const double Speed = Travel.Size() / DeltaSeconds;
        UpdateRide(DeltaSeconds, Speed, Delta.Dot(Up) / DeltaSeconds, bSupported);
        // One wheel travels at 157 cm/s, both at 314 cm/s.
        const double Cruise = FMath::SmoothStep(160.0, 310.0, Speed);
        const double Turn = BeforeMove.GetUnitAxis(EAxis::Y).Dot(GetActorForwardVector());
        const double Outside = FMath::Clamp(Turn / (UE_HALF_PI * DeltaSeconds), -1.0, 1.0);

        // Let the legs trail acceleration, tuck briefly on landing and settle under braking.
        constexpr float SettleTime = 0.12f;
        LandingTime = bSupported ? FMath::Max(0.f, LandingTime - DeltaSeconds) : SettleTime;
        const double Target = bSupported ? Cruise * (1.f - LandingTime / SettleTime) : 0.18 + 0.32 * Cruise;
        FMath::CriticallyDampedSmoothing(LegLift, LegLiftRate, Target, 0.0, DeltaSeconds,
            Target > LegLift ? 0.21f : 0.16f);
        LegLift = FMath::Clamp(LegLift, 0.0, 1.0);
        LegTurn = FMath::Lerp(LegTurn, Outside, 1.0 - FMath::Exp(-9.0 * DeltaSeconds));
    }
    if (!IsValid(RiderVisual)) return;
    if (UAnimSingleNodeInstance* Anim = RiderVisual->GetSingleNodeInstance())
    {
        Anim->SetBlendSpacePosition(GetRidePose());
    }

    // Pivot the pose about the shaft, independently of wheel spin. Probe the
    // previous surface behind both feet while entering a wall or ceiling.
    const double Reach = FMath::Lerp(164.0, 198.0, LegLift);
    const double Drop = FMath::Lerp(50.0, 10.0, LegLift);
    const FQuat Across = FRotationMatrix::MakeFromZ(GetActorRightVector()).ToQuat();
    FHitResult Hit;
    const double ToeAngle = FMath::Atan2(Floor.Get(0.0), 162.0);
    double Required = ToeAngle * (1.0 - FMath::SmoothStep(0.0, 0.4, LegLift));
    if (GetWorld()->SweepSingleByChannel(Hit, Bar, Bar - Reach * GetActorForwardVector(),
        Across, ECC_Visibility, FCollisionShape::MakeCapsule(22.f, 42.f),
        FCollisionQueryParams(SCENE_QUERY_STAT(RiderClearance), false, this)))
    {
        const FVector N = GetActorQuat().UnrotateVector(Hit.ImpactNormal);
        if (N.X > 0.01 && !Hit.bStartPenetrating)
        {
            // The projected reach of the legs must fit behind the front axle.
            const double Span = FMath::Sqrt((Reach * Reach + Drop * Drop) * (N.X * N.X + N.Z * N.Z));
            const double Ratio = FMath::Clamp(Hit.Distance * N.X / Span, 0.0, 1.0);
            Required = FMath::Clamp(FMath::Acos(Ratio) - FMath::Atan2(N.Z, N.X) + FMath::Atan2(Drop, Reach),
                0.0, FMath::DegreesToRadians(115.0));
        }
    }
    if (Required == 0.0 && RiderLift == 0.0) return;
    RiderLift = Required >= RiderLift || bRespawning ? Required :
        FMath::FInterpTo(RiderLift, Required, double(DeltaSeconds), 14.0);
    RiderVisual->SetRelativeRotation(FQuat(FVector::RightVector, RiderLift));
}

bool AGymDiscPawn::BeginStickySurface(const FHitResult& SurfaceHit)
{
    return !bWallAttached && TransferToFace(SurfaceHit);
}

bool AGymDiscPawn::TransferToFace(const FHitResult& Hit)
{
    const UPrimitiveComponent* Tile = Hit.GetComponent();
    if (!BodyBox || !Hit.IsValidBlockingHit() || !IsValid(Tile))
    {
        return false;
    }

    const bool bSticky = IsSticky(Hit);
    FVector Normal = FVector::UpVector;
    if (bSticky)
    {
        // Both broad sides of an orange tile are rideable. Ignore thin end caps.
        Normal = Tile->GetUpVector();
        const double Side = Normal.Dot(Hit.ImpactNormal);
        if (FMath::Abs(Side) < 0.95)
        {
            return false;
        }
        Normal *= FMath::Sign(Side);
    }
    else if (!bWallAttached || Hit.ImpactNormal.Z < 0.999)
    {
        // A descending disc may roll out onto an ordinary floor. Never grant
        // adhesion to an untagged wall or ceiling.
        return false;
    }
    const FVector PreviousUp = bWallAttached ? WallNormal : FVector::UpVector;
    const double Alignment = FMath::Clamp(PreviousUp.Dot(Normal), -1.0, 1.0);
    if (Alignment > 0.9999)
    {
        return false;
    }

    // Carry steering through each bend. A direct jump to the underside has no
    // unique bend axis, so roll about the current forward axis and keep heading.
    const FVector Forward = GetActorForwardVector();
    const FVector Tangent = Alignment < -0.9999
        ? Forward
        : FQuat::FindBetweenNormals(PreviousUp, Normal).RotateVector(Forward);
    const FQuat Pose = FRotationMatrix::MakeFromZX(Normal, Tangent).ToQuat();
    const FVector Half = BodyBox->GetScaledBoxExtent();
    const FVector Start = GetActorLocation();
    FVector Target = Start;
    if (Alignment > -0.9999)
    {
        const double Clearance = SupportRadius(Half, Pose, PreviousUp);
        Target += PreviousUp * FMath::Max(0.0, Clearance + Skin - Half.Z);
    }

    // Keep clearance from both planes at an inside corner. A projection onto
    // world XY alone would give a zero-length sweep against a flat ceiling.
    const FVector Approach = Alignment < -0.9999 ? Normal : Normal - PreviousUp * Alignment;
    const double Separation = (Target - Hit.ImpactPoint).Dot(Normal);
    Target += Approach * ((Half.Z + Skin - Separation) / Approach.Dot(Normal));
    if (FVector::DistSquared(Start, Target) > FMath::Square(Half.Size()))
    {
        return false;
    }

    const FCollisionQueryParams Params(SCENE_QUERY_STAT(StickyCorner), false, this);
    if (GetWorld()->OverlapBlockingTestByChannel(Target, Pose, BodyBox->GetCollisionObjectType(),
        FCollisionShape::MakeBox(Half), Params, FCollisionResponseParams(BodyBox->GetCollisionResponseToChannels())))
    {
        return false;
    }
    if (!SetActorLocationAndRotation(Target, Pose, false, nullptr, ETeleportType::TeleportPhysics))
    {
        return false;
    }

    if (!bWallAttached)
    {
        ExitHeading = Forward.GetSafeNormal2D();
    }
    WallNormal = Normal;
    bWallAttached = bSticky;
    return true;
}

bool AGymDiscPawn::FollowContact()
{
    FHitResult Contact;
    AddActorWorldOffset(-WallNormal * ContactProbe, true, &Contact);
    if (IsSticky(Contact) && Contact.ImpactNormal.Dot(WallNormal) > 0.95)
    {
        return true;
    }

    // A missing support is an open edge. Undo the *probe*, not this frame's travel.
    AddActorWorldOffset(WallNormal * (ContactProbe * Contact.Time), false);
    LeaveSurface();
    return false;
}

void AGymDiscPawn::LeaveSurface()
{
    FVector Heading = GetActorForwardVector().GetSafeNormal2D(1.e-4);
    if (Heading.IsNearlyZero())
    {
        // A straight vertical climb projects to zero on the floor.
        Heading = ExitHeading;
    }
    SetActorRotation(FRotationMatrix::MakeFromZX(FVector::UpVector, Heading).ToQuat());
    bWallAttached = false;
    WallNormal = FVector::UpVector;
}

bool AGymDiscPawn::AdvanceStickySurface(double TurnDegrees, double Distance)
{
    if (!bWallAttached)
    {
        return false;
    }

    const FQuat Turn(WallNormal, FMath::DegreesToRadians(TurnDegrees));
    SetActorRotation((Turn * GetActorQuat()).GetNormalized());
    // Split long boost steps so the box cannot miss a seam or an open edge.
    const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(Distance) / 20.0));
    const double Step = Distance / Steps;
    for (int32 I = 0; I < Steps; ++I)
    {
        FHitResult Front;
        AddActorWorldOffset(GetActorForwardVector() * Step, true, &Front);
        if (Front.bBlockingHit && TransferToFace(Front))
        {
            AddActorWorldOffset(GetActorForwardVector() * (Step * (1.0 - Front.Time)), true);
            if (!bWallAttached)
            {
                // The Blueprint's ground sweep handles pads and braking again.
                return false;
            }
        }
        if (!FollowContact())
        {
            return false;
        }
    }
    return true;
}
