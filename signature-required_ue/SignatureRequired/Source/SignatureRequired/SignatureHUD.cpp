// Copyright (c) dblab. Signature Required.

#include "SignatureHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "SignatureBikePawn.h"
#include "SignatureMobile.h"
#include "SignaturePlayerController.h"

namespace
{
	inline FLinearColor HudHex(int32 R, int32 G, int32 B, float Alpha = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(static_cast<uint8>(R), static_cast<uint8>(G), static_cast<uint8>(B), 255));
		C.A = Alpha;
		return C;
	}

	const FLinearColor kGold = HudHex(240, 180, 41);
	const FLinearColor kGoldHi = HudHex(255, 216, 126);
	const FLinearColor kYellow = HudHex(250, 221, 80);
	const FLinearColor kWhite = HudHex(237, 240, 242);
	const FLinearColor kDim = HudHex(184, 190, 200, 0.86f);
	const FLinearColor kCyan = HudHex(105, 205, 255);
	const FLinearColor kPlate(0.03f, 0.04f, 0.06f, 0.55f);
	const FLinearColor kTrack(1.f, 1.f, 1.f, 0.15f);
	const FLinearColor kStroke(0.72f, 0.76f, 0.82f, 0.55f);
}

void ASignatureHUD::PushPopup(const FString& Text, const FLinearColor& Color, float Scale, float Duration)
{
	FSignatureHudPopup P;
	P.Text = Text;
	P.Color = Color;
	P.Scale = Scale;
	P.Duration = FMath::Max(0.2f, Duration);
	Popups.Add(P);
	while (Popups.Num() > 5)
	{
		Popups.RemoveAt(0);
	}
}

float ASignatureHUD::TextWidth(const FString& Text, UFont* Font, float Scale) const
{
	float W = 0.f, H = 0.f;
	GetTextSize(Text, W, H, Font, Scale);
	return W;
}

void ASignatureHUD::DrawTextShadow(const FString& Text, float X, float Y, UFont* Font, const FLinearColor& Color, float Scale)
{
	const float Off = FMath::Max(1.5f, Scale * 1.6f);
	DrawText(Text, FLinearColor(0.f, 0.f, 0.f, Color.A * 0.62f), X + Off, Y + Off, Font, Scale, false);
	DrawText(Text, Color, X, Y, Font, Scale, false);
}

void ASignatureHUD::DrawLinkArcs(float CenterX, float CenterY, float Radius, int32 Filled, float ThirdPulse,
	const FLinearColor& Lit, const FLinearColor& Dim, float Thickness)
{
	// Three 100-degree arcs with gaps, matching the three-arc motif on a primed ring.
	const float ArcSpan = FMath::DegreesToRadians(100.f);
	const float Step = (2.f * UE_PI) / 3.f;
	const int32 Segs = 14;
	for (int32 Arc = 0; Arc < 3; ++Arc)
	{
		const bool bLit = Arc < Filled;
		const bool bNext = (Arc == 2 && Filled == 2);
		FLinearColor C = bLit ? Lit : Dim;
		if (bNext)
		{
			C = FMath::Lerp(Dim, Lit, 0.35f + 0.55f * ThirdPulse);
			C.A = FMath::Clamp(0.55f + 0.45f * ThirdPulse, 0.f, 1.f);
		}
		else if (!bLit)
		{
			C.A *= 0.85f;
		}
		const float CenterAng = -UE_PI * 0.5f + Arc * Step;
		for (int32 s = 0; s < Segs; ++s)
		{
			const float A0 = CenterAng - ArcSpan * 0.5f + ArcSpan * static_cast<float>(s) / static_cast<float>(Segs);
			const float A1 = CenterAng - ArcSpan * 0.5f + ArcSpan * static_cast<float>(s + 1) / static_cast<float>(Segs);
			DrawLine(CenterX + FMath::Cos(A0) * Radius, CenterY + FMath::Sin(A0) * Radius,
				CenterX + FMath::Cos(A1) * Radius, CenterY + FMath::Sin(A1) * Radius,
				C, bNext ? Thickness * 1.35f : Thickness);
		}
	}
}

void ASignatureHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !GEngine)
	{
		return;
	}
	ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetOwningPawn());
	if (!Bike)
	{
		return;
	}

	UWorld* World = GetWorld();
	const float Dt = World ? FMath::Min(World->GetDeltaSeconds(), 0.05f) : 1.f / 60.f;
	const float RealNow = World ? World->GetRealTimeSeconds() : 0.f;
	const float W = static_cast<float>(Canvas->SizeX);
	const float H = static_cast<float>(Canvas->SizeY);

	// ---- top-level screen: pause first, then terminal run outcomes
	const ASignaturePlayerController* PC = Cast<ASignaturePlayerController>(GetOwningPlayerController());
	ESignatureOverlay Overlay = ESignatureOverlay::None;
	if (PC && PC->IsPauseMenuOpen())
	{
		Overlay = ESignatureOverlay::Paused;
	}
	else if (Bike->IsWon())
	{
		Overlay = ESignatureOverlay::Won;
	}
	else if (Bike->IsGameOver())
	{
		switch (Bike->GameOverReason)
		{
		case ESignatureGameOverReason::Busted: Overlay = ESignatureOverlay::Busted; break;
		case ESignatureGameOverReason::Wrecked: Overlay = ESignatureOverlay::Wrecked; break;
		case ESignatureGameOverReason::HeadOn: Overlay = ESignatureOverlay::HeadOn; break;
		default: Overlay = ESignatureOverlay::Busted; break;
		}
	}
	if (Overlay != ActiveOverlay)
	{
		ActiveOverlay = Overlay;
		OverlayStartReal = RealNow;
	}
	const float OverlayAge = FMath::Max(0.f, RealNow - OverlayStartReal);

	if (Bike->IsIntroActive() && Overlay == ESignatureOverlay::None)
	{
		return;
	}
	if (Overlay == ESignatureOverlay::None || Overlay == ESignatureOverlay::Paused)
	{
		if (!Bike->IsIntroActive())
		{
			DrawRideHud(Bike, W, H, Dt);
		}
	}
	if (Overlay != ESignatureOverlay::None)
	{
		DrawOverlay(Overlay, Bike, OverlayAge, RealNow, W, H);
	}
}

void ASignatureHUD::DrawRideHud(ASignatureBikePawn* Bike, float W, float H, float Dt)
{
	if (!Canvas || !GEngine || !Bike)
	{
		return;
	}
	HudTime += Dt;
	ASignaturePlayerController* PC = Cast<ASignaturePlayerController>(GetOwningPlayerController());
	const bool bTouchUi = PC && PC->IsTouchUiActive();
	const FSignatureTouchMetrics M = bTouchUi ? PC->GetTouchMetrics() : FSignatureTouchMetrics();
	const float S = bTouchUi
		? M.K * FMath::Clamp(M.CssH / 1040.f, 0.58f, 1.15f)
		: FMath::Clamp(H / 900.f, 0.72f, 2.4f);
	float MarginL = 34.f * S;
	float MarginR = 34.f * S;
	float MarginTop = 34.f * S;
	if (bTouchUi && M.W > 0.f)
	{
		MarginL = M.SafeL * M.K + 12.f * M.K;
		MarginR = M.SafeR * M.K + 12.f * M.K;
		MarginTop = M.SafeT * M.K + 12.f * M.K;
	}

	UFont* Large = GEngine->GetLargeFont();
	UFont* Medium = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	UFont* Tiny = GEngine->GetTinyFont();

	// ---- score roll + pulse
	if (!bScoreInit)
	{
		bScoreInit = true;
		DisplayedScore = Bike->Score;
		LastTargetScore = Bike->Score;
	}
	if (Bike->Score > LastTargetScore + 0.5f)
	{
		ScorePulse = 1.f;
	}
	LastTargetScore = Bike->Score;
	DisplayedScore = FMath::FInterpTo(DisplayedScore, Bike->Score, Dt, 12.f);
	if (FMath::Abs(DisplayedScore - Bike->Score) < 0.6f)
	{
		DisplayedScore = Bike->Score;
	}
	ScorePulse = FMath::Max(0.f, ScorePulse - Dt * 3.2f);

	const bool bPriority = Bike->IsPriorityActive();

	// Health hit flash (red damage vignette + bar flash) when the bar drops.
	if (!bHealthInit)
	{
		bHealthInit = true;
		PrevHealth = Bike->Health;
	}
	if (Bike->Health < PrevHealth - 0.5f)
	{
		HealthFlash = 1.f;
	}
	PrevHealth = Bike->Health;
	HealthFlash = FMath::Max(0.f, HealthFlash - Dt * 2.6f);

	// =====================================================================================
	// RIGHT COLUMN: score, ring manifest, streak/combo, priority, pursuit status — all right-aligned
	// above the drift / speed panel. The centre of the screen stays clear while riding.
	// Touch gets a translucent backing plate behind the whole column so the readout stays legible over
	// bright road/buildings, and a compact status strip instead of the tall desktop panel.
	// =====================================================================================
	if (bTouchUi)
	{
		const float BackW = 226.f * S;
		const float BackH = 262.f * S;
		const float BackX = W - MarginR - BackW + 10.f * S;
		const float BackY = MarginTop - 5.f * S;
		DrawRect(FLinearColor(0.012f, 0.018f, 0.028f, 0.50f), BackX, BackY, BackW, BackH);
		DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.72f), BackX, BackY, 2.f * S, BackH);
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.06f), BackX, BackY, BackW, 1.5f * S);
	}
	const float ColRight = W - MarginR;
	float RightPanelTop = MarginTop + 180.f * S;
	{
		FLinearColor NumCol = FMath::Lerp(kWhite, kGold, FMath::Clamp(ScorePulse * 1.2f, 0.f, 1.f));
		if (bPriority)
		{
			NumCol = FMath::Lerp(NumCol, kGold, 0.65f);
		}
		const float ScoreSlotH = DrawScoreNumber(ColRight, MarginTop, S, DisplayedScore, ScorePulse * ScorePulse, NumCol);
		float Y = MarginTop + ScoreSlotH + 2.f * S;

		// ---- Row 1: ring manifest (RINGS LEFT count + 80-pip objective grid)
		float YAfterManifest = Y;
		DrawRingObjective(Bike, ColRight, Y, S, Dt, YAfterManifest);
		Y = YAfterManifest;

		// ---- Row 2: LINK three-arc glyph (mirrors the primed ring) + combo multiplier + bar
		const int32 StreakGoal = FMath::Max(1, Bike->LoopStreakGoal);
		const float LinkScale = 0.80f * S;
		const float Mult = Bike->GetComboMultiplier();
		const FString ComboStr = FString::Printf(TEXT("COMBO x%.1f"), Mult);
		const float ComboScale = 0.94f * S;
		float Sw = 0.f, Sh = 0.f, CbW = 0.f, CbH = 0.f;
		GetTextSize(TEXT("LINK"), Sw, Sh, Small, LinkScale);
		GetTextSize(ComboStr, CbW, CbH, Medium, ComboScale);
		const float GlyphD = 24.f * S;
		const float GlyphR = 9.5f * S;
		const float BarW = 96.f * S;
		const float BarH = 5.f * S;
		const float BarGap = 8.f * S;
		const float SegGap = 12.f * S;
		const float Row2W = Sw + 6.f * S + GlyphD + SegGap + CbW + BarGap + BarW;
		float RowX = ColRight - Row2W;
		const FLinearColor ComboCol = bPriority ? kGold
			: (Bike->ComboSteps > 0 ? kCyan : FLinearColor(0.78f, 0.82f, 0.88f, 0.72f));

		DrawTextShadow(TEXT("LINK"), RowX, Y + (CbH - Sh) * 0.5f, Small,
			FLinearColor(kDim.R, kDim.G, kDim.B, 0.86f), LinkScale);
		RowX += Sw + 6.f * S;
		const bool bLinkAlive = Bike->LoopStreak > 0 && Bike->LoopStreakTimeLeft > 0.f;
		int32 Filled = bLinkAlive ? (((Bike->LoopStreak - 1) % StreakGoal) + 1) : 0;
		Filled = FMath::Clamp(Filled, 0, 3);
		const float ThirdPulse = 0.5f + 0.5f * FMath::Sin(HudTime * 9.f + 1.2f);
		DrawLinkArcs(RowX + GlyphD * 0.5f, Y + CbH * 0.5f, GlyphR, Filled, ThirdPulse,
			bPriority ? kGold : kYellow, FLinearColor(0.70f, 0.74f, 0.80f, 0.55f), 2.0f * S);
		RowX += GlyphD + SegGap;

		DrawTextShadow(ComboStr, RowX, Y, Medium, ComboCol, ComboScale);
		RowX += CbW + BarGap;
		const float BarY = Y + CbH * 0.5f - BarH * 0.5f;
		DrawRect(kTrack, RowX, BarY, BarW, BarH);
		float Fill01 = 0.f;
		FLinearColor BarCol = kCyan;
		if (bPriority)
		{
			Fill01 = FMath::Clamp(Bike->PriorityTimeLeft / FMath::Max(0.1f, Bike->PriorityDuration), 0.f, 1.f);
			BarCol = kGold;
		}
		else if (Bike->ComboSteps > 0)
		{
			Fill01 = FMath::Clamp(Bike->ComboTimeLeft / FMath::Max(0.1f, Bike->ComboWindow), 0.f, 1.f);
		}
		if (Fill01 > 0.f)
		{
			DrawRect(BarCol, RowX, BarY, BarW * Fill01, BarH);
		}
		Y += CbH + 4.f * S;

		// ---- OVERDRIVE countdown slot (one name / one timer; fixed height when inactive)
		{
			const float PrioScale = 0.82f * S;
			float Pw = 0.f, Ph = 0.f;
			GetTextSize(TEXT("OVERDRIVE  x2.0 SCORE  +30% SPEED  00.0s"), Pw, Ph, Small, PrioScale);
			if (bPriority)
			{
				const int32 SpeedPct = FMath::RoundToInt((FMath::Max(1.f, Bike->WheelieRushSpeedFactor) - 1.f) * 100.f);
				const FString OverStr = FString::Printf(TEXT("OVERDRIVE  x%.1f SCORE  +%d%% SPEED  %.1fs"),
					FMath::Max(1.f, Bike->PriorityScoreMult), SpeedPct, FMath::Max(0.f, Bike->PriorityTimeLeft));
				const float OverPulse = 0.86f + 0.14f * FMath::Sin(HudTime * 8.f);
				float tw2 = 0.f, th2 = 0.f;
				GetTextSize(OverStr, tw2, th2, Small, PrioScale);
				DrawTextShadow(OverStr, ColRight - tw2, Y, Small, FLinearColor(kGold.R, kGold.G, kGold.B, OverPulse), PrioScale);
			}
			Y += Ph + 5.f * S;
		}

		// ---- Pursuit status: distance + state text only (no EVADE / BUSTED / ADRENALINE meters)
		{
			const bool bGameOver = Bike->IsGameOver();
			const bool bChase = Bike->bCopChaseActive && !bGameOver;
			const bool bSpotted = !bChase && Bike->bCopSpotted && !bGameOver;
			const float LineScale = 0.88f * S;
			float Pw = 0.f, Ph = 0.f;
			GetTextSize(TEXT("POLICE CHASE  10m   EVADING"), Pw, Ph, Medium, LineScale);
			if (bChase || bSpotted)
			{
				FString Line;
				FLinearColor Col;
				if (bChase)
				{
					Line = FString::Printf(TEXT("POLICE CHASE  %dm"), FMath::Max(0, FMath::RoundToInt(Bike->CopChaseDistance / 100.f)));
					if (Bike->bCopEvading)
					{
						Line += TEXT("   EVADING");
						Col = FLinearColor(0.62f, 0.92f, 0.62f, 0.78f + 0.22f * FMath::Sin(HudTime * 9.f));
					}
					else
					{
						Col = FLinearColor(1.f, 0.36f, 0.28f, 0.82f + 0.18f * FMath::Sin(HudTime * 7.5f));
					}
				}
				else
				{
					Line = FString::Printf(TEXT("SPOTTED!  %dm  GO!"), FMath::Max(0, FMath::RoundToInt(Bike->CopSpotDistance / 100.f)));
					Col = FLinearColor(1.f, 0.72f, 0.22f, 0.78f + 0.22f * FMath::Sin(HudTime * 11.f));
				}
				float tw2 = 0.f;
				GetTextSize(Line, tw2, Ph, Medium, LineScale);
				DrawTextShadow(Line, ColRight - tw2, Y, Medium, Col, LineScale);
			}
			Y += Ph + 4.f * S;
		}
		RightPanelTop = Y + 4.f * S;
	}

	// =====================================================================================
	// OVERDRIVE: golden screen-edge glow (one state for score x2 + speed +30% + wheelie)
	// =====================================================================================
	if (bPriority)
	{
		const float EdgePulse = 0.72f + 0.28f * FMath::Sin(HudTime * 5.2f);
		const FLinearColor EdgeOuter(kGold.R, kGold.G, kGold.B, 0.07f * EdgePulse);
		const FLinearColor EdgeInner(kGold.R, kGold.G, kGold.B, 0.17f * EdgePulse);
		const float Ew1 = 26.f * S, Ew2 = 8.f * S;
		DrawRect(EdgeOuter, 0.f, 0.f, W, Ew1);
		DrawRect(EdgeOuter, 0.f, H - Ew1, W, Ew1);
		DrawRect(EdgeOuter, 0.f, 0.f, Ew1, H);
		DrawRect(EdgeOuter, W - Ew1, 0.f, Ew1, H);
		DrawRect(EdgeInner, 0.f, 0.f, W, Ew2);
		DrawRect(EdgeInner, 0.f, H - Ew2, W, Ew2);
		DrawRect(EdgeInner, 0.f, 0.f, Ew2, H);
		DrawRect(EdgeInner, W - Ew2, 0.f, Ew2, H);
	}

	// Health: red damage flash + pulsing edge warning while low (drawn under the opaque HUD plates).
	{
		const float HealthFracNow = FMath::Clamp(Bike->Health / FMath::Max(1.f, Bike->MaxHealth), 0.f, 1.f);
		const bool bLowHp = HealthFracNow <= FMath::Clamp(Bike->LowHealthFraction, 0.02f, 1.f) && HealthFracNow > 0.f && !Bike->IsGameOver();
		const float LowPulse = bLowHp ? (0.55f + 0.45f * FMath::Sin(HudTime * 6.5f)) : 0.f;
		const float RedAlpha = FMath::Clamp(HealthFlash * 0.9f + (bLowHp ? 0.30f * LowPulse : 0.f), 0.f, 1.f);
		if (RedAlpha > 0.01f)
		{
			if (HealthFlash > 0.f)
			{
				DrawRect(FLinearColor(1.f, 0.10f, 0.06f, 0.07f * HealthFlash), 0.f, 0.f, W, H);
			}
			const FLinearColor RedOuter(1.f, 0.12f, 0.08f, 0.17f * RedAlpha);
			const FLinearColor RedInner(1.f, 0.16f, 0.10f, 0.40f * RedAlpha);
			const float Ew1 = 86.f * S, Ew2 = 26.f * S;
			DrawRect(RedOuter, 0.f, 0.f, W, Ew1);
			DrawRect(RedOuter, 0.f, H - Ew1, W, Ew1);
			DrawRect(RedOuter, 0.f, 0.f, Ew1, H);
			DrawRect(RedOuter, W - Ew1, 0.f, Ew1, H);
			DrawRect(RedInner, 0.f, 0.f, W, Ew2);
			DrawRect(RedInner, 0.f, H - Ew2, W, Ew2);
			DrawRect(RedInner, 0.f, 0.f, Ew2, H);
			DrawRect(RedInner, W - Ew2, 0.f, Ew2, H);
		}
	}

	// =====================================================================================
	// TOP LEFT (desktop): WASD + Space keycaps, highlighting the keys while pressed.
	// Touch mode hides this cluster: the controls themselves are the field card and the temporary
	// tutorial line below is drawn with the feed.
	// =====================================================================================
	if (!bTouchUi)
	{
		const float KeySize = 44.f * S;
		const float Gap = 6.f * S;
		const float X0 = MarginL;
		const float Y0 = MarginTop;
		const float RowW = KeySize * 3.f + Gap * 2.f;
		const float RowY = Y0 + KeySize + Gap;
		const float SpaceY = RowY + KeySize + Gap;
		const float SpaceH = KeySize * 0.62f;

		auto DrawKey = [this, S, Medium](const FString& Label, float X, float Y, float Kw, float Kh, bool bPressed)
		{
			DrawRect(FLinearColor(0.02f, 0.03f, 0.05f, bPressed ? 0.66f : 0.42f), X, Y, Kw, Kh);
			const FLinearColor Border = bPressed ? kGold : kStroke;
			const float Bw = (bPressed ? 2.6f : 1.6f) * S;
			DrawRect(Border, X, Y, Kw, Bw);
			DrawRect(Border, X, Y + Kh - Bw, Kw, Bw);
			DrawRect(Border, X, Y, Bw, Kh);
			DrawRect(Border, X + Kw - Bw, Y, Bw, Kh);
			const float TScale = (Label.Len() > 1 ? 0.95f : 1.5f) * S;
			float Tw = 0.f, Th = 0.f;
			GetTextSize(Label, Tw, Th, Medium, TScale);
			const FLinearColor TextCol = bPressed ? kGold : FLinearColor(0.80f, 0.84f, 0.89f, 0.85f);
			DrawTextShadow(Label, X + (Kw - Tw) * 0.5f, Y + (Kh - Th) * 0.5f - 1.f * S, Medium, TextCol, TScale);
		};

		// W centred above S
		DrawKey(TEXT("W"), X0 + (RowW - KeySize) * 0.5f, Y0, KeySize, KeySize, Bike->bKeyW);
		DrawKey(TEXT("A"), X0, RowY, KeySize, KeySize, Bike->bKeyA);
		DrawKey(TEXT("S"), X0 + KeySize + Gap, RowY, KeySize, KeySize, Bike->bKeyS);
		DrawKey(TEXT("D"), X0 + (KeySize + Gap) * 2.f, RowY, KeySize, KeySize, Bike->bKeyD);
		DrawKey(TEXT("SPACE"), X0, SpaceY, RowW, SpaceH, Bike->bKeySpace);

		// small secondary controls line under the key cluster
		const FString Sub = TEXT("SHIFT / X / MMB skid   Q look back   R reset   M radio   ENTER pause");
		const float SubScale = 0.86f * S;
		DrawTextShadow(Sub, X0, SpaceY + SpaceH + 9.f * S, Small, FLinearColor(kDim.R, kDim.G, kDim.B, 0.62f), SubScale);
	}

	// =====================================================================================
	// TOP RIGHT: drift / speed / health panel, sitting under the right-aligned score + status block
	// (only one screen region for all riding info; the centre stays clear).
	// Touch mode swaps the tall vertical panel for a compact horizontal strip above the right-thumb
	// controls; the ring/score column above it is unchanged.
	// =====================================================================================
	if (bTouchUi)
	{
		DrawTouchStatusStrip(Bike, ColRight, RightPanelTop, S, 190.f * S);
	}
	else
	{
		const FSignatureBikeState& St = Bike->State;
		const FSignatureBikeTuning& T = Bike->Tuning;

		const float PanelW = 184.f * S;
		const float PanelH = 400.f * S;
		const float Px = W - MarginR - PanelW;
		const float Py = RightPanelTop;
		DrawRect(kPlate, Px, Py, PanelW, PanelH);
		DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.95f), Px, Py + PanelH, PanelW, 2.5f * S);

		const bool bChainWindow = St.SkidChain > 0 && !St.bSkidding && St.SkidChainTimer < T.ChainWindow;
		const bool bDriftActive = St.bSkidding || bChainWindow;
		const int32 Chain = FMath::Max(1, St.SkidChain);
		const int32 MaxChain = FMath::Max(1, T.MaxSkidChain);
		const float Ix = Px + 14.f * S;
		const float Iy = Py + 14.f * S;

		// speed readout (the white bar on the right is its gauge; no momentum text or cruise ticks)
		DrawTextShadow(FString::Printf(TEXT("%d km/h"), FMath::RoundToInt(FMath::Abs(St.Speed) * 0.036f)),
			Ix, Iy, Small, FLinearColor(0.90f, 0.92f, 0.96f, 0.92f), 1.10f * S);

		// drift chain / slip block only while a slide or chain window is live (no idle "SLIP 0" / "x1")
		if (bDriftActive)
		{
			const float DriftY = Iy + 26.f * S;
			const float Pip = 9.f * S;
			const float PipGap = 4.f * S;
			for (int32 i = 0; i < MaxChain; ++i)
			{
				const bool bOn = i < Chain;
				DrawRect(bOn ? kYellow : FLinearColor(1.f, 1.f, 1.f, 0.16f), Ix + i * (Pip + PipGap), DriftY, Pip, Pip);
			}
			DrawTextShadow(FString::Printf(TEXT("x%d"), Chain), Ix + MaxChain * (Pip + PipGap) + 5.f * S, DriftY - 6.f * S,
				Medium, Chain > 1 ? kCyan : kWhite, 1.12f * S);
			FString Status;
			FLinearColor StatusCol = kDim;
			if (St.bPerfectDrift)
			{
				Status = TEXT("PERFECT");
				StatusCol = kGold;
			}
			else if (St.bSkidding)
			{
				Status = FString::Printf(TEXT("SLIP %d"), FMath::RoundToInt(FMath::Abs(St.SlipAngleDeg)));
				StatusCol = FLinearColor(0.86f, 0.90f, 0.94f, 0.9f);
			}
			else
			{
				Status = FString::Printf(TEXT("CHAIN %.1fs"), FMath::Max(0.f, FMath::Max(0.f, T.ChainWindow) - St.SkidChainTimer));
			}
			DrawTextShadow(Status, Ix, DriftY + 17.f * S, Small, StatusCol, 0.95f * S);
		}

		// three vertical bars on the right side: health (left) + yellow drift bar + white speed bar (right)
		const float BarW = 12.f * S;
		const float BarTop = Py + 16.f * S;
		const float BarBot = Py + PanelH - 16.f * S;
		const float BarH = BarBot - BarTop;
		const float HealthX = Px + PanelW - 76.f * S;
		const float DriftX = Px + PanelW - 52.f * S;
		const float SpeedX = Px + PanelW - 28.f * S;

		DrawRect(kTrack, HealthX, BarTop, BarW, BarH);
		DrawRect(kTrack, DriftX, BarTop, BarW, BarH);
		DrawRect(kTrack, SpeedX, BarTop, BarW, BarH);

		// health fill: green -> gold -> pulsing red when low; flashes bright on damage
		const float HealthFrac = FMath::Clamp(Bike->Health / FMath::Max(1.f, Bike->MaxHealth), 0.f, 1.f);
		const bool bLowHealth = HealthFrac <= FMath::Clamp(Bike->LowHealthFraction, 0.02f, 1.f) && HealthFrac > 0.f && !Bike->IsGameOver();
		FLinearColor HealthCol = HealthFrac > 0.60f ? FLinearColor(0.42f, 0.90f, 0.56f, 0.96f)
			: (HealthFrac > 0.30f ? kGold : FLinearColor(1.f, 0.30f, 0.24f, 0.96f));
		if (bLowHealth)
		{
			HealthCol.A *= 0.68f + 0.32f * FMath::Sin(HudTime * 8.f);
		}
		if (HealthFrac > 0.f)
		{
			DrawRect(HealthCol, HealthX, BarBot - BarH * HealthFrac, BarW, BarH * HealthFrac);
		}
		for (int32 i = 1; i < 4; ++i)
		{
			DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.42f), HealthX, BarBot - BarH * (i * 0.25f), BarW, 1.2f * S);
		}
		if (HealthFlash > 0.f)
		{
			DrawRect(FLinearColor(1.f, 0.92f, 0.88f, FMath::Clamp(HealthFlash, 0.f, 1.f) * 0.85f), HealthX, BarTop, BarW, BarH);
		}

		// perfect-slip band marker on the drift track (subtle)
		const float Band0 = FMath::Clamp(T.PerfectSlipMinDeg / 70.f, 0.f, 1.f);
		const float Band1 = FMath::Clamp(T.PerfectSlipMaxDeg / 70.f, 0.f, 1.f);
		DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.22f), DriftX, BarBot - BarH * Band1, BarW, BarH * (Band1 - Band0));

		// drift fill: live slip angle while skidding, chain-window countdown while lingering, empty otherwise
		float DriftFill = 0.f;
		FLinearColor DriftCol = kYellow;
		if (St.bSkidding)
		{
			DriftFill = FMath::Clamp(FMath::Abs(St.SlipAngleDeg) / 70.f, 0.f, 1.f);
			if (St.bPerfectDrift)
			{
				DriftCol = kGold;
			}
		}
		else if (bChainWindow)
		{
			DriftFill = FMath::Clamp(1.f - St.SkidChainTimer / FMath::Max(T.ChainWindow, 0.01f), 0.f, 1.f);
			DriftCol = FLinearColor(kYellow.R, kYellow.G, kYellow.B, 0.6f);
		}
		if (DriftFill > 0.f)
		{
			DrawRect(DriftCol, DriftX, BarBot - BarH * DriftFill, BarW, BarH * DriftFill);
		}

		// speed fill: white, scaled to the sprint ceiling; a thin gold tick marks the cruise (no-momentum) top
		const float SprintTop = FMath::Max(T.MaxSpeed * FMath::Max(1.f, T.PedalTopSpeedFactor), 1.f);
		const float CruiseFrac = FMath::Clamp(T.MaxSpeed / SprintTop, 0.f, 1.f);
		DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.42f), SpeedX, BarBot - BarH * CruiseFrac, BarW, 1.5f * S);
		const float SpeedFill = FMath::Clamp(FMath::Abs(St.Speed) / SprintTop, 0.f, 1.f);
		if (SpeedFill > 0.f)
		{
			const FLinearColor SpeedCol = St.Speed > T.MaxSpeed * 1.005f
				? FLinearColor(1.f, 0.87f, 0.52f, 0.96f)
				: FLinearColor(0.90f, 0.92f, 0.96f, 0.92f);
			DrawRect(SpeedCol, SpeedX, BarBot - BarH * SpeedFill, BarW, BarH * SpeedFill);
		}

		// bottom-left: HP numeric; the pending drift bank only while something is actually banked
		const FLinearColor HpCol = HealthFrac > 0.60f ? FLinearColor(0.66f, 0.92f, 0.74f, 0.95f)
			: (HealthFrac > 0.30f ? FLinearColor(kGold.R, kGold.G, kGold.B, 0.95f) : FLinearColor(1.f, 0.45f, 0.36f, 0.98f));
		if (Bike->PendingDriftPoints > 0.5f)
		{
			const float PendingBank = Bike->PendingDriftPoints * Bike->GetScoreMultiplier();
			DrawTextShadow(TEXT("DRIFT"), Ix, Py + PanelH - 102.f * S, Tiny, kGold, 1.0f * S);
			DrawTextShadow(FString::Printf(TEXT("+%d"), FMath::RoundToInt(PendingBank)), Ix - 1.f * S, Py + PanelH - 86.f * S, Large, kWhite, 1.45f * S);
		}
		DrawTextShadow(FString::Printf(TEXT("HP %d"), FMath::RoundToInt(Bike->Health)), Ix, Py + PanelH - 34.f * S, Small, HpCol, 0.92f * S);
	}

	// =====================================================================================
	// FEED: desktop tucks it under the right panel. Touch moves it top-left (the free column above
	// the steering rocker) with a short first-run control hint, so the right-thumb cluster stays clear.
	// =====================================================================================
	for (int32 i = Popups.Num() - 1; i >= 0; --i)
	{
		Popups[i].Age += Dt;
		if (Popups[i].Age >= Popups[i].Duration)
		{
			Popups.RemoveAt(i);
		}
	}
	if (bTouchUi)
	{
		DrawTouchTutorial(Bike, PC, M, S, MarginL, MarginTop);
		DrawTouchRideControls(Bike, PC, M, S);
	}
	{
		const float FeedTop = bTouchUi
			? MarginTop + (Bike->RunTime < 11.f ? 46.f * S : 0.f)
			: RightPanelTop + 400.f * S + 14.f * S;
		const float RowH = (bTouchUi ? 22.f : 24.f) * S;
		const float FeedRight = W - MarginR;
		const int32 MaxRows = bTouchUi ? 2 : 4;
		int32 Row = 0;
		for (int32 i = Popups.Num() - 1; i >= 0 && Row < MaxRows; --i)
		{
			const FSignatureHudPopup& P = Popups[i];
			const float T = FMath::Clamp(P.Age / FMath::Max(P.Duration, 0.01f), 0.f, 1.f);
			// Quick ease-in, hold, then fade the last third.
			const float In = FMath::Clamp(P.Age / 0.12f, 0.f, 1.f);
			const float Out = T < 0.66f ? 1.f : FMath::Max(0.f, (1.f - T) / 0.34f);
			const float Alpha = In * Out;
			const float Slide = (1.f - In) * 12.f * S;
			const float FontScale = FMath::Clamp(P.Scale, 0.82f, 1.12f) * (bTouchUi ? 0.90f : 0.95f) * S;
			float tw = 0.f, th = 0.f;
			GetTextSize(P.Text, tw, th, Medium, FontScale);
			// Keep long lines from running across the screen; shrink to a sane max width.
			const float MaxW = (bTouchUi ? 320.f : 260.f) * S;
			float Fit = 1.f;
			if (tw > MaxW && tw > 1.f)
			{
				Fit = MaxW / tw;
				GetTextSize(P.Text, tw, th, Medium, FontScale * Fit);
			}
			const float X = bTouchUi ? MarginL + Slide : FeedRight - tw + Slide;
			const float Y = FeedTop + Row * RowH;
			FLinearColor C = P.Color;
			C.A = Alpha;
			// accent tick beside the line, matching the message colour
			const float TickX = bTouchUi ? X + tw + 8.f * S : X - 8.f * S;
			DrawRect(FLinearColor(C.R, C.G, C.B, C.A * 0.85f), TickX, Y + 3.f * S, 2.f * S, FMath::Max(8.f * S, th - 3.f * S));
			DrawTextShadow(P.Text, X, Y, Medium, C, FontScale * Fit);
			++Row;
		}
	}
}

void ASignatureHUD::DrawTouchTutorial(ASignatureBikePawn* Bike, ASignaturePlayerController* PC, const FSignatureTouchMetrics& M, float S, float LeftX, float TopY)
{
	if (!Bike || !PC || !GEngine)
	{
		return;
	}
	const float T = FMath::Clamp((11.f - Bike->RunTime) / 2.5f, 0.f, 1.f);
	if (T <= 0.01f)
	{
		return;
	}
	UFont* Medium = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const FLinearColor C = FLinearColor(0.92f, 0.94f, 0.97f, 0.90f * T);
	const FLinearColor CSub = FLinearColor(0.80f, 0.84f, 0.90f, 0.78f * T);
	FString Line1;
	if (PC->IsTiltSteerActive())
	{
		Line1 = TEXT("TILT TO STEER  -  RECENTER TO LEVEL");
	}
	else
	{
		Line1 = TEXT("HOLD LEFT / RIGHT TO STEER  -  AUTO-PEDAL");
	}
	const FString Line2 = TEXT("HOLD SKID TO DRIFT  -  TAP HOP  -  HOLD BRAKE TO STOP");
	DrawTextShadow(Line1, LeftX, TopY, Medium, C, 0.98f * S);
	DrawTextShadow(Line2, LeftX, TopY + 21.f * S, Small, CSub, 0.86f * S);
}

void ASignatureHUD::DrawTouchStatusStrip(ASignatureBikePawn* Bike, float RightEdge, float TopY, float S, float Width)
{
	if (!Bike || !GEngine)
	{
		return;
	}
	UFont* Small = GEngine->GetSmallFont();
	const FSignatureBikeState& St = Bike->State;
	const FSignatureBikeTuning& T = Bike->Tuning;

	const float Pad = 11.f * S;
	const float PanelH = 57.f * S;
	const float Px = RightEdge - Width;
	const float Py = TopY;
	DrawRect(kPlate, Px, Py, Width, PanelH);
	DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.95f), Px, Py + PanelH, Width, 2.5f * S);

	// Speed left, HP right, pending drift bank in the middle when live.
	const float TextY = Py + 7.f * S;
	DrawTextShadow(FString::Printf(TEXT("%d km/h"), FMath::RoundToInt(FMath::Abs(St.Speed) * 0.036f)),
		Px + Pad, TextY, Small, FLinearColor(0.90f, 0.92f, 0.96f, 0.92f), 1.02f * S);
	const float HealthFrac = FMath::Clamp(Bike->Health / FMath::Max(1.f, Bike->MaxHealth), 0.f, 1.f);
	const FLinearColor HpCol = HealthFrac > 0.60f ? FLinearColor(0.66f, 0.92f, 0.74f, 0.95f)
		: (HealthFrac > 0.30f ? kGold : FLinearColor(1.f, 0.45f, 0.36f, 0.98f));
	const FString HpStr = FString::Printf(TEXT("HP %d"), FMath::RoundToInt(Bike->Health));
	float HpW = 0.f, HpH = 0.f;
	GetTextSize(HpStr, HpW, HpH, Small, 1.02f * S);
	DrawTextShadow(HpStr, RightEdge - Pad - HpW, TextY, Small, HpCol, 1.02f * S);
	if (Bike->PendingDriftPoints > 0.5f)
	{
		const int32 Bank = FMath::RoundToInt(Bike->PendingDriftPoints * Bike->GetScoreMultiplier());
		const FString DriftStr = FString::Printf(TEXT("+%d"), Bank);
		float Dw = 0.f, Dh = 0.f;
		GetTextSize(DriftStr, Dw, Dh, Small, 0.96f * S);
		DrawTextShadow(DriftStr, Px + Width * 0.5f - Dw * 0.5f, TextY, Small, kGold, 0.96f * S);
	}

	// Three horizontal gauges: health | drift | speed.
	const float Gap = 6.f * S;
	const float InnerW = Width - Pad * 2.f;
	const float SegW = (InnerW - Gap * 2.f) / 3.f;
	const float BarY = Py + PanelH - 18.f * S;
	const float BarH = 5.f * S;
	const float Hx = Px + Pad;
	const float Dx = Hx + SegW + Gap;
	const float Sx = Dx + SegW + Gap;
	DrawRect(kTrack, Hx, BarY, SegW, BarH);
	DrawRect(kTrack, Dx, BarY, SegW, BarH);
	DrawRect(kTrack, Sx, BarY, SegW, BarH);

	// health
	const bool bLow = HealthFrac <= FMath::Clamp(Bike->LowHealthFraction, 0.02f, 1.f) && !Bike->IsGameOver();
	FLinearColor HealthCol = HealthFrac > 0.60f ? FLinearColor(0.42f, 0.90f, 0.56f, 0.96f)
		: (HealthFrac > 0.30f ? kGold : FLinearColor(1.f, 0.30f, 0.24f, 0.96f));
	if (bLow)
	{
		HealthCol.A *= 0.68f + 0.32f * FMath::Sin(HudTime * 8.f);
	}
	if (HealthFrac > 0.f)
	{
		DrawRect(HealthCol, Hx, BarY, SegW * HealthFrac, BarH);
	}
	if (HealthFlash > 0.f)
	{
		DrawRect(FLinearColor(1.f, 0.92f, 0.88f, FMath::Clamp(HealthFlash, 0.f, 1.f) * 0.85f), Hx, BarY, SegW, BarH);
	}

	// drift (slide or chain window)
	float DriftFill = 0.f;
	FLinearColor DriftCol = kYellow;
	const bool bChainWindow = St.SkidChain > 0 && !St.bSkidding && St.SkidChainTimer < T.ChainWindow;
	if (St.bSkidding)
	{
		DriftFill = FMath::Clamp(FMath::Abs(St.SlipAngleDeg) / 70.f, 0.f, 1.f);
		if (St.bPerfectDrift)
		{
			DriftCol = kGold;
		}
	}
	else if (bChainWindow)
	{
		DriftFill = FMath::Clamp(1.f - St.SkidChainTimer / FMath::Max(T.ChainWindow, 0.01f), 0.f, 1.f);
		DriftCol = FLinearColor(kYellow.R, kYellow.G, kYellow.B, 0.6f);
	}
	if (DriftFill > 0.f)
	{
		DrawRect(DriftCol, Dx, BarY, SegW * DriftFill, BarH);
	}

	// speed (against sprint ceiling)
	const float SprintTop = FMath::Max(T.MaxSpeed * FMath::Max(1.f, T.PedalTopSpeedFactor), 1.f);
	const float CruiseFrac = FMath::Clamp(T.MaxSpeed / SprintTop, 0.f, 1.f);
	const float SpeedFill = FMath::Clamp(FMath::Abs(St.Speed) / SprintTop, 0.f, 1.f);
	DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.42f), Sx + SegW * CruiseFrac - 1.f * S, BarY - 1.5f * S, 2.f * S, BarH + 3.f * S);
	if (SpeedFill > 0.f)
	{
		const FLinearColor SpeedCol = St.Speed > T.MaxSpeed * 1.005f
			? FLinearColor(1.f, 0.87f, 0.52f, 0.96f)
			: FLinearColor(0.90f, 0.92f, 0.96f, 0.92f);
		DrawRect(SpeedCol, Sx, BarY, SegW * SpeedFill, BarH);
	}
}

void ASignatureHUD::DrawTouchRideControls(ASignatureBikePawn* Bike, ASignaturePlayerController* PC, const FSignatureTouchMetrics& M, float S)
{
	if (!PC || PC->GetTouchScreen() != ESignatureTouchScreen::Ride || !GEngine)
	{
		return;
	}
	TArray<FSignatureTouchButtonRect> Buttons;
	PC->GetActiveTouchButtons(Buttons);
	if (Buttons.Num() == 0)
	{
		return;
	}
	UFont* Medium = GEngine->GetMediumFont();
	UFont* Small = GEngine->GetSmallFont();
	const float Border = FMath::Max(1.5f, 1.6f * M.K);

	auto DrawPlate = [this, Border, &M](const FBox2D& R, bool bPressed, bool bPrimary)
	{
		const float X = R.Min.X, Y = R.Min.Y, W = R.Max.X - R.Min.X, H = R.Max.Y - R.Min.Y;
		const FLinearColor Fill = bPressed
			? FLinearColor(0.42f, 0.30f, 0.07f, 0.86f)
			: FLinearColor(0.015f, 0.022f, 0.034f, bPrimary ? 0.60f : 0.48f);
		DrawRect(Fill, X, Y, W, H);
		const FLinearColor Edge = bPressed ? kGold
			: (bPrimary ? FLinearColor(kGold.R, kGold.G, kGold.B, 0.82f) : FLinearColor(0.80f, 0.84f, 0.90f, 0.72f));
		DrawRect(Edge, X, Y, W, Border);
		DrawRect(Edge, X, Y + H - Border, W, Border);
		DrawRect(Edge, X, Y, Border, H);
		DrawRect(Edge, X + W - Border, Y, Border, H);
		DrawRect(FLinearColor(1.f, 1.f, 1.f, bPressed ? 0.10f : 0.06f), X + Border, Y + Border, W - Border * 2.f, 1.5f * M.K);
	};

	auto DrawCenteredText = [this](const FString& Text, UFont* Font, float Scale, float Cx, float Y, const FLinearColor& Col, float Shadow)
	{
		float Tw = 0.f, Th = 0.f;
		GetTextSize(Text, Tw, Th, Font, Scale);
		DrawTextShadow(Text, Cx - Tw * 0.5f, Y, Font, Col, Scale);
	};

	auto DrawLabelButton = [&](const FBox2D& R, const TCHAR* Label, const TCHAR* Sub, bool bPressed, bool bPrimary, float LabelScale, float SubScale)
	{
		DrawPlate(R, bPressed, bPrimary);
		const float Cx = (R.Min.X + R.Max.X) * 0.5f;
		const float Cy = (R.Min.Y + R.Max.Y) * 0.5f;
		float Lw = 0.f, Lh = 0.f, Sw = 0.f, Sh = 0.f;
		GetTextSize(Label, Lw, Lh, Medium, LabelScale);
		if (Sub && Sub[0] != 0)
		{
			GetTextSize(Sub, Sw, Sh, Small, SubScale);
			const float Gap = 3.f * M.K;
			const float Total = Lh + Gap + Sh;
			const float Y0 = Cy - Total * 0.5f;
			DrawCenteredText(Label, Medium, LabelScale, Cx, Y0 - 1.f * M.K, bPressed ? kGoldHi : kWhite, 1.5f * S);
			DrawCenteredText(Sub, Small, SubScale, Cx, Y0 + Lh + Gap, bPressed ? kGold : FLinearColor(0.82f, 0.86f, 0.92f, 0.78f), 1.2f * S);
		}
		else
		{
			DrawCenteredText(Label, Medium, LabelScale, Cx, Cy - Lh * 0.5f - 1.f * M.K, bPressed ? kGoldHi : kWhite, 1.5f * S);
		}
	};

	for (const FSignatureTouchButtonRect& E : Buttons)
	{
		const bool bDown = PC->IsTouchButtonDown(E.Button);
		const FBox2D& R = E.Rect;
		const float Cx = (R.Min.X + R.Max.X) * 0.5f;
		const float Cy = (R.Min.Y + R.Max.Y) * 0.5f;
		const float W = R.Max.X - R.Min.X;
		const float H = R.Max.Y - R.Min.Y;
		switch (E.Button)
		{
		case ESignatureTouchButton::Skid:
			DrawLabelButton(R, TEXT("SKID"), TEXT("HOLD"), bDown, true, 1.42f * S, 0.78f * S);
			break;
		case ESignatureTouchButton::Hop:
			DrawLabelButton(R, TEXT("HOP"), TEXT("TAP"), bDown, false, 1.28f * S, 0.76f * S);
			break;
		case ESignatureTouchButton::Brake:
			DrawLabelButton(R, TEXT("BRAKE"), TEXT("HOLD"), bDown, false, 1.10f * S, 0.74f * S);
			break;
		case ESignatureTouchButton::LookBack:
			DrawLabelButton(R, TEXT("LOOK"), TEXT("HOLD"), bDown, false, 1.02f * S, 0.72f * S);
			break;
		case ESignatureTouchButton::Recenter:
			DrawLabelButton(R, TEXT("RECENTER"), TEXT("TILT STEER"), bDown, false, 1.08f * S, 0.72f * S);
			break;
		case ESignatureTouchButton::SteerLeft:
		case ESignatureTouchButton::SteerRight:
		{
			DrawPlate(R, bDown, false);
			const float Sign = E.Button == ESignatureTouchButton::SteerLeft ? -1.f : 1.f;
			const float Sz = FMath::Min(W, H) * 0.21f;
			const float Thick = FMath::Max(3.f, 3.6f * M.K);
			const FLinearColor Ink = bDown ? kGoldHi : FLinearColor(0.96f, 0.98f, 1.f, 0.95f);
			const float TipX = Cx + Sign * Sz * 0.52f;
			const float TailX = Cx - Sign * Sz * 0.48f;
			DrawLine(TipX, Cy, TailX, Cy - Sz, Ink, Thick);
			DrawLine(TipX, Cy, TailX, Cy + Sz, Ink, Thick);
			break;
		}
		case ESignatureTouchButton::Pause:
		{
			DrawPlate(R, bDown, false);
			const float BarW = FMath::Max(4.f, 4.6f * M.K);
			const float BarH = H * 0.42f;
			DrawRect(bDown ? kGold : kWhite, Cx - BarW - 3.f * M.K, Cy - BarH * 0.5f, BarW, BarH);
			DrawRect(bDown ? kGold : kWhite, Cx + 3.f * M.K, Cy - BarH * 0.5f, BarW, BarH);
			break;
		}
		default:
			break;
		}

		// Tilt live-level indicator above the RECENTER button.
		if (E.Button == ESignatureTouchButton::Recenter)
		{
			const float GaugeH = 5.f * M.K;
			const float Gy = R.Min.Y - 20.f * M.K;
			DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.16f), R.Min.X, Gy, W, GaugeH);
			const float Mid = Cx;
			const float Steer = FMath::Clamp(PC->GetVirtualInput().Steer, -1.f, 1.f);
			if (FMath::Abs(Steer) > 0.01f)
			{
				const float FillW = FMath::Abs(Steer) * W * 0.5f;
				DrawRect(kGold, Steer >= 0.f ? Mid : Mid - FillW, Gy, FillW, GaugeH);
			}
			DrawRect(kWhite, Mid - 1.2f * M.K, Gy - 2.f * M.K, 2.4f * M.K, GaugeH + 4.f * M.K);
		}
	}
	(void)Bike;
}
