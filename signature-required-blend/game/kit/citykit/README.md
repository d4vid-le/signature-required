# dblab citykit — city patch kit (sidewalk patches, building infill, construction ramps)

Version 1.0.0 · Blender 5.3.1 · target UE 5.9 Web (WebGPU / mobile tier, 2 GB wasm cap)
Source of truth: `params.py` + `scripts/build_citykit.py` · Exports: `game/exports/citykit/`

Purpose: patch the visible holes in `Lvl_City` (dead-end strips, façade gaps/slivers) and add construction-ramp
props that sit on the street. **Imported into Unreal and placed in `Lvl_City` on 2026-12-25** — see `game/docs/city-patch-kit-spec.md` §0. All geometry is authored in metres, Z-up, forward −Y, origin on the ground.

## Asset list (14 assets, 658 visual tris total)

| Export (`game/exports/citykit/…`) | Category | Tris | Hulls | Mats | Size (m, Blender X×Y×Z) | GLB KB | Notes |
|---|---|---:|---:|---:|---|---:|---|
| `sidewalk/SM_Sidewalk_DeadEnd_Apron_24x1_5.glb` | sidewalk | 12 | 1 | 2 | 24.0 × 1.55 × 0.166 | 1357 | fills the 12 → 13.5 m gap across a closed arm (y −0.05…1.5 local, +y toward the façade); curb face across the road, 0.150→0.165 top, reuses `MAT_Concrete_Sidewalk` + `MAT_Curb` |
| `sidewalk/SM_Sidewalk_Patch_4x2.glb` | sidewalk | 12 | 1 | 2 | 4.0 × 2.0 × 0.06 | 1357 | flat 4×2 m slab, top z = 0.15; generic filler |
| `sidewalk/SM_Sidewalk_CornerFill_2x2.glb` | sidewalk | 12 | 1 | 2 | 2.0 × 2.0 × 0.06 | 1357 | corner pocket slab for two-arm dead-end corners (top 0.149, 1 mm under the apron curb); 8 placed |
| `ramps/SM_Kit_Ramp_Construction_3m6.glb` | ramp | 26 | 1 | 4 | 3.72 × 4.2 × 0.90 | 153 | diamond-plate steel ramp, 3.6 m wide deck × 4.2 m long, **0.90 m rise** (12.1° / 21.4 %), hazard-striped footing lip, yellow steel side cheeks; UCX wedge top = deck plane (rideable) |
| `ramps/SM_Kit_Deck_Construction_4x4.glb` | ramp | 164 | 1 | 5 | 4.0 × 4.0 × 0.90 | 223 | scaffold deck, top **0.90 m** (matches ramp rise), plywood top with hazard end borders + steel side borders, yellow legs/beams/rails; UCX box top 0.90 (hop off any side) |
| `ramps/SM_Kit_Ramp_Kicker_2m4.glb` | ramp | 28 | 1 | 4 | 2.5 × 2.0 × 0.50 | 213 | plywood launch kicker, 2.4 m wide × 2.0 m long, **0.50 m rise** (14°), hazard lip + steel nose; UCX wedge top = deck |
| `ramps/SM_Kit_Barricade_A.glb` | prop | 72 | 1 | 3 | 1.8 × 0.6 × 1.0 | 53 | A-frame barricade, two hazard boards, yellow legs, dark feet |
| `ramps/SM_Kit_Barrel_Construction.glb` | prop | 180 | 1 | 3 | 0.64 × 0.64 × 1.02 | 17 | 12-sided traffic drum, orange body + 2 white bands + dark base (no textures) |
| `buildings/SM_Bldg_Infill_6x12_Brick.glb` | building | 24 | 1 | 4 | 5.92 × 12.34 × 16.7 | 111 | solid red-brick walk-up (1 bay), 16.6 m tall; front at y = 0 facing −Y, body extends +Y 12 m |
| `buildings/SM_Bldg_Infill_11x12_Brick.glb` | building | 26 | 1 | 4 | 11.52 × 12.34 × 16.7 | 111 | 2-bay brick walk-up (same bay texture, no mirroring) |
| `buildings/SM_Bldg_Infill_16x12_Masonry.glb` | building | 24 | 1 | 4 | 16.32 × 12.34 × 36.1 | 140 | masonry high-rise infill, 36 m tall, 16 m frontage |
| `buildings/SM_Bldg_EndCap_24x12_Masonry.glb` | building | 26 | 1 | 4 | 24.32 × 12.34 × 28.1 | 140 | full-frontage dead-end block, 2 mirrored masonry bays, 24 m wide × 28 m tall |
| `buildings/SM_Bldg_EndCap_28x12_Brick.glb` | building | 32 | 1 | 4 | 28.32 × 12.34 × 16.7 | 112 | wide dead-end block, 5 brick bays (28 m covers the 24 m frontage + 2 m wings), 16.6 m tall |
| `buildings/SM_Bldg_PartyWall_8m.glb` | partywall | 20 | 1 | 2 | 8.0 × 0.5 × 16.6 (+coping) | 40 | brick party-wall slab 8 m × 16.6 m × 0.5 m with stone coping, brick tiled both sides |

Budgets (`params.BUDGETS`): sidewalk ≤ 600, ramp ≤ 500, prop ≤ 400, building ≤ 400, partywall ≤ 100 visual tris.
QA (`scripts/qa_glb.py`): **14/14 pass** — no glTF extensions, all opaque, textures ≤ 1024 (steel/plywood/hazard 512;
facades 256×768 / 384×888 / 512²; road sidewalk textures reused at 1024), every GLB carries one `UCX_*` hull.

## Materials

- **Road palette reuses** (identical names/textures → remap to the existing road masters in Stage 2):
  `MAT_Concrete_Sidewalk`, `MAT_Curb` (from `game/kit/roads/textures/`).
- **New textured** (`textures/`): `MAT_Bldg_Facade_Brick`, `MAT_Bldg_Facade_Masonry`, `MAT_Bldg_BrickWall` (BaseColor only, like the
  city classic mats), `MAT_Kit_SteelDeck` (BaseColor + Normal + ORM), `MAT_Kit_Plywood` (Base + Normal + ORM),
  `MAT_Kit_Hazard` (BaseColor only).
- **New flat** (Principled factors, no textures): `MAT_Bldg_Roof`, `MAT_Bldg_Cornice`, `MAT_Kit_YellowSteel`,
  `MAT_Kit_DarkSteel`, `MAT_Kit_OrangePaint`, `MAT_Kit_WhitePaint`.
- Building textures are **derived crops** from the existing CC-BY city atlases already in the project:
  `MAT_Bldg_Facade_Brick` from `ny_buildings_set` (99.Miles, red-brick townhouse façade, flipped so cornice is at top);
  `MAT_Bldg_Facade_Masonry` from `ny_buildings_set` (masonry high-rise façade);
  `MAT_Bldg_BrickWall` from `lenox_brownstones` (hamma085, red brick field). Attribution carried over from the existing manifest.
- Ramp textures are generated procedurally by `scripts/gen_textures.py` (no external downloads).

## Rebuild / QA

```bash
K="game/kit/citykit"
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P $K/scripts/gen_textures.py   # textures (crops + procedural)
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P $K/scripts/build_citykit.py  # GLBs + citykit.blend + build_stats.json
python3 $K/scripts/qa_glb.py                                                                          # qa_report.json / qa_report.md, exit 0
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P $K/scripts/qa_renders.py     # renders/ composite shots (Cycles)
```

`scripts/qa_renders.py` builds composite scenes from the exported GLBs + the real road tiles (`game/exports/roads/`)
and writes `renders/01a_deadend_street.png`, `01b_deadend_high.png`, `02a_ramp_kit_street.png`, `02b_ramp_kit_high.png`,
`03a_building_row.png`, `03b_building_row_wide.png`, `04_parts_sheet.png`.
A copy of the key shots is in `game/exports/citykit/previews/`.

## Placement contract (for Stage 2 map work — not done yet)

- **Dead-end apron**: place at the closed arm's tile edge, i.e. **12 m from the intersection centre**, with local +Y pointing
  away from the intersection. Yaw: `N = 0°`, `E = −90°`, `S = 180°`, `W = 90°` (same helper as `DEAD_END_YAW` in
  `make_city_map.py`, but note the cover/road kit maps its closed arm to local +Y in glTF, unlike the UE-mirrored cover).
  Its curb face overlays the last 5 cm of the intersection tile and the asphalt cover; the slab top runs 0.150 → 0.165 m,
  ending at the cap façade line (13.5 m). Collision top = 0.15 m (bike climbs it with the existing 24 cm step-up).
- **End-cap building**: place its origin at the façade line **13.5 m from the intersection centre** (replacing the generic cap
  asset) with the same yaw; front faces the intersection, 12 m of building extends behind the façade.
  `SM_Bldg_EndCap_28x12_Brick` covers the full 24 m frontage + 2 m wings either side; `SM_Bldg_EndCap_24x12_Masonry` is
  exactly 24 m and 28 m tall. Collision: one box from z = −0.5 m to the roof.
- **Infill / party wall**: same convention (front y = 0 facing −Y, body +Y). Place in row gaps computed from `BUILD_INFO`
  bounds; widths 5.6 / 11.2 / 16.0 m; party wall plugs ≤ 8 m slivers; heights 16.6 m (brick family) / 36 m (masonry infill) / 28 m (masonry end-cap).
- **Ramps**: ramp origin is the **low-end centre on the ground** (`+Y` uphill, deck from y = 0 → 4.2 m, top 0 → 0.90 m).
  The 4×4 deck origin is its **centre** at ground level (top 0.90 m); place it at `ramp top edge + 2.0 m` to meet the ramp
  flush. Rotate a second ramp 180° for the down-ramp (place its origin `deck far edge + 4.2 m`). Kicker origin = low-end centre
  (0 → 0.50 m over 2.0 m). Barricade/barrel origin = bottom centre; barricade front faces −Y.
- **Collision**: all hulls are `UCX_<name>_01` inside each GLB (convex wedge for the ramps/kicker, boxes for decks/buildings/
  sidewalk/props, 12-gon prism for the barrel). The bike's step-up handles the 0.15 m sidewalk curb; ramps are smooth (< 25 % grade).

## Known limits / notes

- The brick façade bay texture repeats across wide pieces (11 m = 2 bays, 28 m = 5 bays); the masonry end-cap mirrors its two
  bays. No mirrored text (brick bays are not flipped).
- Building sides/backs use one plain brick tile (4 m repeat); roofs are a flat dark tone (no parapet geometry besides the
  front cornice).
- Sidewalk GLBs embed the 1024 road textures (same convention as the road kit → 1.36 MB each on disk); in UE remap
  `MAT_Concrete_Sidewalk`/`MAT_Curb` to the existing road masters and delete the embedded duplicates.
- No UV1 lightmap channel is authored (dynamic sky lighting in the city map); add a lightmap UV pack in UE if baked lighting is ever enabled.
