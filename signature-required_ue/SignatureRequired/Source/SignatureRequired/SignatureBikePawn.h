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
class UStaticMesh;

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

/** Runtime state of one loose prop (Arizona can or construction cone): home pose + lightweight ballistic flight/tumble. */
struct FSignatureLoosePropRuntime
{
	FVector HomeLoc = FVector::ZeroVector;
	FRotator HomeRot = FRotator::ZeroRotator;
	/** World-space body centre and orientation while flying / rolling. */
	FVector Center = FVector::ZeroVector;
	FQuat Orientation = FQuat::Identity;
	/** Actor origin -> body centre in actor local space (base-origin props like cones need a vertical offset). */
	FVector CenterLocalOffset = FVector::ZeroVector;
	/** Local half extents around the body centre (x/y radii, z half-height), used for support and resting height. */
	FVector HalfExtents = FVector(12.f, 12.f, 21.3f);
	/** Sphere radius used for wall / prop collisions. */
	float WallRadius = 11.f;
	FVector Velocity = FVector::ZeroVector;
	FVector SpinAxis = FVector::UpVector;
	float SpinRateDeg = 0.f;
	/** Floor height under the home actor (cm). */
	float HomeFloorZ = 0.f;
	float Age = 0.f;
	float ChainCooldown = 0.f;
	bool bLoose = false;
	bool bResting = false;
	bool bScored = false;
	bool bIsCone = false;
};

/** One scheduled one-shot (used for the Priority Delivery chime arpeggio). */
struct FSignaturePendingChime
{
	float Delay = 0.f;
	float Pitch = 1.f;
	float Volume = 1.f;
};

/** Loop kinds: street lane ring, construction-deck ring, kicker air ring. */
enum class ESignatureLoopKind : uint8
{
	Street = 0,
	Ramp = 1,
	Air = 2,
};

/** Runtime visuals attached to one map ring: additive halo card + thin torus hoop, each with a MID. */
USTRUCT()
struct FSignatureRingVisual
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HaloMID;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CoreMID;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> CoreComp;

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> HaloCardComp;

	/** Relative scale of the torus that cancels the plane card's scale/non-uniform actor scale. */
	FVector CoreBaseScale = FVector::OneVector;
	float Phase = 0.f;
	float Seed = 0.f;
	bool bWasActive = false;
	bool bInitialized = false;
};

/** One pooled ring-break wavefront (cosmetic only; spawned when a loop is collected). */
USTRUCT()
struct FSignatureHaloBurst
{
	GENERATED_BODY()

	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> Comp;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MID;

	FVector Origin = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FQuat Rotation = FQuat::Identity;
	float Age = 0.f;
	float Life = 0.f;
	float StartScale = 1.f;
	float EndScale = 1.f;
	bool bActive = false;
};

/** Why the current run ended (drives the game-over overlay text). */
UENUM(BlueprintType)
enum class ESignatureGameOverReason : uint8
{
	None,
	Busted,
	Wrecked,
	/** Frontal collision with any vehicle while riding into it: instant game over. */
	HeadOn
};

/**
 * Stage 1 feel-test pawn: bike (PoseableMeshComponents, procedural crank/pedal/wheel bones)
 * + rider (SkeletalMeshComponents, Ride_Idle / Ride_Pedal single-node animation).
 *
 * Keyboard: W pedal, S brake (standstill: back-pedal into reverse), A/D steer+lean,
 * Space / Shift / X / Middle Mouse skid (rear lock); double-tap Space = small hop;
 * R reset, T telemetry. (Q pivot and C camera toggle are unbound.)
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
	float CamRollFraction = 0.14f;

	/** Hard cap on camera roll (deg) so the horizon never tips far. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamRollMaxDeg = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamRollResponse = 6.f;

	/** Chase-camera boom length behind the bike (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamDistance = 340.f;

	/** Chase-camera height above the bike origin (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamHeight = 140.f;

	/** Collision probe pivot height above the bike origin (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamPivotHeight = 70.f;

	/** Height the chase camera aims at above the bike origin (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamLookAtHeight = 55.f;

	/** World-yaw spring response for the chase camera (1/s). Lower = the view trails more. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamYawResponse = 7.f;

	/** Camera yaw follow response while skidding (1/s). Lower = more visible swing into the slide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamYawResponseSkid = 4.f;

	/** Camera yaw follow response while pivoting (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamYawResponsePivot = 12.f;

	/** Max degrees the camera may trail the heading while rolling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamNormalMaxLagDeg = 14.f;

	/** Hard cap on camera yaw lag while skidding/pivoting (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamLagMaxDeg = 26.f;

	/** Fraction of camera yaw lag applied in first person. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamFirstPersonLagFraction = 0.5f;

	/** Spring-arm response when something blocks the camera (1/s): pull in fast... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamBoomInResponse = 30.f;

	/** ...and ease back out slowly (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamBoomOutResponse = 3.5f;

	/** Camera height smoothing response for curbs/steps and airborne arcs (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float CamGroundResponse = 10.f;

	// ---- look back (hold Q): swing the chase camera ahead of the bike and aim back down the road
	/** How quickly the look-back swing enters (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera|LookBack")
	float LookBackEnterResponse = 16.f;

	/** How quickly the camera returns to the forward chase view on release (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera|LookBack")
	float LookBackExitResponse = 11.f;

	/** Extra camera height in the full look-back pose (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera|LookBack")
	float LookBackHeightOffset = 42.f;

	/** Shoulder offset in the full look-back pose; keeps the rider off the centre of the rear view (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera|LookBack")
	float LookBackSideOffset = 36.f;

	/** How far past the rider the look-back aim point shifts down the road behind (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera|LookBack")
	float LookBackAimDistance = 190.f;

	/** Extra FOV in the full look-back pose (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera|LookBack")
	float LookBackFovBoost = 5.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovSpeedBoost = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovSkidBoost = 1.4f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovResponse = 2.5f;

	/** FOV pop added on a drift exit, scaled by the size of the slingshot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovExitPop = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float FovPopResponse = 4.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakePivotEntry = 0.14f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeDriftExit = 0.16f;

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
	float ShakeSkidEntry = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Camera")
	float ShakeCollisionScale = 0.5f;

	// ---- collision / curb traversal
	/** Tallest lip the bike can lift onto with a proper lift-move-settle step. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float MaxStepHeight = 24.f;

	/** Largest upward change followed by the ground sweep (ramps/slopes; steps use the step probe). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float GroundFollowRise = 6.f;

	/** How far the ground sweep looks down to stay glued to descending ramps/curbs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float GroundFollowDrop = 36.f;

	/** Normal impact speed below this is a graze (slide, almost no feedback). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float WallGrazeSpeed = 90.f;

	/** Normal impact speed at or above this is a hard hit (shake, thump, crash popup, manoeuvre cancel). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float WallHardHitSpeed = 330.f;

	/** Extra speed lost along the wall, scaled by how square the hit is. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float WallImpactFriction = 0.10f;

	/** Speed retained when climbing a curb / ramp lip. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Collision")
	float CurbSpeedScrub = 0.97f;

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

	// ---- audio (bed levels sit under the music master at 0.40; see SignatureGameMode.cpp)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidVolume = 0.50f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float WindVolume = 0.40f;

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

	/** Upward speed a ramp/kicker lip can impart when the surface drops away (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float RampLaunchMaxUpSpeed = 560.f;

	/** Fraction of the slope's upward momentum added to a hop (0 = pure vertical hop, 1 = full slope carry). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float RampJumpMomentumScale = 0.75f;

	/** Terminal fall speed (cm/s) so long drops stay stable. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float AirMaxFallSpeed = 2600.f;

	/** Minimum downward impact speed that counts as an airborne landing (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Hop")
	float AirLandingMinSpeed = 45.f;

	// ---- health / vehicle consequences
	/** Full health at the start of a fresh run. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float MaxHealth = 100.f;

	/** Damage from the lightest contact (slow side scrape) before vehicle mass scaling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleMinDamage = 6.f;

	/** Damage from a full-speed head-on impact before vehicle mass scaling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleMaxDamage = 45.f;

	/** Relative closing speed (cm/s) where damage starts scaling up from MinDamage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleDamageMinSpeed = 180.f;

	/** Relative closing speed (cm/s) where damage reaches MaxDamage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleDamageMaxSpeed = 2200.f;

	/** Health fraction below which the HUD pulses red and a LOW HEALTH popup fires once. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float LowHealthFraction = 0.30f;

	/** Seconds after a damage hit before another vehicle hit can reduce health. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleHitInvulnSeconds = 0.55f;

	/**
	 * Head-on rule (instant game over, any vehicle): the bike must be travelling INTO the vehicle's
	 * nose at least this fast (cm/s, opposite the vehicle's forward axis). Rear-ends, side swipes,
	 * T-bones and slow bumps never qualify.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float HeadOnMinBikeSpeed = 250.f;

	/** ...and the frontal closing speed (vehicle speed + bike opposing speed) must reach this (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float HeadOnMinClosingSpeed = 900.f;

	/** Bounciness of the bike off a vehicle along the contact normal (0 = stick, 1 = full bounce). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleKnockbackRestitution = 0.5f;

	/** Hard cap on the horizontal speed the bike can be thrown at by a vehicle impact (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleKnockbackMaxSpeed = 1550.f;

	/** Minimum / maximum upward pop (cm/s) so the impact visibly lifts the bike. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleKnockbackUpMin = 180.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleKnockbackUpMax = 360.f;

	/** Seconds the bike is stunned (no pedal/steer/skid) after a vehicle impact. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Health")
	float VehicleStunSeconds = 0.34f;

	// ---- police pursuit consequences: draining BUSTED meter + Adrenaline Rush
	/** BUSTED meter added by one cop front-grill clip (0.4 = three quick clips fill it from empty). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float BustedClipFill = 0.4f;

	/** Health damage a chasing cruiser's front-grill ram deals at low closing speed (cm/s => threshold). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float CopRamMinDamage = 10.f;

	/** Health damage a chasing cruiser's front-grill ram deals at maximum closing speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float CopRamMaxDamage = 30.f;

	/** BUSTED meter added per second while overlapping the chasing cruiser's box. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float BustedContactFillPerSecond = 0.45f;

	/** Seconds clear of the chasing cruiser before the BUSTED meter starts draining. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float BustedClearDelay = 1.0f;

	/** BUSTED meter drained per second once clear of the cruiser. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float BustedDrainPerSecond = 0.2f;

	/** Adrenaline meter full value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float AdrenalineMax = 100.f;

	/** Seconds an Adrenaline Rush lasts after the meter fills. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float AdrenalineRushDuration = 6.f;

	/** Adrenaline lost per second once no chase is active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float AdrenalineDecayPerSecond = 4.f;

	/** Bonus score per pursuit pressure level (1..3) when the rider breaks away. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Police")
	float PursuitEscapeBaseScore = 500.f;

	// ---- scoring: one combo multiplier applies to every scoring action
	/** Raw drift points per second = slip(deg) x speed factor x this. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float DriftPointsPerSecond = 7.5f;

	/** Flat bonus added to a clean PERFECT drift before the combo multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PerfectDriftBonus = 200.f;

	/** Multiplier gained per combo step (0.5 = every scoring trick adds +0.5x). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ComboStep = 0.5f;

	/** Hard cap on the combo multiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ComboMaxMult = 5.f;

	/** Seconds without a scoring action before the combo resets to x1.0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ComboWindow = 6.f;

	// ---- loops (golden rings in the lanes + on construction ramps / kicker air paths; finite per run)
	/** Base points for a street loop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopStreetScore = 250.f;

	/** Base points for a construction-deck ramp loop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopRampScore = 400.f;

	/** Base points for a kicker air loop (must be airborne). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopAirScore = 500.f;

	/** Extra base-score fraction when a loop is taken while drifting (slip >= HaloMinSlipDeg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopDriftBonus = 0.5f;

	/** Extra base-score fraction when the drift through the loop is PERFECT. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopPerfectBonus = 0.5f;

	/** Minimum slide angle (deg) for a loop pass to count as a drift loop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float HaloMinSlipDeg = 18.f;

	/** Trigger radius as a fraction of the ring's half-size (from the map actor scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float HaloTriggerRadiusFraction = 0.88f;

	/** Boost strength multiplier for deck loops / kicker air loops (street = 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopRampBoostScale = 1.25f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopAirBoostScale = 1.45f;

	/** Flat bonus banked on the third link of a chain (not multiplied by combo/Overdrive). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LinkCompleteBonus = 300.f;

	/** Number of dust puffs on a halo collect. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	int32 HaloDustCount = 8;

	/** Distance ahead (cm) where a ring starts to wake toward the rider. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float HaloWakeDistance = 3400.f;

	/** Seconds-to-ring at which the commit snap tightens the primed hoop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float HaloCommitSeconds = 0.42f;

	/** How far ahead (cm) rings show the primed three-arc motif while one more link completes the chain. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float HaloPrimedDistance = 11000.f;

	// ---- loop streak + Priority Delivery (3 loops in a row = timed score/speed reward)
	/** Consecutive loops needed to trigger Priority Delivery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	int32 LoopStreakGoal = 3;

	/**
	 * Seconds allowed between consecutive loops before the streak drops. Rings on the quincunx
	 * lanes sit ~72 m apart (about 4 s at boosted speed), so 6 s keeps a three-in-a-row chain
	 * achievable at pace while still dropping if the rider slows, crashes or misses the lane.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float LoopStreakWindow = 6.f;

	/** Seconds of Priority Delivery granted when the streak hits 3 / 6 / 9 ... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityDuration = 10.f;

	/** Extra seconds added for every loop collected while Priority Delivery is already live. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityLoopExtend = 2.5f;

	/** Extra seconds added when a new 3-loop milestone is hit during an active Priority Delivery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityMilestoneExtend = 5.f;

	/** Cap on stacked Priority time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityMaxDuration = 20.f;

	/** Combo multiplier floor while Priority Delivery is active (x2.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityComboFloor = 2.f;

	/** Score multiplier applied to every action while Priority Delivery is active (x2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityScoreMult = 2.f;

	/** Extra boost multiplier on loops collected during Priority Delivery. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PriorityBoostScale = 1.35f;

	// ---- Overdrive (internally the Priority state + Wheelie Rush pose share ONE timer)
	/** Retained for tuning compatibility; Overdrive's duration is PriorityDuration and every link extends it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float WheelieRushDuration = 5.0f;

	/** Speed ceiling multiplier while Overdrive is live (1.30 = +30%). Stacks with the halo cap. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float WheelieRushSpeedFactor = 1.30f;

	/** Extra ramped push (cm/s) on the milestone ring so the bike snaps up to the Overdrive ceiling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float WheelieRushKick = 420.f;

	/** Front-wheel lift (deg) held while Overdrive is live. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float WheeliePitchDeg = 16.f;

	/** Subtle side-to-side wobble (deg) while holding the wheelie. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float WheelieWobbleDeg = 1.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float WheelieWobbleRate = 5.2f;

	/** Number of 3-link chains completed this run (each banks LinkCompleteBonus and starts/extends Overdrive). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 LinkChainsCompleted = 0;

	/** Rings collected this run count toward the round goal; reaching it wins the run. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 HalosCollected = 0;

	/** Total gold rings placed in the map (street + ramp + air, 107 in Lvl_City). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 HalosTotal = 0;

	/** Rings required to win the round. Any ring counts (street, ramp or kicker air); capped to HalosTotal. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Goal")
	int32 RingsRequired = 80;

	/** Total trick rings in the map (ramp + kicker air), shown as a manifest bonus line. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 TrickRingsTotal = 0;

	/** Seconds of active riding this run (pauses and end screens freeze it; R-unstick keeps it). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float RunTime = 0.f;

	/** True once the ring goal is met: inputs lock, hazards/pursuit go inert, win screen shows. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	bool bWon = false;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 RampLoopsCollected = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 AirLoopsCollected = 0;

	/** Hop landing base score (air time adds HopAirTimeBonus per second; ramp launches add RampAirBonus). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float HopScore = 50.f;

	/** Extra hop points per second of air time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float HopAirTimeBonus = 80.f;

	/** Extra base points for air launched off a ramp/kicker slope (vs a flat hop / deck drop). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float RampAirBonus = 150.f;

	/** Upward slope speed (cm/s) needed for a launch to count as ramp air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float RampAirMinSlopeSpeed = 80.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanScore = 250.f;

	/** Seconds before a collected can reappears (0 = stays collected). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanRespawnSeconds = 10.f;

	/** Bike-body contact radius for nudging a can without skidding (no score). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PickupRadius = 95.f;

	// ---- Arizona can drift-strike (rear wheel during a skid)
	/** Rear-wheel contact radius: the can has to be caught by the back tyre while sliding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanRearHitRadius = 68.f;

	/** Can score multiplier at an edge/light tap and at a dead-centre direct hit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanMinScoreFraction = 0.28f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanMaxScoreMult = 1.65f;

	/** Hit-quality thresholds for the feed label: TAP below, DIRECT above, HIT between. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanTapPowerThreshold = 0.32f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanDirectPowerThreshold = 0.68f;

	/** Horizontal launch speed range from a tap to a full-power direct skid hit (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanMinLaunchSpeed = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanMaxLaunchSpeed = 1750.f;

	/** Upward launch speed range (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanMinLaunchUp = 155.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanMaxLaunchUp = 620.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanGravity = 1400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanBounceRestitution = 0.42f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float CanGroundFriction = 430.f;

	// ---- construction cones: same loose-prop motor, lighter and more explosive than cans
	/** Seconds before a knocked cone returns to its home pose (0 = stays where it lands). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeRespawnSeconds = 10.f;

	/** Rear-wheel swept contact radius for skid strikes on cones (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeRearHitRadius = 78.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeMinLaunchSpeed = 340.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeMaxLaunchSpeed = 1950.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeMinLaunchUp = 175.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeMaxLaunchUp = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeMinSpinDeg = 520.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeMaxSpinDeg = 1400.f;

	/** Gentle rolling-contact nudge (no skid) for cones, cm/s. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float ConeNudgeSpeed = 230.f;

	/** Fraction of a moving prop's closing speed handed to a neighbouring prop. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PropChainTransfer = 0.58f;

	/** Minimum closing speed between two props before a chain hit launches the other (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Score")
	float PropChainMinSpeed = 95.f;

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
	float CarveSlipMinDeg = 9.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CarveMarkMinSpeed = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CarveMarkIntensity = 0.38f;

	// ---- speed lines overlay
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SpeedLinesOpacity = 0.38f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SpeedLineBurstDecay = 5.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	FLinearColor SpeedLinesColor = FLinearColor(0.86f, 0.93f, 1.0f, 1.f);

	// ---- extra audio
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SkidChirpVolume = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float ChainVolume = 0.19f;

	/** Peak volume of the one-shot chase-start siren cue. 0.306 = 15% below the previous 0.36. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SirenVolume = 0.306f;

	/** Chase-start siren cue: seconds at full level before the fade begins. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SirenHoldSeconds = 1.4f;

	/** Chase-start siren cue: seconds to fade to silence after the hold (total cue = hold + fade); then silent until the next chase starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float SirenFadeSeconds = 2.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float ExitWhooshVolume = 0.34f;

	/** Aluminium can strike base volume (tap -> direct scales up from ~0.35 to 1.0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float CanClankVolume = 0.46f;

	/** Curb step / pothole / hop-landing thump base volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float TireThumpVolume = 0.34f;

	/** Hard wall-hit / traffic-clip impact base volume. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float ImpactVolume = 0.62f;

	/** Halo reward chime base volume (also used quietly on perfect/chained exits). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|FX")
	float HaloChimeVolume = 0.42f;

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

	// ---- health / vehicle hits (read by HUD + tests)
	/** Remaining health this run; 0 ends the run with GAME OVER (Wrecked). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Health")
	float Health = 100.f;

	/** Damage taken by the most recent vehicle hit. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Health")
	float LastDamageTaken = 0.f;

	/** Remaining grace time after a vehicle hit (prevents frame-by-frame health drain). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Health")
	float HealthInvulnLeft = 0.f;

	/** Current combo steps (0 = x1.0; each step adds ComboStep). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 ComboSteps = 0;

	/** Seconds left before the combo resets to x1.0 (frozen at ComboWindow while Priority is active). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float ComboTimeLeft = 0.f;

	/** Consecutive loops collected inside LoopStreakWindow. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 LoopStreak = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float LoopStreakTimeLeft = 0.f;

	/** True while Priority Delivery is active: combo floor x2.0, +8% speed ceiling, stronger loop boosts. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	bool bPriorityActive = false;

	/** Seconds left on the Overdrive speed boost + wheelie pose (kept in lockstep with PriorityTimeLeft). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float WheelieRushTimeLeft = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float PriorityTimeLeft = 0.f;

	/** Highest combo multiplier reached this run (shown on the game-over card). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	float BestComboMult = 1.f;

	/** "Thread the gap" reward: score banked for weaving between two passing vehicles. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Bike|Traffic")
	float TrafficWeaveScore = 350.f;

	/** Successful weaves between two passing vehicles this run. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Score")
	int32 TrafficWeaves = 0;

	/** Current combo multiplier alone (1.0 .. ComboMaxMult; min PriorityComboFloor in Priority). */
	float GetComboMultiplier() const;

	/** Total score multiplier applied to every action: combo multiplier x Priority Delivery bonus. */
	float GetScoreMultiplier() const;

	/** True while the 3-loop Priority Delivery reward is active. */
	bool IsPriorityActive() const { return bPriorityActive; }

	/** True while the start-of-game front camera (or its blend) is showing; the HUD stays hidden. */
	bool IsIntroActive() const { return bIntroActive || IntroBlend < 1.f; }

	/**
	 * Called by moving traffic when a car clips the bike: knocks the bike clear of the vehicle,
	 * applies health damage (head-on/high closing speed hurts more, heavier vehicles hurt more)
	 * and breaks the line. CarPos2D + half extents let the pawn push itself out of the car box.
	 */
	void OnTrafficHit(const FVector& HitDir, float CarSpeed, const FVector& CarPos2D = FVector::ZeroVector,
		float VehicleHalfWidth = 0.f, float VehicleHalfLength = 0.f, float VehicleMassScale = 1.f);

	/**
	 * Called by traffic when the rider threads the centre gap between two oncoming/passing vehicles.
	 * Banks a combo-boosted score bonus and fires a strong short speed surge (+16% ceiling, 2.6 s).
	 */
	void OnTrafficWeave(float CorridorCm);

	// ---- police pursuit / game-over state
	/** Times the cop car's front grill has clipped the rider this run (stat; the BUSTED meter decides game over). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	int32 CopGrillHits = 0;

	/** Draining BUSTED meter 0..1: grill clips and sustained overlap fill it, and it drains once clear. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float BustedMeter = 0.f;

	/** Seconds since the rider was last touching the chasing cruiser's box. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float BustedClearTime = 0.f;

	/** True after the BUSTED meter fills or when health reaches 0: controls lock until R restarts the ride. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	bool bGameOver = false;

	/** Busted = BUSTED meter filled by the police cruiser; Wrecked = health depleted by vehicle impacts. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	ESignatureGameOverReason GameOverReason = ESignatureGameOverReason::None;

	/** Set every tick by the traffic director so the HUD can show the active pursuit. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	bool bCopChaseActive = false;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float CopChaseDistance = 0.f;

	/** True for the beat between spotting the rider and the chase launching. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	bool bCopSpotted = false;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float CopSpotDistance = 0.f;

	/** Escape progress 0..1 while chased: fills when out of sight/far, drains when the cruiser sees you. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float CopEvadeProgress = 0.f;

	/** True while the EVADE bar is filling (hidden / far / off-road). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	bool bCopEvading = false;

	/** Adrenaline 0..AdrenalineMax: fills while chased (closeness, near misses, off-road); full starts RUSH. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float Adrenaline = 0.f;

	/** True while the Adrenaline Rush power-up is active (+10% speed ceiling, x2 score). */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	bool bAdrenalineRush = false;

	/** Seconds remaining on the active Adrenaline Rush. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	float AdrenalineRushTimeLeft = 0.f;

	/** Incremented by ResetRide so traffic knows to drop the pursuit and re-arm detection. */
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Police")
	int32 RideSerial = 0;

	bool IsGameOver() const { return bGameOver; }
	bool IsWrecked() const { return GameOverReason == ESignatureGameOverReason::Wrecked; }
	bool IsWon() const { return bWon; }
	bool IsRunOver() const { return bWon || bGameOver; }

	/** Rings needed to win: RingsRequired, capped to the rings actually present (0 on ringless test maps). */
	int32 GetRingsGoal() const { return HalosTotal > 0 ? FMath::Clamp(RingsRequired, 1, HalosTotal) : 0; }
	/** Rings still needed to win. */
	int32 GetRingsRemaining() const { return FMath::Max(0, GetRingsGoal() - HalosCollected); }
	int32 GetTrickRingsCollected() const { return RampLoopsCollected + AirLoopsCollected; }

	/** Fresh run from any state (used by R on end screens and by the pause menu's Restart Run). */
	void RestartRun();

	/** Put the rider back at the spawn point without resetting score, rings or health (pause-menu UNSTICK). */
	void UnstickRide();

	/** Register one front-grill clip from the chasing cruiser: shoves the bike and adds to the BUSTED meter. */
	void OnCopGrillClip(const FVector& HitDir, float CarSpeed, const FVector& CarPos2D = FVector::ZeroVector,
		float VehicleHalfWidth = 0.f, float VehicleHalfLength = 0.f);

	/** Per-tick BUSTED meter update: fills while touching the chaser, drains after a clear beat. */
	void UpdateCopBusted(float Dt, bool bInContact);

	/** Add adrenaline (ignored during an active rush); reaching full starts Adrenaline Rush. */
	void AddAdrenaline(float Amount);

	/** Break-away reward: flat score scaled by pressure level (1..3) + popup + adrenaline. */
	void OnPoliceEscapeReward(int32 PressureLevel);

	// ---- collision telemetry (read by HUD/tests; updated by the kinematic bike motor)
	UPROPERTY(BlueprintReadOnly, Category = "Bike|Debug")
	int32 WallHitCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Debug")
	int32 CurbStepCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Bike|Debug")
	float LastWallImpactSpeed = 0.f;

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
	TObjectPtr<UAudioComponent> SirenAudio;

	UPROPERTY()
	TObjectPtr<USoundWave> SirenSound;

	UPROPERTY()
	TObjectPtr<USoundWave> SkidChirpSound;

	UPROPERTY()
	TObjectPtr<USoundWave> ChainWhirSound;

	UPROPERTY()
	TObjectPtr<USoundWave> ExitWhooshSound;

	UPROPERTY()
	TObjectPtr<USoundWave> CanClankSound;

	UPROPERTY()
	TObjectPtr<USoundWave> TireThumpSound;

	UPROPERTY()
	TObjectPtr<USoundWave> ImpactThudSound;

	UPROPERTY()
	TObjectPtr<USoundWave> HaloChimeSound;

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
	/** Keeps the steered front wheel from dipping through the ground under lean/pitch/skid steer. */
	float ComputeFrontWheelLift(const FQuat& VisualQuat) const;
	void UpdateRiderAnim(float Dt);
	void UpdateCamera(float Dt);
	void UpdateSkidMarks(float Dt);
	void UpdateDust(float Dt);
	void UpdateAudio(float Dt);
	void UpdateTelemetry(float Dt);
	void ResetRide();
	void ResetRideInternal(bool bForceFresh);
	void SpawnDustPuff(const FVector& At, const FVector& ExtraVel, float SizeScale, const FLinearColor& Color);
	void SpawnRearDustBurst(int32 Count, float SizeScale, const FLinearColor& Color, float ExtraVelScale);
	void PushHudPopup(const FString& Text, const FLinearColor& Color, float Scale = 1.f, float Duration = 1.4f);
	void SetupGameplayActors();
	void UpdateGameplayPickups(float Dt);
	/** Tick combo / loop-streak / Priority timers, pending chime arpeggio and Priority trail dust. */
	void UpdateScoring(float Dt);
	/** Tick the Adrenaline Rush timer and apply its ceiling factor to the handling state. */
	void UpdateAdrenalineRush(float Dt);
	/** Bank BasePoints x current combo multiplier, refresh the combo timer and add combo steps. Returns the rounded score banked. */
	float AwardPoints(float BasePoints, int32 ComboStepsToAdd);
	/** Drop the combo, loop streak and Priority Delivery (crash, pothole, traffic clip, reset). */
	void BreakStreak();
	/** Start or extend Priority Delivery when the 3-loop streak milestone is reached. */
	void EnterPriority();
	void QueueChime(float Delay, float Pitch, float Volume);
	/** Restore every loop pickup and clear the run's score/combo/health counters (fresh run after Game Over). */
	void ResetRunState();
	/**
	 * Narrow head-on test: frontal contact with the vehicle's nose (bike centre ahead of the vehicle
	 * centre and inside the front-face width), the bike actually travelling opposite the vehicle's
	 * forward axis (>= HeadOnMinBikeSpeed) and closing speed >= HeadOnMinClosingSpeed.
	 */
	bool IsHeadOnCollision(const FVector& CarForward, float CarSpeed, const FVector& CarPos2D,
		float HalfWidth, float HalfLength) const;
	/** Shared vehicle impact: depenetrate, knock back, damage health, break streak, feedback. */
	void ApplyVehicleImpact(const FVector& CarForward, float CarSpeed, const FVector& CarPos2D,
		float HalfWidth, float HalfLength, float MassScale, bool bPoliceClip, bool bHeadOnFatal = false);
	/** End the run (Busted / Wrecked / HeadOn) with one shared lock + overlay + log path. */
	void TriggerGameOver(ESignatureGameOverReason Reason);
	/** Complete the run once the ring goal is met: locks riding, plays the win sting, logs and lets the HUD take over. */
	void TriggerWin();
	/** Initialise one tagged loose prop's runtime record (home pose, bounds, floor). */
	bool InitLoosePropRuntime(AActor* Prop, FSignatureLoosePropRuntime& R, bool bCone) const;
	/** Push the runtime centre/orientation back onto the actor. */
	void WriteLoosePropToActor(AActor* Prop, const FSignatureLoosePropRuntime& R) const;
	/** Vertical support offset from the prop centre to its lowest point for the current orientation. */
	float GetLoosePropSupport(const FSignatureLoosePropRuntime& R, const FQuat& Q) const;
	/** Advances one loose prop (gravity, wall sweep, ground bounce, tumble, friction, sleep). */
	void StepLooseProp(AActor* Prop, FSignatureLoosePropRuntime& R, float Dt);
	/** Cheap sphere checks so a flying can/cone scatters resting neighbours too. */
	void ResolveLoosePropPairs(float Dt);
	void UpdateHalos(float Dt);
	/** Attach the thin torus core + halo MIDs to every map ring and create the burst pool. */
	void SetupRingVisuals();
	/** Idle / wake / primed / commit animation for nearby rings (distant rings are left alone). */
	void UpdateRingVisuals(float Dt);
	/** Advance the pooled ring-break wavefronts and hide finished ones. */
	void UpdateHaloBursts(float Dt);
	/** Spawn a cosmetic ring breakup at a collected ring (bigger for the 3-link milestone). */
	void SpawnHaloBurst(const FVector& Center, const FQuat& Rotation, float BaseScale, float Strength, bool bBig);
	FVector GetContactPoint(float LocalX, FVector* OutNormal = nullptr) const;
	FVector GetRearContactPoint(FVector* OutNormal = nullptr) const;
	void LayMarkSegment(UInstancedStaticMeshComponent* Comp, int32& Count, int32& Write, int32 MaxSeg, bool& bHasPrev, FVector& PrevPos, const FVector& Cur, const FVector& Normal, float Width, float Intensity);
	void UpdateSpeedLines(float Dt);
	void PlayOneShot(USoundWave* Sound, float Volume, float Pitch);
	/** Ask the game mode's music director to dip the bed briefly under a major hit. */
	void DuckMusic(float Strength, float HoldSeconds);

	// ---- kinematic collision motor
	/** Capsule sweep against the world (Pawn channel, ignoring self). */
	bool SweepBikeCapsule(const FVector& Start, const FVector& End, FHitResult& OutHit, const TCHAR* QueryTag) const;
	/** Lift -> move forward -> settle onto a step no taller than MaxStepHeight. Returns true when the step was taken. */
	bool TryStepUp(const FVector& MoveDelta, float GroundZBefore);
	/** Enter airborne state with a world-up launch speed; optionally carries ramp momentum. */
	void EnterAir(float UpSpeed, bool bScored, bool bCarrySlopeMomentum);
	/** Resolve landing feedback / hop scoring after the capsule touches a walkable surface. */
	void LandOnSurface(const FVector& Normal, float ImpactSpeed);
	/** Grounded capsule motion with wall sliding and step-up; mutates State.Velocity and actor location. */
	void MoveGrounded(float Dt);
	/** Airborne capsule motion with gravity and 3D collision; returns true if the bike landed this frame. */
	bool MoveAirborne(float Dt);
	/** Ground sweep after a grounded move: stick to slopes / steps, or fall when the surface drops away. */
	void UpdateGroundedSupport(float Dt);
	/** Implied world vertical speed of travelling along the current ground normal. */
	float GetGroundSlopeVerticalSpeed() const;
	/** Graded collision feedback + speed loss/heading alignment for one wall contact. */
	void ResolveWallContact(const FVector& Normal, float Into, float SpeedBefore, const FVector& ImpactPoint, bool bNewSurface);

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
	/** Front fork/cockpit/wheel vertical correction along the ground normal (cm), applied in bike space. */
	float FrontSteerLift = 0.f;
	/** Resting clearance between the front axle and ground (cm); the lift only removes deficits below this. */
	float RestFrontClearance = 0.02f;

	// hop / air state (actor Z is the true world-space height; no visual-only offset)
	bool bInAir = false;
	/** Legacy/telemetry: upward displacement from the launch height (cm), 0 while grounded. */
	float HopOffset = 0.f;
	/** World-space vertical speed while airborne (cm/s). */
	float VerticalVel = 0.f;
	float AirStartZ = 0.f;
	FVector LastGroundNormal = FVector::UpVector;
	bool bPrevSpaceKey = false;
	bool bHopConsumeSpace = false;
	float SpaceTapTimer = 10.f;
	float SpaceHoldTime = 0.f;
	/** Last tap serial consumed from the touch HUD, so one tap can never fire two hops. */
	uint32 LastTouchHopSerial = 0;
	float CamHopHold = 0.f;
	bool bHopScored = false;
	/** True when the current flight was launched off a ramp/kicker slope (ramp air bonus). */
	bool bAirFromRamp = false;
	float HopAirTime = 0.f;
	/** Last airborne impact vertical speed (cm/s), exposed for tests/telemetry. */
	float LastAirImpactSpeed = 0.f;
	/** Highest airborne displacement above the launch point seen this flight (cm). */
	float LastAirApex = 0.f;
	FVector SpawnLocation = FVector::ZeroVector;
	float SpawnYaw = 0.f;
	float TrafficHitCooldown = 0.f;
	/** Seconds of input lock after a vehicle impact (lets the knockback read). */
	float VehicleStunTime = 0.f;
	bool bLowHealthWarned = false;

	// wall contact feedback state (kept separate from traffic hits)
	float WallContactAge = 1.f;       // seconds since the last side-wall contact
	float WallFxCooldown = 0.f;       // debounce for the entry/impact feedback
	float WallRubCooldown = 0.f;      // cadence for sustained scraping dust/sfx
	float WallContactFrictionApplied = 0.f;

	// gameplay actors placed in the map (found by tag)
	UPROPERTY()
	TArray<TObjectPtr<AActor>> CanPickups;
	TArray<float> CanRespawnTimers;
	TArray<FSignatureLoosePropRuntime> CanRuntime;
	UPROPERTY()
	TArray<TObjectPtr<AActor>> ConeProps;
	TArray<float> ConeRespawnTimers;
	TArray<FSignatureLoosePropRuntime> ConeRuntime;
	UPROPERTY()
	TArray<TObjectPtr<AActor>> Potholes;
	TArray<float> PotholeCooldowns;

	// golden loops (map actors tagged "Halo"; ramp/air loops also carry HaloRamp / HaloAir)
	UPROPERTY()
	TArray<TObjectPtr<AActor>> Halos;
	TArray<uint8> HaloKinds;
	FVector HaloPrevLoc = FVector::ZeroVector;
	bool bHaloPrevValid = false;

	// ring visuals: per-map-ring MIDs/torus + pooled hit wavefronts
	UPROPERTY()
	TArray<FSignatureRingVisual> RingVisuals;

	UPROPERTY()
	TArray<FSignatureHaloBurst> HaloBursts;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HaloCardMat;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HaloCoreMat;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> HaloBurstMat;

	UPROPERTY()
	TObjectPtr<UStaticMesh> HaloHoopMesh;

	float RingVisualTime = 0.f;

	// Priority Delivery feedback state
	TArray<FSignaturePendingChime> PendingChimes;
	float PriorityDustAccum = 0.f;

	// Wheelie Rush procedural pose state
	float WheelieBlend = 0.f;
	float WheelieTime = 0.f;
	/** Distance (cm) from the bike origin back to the rear tyre contact patch (rear-wheel pivot). */
	float RearPivotDist = 50.f;

	// rear-contact sweep used by can strikes (captures the true closest pass, frame-rate independent)
	FVector PrevRearContact = FVector::ZeroVector;
	bool bHasPrevRearContact = false;

	// intro camera state
	bool bIntroActive = false;
	float IntroTime = 0.f;
	float IntroFrontPoseT = 0.f;
	float IntroBlend = 1.f;

	// camera
	float CamYawWorld = 0.f;   // world yaw the chase camera currently trails at
	float CamBoomDist = -1.f;  // current smoothed spring-arm distance
	float CamGroundZ = 0.f;    // smoothed actor Z (follows ramps, hops and landings)
	bool bCamStateInit = false;
	float CamRollRight = 0.f;
	float CamFov = 90.f;
	float FovPop = 0.f;
	float ShakeTrauma = 0.f;
	float ShakeTime = 0.f;
	bool bLookBackHeld = false;
	bool bLookBackTest = false;
	float LookBackBlend = 0.f; // 0 = normal chase, 1 = looking back over the rider
	float LookBackTestTime = 0.f;
	bool bLookBackMidLogged = false;
	bool bLookBackEndLogged = false;
	float LookBackMidDot = 0.f;

	// audio
	float CurSkidVol = 0.f;
	float CurWindVol = 0.f;
	float CurChainVol = 0.f;
	float CurSirenVol = 0.f;
	/** One-shot chase-start siren cue state (rising edge of bCopChaseActive). */
	bool bPrevCopChaseActive = false;
	bool bSirenCueActive = false;
	float SirenCueAge = 0.f;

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
	bool bShownLoopHint = false;

	// headless smoke test (enabled with -BikeSelfTest on the command line)
	bool bSelfTest = false;
	int32 SelfTestPhase = -1;
	float SelfTestTime = 0.f;
	float SelfTestLogAccum = 0.f;
	float SelfTestMaxYawRate = 0.f;
	float SelfTestMaxSlip = 0.f;
	float SelfTestMaxLean = 0.f;
	float SelfTestMaxHop = 0.f;
	float SelfTestMaxFrontLift = 0.f;
	void RunSelfTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	bool bCurbTest = false;
	int32 CurbTestStage = 0;
	bool bCurbTestStarted = false;
	float CurbTestStageTime = 0.f;
	float CurbTestStartX = 0.f;
	void RunCurbTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	bool bRampTest = false;
	bool bRampTestStarted = false;
	float RampTestTime = 0.f;
	float RampTestStartZ = 0.f;
	float RampTestMaxZ = 0.f;
	void RunRampTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	// real vertical physics test: deck drop (no hop) + hop off the construction ramp
	bool bAirTest = false;
	int32 AirTestStage = 0;
	float AirTestTime = 0.f;
	float AirTestStageTime = 0.f;
	float AirTestStageStartZ = 0.f;
	float AirTestMinZ = 0.f;
	float AirTestMaxZ = 0.f;
	float AirTestImpact = 0.f;
	bool AirTestSawAir = false;
	bool AirTestLanded = false;
	bool AirTestPrevAir = false;
	bool AirTestHopFired = false;
	void RunAirTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	// lane-aligned halo pass test: start in the proper lane just before a lane-exit ring and ride through it
	bool bHaloTest = false;
	float HaloTestTime = 0.f;
	int32 HaloTestStartHits = 0;
	float HaloTestStartScore = 0.f;
	bool HaloTestBoostSeen = false;
	// visual QA hook: -BikeRingShowcase=idle|primed|commit|hit|overdrive (freezes time once staged)
	bool bRingShowcase = false;
	FString RingShowcaseMode;
	int32 RingShowcaseOrdinal = 0;
	int32 RingShowcaseStage = -1;
	int32 RingShowcaseStartHits = 0;
	int32 RingShowcaseTarget = INDEX_NONE;
	double RingShowcaseStartReal = 0.0;
	double RingShowcaseHitReal = -1.0;
	void RunRingShowcase(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	void RunHaloTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	// cone + can skid-strike integration test on Lvl_City
	bool bPropTest = false;
	int32 PropTestStage = 0;
	float PropTestStageTime = 0.f;
	int32 PropTestTarget = 0;
	float PropTestStartZ = 0.f;
	float PropTestPeakZ = 0.f;
	float PropTestPeakSpeed = 0.f;
	float PropTestScoreBefore = 0.f;
	FVector PropTestStartXY = FVector::ZeroVector;
	bool PropTestLoggedHit = false;
	bool PropTestPlaced = false;
	void RunPropTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	void PlacePropStrikeTest(const FVector& TargetCenter, const FVector& TravelDir, float HeadingOffsetDeg, float Speed, float FloorHintZ);
	// scoring / finite-loop / Priority Delivery integration test on Lvl_City
	bool bScoreTest = false;
	int32 ScoreTestStep = 0;
	float ScoreTestTime = 0.f;
	int32 ScoreTestTarget = -1;
	int32 ScoreTestStartHits = 0;
	int32 ScoreTestStartPriority = 0;
	float ScoreTestStartScore = 0.f;
	bool ScoreTestLogged = false;
	void RunScoreTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	void PlaceScoreTestApproach(const FVector& RingCenter, const FVector& RingNormal, float BackCm, float Speed, float ZOverride);
	// visual QA hook (not gameplay): -PreviewScreen=win|busted|wrecked|headon|pause + -PreviewRings=N
	FString PreviewScreen;
	int32 PreviewRings = 0;
	bool bPreviewApplied = false;
	void ApplyPreviewState();
	// ring-goal / win integration test on Lvl_City (-BikeWinTest)
	bool bWinTest = false;
	int32 WinTestStage = 0;
	float WinTestTime = 0.f;
	int32 WinTestIndex = 0;
	void RunWinTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	// vehicle health / knockback integration test on Lvl_City
	bool bHealthTest = false;
	int32 HealthTestStage = 0;
	float HealthTestTime = 0.f;
	float HealthTestStartHealth = 0.f;
	float HealthTestFirstDamage = 0.f;
	float HealthTestDistBefore = 0.f;
	FVector HealthTestPushDir = FVector::ForwardVector;
	FVector HealthTestCarPos = FVector::ZeroVector;
	void RunHealthTestInput(float Dt, float& Throttle, float& SteerInput, bool& bBrake, bool& bSkidKey, bool& bPivotKey);
	float ScriptedThrottle = 0.f;
	float ScriptedSteer = 0.f;
	bool bScriptedBrake = false;
	bool bScriptedSkid = false;
	bool bScriptedPivot = false;
};
