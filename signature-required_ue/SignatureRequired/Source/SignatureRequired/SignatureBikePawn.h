// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "SignatureBikeDynamics.h"
#include "SignatureBikePawn.generated.h"

class UCapsuleComponent;
class UCameraComponent;
class USceneComponent;
class USkeletalMeshComponent;
class UPoseableMeshComponent;
class UAnimSequence;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UAudioComponent;
class USoundWave;

/** One pooled dust puff (rendered as a camera-facing quad). */
struct FSignatureDustPuff
{
	FVector Pos = FVector::ZeroVector;
	FVector Vel = FVector::ZeroVector;
	float Age = 0.f;
	float Life = 0.f;
	float StartSize = 0.f;
	float EndSize = 0.f;
	float Angle = 0.f;
	float Spin = 0.f;
	bool bActive = false;
};

/**
 * Stage 1 feel-test pawn: bike (PoseableMeshComponents, procedural crank/pedal/wheel bones)
 * + rider (SkeletalMeshComponents, Ride_Idle / Ride_Pedal single-node animation).
 *
 * Keyboard: W pedal, S brake (standstill: back-pedal into reverse), A/D steer+lean,
 * Space / Shift / X / Middle Mouse skid (rear lock); double-tap Space = small hop;
 * Q low-speed pivot (with steer), C camera, R reset, T telemetry.
 */
UCLASS()
class SIGNATUREREQUIRED_API ASignatureBikePawn : public APawn
{
	GENERATED_BODY()

public:
	ASignatureBikePawn();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere, Category = "Bike")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, Category = "Bike")
	TObjectPtr<USceneComponent> VisualRoot;

	UPROPERTY(VisibleAnywhere, Category = "Bike")
	TObjectPtr<USceneComponent> RiderRoot;

	UPROPERTY(VisibleAnywhere, Category = "Bike")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY()
	TArray<TObjectPtr<UPoseableMeshComponent>> BikeComps;

	UPROPERTY()
	TArray<TObjectPtr<USkeletalMeshComponent>> RiderComps;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompCrankset;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompPedalL;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompPedalR;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompWheelF;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompWheelR;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompCog;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompFork;

	UPROPERTY()
	TObjectPtr<UPoseableMeshComponent> CompCockpit;

	UPROPERTY()
	TObjectPtr<UAnimSequence> PedalAnim;

	UPROPERTY()
	TObjectPtr<UAnimSequence> IdleAnim;

	// ============================================================ tuning

	/** Handling model: speed, steering, skid, lean. All values tunable live. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Tuning")
	FSignatureBikeTuning Tuning;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float BaseFov = 90.f;

	/** Fraction of the bike lean the camera rolls with. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamRollFraction = 0.35f;

	/** Chase-camera yaw lag while rolling (seconds of yaw rate). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamNormalLagTime = 0.04f;

	/** Chase-camera yaw lag while skidding: the camera trails so you SEE the bike swing into the slide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamSkidLagTime = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamLagResponse = 7.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovSpeedBoost = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovSkidBoost = 7.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovResponse = 5.f;

	/** Camera yaw lag while pivoting (seconds of yaw rate). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamPivotLagTime = 0.09f;

	/** Hard cap on the camera yaw lag (deg) so fast pivots do not spin the view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamLagMaxDeg = 26.f;

	/** FOV pop added on a drift exit, scaled by the size of the slingshot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovExitPop = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovPopResponse = 7.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakePivotEntry = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeDriftExit = 0.22f;

	// ---- start-of-game intro camera: front 3/4 hero view that blends into the chase view
	/** Play the front-facing intro camera when the pawn starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	bool bPlayIntroCamera = true;

	/** Seconds the front view holds before easing into the standard back view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontDuration = 3.0f;

	/** Seconds the blend from the front view to the chase view takes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontBlendTime = 0.75f;

	/** Pawn-local camera offsets for the front hero view (cm): ahead of the bike, to its right, up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontDistance = 235.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontSide = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontHeight = 88.f;

	/** Pawn-local height the front view looks at (rider chest). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontTargetHeight = 46.f;

	/** FOV of the front hero view. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float IntroFrontFov = 55.f;

	/** Sweep the chase camera against world geometry so walls do not clip through it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	bool bCameraCollision = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamCollisionRadius = 14.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamCollisionPadding = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamMinDistance = 55.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeSkidEntry = 0.3f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeCollisionScale = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeDecay = 1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeAmpDeg = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeAmpLoc = 2.f;

	/** Tyre radius used for wheel spin (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float WheelRadiusCm = 30.4f;

	/** Visual steering lock of fork + bars (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float SteerVisualDeg = 24.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float SkidSteerVisualMult = 1.25f;

	/** Subtle fork dive while braking (deg, negative = nose down). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float BrakePitchDeg = -2.5f;

	/** Subtle weight shift back under acceleration (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float AccelPitchDeg = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float SkidPitchDeg = -1.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float PitchResponse = 8.f;

	/** Extra visual yaw given to the bike while pivoting so the quick turn reads on screen. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float PivotVisualYawDeg = 22.f;

	/** Skid wobble: small yaw shake of the bike visual while fighting a slide (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float SkidWobbleYawDeg = 2.2f;

	/** Skid wobble: small roll shake of the bike visual while fighting a slide (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float SkidWobbleRollDeg = 1.2f;

	/** Skid wobble angular rate (rad/s at full speed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Visual")
	float SkidWobbleRate = 34.f;

	// ---- skid marks
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidMarkWidth = 7.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 SkidMarkMaxSegments = 500;

	/** Minimum tyre travel (cm) before a new mark segment is laid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidMarkMinStep = 8.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidMarkHeight = 0.8f;

	// ---- dust
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 DustPoolSize = 20;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustRate = 32.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustLifeMin = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustLifeMax = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustSizeStart = 18.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustSizeEnd = 115.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustOpacity = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	FLinearColor DustColor = FLinearColor(0.62f, 0.58f, 0.52f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustRise = 70.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float DustDrag = 2.6f;

	// ---- audio
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidVolume = 0.55f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float WindVolume = 0.30f;

	// ---- drift exit / pivot feedback
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 ExitDustCount = 5;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 PerfectDustCount = 10;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 PivotDustCount = 4;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	FLinearColor ExitDustColor = FLinearColor(0.90f, 0.86f, 0.78f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	FLinearColor PerfectDustColor = FLinearColor(1.0f, 0.86f, 0.55f, 1.f);

	/** Width of the skid mark laid by a pivot (fraction of SkidMarkWidth). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float PivotMarkWidthScale = 0.75f;

	/** Show the small DRIFT / PERFECT DRIFT / CHAIN popup on drift exits. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	bool bShowDriftPopups = true;

	// ---- hop (double-tap Space)
	/** Max time between two Space taps that counts as a double-tap (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float HopDoubleTapWindow = 0.32f;

	/** How long Space must be held before it starts skidding (keeps a hop tap from flashing a skid). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float SpaceSkidHoldDelay = 0.05f;

	/** Nose-up / nose-down pitch of the bike visual while rising / falling (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float AirPitchDeg = 7.f;

	/** Camera shake added on landing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float HopLandShake = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	int32 HopLandDustCount = 6;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float HopLandDustScale = 1.15f;

	/** Fraction of the hop height the chase camera rises with the bike; the rest is left as visible air under the wheels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float CamHopFollow = 0.35f;

	/** Response of the chase camera's vertical hop lag (1/s): higher = stiffer follow. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float CamHopLagResponse = 9.f;

	// ---- scoring
	/** Raw drift points per second = slip(deg) x speed factor x this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float DriftPointsPerSecond = 7.5f;

	/** Extra score fraction per chain link (chain x2 = +35%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ChainScoreBonus = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PerfectDriftBonus = 200.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float HopScore = 50.f;

	/** Extra hop points per second of air time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float HopAirTimeBonus = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanScore = 250.f;

	/** Seconds before a collected can reappears (0 = stays collected). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanRespawnSeconds = 10.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PickupRadius = 115.f;

	/** Speed multiplier when riding through a pothole without hopping over it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PotholeSpeedLoss = 0.78f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PotholeRadius = 95.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PotholeShake = 0.35f;

	// ---- skid mark look / lifecycle
	/** Marks fade out over this many seconds (material FadeRate = 1 / seconds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidMarkFadeSeconds = 16.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidMarkOpacity = 0.85f;

	/** Width of the front-tyre carve line (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CarveMarkWidth = 2.6f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 CarveMarkMaxSegments = 300;

	/** Rolling slip angle (deg) above which the front tyre starts laying a light carve line. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CarveSlipMinDeg = 11.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CarveMarkMinSpeed = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CarveMarkIntensity = 0.38f;

	// ---- speed lines overlay
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SpeedLinesOpacity = 0.9f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SpeedLineBurstDecay = 3.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	FLinearColor SpeedLinesColor = FLinearColor(0.86f, 0.93f, 1.0f, 1.f);

	// ---- extra audio
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidChirpVolume = 0.34f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float ChainVolume = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float ExitWhooshVolume = 0.36f;

	// ============================================================ state

	UPROPERTY(BlueprintReadOnly, Category = "Bike|State")
	FSignatureBikeState State;

	// ---- game state read by the HUD
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float Score = 0.f;

	/** Drift points accumulated in the current skid (banked on a clean exit, lost otherwise). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float PendingDriftPoints = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 ArizonaCansCollected = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 HopsLanded = 0;

	/** True while the start-of-game front camera (or its blend) is showing; the HUD stays hidden. */
	bool IsIntroActive() const { return bIntroActive || IntroBlend < 1.f; }

	/** Called by moving traffic when a car clips the bike: shoves the bike and breaks the line. */
	void OnTrafficHit(const FVector& HitDir, float CarSpeed);

	/** Queue a HUD popup (used by the traffic/police system). */
	void ShowPopup(const FString& Text, const FLinearColor& Color, float Scale = 1.f);

	// ---- live key states for the HUD keycap highlight (set every tick from the actual inputs)
	bool bKeyW = false;
	bool bKeyA = false;
	bool bKeyS = false;
	bool bKeyD = false;
	bool bKeySpace = false;

	// ============================================================ runtime-owned FX objects

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> SkidMarkComp;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SkidMarkMat;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SkidMarkMID;

	UPROPERTY()
	TObjectPtr<UInstancedStaticMeshComponent> CarveMarkComp;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> DustMat;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> SpeedLinesMat;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> SpeedLinesComp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> SpeedLinesMID;

	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> DustComps;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> DustMIDs;

	UPROPERTY()
	TObjectPtr<UAudioComponent> SkidAudio;

	UPROPERTY()
	TObjectPtr<UAudioComponent> WindAudio;

	UPROPERTY()
	TObjectPtr<USoundWave> SkidSound;

	UPROPERTY()
	TObjectPtr<USoundWave> WindSound;

	UPROPERTY()
	TObjectPtr<UAudioComponent> ChainAudio;

	UPROPERTY()
	TObjectPtr<USoundWave> SkidChirpSound;

	UPROPERTY()
	TObjectPtr<USoundWave> ChainWhirSound;

	UPROPERTY()
	TObjectPtr<USoundWave> ExitWhooshSound;

	// ============================================================ debug / test hooks

	/** Toggle on-screen telemetry (key T). */
	UPROPERTY(BlueprintReadWrite, Category = "Bike|Debug")
	bool bShowTelemetry = false;

	/** Drive the pawn from script instead of the keyboard (for automated tests). */
	UFUNCTION(BlueprintCallable, Category = "Bike|Debug")
	void SetScriptedInput(float InThrottle, float InSteer, bool bInBrake, bool bInSkid, bool bInPivot);

	UFUNCTION(BlueprintCallable, Category = "Bike|Debug")
	void ClearScriptedInput();

	/** Trigger a hop (also used by the double-tap Space input and the headless self-test). */
	UFUNCTION(BlueprintCallable, Category = "Bike|Debug")
	void DoHop();

private:
	// ---- setup / helpers
	void SetupAssets();
	void SetupEffects();
	void InitBikePose();
	void SnapToFloor();
	void UpdateVisuals(float Dt, bool bBrakeHeld, float Throttle);
	void UpdateBikePose(float Dt);
	void UpdateRiderAnim(float Dt);
	void UpdateCamera(float Dt);
	void UpdateSkidMarks(float Dt);
	void UpdateDust(float Dt);
	void UpdateAudio(float Dt);
	void UpdateTelemetry(float Dt);
	void ResetRide();
	void SpawnDustPuff(const FVector& At, const FVector& ExtraVel, float SizeScale, const FLinearColor& Color);
	void SpawnRearDustBurst(int32 Count, float SizeScale, const FLinearColor& Color, float ExtraVelScale);
	void PushHudPopup(const FString& Text, const FLinearColor& Color, float Scale = 1.f);
	void SetupGameplayActors();
	void UpdateGameplayPickups(float Dt);
	FVector GetContactPoint(float LocalX, FVector* OutNormal = nullptr) const;
	FVector GetRearContactPoint(FVector* OutNormal = nullptr) const;
	void LayMarkSegment(UInstancedStaticMeshComponent* Comp, int32& Count, int32& Write, int32 MaxSeg, bool& bHasPrev, FVector& PrevPos, const FVector& Cur, const FVector& Normal, float Width, float Intensity);
	void UpdateSpeedLines(float Dt);
	void PlayOneShot(USoundWave* Sound, float Volume, float Pitch);

	// ---- internal state
	bool bFirstPerson = false;
	bool bPrevCamKey = false;
	bool bPrevResetKey = false;
	bool bPrevTelemetryKey = false;
	bool bPedalPlaying = false;
	bool bIdlePlaying = false;
	int32 LastPedalDir = 0;

	// cached rest transforms (component space) for procedural bike bones
	bool bPoseInited = false;
	FTransform RestCrank;
	FTransform RestPedalL;
	FTransform RestPedalR;
	FTransform RestWheelF;
	FTransform RestWheelR;
	FTransform RestSteer;
	float CrankAngleDeg = 0.f;
	float FrontWheelAngleDeg = 0.f;
	float RearWheelAngleDeg = 0.f;

	/** Rear tyre contact X in pawn space (from the bike rig: negative = behind the origin). */
	float RearAxleLocalX = -46.f;

	/** Front tyre contact X in pawn space (from the bike rig: positive = ahead of the origin). */
	float FrontAxleLocalX = 44.f;

	// visuals
	float VisualYawOffsetSmoothed = 0.f;
	float PitchSmoothed = 0.f;
	float WobbleTime = 0.f;

	// hop
	bool bInAir = false;
	float HopOffset = 0.f;
	float VerticalVel = 0.f;
	bool bPrevSpaceKey = false;
	bool bHopConsumeSpace = false;
	float SpaceTapTimer = 10.f;
	float SpaceHoldTime = 0.f;
	float CamHopHold = 0.f;
	bool bHopScored = false;
	float HopAirTime = 0.f;
	FVector SpawnLocation = FVector::ZeroVector;
	float SpawnYaw = 0.f;
	float TrafficHitCooldown = 0.f;

	// gameplay actors placed in the map (found by tag)
	UPROPERTY()
	TArray<TObjectPtr<AActor>> CanPickups;
	TArray<float> CanRespawnTimers;
	UPROPERTY()
	TArray<TObjectPtr<AActor>> Potholes;
	TArray<float> PotholeCooldowns;

	// intro camera state
	bool bIntroActive = false;
	float IntroTime = 0.f;
	float IntroFrontPoseT = 0.f;
	float IntroBlend = 1.f;

	// camera
	float CamYawLag = 0.f;
	float CamRollRight = 0.f;
	float CamFov = 90.f;
	float FovPop = 0.f;
	float ShakeTrauma = 0.f;
	float ShakeTime = 0.f;

	// audio
	float CurSkidVol = 0.f;
	float CurWindVol = 0.f;
	float CurChainVol = 0.f;

	// speed lines overlay
	float SpeedLineBurst = 0.f;
	float CurSpeedLineIntensity = 0.f;

	// skid marks
	bool bSkidMarkHasPrev = false;
	FVector SkidMarkPrev = FVector::ZeroVector;
	int32 SkidMarkCount = 0;
	int32 SkidMarkWrite = 0;
	bool bCarveMarkHasPrev = false;
	FVector CarveMarkPrev = FVector::ZeroVector;
	int32 CarveMarkCount = 0;
	int32 CarveMarkWrite = 0;
	bool bFXReady = false;

	// dust
	TArray<FSignatureDustPuff> DustPuffs;
	float DustSpawnAccum = 0.f;

	// misc
	bool bWasSkidding = false;
	bool bWasPivoting = false;
	bool bUseScriptedInput = false;

	// headless smoke test (enabled with -BikeSelfTest on the command line)
	bool bSelfTest = false;
	int32 SelfTestPhase = -1;
	float SelfTestTime = 0.f;
	float SelfTestLogAccum = 0.f;
	float SelfTestMaxYawRate = 0.f;
	float SelfTestMaxSlip = 0.f;
	float SelfTestMaxLean = 0.f;
	float SelfTestMaxHop = 0.f;
	void RunSelfTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	float ScriptedThrottle = 0.f;
	float ScriptedSteer = 0.f;
	bool bScriptedBrake = false;
	bool bScriptedSkid = false;
	bool bScriptedPivot = false;
};
