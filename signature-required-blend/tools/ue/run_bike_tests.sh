#!/usr/bin/env bash
# Rebuild the SignatureRequired editor module and verify the bike handling + pawn smoke test headlessly.
#
#   tools/ue/run_bike_tests.sh
#
# 1. Builds SignatureRequiredEditor (Mac, Development).
# 2. Runs the pure-dynamics automation test (SignatureRequired.Bike.Handling).
# 3. Boots Lvl_FeelTest with -game -BikeSelfTest -nullrhi and checks the pawn's scripted
#    carve / skid / reverse phases in a real world (collision, skid marks, dust, audio paths).
set -uo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
WS=$(cd "$HERE/../../../../.." && pwd)
E="$WS/UE_5.9"
P="$WS/Unreal Project/signature-required/signature-required_ue/SignatureRequired"
UPROJECT="$P/SignatureRequired.uproject"
TMP=$(mktemp -d "/tmp/bike_tests.XXXXXX")
export WASM_EMSDK_ROOT="$WS/wasm-sdk/emsdk"

echo "== build =="
"$E/Engine/Build/BatchFiles/Mac/Build.sh" SignatureRequiredEditor Mac Development -Project="$UPROJECT" -WaitMutex -FromMsBuild 2>&1 | tail -3
# UBA sometimes defers the module manifest rewrite by one invocation; a second (no-op) call flushes it.
"$E/Engine/Build/BatchFiles/Mac/Build.sh" SignatureRequiredEditor Mac Development -Project="$UPROJECT" -WaitMutex -FromMsBuild >/dev/null 2>&1
cat "$P/Binaries/Mac/UnrealEditor.modules" | grep SignatureRequired

echo "== automation: SignatureRequired.Bike.Handling =="
AUT="$TMP/automation.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" \
  -ExecCmds="Automation RunTests SignatureRequired.Bike.Handling;Quit" \
  -unattended -nosplash -nullrhi -nopause -stdout -FullStdOutLogOutput > "$AUT" 2>&1
grep -a "Test Completed\|normal 1 s\|skid 1 s\|skid exit\|Error: Expected" "$AUT" | sed 's/.*LogAutomationController: //' | cut -c1-240
if ! grep -aq "Result={Success} Name={Handling} Path={SignatureRequired.Bike.Handling}" "$AUT"; then
  echo "FAIL: automation test"; exit 1
fi

echo "== automation: SignatureRequired.Mobile.Input =="
AUTM="$TMP/mobile_automation.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" \
  -ExecCmds="Automation RunTests SignatureRequired.Mobile.Input;Quit" \
  -unattended -nosplash -nullrhi -nopause -stdout -FullStdOutLogOutput > "$AUTM" 2>&1
grep -a "Test Completed\|Error: Expected" "$AUTM" | sed 's/.*LogAutomationController: //' | cut -c1-240
if ! grep -aq "Result={Success} Name={Input} Path={SignatureRequired.Mobile.Input}" "$AUTM"; then
  echo "FAIL: mobile input automation test"; exit 1
fi

echo "== pawn smoke test: -game -BikeSelfTest =="
GAMELOG="$TMP/selftest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_FeelTest \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeSelfTest > "$GAMELOG" 2>&1 &
PID=$!
for _ in $(seq 1 80); do
  if grep -aq "\[BikeSelfTest\] DONE" "$GAMELOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "SignatureBikePawn\] \(FX\|SFX\)\|SignatureMusic\] \(setup\|play\)\|BikeSelfTest\] \(END\|DONE\)" "$GAMELOG" | sed 's/.*LogTemp: Display: //' | cut -c1-260
if ! grep -aq "\[BikeSelfTest\] DONE" "$GAMELOG"; then
  echo "FAIL: pawn smoke test did not finish"; echo "log: $GAMELOG"; exit 1
fi
if ! grep -aq "SFX: chirp=1 whoosh=1 canClank=1 tireThump=1 impactThud=1 haloChime=1" "$GAMELOG"; then
  echo "FAIL: one or more bike SFX assets failed to load"; echo "log: $GAMELOG"; exit 1
fi
if ! grep -aq "SignatureMusic\] setup enabled=1 .*tracksLoaded=5/5" "$GAMELOG"; then
  echo "FAIL: music tracks failed to preload"; echo "log: $GAMELOG"; exit 1
fi

echo "== curb/corner traversal: -game -BikeCurbTest on Lvl_City =="
CURBLOG="$TMP/curbtest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeCurbTest > "$CURBLOG" 2>&1 &
PID=$!
for _ in $(seq 1 80); do
  if grep -aq "\[BikeCurbTest\] DONE" "$CURBLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikeCurbTest\] \(STRAIGHT\|CORNER\)" "$CURBLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
if ! grep -aq "\[BikeCurbTest\] STRAIGHT .*steps=[1-9][0-9]* .*speed=" "$CURBLOG"; then
  echo "FAIL: straight curb step-up did not happen"; echo "log: $CURBLOG"; exit 1
fi
if ! grep -aq "\[BikeCurbTest\] CORNER .*steps=[1-9][0-9]* " "$CURBLOG"; then
  echo "FAIL: corner ramp step-up did not happen"; echo "log: $CURBLOG"; exit 1
fi
echo "== construction ramp ride: -game -BikeRampTest on Lvl_City =="
RAMPLOG="$TMP/ramptest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeRampTest > "$RAMPLOG" 2>&1 &
PID=$!
for _ in $(seq 1 120); do
  if grep -aq "\[BikeRampTest\] DONE" "$RAMPLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "BikeRampTest\] RAMP" "$RAMPLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
RAMP_DZ=$(grep -a "BikeRampTest\] RAMP" "$RAMPLOG" | sed -n 's/.* dz=\([0-9][0-9]*\).*/\1/p' | tail -1)
if ! grep -aq "\[BikeRampTest\] DONE" "$RAMPLOG" || [ -z "$RAMP_DZ" ] || [ "$RAMP_DZ" -lt 80 ]; then
  echo "FAIL: construction ramp climb (dz=$RAMP_DZ)"; echo "log: $RAMPLOG"; exit 1
fi

echo "== true ramp air physics: -game -BikeAirTest on Lvl_City =="
AIRLOG="$TMP/airtest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeAirTest > "$AIRLOG" 2>&1 &
PID=$!
for _ in $(seq 1 120); do
  if grep -aq "\[BikeAirTest\] DONE" "$AIRLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikeAirTest\] \(DROP\|HOP\)" "$AIRLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
DROP_LINE=$(grep -a "\[BikeAirTest\] DROP" "$AIRLOG" | tail -1)
HOP_LINE=$(grep -a "\[BikeAirTest\] HOP" "$AIRLOG" | tail -1)
DROP_VAL=$(printf '%s' "$DROP_LINE" | sed -n 's/.* drop=\([0-9][0-9]*\).*/\1/p')
HOP_RISE=$(printf '%s' "$HOP_LINE" | sed -n 's/.* rise=\([0-9][0-9]*\).*/\1/p')
if ! printf '%s' "$DROP_LINE" | grep -q "air=1 landed=1"; then
  echo "FAIL: deck drop never became airborne and landed"; echo "log: $AIRLOG"; exit 1
fi
if [ -z "$DROP_VAL" ] || [ "$DROP_VAL" -lt 60 ]; then
  echo "FAIL: deck drop did not fall to the lower ground (drop=$DROP_VAL)"; echo "log: $AIRLOG"; exit 1
fi
if ! printf '%s' "$HOP_LINE" | grep -q "air=1 landed=1" || [ -z "$HOP_RISE" ] || [ "$HOP_RISE" -lt 30 ]; then
  echo "FAIL: ramp hop/landing (rise=$HOP_RISE)"; echo "log: $AIRLOG"; exit 1
fi

echo "== lane-aligned halo pass: -game -BikeHaloTest on Lvl_City =="
HALOLOG="$TMP/halotest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeHaloTest > "$HALOLOG" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
  if grep -aq "\[BikeHaloTest\] DONE" "$HALOLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "gameplay actors:\|\[BikeHaloTest\] HALO" "$HALOLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
HALO_LINE=$(grep -a "\[BikeHaloTest\] HALO" "$HALOLOG" | tail -1)
if ! grep -aq "gameplay actors: .*halos=107" "$HALOLOG"; then
  echo "FAIL: expected 80 lane + 14 ramp (13 construction + 1 custom sky-ramp) + 13 air = 107 loops in Lvl_City"; echo "log: $HALOLOG"; exit 1
fi
if ! printf '%s' "$HALO_LINE" | grep -q "hit=1 boost=1"; then
  echo "FAIL: lane-aligned halo was not collected while staying in lane"; echo "log: $HALOLOG"; exit 1
fi
HALO_SCORE=$(printf '%s' "$HALO_LINE" | sed -n 's/.* score=\([0-9][0-9]*\).*/\1/p')
if [ -z "$HALO_SCORE" ] || [ "$HALO_SCORE" -lt 250 ]; then
  echo "FAIL: halo score/boost missing (score=$HALO_SCORE)"; echo "log: $HALOLOG"; exit 1
fi

echo "== loose props: -game -BikePropTest on Lvl_City =="
PROPLOG="$TMP/proptest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikePropTest > "$PROPLOG" 2>&1 &
PID=$!
for _ in $(seq 1 140); do
  if grep -aq "\[BikePropTest\] DONE" "$PROPLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikePropTest\] \(CONE\|CAN\)" "$PROPLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
CONE_HIT=$(grep -a "\[BikeCone\] CONE " "$PROPLOG" | tail -1)
CONE_END=$(grep -a "\[BikePropTest\] CONE_END" "$PROPLOG" | tail -1)
CONE_REST=$(printf '%s' "$CONE_END" | sed -n 's/.* resting=\([0-9][0-9]*\).*/\1/p')
if [ -z "$CONE_HIT" ] || ! printf '%s' "$CONE_END" | grep -q "launched=[1-9]" || [ -z "$CONE_REST" ] || [ "$CONE_REST" -lt 1 ]; then
  echo "FAIL: skid strike did not launch/settle cones"; echo "log: $PROPLOG"; exit 1
fi

echo "== Q look back: -game -BikeLookBackTest on Lvl_City =="
LOOKLOG="$TMP/lookbacktest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeLookBackTest > "$LOOKLOG" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
  if grep -aq "\[BikeLookBack\] DONE" "$LOOKLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikeLookBack\] \(LOOK\|RELEASE\)" "$LOOKLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
LOOK_LINE=$(grep -a "\[BikeLookBack\] LOOK" "$LOOKLOG" | tail -1)
REL_LINE=$(grep -a "\[BikeLookBack\] RELEASE" "$LOOKLOG" | tail -1)
if ! printf '%s' "$LOOK_LINE" | grep -Eq "dot=(-1\.00|-0\.(8[5-9]|9[0-9]))" || ! printf '%s' "$LOOK_LINE" | grep -Eq "camLocal=\([1-9][0-9]*,"; then
  echo "FAIL: Q did not swing the camera to a rear view"; echo "log: $LOOKLOG"; exit 1
fi
if ! printf '%s' "$REL_LINE" | grep -Eq "dot=0\.(8[5-9]|9[0-9])|dot=1\.00"; then
  echo "FAIL: camera did not return forward after releasing Q"; echo "log: $LOOKLOG"; exit 1
fi

echo "== single-cruiser pursuit: clean follow, EVADE, RUSH, redispatch, draining BUSTED: -PoliceTest on Lvl_City =="
POLICELOG="$TMP/policetest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -PoliceTest > "$POLICELOG" 2>&1 &
PID=$!
for _ in $(seq 1 160); do
  if grep -aq "\[PoliceTest\] DONE" "$POLICELOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
sleep 1
kill "$PID" 2>/dev/null
grep -a "\[PoliceTest\]\|SignatureTraffic\] police\|SignatureBikePawn\] police\|SignatureBikePawn\] RUSH\|GAME OVER" "$POLICELOG" | sed 's/.*LogTemp: Display: //' | cut -c1-220
if ! grep -aq "\[SignatureTraffic\] police SPOTTED unit=1" "$POLICELOG"; then
  echo "FAIL: spotter cue did not fire before the chase"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -aq "\[PoliceTest\] CHASE active=1 unit=1" "$POLICELOG"; then
  echo "FAIL: single-cruiser chase did not start"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -Eq "\[PoliceTest\] CLEAN clips=0 along=([3-9][0-9][0-9]|[1-9][0-9][0-9][0-9]) lateral=-?[0-9]+ gap=[0-9]+ busted=[0-9]+% gameover=0" "$POLICELOG"; then
  echo "FAIL: clean follow rammed the bike (or settled inside the 2.96 m clip band)"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -aq "\[PoliceTest\] RUSH active=1 factor=1.10 mult=2.00" "$POLICELOG"; then
  echo "FAIL: Adrenaline Rush did not engage with the expected speed/score boost"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -Eq "\[PoliceTest\] ESCAPE active=0 reward=[1-9][0-9.]*" "$POLICELOG"; then
  echo "FAIL: break-away did not end the chase with a payout"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -aq "\[SignatureBikePawn\] police escaped pressure=1 bonus=" "$POLICELOG"; then
  echo "FAIL: escape reward was not banked on the bike"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -Eq "\[PoliceTest\] REDISPATCH chase=1 after=[0-9]+\.[0-9]s" "$POLICELOG"; then
  echo "FAIL: the cruiser was not re-dispatched into a second chase after cooldown"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -Eq "\[PoliceTest\] CLIP hits=1 busted=[1-9][0-9]% gameover=0" "$POLICELOG" \
  || ! grep -Eq "\[PoliceTest\] CLIP hits=2 busted=[1-9][0-9]% gameover=0" "$POLICELOG"; then
  echo "FAIL: first two grill clips did not raise the draining BUSTED meter without ending the run"; echo "log: $POLICELOG"; exit 1
fi
CLIP1_HP=$(grep -a "\[PoliceTest\] CLIP hits=1 " "$POLICELOG" | tail -1 | sed -n 's/.*hp=\([0-9][0-9]*\).*/\1/p')
CLIP2_HP=$(grep -a "\[PoliceTest\] CLIP hits=2 " "$POLICELOG" | tail -1 | sed -n 's/.*hp=\([0-9][0-9]*\).*/\1/p')
if [ -z "$CLIP1_HP" ] || [ "$CLIP1_HP" -ge 100 ] || [ -z "$CLIP2_HP" ] || [ "$CLIP2_HP" -ge "$CLIP1_HP" ]; then
  echo "FAIL: cop grill clips did not deal health damage (hp after clip1=$CLIP1_HP, clip2=$CLIP2_HP)"; echo "log: $POLICELOG"; exit 1
fi
DRAIN_LINE=$(grep -a "\[PoliceTest\] DRAIN" "$POLICELOG" | tail -1)
DRAIN_FROM=$(printf '%s' "$DRAIN_LINE" | sed -n 's/.*from=\([0-9]*\)%.*/\1/p')
DRAIN_TO=$(printf '%s' "$DRAIN_LINE" | sed -n 's/.*to=\([0-9]*\)%.*/\1/p')
if [ -z "$DRAIN_FROM" ] || [ -z "$DRAIN_TO" ] || [ "$DRAIN_TO" -ge "$DRAIN_FROM" ]; then
  echo "FAIL: clear time did not drain the BUSTED meter ($DRAIN_LINE)"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -aq "\[SignatureBikePawn\] GAME OVER busted=100% copGrillHits=3" "$POLICELOG" || ! grep -aq "\[PoliceTest\] DONE hits=3 busted=100% gameover=1" "$POLICELOG"; then
  echo "FAIL: third grill clip did not fill the BUSTED meter and trigger game over"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -Eq "\[PoliceTest\] NAV tested=[0-9]+ blockedEdges=0 blockedTurns=0" "$POLICELOG"; then
  echo "FAIL: police lane graph footprint validation found a blocked lane or turn"; echo "log: $POLICELOG"; exit 1
fi
if ! grep -aq "\[SignatureTraffic\] police lane graph: nodes=28 edges=80 .*blockedEdges=0 blockedTurns=0" "$POLICELOG"; then
  echo "FAIL: police lane graph validation summary missing or blocked"; echo "log: $POLICELOG"; exit 1
fi

echo "== moving pursuit: corners, U-turn, sidewalk fallback, hide + redispatch: -PolicePursuitTest on Lvl_City =="
PURSUITLOG="$TMP/pursuittest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -PolicePursuitTest > "$PURSUITLOG" 2>&1 &
PID=$!
for _ in $(seq 1 220); do
  if grep -aq "\[PursuitTest\] DONE" "$PURSUITLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[PursuitTest\] \(SEG\|ESCAPE\|REDISPATCH\|DONE\)\|SignatureTraffic\] police ESCAPED" "$PURSUITLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-240
if ! grep -aq "\[PursuitTest\] DONE escaped=1 redispatch=1 chase=1 gameover=0" "$PURSUITLOG"; then
  echo "FAIL: moving pursuit test did not finish with escape + redispatch"; echo "log: $PURSUITLOG"; exit 1
fi
for SEGNAME in straight turn_west turn_north uturn_south turn_east sidewalk_in sidewalk_cut rejoin_road chase_again; do
  LINE=$(grep -a "\[PursuitTest\] SEG $SEGNAME " "$PURSUITLOG" | tail -1)
  if [ -z "$LINE" ] || ! printf '%s' "$LINE" | grep -q "chase=1"; then
    echo "FAIL: chase dropped during segment '$SEGNAME' ($LINE)"; echo "log: $PURSUITLOG"; exit 1
  fi
done
if grep -a "\[PursuitTest\] SEG " "$PURSUITLOG" | grep -Eq "stall=(0\.[3-9]|[1-9])"; then
  echo "FAIL: cruiser stalled while chasing"; echo "log: $PURSUITLOG"; exit 1
fi
seg_gapmax() { grep -a "\[PursuitTest\] SEG $1 " "$PURSUITLOG" | tail -1 | sed -n 's/.*gapMax=\([0-9][0-9]*\).*/\1/p'; }
seg_field() { grep -a "\[PursuitTest\] SEG $1 " "$PURSUITLOG" | tail -1 | sed -n "s/.*$2=\([^ ]*\).*/\1/p"; }
for SEGNAME in straight turn_west turn_north sidewalk_cut rejoin_road chase_again; do
  GMAX=$(seg_gapmax "$SEGNAME")
  if [ -z "$GMAX" ] || [ "$GMAX" -gt 4200 ]; then
    echo "FAIL: cruiser fell too far behind in '$SEGNAME' (gapMax=$GMAX)"; echo "log: $PURSUITLOG"; exit 1
  fi
done
# sidewalk_in starts with the post-U-turn gap (~47 m) and closes through the block; judge it by its end gap.
SIDEWALK_GAP=$(seg_field sidewalk_in gapEnd)
if [ -z "$SIDEWALK_GAP" ] || [ "$SIDEWALK_GAP" -gt 4200 ]; then
  echo "FAIL: cruiser did not close after the U-turn corner (sidewalk_in gapEnd=$SIDEWALK_GAP)"; echo "log: $PURSUITLOG"; exit 1
fi
UTURN_GAP=$(seg_field uturn_south gapEnd)
# The return leg runs one lane over (the ghost must not ride head-on into the cruiser), so the
# U-turn recovery settles around 36 m instead of the old ~29 m; 38 m still catches a stalled turn.
if [ -z "$UTURN_GAP" ] || [ "$UTURN_GAP" -gt 3800 ]; then
  echo "FAIL: U-turn recovery gap too large ($UTURN_GAP)"; echo "log: $PURSUITLOG"; exit 1
fi
if [ "$(seg_field sidewalk_cut mode)" != "0" ] || [ "$(seg_field rejoin_road mode)" != "1" ]; then
  echo "FAIL: sidewalk detour did not fall back to the lane graph and rejoin the trail"; echo "log: $PURSUITLOG"; exit 1
fi
if ! grep -aq "\[PursuitTest\] ESCAPE active=0" "$PURSUITLOG" || ! grep -Eq "\[PursuitTest\] REDISPATCH chase=1 after=[0-9]+\.[0-9]s" "$PURSUITLOG"; then
  echo "FAIL: hiding behind the block did not end the chase / redispatch"; echo "log: $PURSUITLOG"; exit 1
fi
echo "== vehicle health damage + knockback: -game -BikeHealthTest on Lvl_City =="
HEALTHLOG="$TMP/healthtest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeHealthTest > "$HEALTHLOG" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
  if grep -aq "\[BikeHealthTest\] DONE" "$HEALTHLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikeHealthTest\] \(HIT\|WRECKED\|HEADON\|NOHEADON\)" "$HEALTHLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-240
HIT_LINE=$(grep -a "\[BikeHealthTest\] HIT" "$HEALTHLOG" | tail -1)
H_AFTER=$(printf '%s' "$HIT_LINE" | sed -n 's/.*health=\([0-9][0-9]*\).*/\1/p')
KNOCK=$(printf '%s' "$HIT_LINE" | sed -n 's/.*knockedAlong=\(-\{0,1\}[0-9][0-9]*\).*/\1/p')
PUSH=$(printf '%s' "$HIT_LINE" | sed -n 's/.*pushOut=\(-\{0,1\}[0-9][0-9]*\).*/\1/p')
if [ -z "$H_AFTER" ] || [ "$H_AFTER" -ge 100 ] || [ "$H_AFTER" -le 0 ]; then
  echo "FAIL: head-on vehicle hit did not reduce health (health=$H_AFTER)"; echo "log: $HEALTHLOG"; exit 1
fi
if [ -z "$KNOCK" ] || [ "$KNOCK" -lt 300 ]; then
  echo "FAIL: vehicle hit did not knock the bike backward (knockedAlong=$KNOCK)"; echo "log: $HEALTHLOG"; exit 1
fi
if [ -z "$PUSH" ] || [ "$PUSH" -lt 10 ]; then
  echo "FAIL: bike was not pushed out of the vehicle box (pushOut=$PUSH)"; echo "log: $HEALTHLOG"; exit 1
fi
if ! printf '%s' "$HIT_LINE" | grep -q "invuln=1 dupBlocked=1 .*airborne=1 stun=1"; then
  echo "FAIL: hit invuln / airborne pop / stun feedback missing"; echo "log: $HEALTHLOG"; exit 1
fi
if ! grep -aq "\[BikeHealthTest\] WRECKED health=0 .*gameover=1 reason=2" "$HEALTHLOG"; then
  echo "FAIL: health reaching 0 did not trigger Wrecked Game Over"; echo "log: $HEALTHLOG"; exit 1
fi
if [ "$(printf '%s' "$HIT_LINE" | sed -n 's/.*reason=\([0-9]*\).*/\1/p')" != "0" ]; then
  echo "FAIL: same-direction rear-end wrongly ended the run"; echo "log: $HEALTHLOG"; exit 1
fi
if ! grep -aq "\[BikeHealthTest\] HEADON kind=car gameover=1 reason=3 health=0" "$HEALTHLOG"; then
  echo "FAIL: head-on traffic collision did not trigger the HeadOn game over"; echo "log: $HEALTHLOG"; exit 1
fi
if ! grep -aq "\[BikeHealthTest\] HEADON kind=cop gameover=1 reason=3 hits=0 health=0" "$HEALTHLOG"; then
  echo "FAIL: head-on into the police cruiser was not a fatal HeadOn (or was counted as a grill clip)"; echo "log: $HEALTHLOG"; exit 1
fi
for NEG in rearEnd sideswipeOpposing tbone lowSpeed cornerGraze; do
  if ! grep -aq "\[BikeHealthTest\] NOHEADON $NEG gameover=0 reason=0" "$HEALTHLOG"; then
    echo "FAIL: non-head-on '$NEG' probe wrongly triggered a game over"; echo "log: $HEALTHLOG"; exit 1
  fi
done
if ! grep -aq "\[BikeHealthTest\] DONE" "$HEALTHLOG"; then
  echo "FAIL: health / head-on test did not finish"; echo "log: $HEALTHLOG"; exit 1
fi

echo "== scoring / finite loops / Priority Delivery: -game -BikeScoreTest on Lvl_City =="
SCORELOG="$TMP/scoretest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeScoreTest > "$SCORELOG" 2>&1 &
PID=$!
for _ in $(seq 1 120); do
  if grep -aq "\[BikeScoreTest\] DONE" "$SCORELOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikeScoreTest\] \(SETUP\|STREET\|PRIORITY\|RAMP\|AIR\|FINITE\|SUMMARY\)" "$SCORELOG" | sed 's/.*LogTemp: Display: //' | cut -c1-240
if ! grep -aq "\[BikeScoreTest\] SETUP halos=107 total=107" "$SCORELOG"; then
  echo "FAIL: score test did not see 107 loops"; echo "log: $SCORELOG"; exit 1
fi
if ! grep -aq "\[BikeScoreTest\] STREET n=3 .*priority=1" "$SCORELOG" || ! grep -aq "\[BikeScoreTest\] PRIORITY active=1" "$SCORELOG"; then
  echo "FAIL: 3-loop Priority Delivery did not trigger"; echo "log: $SCORELOG"; exit 1
fi
if ! grep -aq "\[BikeScoreTest\] STREET n=3 .*priority=1 .*links=1" "$SCORELOG"; then
  echo "FAIL: 3-link chain did not bank a Link Complete reward"; echo "log: $SCORELOG"; exit 1
fi
if ! grep -aq "\[BikeScoreTest\] WHEELIE active=1 time=[0-9.]* factor=1.30 .*unified=1 bonus=300" "$SCORELOG"; then
  echo "FAIL: Overdrive did not start (speed +30%, one unified timer, Link bonus)"; echo "log: $SCORELOG"; exit 1
fi
WHEELIE_POSE=$(grep -a "\[BikeScoreTest\] WHEELIE_POSE" "$SCORELOG" | tail -1)
NOSE_UP=$(printf '%s' "$WHEELIE_POSE" | sed -n 's/.*noseUp=\([-0-9.]*\).*/\1/p')
PIVOT_Z=$(printf '%s' "$WHEELIE_POSE" | sed -n 's/.*locZ=\([-0-9.]*\).*/\1/p')
if [ -z "$NOSE_UP" ] || ! awk -v n="$NOSE_UP" 'BEGIN { exit !(n >= 10.0) }'; then
  echo "FAIL: wheelie pose did not lift the nose (noseUp=$NOSE_UP)"; echo "log: $SCORELOG"; exit 1
fi
if [ -z "$PIVOT_Z" ] || ! awk -v z="$PIVOT_Z" 'BEGIN { exit !(z > -45.0) }'; then
  echo "FAIL: wheelie did not pivot on the rear contact patch (locZ=$PIVOT_Z)"; echo "log: $SCORELOG"; exit 1
fi
if ! grep -aq "\[BikeScoreTest\] RAMP n=1 hits=4 ramp=1 .*priority=1" "$SCORELOG"; then
  echo "FAIL: ramp deck loop did not score"; echo "log: $SCORELOG"; exit 1
fi
if ! grep -aq "\[BikeScoreTest\] AIR n=1 hits=5 ramp=1 air=1 .*priority=1" "$SCORELOG"; then
  echo "FAIL: kicker air loop did not score"; echo "log: $SCORELOG"; exit 1
fi
if ! grep -aq "\[BikeScoreTest\] FINITE before=5 after=5 hidden=1" "$SCORELOG"; then
  echo "FAIL: collected loop respawned or re-scored"; echo "log: $SCORELOG"; exit 1
fi

echo "== ring goal / win / reset: -game -BikeWinTest on Lvl_City =="
WINLOG="$TMP/wintest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikeWinTest > "$WINLOG" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
  if grep -aq "\[BikeWinTest\] DONE" "$WINLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikeWinTest\] \(SETUP\|NEAR\|LOSE79\|WIN\|RESULT\|DONE\)" "$WINLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-240
if ! grep -aq "\[BikeWinTest\] SETUP total=107 trick=27 goal=80 required=80 hidden=0" "$WINLOG"; then
  echo "FAIL: win test did not see the 80-of-107 ring contract"; echo "log: $WINLOG"; exit 1
fi
if ! grep -aq "\[BikeWinTest\] NEAR collected=79 remaining=1 won=0 gameover=0 hidden=79" "$WINLOG"; then
  echo "FAIL: 79 rings should not win"; echo "log: $WINLOG"; exit 1
fi
if ! grep -aq "\[BikeWinTest\] LOSE79 lost=1 reset=1" "$WINLOG"; then
  echo "FAIL: 79 rings should still allow a game over / clean reset"; echo "log: $WINLOG"; exit 1
fi
if ! grep -aq "\[BikeWinTest\] WIN collected=80 goal=80 remaining=0 hidden=80" "$WINLOG" || ! grep -aq "\[BikeWinTest\] RESULT won=1 held=1 reset=1" "$WINLOG"; then
  echo "FAIL: 80th ring did not win and lock the run until a fresh reset"; echo "log: $WINLOG"; exit 1
fi

echo "== pause freezes the world: -game -BikePauseTest on Lvl_City =="
PAUSELOG="$TMP/pausetest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -BikePauseTest > "$PAUSELOG" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
  if grep -aq "\[BikePauseTest\] DONE" "$PAUSELOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[BikePauseTest\] " "$PAUSELOG" | sed 's/.*LogTemp: Display: //' | cut -c1-200
if ! grep -aq "\[BikePauseTest\] OPEN paused=1 gamePaused=1 menu=1" "$PAUSELOG" \
  || ! grep -aq "\[BikePauseTest\] HOLD paused=1 frozenPos=1 frozenRunTime=1" "$PAUSELOG" \
  || ! grep -aq "\[BikePauseTest\] RESUME paused=0 menu=0" "$PAUSELOG" \
  || ! grep -aq "\[BikePauseTest\] UNPAUSED paused=0 menu=0" "$PAUSELOG"; then
  echo "FAIL: pause menu did not freeze/resume cleanly"; echo "log: $PAUSELOG"; exit 1
fi

echo "== traffic layout + weave reward: -game -TrafficTest on Lvl_City =="
TRAFFICLOG="$TMP/traffictest.log"
"$E/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UPROJECT" /Game/SignatureRequired/Maps/Lvl_City \
  -game -nullrhi -nosplash -unattended -nopause -stdout -FullStdOutLogOutput -TrafficTest > "$TRAFFICLOG" 2>&1 &
PID=$!
for _ in $(seq 1 100); do
  if grep -aq "\[TrafficTest\] DONE" "$TRAFFICLOG" 2>/dev/null; then break; fi
  if ! kill -0 "$PID" 2>/dev/null; then break; fi
  sleep 0.5
done
kill "$PID" 2>/dev/null
grep -a "\[TrafficTest\] \(LAYOUT\|WEAVE\|RESULT\)" "$TRAFFICLOG" | sed 's/.*LogTemp: Display: //' | cut -c1-260
if ! grep -aq "\[TrafficTest\] LAYOUT vehicles=21 paths=4/3/7/7 trucks=1 buses=3 busMask=13 .* ok=1" "$TRAFFICLOG"; then
  echo "FAIL: traffic layout is not 21 cars (7 inner / 14 outer: 7 each way, 1 truck, 3 buses) with clean gaps/corridors"; echo "log: $TRAFFICLOG"; exit 1
fi
if ! grep -aq "\[TrafficTest\] RESULT layout=1 weave=1" "$TRAFFICLOG"; then
  echo "FAIL: weave-between-vehicles reward test failed"; echo "log: $TRAFFICLOG"; exit 1
fi
echo "OK"
