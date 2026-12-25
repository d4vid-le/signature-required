// Copyright (c) dblab. Signature Required.

#include "SignatureGameMode.h"
#include "SignatureBikePawn.h"
#include "SignatureHUD.h"
#include "SignatureTraffic.h"
#include "Engine/World.h"
#include "HAL/Platform.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#if PLATFORM_WASM
#include <emscripten/emscripten.h>
namespace
{
	// Wasm's game thread can be a worker, so page globals are read on the main runtime thread.
	bool WebGate_StartRequested()
	{
		return MAIN_THREAD_EM_ASM_INT({
			return (typeof window !== 'undefined' && window.__srGateStart === true) ? 1 : 0;
		}) != 0;
	}

	bool WebGate_HasShell()
	{
		return MAIN_THREAD_EM_ASM_INT({
			return (typeof window !== 'undefined' && window.__srGateShell === true) ? 1 : 0;
		}) != 0;
	}
}
#endif

ASignatureGameMode::ASignatureGameMode()
{
	DefaultPawnClass = ASignatureBikePawn::StaticClass();
	HUDClass = ASignatureHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
}

void ASignatureGameMode::StartPlay()
{
	Super::StartPlay();
#if PLATFORM_WASM
	// Held until the HTML start gate stamps SIGNED; tests can opt out with -NoWebStartGate.
	bAwaitingStart = !FParse::Param(FCommandLine::Get(), TEXT("NoWebStartGate"));
#endif
	// Two-way moving traffic only on the city loop map (Lvl_FeelTest stays a clean handling sandbox).
	if (UWorld* W = GetWorld())
	{
		if (W->GetMapName().Contains(TEXT("Lvl_City")))
		{
			W->SpawnActor<ASignatureTraffic>(ASignatureTraffic::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator);
		}
	}
}

void ASignatureGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bAwaitingStart)
	{
		return;
	}
	bool bStart = false;
#if PLATFORM_WASM
	bStart = WebGate_StartRequested();
	if (!bStart && !WebGate_HasShell())
	{
		// Fallback for a build served without the intro shell: a raw Space press still starts the ride.
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			const bool bDown = PC->IsInputKeyDown(EKeys::SpaceBar);
			bStart = bDown && !bPrevStartDown;
			bPrevStartDown = bDown;
		}
	}
#endif
	if (bStart)
	{
		bAwaitingStart = false;
		UE_LOG(LogTemp, Display, TEXT("[SignatureGameMode] start gate released"));
	}
}
