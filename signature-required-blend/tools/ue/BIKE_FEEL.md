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

## Latest refinement pass (2026-12-25)

Read this first; it supersedes older tuning numbers further down.

### City patch kit, vehicles v2, sidewalk ramps (2026-12-25 afternoon)

- **Vehicles v2 imported**: `game/exports/vehicles_v2/*.glb` → `/Game/SignatureRequired/City/VehiclesV2/<role>/StaticMeshes/<role>`
  (one mesh each: taxi, police, sedan=car_green, van=car_van, box_truck=truck, city_bus=bus). `SignatureTraffic.cpp`
  `MakeVehicle()` now loads one part per role, `Scale=1`, `FrontYawOffset=90` (glTF import mirrors Y → our Blender
  front +Y is local −Y). UE materials: `M_Veh_<Role>_<Slot>` classic lit opaque (baseColor + ORM where kept; **no normal
  maps** after the Web trim), shared `M_Veh_Glass`, `M_Veh_Palette_Matte/Metal` (vertex colour × base). All VehiclesV2
  textures clamped to 512 px. Old `City/Vehicles/{taxi_checker,police_mondeo,box_truck,car_pack,city_bus}` and old
  `M_Taxi*/M_CarPack*/M_CarWheel/M_BoxTruck/M_CityBus/M_CarGlass` deleted (53 MB / 74 uassets gone).
  `make_city_map.py` parked fleet switched to the new single meshes at scale 1 (yaw +180 for the new forward axis).
- **City patch kit imported**: 14 assets → `/Game/SignatureRequired/CityKit/{Sidewalk,Ramps,Buildings}` with textures in
  `CityKit/Textures` and classic lit materials in `CityKit/Materials` (sidewalk meshes remap to the shared road
  `MAT_Concrete_Sidewalk`/`MAT_Curb`; ORM/normal textures set to non-sRGB TC_MASKS/TC_NORMALMAP so ES3.1 compiles).
  Source + QA: `game/kit/citykit/` (14 assets, 658 tri, QA 14/14). Import scripts: `tools/ue/import_citykit_and_vehicles.py`,
  `fix_city2_materials.py`, `optimize_vehicle_mats.py`, `fix_city2_texture_settings.py`.
- **`Lvl_City` rebuilt** (delete the umap *before* launching the commandlet, as noted above): 1861 actors (was 1910);
  1924 actors (1919 static meshes) after the 13-zone ramp spread below.
  - 32 closed arms: `DeadEndCover_*` + `DeadEndBarrier_*` kept; new `DeadEndApron_*` (24 × 1.55 m sidewalk apron from
    the tile edge at 12 m to the 13.5 m facade line) and `DeadEndEndCap_*` replacing the old narrow `Cap_*` caps
    (grid arms = `SM_Bldg_EndCap_28x12_Brick`, outer-ring arms = `SM_Bldg_EndCap_24x12_Masonry`; 16 each). Old `Corner_*`
    towers at two-arm corners removed. 8 `DeadEndCornerFill_*` 2×2 m slabs plug the 1.5 m corner notch between two aprons.
    Apron/endcap yaw = `DEAD_END_YAW` mapping (mesh local −Y in UE points outward along the closed arm).
  - Construction zones on clear sidewalks (first pass: 4; now **13**, 7 actors each; picked programmatically against
    all sidewalk props and parked cars): each has `SM_Kit_Ramp_Construction_3m6` up → `SM_Kit_Deck_Construction_4x4`
    (top 1.05 m world = 0.90 m above the 0.15 m sidewalk) → ramp rotated 180° down, plus barricade + 2 barrels in the
    parking lane and a plywood kicker on the opposite sidewalk where clear.
    - **Spread pass (13 zones, second `Lvl_City` rebuild)**: `build_construction_zones()` picks one zone per clear
      straight on distinct roads, alternating sidewalk side: `Zone1` L2S1 −1 (centre loop, BikeRampTest anchor),
      `Zone2` L0S1 −1, `Zone3` L1S1 −1, `Zone4` L3N0 +1, `Zone5` L4W1 −1 (one per outer loop, four different
      blocks; L1's preferred east side was blocked by props, so it fell back to L1S1), `Zone6..9` R00/R12/R24/R36 +1 (outer ring, one per quarter), `Zone10..13` C00/C04/C08/C12 +1
      (connector avenues, one per group). Zone centres (m): (12,−28) (−60,−100) (84,−100) (−60,116) (44,60)
      (−156,−188) (188,−156) (156,188) (−188,156) (−44,−132) (−28,132) (−132,44) (132,28).
  - `audit_city_patch.py` confirms 32 covers/aprons/endcaps, 8 corner fills, 13 complete zones (91 actors, min spacing
    35.8 m), no missing actors (`missing=0`).
- **Slope collision fix** (`SignatureBikePawn.cpp MoveWithCollision`): grounded slope contacts (0.6 < N.z < 0.9995, not
  in air) now project the remaining move onto the slope plane and continue instead of breaking out of the slide loop,
  so ramps/corner wedges carry speed. Previously the bike crawled up any slope at ~1 m/s while the speedometer read
  60 km/h.
- **Ramp ride test**: new `-game -BikeRampTest` on `Lvl_City` (in `run_bike_tests.sh`): places the bike at Zone1's
  ramp foot (430, −2800 cm, sidewalk z=15) and rides throttle-only. With the fix: reaches deck top z=155 cm (dz=90 cm)
  at t≈0.9 s, back down to the sidewalk at t≈1.5 s at full speed, `walls=0`; before the fix it took >4 s to climb.
- **Tests green**: `run_bike_tests.sh` → handling automation, `-BikeSelfTest`, `-BikeCurbTest` (Lvl_City) and the new
  `-BikeRampTest` all pass.
- **Wasm rebuild + Web checks**: cook 794 packages / 837 total; stage 325 MB; ucas 56.19 MB (+2.8 MB vs 53.38 MB
  before), pak 9.32 MB (same), `.br` 46.2 MB; headless Chrome: boot 4.5 s, 60 fps at 1440×900, 0 console errors.
  Content folder 596 → 559 MB. (check_stage's release scan still flags the pre-existing `dblab` brand strings in
  `dblab_fixie` asset paths and `intro.js`; no new findings from the citykit/vehicle assets.)
- **Wasm rebuild with 13 ramp zones**: `Lvl_City.umap` 2,758,114 → 2,895,937 B (+138 KB; the zones are instances of
  already-cooked CityKit meshes). Cook 801 packages / 844 total — the +7 over 794 are the parallel audio drop (3 music
  tracks + 4 SFX), which also accounts for the ucas growth to 62.63 MB (ramp-only delta is the map); stage 331 MB,
  `.br` 47.1 MB. Editor module rebuilt cleanly (single `libUnrealEditor-SignatureRequired.dylib`, `UnrealEditor.modules`
  matching). Tests green (handling, self-test, curb/corner, ramp: maxZ=155 dz=90, endZ=65, full speed, walls=3);
  headless Chrome: boot 5.0 s, 60.4 fps at 1440×900, 0 console errors.

### City handling defaults

The first handling pass slowed and softened the city bike in `SignatureBikeDynamics.h`: `MaxSpeed 1150` (~41 km/h),
`Accel 900`, `SteerAttack 4.8`, `SteerRelease 5.0`, `SteerCurveExp 1.55`, `YawRateLowSpeedDeg 115`,
`YawRateTopSpeedDeg 62`, `YawResponse 5.5`, `GripLateral 12`, `LeanDeg 21 / LeanRefAccel 1900 /
LeanMaxDeg 28`. Drift was rescaled to match (`SkidYawRateDeg 82`, `SkidDecel 70`, `SkidSlipDecel 38`,
`SkidExitBoost 115`, `PerfectExitBoost 140`, `PerfectDriftMinTime 0.45`, `OverspeedDecay 360`);
The hop stays crisp; Q pivot and C camera toggle were removed from the player controls (the
low-speed pivot model and its automation tests still exist internally). At top speed a full-lock carve now turns ~36 deg in the first
second (steady state ~59 deg/s) instead of ~90 deg. Typical pure-model results with `dt=1/120`:
skid 1.5 s -> ~47 deg slip, ~58% speed left before exit boost; full-lock skid slips past the perfect
band (~49 deg), easing to 0.70 steer settles ~30 deg inside it and arms PERFECT at ~2.1 s.
The pawn self-test injects 950 cm/s in the narrow `Lvl_FeelTest` lane so its arc matches the old path.

**Pedal momentum (2026-12-25 follow-up, retuned three times):** the rider found 41 km/h too slow,
then 47.6 km/h, then 56.7 km/h still slightly slow at max, so `MaxSpeed` stays 1250 cm/s (~45 km/h)
*cruise* and sustained pedalling unlocks the sprint ceiling: `PedalTopSpeedFactor 1.34` ->
**1675 cm/s (~60.3 km/h)** (+6.4% over the previous 1575 ceiling),
`PedalMomentumRampTime 3.2 s`, `PedalMomentumMinSpeedFrac 0.45`, decay `0.45/s`
while coasting and `1.6/s` while braking, skidding or pivoting; airborne hops hold momentum
untouched. `FSignatureBikeState::PedalMomentum` (0..1) and
`EffectiveMaxSpeed` drive acceleration, slingshot overspeed caps and HUD. Throttle pull tapers over
the last 180 cm/s before the current ceiling, so launch is still quick but top speed has to be
pedalled up. At full momentum the ceiling is 1675 cm/s (~60.3 km/h); 2 s of W is ~1433 cm/s,
momentum ~0.43, 8 s reaches the sprint ceiling; coasting 1.5 s leaves ~1388 cm/s; braking clears
momentum. HUD shows `PEDAL +34%`. Airborne hops hold momentum and
skip overspeed bleed (momentum is not lost in the air). Slingshot cap is `EffectiveMaxSpeed * 1.10`
(full sprint + perfect/chained exit can push to ~1820+ cm/s / ~66 km/h while the boost is pushing).
Skid decel was eased to `42 / 24` so a 1.5 s top-speed skid keeps ~55% speed before exit boost. The
HUD speed bar is scaled to the sprint ceiling, marks cruise with a thin gold tick, turns the fill warm
above cruise, and shows `PEDAL +N%` while momentum is live. Drift/pothole/traffic cancels reset it.
`CancelManeuvers` clears momentum.

**Less distracting speed FX:** the white radial speed-line overlay (`SpeedLinesOpacity 0.38`, burst
decay `5.5/s`) no longer appears during normal cruising or pedalling to the sprint ceiling. It only
draws for true slingshot overspeed above the current pedal ceiling, and exit bursts are reserved for
PERFECT (`0.6`) and chained (`0.38`) exits; an ordinary drift exit adds no lines. Camera FOV pop was
halved (`FovSpeedBoost 2.5`, `FovSkidBoost 1.4`, `FovExitPop 1.2`) and the speed-FOV term is scaled
against `EffectiveMaxSpeed` instead of `MaxSpeed` so sprinting no longer looks fish-eyed.

### Collision motor (no more curb/corner wedging)

`ASignatureBikePawn::MoveWithCollision` replaces the old single-sweep move. It substeps the capsule
at most 7 cm per move, up to 10 substeps, and performs collide-and-slide along walls (normal velocity
removed, tangent kept, slight speed loss scaled by how square the hit is). On a grounded side hit it
first tries `TryStepUp`: lift the capsule by `MaxStepHeight` (24 cm), sweep forward at lifted height,
then settle down onto a walkable surface. It works for straight curbs, diagonal approaches, the
intersection ramp wedges and the tight ramp corners where the bike used to catch. A wall taller than
the step allowance blocks the forward sweep and becomes a normal slide. `UpdateGroundFollow` is a
short capsule sweep after movement (6 cm rise / 36 cm drop) so ramps/sidewalk slopes stay glued
without teleporting up steps.

Feedback is graded by normal closing speed: below `WallGrazeSpeed` 90 cm/s is a near-silent graze;
graze/bump gets a small tick/dust; `WallHardHitSpeed` 330 cm/s+ is a hard hit with bigger shake,
low thump, dust burst, momentum loss and a CRASH popup, and cancels a live drift/pivot. Sustained
wall contact emits a quiet scrape tick + dust every 0.13 s instead of repeating the crash every frame.
`WallHitCount`, `CurbStepCount` and `LastWallImpactSpeed` are exposed for tests. Traffic hits keep
their own shove/CLIPPED feedback.

`run_bike_tests.sh` now also runs `-game -BikeCurbTest` on `Lvl_City`: it drives straight into the
east curb at (36, 0) -> climbs (1 step, z=65 cm, stops only at the facade barrier), then drives east
along the south crosswalk at (36.5, 27.2) into the SE corner ramp -> climbs (2 steps, z=65) and slides
to rest at the wall instead of sticking on the corner. Log markers: `[BikeCurbTest] STRAIGHT ...`
and `[BikeCurbTest] CORNER ...`.

### Map refinements

- **Closed-arm paint covers:** `CLOSED_ARMS` is derived from the same road edges used to lay
  straights. On the current graph 32 arms have no connecting road (16 at the grid's inner T-junctions,
  8 at grid/connector T-junctions, 8 at the four ring corners). Each gets a Blender-authored
  `SM_Road_DeadEndCover_12x6` (asphalt, 6 mm above the paint, no collision), rotated to cover the
  generic intersection tile's phantom crosswalk + stop bar. The 4-way tile itself is untouched, so
  real arms keep their markings. Source: `game/kit/roads/scripts/build_dead_end_cover.py`.
  Note the glTF import mirrors local Y, so the mesh's closed arm is at local -Y in UE; `DEAD_END_YAW`
  maps N/E/S/W to 180/90/0/-90 accordingly (an early version had those rotated 180 deg and covered
  the open opposite arms — checked against mesh bounds origin y=-910 cm).
- **No invisible corner walls:** the old W/E block rows only spanned 30 m of each 52 m cell edge,
  leaving 11 m bare corners while the collision shell covered the whole edge. Those corner cuts hit
  an invisible wall and showed `CRASH!`. W/E rows now use full 52 m four-item facade sequences
  (`W_FULL_A/B`, `E_FULL_A/B`, `OPEN_W/E_FULL`), so the collision shell is backed by visible
  buildings all the way to every cell corner. Hard wall hits now log
  `[BikeCrash] loc=... closing=... actor=... barrier=1|0` so any remaining invisible collider can
  be traced to its actor.
- **Building gaps:** the map visuals are preserved; what changed is collision. Every city cell gets
  a collision-only core and an invisible collision shell flush with all four facade planes; every
  perimeter row outside the cells gets an invisible barrier flush with its facade plane; and every closed arm gets a
  collision-only backstop just in front of its cap building (`DeadEndBarrier_*`, front face
  13.45 m from the intersection centre vs the 13.5 m cap facade). This seals kit seams, door recesses, corner stretches and cap-building holes
  so the bike cannot ride into a hollow shell and get stuck. All these actors are `HiddenInGame` and
  tagged `BlockCore` / `CollisionBarrier`. `M_BlockCore` is a simple dark classic material.
  An earlier attempt used visible dark backing slabs; they towered over the skyline and covered
  dead-end cap facades, so they were removed in favour of collision-only shells.
- Map actor count is 1910 (was ~1565): 32 covers, collision-only barriers/cores, and the fuller W/E facade rows.
  `Lvl_City` is regenerated by `make_city_map.py`; if rebuilding in a commandlet, delete
  `Lvl_City.umap` **before** launching UnrealEditor-Cmd so the asset registry does not keep a stale
  entry for the initial duplicate.

### Front-wheel ground clearance during skid (2026-12-25 cosmetic pass)

Skid lean + the nose-down `SkidPitchDeg` pitch + fork steer could drop the front tyre ~1 cm below
the road, clipping it through the surface during skid + acceleration. `UpdateVisuals` now calls
`ComputeFrontWheelLift(VisualQuat)`: in bike space it computes the steered front wheel's disc
clearance against the ground plane (`groundNormal · center - R * sqrt(1 - (groundNormal · axle)^2)`).
Any deficit below the resting clearance is applied immediately as a lift along the ground normal
to the front assembly (fork + cockpit + front wheel, via `FrontSteerLift` in `UpdateBikePose`);
it eases back down smoothly when the pose clears. The frame and rear wheel stay grounded, so this
does not float the whole bike, and it also covers braking-pitch dive. Headless tests run without
the bike meshes, so the self-test just reports `maxFrontLift`; verified visually in the WebGPU build
while skidding at full steer.

### HUD feedback feed (2026-12-25)

Transient text (score/drift/hop/can/halo/pothole/police lines) no longer appears mid-screen. All
`PushPopup` entries now render as a compact, right-aligned feed directly below the top-right
speed + drift panel: newest at the top, max 4 rows, each with a small matching colour tick, quick
ease-in and fade-out, long strings shrink to fit. The top-centre score counter stays. Traffic hits
no longer show a `CLIPPED!` popup at all: the existing shove, thud, dust and camera shake plus the
visible drop in the speed bar are the feedback (the collision still zeroes pending drift etc.).
The on-screen secondary control hint now reads `SHIFT / X / MMB skid   R reset`; Q pivot and C
camera toggle are unbound from the keyboard, and the title card lists only W/S, A/D, Space, R.

### Arizona can drift-strike (2026-12-25)

Cans are no longer generic pickups. The 36 `ArizonaCan` actors found by tag now get a runtime record
(`FSignatureCanRuntime`: home pose, home floor, launch velocity, spin, loose/resting/scored flags).
The can loop in `UpdateGameplayPickups` now works like this:

- **While skidding (rear wheel):** contact is tested from the REAR tyre contact point
  (`GetRearContactPoint`, 44.5 cm behind the axle) with `CanRearHitRadius 68` (smaller than the
  89 cm wheelbase, so a front-wheel-only touch cannot claim a rear hit). Each frame the can is
  tested against the rear-contact SWEEP from last frame's point to this frame's point; once the
  sweep has reached/passed the can (`AlongEnd <= 8 cm` along the slide direction), the closest
  approach to that segment gives a frame-rate-independent perpendicular distance. Hit power is
  `Centrality * (0.60 + 0.40*SlipT) * (0.70 + 0.30*SpeedT)`, where
  `Centrality = 1 - perpendicularDistance / 68`, slip depth is over 30 deg and speed adds the last
  30%. A dead-centre, deep-slide, top-speed pass gives power ~1.0; an outer-edge clip or shallow
  slide gives ~0.1. This replaced an earlier proximity test that fired the instant a can entered
  the outer radius and wrongly rated every hit as a TAP.
  - Score = `CanScore 250 * Lerp(CanMinScoreFraction 0.28, CanMaxScoreMult 1.65, power)`:
    about +400 for a DIRECT (power >= 0.68), ~250 for HIT, ~80 for a TAP (power <= 0.32). Feed text:
    `CAN DIRECT +N` (gold), `CAN HIT +N` (green), `CAN TAP +N` (blue-grey).
  - Launch speed = `Lerp(CanMinLaunchSpeed 260, CanMaxLaunchSpeed 1550, power)` horizontal plus a
    small share of bike speed (`<=190`), and `Lerp(CanMinLaunchUp 130, CanMaxLaunchUp 520, power)`
    upward. Direction is the slide direction; as the lateral pass offset grows (edge clip), a
    sideways component proportional to the signed offset deflects the can off the tyre. Tumble spin
    scales 420..1150 deg/s.
  - `StepLooseCan` simulates flight with gravity `CanGravity 1400`, wall/kerb sweeps with soft
    reflection, `CanBounceRestitution 0.42` ground bounces, then `CanGroundFriction 430` roll-down,
    easing upright as it stops. Resting cans sit on the road until `CanRespawnSeconds 10` returns
    them to their home pose. A small clank/whoosh and dust burst scale with power, plus minor shake.
  - A dev display log line `[BikeCan] DIRECT|HIT|TAP power=... points=... launch=... up=... latDist=... slip=... speed=...`
    makes tuning/regression easy. Dev WebGPU checks at the first spawn can: straight lock-up at
    572 cm/s -> HIT power 0.46 / +226 / launch 881; right slide 410 cm/s -> HIT 0.53 / +253 / 976;
    left slide 439 cm/s -> HIT 0.45 / +223 / 860. Later cans hit at full sprint and deep slide reach
    DIRECT; outer-edge clips register TAP.
- **Not skidding:** rolling over a can only nudges it gently aside (no score, no popup, no counter
  increment; `PickupRadius 95` around the bike body). If you want the points, you have to slide the
  back wheel into it.
- `CanRespawnSeconds = 0` keeps a loose can where it lands instead of resetting it.

### Low ride-through halos + speed boost (2026-12-25)

The 16 golden halo rings were lowered in `make_city_map.py`: `HALO_CENTER_Z` 2.05 -> **1.50 m**,
so the lower arc is almost into the road (~0.1 m below road at the art radius) and the ring reads
as something you ride through rather than a floating hoop. Scale/placement/seed are unchanged.

Crossing a ring is no longer drift-only. Any ride-through claims the ring, awards at least base
`HaloScore 300` (drifting keeps the old chain multiplier and +150 PERFECT bonus) and now fires a
real speed boost:

- `FSignatureBikeTuning`: `HaloBoostSpeed 520 cm/s` ramped over `HaloBoostDuration 0.14 s`, with a
  speed cap `HaloBoostOverspeedFactor 1.10` (+10%) held for **`HaloBoostOverspeedTime 3.0 s`**.
  State fields: `HaloBoostPending`, `HaloBoostRate`, `HaloBoostTime`. The first pass used only a
  0.45 s window (and before that the +18% was too brief to feel like a gain); the rider asked for a
  real +10% "let loose" for a few seconds, so the cap is now held for 3 s before bleeding down.
- `StepState` applies the push after the exit slingshot, lets speed reach
  `EffectiveMaxSpeed * 1.10` (full-sprint: 1675 -> **1842 cm/s / ~66.3 km/h**) and suspends normal
  overspeed bleed for the whole 3.0 s window, so holding the throttle keeps the +10% speed for a few
  seconds. When the window ends the excess bleeds back to the pedal ceiling at `OverspeedDecay
  360 cm/s^2` (~0.5 s). `CancelManeuvers` (crash/pothole/traffic) clears the boost.
  Model test 9b logs: base=1675, speed=1842 at cap, pending 0; after 1.5 s still 1842 with time 1.28;
  after the window closes speed=1675.
- Feedback at the ring: the white speed-line overlay flashes at `SpeedLineBurst 1.3` for a split
  second, plus FOV pop `1.8`, small shake, whoosh at 1.22 pitch, dust burst and a gold feed line —
  `HALO BOOST +300` for a plain pass, `HALO +N` / `HALO CHAIN xN` for drifting, `PERFECT HALO +N`
  for a perfect drift. `UpdateSpeedLines` now starts its continuous overspeed term only at the halo
  cap (`Ceiling * HaloBoostOverspeedFactor`), so the 3 s boosted hold does not keep the white lines
  on: they flash at pickup and then stay off while you enjoy the speed. The old "DRIFT THROUGH THE
  HALO!" hint is gone.
- The respawn timer stays `HaloRespawnSeconds 12`, so a collected ring returns after 12 s.

### Web title card / start gate

`Build/Wasm/Template/shell/intro.js` is now a black title card with no photo: `SIGNATURE REQUIRED`
animates in, a controls field card slides into the top-left with keycaps (W/S pedal·brake·reverse,
A/D steer, Space hold skid / double-tap hop, R reset; Shift/X/MMB skid + T telemetry in small
type), and the bottom shows a mirrored loading meter. When the engine finishes and calls `handoff`,
the overlay (attached to `<body>`, above the engine cover) shows `PRESS [SPACE] TO START` and stays
up. Space/click sets `window.__srGateStart = true`, draws a gold signature stroke, stamps `SIGNED /
DISPATCH CONFIRMED`, then fades to the live intro camera. `window.__srGateShell/Ready/Start` are the
handshake flags.

`ASignatureGameMode` is now tickable and, on `PLATFORM_WASM` (unless `-NoWebStartGate` is passed),
holds `bAwaitingStart` until it reads `window.__srGateStart` on the main Wasm runtime thread with
`MAIN_THREAD_EM_ASM_INT`. While held, the pawn and traffic return early from Tick, so traffic,
scoring, timers and the intro camera stay frozen behind the overlay. The fallback when no shell is
present accepts a raw Space press. `CoverBackgroundColor` is `#040507`.

## 2026-12-24 baseline (historical)

### Controls (keyboard; sprint removed)

| Key | Action |
| --- | --- |
| W / Up | Pedal forward; cancels reverse |
| S / Down | Brake while rolling; held at a standstill = back-pedal into **reverse** (max `ReverseSpeed`) |
| A / D | Steer (progressive ramp, curved so taps are gentle; reduced yaw authority) |
| Space (hold), Shift (L/R), X or Middle Mouse Button (wheel click) | Rear-wheel lock = **skid** while forward speed > `SkidLockMinSpeed` (Space is the browser-safe keyboard default; X/MMB also work). Space starts skidding after `SpaceSkidHoldDelay` (0.05 s) so a hop tap never flashes a skid. The lock is latched per press: after a skid ends, release and press again to re-lock (a held key cannot auto re-lock at low speed) |
| Space (double-tap within `HopDoubleTapWindow` 0.32 s) | **Hop**: `Tuning.HopSpeed` 360 cm/s up under `HopGravity` 1650 cm/s^2 (~39 cm apex, ~0.44 s air). Airborne: momentum carried untouched (no grip/throttle/brake/skid/pivot), yaw only nudged by `AirSteerRateDeg` 62°/s, nose pitches `AirPitchDeg` 7° up/down with vertical speed. Landing: shake `HopLandShake`, dust burst `HopLandDustCount`, soft thup. Chase camera follows only `CamHopFollow` 35% of the height (lag `CamHopLagResponse`) so the hop reads on screen |
| Q | **Pivot / track-stand** at low speed (<= `PivotMaxSpeed`) in the held steer direction; one press = one ~175 deg snap turn, latched until released, cooldown after |
| C | Toggle first/third person camera |
| R | Reset to origin |
| T | Toggle on-screen telemetry (speed, yaw rate, slip, lean, visual yaw) |

Reverse steering is physical: bars right while reversing swings the nose left. Pedal clip + crank run
backwards and the rear wheel spins backwards.

## Feel model (why it behaves like it does)

- **Carve (rolling):** steer input is low-passed (`SteerAttack` 8, `SteerRelease` 7) and curved
  (`SteerCurveExp` 1.35) so taps are small corrections and full lock keeps full authority. Yaw rate
  target = `Lerp(YawRateLowSpeedDeg 155, YawRateTopSpeedDeg 122, speed/MaxSpeed)`, reached through
  yaw inertia `YawResponse` 7.5; low-speed authority ramps in over `YawFullAuthoritySpeed` 240.
  Lean comes from cornering load (`Vf * yawRate`, scaled by `LeanDeg 23 / LeanRefAccel 4000`,
  capped by `LeanMaxDeg 32`, response 5.2) — not from input directly.
- **Skid (rear lock):** physics blends in/out (`SkidPhysicsBlend`, 7/s in, 4.5/s out) instead of
  snapping. Lateral grip blends from `GripLateral` 10 to `SkidLateralGrip` 1.75 (with a soft
  higher-angle bite past `MaxSkidAngleDeg` 48 over 14°); yaw target blends toward
  `SkidYawRateDeg` 110 with `SkidYawResponse` 5.5/s, so steering shapes the slide. Full lock
  settles around ~48–52° slip; easing the steer holds ~30–40°. Speed scrub is
  `(SkidDecel 230 + SkidSlipDecel 130 * sin(slip)) * blend`, throttle is ignored while locked
  (fixed gear frozen, pedals and rear wheel stop). Only a **deliberate release** with slip
  ≥ `SkidExitMinSlipDeg` 12 and forward speed grants the exit slingshot: auto-timeout below
  `SkidLockMinSpeed` 250, hopping out, wall/traffic clips and potholes cancel with no boost and
  reset the chain (`SignatureBike::CancelManeuvers`). The exit push is ramped over
  `ExitBoostDuration` 0.16 s instead of an instant speed step.
- **Visual turn during skid:** actor heading rotates physically; on top of that `VisualRoot`
  (bike + rider) adds `SkidVisualYawDeg` (18°) into the steer direction, while the chase camera
  now spring-trails the heading in world space (`CamYawResponseSkid` 4/s, max lag 26°) — the bike
  is visibly seen swinging into the slide without the whole view snapping around.
- **Tilt bug fixed:** the old code passed `FRotator(PitchDeg, -90, Lean)` to `VisualRoot`, but under the
  -90° visual yaw the Euler axes swap (roll became pitch = nose dive). The visual rotation is now
  composed in pawn space: yaw → lean about forward (X) → small pitch about right (Y).
- **Skid chain slingshot:** re-locking within `ChainWindow` (1.1 s) of the previous exit links the drift
  (`SkidChain` 1->2->3, max `MaxSkidChain`): each link adds `ChainBoostStep` (0.45) x `SkidExitBoost`
  150. Exit boosts may push past `MaxSpeed` up to `MaxOverspeedFactor` (1.10x) and the overspeed bleeds off
  at `OverspeedDecay` (520 cm/s^2). Letting the window lapse, or exiting with slip < `SkidExitMinSlipDeg`,
  resets the chain. A held key must be released before another lock, so a slow skid cannot auto-chain.
- **PERFECT drift:** while skidding, holding the slide inside `PerfectSlipMinDeg..PerfectSlipMaxDeg`
  (26..42 deg) for `PerfectDriftMinTime` (0.4 s) arms `bPerfectDrift`; releasing then adds the flat
  `PerfectExitBoost` (180 cm/s) on top of the chain slingshot and triggers the bigger golden exit burst.
  Full lock settles past 42°, so a perfect needs easing the steer into the band.
- **Exit feedback:** every slingshot exit gives a small FOV pop (`FovExitPop` 2 scaled by boost, capped
  by the boost scale, decays via `FovPopResponse` 4), camera shake (`ShakeDriftExit`), a rear dust burst
  (`ExitDustCount` / `PerfectDustCount`, colours `ExitDustColor` / `PerfectDustColor`) and a short
  popup ("DRIFT" / "CHAIN xN" / "PERFECT DRIFT!").
- **Pivot / track-stand (`Space` + steer at <= 650 cm/s):** one press runs a 0.45 s pivot at
  `PivotYawRateDeg` 425 deg/s (eased out by `PivotEaseOut`, response `PivotYawResponse` 18/s) in the
  captured steer direction, lateral grip x `PivotGripMult` (1.7), speed scrubbed by `PivotSpeedDecel`,
  extra `PivotLeanDeg` + `PivotVisualYawDeg` (22 deg) visual yaw, camera lag (spring yaw, cap
  `CamLagMaxDeg` 26), FOV/shake kick and a rear dust burst. Pivot can also lay a narrower skid mark
  (`PivotMarkWidthScale`). Cooldown `PivotCooldown` 0.6 s; blocked while braking, skidding, reversing or
  above `PivotMaxSpeed`; needs a steer direction (`PivotMinSteer`).
- **Skid wobble:** small fast yaw/roll judder on the bike visual while skidding (`SkidWobbleYawDeg` 2.2,
  `SkidWobbleRollDeg` 1.2, `SkidWobbleRate` 34 rad/s), faded by `SkidBlend` and slip.
- **Camera:** the chase camera now spring-follows the heading in world space (`CamYawResponse` 7/s normal,
  `CamYawResponseSkid` 4/s, `CamYawResponsePivot` 12/s; max trail `CamNormalMaxLagDeg` 14° rolling /
  `CamLagMaxDeg` 26° skidding/pivoting) and aims at the rider's chest, so turns trail instead of bolting
  the view to the bike. Spring-arm collision (`bCameraCollision`, r14 sphere, WorldStatic + WorldDynamic)
  pulls in fast (`CamBoomInResponse` 30/s) and eases back out slowly (`CamBoomOutResponse` 3.5/s), with
  `CamBoomDist` smoothed; camera height smooths curbs/steps (`CamGroundResponse` 10/s) while hops keep
  `CamHopFollow`. Roll is capped (`CamRollFraction` 0.14, `CamRollMaxDeg` 5°, `CamRollResponse` 6/s);
  FOV is subtle (`FovSpeedBoost` 5, `FovSkidBoost` 2.5, `FovExitPop` 2, `FovResponse` 2.5). Trauma
  shake on skid entry (`ShakeSkidEntry` 0.22), pivot entry (`ShakePivotEntry` 0.14), drift exits
  (`ShakeDriftExit` 0.16) and wall hits. First person uses half the yaw lag (`CamFirstPersonLagFraction`).
- **Golden drift halos (16 rings at random intersection corners):** map actors tagged "Halo" (engine Plane
  quads with `/Game/SignatureRequired/Bike/FX/M_Halo`, scale 3.6, centre 2.05 m above the road; texture
  `T_Halo` from `make_bike_textures.py`). Placement is seeded-random (`HALO_SEED` 20261224): 16 unique
  intersections are shuffled from the 16 grid + 4 ring-corner + 8 ring-junction corners, and each gets a
  random diagonal quadrant; the ring sits `HALO_CORNER_CUT` 4.6 m diagonally into that corner and faces
  along the diagonal, so straight lane passes miss it (> trigger radius) and a cornering/drifting line
  through the corner collects it. Each ring is a world trigger plane: crossing it while skidding
  with `|slip| >= HaloMinSlipDeg` 18° collects it for `HaloScore` 300 x the existing chain multiplier
  (+`HaloPerfectBonus` 150 if PERFECT drift is armed), hides the ring and respawns it after
  `HaloRespawnSeconds` 12 s with a golden popup, whoosh, dust burst, FOV pop and speed-line flash.
  Crossing without a slide leaves it up and shows a "DRIFT THROUGH THE HALO!" hint (cooldown 2.5 s).
  Trigger radius = `HaloTriggerRadiusFraction` 0.88 x the ring's half-size (158 cm); crossing is a
  per-frame segment/plane test (`SignatureBike::TryCrossHalo`). `HalosCollected` shows in the HUD next
  to the Arizona can counter.
- **Scene interaction fixes:** hard wall hits and traffic clips call `CancelManeuvers` (no exit boost,
  chain/pending drift cleared, held skid key latched off); potholes do the same. Curb step-ups scrub 6%
  speed, add a small bump and restart skid/carve mark strips; down-steps restart marks too. Traffic hits
  also clear hop scoring state. Telemetry (`T`) now has a second line: camera trail/roll/FOV/boom.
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

Current numbers (dt = 1/120, full throttle, MaxSpeed 1710 cm/s):
- rolling carve (steer 1): **89.6° in 1 s**, yaw rate 121.5°/s, lean 20.1°, slip 11.4°
- skid + steer (steer 1): **77.8° in 1 s**, yaw rate 108.9°/s, slip 50.0°, lean 13.0°, speed keeps **61%**
  of total after 1 s (before any exit boost). Full lock settles past the perfect band (~53°); easing the
  steer (0.65) settles ~40.5° inside the band and arms PERFECT at ~1.41 s.
- standstill + S: reverse builds to -520 cm/s (also at 1000 Hz stepping)
- skid chain: first exit boost 150 (chain 1) -> re-lock within 1.1 s -> linked exit boost 218 (chain 2)
- slingshot overspeed: chained + perfect exit boost 398 from 1850 cm/s -> 1829 cm/s after the ramp
  (MaxSpeed 1710, cap 1881 = 1.10x), bleeds back to 1710; the boost ramps over `ExitBoostDuration` 0.16 s
  rather than stepping in one tick
- perfect drift: exit boost 330 (150 + 180); 824 -> 1342 cm/s after the 0.25 s ramped push
- pivot (standstill + Space + right): **177.0°** in one 0.46 s press; low-speed (550 cm/s) pivot 152.8° in
  0.5 s, speed scrubbed to 97
- regression guards: holding skid through the low-speed timeout locks once / exits once / no boost /
  chain stays 0; `CancelManeuvers` gives no boost and latches the key off until release; skid entry blend
  starts at 0.058 with lateral grip still 9.52 on the first frame
- hop (headless self-test phase 5): apex **39.2 cm**, airtime ~0.43 s, speed carried 650 cm/s, lands cleanly
- headless `-game -BikeSelfTest` on `Lvl_FeelTest`: carve yaw 125.7° over 1.2 s (injected 1400 cm/s coast);
  skid yaw 72.2° / max yawRate 106.2°/s / max slip 37.3° / marks 136 + carve lines 123; release fires the
  exit slingshot feedback (FOV pop, whoosh, dust burst, speed lines); pivot 175.2° in one press (13.8° max
  lean, +17 marks); reverse -520 cm/s; no crashes. FX log: skidMarks=1 carve=1 speedLines=1 dust=20
  skidAudio=1 windAudio=1 chainAudio=1 chirp=1 whoosh=1.
- headless `-game` on `Lvl_City`: `gameplay actors: cans=36 potholes=36 halos=16`; `Halo_01..16` actors
  all carry M_Halo / Plane at scale 3.6, p90 diagonal yaw + actor centre 4.6 m diagonally inside a random
  intersection corner (first at the centre-loop SE intersection (36,-36), corner (32.7,-39.3)); `TryCrossHalo`
  automation cases cover centre/inside-radius hits, outside-radius misses, same-side non-crossings and rotated normals.
- Camera: world-yaw spring follow (normal 7/s, skid 4/s, pivot 12/s; max trail 14° rolling / 26°
  skid+pivot), roll cap 5° from 0.14 of lean, FOV 90 + 5*speed² + 2.5*skid (+2 exit pop scaled), and a
  sphere-r14 spring-arm sweep against WorldStatic + WorldDynamic with `CamBoomDist` pulled in at 30/s and
  eased out at 3.5/s. Verified by compile + self-test path (open-lane boom stays ~347 cm, trail/roll/FOV
  logged in the self-test line); visual pass in PIE/Wasm still to do.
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
  Golden halo (drifting through a street ring): `HaloScore` 300 x chain multiplier (+`HaloPerfectBonus` 150
  when perfect), `HaloMinSlipDeg` 18, `HaloRespawnSeconds` 12; HUD top-centre shows `ARIZONA CAN xN  HALO xN`.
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

## City environment: 5-loop quincunx + outer ring, two-way traffic, sidewalk & police (2026-12-24)

- Map `Lvl_City` is the default startup/game map (`Lvl_FeelTest` stays the handling sandbox used by `run_bike_tests.sh`).
  Built by `tools/ue/make_city_map.py`: a **5-loop quincunx ("5" on a die)** on the 72 m loop module, wrapped by a
  **square outer perimeter ring at +-180 m** (1440 m perimeter, 360 m straights, 12 m road + 4 m sidewalks both sides).
  - Quincunx: 4x4 intersection grid at x,y in {-108, -36, 36, 108} m (16 shared intersections, 24x24 m each); 5
    loops centred at (-72,-72) (72,-72) (0,0) (-72,72) (72,72); 40 straights, 288 m per loop.
  - Outer ring: 4 corner intersections + 8 junction intersections at (+-36, +-180) / (+-180, +-36); 48 ring straights.
    The ring is tied into the quincunx by **8 connector avenues** (72 m each, 16 straights) from the boundary
    edge-middle intersections (+-36, +-108) / (+-108, +-36), so the outer edge is reachable from every side.
  - Total road: 28 intersections, 104 straights (104 B-style two-way roads + 208 sidewalk straights);
    outer-ring and connector edges get perimeter building rows, cap buildings + corner towers on all graph ends
    (caps=32, corner towers=8), 24 skyline towers beyond the ring (+-220..246 m), fog `density 0.0085`,
    start 3200, opacity 0.82, 700x700 ground slab. Nil buildings/props overlap the road corridors.
  - 9 city blocks (3x3 cells): 5 loop interiors + 4 edge-middle infill blocks; every cell gets the same facade-row
    kit (brownstones/classic homes/towers, safe sequences so the brownstone fire escapes stay buried); the 4 infill
    blocks also get a mid-block tower pair (`Cell5..8CoreA/B`) filling the empty interior lot. Hydrants sit on the
    sidewalk (fixed an old /100 unit bug that put 5 hydrants in the middle of the road).
  - Spawn: centre loop east side `(36, 12)` facing -Y (right-hand lane, intro camera sees the NYPD car behind).
  - 36 Arizona can pickups + 36 pothole decals spread over all 5 loops, ring (8 each) and connectors (4 each);
    16 golden drift halo rings at seeded-random intersection corners across the quincunx and outer ring
    (`HALO_SEED` 20261224, `HALO_CORNER_CUT` 4.6 m into a random quadrant); green trash cans, street lights (one per loop straight,
    every other ring straight, half the connector straights),
    traffic lights (one per intersection incl. ring/connectors), hydrants, bins, 16 parked vehicles (incl. a parked
    police car so the car_pack police assets stay cooked), roof water towers. No roadwork barrier (removed).
  - Map actor count ~1560 (vs ~862 before the ring); instances reuse existing assets so the web download grows
    only ~24 KB in `.ucas`; runtime stays 60 fps in headless Chrome at 1440x900.
- **Riding**: pawn climbs 15 cm curbs via the step-up probe (<= 24 cm) + ground follow (only steps UP <= 26 cm;
  never teleports onto car roofs); `OnTrafficHit` cancels hop state -> no floating after car hits. Hitting a moving
  car ("CLIPPED!") shoves the bike and breaks the line.
- **Traffic + police** (`SignatureTraffic.h/.cpp`, spawned by `SignatureGameMode::StartPlay` on `Lvl_City`):
  a generic waypoint -> lane path builder offsets each direction to the right-hand lane (CCW 1.4 m / CW 2.0 m)
  with 4.5 m fillets at every intersection (collinear waypoints pass straight through). The grand tour (quincunx +
  full outer-ring detour from the (36,-108) connector: north connector -> full ring loop -> back down the
  connector -> continue tour) is ~2.96 km CCW / ~3.01 km CW. 11 traffic vehicles (6 CCW, 5 CW) + the NYPD car are
  spread around it relative to the rider spawn. Police patrols the CCW lane 32 m behind the spawn; after the intro,
  if it sees the rider ahead (< 26 m, front cone, LOS trace) it switches to chase ("POLICE CHASE!"), accelerates to
  1550 cm/s (rider max 1710) and holds a 620 cm camera-safe gap behind. Break away by pulling > 20 m ahead for 1 s
  or breaking LOS with > 11 m gap ("LOST THEM!"), or get caught while nearly stopped for 0.8 s -> shove + "BUSTED!"
  and 8 s cooldown.
- City materials remapped to classic lit materials (`fix_city_materials.py`, `fix_city_barrier_materials.py`);
  heavy textures capped at 512/1024. Cook: 778 packages; map actor count ~1560. Outer ring costs no new assets
  (stage stays 322 MB; `.br` unchanged 46 MB = wasm 41.1 + shaders 4.4; containers `.ucas` 53.3 + `.pak` 9.3).
