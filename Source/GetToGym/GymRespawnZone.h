#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GymRespawnZone.generated.h"

class UBoxComponent;

/** Resize the box to cover a pit or an obstacle. No visible geometry in play. */
UCLASS(Blueprintable)
class GETTOGYM_API AGymRespawnZone : public AActor
{
    GENERATED_BODY()

public:
    AGymRespawnZone();
    virtual void NotifyActorBeginOverlap(AActor* OtherActor) override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Respawn")
    TObjectPtr<UBoxComponent> Trigger;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Respawn")
    bool bFallZone = false;
};

/** Place the pivot 76 cm above the road. Local +X points towards the headlights. */
UCLASS(Blueprintable)
class GETTOGYM_API AGymTrafficObstacle : public AGymRespawnZone
{
    GENERATED_BODY()

public:
    AGymTrafficObstacle();
    virtual void PostRegisterAllComponents() override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

    /** Distance from the placed center to either end of the route. Zero parks the car. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic", meta=(ClampMin="0", Units="cm"))
    float TravelDistance = 1250.f;

    /** Seconds for a complete out-and-back trip. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic", meta=(ClampMin="0.1", Units="s"))
    float TravelPeriod = 10.f;

private:
    UPROPERTY()
    TMap<FName, FColor> PartColors;

    FVector RouteCenter = FVector::ZeroVector;
    FQuat RouteHeading = FQuat::Identity;
    double Phase = 0.0;
};
