#include "GymRideAudio.h"

#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundWave.h"
#include "UObject/ConstructorHelpers.h"

UGymRideAudio::UGymRideAudio()
{
    PrimaryComponentTick.bCanEverTick = false;

    // Hard references on the CDO make the complete mix reachable by the cooker.
    const TCHAR* Names[] = {
        TEXT("Roll"), TEXT("Scuff"), TEXT("Wind"), TEXT("Ice"), TEXT("Sticky"),
        TEXT("Brake"), TEXT("Boost"), TEXT("Jump"), TEXT("Latch"), TEXT("Land"),
        TEXT("Bump"), TEXT("Crash"), TEXT("Fall")
    };
    static_assert(UE_ARRAY_COUNT(Names) == SoundCount);
    for (const TCHAR* Name : Names)
    {
        const FString Path = FString::Printf(TEXT("/Game/Audio/Ride/S_Ride%s.S_Ride%s"), Name, Name);
        ConstructorHelpers::FObjectFinder<USoundWave> Wave(*Path);
        Sounds.Add(Wave.Object);
    }
    Layers.SetNum(Sticky + 1);
}

void UGymRideAudio::Mix(ESound Sound, float Volume, float Pitch)
{
    TObjectPtr<UAudioComponent>& Layer = Layers[Sound];
    if (Volume < 0.002f)
    {
        if (IsValid(Layer)) Layer->FadeOut(0.095f, 0.f);
        Layer = nullptr;
        return;
    }

    if (!IsValid(Layer))
    {
        Layer = UGameplayStatics::CreateSound2D(this, Sounds[Sound], Volume, Pitch);
        if (Layer)
        {
            Layer->bIsUISound = false;
            Layer->bStopWhenOwnerDestroyed = true;
            Layer->FadeIn(0.065f);
        }
        return;
    }

    Layer->SetPitchMultiplier(Pitch);
    Layer->SetVolumeMultiplier(Volume);
}

void UGymRideAudio::Hit(ESound Sound, float Volume, float Pitch)
{
    UGameplayStatics::PlaySound2D(this, Sounds[Sound], Volume, Pitch, 0.f, nullptr, GetOwner(), false);
}

void UGymRideAudio::UpdateRide(float DeltaSeconds, float Speed, bool bGrounded, bool bToeDrag,
    bool bBraking, bool bIce, bool bBoost, bool bSticky)
{
    BumpCooldown = FMath::Max(0.f, BumpCooldown - DeltaSeconds);
    // Brake input may stop travel in one frame. Use the preceding speed for the skid.
    if (bBraking && !bWasBraking && bGrounded && SmoothedSpeed > 65.f)
    {
        Hit(Brake, 0.35f * FMath::Min(SmoothedSpeed / 314.f, 1.f), bIce ? 1.25f : 1.f);
    }
    if (bBoost && !bWasBoosting) Hit(Boost, 0.46f);
    if (bSticky && !bWasSticky) Hit(Latch, 0.41f);
    bWasBraking = bBraking;
    bWasBoosting = bBoost;
    bWasSticky = bSticky;

    SmoothedSpeed = FMath::Lerp(SmoothedSpeed, FMath::Abs(Speed), 1.f - FMath::Exp(-16.f * DeltaSeconds));
    const float Drive = FMath::Clamp(SmoothedSpeed / 314.f, 0.f, 1.f);
    const float Rush = FMath::SmoothStep(170.f, 650.f, SmoothedSpeed);
    // Keep the continuous layers about 9 dB lower at normal riding speeds.
    // Ease back to the boost mix above cruising speed.
    constexpr float CruiseGain = 0.35f;
    const float RideGain = bIce || bSticky || !bGrounded ? 1.f :
        FMath::Lerp(CruiseGain, 1.f, FMath::SmoothStep(314.f, 650.f, SmoothedSpeed));
    const float Contact = bGrounded ? Drive : 0.f;
    const float RollGain = bIce ? 0.055f : (bSticky ? 0.105f : 0.185f);
    Mix(Roll, RollGain * Contact * RideGain, 0.72f + 0.33f * Drive + 0.22f * Rush);
    Mix(Scuff, bToeDrag && !bIce ? 0.14f * Contact * RideGain : 0.f, 0.78f + 0.36f * Drive);
    Mix(Wind, 0.22f * Rush * RideGain + (bGrounded ? 0.f : 0.06f * Drive), 0.85f + 0.31f * Rush);
    Mix(Ice, bIce ? 0.18f * Contact : 0.f, 0.77f + 0.37f * Drive);
    Mix(Sticky, bSticky ? 0.16f * Contact : 0.f, 0.81f + 0.22f * Drive);
}

void UGymRideAudio::PlayJump()
{
    Hit(Jump, 0.43f);
}

void UGymRideAudio::PlayLanding(float Strength)
{
    const float Impact = FMath::Clamp(Strength, 0.f, 1.f);
    Hit(Land, 0.17f + 0.46f * Impact, 1.13f - 0.24f * Impact);
}

void UGymRideAudio::PlayCrash(bool bFell)
{
    if (bFell) Hit(Fall, 0.43f);
    else Hit(Crash, 0.76f);
}

void UGymRideAudio::PlayBump()
{
    if (BumpCooldown > 0.f) return;
    Hit(Bump, 0.46f);
    BumpCooldown = 0.3f;
}

void UGymRideAudio::StopRide()
{
    for (TObjectPtr<UAudioComponent>& Layer : Layers)
    {
        if (IsValid(Layer)) Layer->FadeOut(0.06f, 0.f);
        Layer = nullptr;
    }
    SmoothedSpeed = BumpCooldown = 0.f;
    bWasBraking = bWasBoosting = bWasSticky = false;
}

void UGymRideAudio::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopRide();
    Super::EndPlay(EndPlayReason);
}
