// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "SignatureHUD.generated.h"

USTRUCT()
struct FSignatureHudPopup
{
	GENERATED_BODY()

	FString Text;
	FLinearColor Color = FLinearColor::White;
	float Age = 0.f;
	float Duration = 1.4f;
	float Scale = 1.f;
};

class ASignatureBikePawn;
class ASignaturePlayerController;
struct FSignatureTouchMetrics;
class UFont;

/** Top-level screen drawn above the ride HUD. */
enum class ESignatureOverlay : uint8
{
	None,
	Paused,
	Won,
	Busted,
	Wrecked,
	HeadOn
};

/**
 * Code-drawn game HUD (works in editor PIE and the Wasm build):
 *  - right column (top to bottom): SCORE counter (rolls + pulses on gain), the RINGS LEFT manifest
 *    (remaining count, /80 goal, 20x4 pip grid that fills with each ring), COMBO xN + a three-arc
 *    LINK glyph + decay bar, one OVERDRIVE countdown line, and the pursuit status line.
 *  - right panel under that: speed readout + live drift chain/slip block, three vertical bars (health,
 *    drift, speed); damage flashes health and pulses a red screen-edge vignette.
 *  - right feed under the panel + top-left keycaps + secondary controls.
 *  - full-screen dispatch-slip cards for pause, win, and game over (Busted / Wrecked / Head-on),
 *    animated on the real-time clock so the pause card still settles while the world is paused.
 */
UCLASS()
class SIGNATUREREQUIRED_API ASignatureHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Queue a right-feed event/score line (radio track cards use a longer Duration). */
	void PushPopup(const FString& Text, const FLinearColor& Color, float Scale = 1.f, float Duration = 1.4f);

private:
	UPROPERTY()
	TArray<FSignatureHudPopup> Popups;

	float DisplayedScore = 0.f;
	float LastTargetScore = 0.f;
	float ScorePulse = 0.f;
	float HudTime = 0.f;
	bool bScoreInit = false;
	bool bHealthInit = false;
	float PrevHealth = 0.f;
	float HealthFlash = 0.f;

	/** Project display font (Black / BoldCondensed / Mono faces) shared by the manifest + overlay cards. */
	UPROPERTY()
	TObjectPtr<UFont> HudDisplayFont;

	// ---- ring manifest / overlay state
	ESignatureOverlay ActiveOverlay = ESignatureOverlay::None;
	float OverlayStartReal = 0.f;
	int32 LastRingsSeen = 0;
	float RingPulse = 0.f;
	float RingWarnPulse = 0.f;

	float TextWidth(const FString& Text, UFont* Font, float Scale) const;
	void DrawTextShadow(const FString& Text, float X, float Y, UFont* Font, const FLinearColor& Color, float Scale);
	/** Three-arc link glyph mirroring the primed ring motif; the third arc pulses when it is the next link. */
	void DrawLinkArcs(float CenterX, float CenterY, float Radius, int32 Filled, float ThirdPulse, const FLinearColor& Lit, const FLinearColor& Dim, float Thickness);
	void DrawRideHud(ASignatureBikePawn* Bike, float W, float H, float Dt);
	/** Draws the RINGS LEFT number + 80-pip manifest; returns the bottom Y of the manifest grid. */
	void DrawRingObjective(ASignatureBikePawn* Bike, float RightEdge, float TopY, float S, float Dt, float& OutBottomY);
	/** Draws the rolling score with the project Black face (comma grouped); returns its reserved slot height. */
	float DrawScoreNumber(float RightEdge, float TopY, float S, float Value, float Pulse, const FLinearColor& Color);
	/** Draws the pause / win / game-over dispatch card. Age is real seconds since the screen opened. */
	void DrawOverlay(ESignatureOverlay Overlay, ASignatureBikePawn* Bike, float Age, float RealNow, float W, float H);

	// ---- touch-mode riding HUD
	void DrawTouchRideControls(ASignatureBikePawn* Bike, ASignaturePlayerController* PC, const FSignatureTouchMetrics& M, float S);
	void DrawTouchStatusStrip(ASignatureBikePawn* Bike, float RightEdge, float TopY, float S, float Width);
	void DrawTouchTutorial(ASignatureBikePawn* Bike, ASignaturePlayerController* PC, const FSignatureTouchMetrics& M, float S, float LeftX, float TopY);
};
