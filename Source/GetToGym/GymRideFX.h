#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GymRideFX.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;

/** Short-lived, world-space marks emitted in the bar's current riding plane. */
UCLASS()
class GETTOGYM_API UGymRideFX : public UActorComponent
{
    GENERATED_BODY()

public:
    UGymRideFX();
    void UpdateRide(float DeltaSeconds, float Speed, bool bGrounded, bool bToeDrag,
        bool bBraking, bool bIce, bool bBoost, bool bSticky);
    void PlayLanding(float Strength);
    void PlayCrash(bool bFell);
    void PlayBump();
    void StopRide();

protected:
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
    enum EStyle : uint8 { Dust, Ice, Boost, Amber, StyleCount };
    struct FParticle
    {
        FVector Start, Velocity, Up, Size;
        FQuat Rotation;
        float Age, Lifetime, Gravity;
        EStyle Style;
    };

    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UMaterialInterface> Paint;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> Batches;

    TArray<FParticle> Particles;
    TArray<FTransform> Transforms;
    FRandomStream Random;
    float Emission = 0.f;
    float PreviousSpeed = 0.f;
    bool bWasBraking = false;
    bool bWasSticky = false;
    void Emit(EStyle Style, FVector Origin, FVector Velocity, FVector Size, float Lifetime, float Gravity);
    void SparkBurst(bool bCrash);
};
