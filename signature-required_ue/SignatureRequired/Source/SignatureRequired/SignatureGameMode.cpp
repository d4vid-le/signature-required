// Copyright (c) dblab. Signature Required.

#include "SignatureGameMode.h"
#include "SignatureBikePawn.h"
#include "SignatureHUD.h"
#include "SignaturePlayerController.h"
#include "SignatureTraffic.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/Platform.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundWave.h"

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

namespace
{
	enum ESignatureMusic : int32
	{
		Music_Chase = 0,
		Music_TropicalDream = 1,
		Music_SunnyHolidays = 2,
		Music_Happy = 3,
		Music_Runner = 4,
	};

	struct FSignatureMusicDef
	{
		const TCHAR* AssetPath;
		const TCHAR* Title;
		const TCHAR* Artist;
		/** Per-track trim: measured loudness equalisation under MusicMasterVolume. */
		float TrackGain;
		/** Source length in seconds (used to hand over at a short song's natural ending instead of looping it first). */
		float DurationSeconds;
	};

	// M radio cycle order: The Chase -> Tropical Dream -> Sunny Holidays -> Happy Trails -> runner2088.mp3 -> ...
	// The first NumAutoRotationTracks (0..3) also form the automatic rotation bags.
	const FSignatureMusicDef GMusic[ASignatureGameMode::NumMusicTracks] =
	{
		{ TEXT("/Game/SignatureRequired/Audio/Music/SW_Music_TheChase.SW_Music_TheChase"), TEXT("The Chase"), TEXT("Hotham"), 0.86f, 217.45f },
		{ TEXT("/Game/SignatureRequired/Audio/Music/SW_Music_TropicalDream.SW_Music_TropicalDream"), TEXT("Tropical Dream"), TEXT("Surf House Productions"), 0.57f, 254.55f },
		{ TEXT("/Game/SignatureRequired/Audio/Music/SW_Music_SunnyHolidays.SW_Music_SunnyHolidays"), TEXT("Sunny Holidays"), TEXT("Surf House Productions"), 0.56f, 244.90f },
		{ TEXT("/Game/SignatureRequired/Audio/Music/SW_Music_HappyTrails.SW_Music_HappyTrails"), TEXT("Happy Trails"), TEXT("Purrple Cat"), 0.93f, 138.65f },
		{ TEXT("/Game/SignatureRequired/Audio/Music/SW_Music_Runner2088.SW_Music_Runner2088"), TEXT("runner2088.mp3"), TEXT("wekont"), 1.00f, 97.12f },
	};

	const FLinearColor kRadioPopupColor(0.94f, 0.71f, 0.16f, 0.96f);
}

ASignatureGameMode::ASignatureGameMode()
{
	PlayerControllerClass = ASignaturePlayerController::StaticClass();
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
	SetupMusic();
}

void ASignatureGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	for (UAudioComponent* Comp : MusicComps)
	{
		if (Comp)
		{
			Comp->Stop();
		}
	}
	Super::EndPlay(EndPlayReason);
}

// ============================================================================ music director

void ASignatureGameMode::SetupMusic()
{
	MusicWaves.Init(nullptr, NumMusicTracks);
	MusicComps.Init(nullptr, NumMusicTracks);
	MusicGain.Init(0.f, NumMusicTracks);
	MusicTarget.Init(0.f, NumMusicTracks);
	bMusicEnabled = !FParse::Param(FCommandLine::Get(), TEXT("NoMusic"));

	// Four-minute rotation by default. -MusicRotationSeconds=N overrides it for smoke tests / tuning.
	MusicRotationSeconds = 240.f;
	FParse::Value(FCommandLine::Get(), TEXT("MusicRotationSeconds="), MusicRotationSeconds);
	MusicRotationSeconds = FMath::Clamp(MusicRotationSeconds, 5.f, 3600.f);

	// Fresh shuffle order every session. -MusicSeed=N gives tests a repeatable order.
	uint32 RotationSeed = static_cast<uint32>(FPlatformTime::Cycles64());
	int32 SeedOverride = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("MusicSeed="), SeedOverride))
	{
		RotationSeed = static_cast<uint32>(SeedOverride);
	}
	RotationRng.Initialize(static_cast<int32>(RotationSeed));
	RotationQueue.Reset();

	UWorld* W = GetWorld();
	const FString MapName = W ? W->GetMapName() : FString();
	bCityMap = MapName.Contains(TEXT("Lvl_City"));

	// Preload the whole five-track radio while the loading / title card is up, so the launch ->
	// chase handoff, the four-minute rotation and the M radio switch are instant instead of
	// stalling a frame mid-ride. Non-city maps (Lvl_FeelTest, planned park) open on Happy Trails.
	if (bMusicEnabled)
	{
		for (int32 i = 0; i < NumMusicTracks; ++i)
		{
			LoadMusicTrack(i);
		}
	}
	bMusicReady = bMusicEnabled;
	int32 Loaded = 0;
	for (USoundWave* S : MusicWaves)
	{
		Loaded += S ? 1 : 0;
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureMusic] setup enabled=%d map=%s city=%d tracksLoaded=%d/%d rotation=%.1fs launch=%.1fs seed=%d"),
		bMusicEnabled ? 1 : 0, *MapName, bCityMap ? 1 : 0, Loaded, NumMusicTracks, MusicRotationSeconds, MusicLaunchSeconds,
		static_cast<int32>(RotationSeed));
}

int32 ASignatureGameMode::LoadMusicTrack(int32 TrackIndex)
{
	if (TrackIndex < 0 || TrackIndex >= NumMusicTracks || !MusicWaves.IsValidIndex(TrackIndex))
	{
		return INDEX_NONE;
	}
	if (MusicWaves[TrackIndex])
	{
		return TrackIndex;
	}
	USoundWave* Wave = LoadObject<USoundWave>(nullptr, GMusic[TrackIndex].AssetPath);
	MusicWaves[TrackIndex] = Wave;
	if (!Wave)
	{
		UE_LOG(LogTemp, Warning, TEXT("[SignatureMusic] MISSING asset for %s (%s)"), GMusic[TrackIndex].Title, GMusic[TrackIndex].AssetPath);
		return INDEX_NONE;
	}
	UE_LOG(LogTemp, Display, TEXT("[SignatureMusic] loaded track=%s artist=%s looping=%d"),
		GMusic[TrackIndex].Title, GMusic[TrackIndex].Artist, Wave->bLooping ? 1 : 0);
	return TrackIndex;
}

void ASignatureGameMode::SwitchMusic(int32 TrackIndex, const TCHAR* Reason)
{
	if (!bMusicEnabled || TrackIndex < 0 || TrackIndex >= NumMusicTracks || CurrentMusic == TrackIndex)
	{
		return;
	}
	if (LoadMusicTrack(TrackIndex) == INDEX_NONE)
	{
		return;
	}
	if (!MusicComps[TrackIndex])
	{
		UAudioComponent* Comp = UGameplayStatics::CreateSound2D(this, MusicWaves[TrackIndex], 1.f, 1.f, 0.f, nullptr, false, false);
		if (Comp)
		{
			Comp->bAutoDestroy = false;
			Comp->bIsUISound = true;
			MusicComps[TrackIndex] = Comp;
		}
	}
	UAudioComponent* NewComp = MusicComps[TrackIndex];
	if (!NewComp)
	{
		UE_LOG(LogTemp, Warning, TEXT("[SignatureMusic] could not create audio component for %s"), GMusic[TrackIndex].Title);
		return;
	}

	// The pause menu's Courier Pod switches tracks while the world (and UpdateMusic) is frozen.
	const bool bPausedNow = GetWorld() && GetWorld()->IsPaused();
	if (bPausedNow)
	{
		// Old-iPod style hard cut: stop every other layer, start the selected one at the quiet pause level.
		// Once the player resumes, UpdateMusic picks the new layer up at its normal level.
		for (int32 i = 0; i < NumMusicTracks; ++i)
		{
			MusicTarget[i] = 0.f;
			MusicGain[i] = 0.f;
			if (UAudioComponent* Old = MusicComps.IsValidIndex(i) ? MusicComps[i].Get() : nullptr)
			{
				if (Old->IsPlaying())
				{
					Old->Stop();
				}
			}
		}
		MusicGain[TrackIndex] = 1.f;
		MusicTarget[TrackIndex] = 1.f;
		NewComp->Play(0.f);
	}
	else
	{
		// Crossfade: fade every other layer out, fade the selected layer in from zero.
		for (int32 i = 0; i < NumMusicTracks; ++i)
		{
			MusicTarget[i] = 0.f;
		}
		MusicGain[TrackIndex] = 0.f;
		MusicTarget[TrackIndex] = 1.f;
		NewComp->Play(0.f);
	}
	CurrentMusic = TrackIndex;
	// Every switch (launch, auto handoff, timed rotation, M or the pause pod) gives the incoming track a full slot.
	TrackElapsed = 0.f;
	// Mark this track as used in the current shuffle bag so it cannot come up again until the bag refills.
	RotationQueue.Remove(TrackIndex);

	UE_LOG(LogTemp, Display, TEXT("[SignatureMusic] play=%s artist=%s reason=%s master=%.2f gain=%.2f"),
		GMusic[TrackIndex].Title, GMusic[TrackIndex].Artist, Reason, MusicMasterVolume, GMusic[TrackIndex].TrackGain);

	if (bPausedNow)
	{
		// Apply the held pause mix immediately; the HUD pod shows the change, so no radio feed line is queued.
		ApplyMusicMixNow();
	}
	else
	{
		NotifyRadioPopup();
	}
}

void ASignatureGameMode::NotifyRadioPopup()
{
	if (CurrentMusic < 0 || CurrentMusic >= NumMusicTracks)
	{
		return;
	}
	ASignatureHUD* HUD = nullptr;
	if (UWorld* W = GetWorld())
	{
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			HUD = Cast<ASignatureHUD>(PC->GetHUD());
		}
	}
	if (HUD)
	{
		HUD->PushPopup(FString::Printf(TEXT("RADIO  %s — %s"), GMusic[CurrentMusic].Title, GMusic[CurrentMusic].Artist),
			kRadioPopupColor, 0.80f, 3.2f);
	}
}

void ASignatureGameMode::CycleMusic()
{
	if (!bMusicEnabled || !bMusicReady)
	{
		return;
	}
	// A manual pick cancels the one-time city launch handoff and starts a fresh four-minute slot.
	bAutoLaunchQueued = false;
	const int32 Next = (CurrentMusic == INDEX_NONE) ? Music_Chase : (CurrentMusic + 1) % NumMusicTracks;
	SwitchMusic(Next, TEXT("radio"));
}

void ASignatureGameMode::RefillRotationBag()
{
	// Fisher-Yates over the auto-rotation tracks (0..NumAutoRotationTracks-1) with this session's RNG.
	RotationQueue.Reset();
	for (int32 i = 0; i < NumAutoRotationTracks; ++i)
	{
		RotationQueue.Add(i);
	}
	for (int32 i = RotationQueue.Num() - 1; i > 0; --i)
	{
		const int32 j = RotationRng.RandRange(0, i);
		RotationQueue.Swap(i, j);
	}
}

int32 ASignatureGameMode::PickNextAutoTrack()
{
	// The track on air never repeats straight away (and anything already played this bag is used up).
	RotationQueue.Remove(CurrentMusic);
	if (RotationQueue.Num() == 0)
	{
		RefillRotationBag();
		RotationQueue.Remove(CurrentMusic);
		if (RotationQueue.Num() == 0)
		{
			return INDEX_NONE;
		}
	}
	const int32 Next = RotationQueue[0];
	RotationQueue.RemoveAt(0);
	return Next;
}

int32 ASignatureGameMode::NextSequentialTrack(int32 From) const
{
	// Repeat All order is the four auto-rotation tracks; runner2088 (launch / manual radio extra) hands over to The Chase.
	if (From >= 0 && From < NumAutoRotationTracks)
	{
		return (From + 1) % NumAutoRotationTracks;
	}
	return Music_Chase;
}

void ASignatureGameMode::MusicMenuNext()
{
	if (!bMusicEnabled || !bMusicReady)
	{
		return;
	}
	// Taking manual control from the pause menu cancels the one-time city launch hand-off.
	bAutoLaunchQueued = false;
	int32 Next = INDEX_NONE;
	if (MusicMode == ESignatureMusicMode::Shuffle)
	{
		Next = PickNextAutoTrack();
	}
	if (Next == INDEX_NONE)
	{
		Next = NextSequentialTrack(CurrentMusic);
	}
	// Shuffle always draws a different song, but keep Next from ever being a no-op.
	if (Next == CurrentMusic)
	{
		Next = NextSequentialTrack(Next);
	}
	SwitchMusic(Next, TEXT("pod-next"));
}

void ASignatureGameMode::MusicMenuCycleMode()
{
	if (!bMusicEnabled || !bMusicReady)
	{
		return;
	}
	switch (MusicMode)
	{
	case ESignatureMusicMode::Shuffle:
		MusicMode = ESignatureMusicMode::RepeatAll;
		break;
	case ESignatureMusicMode::RepeatAll:
		MusicMode = ESignatureMusicMode::RepeatOne;
		break;
	default:
		MusicMode = ESignatureMusicMode::Shuffle;
		break;
	}
	// Keep the current song playing, but cancel the launch hand-off and give the song a fresh slot in the new mode.
	bAutoLaunchQueued = false;
	TrackElapsed = 0.f;
	RotationQueue.Reset();
	UE_LOG(LogTemp, Display, TEXT("[SignatureMusic] mode=%s track=%s"), *GetMusicModeLabel(), *GetCurrentMusicTitle());
}

FString ASignatureGameMode::GetMusicModeLabel() const
{
	switch (MusicMode)
	{
	case ESignatureMusicMode::RepeatAll:
		return FString(TEXT("REPEAT ALL"));
	case ESignatureMusicMode::RepeatOne:
		return FString(TEXT("REPEAT ONE"));
	default:
		return FString(TEXT("SHUFFLE"));
	}
}

float ASignatureGameMode::GetMusicPositionSeconds() const
{
	if (CurrentMusic < 0 || CurrentMusic >= NumMusicTracks)
	{
		return 0.f;
	}
	const float Dur = FMath::Max(1.f, GMusic[CurrentMusic].DurationSeconds);
	if (MusicMode == ESignatureMusicMode::RepeatOne)
	{
		return FMath::Fmod(FMath::Max(0.f, TrackElapsed), Dur);
	}
	return FMath::Clamp(TrackElapsed, 0.f, Dur);
}

float ASignatureGameMode::GetMusicDurationSeconds() const
{
	return (CurrentMusic >= 0 && CurrentMusic < NumMusicTracks) ? GMusic[CurrentMusic].DurationSeconds : 0.f;
}

FString ASignatureGameMode::GetCurrentMusicTitle() const
{
	return (CurrentMusic >= 0 && CurrentMusic < NumMusicTracks) ? FString(GMusic[CurrentMusic].Title) : FString(TEXT("none"));
}

const TCHAR* ASignatureGameMode::GetCurrentMusicArtist() const
{
	return (CurrentMusic >= 0 && CurrentMusic < NumMusicTracks) ? GMusic[CurrentMusic].Artist : TEXT("");
}

void ASignatureGameMode::DuckMusic(float Strength, float HoldSeconds)
{
	MusicDuckTarget = FMath::Max(MusicDuckTarget, FMath::Clamp(Strength, 0.f, 0.75f));
	MusicDuckHold = FMath::Max(MusicDuckHold, FMath::Max(0.05f, HoldSeconds));
}

void ASignatureGameMode::ApplyMusicMixNow()
{
	// UpdateMusic is frozen while paused, so the held mix (including the quiet pause level) is applied directly.
	const float Master = MusicMasterVolume * (1.f - MusicDuck) * (1.f + MusicPulse) * MusicPauseDuck;
	for (int32 i = 0; i < NumMusicTracks; ++i)
	{
		UAudioComponent* Comp = MusicComps.IsValidIndex(i) ? MusicComps[i].Get() : nullptr;
		if (!Comp)
		{
			continue;
		}
		const float Out = FMath::Clamp(MusicGain[i] * GMusic[i].TrackGain * Master, 0.f, 1.f);
		Comp->SetVolumeMultiplier(Out);
	}
}

void ASignatureGameMode::SetPausedMix(bool bPaused)
{
	MusicPauseDuck = bPaused ? 0.35f : 1.f;
	ApplyMusicMixNow();
}

void ASignatureGameMode::UpdateMusic(float Dt)
{
	if (!bMusicEnabled || !bMusicReady)
	{
		return;
	}

	// Handle the radio key once the ride is live. WasInputKeyJustPressed catches quick taps too.
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && !bAwaitingStart && PC->WasInputKeyJustPressed(EKeys::M))
	{
		CycleMusic();
	}

	if (bAwaitingStart || !bMusicStarted)
	{
		return;
	}

	MusicElapsed += Dt;
	TrackElapsed += Dt;

	// City opening: runner2088.mp3 carries the dispatch/hero beat, then hands over to The Chase.
	if (bAutoLaunchQueued && MusicElapsed >= MusicLaunchSeconds)
	{
		bAutoLaunchQueued = false;
		if (CurrentMusic == Music_Runner)
		{
			SwitchMusic(Music_Chase, TEXT("auto"));
		}
	}

	// Rotation: a song gets a slot of up to MusicRotationSeconds (240 s). If it is shorter than
	// that, its crossfade starts ~2 s before its natural ending so it never restarts mid-loop and
	// gets cut off. Shuffle draws from this session's shuffle bag (never the current song, each
	// auto track once per bag); Repeat All walks the four auto tracks in order; Repeat One never
	// auto-advances and loops the current song.
	if (!bAutoLaunchQueued && CurrentMusic != INDEX_NONE)
	{
		const float TrackDuration = GMusic[CurrentMusic].DurationSeconds;
		if (MusicMode == ESignatureMusicMode::RepeatOne)
		{
			if (TrackElapsed >= TrackDuration)
			{
				TrackElapsed = FMath::Fmod(TrackElapsed, TrackDuration);
			}
		}
		else
		{
			const float NaturalHandover = FMath::Max(1.f, TrackDuration - 2.0f);
			const float SlotSeconds = FMath::Min(MusicRotationSeconds, NaturalHandover);
			if (TrackElapsed >= SlotSeconds)
			{
				const int32 Before = CurrentMusic;
				const int32 Next = (MusicMode == ESignatureMusicMode::Shuffle) ? PickNextAutoTrack() : NextSequentialTrack(CurrentMusic);
				if (Next != INDEX_NONE)
				{
					SwitchMusic(Next, TEXT("rotate"));
				}
				if (CurrentMusic == Before)
				{
					// Asset missing or switch failed: hold this track for another full slot instead of retrying every tick.
					TrackElapsed = 0.f;
				}
			}
		}
	}

	// Duck envelope: a fast dip under big hits, then an easy release back to the bed level.
	if (MusicDuckHold > 0.f)
	{
		MusicDuckHold = FMath::Max(0.f, MusicDuckHold - Dt);
	}
	else
	{
		MusicDuckTarget = 0.f;
	}
	MusicDuck = FMath::FInterpTo(MusicDuck, MusicDuckTarget, Dt, MusicDuckHold > 0.f ? 18.f : 4.5f);

	// Music leans in slightly with speed and halo boost, so fast riding feels bigger without masking SFX.
	float Drive = 0.f;
	if (PC)
	{
		if (const ASignatureBikePawn* Bike = Cast<ASignatureBikePawn>(PC->GetPawn()))
		{
			const float SpeedT = FMath::Clamp(FMath::Abs(Bike->State.Speed) / FMath::Max(Bike->Tuning.MaxSpeed, 1.f), 0.f, 1.2f);
			Drive = 0.06f * FMath::Min(SpeedT, 1.15f) + (Bike->State.HaloBoostTime > 0.f ? 0.035f : 0.f)
				+ (Bike->IsPriorityActive() ? 0.05f : 0.f);
		}
	}
	MusicPulse = FMath::FInterpTo(MusicPulse, Drive, Dt, 3.5f);

	const float Master = MusicMasterVolume * (1.f - MusicDuck) * (1.f + MusicPulse) * MusicPauseDuck;
	for (int32 i = 0; i < NumMusicTracks; ++i)
	{
		UAudioComponent* Comp = MusicComps.IsValidIndex(i) ? MusicComps[i].Get() : nullptr;
		if (!Comp)
		{
			continue;
		}
		if (!Comp->IsPlaying() && MusicGain[i] <= 0.f && MusicTarget[i] <= 0.f)
		{
			continue;
		}
		// Slightly slower exchange than the old quick-switch fades: a smoother ~1.8 s crossfade.
		const float Rate = MusicTarget[i] > MusicGain[i] ? 1.8f : 2.2f;
		MusicGain[i] = FMath::FInterpTo(MusicGain[i], MusicTarget[i], Dt, Rate);
		const float Out = FMath::Clamp(MusicGain[i] * GMusic[i].TrackGain * Master, 0.f, 1.f);
		Comp->SetVolumeMultiplier(Out);
		if (MusicTarget[i] <= 0.f && MusicGain[i] < 0.004f)
		{
			MusicGain[i] = 0.f;
			if (Comp->IsPlaying())
			{
				Comp->Stop();
			}
			Comp->SetVolumeMultiplier(0.f);
		}
	}
}

void ASignatureGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const float Dt = FMath::Clamp(DeltaSeconds, 0.f, 0.1f);

	if (bAwaitingStart)
	{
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

	if (!bMusicEnabled || !bMusicReady)
	{
		return;
	}

	// The first tick after the gate releases starts the music on the player's gesture, which also
	// satisfies the browser's audio-unlock rule on the Web build.
	if (!bAwaitingStart && !bMusicStarted)
	{
		bMusicStarted = true;
		MusicElapsed = 0.f;
		if (bCityMap)
		{
			SwitchMusic(Music_Runner, TEXT("launch"));
			bAutoLaunchQueued = (CurrentMusic == Music_Runner);
		}
		else
		{
			SwitchMusic(Music_Happy, TEXT("default"));
		}
	}

	UpdateMusic(Dt);
}
