// Copyright (c) dblab. Signature Required.

#include "SignatureGameMode.h"
#include "SignatureBikePawn.h"
#include "SignatureHUD.h"
#include "SignatureTraffic.h"
#include "Engine/World.h"

ASignatureGameMode::ASignatureGameMode()
{
	DefaultPawnClass = ASignatureBikePawn::StaticClass();
	HUDClass = ASignatureHUD::StaticClass();
}

void ASignatureGameMode::StartPlay()
{
	Super::StartPlay();
	// Two-way moving traffic only on the city loop map (Lvl_FeelTest stays a clean handling sandbox).
	if (UWorld* W = GetWorld())
	{
		if (W->GetMapName().Contains(TEXT("Lvl_City")))
		{
			W->SpawnActor<ASignatureTraffic>(ASignatureTraffic::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}
}
