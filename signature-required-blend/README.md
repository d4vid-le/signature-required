# Signature Required — project source & asset root (M5)

Browser game built with **Unreal Engine 5.9 Web** (Wasm + WebGPU, mobile render tier, 2 GB wasm cap, single player) → Docker container behind Caddy on the homelab Ubuntu server.
**Game:** first-person fixed-gear courier in a Manhattan-style grid + a second autumn Central Park scene. Brand: `dblab`. Title: **Signature Required**.

This folder is the **Blender source + asset factory**; the UE 5.9 project lives separately at
`/Users/dblab/Documents/Unreal Projects/signature_required/` (C++ project `signature_required`, 274 MB, Content/: Characters, Collections, Developers, FirstPerson, Input, LevelPrototyping…).

## Layout

```
signature-required-blend/
├─ README.md                     ← this file (project map + status)
├─ bike-hero/                    bike source, master scene, docs, scripts, exports
│  ├─ dblab_fixie.blend          MASTER scene (v2 fit + rider + glasses + courier bag; actions, studio, cameras)
│  ├─ dblab_fixie_ridebind.blend / dblab_fixie_tpose_rest.blend   branch files (see docs/branches-2026-12-22.md)
│  ├─ backups/                   blend backups + its own audit notes
│  ├─ docs/                      ue-handoff.md, geometry-spec.md, style-guide.md, socket-sheet.*, triage.md, audit/branches
│  ├─ exports/                   dblab_fixie.glb/.fbx (⚠ pre-v2, see Status), preview/ (renders)
│  ├─ previews/fit_v2/           v2 fit renders
│  └─ scripts/dblab/             parametric bike/rider/bag/export modules
├─ character/                    Maximo rider + Clubmaster glasses + courier bag
│  ├─ README.md                  rider/glasses/bag contract (v2 note updated)
│  ├─ exports/                   rider.glb (v2 + bag, 75 joints, Ride_Idle + Ride_Pedal), dblab_glasses.glb
│  ├─ bag/                       bag.blend, bag_on_biker.blend (user edit scene), scripts, textures, renders, QA
│  ├─ backups/                   pre-bag originals + user handoff copies
│  └─ textures/                  2K rider/glasses maps
├─ game/                         ALL game kits + exports + docs (scenes 1 & 2)
│  ├─ kit/roads/                 SCENE 1 procedural road kit (source, params, textures, renders, QA)
│  ├─ kit/park/                  SCENE 2 Central Park kit (park_kit.blend, layout, scripts, textures, renders, QA, README)
│  ├─ exports/roads/ (+splines/) 16 SM_Road/Sidewalk/Prop GLBs + road_splines.json
│  ├─ exports/park/ (+splines/ +placement/) 76 SM_Park_*.glb + park_demo_slice.glb + park_splines.json + park_layout.json
│  ├─ exports/vehicles/          taxi_checker, police_mondeo, box_truck, city_bus, car_pack (Sketchfab GLBs)
│  ├─ exports/streetscape/       traffic_light, street_light, fire_hydrant, ny_scaffolding, water_tower, trash_can, barrier_cone_pack
│  ├─ exports/buildings/         ny_classic_homes, ny_buildings_set, lenox_brownstones
│  ├─ exports/props/             courier_bag.glb (standalone bag prop)
│  └─ docs/                      asset-manifest.md (city + park merged), road-kit-spec.md, park-kit-spec.md
├─ refs/                         reference-only Sketchfab bike packs + triage (919 MB, NOT shipped)
├─ tools/deploy/                 deploy stack: serve_stage.py, docker-compose.yml, Caddy drop-in, deploy.sh, README
├─ tools/unreal-mcp/             EngineWire / unreal-mcp plugin source (not game content)
└─ _archive/                     chat export, old transfer leftovers, original manifest copies, .blend1 backups
```

## Canonical files (what to use)

| Thing | Canonical | Notes |
|---|---|---|
| Master scene | **`bike-hero/biker_main.blend`** (identical copy: `dblab_fixie.blend`) | v2 fit (bike ×0.90, slammed 75 mm stem, drop bars). `RIG_Rider` 75 bones (65 deform + 10 CTRL). `RIDER`: 7 Ch31 + 3 glasses + `Bag_Courier` (1260 v, user placement, rigid Spine2) + `Bag_Crossbody` (2119 v, user's final tight-wrap strap re-skinned Spine/Spine1/Spine2). 13 images all packed + relative paths. Actions: `Ride_Idle` (1f), `Ride_Pedal` (19f loop), `Bike_Pedal_Full/Loop`, `Ride_FullPass_Master`. Opens at frame 1, Ride_Idle, cam CAM_Rider_Back34 |
| Rider export | `character/exports/rider.glb` (26.5 MB, re-exported 2026-12-23 15:46) | 12 meshes (7 Ch31 + 3 glasses + 2 bag), 9 materials (duplicate `Ch31_body.001` removed), 75 joints, `Ride_Idle` + `Ride_Pedal` (0.792 s), 13 embedded images (2K rider/glasses, 512 bag) |
| Bike export | `bike-hero/exports/dblab_fixie.glb` / `.fbx` (re-exported 15:46) | v2 bike, 11 meshes, 11 materials, `RIG_Bike` 17 joints, 4.89 MB / 2.76 MB |
| Glasses prop | `character/exports/dblab_glasses.glb` | Clubmaster, `UV_HUD` lens layer |
| Bag prop | `game/exports/props/courier_bag.glb` | `Bag_Courier` + `Strap_Crossbody` nodes |
| Road kit (scene 1) | `game/kit/roads/road_kit.blend`, `game/exports/roads/` | 16 GLBs + `splines/road_splines.json`; QA PASS |
| Park kit (scene 2) | `game/kit/park/park_kit.blend`, `game/exports/park/` | 76 GLBs + demo slice + `splines/park_splines.json` + `placement/park_layout.json`; QA PASS |
| Manifests / specs | `game/docs/asset-manifest.md`, `road-kit-spec.md`, `park-kit-spec.md` | city + park merged |

## 2026-12-25 asset drop — IMPORTED & integrated into Lvl_City

- **Vehicles v2** — `game/exports/vehicles_v2/` (6 GLBs, 4.48 MB): imported to `/Game/SignatureRequired/City/VehiclesV2/`; traffic + 16 parked cars swapped in `SignatureTraffic.cpp` / `make_city_map.py`; old vehicle folders + old vehicle mats deleted (−53 MB content).
- **City patch kit** — `game/kit/citykit/` (14 assets, 658 tris, QA 14/14) + `game/exports/citykit/`: imported to `/Game/SignatureRequired/CityKit/`; `Lvl_City` rebuilt (1924 actors): 32 dead-end aprons + endcaps (brick on grid arms, masonry on ring arms), 8 corner fills, 13 sidewalk construction-ramp zones spread around the city (91 actors).
- **Physics**: grounded slope slide fix in `MoveWithCollision`; new `-BikeRampTest` in `run_bike_tests.sh` (ramp→deck→ramp at speed, 90 cm climb).
- **Web**: Wasm rebuilt; cook 801/844 packages; stage 331 MB (ucas 62.63 MB — includes the parallel audio drop; ramp zones add only +138 KB to `Lvl_City.umap`); headless Chrome 60 fps, 0 console errors. Content 596 → 559 MB.
- Full details: `tools/ue/BIKE_FEEL.md` (top section), `game/docs/city-patch-kit-spec.md`, `game/exports/vehicles_v2/README.md`.

## Status & known issues (audit + hygiene 2026-12-23)

**Done in the 15:46 hygiene pass** (backups: `bike-hero/backups/pre_hygiene_20261223/`):
1. **Pink materials fixed** — all 13 image datablocks relinked to `//../character/textures/…` & `//../character/bag/textures/…`, colourspaces corrected (Normal/Roughness/ORM/transmission → Non-Color), **all 13 packed into the .blend**. No missing images.
2. **Bag reintegrated** — user's final edit file (the old `bag_on_biker.blend`, saved 09:39, moved by user to `bike-hero/biker_main.blend`) contained the finished 2119-vertex tight-wrap `Strap_Crossbody` (static, no bag body, pink paths). The v2 master's outdated 932-vertex `Bag_Crossbody` was replaced by the user's strap, re-skinned (Spine/Spine1/Spine2 height blend + Spine2 seam tuck); `Bag_Courier` (user placement, matches `user_fit.json` bag verts) kept. Ride_Idle reproduction error max 0.01 mm.
3. **Deduped** `Ch31_body.001` → `Ch31_body` (was only on `Ch31_Sweater`; identical textures) + removed 3 duplicate `.001` images.
4. **Re-exported** `rider.glb` (12 meshes, 9 materials, 75 joints, `Ride_Idle` + `Ride_Pedal`) and the v2 bike `dblab_fixie.glb/.fbx`. `dblab_fixie.blend` = identical copy of `biker_main.blend`.
5. **Clean saved state**: frame 1, `RIG_Rider` = Ride_Idle, `RIG_Bike`/`RIG_Master` actions cleared, `RIG_Master` at origin, camera `CAM_Rider_Back34`, active = `RIG_Rider`. Renders: `bike-hero/exports/preview/hygiene_{back34,front34,side,front}.png`.
6. **Script**: `bike-hero/scripts/finalize_biker_main.py` (re-runnable from `dblab_fixie.blend`).

**Still open:**
1. **UE 5.9 import DONE (2026-12-23 16:30)** — all assets imported via EngineWire `execute_python` (`tools/ue/step_*.py`, logs in `tools/ue/logs/`): Bike, Rider (+2 anims), Props, Roads, Park, City (842 assets). Road kit remapped to 6 shared masters (vertex-colour on Asphalt/Concrete_Sidewalk), park kit to 12 masters (foliage masked two-sided, water opaque+emissive); per-GLB duplicate MIs/textures deleted from disk (Content 614 MB → 458 MB; Roads 6.1 MB, Park 14 MB). Collision: `UCX_*` became convex hulls automatically — Roads 109 hulls / 16 meshes, Park 307 hulls / 99 meshes. Next: level assembly (road block + bike/rider), park HISM scatter, baked lighting, C++ module for web.
2. **rider.glb glasses material** still exports `KHR_materials_transmission` + `KHR_materials_specular` (from `Lenses`) — override with opaque mobile-safe lens / `M_Lens_HUD` in UE before web packaging.
3. **Heavy Sketchfab GLBs** need downscale/split: barrier_cone_pack 83 MB, ny_scaffolding 27 MB, ny_classic_homes 20 MB, water_tower 19 MB, car_pack 15 MB, fire_hydrant 11 MB; split `ny_buildings_set` and `car_pack`.
4. **Docs stale spots** — `bike-hero/docs/geometry-spec.md` still lists v1 dimensions (bike is v2: ×0.90, drop bars).
5. **Non-runtime weight** — `refs/` 919 MB, `_archive/` 44 MB, `tools/unreal-mcp/` 66 MB, `bike-hero/backups/` ~92 MB, `character/backups/` 77 MB. Keep `refs/` out of any deploy/sync.
6. **Do not hand-edit** the .blend files any more — masters are `bike-hero/biker_main.blend` (canonical) and `character/bag/bag.blend`; use scripts in `bike-hero/scripts/` + `character/bag/scripts/`.

## Gate 0 — Web platform proof: PASSED (2026-12-23)

- Project is now **code-based**: `Source/SignatureRequired` module built (`libUnrealEditor-SignatureRequired.dylib`); uproject has the Runtime module.
- UE 5.9 Wasm component installed; **Emscripten 6.0.10** at `…/unreal-engine/wasm-sdk/emsdk` (`WASM_EMSDK_ROOT`); Playwright venv at `/Users/dblab/ue-web-venv`.
- `BuildCookRun -platform=Wasm` succeeds (~3 min); stage at `…/signature-required/WebBuildTest/Wasm` (301 MB, `.br` siblings 221 MB → 48 MB).
- `check_stage.py`: all passed. `webrun.py --fixture boot`: **PASS**, tier **deferred** (`SP_WEBGPU_ES3_1_DEFERRED`), READY 4.2 s, 94.8 MB before READY, 0 webgpu errors, heap peak 512 MiB.
- Full commands + hosting rules (Caddy must NOT compress wasm/containers; CORP cross-origin; no-cache; static `.br` only): `tools/ue/WEB_BUILD.md`.

## Stage 1 — feel prototype (in progress)

- C++ `ASignatureBikePawn` + `ASignatureGameMode` (Source/SignatureRequired): assembles 11 bike + 12 rider SkeletalMeshComponents from AssetRegistry; loops `riderRide_Pedal`; controls W/S/A/D steer+lean, Space hop, Shift sprint, C brake/skid, R reset, C camera toggle (chase/FP); capsule sweep collisions.
- `Lvl_FeelTest` map: floor, gate, 6 slalom boxes, sun/sky/atmosphere, PlayerStart. DefaultEngine.ini starts on it with our GameMode.
- **Rider export scale bug fixed**: old `rider.glb` had armature cm/m unit mismatch → UE imported it 100× small and the skinned animation exploded (the "shifting blue shadow" in PIE). New exporter `bike-hero/scripts/export_rider_normalized.py` bakes metres into armature data + vertex data + pose-location fcurves (verified 1.78 m in fresh Blender re-import; Ride_Idle pose identical). Re-exported `character/exports/rider.glb`; imported fresh to `/Game/SignatureRequired/Rider_v2` (old broken `Rider` folder deleted; replace-in-place kept the poisoned skeleton). PIE: rider sits on the bike, pedalling, bag on back, clean shadow; seed `bike-hero/exports/preview/`? screenshot `/tmp/pie_feel4.png`.
- Note: bike wheel/crank bones are static in Stage 1 (rider pedals only) — add bone rotation later.

## MCP — Unreal Editor (UE 5.9)

- EngineWire native MCP server runs inside the editor at **`http://127.0.0.1:8000/mcp`** (Project Settings → EngineWire → Model Context Protocol, Auto Start). Note: the 8001 port set before the 2026-12-23 restart did not persist — EngineWire came back on its default 8000; opencode config updated to 8000. Verified: HTTP 200, protocol 2025-06-18, server `unreal-mcp 5.9.0-61469031`, project `signature_required`, engine `/Users/dblab/Development/Operations/unreal-engine/UE_5.9/Engine/`.
- Registered in `~/.config/opencode/opencode.jsonc` as `mcp.servers["unreal-mcp"]` (remote, 8000; verified live: project `SignatureRequired`, UE 5.9.0-61469031, 143 toolsets). Exposes `list_toolsets`, `describe_toolsets`, `describe_tools`, `call_tool` (toolsets like `UnrealEd.EditorActorSubsystem`, `PCGEditor`, `SequencerScripting`, `BlueprintToolsets`, `FabToolset`, …).
- The old `mcp.servers.unreal` proxy (localhost:3000, Loki project) is still in the config but unused/not connected.
- Backup of the pre-edit config: `~/.config/opencode/opencode.jsonc.bak-pre-unrealmcp-20261223-130209`.

## Deploy — LIVE (2026-12-25)

- **https://signature-required.100.86.50.107.nip.io/** — tailnet-only (nip.io → 100.86.50.107), host Caddy `tls internal`, new drop-in `/etc/caddy/sites/signature-required.100.86.50.107.nip.io.caddy` (`reverse_proxy 127.0.0.1:8787`, no `encode`). Existing Caddy sites untouched.
- Server stack: `dblab-web` (`python:3.12-alpine` + `serve_stage.py`, `127.0.0.1:8787 → :8080`, `./current:/srv:ro`, read-only rootfs, `cap_drop: ALL`, `no-new-privileges`) in `/opt/dblab`; stage snapshots in `/opt/dblab/releases/<stamp>` with `/opt/dblab/current` symlink.
- Current release: `WebBuildTest/Wasm` (Development build, `Lvl_City` + traffic + HUD). Stage snapshots are rsynced to `/opt/dblab/releases/<stamp>`; `serve_stage.py`, `docker-compose.yml` and the Caddy drop-in are copied to `/opt/dblab/`. The Mac copies under `tools/deploy/` + `WebBuildTest/Wasm` are the source of truth.
- Redeploy after a new Wasm build: `signature-required-blend/tools/deploy/deploy.sh` (rsync → new release dir → symlink flip → `docker compose up -d --force-recreate` → Caddy validate+reload only if the drop-in changed → live ping). Rollback + verify commands: `tools/deploy/README.md`.
- Live checks passed (2026-12-25): `webdoctor.py` **all passed** (all checks); `webrun.py run --url https://… --fixture boot --chrome-arg=--ignore-certificate-errors` **PASS** (ready 3.85 s, 0 WebGPU errors); curl matrix over HTTPS: COOP/COEP/CORP + `no-cache` + `nosniff` on every response, `.wasm`→`application/wasm`, `.js`→`text/javascript`, `.ucas/.utoc/.pak`→`application/octet-stream`, whole-file `Accept-Encoding: br` → `Content-Encoding: br` (43 MB wasm.br), Range → raw **206** with `Content-Range` and no `Content-Encoding` even when `br` is accepted, `/_headers` and `*.br` → 404.
- Known: `check_stage.py` passes all structural checks but the release scan reports 6 findings for `dblab` in `shell/intro.js` + paks (intentional dblab branding, not a leaked hostname; tailnet-only accepted). Current stage is Development; Stage 6 swaps in Shipping.
- CA root for verifying the `tls internal` cert from the Mac: `~/.config/opencode/dblab-caddy-root.crt` (from server `/var/lib/caddy/.local/share/caddy/pki/authorities/local/root.crt`).

## Web build & deploy rules (short)

- UE 5.9 web = experimental Web platform: **C++ project only**, mobile deferred/mobile forward render tiers, no Nanite/Lumen/VSM, **2 GB wasm memory cap**, single-player only.
- Budgets: 1K textures default (2K only hero), opaque/alpha-clip only, low material counts, bake lighting.
- Hosting: Docker container + **existing host Caddy** (no nginx) — drop-in site file in Caddy's `sites/` dir, `reverse_proxy 127.0.0.1:<port>`; isolation/cache/MIME headers, raw 206 ranges and static `.br` selection are handled by the container's `serve_stage.py` (see `tools/deploy/README.md`), and the host site block must NOT use `encode`. itch.io 500 MB limit does not apply on own server; keep download lean anyway.
