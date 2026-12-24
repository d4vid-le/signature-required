# Signature Required — Web (Wasm) build cheat-sheet (Gate 0 passed 2026-12-23)

## One-time setup (done on M5)

- **Emscripten 6.0.10** exact (engine `Wasm_SDK.json` requires it): installed via emsdk at
  `/Users/dblab/Development/Operations/unreal-engine/wasm-sdk/emsdk`
  (`./emsdk install 6.0.10 && ./emsdk activate 6.0.10`). Export for every build:
  `export WASM_EMSDK_ROOT="/Users/dblab/Development/Operations/unreal-engine/wasm-sdk/emsdk"`
- **Playwright venv** (browser harness): `/Users/dblab/ue-web-venv` with
  `Engine/Platforms/Wasm/Build/Tools/web/requirements.txt` installed.
- **UE 5.9 Wasm optional component** installed via Epic Launcher (Engine/Binaries/Wasm 1.4 GB +
  Engine/Platforms/Wasm docs/source/skills).
- Project `SignatureRequired` is code-based: `Source/SignatureRequired` module (compiled
  `libUnrealEditor-SignatureRequired.dylib`). Blueprint-only projects can't target web in this preview.

## Build (Development smoke test)

```bash
export WASM_EMSDK_ROOT="/Users/dblab/Development/Operations/unreal-engine/wasm-sdk/emsdk"
E="/Users/dblab/Development/Operations/unreal-engine/UE_5.9"
P="/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required_ue/SignatureRequired"
ARCH="/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/WebBuildTest"
"$E/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun -project="$P/SignatureRequired.uproject" -noP4 \
  -platform=Wasm -clientconfig=Development -build -cook -stage -pak -iostore -package -archive \
  -archivedirectory="$ARCH" -nocompileeditor -skipbuildeditor -utf8output -unattended \
  -AdditionalCookerOptions="-unattended -nopause -nosplash -nullrhi"
```
~3 min incremental on M5 (first compile + cook). For public release use `-clientconfig=Shipping`
(Development builds are blocked by the deploy tools; they leak source paths).
Add `-map=<map>` to cook only shipped maps; `-iostore` containers (`.ucas/.utoc`) are read in byte ranges.

## Verify

```bash
# stage integrity / release scan
"$E/Engine/Binaries/ThirdParty/Python3/3.13/Mac/bin/python3" \
  "$E/Engine/Platforms/Wasm/Build/Tools/deploy/check_stage.py" "$ARCH/Wasm"
# headless Chrome boot (boots to READY, then exits)
/Users/dblab/ue-web-venv/bin/python "$E/Engine/Platforms/Wasm/Build/Tools/web/webrun.py" run \
  --stage "$ARCH/Wasm" --fixture boot --out /tmp/webrun_boot
```

Gate 0 result (2026-12-23): `check_stage.py` → all passed (0 findings, 1 stock-font warning).
`webrun boot` → PASS, tier **deferred** (`SP_WEBGPU_ES3_1_DEFERRED`), READY 4.2 s,
94.8 MB downloaded before READY at 300 mbit local, 0 webgpu errors, 0 ensures, heap peak 512 MiB.
Stage 301 MB on disk; UAT wrote Brotli `.br` siblings (22 files, 221 MB → 48 MB).

## Hosting rules (from Engine/Platforms/Wasm/Docs/Deploy.md — applies to our Caddy plan!)

- HTTPS + COOP `same-origin` + COEP `require-corp` on `index.html` / `sw.js` → `crossOriginIsolated`
  for `SharedArrayBuffer` (wasm threads).
- `Cross-Origin-Resource-Policy: cross-origin` on every file (NOT `same-origin`), CORS if cross-origin.
- MIME: `.wasm` `application/wasm`, `.js` `text/javascript`, `.json`, `.ucas/.utoc/.pak`
  `application/octet-stream`.
- **Byte ranges answered 206 raw, never compressed** (`Content-Range`, no `Content-Encoding`):
  no on-the-fly gzip/zstd on `.wasm`/`.ucas`/`.utoc`/`.pak`/`.js`. Serve the `.br` siblings only
  for whole-file GETs that accept br (`Content-Encoding: br`, `Vary: Accept-Encoding`).
  → our earlier Caddy `encode zstd gzip` block must NOT compress these; use static `.br` only.
- `Cache-Control: no-cache` on every URL (service worker `wasm-cache.json` pins sha1 versions;
  don't send `immutable`).
- No `-run`/serve.py in prod; serve from Docker container behind Caddy drop-in as planned.

## Tools / skill

- Official guide: `$E/Engine/Platforms/Wasm/Docs/GettingStarted.md`, `Deploy.md`, `Performance.md`,
  and skill `$E/Engine/Platforms/Wasm/Skills/web-deploy/SKILL.md` (+ `web-perf-hillclimb`).
- Local preview: `$ARCH/Wasm` via `play-signaturerequired.sh` / `serve.py` (sends COOP/COEP),
  or `webrun.py run --stage ... --fixture idle|perf`.
