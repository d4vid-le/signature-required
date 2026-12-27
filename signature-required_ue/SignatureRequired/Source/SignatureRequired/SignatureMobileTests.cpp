// Copyright (c) dblab. Signature Required.

#include "SignatureMobile.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	bool TouchRectsOverlap(const FBox2D& A, const FBox2D& B)
	{
		return A.Min.X < B.Max.X && A.Max.X > B.Min.X && A.Min.Y < B.Max.Y && A.Max.Y > B.Min.Y;
	}

	const FSignatureTouchButtonRect* FindTouchButton(const TArray<FSignatureTouchButtonRect>& Buttons, ESignatureTouchButton Id)
	{
		return Buttons.FindByPredicate([Id](const FSignatureTouchButtonRect& E) { return E.Button == Id; });
	}

	bool BoxInside(const FBox2D& Box, const FBox2D& Bounds)
	{
		return Box.Min.X >= Bounds.Min.X && Box.Max.X <= Bounds.Max.X && Box.Min.Y >= Bounds.Min.Y && Box.Max.Y <= Bounds.Max.Y;
	}

	void CheckNoOverlaps(FAutomationTestBase& Test, const TCHAR* Label, const TArray<FSignatureTouchButtonRect>& Buttons)
	{
		for (int32 i = 0; i < Buttons.Num(); ++i)
		{
			for (int32 j = i + 1; j < Buttons.Num(); ++j)
			{
				Test.TestFalse(FString::Printf(TEXT("%s: %d overlaps %d"), Label, static_cast<int32>(Buttons[i].Button), static_cast<int32>(Buttons[j].Button)),
					TouchRectsOverlap(Buttons[i].Rect, Buttons[j].Rect));
			}
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSignatureMobileInputTest, "SignatureRequired.Mobile.Input", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSignatureMobileInputTest::RunTest(const FString& Parameters)
{
	// ---------------------------------------------------------------- tilt math: gravity-only, screen-relative
	TestTrue(TEXT("upright portrait"), FMath::IsNearlyZero(FSignatureTiltFilter::ComputeRollDeg(90.f, 0.f, 0.f), 0.01f));
	TestTrue(TEXT("upright landscape CCW"), FMath::IsNearlyZero(FSignatureTiltFilter::ComputeRollDeg(0.f, -90.f, 90.f), 0.01f));
	TestTrue(TEXT("upright landscape CW"), FMath::IsNearlyZero(FSignatureTiltFilter::ComputeRollDeg(0.f, 90.f, 270.f), 0.01f));
	TestTrue(TEXT("tilt right landscape CCW is +20"), FMath::IsNearlyEqual(FSignatureTiltFilter::ComputeRollDeg(20.f, -90.f, 90.f), 20.f, 0.05f));
	TestTrue(TEXT("tilt left landscape CCW is -20"), FMath::IsNearlyEqual(FSignatureTiltFilter::ComputeRollDeg(-20.f, -90.f, 90.f), -20.f, 0.05f));
	TestTrue(TEXT("tilt right landscape CW is +20"), FMath::IsNearlyEqual(FSignatureTiltFilter::ComputeRollDeg(-20.f, 90.f, 270.f), 20.f, 0.05f));
	TestTrue(TEXT("tilt left landscape CW is -20"), FMath::IsNearlyEqual(FSignatureTiltFilter::ComputeRollDeg(20.f, 90.f, 270.f), -20.f, 0.05f));

	// ---------------------------------------------------------------- tilt filter: deadzone, linear ramp, recenter
	{
		FSignatureTiltFilter F;
		F.Reset();
		const float Dt = 1.f / 120.f;
		// first valid sample captures upright as neutral
		for (int32 i = 0; i < 240; ++i)
		{
			F.Tick(Dt, 0.f, -90.f, 90.f, true);
		}
		TestTrue(TEXT("neutral stays centred"), FMath::Abs(F.Steer) < 0.001f);

		// 2 deg inside the 3 deg deadzone gives nothing
		for (int32 i = 0; i < 240; ++i)
		{
			F.Tick(Dt, 2.f, -90.f, 90.f, true);
		}
		TestTrue(TEXT("deadzone suppresses small roll"), FMath::Abs(F.Steer) < 0.002f);

		// 20 deg roll reaches full right lock
		for (int32 i = 0; i < 240; ++i)
		{
			F.Tick(Dt, 20.f, -90.f, 90.f, true);
		}
		TestTrue(TEXT("full lock reaches +1"), F.Steer > 0.97f);

		// 10 deg roll -> (10-3)/(20-3) = 0.4118
		for (int32 i = 0; i < 300; ++i)
		{
			F.Tick(Dt, 10.f, -90.f, 90.f, true);
		}
		TestTrue(TEXT("10 deg maps linearly after deadzone"), FMath::IsNearlyEqual(F.Steer, 7.f / 17.f, 0.02f));

		// recenter at the held 10 deg: same posture must settle back to straight
		F.RequestRecalibrate();
		for (int32 i = 0; i < 300; ++i)
		{
			F.Tick(Dt, 10.f, -90.f, 90.f, true);
		}
		TestTrue(TEXT("recenter makes held roll neutral"), FMath::Abs(F.Steer) < 0.01f);

		// then leaning further right from the new neutral goes right again
		for (int32 i = 0; i < 300; ++i)
		{
			F.Tick(Dt, 30.f, -90.f, 90.f, true);
		}
		TestTrue(TEXT("tilt right after recenter is positive"), F.Steer > 0.95f);

		// seed lost: steer releases toward centre instead of sticking
		F.TickNoSample(0.6f);
		TestTrue(TEXT("stalled sensor falls back toward centre"), FMath::Abs(F.Steer) < 0.10f);

		// rotating the phone 180 degrees re-calibrates neutral on the opposite landscape angle
		F.Reset();
		for (int32 i = 0; i < 60; ++i) { F.Tick(Dt, 0.f, 90.f, 270.f, true); }
		TestTrue(TEXT("opposite landscape neutral"), FMath::Abs(F.Steer) < 0.01f);
		for (int32 i = 0; i < 120; ++i) { F.Tick(Dt, -20.f, 90.f, 270.f, true); }
		TestTrue(TEXT("opposite landscape steers right"), F.Steer > 0.9f);
	}

	// ---------------------------------------------------------------- touch layout on phone landscape (844x390 CSS @2x = 1688x780 canvas)
	SignatureMobile::ResetForTests();
	SignatureMobile::SetStateForTests(true, false, false, 844.f, 390.f, FVector4(47.f, 0.f, 47.f, 21.f));
	SignatureMobile::SetTiltForTests(static_cast<int32>(ESignatureTiltStatus::Off), false, 0.f, 0.f, 0.f);
	{
		const FSignatureTouchMetrics M = SignatureTouchUI::MakeMetrics(1688.f, 780.f);
		TestTrue(TEXT("CSS scale K=2"), FMath::IsNearlyEqual(M.K, 2.f, 0.001f));
		const FBox2D ScreenBounds(FVector2D(0.f, 0.f), FVector2D(1688.f, 780.f));

		TArray<FSignatureTouchButtonRect> Buttons;
		SignatureTouchUI::BuildRideButtons(M, false, Buttons);
		TestEqual(TEXT("ride has seven touch controls"), Buttons.Num(), 7);
		for (const FSignatureTouchButtonRect& E : Buttons)
		{
			TestTrue(TEXT("ride control inside canvas"), BoxInside(E.Rect, ScreenBounds));
			TestTrue(TEXT("touch target at least 44 CSS px tall"), E.Rect.GetSize().Y >= 86.f);
			TestTrue(TEXT("touch target at least 44 CSS px wide"), E.Rect.GetSize().X >= 86.f);
		}
		CheckNoOverlaps(*this, TEXT("ride"), Buttons);

		const FSignatureTouchButtonRect* Pause = FindTouchButton(Buttons, ESignatureTouchButton::Pause);
		const FSignatureTouchButtonRect* Skid = FindTouchButton(Buttons, ESignatureTouchButton::Skid);
		const FSignatureTouchButtonRect* Left = FindTouchButton(Buttons, ESignatureTouchButton::SteerLeft);
		const FSignatureTouchButtonRect* Right = FindTouchButton(Buttons, ESignatureTouchButton::SteerRight);
		TestNotNull(TEXT("pause button"), Pause);
		TestNotNull(TEXT("skid button"), Skid);
		TestNotNull(TEXT("steer left"), Left);
		TestNotNull(TEXT("steer right"), Right);
		if (Pause && Skid && Left && Right)
		{
			TestTrue(TEXT("pause sits top centre"), FMath::Abs(Pause->Rect.GetCenter().X - 844.f) < 2.f && Pause->Rect.Min.Y < 40.f);
			TestTrue(TEXT("skid sits bottom-right inside the safe area"), Skid->Rect.Max.X <= 1688.f - 122.f + 1.f && Skid->Rect.Max.Y >= 780.f - 112.f);
			TestTrue(TEXT("steering rocker sits inside the left safe area"), Left->Rect.Min.X >= 122.f - 1.f && Right->Rect.Max.X < 700.f && Left->Rect.Max.X <= Right->Rect.Min.X + 0.1f);
			TestTrue(TEXT("steering rocker clears the right-thumb cluster"), Right->Rect.Max.X < Skid->Rect.Min.X - 300.f);
		}

		// Tilt live swaps the rocker for RECENTER.
		TArray<FSignatureTouchButtonRect> TiltButtons;
		SignatureTouchUI::BuildRideButtons(M, true, TiltButtons);
		TestNull(TEXT("tilt mode hides the steer rocker"), FindTouchButton(TiltButtons, ESignatureTouchButton::SteerLeft));
		TestNotNull(TEXT("tilt mode shows RECENTER"), FindTouchButton(TiltButtons, ESignatureTouchButton::Recenter));
		CheckNoOverlaps(*this, TEXT("tilt ride"), TiltButtons);

		// Pause overlay: real buttons below the card + Pod controls, all inside the canvas, no overlaps.
		TArray<FSignatureTouchButtonRect> PauseButtons;
		SignatureTouchUI::BuildOverlayButtons(M, ESignatureTouchScreen::Paused, PauseButtons);
		TestEqual(TEXT("pause overlay button count"), PauseButtons.Num(), 5);
		for (const FSignatureTouchButtonRect& E : PauseButtons)
		{
			TestTrue(TEXT("pause overlay control inside canvas"), BoxInside(E.Rect, ScreenBounds));
			TestTrue(TEXT("pause overlay control at least 44 CSS px tall"), E.Rect.GetSize().Y >= 86.f);
		}
		CheckNoOverlaps(*this, TEXT("pause overlay"), PauseButtons);
		const FSignatureOverlayTouchLayout PauseLayout = SignatureTouchUI::BuildOverlayLayout(M, ESignatureTouchScreen::Paused);
		TestTrue(TEXT("pause action row clears the card"), PauseLayout.Actions.Min.Y > PauseLayout.Card.Max.Y + 8.f);
		if (const FSignatureTouchButtonRect* Resume = FindTouchButton(PauseButtons, ESignatureTouchButton::Resume))
		{
			TestTrue(TEXT("Resume is at least 44 CSS px tall"), Resume->Rect.GetSize().Y >= 88.f);
		}

		// Win/loss: two large buttons.
		TArray<FSignatureTouchButtonRect> WinButtons;
		SignatureTouchUI::BuildOverlayButtons(M, ESignatureTouchScreen::Won, WinButtons);
		TestEqual(TEXT("win overlay button count"), WinButtons.Num(), 2);
		TestNotNull(TEXT("Ride Again present"), FindTouchButton(WinButtons, ESignatureTouchButton::RideAgain));
		TestNotNull(TEXT("Pause Menu present"), FindTouchButton(WinButtons, ESignatureTouchButton::PauseMenu));
		CheckNoOverlaps(*this, TEXT("win overlay"), WinButtons);
	}

	// Smaller phone (iPhone SE landscape 667x375 CSS @2x).
	SignatureMobile::SetStateForTests(true, false, false, 667.f, 375.f, FVector4(0.f, 0.f, 0.f, 0.f));
	{
		const FSignatureTouchMetrics M = SignatureTouchUI::MakeMetrics(1334.f, 750.f);
		const FBox2D Bounds(FVector2D(0.f, 0.f), FVector2D(1334.f, 750.f));
		for (int32 ScreenIndex = 0; ScreenIndex < 3; ++ScreenIndex)
		{
			const ESignatureTouchScreen Screen = static_cast<ESignatureTouchScreen>(ScreenIndex);
			TArray<FSignatureTouchButtonRect> Buttons;
			SignatureTouchUI::BuildOverlayButtons(M, Screen, Buttons);
			for (const FSignatureTouchButtonRect& E : Buttons)
			{
				TestTrue(TEXT("SE overlay control inside canvas"), BoxInside(E.Rect, Bounds));
				TestTrue(TEXT("SE overlay control at least 44 CSS px tall"), E.Rect.GetSize().Y >= 86.f);
			}
			CheckNoOverlaps(*this, TEXT("SE overlay"), Buttons);
			const FSignatureOverlayTouchLayout L = SignatureTouchUI::BuildOverlayLayout(M, Screen);
			TestTrue(TEXT("SE overlay card inside canvas"), BoxInside(L.Card, Bounds));
			TestTrue(TEXT("SE action row clears safe bottom"), L.Actions.Max.Y <= 750.f - 12.f);
		}
	}

	// Portrait lock state flag comes straight from the page bridge.
	SignatureMobile::SetStateForTests(true, true, false, 390.f, 844.f, FVector4(0.f, 47.f, 0.f, 34.f));
	TestTrue(TEXT("portrait flag reaches the game"), SignatureMobile::ReadState().bPortrait);

	SignatureMobile::ResetForTests();
	return true;
}

#endif
