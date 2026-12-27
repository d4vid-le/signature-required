# Signature Required

Private source and content repository for **Signature Required**, a browser-playable fixed-gear courier game built with Unreal Engine 5.9 Web and Blender-authored asset tooling.

## Layout

- `signature-required_ue/SignatureRequired/` — the Unreal project: `Source/`, `Config/`, `Content/`, Web shell template, and `SignatureRequired.uproject`.
- `signature-required-blend/` — editable tooling and documentation used to author the game. Blender `.blend` source files, reference packs, backups, exports not needed by the build, build logs, and credentials are intentionally excluded.
- `signature-required-blend/tools/ue/` — editor automation, map builders, material scripts, and test runners.
- `signature-required-blend/game/docs/` — road/park/asset contracts and audio notes (`AUDIO.md`).
- `CREDITS.md` — third-party music attribution (CC BY 4.0) and required credit lines.
- `signature-required-blend/game/kit/` and `game/exports/{roads,park,props,vehicles}/` — kit source scripts, textures, splines, and selected GLB exports.

## Ground rules

- Keep the game lightweight for Unreal Engine 5.9 Web (Wasm + WebGPU, mobile render tier, 2 GB memory cap).
- Author maps/assets through scripts and import pipelines, not by hand-editing binary assets.
- No credentials, tokens, private keys, `.env` files, or local machine paths in committed files.
- No `.blend` / `.blend1` files. Use the procedural kit scripts and docs to regenerate assets.
- Build output (`Binaries`, `Intermediate`, `Saved`, staged Wasm builds) stays local.

## Useful entry points

- `signature-required-blend/tools/ue/WEB_BUILD.md` — Wasm build, staging, hosting rules, browser verification, and the mobile/iPhone dual-texture build.
- `signature-required-blend/tools/ue/build_web_mobile.sh` — builds the BC + ASTC dual-texture Shipping site (desktop, Android and iPhone; `WebBuildMobile/Wasm`).
- `signature-required-blend/tools/ue/BIKE_FEEL.md` — handling, scoring, HUD, mobile touch/tilt controls, and current city-map/traffic notes.
- `signature-required-blend/tools/ue/run_bike_tests.sh` — compile the editor module and run handling/smoke tests.
- `signature-required-blend/game/docs/AUDIO.md` — five-track radio with randomized four-minute auto-rotation (M to change), pause-menu Courier Pod (`N` next / `S` shuffle-repeat mode), bike SFX design, mix levels, audio import commands.
- `signature-required-blend/tools/ue/import_audio_assets.py` — re-import the 10 SFX + 5 music tracks headlessly.
- `signature-required-blend/tools/ue/make_city_map.py` — current `Lvl_City` map builder (full facade rows, dead-end paint covers, collision-only building shells).
- `signature-required-blend/game/kit/roads/scripts/build_dead_end_cover.py` + `tools/ue/import_dead_end_cover.py` — Blender source and import for the 12×6 m dead-end asphalt cover.
