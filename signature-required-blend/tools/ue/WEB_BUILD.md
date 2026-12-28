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

## Web presentation (favicons, install icons, social card)

- **Branding art generator:** `tools/ue/make_web_branding.py` renders (Playwright + Chrome, gate
  visual language: near-black tile, gold `SR` monogram, off-white signature swash) into
  `signature-required_ue/SignatureRequired/Build/Wasm/`:
  - `Branding/app-icon.png` 512×512 (PWA/install icon, rounded transparent corners) and
    `Branding/app-icon-maskable.png` 512×512 (Android adaptive icon, art inside the safe zone)
  - `Template/favicon.ico` (16/32/48 PNG frames), `Template/favicon-16.png`, `Template/favicon-32.png`,
    `Template/shell/og-image.png` 1200×630 (nested so UAT lists it in `wasm-cache.json` and
    `check_stage.py` accepts it — plain root files must be page-referenced or named in its ROOT_OK)
- **Project page template:** `Build/Wasm/Template/index.html` is a copy of the engine's Wasm page
  template with the icon links, `meta description`, Open Graph / Twitter card tags (card image
  `https://play.db-ui.com/shell/og-image.png`) added before `<!--UE_HEAD_INJECT-->`; it keeps `%UE_TITLE%`,
  `%UE_PROJECT%`, `%UE_GAME%`. UAT replaces the engine template file by file with this folder
  (`shell/intro.js`, `shell/front-view.jpg`, favicons, `shell/og-image.png`).
- **Settings** (`Config/DefaultEngine.ini`, `[/Script/WasmTargetPlatform.WasmTargetSettings]`):
  `PageTitle=Signature Required`, `bInstallable=True`, `AppShortName=Signature Required`,
  `AppDisplayMode=Fullscreen`, `AppOrientation=Landscape`, `MobileDevices=Allow`, `MinDeviceMemoryGB=4`,
  `AppIcon=(FilePath="Build/Wasm/Branding/app-icon.png")`,
  `AppMaskableIcon=(FilePath="Build/Wasm/Branding/app-icon-maskable.png")`,
  `ThemeColor=#f0b429`, `CoverBackgroundColor=#040507`. `FFilePath` settings need the
  `(FilePath="...")` form (a bare path fails the cook's `LoadConfig`). With `bInstallable=True`
  UAT stages `manifest.webmanifest` (name, colours, icons) and adds `<link rel="manifest">` and
  `<link rel="apple-touch-icon" href="app-icon.png">`. The template links no manifest itself.
- **After changing art:** `/Users/dblab/ue-web-venv/bin/python tools/ue/make_web_branding.py` then
  rebuild the Wasm stage (`BuildCookRun -platform=Wasm -clientconfig=Shipping …`).

## Tools / skill

- Official guide: `$E/Engine/Platforms/Wasm/Docs/GettingStarted.md`, `Deploy.md`, `Performance.md`,
  and skill `$E/Engine/Platforms/Wasm/Skills/web-deploy/SKILL.md` (+ `web-perf-hillclimb`).
- Local preview: `$ARCH/Wasm` via `play-signaturerequired.sh` / `serve.py` (sends COOP/COEP),
  or `webrun.py run --stage ... --fixture idle|perf`.
- **Public hosting:** <https://play.db-ui.com> runs on the Oracle `bna-prod` VM behind a
  dedicated Cloudflare Tunnel. See `deploy/oracle-bna/README.md` for the repeatable Shipping
  build → verify → `deploy.sh` pipeline, rollback, and server layout. No login; separate
  Compose stack from Build & Assets.

## Mobile phones (Android Chrome + iPhone Safari/PWA)

The public site now ships **both texture sets** in one stage: desktop GPUs pick `bc` (deferred tier), phones
pick `astc` (engine page rule; the page's `<meta name="ue-texture-sets">` is added by UAT). Build it with:

```bash
signature-required-blend/tools/ue/build_web_mobile.sh [out-dir]   # default: signature-required/WebBuildMobile
# stage to deploy: <out-dir>/Wasm  (verify with verify_stage.py + check_stage.py)
```

The script runs the three-step UE 5.9 recipe: BC Shipping build+cook+package, an ASTC flavor cook from the
same binaries (`-cookflavor=ASTC -skipbuild`), then a merge (`-skipcook` + `-WasmAddTextureSet=<astc stage>`).
`WebBuildMobile/` is gitignored. Brotli quality 11 dominates build time; the ASTC staging dir is the only
extra input and is deleted at the end.

**Page settings that matter for mobile** (`Build/Wasm/Template/index.html` + `Config/DefaultEngine.ini`):

- `ue-mobile=allow`, `ue-min-memory-gb=4` — phones no longer get the "desktop only" warning stop.
- `AppOrientation=Landscape` → `manifest.webmanifest` is landscape; Android installs hold it. iOS ignores the
  manifest orientation, so `shell/intro.js` owns a rotate overlay + auto-pause (`#rotate` is hidden).
- Phone browsers that report touch get the forward renderer **only as a fallback**: a tiny inline script in the
  page's `<head>` seeds `localStorage['ue.SignatureRequired.renderer']='deferred'` on handhelds. The deferred
  mobile tier has the correct city exposure/shadows; the forward tier is visibly washed out in this build. The
  engine page resolves the ask back to forward when the GPU lacks the deferred limits (or after a pipeline
  fallback), and `?tier=forward` / a saved choice still wins.
- `ue-touch-dpr=2`, `ue-max-dpr=1` stay: the 3D scene renders at 1× CSS resolution for phone GPU cost while
  the HUD/touch controls and text draw at 2× for crispness. Touch controls are authored in CSS pixels in C++
  (`SignatureTouchUI`) so they stay the same physical size regardless of canvas DPR.

**Controls (landscape only)**

| Action | Touch |
| --- | --- |
| Pedal | Auto-pedal while riding |
| Brake / reverse | Hold **BRAKE** (bottom-right) |
| Steer | Hold ◀ / ▶ rocker (bottom-left); slide between halves |
| Skid / drift | Hold **SKID** (large right-thumb button) |
| Hop | Tap **HOP** |
| Look back | Hold **LOOK** |
| Pause / Courier Pod | **II** top-centre → tappable RESUME / RESTART RUN / UNSTICK, Pod NEXT / MODE |
| Tilt steering (optional) | Toggle on the start gate before TAP TO START |

**Tilt steering** is gravity-only roll (`SignatureTiltFilter::ComputeRollDeg`, beta/gamma remapped by screen
orientation angle; the gyroscope is not integrated, so there is no drift). It only steers — auto-pedal stays
the throttle. Neutral is captured on run start/resume and via the in-ride **RECENTER** button (which replaces
the rocker while tilt is live); 3° deadzone, 20° full lock. On iOS the toggle/start tap calls
`DeviceOrientationEvent.requestPermission()` synchronously (required by WebKit); denial or no sensor data
within 2 s falls back to the rocker with no interruption. A 2.5 s sensor stall also falls back to the rocker.

**How page ↔ game wiring works** (`Build/Wasm/Template/shell/intro.js`):
`intro.js` calls three exported C functions on `window.Module` (exported via `EMSCRIPTEN_KEEPALIVE` in
`SignatureMobile.cpp`): `_SignatureMobile_SetState(touch, portrait, hidden, safeL, safeT, safeR, safeB, cssW, cssH, tiltStatus)`,
`_SignatureMobile_SetTilt(beta, gamma, screenAngle, status)` (sensor rate + 100 ms heartbeat) and
`_SignatureMobile_RequestPause()` (portrait flip, tab hidden, touch-device blur). C++ stores them in atomics and
the game thread reads them once per tick. In the other direction `SignatureMobile::NotifyPausedForWeb` calls
`window.__srMobileSetPaused` so JS releases/reacquires the Screen Wake Lock. Audio unlock and Android fullscreen
happen in the gate tap. Pause is blocked while the page reports portrait; rotate back to see the pause card
waiting for RESUME.

**Mobile checks before shipping a stage**

```bash
# structural + hashes (after build_web_mobile.sh)
python3 signature-required-blend/tools/ue/deploy/oracle-bna/verify_stage.py <out>/Wasm
UE_5.9/Engine/Binaries/ThirdParty/Python3/3.13/Mac/bin/python3 \
  UE_5.9/Engine/Platforms/Wasm/Build/Tools/deploy/check_stage.py <out>/Wasm
# local phone-width QA: Playwright/Chrome at 844x390 @3x, touch + Android UA, drives gate, pause, pod, steer+skid,
# hop, portrait rotation and captures screenshots. Serve with the engine serve.py (COOP/COEP + range + .br).
```

## GA4 analytics (play duration + run outcomes)

`Build/Wasm/Template/index.html` loads the Google tag with the main DBLAB property **`G-7QESFXM7DF`**
(page views enabled; headless `?harness=1` and `?analytics=0` are excluded). `shell/intro.js` tracks the
play clock and exposes `window.__srTrackRunEnd(...)`; `SignatureBikePawn.cpp` calls it from `TriggerWin` /
`TriggerGameOver` (Wasm only, skipped for `-PreviewScreen` QA shots).

Events sent to GA4:

| Event | When | Useful params |
| --- | --- | --- |
| `game_ready` | start gate becomes ready | `load_seconds` |
| `game_start` | gate signed, ride starts | `entry` (`keyboard`/`touch`), `play_seconds`, `total_seconds` |
| `play_progress` | every 30 s of visible play | `play_seconds`, `total_seconds` |
| `play_pause` / `play_resume` | tab hidden / visible again | `play_seconds`, `total_seconds` |
| `play_end` | `pagehide` / `beforeunload` | `play_seconds`, `total_seconds`, `reason` |
| `run_complete` | win or game over | `outcome` (`win`/`busted`/`wrecked`/`headon`), `run_seconds`, `score`, `rings`, `rings_goal`, `trick_rings`, `best_combo` |

In GA4: Admin → Data display → Custom definitions → create **event-scoped custom metrics**
`play_seconds`, `total_seconds`, `run_seconds`, `load_seconds`, `score`, `rings`, `trick_rings`,
`best_combo`, and **event-scoped custom dimensions** `outcome`, `entry`, `reason`. Then Reports →
Engagement → Events (or Explore → free form) shows event counts/users and the average play/run seconds.
Realtime shows `game_start`, `play_progress`, `run_complete` immediately. The property's stream URL may
stay `https://db-ui.com/`; `play.db-ui.com` reports into the same web stream (update the stream URL/domain
list in Admin → Data streams only if you want the stream labelled with the play subdomain). If EU/UK
visitors need consent, add GA4 Consent Mode or a consent gate before enabling the tag in production.

Engine caveats from `UE_5.9/Engine/Platforms/Wasm/Docs/SupportMatrix.md` still apply: iPhone Safari is the
engine's least-proven WebGPU path (its docs currently track an open iOS "scene draws black" issue) and phones
only expose WebGPU on recent OS/browser builds. Always smoke-test a real iPhone and a real Android phone on a
trusted HTTPS origin (installed PWA preferred on iOS: Share → Add to Home Screen; Safari ignores manifest
orientation, the rotate overlay handles it) before announcing mobile support. Local LAN testing needs a
trusted cert; plain `http://<lan-ip>` is not a secure context for sensors/WebGPU/service worker.
