# Signature Required — audio (music + bike SFX)

## Music

Five CC BY 4.0 instrumentals form the in-game radio. See [`CREDITS.md`](../../../CREDITS.md)
for the attribution that must ship with the game.

| # | Track | Artist | Sound / role | Trim gain |
| --- | --- | --- | --- | --- |
| 0 | The Chase | Hotham | 122 BPM funky electronic with electric guitar — city main theme | 0.86 |
| 1 | Tropical Dream | Surf House Productions | 110 BPM Kygo-style tropical chill house, bright bells + uplifting EDM beat, 4:15 | 0.57 |
| 2 | Sunny Holidays | Surf House Productions | 115 BPM Kygo-style tropical house with marimba / xylophone / glockenspiel, 4:05 | 0.56 |
| 3 | Happy Trails | Purrple Cat | Lofi wind-down; opens non-city maps (`Lvl_FeelTest`, planned park) | 0.93 |
| 4 | runner2088.mp3 | wekont | Synthwave launch / dispatch theme; manual radio pick only outside the city intro | 1.00 |

Play flow (`ASignatureGameMode` in `Source/SignatureRequired/SignatureGameMode.cpp`):

- **Web start gate:** music starts on the first game tick after the title card's Space/click.
  `intro.js` also resumes `Module.ueAudioContext` directly inside that gesture, because the gate
  stops keydown propagation; without this the browser can leave the soundtrack locked.
- **Lvl_City opening:** `runner2088.mp3` fades in at gate release and plays for 14 s (overlay fade +
  hero shot + first pedal strokes), then crossfades to **The Chase** (`reason=auto`).
- **Random rotation, up to four minutes per song:** the next station (one of the four
  auto-rotation tracks: The Chase, Tropical Dream, Sunny Holidays, Happy Trails) crossfades in
  over ~1.8 s (`reason=rotate`) when the current slot ends. A slot is `min(240 s, source length -
  2 s)`: songs longer than four minutes (Tropical Dream 4:15, Sunny Holidays 4:05) hand over at
  the 4:00 mark, while shorter songs (The Chase 3:37, Happy Trails 2:19, and a manually chosen
  runner2088 1:37) start their crossfade ~2 s before their natural ending instead of restarting
  and getting cut mid-loop. A **shuffle bag** (Fisher-Yates) is reshuffled at random for every
  session, so the order changes on every launch; each song plays once per bag before any repeats,
  and the song on air is never picked again straight away. The slot timer resets on every switch,
  so manual picks and the launch handoff always start a fresh slot. `-MusicRotationSeconds=N`
  overrides the 240 s cap for smoke tests / tuning (clamped 5-3600 s); `-MusicSeed=N` makes a
  run's shuffle order repeatable for tests (default seed is the clock, logged as `seed=`).
  `runner2088.mp3` is not in the auto lineup: if picked on the radio it plays up to its natural
  ending, then the next auto draw takes over.
- **Non-city maps:** `Lvl_FeelTest` / future park open on **Happy Trails**, then join the same
  randomized four-minute rotation.
- **M (radio):** cycles the fixed manual order **The Chase -> Tropical Dream -> Sunny Holidays ->
  Happy Trails -> runner2088.mp3 -> ...**, cancels a pending city launch handoff, resets the
  four-minute slot, removes the picked track from the current shuffle bag, and pops a
  `RADIO  Track — Artist` line into the HUD feed for 3.2 s. The title card lists the key and
  carries a two-line compact music credit.
- **Mixing:** all five tracks are preloaded at StartPlay. Per-track trims equalise measured
  loudness to about -23.3 LUFS at the 0.40 music master (see table). Speed, halo boost and priority
  mode add up to about +15 % music drive; hard hits and halos call
  `ASignatureGameMode::DuckMusic()` to dip the music by 10-28 % for 0.16-0.42 s, then release.
- `-NoMusic` disables the whole music director (useful for isolating SFX).

### Courier Pod (pause-menu iPod easter egg)

Press **Enter / Return** to pause: the dispatch slip now includes a compact old-iPod-style
**Courier Pod** panel next to the ring gauge. It shows the **track title, artist, elapsed /
remaining time, progress bar, playback-mode chips** (`SHUFFLE`, `REPEAT ALL`, `REPEAT ONE`) and a
click wheel with the two implemented keys. Controls work only while paused:

- **N** (or **Right Arrow**) — **NEXT**: skip to the next song. In Shuffle mode this draws the
  next song from the four-track shuffle bag; in Repeat All / Repeat One it moves one step along
  The Chase -> Tropical Dream -> Sunny Holidays -> Happy Trails (runner2088 hands over to The
  Chase).
- **S** — **MODE**: cycle **SHUFFLE (default) -> REPEAT ALL -> REPEAT ONE -> SHUFFLE**. The
  current song keeps playing; the slot timer restarts in the new mode.
  - **SHUFFLE:** default; every slot draws from the per-session shuffle bag, no immediate repeats.
  - **REPEAT ALL:** automatic rotation and NEXT walk the four auto tracks in fixed order, looping
    the list forever like iPod Repeat All.
  - **REPEAT ONE:** the current song loops indefinitely; NEXT moves to the next sequential song
    and Repeat One then loops that one.
- **Enter / Return** again resumes; **R** still restarts the run.
- Taking manual control from the pod cancels the pending city launch -> The Chase hand-off. While
  paused, NEXT/mode changes cut immediately (UpdateMusic is frozen), stay at the quiet 0.35 pause
  mix, queue no radio HUD popups, and the new song gets a fresh slot when the ride resumes.
- The mode starts at Shuffle on every launch; it is not saved between sessions.

Music assets: `/Game/SignatureRequired/Audio/Music/SW_Music_*` (looping `SoundWave`s, Vorbis
sources, quality 80). `DefaultGame.ini` always-cooks `/Game/SignatureRequired/Audio`.

## Bike SFX

Sources are generated by `tools/ue/make_bike_audio.py` into `tools/ue/audio_src/` (48 kHz mono
WAV, pure stdlib, ~1.3 s to regenerate). The generator writes loop-seam metrics for the loops.

| Sound | Kind | Used for |
| --- | --- | --- |
| `SW_TireScrub` | 2.4 s loop | Rear lock-up / pivot scrub bed; volume/pitch follow slip, slide and speed |
| `SW_Wind` | 4.0 s loop | Speed wind; builds to the pedal-sprint ceiling and halo overspeed; high-passed at 65 Hz so music owns the sub-bass |
| `SW_ChainWhir` | 0.792 s loop | One fixed-gear pedal revolution; 49-tooth AM whirr + low hum + three soft engagement pulses; pitch follows cadence |
| `SW_SkidChirp` | 0.30 s one-shot | Lock-up catch / pivot catch / light traffic scuff / pothole tick |
| `SW_ExitWhoosh` | 0.62 s one-shot | Drift-exit slingshot, halo boost, heavier can hits (rising-then-falling sweep) |
| `SW_CanClank` | 0.42 s one-shot | Aluminium can strike, power-scaled from TAP to DIRECT |
| `SW_TireThump` | 0.30 s one-shot | Curb step-up, pothole jolt, hop landing, sustained wall rub |
| `SW_ImpactThud` | 0.62 s one-shot | Hard wall hits and traffic clips (graded volume/pitch + music duck) |
| `SW_HaloChime` | 0.95 s one-shot | Golden halo pickup (A-flat major bell arpeggio, key-matched to The Chase) and quiet PERFECT/chain exit blooms from 0.20 to 0.34 x `HaloChimeVolume` |
| `SW_Siren` | 1.2 s wail sample, used as a one-shot cue | Police cruiser two-tone wail (760↔980 Hz glide, mean 870 Hz = 1044 cycles, phase-continuous loop). Fired **only on chase initiation** (rising edge of `bCopChaseActive`): peak `SirenVolume` 0.306 for `SirenHoldSeconds` 1.4 s, then a smooth `SirenFadeSeconds` 2.2 s fade to silence and stop (~3.6 s total). Silent on patrol, during SPOTTED, and for the rest of the chase until the next chase starts |

Mix reference (all tunable on `ASignatureBikePawn`): `SkidVolume 0.50`, `WindVolume 0.40`,
`ChainVolume 0.19`, `SirenVolume 0.306` (15% below the previous 0.36), `SkidChirpVolume 0.35`, `ExitWhooshVolume 0.34`,
`CanClankVolume 0.46`, `TireThumpVolume 0.34`, `ImpactVolume 0.62`, `HaloChimeVolume 0.42`.

## Regenerate / re-import

```bash
cd signature-required-blend
python3 tools/ue/make_bike_audio.py                 # writes audio_src/*.wav (10 files)
# Headless-safe re-import of all 10 SFX + 5 music tracks (sets looping, saves):
UE_5.9/Engine/Binaries/Mac/UnrealEditor-Cmd \
  signature-required_ue/SignatureRequired/SignatureRequired.uproject \
  -run=pythonscript -script=tools/ue/import_audio_assets.py \
  -unattended -nosplash -nullrhi -nopause
```

`tools/ue/make_bike_fx_assets.py` carries the same 10-SFX list for live-editor rebuilds of
materials + audio. Music source downloads and licence links are in
`tools/ue/audio_src/music/README.md`.

## Verify

- `tools/ue/run_bike_tests.sh` — compiles the editor module and runs the handling automation +
  pawn self-test / curb / ramp tests. Logs now also print
  `[SignatureBikePawn] SFX: chirp=1 whoosh=1 canClank=1 tireThump=1 impactThud=1 haloChime=1 siren=1`
  and `[SignatureMusic] setup ... tracksLoaded=5/5 rotation=240.0s launch=14.0s seed=...` /
  `play=... reason=launch`.
- Timed-rotation smoke test: launch `Lvl_City` with `-game -nullrhi -MusicRotationSeconds=15
  -MusicSeed=12345`; look for `reason=auto` at 14 s, then `reason=rotate` lines. The first three
  rotations must be Tropical Dream, Sunny Holidays and Happy Trails in some order (the current
  track, The Chase, is excluded from the first bag); the fourth must differ from the third. Two
  runs with different seeds / no seed produce different orders.
- Wasm: run the BuildCookRun command in `tools/ue/WEB_BUILD.md`, then load a fresh page in Chrome
  with `?args=/Game/SignatureRequired/Maps/Lvl_City%20-MusicRotationSeconds=8%20-MusicSeed=4242`
  and check the console for `[SignatureMusic] play=runner2088.mp3 ... reason=launch`, the
  `reason=auto` handoff to The Chase after ~14 s, `reason=rotate` obeying the active mode's rules,
  and `reason=radio` lines for all five tracks on `M`.
- Courier Pod browser check: pause with **Enter**, press **N** (console:
  `reason=pod-next`, new track), press **S** twice (`mode=REPEAT ALL`, `mode=REPEAT ONE`), resume
  and confirm no auto-rotation past the slot in Repeat One, then switch back to Repeat All and
  confirm the next slot advances one track in the fixed order. Screenshots verify the pod's
  title/artist/time/mode chips and click wheel in the pause card.
