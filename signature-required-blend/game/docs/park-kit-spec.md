# Park Kit Specification — SCENE 2 "The Park Run"

Signature Required · Blender 5.3 kit source · Unreal Engine 5.9 WEB target (WebAssembly/WebGPU, Mobile tier, 2 GB wasm memory cap, single player).
Everything in this kit is procedural, self-contained and lives under `game/kit/park/`, `game/exports/park/` and `game/docs/`.

---

## 1. What is in the kit

| Area | Location |
|---|---|
| Source scene | `game/kit/park/park_kit.blend` (collections `PARK_TERRAIN`, `PARK_PATHS`, `PARK_HARDSCAPE`, `PARK_NATURE`, `PARK_WATER`, `PARK_BORDER`, `SPLINES`, `PARK_DEMO`, `PARK_DEMO_COLLISION`) |
| Tunables | `game/kit/park/params.py` |
| Layout source (single source of truth) | `game/kit/park/park_layout.json` |
| Generator scripts | `game/kit/park/scripts/` (`build_layout.py`, `build_park_kit.py`, `build_foliage.py`, `build_textures.py`, `export_glb.py`, `export_data.py`, `qa.py` + helpers `pk_common.py`, `pk_paths.py`, `pk_assets.py`, `pk_placement.py`, `pk_png.py`) |
| Procedural textures | `game/kit/park/textures/` (+ `texture_manifest.json`) |
| QA renders | `game/kit/park/renders/` |
| QA report | `game/kit/park/qa_report.md`, `game/kit/park/qa_report.json` |
| GLB exports | `game/exports/park/SM_Park_*.glb` (76 assets), `park_demo_slice.glb` |
| Runtime splines | `game/exports/park/splines/park_splines.json` |
| Runtime placement | `game/exports/park/placement/park_layout.json` |
| Manifest append | `game/docs/asset-manifest-park-append.md` |

In `park_kit.blend` the grid-of-assets masters are hidden in viewport/render so the file opens on the assembled demo (`PARK_DEMO`, linked duplicates, preview camera/sun). Toggle `hide_render` / the eye icon on a master to inspect it, or run `qa.py` / `export_glb.py` which manage visibility themselves. `SPLINES` holds source-only `SPL_Park_*` curves and is never exported. Textures are linked with relative `//textures/...` paths.

### Rebuild from scratch

```bash
cd game/kit/park
/Applications/Blender.app/Contents/Resources/5.3/python/bin/python3.13 scripts/build_textures.py
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P scripts/build_park_kit.py
/Applications/Blender.app/Contents/MacOS/Blender -b park_kit.blend -P scripts/export_glb.py
/Applications/Blender.app/Contents/MacOS/Blender -b park_kit.blend -P scripts/export_data.py
/Applications/Blender.app/Contents/MacOS/Blender -b park_kit.blend -P scripts/qa.py
```

`park_layout.json` is authored by `build_layout.py` (`build_layout_definition()`) and then read by `build_park_kit.py`, `export_data.py` and `qa.py`. No external assets, add-ons, downloads or simulations are used.

---

## 2. Conventions

- **Units/axes (authoring):** metres, 1:1; right-handed, +Z up; +X east, +Y north over the plan; asset local **forward = −Y**, local up = +Z; origin on ground (exceptions documented: Bow Bridge origin at deck approach elevation; water plane origin at waterline).
- **Transforms applied** on all exported masters. One GLB per static asset/variant.
- **Naming:** `SM_Park_*` visuals, `UCX_<SM name>_NN` collision hulls in the same GLB, `SPL_Park_*` editable curves only in the .blend, `MAT_Park_*` materials, `INST`/`DEMO_*` are .blend-only linked duplicates. All names are globally unique with the `Park` infix.
- **Trees:** `SM_Park_Tree_<Species>_V<n>` contains the LOD0 mesh (same name) plus `SM_Park_Tree_<Species>_V<n>_LOD1` single-card billboard (2 tris) as a second object in the same GLB. `SM_Park_Tree_Dead` is the 17th tree (no `_V1` suffix).
- **GLB export:** standard Blender glTF binary export, Y-up (`export_yup=True`), materials/images embedded, no cameras/lights/animations. `UCX_*` nodes are separate objects with no material; they are excluded from visible triangle accounting.

### Demo loop (measured slice)

| Path | Surface | Width | Length | Speed factor | Role |
|---|---|---:|---:|---:|---|
| `P01_Drive` | drive | 5.0 m | 175.9 m | 1.00 | East/north arc, worn dashed bike-lane edge, lamps, benches, gate spur `S01_DriveStub_N` |
| `P02_Walk` | walk + 15 cm curbs | 2.6 m | 101.3 m | 0.80 | Winding lawn walk, picket/split-rail fences, benches, root heaves |
| `P03_Ramble` | ramble + rock edging | 1.8 m | 85.2 m | 0.55 | Sunken bank, rustic arch, hoops, retaining walls, rock-garden pinch, leaf heap |
| `P04_LakeEdge` | walk + curbs | 2.6 m | 40.2 m | 0.80 | Lake-edge path, overlook, reeds, boulders |
| `P05_Bridge` | walk (bridge deck) | 3.0 m | 19.0 m | 0.80 | Bow Bridge over the lake inlet; no ribbon, mesh comes from `SM_Park_StoneBridge_BowBridge` |
| `S01_DriveStub_N`, `S02_DriveStub_S` | drive | 5.0 m | 24.8 / 18.0 m | 1.00 | Expansion/exit spurs; not counted in the lap |

- Closed loop: `P01 → J1 → P02 → P03 → P04 → P05 → J2 → P01`. Three-arm junctions `J1` (ramble junction) and `J2` (bridge junction) use the hub + quadratic-fillet apron generator.
- **Timing:** 421.63 m loop, `speed_reference_mps = 18.98`, **3 laps = 84.0 s** (75–90 s target). Time formula: `t = Σ length / (speed_factor × speed_reference_mps)`. `speed_reference_mps` is the single tuning knob in `build_layout.py` if the game changes.
- **Landmarks:** `L_Arch` (P03 s≈arch), `L_RockGardenPinch`, `L_LakeOverlook`, `L_BowBridge`, `L_J1`, `L_J2`.
- **Grass shortcuts (slower, bumpy, data + terrain wear, no paved ribbon):** `SC01_Lawn_Cut` (P02 → P03, factor 0.42, bumpiness 0.7), `SC02_Ramble_Bypass` (P02 → P04, factor 0.40, bumpiness 0.8). Fences leave mouths open at the anchors.
- **Hazards:** `HZ_RootHeave_1` (P02 s=30.0, lateral +0.45), `HZ_RootHeave_2` (P02 s=56.0, lateral −0.35), `HZ_RockPinch` (P03 at rock pinch), `HZ_LeafHeap` (P03 near pinch exit), `HZ_WetStone` (P05 mid-span). Each has world pos, radius, severity and speed penalty.

---

## 3. Runtime data schemas

### 3.1 `splines/park_splines.json` — schema `signature-required/park-splines/v1`

Authoring space: metres, Blender Z-up. `speed_model.speed_reference_mps` and `timing` are ready for gameplay use.

| Key | Fields |
|---|---|
| `speed_model` | `speed_factors`, `time_formula`, `speed_reference_mps` |
| `timing` | `loop_ids`, `loop_length_m`, `weighted_length_m`, `speed_reference_mps`, `lap_seconds`, `three_lap_seconds`, `per_path_seconds`, `lap_time_range_required` |
| `paths[]` | `id`, `surface` (`drive`/`walk`/`ramble`; P05 is `walk` with `bridge:true`), `width_m`, `speed_factor`, `loop_id`, `loop`, `shortcut`, `closed`, `bridge`, `direction` (`forward`), `direction_tangents_xy[]`, `length_m`, `geometry_range_m` (`[trim_start, length−trim_end]`), `trim_start_m`, `trim_end_m`, `elevation_samples[]` (`{s_m,z_m}`), `centreline[]` (`[x,y,z]` every ~1 m), `s_samples_m[]`, `ends[]` (`end`, `junction`, `port_radius_m`, `port_s_m`), `control_points[]` |
| `junctions[]` | `id`, `center`, `arms[]` (`path`, `end`, `port_s_m`, `port_radius_m`, `port_position`, `outward_dir_xy`, `half_width_m`), `merge_geometry: hub_and_quadratic_fillet_apron` |
| `shortcuts[]` | `id`, `surface:"grass"`, `width_m`, `speed_factor`, `bumpiness`, `shortcut:true`, `from`/`to` (`path`,`s`), `length_m`, `control_points`, `samples` |
| `landmarks[]` | `id`, `name`, `kind` (`arch`/`pinch`/`overlook`/`bridge`/`junction`), `path`, `s`, `pos` |
| `hazards[]` | `id`, `type` (`root_heave`/`rock_pinch`/`leaf_pile`/`wet_stone`), `path`, `s`, `lateral`, `radius`, `severity`, `speed_penalty`, `pos` |
| `water` | `bodies[]` (main ellipse, south inlet polygon, `level_z = -0.12`), `outline_world_xy[]` (opaque water patch outline, CCW), `boundary` note |
| `bridge` | `id`, `asset`, `path`, `s_start`, `s_end`, `length`, `start`, `end`, `mid_s` |

Trim ports: a ribbon's geometry starts at `trim_start_m` and ends at `length − trim_end_m`; the removed ends are covered by the junction hub aprons (J1/J2). P05 has `trim_end=1.2` at J2.

### 3.2 `placement/park_layout.json` — schema `signature-required/park-placement/v1`

```
meta { seed, schema, units, option_A, lod_contract, summary{total, by_asset}, deferred_count }
placements[] {
  asset, variant, path_id|null, s_m|null, lateral_m|null,
  world:[x,y,z] (metres, authoring space), rot_yaw_rad, rot_pitch_rad, rot_roll_rad,
  scale:[sx,sy,sz], lod_preferred:"LOD0"|"LOD1", use_object,
  chunk:"north"|"east"|"lake_se"|"west"|"south"|"centre", set:"demo", note, hazard_id?
}
deferred_dressing[] { same fields, set:"deferred", in_demo:false, materials[] }
```

- `world` is the asset origin. For path-following assets, `yaw` aligns local −Y with the path travel tangent; benches/signs face the path; trees face the nearest path sample (used by the `_LOD1` billboard).
- `use_object` is the exact mesh object to instance in the demo: a master `SM_*` for LOD0, or `SM_*_V<n>_LOD1` for far trees. `lod_preferred` records which one was measured.
- 383 measured demo instances: 72 trees (66 LOD0 / 6 LOD1), lamp A, benches, fences, retaining walls, bollards, gate + flanking/border walls, arch, bridge, rocks + cluster, bushes, ferns/tufts/reeds, leaf overlays/heap, root heaves, lake-shaped water, rowboat.
- 15 deferred/showcase entries: Lamp B (Sign banner), 2 info signs, 2 fingerposts, 3 trash bins, hydrant, hot-dog cart, Bethesda backdrop, 4 skyline pieces. None are used for the measured demo.

---

## 4. Spline / terrain generator

Implemented in `pk_paths.py`; driven by `park_layout.json` → `build_layout.derive_route()`.

1. **Centreline sampling:** each path is a control-point polyline (Catmull-Rom, dense), resampled by XY arc length at 1 m. Tangents/laterals are derived from neighbours. Arc length `s` is the single parameter used by ribbons, placement, splines JSON, hazards and landmarks.
2. **Ribbons (`_strip`):** every ribbon is a set of longitudinal 2 m cross-section strips, so UV V follows arc length and U follows lateral offset. Each strip's winding is chosen from lateral direction (top surfaces always face up). Asphalt tile = 3 m, PathDirt = 3 m, Grass = 4 m, Stone = 1.5 m. Vertex colours on Asphalt carry damp darkening; grass skirts carry the terrain's linear grass tint.
   - **Drive:** 5 strips of 5.0 m asphalt, 2×2 grass-verge strips down to −0.24 m (buried under terrain), worn dashed cream bike-lane marks on the right side (1.65 m dashes every 4.2 m, 12 mm proud, same Asphalt material with cream vertex colour; some dashes fade by colour).
   - **Walk:** 3 dark-asphalt strips + 0.15 m stone curbs (inner face, top, outer face; +0.125 m) + 2×2 grass-verge skirt per side.
   - **Ramble:** 3 PathDirt strips + grass shoulder strips + deterministic irregular stone edging blocks (20–30 × 35–55 × 10–16 cm, jittered, ~14% gaps).
3. **Junctions (`_hub_boundary`, `build_hub`):** for each arm the port is at `port_radius` from the junction centre across the arm's half-width; arms are sorted by angle; between arm *i* left edge and next arm right edge a quadratic Bezier fillet uses the intersection of the two edge rays as control point (clamped if the rays are near-parallel). Untiled world-space UVs (`x/3, y/3`) keep the asphalt grain continuous through the apron. Ribbons start exactly at the port planes; curbs stop at the ports.
4. **Terrain cut (`_triangulate_terrain`):** the 185 × 150 m terrain rectangle (4 m grid) is triangulated with `mathutils.geometry.delaunay_2d_cdt` using the outer boundary, the corridor cut loops and interior grid points as constraints. Cut half-widths sit 0.50–0.55 m inside the ribbon's outer grass lip (drive 3.00 m, walk 1.95 m, ramble 1.36 m from centreline, i.e. `hole_halfwidth`). Triangles whose centroid lies inside any corridor/hub loop are removed, leaving clean cut edges shared with the ribbon skirts. Terrain edges start at `path_z − 0.10..0.12 m` (matching the skirt lip) and rise outside the cut into lawn banks. No terrain vertex lies under a visible path face (0 z-fighting).
5. **Terrain height:** `base_height` = low-frequency sinusoids + three broad hills, clamped 0.05–2.5 m; plus Ramble cut banks (extra +0.50 m sine bulge on the uphill/left side, 0.55× on the lake side over 3.2 m) and a smaller walk bank. Lake basin: inside the water-body union height is `water_z − 0.65`; rises to base over 3.2 m.
6. **Terrain colour (COLOR_0, linear):** base mix of cool/muted grass greens with dry patches, shore dirt within 3.2 m of water, leaf-litter/gold/rust around Ramble cuts, dry grass near walk edges, worn dirt/leaf blend along both grass shortcuts. `MAT_Park_Grass` multiplies its neutral light detail texture by this colour.
7. **Collision:** demo terrain collision cells use the 4.5 m design grid grouped 4×4 cells (18 m) → 99 convex hulls (`UCX_SM_Park_Demo_Terrain_01..99`), 0.8 m thick. Path collision runs as ~10 m convex slabs (`ribbon_ucx`), with separate left/right curb strip hulls for every walk chunk. Hub collision is one convex hull per apron (or two/three boxes for multi-leg assets).
8. **Generic greybox pieces:** `SM_Park_Path_Walk_Str` (4.0 m, 2.6 m + curbs + verge, ports `(0,+2)→(0,−2)`), `SM_Park_Path_Walk_Curve_L/R` (90°, R = 6 m, arc 9.42 m; ports `(−3,+3)→(+3,−3)` for L, `(+3,+3)→(−3,−3)` for R), `SM_Park_Path_Ramble_Str` (4.0 m, 1.8 m + rock edging), `SM_Park_Path_Ramble_Curve_L/R` (90°, R = 4 m, arc 6.28 m, same port layout as walk curves), `SM_Park_Junction_T` (arms N/E/S, port centres radius 5.9 m from origin, 2.6 m asphalt width), `SM_Park_Junction_Y` (arms N/SE/SW, port radius 5.9 m, 2.6 m width). Generic junctions are asphalt-only hub+fillet pads with 0.9 m overlap pads; curbs stop before the hub port. Hide 0.15–0.2 m overlaps when snapping pieces.

---

## 5. Palette, textures and atlas plan

**Kit = 12 named materials. Demo active = 10** (Option A: `MAT_Park_Sign` and `MAT_Park_Skyline_Card` are kept out of the demo assembly and reported in `deferred_dressing`).

| Material | Intent | Base map | Normal | UV0 tile / px per m | PBR (rough/metal) | COLOR_0 multiply? |
|---|---|---|---|---|---|---:|
| `MAT_Park_Asphalt` | drives + walks, damp grey; cream lane dashes via vertex colour | `asphalt.png` 1K reduced RGB | — | 3 m / 341 | 0.82 / 0.0 | **Yes** |
| `MAT_Park_PathDirt` | Ramble worn asphalt/dirt, leaf flecks | `pathdirt.png` 1K reduced RGB | — | 3 m / 341 | 0.90 / 0.0 | no |
| `MAT_Park_Grass` | terrain, skirts, grass shortcuts, leaf overlays | `grass.png` 1K reduced RGB (neutral light detail) | — | 4 m / 256 | 0.92 / 0.0 | **Yes** |
| `MAT_Park_Rock` | schist boulders, outcrops, rock step | `rock.png` 1K reduced RGB | `rock_n.png` 512 indexed | 3 m / 341 | 0.86 / 0.0 | no |
| `MAT_Park_Stone_Block` | curbs, walls, arch, bridge abutments, Bethesda, paving | `stone.png` 1K reduced RGB ashlar | `stone_n.png` 512 indexed | 3 m / 341 | 0.84 / 0.0 | no |
| `MAT_Park_Iron` | black cast iron, white bridge enamel, cream lantern panes | `iron.png` 1K×512 indexed atlas | — | 2 m / 512 black region | 0.50 / 0.72 | no |
| `MAT_Park_Wood` | bench slats (2 tones), split-rail, boat planks | `wood.png` 512 indexed 2×2 atlas | — | per-atlas region | 0.78 / 0.0 | no |
| `MAT_Park_Foliage` | alpha-CLIP cutout atlas, two-sided | `foliage.png` 2048 indexed RGBA, 1-bit alpha | — | cell 512 px / 2 m = 256 px/m nominal | 0.85 / 0.0 | no |
| `MAT_Park_Bark` | trunks, branches, roots, log | `bark.png` 512 reduced RGB | — | 1.5 m / 341 | 0.90 / 0.0 | no |
| `MAT_Park_Water` | opaque lake patch, fake reflection | `water.png` 512 reduced RGB | `water_n.png` 512 truecolor | 4 m / 128 (ripple normal) | 0.22 / 0.0, emission tint 0.12 | no |
| `MAT_Park_Sign` | generic sign faces, banner, bin/hydrant/cart paint | `sign.png` 1024 indexed atlas | — | per-atlas region | 0.62 / 0.0 | no |
| `MAT_Park_Skyline_Card` | opaque far-city massing facade | `skyline.png` 1024 indexed facade | — | 6 m tile / 171 | 0.90 / 0.0 | no |

- **Texture pool:** 15 unique maps = **52.0 MB raw RGBA8 equivalent** (foliage 16 MB, other 1K base maps 4 MB each, 512 maps 1 MB; normals measured at RGBA8 too); limit ~60 MB. Actual GPU compressed footprint is much smaller.
- **PNG encoding:** base-colour maps are 24-level-per-channel reduced RGB (smooth gradients, small files); foliage/sign/skyline and 512 normal maps are indexed PNG (216-colour cube or binary-alpha palette). All colour maps are sRGB; normal maps are Non-Color. No 4K. The only 2K map is `foliage.png`; reason: 16 cutout sprites (2 boughs + 1 whole-tree impostor per species, 1 dead twig + 1 dead impostor, 4 bush + 4 groundcover sub-sprites) need 512 px sprites to stay readable at 30 km/h; all tree GLBs still stay well below 3 MB with the indexed binary-alpha encoding, so no 1K fallback was needed.
- **UV0:** opaque/world surfaces meet 256–341 px/m by construction (see tile table). Atlas-mapped props use their atlas region; foliage cells are 512 px per nominal 2 m. UV0 tiles outside 0–1 for tiling materials.
- **UV1 (`UV_Lightmap`):** every exported visual mesh has a second UV layer packed 0–1 non-overlapping by Smart UV Project + Pack Islands (margin 1–2%); QA raster check at 128² found zero out-of-range vertices and zero overlap above 1% on any asset. Materials never sample UV1. LOD1 cards do have UV1 too (they are separate meshes), but do not lightmap LOD1. No UV1 on UCX.

### 5.1 Atlas regions (Blender UV, v up, bottom-left origin)

**`MAT_Park_Iron`** (`iron.png`, 1024×512): `black` (0.00, 0.00, 0.50, 1.00) tileable dark cast iron with tiny rust flecks; `white` (0.50, 0.00, 0.75, 1.00) cream-white enamel with chips + dark iron showing (Bow Bridge, railings, arch ribs); `glass` (0.75, 0.00, 1.00, 1.00) opaque frosted ivory pane with dark leading (lanterns).

**`MAT_Park_Wood`** (`wood.png`, 512×512, 2×2): `light` (0, 0.5, 0.5, 1) honey oak bench; `weathered` (0.5, 0.5, 1, 1) grey-brown bench; `splitrail` (0, 0, 0.5, 0.5) grey weathered fence/rail; `boat` (0.5, 0, 1, 0.5) pale painted boat planks with green gunwale trim.

**`MAT_Park_Sign`** (`sign.png`, 1024², top-left px → UV computed in `params.SIGN_REGIONS`): `info_panel` (20,20)-(500,340) "THE RAMBLE" map panel with braille-like dash rows; `blank_cream` (520,20)-(740,300); `banner_ramble` (760,20)-(1000,500) "PARK / AUTUMN / IN THE RAMBLE / LOOP TRAIL" with leaf glyphs; finger boards at (20,360)-(380,420) "THE LAKE", (20,440)-(380,500) "RAMBLE PATH", (20,520)-(380,580) "BOW BRIDGE"; `paint_green` (20,620)-(260,900) mesh-grid bin green; `paint_red` (280,620)-(420,900) hydrant red; `cart_yellow` (440,540)-(700,700), `cart_red` (440,720)-(700,800), `cart_cream` (440,820)-(700,900); `cart_sign` (720,540)-(1000,660) "HOT DOGS"; `plaque` (720,700)-(1000,820) "THE PARK". No real brands, businesses or copied artworks. Text is generic bitmap capitals drawn procedurally.

**`MAT_Park_Foliage`** (`foliage.png`, 2048², 4×4 grid of 512 px cells; `params.FOLIAGE_CELLS` gives `(col,row_from_top)` → UV via `cell_uv`/`subcell_uv`):

| Row (top→bottom) | Col 0 | Col 1 | Col 2 | Col 3 |
|---|---|---|---|---|
| 0 | `oak_gold` bough | `oak_amber` bough | `oak_lod1` whole tree | `elm_olive` bough |
| 1 | `elm_yellow` bough | `elm_lod1` whole tree | `orn_red` bough | `orn_orange` bough |
| 2 | `orn_lod1` whole tree | `conifer_dark` bough | `conifer_lit` bough | `conifer_lod1` whole pine |
| 3 | `dead_twig` bough | `dead_lod1` whole tree | `bush_2x2` (4 shrub sprites) | `ground_2x2` (fern, grass A, grass B, reeds) |

- Alpha is binary cutout index 0; `MAT_Park_Foliage` connects Image Alpha → Math `GREATER_THAN 0.5` → Principled Alpha, exported as glTF `alphaMode: MASK`, default cutoff 0.5, `doubleSided: true`. No alpha blend, no translucency/SSS, no foliage normal map. Foliage density is intentionally generous; if far mips thin out in UE, enable Dither Mip / adjust mip bias, not translucency.
- Tree LOD0: 5 intersecting bent 4-quad cards (40 tris) mapped to bough cells (broadleaf), or 5 radial whole-pine cards mapped to `conifer_lod1` for the conifer, plus a tube trunk and primary/secondary/tertiary branches (trunk+branches 428–580 tris; total LOD0 468–620 tris — far under the 2,500 limit). `_LOD1` is a single 2-triangle upright card mapped to the species' whole-tree cell, wider than tall enough to include trunk/root silhouette; card lies in local XZ plane facing local −Y.
- Variants: 4 per living species differ by deterministic branch seed, branch reach/twist, bough cell mix, cardyaw/tilt/roll and uniform placement scale. The dead tree is a single variant with 3 twig cards. Bushes: 5 cards (2×2 quads) from `bush_2x2` + 3-sided twig cage, 34 tris. Groundcover: 3 crossing cards.

---

## 6. Asset catalogue, budgets and scope

- **Generated demo base** (inside `park_demo_slice.glb` only): `SM_Park_Demo_Terrain` 3,838 tris (budget counts terrain+paths = **8,890 tris ≤ 20,000**), `SM_Park_Demo_Path_Drive` (P01 + 2 stubs), `_Path_Walk` (P02 + P04), `_Path_Ramble` (P03), `_Apron_J1`, `_Apron_J2`. Collision included as `UCX_SM_Park_Demo_*` (99 terrain + 75 path/curb + 2 apron hulls). Demo GLB = 2.43 MB, never includes props.
- **8 generic path pieces:** `Path_Walk_Str` (52), `Path_Walk_Curve_L/R` (130), `Path_Ramble_Str` (76), `Path_Ramble_Curve_L/R` (116), `Junction_T` (27), `Junction_Y` (27) — all ≤ 400 tris.
- **Hardscape:** Lamppost A/B 466/530 (≤800), Bench A/B 228 (≤400), Picket straight 80 / curve 72 (≤80), Hoop 148, SplitRail 60, Retaining Wall straight 36 / corner 72 (≤120), Bollard 112, Info sign 84, Direction fingerpost 172, TrashCan 138, Hydrant 224, StoneBridge_BowBridge 2,080 (≤9k, hero 6 MB cap), Arch_Stone_Rustic 732 (≤3.5k), Bethesda_Terrace_Arcade 1,724 (≤8k, simplified backdrop), StoneCoping 24, RockStep 40, VendorCart_HotDog 484 (≤1.2k).
- **Nature:** 17 trees (Oak Large V1–V4 13.2–15.4 m, Elm Medium V1–V4 9.4–11.5 m, Ornamental Small V1–V4 4.6–5.8 m, Conifer V1–V4 9.0–11.6 m, Dead 7.8 m), LOD0 468–620 tris, LOD1 2 tris, trunk+branches ≤ 580 (<900). Bushes 4×34, Fern/GrassTuft A/B/Reeds 12 each. Rocks: 6 schist variants (`Rock_Schist_01..04` 320 tris, `_05/06` 1,280 tris; within 300–1,400 budget), integrated `RockCluster_Ramble` 2,240 tris / 4 overlapping schist masses / 4 UCX hulls. FallenLog 156, LeafLitter patches A/B/C 24 each, LeafHeap 51, RootHeave 148 (overlay budget raised to 200 as an overlay, no external limit specified). Rowboat 204 (≤700, optional included).
- **Water:** `SM_Park_Water_Plane` 50 tris, lake-shaped patch (world outline origin at 38.5,−24.5, placed at waterline −0.12), no collision.
- **Border/skyline:** PerimeterWall A/B 60/184, Park_Gate_Entrance 1,028, Skyline_Card_01..04 72–84 (≤1.5k each; geometry has 72–84 tris, opaque stepped massing, no interiors/alpha).
- **Bow Bridge** details: 18.0 m deck, 3.2 m wide, arch rise 0.42 m, 2 materials (`MAT_Park_Iron` white swatch + `MAT_Park_Stone_Block` abutments), 2,080 tris, 16 UCX hulls (6 deck chunks, 8 rail barriers, 2 abutment groups). Origin at approach deck elevation (z=0 at deck ends, centre +0.42 m); placement at mid-span z=0.45, scale y = bridge span/18.0.
- **Arch_Stone_Rustic:** 4.5 m wide × 3.12 m body + capstones (~3.25 m total) × 1.4 m deep; clear opening 1.60 m × 2.42 m (≥ 1.6 × 2.4 required). Piers are 0.80..2.25 m each side; 3 UCX hulls (left pier, right pier, top beam from z=2.41) leave the centre opening clear. Decorative voussoir ring has inner radius 1.26 m around (0, 1.52), which clears the 1.6×2.4 opening corner radius (1.20 m), so relief geometry does not enter the passable volume.
- **Kit unique visible geometry:** **34,561 tris** including all 17 LOD1 billboards (limit 150,000); 274 `UCX_*` hull objects are counted separately.
- **Demo assembled:** **79,863 visible tris** (8,890 base + 70,973 placed at preferred LOD) in **10 active material batches** — limits 180k tris / 10.

---

## 7. LOD / collision / placement rules

- **LOD rule in demo:** tree instance uses LOD0 when nearest path sample ≤ 30 m, else `_LOD1` (72 trees → 66 LOD0, 6 LOD1). All LOD1 cards' local −Y points at the nearest path sample (±0.18 rad yaw jitter on LOD0 only? yaw jitter applies to both; max 10°, safe for card facing).
- **Collision naming:** `UCX_<SM name>_NN`. If UE Interchange does not consume `UCX_` nodes from glTF as simple collision directly, enable the project's static-mesh collision import step and copy each `UCX_*` mesh as a convex/simple collision shape; never use complex-as-simple on foliage cards or water.
- **Colliders summary:** trees 1 trunk box (2.4× trunk radius, ~2.2 m tall); rocks 1 convex hull (cluster 4); bridge 16; arch 3; gate 4; walls 1–3; fences 1 thin barrier each (picket curve piece one convex arc hull); lamps 1 post box; benches 2 (seat/back); signs 1–3; cart 1; rowboat 1; path pieces 1 slab + 2 curb hulls (walk) or 1 slab (ramble).
- **Water boundary:** water is non-traversable; use `park_splines.json → water.boundary` and shoreline rocks/retaining walls/curbs as barriers. No UCX hull for the water plane; the terrain basin slopes under it.
- **Scatter rules (`pk_placement.py`):** deterministic seed 20261223. Trees: jittered 10.5 m grid, 7.4 m min spacing, excluded within corridor radius + 2.5 m, 1.8 m of water bodies, 2.2 m of shortcuts, 6.5 m of arch, 5.5 m of bridge mid-span, 8 m of gate; species weights vary by lake / Ramble / conifer zone; cap 72. Bushes: path-edge offsets outside corridor, avoid rocks/trees/lamps/benches/shortcuts/water. Rocks: cluster + opposing boulders at pinch, Ramble bank outcrops, arch flanks, lake-shore arc (−82°..128° on main ellipse, kept out of drive corridor), 3 lawn boulders. Leaf litter: 51 overlays on path edges (A/B/C), raised 1–7 cm with vertex-colour leaf tones. Reeds around lake ellipse; ferns/tufts at path shoulders. All scatter exceptions checked in QA (0 clearance violations).
- **Hazards overlays:** root heaves at the two P02 hazard anchors (across path, local X = lateral), leaf heap at P03 leaf anchor; rock pinch is formed by the integrated cluster + boulders; wet stone is data-only on the white bridge deck.

---

## 8. UE 5.9 WEB import contract

### 8.1 Coordinate conversion for placements

Authoring/JSON space is metres, Blender Z-up: `(x east, y north, z up)`, yaw about +Z from local −Y forward. GLBs are exported Y-up by Blender's standard exporter (Blender `(x,y,z)` → glTF `(x,z,−y)`). With Unreal Interchange's default glTF axis conversion (glTF +Z forward → UE +X forward, +Y up → +Z up, +X → +Y), an imported park asset has local forward = UE +X. Then authoring → UE world is:

```
UE_location_cm = 100 * (-y, x, z)          # rotate 90° in plan, scale m -> cm
UE_yaw_deg     = degrees(yaw_blender)      # same angle; local +X forward aligns with travel
UE_scale       = placement.scale           # usually 1 (trees 0.93..1.06 for LOD0/scatter variety)
```

For orientation-critical look tests, convert once with `(x,y,z)→(-y,x,z)*100`, yaw unchanged. If your Interchange version/import dialog produces a different root-axis convention, apply one global parent-space correction at the demo root and keep the same JSON scalar yaw/positions. `park_splines.json` stays in authoring space (same mapping). Bake the 90° plan rotation and 100× unit scale into the demo-root/build script, not into individual meshes.

### 8.2 Material remap (do not rely on per-GLB duplicate textures)

Import **one shared material set** keyed by `MAT_Park_*` (12 masters) and remap every imported GLB slot by material name. Do not auto-create 76 copies of the atlases. Texture import: BaseColor sRGB, Normal maps Non-Color, normal maps compressed (BC5/Normalmap, no sRGB); our normal maps are OpenGL/glTF +Y-up, so if importing outside Interchange's glTF conversion enable **Flip Green Channel** (UE uses DirectX normal convention). Textures live in `game/kit/park/textures/` and are embedded in the GLBs as PNG.

| Material | UE material setup |
|---|---|
| Asphalt, Grass | Principled-equivalent PBR; **multiply BaseColorTex by VertexColor** (COLOR_0). Asphalt roughness .82, Grass .92, metallic 0. Asphalt vertex colours encode damp darkening + cream lane paint. |
| PathDirt, Rock, Stone_Block, Iron, Wood, Bark, Sign, Skyline_Card | Standard opaque PBR masters, BaseColor sRGB, roughness/metallic from the palette table, ignore COLOR_0 (it is white on these meshes). Iron metallic .72 / rough .50. |
| Foliage | **Blend Mode = Masked**, two-sided ON, Opacity Mask = atlas alpha, clip 0.5, roughness .85, metallic 0. No Subsurface, no Two-Sided Foliage translucency, no alpha blend. Use the 2K atlas mips; if distant alpha thins, enable Dither Mip / lower mip bias instead of switching blend mode. |
| Water | **Opaque** surface, opacity 1, no Single Layer Water/translucency. BaseColor `water.png`, Normal `water_n.png` (strength ~0.4), roughness .22, metallic 0, subtle emissive sky tint (linear ~(0.10,0.20,0.24) × 0.12). On mobile disable SSR/Lumen; low roughness supplies a cheap baked-sky/specular sheen. |
| Sign, Skyline_Card | Opaque PBR, BaseColor sRGB, ignore COLOR_0. Sign/Skyline materials are only used on deferred/showcase dressing. |

### 8.3 Instancing, lighting, LOD and budgets

- **ISM/HISM:** group `placements[]` by `use_object` (or by asset + LOD preference) and create one HISM per group. 383 demo instances collapse into 10 active material batches at the material level; tree LOD1 instances use the `_LOD1` mesh. Placement JSON carries world, yaw, scale, chunk and source path anchor for re-derivation.
- **Tree LODs:** each tree GLB contains both `SM_Park_Tree_*` (LOD0) and `SM_Park_Tree_*_LOD1`. Configure LOD0 = card canopy mesh and LOD1 = `_LOD1` mesh on the same static mesh (or swap HISM mesh sets by distance). `_LOD1` is a single 2-triangle upright card; placement yaw already aims local −Y at the nearest path, so distance-cull with a ~55–70 m screen-size threshold. If camera-facing impostors are wanted, use a camera-facing WPO billboard material on the `_LOD1` mesh rather than rotating instances at runtime.
- **Lighting:** baked/static only. No Lumen, no Nanite, no dynamic GI. All render meshes carry `TEXCOORD_1` (`UV_Lightmap`, 0–1, non-overlapping); enable lightmap UVs on import / use UV channel 1, lightmap resolution 32–64 for terrain/paths/props, 16–32 for foliage/bushes, 64 for hero landmarks (or rely on vertex colours/light probes for foliage where masked cards would burn lightmap resolution). The demo is designed for a warm low sun + cool skylight; no lights are exported in GLBs. `park_kit.blend` preview lights are for QA only.
- **Water:** no collision hull; block traversal with shoreline geometry/spline boundary. Draw after opaque with default opaque queue.
- **Budget gates in UE (static, from this kit):** kit unique geometry 34,561 visible tris (150k budget); demo assembled 79,863 visible tris (180k), 10 active materials (10); texture pool 52 MB raw RGBA8 (60 MB), max 2048 (foliage only); GLBs ≤ 3 MB (hero ≤ 6 MB), demo slice 2.43 MB. 274 UCX objects add collision cost (8,518 hull tris total, tracked separately from visible tris) — merge/cull by chunk if needed.
- **No content outside palette:** do not add new materials/textures to the park kit; remap to these 12 masters. No characters, animations, vehicle traffic or road tiles are included.

---

## 9. QA and known bounds

- See `game/kit/park/qa_report.md` / `.json` for the full per-asset table (tris / budget, material slots, max texture, bounds, hull count, UV1 overlap, GLB bytes, n-gon/degenerate/non-manifold counts) and route/placement checks. Overall: **PASS**, 0 failures.
- QA renders: `renders/park_kit_contact_sheet.png` (76 assets), `renders/park_demo_topdown.png` (annotated loop), `renders/park_eye_walk.png`, `renders/park_eye_ramble_arch.png`, `renders/park_eye_lake_edge.png` (1.5 m eye height), `renders/park_foliage_lod0_vs_lod1.png`.
- **Art-detail notes:** materials are stylised procedural rasters, not scanned/hand-authored PBR; terrain is a 4 m constrained-Delaunay cut with vertex-colour blending (no splat-map textures); arch is a rustic rectangular portal with decorative voussoir relief rather than a curved barrel vault; conifer LOD0 uses five radial whole-pine cutout cards plus a modeled trunk/branch skeleton; demos exclude Sign/Skyline by design (Option A); the preview renders use Blender EEVEE and are not final golden-hour UE lighting.
- **Risks handled:** `park_demo_slice.glb` embeds 4 materials and measures 2.43 MB (< 3 MB). Normal maps were reduced to 512 indexed to hold this and the 60 MB pool. All six rock variants are within the 300–1,400 tri range (320 / 1,280 tris), and the Ramble cluster is 2,240 tris. Leaf-litter/heap/root-heave overlays use 3–12 cm raised opaque geometry, not depth-biased decals; use tiny world-position offsets or UE decal-free static placement and expect no z-fighting at 8–10 m chase distances.
