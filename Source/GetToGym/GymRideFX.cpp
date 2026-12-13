#include "GymRideFX.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Math/RotationMatrix.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr int32 MaxRideParticles = 72;
}

UGymRideFX::UGymRideFX()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.bStartWithTickEnabled = false;
    PrimaryComponentTick.TickGroup = TG_PostPhysics;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Block(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Puff(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Color(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
    Cube = Block.Object;
    Sphere = Puff.Object;
    Paint = Color.Object;
}

void UGymRideFX::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_DedicatedServer || !Cube || !Sphere || !Paint) return;
    Random.Initialize(37681);
    Particles.Reserve(MaxRideParticles);
    Transforms.Reserve(MaxRideParticles);
    const FLinearColor Palette[StyleCount] = {
        {0.85f, 0.75f, 0.61f}, {0.025f, 0.36f, 1.65f}, {0.015f, 2.2f, 0.32f}, {4.f, 1.45f, 0.025f}
    };
    for (int32 I = 0; I < StyleCount; ++I)
    {
        auto* Group = NewObject<UInstancedStaticMeshComponent>(GetOwner(), NAME_None, RF_Transient);
        Group->SetupAttachment(GetOwner()->GetRootComponent());
        Group->SetAbsolute(true, true, true);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetStaticMesh(I == Dust ? Sphere : Cube);
        Group->SetMaterial(0, Paint);
        Group->SetColorParameterValueOnMaterials(TEXT("Color"), Palette[I]);
        Group->SetCollisionProfileName(TEXT("NoCollision"));
        Group->SetGenerateOverlapEvents(false);
        Group->SetCanEverAffectNavigation(false);
        Group->SetCastShadow(false);
        Group->SetReceivesDecals(false);
        Group->SetAffectDistanceFieldLighting(false);
        Group->SetVisibleInRayTracing(false);
        Group->RegisterComponent();
        Batches.Add(Group);
    }
}

void UGymRideFX::Emit(EStyle Style, FVector Origin, FVector Velocity, FVector Size, float Lifetime, float Gravity)
{
    if (Batches.IsEmpty() || Particles.Num() >= MaxRideParticles) return;
    if (Particles.IsEmpty()) SetComponentTickEnabled(true);
    const FTransform& Bar = GetOwner()->GetActorTransform();
    const FQuat Rotation = Style == Dust || Style == Boost ? Bar.GetRotation()
        : Bar.GetRotation() * FRotationMatrix::MakeFromX(Velocity).ToQuat();
    Particles.Add(FParticle{Bar.TransformPositionNoScale(Origin), Bar.TransformVectorNoScale(Velocity),
        Bar.GetUnitAxis(EAxis::Z), Size / 100.0, Rotation, 0.f, Lifetime, Gravity, Style});
}

void UGymRideFX::UpdateRide(float DeltaSeconds, float Speed, bool bGrounded, bool bToeDrag,
    bool bBraking, bool bIce, bool bBoost, bool bSticky)
{
    if (Batches.IsEmpty()) return;
    if (bGrounded && bBraking && !bWasBraking && PreviousSpeed > 80.f)
    {
        PlayLanding(FMath::Clamp(PreviousSpeed / 460.f, 0.2f, 0.8f));
    }
    if (bSticky && !bWasSticky) Emission = 1.f;
    bWasSticky = bSticky;
    bWasBraking = bBraking;
    PreviousSpeed = Speed;

    if (!bGrounded || Speed < 25.f)
    {
        Emission = 0.f;
        return;
    }

    // Advance by travel distance, including on walls. Limit catch-up after hitches.
    const float Spacing = bBoost ? 22.f : (bIce || bSticky || bBraking ? 19.f : 36.f);
    Emission = FMath::Min(3.f, Emission + Speed * DeltaSeconds / Spacing);
    while (Emission >= 1.f)
    {
        Emission -= 1.f;
        const double X = -10.0 - Emission * Spacing;
        for (double Side : {-1., 1.})
        {
            const double Y = Side * Random.FRandRange(78.f, 86.f);
            const double Scatter = Side * Random.FRandRange(28.f, 72.f);
            const double Height = Random.FRandRange(48.f, 95.f);
            if (bBoost)
            {
                Emit(Boost, {X - 23, Y, -46}, {-85, 0, 0}, {62, 6, 3}, 0.24f, 0.f);
                Emit(Boost, {X - 10, Y + 12 * Side, -41}, {-130, Scatter * 0.25, 37}, {38, 2.8, 2.5}, 0.18f, 0.f);
            }
            else if (bIce)
            {
                Emit(Ice, {X, Y, -46}, {-82, Scatter, Height * 1.9}, {11, 5, 6}, 0.46f, 520.f);
                Emit(Ice, {X, Y, -44}, {-45, Scatter * 1.6, Height}, {6, 4, 3}, 0.3f, 420.f);
            }
            else if (bSticky)
            {
                Emit(Amber, {X, Y, -46}, {-115, Scatter * 0.75, Height}, {16, 4, 3}, 0.36f, 210.f);
            }
            else
            {
                Emit(Dust, {X, Y, -47}, {-28, Scatter * 0.5, Height * 0.5}, {8, 5, 4}, 0.25f, 90.f);
            }
            if (bToeDrag)
            {
                Emit(bIce ? Ice : Dust, {X - 155, Side * 19, -47}, {-38, Scatter * 0.25, 36},
                    {7, 4, 3}, 0.23f, 125.f);
            }
        }
    }
}

void UGymRideFX::PlayLanding(float Strength)
{
    const float Force = FMath::Clamp(Strength, 0.f, 1.f);
    for (double Side : {-1., 1.})
    {
        for (int32 I = 0; I < 4 + FMath::RoundToInt(5.f * Force); ++I)
        {
            const double Angle = Random.FRandRange(-2.4f, 0.18f);
            const double Speed = Random.FRandRange(50.f, 140.f) * (0.65 + Force);
            const double Size = Random.FRandRange(5.f, 11.f) * (0.6 + Force);
            Emit(Dust, {0, Side * 80, -46}, {Speed * FMath::Sin(Angle), Side * Speed * FMath::Cos(Angle),
                Random.FRandRange(45.f, 95.f)}, {Size * 1.4, Size, Size * 0.7}, Random.FRandRange(0.24f, 0.44f), 220.f);
        }
    }
}

void UGymRideFX::SparkBurst(bool bCrash)
{
    for (double Side : {-1., 1.})
    {
        for (int32 I = 0; I < (bCrash ? 13 : 5); ++I)
        {
            const double Size = Random.FRandRange(9.f, bCrash ? 28.f : 16.f);
            const FVector Velocity(-Random.FRandRange(40.f, 230.f), Side * Random.FRandRange(-120.f, 240.f),
                Random.FRandRange(90.f, bCrash ? 415.f : 220.f));
            Emit(Amber, {36, Side * 80, 14}, Velocity, {Size, 2.8, 2.8}, bCrash ? 0.48f : 0.26f, 810.f);
        }
    }
}

void UGymRideFX::PlayBump()
{
    SparkBurst(false);
}

void UGymRideFX::PlayCrash(bool bFell)
{
    if (!bFell) SparkBurst(true);
}

void UGymRideFX::StopRide()
{
    // Stop emission, leaving existing impact sparks to finish in world space.
    Emission = PreviousSpeed = 0.f;
    bWasSticky = bWasBraking = false;
}

void UGymRideFX::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime, TickType, TickFunction);
    for (int32 I = Particles.Num() - 1; I >= 0; --I)
    {
        FParticle& P = Particles[I];
        P.Age += DeltaTime;
        if (P.Age >= P.Lifetime) Particles.RemoveAtSwap(I, 1, EAllowShrinking::No);
    }

    for (int32 Style = 0; Style < Batches.Num(); ++Style)
    {
        UInstancedStaticMeshComponent* Group = Batches[Style];
        Transforms.Reset();
        for (const FParticle& P : Particles)
        {
            if (P.Style != Style) continue;
            const double T = P.Age / P.Lifetime;
            const FVector Position = P.Start + P.Velocity * P.Age - P.Up * (0.5 * P.Gravity * P.Age * P.Age);
            const FQuat Rotation = P.Style == Ice ? FQuat(P.Up, T * 5.0) * P.Rotation : P.Rotation;
            const double Scale = P.Style == Dust ? FMath::Sin(UE_DOUBLE_PI * FMath::Sqrt(T)) : 1.0 - T * T;
            Transforms.Emplace(Rotation, Position, P.Size * Scale);
        }

        // Reuse each color's high-water mark. Collapse spare slots at a live
        // particle to avoid an expansive bounding box after a teleport.
        if (Transforms.IsEmpty())
        {
            if (Group->IsVisible()) Group->SetVisibility(false);
            continue;
        }
        if (!Group->IsVisible()) Group->SetVisibility(true);
        const int32 Count = Group->GetInstanceCount();
        for (int32 I = Count; I < Transforms.Num(); ++I) Group->AddInstance(Transforms[I]);
        const FVector Anchor = Transforms[0].GetLocation();
        while (Transforms.Num() < Count) Transforms.Emplace(FQuat::Identity, Anchor, FVector::ZeroVector);
        Group->BatchUpdateInstancesTransforms(0, Transforms, false, true, true);
    }
    if (Particles.IsEmpty()) SetComponentTickEnabled(false);
}
