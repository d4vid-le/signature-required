// Copyright (c) dblab. Signature Required.

#include "SignatureBikeDynamics.h"
#include "Misc/AutomationTest.h"

namespace
{
	FVector ForwardFromYaw(float YawDeg)
	{
		const float R = FMath::DegreesToRadians(YawDeg);
		return FVector(FMath::Cos(R), FMath::Sin(R), 0.f);
	}

	FVector RightFromYaw(float YawDeg)
	{
		const float R = FMath::DegreesToRadians(YawDeg);
		return FVector(-FMath::Sin(R), FMath::Cos(R), 0.f);
	}

	/** Signed slide angle (deg): positive = velocity points to the right of the nose. Always in [-90, 90]. */
	float SlipFromComponents(float Vf, float Vl)
	{
		if (FMath::Abs(Vf) < 0.01f && FMath::Abs(Vl) < 0.01f)
		{
			return 0.f;
		}
		return FMath::RadiansToDegrees(FMath::Atan2(Vl, FMath::Abs(Vf)));
	}
}

void SignatureBike::ResetState(FSignatureBikeState& S, float HeadingYaw)
{
	S = FSignatureBikeState();
	S.HeadingYaw = FRotator::NormalizeAxis(HeadingYaw);
}

void SignatureBike::StepState(FSignatureBikeState& S, const FSignatureBikeTuning& T, float InDt, float InThrottle, float InSteer, bool bBrake, bool bSkidKey, bool bPivotKey)
{
	const float Dt = FMath::Clamp(InDt, 0.f, 0.05f);
	if (Dt <= 0.f)
	{
		return;
	}
	const float Throttle = FMath::Clamp(InThrottle, 0.f, 1.f);
	const float SteerIn = FMath::Clamp(InSteer, -1.f, 1.f);

	// one-step events are cleared at the top of every step
	S.bSkidEntryFired = false;
	S.bChainEntryFired = false;
	S.bExitBoostFired = false;
	S.bPerfectExitFired = false;
	S.bPivotEntryFired = false;
	S.HaloBoostTime = FMath::Max(0.f, S.HaloBoostTime - Dt);
	S.TrafficWeaveTime = FMath::Max(0.f, S.TrafficWeaveTime - Dt);

	// ---------------- steering input smoothing (keyboard: quick attack, softer release)
	const bool bPressingDeeper = FMath::Abs(SteerIn) > FMath::Abs(S.SteerSmoothed) && (SteerIn * S.SteerSmoothed >= 0.f);
	const float SteerResp = bPressingDeeper ? T.SteerAttack : T.SteerRelease;
	S.SteerSmoothed = FMath::FInterpTo(S.SteerSmoothed, SteerIn, Dt, SteerResp);
	// curve on the smoothed input: small/tap inputs turn gently, full lock keeps full authority
	const float SteerCurved = FMath::Sign(S.SteerSmoothed) * FMath::Pow(FMath::Abs(S.SteerSmoothed), FMath::Max(0.1f, T.SteerCurveExp));

	// ---------------- decompose velocity in the current heading frame
	FVector Fwd = ForwardFromYaw(S.HeadingYaw);
	FVector Right = RightFromYaw(S.HeadingYaw);
	float Vf = FVector::DotProduct(S.Velocity, Fwd);
	float Vl = FVector::DotProduct(S.Velocity, Right);
	const float AbsVf = FMath::Abs(Vf);
	const float SlipBeforeDeg = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Vl), FMath::Abs(Vf)));

	// ---------------- skid state: rear lock (forward only) + chains + perfect-drift bookkeeping
	// A fresh key press arms the hold; the hold stays latched off after it ends until the key is
	// released, so a held key cannot auto re-lock and chain with itself at low speed.
	if (!bSkidKey)
	{
		S.bSkidHoldLatched = false;
	}
	else if (!S.bSkidKeyWasDown)
	{
		S.bSkidHoldLatched = true;
	}
	S.bSkidKeyWasDown = bSkidKey;
	const bool bWantSkid = !S.bAirborne && bSkidKey && S.bSkidHoldLatched && Vf > T.SkidLockMinSpeed;
	if (!S.bSkidding && bWantSkid)
	{
		// Entering a skid: chain it if it follows the previous exit quickly enough.
		const bool bChained = S.SkidChain > 0 && S.SkidChainTimer <= T.ChainWindow;
		S.SkidChain = bChained ? FMath::Min(S.SkidChain + 1, FMath::Max(1, T.MaxSkidChain)) : 1;
		S.SkidChainTimer = 0.f;
		S.PerfectDriftTime = 0.f;
		S.bPerfectDrift = false;
		S.ExitBoostPending = 0.f;
		S.ExitBoostRate = 0.f;
		S.bSkidEntryFired = true;
		S.bChainEntryFired = bChained;
	}
	if (S.bSkidding && !bWantSkid)
	{
		// Only a deliberate release (key up, on the ground) counts as a clean exit and grants the
		// slingshot. Auto-timeout at low speed, hopping out or a held key ending gets nothing.
		const bool bCleanRelease = !bSkidKey && !S.bAirborne;
		if (bCleanRelease && SlipBeforeDeg >= T.SkidExitMinSlipDeg && Vf > 0.f)
		{
			float Boost = T.SkidExitBoost * (1.f + T.ChainBoostStep * FMath::Max(0, S.SkidChain - 1));
			const bool bPerfect = S.PerfectDriftTime >= T.PerfectDriftMinTime;
			if (bPerfect)
			{
				Boost += T.PerfectExitBoost;
			}
			S.ExitBoostPending = Boost;
			S.ExitBoostRate = Boost / FMath::Max(T.ExitBoostDuration, 0.02f);
			S.LastExitBoost = Boost;
			S.bExitBoostFired = true;
			S.bPerfectExitFired = bPerfect;
			S.SkidChainTimer = 0.f;
		}
		else
		{
			S.SkidChain = 0;
			S.SkidChainTimer = 0.f;
		}
		S.bSkidHoldLatched = false; // must release and press again before another lock
		S.PerfectDriftTime = 0.f;
		S.bPerfectDrift = false;
	}
	S.bSkidding = bWantSkid;
	if (!S.bSkidding)
	{
		S.SkidChainTimer += Dt;
		if (S.SkidChainTimer > T.ChainWindow)
		{
			S.SkidChain = 0;
		}
	}
	S.SkidBlend = FMath::FInterpTo(S.SkidBlend, S.bSkidding ? 1.f : 0.f, Dt, S.bSkidding ? 14.f : 7.f);
	S.SkidPhysicsBlend = FMath::FInterpTo(S.SkidPhysicsBlend, S.bSkidding ? 1.f : 0.f, Dt,
		S.bSkidding ? FMath::Max(T.SkidBlendInResponse, 0.1f) : FMath::Max(T.SkidBlendOutResponse, 0.1f));

	// ---------------- pivot / track-stand: one Space press at low speed = one quick turn
	S.PivotCooldownTimer = FMath::Max(0.f, S.PivotCooldownTimer - Dt);
	if (!bPivotKey)
	{
		S.bPivotKeyLatched = false;
	}
	if (S.bPivoting)
	{
		S.PivotTimer += Dt;
		if (S.PivotTimer >= T.PivotDuration || S.bSkidding || S.bAirborne)
		{
			S.bPivoting = false;
			S.PivotCooldownTimer = T.PivotCooldown;
		}
	}
	else if (bPivotKey && !S.bPivotKeyLatched && !S.bSkidding && !S.bAirborne && !bBrake
		&& S.PivotCooldownTimer <= 0.f && Vf > -5.f && Vf <= T.PivotMaxSpeed
		&& FMath::Abs(SteerIn) >= T.PivotMinSteer)
	{
		S.bPivoting = true;
		S.PivotTimer = 0.f;
		S.PivotYawSign = FMath::Sign(SteerIn);
		S.bPivotKeyLatched = true;
		S.bPivotEntryFired = true;
	}
	S.PivotBlend = FMath::FInterpTo(S.PivotBlend, S.bPivoting ? 1.f : 0.f, Dt, S.bPivoting ? 16.f : 9.f);

	// ---------------- yaw with inertia; skids blend toward their lower, more controllable yaw target
	float TargetYawRate = 0.f;
	float YawResp = T.YawResponse;
	if (S.bAirborne)
	{
		// In the air the bike keeps its momentum; steering only adds a little yaw.
		TargetYawRate = S.SteerSmoothed * T.AirSteerRateDeg;
		YawResp = T.AirSteerResponse;
	}
	else if (S.bPivoting)
	{
		const float TNorm = FMath::Clamp(S.PivotTimer / FMath::Max(T.PivotDuration, 0.01f), 0.f, 1.f);
		const float Ease = 1.f - FMath::Clamp(T.PivotEaseOut, 0.f, 0.9f) * TNorm;
		TargetYawRate = S.PivotYawSign * T.PivotYawRateDeg * Ease;
		YawResp = T.PivotYawResponse;
	}
	else
	{
		// rolling target
		float RollTarget = 0.f;
		if (AbsVf > 1.f)
		{
			const float SpeedT = FMath::Clamp(AbsVf / FMath::Max(T.MaxSpeed, 1.f), 0.f, 1.f);
			float MaxRate = FMath::Lerp(T.YawRateLowSpeedDeg, T.YawRateTopSpeedDeg, SpeedT);
			MaxRate *= FMath::Clamp(AbsVf / FMath::Max(T.YawFullAuthoritySpeed, 1.f), 0.f, 1.f);
			const float Dir = (Vf >= 0.f) ? 1.f : -T.ReverseSteerMult; // physical reverse steering
			RollTarget = SteerCurved * MaxRate * Dir;
		}
		// skid target, blended in/out so the lock does not snap the handling
		const float SkidTarget = SteerCurved * T.SkidYawRateDeg;
		const float B = FMath::Clamp(S.SkidPhysicsBlend, 0.f, 1.f);
		TargetYawRate = FMath::Lerp(RollTarget, SkidTarget, B);
		YawResp = FMath::Lerp(T.YawResponse, T.SkidYawResponse, B);
	}
	S.YawRateDeg = FMath::FInterpTo(S.YawRateDeg, TargetYawRate, Dt, YawResp);
	S.HeadingYaw = FRotator::NormalizeAxis(S.HeadingYaw + S.YawRateDeg * Dt);

	// ---------------- velocity in the updated heading frame
	Fwd = ForwardFromYaw(S.HeadingYaw);
	Right = RightFromYaw(S.HeadingYaw);
	Vf = FVector::DotProduct(S.Velocity, Fwd);
	Vl = FVector::DotProduct(S.Velocity, Right);
	const float AbsSlipDeg = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Vl), FMath::Abs(Vf)));

	// perfect-drift window is accumulated while the slide is held inside the angle band
	if (S.bSkidding)
	{
		if (AbsSlipDeg >= T.PerfectSlipMinDeg && AbsSlipDeg <= T.PerfectSlipMaxDeg)
		{
			S.PerfectDriftTime += Dt;
		}
		else
		{
			S.PerfectDriftTime = FMath::Max(0.f, S.PerfectDriftTime - Dt * 2.f);
		}
		S.bPerfectDrift = S.PerfectDriftTime >= T.PerfectDriftMinTime;
	}

	// ---------------- lateral grip: blends rolling -> skid grip, with a soft higher-angle bite
	float LateralGrip = T.GripLateral;
	if (S.bAirborne)
	{
		LateralGrip = 0.f; // no ground contact: momentum is carried untouched
	}
	else if (S.bPivoting)
	{
		LateralGrip = T.GripLateral * FMath::Max(0.1f, T.PivotGripMult);
	}
	else
	{
		const float Over = AbsSlipDeg - T.MaxSkidAngleDeg;
		const float Bite = FMath::Clamp(Over / FMath::Max(T.SkidAngleClampRange, 1.f), 0.f, 1.f);
		const float SkidGrip = FMath::Lerp(T.SkidLateralGrip, T.GripLateral, Bite);
		LateralGrip = FMath::Lerp(T.GripLateral, SkidGrip, FMath::Clamp(S.SkidPhysicsBlend, 0.f, 1.f));
	}
	S.LateralGrip = LateralGrip;
	Vl *= FMath::Exp(-LateralGrip * Dt);

	// ---------------- sustained pedalling momentum (pedal to unlock the sprint ceiling)
	{
		const bool bPedalling = !S.bAirborne && !S.bSkidding && !S.bPivoting && !bBrake && Throttle > 0.f
			&& Vf > T.MaxSpeed * FMath::Clamp(T.PedalMomentumMinSpeedFrac, 0.f, 0.95f);
		if (bPedalling)
		{
			const float Ramp = FMath::Max(T.PedalMomentumRampTime, 0.1f);
			S.PedalMomentum = FMath::Min(1.f, S.PedalMomentum + Throttle * Dt / Ramp);
		}
		else if (!S.bAirborne)
		{
			const bool bHardStop = bBrake || S.bSkidding || S.bPivoting;
			const float Decay = bHardStop ? T.PedalMomentumBrakeDecay : T.PedalMomentumDecay;
			S.PedalMomentum = FMath::Max(0.f, S.PedalMomentum - FMath::Max(0.f, Decay) * Dt);
		}
		// airborne: momentum is carried through the hop untouched, like the velocity itself
		const float PriorityMult = S.bPriorityActive ? FMath::Max(1.f, T.PrioritySpeedFactor) : 1.f;
		const float RushMult = FMath::Clamp(S.AdrenalineRushFactor, 1.f, 2.f);
		const float WheelieMult = FMath::Clamp(S.WheelieFactor, 1.f, 2.f);
		S.EffectiveMaxSpeed = T.MaxSpeed * FMath::Lerp(1.f, FMath::Max(1.f, T.PedalTopSpeedFactor), S.PedalMomentum) * PriorityMult * RushMult * WheelieMult;
	}

	// ---------------- longitudinal: ramped exit/halo pushes / pedal / brake / coast / reverse / skid scrub
	const float BaseOverspeedFactor = FMath::Max(1.f, T.MaxOverspeedFactor);
	float OverspeedFactor = (S.HaloBoostTime > 0.f)
		? FMath::Max(BaseOverspeedFactor, FMath::Max(1.f, T.HaloBoostOverspeedFactor))
		: BaseOverspeedFactor;
	if (S.TrafficWeaveTime > 0.f)
	{
		OverspeedFactor = FMath::Max(OverspeedFactor, FMath::Max(1.f, T.TrafficWeaveOverspeedFactor));
	}

	if (S.ExitBoostPending > 0.f && !S.bSkidding)
	{
		if (Vf > 0.f)
		{
			const float OverspeedCap = S.EffectiveMaxSpeed * OverspeedFactor;
			const float Rate = (S.ExitBoostRate > 0.f) ? S.ExitBoostRate : (S.ExitBoostPending / FMath::Max(Dt, 0.001f));
			const float Step = FMath::Min(S.ExitBoostPending, Rate * Dt);
			Vf = FMath::Min(OverspeedCap, Vf + Step);
			S.ExitBoostPending = FMath::Max(0.f, S.ExitBoostPending - Step);
		}
		else
		{
			S.ExitBoostPending = 0.f;
		}
		if (S.ExitBoostPending <= 0.01f)
		{
			S.ExitBoostPending = 0.f;
			S.ExitBoostRate = 0.f;
		}
	}

	// Halo ride-through boost: a short ramped push above the normal pedal/slingshot ceiling.
	if (S.HaloBoostPending > 0.f)
	{
		if (Vf > 0.f)
		{
			const float HaloCap = S.EffectiveMaxSpeed * OverspeedFactor;
			const float HaloRate = (S.HaloBoostRate > 0.f) ? S.HaloBoostRate : (S.HaloBoostPending / FMath::Max(Dt, 0.001f));
			const float Step = FMath::Min(S.HaloBoostPending, HaloRate * Dt);
			if (Vf < HaloCap)
			{
				Vf = FMath::Min(HaloCap, Vf + Step);
			}
			S.HaloBoostPending = FMath::Max(0.f, S.HaloBoostPending - Step);
		}
		else
		{
			S.HaloBoostPending = 0.f;
		}
		if (S.HaloBoostPending <= 0.01f)
		{
			S.HaloBoostPending = 0.f;
			S.HaloBoostRate = 0.f;
		}
	}

	if (S.bAirborne)
	{
		// no ground forces in the air (no pedal, brake, coast or skid scrub)
	}
	else if (S.bSkidding)
	{
		// No pedalling while the rear is locked: the fixed gear is frozen to the wheel.
		const float SlipFactor = FMath::Sin(FMath::DegreesToRadians(FMath::Min(AbsSlipDeg, 89.f)));
		float Decel = (T.SkidDecel + T.SkidSlipDecel * SlipFactor) * FMath::Clamp(S.SkidPhysicsBlend, 0.f, 1.f);
		if (bBrake)
		{
			Decel += T.BrakeDecel * T.SkidBrakeDecelMult;
		}
		Vf = FMath::Max(0.f, Vf - Decel * Dt);
	}
	else if (S.bPivoting)
	{
		Vf = FMath::FInterpConstantTo(Vf, 0.f, Dt, T.PivotSpeedDecel);
	}
	else if (Throttle > 0.f)
	{
		if (Vf < 0.f)
		{
			Vf = FMath::Min(0.f, Vf + T.BrakeDecel * Dt); // brake out of reverse first
		}
		else if (Vf < S.EffectiveMaxSpeed)
		{
			// Progressive pull: quick off the line, tapering as it approaches the current pedal ceiling.
			const float ToTarget = S.EffectiveMaxSpeed - Vf;
			const float Pull = FMath::Clamp(ToTarget / 180.f, 0.35f, 1.f);
			Vf = FMath::Min(S.EffectiveMaxSpeed, Vf + T.Accel * Throttle * Pull * Dt);
		}
	}
	else if (bBrake)
	{
		if (Vf > 0.f)
		{
			Vf = FMath::Max(0.f, Vf - T.BrakeDecel * Dt);
		}
		else
		{
			Vf -= T.ReverseAccel * Dt; // standstill + S = back-pedal into reverse
		}
	}
	else
	{
		Vf = FMath::FInterpConstantTo(Vf, 0.f, Dt, T.CoastDecel);
	}

	// overspeed above the current pedal ceiling bleeds back down after the halo window ends
	// (airborne momentum and the short halo-boost window are untouched)
	const bool bHoldingHaloBoost = S.HaloBoostTime > 0.f || S.TrafficWeaveTime > 0.f;
	if (!S.bAirborne && !bHoldingHaloBoost && Vf > S.EffectiveMaxSpeed)
	{
		Vf = FMath::Max(S.EffectiveMaxSpeed, Vf - T.OverspeedDecay * Dt);
	}
	if (S.bAirborne)
	{
		// carry airborne speed untouched (a vehicle knockback can launch the bike backward too)
		Vf = FMath::Max(Vf, -FMath::Max(T.ReverseSpeed, T.KnockbackMaxReverseSpeed));
	}
	else
	{
		Vf = FMath::Min(Vf, S.EffectiveMaxSpeed * OverspeedFactor);
		if (Vf < -T.ReverseSpeed)
		{
			// Normal reverse (holding brake) stays capped at ReverseSpeed; a vehicle knockback may
			// push the bike backward faster and is then allowed to coast back inside the cap.
			const float BackCap = bBrake ? T.ReverseSpeed : FMath::Max(T.ReverseSpeed, T.KnockbackMaxReverseSpeed);
			Vf = FMath::Max(Vf, -BackCap);
		}
	}

	S.Velocity = Fwd * Vf + Right * Vl;
	// settle to a true standstill only when coasting: throttle/brake must be able to pull away
	// from zero even at very small frame times (the old deadzone ate reverse acceleration at high FPS).
	if (Throttle <= 0.f && !bBrake && !S.bPivoting && !S.bAirborne && S.ExitBoostPending <= 0.f && S.Velocity.SizeSquared2D() < 4.f)
	{
		S.Velocity = FVector::ZeroVector;
		Vf = 0.f;
		Vl = 0.f;
	}
	S.Speed = Vf;
	S.bReversing = Vf < -5.f;
	// recompute from the clamped values (Vl was already decayed)
	S.SlipAngleDeg = SlipFromComponents(Vf, Vl);

	// ---------------- lean follows cornering load (plus skid / pivot multipliers)
	const float YawRad = FMath::DegreesToRadians(S.YawRateDeg);
	const float LatAccel = Vf * YawRad; // + = accelerating to the right
	float LeanTarget = FMath::Clamp(LatAccel / FMath::Max(T.LeanRefAccel, 1.f), -1.f, 1.f) * T.LeanDeg;
	if (S.bSkidding)
	{
		LeanTarget *= T.SkidLeanMult;
	}
	if (S.bPivoting)
	{
		LeanTarget += S.PivotYawSign * T.PivotLeanDeg * S.PivotBlend;
	}
	LeanTarget = FMath::Clamp(LeanTarget, -T.LeanMaxDeg, T.LeanMaxDeg);
	S.LeanDeg = FMath::FInterpTo(S.LeanDeg, LeanTarget, Dt, T.LeanResponse);
}

void SignatureBike::CancelManeuvers(FSignatureBikeState& S, const FSignatureBikeTuning& T)
{
	S.bSkidding = false;
	S.SkidChain = 0;
	S.SkidChainTimer = 0.f;
	S.PerfectDriftTime = 0.f;
	S.bPerfectDrift = false;
	S.ExitBoostPending = 0.f;
	S.ExitBoostRate = 0.f;
	S.LastExitBoost = 0.f;
	S.bSkidHoldLatched = false;
	S.bSkidKeyWasDown = true;
	S.bPivoting = false;
	S.PivotTimer = 0.f;
	S.PivotCooldownTimer = FMath::Max(S.PivotCooldownTimer, T.PivotCooldown);
	S.PedalMomentum = 0.f;
	S.EffectiveMaxSpeed = T.MaxSpeed;
	S.HaloBoostPending = 0.f;
	S.HaloBoostRate = 0.f;
	S.HaloBoostTime = 0.f;
	S.TrafficWeaveTime = 0.f;
	S.WheelieFactor = 1.f;
}

bool SignatureBike::TryCrossHalo(const FVector& Prev, const FVector& Cur, const FVector& Center, const FVector& PlaneNormal, float TriggerRadius, float VerticalHalfHeight)
{
	const FVector N(PlaneNormal.X, PlaneNormal.Y, 0.f);
	if (N.IsNearlyZero() || TriggerRadius <= 0.f)
	{
		return false;
	}
	const FVector NUnit = N.GetSafeNormal();
	const float D0 = FVector::DotProduct(Prev - Center, NUnit);
	const float D1 = FVector::DotProduct(Cur - Center, NUnit);
	if (!((D0 >= 0.f && D1 < 0.f) || (D0 < 0.f && D1 >= 0.f)))
	{
		return false;
	}
	const float Denom = D0 - D1;
	if (FMath::Abs(Denom) < 1e-4f)
	{
		return false;
	}
	const float Alpha = FMath::Clamp(D0 / Denom, 0.f, 1.f);
	const FVector Hit = FMath::Lerp(Prev, Cur, Alpha);
	const FVector Across(-NUnit.Y, NUnit.X, 0.f);
	const float Lateral = FMath::Abs(FVector::DotProduct(Hit - Center, Across));
	if (Lateral > TriggerRadius)
	{
		return false;
	}
	if (VerticalHalfHeight > 0.f && FMath::Abs(Hit.Z - Center.Z) > VerticalHalfHeight)
	{
		return false;
	}
	return true;
}

void SignatureBike::SyncAfterCollision(FSignatureBikeState& S, float NewHeadingYaw, const FVector& NewVelocity)
{
	S.HeadingYaw = FRotator::NormalizeAxis(NewHeadingYaw);
	S.Velocity = NewVelocity;
	const FVector Fwd = ForwardFromYaw(S.HeadingYaw);
	const FVector Right = RightFromYaw(S.HeadingYaw);
	const float Vf = FVector::DotProduct(NewVelocity, Fwd);
	const float Vl = FVector::DotProduct(NewVelocity, Right);
	S.Speed = Vf;
	S.SlipAngleDeg = SlipFromComponents(Vf, Vl);
	S.bReversing = Vf < -5.f;
	S.YawRateDeg *= 0.5f;
}

// =====================================================================================================================
// Automation tests: drive the pure handling model headlessly (see tools/ue/run_bike_tests.sh)
// =====================================================================================================================
#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FBikeSim
	{
		FSignatureBikeTuning T;
		FSignatureBikeState S;

		void Step(float Dt, float Throttle, float Steer, bool bBrake, bool bSkid, bool bPivot = false)
		{
			SignatureBike::StepState(S, T, Dt, Throttle, Steer, bBrake, bSkid, bPivot);
		}

		void Run(float Seconds, float Throttle, float Steer, bool bBrake, bool bSkid, bool bPivot = false)
		{
			const float Dt = 1.f / 120.f;
			const int32 N = FMath::RoundToInt(Seconds / Dt);
			for (int32 i = 0; i < N; ++i)
			{
				Step(Dt, Throttle, Steer, bBrake, bSkid, bPivot);
			}
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSignatureBikeHandlingTest, "SignatureRequired.Bike.Handling", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSignatureBikeHandlingTest::RunTest(const FString& Parameters)
{
	// --- 1. Acceleration: quick to cruise, then sustained pedalling builds momentum to the sprint ceiling
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		TestTrue(TEXT("accelerates to cruise speed within 2 s"), Sim.S.Speed > Sim.T.MaxSpeed - 10.f);
		TestTrue(TEXT("heading stays straight"), FMath::Abs(Sim.S.HeadingYaw) < 0.01f);
		AddInfo(FString::Printf(TEXT("pedal momentum: 2 s speed=%.0f momentum=%.2f"), Sim.S.Speed, Sim.S.PedalMomentum));
		TestTrue(TEXT("pedalling above mid speed starts building momentum"), Sim.S.PedalMomentum > 0.05f);
		Sim.Run(6.f, 1.f, 0.f, false, false);
		const float SprintTop = Sim.T.MaxSpeed * Sim.T.PedalTopSpeedFactor;
		AddInfo(FString::Printf(TEXT("pedal momentum: 8 s speed=%.0f momentum=%.2f sprintTop=%.0f"), Sim.S.Speed, Sim.S.PedalMomentum, SprintTop));
		TestTrue(TEXT("sustained pedalling unlocks the faster sprint ceiling"), FMath::IsNearlyEqual(Sim.S.Speed, SprintTop, 2.f));
		TestTrue(TEXT("momentum is fully built after sustained pedalling"), Sim.S.PedalMomentum > 0.99f);

		// Stop pedalling: momentum drains and speed falls back toward the cruise top.
		Sim.Run(1.5f, 0.f, 0.f, false, false);
		AddInfo(FString::Printf(TEXT("pedal momentum: coast 1.5 s speed=%.0f momentum=%.2f"), Sim.S.Speed, Sim.S.PedalMomentum));
		TestTrue(TEXT("momentum drains while coasting"), Sim.S.PedalMomentum < 0.65f);
		TestTrue(TEXT("speed falls back toward cruise when not pedalling"), Sim.S.Speed < SprintTop * 0.94f);
		Sim.Run(1.2f, 0.f, 0.f, true, false);
		TestTrue(TEXT("braking clears the remaining pedal momentum"), Sim.S.PedalMomentum < 0.05f);
	}

	// --- 2. Standstill + S back-pedals into reverse
	{
		FBikeSim Sim;
		Sim.Run(1.f, 0.f, 0.f, true, false);
		TestTrue(TEXT("S at standstill reverses"), Sim.S.Speed < -300.f);
		TestTrue(TEXT("reverse flag set"), Sim.S.bReversing);
		TestTrue(TEXT("reverse speed capped"), Sim.S.Speed >= -Sim.T.ReverseSpeed - 1.f);
		// W cancels reverse
		Sim.Run(1.f, 1.f, 0.f, false, false);
		TestTrue(TEXT("W exits reverse"), Sim.S.Speed > 200.f);
	}

	// --- 2b. Reverse also works at very small frame times (high FPS / uncapped game loop)
	{
		FBikeSim Sim;
		for (int32 i = 0; i < 1000; ++i)
		{
			Sim.Step(1.f / 1000.f, 0.f, 0.f, true, false);
		}
		TestTrue(TEXT("S at standstill reverses at 1000 Hz stepping"), Sim.S.Speed < -300.f);
	}

	// --- 3. Normal turn: committed but weightier, and the bike leans sideways into the turn
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		const float Yaw0 = Sim.S.HeadingYaw;
		float MaxAbsLean = 0.f;
		for (int32 i = 0; i < 120; ++i) // 1 s
		{
			Sim.Step(1.f / 120.f, 1.f, 1.f, false, false);
			MaxAbsLean = FMath::Max(MaxAbsLean, FMath::Abs(Sim.S.LeanDeg));
		}
		const float Turned = FMath::Abs(FRotator::NormalizeAxis(Sim.S.HeadingYaw - Yaw0));
		AddInfo(FString::Printf(TEXT("normal 1 s turn: yaw=%.1f deg yawRate=%.1f deg/s lean=%.1f deg slip=%.1f deg"), Turned, Sim.S.YawRateDeg, Sim.S.LeanDeg, Sim.S.SlipAngleDeg));
		TestTrue(TEXT("normal turn is a softened, readable carve (28-60 deg in 1 s at top speed)"), Turned > 28.f && Turned < 60.f);
		TestTrue(TEXT("normal turn yaw rate stays under the top-speed cap"), FMath::Abs(Sim.S.YawRateDeg) <= Sim.T.YawRateTopSpeedDeg * 1.35f);
		TestTrue(TEXT("bike leans right into a right turn"), Sim.S.LeanDeg > 6.f);
		TestTrue(TEXT("lean is capped"), MaxAbsLean <= Sim.T.LeanMaxDeg + 0.01f);
	}

	// --- 4. Skid resists turning compared to a rolling turn
	{
		FBikeSim Skid;
		Skid.Run(2.f, 1.f, 0.f, false, false); // top speed
		const float SpeedAtEntry = Skid.S.Speed;
		const float Yaw0 = Skid.S.HeadingYaw;
		float MaxYawRate = 0.f;
		for (int32 i = 0; i < 180; ++i) // 1.5 s of skid + full right steer
		{
			Skid.Step(1.f / 120.f, 1.f, 1.f, false, true);
			MaxYawRate = FMath::Max(MaxYawRate, FMath::Abs(Skid.S.YawRateDeg));
		}
		const float Turned = FMath::Abs(FRotator::NormalizeAxis(Skid.S.HeadingYaw - Yaw0));
		AddInfo(FString::Printf(TEXT("skid 1.5 s: yaw=%.1f deg yawRate=%.1f deg/s slip=%.1f deg lean=%.1f deg speed=%.0f -> %.0f"),
			Turned, Skid.S.YawRateDeg, Skid.S.SlipAngleDeg, Skid.S.LeanDeg, SpeedAtEntry, Skid.S.Speed));
		TestTrue(TEXT("skid engages"), Skid.S.bSkidding);
		TestTrue(TEXT("skid yaw rate stays low"), MaxYawRate <= Skid.T.SkidYawRateDeg + 0.5f);
		TestTrue(TEXT("skid turns much less than a rolling turn (<= 100 deg in 1.5 s)"), Turned < 100.f);
		TestTrue(TEXT("skid builds a big slide angle"), FMath::Abs(Skid.S.SlipAngleDeg) > 30.f);
		TestTrue(TEXT("bike leans into the slide"), Skid.S.LeanDeg > 8.f);
		const float ExitSpeedMag = Skid.S.Velocity.Size2D();
		AddInfo(FString::Printf(TEXT("skid exit size=%.0f (%.0f%%)"), ExitSpeedMag, 100.f * ExitSpeedMag / SpeedAtEntry));
		TestTrue(TEXT("skid scrubs speed but keeps momentum"), ExitSpeedMag < SpeedAtEntry && ExitSpeedMag > SpeedAtEntry * 0.5f);

		// release: grip returns and the exit slingshot is applied
		const float SpeedBeforeExit = Skid.S.Speed;
		Skid.Step(1.f / 120.f, 1.f, 1.f, false, false);
		TestTrue(TEXT("skid ends on release"), !Skid.S.bSkidding);
		TestTrue(TEXT("skid exit boost rewards a committed slide"), Skid.S.Speed > SpeedBeforeExit);
		TestFalse(TEXT("reverse flag cleared"), Skid.S.bReversing);
	}

	// --- 5. Rolling skid direction: a left skid turns left (negative yaw) and leans left
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		Sim.Run(0.6f, 1.f, -1.f, false, true);
		TestTrue(TEXT("left skid yaws left"), Sim.S.YawRateDeg < -10.f);
		TestTrue(TEXT("left skid leans left"), Sim.S.LeanDeg < -5.f);
	}

	// --- 6. Tap S while rolling brakes, does not reverse immediately
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		Sim.Run(0.3f, 0.f, 0.f, true, false);
		TestTrue(TEXT("brake slows the bike"), Sim.S.Speed < 1400.f);
		TestTrue(TEXT("braking above standstill never reverses"), Sim.S.Speed >= 0.f);
	}

	// --- 7. Reverse steering is physical: bars right while reversing swings the nose left
	{
		FBikeSim Sim;
		Sim.Run(0.8f, 0.f, 0.f, true, false);
		const float Yaw0 = Sim.S.HeadingYaw;
		Sim.Run(0.5f, 0.f, 1.f, true, false);
		TestTrue(TEXT("reverse + steer right yaws left"), FRotator::NormalizeAxis(Sim.S.HeadingYaw - Yaw0) < -5.f);
	}

	// --- 8. Skid chain: a quick re-lock links the skid and raises the exit slingshot
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false); // top speed
		Sim.Run(1.0f, 1.f, 1.f, false, true); // skid #1
		Sim.Step(1.f / 120.f, 1.f, 0.f, false, false); // release -> exit #1
		const float FirstBoost = Sim.S.LastExitBoost;
		AddInfo(FString::Printf(TEXT("chain: first exit boost=%.0f chain=%d slip=%.1f"), FirstBoost, Sim.S.SkidChain, Sim.S.SlipAngleDeg));
		TestTrue(TEXT("first exit fires slingshot"), Sim.S.bExitBoostFired);
		TestEqual(TEXT("first skid is chain 1"), Sim.S.SkidChain, 1);
		TestTrue(TEXT("chain-1 exit boost equals base SkidExitBoost"), FMath::IsNearlyEqual(FirstBoost, Sim.T.SkidExitBoost, 1.f));

		Sim.Step(1.f / 120.f, 1.f, 1.f, false, true); // re-lock well inside ChainWindow
		TestEqual(TEXT("quick re-lock chains the skid"), Sim.S.SkidChain, 2);
		TestTrue(TEXT("chain entry event fires"), Sim.S.bChainEntryFired);
		Sim.Run(0.6f, 1.f, 1.f, false, true); // hold the linked drift
		TestEqual(TEXT("chain stays at 2 during the linked skid"), Sim.S.SkidChain, 2);
		Sim.Step(1.f / 120.f, 1.f, 0.f, false, false); // release -> chained exit
		AddInfo(FString::Printf(TEXT("chain: linked exit boost=%.0f chain=%d"), Sim.S.LastExitBoost, Sim.S.SkidChain));
		TestTrue(TEXT("chained exit fires slingshot"), Sim.S.bExitBoostFired);
		TestTrue(TEXT("chained exit boost is bigger than the first"), Sim.S.LastExitBoost > FirstBoost + 10.f);

		// letting the chain timer run out resets the chain
		Sim.Run(2.f, 1.f, 0.f, false, false);
		TestEqual(TEXT("chain resets after the chain window"), Sim.S.SkidChain, 0);
	}

	// --- 9. Slingshot overspeed: the exit boost pushes past the current pedal ceiling, then bleeds back to it
	{
		FBikeSim Sim;
		Sim.Run(8.f, 1.f, 0.f, false, false); // full pedalling momentum
		// place the bike mid-slide (heading +X, velocity strongly angled, chained once, perfect)
		Sim.S.HeadingYaw = 0.f;
		Sim.S.Velocity = FVector(Sim.S.EffectiveMaxSpeed * 1.3f, -500.f, 0.f);
		Sim.S.bSkidding = true;
		Sim.S.SkidBlend = 1.f;
		Sim.S.SkidPhysicsBlend = 1.f;
		Sim.S.SkidChain = 2;
		Sim.S.bSkidHoldLatched = true;
		Sim.S.PerfectDriftTime = Sim.T.PerfectDriftMinTime;
		Sim.Step(1.f / 120.f, 0.f, 0.f, false, false); // release
		TestTrue(TEXT("exit boost is ramped, not an instant speed step"), Sim.S.ExitBoostPending > 0.f);
		TestTrue(TEXT("exit boost fires"), Sim.S.bExitBoostFired);
		Sim.Run(0.25f, 1.f, 0.f, false, false); // let the push ramp in
		const float CeilNow = Sim.S.EffectiveMaxSpeed;
		AddInfo(FString::Printf(TEXT("overspeed: exit boost=%.0f speed=%.0f (ceiling %.0f, cruise %.0f)"), Sim.S.LastExitBoost, Sim.S.Speed, CeilNow, Sim.T.MaxSpeed));
		TestTrue(TEXT("slingshot overspeeds past the current pedal ceiling"), Sim.S.Speed > CeilNow + 10.f);
		TestTrue(TEXT("overspeed stays under the cap"), Sim.S.Speed <= CeilNow * Sim.T.MaxOverspeedFactor + 0.01f);
		Sim.Run(1.2f, 1.f, 0.f, false, false);
		const float CeilAfter = Sim.S.EffectiveMaxSpeed;
		AddInfo(FString::Printf(TEXT("overspeed decay: speed=%.0f ceiling=%.0f momentum=%.2f"), Sim.S.Speed, CeilAfter, Sim.S.PedalMomentum));
		TestTrue(TEXT("overspeed bleeds back to the current pedal ceiling"), Sim.S.Speed <= CeilAfter + 0.5f);
	}

	// --- 9b. Halo ride-through boost: a real +10% jump held for a few seconds, then fades back
	{
		FBikeSim Sim;
		Sim.Run(8.f, 1.f, 0.f, false, false); // full pedalling momentum -> 1675 ceiling
		const float BaseCeil = Sim.S.EffectiveMaxSpeed;
		Sim.S.HaloBoostPending = Sim.T.HaloBoostSpeed;
		Sim.S.HaloBoostRate = Sim.T.HaloBoostSpeed / FMath::Max(Sim.T.HaloBoostDuration, 0.02f);
		Sim.S.HaloBoostTime = Sim.T.HaloBoostOverspeedTime;
		Sim.Run(0.22f, 1.f, 0.f, false, false);
		const float HaloCap = BaseCeil * Sim.T.HaloBoostOverspeedFactor;
		AddInfo(FString::Printf(TEXT("halo boost: base=%.0f speed=%.0f cap=%.0f pending=%.1f time=%.2f"),
			BaseCeil, Sim.S.Speed, HaloCap, Sim.S.HaloBoostPending, Sim.S.HaloBoostTime));
		TestTrue(TEXT("halo boost makes a real jump in speed"), Sim.S.Speed > BaseCeil * 1.06f);
		TestTrue(TEXT("halo boost reaches its +10% cap"), Sim.S.Speed >= HaloCap - 2.f && Sim.S.Speed <= HaloCap + 2.f);
		TestTrue(TEXT("halo boost consumes its push"), Sim.S.HaloBoostPending < 5.f);
		// Held for a few seconds while pedalling, not just a split-second nudge.
		Sim.Run(1.5f, 1.f, 0.f, false, false);
		AddInfo(FString::Printf(TEXT("halo boost hold: speed=%.0f cap=%.0f time=%.2f"), Sim.S.Speed, HaloCap, Sim.S.HaloBoostTime));
		TestTrue(TEXT("halo speed is held for a few seconds"), Sim.S.HaloBoostTime > 0.5f && Sim.S.Speed >= HaloCap - 3.f);
		Sim.Run(2.9f, 1.f, 0.f, false, false); // 3.5 s window expires and overspeed bleeds back
		AddInfo(FString::Printf(TEXT("halo boost fade: speed=%.0f ceiling=%.0f time=%.2f"), Sim.S.Speed, Sim.S.EffectiveMaxSpeed, Sim.S.HaloBoostTime));
		TestTrue(TEXT("halo boost fades back to the normal pedal ceiling"), Sim.S.Speed <= Sim.S.EffectiveMaxSpeed + 1.f);
	}

	// --- 10. PERFECT drift: holding the slip inside the sweet spot arms a bigger exit boost
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false); // top speed
		bool bArmed = false;
		float SkidTime = 0.f;
		for (int32 i = 0; i < 480 && !bArmed; ++i)
		{
			Sim.Step(1.f / 120.f, 1.f, 0.70f, false, true); // eased steer to settle inside the band
			SkidTime += 1.f / 120.f;
			bArmed = Sim.S.bPerfectDrift;
		}
		AddInfo(FString::Printf(TEXT("perfect: armed=%d at t=%.2fs time=%.2fs slip=%.1f speed=%.0f"), bArmed ? 1 : 0, SkidTime, Sim.S.PerfectDriftTime, Sim.S.SlipAngleDeg, Sim.S.Speed));
		TestTrue(TEXT("perfect drift arms inside the slip window"), bArmed);
		TestTrue(TEXT("perfect drift flag set"), Sim.S.bPerfectDrift);
		const float SpeedBeforeExit = Sim.S.Speed;
		Sim.Step(1.f / 120.f, 1.f, 0.70f, false, false); // release
		AddInfo(FString::Printf(TEXT("perfect: exit boost=%.0f perfect=%d slip=%.1f"), Sim.S.LastExitBoost, Sim.S.bPerfectExitFired ? 1 : 0, Sim.S.SlipAngleDeg));
		TestTrue(TEXT("perfect exit fires"), Sim.S.bPerfectExitFired);
		TestTrue(TEXT("perfect exit boost includes the bonus"), Sim.S.LastExitBoost >= Sim.T.SkidExitBoost + Sim.T.PerfectExitBoost - 0.01f);
		Sim.Run(0.25f, 1.f, 0.70f, false, false);
		AddInfo(FString::Printf(TEXT("perfect: speed %.0f -> %.0f after the ramped push"), SpeedBeforeExit, Sim.S.Speed));
		TestTrue(TEXT("perfect exit speeds the bike up"), Sim.S.Speed > SpeedBeforeExit + 100.f);
	}

	// --- 10b. Slip angle is steerable: full lock slides past the perfect band, eased steer sits inside it
	{
		FBikeSim Full;
		Full.Run(2.f, 1.f, 0.f, false, false);
		Full.Run(1.8f, 1.f, 1.f, false, true);
		const float FullSlip = FMath::Abs(Full.S.SlipAngleDeg);
		FBikeSim Eased;
		Eased.Run(2.f, 1.f, 0.f, false, false);
		Eased.Run(2.2f, 1.f, 0.70f, false, true);
		const float EasedSlip = FMath::Abs(Eased.S.SlipAngleDeg);
		AddInfo(FString::Printf(TEXT("steerable skid: full steer slip=%.1f perfect=%d | eased slip=%.1f perfect=%d"), FullSlip, Full.S.bPerfectDrift ? 1 : 0, EasedSlip, Eased.S.bPerfectDrift ? 1 : 0));
		TestTrue(TEXT("full-lock skid settles past the perfect band"), FullSlip > Full.T.PerfectSlipMaxDeg);
		TestFalse(TEXT("full-lock skid is not a perfect drift"), Full.S.bPerfectDrift);
		TestTrue(TEXT("eased skid settles inside the perfect band"), EasedSlip >= Eased.T.PerfectSlipMinDeg && EasedSlip <= Eased.T.PerfectSlipMaxDeg);
		TestTrue(TEXT("eased skid can be perfect"), Eased.S.bPerfectDrift);
	}

	// --- 11. Short shallow skid does NOT arm the perfect bonus
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		Sim.Run(0.45f, 1.f, 1.f, false, true);
		TestFalse(TEXT("short skid is not perfect yet"), Sim.S.bPerfectDrift);
		Sim.Step(1.f / 120.f, 1.f, 1.f, false, false);
		TestFalse(TEXT("short skid exit is not PERFECT"), Sim.S.bPerfectExitFired);
	}

	// --- 12. Pivot / track-stand: one Space press at standstill = one quick turn in the steer direction
	{
		FBikeSim Sim;
		const float Yaw0 = Sim.S.HeadingYaw;
		float PivotTime = 0.f;
		bool bSawPivot = false;
		for (int32 i = 0; i < 150; ++i) // 1.25 s holding Space + right steer (key stays latched)
		{
			Sim.Step(1.f / 120.f, 0.f, 1.f, false, false, true);
			bSawPivot |= Sim.S.bPivoting;
			if (Sim.S.bPivoting)
			{
				PivotTime += 1.f / 120.f;
			}
		}
		const float Turned = FRotator::NormalizeAxis(Sim.S.HeadingYaw - Yaw0);
		AddInfo(FString::Printf(TEXT("pivot: turned=%.1f deg active=%.2fs lean=%.1f yawRate=%.0f"), Turned, PivotTime, Sim.S.LeanDeg, Sim.S.YawRateDeg));
		TestTrue(TEXT("standstill + Space + steer pivots"), bSawPivot);
		TestTrue(TEXT("pivot turns roughly a half-circle per press (>= 110 deg)"), FMath::Abs(Turned) > 110.f);
		TestTrue(TEXT("pivot does not over-rotate (< 210 deg)"), FMath::Abs(Turned) < 210.f);
		TestTrue(TEXT("holding Space gives exactly one pivot (latched)"), PivotTime > 0.f && PivotTime < Sim.T.PivotDuration + 0.05f);
		TestTrue(TEXT("pivot ended after its duration"), !Sim.S.bPivoting);

		// left pivot turns the other way
		FBikeSim L;
		for (int32 i = 0; i < 80; ++i)
		{
			L.Step(1.f / 120.f, 0.f, -1.f, false, false, true);
		}
		TestTrue(TEXT("left pivot yaws left"), L.S.HeadingYaw < -60.f);

		// high speed blocks the pivot
		FBikeSim Fast;
		Fast.Run(2.f, 1.f, 0.f, false, false);
		Fast.Step(1.f / 120.f, 1.f, 1.f, false, false, true);
		TestFalse(TEXT("pivot is blocked at high speed"), Fast.S.bPivoting);

		// no steer direction -> no pivot
		FBikeSim Still;
		for (int32 i = 0; i < 20; ++i)
		{
			Still.Step(1.f / 120.f, 0.f, 0.f, false, false, true);
		}
		TestFalse(TEXT("pivot needs a steer direction"), Still.S.bPivoting);
	}

	// --- 13. Pivot from low speed still scrubs and sets up a quick path change
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		// start a skid-free carve so the pivot is the only thing sharpening the turn
		const float Yaw0 = Sim.S.HeadingYaw;
		Sim.Run(0.2f, 1.f, 0.f, false, false); // coast? keep speed high then brake down is slow -> use direct state
		Sim.S.HeadingYaw = 0.f;
		Sim.S.Velocity = FVector(450.f, 0.f, 0.f);
		Sim.S.Speed = 450.f;
		Sim.S.YawRateDeg = 0.f;
		Sim.S.LeanDeg = 0.f;
		for (int32 i = 0; i < 60; ++i) // 0.5 s of pivot
		{
			Sim.Step(1.f / 120.f, 0.f, 1.f, false, false, true);
		}
		AddInfo(FString::Printf(TEXT("low-speed pivot: yaw=%.1f speed=%.0f"), Sim.S.HeadingYaw, Sim.S.Speed));
		TestTrue(TEXT("low-speed pivot turns fast (> 100 deg in 0.5 s)"), Sim.S.HeadingYaw > 100.f);
		TestTrue(TEXT("pivot scrubs low-speed momentum"), Sim.S.Speed < 450.f && Sim.S.Speed >= 0.f);
		TestTrue(TEXT("low-speed pivot leans into the turn"), Sim.S.LeanDeg > 3.f);
	}

	// --- 14. Airborne (hop): momentum is carried untouched, steering only nudges yaw, no skid/grip/accel
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false); // top speed
		const float Yaw0 = Sim.S.HeadingYaw;
		const float Mag0 = Sim.S.Velocity.Size2D();
		Sim.S.bAirborne = true;
		Sim.Run(0.35f, 1.f, 1.f, false, true, false); // throttle + steer + skid key while airborne
		const float Turned = FRotator::NormalizeAxis(Sim.S.HeadingYaw - Yaw0);
		AddInfo(FString::Printf(TEXT("air 0.35 s: yaw=%.1f deg |v|=%.0f -> %.0f skid=%d slip=%.1f"), Turned, Mag0, Sim.S.Velocity.Size2D(), Sim.S.bSkidding ? 1 : 0, Sim.S.SlipAngleDeg));
		TestTrue(TEXT("airborne keeps momentum (speed magnitude)"), FMath::IsNearlyEqual(Sim.S.Velocity.Size2D(), Mag0, 3.f));
		TestTrue(TEXT("air steering turns the bike a little (>2 deg)"), Turned > 2.f);
		TestTrue(TEXT("air steering is limited (< 45 deg in 0.35 s)"), Turned < 45.f);
		TestFalse(TEXT("no skid can engage while airborne"), Sim.S.bSkidding);
		TestTrue(TEXT("no throttle accel while airborne"), Sim.S.Velocity.Size2D() <= Mag0 + 2.f);
		// back on the ground: normal rolling physics resumes (lateral grip pulls the slip back toward 0)
		const float SlipOnLanding = FMath::Abs(Sim.S.SlipAngleDeg);
		Sim.S.bAirborne = false;
		Sim.Run(0.5f, 1.f, 0.f, false, false);
		AddInfo(FString::Printf(TEXT("after landing 0.5 s: slip %.1f -> %.1f deg speed=%.0f"), SlipOnLanding, FMath::Abs(Sim.S.SlipAngleDeg), Sim.S.Speed));
		TestTrue(TEXT("ground grip resumes after landing"), FMath::Abs(Sim.S.SlipAngleDeg) < SlipOnLanding - 2.f);
		TestTrue(TEXT("rolling after landing works"), Sim.S.Speed > 500.f);
	}

	// --- 15. Regression: holding skid through the low-speed timeout cannot auto re-lock / chain / farm boosts
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		FVector Fwd = FRotator(0.f, Sim.S.HeadingYaw, 0.f).Vector();
		Fwd.Z = 0.f;
		Fwd.Normalize();
		Sim.S.Velocity = Fwd * 320.f;
		Sim.S.Speed = 320.f;
		int32 Entries = 0;
		int32 Exits = 0;
		bool bSawBoost = false;
		bool bPrevSkid = Sim.S.bSkidding;
		for (int32 i = 0; i < 150; ++i) // 1.25 s of holding the key with no throttle
		{
			Sim.Step(1.f / 120.f, 0.f, 1.f, false, true);
			if (!bPrevSkid && Sim.S.bSkidding)
			{
				++Entries;
			}
			if (bPrevSkid && !Sim.S.bSkidding)
			{
				++Exits;
			}
			bSawBoost |= Sim.S.bExitBoostFired || Sim.S.ExitBoostPending > 0.f;
			bPrevSkid = Sim.S.bSkidding;
		}
		AddInfo(FString::Printf(TEXT("low-speed held skid: entries=%d exits=%d boost=%d skidding=%d chain=%d speed=%.0f"), Entries, Exits, bSawBoost ? 1 : 0, Sim.S.bSkidding ? 1 : 0, Sim.S.SkidChain, Sim.S.Speed));
		TestEqual(TEXT("held skid locks once"), Entries, 1);
		TestEqual(TEXT("held skid exits once at the speed floor"), Exits, 1);
		TestFalse(TEXT("auto-timeout while held gives no exit boost"), bSawBoost);
		TestFalse(TEXT("held key cannot re-lock after the timeout"), Sim.S.bSkidding);
		TestEqual(TEXT("no chain from a held key"), Sim.S.SkidChain, 0);
	}

	// --- 16. Regression: CancelManeuvers (crash/pothole/traffic) clears the drift with no reward and latches the key off
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		Sim.Run(0.6f, 1.f, 1.f, false, true);
		TestTrue(TEXT("skid active before cancel"), Sim.S.bSkidding);
		const float SpeedBefore = Sim.S.Speed;
		SignatureBike::CancelManeuvers(Sim.S, Sim.T);
		TestFalse(TEXT("cancel ends the skid"), Sim.S.bSkidding);
		TestEqual(TEXT("cancel clears the chain"), Sim.S.SkidChain, 0);
		TestFalse(TEXT("cancel does not queue a boost"), Sim.S.ExitBoostPending > 0.f);
		Sim.Step(1.f / 120.f, 1.f, 1.f, false, true); // key still held
		TestFalse(TEXT("held key cannot re-lock right after a cancel"), Sim.S.bSkidding);
		TestFalse(TEXT("no exit event after a cancel"), Sim.S.bExitBoostFired);
		TestTrue(TEXT("no slingshot speed jump after a cancel"), Sim.S.Speed - SpeedBefore < 30.f);
		// releasing and pressing again is allowed once clean
		Sim.Step(1.f / 120.f, 1.f, 1.f, false, false);
		Sim.Step(1.f / 120.f, 1.f, 1.f, false, true);
		TestTrue(TEXT("fresh press re-locks after release"), Sim.S.bSkidding);
	}

	// --- 17. Skid entry is blended: grip and physics do not snap from rolling to locked in one frame
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		Sim.Step(1.f / 120.f, 1.f, 1.f, false, true);
		AddInfo(FString::Printf(TEXT("skid entry blend: blend=%.3f grip=%.2f"), Sim.S.SkidPhysicsBlend, Sim.S.LateralGrip));
		TestTrue(TEXT("skid physics blend starts low"), Sim.S.SkidPhysicsBlend < 0.25f);
		TestTrue(TEXT("lateral grip is still mostly rolling on the first skid frame"), Sim.S.LateralGrip > Sim.T.GripLateral * 0.7f);
		Sim.Run(0.8f, 1.f, 1.f, false, true);
		TestTrue(TEXT("skid physics blend settles near full"), Sim.S.SkidPhysicsBlend > 0.95f);
		TestTrue(TEXT("skid lateral grip settles near the skid value"), FMath::Abs(Sim.S.LateralGrip - Sim.T.SkidLateralGrip) < 0.2f);
	}

	// --- 18. Halo ring crossing helper: crossing inside the radius counts, outside / same side does not
	{
		const FVector Center(0.f, 0.f, 205.f);
		const FVector Normal(0.f, 1.f, 0.f);
		TestTrue(TEXT("halo: through the ring centre counts"), SignatureBike::TryCrossHalo(FVector(0.f, -100.f, 50.f), FVector(0.f, 100.f, 50.f), Center, Normal, 158.f));
		TestTrue(TEXT("halo: inside the trigger radius counts"), SignatureBike::TryCrossHalo(FVector(120.f, -100.f, 50.f), FVector(120.f, 100.f, 50.f), Center, Normal, 158.f));
		TestFalse(TEXT("halo: crossing outside the ring does not count"), SignatureBike::TryCrossHalo(FVector(180.f, -100.f, 50.f), FVector(180.f, 100.f, 50.f), Center, Normal, 158.f));
		TestFalse(TEXT("halo: staying on one side does not count"), SignatureBike::TryCrossHalo(FVector(0.f, -100.f, 50.f), FVector(0.f, -20.f, 50.f), Center, Normal, 158.f));
		const FVector RotNormal(1.f, 0.f, 0.f);
		TestTrue(TEXT("halo: rotated ring normal (x-facing) crossing counts"), SignatureBike::TryCrossHalo(FVector(-100.f, 40.f, 50.f), FVector(100.f, 40.f, 50.f), Center, RotNormal, 158.f));
		TestFalse(TEXT("halo: rotated ring normal (x-facing) lateral miss"), SignatureBike::TryCrossHalo(FVector(-100.f, 200.f, 50.f), FVector(100.f, 200.f, 50.f), Center, RotNormal, 158.f));
		TestTrue(TEXT("halo: vertical tolerance accepts rider at ring height"), SignatureBike::TryCrossHalo(FVector(0.f, -100.f, 190.f), FVector(0.f, 100.f, 190.f), Center, Normal, 158.f, 158.f));
		TestFalse(TEXT("halo: vertical tolerance rejects passing underneath a ramp/air ring"), SignatureBike::TryCrossHalo(FVector(0.f, -100.f, 20.f), FVector(0.f, 100.f, 20.f), Center, Normal, 158.f, 158.f));
	}

	// --- 19. Priority Delivery raises the speed ceiling without changing handling
	{
		FBikeSim Sim;
		Sim.S.bPriorityActive = true;
		Sim.Step(1.f / 120.f, 1.f, 0.f, false, false);
		AddInfo(FString::Printf(TEXT("priority ceiling: effective=%.0f base=%.0f"), Sim.S.EffectiveMaxSpeed, Sim.T.MaxSpeed));
		TestTrue(TEXT("priority raises the effective speed ceiling"), Sim.S.EffectiveMaxSpeed > Sim.T.MaxSpeed * 1.07f);
		TestTrue(TEXT("normal acceleration stays intact under priority"), Sim.S.Speed > 0.f);
	}

	// --- 19b. Wheelie Rush (3-loop streak): +30% ceiling on top of Priority, snap kick reaches the halo cap
	{
		FBikeSim Sim;
		Sim.Run(8.f, 1.f, 0.f, false, false); // full pedalling momentum -> 1675 ceiling
		const float BaseCeil = Sim.S.EffectiveMaxSpeed;
		Sim.S.bPriorityActive = true;
		Sim.S.WheelieFactor = 1.30f;
		Sim.Step(1.f / 120.f, 1.f, 0.f, false, false);
		const float WheelieCeil = Sim.S.EffectiveMaxSpeed;
		const float ExpectCeil = BaseCeil * Sim.T.PrioritySpeedFactor * 1.30f;
		AddInfo(FString::Printf(TEXT("wheelie rush: base=%.0f wheelie=%.0f expect=%.0f"), BaseCeil, WheelieCeil, ExpectCeil));
		TestTrue(TEXT("wheelie rush stacks +30% on top of priority"), FMath::Abs(WheelieCeil - ExpectCeil) < 2.f);
		// The milestone ring's boost plus the wheelie kick must reach the (halo) overspeed cap.
		const float Kick = Sim.T.HaloBoostSpeed + 420.f;
		Sim.S.HaloBoostPending = Kick;
		Sim.S.HaloBoostRate = Kick / FMath::Max(Sim.T.HaloBoostDuration, 0.02f);
		Sim.S.HaloBoostTime = Sim.T.HaloBoostOverspeedTime;
		Sim.Run(0.22f, 1.f, 0.f, false, false);
		const float Cap = WheelieCeil * Sim.T.HaloBoostOverspeedFactor;
		AddInfo(FString::Printf(TEXT("wheelie halo cap: speed=%.0f cap=%.0f"), Sim.S.Speed, Cap));
		TestTrue(TEXT("wheelie rush reaches its boosted halo cap"), Sim.S.Speed >= Cap - 2.f);
		TestTrue(TEXT("wheelie rush top speed clears the cruiser's 2300 cap"), Sim.S.Speed > 2300.f);
	}

	// --- 20. Vehicle knockback can throw the bike backward faster than normal reverse, then coast back
	{
		FBikeSim Sim;
		Sim.S.HeadingYaw = 0.f;
		Sim.S.Velocity = FVector(-1200.f, 0.f, 0.f);
		Sim.Step(1.f / 120.f, 0.f, 0.f, false, false);
		AddInfo(FString::Printf(TEXT("knockback reverse: speed=%.0f reverseCap=%.0f"), Sim.S.Speed, Sim.T.ReverseSpeed));
		TestTrue(TEXT("vehicle knockback can push the bike backward past reverse speed"), Sim.S.Speed < -Sim.T.ReverseSpeed - 100.f);
		Sim.Run(6.f, 0.f, 0.f, false, false);
		TestTrue(TEXT("knockback slide decays back inside the normal reverse cap"), Sim.S.Speed >= -Sim.T.ReverseSpeed - 1.f);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
