# dblab — Procedural Road Kit

Modular Manhattan-style street kit for **dblab** (UE 5.9 Web / WebAssembly + WebGPU, mobile tier).
Built procedurally in Blender 5.3.0 with Python (`bpy` data API); no downloaded assets, no brands.

- **Source of truth:** `params.py` (pure Python; geometry, paint, connectors and splines all read it).
- **Blender master:** `road_kit.blend` — 16 `SM_*` tile collections + `SPLINES` collection (28 editable Bezier curves), six materials, no cameras/lights.
- **Exports:** `../../exports/roads/SM_*.glb` (16 GLBs) and `../../exports/roads/splines/road_splines.json`.
- **Docs:** `../../docs/road-kit-spec.md`, `../../docs/asset-manifest.md`.
- **QA:** `qa_report.md`, `qa_report.json`, `renders/`.

## Rebuild from scratch

Run from `game/kit/roads/`:

```bash
# 1. Shared tileable texture sets (system python3 + numpy + macOS sips)
python3 scripts/gen_textures.py

# 2. Build road_kit.blend and export GLBs (--with-t includes the optional T-intersection; omit for 15 mandatory tiles)
/Applications/Blender.app/Contents/MacOS/Blender --background --factory-startup \
  --python scripts/build_road_kit.py -- --with-t

# 3. Export connectors / turning arcs / lane data from params.py
python3 scripts/export_splines.py

# 4. Automated QA (parses every GLB directly; exits non-zero on failure)
python3 scripts/qa_glb.py

# 5. QA renders from the exported GLBs (throwaway scene; never saves road_kit.blend)
/Applications/Blender.app/Contents/MacOS/Blender --background --factory-startup \
  --python scripts/qa_renders.py -- --samples 48
```

Current result: **PASS**, 16 tiles, 5,139 visual tris, 1,376 collision tris, 109 convex hulls.
Largest GLB: `SM_Road_Intersection_24x24.glb` at 2,391,296 bytes (limit 2,500,000).

## Files

| Path | Role |
|---|---|
| `params.py` | Cross-section, lane table, paint layout, corner/ramp constants, turn arcs, tile registry, budgets, texture sets, placement hints, UE import contract. |
| `scripts/gen_textures.py` | Deterministic numpy generators for the 18 shared maps (BaseColor sRGB, Normal OpenGL +Y, ORM = R:AO/G:Roughness/B:Metallic). |
| `scripts/roadlib.py` | Blender helpers: `MeshBuilder`, UV0 projection, UV1 `lightmap_pack`, vertex-colour attribute, six materials with glTF occlusion group, collision hull builders. |
| `scripts/build_road_kit.py` | Tile generators, ear-clipped corner sidewalk patches, lathe manholes, drain, potholes, collision hulls, `SPLINES`, blend save, per-collection GLB export. |
| `scripts/export_splines.py` | Writes `road_splines.json` (lane table, cross-section, connectors, per-tile splines, turn arcs, hazard zones, prop anchors, placement hints). |
| `scripts/qa_glb.py` | Standalone QA: budgets, material slots, texture dims, UV1 overlaps, UV0 density, boundary exactness, paint clearance, collision, seams, JSON. |
| `scripts/qa_renders.py` | Re-imports exported GLBs and renders QA views into `renders/`. |
| `textures/` | 18 source JPEGs (4 materials × 3 @ 1024², 2 paints × 3 @ 512²). |
| `renders/` | `01_straight_level_1p5m.png`, `02_straight_topdown.png`, `03_assembly_4tiles_topdown.png`, `04_block_chase_1p5m.png`, `05_pothole_closeup.png`, `06_props_topdown.png`, `07_tintersection_topdown.png`, `08_sidewalk_corner_topdown.png`. |
| `qa_report.md` / `qa_report.json` | Automated QA table and machine-readable results. |

## Tile set (16)

| Tile | Visual tris | Slots | Hulls | Notes |
|---|---:|---:|---:|---|
| `SM_Road_Straight_12x24_A` | 127 | 3 | 1 | 12 m carriageway, lane dashes, buffer hatch, green bike lane + glyph. |
| `SM_Road_Straight_12x24_B` | 156 | 3 | 1 | Double-white centre line, no-parking hatch, dashed bike buffer, green bike lane + glyph. |
| `SM_Road_Crosswalk_12x24` | 137 | 3 | 1 | 4 m zebra at S end (10 bars), 0.4 m stop bar upstream, green lane interrupted. |
| `SM_Road_Intersection_24x24` | 1378 | 3 | 54 | 4-way, one-way N-S southbound + E-W westbound, 4 crosswalks, 2 stop bars (N/E incoming), 4 corners with 2.5 m returns + ramps + tactile. |
| `SM_Road_TIntersection_24x24` | 718 | 3 | 31 | Optional tile, built: N arm meets E-W road, 3 crosswalks, 2 stop bars, 2 corners, continuous south sidewalk band. |
| `SM_Sidewalk_Straight_4x24` | 8 | 2 | 1 | Curb on local −X, 1% cross-slope (z 0.150 → 0.1885), expansion joints every 1.5 m in the concrete material. |
| `SM_Sidewalk_Corner_4x4` | 305 | 2 | 11 | 2.5 m curb return, 1.87 × 1.8 m ramp, 20 tactile domes. |
| `SM_Manhole_Cover_A` | 538 | 1 | 1 | Ø 0.82 m lathe cover, 5×5 waffle lugs, 36 mm relief. |
| `SM_Manhole_Cover_B` | 656 | 1 | 1 | Ø 0.82 m lathe cover, two raised rings + hub + 8 spokes, 38 mm relief. |
| `SM_StormDrain_A` | 108 | 1 | 1 | 1.2 × 0.5 m curb-side grate, curb side on local +X. |
| `SM_Pothole_A/B/C` | 168 each | 1 | 1 each | 2.4 m overlays, broken lip up to 45 mm, dark crater via vertex colour. |
| `SM_Pothole_A/B/C_Decal` | 168 each | 1 | 1 each | Low-relief (≈6 mm) opaque overlay variants, dark crater via vertex colour. |

## UE 5.9 Web / mobile tier contract (summary)

- **Shared texture pool:** after import, remap the six fixed material names to six shared UE material assets and delete the per-GLB embedded duplicates. Pool = **12 × 1K maps + 6 × 512 maps**, 0 × 2K, 0 × 4K in this kit.
- **Vertex colour:** `MAT_Asphalt` and `MAT_Concrete_Sidewalk` masters multiply Base Color by Vertex Color. All geometry carries white `COLOR_0`; pothole crater vertices are dark; tactile domes/plate are tinted warm yellow `(1.0, 0.78, 0.16)`.
- **Lighting:** all materials opaque, no emissive, no extensions; static bake only. UV1 = `UV_Lightmap` (packed, non-overlapping, not referenced by materials). Starting caps: 256² for 24 m tiles, 128² for the 4×4 corner, 64² for props. No Nanite, no Lumen.
- **Collision:** one object per convex hull, named `UCX_<TileName>_01…`; boxes, convex prisms and ramp wedges only. Road/prop hull tops are flush at z = 0; sidewalk boxes 0.15; ramp wedge top 0.16653.
- **District scale:** 24 m straights, single LOD (LOD0); a compact ~400 m loop is roughly 17 straight-equivalents. Tiles are instanced from six shared materials; no streaming variants or LOD chain needed.
- **Data:** `road_splines.json` (v1.1.0) is static local gameplay data; no network code. It includes `hazard_zones` (6 pothole trigger entries: offset, radius, origin_radius, relief), `prop_anchors` (manhole steam mounts, drain outlet), a T-intersection 24 × 22 footprint/offset hint and sidewalk-to-prop snap formulas (see spec §7.5–7.6).

See `../../docs/road-kit-spec.md` for the full contract, connector schema and extension guide.
