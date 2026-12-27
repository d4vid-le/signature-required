# Signature Required — bike handling & feel (2026-12-27)

## Latest pass (2026-12-27) — ring language, Link Complete & Overdrive

- **Thin 3D hoops replace the fuzzy quad.** Every tagged `Halo` actor keeps its original transform and scale (trigger math, placements and the 107-ring count are untouched), but its root quad is switched off for rendering and two child components take over: a torus (`SM_HaloHoop`, 46 cm radius + 2.4 cm tube at the map's 3.6× scale = 166 cm tube-centre radius, 17 cm thick vs the old ~50 cm band) with `M_HaloCore`, and a 1.25× additive halo card with `M_Halo`. The hoop's Z scale is compensated by `Sxy / |actor Z|` so the tube stays round in world space. The procedural core shades a dark underside to a bright crown (fake polished-gold tube, unlit) and the halo card draws the glow, orbit tracers and the primed arcs.
- **Rings are staged, not static.** `UpdateRingVisuals` only animates nearby/would-complete rings; distant rings keep their static silhouette. Nearby rings in the lane corridor wake (`HaloWakeDistance` 34 m), pulse faster, brighten and tighten slightly in the last `HaloCommitSeconds` (0.42 s). One idle breath + two opposing tracers run on the material.
- **Third-ring telegraph.** After 2 links, every ring ahead within `HaloPrimedDistance` (110 m) that would complete the chain shows a three-arc motif *outside* the hoop (`M_Halo` radius 0.875 of the 1.25× card vs 0.736 hoop): two solid arcs and a third, shorter, dimmer arc with a gap. As the rider closes (`Wake` 0→1, `Commit` 0→1) the third arc closes and brightens, the pulse rate rises, the ring tightens 3.2% and the arcs rotate faster. The HUD `LINK` glyph mirrors the same three arcs (third pulsing at 2/3), replacing the old `STREAK` pips.
- **Hit handoff.** Gameplay still hides the ring immediately and triggers at the same instant. A pooled ring breakup (`M_HaloBurst`, 8 absolute quads owned by the pawn) spawns at the ring: three thin expanding wavefronts + angular spokes + a short core flash, coloured white-hot → gold, carried forward at 25% of bike velocity. Normal hits use ~0.36 s expanding 0.40→0.82× actor scale; a milestone hit is larger (0.52 s, 0.46→0.98×) and brighter. Existing chime/whoosh pitch, FOV pop, dust and speed lines are unchanged; the feed line now itemises the score.
- **Scoring — Link Complete.** Base + style values stay: street 250 / ramp 400 / air 500; drift `x1.5`, PERFECT drift `x2.0` (so an air PERFECT ring pays 1000 before combo). Hitting the 3rd link banks the normal ring payout **plus a flat `LinkCompleteBonus` 300** (`LinkChainsCompleted++`, not multiplied), then starts/extends Overdrive. Banked score is never removed when a chain drops. Feed lines read e.g. `PERFECT RING +1250 x2.0`, then `LINK COMPLETE +300 · OVERDRIVE!`; when one more ring completes the chain, `1 MORE RING · OVERDRIVE` (or `1 MORE · EXTEND OVERDRIVE`).
- **Overdrive = one state, one timer.** The old Priority Delivery score window and Wheelie Rush speed/pose now share `PriorityTimeLeft`: a 3-link milestone sets the speed window (`WheelieRushTimeLeft`) equal to it, so the +30% ceiling, long wheelie and x2 score run and expire together; every ring extends both by `PriorityLoopExtend` (milestones by `PriorityMilestoneExtend`), capped at `PriorityMaxDuration` 20 s. HUD row replaces the two-line `PRIORITY … WHEELIE …` readout with one `OVERDRIVE x2.0 SCORE +30% SPEED N.Ns` line, and the tutorial hint now reads `LINK 3 RINGS IN A ROW = OVERDRIVE!`. `WheelieRushDuration` is kept only for tuning compatibility.
- **QA hooks.** `-BikeRingShowcase=idle|primed|commit|hit|overdrive` (+ `-BikeRingShowcaseOrdinal=N`) positions at a street ring and freezes the actor once staged for screenshots. `run_bike_tests.sh` now asserts `STREET n=3 … links=1` and `WHEELIE … factor=1.30 … unified=1 bonus=300`. Regenerate FX assets with `python3 tools/ue/make_bike_textures.py` (writes `SM_HaloHoop.glb`) then run `make_bike_fx_assets.py` in the editor; the mesh imports to `/Game/SignatureRequired/Bike/FX/SM_HaloHoop/StaticMeshes/SM_HaloHoop`.

## Previous pass (2026-12-27) — 13-car split traffic + "thread the gap" speed surge

- **Traffic split into two two-way loops (`SignatureTraffic.cpp`, `Paths[4]`)**: the old 11-car single grand tour is replaced by dedicated **inner quincunx** paths (1.405 km each way) and **outer ring** paths (1.421/1.448 km), still using the same right-hand lane offsets (CCW 1.4 m / CW 2.0 m) and 4.5 m corner fillets.
- **Count: 13 street cars (`11 → 13`, +18%, nearest whole-car to +20%) + the police cruiser**:
  - **Inner quincunx:** 4 CCW (`taxi, bus, car_van, car_green`) + 3 CW (`car_green, taxi, car_green`) — 7 cars, more centre traffic than the old ~6.2 average, in both directions.
  - **Outer ring:** 3 CCW (`car_green, car_van, taxi`) + 3 CW (`taxi, car_green, car_green`) — 6 dedicated ring-only cars always present on the outer edge (instead of ~4.8 average grand-tour cars that could all be in the centre).
  - The only moving bus is the inner-CCW one; **no box trucks move in traffic** (they stay as parked scenery). All cars in a path group share one speed (inner 830/850, outer 860/840 cm/s), so gaps stay fixed: measured minimum same-direction gaps **351 m inner / 473 m outer**; nearest inner spawn car starts 63 m away.
- **Centre corridor for the rider:** keeping lanes at 3.4 m separation, the fleets are mixed so the widest opposing pair still leaves a collision corridor of **≥ 76 cm** (98–120 cm for sedan/taxi/van passes; visual mesh gap ~1.15–1.43 m) — enough for the 52 cm bike capsule to thread between two vehicles. CW paths carry no vans/buses, and the only bus never meets a van/bus head-on.
- **"Thread the gap" reward (`ASignatureTraffic::UpdateWeaveRewards` / `TryWeaveCorridor` → `ASignatureBikePawn::OnTrafficWeave`)**: when the rider is on the ground, moving ≥ 600 cm/s, and crosses the centre corridor while flanked by one CCW + one CW car on the same loop (inside both bumpers ±55 cm), it pays **+350 base score** through `AwardPoints` (+2 combo steps), increments `TrafficWeaves`, plays a two-note chime + whoosh + FOV pop + gold dust, and shows `THREAD THE GAP! +n`. Each pair/car has a 3.5 s / 1.4 s cooldown so one pass cannot double-pay. Standing in the gap or riding in a lane does not count.
- **Speed surge:** the reward adds 480 cm/s ramped push and a **+16% overspeed ceiling for 2.6 s** (`Tuning.TrafficWeaveBoost` / `TrafficWeaveDuration` / `TrafficWeaveOverspeedFactor`; `State.TrafficWeaveTime`), stronger than the +10% halo hold. Verified: surge speed **1943 cm/s vs the 1842 halo cap / 1943 weave cap**; cancelled by collisions via `CancelManeuvers`.
- **Tests / QA:** `-TrafficTest` checks layout (13 cars: 4/3/3/3, one bus, zero trucks, outer cars stay on the ring, min gaps, ≥70 cm corridors) and the weave reward (lane offset rejected, parked rejected, centre pass rewarded, cooldown blocks a double, real StepState surge exceeds the halo cap). Added to `run_bike_tests.sh`; `-PreviewScreen=outer` teleports the QA rider to the outer ring for traffic screenshots.

## Previous pass (2026-12-27) — landscape phone controls + optional tilt steering

- **Touch input (`SignatureMobile.*`, `SignaturePlayerController`, `SignatureBikePawn`)** — the game polls
  `GetInputTouchState` for up to 10 fingers via `ASignaturePlayerController::RefreshTouchUi` (runs while
  paused too). A shared `SignatureTouchUI` layout (CSS pixels × DPR, safe-area aware) powers both drawing
  and hit testing: left-thumb steering rocker or RECENTER, right-thumb SKID / HOP / BRAKE / LOOK, top-centre
  PAUSE. Multi-touch steer + skid works; the rocker is slide-friendly; fingers on Pause/Resume/Restart are
  swallowed across screen changes. `FSignatureVirtualInput` merges into the pawn's existing input branch:
  **auto-pedal** (throttle 1 unless BRAKE; keyboard/scripted paths unchanged), touch HOP serial → `DoHop()`,
  touch brake/skid/look. Unstick = pause-menu `UnstickRide()` (`ResetRide()`, keeps score/rings/health).
- **Optional tilt steering (steering only, never throttle)** — JS (`intro.js`) requests motion permission
  synchronously inside the gate tap/toggle (required on iOS), forwards raw `deviceorientation` beta/gamma +
  `screen.orientation.angle`, and heartbeats at 10 Hz. `FSignatureTiltFilter::ComputeRollDeg` derives
  screen-relative gravity roll without yaw or gyro integration; filter calibrates neutral on run start,
  resume and RECENTER, 3° deadzone, 20° full lock, 10 Hz smoothing. Denied/no sensor → touch rocker;
  RECENTER replaces the rocker while tilt is live. A 2.5 s sensor stall drops back to the rocker.
- **Gate / shell (`Build/Wasm/Template/shell/intro.js`, rewritten)** — desktop title card kept; touch gets a
  compact top field card, title, `TILT STEERING OFF/ON` pill, big `TAP TO START`; tap anywhere starts, audio
  unlocks and Android fullscreen/landscape lock happen in the tap; no pointer lock on touch. Own
  `#sr-rotate` overlay (z above gate + game) shows in coarse-pointer portrait and blocks start; rotating
  during a run sends `_SignatureMobile_RequestPause`, Resume stays blocked in portrait until landscape.
  Tab hidden / pagehide / touch-device blur also request pause; Screen Wake Lock is acquired while riding
  (released on pause/hidden via `window.__srMobileSetPaused`). Safe-area probe + CSS size are pushed with
  touch/portrait/hidden/tilt status via `_SignatureMobile_SetState`.
- **Touch HUD / overlays (`SignatureHUD.cpp`, `SignatureHUDOverlays.cpp`)** — riding HUD in touch mode uses
  CSS-scaled type (S = DPR × clamp(CSSH/1040)), a translucent backing plate behind the right column, a
  compact 57S horizontal health/drift/speed strip instead of the 400S vertical panel, top-left tutorial
  line (11 s) + left-aligned 2-row feed; desktop HUD untouched. Touch overlay cards are a dedicated compact
  layout (CSS-scaled, safe-area aware): pause = PAUSED + tappable Courier Pod (NEXT/MODE) + RESUME / RESTART
  RUN / UNSTICK; win = signature + SIGNED stamp + manifest + RIDE AGAIN / PAUSE MENU; loss = ring gauge +
  RINGS SHORT + manifest + RIDE AGAIN / PAUSE MENU. Desktop dispatch slip + key hints unchanged.
- **Mobile web packaging** — BC + ASTC dual-texture Shipping stage via
  `tools/ue/build_web_mobile.sh` (`-WasmAddTextureSet`); page template sets `ue-mobile=allow`,
  `ue-min-memory-gb=4`, landscape manifest, and seeds handhelds to the deferred mobile tier (forward tier
  renders this city washed out; engine page falls back to forward if the GPU lacks deferred limits).
- **Tests** — `SignatureRequired.Mobile.Input` automation (gravity-roll math in both landscape angles,
  deadzone/ramp/recenter/stall/180° flip, ride + overlay rect layout/overlaps/inside-canvas/≥44 CSS px targets
  at 844×390 and 667×375). Added to `run_bike_tests.sh`. Engine QA in phone-emulated Chrome (844×390@3x):
  gate/tilt toggle, tap-start, ride HUD, pause, Pod MODE, Resume, steer+skid multi-touch, hop, tilt
  steer/recenter, portrait rotate overlay → auto-pause → landscape keeps pause card.

All gameplay code lives in the C++ runtime module `SignatureRequired`:

| File | What |
| --- | --- |
| `Source/SignatureRequired/SignatureBikeDynamics.h/.cpp` | pure handling model (`SignatureBike::StepState`) + `FSignatureBikeTuning` (all knobs, EditAnywhere/BlueprintReadWrite on the pawn as `Tuning`) + headless automation test `SignatureRequired.Bike.Handling` |
| `Source/SignatureRequired/SignatureBikePawn.h/.cpp` | actor glue: input, collision, visual pose, camera, skid marks, dust, audio, telemetry, `-BikeSelfTest` smoke test |
| `tools/ue/make_bike_audio.py` | generates the 10 bike/police SFX sources in `audio_src/` (4 loops + 6 one-shots), pure stdlib |
| `tools/ue/make_bike_textures.py` | generates `fx_src/speed_lines.png` (512x512 radial speed-line mask) |
| `tools/ue/make_bike_fx_assets.py` | editor Python: imports `T_SpeedLines` + 10 SoundWaves and rebuilds `M_SkidMark`, `M_Dust`, `M_SpeedLines` |
| `tools/ue/import_audio_assets.py` | headless-safe Python commandlet import of the 10 SFX + 5 music tracks (`Audio/Music/SW_Music_*`) |
| `game/docs/AUDIO.md` + `CREDITS.md` | music system, SFX palette, mix levels, CC BY 4.0 credits |
| `tools/ue/run_bike_tests.sh` | build editor module + automation test + `-game` city tests incl. `-PoliceTest` and `-PolicePursuitTest` |

## Latest refinement pass (2026-12-27) — hard sunlight dimmed 10%

- The `Sun` DirectionalLight in `Lvl_City` went from intensity **7.5 → 6.75** (`-10%`); sky light, fog and sun angle are unchanged. Both the saved map and `make_city_map.py` (`build_shell`) now carry `6.75`.

## Latest refinement pass (2026-12-27) — more traffic on the outer ring road

- **Outer ring fleet:** +8 ring-only vehicles, doubling the outer loop from 6 to **14** (7 CCW at 860 cm/s + 7 CW at 840 cm/s), evenly staggered around the 360 m perimeter loop (`SignatureTraffic.cpp` spawn table). Mix: one white box truck (`truck`, outer CCW), two city buses (one per direction), white vans (`car_van`) and sedans (`car_green`) plus the existing outer taxi on CCW. Inner quincunx fleet stays at 7 (4 CCW + 3 CW). Total street traffic: **21 vehicles** (7 inner / 14 outer).
- **Weave corridor kept clean:** the box truck runs CCW only and outer CW carries only car/van/bus widths, so the worst opposing pair still gives a **88 cm** centre corridor (inner 76 cm); min spacing on the outer loop is ~20.2 m at constant per-lane speed.
- **Test:** `-TrafficTest` now expects `vehicles=21 paths=4/3/7/7 trucks=1 buses=3 busMask=13 ... corridors=76/88cm ... ok=1` and still passes the weave reward check.

## Previous refinement pass (2026-12-27) — ring on the custom sidewalk sky-ramp

- **Found the ramp:** three `SM_Sidewalk_DeadEnd_Apron_24x1_5` slabs on the south sidewalk of the C08/C09 avenue (`y ≈ 2683 cm`): an up-ramp (`DeadEndApron_03_S3`, 10° slope, east foot at `x ≈ -9363`, top at `x ≈ -11763`), a flat top (`DeadEndApron_03_S2`, top surface `z ≈ 425.4 cm`, `x -14111..-11711`), and a down-ramp (`DeadEndApron_03_S5`, top at `x ≈ -14037`, west foot at `x ≈ -16437`).
- **Ring placed:** `Halo_CustomRamp` sits on the flat top centre `(x=-12911.39, y=2683.25, z=575.41 cm)` — 1.50 m above the deck top, same `HALO_RAMP_Z` offset as the construction-deck rings — with pitch 90°, yaw 0° (normal along the ramp travel X axis), scale 3.6, `M_Halo`, tags `Halo` + `HaloRamp` (counts as a ramp loop: 400 base score, trick ramp total). Added to the saved `Lvl_City.umap` and codified in `make_city_map.py` (`build_custom_sidewalk_ramp()`, including the three ramp slabs so a rebuild preserves the ramp).
- **Loops:** 80 street + 14 ramp (13 construction + 1 custom) + 13 air = **107**; the win contract is still **80 rings** (`RingsRequired` clamped to rings present). `run_bike_tests.sh` halo/score/win assertions updated to `halos=107`, `trick=27`, `total=107`.

## Previous refinement pass (2026-12-27) — police rams damage health (chase consequence fix)

- **Bug:** a chasing cruiser's front-grill ram went through `ApplyVehicleImpact(..., bPoliceClip=true)`, whose health block was gated on `!bPoliceClip` — cop clips added BUSTED meter + shove only and `Health` stayed at 100 (with the BUSTED meter no longer drawn after HUD 3.0, a ram looked like it did nothing).
- **Fix:** cop front-grill rams now deal health damage on top of the 0.4 BUSTED fill: `CopRamMinDamage` 10 / `CopRamMaxDamage` 30 (new `Bike|Police` tunables), graded by closing speed with the same `VehicleDamageMinSpeed`/`VehicleDamageMaxSpeed` curve (closing 180→2200 cm/s), one hit per `VehicleHitInvulnSeconds` 0.55 s (grill cooldown 0.85 s > invuln, so every distinct ram hurts). Three clean rams from full health cost 30–~45 HP — enough to hurt, while the BUSTED meter (3 clips) still ends the run first; if health is already low or a hard ram empties the bar, the result is still `BUSTED` (not `Wrecked`).
- **Feedback:** one combined right-feed popup `COP RAM!  -N HP   BUSTED nn%` (falls back to `COP BUMP  BUSTED nn%` when a ram lands inside the shove cooldown/without HP), the existing HP bar / `HP n` numeric drop, health-damage red flash + low-health vignette, impact thud/shake/FOV/dust unchanged. Side/rear scrapes (non-grill) keep their traffic-damage behaviour.
- **Test:** `-PoliceTest` CLIP logs now include `hp=`; `run_bike_tests.sh` asserts HP after clip 1 is below 100 and HP after clip 2 is lower still (full run still ends `GAME OVER busted=100% copGrillHits=3`).

## Same pass — strict head-on collisions are instant game over

- **Rule:** riding head-on into **any** vehicle (traffic or the police cruiser) ends the run immediately with `ESignatureGameOverReason::HeadOn` (its own dispatch-slip overlay: `HEAD-ON COLLISION // INSTANT GAME OVER`), regardless of remaining health or hit invulnerability. Full health is zeroed and the normal impact juice (knockback, shake, FOV kick, red flash) still plays so the hit reads.
- **Narrow scope (no glitches):** `ASignatureBikePawn::IsHeadOnCollision` requires all of: the bike is actually travelling **into** the vehicle's nose (`-dot(bikeVel, carForward) >= HeadOnMinBikeSpeed` 250 cm/s), frontal closing speed (`carSpeed + opposing bike speed`) `>= HeadOnMinClosingSpeed` 900 cm/s, the bike centre is ahead of the vehicle centre (`along > 0`), inside the **front-face width** (`|lateral| <= HalfWidth`), and in front-bumper contact (`along < HalfLength + 26`). Same-direction rear-ends, opposing side swipes, T-bones, low-speed nose bumps and bumper-corner grazes therefore stay ordinary vehicle hits (damage + knockback), never a false game over.
- **Tests:** `-BikeHealthTest` now covers a real head-on car (`HEADON kind=car gameover=1 reason=3`), a head-on into the cop nose (`HEADON kind=cop gameover=1 reason=3 hits=0`, not counted as a grill clip), and five negative probes (`rearEnd`, `sideswipeOpposing`, `tbone`, `lowSpeed`, `cornerGraze`, each `gameover=0 reason=0`). `-PolicePursuitTest`'s scripted U-turn return leg runs one lane over so the ghost does not deliberately ride head-on into the cruiser.

## Same pass — 80-ring contract, Enter pause, dispatch-slip screens

- **Win condition (80 of 107).** `ASignatureBikePawn::RingsRequired = 80` (capped to `HalosTotal`, 0 on ring-less test maps) is the contract target. All 107 ring actors stay in `Lvl_City` — 80 lane, 14 ramp-deck (13 construction + the custom sidewalk sky-ramp), 13 kicker-air (`TrickRingsTotal = 27`) — and **any** 80 count: a rider can clear the 80 lane rings without tricks, or use ramp/air rings to skip lane rings. Collecting the 80th calls `TriggerWin()` (`bWon`), locks riding, makes traffic/police/hazards inert, plays a five-note chime sign-off and logs `RUN COMPLETE rings=80/80`. `R`/`RestartRun` restores all 107 rings and clears score/time. `-BikeWinTest` covers 79 rings (still losable / resettable), the 80th winning, post-win hazards ignored and a fresh reset.
- **Live ring manifest (top right).** The score is now the Black display face with thousands grouping; under it sits `RINGS LEFT n / 80` + a **20 × 4 pip grid** (one square per required ring). Collected pips fill gold (newest flashes), remaining pips are dim outlines, and at 5-or-fewer the count + remaining pips pulse gold. `STREAK` pips moved into the combo row; feed popups say `RING +n`; threshold callouts fire at 10/5/3 remaining and `FINAL RING` at 1. The whole ride HUD scales on `H/900` (min 0.72) so it stays legible at 720p.
- **Enter = pause.** `ASignaturePlayerController` (set in `SignatureGameMode`) keeps ticking while paused: **Enter** opens/closes the pause card (reliable under Web pointer lock where Esc is unreliable); **R** restarts a fresh run from the pause menu. Pausing uses real `SetGamePaused`, so the bike, traffic, police, timers and `RunTime` freeze; music is a UI sound and is held at 35% while paused. Overlay animation uses `UWorld::GetRealTimeSeconds()`. The Web title gate swallows Enter before `SIGNED` and lists `ENTER — Pause`; the ride HUD hint lists `ENTER pause`. `-BikePauseTest` asserts paused state, frozen position/time, resume and unpause.
- **Dispatch-slip screens (`SignatureHUDOverlays.cpp`).** Pause, Win and Game Over share one code-drawn card language drawn from the title card: near-black sRGB-linearised palette, faint grid, gold/red accent rail, registration ticks, perforated manifest stub with barcode, and `F_UIDisplay` (Roboto Black, Roboto BoldCondensed, Droid Sans Mono imported into `Content/SignatureRequired/UI/Fonts`).
  - **Win:** `RUN COMPLETE // COURIER DISPATCH 05` · `SIGNATURE SECURED` · `ALL 80 RINGS CLEARED` · animated looping signature + underline · `SIGNED` stamp · manifest (score, time, rings, trick rings, best combo) · `R RIDE AGAIN` / `ENTER PAUSE MENU`.
  - **Game Over:** `GAME OVER` · `RUN VOID` · cause (`BUSTED BY THE NYPD` / `WRECKED IN TRAFFIC` / `HEAD-ON COLLISION` + detail) · partial gold ring gauge showing rings left · `BUSTED` / `WRECKED` / `HEAD-ON` stamp · manifest with `RINGS SHORT`.
  - **Pause:** `DISPATCH HOLD // RIDE PAUSED` · `PAUSED.` · frozen ring gauge · manifest · `ENTER RESUME` / `R RESTART RUN`, over the dimmed frozen ride HUD.
  - Inputs are live immediately; the signature and stamp animations still finish under them. Visual QA hooks: `-PreviewScreen=win|busted|wrecked|headon|pause` + `-PreviewRings=N` (command line, no gameplay effect when absent).
- **Verified:** editor module + Wasm Shipping compile; `-BikeWinTest`, `-BikePauseTest`, `-BikeHaloTest`, `-BikeScoreTest`, `-BikeHealthTest` green; Shipping Wasm stage screenshots checked in headless Chrome at 1280×720, 1920×1080 and 1024×600 (title gate, riding manifest 63/80, Enter pause/resume, R restart from pause, win, Busted, Head-ON).

## Superseded pass (2026-12-26) — HUD 3.0: everything on the right, centre stays clear

- **Centre HUD removed while riding.** The persistent top-centre block (score, loops/streak, combo, POLICE CHASE line) and its bottom row of **EVADE / BUSTED / ADRENALINE meters** are gone, and the 2.6 s centre `WHEELIE RUSH!` banner was dropped too (the right feed still prints `WHEELIE RUSH! x2 SCORE`, the golden screen-edge glow still pulses while Priority/Wheelie Rush runs, and the game-over modal stays centred).
- **Right column (right-aligned to the margin, above the side panel):** big SCORE (rolls + pulses, gold in Priority), `LOOPS n/106` + STREAK pips, `COMBO xN` + decay/Priority bar, a fixed slot for `PRIORITY x2.0 9.9s   WHEELIE +30% 4.9s` (blank when inactive so the panel never jumps), and a fixed slot for the pursuit status: `POLICE CHASE  12m` (red pulsing), `SPOTTED!  20m  GO!` (amber) or `POLICE CHASE  12m   EVADING` (green) while hidden. EVADE progress is now only read from that EVADING state text; BUSTED shows through `COP BUMP BUSTED nn%` popups and the game over screen; Adrenaline shows through the `ADRENALINE RUSH!` popup/FOV/speed effects.
- **Side panel audit (top-right plate under the column):** removed `PEDAL +xx%` (redundant with the speed bar + cruise tick), idle `SLIP 0` and `x1` chain text (the drift pips/xN/SLIP-PERFECT-CHAIN block now appears only while drifting or inside the chain window), and zero `DRIFT +0` (pending drift bank shows only when points are banked). Kept: `km/h` numeric, three vertical bars (health with HP numeric, drift with perfect band, speed with cruise tick), and HP at the bottom-left.
- **Feed** unchanged in content but now tucked directly under the panel at its new dynamic top (score/priority/pursuit slots reserve their height so the panel does not jitter when lines appear).
- Verified in headless Chrome on the rebuilt Wasm stage: chase screenshots show the centre clear with only the right column/panel, and the `-BikeScoreTest` run shows `COMBO x2.5`, `PRIORITY x2.0 9.4s   WHEELIE +30% 4.4s` in the right column with no centre banner.

## Superseded pass (2026-12-26) — loop boost + Wheelie Rush (escape tools)

Supersedes the loop-streak window and halo boost numbers in the scoring 2.0 section below; scoring, Priority x2, finite loops and the pursuit rules are unchanged.

- **Every ring = +10% speed.** `Tuning.HaloBoostOverspeedFactor` 1.10 now holds for `HaloBoostOverspeedTime` **3.5 s** (was 3.0), on top of the existing 520 cm/s ramped push (deck loops ×1.25, kicker air ×1.45, Priority ×1.35 push, 1.25× window). The held cap is `EffectiveMaxSpeed × 1.10`, so a full-pedal street ring lifts the bike 1675 → 1842 cm/s for 3.5 s; a new ring refreshes the window. Against the pursuit: at pressure 1 the gap opens to ~10 m and holds; at pressure 2–3 the base cruiser is as fast or faster, so single rings are a breather, not an escape.
- **3 rings in a row → Wheelie Rush.** `LoopStreakWindow` 10 s → **6 s** between consecutive rings. Ring spacing in `Lvl_City` is ~72 m along a lane (measured from the 106 halo actors: 80 street halos sit one per outgoing arm; consecutive same-lane rings are ~72 m apart ≈ 3.9 s at boosted speed), so a literal 2–3 s window would almost never trigger; 6 s keeps a three-link chain achievable at pace and drops if you crash, stop or miss the lane. Hitting `LoopStreakGoal` (3) inside that window fires the existing Priority Delivery scoring mode (score x2 for 10 s, combo floor x2.0, golden trail, chimes) **and** the new Wheelie Rush:
  - `WheelieRushDuration` **5 s**, `WheelieRushSpeedFactor` **1.30** fed into `FSignatureBikeState.WheelieFactor` (multiplied into `EffectiveMaxSpeed` alongside Priority ×1.08 and Adrenaline Rush ×1.10), `WheelieRushKick` **+420 cm/s** added to the milestone ring's push so the bike snaps to the new cap, and the halo window is extended to cover the whole rush.
  - Full-pedal stacked cap: 1675 × 1.08 (Priority) × 1.30 (Wheelie) × 1.10 (halo) = **2587 cm/s** for 5 s, above the cruiser's 2300 `MaxChaseSpeed` ceiling. On a straight that opens the follow gap from 6 m to roughly 25 m at pressure 3 / 30 m at pressure 1, enough to break line of sight at a corner or a shortcut and fill EVADE.
  - **Procedural wheelie:** `UpdateVisuals` blends a 16° nose-up (`WheeliePitchDeg`, ±1.2° wobble at 5.2 rad/s) and pivots the whole bike + rider about the rear tyre contact patch (distance taken from `RestWheelR` in `SetupAssets`, fallback 50 cm) instead of spinning around the middle, so the rear wheel stays planted and the front lifts. Blend 9/s in, 4.5/s out; suppressed while airborne, below 250 cm/s, pivoting or on the game-over screen. `BreakStreak` (crash, traffic hit, pothole, R reset) ends the rush.
  - **Feedback:** popup `WHEELIE RUSH!  x2 SCORE` (extend at 6/9… loops: `WHEELIE EXTENDED!`), HUD banner title `WHEELIE RUSH!` / `3 LOOPS IN A ROW   SCORE x2   +30% SPEED   LONG WHEELIE`, HUD row 2 appends `WHEELIE +30% N.Ns` while the rush runs, and the one-time hint now reads `LINK 3 LOOPS IN A ROW = WHEELIE RUSH`.
- **Tests:** automation adds a wheelie case (`EffectiveMaxSpeed` = base × Priority × 1.30 = 2352, kick + halo reaches the 2587 cap, clears the 2300 cruiser cap). `-BikeScoreTest` now logs `WHEELIE active=1 time=5.0 factor=1.30` and, after a 1.5 s hold, `WHEELIE_POSE noseUp=16.4 locZ=-36.1` (rear pivot at −50 → −36.1 cm while the nose lifts 16.4°); `run_bike_tests.sh` asserts both. Rendered check in Chrome (`-BikeScoreTest` in the Wasm stage): banner `WHEELIE RUSH! / 3 LOOPS IN A ROW SCORE x2 +30% SPEED LONG WHEELIE`, HUD `PRIORITY x2.0 9.9s WHEELIE +30% 4.9s`, LOOPS 3/106, 74 km/h, front-view (hold Q) shows the bike pitched up (measured noseUp 17.6° in the rendered run with accel pitch on top).

## Superseded pass (2026-12-26) — pursuit 2.0: trail-following chase, aggressive tailing, siren + light bar

Supersedes the single-cruiser pursuit numbers in the section below (the BUSTED meter, EVADE payout, RUSH, traffic and collision rules are unchanged).

### Why the old chase failed
- **The cruiser was slower than the bike.** Chase top speeds 1450/1500/1560 (rubber band +60 only beyond 55 m) vs. the bike's 1675 cm/s pedal top. It started 28 m back and fell to 45 m+ on a straight, so EVADE filled while the cop was still in view behind the rider.
- **Escaping was automatic.** `bFar = dist > 4500` filled EVADE even when the cruiser was visible on the same road, so every straight sprint ended the chase in ~10 s, followed by a 4 s cooldown and a teleport re-dispatch behind the rider.
- **Navigation broke at turns.** The chaser aimed at a lane look-ahead point (not the rider), U-turns were rejected by `PlanPoliceRoute`, replanning only worked from `FindCurrentStraight` (failed mid-arc), a target that fell behind the car sent it around the whole block, and a car stopped at a finished route was not considered stuck. Corner speed 760–880 bled another 10 m per junction.

### What it does now
- **Primary mode: follows the rider's breadcrumb trail.** While SPOTTED/CHASE, the rider's drivable ground line is sampled every 160 cm (`kPoliceTrailSampleDist`, kept 16 s). A crumb is only recorded when the 5.4×2.0 m cruiser footprint fits (`ValidateCarPose`, ignoring the rider capsule) and the point is on asphalt — within 2.9 m of the lane network or 2 m inside a 24 m intersection tile — so park paths, ramps/decks, and curb-side cuts break the trail instead of dragging the car into geometry. A monotonic `TrailCursor` prevents a U-turn (where the return leg overlaps the outbound leg) from flipping the target back up the old leg. `DriveTrailPursuit` is a pure-pursuit kinematic car: look-ahead `clamp(280 + speed×0.34, 420, 900)` cm, car-like yaw-rate limit `min(2.2 rad/s, speed / (200 + max(0, speed−400)×0.8))` (tight enough for a 12 m-wide road U-turn, calmer at speed), and a corner-approach speed profile (`v² = v_corner² + 2·900·d`) that starts braking as soon as the trail bends. Sharp heading errors brake hard (1700/1200 cm/s²) and slow to a pivot speed so a reversed rider is met with a U-turn, not an overshoot. If the footprint check rejects a step, the car bleeds speed; blocked for 0.35 s → reverse straight out at 360 cm/s for 0.7 s, then hold a graph route for 1.5 s.
- **Aggressive tailing + lunge.** At speed the chaser holds `FollowGap` 620 cm with a braking-distance closing envelope (`rider speed + sqrt(2·520·(gap − rest gap))`, capped by top speed). Every `SurgeCooldown` 2.8 s, when aligned behind the rider between 5.2 and 24 m, it lunges for `SurgeDuration` 1.1 s toward `SurgeGap` 340 cm (temporary +260 cm/s cap) then eases back out to 620 cm. 340 cm centre distance is ~44 cm bumper gap — inside the CLOSE CALL band (≤ 365 cm along) but still outside the 296 cm grill-contact box, so clips only happen when the rider brakes or turns into the car. After a counted clip `RecoverTimer` 0.62 s hard-brakes as before. **Bust press:** a rider who sits nearly still (< 160 cm/s) within 12 m of the chasing cruiser for `kPoliceBustPressStillTime` 4 s is pressed — the car closes to contact and bumps (grill clip / BUSTED meter) instead of waiting behind them.
- **Speed that can actually keep up.** Pressure top speeds `ChaseTopSpeed1/2/3 = 1800/1880/1960` (at 0/10/20 s), corner limits 1000/1100/1200, catch-up bonus up to `RubberBandExtraSpeed` 400 ramping from `RubberBandGap` 900 to 1900 cm (hard cap `MaxChaseSpeed` 2300, above the 1842 cm/s Adrenaline Rush bike), chase accel 1200 cm/s². The 0.6 s SPOTTED beat closes at full chase pace instead of 82% top speed, and the intro hero camera only holds the cruiser while the rider is still stationary — the first pedal stroke releases the chase immediately instead of freezing the cop through the 0.75 s camera blend. Browser check: HUD gap 24 m at +2 s → 7 m at +4 s → 6 m at the look-back (was 39 m → 27 m → 13 m before the launch fix). On a straight the gap settles at the follow gap; corners, shortcuts and jinks are the rider's tools.
- **Lane-graph fallback** (rider off drivable road / trail broken): routes to the newest trail segment entry using the rider's travel direction (so it picks the right-hand lane the chaser can approach, not the opposite lane), or to the off-road lane look-ahead point via `ComputeBikeLaneTarget`; `BuildPoliceRoute` now merges back onto the lane line first when starting off-lane, falls back to "roll to the end of the current edge" when a mid-turn plan is rejected, and the replan loop never leaves the car parked at a route end. When the rider returns to drivable road, the trail is picked up again automatically. `FindNewestTrailEntry` and the target hysteresis (0.22 s) remain.
- **Escape needs real separation.** EVADE fills only when hidden (no LOS) beyond `EvadeHiddenDist` 20 m — or beyond `EvadeFarDist` 85 m (×1.4 fill) — for 2.4 s (`EvadeFillTime`, ×1.35 off-road), with the 1.5 s launch grace; drains in 1.25 s when seen. A visible cop behind you on the same road no longer cancels the chase. `LOST THEM!` payout, 4 s cooldown and single-cruiser re-dispatch are unchanged; dispatch now re-enters at the rider's rolling speed (`DispatchUnit`) so the next chase starts at pace.
- **Siren + roof light bar.** New generated loop `SW_Siren.wav` (1.2 s two-tone wail 760↔980 Hz, mean 870 Hz = exact 1044 cycles, phase-continuous loop; `make_bike_audio.py` → `import_audio_assets.py`, `Bike/FX/Audio/SW_Siren`). `ASignatureBikePawn::UpdateAudio` now uses that sample as a one-shot **chase-start cue only**: on the rising edge of `bCopChaseActive` it plays the wail at peak `SirenVolume` 0.306 (a further 15% below the 0.36 pass and ~27% under the first pass's 0.42), holds 1.4 s (`SirenHoldSeconds`), then smooth-fades to silence over 2.2 s (`SirenFadeSeconds`) and stops (~3.6 s total). No SPOTTED wail, no distance-swelled loop, no background siren through the chase; it restarts only when a new chase is initiated, and R/restart or a finished run cancels any remaining fade. `ASignatureTraffic::AddPolice` adds two roof point lights (red −36 cm / blue +36 cm, 158 cm up, 9 m radius, candelas 380–1445 sinusoidal pulse) and `UpdatePoliceLightBar` alternates them at 2.5 Hz (only one visible at a time) during Ready/Chase; PreGame/intro/game-over stay dark. The first pass at 1500–4100 cd / 10.5 m washed the whole road and rider out; 450–1700 cd was still a touch bright at follow distance, so the final values sit 15% under that (same 15% cut as the siren).
- **Tests:** `-PoliceTest` now settles at `CLEAN clips=0 along=620 lateral=-0 gap=620` and still passes EVADE, RUSH, redispatch, draining BUSTED and graph validation. New `-PolicePursuitTest` (`run_bike_tests.sh`): a ghost rider runs a scripted 9-leg street route at 1150–1675 cm/s — straight, two 90° corners, an instant U-turn reversal, a corner, a curb/sidewalk cut (trail break → graph fallback), rejoin, chase — then hides inside a block for EVADE + redispatch. Asserts: chase live on every leg, no stall ≥ 0.3 s, gapMax ≤ 42 m on straights/corners/rejoin, sidewalk_in end gap ≤ 42 m, U-turn recovery gapEnd ≤ 34 m, sidewalk leg `mode=0` → rejoin `mode=1`, escape + redispatch within 16 s. Measured (final tuning): straight gap 29.5→23.4 m (max 32.3 m), corners 27.4 m max, U-turn recovered to 28.5 m, post-U-turn corner closes to 26.3 m, sidewalk cut 16.2 m, rejoin 5.6 m, chase_again 3.7–5.6 m; final `DONE escaped=1 redispatch=1 chase=1 gameover=0`. Browser smoke (Wasm, Chrome): gate ready 4.2 s, `SPOTTED dist=2820`, `chase STARTED dist=2837`, HUD `POLICE CHASE` 24 m → 7 m → 6 m while holding W, `CLOSE CALL gap=66` as the lunge lands, red/blue roof lights alternate, siren loop loaded (`sirenAudio=1 siren=1`).

## Superseded pass (2026-12-26) — single-cruiser pursuit: clean follow, EVADE, RUSH, draining BUSTED

- **One cruiser only.** `SignatureTraffic` now holds a single `FPoliceUnit` (`Unit`); the second patrol unit, its district beat, interceptor and relay-handoff paths are gone. After an escape the same cruiser is re-dispatched.
- **The ram loop is gone.** The old follow governor settled 185 cm behind the rider — inside the 160–296 cm front-grill clip band (half car 270 + bike radius 26) — so every chase was guaranteed to bump three times. The chaser now follows at `FollowGap` 380 cm with a braking-distance closing limit (`FollowBrakeDecel 520`: cap = rider speed + sqrt(2·a·gap)), full-brake margin inside 440 cm, and `DriveUnit`'s 900 cm/s² brake. `RecoverTimer` (0.62 s hard brake) remains only after an actual counted clip.
- **Single collision authority.** Runtime vehicle/police mesh components are `NoCollision`; only the existing oriented-box checks (`OnTrafficHit` / `OnCopGrillClip`) shove the bike. The bike capsule no longer sweeps against moving traffic meshes, so mesh blocking cannot fight the box knockback/teleport. (Parked map cars remain solid static geometry.)
- **Stable chase target.** Replaces the reverse-only anti-flip latch with general edge hysteresis (`kPoliceTargetSwitchHold` 0.22 s): a new lane target edge must persist before committing. Look-ahead is time-based (`clamp(speed × 0.8, 350, 1100)` cm). Off-road (`> 450 cm` from the lane) no longer parks at the curb: the cop aims at the road point ~20 m ahead along the rider's heading (next junction), while still tracking for escape.
- **Spotted from any angle.** A patrolling cruiser adds to `SightTime` whenever the rider is within `SpotRange` 35 m with line of sight (any heading, any lane/intersection), holding 0.15 s then `SPOTTED!` + 0.6 s warning beat (`Ready` closes on the same planner/governor) → `POLICE CHASE!`. Pressure ramps with chase time (1/2/3 at 0/10/20 s): top speed 1450/1500/1560, corner speed 760/820/880, +60 rubber-band top speed beyond 55 m (`RubberBandGap`) — still under the bike's 1675 sprint. All key values are `EditAnywhere` `Police|Tuning` properties on the actor.
- **Visible escape (EVADE 0..1).** Fills in 2.0 s when hidden (no LOS) beyond 18 m or beyond 45 m even in view (×1.35 while off-road), with a 1.5 s launch grace; drains in 1.25 s when the cruiser sees you close. Full bar → `LOST THEM!`, payout `500 × pressure` banked through `AwardPoints` (combo/Priority/RUSH apply), then a 4 s cooldown. Re-dispatch places the cruiser ~33 m behind on the rider's lane graph (across the junction if needed) and radio-locks `SPOTTED!` → next chase. R reset rewinds the cruiser to its 28 m spawn mark.
- **Draining BUSTED meter 0..1 (replaces `MaxCopGrillHits` / hard 3 clips).** Each front-grill clip adds 0.4; overlapping the chasing cruiser box adds 0.45/s; after 1.0 s clear it drains at 0.2/s. Filling to 1.0 = `GAME OVER` (`Busted`, overlay subtitle `BUSTED METER FILLED`). Three quick clips still end a run from empty; a single scrape while baiting recovers. HUD row shows `POLICE CHASE  Nm` (or `SPOTTED!  Nm  GO!`) + EVADE / BUSTED / ADRENALINE bars (`RUSH 4.2s` countdown while rushing).
- **Adrenaline / RUSH.** Fills while chased from proximity (2/s at 30 m → 10/s inside 5 m), +3/s while off the road, +15 for `CLOSE CALL` (chaser nose outside the contact box, ≤ 365 cm along / < 130 cm lateral, 3 s cooldown) and +20 on escape; decays 4/s with no chase. At full: 6 s `ADRENALINE RUSH` — speed ceiling ×1.10 (`SignatureBikeState.AdrenalineRushFactor` feeds `EffectiveMaxSpeed`), all score ×2, reset to 0 on expiry.
- **Deferred to a later pass:** generated siren loop/yelp, roof light bar, music switch/camera kick (core mechanics + HUD only this pass).
- **Tests:** `-PoliceTest` rewritten for the single cruiser and verified: `SPOTTED unit=1` → chase → `CLEAN clips=0 along=323 lateral=-200 gap=380` (parked-bike follow outside the clip band) → `RUSH active=1 factor=1.10 mult=2.00` → `ESCAPED` payout 1000 → `REDISPATCH after=4.6s` → `CLIP hits=1 busted=49%` → `DRAIN 49%→13%` → `CLIP hits=2 62%` → `GAME OVER busted=100% copGrillHits=3` → `NAV blockedEdges=0 blockedTurns=0`. Full `run_bike_tests.sh` green.

## Wrap-up (2026-12-26) — Arizona cans removed, final map state

- **Arizona cans removed from `Lvl_City`:** all 35 `Pickup_ArizonaCan_*` actors (tag `ArizonaCan`) were deleted from
  the map and saved; `make_city_map.py` no longer spawns can pickups (36 potholes, 104 cones, 106 loops remain;
  props/asset files stay on disk). HUD top-centre row is now `LOOPS x/106` + streak pips, and the game-over card
  shows `LOOPS x/106  BEST COMBO xN`. Can scoring code stays dormant in the pawn; `-BikePropTest` now validates the
  cone loose-prop strike only and exits cleanly when no cans are present.

## Latest refinement pass (2026-12-26) — health, vehicle consequences & knockback

- **Health (`ASignatureBikePawn`, `Bike|Health`):** `Health` / `MaxHealth` start at 100 per run (restored only by a
  fresh run after Game Over; R-unstick keeps the damaged health so it cannot be used to heal). Hitting **0 health**
  triggers the new **GAME OVER — WRECKED IN TRAFFIC / HEALTH DEPLETED** overlay (`bGameOver`, `GameOverReason =
  Wrecked`); the police 3-front-grill rule is unchanged (`GameOverReason = Busted`, cop grill clips do not drain
  health). `ResetRunState()` restores health/loops/score/meta; `ResetRide()` (R) during a run keeps health and
  collected loops, ends combo/streak/Priority, and cancels the stun.
- **Vehicle collision damage:** `OnTrafficHit` now takes the vehicle box (`CarPos2D`, half width/length) and a
  `MassScale` (car 1.0, taxi 1.05, van 1.2, truck 1.45, bus 1.65, police side scrape 1.15). `ApplyVehicleImpact`
  finds the nearest contact face of the oriented vehicle box, computes the closing speed along that normal, and
  deals `lerp(VehicleMinDamage 6, VehicleMaxDamage 45, clamp((closing - 180)/(2200-180))) x mass`. Head-on wrong-lane
  hits are naturally high closing speed (bike + car): e.g. bike 43 km/h vs car 32 km/h ≈ 43 HP, truck ≈ 62, bus ≈ 71;
  slow side scrapes do minimum 6 x mass. `VehicleHitInvulnSeconds` 0.55 avoids frame-by-frame drain alongside the
  0.9 s shove cooldown. Crossing below `LowHealthFraction` 0.30 fires one `LOW HEALTH!` popup.
- **Knockback instead of getting swallowed:** impact teleports the bike just outside the vehicle footprint
  (penetration + 8 cm along the contact normal), reflects its velocity relative to the moving vehicle
  (`VehicleKnockbackRestitution` 0.5 + tangent scrub 0.42 + lateral scatter + minimum separating shove
  `230 + 420*ImpactT (+180 head-on)` cm/s, capped at `VehicleKnockbackMaxSpeed` 1550), adds an upward pop
  (`VehicleKnockbackUpMin/Max` 180/360, x1.15 head-on), stuns input for `VehicleStunSeconds` 0.34 s, and breaks
  drift/combo/loop streak/Priority. `FSignatureBikeState` recoil bypasses the normal reverse-speed clamp via
  `KnockbackMaxReverseSpeed` 1800 (only while sliding/airborne; holding brake still caps normal reverse at 520) so a
  head-on really throws the bike backward, then it coasts back into the normal reverse cap. Also plays graded
  thud/skid chirp/whoosh, shake, FOV punch, speed-line flash, dust burst and music duck, and logs
  `[BikeTraffic] HEADON/HIT/COP damage=... health=... closing=... knock=...`.
- **HUD:** top-right panel widened 156 → 184 px and now has **three vertical bars**: health (green → gold → pulsing
  red under 30%, quarter tick marks, white-red flash on damage), drift (yellow) and speed (white). `HP n` numeric
  sits above `DRIFT`; damage also pulses a red screen-edge vignette (strong on hit, soft pulsing while low), and
  popups read `HEAD-ON!  -43 HP` / `HIT!  -6 HP`. Game-over overlay text comes from `GameOverReason`.
- **Traffic glue:** `FTrafficCar::MassScale` set per vehicle in `SignatureTraffic::AddVehicle`; all contact calls
  pass the car/police centre + box dims (police uses `kPoliceHalfWidth/kPoliceHalfLength`). Headless bike feature
  tests (`BikeHaloTest`, `BikeScoreTest`, `BikeHealthTest`, `BikePropTest`, `BikeCurbTest`, `BikeRampTest`,
  `BikeAirTest`, `BikeLookBackTest`) skip the 11 roaming cars and the two police units so random traffic cannot
  derail scripted checks; `PoliceTest` keeps full traffic + police.
- **Tests:** automation adds a vehicle-recoil case (bike can be pushed backward past `ReverseSpeed`, then coasts
  back inside it). `run_bike_tests.sh` adds `-BikeHealthTest` on `Lvl_City`: simulated head-on car hit (damage 43,
  health 57, `knockedAlong=1543`, `pushOut=44`, `airborne=1 stun=1`, duplicate call blocked by invuln), then a bus
  head-on wipes the bar → `WRECKED health=0 gameover=1 reason=2`. All tests green (2026-12-26).

## Latest refinement pass (2026-12-26) — scoring 2.0, finite loops, ramp loops, Priority Delivery

Read this first; it supersedes the older scoring/halo numbers further down.

### What changed and why

- **One transparent multiplier.** Every scoring action banks `base points x COMBO x (Priority x2 if live)`.
  `COMBO` is a single shared meter (x1.0 start, +0.5 per step, cap x5.0, 6 s window). Scoring actions add steps:
  loop +1 (+2 for ramp/air loops), clean drift exit +1 (+1 chain, +1 PERFECT), can strike +1,
  air landing +1 (+1 ramp launch). A crash, pothole, traffic hit, cop clip or R reset drops combo + loop streak
  and ends Priority; the combo timer freezes while Priority runs. HUD shows the live multiplier, its decay bar,
  and pending drift points already multiplied (what you will actually bank).
- **Base values:** street loop 250, ramp deck loop 400, kicker air loop 500 (`LoopStreetScore/RampScore/AirScore`);
  drift through a loop x1.5 base (`LoopDriftBonus`), PERFECT drift through x2.0 (`LoopPerfectBonus`);
  drift raw 7.5/s x slip x speed + `PerfectDriftBonus` 200; hop 50 + 80/s air time; **ramp/kicker launch air**
  adds `RampAirBonus` 150 (launch slope speed >= `RampAirMinSlopeSpeed` 80 cm/s; the deck drop is normal HOP,
  riding off a ramp lip / kicker with slope speed is RAMP AIR); can strike unchanged base 250 x centrality.
  Air now scores on any scored landing, including dropping off the construction deck (previously only double-tap hops).
- **Loops are finite per run.** The 12 s halo respawn is gone: a collected ring stays hidden until a NEW RUN
  (R after Game Over). R during a run = teleport/unstick only; it keeps Score, collected loops and cans
  (no farming) but breaks combo/streak/Priority. Game Over -> R restarts a clean run (score, loops, cans, hops,
  best combo reset; every ring restored). HUD shows `LOOPS collected/total`.
- **106 loops in `Lvl_City`:** 80 lane-exit street loops (unchanged lane placement) + **13 construction-deck ramp loops**
  (`Halo_Ramp01..13`, tag `HaloRamp`; ring centre 1.50 m above the deck top at world z 2.55 m, normal along the
  shelf travel direction) + **13 kicker air loops** (`Halo_Air01..13`, tag `HaloAir`; world z 1.70 m, 1.9 m past the
  kicker lip on the opposite sidewalk). `TryCrossHalo` now takes a vertical half-height so elevated rings only
  collect at their own height; air loops additionally require the bike to be airborne (`bInAir`).
  `make_city_map.py` spawns them inside `build_construction_zones()`; the existing `Lvl_City` was patched in place
  with the same formula (13 ramp + 13 air actors added, saved).
- **Reward mechanism — Priority Delivery.** Collect **3 loops in a row** within `LoopStreakWindow` 10 s:
  - `PriorityTimeLeft` = 10 s (`PriorityDuration`), **x2 score** on every action (`PriorityScoreMult`),
    combo floor x2.0 (`PriorityComboFloor`), combo timer frozen; speed ceiling +8% (`PrioritySpeedFactor`
    in `FSignatureBikeTuning`/`FSignatureBikeState.bPriorityActive`); loop boosts x1.35 (`PriorityBoostScale`);
    ramp/air loop boost scales 1.25 / 1.45 in normal play (`LoopRampBoostScale` / `LoopAirBoostScale`).
  - Every loop collected while Priority is live extends it by +2.5 s (`PriorityLoopExtend`, cap 20 s);
    every 3-loop milestone during Priority adds +5 s (`PriorityMilestoneExtend`) and re-fires the banner.
  - Feedback: 2.6 s centre banner `PRIORITY DELIVERY!` (`SCORE x2  +8% SPEED  LOOP BOOSTS`), pulsing gold
    screen-edge glow + HUD countdown bar (`PRIORITY x2  8.4s`), FOV +1.8 + pop 3.8, subtle constant speed lines,
    golden tyre-dust trail, 18-puff gold burst, A-flat major chime arpeggio (`QueueChime` scheduled one-shots),
    music duck + +5% music drive, wider/louder loop chime pitch that rises with the streak.
  - Streak pips (`STREAK ●●○`) sit beside `LOOPS x/106` and `CANS n`; drop on crash/pothole/traffic/cop/R.
    One-time feed hint after the intro: `LINK 3 LOOPS = PRIORITY DELIVERY`. Game-over card adds
    `LOOPS x/106  CANS n  BEST COMBO xN`.
- **Tests:** `run_bike_tests.sh` adds `-BikeScoreTest` on `Lvl_City`: collects 3 street loops -> verifies
  `PRIORITY active=1`, a ramp deck loop, an airborne kicker loop, and that re-crossing the first collected ring
  stays hidden and does not re-score (`FINITE before=5 after=5 hidden=1`). Halo test updated to 106 loops and
  base score 250. Automation test adds vertical ring-crossing and Priority speed-ceiling cases.
  All tests green (2026-12-26): `halos=106`, `STREET n=3 priority=1`, `RAMP ... priority=1`, `AIR ... priority=1`.

## Latest refinement pass (2026-12-25)

Read this first; it supersedes older tuning numbers further down.

### Police pursuit v2: road-graph chase, one chaser + district patrol (2026-12-26)

- **No more breadcrumb rail.** The old pursuit followed `TrailPoints`, so cutting a corner, hopping a curb or taking a ramp led the car into geometry; `PoliceFitSweep` then froze it and both units piled up. Replaced with a directed right-hand lane graph built from the same quincunx/ring/connector topology as `make_city_map.py`: 28 nodes, 80 directed lane edges, curved 90-degree turns (radius 600 cm, lane offset 200 cm) and no U-turns. `ValidatePoliceGraph` samples every straight lane and every lane-to-lane turn with the car's actual 2.0 x 5.4 m OBB against `ECC_WorldStatic` at BeginPlay (5240 overlap samples, `blockedEdges=0 blockedTurns=0` on `Lvl_City`).
- **Chase AI (`BuildPoliceRoute` / `PlanPoliceRoute`)** uses Dijkstra over lane-edge states to a moving road target near the rider (projected to lane + 4.5 m look-ahead), replanning from any straight pose every 0.18 s. Cops slow to 760 cm/s for 90-degree intersections via lookahead curvature and never leave the lane: if the rider takes a ramp/sidewalk/park shortcut the chaser tracks the nearest lane point and holds at the curb, then breaks away via normal LOS/distance. Any footprint rejection stops, replans and (after 0.75 s) resolves as `LOST THEM!` rather than freezing in chase state.
- **Tuning:** chase top speed 1450 (was 1550), accel 520, corner 760, patrol 520. The rider's 1250 cruise is slowly reeled in; a full 1675 sprint plus clean corners opens a gap. Far-away break-away is 60 m for 1.25 s (hidden escape stays 16 m + no LOS); there is a 2.4 s launch grace so a chase cannot end the instant it starts. Three front-grill clips still end the run; `RecoverTimer` still brakes the chaser 0.62 s after each counted clip.
- **One chaser, two districts.** `ActivePoliceIndex` is the only chaser. Unit A starts on the southbound centre-loop lane 28 m behind the spawn, facing the same way; Unit B patrols the north-west loop 125 m away. The other unit keeps patrolling and never joins an active chase. A sighting (LOS within 30 m, rider ahead, not oncoming, on a straight lane) fires `SpotPoliceUnit`: popup + `SPOTTED!` HUD strip while Unit surges ahead for 0.55 s, then `StartChase` ("POLICE CHASE!"). No stopping, no in-place U-turn/spin. After `LOST THEM!` the 5 s cooldown runs and whichever patrol unit spots the rider next takes the next chase (e.g. Unit B when the rider enters its district); `-PoliceTest` exercises this relay.
- **Rear-view readable:** the chaser stays in the lane directly behind the rider, so the existing Q look-back camera shows it closing; HUD shows `SPOTTED!  16m  GO!` then `POLICE CHASE  12m  GRILL 0/3`.
- **Test update:** `-PoliceTest` now expects a natural sighting (`SPOTTED chaser=0`), a single-unit chase, a forced break-away, hand-off to the other unit, 3 clips/game over and zero blocked lane samples. `run_bike_tests.sh` checks those markers.

### Ramp air physics, loose cones/cans, Q look back (2026-12-25)

- **Real vertical physics (`SignatureBikePawn::MoveAirborne` / `MoveGrounded` / `UpdateGroundedSupport`)**:
  replaced the relative hop-offset arc with world-space gravity and a 3D capsule sweep. Ground-follow only snaps
  to continuous ramps/slopes within `GroundFollowDrop` (36 cm); a larger drop (deck edge, kicker lip) enters
  true airborne state, applies `Tuning.HopGravity` (1650 cm/s²), and lands on the first walkable surface the
  capsule hits. Hop adds world-up `HopSpeed` plus ramp slope momentum (`RampJumpMomentumScale` 0.75, capped by
  `RampLaunchMaxUpSpeed` 560). Landing shake/dust, tyre thump, hop score and air steering are unchanged;
  camera vertical follow now tracks the real actor Z. `-BikeAirTest` (`-game` on `Lvl_City`) rides off the Zone1
  deck without hopping (`DROP air=1 landed=1 drop=105`) and hops on the ramp (`HOP rise=87 air=1 landed=1`).
- **Loose-prop motor (`FSignatureLoosePropRuntime`)**: cans and a new low-poly citykit road cone
  (`SM_Kit_Cone_Construction`, 34 cm base × 62 cm, 168 tris, existing kit paint materials) share one lightweight
  simulation: swept wall bounce, gravity, floor contact with cube-projected support, 3D tumble quaternion,
  bounce/friction, upright rest for cans, side-lying rest for cones, sleep, and home reset after
  `CanRespawnSeconds` / `ConeRespawnSeconds` (10 s). `Lvl_City` now has 104 cones: 8-cone parking-lane clusters
  at all 13 construction zones, tagged `TrafficCone` (collision disabled, custom hit handling).
- **Skid strikes + chain reaction**: the rear-tyre segment sweep catches both types while `State.bSkidding`.
  Power = centrality × slip × speed; launch + spin scale with power. Cans keep the existing score/popup and now
  default to `CanMaxLaunchSpeed 1750` / `CanMaxLaunchUp 620`; cones use `ConeMaxLaunchSpeed 1950` /
  `ConeMaxLaunchUp 700` and no score. Non-skid rolling contact only nudges. `ResolveLoosePropPairs` transfers
  `PropChainTransfer` (0.58) of closing speed to resting neighbours so a cluster scatters. `-BikePropTest`
  logs cone cluster strikes (6 launched/resting, max speed ~940 cm/s on a light hit) and a scored can launch
  (`+165`, ~780 cm/s, settles at home height after respawn).
- **Hold Q look back**: `bLookBackHeld` (raw `EKeys::Q`) drives `LookBackBlend` 0..1; the chase boom orbits
  around the rider to a slightly raised, shoulder-offset front position and aims `LookBackAimDistance` (190 cm)
  past the rider down the road behind, keeping spring-arm collision and FOV (+5°). Release returns to the
  normal chase pose. Tunables live under `Bike|Camera|LookBack`. HUD hint now reads
  `SHIFT / X / MMB skid   Q look back   R reset   M radio`. `-BikeLookBackTest` verifies camera forward dot
  `-1.00` while held and `+1.00` after release. Tests run in `run_bike_tests.sh` after the ramp test.

### Lane-aligned halo rings (2026-12-25)

- **80 rings, one per open intersection arm exit**: replaced the 16 random corner-diagonal halos with a
  deterministic lane-grid layout in `make_city_map.py`. Each of the 104 straight tiles checks whether its
  local +Y or -Y end lands on an intersection centre (`ALL_INTERSECTIONS`); mid-block seams are skipped.
  The 80 arm ends each get one ring **2.4 m inside the straight from the intersection edge** (14.4 m from
  intersection centre), so it sits just past the crosswalk in the outgoing lane.
- **Proper-side car lane, aligned with traffic**: outgoing local -Y traffic (`end +1`, right-hand side is
  local -X) gets the ring centred in `car1` at local x **-1.4 m**; outgoing local +Y traffic (`end -1`)
  gets `car2` at local x **+1.8 m**. Split is 40/40. Ring plane normal is the lane travel direction
  (`rot2(0, -end_sign, yaw)`), so a rider turning right into the street and staying in that lane — or
  continuing straight through in-lane — crosses the plane inside the 1.58 m trigger radius without leaving
  the carriageway. Rings no longer sit diagonally in corners or out of lane.
- **Still one shared boost**: `TryCrossHalo` and the +10% `HaloBoostTime 3.0 s` / `HaloBoostSpeed 520`
  stay unchanged; drifting through a ring still adds the PERFECT/chain bonus, a plain in-lane pass gets
  base `HaloScore 300` + the boost. 80 rings respawn after `HaloRespawnSeconds 12`.
- **Test**: `-BikeHaloTest` on `Lvl_City` places the bike centred in the southbound lane 6 m before the
  `L1W0` exit ring at `(3420,-5040)`, holds throttle, and asserts `halos=80`, `hit=1 boost=1`, and
  score gain ≥ 300 (`run_bike_tests.sh`). Placement is generated from the road-kit lane table, so adding
  outer-lane / bike-lane / mid-block rings later is just another pass in the same `build_gameplay()` block.

### Police pursuit, 3 front-grill clips = game over (2026-12-25)

- **Two trail-following pursuers (`SignatureTraffic::AddPolice` / `UpdatePolice`)**: instead of looping the
  fixed grand tour, police cars follow the rider's actual breadcrumb trail (`TrailPoints` / `TrailDist`,
  sampled every 25 cm, seeded with **140 m** of CCW lane behind the spawn). The lead unit starts **55 m**
  behind (trail distance) and the backup **85 m** behind; the initial chase is dispatched **2.0 s** after the
  intro/reset clears (`bInitialDispatchPending`), so the rider gets moving before the sirens. Units accelerate
  620 cm/s² to `kPoliceChaseMaxSpeed 1550`, follow every corner the rider took, keep 4.8 m headway from each
  other, and close to the front-bumper band (`kPoliceContactLead 268`) instead of the old 6.2 m camera hold.
  After a counted hit the ramming unit brakes for 0.62 s (`RecoverTimer`).
- **Tight areas block police cars**: every trail advance is preceded by `PoliceFitSweep` — a
  **1.9 m wide / 1.9 m tall capsule** (r 95, z feet 35 cm off the tarmac) swept against world static geometry.
  Construction ramps/decks, barriers, narrow sidewalk gaps and cut corners the bike can thread stop the cop at
  that trail point; the unit holds at the entrance while the rider gains distance / breaks line of sight.
  Regular lanes and intersection turns pass cleanly. If **both** pursuers are pinned by a ramp/tight gap and
  the rider is 10 m clear, that also counts as a break-away. `-PoliceTest` asserts `FIT roadClear=1
  rampClear=0` against a real Zone1 ramp hull.
- **Break away**: `bChaseActive` ends after `kPoliceEscapeHold 1.25 s` of any: (a) no line of sight to any
  unit while the nearest unit is > 16 m away, (b) the nearest unit is > 52 m away even in view, or (c) every
  unit is car-fit-blocked in a ramp/tight gap and the rider is > 10 m ahead. Popup
  `LOST THEM!`; units drop to patrol 560 cm/s, **freeze the breadcrumb ceiling at the escape point**
  (`bPatrolFrozen` / `PatrolFreezeEnd`) so they stop chasing new turns, and re-acquire only with sight inside
  30 m after a 5 s cooldown. The old slow-speed auto-BUSTED timer is gone.
- **Front-grill strikes only**: the 3-strike counter increments when the bike overlaps the front 110 cm of a
  cop car (`Along >= kPoliceHalfLength - kPoliceGrillDepth`), plus a bumper-range facing fallback for tight
  breadcrumb bends. One continuous overlap counts once (`bGrillTouching` latch), with a 0.85 s per-unit
  cooldown; side/rear scrapes still shove via `OnTrafficHit` but do not count. Each counted clip shoves the
  bike, ducks music, and shows `COP GRILL 1/3`, `2/3`; the third calls `ASignatureBikePawn::OnCopGrillClip`
  -> `bGameOver`, freezes throttle/steer/skid while braking to a stop, and the HUD draws the full-screen
  GAME OVER / BUSTED BY THE NYPD / 3 FRONT-GRILL CLIPS / FINAL SCORE / PRESS R TO RIDE AGAIN overlay.
- **HUD pursuit strip**: below the top-centre counters while chased or carrying hits: `POLICE CHASE   12m
  GRILL 1/3` in pulsing red with 3 filled/empty strike pips; once clear it collapses to `GRILL 1/3`.
- **R reset**: `ResetRide` clears `CopGrillHits`, `bGameOver`, `RideSerial++`; traffic notices the serial
  change, rewinds the trail and units 55 m / 85 m behind the spawn, clears contact latches and re-arms the
  initial 2.0 s dispatch delay. `-PoliceTest` (Lvl_City) verifies natural chase start (`units=2`), trail
  break-away (`ESCAPE`), car-fit pass/block, then three scripted real front-bumper overlaps ->
  `CLIP hits=3/3 gameover=1` -> `GAME OVER copGrillHits=3/3`. Camera spring-arm also ignores traffic actors
  so a close tailgating cop cannot pull the chase boom into the rider.

### Audio & music (2026-12-25)

- **Five-track radio with four-minute rotation (`ASignatureGameMode`, C++)**: CC BY 4.0 tracks "The Chase"
  (Hotham), Kygo-style tropical house "Tropical Dream" and "Sunny Holidays" (Surf House Productions),
  "Happy Trails" (Purrple Cat) and "runner2088.mp3" (wekont). `Lvl_City` opens on runner2088 for 14 s at gate
  release, then crossfades to The Chase; `Lvl_FeelTest`/park open on Happy Trails. Every current track gets a
  slot of up to 240 s, then auto-crossfades (~1.8 s) to the next station drawn from a per-session shuffle
  bag of The Chase / Tropical Dream / Sunny Holidays / Happy Trails (never the same song twice in a row; each
  plays once before the bag refills in a new random order; runner2088 is launch/manual-only). Songs shorter
  than the slot start their handover ~2 s before their natural ending, so they never restart and get cut
  mid-loop. **M** cycles all five stations in fixed order, cancels the pending launch handoff and resets the
  slot timer. `-MusicRotationSeconds=N` overrides the slot cap and `-MusicSeed=N` fixes the shuffle order
  for smoke tests.
  All five tracks preload at StartPlay with loudness trims
  (0.86 / 0.57 / 0.56 / 0.93 / 1.00 under a 0.40 master), lift with speed/halo/priority, and duck briefly
  under hard hits/halos via `DuckMusic()`. `-NoMusic` disables the director.
- **Courier Pod (pause-menu iPod easter egg)**: pressing Enter/Return pauses and shows a mini player in the
  dispatch slip with the current track title/artist, elapsed/remaining time, progress bar, playback-mode
  chips (`SHUFFLE` default, `REPEAT ALL`, `REPEAT ONE`) and a click-wheel graphic. While paused, **N** /
  **Right Arrow** = next song (shuffle-bag draw in Shuffle, sequential otherwise) and **S** cycles the mode;
  Repeat All walks The Chase -> Tropical Dream -> Sunny Holidays -> Happy Trails, Repeat One loops the
  current song until skipped. Pod actions cancel the launch hand-off, keep the current track on mode
  changes and switch immediately at the 0.35 pause mix; normal rotation resumes on unpause.
- **Web audio unlock**: the title-card `sign()` now resumes `Module.ueAudioContext` inside the click/key
  gesture itself, since the gate stops keydown propagation.
- **SFX pass**: regenerated the 5 existing samples and added `SW_CanClank`, `SW_TireThump`,
  `SW_ImpactThud`, `SW_HaloChime` (9 assets total). Cans now play a power-scaled aluminium clank plus a
  light air slice, curbs/potholes/landings a tyre thump, walls/traffic an impact thud with graded
  volume + music duck, halos a rising A-flat major chime (key-matched to The Chase) over the boost whoosh,
  and PERFECT/chained exits a quiet chime bloom. Tire scrub, wind and chain loops were rebuilt (resonant
  rubber bite, multi-band wind, 49-tooth AM drivetrain whirr) and bed pitch/volume curves retuned so they
  sit under the music (`SkidVolume 0.50`, `WindVolume 0.40`, `ChainVolume 0.19`, `SkidChirpVolume 0.35`,
  `ExitWhooshVolume 0.34`, `CanClankVolume 0.46`, `TireThumpVolume 0.34`, `ImpactVolume 0.62`,
  `HaloChimeVolume 0.42`).
- Details, regeneration commands and the SFX mapping table: `game/docs/AUDIO.md`.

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
