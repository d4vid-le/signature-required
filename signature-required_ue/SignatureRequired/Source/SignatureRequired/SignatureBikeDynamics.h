// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "SignatureBikeDynamics.generated.h"

/**
 * Tunable handling parameters for the fixed-gear bike.
 * Units: distances cm, speeds cm/s, accelerations cm/s^2, angles deg.
 * Everything is EditAnywhere / BlueprintReadWrite so it can be tuned live in PIE or from Python.
 */
USTRUCT(BlueprintType)
struct SIGNATUREREQUIRED_API FSignatureBikeTuning
{
	GENERATED_BODY()

	// ---------------- speed / drive
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float MaxSpeed = 1900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float ReverseSpeed = 520.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float Accel = 1250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float BrakeDecel = 2300.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float ReverseAccel = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float CoastDecel = 220.f;

	// ---------------- steering / sharp turns (normal rolling)
	/** How fast the steer input builds toward the pressed direction (digital keys). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float SteerAttack = 15.f;

	/** How fast the steer input recenters after release. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float SteerRelease = 11.f;

	/** Max yaw rate at low speed (tight turns). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawRateLowSpeedDeg = 230.f;

	/** Max yaw rate at MaxSpeed (wider, weightier turns at speed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawRateTopSpeedDeg = 175.f;

	/** Below this forward speed the steering authority ramps in linearly from zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawFullAuthoritySpeed = 150.f;

	/** Yaw inertia: how quickly the yaw rate catches up to the steer target (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawResponse = 12.f;

	/** Steering authority while rolling backwards (physical reverse steering). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float ReverseSteerMult = 0.55f;

	// ---------------- skid (rear lock)
	/** Minimum forward speed for the rear lock (Shift) to bite. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidLockMinSpeed = 250.f;

	/** Max yaw rate while skidding. Kept well below the rolling yaw rate: skids resist turning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidYawRateDeg = 82.f;

	/** Yaw inertia while skidding (1/s). Low = the bike fights you when you try to rotate it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidYawResponse = 2.8f;

	/** Lateral grip while the rear is locked (much lower than GripLateral). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidLateralGrip = 1.35f;

	/** Slide angle the skid settles at before grip starts biting back. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float MaxSkidAngleDeg = 52.f;

	/** Degrees past MaxSkidAngleDeg over which grip smoothly returns to full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidAngleClampRange = 14.f;

	/** Base speed scrub while skidding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidDecel = 380.f;

	/** Extra speed scrub proportional to sin(slip angle): a sideways slide bleeds more speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidSlipDecel = 280.f;

	/** Extra brake decel (fraction of BrakeDecel) when S is also held during a skid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidBrakeDecelMult = 0.7f;

	/** Small slingshot along the heading when a committed skid is released cleanly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidExitBoost = 180.f;

	/** Minimum slide angle for the exit boost to trigger. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidExitMinSlipDeg = 12.f;

	// ---------------- skid chains / perfect drift / overspeed slingshot
	/** Seconds after a skid exit within which re-locking chains the next drift. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float ChainWindow = 1.1f;

	/** Each extra chained skid adds this fraction of SkidExitBoost. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float ChainBoostStep = 0.45f;

	/** Maximum chain level (1 = first skid, 2 = one link, ...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	int32 MaxSkidChain = 3;

	/** Slide angle window that counts as a controlled drift for the perfect bonus. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectSlipMinDeg = 22.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectSlipMaxDeg = 58.f;

	/** Time held inside the perfect window before the exit counts as PERFECT. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectDriftMinTime = 0.4f;

	/** Flat extra slingshot added on a PERFECT drift exit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectExitBoost = 240.f;

	/** How fast slingshot overspeed above MaxSpeed bleeds off (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float OverspeedDecay = 520.f;

	/** Slingshot may exceed MaxSpeed up to this factor (1.14 = +14%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float MaxOverspeedFactor = 1.14f;

	// ---------------- pivot / track-stand (Space at low speed)
	/** Highest forward speed at which Space can start a pivot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotMaxSpeed = 650.f;

	/** Peak pivot yaw rate (deg/s) at the start of the pivot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotYawRateDeg = 460.f;

	/** How long one pivot lasts (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotDuration = 0.45f;

	/** Fraction of the pivot yaw rate lost by the end of the pivot (ease-out). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotEaseOut = 0.4f;

	/** Cooldown after a pivot before Space can trigger another (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotCooldown = 0.6f;

	/** Yaw inertia during the pivot (1/s): high = snappy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotYawResponse = 18.f;

	/** Lateral grip multiplier while pivoting (higher = velocity follows the nose tighter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotGripMult = 1.7f;

	/** Speed scrub while pivoting (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotSpeedDecel = 380.f;

	/** Minimum steer input to pick a pivot direction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotMinSteer = 0.15f;

	/** Extra lean added while pivoting (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotLeanDeg = 8.f;

	// ---------------- hop (double-tap Space): airborne handling
	/** Vertical launch speed of a hop (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hop")
	float HopSpeed = 360.f;

	/** Downward acceleration while airborne (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hop")
	float HopGravity = 1650.f;

	/** Yaw rate the rider can add while airborne (deg/s) - momentum itself is untouched. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hop")
	float AirSteerRateDeg = 55.f;

	/** Yaw inertia while airborne (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hop")
	float AirSteerResponse = 3.0f;

	// ---------------- rolling lateral grip
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grip")
	float GripLateral = 10.f;

	// ---------------- lean / visual yaw (driven by cornering load)
	/** Max lean while carving (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanDeg = 30.f;

	/** Cornering acceleration (cm/s^2) that produces full LeanDeg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanRefAccel = 3000.f;

	/** Lean multiplier while skidding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float SkidLeanMult = 1.35f;

	/** Hard cap on lean (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanMaxDeg = 40.f;

	/** Lean smoothing response (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanResponse = 7.f;

	/** Extra yaw given to the bike visual (not the camera) while skidding, so the bike visibly points into the slide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float SkidVisualYawDeg = 18.f;

	/** Smoothing response for the visual yaw offset (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float SkidVisualYawResponse = 12.f;
};

/** Runtime state of the bike handling model. */
USTRUCT(BlueprintType)
struct SIGNATUREREQUIRED_API FSignatureBikeState
{
	GENERATED_BODY()

	/** World-space 2D velocity (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	FVector Velocity = FVector::ZeroVector;

	/** Actor heading yaw (deg). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float HeadingYaw = 0.f;

	/** Current yaw rate (deg/s, + = turning right). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float YawRateDeg = 0.f;

	/** Signed forward speed along the heading (cm/s). Negative = reversing. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float Speed = 0.f;

	/** Signed angle between heading and velocity (deg). Negative in a right-hand slide. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SlipAngleDeg = 0.f;

	/** Smoothed steering input (-1 left .. +1 right). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SteerSmoothed = 0.f;

	/** Smoothed lean (deg). Positive = leaning right. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float LeanDeg = 0.f;

	/** 0 = rolling, 1 = fully skidding. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SkidBlend = 0.f;

	/** Lateral grip used this step (cm/s decay rate). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float LateralGrip = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bSkidding = false;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bReversing = false;

	/** True while the pawn is off the ground (hop). Ground grip, skid and pivot are suspended. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bAirborne = false;

	/** 0 = not pivoting, 1 = fully pivoting (smoothed, for visuals/audio). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float PivotBlend = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bPivoting = false;

	/** Current skid chain level (0 = none, 1 = first drift, 2 = one link, ...). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	int32 SkidChain = 0;

	/** Seconds spent inside the perfect-drift slip window during the current skid. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float PerfectDriftTime = 0.f;

	/** True while the current skid has been held in the perfect window long enough. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bPerfectDrift = false;

	// ---- transient events (valid for the step that set them)
	bool bSkidEntryFired = false;
	bool bChainEntryFired = false;
	bool bExitBoostFired = false;
	bool bPerfectExitFired = false;
	bool bPivotEntryFired = false;
	/** Amount of slingshot applied by the last exit event (cm/s). */
	float LastExitBoost = 0.f;

	// ---- internal timers
	float ExitBoostPending = 0.f;
	float SkidChainTimer = 0.f;
	float PivotTimer = 0.f;
	float PivotCooldownTimer = 0.f;
	float PivotYawSign = 0.f;
	bool bPivotKeyLatched = false;
};

namespace SignatureBike
{
	/** Reset motion state (velocity/heading). */
	void ResetState(FSignatureBikeState& S, float HeadingYaw = 0.f);

	/**
	 * Advance the handling model by Dt.
	 * @param Throttle 0..1 pedal input
	 * @param Steer    -1 (left) .. +1 (right)
	 * @param bBrake   S/Down: brake while rolling, back-pedal into reverse at a standstill
	 * @param bSkidKey Shift: rear-wheel lock / skid
	 * @param bPivotKey Space: low-speed pivot / track-stand turn (uses the steer direction)
	 */
	void StepState(FSignatureBikeState& S, const FSignatureBikeTuning& T, float Dt, float Throttle, float Steer, bool bBrake, bool bSkidKey, bool bPivotKey);

	/** Re-sync the state after the actor's world collision moved/changed the heading or velocity. */
	void SyncAfterCollision(FSignatureBikeState& S, float NewHeadingYaw, const FVector& NewVelocity);
}
