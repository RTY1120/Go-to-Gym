#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GymRideAudio.generated.h"

class UAudioComponent;
class USoundWave;

/** Rider-local mix driven by actual bar travel, including adhesion and boosts. */
UCLASS()
class GETTOGYM_API UGymRideAudio : public UActorComponent
{
    GENERATED_BODY()

public:
    UGymRideAudio();
    void UpdateRide(float DeltaSeconds, float Speed, bool bGrounded, bool bToeDrag,
        bool bBraking, bool bIce, bool bBoost, bool bSticky);
    void PlayJump();
    void PlayLanding(float Strength);
    void PlayCrash(bool bFell);
    void PlayBump();
    void StopRide();
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    enum ESound : uint8
    {
        Roll, Scuff, Wind, Ice, Sticky,
        Brake, Boost, Jump, Latch, Land, Bump, Crash, Fall, SoundCount
    };

    UPROPERTY()
    TArray<TObjectPtr<USoundWave>> Sounds;

    UPROPERTY(Transient)
    TArray<TObjectPtr<UAudioComponent>> Layers;

    void Mix(ESound Sound, float Volume, float Pitch);
    void Hit(ESound Sound, float Volume, float Pitch = 1.f);

    float SmoothedSpeed = 0.f;
    float BumpCooldown = 0.f;
    bool bWasBraking = false;
    bool bWasBoosting = false;
    bool bWasSticky = false;
};
