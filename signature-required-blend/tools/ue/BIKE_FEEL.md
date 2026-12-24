# Signature Required — bike handling & feel (2026-12-24)

All gameplay code lives in the C++ runtime module `SignatureRequired`:

| File | What |
| --- | --- |
| `Source/SignatureRequired/SignatureBikeDynamics.h/.cpp` | pure handling model (`SignatureBike::StepState`) + `FSignatureBikeTuning` (all knobs, EditAnywhere/BlueprintReadWrite on the pawn as `Tuning`) + headless automation test `SignatureRequired.Bike.Handling` |
| `Source/SignatureRequired/SignatureBikePawn.h/.cpp` | actor glue: input, collision, visual pose, camera, skid marks, dust, audio, telemetry, `-BikeSelfTest` smoke test |
| `tools/ue/make_bike_audio.py` | generates the audio sources in `audio_src/`: `SW_TireScrub`, `SW_Wind`, `SW_ChainWhir` (loops) + `SW_SkidChirp`, `SW_ExitWhoosh` (one-shots), pure stdlib |
| `tools/ue/make_bike_textures.py` | generates `fx_src/speed_lines.png` (512x512 radial speed-line mask) |
| `tools/ue/make_bike_fx_assets.py` | editor Python: imports `T_SpeedLines` + 5 SoundWaves and rebuilds `M_SkidMark`, `M_Dust`, `M_SpeedLines` |
| `tools/ue/run_bike_tests.sh` | build editor module + automation test + `-game -BikeSelfTest` smoke test |

## Controls (keyboard; sprint removed)

| Key | Action |
| --- | --- |
| W / Up | Pedal forward; cancels reverse |
| S / Down | Brake while rolling; held at a standstill = back-pedal into **reverse** (max `ReverseSpeed`) |
| A / D | Steer (progressive ramp) |
| Space (hold), Shift (L/R), X or Middle Mouse Button (wheel click) | Rear-wheel lock = **skid** while forward speed > `SkidLockMinSpeed` (Space is the browser-safe keyboard default; X/MMB also work). Space starts skidding after `SpaceSkidHoldDelay` (0.05 s) so a hop tap never flashes a skid |
| Space (double-tap within `HopDoubleTapWindow` 0.32 s) | **Hop**: `Tuning.HopSpeed` 360 cm/s up under `HopGravity` 1650 cm/s^2 (~39 cm apex, ~0.44 s air). Airborne: momentum carried untouched (no grip/throttle/brake/skid/pivot), yaw only nudged by `AirSteerRateDeg` 55°/s, nose pitches `AirPitchDeg` 7° up/down with vertical speed. Landing: shake `HopLandShake`, dust burst `HopLandDustCount`, soft thup. Chase camera follows only `CamHopFollow` 35% of the height (lag `CamHopLagResponse`) so the hop reads on screen |
| Q | **Pivot / track-stand** at low speed (<= `PivotMaxSpeed`) in the held steer direction; one press = one ~175 deg snap turn, latched until released, cooldown after |
| C | Toggle first/third person camera |
| R | Reset to origin |
| T | Toggle on-screen telemetry (speed, yaw rate, slip, lean, visual yaw) |

Reverse steering is physical: bars right while reversing swings the nose left. Pedal clip + crank run
backwards and the rear wheel spins backwards.

## Feel model (why it behaves like it does)

- **Sharp carve (rolling):** yaw rate target = `Lerp(YawRateLowSpeedDeg, YawRateTopSpeedDeg, speed/MaxSpeed)`,
  reached through yaw inertia `YawResponse`. Lean comes from cornering load (`Vf * yawRate`, scaled by
  `LeanDeg / LeanRefAccel`, capped by `LeanMaxDeg`) — not from input directly.
- **Skid (rear lock):** yaw target drops to `SkidYawRateDeg` (82°/s, vs ~175–230°/s rolling) and yaw
  inertia drops to `SkidYawResponse` (2.8/s) — the bike resists rotating, rotates late and carries
  residual yaw on release. Lateral grip drops to `SkidLateralGrip`; slip settles at `MaxSkidAngleDeg`
  and beyond it grip smoothly returns over `SkidAngleClampRange` (no hard snap). Speed scrub is
  `SkidDecel + SkidSlipDecel * sin(slip)`; throttle is ignored while locked (fixed gear frozen, pedals
  and rear wheel stop). Releasing with slip ≥ `SkidExitMinSlipDeg` gives `SkidExitBoost` along the heading.
- **Visual turn during skid:** actor heading rotates physically; on top of that `VisualRoot` (bike +
  rider) adds `SkidVisualYawDeg` (18°) into the steer direction and the chase camera trails the
  heading by `CamSkidLagTime` (0.22 s) — the bike is visibly seen swinging into the slide.
- **Tilt bug fixed:** the old code passed `FRotator(PitchDeg, -90, Lean)` to `VisualRoot`, but under the
  -90° visual yaw the Euler axes swap (roll became pitch = nose dive). The visual rotation is now
  composed in pawn space: yaw → lean about forward (X) → small pitch about right (Y).
- **Skid chain slingshot:** re-locking within `ChainWindow` (1.1 s) of the previous exit links the drift
  (`SkidChain` 1->2->3, max `MaxSkidChain`): each link adds `ChainBoostStep` (0.45) x `SkidExitBoost`.
  Exit boosts may push past `MaxSpeed` up to `MaxOverspeedFactor` (1.14x) and the overspeed bleeds off
  at `OverspeedDecay` (520 cm/s^2). Letting the window lapse, or exiting with slip < `SkidExitMinSlipDeg`,
  resets the chain.
- **PERFECT drift:** while skidding, holding the slide inside `PerfectSlipMinDeg..PerfectSlipMaxDeg`
  (22..58 deg) for `PerfectDriftMinTime` (0.4 s) arms `bPerfectDrift`; releasing then adds the flat
  `PerfectExitBoost` (240 cm/s) on top of the chain slingshot and triggers the bigger golden exit burst.
- **Exit feedback:** every slingshot exit gives an FOV pop (`FovExitPop` scaled by boost, decays via
  `FovPopResponse`), camera shake (`ShakeDriftExit`), a rear dust burst (`ExitDustCount` / `PerfectDustCount`,
  colours `ExitDustColor` / `PerfectDustColor`) and a short popup ("DRIFT" / "CHAIN xN" / "PERFECT DRIFT!").
- **Pivot / track-stand (`Space` + steer at <= 650 cm/s):** one press runs a 0.45 s pivot at
  `PivotYawRateDeg` 460 deg/s (eased out by `PivotEaseOut`, response `PivotYawResponse` 18/s) in the
  captured steer direction, lateral grip x `PivotGripMult` (1.7), speed scrubbed by `PivotSpeedDecel`,
  extra `PivotLeanDeg` + `PivotVisualYawDeg` (22 deg) visual yaw, camera lag `CamPivotLagTime` (clamped
  +-`CamLagMaxDeg`), FOV/shake kick and a rear dust burst. Pivot can also lay a narrower skid mark
  (`PivotMarkWidthScale`). Cooldown `PivotCooldown` 0.6 s; blocked while braking, skidding, reversing or
  above `PivotMaxSpeed`; needs a steer direction (`PivotMinSteer`).
- **Skid wobble:** small fast yaw/roll judder on the bike visual while skidding (`SkidWobbleYawDeg` 2.2,
  `SkidWobbleRollDeg` 1.2, `SkidWobbleRate` 34 rad/s), faded by `SkidBlend` and slip.
- **Camera:** roll with lean (`CamRollFraction`), FOV with speed + skid kick + `FovPop`, trauma shake on
  skid entry, pivot entry, drift exits and wall hits. First person uses the same rig at half amplitude.
- **FX (web-safe):** skid marks = pooled `UInstancedStaticMeshComponent` of `/Engine/BasicShapes/Plane`
  quads with unlit translucent `M_SkidMark`. Per-instance custom data drives the look: `[0]` = slip
  intensity (lighter straight lock-ups, darker high-slip slides, medium for pivots), `[1]` = spawn time;
  the material fades each mark out over `SkidMarkFadeSeconds` (16 s) using the Time node. Two ring
  buffers: rear marks (800 segments, laid every 8 cm) and front-tyre carve lines (300 segments, 2.6 cm
  wide, laid when rolling slip >= `CarveSlipMinDeg` and speed >= `CarveMarkMinSpeed`). Dust = 20 pooled
  camera-facing quads with `M_Dust` MIDs. Speed lines = one camera-facing translucent quad (`M_SpeedLines`
  + `T_SpeedLines` radial streak mask, generated by `make_bike_textures.py`) placed 9 cm in front of
  the lens; intensity follows overspeed above MaxSpeed plus a burst on drift exits (1.15 perfect /
  0.85 chain / 0.6 normal), with a slow roll wobble for shimmer.
- **Audio (soft pass, 2026-12-24):** re-synthesised to remove high-frequency harshness and pure-tone
  squeals: `SW_TireScrub` is now a broad rubbery band (~600-2600 Hz) with granular flutter + low rumble
  (peak 0.46 instead of 0.82, zcr 6780 -> 1380 Hz); `SW_SkidChirp` is a soft low "thup" (95/150 Hz) +
  short scrub burst, no descending squeal (zcr 3830 -> 1400 Hz); `SW_ChainWhir` uses low-passed tick
  thumps instead of 2.1 kHz sine clicks (zcr 8040 -> 1280 Hz); `SW_Wind` and `SW_ExitWhoosh` are lower and
  darker. In-game defaults: `SkidVolume` 0.55, `SkidChirpVolume` 0.34, `ChainVolume` 0.22,
  `ExitWhooshVolume` 0.36, `WindVolume` 0.30; scrub pitch 0.86-1.16 (was 0.82-1.34), slower volume
  attack/release (9/s).`

## Tuning

Select the pawn in PIE (or from Python) and edit `Tuning` (Details → Bike|Tuning), plus the camera
`Bike|Camera`, visual `Bike|Visual` and `Bike|FX` groups on `ASignatureBikePawn`. All are
`EditAnywhere, BlueprintReadWrite`. Press **T** in game for the telemetry overlay.

## Regenerate FX content

```bash
python3 tools/ue/make_bike_audio.py                      # writes audio_src/*.wav
python3 tools/ue/make_bike_textures.py                   # writes fx_src/speed_lines.png
# run tools/ue/make_bike_fx_assets.py inside the editor's Python (MCP execute_python or Python console):
#   exec(open("<...>/tools/ue/make_bike_fx_assets.py").read())
```

`make_bike_fx_assets.py` rebuilds materials in place and re-imports the WAVs (sets `looping=True`),
so it is safe to re-run from an editor that is currently in PIE.

## Verify

```bash
tools/ue/run_bike_tests.sh
```

Current numbers (dt = 1/120, full throttle, MaxSpeed 1900 cm/s):

- rolling sharp turn (steer 1): **153.5° in 1 s**, yaw rate 181.8°/s, lean 30°, slip 17.2°
- skid + steer (steer 1): **50.6° in 1 s**, yaw rate 76.2°/s, slip 37.7° → 53°, speed keeps ~67% of total
  after 1 s (exit boost included)
- standstill + S: reverse builds to -520 cm/s (also at 1000 Hz stepping)
- skid chain: first exit boost 180 (chain 1) -> re-lock within 1.1 s -> linked exit boost 261 (chain 2)
- slingshot overspeed: chained exit from 1700 cm/s -> 1957 cm/s (overspeed), bleeds back to 1900 in ~0.1 s
- perfect drift: arms at ~1.0 s of held slide inside the window; exit boost 420 (180 + 240) and speeds the bike up
- pivot (standstill + Space + right): 176.9° in one 0.46 s press; low-speed (550 cm/s) pivot 165° in 0.5 s, speed scrubbed to 67
- hop (headless self-test phase 5): apex **39.2 cm**, airtime ~0.43 s, speed carried 650 cm/s, lands cleanly
- headless `-game -BikeSelfTest` on `Lvl_FeelTest`: carve yaw 198° / lean 30°; skid yaw 65° / yawRate
  78.5°/s / slip 49.2° / marks + carve lines / visual yaw offset +19°; skid release fires the exit
  slingshot feedback (FOV pop, whoosh, dust burst, speed lines); pivot yaw ~188° in one press (19.7°
  lean, +16 marks); reverse -520 cm/s; no crashes. FX log: skidMarks=1 carve=1 speedLines=1 dust=20
  skidAudio=1 windAudio=1 chainAudio=1 chirp=1 whoosh=1.
- Camera collision: chase-camera sweep (sphere r14) from the rider's chest to the desired camera spot,
  clamped to `CamMinDistance`; verified by compile + self-test path, visual check in a real level to come.
- Start-of-game intro camera: front 3/4 hero view on spawn (IntroFrontDistance 235, IntroFrontSide 70,
  IntroFrontHeight 88, look-at chest height 46, FOV 55) with a slow push-in; holds IntroFrontDuration
  (3 s) then slerps (IntroFrontBlendTime 0.75 s) into the chase view. Any movement input, C or R skips
  it; `bPlayIntroCamera = false` disables it. Implemented in UpdateCamera (bIntroActive, IntroFrontPoseT,
  IntroBlend), see BIKE_FEEL Tuning list on the pawn (`Bike|Camera`).
- Web loading screen (intro shell): 1920x1080 front hero capture at
  `Build/Wasm/Template/shell/front-view.jpg` + `shell/intro.js` (template override) with the dblab /
  SIGNATURE REQUIRED lockup and a gold bar mirroring the engine's hidden #bar/#progress-text. Enabled by
  `IntroShellScript=shell/intro.js` in Config/DefaultEngine.ini
  `[/Script/WasmTargetPlatform.WasmTargetSettings]` (ThemeColor=#f0b429, CoverBackgroundColor=#0f1218).
  handoff() fades into the live intro front view, which then blends to the chase view.

## HUD, scoring & props (2026-12-24)

- `Source/SignatureRequired/SignatureHUD.h/.cpp` (code-drawn `AHUD`, set in `SignatureGameMode`): top-right SCORE
  (rolling counter + pulse), top-left DBLAB + ARIZONA CAN counter, bottom-right speed km/h + bar, bottom-centre
  drift plate (pending points, chain pips, slip bar with the perfect-angle band, chain-window timer), bottom-left
  key hints (dim after 12 s), centre rising popups. Hidden while the front intro camera is active.
- Scoring (pawn, `Bike|Score`): drift points build while skidding (`|slip| x (0.35+0.65*speedT) x
  DriftPointsPerSecond 7.5` per s), banked on a clean exit with chain multiplier (`1 + 0.35*(chain-1)`) and
  `PerfectDriftBonus` 200, lost if the skid ends without an exit (or via a hop). Hop landing: `HopScore` 50 +
  `HopAirTimeBonus` 80/s. Arizona can pickup: `CanScore` 250, respawns after `CanRespawnSeconds` 10 s.
  Pothole hit (grounded): speed x `PotholeSpeedLoss` 0.78, shake + small jolt + "POTHOLE!" popup; hopping over it
  avoids the hit. `Score` persists across R resets.
- Props (imported to `/Game/SignatureRequired/Props/CityProps`): merged `trash_can_merged` (from
  `Props/green_city_trash_can.glb`) -> `StaticMeshes/TrashCan` (3 placed: TrashCan_1..3, complex-as-simple
  collision), merged `arizona_can_merged` (from `Props/arizona-can.zip` Cans.blend + textures) ->
  `StaticMeshes/ArizonaCan` (3 pickup actors `Pickup_ArizonaCan_1..3`, tag `ArizonaCan`, scale 2.3), potholes =
  existing Roads `SM_Pothole_A/B/C` (3 placed `Pothole_1..3`, tag `Pothole`). Simple classic materials authored
  under `Props/CityProps/Materials` (`M_TrashCan`, `M_ArizonaLabel/Top/Aluminium`, `M_PotholeAsphalt`) because the
  glTF-Interchange Substrate materials didn't render on WebGPU and `MAT_Asphalt` fails to compile for ES3.1.
  Mapped actor discovery: `SetupGameplayActors()` finds actors by tags `ArizonaCan` / `Pothole` in BeginPlay.

## City environment, two-way traffic, sidewalk, roadwork & police (2026-12-24)

- Map `Lvl_City` is now the default startup/game map (`Lvl_FeelTest` stays the handling sandbox used by `run_bike_tests.sh`).
  Built by `tools/ue/make_city_map.py` from the road kit + City buildings/streetscape/vehicles:
  2-block loop (4 intersections, 8 straights, 288 m lap, 72 m pitch), sidewalks, inner block + outer ring + corner/back-row
  towers, cross-street arms with end-cap buildings, sky dome/sun/sky light/fog, 8 Arizona cans, 8 pothole decals, 4 trash
  cans, street lights, traffic lights, hydrants, bins, parked cars, roof water towers. City materials remapped to classic
  lit materials (`fix_city_materials.py`, `fix_city_barrier_materials.py`); heavy textures capped at 512/1024.
- **Two-way street**: loop straights are all `SM_Road_Straight_12x24_B` (double-white centre line); player spawns on the
  centre line `(7200, 1800)` facing +Y. `ASignatureTraffic` (`SignatureTraffic.h/.cpp`, spawned by `SignatureGameMode::
  StartPlay` on `Lvl_City`) drives 5 vehicles around the loop both ways (CCW inner lane / CW outer lane): taxi, truck,
  bus, green car, van. Hitting one ("CLIPPED!") shoves the bike and breaks the line.
- **Rideable sidewalks**: the pawn climbs 15 cm curbs via a step-up probe in the collision branch (<= 24 cm step) and
  `ground follow` keeps it on the sidewalk / drops it back to the road. Ground-follow only ever steps UP by <= 26 cm so
  it can no longer teleport onto car roofs. `OnTrafficHit` cancels hop state -> no more floating after a car hit.
- **Roadwork blockade** on the bottom street (S1, world x ~ 26-31 m): 5 painted/concrete jersey barriers across the whole
  road width + striped barrels + cones; the rider must hop the curb and take the sidewalk. Traffic paths bulge onto the
  north sidewalk around it (`DetourY` in `SignatureTraffic.cpp`).
- **Police chase**: the NYPD car (car_pack police) cruises the CCW inner lane behind the spawn; once the intro ends and it
  sees the rider ahead (26 m, front cone, LOS trace) it switches to chase mode ("POLICE CHASE!"), accelerates up to
  1550 cm/s (rider max 1900), and stays a camera-safe 620 cm behind once directly behind. Break away by pulling > 20 m
  ahead for 1 s or breaking line of sight with > 11 m gap ("LOST THEM!"); if it closes in while you are nearly stopped
  for 0.8 s it shoves you and ends the chase ("BUSTED!"), then cools down 6-8 s and resumes patrol.
