// Copyright (c) dblab. Signature Required.

#include "SignatureMobile.h"

#include <atomic>
#include <cstring>

#if PLATFORM_WASM
#include <emscripten/emscripten.h>
#endif

namespace
{
	std::atomic<int32> GTouchPrimary{0};
	std::atomic<int32> GPortrait{0};
	std::atomic<int32> GHidden{0};
	std::atomic<int32> GTiltStatus{0};
	std::atomic<int32> GHasTiltSample{0};
	std::atomic<uint32> GTiltPushCount{0};
	std::atomic<uint32> GBetaBits{0};
	std::atomic<uint32> GGammaBits{0};
	std::atomic<uint32> GAngleBits{0};
	std::atomic<uint32> GCssWBits{0};
	std::atomic<uint32> GCssHBits{0};
	std::atomic<uint32> GSafeLBits{0};
	std::atomic<uint32> GSafeTBits{0};
	std::atomic<uint32> GSafeRBits{0};
	std::atomic<uint32> GSafeBBits{0};
	std::atomic<uint32> GPauseRequests{0};
	std::atomic<int32> GTestBridgeActive{0};

	std::atomic<uint32> FloatBits(float V)
	{
		uint32 Bits = 0;
		std::memcpy(&Bits, &V, sizeof(Bits));
		return Bits;
	}

	float BitsFloat(uint32 Bits)
	{
		float V = 0.f;
		std::memcpy(&V, &Bits, sizeof(V));
		return V;
	}

	void StoreFloat(std::atomic<uint32>& Slot, float V)
	{
		Slot.store(FloatBits(V), std::memory_order_relaxed);
	}

	float LoadFloat(const std::atomic<uint32>& Slot)
	{
		return BitsFloat(Slot.load(std::memory_order_relaxed));
	}

	FBox2D MakeBox(float X, float Y, float W, float H)
	{
		return FBox2D(FVector2D(X, Y), FVector2D(X + FMath::Max(W, 0.f), Y + FMath::Max(H, 0.f)));
	}

	FBox2D CssBox(float X, float Y, float W, float H, float K)
	{
		return MakeBox(X * K, Y * K, W * K, H * K);
	}

	void AddButton(TArray<FSignatureTouchButtonRect>& Out, ESignatureTouchButton Button, const FBox2D& Rect)
	{
		FSignatureTouchButtonRect Entry;
		Entry.Button = Button;
		Entry.Rect = Rect;
		Out.Add(Entry);
	}
}

// ============================================================================ page bridge (C exports)

#if PLATFORM_WASM
extern "C"
{
	/** Called from intro.js whenever touch capability, portrait/hidden flags, tilt status or safe-area metrics change. */
	EMSCRIPTEN_KEEPALIVE void SignatureMobile_SetState(int32 bTouchPrimary, int32 bPortrait, int32 bHidden, float SafeL, float SafeT, float SafeR, float SafeB, float CssW, float CssH, int32 TiltStatus)
	{
		GTouchPrimary.store(bTouchPrimary ? 1 : 0, std::memory_order_relaxed);
		GPortrait.store(bPortrait ? 1 : 0, std::memory_order_relaxed);
		GHidden.store(bHidden ? 1 : 0, std::memory_order_relaxed);
		GTiltStatus.store(TiltStatus, std::memory_order_relaxed);
		StoreFloat(GSafeLBits, SafeL);
		StoreFloat(GSafeTBits, SafeT);
		StoreFloat(GSafeRBits, SafeR);
		StoreFloat(GSafeBBits, SafeB);
		StoreFloat(GCssWBits, CssW);
		StoreFloat(GCssHBits, CssH);
	}

	/** Latest deviceorientation sample + controller state from the page. Called at sensor rate on the main thread. */
	EMSCRIPTEN_KEEPALIVE void SignatureMobile_SetTilt(float BetaDeg, float GammaDeg, float ScreenAngleDeg, int32 TiltStatus)
	{
		StoreFloat(GBetaBits, BetaDeg);
		StoreFloat(GGammaBits, GammaDeg);
		StoreFloat(GAngleBits, ScreenAngleDeg);
		GTiltStatus.store(TiltStatus, std::memory_order_relaxed);
		GHasTiltSample.store(1, std::memory_order_relaxed);
		GTiltPushCount.fetch_add(1, std::memory_order_relaxed);
	}

	/** Page asks for a pause (portrait rotation, tab hidden, touch-device window blur). Consumed on the next game tick. */
	EMSCRIPTEN_KEEPALIVE void SignatureMobile_RequestPause()
	{
		GPauseRequests.fetch_add(1, std::memory_order_relaxed);
	}
}
#endif

namespace SignatureMobile
{
	FState ReadState()
	{
		FState S;
		S.bTouchPrimary = GTouchPrimary.load(std::memory_order_relaxed) != 0;
		S.bPortrait = GPortrait.load(std::memory_order_relaxed) != 0;
		S.bHidden = GHidden.load(std::memory_order_relaxed) != 0;
		S.TiltStatus = GTiltStatus.load(std::memory_order_relaxed);
		S.bHasTiltSample = GHasTiltSample.load(std::memory_order_relaxed) != 0;
		S.BetaDeg = LoadFloat(GBetaBits);
		S.GammaDeg = LoadFloat(GGammaBits);
		S.ScreenAngleDeg = LoadFloat(GAngleBits);
		S.TiltPushCount = GTiltPushCount.load(std::memory_order_relaxed);
		S.CssW = LoadFloat(GCssWBits);
		S.CssH = LoadFloat(GCssHBits);
		S.SafeCss = FVector4(LoadFloat(GSafeLBits), LoadFloat(GSafeTBits), LoadFloat(GSafeRBits), LoadFloat(GSafeBBits));
		return S;
	}

	uint32 ConsumePauseRequests()
	{
		return static_cast<uint32>(GPauseRequests.exchange(0, std::memory_order_relaxed));
	}

	void NotifyPausedForWeb(bool bPaused)
	{
#if PLATFORM_WASM
		MAIN_THREAD_EM_ASM({
			if (typeof window !== 'undefined' && typeof window.__srMobileSetPaused === 'function')
			{
				window.__srMobileSetPaused($0 ? 1 : 0);
			}
		}, bPaused ? 1 : 0);
#else
		(void)bPaused;
#endif
	}

	void SetStateForTests(bool bTouchPrimary, bool bPortrait, bool bHidden, float CssW, float CssH, const FVector4& SafeCss)
	{
		GTestBridgeActive.store(1, std::memory_order_relaxed);
		GTouchPrimary.store(bTouchPrimary ? 1 : 0, std::memory_order_relaxed);
		GPortrait.store(bPortrait ? 1 : 0, std::memory_order_relaxed);
		GHidden.store(bHidden ? 1 : 0, std::memory_order_relaxed);
		StoreFloat(GCssWBits, CssW);
		StoreFloat(GCssHBits, CssH);
		StoreFloat(GSafeLBits, static_cast<float>(SafeCss.X));
		StoreFloat(GSafeTBits, static_cast<float>(SafeCss.Y));
		StoreFloat(GSafeRBits, static_cast<float>(SafeCss.Z));
		StoreFloat(GSafeBBits, static_cast<float>(SafeCss.W));
	}

	void SetTiltForTests(int32 Status, bool bHasSample, float BetaDeg, float GammaDeg, float ScreenAngleDeg)
	{
		GTestBridgeActive.store(1, std::memory_order_relaxed);
		GTiltStatus.store(Status, std::memory_order_relaxed);
		if (bHasSample)
		{
			StoreFloat(GBetaBits, BetaDeg);
			StoreFloat(GGammaBits, GammaDeg);
			StoreFloat(GAngleBits, ScreenAngleDeg);
			GHasTiltSample.store(1, std::memory_order_relaxed);
			GTiltPushCount.fetch_add(1, std::memory_order_relaxed);
		}
	}

	void ResetForTests()
	{
		GTestBridgeActive.store(0, std::memory_order_relaxed);
		GTouchPrimary.store(0, std::memory_order_relaxed);
		GPortrait.store(0, std::memory_order_relaxed);
		GHidden.store(0, std::memory_order_relaxed);
		GTiltStatus.store(0, std::memory_order_relaxed);
		GHasTiltSample.store(0, std::memory_order_relaxed);
		GTiltPushCount.store(0, std::memory_order_relaxed);
		StoreFloat(GBetaBits, 0.f);
		StoreFloat(GGammaBits, 0.f);
		StoreFloat(GAngleBits, 0.f);
		StoreFloat(GCssWBits, 0.f);
		StoreFloat(GCssHBits, 0.f);
		StoreFloat(GSafeLBits, 0.f);
		StoreFloat(GSafeTBits, 0.f);
		StoreFloat(GSafeRBits, 0.f);
		StoreFloat(GSafeBBits, 0.f);
		GPauseRequests.store(0, std::memory_order_relaxed);
	}
}

// ============================================================================ tilt filter

void FSignatureTiltFilter::Reset()
{
	Steer = 0.f;
	RawRollDeg = 0.f;
	bCalibrated = false;
	bHaveSample = false;
	NeutralRollDeg = 0.f;
	CalibratedAngleDeg = -999.f;
}

void FSignatureTiltFilter::RequestRecalibrate()
{
	// Do not zero Steer here: the next valid sample captures neutral and the smoothing settles from where it was.
	bCalibrated = false;
}

float FSignatureTiltFilter::ComputeRollDeg(float BetaDeg, float GammaDeg, float ScreenAngleDeg)
{
	// Gravity in device coordinates (x = natural right, y = natural top, z = out of the screen):
	// R = Rz(alpha) Rx(beta) Ry(gamma), gravity world = (0, 0, -1), so g_dev = R^T * (0,0,-1).
	// alpha (yaw / compass) drops out, which is what makes this stable without a magnetometer.
	const float Beta = FMath::DegreesToRadians(BetaDeg);
	const float Gamma = FMath::DegreesToRadians(GammaDeg);
	const float SinB = FMath::Sin(Beta), CosB = FMath::Cos(Beta);
	const float SinG = FMath::Sin(Gamma), CosG = FMath::Cos(Gamma);
	const float Gx = SinG * CosB;
	const float Gy = -SinB;

	// Remap onto the screen's right/up axes for the current orientation angle.
	const float Angle = FMath::DegreesToRadians(ScreenAngleDeg);
	const float SinA = FMath::Sin(Angle), CosA = FMath::Cos(Angle);
	const float Lateral = Gx * CosA - Gy * SinA; // along screen right
	const float Down = -(Gx * SinA + Gy * CosA); // along screen down

	// Roll of gravity in the screen plane: 0 upright, positive when the right side is lower (steer right).
	return FMath::RadiansToDegrees(FMath::Atan2(Lateral, Down));
}

void FSignatureTiltFilter::TickNoSample(float Dt)
{
	bHaveSample = false;
	Steer = FMath::FInterpTo(Steer, 0.f, FMath::Max(0.f, Dt), Response);
}

void FSignatureTiltFilter::Tick(float Dt, float BetaDeg, float GammaDeg, float ScreenAngleDeg, bool bHasSample)
{
	if (!bHasSample)
	{
		TickNoSample(Dt);
		return;
	}

	RawRollDeg = ComputeRollDeg(BetaDeg, GammaDeg, ScreenAngleDeg);
	if (!bCalibrated || FMath::Abs(ScreenAngleDeg - CalibratedAngleDeg) > 5.f)
	{
		// First sample, or the player rotated the phone 180 degrees: capture the held angle as neutral.
		NeutralRollDeg = RawRollDeg;
		CalibratedAngleDeg = ScreenAngleDeg;
		bCalibrated = true;
	}
	bHaveSample = true;

	float Offset = RawRollDeg - NeutralRollDeg;
	// atan2 wraps at +/-180; keep nearest-equivalent angle for small deltas around a neutral close to the wrap.
	if (Offset > 180.f)
	{
		Offset -= 360.f;
	}
	else if (Offset < -180.f)
	{
		Offset += 360.f;
	}

	const float Mag = FMath::Abs(Offset);
	const float Dead = FMath::Clamp(DeadzoneDeg, 0.f, FullLockDeg - 1.f);
	float Target = 0.f;
	if (Mag > Dead)
	{
		const float T = FMath::Clamp((Mag - Dead) / FMath::Max(1.f, FullLockDeg - Dead), 0.f, 1.f);
		Target = FMath::Sign(Offset) * T;
	}
	Steer = FMath::FInterpTo(Steer, Target, FMath::Max(0.f, Dt), Response);
}

// ============================================================================ touch layout

namespace SignatureTouchUI
{
	FSignatureTouchMetrics MakeMetrics(float CanvasW, float CanvasH)
	{
		const SignatureMobile::FState S = SignatureMobile::ReadState();
		FSignatureTouchMetrics M;
		M.W = FMath::Max(0.f, CanvasW);
		M.H = FMath::Max(0.f, CanvasH);
		M.CssW = S.CssW;
		M.CssH = S.CssH;
		M.K = 1.f;
		if (M.CssW > 1.f && M.CssH > 1.f && M.W > 1.f)
		{
			const float ScaleW = M.W / M.CssW;
			const float ScaleH = M.H / M.CssH;
			// Touch-dpr is integral (1 or 2, at most 3 on a very dense device); keep a sanity band.
			M.K = FMath::Clamp(FMath::Min(ScaleW, ScaleH), 1.f, 4.f);
		}
		if (M.CssW <= 1.f || M.CssH <= 1.f)
		{
			M.CssW = M.W / M.K;
			M.CssH = M.H / M.K;
		}
		M.SafeL = FMath::Clamp(static_cast<float>(S.SafeCss.X), 0.f, 200.f);
		M.SafeT = FMath::Clamp(static_cast<float>(S.SafeCss.Y), 0.f, 200.f);
		M.SafeR = FMath::Clamp(static_cast<float>(S.SafeCss.Z), 0.f, 200.f);
		M.SafeB = FMath::Clamp(static_cast<float>(S.SafeCss.W), 0.f, 200.f);
		return M;
	}

	void BuildRideButtons(const FSignatureTouchMetrics& M, bool bTiltActive, TArray<FSignatureTouchButtonRect>& Out)
	{
		Out.Reset();
		if (M.W <= 0.f || M.H <= 0.f)
		{
			return;
		}
		const float K = M.K;
		const float Bottom = M.CssH - M.SafeB - 14.f;

		// ---- right-thumb action cluster: SKID is the anchor; HOP bottom-left, BRAKE above HOP, LOOK above SKID.
		const float Skid = FMath::Clamp(M.CssW * 0.104f, 76.f, 96.f);
		const float Small = FMath::Clamp(M.CssW * 0.076f, 58.f, 72.f);
		const float Gap = 10.f;
		const float SkidX = M.CssW - M.SafeR - 14.f - Skid;
		const float SkidY = Bottom - Skid;
		const float HopX = SkidX - Gap - Small;
		const float HopY = Bottom - Small;
		const float BrakeH = 54.f;
		const float BrakeY = HopY - Gap - BrakeH;
		const float LookH = 44.f;
		const float LookY = SkidY - Gap - LookH;

		AddButton(Out, ESignatureTouchButton::Skid, CssBox(SkidX, SkidY, Skid, Skid, K));
		AddButton(Out, ESignatureTouchButton::Hop, CssBox(HopX, HopY, Small, Small, K));
		AddButton(Out, ESignatureTouchButton::Brake, CssBox(HopX, BrakeY, Small, BrakeH, K));
		AddButton(Out, ESignatureTouchButton::LookBack, CssBox(SkidX, LookY, Skid, LookH, K));

		// ---- left thumb: steering rocker, or RECENTER when tilt steering is live.
		if (bTiltActive)
		{
			const float RW = FMath::Clamp(M.CssW * 0.18f, 126.f, 168.f);
			const float RH = 54.f;
			AddButton(Out, ESignatureTouchButton::Recenter, CssBox(M.SafeL + 14.f, Bottom - RH, RW, RH, K));
		}
		else
		{
			const float PadW = FMath::Clamp(M.CssW * 0.115f, 82.f, 112.f);
			const float PadH = FMath::Clamp(M.CssH * 0.22f, 78.f, 98.f);
			const float CenterGap = 8.f;
			const float X0 = M.SafeL + 14.f;
			const float TotalW = PadW * 2.f + CenterGap;
			const float Y0 = Bottom - PadH;
			const float Mid = X0 + TotalW * 0.5f;
			AddButton(Out, ESignatureTouchButton::SteerLeft, MakeBox(X0 * K, Y0 * K, (Mid - X0) * K, PadH * K));
			AddButton(Out, ESignatureTouchButton::SteerRight, MakeBox(Mid * K, Y0 * K, (X0 + TotalW - Mid) * K, PadH * K));
		}

		// ---- top-centre pause (clear of the right HUD column and both thumb rests).
		const float PauseW = 52.f;
		const float PauseH = 44.f;
		AddButton(Out, ESignatureTouchButton::Pause, CssBox(M.CssW * 0.5f - PauseW * 0.5f, M.SafeT + 8.f, PauseW, PauseH, K));
	}

	FSignatureOverlayTouchLayout BuildOverlayLayout(const FSignatureTouchMetrics& M, ESignatureTouchScreen Screen)
	{
		FSignatureOverlayTouchLayout L;
		const float K = M.K;
		const float AvailW = FMath::Max(280.f, M.CssW - M.SafeL - M.SafeR - 24.f);
		const float AvailH = FMath::Max(200.f, M.CssH - M.SafeT - M.SafeB - 20.f);
		const float ActionH = 50.f;
		const float Gap = 10.f;
		const float CardW = FMath::Min(AvailW, 760.f);
		const float CardH = FMath::Clamp(AvailH - ActionH - Gap, 190.f, 300.f);
		const float GroupH = CardH + Gap + ActionH;
		const float Top = M.SafeT + 10.f + FMath::Max(0.f, (AvailH - GroupH) * 0.5f);
		const float Left = M.SafeL + 12.f + (AvailW - CardW) * 0.5f;

		L.Card = CssBox(Left, Top, CardW, CardH, K);
		const float MainW = CardW * 0.62f;
		const float Pad = FMath::Clamp(CardW * 0.036f, 16.f, 24.f);
		L.Pad = Pad * K;
		L.Main = CssBox(Left, Top, MainW, CardH, K);
		L.Stub = CssBox(Left + MainW, Top, CardW - MainW, CardH, K);
		L.Actions = CssBox(Left, Top + CardH + Gap, CardW, ActionH, K);
		L.Pod = CssBox(Left + Pad, Top + CardH - Pad - 78.f, MainW - Pad * 2.f, 78.f, K);
		return L;
	}

	void GetPodButtonRects(const FBox2D& Pod, float K, FBox2D& OutNext, FBox2D& OutMode)
	{
		const float BtnW = 66.f * K;
		const float BtnH = 44.f * K;
		const float Gap = 6.f * K;
		const float Pad = 10.f * K;
		const float Y = Pod.Min.Y + (Pod.GetSize().Y - BtnH) * 0.5f;
		const float Right = Pod.Max.X - Pad;
		OutMode = MakeBox(Right - BtnW, Y, BtnW, BtnH);
		OutNext = MakeBox(Right - BtnW * 2.f - Gap, Y, BtnW, BtnH);
	}

	void BuildOverlayButtons(const FSignatureTouchMetrics& M, ESignatureTouchScreen Screen, TArray<FSignatureTouchButtonRect>& Out)
	{
		Out.Reset();
		if (M.W <= 0.f || M.H <= 0.f)
		{
			return;
		}
		const FSignatureOverlayTouchLayout L = BuildOverlayLayout(M, Screen);
		const float K = M.K;
		const float Gap = 8.f;
		const float X0 = L.Actions.Min.X;
		const float Y0 = L.Actions.Min.Y;
		const float TotalW = L.Actions.GetSize().X;
		const float H = L.Actions.GetSize().Y;

		if (Screen == ESignatureTouchScreen::Paused)
		{
			const float W3 = (TotalW - Gap * 2.f * K) / 3.f;
			AddButton(Out, ESignatureTouchButton::Resume, MakeBox(X0, Y0, W3, H));
			AddButton(Out, ESignatureTouchButton::RestartRun, MakeBox(X0 + W3 + Gap * K, Y0, W3, H));
			AddButton(Out, ESignatureTouchButton::Unstick, MakeBox(X0 + (W3 + Gap * K) * 2.f, Y0, W3, H));

			FBox2D Next, Mode;
			GetPodButtonRects(L.Pod, K, Next, Mode);
			AddButton(Out, ESignatureTouchButton::PodNext, Next);
			AddButton(Out, ESignatureTouchButton::PodMode, Mode);
		}
		else
		{
			const float W2 = (TotalW - Gap * K) * 0.5f;
			AddButton(Out, ESignatureTouchButton::RideAgain, MakeBox(X0, Y0, W2, H));
			AddButton(Out, ESignatureTouchButton::PauseMenu, MakeBox(X0 + W2 + Gap * K, Y0, W2, H));
		}
	}
}
