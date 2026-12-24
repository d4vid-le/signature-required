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
};
