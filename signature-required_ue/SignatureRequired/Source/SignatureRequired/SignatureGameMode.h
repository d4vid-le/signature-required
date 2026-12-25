// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "SignatureGameMode.generated.h"

UCLASS()
class SIGNATUREREQUIRED_API ASignatureGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASignatureGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** False while the Web start gate is waiting for the title card's Space/SIGNED handshake. */
	bool IsRideStarted() const { return !bAwaitingStart; }

private:
	/** Web only: simulation stays on the hero pose until intro.js sets window.__srGateStart. */
	bool bAwaitingStart = false;
	bool bPrevStartDown = false;
};
