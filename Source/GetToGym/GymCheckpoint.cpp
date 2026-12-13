#include "GymCheckpoint.h"

#include "Components/ArrowComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr int32 SparkCount = 14;
    constexpr float BurstDuration = 0.85f;

    // Engine basic shapes span 100 cm. All decorative measurements are in cm.
    void Inlay(UInstancedStaticMeshComponent* Group, FVector Center, double X, double Y, double Yaw = 0.0)
    {
        Group->AddInstance(FTransform(FRotator(0, Yaw, 0), Center, FVector(X, Y, 0.2) / 100.0));
    }
}

AGymCheckpoint::AGymCheckpoint()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    RootComponent->SetMobility(EComponentMobility::Static);

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Disc(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

    Slab = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Slab"));
    Slab->SetupAttachment(RootComponent);
    Slab->SetMobility(EComponentMobility::Static);
    Slab->SetStaticMesh(Cube.Object);
    Slab->SetMaterial(0, Paint.Object);
    Slab->SetRelativeLocation(FVector(0, 0, -5));
    Slab->SetRelativeScale3D(FVector(3.6, 5.0, 0.1));
    Slab->SetCollisionProfileName(TEXT("BlockAll"));
    Slab->SetGenerateOverlapEvents(false);

    const auto Decoration = [this](FName Name, UStaticMesh* Mesh, EComponentMobility::Type Mobility = EComponentMobility::Static)
    {
        auto* Part = CreateDefaultSubobject<UInstancedStaticMeshComponent>(Name);
        Part->SetupAttachment(RootComponent);
        Part->SetMobility(Mobility);
        Part->SetStaticMesh(Mesh);
        Part->SetMaterial(0, Paint.Object);
        Part->SetCollisionProfileName(TEXT("NoCollision"));
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        return Part;
    };
    Panel = Decoration(TEXT("Panel"), Cube.Object);
    Corners = Decoration(TEXT("Corners"), Disc.Object);
    Checkers = Decoration(TEXT("Checkers"), Cube.Object);
    Badge = Decoration(TEXT("Badge"), Disc.Object);
    Glints = Decoration(TEXT("Glints"), Cube.Object, EComponentMobility::Movable);

    RespawnArrow = CreateDefaultSubobject<UArrowComponent>(TEXT("RespawnArrow"));
    RespawnArrow->SetupAttachment(RootComponent);
    RespawnArrow->SetArrowFColor(FColor::Cyan);
    RespawnArrow->SetArrowSize(2.f);
    RespawnArrow->SetHiddenInGame(true);
}

void AGymCheckpoint::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    Panel->ClearInstances();
    Corners->ClearInstances();
    Checkers->ClearInstances();
    Badge->ClearInstances();

    // A rounded panel, with a checker strip down either side of the check mark.
    Inlay(Panel, {0, 0, 0.15}, 332, 408);
    Inlay(Panel, {0, 0, 0.28}, 268, 472);
    for (int32 Side : {-1, 1})
    {
        for (int32 End : {-1, 1})
        {
            Inlay(Corners, FVector(134 * End, 204 * Side, 0.4), 64, 64);
        }
        for (int32 I = 0; I < 8; ++I)
        {
            Inlay(Checkers, FVector((I - 3.5) * 36, Side * (164 + 36 * (I % 2)), 0.55), 36, 36);
        }
    }
    Inlay(Badge, {0, 0, 0.55}, 222, 222);
    Inlay(Panel, {-20, -40, 0.7}, 80, 25, 135);
    Inlay(Panel, {4, 25, 0.85}, 140, 25, 41);
    ApplyColors();
}

void AGymCheckpoint::BeginPlay()
{
    Super::BeginPlay();
    ApplyColors();
}

void AGymCheckpoint::ApplyColors()
{
    const FLinearColor Gold = bActivated ? PadColor * 1.4f : PadColor;
    const FLinearColor Ink(0.018f, 0.023f, 0.04f);
    Panel->SetColorParameterValueOnMaterials(TEXT("Color"), Gold);
    Corners->SetColorParameterValueOnMaterials(TEXT("Color"), Gold);
    Slab->SetColorParameterValueOnMaterials(TEXT("Color"), Ink);
    Checkers->SetColorParameterValueOnMaterials(TEXT("Color"), Ink);
    Badge->SetColorParameterValueOnMaterials(TEXT("Color"), bActivated ? FLinearColor(0.01f, 0.23f, 0.14f) : Ink);
    Glints->SetColorParameterValueOnMaterials(TEXT("Color"), PadColor * 3.f);
}

FTransform AGymCheckpoint::GetRespawnTransform() const
{
    return FTransform(FRotator(0, RespawnArrow->GetComponentRotation().Yaw, 0), RespawnArrow->GetComponentLocation());
}

void AGymCheckpoint::SetActivated(bool bActive, bool bPlayEffects)
{
    if (bActivated == bActive) return;
    bActivated = bActive;
    ApplyColors();
    Glints->ClearInstances();
    SetActorTickEnabled(bActive && bPlayEffects);
    if (bActive && bPlayEffects)
    {
        BurstTime = 0.f;
        for (int32 I = 0; I < SparkCount; ++I)
        {
            Glints->AddInstance(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(0.001)));
        }
    }
}

void AGymCheckpoint::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    BurstTime += DeltaSeconds;
    if (BurstTime >= BurstDuration)
    {
        Glints->ClearInstances();
        SetActorTickEnabled(false);
        return;
    }

    for (int32 I = 0; I < SparkCount; ++I)
    {
        const double T = FMath::Clamp((BurstTime / BurstDuration - 0.04 * (I % 5)) / 0.84, 0.0, 1.0);
        const double Angle = I * (2.0 * UE_DOUBLE_PI / SparkCount);
        const FVector Center((92 + T * 60) * FMath::Cos(Angle), (140 + T * 85) * FMath::Sin(Angle),
                             4 + (185 + 24 * (I % 4)) * T * (2 - T));
        const double Size = 0.075 * FMath::Sin(UE_DOUBLE_PI * T);
        const FTransform Spark(FRotator(45, I * 55 + 180 * T, 45), Center, FVector(Size, Size, Size * 1.75));
        Glints->UpdateInstanceTransform(I, Spark, false, I == SparkCount - 1, true);
    }
}
