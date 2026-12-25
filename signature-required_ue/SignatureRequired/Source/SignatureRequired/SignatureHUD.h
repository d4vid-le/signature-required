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

/**
 * Code-drawn game HUD (works in editor PIE and the Wasm build):
 *  - top right: SCORE counter (rolls + pulses on gain)
 *  - top left: DBLAB brand + Arizona can counter
 *  - bottom right: speed (km/h) + speed bar
 *  - bottom centre: drift widget while sliding / chain window is open (pending points, chain pips, slip bar with
 *    the perfect-angle band)
 *  - bottom left: key hints (dim after the first 12 s)
 *  - right feed below the speed/drift panel: event + score lines ("DRIFT +214", "PERFECT DRIFT +402",
 *    "HOP +85", "ARIZONA CAN +250", "POTHOLE!", police events). Nothing transient is drawn mid-screen.
 */
UCLASS()
class SIGNATUREREQUIRED_API ASignatureHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

	/** Queue a right-feed event/score line. */
	void PushPopup(const FString& Text, const FLinearColor& Color, float Scale = 1.f);

private:
	UPROPERTY()
	TArray<FSignatureHudPopup> Popups;

	float DisplayedScore = 0.f;
	float LastTargetScore = 0.f;
	float ScorePulse = 0.f;
	float HudTime = 0.f;
	bool bScoreInit = false;

	float TextWidth(const FString& Text, UFont* Font, float Scale) const;
	void DrawTextShadow(const FString& Text, float X, float Y, UFont* Font, const FLinearColor& Color, float Scale);
};
