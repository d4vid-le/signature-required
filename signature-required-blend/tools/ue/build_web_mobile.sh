#!/usr/bin/env bash
# Build the public Signature Required Wasm stage with BOTH texture sets in one site:
#   bc  -> desktop GPUs (deferred tier + BC textures)
#   astc -> phones and Apple GPUs (forward tier + ASTC textures; selected automatically)
#
# Usage: tools/ue/build_web_mobile.sh [out-dir]
# Default out-dir: <repo>/WebBuildMobile  (local build output, gitignored)
# The site to serve is <out-dir>/Wasm.
set -euo pipefail

HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
WS=$(cd "$HERE/../../../../.." && pwd)
E="${UE_ROOT:-$WS/UE_5.9}"
P="$WS/Unreal Project/signature-required/signature-required_ue/SignatureRequired"
UPROJECT="$P/SignatureRequired.uproject"
OUT="${1:-$WS/Unreal Project/signature-required/WebBuildMobile}"
BC="$OUT/.bc"
ASTC="$OUT/.astc"
FINAL="$OUT"
EMSDK="${WASM_EMSDK_ROOT:-$WS/wasm-sdk/emsdk}"
PY_VERIFY="$WS/Unreal Project/signature-required/signature-required-blend/tools/ue/deploy/oracle-bna/verify_stage.py"
PY_ENGINE="$E/Engine/Binaries/ThirdParty/Python3/3.13/Mac/bin/python3"
CHECK_STAGE="$E/Engine/Platforms/Wasm/Build/Tools/deploy/check_stage.py"
COMMON=(-project="$UPROJECT" -noP4 -platform=Wasm -clientconfig=Shipping -utf8output -unattended)
COOK_OPTS=(-AdditionalCookerOptions="-unattended -nopause -nosplash -nullrhi")

export WASM_EMSDK_ROOT="$EMSDK"

# UnrealBuildTool holds a global mutex: a concurrent run_bike_tests.sh build makes the cook's
# ValidatePlatforms step fail with "Invalid target platform specified (Wasm)". Let it finish first.
if pgrep -f "run_bike_tests.sh" >/dev/null 2>&1; then
  echo "== waiting for another run_bike_tests.sh to finish (UBT mutex) =="
  while pgrep -f "run_bike_tests.sh" >/dev/null 2>&1; do sleep 5; done
fi

echo "== 1/3 BC stage (build + cook + package) =="
rm -rf "$BC" "$ASTC" "$FINAL/Wasm" "$FINAL/Wasm-Debug"
mkdir -p "$BC" "$ASTC" "$FINAL"
"$E/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun "${COMMON[@]}" \
  -build -cook -stage -pak -iostore -package -stagingdirectory="$BC" \
  -nocompileeditor -skipbuildeditor "${COOK_OPTS[@]}"

echo "== 2/3 ASTC texture set (same binaries, ASTC cook) =="
"$E/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun "${COMMON[@]}" \
  -cookflavor=ASTC -skipbuild -cook -stage -pak -iostore -package -stagingdirectory="$ASTC" \
  -nocompileeditor -skipbuildeditor "${COOK_OPTS[@]}"

ASTC_STAGE="$ASTC/Wasm_ASTC"
if [ ! -d "$ASTC_STAGE" ]; then
  echo "ASTC stage not found at $ASTC_STAGE" >&2
  exit 1
fi

echo "== 3/3 merge BC + ASTC into $FINAL/Wasm =="
"$E/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun "${COMMON[@]}" \
  -skipbuild -skipcook -stage -pak -iostore -package -stagingdirectory="$FINAL" \
  -nocompileeditor -skipbuildeditor \
  -AdditionalPackageOptions="-WasmAddTextureSet=$ASTC_STAGE"

STAGE="$FINAL/Wasm"
if [ ! -f "$STAGE/wasm-texture-sets.json" ]; then
  echo "dual texture set was not staged (missing $STAGE/wasm-texture-sets.json)" >&2
  exit 1
fi

if [ -f "$PY_VERIFY" ]; then
  python3 "$PY_VERIFY" "$STAGE"
fi
if [ -x "$PY_ENGINE" ] && [ -f "$CHECK_STAGE" ]; then
  "$PY_ENGINE" "$CHECK_STAGE" "$STAGE"
fi
rm -rf "$BC" "$ASTC"
echo "Stage ready: $STAGE"
