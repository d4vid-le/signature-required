// Copyright (c) dblab. Signature Required.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "Math/RandomStream.h"
#include "SignatureGameMode.generated.h"

class UAudioComponent;
class USoundWave;

/** Old-iPod-style playback modes, driven from the pause menu's Courier Pod easter egg. */
enum class ESignatureMusicMode : uint8
{
	/** Default: random draw from the per-session shuffle bag, never repeating the current song. */
	Shuffle,
	/** The Chase -> Tropical Dream -> Sunny Holidays -> Happy Trails -> The Chase in order. */
	RepeatAll,
	/** Loop the current track until it is skipped or the mode changes. */
	RepeatOne
};

UCLASS()
class SIGNATUREREQUIRED_API ASignatureGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASignatureGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** False while the Web start gate is waiting for the title card's Space/SIGNED handshake. */
	bool IsRideStarted() const { return !bAwaitingStart; }

	/** Briefly duck the music under a major SFX hit. Strength is a 0..1 reduction of the music layer. */
	void DuckMusic(float Strength, float HoldSeconds);

	/** Pause screen: hold the music quieter while the world is frozen (the music director stops ticking). */
	void SetPausedMix(bool bPaused);

	/** Radio: 0 = The Chase, 1 = Tropical Dream, 2 = Sunny Holidays, 3 = Happy Trails, 4 = runner2088.mp3. */
	static constexpr int32 NumMusicTracks = 5;
	/** The automatic four-minute rotation cycles tracks 0..3; runner2088 (4) is the city launch theme and a manual radio pick. */
	static constexpr int32 NumAutoRotationTracks = 4;
	int32 GetCurrentMusicIndex() const { return CurrentMusic; }
	FString GetCurrentMusicTitle() const;
	const TCHAR* GetCurrentMusicArtist() const;
	void CycleMusic();
	/** Seconds each track stays on air before the automatic crossfade (default 240 s, -MusicRotationSeconds=N overrides). */
	float GetMusicRotationSeconds() const { return MusicRotationSeconds; }

	// ---- Courier Pod (pause-menu iPod easter egg)
	/** Skip to the next track in the current playback mode (shuffle draw, or sequential for Repeat All/One). */
	void MusicMenuNext();
	/** Cycle Shuffle (default) -> Repeat All -> Repeat One -> Shuffle. Keeps the current song playing. */
	void MusicMenuCycleMode();
	ESignatureMusicMode GetMusicMode() const { return MusicMode; }
	/** "SHUFFLE", "REPEAT ALL" or "REPEAT ONE" for the pause-menu pod. */
	FString GetMusicModeLabel() const;
	/** Elapsed position in the current song (wraps in Repeat One) for the pod's progress bar. */
	float GetMusicPositionSeconds() const;
	float GetMusicDurationSeconds() const;

private:
	void SetupMusic();
	int32 LoadMusicTrack(int32 TrackIndex);
	void SwitchMusic(int32 TrackIndex, const TCHAR* Reason);
	void UpdateMusic(float Dt);
	void NotifyRadioPopup();
	void RefillRotationBag();
	int32 PickNextAutoTrack();
	int32 NextSequentialTrack(int32 From) const;
	/** Apply the current music gains immediately (used when paused, where UpdateMusic is frozen). */
	void ApplyMusicMixNow();

	/** Web only: simulation stays on the hero pose until intro.js sets window.__srGateStart. */
	bool bAwaitingStart = false;
	bool bPrevStartDown = false;

	// ---- music director
	bool bMusicEnabled = true;
	bool bMusicReady = false;
	bool bMusicStarted = false;
	bool bCityMap = false;
	bool bAutoLaunchQueued = false;
	ESignatureMusicMode MusicMode = ESignatureMusicMode::Shuffle;
	int32 CurrentMusic = INDEX_NONE;
	/** Seconds since the ride started; drives the one-time city launch -> The Chase handoff. */
	float MusicElapsed = 0.f;
	/** Seconds since the current track was switched on air; drives the four-minute rotation. */
	float TrackElapsed = 0.f;
	float MusicDuck = 0.f;
	float MusicDuckTarget = 0.f;
	float MusicDuckHold = 0.f;
	float MusicPulse = 0.f;
	float MusicLaunchSeconds = 14.f;
	float MusicRotationSeconds = 240.f;
	float MusicMasterVolume = 0.40f;
	/** Multiplier applied while the pause menu is open (0.35 = quiet hold under the pause UI). */
	float MusicPauseDuck = 1.f;

	UPROPERTY()
	TArray<TObjectPtr<USoundWave>> MusicWaves;

	UPROPERTY()
	TArray<TObjectPtr<UAudioComponent>> MusicComps;

	TArray<float> MusicGain;
	TArray<float> MusicTarget;

	// Shuffle bag for the automatic rotation: plays every auto track once per bag, in a fresh random
	// order each session (and never repeats the track that is already on air). Seeded from the clock;
	// -MusicSeed=N makes the order repeatable for tests.
	FRandomStream RotationRng;
	TArray<int32> RotationQueue;
};
