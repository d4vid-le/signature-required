# Signature Required — Park Kit (SCENE 2: The Park Run)

Prebuilt Blender 5.3 asset kit + runtime data for the park level, targeting Unreal Engine 5.9 WEB (WebGPU/WebAssembly, Mobile tier, 2 GB wasm cap, single player). Everything is self-contained and procedural inside this root; nothing outside this folder is referenced or required.

## What is here

```
game/kit/park/
  park_kit.blend              source scene; opens on the assembled demo (PARK_DEMO linked duplicates)
  park_layout.json            authored demo route / layout definition (single source the generator reads)
  params.py                   palette, budgets, atlas regions, tile sizes, paths
  asset_registry.json         build registry (tris, LOD1, UCX, notes)
  export_report.json          GLB parse report (bytes, nodes, materials, alpha modes)
  textures/                   15 procedural PNG maps + texture_manifest.json
  renders/                    contact sheet, annotated demo top-down, 3 eye-level chase views, foliage LOD0/LOD1 sheet
  qa_report.md / .json        automated QA table and checks (overall PASS)
  scripts/
    build_layout.py           authors park_layout.json + derives sampled centrelines / timing
    build_textures.py         generates all textures (numpy/PNG writer, no PIL or downloads)
    build_foliage.py          foliage atlas sprites + procedural trees / bushes / groundcover geometry
    build_park_kit.py         builds path ribbons, hub junctions, terrain cut, hardscape, nature, border, demo
    export_glb.py             exports 76 SM_Park_*.glb + park_demo_slice.glb (with UCX and LOD1)
    export_data.py            exports park_splines.json + placement/park_layout.json
    qa.py                     geometry / data / GLB QA + renders + reports
    pk_*.py                   helpers (common mesh/material, paths, assets, placement, PNG)
game/exports/park/
  SM_Park_*.glb               76 asset GLBs (with UCX_* collision and _LOD1 tree billboards)
  park_demo_slice.glb         demo terrain + paths + aprons + UCX only (props instanced from placement JSON)
  splines/park_splines.json   path centrelines, junctions, shortcuts, landmarks, hazards, water, timing
  placement/park_layout.json  383 measured demo instances + 15 deferred/showcase entries
game/docs/
  park-kit-spec.md            full spec: schemas, generator, palette/atlas, budgets, UE import contract
  asset-manifest-park-append.md   manifest rows to merge into game/docs/asset-manifest.md
README.md                     this page
```

## Headline numbers

| Metric | Value | Limit |
|---|---:|---:|
| Materials in kit / active in measured demo | 12 / **10** | 12 named (Option A); 10 active demo |
| Demo loop length / 3-lap time | 421.63 m / **84.0 s** | 350–450 m / 75–90 s |
| Kit unique visible tris (incl. 17 LOD1 billboards) | **34,561** | 150,000 |
| Demo base terrain+paths tris | **8,890** | 20,000 |
| Demo assembled visible tris | **79,863** | 180,000 |
| Per-asset GLBs + demo slice | 76 + 1, all **≤ 2.43 MB** | 3 MB (hero 6 MB) |
| Texture pool (unique, raw RGBA8 equiv.) | **52.0 MB**, max 2048 (foliage only) | ~60 MB, no 4K |
| Collision objects (`UCX_*`) | 274 | tracked separately from visible tris |
| Placement instances (measured / deferred) | 383 / 15 | — |
| QA result | **PASS** (0 failures) | — |

Option A clarification: the kit keeps all 12 named `MAT_Park_*` materials. Demo assembly places no `MAT_Park_Sign` or `MAT_Park_Skyline_Card` props; signs, banner lamp, vendor cart, trash bins, hydrant, Bethesda backdrop and the 4 skyline pieces are exported, budgeted, contact-sheet rendered and listed in `deferred_dressing`.

## How it merges into the main project

- Copy the three `game/` subfolders into the main checkout's `game/` (kit source → `game/kit/park/`, exports → `game/exports/park/`, docs → `game/docs/`).
- Merge `game/docs/asset-manifest-park-append.md` into the main `game/docs/asset-manifest.md`; it is deliberately a separate file here so the main manifest is not overwritten.
- The kit is namespaced (`SM_Park_*`, `UCX_<SM_Park_*>`; `MAT_Park_*`; `SPL_Park_*`; `Park` in every name), so it can sit beside the bike/rider/bag/road-kit assets.
- Blender source uses relative `//textures/...` links; move `game/kit/park/` as a unit.
- Runtime authoring space is metres, Blender Z-up (`x` east, `y` north, `z` up, asset forward `−Y`); GLBs are exported Y-up. `park-kit-spec.md §8` gives the UE 5.9 import contract (axis conversion for placements, material remap, vertex-colour multiply for Asphalt/Grass, masked two-sided foliage, HISM grouping, tree LOD1 billboards, UCX handling, lightmap UV1, baked-only lighting, opaque water).

## Rebuild & verify

```bash
cd game/kit/park
/Applications/Blender.app/Contents/Resources/5.3/python/bin/python3.13 scripts/build_textures.py
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P scripts/build_park_kit.py
/Applications/Blender.app/Contents/MacOS/Blender -b park_kit.blend -P scripts/export_glb.py
/Applications/Blender.app/Contents/MacOS/Blender -b park_kit.blend -P scripts/export_data.py
/Applications/Blender.app/Contents/MacOS/Blender -b park_kit.blend -P scripts/qa.py
```

The build is deterministic (seed `20261223`). No characters, animations, vehicle traffic, road-kit tiles, UE content, simulations, 4K textures, alpha blend or translucent materials are included.
