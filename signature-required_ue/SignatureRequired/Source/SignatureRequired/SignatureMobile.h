// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"

/** Page-reported tilt controller state. The JS gate never integrates a raw gyroscope; it only forwards orientation samples. */
enum class ESignatureTiltStatus : int32
{
	Off = 0,
	Waiting = 1,
	Active = 2,
	Unavailable = 3,
	Denied = 4
};

/** Touch controls and overlay actions. Continuous buttons are polled; edge buttons trigger once on press. */
enum class ESignatureTouchButton : uint8
{
	None = 0,
	SteerLeft,
	SteerRight,
	Brake,
	Skid,
	Hop,
	LookBack,
	Pause,
	Recenter,
	Resume,
	RestartRun,
	Unstick,
	RideAgain,
	PauseMenu,
	PodNext,
	PodMode,
	Count
};

enum class ESignatureTouchScreen : uint8
{
	Ride,
	Paused,
	Won,
	Lost
};

/**
 * One screen's mobile metrics. Canvas coordinates are engine viewport pixels (touch-dpr = 2 on a phone);
 * touch controls are authored in CSS pixels so they keep the same physical size on every device.
 */
struct FSignatureTouchMetrics
{
	float W = 0.f;
	float H = 0.f;
	/** Canvas pixels per CSS pixel. */
	float K = 1.f;
	float CssW = 0.f;
	float CssH = 0.f;
	/** CSS-pixel safe-area insets (notch / home indicator). */
	float SafeL = 0.f;
	float SafeT = 0.f;
	float SafeR = 0.f;
	float SafeB = 0.f;

	float ToCanvas(float Css) const { return Css * K; }
};

struct FSignatureTouchButtonRect
{
	ESignatureTouchButton Button = ESignatureTouchButton::None;
	FBox2D Rect = FBox2D(ForceInit);
};

/** Shared geometry for the compact phone overlay card (all values in canvas pixels). */
struct FSignatureOverlayTouchLayout
{
	FBox2D Card = FBox2D(ForceInit);
	FBox2D Main = FBox2D(ForceInit);
	FBox2D Stub = FBox2D(ForceInit);
	FBox2D Actions = FBox2D(ForceInit);
	FBox2D Pod = FBox2D(ForceInit);
	float Pad = 0.f;
};

namespace SignatureTouchUI
{
	FSignatureTouchMetrics MakeMetrics(float CanvasW, float CanvasH);

	/** On-screen ride controls (rocker/recenter, brake, skid, hop, look, pause). Rects never overlap. */
	void BuildRideButtons(const FSignatureTouchMetrics& M, bool bTiltActive, TArray<FSignatureTouchButtonRect>& Out);

	FSignatureOverlayTouchLayout BuildOverlayLayout(const FSignatureTouchMetrics& M, ESignatureTouchScreen Screen);

	/** Action row below the card plus the Courier Pod's NEXT / MODE buttons on the pause screen. */
	void BuildOverlayButtons(const FSignatureTouchMetrics& M, ESignatureTouchScreen Screen, TArray<FSignatureTouchButtonRect>& Out);

	void GetPodButtonRects(const FBox2D& Pod, float K, FBox2D& OutNext, FBox2D& OutMode);
}

/**
 * Signature Required -> page bridge. JS calls three exported C functions on the Emscripten Module
 * (main thread) that write these atomics; the game thread reads them once per tick. On non-Wasm
 * builds the same storage is used by automation tests through SetStateForTests/SetTiltForTests.
 */
namespace SignatureMobile
{
	struct FState
	{
		bool bTouchPrimary = false;
		bool bPortrait = false;
		bool bHidden = false;
		int32 TiltStatus = 0;
		bool bHasTiltSample = false;
		float BetaDeg = 0.f;
		float GammaDeg = 0.f;
		float ScreenAngleDeg = 0.f;
		uint32 TiltPushCount = 0;
		/** CSS-pixel insets, (Left, Top, Right, Bottom). */
		FVector4 SafeCss = FVector4(0.0, 0.0, 0.0, 0.0);
		float CssW = 0.f;
		float CssH = 0.f;
	};

	FState ReadState();
	uint32 ConsumePauseRequests();
	/** Tells the page whether the ride is held (releases/reacquires the screen wake lock). */
	void NotifyPausedForWeb(bool bPaused);

	void SetStateForTests(bool bTouchPrimary, bool bPortrait, bool bHidden, float CssW, float CssH, const FVector4& SafeCss);
	void SetTiltForTests(int32 Status, bool bHasSample, float BetaDeg, float GammaDeg, float ScreenAngleDeg);
	void ResetForTests();
}

/**
 * Pure tilt -> steering filter (unit-testable without a browser).
 *
 * Raw roll is derived from the gravity vector implied by deviceorientation beta/gamma after remapping
 * into screen axes using screen.orientation.angle. The tilt is relative to a calibrated neutral angle:
 * dead-zone, linear ramp to full lock, and smoothing. It only produces steer, never throttle.
 */
struct FSignatureTiltFilter
{
	float DeadzoneDeg = 3.0f;
	float FullLockDeg = 20.0f;
	float Response = 10.0f;

	float Steer = 0.f;
	float RawRollDeg = 0.f;
	bool bCalibrated = false;
	bool bHaveSample = false;
	float NeutralRollDeg = 0.f;
	float CalibratedAngleDeg = -999.f;

	/** Clear the steering output and force a neutral capture on the next valid sample. */
	void Reset();
	/** Capture the current held roll as the new neutral (RECENTER). */
	void RequestRecalibrate();

	void Tick(float Dt, float BetaDeg, float GammaDeg, float ScreenAngleDeg, bool bHasSample);
	void TickNoSample(float Dt);

	static float ComputeRollDeg(float BetaDeg, float GammaDeg, float ScreenAngleDeg);
};
