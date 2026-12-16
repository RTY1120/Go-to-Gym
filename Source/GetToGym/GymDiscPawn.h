#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GymIntroCue.h"
#include "SurfaceCamera.h"
#include "GymDiscPawn.generated.h"

class UBoxComponent;
class USpringArmComponent;
class USkeletalMeshComponent;
class UPointLightComponent;
class UAnimationAsset;
class UAnimSequence;
class UBlendSpace;
class UInputAction;
class AGymCheckpoint;
class UGymRideAudio;
class UGymRideFX;

/** BP_DiscPawn supplies wheel input and ground physics. This class handles adhesive surfaces. */
UCLASS(Abstract, Blueprintable)
class GETTOGYM_API AGymDiscPawn : public APawn
{
    GENERATED_BODY()

public:
    AGymDiscPawn();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void FellOutOfWorld(const UDamageType& DamageType) override;
    virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp,
        bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

    UFUNCTION(BlueprintCallable, Category="Respawn")
    void RequestRespawn(bool bFell = false);
    void StartFailure(bool bFell, const FVector& ImpactDirection);

    UFUNCTION(BlueprintCallable, Category="Respawn")
    void RestartGymStage();

    /** BP_DiscPawn clears wheel inputs, speed, brake, ice, jump and boost here. */
    UFUNCTION(BlueprintImplementableEvent, Category="Respawn")
    void ResetDiscMotion();

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Respawn")
    int32 ActiveCheckpointIndex = 0;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Respawn")
    bool bRespawning = false;

    /** Safety net below the starting point for levels without a fall zone. Zero disables it. */
    UPROPERTY(EditAnywhere, Category="Respawn", meta=(ClampMin="0", Units="cm"))
    float FallDepth = 2000.f;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Traversal")
    bool bWallAttached = false;

    UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category="Traversal")
    FVector WallNormal = FVector::UpVector;

    UFUNCTION(BlueprintCallable, Category="Traversal")
    bool BeginStickySurface(const FHitResult& SurfaceHit);

    /** Return false at an open edge so the Blueprint resumes gravity in the same tick. */
    UFUNCTION(BlueprintCallable, Category="Traversal")
    bool AdvanceStickySurface(double TurnDegrees, double Distance);

private:
    UPROPERTY(Transient)
    TObjectPtr<USpringArmComponent> CameraArm;

    UPROPERTY(Transient)
    TObjectPtr<UBoxComponent> BodyBox;

    UPROPERTY(Transient)
    TObjectPtr<USkeletalMeshComponent> RiderVisual;

    UPROPERTY(VisibleAnywhere, Category="Ride")
    TObjectPtr<UGymRideAudio> RideAudio;
    UPROPERTY(VisibleAnywhere, Category="Ride")
    TObjectPtr<UGymRideFX> RideFX;

    // Distances are measured relative to the riding plane, including on ceilings.
    double RideSpeed = 0.0;
    double DownSpeed = 0.0;
    float AirTime = 0.f;
    float IdleTime = 0.f;
    float ImpactTime = 0.f;
    float ImpactStrength = 0.f;
    float BumpCooldown = 0.f;
    float LandingStrength = 0.f;
    float SpeedFOV = 0.f;
    float AirPose = 0.f;
    float BoostPose = 0.f;
    bool bRidingIce = false;
    bool bRidingBoost = false;
    bool bWallHit = false;
    void UpdateRide(float Seconds, double Speed, double UpSpeed, bool bSupported);
    void ResetRide();
    FVector GetRidePose() const;

    double RiderLift = 0.0;
    double LegLift = 0.0;
    double LegLiftRate = 0.0;
    double LegTurn = 0.0;
    float LandingTime = 0.f;
    TOptional<double> FindToeFloor() const;
    void UpdateRider(float DeltaSeconds, const FTransform& BeforeMove, bool bSupported);

    FSurfaceCamera SurfaceCamera;
    FVector ExitHeading = FVector::ForwardVector;
    bool TransferToFace(const FHitResult& Hit);
    bool FollowContact();
    void LeaveSurface();

    UPROPERTY()
    TObjectPtr<UInputAction> ResetAction;

    UPROPERTY(EditDefaultsOnly, Category="Respawn")
    TObjectPtr<USoundBase> CheckpointSound;

    UPROPERTY(EditDefaultsOnly, Category="Respawn")
    TObjectPtr<USoundBase> RespawnSound;

    TWeakObjectPtr<AGymCheckpoint> ActiveCheckpoint;
    FTransform StageStart;
    TOptional<FTransform> TestStart;
    bool bEffectsTest = false;
    bool bStartsInBed = false;
    void SelectStation(FKey Key);

    // The bar stays parked. Only Rider (and its attached eyes) moves until pickup.
    enum class EIntroPhase : uint8 { Riding, Waking, Walking, Buckling, Crawling, Aligning, TakingBar };
    EIntroPhase IntroPhase = EIntroPhase::Riding;
    FVector IntroOffset = FVector::ZeroVector;
    float MoveWeight = 0.f;
    float IntroDistance = 0.f; // Distance covered in the current movement phase, in cm.
    float CrawlTime = 0.f;
    float DiscoveryTime = -1.f;
    float GuidedDriveDistance = -1.f;
    float MouseHintFade = 0.f;
    UPROPERTY(Transient)
    TObjectPtr<UPointLightComponent> GripLights[2];
    bool bBedPlaced = false;
    FGymIntroCue IntroCue;
    UPROPERTY()
    TObjectPtr<UAnimSequence> WakeAnimation;
    UPROPERTY()
    TObjectPtr<UBlendSpace> WalkAnimation;
    UPROPERTY()
    TObjectPtr<UAnimSequence> BuckleAnimation;
    UPROPERTY()
    TObjectPtr<UBlendSpace> CrawlAnimation;
    UPROPERTY()
    TObjectPtr<UAnimSequence> TakeBarAnimation;
    UPROPERTY(Transient)
    TObjectPtr<UAnimationAsset> RideAnimation;
    void StartIntro();
    void UpdateStepPose(float DeltaSeconds, const FVector& Before, float Speed, float Yaw);
    void UpdateWalk(float DeltaSeconds, const FVector& Direction);
    void UpdateApproach(float DeltaSeconds);
    void UpdateMouseHint(const FTransform& BeforeMove, float DeltaSeconds);
    void SetBarLights(float Strength, bool bDriving = false);
    void UpdateIntro(float DeltaSeconds);
    void FrameIntro(FMinimalViewInfo& View) const;
    void EndIntro();

    static constexpr float ReactionDuration = 0.64f;
    float ReactionTime = 0.f;
    bool bFallingOut = false;
    bool bRagdollActive = false;
    FVector ImpactHeading = FVector::ZeroVector;
    void BeginRagdoll();
    void EndRagdoll();
    double ProtectedUntil = 0;
    float FadeElapsed = 0;
    bool bRepositioned = false;
    bool bRestartStage = false;
    void HandleReset();
    void StartFade();
    void UpdateRespawn(float DeltaSeconds);
    void PlaceAtCheckpoint(bool bStartIntro = false);
    /** Also returns contact for the rider, reusing the checkpoint floor trace. */
    bool CheckLanding();
    void ActivateCheckpoint(AGymCheckpoint* Pad, bool bRestore);
    void RestoreProgress();
};
