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

	// ---------------- steering input smoothing (keyboard: quick attack, softer release)
	const bool bPressingDeeper = FMath::Abs(SteerIn) > FMath::Abs(S.SteerSmoothed) && (SteerIn * S.SteerSmoothed >= 0.f);
	const float SteerResp = bPressingDeeper ? T.SteerAttack : T.SteerRelease;
	S.SteerSmoothed = FMath::FInterpTo(S.SteerSmoothed, SteerIn, Dt, SteerResp);

	// ---------------- decompose velocity in the current heading frame
	FVector Fwd = ForwardFromYaw(S.HeadingYaw);
	FVector Right = RightFromYaw(S.HeadingYaw);
	float Vf = FVector::DotProduct(S.Velocity, Fwd);
	float Vl = FVector::DotProduct(S.Velocity, Right);
	const float AbsVf = FMath::Abs(Vf);
	const float SlipBeforeDeg = FMath::RadiansToDegrees(FMath::Atan2(FMath::Abs(Vl), FMath::Abs(Vf)));

	// ---------------- skid state: rear lock (forward only) + chains + perfect-drift bookkeeping
	const bool bWantSkid = !S.bAirborne && bSkidKey && Vf > T.SkidLockMinSpeed;
	if (!S.bSkidding && bWantSkid)
	{
		// Entering a skid: chain it if it follows the previous exit quickly enough.
		const bool bChained = S.SkidChain > 0 && S.SkidChainTimer <= T.ChainWindow;
		S.SkidChain = bChained ? FMath::Min(S.SkidChain + 1, FMath::Max(1, T.MaxSkidChain)) : 1;
		S.SkidChainTimer = 0.f;
		S.PerfectDriftTime = 0.f;
		S.bPerfectDrift = false;
		S.bSkidEntryFired = true;
		S.bChainEntryFired = bChained;
	}
	if (S.bSkidding && !bWantSkid)
	{
		// Grip is back: reward a committed slide with a slingshot (bigger when chained / perfect).
		// Hopping out of a skid is not a clean exit: no boost, chain resets.
		if (!S.bAirborne && SlipBeforeDeg >= T.SkidExitMinSlipDeg && Vf > 0.f)
		{
			float Boost = T.SkidExitBoost * (1.f + T.ChainBoostStep * FMath::Max(0, S.SkidChain - 1));
			const bool bPerfect = S.PerfectDriftTime >= T.PerfectDriftMinTime;
			if (bPerfect)
			{
				Boost += T.PerfectExitBoost;
			}
			S.ExitBoostPending = Boost;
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

	// ---------------- yaw with inertia; skids resist turning, pivots snap around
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
	else if (S.bSkidding)
	{
		// Locked rear: low max yaw rate, slow build-up (see SkidYawResponse).
		TargetYawRate = S.SteerSmoothed * T.SkidYawRateDeg;
		YawResp = T.SkidYawResponse;
	}
	else if (AbsVf > 1.f)
	{
		const float SpeedT = FMath::Clamp(AbsVf / FMath::Max(T.MaxSpeed, 1.f), 0.f, 1.f);
		float MaxRate = FMath::Lerp(T.YawRateLowSpeedDeg, T.YawRateTopSpeedDeg, SpeedT);
		MaxRate *= FMath::Clamp(AbsVf / FMath::Max(T.YawFullAuthoritySpeed, 1.f), 0.f, 1.f);
		const float Dir = (Vf >= 0.f) ? 1.f : -T.ReverseSteerMult; // physical reverse steering
		TargetYawRate = S.SteerSmoothed * MaxRate * Dir;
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

	// ---------------- lateral grip: rolling high, locked rear slides with a soft angle clamp, pivot grips
	float LateralGrip = T.GripLateral;
	if (S.bAirborne)
	{
		LateralGrip = 0.f; // no ground contact: momentum is carried untouched
	}
	else if (S.bSkidding)
	{
		const float Over = AbsSlipDeg - T.MaxSkidAngleDeg;
		const float Bite = FMath::Clamp(Over / FMath::Max(T.SkidAngleClampRange, 1.f), 0.f, 1.f);
		LateralGrip = FMath::Lerp(T.SkidLateralGrip, T.GripLateral, Bite);
	}
	else if (S.bPivoting)
	{
		LateralGrip = T.GripLateral * FMath::Max(0.1f, T.PivotGripMult);
	}
	S.LateralGrip = LateralGrip;
	Vl *= FMath::Exp(-LateralGrip * Dt);

	// ---------------- longitudinal: pedal / brake / coast / reverse / skid scrub / pivot scrub
	if (S.ExitBoostPending > 0.f && !S.bSkidding)
	{
		if (Vf > 0.f)
		{
			const float OverspeedCap = T.MaxSpeed * FMath::Max(1.f, T.MaxOverspeedFactor);
			Vf = FMath::Min(OverspeedCap, Vf + S.ExitBoostPending);
		}
		S.ExitBoostPending = 0.f;
	}

	if (S.bAirborne)
	{
		// no ground forces in the air (no pedal, brake, coast or skid scrub)
	}
	else if (S.bSkidding)
	{
		// No pedalling while the rear is locked: the fixed gear is frozen to the wheel.
		const float SlipFactor = FMath::Sin(FMath::DegreesToRadians(FMath::Min(AbsSlipDeg, 89.f)));
		float Decel = T.SkidDecel + T.SkidSlipDecel * SlipFactor;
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
		else if (Vf < T.MaxSpeed)
		{
			Vf = FMath::Min(T.MaxSpeed, Vf + T.Accel * Throttle * Dt);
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

	// slingshot overspeed above MaxSpeed bleeds back down
	if (Vf > T.MaxSpeed)
	{
		Vf = FMath::Max(T.MaxSpeed, Vf - T.OverspeedDecay * Dt);
	}
	Vf = FMath::Clamp(Vf, -T.ReverseSpeed, T.MaxSpeed * FMath::Max(1.f, T.MaxOverspeedFactor));

	S.Velocity = Fwd * Vf + Right * Vl;
	// settle to a true standstill only when coasting: throttle/brake must be able to pull away
	// from zero even at very small frame times (the old deadzone ate reverse acceleration at high FPS).
	if (Throttle <= 0.f && !bBrake && !S.bPivoting && !S.bAirborne && S.Velocity.SizeSquared2D() < 4.f)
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
	// --- 1. Acceleration reaches top speed in a sane time
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false);
		TestTrue(TEXT("accelerates past 1500 cm/s in 2 s"), Sim.S.Speed > 1500.f);
		TestTrue(TEXT("heading stays straight"), FMath::Abs(Sim.S.HeadingYaw) < 0.01f);
		Sim.Run(2.f, 1.f, 0.f, false, false);
		TestTrue(TEXT("tops out at MaxSpeed"), FMath::IsNearlyEqual(Sim.S.Speed, Sim.T.MaxSpeed, 1.f));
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

	// --- 3. Normal sharp turn: quick, and the bike leans sideways into the turn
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
		TestTrue(TEXT("normal turn is sharp (>= 120 deg in 1 s at top speed)"), Turned > 120.f);
		TestTrue(TEXT("bike leans right into a right turn"), Sim.S.LeanDeg > 15.f);
		TestTrue(TEXT("lean is capped"), MaxAbsLean <= Sim.T.LeanMaxDeg + 0.01f);
	}

	// --- 4. Skid resists turning compared to a rolling turn
	{
		FBikeSim Skid;
		Skid.Run(2.f, 1.f, 0.f, false, false); // top speed
		const float SpeedAtEntry = Skid.S.Speed;
		const float Yaw0 = Skid.S.HeadingYaw;
		float MaxYawRate = 0.f;
		for (int32 i = 0; i < 120; ++i) // 1 s of skid + full right steer
		{
			Skid.Step(1.f / 120.f, 1.f, 1.f, false, true);
			MaxYawRate = FMath::Max(MaxYawRate, FMath::Abs(Skid.S.YawRateDeg));
		}
		const float Turned = FMath::Abs(FRotator::NormalizeAxis(Skid.S.HeadingYaw - Yaw0));
		AddInfo(FString::Printf(TEXT("skid 1 s: yaw=%.1f deg yawRate=%.1f deg/s slip=%.1f deg lean=%.1f deg speed=%.0f -> %.0f"),
			Turned, Skid.S.YawRateDeg, Skid.S.SlipAngleDeg, Skid.S.LeanDeg, SpeedAtEntry, Skid.S.Speed));
		TestTrue(TEXT("skid engages"), Skid.S.bSkidding);
		TestTrue(TEXT("skid yaw rate stays low"), MaxYawRate <= Skid.T.SkidYawRateDeg + 0.5f);
		TestTrue(TEXT("skid turns much less than a rolling turn (<= 110 deg in 1 s)"), Turned < 110.f);
		TestTrue(TEXT("skid builds a big slide angle"), FMath::Abs(Skid.S.SlipAngleDeg) > 35.f);
		TestTrue(TEXT("bike leans into the slide"), Skid.S.LeanDeg > 12.f);
		const float ExitSpeedMag = Skid.S.Velocity.Size2D();
		AddInfo(FString::Printf(TEXT("skid exit size=%.0f (%.0f%%)"), ExitSpeedMag, 100.f * ExitSpeedMag / SpeedAtEntry));
		TestTrue(TEXT("skid scrubs speed but keeps momentum"), ExitSpeedMag < SpeedAtEntry && ExitSpeedMag > SpeedAtEntry * 0.6f);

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
		Sim.Run(0.7f, 1.f, 1.f, false, true); // skid #1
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

	// --- 9. Slingshot overspeed: the exit boost may push past MaxSpeed, then bleeds back down
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false); // top speed
		// place the bike mid-slide (heading +X, velocity angled ~16 deg to the right), chained once
		Sim.S.HeadingYaw = 0.f;
		Sim.S.Velocity = FVector(1700.f, -500.f, 0.f);
		Sim.S.bSkidding = true;
		Sim.S.SkidBlend = 1.f;
		Sim.S.SkidChain = 2;
		Sim.Step(1.f / 120.f, 1.f, 0.f, false, false); // release
		AddInfo(FString::Printf(TEXT("overspeed: exit boost=%.0f speed=%.0f (MaxSpeed %.0f)"), Sim.S.LastExitBoost, Sim.S.Speed, Sim.T.MaxSpeed));
		TestTrue(TEXT("slingshot overspeeds past MaxSpeed"), Sim.S.Speed > Sim.T.MaxSpeed + 10.f);
		TestTrue(TEXT("overspeed stays under the cap"), Sim.S.Speed <= Sim.T.MaxSpeed * Sim.T.MaxOverspeedFactor + 0.01f);
		Sim.Run(1.2f, 1.f, 0.f, false, false);
		TestTrue(TEXT("overspeed bleeds back to MaxSpeed"), Sim.S.Speed <= Sim.T.MaxSpeed + 0.5f);
	}

	// --- 10. PERFECT drift: holding the slip inside the sweet spot arms a bigger exit boost
	{
		FBikeSim Sim;
		Sim.Run(2.f, 1.f, 0.f, false, false); // top speed
		bool bArmed = false;
		float SkidTime = 0.f;
		for (int32 i = 0; i < 240 && !bArmed; ++i)
		{
			Sim.Step(1.f / 120.f, 1.f, 1.f, false, true);
			SkidTime += 1.f / 120.f;
			bArmed = Sim.S.bPerfectDrift;
		}
		AddInfo(FString::Printf(TEXT("perfect: armed=%d at t=%.2fs time=%.2fs slip=%.1f speed=%.0f"), bArmed ? 1 : 0, SkidTime, Sim.S.PerfectDriftTime, Sim.S.SlipAngleDeg, Sim.S.Speed));
		TestTrue(TEXT("perfect drift arms inside the slip window"), bArmed);
		TestTrue(TEXT("perfect drift flag set"), Sim.S.bPerfectDrift);
		const float SpeedBeforeExit = Sim.S.Speed;
		Sim.Step(1.f / 120.f, 1.f, 1.f, false, false); // release
		AddInfo(FString::Printf(TEXT("perfect: exit boost=%.0f perfect=%d speed=%.0f -> %.0f"), Sim.S.LastExitBoost, Sim.S.bPerfectExitFired ? 1 : 0, SpeedBeforeExit, Sim.S.Speed));
		TestTrue(TEXT("perfect exit fires"), Sim.S.bPerfectExitFired);
		TestTrue(TEXT("perfect exit boost includes the bonus"), Sim.S.LastExitBoost >= Sim.T.SkidExitBoost + Sim.T.PerfectExitBoost - 0.01f);
		TestTrue(TEXT("perfect exit speeds the bike up"), Sim.S.Speed > SpeedBeforeExit + 100.f);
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
		TestTrue(TEXT("pivot turns roughly a half-circle per press (>= 110 deg)"), Turned > 110.f);
		TestTrue(TEXT("pivot does not over-rotate (< 210 deg)"), Turned < 210.f);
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
		Sim.S.Velocity = FVector(550.f, 0.f, 0.f);
		Sim.S.Speed = 550.f;
		Sim.S.YawRateDeg = 0.f;
		Sim.S.LeanDeg = 0.f;
		for (int32 i = 0; i < 60; ++i) // 0.5 s of pivot
		{
			Sim.Step(1.f / 120.f, 0.f, 1.f, false, false, true);
		}
		AddInfo(FString::Printf(TEXT("low-speed pivot: yaw=%.1f speed=%.0f"), Sim.S.HeadingYaw, Sim.S.Speed));
		TestTrue(TEXT("low-speed pivot turns fast (> 100 deg in 0.5 s)"), Sim.S.HeadingYaw > 100.f);
		TestTrue(TEXT("pivot scrubs low-speed momentum"), Sim.S.Speed < 550.f && Sim.S.Speed >= 0.f);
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
		TestTrue(TEXT("air steering turns the bike a little (>4 deg)"), Turned > 4.f);
		TestTrue(TEXT("air steering is limited (< 45 deg in 0.35 s)"), Turned < 45.f);
		TestFalse(TEXT("no skid can engage while airborne"), Sim.S.bSkidding);
		TestTrue(TEXT("no throttle accel while airborne"), Sim.S.Speed <= 1900.f + 1.f);
		// back on the ground: normal rolling physics resumes (lateral grip pulls the slip back toward 0)
		const float SlipOnLanding = FMath::Abs(Sim.S.SlipAngleDeg);
		Sim.S.bAirborne = false;
		Sim.Run(0.5f, 1.f, 0.f, false, false);
		AddInfo(FString::Printf(TEXT("after landing 0.5 s: slip %.1f -> %.1f deg speed=%.0f"), SlipOnLanding, FMath::Abs(Sim.S.SlipAngleDeg), Sim.S.Speed));
		TestTrue(TEXT("ground grip resumes after landing"), FMath::Abs(Sim.S.SlipAngleDeg) < SlipOnLanding - 2.f);
		TestTrue(TEXT("rolling after landing works"), Sim.S.Speed > 500.f);
	}

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
