// Copyright (c) dblab. Signature Required.

#include "SignatureHUD.h"

#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "SignatureBikePawn.h"

namespace
{
	const FLinearColor kGold(0.94f, 0.71f, 0.16f, 1.f);
	const FLinearColor kYellow(0.95f, 0.86f, 0.28f, 1.f);
	const FLinearColor kWhite(0.93f, 0.94f, 0.95f, 1.f);
	const FLinearColor kDim(0.72f, 0.76f, 0.82f, 0.82f);
	const FLinearColor kCyan(0.55f, 0.88f, 1.f, 1.f);
	const FLinearColor kPlate(0.03f, 0.04f, 0.06f, 0.55f);
	const FLinearColor kTrack(1.f, 1.f, 1.f, 0.15f);
	const FLinearColor kStroke(0.72f, 0.76f, 0.82f, 0.55f);
}

void ASignatureHUD::PushPopup(const FString& Text, const FLinearColor& Color, float Scale)
{
	FSignatureHudPopup P;
	P.Text = Text;
	P.Color = Color;
	P.Scale = Scale;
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

void ASignatureHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !GEngine)
	{
		return;
	}
	ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(GetOwningPawn());
	if (!Bike || Bike->IsIntroActive())
	{
		return;
	}

	const float Dt = GetWorld() ? FMath::Min(GetWorld()->GetDeltaSeconds(), 0.05f) : 1.f / 60.f;
	HudTime += Dt;

	const float W = static_cast<float>(Canvas->SizeX);
	const float H = static_cast<float>(Canvas->SizeY);
	const float S = FMath::Clamp(H / 1080.f, 0.6f, 2.4f);
	const float Margin = 34.f * S;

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

	// =====================================================================================
	// TOP CENTRE: score + Arizona can counter
	// =====================================================================================
	{
		const float Cx = W * 0.5f;
		const FString Num = FString::Printf(TEXT("%d"), FMath::RoundToInt(DisplayedScore));
		const float Pulse = ScorePulse * ScorePulse;
		const float NumScale = (2.25f + 0.45f * Pulse) * S;
		const float Nw = TextWidth(Num, Large, NumScale);
		float nw2 = 0.f, nh = 0.f;
		GetTextSize(Num, nw2, nh, Large, NumScale);
		const float NumY = Margin;
		const FLinearColor NumCol = FMath::Lerp(kWhite, kGold, FMath::Clamp(ScorePulse * 1.2f, 0.f, 1.f));
		DrawTextShadow(Num, Cx - Nw * 0.5f, NumY, Large, NumCol, NumScale);

		const FString Cans = FString::Printf(TEXT("ARIZONA CAN  x%d    HALO  x%d"), Bike->ArizonaCansCollected, Bike->HalosCollected);
		const float CanScale = 0.95f * S;
		const float Cw = TextWidth(Cans, Small, CanScale);
		DrawTextShadow(Cans, Cx - Cw * 0.5f, NumY + nh + 6.f * S, Small, kDim, CanScale);
	}

	// =====================================================================================
	// TOP LEFT: WASD + Space keycaps, highlighting the keys while pressed
	// =====================================================================================
	{
		const float KeySize = 44.f * S;
		const float Gap = 6.f * S;
		const float X0 = Margin;
		const float Y0 = Margin;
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
		const FString Sub = TEXT("SHIFT / X / MMB skid   R reset");
		const float SubScale = 0.86f * S;
		DrawTextShadow(Sub, X0, SpaceY + SpaceH + 9.f * S, Small, FLinearColor(kDim.R, kDim.G, kDim.B, 0.62f), SubScale);
	}

	// =====================================================================================
	// TOP RIGHT: vertical drift / speed panel
	// =====================================================================================
	{
		const FSignatureBikeState& St = Bike->State;
		const FSignatureBikeTuning& T = Bike->Tuning;

		const float PanelW = 156.f * S;
		const float PanelH = 400.f * S;
		const float Px = W - Margin - PanelW;
		const float Py = Margin;
		DrawRect(kPlate, Px, Py, PanelW, PanelH);
		DrawRect(FLinearColor(kGold.R, kGold.G, kGold.B, 0.95f), Px, Py + PanelH, PanelW, 2.5f * S);

		const bool bChainWindow = St.SkidChain > 0 && !St.bSkidding && St.SkidChainTimer < T.ChainWindow;
		const bool bDriftActive = St.bSkidding || bChainWindow;
		const int32 Chain = FMath::Max(1, St.SkidChain);
		const int32 MaxChain = FMath::Max(1, T.MaxSkidChain);

		// chain pips (stacked at the top-left) + xN
		const float Pip = 11.f * S;
		const float PipGap = 5.f * S;
		const float Ix = Px + 14.f * S;
		const float Iy = Py + 14.f * S;
		for (int32 i = 0; i < MaxChain; ++i)
		{
			const bool bOn = i < Chain && bDriftActive;
			DrawRect(bOn ? kYellow : FLinearColor(1.f, 1.f, 1.f, 0.16f), Ix, Iy + i * (Pip + PipGap), Pip, Pip);
		}
		const FString ChainStr = FString::Printf(TEXT("x%d"), Chain);
		DrawTextShadow(ChainStr, Ix + Pip + 7.f * S, Iy - 4.f * S, Medium, Chain > 1 ? kCyan : kWhite, 1.25f * S);

		// status line: SLIP xx deg / PERFECT / chain window countdown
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
		else if (bChainWindow)
		{
			Status = FString::Printf(TEXT("%.1fs"), FMath::Max(0.f, T.ChainWindow - St.SkidChainTimer));
		}
		else
		{
			Status = TEXT("SLIP 0");
		}
		const float StatusY = Iy + MaxChain * (Pip + PipGap) + 8.f * S;
		DrawTextShadow(Status, Ix, StatusY, Small, StatusCol, 0.95f * S);

		// numeric speed under the status so the white bar reads clearly as speed
		{
			const FString SpdStr = FString::Printf(TEXT("%d km/h"), FMath::RoundToInt(FMath::Abs(St.Speed) * 0.036f));
			DrawTextShadow(SpdStr, Ix, StatusY + 22.f * S, Small, FLinearColor(0.90f, 0.92f, 0.96f, 0.88f), 1.05f * S);
			// sustained pedalling momentum: show the unlocked sprint percentage while it is building / held
			if (St.PedalMomentum > 0.02f)
			{
				const float ExtraPct = St.PedalMomentum * (FMath::Max(1.f, T.PedalTopSpeedFactor) - 1.f) * 100.f;
				const FString MomStr = FString::Printf(TEXT("PEDAL +%.0f%%"), ExtraPct);
				DrawTextShadow(MomStr, Ix, StatusY + 39.f * S, Tiny, FLinearColor(kGold.R, kGold.G, kGold.B, 0.85f), 0.95f * S);
			}
		}

		// two vertical bars on the right side: yellow drift bar (left) + white speed bar (right)
		const float BarW = 12.f * S;
		const float BarTop = Py + 16.f * S;
		const float BarBot = Py + PanelH - 16.f * S;
		const float BarH = BarBot - BarTop;
		const float DriftX = Px + PanelW - 52.f * S;
		const float SpeedX = Px + PanelW - 28.f * S;

		DrawRect(kTrack, DriftX, BarTop, BarW, BarH);
		DrawRect(kTrack, SpeedX, BarTop, BarW, BarH);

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

		// bottom-left: DRIFT label + pending points
		DrawTextShadow(TEXT("DRIFT"), Ix, Py + PanelH - 68.f * S, Tiny, kGold, 1.0f * S);
		const FString PStr = FString::Printf(TEXT("+%d"), FMath::RoundToInt(Bike->PendingDriftPoints));
		DrawTextShadow(PStr, Ix - 1.f * S, Py + PanelH - 52.f * S, Large, kWhite, 1.55f * S);
	}

	// =====================================================================================
	// RIGHT FEED: event/score feedback tucked underneath the speed + drift panel.
	// The centre of the screen stays clear while riding; newest entries sit at the top.
	// =====================================================================================
	for (int32 i = Popups.Num() - 1; i >= 0; --i)
	{
		Popups[i].Age += Dt;
		if (Popups[i].Age >= Popups[i].Duration)
		{
			Popups.RemoveAt(i);
		}
	}
	{
		// matches the top-right drift/speed plate: top = Margin, height = 400 * S
		const float FeedTop = Margin + 400.f * S + 14.f * S;
		const float RowH = 24.f * S;
		const float RightEdge = W - Margin;
		int32 Row = 0;
		for (int32 i = Popups.Num() - 1; i >= 0 && Row < 4; --i)
		{
			const FSignatureHudPopup& P = Popups[i];
			const float T = FMath::Clamp(P.Age / FMath::Max(P.Duration, 0.01f), 0.f, 1.f);
			// Quick ease-in, hold, then fade the last third.
			const float In = FMath::Clamp(P.Age / 0.12f, 0.f, 1.f);
			const float Out = T < 0.66f ? 1.f : FMath::Max(0.f, (1.f - T) / 0.34f);
			const float Alpha = In * Out;
			const float Slide = (1.f - In) * 12.f * S;
			const float FontScale = FMath::Clamp(P.Scale, 0.82f, 1.12f) * 0.95f * S;
			float tw = 0.f, th = 0.f;
			GetTextSize(P.Text, tw, th, Medium, FontScale);
			// Keep long lines from running across the screen; shrink to a sane max width.
			const float MaxW = 260.f * S;
			float Fit = 1.f;
			if (tw > MaxW && tw > 1.f)
			{
				Fit = MaxW / tw;
				GetTextSize(P.Text, tw, th, Medium, FontScale * Fit);
			}
			const float X = RightEdge - tw + Slide;
			const float Y = FeedTop + Row * RowH;
			FLinearColor C = P.Color;
			C.A = Alpha;
			// small accent tick to the left of the line, matching the message colour
			DrawRect(FLinearColor(C.R, C.G, C.B, C.A * 0.85f), X - 8.f * S, Y + 3.f * S, 2.f * S, FMath::Max(8.f * S, th - 3.f * S));
			DrawTextShadow(P.Text, X, Y, Medium, C, FontScale * Fit);
			++Row;
		}
	}
}
