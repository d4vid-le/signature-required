// Copyright (c) dblab. Signature Required.

#include "SignaturePlayerController.h"
#include "SignatureBikePawn.h"
#include "SignatureGameMode.h"
#include "SignatureHUD.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GenericPlatform/GenericPlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
	bool IsContinuousButton(ESignatureTouchButton Button)
	{
		switch (Button)
		{
		case ESignatureTouchButton::SteerLeft:
		case ESignatureTouchButton::SteerRight:
		case ESignatureTouchButton::Brake:
		case ESignatureTouchButton::Skid:
		case ESignatureTouchButton::LookBack:
			return true;
		default:
			return false;
		}
	}
}

ASignaturePlayerController::ASignaturePlayerController()
{
	// The pause menu is driven by this controller, so it must keep receiving input and ticking while
	// the world is paused (the pawn, traffic, police and music director all stop).
	bShouldPerformFullTickWhenPaused = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bShowMouseCursor = false;
}

void ASignaturePlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetTickableWhenPaused(true);
	bPauseTest = FParse::Param(FCommandLine::Get(), TEXT("BikePauseTest"));
	bForcedTouchUi = FParse::Param(FCommandLine::Get(), TEXT("TouchUI"));
	bForcedNoTouchUi = FParse::Param(FCommandLine::Get(), TEXT("NoTouchUI"));
	ClearTouchState();
}

bool ASignaturePlayerController::IsPortraitLocked() const
{
	return SignatureMobile::ReadState().bPortrait;
}

bool ASignaturePlayerController::IsTouchButtonDown(ESignatureTouchButton Button) const
{
	const int32 Index = static_cast<int32>(Button);
	return Index > 0 && Index < kTouchButtonCount && ButtonDown[Index];
}

ESignatureTouchScreen ASignaturePlayerController::GetTouchScreen() const
{
	if (bPauseMenuOpen)
	{
		return ESignatureTouchScreen::Paused;
	}
	if (const ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetPawn()))
	{
		if (Bike->IsWon())
		{
			return ESignatureTouchScreen::Won;
		}
		if (Bike->IsGameOver())
		{
			return ESignatureTouchScreen::Lost;
		}
	}
	return ESignatureTouchScreen::Ride;
}

void ASignaturePlayerController::ClearTouchState()
{
	for (FFinger& F : Fingers)
	{
		F.bWasDown = false;
		F.Button = ESignatureTouchButton::None;
	}
	for (bool& Down : ButtonDown)
	{
		Down = false;
	}
	ActiveButtons.Reset();
	VirtualInput.Steer = 0.f;
	VirtualInput.bBrake = false;
	VirtualInput.bSkid = false;
	VirtualInput.bLookBack = false;
}

void ASignaturePlayerController::SwallowFingers()
{
	// A finger that was pressing Pause / Resume / Ride Again must not immediately press whatever
	// control appears under it on the next screen: forget its assignment but keep tracking it as down.
	for (FFinger& F : Fingers)
	{
		if (F.bWasDown)
		{
			F.Button = ESignatureTouchButton::None;
		}
	}
}

bool ASignaturePlayerController::TouchHit(const FVector2D& Pos, ESignatureTouchButton& OutButton, FBox2D* OutRect) const
{
	// Small tolerance for finger placement without letting adjacent controls overlap.
	const float Pad = 3.f * TouchMetrics.K;
	for (const FSignatureTouchButtonRect& Entry : ActiveButtons)
	{
		const FBox2D& R = Entry.Rect;
		if (Pos.X >= R.Min.X - Pad && Pos.X <= R.Max.X + Pad && Pos.Y >= R.Min.Y - Pad && Pos.Y <= R.Max.Y + Pad)
		{
			OutButton = Entry.Button;
			if (OutRect)
			{
				*OutRect = R;
			}
			return true;
		}
	}
	OutButton = ESignatureTouchButton::None;
	return false;
}

void ASignaturePlayerController::UpdateTilt(float Dt)
{
	const SignatureMobile::FState S = SignatureMobile::ReadState();
	const bool bActive = S.TiltStatus == static_cast<int32>(ESignatureTiltStatus::Active);
	if (!bActive)
	{
		TiltFilter.TickNoSample(Dt);
		bTiltSteerActive = false;
		LastTiltPushCount = S.TiltPushCount;
		TiltNoPushTime = 0.f;
		return;
	}

	if (S.TiltPushCount != LastTiltPushCount)
	{
		LastTiltPushCount = S.TiltPushCount;
		TiltNoPushTime = 0.f;
	}
	else
	{
		TiltNoPushTime += Dt;
	}

	const bool bFresh = S.bHasTiltSample && TiltNoPushTime <= 2.5f;
	if (!bFresh)
	{
		// Sensor stream stalled / page paused it: fall back to the touch rocker rather than pulling hard.
		TiltFilter.TickNoSample(Dt);
		bTiltSteerActive = false;
		return;
	}

	if (!bTiltSteerActive)
	{
		// Became active (first samples after enabling): capture the held posture as neutral.
		TiltFilter.RequestRecalibrate();
	}
	if (bRecalibrateOnResume)
	{
		TiltFilter.RequestRecalibrate();
		bRecalibrateOnResume = false;
	}
	TiltFilter.Tick(Dt, S.BetaDeg, S.GammaDeg, S.ScreenAngleDeg, true);
	bTiltSteerActive = true;
}

void ASignaturePlayerController::RefreshTouchUi(float Dt, bool bRideStarted)
{
	UpdateTilt(Dt);

	// Viewport / CSS scale / safe-area metrics.
	FVector2D ViewSize(0.0, 0.0);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(ViewSize);
	}
	TouchMetrics = SignatureTouchUI::MakeMetrics(static_cast<float>(ViewSize.X), static_cast<float>(ViewSize.Y));

	// Sample every finger up front so touch-mode activation and SwallowFingers see the real state.
	bool Down[kMaxFingers] = {};
	float Xs[kMaxFingers] = {};
	float Ys[kMaxFingers] = {};
	bool bAnyDown = false;
	const int32 NumFingers = FMath::Min(kMaxFingers, static_cast<int32>(EKeys::NUM_TOUCH_KEYS));
	for (int32 i = 0; i < NumFingers; ++i)
	{
		float X = 0.f, Y = 0.f;
		bool bPressed = false;
		GetInputTouchState(static_cast<ETouchIndex::Type>(i), X, Y, bPressed);
		Down[i] = bPressed;
		Xs[i] = X;
		Ys[i] = Y;
		bAnyDown = bAnyDown || bPressed;
	}

	const SignatureMobile::FState State = SignatureMobile::ReadState();
	if (bForcedNoTouchUi)
	{
		bTouchUiActive = false;
	}
	else if (bForcedTouchUi || State.bTouchPrimary || bAnyDown)
	{
		bTouchUiActive = true;
	}

	VirtualInput.Steer = 0.f;
	VirtualInput.bBrake = false;
	VirtualInput.bSkid = false;
	VirtualInput.bLookBack = false;

	if (!bRideStarted)
	{
		bWasRideStarted = false;
		bScreenInitialised = false;
		bTouchUiActive = !bForcedNoTouchUi && (bForcedTouchUi || State.bTouchPrimary);
		ClearTouchState();
		return;
	}
	if (!bWasRideStarted)
	{
		bWasRideStarted = true;
		bScreenInitialised = false;
		bRecalibrateOnResume = true;
	}

	if (!bTouchUiActive)
	{
		ClearTouchState();
		return;
	}

	const ESignatureTouchScreen Screen = GetTouchScreen();
	if (!bScreenInitialised || Screen != LastScreen)
	{
		// Screen changed (or first touch frame): forget assignments for held fingers.
		SwallowFingers();
		LastScreen = Screen;
		bScreenInitialised = true;
	}

	// Build the hit test for this frame's screen. While tilt steering is live the rocker is replaced by RECENTER.
	ActiveButtons.Reset();
	if (Screen == ESignatureTouchScreen::Ride)
	{
		SignatureTouchUI::BuildRideButtons(TouchMetrics, bTiltSteerActive, ActiveButtons);
	}
	else
	{
		SignatureTouchUI::BuildOverlayButtons(TouchMetrics, Screen, ActiveButtons);
	}

	for (bool& B : ButtonDown)
	{
		B = false;
	}

	bool bNewPress[kMaxFingers] = {};
	for (int32 i = 0; i < kMaxFingers; ++i)
	{
		bNewPress[i] = Down[i] && !Fingers[i].bWasDown;
		if (Down[i])
		{
			Fingers[i].bWasDown = true;
		}
		else
		{
			Fingers[i].bWasDown = false;
			Fingers[i].Button = ESignatureTouchButton::None;
		}
	}

	float RockerSteer = 0.f;
	bool bScreenChanged = false;
	ASignatureGameMode* GM = GetWorld() ? Cast<ASignatureGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
	for (int32 i = 0; i < kMaxFingers && !bScreenChanged; ++i)
	{
		if (!Down[i])
		{
			continue;
		}
		const FVector2D Pos(Xs[i], Ys[i]);

		if (bNewPress[i])
		{
			ESignatureTouchButton HitButton = ESignatureTouchButton::None;
			TouchHit(Pos, HitButton);
			Fingers[i].Button = HitButton;

			// ---- edge-trigger actions (one per finger-down)
			switch (HitButton)
			{
			case ESignatureTouchButton::Pause:
				OpenPauseMenu();
				SwallowFingers();
				bScreenChanged = true;
				continue;
			case ESignatureTouchButton::Recenter:
				TiltFilter.RequestRecalibrate();
				break;
			case ESignatureTouchButton::Hop:
				++VirtualInput.HopSerial;
				break;
			case ESignatureTouchButton::Resume:
				if (!IsPortraitLocked())
				{
					ClosePauseMenu();
					SwallowFingers();
					bScreenChanged = true;
				}
				continue;
			case ESignatureTouchButton::RestartRun:
				RestartRunFresh();
				SwallowFingers();
				bScreenChanged = true;
				continue;
			case ESignatureTouchButton::Unstick:
				UnstickRideFromPause();
				SwallowFingers();
				bScreenChanged = true;
				continue;
			case ESignatureTouchButton::RideAgain:
				RestartRunFresh();
				SwallowFingers();
				bScreenChanged = true;
				continue;
			case ESignatureTouchButton::PauseMenu:
				OpenPauseMenu();
				SwallowFingers();
				bScreenChanged = true;
				continue;
			case ESignatureTouchButton::PodNext:
				if (GM)
				{
					GM->MusicMenuNext();
				}
				break;
			case ESignatureTouchButton::PodMode:
				if (GM)
				{
					GM->MusicMenuCycleMode();
				}
				break;
			default:
				break;
			}
		}
		else if (Fingers[i].Button == ESignatureTouchButton::SteerLeft || Fingers[i].Button == ESignatureTouchButton::SteerRight)
		{
			// The steering rocker is slide-friendly: the side follows the finger's current X within the combined zone.
			const FSignatureTouchButtonRect* Left = ActiveButtons.FindByPredicate([](const FSignatureTouchButtonRect& E) { return E.Button == ESignatureTouchButton::SteerLeft; });
			const FSignatureTouchButtonRect* Right = ActiveButtons.FindByPredicate([](const FSignatureTouchButtonRect& E) { return E.Button == ESignatureTouchButton::SteerRight; });
			if (Left && Right)
			{
				const float MidX = (Left->Rect.Max.X + Right->Rect.Min.X) * 0.5f;
				const float MinX = Left->Rect.Min.X;
				const float MaxX = Right->Rect.Max.X;
				const float PadY = 10.f * TouchMetrics.K;
				const float MinY = FMath::Min(Left->Rect.Min.Y, Right->Rect.Min.Y) - PadY;
				const float MaxY = FMath::Max(Left->Rect.Max.Y, Right->Rect.Max.Y) + PadY;
				if (Pos.X >= MinX && Pos.X <= MaxX && Pos.Y >= MinY && Pos.Y <= MaxY)
				{
					Fingers[i].Button = Pos.X < MidX ? ESignatureTouchButton::SteerLeft : ESignatureTouchButton::SteerRight;
				}
				else
				{
					Fingers[i].Button = ESignatureTouchButton::None;
				}
			}
		}

		const ESignatureTouchButton Held = Fingers[i].Button;
		if (Held == ESignatureTouchButton::None)
		{
			continue;
		}
		SetButtonDown(Held);
		switch (Held)
		{
		case ESignatureTouchButton::SteerLeft: RockerSteer -= 1.f; break;
		case ESignatureTouchButton::SteerRight: RockerSteer += 1.f; break;
		case ESignatureTouchButton::Brake: VirtualInput.bBrake = true; break;
		case ESignatureTouchButton::Skid: VirtualInput.bSkid = true; break;
		case ESignatureTouchButton::LookBack: VirtualInput.bLookBack = true; break;
		default: break;
		}
	}

	// Steering source is exclusive: tilt when live, otherwise the rocker. Keyboard can still override in the pawn.
	VirtualInput.Steer = bTiltSteerActive ? FMath::Clamp(TiltFilter.Steer, -1.f, 1.f) : FMath::Clamp(RockerSteer, -1.f, 1.f);
}

void ASignaturePlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);

	UWorld* W = GetWorld();
	if (!W)
	{
		return;
	}
	ASignatureGameMode* GM = Cast<ASignatureGameMode>(W->GetAuthGameMode());
	if (!GM)
	{
		return;
	}

	// Headless pause regression: -BikePauseTest opens the menu, proves the world is frozen, resumes,
	// and exits with a DONE line for run_bike_tests.sh.
	if (bPauseTest)
	{
		const double Now = W->GetRealTimeSeconds();
		ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetPawn());
		switch (PauseTestStage)
		{
		case 0:
			if (Now >= 0.6)
			{
				PauseTestStartLoc = Bike ? Bike->GetActorLocation() : FVector::ZeroVector;
				PauseTestRunTime = Bike ? Bike->RunTime : 0.f;
				OpenPauseMenu();
				PauseTestStage = 1;
				PauseTestStageTime = Now;
				UE_LOG(LogTemp, Display, TEXT("[BikePauseTest] OPEN paused=%d gamePaused=%d menu=%d"),
					W->IsPaused() ? 1 : 0, UGameplayStatics::IsGamePaused(this) ? 1 : 0, IsPauseMenuOpen() ? 1 : 0);
			}
			break;
		case 1:
			if (Now - PauseTestStageTime >= 0.35)
			{
				const FVector Loc = Bike ? Bike->GetActorLocation() : FVector::ZeroVector;
				const bool bFrozenPos = FVector::DistSquared(Loc, PauseTestStartLoc) < 1.f;
				const bool bFrozenTime = Bike ? FMath::IsNearlyEqual(Bike->RunTime, PauseTestRunTime, 0.001f) : true;
				UE_LOG(LogTemp, Display, TEXT("[BikePauseTest] HOLD paused=%d frozenPos=%d frozenRunTime=%d runTime=%.2f"),
					W->IsPaused() ? 1 : 0, bFrozenPos ? 1 : 0, bFrozenTime ? 1 : 0, Bike ? Bike->RunTime : -1.f);
				ClosePauseMenu();
				PauseTestStage = 2;
				PauseTestStageTime = Now;
				UE_LOG(LogTemp, Display, TEXT("[BikePauseTest] RESUME paused=%d menu=%d"), W->IsPaused() ? 1 : 0, IsPauseMenuOpen() ? 1 : 0);
			}
			break;
		case 2:
			if (Now - PauseTestStageTime >= 0.25)
			{
				UE_LOG(LogTemp, Display, TEXT("[BikePauseTest] UNPAUSED paused=%d menu=%d runTime=%.2f"),
					W->IsPaused() ? 1 : 0, IsPauseMenuOpen() ? 1 : 0, Bike ? Bike->RunTime : -1.f);
				UE_LOG(LogTemp, Display, TEXT("[BikePauseTest] DONE"));
				FGenericPlatformMisc::RequestExit(false);
				PauseTestStage = 3;
			}
			break;
		default:
			break;
		}
		return;
	}

	// Sample touches / tilt first: handles touch Pause / Resume / Restart and keeps the virtual input fresh.
	RefreshTouchUi(DeltaTime, GM->IsRideStarted());

	// Auto-pause requests from the page: portrait rotation, background tab, touch-device window blur.
	const uint32 PauseRequests = SignatureMobile::ConsumePauseRequests();
	if (PauseRequests > 0 && GM->IsRideStarted() && !bPauseMenuOpen)
	{
		if (ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetPawn()))
		{
			if (!Bike->IsRunOver())
			{
				OpenPauseMenu();
			}
		}
	}

	// Ride not started yet (Web title gate): Enter must not open the menu behind the gate.
	if (!GM->IsRideStarted())
	{
		return;
	}

	// Portrait lock keeps the pause card up even if hardware Enter is pressed; Resume is blocked until landscape.
	if (IsPortraitLocked() && !bPauseMenuOpen)
	{
		if (ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetPawn()))
		{
			if (!Bike->IsRunOver())
			{
				OpenPauseMenu();
			}
		}
	}

	if (WasInputKeyJustPressed(EKeys::Enter))
	{
		if (bPauseMenuOpen)
		{
			ClosePauseMenu();
		}
		else
		{
			OpenPauseMenu();
		}
	}
	else if (bPauseMenuOpen && WasInputKeyJustPressed(EKeys::R))
	{
		RestartRunFromPause();
	}
	else if (bPauseMenuOpen && (WasInputKeyJustPressed(EKeys::N) || WasInputKeyJustPressed(EKeys::Right)))
	{
		// Courier Pod easter egg: next track (shuffle draw in Shuffle mode, next in line for Repeat All/One).
		GM->MusicMenuNext();
		UE_LOG(LogTemp, Display, TEXT("[SignaturePlayerController] pod next -> %s (%s)"),
			*GM->GetCurrentMusicTitle(), *GM->GetMusicModeLabel());
	}
	else if (bPauseMenuOpen && WasInputKeyJustPressed(EKeys::S))
	{
		// Courier Pod easter egg: Shuffle (default) -> Repeat All -> Repeat One -> Shuffle.
		GM->MusicMenuCycleMode();
		UE_LOG(LogTemp, Display, TEXT("[SignaturePlayerController] pod mode -> %s (%s)"),
			*GM->GetMusicModeLabel(), *GM->GetCurrentMusicTitle());
	}
}

void ASignaturePlayerController::OpenPauseMenu()
{
	if (bPauseMenuOpen)
	{
		return;
	}
	UWorld* W = GetWorld();
	if (!W || W->IsPaused())
	{
		return;
	}
	bPauseMenuOpen = true;
	UGameplayStatics::SetGamePaused(this, true);
	if (ASignatureGameMode* GM = Cast<ASignatureGameMode>(W->GetAuthGameMode()))
	{
		GM->SetPausedMix(true);
	}
	SwallowFingers();
	SignatureMobile::NotifyPausedForWeb(true);
	UE_LOG(LogTemp, Display, TEXT("[SignaturePlayerController] pause opened"));
}

void ASignaturePlayerController::ClosePauseMenu()
{
	if (!bPauseMenuOpen)
	{
		return;
	}
	if (IsPortraitLocked())
	{
		// The phone is still sideways-wrong: Resume/Enter stays blocked behind the rotate overlay.
		SwallowFingers();
		return;
	}
	bPauseMenuOpen = false;
	UWorld* W = GetWorld();
	UGameplayStatics::SetGamePaused(this, false);
	if (W)
	{
		if (ASignatureGameMode* GM = Cast<ASignatureGameMode>(W->GetAuthGameMode()))
		{
			GM->SetPausedMix(false);
		}
	}
	bRecalibrateOnResume = true;
	SwallowFingers();
	SignatureMobile::NotifyPausedForWeb(false);
	UE_LOG(LogTemp, Display, TEXT("[SignaturePlayerController] pause closed"));
}

void ASignaturePlayerController::RestartRunFresh()
{
	ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetPawn());
	if (bPauseMenuOpen)
	{
		ClosePauseMenu();
	}
	if (Bike)
	{
		Bike->RestartRun();
	}
	bRecalibrateOnResume = true;
	SwallowFingers();
}

void ASignaturePlayerController::UnstickRideFromPause()
{
	ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetPawn());
	if (bPauseMenuOpen)
	{
		ClosePauseMenu();
	}
	if (Bike)
	{
		Bike->UnstickRide();
	}
	UE_LOG(LogTemp, Display, TEXT("[SignaturePlayerController] unstick from pause"));
}

void ASignaturePlayerController::RestartRunFromPause()
{
	// Close first so the restart's fresh state is visible on the next frame, then reset the round.
	RestartRunFresh();
	UE_LOG(LogTemp, Display, TEXT("[SignaturePlayerController] restart from pause"));
}
