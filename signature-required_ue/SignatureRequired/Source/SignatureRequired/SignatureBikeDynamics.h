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
	float MaxSpeed = 1250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float ReverseSpeed = 520.f;

	/** Highest backward (negative) speed a vehicle knockback may impart. Normal reverse stays capped at ReverseSpeed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float KnockbackMaxReverseSpeed = 1800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float Accel = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float BrakeDecel = 2000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float ReverseAccel = 900.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float CoastDecel = 180.f;

	// ---- sustained pedalling momentum: pedal to unlock the sprint ceiling
	/** Extra top speed unlocked by sustained pedalling, as a multiple of MaxSpeed (1.15 = +15%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float PedalTopSpeedFactor = 1.34f;

	/** Seconds of continuous pedalling above PedalMomentumMinSpeedFrac needed to build full momentum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float PedalMomentumRampTime = 3.2f;

	/** Momentum lost per second while coasting / not pedalling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float PedalMomentumDecay = 0.45f;

	/** Momentum lost per second while braking, skidding, pivoting or airborne (hard stop of the sprint). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float PedalMomentumBrakeDecay = 1.6f;

	/** Fraction of MaxSpeed the bike must already be rolling before pedalling starts building momentum. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float PedalMomentumMinSpeedFrac = 0.45f;

	// ---- golden halo ride-through boost
	/** Total forward push (cm/s) granted by riding through a halo, ramped in over HaloBoostDuration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float HaloBoostSpeed = 520.f;

	/** Seconds the halo push takes to fully apply. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float HaloBoostDuration = 0.14f;

	/** Speed cap multiplier held while the halo boost is live (1.10 = +10% over the current ceiling). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float HaloBoostOverspeedFactor = 1.10f;

	/** Seconds the +10% cap is held (let loose) before overspeed bleeds back to the normal pedal ceiling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float HaloBoostOverspeedTime = 3.5f;

	// ---- "thread the gap" weave boost (splitting two passing vehicles)
	/** Forward push (cm/s) granted for weaving between two passing vehicles, ramped in over HaloBoostDuration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float TrafficWeaveBoost = 480.f;

	/** Seconds the weave surge holds its higher overspeed ceiling (also held as a HaloBoost window). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float TrafficWeaveDuration = 2.6f;

	/** Speed cap multiplier while a weave surge is live (1.16 = +16% over the current ceiling; beats the 1.10 halo). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float TrafficWeaveOverspeedFactor = 1.16f;

	/** Extra top-speed ceiling multiplier while Priority Delivery is active (1.08 = +8%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float PrioritySpeedFactor = 1.08f;

	/** Top-speed ceiling multiplier while an Adrenaline Rush is active (1.10 = +10%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float AdrenalineRushSpeedFactor = 1.10f;

	/** Score multiplier applied to every action while an Adrenaline Rush is active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Speed")
	float AdrenalineRushScoreMult = 2.0f;

	// ---------------- steering / sharp turns (normal rolling)
	/** How fast the steer input builds toward the pressed direction (digital keys). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float SteerAttack = 4.8f;

	/** How fast the steer input recenters after release. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float SteerRelease = 5.f;

	/** Curve exponent on smoothed steer: > 1 makes small/tap inputs gentler, full lock unchanged. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float SteerCurveExp = 1.55f;

	/** Max yaw rate at low speed (tight turns). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawRateLowSpeedDeg = 112.f;

	/** Max yaw rate at MaxSpeed (wider, weightier turns at speed). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawRateTopSpeedDeg = 62.f;

	/** Below this forward speed the steering authority ramps in linearly from zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawFullAuthoritySpeed = 220.f;

	/** Yaw inertia: how quickly the yaw rate catches up to the steer target (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float YawResponse = 5.5f;

	/** Steering authority while rolling backwards (physical reverse steering). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Steering")
	float ReverseSteerMult = 0.55f;

	// ---------------- skid (rear lock)
	/** Minimum forward speed for the rear lock (Shift) to bite. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidLockMinSpeed = 220.f;

	/** Max yaw rate while skidding. Kept well below the rolling yaw rate: skids resist turning. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidYawRateDeg = 82.f;

	/** Yaw inertia while skidding (1/s). Higher = steering shapes the slide more directly. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidYawResponse = 5.5f;

	/** Lateral grip while the rear is locked (much lower than GripLateral). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidLateralGrip = 1.75f;

	/** Slide angle the skid settles at before grip starts biting back harder. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float MaxSkidAngleDeg = 48.f;

	/** Degrees past MaxSkidAngleDeg over which grip smoothly returns to full. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidAngleClampRange = 14.f;

	/** Physics blend in (1/s): how quickly lateral grip drops when the rear locks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidBlendInResponse = 7.f;

	/** Physics blend out (1/s): how quickly grip returns after a skid ends. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidBlendOutResponse = 4.5f;

	/** Base speed scrub while skidding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidDecel = 42.f;

	/** Extra speed scrub proportional to sin(slip angle): a sideways slide bleeds more speed. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidSlipDecel = 24.f;

	/** Extra brake decel (fraction of BrakeDecel) when S is also held during a skid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidBrakeDecelMult = 0.7f;

	/** Slingshot added along the heading when a skid is released cleanly (ramped over ExitBoostDuration). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float SkidExitBoost = 115.f;

	/** Seconds the exit slingshot push takes to fully apply. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float ExitBoostDuration = 0.18f;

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
	float PerfectSlipMinDeg = 26.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectSlipMaxDeg = 42.f;

	/** Time held inside the perfect window before the exit counts as PERFECT. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectDriftMinTime = 0.45f;

	/** Flat extra slingshot added on a PERFECT drift exit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float PerfectExitBoost = 140.f;

	/** How fast slingshot overspeed above MaxSpeed bleeds off (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float OverspeedDecay = 360.f;

	/** Slingshot may exceed MaxSpeed up to this factor (1.10 = +10%). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Skid")
	float MaxOverspeedFactor = 1.10f;

	// ---------------- pivot / track-stand (Space at low speed)
	/** Highest forward speed at which Space can start a pivot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotMaxSpeed = 500.f;

	/** Peak pivot yaw rate (deg/s) at the start of the pivot. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Pivot")
	float PivotYawRateDeg = 425.f;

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
	float PivotSpeedDecel = 320.f;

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
	float AirSteerRateDeg = 62.f;

	/** Yaw inertia while airborne (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Hop")
	float AirSteerResponse = 3.0f;

	// ---------------- rolling lateral grip
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Grip")
	float GripLateral = 12.f;

	// ---------------- lean / visual yaw (driven by cornering load)
	/** Max lean while carving (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanDeg = 21.f;

	/** Cornering acceleration (cm/s^2) that produces full LeanDeg. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanRefAccel = 1900.f;

	/** Lean multiplier while skidding. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float SkidLeanMult = 1.3f;

	/** Hard cap on lean (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanMaxDeg = 28.f;

	/** Lean smoothing response (1/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lean")
	float LeanResponse = 5.f;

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

	/** 0..1 sustained-pedal momentum: unlock PedalTopSpeedFactor at 1, drains when you stop pedalling. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float PedalMomentum = 0.f;

	/** Current pedal-limited top speed (MaxSpeed at zero momentum, MaxSpeed * PedalTopSpeedFactor at full). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float EffectiveMaxSpeed = 0.f;

	/** Halo ride-through boost remaining push (cm/s), ramp rate and raised-cap window timer. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float HaloBoostPending = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	float HaloBoostRate = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "State")
	float HaloBoostTime = 0.f;

	/** Seconds left on the stronger "thread the gap" weave overspeed ceiling. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float TrafficWeaveTime = 0.f;

	/** Set by the pawn each tick while Priority Delivery (3-loop streak) is active: raises the speed ceiling. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	bool bPriorityActive = false;

	/** Speed-ceiling multiplier while the Wheelie Rush (3-loop streak reward) is live (1 = off, 1.30 = +30%). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float WheelieFactor = 1.f;

	/** Speed-ceiling multiplier while an Adrenaline Rush is live (1 = normal, 1.10 = +10%). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float AdrenalineRushFactor = 1.f;

	/** Signed angle between heading and velocity (deg). Negative in a right-hand slide. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SlipAngleDeg = 0.f;

	/** Smoothed steering input (-1 left .. +1 right). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SteerSmoothed = 0.f;

	/** Smoothed lean (deg). Positive = leaning right. */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float LeanDeg = 0.f;

	/** 0 = rolling, 1 = fully skidding (visual / FX blend). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SkidBlend = 0.f;

	/** 0 = full rolling grip, 1 = full locked-rear skid grip (smoothed physics blend). */
	UPROPERTY(BlueprintReadOnly, Category = "State")
	float SkidPhysicsBlend = 0.f;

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
	float ExitBoostRate = 0.f;
	float SkidChainTimer = 0.f;
	float PivotTimer = 0.f;
	float PivotCooldownTimer = 0.f;
	float PivotYawSign = 0.f;
	bool bPivotKeyLatched = false;
	/** A skid hold must be released before it can lock again (blocks auto re-lock chains). */
	bool bSkidHoldLatched = false;
	bool bSkidKeyWasDown = false;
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

	/** Hard reset of skid/pivot on a crash, traffic clip or pothole: no exit reward, chain broken, held key latched off. */
	void CancelManeuvers(FSignatureBikeState& S, const FSignatureBikeTuning& T);

	/**
	 * True when the rider segment Prev->Cur crosses the halo ring plane inside its trigger radius.
	 * VerticalHalfHeight > 0 also requires the crossing height to be within that distance of Center.Z,
	 * so rings on elevated ramps / kicker air paths only trigger at their own height.
	 */
	bool TryCrossHalo(const FVector& Prev, const FVector& Cur, const FVector& Center, const FVector& PlaneNormal, float TriggerRadius, float VerticalHalfHeight = 0.f);
}
