#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "GameFramework/SaveGame.h"
#include "GymProgress.generated.h"

/** Save only stable level paths and pad numbers. The designer can move pads between runs. */
UCLASS()
class UGymProgress : public USaveGame
{
    GENERATED_BODY()

public:
    UPROPERTY(SaveGame)
    TMap<FString, int32> Checkpoints;

    UPROPERTY(SaveGame)
    FString LastStage;
};

UCLASS()
class UGymGameInstance : public UGameInstance
{
    GENERATED_BODY()

public:
    virtual void Init() override;
    virtual void StartGameInstance() override;
    int32 GetCheckpoint(const UWorld* World) const;
    bool SaveCheckpoint(const UWorld* World, int32 Index);

private:
    UPROPERTY()
    TObjectPtr<UGymProgress> Progress;

    FString Slot;
};
