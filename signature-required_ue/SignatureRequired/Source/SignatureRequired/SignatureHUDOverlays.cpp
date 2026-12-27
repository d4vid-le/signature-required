// Copyright (c) dblab. Signature Required.
//
// Riding-HUD ring manifest + the dispatch-slip overlay screens (pause / win / game over).
// All drawing is code-based so it works identically in editor PIE and the Wasm build.

#include "SignatureHUD.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/SlateRenderer.h"
#include "Engine/World.h"
#include "SignatureBikePawn.h"
#include "SignatureGameMode.h"
#include "SignatureMobile.h"
#include "SignaturePlayerController.h"

namespace
{
	/** sRGB-authored palette converted to linear so canvas output matches the web title card's hex values. */
	inline FLinearColor Hex(int32 R, int32 G, int32 B, float Alpha = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(static_cast<uint8>(R), static_cast<uint8>(G), static_cast<uint8>(B), 255));
		C.A = Alpha;
		return C;
	}

	const FLinearColor kInk = Hex(4, 5, 7);
	const FLinearColor kCardTop = Hex(19, 23, 29);
	const FLinearColor kCardBot = Hex(8, 10, 13);
	const FLinearColor kPaper = Hex(244, 241, 234);
	const FLinearColor kGold = Hex(240, 180, 41);
	const FLinearColor kGoldHi = Hex(255, 216, 126);
	const FLinearColor kRed = Hex(255, 74, 58);
	const FLinearColor kRedHi = Hex(255, 128, 106);
	const FLinearColor kDim = Hex(176, 180, 186);

	UFont* LoadSignatureDisplayFont()
	{
		UFont* Font = LoadObject<UFont>(nullptr, TEXT("/Game/SignatureRequired/UI/Fonts/F_UIDisplay.F_UIDisplay"));
		if (!Font && GEngine)
		{
			Font = GEngine->GetLargeFont();
		}
		return Font;
	}

	inline FLinearColor A(const FLinearColor& C, float Alpha)
	{
		return FLinearColor(C.R, C.G, C.B, C.A * FMath::Clamp(Alpha, 0.f, 1.f));
	}

	inline FLinearColor Mix(const FLinearColor& X, const FLinearColor& Y, float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		return FLinearColor(X.R + (Y.R - X.R) * T, X.G + (Y.G - X.G) * T, X.B + (Y.B - X.B) * T, X.A + (Y.A - X.A) * T);
	}

	inline float EaseOutCubic(float T)
	{
		T = FMath::Clamp(T, 0.f, 1.f);
		const float Inv = 1.f - T;
		return 1.f - Inv * Inv * Inv;
	}

	FString FormatScore(float Score)
	{
		const FString Digits = FString::Printf(TEXT("%d"), FMath::Max(0, FMath::RoundToInt(Score)));
		FString Out;
		const int32 Len = Digits.Len();
		for (int32 i = 0; i < Len; ++i)
		{
			if (i > 0 && (Len - i) % 3 == 0)
			{
				Out.AppendChar(TEXT(','));
			}
			Out.AppendChar(Digits[i]);
		}
		return Out;
	}

	FString FormatTime(float Seconds)
	{
		const int32 Total = FMath::Max(0, FMath::FloorToInt(Seconds));
		return FString::Printf(TEXT("%02d:%02d"), Total / 60, Total % 60);
	}

	/** 2D canvas primitive helper with Slate font styling (Black / BoldCondensed display faces, Mono receipts). */
	struct FSignatureUI
	{
		UCanvas* U;
		FCanvas* C;
		float W;
		float H;
		FSlateFontMeasure* MeasureSvc;
		UFont* DisplayFont;

		FSignatureUI(UCanvas* InU, float InW, float InH, UFont* InFont)
			: U(InU)
			, C(InU ? InU->Canvas : nullptr)
			, W(InW)
			, H(InH)
			, MeasureSvc(FSlateApplication::IsInitialized() && FSlateApplication::Get().GetRenderer()
				? &FSlateApplication::Get().GetRenderer()->GetFontMeasureService().Get()
				: nullptr)
			, DisplayFont(InFont)
		{
		}

		/** PixelHeight is the approximate rendered em height; Slate takes points (px * 0.75 at 96 dpi). */
		FSlateFontInfo Font(FName Face, float PixelHeight) const
		{
			return FSlateFontInfo(static_cast<const UObject*>(DisplayFont), FMath::Max(1.f, PixelHeight) * 0.75f, Face);
		}

		FVector2D Measure(const FString& S, const FSlateFontInfo& F) const
		{
			if (!MeasureSvc || S.IsEmpty())
			{
				return FVector2D::ZeroVector;
			}
			const FVector2D M = FVector2D(MeasureSvc->Measure(S, F));
			return M;
		}

		float SpaceAdvance(const FSlateFontInfo& F) const
		{
			const float With = Measure(TEXT("A A"), F).X;
			const float Without = Measure(TEXT("AA"), F).X;
			return FMath::Max(0.f, With - Without);
		}

		FVector2D TrackedSize(const FString& S, const FSlateFontInfo& F, float Tracking) const
		{
			if (!MeasureSvc || S.IsEmpty())
			{
				return FVector2D::ZeroVector;
			}
			float X = 0.f;
			float MaxY = 0.f;
			for (int32 i = 0; i < S.Len(); ++i)
			{
				const TCHAR Ch = S[i];
				if (Ch == TEXT(' '))
				{
					X += SpaceAdvance(F);
				}
				else
				{
					const FVector2D ChSz = Measure(FString(1, &Ch), F);
					X += ChSz.X;
					MaxY = FMath::Max(MaxY, ChSz.Y);
				}
				if (i + 1 < S.Len())
				{
					X += Tracking;
				}
			}
			return FVector2D(X, MaxY);
		}

		void Rect(float X, float Y, float InW, float InH, const FLinearColor& Col) const
		{
			if (!C || InW <= 0.f || InH <= 0.f || Col.A <= 0.002f)
			{
				return;
			}
			FCanvasTileItem Item(FVector2D(X, Y), FVector2D(InW, InH), Col);
			Item.BlendMode = SE_BLEND_Translucent;
			C->DrawItem(Item);
		}

		void Frame(float X, float Y, float InW, float InH, float Thick, const FLinearColor& Col) const
		{
			if (Thick <= 0.f || Col.A <= 0.002f)
			{
				return;
			}
			Rect(X, Y, InW, Thick, Col);
			Rect(X, Y + InH - Thick, InW, Thick, Col);
			Rect(X, Y, Thick, InH, Col);
			Rect(X + InW - Thick, Y, Thick, InH, Col);
		}

		void HLine(float X, float Y, float Length, float Thick, const FLinearColor& Col) const
		{
			Rect(X, Y, Length, Thick, Col);
		}

		void VLine(float X, float Y, float Length, float Thick, const FLinearColor& Col) const
		{
			Rect(X, Y, Thick, Length, Col);
		}

		void GradV(float X, float Y, float InW, float InH, const FLinearColor& Top, const FLinearColor& Bottom, int32 Steps = 24) const
		{
			if (!C || InW <= 0.f || InH <= 0.f)
			{
				return;
			}
			Steps = FMath::Max(1, Steps);
			const float StepH = InH / static_cast<float>(Steps);
			for (int32 i = 0; i < Steps; ++i)
			{
				const float T = (static_cast<float>(i) + 0.5f) / static_cast<float>(Steps);
				Rect(X, Y + StepH * i, InW, StepH + 0.6f, Mix(Top, Bottom, T));
			}
		}

		void GradH(float X, float Y, float InW, float InH, const FLinearColor& Left, const FLinearColor& Right, int32 Steps = 20) const
		{
			if (!C || InW <= 0.f || InH <= 0.f)
			{
				return;
			}
			Steps = FMath::Max(1, Steps);
			const float StepW = InW / static_cast<float>(Steps);
			for (int32 i = 0; i < Steps; ++i)
			{
				const float T = (static_cast<float>(i) + 0.5f) / static_cast<float>(Steps);
				Rect(X + StepW * i, Y, StepW + 0.6f, InH, Mix(Left, Right, T));
			}
		}

		/** Alpha-aware line segment drawn as a rotated tile (FCanvasLineItem forces alpha to 1). */
		void Line(float X1, float Y1, float X2, float Y2, const FLinearColor& Col, float Thick) const
		{
			if (!C || Col.A <= 0.002f)
			{
				return;
			}
			const float Dx = X2 - X1;
			const float Dy = Y2 - Y1;
			const float Len = FMath::Sqrt(Dx * Dx + Dy * Dy);
			if (Len < 0.001f)
			{
				return;
			}
			const float AngleDeg = FMath::RadiansToDegrees(FMath::Atan2(Dy, Dx));
			const float Ext = Thick * 0.16f;
			const float FullLen = Len + Ext;
			const float MidX = (X1 + X2) * 0.5f;
			const float MidY = (Y1 + Y2) * 0.5f;
			FCanvasTileItem Item(FVector2D(MidX - FullLen * 0.5f, MidY - Thick * 0.5f), FVector2D(FullLen, Thick), Col);
			Item.Rotation = FRotator(0.f, AngleDeg, 0.f);
			Item.PivotPoint = FVector2D(0.5f, 0.5f);
			Item.BlendMode = SE_BLEND_Translucent;
			C->DrawItem(Item);
		}

		/** Drive a Slate-faces text item. Exact position, no canvas transform (runtime-cache text draws in screen space). */
		void Text(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float Alpha = 1.f) const
		{
			if (!C || S.IsEmpty() || Col.A * Alpha <= 0.002f)
			{
				return;
			}
			FLinearColor C2 = Col;
			C2.A *= Alpha;
			FCanvasTextItem Item(FVector2D(X, Y), FText::FromString(S), F, C2);
			C->DrawItem(Item);
		}

		void TextShadow(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float DropPx, float ShadowAlpha = 0.5f) const
		{
			Text(S, X, Y + DropPx, F, A(FLinearColor::Black, ShadowAlpha));
			Text(S, X, Y, F, Col);
		}

		void TextRight(const FString& S, float RightX, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float Alpha = 1.f) const
		{
			Text(S, RightX - Measure(S, F).X, Y, F, Col, Alpha);
		}

		void TextCentered(const FString& S, float CenterX, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float Alpha = 1.f) const
		{
			Text(S, CenterX - Measure(S, F).X * 0.5f, Y, F, Col, Alpha);
		}

		/** Letter-spaced text (labels / capsule copy). Track is in pixels. */
		void Tracked(const FString& S, float X, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float Track, float Alpha = 1.f) const
		{
			if (!C || S.IsEmpty() || Col.A * Alpha <= 0.002f)
			{
				return;
			}
			FLinearColor C2 = Col;
			C2.A *= Alpha;
			float Pen = X;
			for (int32 i = 0; i < S.Len(); ++i)
			{
				const TCHAR Ch = S[i];
				if (Ch != TEXT(' '))
				{
					FCanvasTextItem Item(FVector2D(Pen, Y), FText::FromString(FString(1, &Ch)), F, C2);
					C->DrawItem(Item);
				}
				Pen += ((Ch == TEXT(' ')) ? SpaceAdvance(F) : Measure(FString(1, &Ch), F).X) + Track;
			}
		}

		void TrackedRight(const FString& S, float RightX, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float Track, float Alpha = 1.f) const
		{
			Tracked(S, RightX - TrackedSize(S, F, Track).X, Y, F, Col, Track, Alpha);
		}

		void TrackedCentered(const FString& S, float CenterX, float Y, const FSlateFontInfo& F, const FLinearColor& Col, float Track, float Alpha = 1.f) const
		{
			Tracked(S, CenterX - TrackedSize(S, F, Track).X * 0.5f, Y, F, Col, Track, Alpha);
		}

		void Arc(float Cx, float Cy, float Radius, float StartRad, float EndRad, const FLinearColor& Col, float Thick, int32 Segments = 72) const
		{
			if (Col.A <= 0.002f || FMath::IsNearlyEqual(StartRad, EndRad, 0.0005f))
			{
				return;
			}
			Segments = FMath::Max(2, FMath::CeilToInt(Segments * FMath::Abs(EndRad - StartRad) / (2.f * PI)));
			FVector2D Prev(Cx + FMath::Cos(StartRad) * Radius, Cy + FMath::Sin(StartRad) * Radius);
			for (int32 i = 1; i <= Segments; ++i)
			{
				const float Ang = StartRad + (EndRad - StartRad) * (static_cast<float>(i) / static_cast<float>(Segments));
				const FVector2D Cur(Cx + FMath::Cos(Ang) * Radius, Cy + FMath::Sin(Ang) * Radius);
				Line(Prev.X, Prev.Y, Cur.X, Cur.Y, Col, Thick);
				Prev = Cur;
			}
		}
	};

	/** Draw a keycap + action label; returns the total width. */
	float DrawKeyAction(const FSignatureUI& UI, float X, float Y, float U, const FString& KeyText, const FString& Label,
		bool bPrimary, const FLinearColor& Accent, float RealNow)
	{
		const FSlateFontInfo KeyFont = UI.Font(TEXT("Bold"), 12.5f * U);
		const FSlateFontInfo LabelFont = UI.Font(TEXT("Bold"), 14.f * U);
		const float KeyH = 33.f * U;
		const float KeyTrack = 1.3f * U;
		const float LabelTrack = 2.1f * U;
		const FVector2D KeySz = UI.TrackedSize(KeyText, KeyFont, KeyTrack);
		const float KeyW = FMath::Max(KeyH, KeySz.X + 20.f * U);
		const FVector2D LabelSz = UI.TrackedSize(Label, LabelFont, LabelTrack);
		const float Pulse = 0.86f + 0.14f * FMath::Sin(RealNow * 4.2f);

		if (bPrimary)
		{
			// Soft halo + tinted keycap: the one thing the eye lands on.
			UI.Rect(X - 3.f * U, Y - 3.f * U, KeyW + 6.f * U, KeyH + 6.f * U, A(Accent, 0.07f + 0.05f * Pulse));
			UI.Rect(X, Y, KeyW, KeyH, A(Accent, 0.16f + 0.05f * Pulse));
			UI.Frame(X, Y, KeyW, KeyH, 1.5f * U, A(Accent, 0.72f + 0.28f * Pulse));
			UI.Rect(X + 3.f * U, Y + 2.f * U, KeyW - 6.f * U, 1.5f * U, A(FLinearColor::White, 0.10f));
			UI.Tracked(KeyText, X + (KeyW - KeySz.X) * 0.5f, Y + (KeyH - KeySz.Y) * 0.5f - 0.5f * U, KeyFont, A(Accent, 0.95f + 0.05f * Pulse), KeyTrack);
		}
		else
		{
			UI.Rect(X, Y, KeyW, KeyH, A(kPaper, 0.045f));
			UI.Frame(X, Y, KeyW, KeyH, 1.f * U, A(kPaper, 0.24f));
			UI.Tracked(KeyText, X + (KeyW - KeySz.X) * 0.5f, Y + (KeyH - KeySz.Y) * 0.5f - 0.5f * U, KeyFont, A(kPaper, 0.78f), KeyTrack);
		}
		const float LabelX = X + KeyW + 10.f * U;
		UI.Tracked(Label, LabelX, Y + (KeyH - LabelSz.Y) * 0.5f - 0.5f * U, LabelFont, bPrimary ? A(kPaper, 0.96f) : A(kPaper, 0.56f), LabelTrack);
		return LabelX + LabelSz.X - X;
	}

	/** Circular ring gauge used by pause + game-over cards. Center shows rings still needed. */
	void DrawRingGauge(const FSignatureUI& UI, float Cx, float Cy, float Radius, float U, float Frac, int32 Collected, int32 Goal,
		int32 Remaining, bool bLoss, bool bSideLabels)
	{
		const float Thick = 6.f * U;
		const float Start = -PI * 0.5f;
		// Dim machined-ring track, a soft inner hairline, then the gold progress arc over it.
		UI.Arc(Cx, Cy, Radius, 0.f, 2.f * PI, A(kPaper, 0.14f), Thick, 128);
		UI.Arc(Cx, Cy, Radius - 11.f * U, 0.f, 2.f * PI, A(kPaper, 0.09f), 1.f * U, 128);
		if (Frac > 0.001f)
		{
			UI.Arc(Cx, Cy, Radius, Start, Start + 2.f * PI * FMath::Clamp(Frac, 0.f, 1.f), kGold, Thick, 128);
			// Bright cap at the progress head.
			const float Head = Start + 2.f * PI * FMath::Clamp(Frac, 0.f, 1.f);
			UI.Arc(Cx, Cy, Radius, Head - 0.045f, Head, kGoldHi, Thick, 10);
		}
		const FSlateFontInfo NumFont = UI.Font(TEXT("Black"), 31.f * U);
		const FString NumStr = FString::FromInt(Remaining);
		const FVector2D NumSz = UI.Measure(NumStr, NumFont);
		UI.Text(NumStr, Cx - NumSz.X * 0.5f, Cy - NumSz.Y - 2.f * U, NumFont, bLoss ? kRedHi : kGold);
		const FSlateFontInfo TinyFont = UI.Font(TEXT("Bold"), 9.5f * U);
		UI.TrackedCentered(TEXT("RINGS LEFT"), Cx, Cy + 2.f * U, TinyFont, A(kPaper, 0.50f), 1.5f * U);

		if (bSideLabels)
		{
			// Collected count beside the gauge (the pause card hides this, since the Courier Pod sits there;
			// the pause manifest already lists RINGS, and the gauge centre shows RINGS LEFT).
			const float Tx = Cx + Radius + 24.f * U;
			const FSlateFontInfo BigFont = UI.Font(TEXT("Black"), 28.f * U);
			const FSlateFontInfo SmallFont = UI.Font(TEXT("Bold"), 10.f * U);
			const FString Caught = FString::FromInt(Collected);
			const FVector2D CaughtSz = UI.Measure(Caught, BigFont);
			UI.Text(Caught, Tx, Cy - 30.f * U, BigFont, A(kPaper, 0.95f));
			const float OfX = Tx + CaughtSz.X + 7.f * U;
			UI.Text(FString::Printf(TEXT("/ %d"), Goal), OfX, Cy - 13.f * U, UI.Font(TEXT("Mono"), 14.f * U), A(kPaper, 0.50f));
			UI.Tracked(TEXT("RINGS CLEARED"), Tx, Cy + 8.f * U, SmallFont, A(kPaper, 0.52f), 1.8f * U);
		}
	}
}

	/** Pause-menu "Courier Pod" easter egg: now-playing readout, old-iPod click wheel, mode chips and keys. */
	void DrawCourierPod(const FSignatureUI& UI, const ASignatureGameMode& GM, float X, float Y, float InW, float InH, float U)
	{
		if (GM.GetCurrentMusicIndex() < 0)
		{
			return;
		}
		UI.Rect(X, Y, InW, InH, A(kInk, 0.58f));
		UI.Frame(X, Y, InW, InH, 1.f * U, A(kPaper, 0.16f));
		UI.Rect(X, Y, 3.f * U, InH, A(kGold, 0.90f));
		UI.Rect(X, Y, InW, 1.5f * U, A(FLinearColor::White, 0.08f));

		const float WheelR = 48.f * U;
		const float WheelCx = X + InW - 64.f * U;
		const float WheelCy = Y + InH * 0.5f;
		const float LeftX = X + 17.f * U;
		const float LeftW = FMath::Max(120.f * U, (WheelCx - WheelR) - LeftX - 13.f * U);

		// header
		UI.Rect(LeftX, Y + 15.f * U, 6.f * U, 6.f * U, kGold);
		UI.Tracked(TEXT("COURIER POD  //  NOW PLAYING"), LeftX + 13.f * U, Y + 11.f * U, UI.Font(TEXT("Bold"), 9.f * U), A(kGold, 0.92f), 1.7f * U);

		// track title, shrink to fit
		const FString Title = GM.GetCurrentMusicTitle();
		const float TitlePx = 25.f * U;
		FSlateFontInfo TitleFont = UI.Font(TEXT("BoldCondensed"), TitlePx);
		const float TitleW = UI.Measure(Title, TitleFont).X;
		if (TitleW > LeftW)
		{
			TitleFont = UI.Font(TEXT("BoldCondensed"), TitlePx * FMath::Max(0.55f, LeftW / TitleW));
		}
		UI.Text(Title, LeftX, Y + 27.f * U, TitleFont, A(kPaper, 0.98f));

		// artist, shrink to fit
		const FString Artist = GM.GetCurrentMusicArtist();
		const float ArtistPx = 10.5f * U;
		FSlateFontInfo ArtistFont = UI.Font(TEXT("Mono"), ArtistPx);
		const float ArtistW = UI.Measure(Artist, ArtistFont).X;
		if (ArtistW > LeftW)
		{
			ArtistFont = UI.Font(TEXT("Mono"), ArtistPx * FMath::Max(0.72f, LeftW / ArtistW));
		}
		UI.Text(Artist, LeftX, Y + 58.f * U, ArtistFont, A(kPaper, 0.56f));

		// time + track progress bar (elapsed / duration like the old iPod now-playing screen)
		const float Dur = FMath::Max(1.f, GM.GetMusicDurationSeconds());
		const float Pos = FMath::Clamp(GM.GetMusicPositionSeconds(), 0.f, Dur);
		const float Frac = FMath::Clamp(Pos / Dur, 0.f, 1.f);
		const FSlateFontInfo TimeFont = UI.Font(TEXT("Mono"), 10.f * U);
		UI.Text(FormatTime(Pos), LeftX, Y + 76.f * U, TimeFont, A(kPaper, 0.72f));
		UI.TextRight(FString::Printf(TEXT("-%s"), *FormatTime(Dur - Pos)), LeftX + LeftW, Y + 76.f * U, TimeFont, A(kPaper, 0.46f));
		const float BarY = Y + 94.f * U;
		const float BarH = 2.5f * U;
		UI.Rect(LeftX, BarY, LeftW, BarH, A(kPaper, 0.15f));
		UI.Rect(LeftX, BarY, LeftW * Frac, BarH, A(kGold, 0.95f));
		UI.Rect(LeftX + FMath::Clamp(LeftW * Frac - 1.5f * U, 0.f, LeftW - 3.f * U), BarY - 2.f * U, 3.f * U, BarH + 4.f * U, kGoldHi);

		// playback mode chips; the active one is lit like the iPod's settings line
		struct FPodModeChip { const TCHAR* Label; ESignatureMusicMode Mode; };
		static const FPodModeChip Chips[] = {
			{ TEXT("SHUFFLE"), ESignatureMusicMode::Shuffle },
			{ TEXT("REPEAT ALL"), ESignatureMusicMode::RepeatAll },
			{ TEXT("REPEAT ONE"), ESignatureMusicMode::RepeatOne },
		};
		const ESignatureMusicMode Mode = GM.GetMusicMode();
		const float ChipH = 17.f * U;
		const float ChipY = Y + 105.f * U;
		const float ChipTrack = 0.85f * U;
		float ChipX = LeftX;
		FSlateFontInfo ChipFont = UI.Font(TEXT("Bold"), 9.f * U);
		auto MeasureChips = [&]()
		{
			float Total = 0.f;
			for (const FPodModeChip& Chip : Chips)
			{
				Total += UI.TrackedSize(Chip.Label, ChipFont, ChipTrack).X + 12.f * U + 5.f * U;
			}
			return Total - 5.f * U;
		};
		if (MeasureChips() > LeftW)
		{
			ChipFont = UI.Font(TEXT("Bold"), 9.f * U * FMath::Max(0.75f, LeftW / MeasureChips()));
		}
		for (const FPodModeChip& Chip : Chips)
		{
			const bool bActive = Chip.Mode == Mode;
			const FVector2D Sz = UI.TrackedSize(Chip.Label, ChipFont, ChipTrack);
			const float ChipW = Sz.X + 12.f * U;
			UI.Rect(ChipX, ChipY, ChipW, ChipH, bActive ? A(kGold, 0.20f) : A(kPaper, 0.035f));
			UI.Frame(ChipX, ChipY, ChipW, ChipH, 1.f * U, bActive ? A(kGold, 0.86f) : A(kPaper, 0.17f));
			UI.Tracked(Chip.Label, ChipX + 6.f * U, ChipY + (ChipH - Sz.Y) * 0.5f - 0.5f * U, ChipFont, bActive ? kGoldHi : A(kPaper, 0.38f), ChipTrack);
			ChipX += ChipW + 5.f * U;
		}

		// key hints inside the pod
		const float HintY = Y + 131.f * U;
		const float KeyH = 18.f * U;
		auto MiniKey = [&](float Kx, const TCHAR* Key, const TCHAR* Label)
		{
			const FSlateFontInfo KeyFont = UI.Font(TEXT("Bold"), 9.f * U);
			const FSlateFontInfo LabelFont = UI.Font(TEXT("Bold"), 9.f * U);
			const FVector2D KeySz = UI.Measure(Key, KeyFont);
			const float KeyW = FMath::Max(KeyH, KeySz.X + 12.f * U);
			UI.Rect(Kx, HintY, KeyW, KeyH, A(kPaper, 0.06f));
			UI.Frame(Kx, HintY, KeyW, KeyH, 1.f * U, A(kPaper, 0.30f));
			UI.Text(Key, Kx + (KeyW - KeySz.X) * 0.5f, HintY + (KeyH - KeySz.Y) * 0.5f - 0.5f * U, KeyFont, A(kPaper, 0.90f));
			UI.Tracked(Label, Kx + KeyW + 6.f * U, HintY + 2.5f * U, LabelFont, A(kPaper, 0.52f), 1.3f * U);
			return KeyW + 6.f * U + UI.TrackedSize(Label, LabelFont, 1.3f * U).X;
		};
		const float NextW = MiniKey(LeftX, TEXT("N"), TEXT("NEXT")) + 14.f * U;
		MiniKey(LeftX + NextW, TEXT("S"), TEXT("MODE"));

		// click wheel: outer ring, center button (pause bars), S at the top and N on the right
		const float RingR = WheelR - 6.f * U;
		UI.Arc(WheelCx, WheelCy, RingR, 0.f, 2.f * PI, A(kPaper, 0.15f), 8.f * U, 96);
		UI.Arc(WheelCx, WheelCy, RingR + 3.f * U, -PI * 0.92f, -PI * 0.58f, A(kPaper, 0.20f), 1.2f * U, 20);
		UI.Arc(WheelCx, WheelCy, 8.f * U, 0.f, 2.f * PI, A(kPaper, 0.06f), 16.f * U, 64);
		UI.Arc(WheelCx, WheelCy, 18.f * U, 0.f, 2.f * PI, A(kGold, 0.72f), 1.8f * U, 64);
		UI.Rect(WheelCx - 5.5f * U, WheelCy - 6.5f * U, 3.6f * U, 13.f * U, kGold);
		UI.Rect(WheelCx + 1.9f * U, WheelCy - 6.5f * U, 3.6f * U, 13.f * U, kGold);
		const FSlateFontInfo WheelKeyFont = UI.Font(TEXT("Bold"), 8.5f * U);
		const FVector2D Ssz = UI.Measure(TEXT("S"), WheelKeyFont);
		const FVector2D Nsz = UI.Measure(TEXT("N"), WheelKeyFont);
		UI.Text(TEXT("S"), WheelCx - Ssz.X * 0.5f, WheelCy - RingR - Ssz.Y * 0.52f, WheelKeyFont, A(kPaper, 0.72f));
		UI.Text(TEXT("N"), WheelCx + RingR - Nsz.X * 0.5f, WheelCy - Nsz.Y * 0.5f, WheelKeyFont, A(kPaper, 0.72f));
	}

// =====================================================================================
// RIDING HUD: RINGS LEFT counter + 80-pip manifest grid
// =====================================================================================

void ASignatureHUD::DrawRingObjective(ASignatureBikePawn* Bike, float RightEdge, float TopY, float S, float Dt, float& OutBottomY)
{
	const int32 Goal = Bike ? Bike->GetRingsGoal() : 0;
	if (!Bike || Goal <= 0 || !Canvas)
	{
		OutBottomY = TopY;
		return;
	}
	const int32 Collected = FMath::Clamp(Bike->HalosCollected, 0, Goal);
	const int32 Remaining = Goal - Collected;

	RingPulse = FMath::Max(0.f, RingPulse - Dt * 3.8f);
	if (Collected > LastRingsSeen)
	{
		RingPulse = 1.f;
	}
	LastRingsSeen = Collected;
	const float Warn = (Remaining > 0 && Remaining <= 5) ? (0.5f + 0.5f * FMath::Sin(HudTime * 6.5f)) : 0.f;
	RingWarnPulse = Warn;

	if (!HudDisplayFont)
	{
		HudDisplayFont = LoadSignatureDisplayFont();
	}
	FSignatureUI UI(Canvas, static_cast<float>(Canvas->SizeX), static_cast<float>(Canvas->SizeY), HudDisplayFont);
	const int32 Cols = 20;
	const int32 Rows = FMath::Max(1, (Goal + Cols - 1) / Cols);
	const float PipW = 7.5f * S;
	const float PipH = 7.5f * S;
	const float PipGap = 3.2f * S;
	const float RowGap = 3.6f * S;
	const float GridW = Cols * PipW + (Cols - 1) * PipGap;
	const float GridH = Rows * PipH + (Rows - 1) * RowGap;
	const float GridX = RightEdge - GridW;
	const float LineTop = TopY + 1.f * S;

	const FSlateFontInfo LabelFont = UI.Font(TEXT("Bold"), 13.f * S);
	const FSlateFontInfo CountFont = UI.Font(TEXT("Black"), 33.f * S);
	const FSlateFontInfo GoalFont = UI.Font(TEXT("Mono"), 13.5f * S);
	const FString RemStr = FString::FromInt(Remaining);
	const FString GoalStr = FString::Printf(TEXT("/ %d"), Goal);
	const FVector2D RemSz = UI.Measure(RemStr, CountFont);
	const FVector2D GoalSz = UI.Measure(GoalStr, GoalFont);
	const float LabelH = UI.TrackedSize(TEXT("RINGS LEFT"), LabelFont, 1.9f * S).Y;

	const float GoalX = RightEdge - GoalSz.X;
	const float RemX = GoalX - RemSz.X - 7.f * S;
	const FLinearColor CountCol = Mix(Mix(kGold, kGoldHi, RingPulse), kGoldHi, Warn * 0.55f);
	UI.Tracked(TEXT("RINGS LEFT"), GridX, LineTop + (RemSz.Y - LabelH) * 0.5f, LabelFont,
		Mix(A(kPaper, 0.62f), A(kGold, 0.86f), FMath::Max(RingPulse, Warn * 0.6f)), 1.9f * S);
	UI.Text(RemStr, RemX, LineTop - 3.f * S, CountFont, CountCol);
	UI.Text(GoalStr, GoalX, LineTop + RemSz.Y - GoalSz.Y - 6.f * S, GoalFont, A(kPaper, 0.46f));

	const float GridY = LineTop + RemSz.Y + 3.f * S;
	for (int32 i = 0; i < Goal; ++i)
	{
		const int32 Col = i % Cols;
		const int32 Row = i / Cols;
		const float Px = GridX + Col * (PipW + PipGap);
		const float Py = GridY + Row * (PipH + RowGap);
		const bool bFilled = i < Collected;
		if (bFilled)
		{
			const bool bNewest = (i == Collected - 1) && RingPulse > 0.01f;
			const float Grow = bNewest ? 1.6f * S * RingPulse : 0.f;
			const FLinearColor Col2 = Mix(kGold, FLinearColor::White, bNewest ? RingPulse * 0.72f : 0.f);
			UI.Rect(Px - Grow, Py - Grow, PipW + Grow * 2.f, PipH + Grow * 2.f, A(Col2, 0.94f));
		}
		else
		{
			const bool bWarnCell = Warn > 0.01f && i >= Collected;
			const FLinearColor Fill = bWarnCell ? Mix(A(kPaper, 0.08f), A(kGold, 0.24f), Warn * 0.6f) : A(kPaper, 0.085f);
			const FLinearColor Edge = bWarnCell ? Mix(A(kPaper, 0.14f), A(kGold, 0.55f), Warn * 0.6f) : A(kPaper, 0.16f);
			UI.Rect(Px, Py, PipW, PipH, Fill);
			UI.Frame(Px, Py, PipW, PipH, 1.f * S, Edge);
		}
	}

	OutBottomY = GridY + GridH;
}

float ASignatureHUD::DrawScoreNumber(float RightEdge, float TopY, float S, float Value, float Pulse, const FLinearColor& Color)
{
	if (!Canvas)
	{
		return 0.f;
	}
	if (!HudDisplayFont)
	{
		HudDisplayFont = LoadSignatureDisplayFont();
	}
	FSignatureUI UI(Canvas, static_cast<float>(Canvas->SizeX), static_cast<float>(Canvas->SizeY), HudDisplayFont);
	const float PulseT = FMath::Clamp(Pulse, 0.f, 1.f);
	const float BasePx = 46.f * S;
	const float SlotH = UI.Measure(TEXT("0"), UI.Font(TEXT("Black"), 54.f * S)).Y;
	const float Px = BasePx + 8.f * S * PulseT;
	const FSlateFontInfo F = UI.Font(TEXT("Black"), Px);
	const FString Str = FormatScore(Value);
	const FVector2D Sz = UI.Measure(Str, F);
	const float X = RightEdge - Sz.X;
	const float Y = TopY + (SlotH - Sz.Y);
	UI.Text(Str, X + 2.f * S, Y + 2.5f * S, F, A(FLinearColor::Black, 0.42f));
	UI.Text(Str, X, Y, F, Color);
	return SlotH;
}

namespace
{
	/** Touch-friendly Courier Pod: real NEXT/MODE tap targets on the right instead of tiny N/S key hints. */
	void DrawCourierPodTouch(FSignatureUI& UI, const ASignatureGameMode& GM, const ASignaturePlayerController& PC,
		const FSignatureOverlayTouchLayout& L, float K, float RealNow)
	{
		if (GM.GetCurrentMusicIndex() < 0)
		{
			return;
		}
		const float X = L.Pod.Min.X, Y = L.Pod.Min.Y, Wd = L.Pod.GetSize().X, Ht = L.Pod.GetSize().Y;
		if (Wd <= 10.f || Ht <= 10.f)
		{
			return;
		}
		UI.Rect(X, Y, Wd, Ht, A(kInk, 0.60f));
		UI.Frame(X, Y, Wd, Ht, 1.f * K, A(kPaper, 0.16f));
		UI.Rect(X, Y, 3.f * K, Ht, A(kGold, 0.90f));
		UI.Rect(X, Y, Wd, 1.5f * K, A(FLinearColor::White, 0.08f));

		FBox2D NextRect, ModeRect;
		SignatureTouchUI::GetPodButtonRects(L.Pod, K, NextRect, ModeRect);

		const float TX = X + 13.f * K;
		const float TW = FMath::Max(60.f * K, NextRect.Min.X - TX - 8.f * K);
		const float TitlePx = 16.5f * K;
		const float ArtistPx = 8.4f * K;

		// header
		UI.Rect(TX, Y + 11.f * K, 5.f * K, 5.f * K, kGold);
		UI.Tracked(TEXT("COURIER POD  //  NOW PLAYING"), TX + 10.f * K, Y + 7.5f * K, UI.Font(TEXT("Bold"), 7.8f * K), A(kGold, 0.92f), 1.2f * K);

		// title, shrink to fit the text column
		const FString Title = GM.GetCurrentMusicTitle();
		FSlateFontInfo TitleFont = UI.Font(TEXT("BoldCondensed"), TitlePx);
		const float TitleW = UI.Measure(Title, TitleFont).X;
		if (TitleW > TW && TitleW > 1.f)
		{
			TitleFont = UI.Font(TEXT("BoldCondensed"), TitlePx * FMath::Max(0.55f, TW / TitleW));
		}
		UI.Text(Title, TX, Y + 19.f * K, TitleFont, A(kPaper, 0.98f));

		// artist / playback mode
		const FString Meta = FString::Printf(TEXT("%s  /  %s"), GM.GetCurrentMusicArtist(), *GM.GetMusicModeLabel());
		FSlateFontInfo MetaFont = UI.Font(TEXT("Mono"), ArtistPx);
		const float MetaW = UI.Measure(Meta, MetaFont).X;
		if (MetaW > TW && MetaW > 1.f)
		{
			MetaFont = UI.Font(TEXT("Mono"), ArtistPx * FMath::Max(0.65f, TW / MetaW));
		}
		UI.Text(Meta, TX, Y + 39.f * K, MetaFont, A(kPaper, 0.58f));

		// elapsed progress
		const float Dur = FMath::Max(1.f, GM.GetMusicDurationSeconds());
		const float Pos = FMath::Clamp(GM.GetMusicPositionSeconds(), 0.f, Dur);
		const float Frac = FMath::Clamp(Pos / Dur, 0.f, 1.f);
		const float BarY = Y + Ht - 12.f * K;
		UI.Rect(TX, BarY, TW, 2.4f * K, A(kPaper, 0.16f));
		UI.Rect(TX, BarY, TW * Frac, 2.4f * K, A(kGold, 0.95f));

		// NEXT / MODE buttons
		auto DrawPodButton = [&](const FBox2D& R, const TCHAR* Label, ESignatureTouchButton Id, bool bPrimary)
		{
			const bool bDown = PC.IsTouchButtonDown(Id);
			const float Pulse = 0.86f + 0.14f * FMath::Sin(RealNow * 4.2f);
			const float Bx = R.Min.X, By = R.Min.Y, Bw = R.GetSize().X, Bh = R.GetSize().Y;
			UI.Rect(Bx, By, Bw, Bh, bDown ? A(kGold, 0.34f) : (bPrimary ? A(kGold, 0.12f + 0.04f * Pulse) : A(kPaper, 0.055f)));
			UI.Frame(Bx, By, Bw, Bh, 1.3f * K, bDown ? kGoldHi : (bPrimary ? A(kGold, 0.82f) : A(kPaper, 0.30f)));
			if (bPrimary)
			{
				UI.Rect(Bx + 3.f * K, By + 2.f * K, Bw - 6.f * K, 1.3f * K, A(FLinearColor::White, 0.10f));
			}
			const FSlateFontInfo F = UI.Font(TEXT("Bold"), 9.5f * K);
			const float Track = 1.1f * K;
			const FVector2D Sz = UI.TrackedSize(Label, F, Track);
			UI.Tracked(Label, Bx + (Bw - Sz.X) * 0.5f, By + (Bh - Sz.Y) * 0.5f - 0.5f * K, F,
				bDown ? kGoldHi : (bPrimary ? kGoldHi : A(kPaper, 0.78f)), Track);
		};
		DrawPodButton(NextRect, TEXT("NEXT"), ESignatureTouchButton::PodNext, true);
		DrawPodButton(ModeRect, TEXT("MODE"), ESignatureTouchButton::PodMode, false);
	}

	/** Compact touch overlay card. Uses CSS-scaled sizes (K = canvas px per CSS px), real buttons below the card. */
	void DrawOverlayTouch(FSignatureUI& UI, ESignatureOverlay Overlay, ASignatureBikePawn& Bike, ASignaturePlayerController& PC,
		float Age, float RealNow, float W, float H)
	{
		const bool bPause = Overlay == ESignatureOverlay::Paused;
		const bool bWon = Overlay == ESignatureOverlay::Won;
		const bool bLoss = Overlay == ESignatureOverlay::Busted || Overlay == ESignatureOverlay::Wrecked || Overlay == ESignatureOverlay::HeadOn;
		const bool bHeadOn = Overlay == ESignatureOverlay::HeadOn;
		const bool bWrecked = Overlay == ESignatureOverlay::Wrecked;
		const FLinearColor Accent = bLoss ? kRed : kGold;
		const FLinearColor AccentHi = bLoss ? kRedHi : kGoldHi;

		const ESignatureTouchScreen Screen = bPause ? ESignatureTouchScreen::Paused : (bWon ? ESignatureTouchScreen::Won : ESignatureTouchScreen::Lost);
		const FSignatureTouchMetrics M = PC.GetTouchMetrics();
		const float K = FMath::Max(0.5f, M.K);
		const FSignatureOverlayTouchLayout L = SignatureTouchUI::BuildOverlayLayout(M, Screen);

		const int32 Goal = FMath::Max(1, Bike.GetRingsGoal());
		const int32 Collected = FMath::Clamp(Bike.HalosCollected, 0, Goal);
		const int32 Remaining = FMath::Max(0, Goal - Collected);
		const int32 TrickCollected = Bike.GetTrickRingsCollected();
		const int32 TrickTotal = FMath::Max(1, Bike.TrickRingsTotal);
		const int32 RunNumber = FMath::Max(1, Bike.RideSerial + 1);
		const int32 ShownGoal = FMath::Max(Goal, Collected);
		const int32 ShownCollected = FMath::Clamp(Collected, 0, ShownGoal);
		const int32 ShownRemaining = FMath::Max(0, ShownGoal - ShownCollected);

		// ---- scrim
		UI.Rect(0.f, 0.f, W, H, A(kInk, bPause ? 0.74f : 0.90f));
		UI.GradV(0.f, 0.f, W, H * 0.42f, A(Accent, 0.10f), A(Accent, 0.f), 18);
		UI.GradV(0.f, H * 0.62f, W, H * 0.38f, A(FLinearColor::Black, 0.f), A(FLinearColor::Black, 0.45f), 16);

		// ---- card
		const float X = L.Card.Min.X, Y = L.Card.Min.Y, CW = L.Card.GetSize().X, CH = L.Card.GetSize().Y;
		const float MainW = L.Main.GetSize().X;
		const float StubX = L.Stub.Min.X, StubW = L.Stub.GetSize().X;
		const float Pad = L.Pad;
		const float MX = X + Pad;
		const float MW = MainW - Pad * 2.f;

		UI.Rect(X - 3.f * K, Y + 12.f * K, CW + 6.f * K, CH, A(FLinearColor::Black, 0.25f));
		UI.GradV(X, Y, CW, CH, kCardTop, kCardBot, 22);
		UI.GradV(StubX, Y, StubW, CH, A(kPaper, 0.050f), A(kPaper, 0.015f), 18);
		UI.Frame(X, Y, CW, CH, 1.f * K, A(kPaper, 0.17f));
		UI.Rect(X, Y, CW, 3.f * K, Accent);
		UI.Rect(X, Y, MainW, 1.f * K, A(FLinearColor::White, 0.10f));
		for (float Py = Y + 18.f * K; Py < Y + CH - 14.f * K; Py += 10.f * K)
		{
			UI.Rect(StubX - 0.75f * K, Py, 1.5f * K, 4.5f * K, A(kPaper, 0.16f));
		}

		// ---- main copy
		const float TopY = Y + Pad;
		const TCHAR* Kicker = bWon ? TEXT("RUN COMPLETE  //  COURIER DISPATCH 05")
			: bLoss ? TEXT("GAME OVER  //  COURIER DISPATCH 05")
			: TEXT("DISPATCH HOLD  //  RIDE PAUSED");
		UI.Rect(MX, TopY + 1.f * K, 7.f * K, 7.f * K, Accent);
		UI.Tracked(Kicker, MX + 12.f * K, TopY - 1.5f * K, UI.Font(TEXT("Bold"), 9.2f * K), A(kPaper, 0.64f), 1.7f * K);

		// title (two coloured parts, shrunk to the main column)
		const FString P1 = bWon ? TEXT("SIGNATURE") : (bPause ? TEXT("PAUSED") : TEXT("RUN"));
		const FString P2 = bWon ? TEXT("SECURED") : (bPause ? TEXT(".") : TEXT("VOID"));
		const FLinearColor P2Col = bWon ? kGold : (bPause ? kGold : kRedHi);
		const float TitleBasePx = 42.f * K;
		const FString TitleJoined = P1 + TEXT(" ") + P2;
		FSlateFontInfo TitleFont = UI.Font(TEXT("BoldCondensed"), TitleBasePx);
		const float TitleW = UI.Measure(TitleJoined, TitleFont).X;
		if (TitleW > MW && TitleW > 1.f)
		{
			TitleFont = UI.Font(TEXT("BoldCondensed"), TitleBasePx * FMath::Max(0.62f, MW / TitleW));
		}
		const float TitleY = TopY + 14.f * K;
		const float Part1W = UI.Measure(P1 + TEXT(" "), TitleFont).X;
		const FVector2D TitleSz = UI.Measure(TitleJoined, TitleFont);
		UI.TextShadow(P1, MX, TitleY, TitleFont, A(kPaper, 0.98f), 3.f * K, 0.42f);
		UI.TextShadow(P2, MX + Part1W, TitleY, TitleFont, P2Col, 3.f * K, 0.42f);

		const float SubY = TitleY + TitleSz.Y + 2.f * K;
		UI.Rect(MX, SubY, 34.f * K, 2.5f * K, Accent);
		FString SubLine, DetailLine;
		if (bWon)
		{
			SubLine = FString::Printf(TEXT("ALL %d RINGS CLEARED"), ShownGoal);
			DetailLine = TEXT("DELIVERY ACCEPTED  //  CONTRACT CLOSED");
		}
		else if (bPause)
		{
			SubLine = TEXT("CLOCK & TRAFFIC FROZEN");
			DetailLine = TEXT("TAKE A BREATH. THE RUN WILL WAIT.");
		}
		else
		{
			SubLine = bHeadOn ? TEXT("HEAD-ON COLLISION") : (bWrecked ? TEXT("WRECKED IN TRAFFIC") : TEXT("BUSTED BY THE NYPD"));
			DetailLine = bHeadOn ? TEXT("WRONG-WAY IMPACT  //  INSTANT GAME OVER") : (bWrecked ? TEXT("HEALTH DEPLETED") : TEXT("BUSTED METER FILLED"));
		}
		const float SubTextY = SubY + 8.f * K;
		FSlateFontInfo SubFont = UI.Font(TEXT("Bold"), 11.2f * K);
		const float SubW = UI.TrackedSize(SubLine, SubFont, 1.6f * K).X;
		if (SubW > MW && SubW > 1.f)
		{
			SubFont = UI.Font(TEXT("Bold"), 11.2f * K * FMath::Max(0.7f, MW / SubW));
		}
		UI.Tracked(SubLine, MX, SubTextY, SubFont, bLoss ? A(AccentHi, 0.95f) : A(kPaper, 0.94f), 1.6f * K);
		UI.Tracked(DetailLine, MX, SubTextY + 17.f * K, UI.Font(TEXT("Mono"), 8.2f * K), A(kPaper, 0.48f), 0.6f * K);

		// ---- lower zone: Pod (pause) / signature + stamp (win) / ring gauge (loss)
		const float BodyY = L.Pod.Min.Y;
		if (bPause)
		{
			if (const ASignatureGameMode* GM = Bike.GetWorld() ? Cast<ASignatureGameMode>(Bike.GetWorld()->GetAuthGameMode()) : nullptr)
			{
				DrawCourierPodTouch(UI, *GM, PC, L, K, RealNow);
			}
		}
		else if (bWon)
		{
			// signature swash
			const float SigX = MX, SigY = BodyY + 8.f * K, SigW = MW * 0.58f, SigH = 34.f * K;
			FVector2D Prev(SigX, SigY + SigH * 0.72f);
			for (int32 i = 1; i <= 22; ++i)
			{
				const float T = static_cast<float>(i) / 22.f;
				const float Loop = FMath::Sin(T * PI * 5.f) * SigH * 0.26f * FMath::Sin(T * PI);
				const float Curl = FMath::Cos(T * PI * 4.f) * SigH * 0.14f;
				const FVector2D Cur(SigX + T * SigW, SigY + SigH * 0.62f + Loop - Curl);
				if (i < 10 || i > 13)
				{
					UI.Line(Prev.X, Prev.Y, Cur.X, Cur.Y, A(kGold, 0.92f), 2.6f * K);
				}
				Prev = Cur;
			}
			UI.Line(SigX + SigW * 0.12f, SigY + SigH * 0.98f, SigX + SigW * 0.92f, SigY + SigH * 0.86f, A(kGold, 0.80f), 1.8f * K);
			UI.Tracked(TEXT("AUTHORIZED BY DISPATCH 05"), SigX, BodyY + 56.f * K, UI.Font(TEXT("Mono"), 7.6f * K), A(kPaper, 0.42f), 0.8f * K);

			// stamp
			const FString Word = TEXT("SIGNED");
			const float ST = FMath::Clamp((Age - 0.35f) / 0.24f, 0.f, 1.f);
			if (ST > 0.f)
			{
				const float Pop = 1.f + 0.18f * (1.f - EaseOutCubic(ST));
				const float TextPx = 21.f * K * Pop;
				const FSlateFontInfo StampFont = UI.Font(TEXT("Black"), TextPx);
				const FVector2D TextSz = UI.Measure(Word, StampFont);
				const float BoxW = TextSz.X + 28.f * K * Pop;
				const float BoxH = 46.f * K * Pop;
				const float Bx = MX + MW - BoxW - 2.f * K;
				const float By = BodyY + 15.f * K;
				const float Al = FMath::Clamp(ST * 1.8f, 0.f, 1.f);
				UI.Rect(Bx, By, BoxW, BoxH, A(kInk, 0.42f * Al));
				UI.Frame(Bx, By, BoxW, BoxH, 2.6f * K, A(kGold, 0.92f * Al));
				UI.Frame(Bx + 4.f * K, By + 4.f * K, BoxW - 8.f * K, BoxH - 8.f * K, 1.f * K, A(kGold, 0.62f * Al));
				UI.Text(Word, Bx + (BoxW - TextSz.X) * 0.5f, By + (BoxH - TextSz.Y) * 0.5f, StampFont, A(kGoldHi, 0.97f * Al));
			}
		}
		else
		{
			const float Frac = static_cast<float>(ShownCollected) / static_cast<float>(FMath::Max(1, ShownGoal));
			DrawRingGauge(UI, MX + 33.f * K, BodyY + 39.f * K, 29.f * K, K, Frac, ShownCollected, ShownGoal, ShownRemaining, true, false);
			UI.Tracked(TEXT("UNFINISHED BUSINESS"), MX + 74.f * K, BodyY + 23.f * K, UI.Font(TEXT("Bold"), 9.5f * K), A(kPaper, 0.56f), 1.4f * K);
			UI.Tracked(FString::Printf(TEXT("%d RINGS SHORT"), ShownRemaining), MX + 74.f * K, BodyY + 39.f * K, UI.Font(TEXT("Mono"), 9.0f * K), A(AccentHi, 0.86f), 0.8f * K);
		}

		// ---- right stub: run manifest
		const float SX = StubX + Pad;
		const float SW = StubW - Pad * 2.f;
		UI.Tracked(TEXT("RUN MANIFEST"), SX, TopY, UI.Font(TEXT("Bold"), 8.8f * K), A(kPaper, 0.58f), 1.5f * K);
		UI.TrackedRight(FString::Printf(TEXT("RUN %02d"), RunNumber), SX + SW, TopY + 0.5f * K, UI.Font(TEXT("Mono"), 8.2f * K), A(kPaper, 0.42f), 0.8f * K);
		UI.HLine(SX, TopY + 13.f * K, SW, 1.f * K, A(kPaper, 0.16f));

		struct FManifestRow
		{
			FString Label;
			FString Value;
			bool bBig = false;
			bool bFocus = false;
		};
		TArray<FManifestRow> Rows;
		Rows.Add({ bPause ? TEXT("SCORE") : TEXT("FINAL SCORE"), FormatScore(Bike.Score), true, false });
		Rows.Add({ TEXT("RUN TIME"), FormatTime(Bike.RunTime), false, false });
		Rows.Add({ TEXT("RINGS"), FString::Printf(TEXT("%d / %d"), ShownCollected, ShownGoal), false, bWon });
		if (bLoss)
		{
			Rows.Add({ TEXT("RINGS SHORT"), FString::FromInt(ShownRemaining), false, true });
		}
		else
		{
			Rows.Add({ TEXT("TRICK RINGS"), FString::Printf(TEXT("%d / %d"), TrickCollected, TrickTotal), false, false });
		}
		Rows.Add({ TEXT("BEST COMBO"), FString::Printf(TEXT("x%.1f"), FMath::Max(1.f, Bike.BestComboMult)), false, false });

		const float RowTop = TopY + 19.f * K;
		const float BottomLineY = Y + CH - Pad - 8.f * K;
		const float RowH = FMath::Clamp((BottomLineY - 5.f * K - RowTop) / static_cast<float>(Rows.Num()), 21.f * K, 36.f * K);
		const FSlateFontInfo RowLabel = UI.Font(TEXT("Bold"), 7.8f * K);
		const FSlateFontInfo RowMono = UI.Font(TEXT("Mono"), 12.5f * K);
		const FSlateFontInfo RowBig = UI.Font(TEXT("Black"), 18.5f * K);
		for (int32 i = 0; i < Rows.Num(); ++i)
		{
			const FManifestRow& R = Rows[i];
			const float Ry = RowTop + i * RowH;
			const float Cy = Ry + RowH * 0.5f;
			const float LSzY = UI.TrackedSize(TEXT("A"), RowLabel, 1.1f * K).Y;
			const FLinearColor LCol = R.bFocus ? A(AccentHi, 0.92f) : A(kPaper, 0.48f);
			const FLinearColor VCol = R.bFocus ? AccentHi : (R.bBig ? kPaper : A(kPaper, 0.92f));
			UI.Tracked(R.Label, SX, Cy - LSzY * 0.5f - 0.5f * K, RowLabel, LCol, 1.1f * K);
			const FSlateFontInfo& VFont = R.bBig ? RowBig : RowMono;
			const float VH = UI.Measure(R.Value, VFont).Y;
			const float VW = UI.Measure(R.Value, VFont).X;
			if (VW > SW * 0.58f && VW > 1.f)
			{
				UI.TextRight(R.Value, SX + SW, Cy - VH * 0.5f - 0.5f * K, UI.Font(TEXT("Mono"), 10.5f * K), VCol);
			}
			else
			{
				UI.TextRight(R.Value, SX + SW, Cy - VH * 0.5f - 0.5f * K, VFont, VCol);
			}
			UI.HLine(SX, Ry + RowH - 0.5f * K, SW, 1.f * K, A(kPaper, 0.075f));
		}
		UI.Tracked(FString::Printf(TEXT("SR-05 / RUN %02d / %d OF %d"), RunNumber, ShownCollected, ShownGoal), SX, BottomLineY,
			UI.Font(TEXT("Mono"), 7.2f * K), A(kPaper, 0.36f), 0.6f * K);

		// ---- real touch action buttons under the card
		TArray<FSignatureTouchButtonRect> AllButtons;
		SignatureTouchUI::BuildOverlayButtons(M, Screen, AllButtons);
		const float Pulse = 0.86f + 0.14f * FMath::Sin(RealNow * 4.2f);
		for (const FSignatureTouchButtonRect& E : AllButtons)
		{
			const TCHAR* Label = nullptr;
			bool bPrimary = false;
			switch (E.Button)
			{
			case ESignatureTouchButton::Resume: Label = TEXT("RESUME"); bPrimary = true; break;
			case ESignatureTouchButton::RestartRun: Label = TEXT("RESTART RUN"); break;
			case ESignatureTouchButton::Unstick: Label = TEXT("UNSTICK"); break;
			case ESignatureTouchButton::RideAgain: Label = TEXT("RIDE AGAIN"); bPrimary = true; break;
			case ESignatureTouchButton::PauseMenu: Label = TEXT("PAUSE MENU"); break;
			default: break;
			}
			if (!Label)
			{
				continue;
			}
			const bool bDown = PC.IsTouchButtonDown(E.Button);
			const float Bx = E.Rect.Min.X, By = E.Rect.Min.Y, Bw = E.Rect.GetSize().X, Bh = E.Rect.GetSize().Y;
			UI.Rect(Bx - 2.f * K, By - 2.f * K, Bw + 4.f * K, Bh + 4.f * K, bPrimary ? A(Accent, 0.06f + 0.04f * Pulse) : A(FLinearColor::Black, 0.16f));
			UI.Rect(Bx, By, Bw, Bh, bDown ? A(Accent, 0.36f) : (bPrimary ? A(Accent, 0.14f + 0.05f * Pulse) : A(kPaper, 0.055f)));
			UI.Frame(Bx, By, Bw, Bh, 1.5f * K, bDown ? kGoldHi : (bPrimary ? A(Accent, 0.80f + 0.20f * Pulse) : A(kPaper, 0.30f)));
			UI.Rect(Bx + 3.f * K, By + 2.f * K, Bw - 6.f * K, 1.4f * K, A(FLinearColor::White, 0.10f));
			FSlateFontInfo F = UI.Font(TEXT("Bold"), 11.6f * K);
			const float Track = 1.4f * K;
			float LW = UI.TrackedSize(Label, F, Track).X;
			if (LW > Bw - 14.f * K && LW > 1.f)
			{
				F = UI.Font(TEXT("Bold"), 11.6f * K * FMath::Max(0.68f, (Bw - 14.f * K) / LW));
				LW = UI.TrackedSize(Label, F, Track).X;
			}
			const FVector2D LSz = UI.TrackedSize(Label, F, Track);
			UI.Tracked(Label, Bx + (Bw - LW) * 0.5f, By + (Bh - LSz.Y) * 0.5f - 0.5f * K, F,
				bDown ? kGoldHi : (bPrimary ? kGoldHi : A(kPaper, 0.82f)), Track);
		}
	}
}

// =====================================================================================
// OVERLAY SCREENS: pause / win / game over dispatch slips
// =====================================================================================

void ASignatureHUD::DrawOverlay(ESignatureOverlay Overlay, ASignatureBikePawn* Bike, float Age, float RealNow, float W, float H)
{
	if (!Canvas || !Bike)
	{
		return;
	}
	if (!HudDisplayFont)
	{
		HudDisplayFont = LoadSignatureDisplayFont();
	}
	FSignatureUI UI(Canvas, W, H, HudDisplayFont);

	const bool bPause = Overlay == ESignatureOverlay::Paused;
	const bool bWon = Overlay == ESignatureOverlay::Won;
	const bool bBusted = Overlay == ESignatureOverlay::Busted;
	const bool bWrecked = Overlay == ESignatureOverlay::Wrecked;
	const bool bHeadOn = Overlay == ESignatureOverlay::HeadOn;
	const bool bLoss = bBusted || bWrecked || bHeadOn;

	// U is the overlay's design scale: 1.0 at 1280x900-ish, 1.2 at 1920x1080, 0.8 at 1280x720.
	const float U = FMath::Clamp(FMath::Min(W / 1280.f, H / 900.f), 0.55f, 2.6f);
	const FLinearColor Accent = bLoss ? kRed : kGold;
	const FLinearColor AccentHi = bLoss ? kRedHi : kGoldHi;

	// Phones get the compact, CSS-scaled dispatch slip with real tappable buttons; the detailed
	// desktop card below is left untouched for keyboard/mouse and large screens.
	if (ASignaturePlayerController* TouchPC = Cast<ASignaturePlayerController>(GetOwningPlayerController()))
	{
		if (TouchPC->IsTouchUiActive())
		{
			DrawOverlayTouch(UI, Overlay, *Bike, *TouchPC, Age, RealNow, W, H);
			return;
		}
	}

	const int32 Goal = FMath::Max(1, Bike->GetRingsGoal());
	const int32 Collected = FMath::Clamp(Bike->HalosCollected, 0, Goal);
	const int32 Remaining = FMath::Max(0, Goal - Collected);
	const int32 TrickCollected = Bike->GetTrickRingsCollected();
	const int32 TrickTotal = FMath::Max(1, Bike->TrickRingsTotal);
	const int32 RunNumber = FMath::Max(1, Bike->RideSerial + 1);
	const int32 ShownGoal = FMath::Max(Goal, Collected);
	const int32 ShownCollected = FMath::Clamp(Collected, 0, ShownGoal);
	const int32 ShownRemaining = FMath::Max(0, ShownGoal - ShownCollected);

	// ---------------------------------------------------------------- backdrop
	const float CardW = 1000.f * U;
	const float CardH = 590.f * U;
	const float CardSlide = (1.f - EaseOutCubic(Age / 0.26f)) * 18.f * U;
	const float CardX = (W - CardW) * 0.5f;
	const float CardY = (H - CardH) * 0.5f + 4.f * U + CardSlide;
	const float MainW = 616.f * U;
	const float StubX = CardX + MainW;
	const float StubW = CardW - MainW;
	const float Mx = CardX + 52.f * U;
	const float Mw = MainW - 104.f * U;
	const float Sx = StubX + 32.f * U;
	const float Sw = StubW - 64.f * U;

	// Scrim: pause leaves more of the frozen ride visible; end screens almost fully frame the card.
	const float Scrim = bPause ? 0.72f : 0.90f;
	UI.Rect(0.f, 0.f, W, H, A(kInk, Scrim));
	UI.GradV(0.f, 0.f, W, H * 0.42f, A(Accent, 0.11f), A(Accent, 0.f), 28);
	UI.GradV(0.f, H * 0.60f, W, H * 0.40f, A(FLinearColor::Black, 0.f), A(FLinearColor::Black, 0.55f), 24);
	UI.GradH(0.f, 0.f, W * 0.22f, H, A(FLinearColor::Black, 0.38f), A(FLinearColor::Black, 0.f), 16);
	UI.GradH(W * 0.78f, 0.f, W * 0.22f, H, A(FLinearColor::Black, 0.f), A(FLinearColor::Black, 0.38f), 16);

	// Faint blueprint grid (title-card language).
	{
		const float Cell = 68.f * U;
		for (float Gx = FMath::Fmod(W * 0.5f, Cell); Gx < W; Gx += Cell)
		{
			UI.VLine(Gx, 0.f, H, 1.f * U, A(kPaper, 0.022f));
		}
		for (float Gy = FMath::Fmod(H * 0.5f, Cell); Gy < H; Gy += Cell)
		{
			UI.HLine(0.f, Gy, W, 1.f * U, A(kPaper, 0.018f));
		}
	}

	// Screen chrome + registration marks around the slip.
	{
		const float Margin = 42.f * U;
		UI.Rect(Margin, Margin + 2.f * U, 7.f * U, 7.f * U, Accent);
		UI.Tracked(TEXT("DBLAB // COURIER DISPATCH 05"), Margin + 17.f * U, Margin - 2.f * U, UI.Font(TEXT("Bold"), 11.f * U), A(kPaper, 0.56f), 2.2f * U);
		UI.TrackedRight(FString::Printf(TEXT("FIXED-GEAR CITY RUN  //  RUN %02d"), RunNumber), W - Margin, Margin - 2.f * U, UI.Font(TEXT("Mono"), 11.f * U), A(kPaper, 0.42f), 1.3f * U);
		UI.Tracked(TEXT("FIXED-GEAR CITY RUN"), Margin, H - Margin, UI.Font(TEXT("Mono"), 10.f * U), A(kPaper, 0.30f), 1.3f * U);
		UI.TrackedRight(FString::Printf(TEXT("%d-RING CONTRACT  //  COURIER DISPATCH"), ShownGoal), W - Margin, H - Margin, UI.Font(TEXT("Mono"), 10.f * U), A(kPaper, 0.30f), 1.3f * U);

		const float TickLen = 13.f * U;
		const float TickOff = 9.f * U;
		const FLinearColor TickCol = A(Accent, 0.70f);
		const float TL = CardX - TickOff, TR = CardX + CardW + TickOff, TT = CardY - TickOff, TB = CardY + CardH + TickOff;
		UI.VLine(TL, TT, TickLen, 2.f * U, TickCol); UI.HLine(TL, TT, TickLen, 2.f * U, TickCol);
		UI.VLine(TR - 2.f * U, TT, TickLen, 2.f * U, TickCol); UI.HLine(TR - TickLen, TT, TickLen, 2.f * U, TickCol);
		UI.VLine(TL, TB - TickLen, TickLen, 2.f * U, TickCol); UI.HLine(TL, TB - 2.f * U, TickLen, 2.f * U, TickCol);
		UI.VLine(TR - 2.f * U, TB - TickLen, TickLen, 2.f * U, TickCol); UI.HLine(TR - TickLen, TB - 2.f * U, TickLen, 2.f * U, TickCol);
	}

	// ---------------------------------------------------------------- slip card
	UI.Rect(CardX - 3.f * U, CardY + 30.f * U, CardW + 6.f * U, CardH, A(FLinearColor::Black, 0.22f));
	UI.GradV(CardX - 2.f * U, CardY + 14.f * U, CardW + 4.f * U, CardH, A(FLinearColor::Black, 0.38f), A(FLinearColor::Black, 0.f), 10);
	UI.GradV(CardX, CardY, CardW, CardH, kCardTop, kCardBot, 26);
	// Manifest stub sits a touch lighter, like a carbon-copy receipt.
	UI.GradV(StubX, CardY, StubW, CardH, A(kPaper, 0.050f), A(kPaper, 0.015f), 20);
	UI.Frame(CardX, CardY, CardW, CardH, 1.f * U, A(kPaper, 0.15f));
	UI.Rect(CardX, CardY, CardW, 3.f * U, Accent);
	UI.Rect(CardX, CardY, MainW, 1.f * U, A(FLinearColor::White, 0.10f));

	// Perforation between main panel and manifest.
	for (float Py = CardY + 26.f * U; Py < CardY + CardH - 22.f * U; Py += 11.f * U)
	{
		UI.Rect(StubX - 0.75f * U, Py, 1.5f * U, 5.5f * U, A(kPaper, 0.17f));
	}

	// ---------------------------------------------------------------- main copy
	const TCHAR* Kicker = bWon ? TEXT("RUN COMPLETE  //  COURIER DISPATCH 05")
		: bHeadOn ? TEXT("GAME OVER  //  COURIER DISPATCH 05")
		: bLoss ? TEXT("GAME OVER  //  COURIER DISPATCH 05")
		: TEXT("DISPATCH HOLD  //  RIDE PAUSED");
	UI.Rect(Mx, CardY + 51.f * U, 8.f * U, 8.f * U, Accent);
	UI.Tracked(Kicker, Mx + 17.f * U, CardY + 46.f * U, UI.Font(TEXT("Bold"), 11.5f * U), A(kPaper, 0.62f), 2.3f * U);

	const float HeadTop = CardY + 78.f * U;
	float TitleBottom = HeadTop;
	if (bPause)
	{
		// PAUSED + gold square full-stop.
		float Px = 122.f * U;
		const FSlateFontInfo Headline = UI.Font(TEXT("BoldCondensed"), Px);
		const float Fit = FMath::Min(1.f, Mw / FMath::Max(1.f, UI.Measure(TEXT("PAUSED"), Headline).X));
		const FSlateFontInfo Fitted = UI.Font(TEXT("BoldCondensed"), Px * Fit);
		const FVector2D Sz = UI.Measure(TEXT("PAUSED"), Fitted);
		UI.TextShadow(TEXT("PAUSED"), Mx, HeadTop, Fitted, A(kPaper, 0.98f), 4.f * U, 0.45f);
		const float Dot = 19.f * U * Fit;
		UI.Rect(Mx + Sz.X + 9.f * U, HeadTop + Sz.Y * 0.52f, Dot, Dot, Accent);
		TitleBottom = HeadTop + Sz.Y;
	}
	else
	{
		const FString Line1 = bWon ? TEXT("SIGNATURE") : TEXT("RUN");
		const FString Line2 = bWon ? TEXT("SECURED") : TEXT("VOID");
		const float BasePx = (bWon ? 94.f : 98.f) * U;
		const FSlateFontInfo Probe = UI.Font(TEXT("BoldCondensed"), BasePx);
		const float Fit = FMath::Min(1.f, Mw / FMath::Max(1.f, FMath::Max(UI.Measure(Line1, Probe).X, UI.Measure(Line2, Probe).X)));
		const FSlateFontInfo Head = UI.Font(TEXT("BoldCondensed"), BasePx * Fit);
		const FVector2D Sz1 = UI.Measure(Line1, Head);
		const FVector2D Sz2 = UI.Measure(Line2, Head);
		const float Step = Sz1.Y * 0.76f;
		UI.TextShadow(Line1, Mx - 2.f * U, HeadTop, Head, A(kPaper, 0.98f), 4.f * U, 0.45f);
		UI.TextShadow(Line2, Mx - 2.f * U, HeadTop + Step, Head, bWon ? kGold : kRed, 4.f * U, 0.45f);
		TitleBottom = HeadTop + Step + Sz2.Y;
	}

	// Rule + cause / subtitle.
	const float SubY = TitleBottom + 6.f * U;
	UI.Rect(Mx, SubY, 44.f * U, 3.f * U, Accent);
	const FSlateFontInfo SubFont = UI.Font(TEXT("Bold"), 15.f * U);
	const FSlateFontInfo DetailFont = UI.Font(TEXT("Mono"), 11.5f * U);
	const float SubTextY = SubY + 13.f * U;
	if (bWon)
	{
		UI.Tracked(FString::Printf(TEXT("ALL %d RINGS CLEARED"), ShownGoal), Mx, SubTextY, SubFont, kGold, 2.4f * U);
		UI.Tracked(TEXT("DELIVERY ACCEPTED  //  CONTRACT CLOSED"), Mx, SubTextY + 25.f * U, DetailFont, A(kPaper, 0.46f), 1.2f * U);
	}
	else if (bPause)
	{
		UI.Tracked(TEXT("CLOCK & TRAFFIC FROZEN"), Mx, SubTextY, SubFont, A(kPaper, 0.92f), 2.4f * U);
		UI.Tracked(TEXT("TAKE A BREATH. THE RUN WILL WAIT."), Mx, SubTextY + 25.f * U, DetailFont, A(kPaper, 0.46f), 1.2f * U);
	}
	else
	{
		const TCHAR* Cause = bHeadOn ? TEXT("HEAD-ON COLLISION") : (bWrecked ? TEXT("WRECKED IN TRAFFIC") : TEXT("BUSTED BY THE NYPD"));
		const TCHAR* Why = bHeadOn ? TEXT("WRONG-WAY IMPACT  //  INSTANT GAME OVER") : (bWrecked ? TEXT("HEALTH DEPLETED") : TEXT("BUSTED METER FILLED"));
		UI.Tracked(Cause, Mx, SubTextY, SubFont, A(kPaper, 0.95f), 2.4f * U);
		UI.Tracked(Why, Mx, SubTextY + 25.f * U, DetailFont, A(AccentHi, 0.88f), 1.2f * U);
	}

	// Lower zone: win = signature + stamp, pause/loss = ring gauge + stamp (loss only).
	const float LowerTop = CardY + 342.f * U;
	const float ActionY = CardY + CardH - 58.f * U;
	const float GaugeCx = Mx + 58.f * U;
	const float GaugeCy = LowerTop + 54.f * U;

	if (bWon)
	{
		// Hand-drawn signature swash (main loop + underline), revealed left-to-right.
		const float SigP = FMath::Clamp((Age - 0.18f) / 0.66f, 0.f, 1.f);
		const float SigX = Mx;
		const float SigY = LowerTop + 4.f * U;
		const float SigW = 344.f * U;
		const float SigH = 70.f * U;
		// A looping autograph (x occasionally doubles back for cursive loops) + an underline flourish.
		static const FVector2D MainPts[] = {
			FVector2D(0.00f, 0.70f), FVector2D(0.03f, 0.50f), FVector2D(0.06f, 0.34f), FVector2D(0.09f, 0.38f), FVector2D(0.10f, 0.60f),
			FVector2D(0.13f, 0.68f), FVector2D(0.165f, 0.52f), FVector2D(0.165f, 0.28f), FVector2D(0.20f, 0.34f), FVector2D(0.23f, 0.56f),
			FVector2D(0.255f, 0.60f), FVector2D(0.29f, 0.38f), FVector2D(0.28f, 0.22f), FVector2D(0.32f, 0.34f), FVector2D(0.35f, 0.52f),
			FVector2D(0.38f, 0.50f), FVector2D(0.42f, 0.24f), FVector2D(0.455f, 0.28f), FVector2D(0.48f, 0.50f), FVector2D(0.51f, 0.54f),
			FVector2D(0.55f, 0.32f), FVector2D(0.60f, 0.26f), FVector2D(0.66f, 0.42f), FVector2D(0.74f, 0.32f), FVector2D(0.84f, 0.36f)
		};
		static const FVector2D UnderPts[] = {
			FVector2D(0.36f, 0.86f), FVector2D(0.50f, 0.78f), FVector2D(0.64f, 0.84f), FVector2D(0.80f, 0.76f), FVector2D(1.00f, 0.80f)
		};
		auto DrawSpline = [&](const FVector2D* Pts, int32 NumPts, float Progress)
		{
			if (Progress <= 0.001f)
			{
				return;
			}
			TArray<FVector2D> Samples;
			const int32 Sub = 9;
			for (int32 i = 0; i < NumPts - 1; ++i)
			{
				const FVector2D P0 = Pts[FMath::Max(0, i - 1)];
				const FVector2D P1 = Pts[i];
				const FVector2D P2 = Pts[i + 1];
				const FVector2D P3 = Pts[FMath::Min(NumPts - 1, i + 2)];
				for (int32 s = 0; s < Sub; ++s)
				{
					const float T = static_cast<float>(s) / static_cast<float>(Sub);
					const float T2 = T * T;
					const float T3 = T2 * T;
					const FVector2D Pt = 0.5f * ((2.f * P1) + (-P0 + P2) * T + (2.f * P0 - 5.f * P1 + 4.f * P2 - P3) * T2 + (-P0 + 3.f * P1 - 3.f * P2 + P3) * T3);
					Samples.Add(FVector2D(SigX + Pt.X * SigW, SigY + Pt.Y * SigH));
				}
			}
			Samples.Add(FVector2D(SigX + Pts[NumPts - 1].X * SigW, SigY + Pts[NumPts - 1].Y * SigH));

			const int32 Total = Samples.Num() - 1;
			const int32 Full = FMath::Clamp(FMath::FloorToInt(Progress * Total), 0, Total);
			const float Frac = FMath::Clamp(Progress * Total - Full, 0.f, 1.f);
			auto Segment = [&](int32 Index, float EndFrac)
			{
				if (Index < 0 || Index >= Total)
				{
					return;
				}
				const FVector2D P1 = Samples[Index];
				const FVector2D P2 = FMath::Lerp(Samples[Index], Samples[Index + 1], EndFrac);
				UI.Line(P1.X, P1.Y, P2.X, P2.Y, A(kGold, 0.11f), 10.f * U);
				UI.Line(P1.X, P1.Y, P2.X, P2.Y, A(kGold, 0.14f), 7.f * U);
			};
			for (int32 i = 0; i < Full; ++i)
			{
				Segment(i, 1.f);
			}
			Segment(Full, Frac);
			// Crisp ink pass on top.
			for (int32 i = 0; i < Full; ++i)
			{
				UI.Line(Samples[i].X, Samples[i].Y, Samples[i + 1].X, Samples[i + 1].Y, kGold, 2.8f * U);
			}
			if (Frac > 0.f)
			{
				const FVector2D P2 = FMath::Lerp(Samples[Full], Samples[Full + 1], Frac);
				UI.Line(Samples[Full].X, Samples[Full].Y, P2.X, P2.Y, kGold, 2.8f * U);
			}
		};
		DrawSpline(MainPts, UE_ARRAY_COUNT(MainPts), FMath::Clamp(SigP / 0.72f, 0.f, 1.f));
		DrawSpline(UnderPts, UE_ARRAY_COUNT(UnderPts), FMath::Clamp((SigP - 0.72f) / 0.28f, 0.f, 1.f));
		// Sign-off line + roofline caption under the swash.
		UI.Tracked(TEXT("AUTHORIZED BY DISPATCH 05"), Mx, LowerTop + 84.f * U, UI.Font(TEXT("Mono"), 10.5f * U), A(kPaper, 0.40f), 1.5f * U);
	}

	if (bPause || bLoss)
	{
		const float Frac = static_cast<float>(ShownCollected) / static_cast<float>(FMath::Max(1, ShownGoal));
		DrawRingGauge(UI, GaugeCx, GaugeCy, 52.f * U, U, Frac, ShownCollected, ShownGoal, ShownRemaining, bLoss, !bPause);
		if (bLoss)
		{
			UI.Tracked(TEXT("UNFINISHED BUSINESS"), Mx, LowerTop + 120.f * U, UI.Font(TEXT("Mono"), 10.5f * U), A(kPaper, 0.40f), 1.5f * U);
		}
	}

	// Pause-menu easter egg: the Courier Pod mini player (track name, next, shuffle / repeat modes).
	if (bPause)
	{
		const ASignatureGameMode* GM = GetWorld() ? Cast<ASignatureGameMode>(GetWorld()->GetAuthGameMode()) : nullptr;
		if (GM)
		{
			DrawCourierPod(UI, *GM, Mx + 128.f * U, LowerTop - 6.f * U, Mw - 128.f * U, 162.f * U, U);
		}
	}

	// Outcome stamp (double-ruled ink stamp, pops in after the card settles).
	if (!bPause)
	{
		const FString Word = bWon ? TEXT("SIGNED") : (bHeadOn ? TEXT("HEAD-ON") : (bWrecked ? TEXT("WRECKED") : TEXT("BUSTED")));
		const float StampDelay = bWon ? 0.78f : 0.20f;
		const float ST = FMath::Clamp((Age - StampDelay) / 0.24f, 0.f, 1.f);
		if (ST > 0.f)
		{
			const float Pop = 1.f + 0.26f * (1.f - EaseOutCubic(ST));
			const float StampAlpha = FMath::Clamp(ST * 1.8f, 0.f, 1.f);
			const float TextPx = 31.f * U * Pop;
			const FSlateFontInfo StampFont = UI.Font(TEXT("Black"), TextPx);
			const FVector2D TextSz = UI.Measure(Word, StampFont);
			const float BoxW = TextSz.X + 42.f * U * Pop;
			const float BoxH = 72.f * U * Pop;
			const float Scx = Mx + Mw - BoxW * 0.5f - 6.f * U;
			const float Scy = LowerTop + 44.f * U;
			const float Bx = Scx - BoxW * 0.5f;
			const float By = Scy - BoxH * 0.5f;
			UI.Rect(Bx, By, BoxW, BoxH, A(kInk, 0.42f * StampAlpha));
			UI.Frame(Bx, By, BoxW, BoxH, 3.f * U, A(Accent, 0.92f * StampAlpha));
			UI.Frame(Bx + 5.f * U, By + 5.f * U, BoxW - 10.f * U, BoxH - 10.f * U, 1.f * U, A(Accent, 0.65f * StampAlpha));
			UI.Text(Word, Bx + (BoxW - TextSz.X) * 0.5f, By + (BoxH - TextSz.Y) * 0.5f, StampFont, A(Accent, 0.96f * StampAlpha));
		}
	}

	// ---------------------------------------------------------------- manifest stub
	UI.Tracked(TEXT("RUN MANIFEST"), Sx, CardY + 38.f * U, UI.Font(TEXT("Bold"), 11.f * U), A(kPaper, 0.55f), 2.2f * U);
	UI.TrackedRight(FString::Printf(TEXT("RUN %02d"), RunNumber), Sx + Sw, CardY + 39.f * U, UI.Font(TEXT("Mono"), 10.5f * U), A(kPaper, 0.38f), 1.3f * U);
	UI.HLine(Sx, CardY + 63.f * U, Sw, 1.f * U, A(kPaper, 0.16f));

	struct FManifestRow
	{
		FString Label;
		FString Value;
		bool bBig = false;
		bool bFocus = false;
	};
	TArray<FManifestRow> Rows;
	Rows.Add({ bPause ? TEXT("SCORE") : TEXT("FINAL SCORE"), FormatScore(Bike->Score), true, false });
	Rows.Add({ TEXT("RUN TIME"), FormatTime(Bike->RunTime), false, false });
	Rows.Add({ TEXT("RINGS"), FString::Printf(TEXT("%d / %d"), ShownCollected, ShownGoal), false, bWon });
	if (bLoss)
	{
		Rows.Add({ TEXT("RINGS SHORT"), FString::FromInt(ShownRemaining), false, true });
	}
	else
	{
		Rows.Add({ TEXT("TRICK RINGS"), FString::Printf(TEXT("%d / %d"), TrickCollected, TrickTotal), false, false });
	}
	Rows.Add({ TEXT("BEST COMBO"), FString::Printf(TEXT("x%.1f"), FMath::Max(1.f, Bike->BestComboMult)), false, false });

	const float RowTop = CardY + 80.f * U;
	const float RowH = 62.f * U;
	const FSlateFontInfo RowLabel = UI.Font(TEXT("Bold"), 10.5f * U);
	const FSlateFontInfo RowMono = UI.Font(TEXT("Mono"), 17.f * U);
	const FSlateFontInfo RowBig = UI.Font(TEXT("Black"), 26.f * U);
	for (int32 i = 0; i < Rows.Num(); ++i)
	{
		const FManifestRow& R = Rows[i];
		const float Y = RowTop + i * RowH;
		const float Cy = Y + RowH * 0.5f;
		const FLinearColor LCol = R.bFocus ? A(AccentHi, 0.92f) : (R.bBig ? A(kPaper, 0.72f) : A(kPaper, 0.46f));
		const FLinearColor VCol = R.bFocus ? AccentHi : (R.bBig ? kPaper : A(kPaper, 0.92f));
		UI.Tracked(R.Label, Sx, Cy - 7.f * U, RowLabel, LCol, 1.8f * U);
		const FSlateFontInfo& VFont = R.bBig ? RowBig : RowMono;
		const float VH = UI.Measure(R.Value, VFont).Y;
		UI.TextRight(R.Value, Sx + Sw, Cy - VH * 0.5f, VFont, VCol);
		UI.HLine(Sx, Y + RowH - 0.5f * U, Sw, 1.f * U, A(kPaper, 0.085f));
	}

	// Receipt barcode + dispatch id pinned to the bottom of the stub.
	{
		const float BarBottom = CardY + CardH - 66.f * U;
		const float BarH = 30.f * U;
		uint32 Seed = 0x5A17C0DEu ^ (static_cast<uint32>(FMath::RoundToInt(Bike->Score)) * 2654435761u)
			^ (static_cast<uint32>(ShownCollected) * 2246822519u) ^ (static_cast<uint32>(FMath::RoundToInt(Bike->RunTime * 10.f)) * 3266489917u);
		float Bx = Sx;
		while (Bx < Sx + Sw - 2.f * U)
		{
			Seed = Seed * 1664525u + 1013904223u;
			const float BarW = (1.f + static_cast<float>((Seed >> 17) & 3u)) * 1.15f * U;
			const float Gap = (1.f + static_cast<float>((Seed >> 24) & 1u)) * 1.15f * U;
			if (Bx + BarW > Sx + Sw)
			{
				break;
			}
			UI.Rect(Bx, BarBottom - BarH, BarW, BarH, A(kPaper, 0.46f + 0.14f * ((Seed >> 30) & 1u)));
			Bx += BarW + Gap;
		}
		UI.Tracked(FString::Printf(TEXT("SR-05 / RUN %02d / %d OF %d"), RunNumber, ShownCollected, ShownGoal), Sx, CardY + CardH - 27.f * U,
			UI.Font(TEXT("Mono"), 9.5f * U), A(kPaper, 0.34f), 1.1f * U);
	}

	// ---------------------------------------------------------------- action hints
	{
		float Ax = Mx;
		if (bPause)
		{
			Ax += DrawKeyAction(UI, Ax, ActionY, U, TEXT("ENTER"), TEXT("RESUME"), true, Accent, RealNow) + 26.f * U;
			DrawKeyAction(UI, Ax, ActionY, U, TEXT("R"), TEXT("RESTART RUN"), false, Accent, RealNow);
		}
		else
		{
			Ax += DrawKeyAction(UI, Ax, ActionY, U, TEXT("R"), TEXT("RIDE AGAIN"), true, Accent, RealNow) + 26.f * U;
			DrawKeyAction(UI, Ax, ActionY, U, TEXT("ENTER"), TEXT("PAUSE MENU"), false, Accent, RealNow);
		}
	}
}
