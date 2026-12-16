#include "GymDiscPawn.h"

#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Engine/TargetPoint.h"
#include "Components/SkeletalMeshComponent.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerController.h"
#include "GymCheckpoint.h"
#include "GymProgress.h"
#include "GymRideAudio.h"
#include "GymRideFX.h"
#include "InputAction.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float FadeTime = 0.3f;
    constexpr float ProtectionTime = 1.5f;
    const FName HazardTag(TEXT("Respawn.Hazard"));
    const FKey Stations[] = { EKeys::One, EKeys::Two, EKeys::Three, EKeys::Four,
        EKeys::Five, EKeys::Six, EKeys::Seven, EKeys::Eight };
}

AGymDiscPawn::AGymDiscPawn()
{
    static ConstructorHelpers::FObjectFinder<UInputAction> Reset(TEXT("/Game/Input/IA_Reset.IA_Reset"));
    ResetAction = Reset.Object;
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Wake(TEXT("/Game/Rider/A_WakeUp.A_WakeUp"));
    static ConstructorHelpers::FObjectFinder<UBlendSpace> Walk(TEXT("/Game/Rider/BS_SoreWalk.BS_SoreWalk"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> Buckle(TEXT("/Game/Rider/A_LegsGiveWay.A_LegsGiveWay"));
    WakeAnimation = Wake.Object;
    WalkAnimation = Walk.Object;
    BuckleAnimation = Buckle.Object;
    static ConstructorHelpers::FObjectFinder<UBlendSpace> Crawl(TEXT("/Game/Rider/BS_HeroCrawl.BS_HeroCrawl"));
    static ConstructorHelpers::FObjectFinder<UAnimSequence> TakeBar(TEXT("/Game/Rider/A_TakeBar.A_TakeBar"));
    CrawlAnimation = Crawl.Object;
    TakeBarAnimation = TakeBar.Object;
    RideAudio = CreateDefaultSubobject<UGymRideAudio>(TEXT("RideAudio"));
    RideFX = CreateDefaultSubobject<UGymRideFX>(TEXT("RideFX"));
}

void AGymDiscPawn::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    if (UEnhancedInputComponent* Enhanced = Cast<UEnhancedInputComponent>(Input); Enhanced && ResetAction)
    {
        Enhanced->BindAction(ResetAction, ETriggerEvent::Started, this, &AGymDiscPawn::HandleReset);
    }
    if (UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName()) == TEXT("/Game/Maps/EffectsTest"))
    {
        for (const FKey& Key : Stations)
            Input->BindKey(Key, IE_Pressed, this, &AGymDiscPawn::SelectStation);
        Input->BindKey(EKeys::Nine, IE_Pressed, this, &AGymDiscPawn::SelectStation);
    }
}

void AGymDiscPawn::SelectStation(FKey Key)
{
    if (!bEffectsTest) return;
    // The wake-up sequence leads into the normal station 1 start box.
    const bool bIntro = Key == EKeys::Nine;
    const int32 Number = bIntro ? 1 : MakeArrayView(Stations).IndexOfByKey(Key) + 1;
    const FName Tag(*FString::Printf(TEXT("Gym.Test.%d"), Number));
    for (TActorIterator<ATargetPoint> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(Tag)) continue;
        if (ActiveCheckpoint.IsValid()) ActiveCheckpoint->SetActivated(false, false);
        ActiveCheckpoint.Reset();
        ActiveCheckpointIndex = 0;
        TestStart = It->GetActorTransform();
        bRestartStage = bRespawning = bRepositioned = false;
        ReactionTime = 0.f;
        ProtectedUntil = 0;
        PlaceAtCheckpoint(bIntro);
        if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
        {
            Camera->StopCameraFade();
            Camera->SetGameCameraCutThisFrame();
        }
        return;
    }
}

void AGymDiscPawn::HandleReset()
{
    const APlayerController* PC = Cast<APlayerController>(GetController());
    if (PC && (PC->IsInputKeyDown(EKeys::LeftShift) || PC->IsInputKeyDown(EKeys::RightShift)))
    {
        RestartGymStage();
    }
    else if (!bRespawning || ReactionTime > 0.f)
    {
        StartFade();
    }
}

void AGymDiscPawn::RestoreProgress()
{
    const UGymGameInstance* Game = GetGameInstance<UGymGameInstance>();
    const int32 Saved = Game ? Game->GetCheckpoint(GetWorld()) : 0;
    if (Saved <= 0) return;

    for (TActorIterator<AGymCheckpoint> It(GetWorld()); It; ++It)
    {
        if (It->CheckpointIndex == Saved)
        {
            ActivateCheckpoint(*It, true);
            PlaceAtCheckpoint();
            ProtectedUntil = GetWorld()->GetTimeSeconds() + ProtectionTime;
            return;
        }
    }
    UE_LOG(LogTemp, Warning, TEXT("Checkpoint %d no longer exists. Using the stage start."), Saved);
}

bool AGymDiscPawn::CheckLanding()
{
    const FVector Origin = GetActorLocation();
    if (FallDepth > 0 && Origin.Z < StageStart.GetLocation().Z - FallDepth)
    {
        RequestRespawn(true);
        return false;
    }
    if (bWallAttached || !GetWorld()->GetGameInstance()) return bWallAttached;

    // Check the centre underneath the disc after the Blueprint sweep. Brushing
    // the side, passing overhead, or crossing the underside must not save.
    const double Radius = BodyBox->GetScaledBoxExtent().Z;
    const FVector Foot = Origin - FVector::UpVector * Radius;
    FHitResult Floor;
    if (GetWorld()->LineTraceSingleByChannel(Floor, Foot + FVector::UpVector * 2.0,
        Foot - FVector::UpVector * 1.0, ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(Checkpoint), false, this))
        && Floor.ImpactNormal.Z > 0.95)
    {
        bRidingIce = Floor.GetActor() && Floor.GetActor()->ActorHasTag(TEXT("Surface.Ice"));
        bRidingBoost = Floor.GetActor() && Floor.GetActor()->ActorHasTag(TEXT("Surface.Boost"));
        if (AGymCheckpoint* Pad = Cast<AGymCheckpoint>(Floor.GetActor());
            Pad && Pad->CheckpointIndex > ActiveCheckpointIndex)
        {
            ActivateCheckpoint(Pad, false);
        }
        return true;
    }
    return false;
}

void AGymDiscPawn::ActivateCheckpoint(AGymCheckpoint* Pad, bool bRestore)
{
    if (ActiveCheckpoint.IsValid()) ActiveCheckpoint->SetActivated(false, false);
    ActiveCheckpoint = Pad;
    ActiveCheckpointIndex = Pad->CheckpointIndex;
    Pad->SetActivated(true, !bRestore);
    if (bRestore) return;

    UGymGameInstance* Game = GetGameInstance<UGymGameInstance>();
    if (!bEffectsTest && (!Game || !Game->SaveCheckpoint(GetWorld(), ActiveCheckpointIndex)))
    {
        UE_LOG(LogTemp, Warning, TEXT("Checkpoint saved in memory only"));
    }
    if (CheckpointSound) UGameplayStatics::PlaySound2D(this, CheckpointSound);
}

void AGymDiscPawn::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
    bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit)
{
    Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);
    if (IsValid(Other) && Other->ActorHasTag(HazardTag))
    {
        StartFailure(false, HitNormal);
    }
    else if (IsValid(Other) && !Other->ActorHasTag(TEXT("Surface.Sticky")) &&
        HitNormal.Dot(GetActorForwardVector()) < -0.65 && !bRespawning)
    {
        bWallHit = true;
    }
}

void AGymDiscPawn::FellOutOfWorld(const UDamageType& DamageType)
{
    // Below KillZ the physics scene may already have dropped the bodies.
    if (!bRespawning) StartFade();
}

void AGymDiscPawn::RequestRespawn(bool bFell)
{
    StartFailure(bFell, -GetActorForwardVector());
}

void AGymDiscPawn::StartFailure(bool bFell, const FVector& ImpactDirection)
{
    if (bRespawning || (!bFell && GetWorld()->GetTimeSeconds() < ProtectedUntil)) return;
    bRespawning = true;
    bRepositioned = false;
    bFallingOut = bFell;
    ImpactHeading = ImpactDirection.GetSafeNormal();
    ReactionTime = ReactionDuration;
    RideAudio->StopRide();
    RideFX->StopRide();
    RideAudio->PlayCrash(bFell);
    RideFX->PlayCrash(bFell);
}

void AGymDiscPawn::RestartGymStage()
{
    if (bRespawning && ReactionTime <= 0.f) return;
    bRestartStage = true;
    StartFade();
}

void AGymDiscPawn::StartFade()
{
    ReactionTime = 0.f;
    RideAudio->StopRide();
    RideFX->StopRide();
    bRespawning = true;
    bRepositioned = false;
    FadeElapsed = 0;
    if (RespawnSound) UGameplayStatics::PlaySound2D(this, RespawnSound);
    if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
    {
        Camera->StartCameraFade(0.f, 1.f, FadeTime, FLinearColor::Black, false, true);
    }
}

void AGymDiscPawn::PlaceAtCheckpoint(bool bStartIntro)
{
    ResetRide();
    FTransform Destination = TestStart.Get(StageStart);
    if (ActiveCheckpoint.IsValid() && BodyBox)
    {
        Destination = ActiveCheckpoint->GetRespawnTransform();
        Destination.AddToTranslation(FVector::UpVector * (BodyBox->GetScaledBoxExtent().Z + 0.2));
    }
    bWallAttached = false;
    WallNormal = FVector::UpVector;
    ExitHeading = Destination.GetRotation().GetForwardVector();
    ResetDiscMotion();
    SetActorLocationAndRotation(Destination.GetLocation(), Destination.GetRotation(), false, nullptr,
        ETeleportType::TeleportPhysics);
    SurfaceCamera.Reset();
    if (bStartIntro) StartIntro();
}

void AGymDiscPawn::UpdateRespawn(float DeltaSeconds)
{
    if (ReactionTime > 0.f)
    {
        if (!bRagdollActive) BeginRagdoll();
        ReactionTime -= DeltaSeconds;
        if (bFallingOut && bRagdollActive)
        {
            // Keep the released bar falling away from the simulated rider.
            const double Elapsed = ReactionDuration - ReactionTime;
            const double ZSpeed = -245.0 + GetWorld()->GetGravityZ() * (Elapsed - DeltaSeconds * 0.5);
            AddActorWorldOffset((GetActorForwardVector() * 175.0 + FVector::UpVector * ZSpeed) * DeltaSeconds);
            const double Phase = Elapsed * 23.;
            const FVector Toss = GetActorUpVector() * (FMath::Sin(Phase) * 1600. * DeltaSeconds);
            RiderVisual->AddImpulse(Toss, TEXT("lowerarm_l"), true);
            RiderVisual->AddImpulse(-Toss, TEXT("lowerarm_r"), true);
            RiderVisual->AddImpulse(-Toss, TEXT("calf_l"), true);
            RiderVisual->AddImpulse(Toss, TEXT("calf_r"), true);
        }
        if (ReactionTime <= 0.f) StartFade();
        return;
    }
    FadeElapsed += DeltaSeconds;
    if (!bRepositioned && FadeElapsed >= FadeTime)
    {
        const bool bReplayIntro = bStartsInBed && (bRestartStage || IntroPhase != EIntroPhase::Riding);
        if (bRestartStage)
        {
            if (ActiveCheckpoint.IsValid()) ActiveCheckpoint->SetActivated(false, false);
            ActiveCheckpoint.Reset();
            ActiveCheckpointIndex = 0;
            TestStart.Reset();
            UGymGameInstance* Game = GetGameInstance<UGymGameInstance>();
            if (!bEffectsTest && (!Game || !Game->SaveCheckpoint(GetWorld(), 0)))
            {
                UE_LOG(LogTemp, Warning, TEXT("Stage restart could not be saved to disk"));
            }
            bRestartStage = false;
        }
        bRepositioned = true;
        PlaceAtCheckpoint(bReplayIntro);
        if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0))
        {
            Camera->SetGameCameraCutThisFrame();
            Camera->StartCameraFade(1.f, 0.f, FadeTime, FLinearColor::Black, false);
        }
    }
    if (FadeElapsed >= 2.f * FadeTime)
    {
        ResetDiscMotion();
        ProtectedUntil = GetWorld()->GetTimeSeconds() + ProtectionTime;
        bRespawning = false;
    }
}
