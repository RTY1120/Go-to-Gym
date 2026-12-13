#include "GymRespawnZone.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GymDiscPawn.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AGymRespawnZone::AGymRespawnZone()
{
    PrimaryActorTick.bCanEverTick = false;
    Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
    SetRootComponent(Trigger);
    Trigger->SetMobility(EComponentMobility::Movable);
    Trigger->InitBoxExtent(FVector(150, 150, 100));
    Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Trigger->SetCollisionObjectType(ECC_WorldDynamic);
    Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
    Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    // BP_DiscPawn's swept root box uses WorldDynamic.
    Trigger->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Overlap);
    Trigger->SetGenerateOverlapEvents(true);
    Trigger->SetCanEverAffectNavigation(false);
}

void AGymRespawnZone::NotifyActorBeginOverlap(AActor* OtherActor)
{
    Super::NotifyActorBeginOverlap(OtherActor);
    if (AGymDiscPawn* Disc = Cast<AGymDiscPawn>(OtherActor))
    {
        Disc->StartFailure(bFallZone, IsA<AGymTrafficObstacle>() ?
            GetActorForwardVector() : -Disc->GetActorForwardVector());
    }
}

AGymTrafficObstacle::AGymTrafficObstacle()
{
    PrimaryActorTick.bCanEverTick = true;
    Trigger->InitBoxExtent(FVector(196, 92, 76));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterial> Paint(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

    // Body dimensions in cm, measured from the road. Only the root detects the player.
    const auto Part = [this](FName Name, FVector Center, FVector Size, FColor Color,
        double Pitch = 0.0, bool bWheel = false)
    {
        UStaticMeshComponent* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Mesh->SetupAttachment(Trigger);
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetGenerateOverlapEvents(false);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetStaticMesh(bWheel ? Cylinder.Object : Cube.Object);
        Mesh->SetMaterial(0, Paint.Object);
        Mesh->SetRelativeLocation(Center - FVector(0, 0, 76));
        Mesh->SetRelativeRotation(FRotator(Pitch, 0, bWheel ? 90 : 0));
        Mesh->SetRelativeScale3D(Size / 100.0);
        PartColors.Add(Name, Color);
    };

    const FColor Coral(235, 48, 50), Glass(25, 57, 82), Rubber(22, 25, 34);
    const FColor Ivory(255, 242, 195), Steel(152, 182, 203), Gold(255, 182, 47);
    Part(TEXT("Chassis"), {0,0,37}, {390,168,27}, Rubber);
    Part(TEXT("Body"), {0,0,62}, {378,172,47}, Coral);
    Part(TEXT("Bonnet"), {131,0,87}, {113,159,9}, Coral, -4);
    Part(TEXT("Cabin"), {-24,0,111}, {152,147,54}, Glass);
    Part(TEXT("Windscreen"), {62,0,111}, {67,145,22}, Glass, -58);
    Part(TEXT("RearWindow"), {-110,0,111}, {64,145,22}, Glass, 62);
    Part(TEXT("Roof"), {-24,0,141}, {171,153,11}, Coral);
    Part(TEXT("Grille"), {190,0,61}, {4,78,18}, Rubber);
    Part(TEXT("RearBumper"), {-190,0,55}, {5,115,9}, Steel);
    Part(TEXT("Plate"), {-191,0,72}, {5,42,14}, Gold);

    for (int Side : {-1, 1})
    {
        const auto Name = [Side](const TCHAR* Label, int Index = 0)
        {
            return FName(*FString::Printf(TEXT("%s_%s_%d"), Label, Side < 0 ? TEXT("L") : TEXT("R"), Index));
        };
        const double Y = Side;
        Part(Name(TEXT("Headlight")), {190,Y*60,71}, {6,34,18}, Ivory);
        Part(Name(TEXT("TailLight")), {-190,Y*65,69}, {6,26,22}, Gold);
        Part(Name(TEXT("Pillar")), {-28,Y*74,110}, {10,6,52}, Rubber);
        Part(Name(TEXT("Mirror")), {65,Y*85,95}, {18,19,12}, Coral);
        Part(Name(TEXT("Sill")), {0,Y*86,76}, {364,2,6}, Ivory);
        for (int I = 0; I < 3; ++I)
        {
            Part(Name(TEXT("Stripe"), I), {-32.0 + I*28,Y*86,57}, {15,3,33}, I == 1 ? Gold : Ivory, -30);
        }
        for (int Axle = 0; Axle < 2; ++Axle)
        {
            const double X = Axle ? 116 : -116;
            Part(Name(TEXT("Tyre"), Axle), {X,Y*80,34}, {68,68,25}, Rubber, 0, true);
            Part(Name(TEXT("Rim"), Axle), {X,Y*93,34}, {43,43,4}, Steel, 0, true);
            Part(Name(TEXT("Hub"), Axle), {X,Y*96,34}, {21,21,4}, Rubber, 0, true);
        }
    }
}

void AGymTrafficObstacle::PostRegisterAllComponents()
{
    Super::PostRegisterAllComponents();
    // Share one instance per paint color across the car's parts.
    TMap<FColor, UMaterialInstanceDynamic*> Palette;
    TInlineComponentArray<UStaticMeshComponent*> Parts(this);
    for (UStaticMeshComponent* Part : Parts)
    {
        const FColor* Color = PartColors.Find(Part->GetFName());
        if (!Color || !Part->GetMaterial(0)) continue;
        UMaterialInstanceDynamic*& Material = Palette.FindOrAdd(*Color);
        if (!Material)
        {
            Material = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
            if (!Material) Material = UMaterialInstanceDynamic::Create(Part->GetMaterial(0), this);
            Material->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(*Color));
        }
        Part->SetMaterial(0, Material);
    }
}

void AGymTrafficObstacle::BeginPlay()
{
    RouteCenter = GetActorLocation();
    RouteHeading = GetActorQuat();
    Super::BeginPlay();
}

void AGymTrafficObstacle::Tick(float DeltaSeconds)
{
    if (TravelDistance > 0.f && TravelPeriod > 0.f)
    {
        Phase = FMath::Fmod(Phase + UE_DOUBLE_TWO_PI * DeltaSeconds / TravelPeriod, UE_DOUBLE_TWO_PI);
        const FVector Position = RouteCenter + RouteHeading.GetForwardVector() * (TravelDistance * FMath::Sin(Phase));
        // Both ends are off the roadway. Face into the next pass as the car stops.
        const FQuat Heading = FMath::Cos(Phase) >= 0.0 ? RouteHeading :
            RouteHeading * FQuat(FVector::UpVector, UE_DOUBLE_PI);
        SetActorLocationAndRotation(Position, Heading, true);
    }
    Super::Tick(DeltaSeconds);
}
