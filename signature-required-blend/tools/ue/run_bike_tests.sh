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
grep -a "SignatureBikePawn\] FX\|BikeSelfTest\] \(END\|DONE\)" "$GAMELOG" | sed 's/.*LogTemp: Display: //' | cut -c1-260
if ! grep -aq "\[BikeSelfTest\] DONE" "$GAMELOG"; then
  echo "FAIL: pawn smoke test did not finish"; echo "log: $GAMELOG"; exit 1
fi
echo "OK"
