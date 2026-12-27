// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "SignatureMobile.h"
#include "SignaturePlayerController.generated.h"

/** Merged touch/tilt steering and held actions consumed by the bike pawn. */
struct FSignatureVirtualInput
{
	float Steer = 0.f;
	bool bBrake = false;
	bool bSkid = false;
	bool bLookBack = false;
	/** Incremented once per HOP tap; the pawn consumes each serial at most once. */
	uint32 HopSerial = 0;
};

/**
 * Input owner for the envelope, overlays and the touch layer.
 *
 * Keyboard: Enter opens / closes the pause screen, R restarts, N/Right next song, S playback mode.
 * Touch: this controller samples all active touches while riding and while paused, hit-tests the
 * shared mobile layout, merges them into FSignatureVirtualInput for the pawn and turns overlay
 * buttons into the same pause/restart/music actions. It also owns the tilt filter and auto-pause
 * requests from the page (portrait, background, blur).
 */
UCLASS()
class SIGNATUREREQUIRED_API ASignaturePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	ASignaturePlayerController();

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

	bool IsPauseMenuOpen() const { return bPauseMenuOpen; }
	void OpenPauseMenu();
	void ClosePauseMenu();

	// ---- mobile / touch surface
	bool IsTouchUiActive() const { return bTouchUiActive; }
	bool IsTiltSteerActive() const { return bTiltSteerActive; }
	bool IsPortraitLocked() const;
	bool IsTouchButtonDown(ESignatureTouchButton Button) const;
	const FSignatureVirtualInput& GetVirtualInput() const { return VirtualInput; }
	FSignatureTouchMetrics GetTouchMetrics() const { return TouchMetrics; }
	ESignatureTouchScreen GetTouchScreen() const;
	/** Action row / Courier Pod button rectangles for the current overlay (empty while riding). */
	void GetActiveTouchButtons(TArray<FSignatureTouchButtonRect>& Out) const { Out = ActiveButtons; }

private:
	struct FFinger
	{
		bool bWasDown = false;
		ESignatureTouchButton Button = ESignatureTouchButton::None;
	};

	void RestartRunFromPause();
	void RestartRunFresh();
	void UnstickRideFromPause();
	void RefreshTouchUi(float Dt, bool bRideStarted);
	void UpdateTilt(float Dt);
	void ClearTouchState();
	void SwallowFingers();
	void SetButtonDown(ESignatureTouchButton Button) { if (Button != ESignatureTouchButton::None) { ButtonDown[static_cast<int32>(Button)] = true; } }
	bool TouchHit(const FVector2D& Pos, ESignatureTouchButton& OutButton, FBox2D* OutRect = nullptr) const;

	bool bPauseMenuOpen = false;
	bool bPauseTest = false;
	int32 PauseTestStage = 0;
	double PauseTestStageTime = 0.0;
	FVector PauseTestStartLoc = FVector::ZeroVector;
	float PauseTestRunTime = 0.f;

	// ---- touch layer
	static constexpr int32 kMaxFingers = 10;
	static constexpr int32 kTouchButtonCount = static_cast<int32>(ESignatureTouchButton::Count);

	bool bTouchUiActive = false;
	bool bForcedTouchUi = false;
	bool bForcedNoTouchUi = false;
	FSignatureVirtualInput VirtualInput;
	FSignatureTouchMetrics TouchMetrics;
	TArray<FSignatureTouchButtonRect> RideButtons;
	TArray<FSignatureTouchButtonRect> ActiveButtons;
	FFinger Fingers[kMaxFingers];
	bool ButtonDown[kTouchButtonCount] = {};
	ESignatureTouchScreen LastScreen = ESignatureTouchScreen::Ride;
	bool bScreenInitialised = false;
	bool bWasRideStarted = false;
	bool bRecalibrateOnResume = true;

	// ---- tilt
	FSignatureTiltFilter TiltFilter;
	bool bTiltSteerActive = false;
	uint32 LastTiltPushCount = 0;
	float TiltNoPushTime = 0.f;
};
