#include "GymProgress.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameMapsSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"

void UGymGameInstance::Init()
{
    Super::Init();
    // Play-in-editor sessions never overwrite a standalone player's save.
    Slot = GetWorldContext() && GetWorldContext()->WorldType == EWorldType::PIE
        ? TEXT("GymCheckpointsPIE") : TEXT("GymCheckpoints");
    if (UGameplayStatics::DoesSaveGameExist(Slot, 0))
    {
        Progress = Cast<UGymProgress>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
    }
    if (!Progress)
    {
        Progress = NewObject<UGymProgress>(this);
    }
}

void UGymGameInstance::StartGameInstance()
{
    // Preserve explicit map launches. Only replace the default during the initial browse.
    const FString DefaultMap = UGameMapsSettings::GetGameDefaultMap();
    const FString& Last = Progress->LastStage;
    if (!Last.StartsWith(TEXT("/Game/")) || !FPackageName::DoesPackageExist(Last))
    {
        Super::StartGameInstance();
        return;
    }
    UGameMapsSettings::SetGameDefaultMap(Last);
    Super::StartGameInstance();
    UGameMapsSettings::SetGameDefaultMap(DefaultMap);
}

int32 UGymGameInstance::GetCheckpoint(const UWorld* World) const
{
    return Progress->Checkpoints.FindRef(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()));
}

bool UGymGameInstance::SaveCheckpoint(const UWorld* World, int32 Index)
{
    Progress->LastStage = UWorld::RemovePIEPrefix(World->GetOutermost()->GetName());
    if (Index > 0)
    {
        Progress->Checkpoints.Add(Progress->LastStage, Index);
    }
    else
    {
        Progress->Checkpoints.Remove(Progress->LastStage);
    }
    return UGameplayStatics::SaveGameToSlot(Progress, Slot, 0);
}
