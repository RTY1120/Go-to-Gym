#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GymCheckpoint.generated.h"

class UArrowComponent;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

/** The actor origin is the top of the pad. Only its solid slab blocks movement. */
UCLASS(Blueprintable)
class GETTOGYM_API AGymCheckpoint : public AActor
{
    GENERATED_BODY()

public:
    AGymCheckpoint();

    UPROPERTY(EditInstanceOnly, BlueprintReadWrite, Category="Checkpoint", meta=(ClampMin="1"))
    int32 CheckpointIndex = 1;

    /** Place the arrow at ground level, pointing along the desired launch direction. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Checkpoint")
    TObjectPtr<UArrowComponent> RespawnArrow;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Checkpoint", meta=(HideAlphaChannel))
    FLinearColor PadColor = FLinearColor(1.f, 0.64f, 0.012f);

    UFUNCTION(BlueprintPure, Category="Checkpoint")
    FTransform GetRespawnTransform() const;

    UFUNCTION(BlueprintCallable, Category="Checkpoint")
    void SetActivated(bool bActive, bool bPlayEffects);

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;

private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Slab;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Panel;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Corners;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Checkers;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Badge;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Glints;

    void ApplyColors();
    bool bActivated = false;
    float BurstTime = 0.f;
};
