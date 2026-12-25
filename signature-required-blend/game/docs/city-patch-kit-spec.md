# City Patch Kit — placement & import contract (Stage 2 reference)

Source: `game/kit/citykit/` (v1.0.0, 13 assets, 646 visual tris) · Exports: `game/exports/citykit/`
QA: `game/kit/citykit/qa_report.md` (13/13 pass) · Previews: `game/kit/citykit/renders/` + `game/exports/citykit/previews/`
Status: **integrated into Unreal + `Lvl_City` on 2026-12-25** (see §0 for what was actually built; the checklists below are kept as reference).

## 1. What each asset is for

### 1.1 Sidewalk patches (close the dead-end strip)
The 32 closed arms use the 4-way `SM_Road_Intersection_24x24` tile (sidewalk approach strips end at 12 m) while the cap
building façade sits at 13.5 m and the asphalt cover only reaches 12.2 m → a bare 1.3 m strip + open sidewalk end faces.

- `SM_Sidewalk_DeadEnd_Apron_24x1_5` (12 tris, 1 hull): 24 m wide × 1.55 m deep concrete apron. Local origin at the arm
  edge centre; **local +Y points away from the intersection** (toward the cap façade); the slab spans local `y −0.05…1.50`,
  `x −12…12`; top rises 0.150 → 0.165 m (1 %), curb face across the road (x −6…6) reuses `MAT_Curb`.
  Collision box top = 0.15 m (same nominal curb step as sidewalk tiles; bike climbs it).
- `SM_Sidewalk_Patch_4x2` (12 tris): flat 4×2 m slab, top 0.15 m, for any small leftover sidewalk gap.

Placement (32 closed arms — same list as `CLOSED_ARMS` in `tools/ue/make_city_map.py`):
- Apron: position `(x + dx·12.0, y + dy·12.0, 0)`, yaw = direction of the closed arm: `N=0°, E=−90°, S=180°, W=90°`.
  (Blender yaw; in UE cm these become the same degrees on the StaticMeshActor yaw since the asset is exported Y-up→Z-up.)
- Remove nothing from the intersection tile; the apron overlaps the last 5 cm of the tile / asphalt cover (no z-fight: apron
  top is ≥ 0.15 m, cover is 6 mm, intersection sidewalk is 0.15–0.19 m).
- Existing invisible `DeadEndBarrier_*` collision can stay as a safety net.

### 1.2 Building patches (close the vertical slots beside caps and row gaps)
All building assets: **front façade at local y = 0 facing −Y**, body extends **+Y (depth 12 m)**, origin on ground at the
façade centre line. Collision = one `UCX` box (front face at y = 0, top at roof height).

| Asset | Front W × H | Depth | Use |
|---|---|---|---|
| `SM_Bldg_EndCap_28x12_Brick` | 28.0 × 16.6 m | 12 m | dead-end end-cap: covers the 24 m frontage + 2 m wings each side (5 brick bays, not mirrored) |
| `SM_Bldg_EndCap_24x12_Masonry` | 24.0 × 28.0 m | 12 m | dead-end end-cap: exact 24 m frontage, tall masonry (2 mirrored bays, no text) |
| `SM_Bldg_Infill_6x12_Brick` | 5.6 × 16.6 m | 12 m | narrow row-gap filler (1 brick bay) |
| `SM_Bldg_Infill_11x12_Brick` | 11.2 × 16.6 m | 12 m | mid row-gap filler (2 brick bays) |
| `SM_Bldg_Infill_16x12_Masonry` | 16.0 × 36.0 m | 12 m | tall infill for wide gaps / skyline massing |
| `SM_Bldg_PartyWall_8m` | 8.0 × 16.6 m × 0.5 m thick | — | brick slab with coping for slivers ≤ 8 m and exposed party walls |

Placement:
- **End caps:** replace or cover the 32 generic cap buildings. Put the asset origin at the cap façade line, i.e.
  `(x + dx·13.5, y + dy·13.5, 0)`, same yaw as the apron (`N=0°, E=−90°, S=180°, W=90°`). Pick `EndCap_28x12_Brick` for
  the lower brick rows, `EndCap_24x12_Masonry` where a taller block fits the skyline. Existing caps can be removed for that
  arm (or hidden) — either way the end cap fills the full 24 m tile frontage so no slots remain.
- **Row gaps:** compute gaps between building AABBs from `BUILD_INFO` (cell sides / perimeter rows) and pick the largest
  infill whose width fits; centre it in the gap with the front on the same façade line; use `PartyWall_8m` for gaps under
  1 m or to cover open sides/backs facing the street. Keep 0.0–0.05 m overlap into neighbours (no visible gap, avoids
  coplanar z-fight by burying 5–10 cm inside the neighbour wall).
- Heights: 16.6 m brick family matches the cap/row scale currently in the map; masonry 28/36 m matches `ny_buildings_set`
  tower scale. Party wall 16.6 m.

### 1.3 Construction ramps & props (rideable street furniture)
Collision is designed as rideable: ramp/kicker hulls are exact wedges matching the visual deck plane; deck top is flat.

| Asset | Deck | Top | Placement convention |
|---|---|---|---|
| `SM_Kit_Ramp_Construction_3m6` | 3.6 m wide × 4.2 m long, steel diamond plate + hazard lip | rises 0 → **0.90 m** over +Y (12.1°) | origin = low-end centre on ground; deck from local y 0 → 4.2 |
| `SM_Kit_Deck_Construction_4x4` | 4.0 × 4.0 m scaffold deck, plywood top, hazard ends | **0.90 m** flat | origin = centre at ground; place at `ramp high edge + 2.0 m` so the high edge meets the deck edge |
| `SM_Kit_Ramp_Kicker_2m4` | 2.4 m wide × 2.0 m long plywood kicker | rises 0 → **0.50 m** over +Y (14°) | origin = low-end centre; jump/hop ramp |
| `SM_Kit_Barricade_A` | 1.8 m wide A-frame | 1.0 m | origin bottom centre, boards face −Y |
| `SM_Kit_Barrel_Construction` | 0.64 m ⌀ × 1.02 m traffic drum | — | origin bottom centre |

Suggested set-piece (`Lvl_City`, 12 m road carriageway, lane along ±Y): ramp up at `y0`, deck at `y0 + 4.2 + 2.0`, ramp down
(same ramp rotated 180°) at `y0 + 4.2 + 4.0 + 4.2`; a kicker + barricades + barrels beside the bikes lane. Fits one 24 m
straight tile (assembly length 12.4 m). Leave ≥ 1.5 m clear beside parked cars. Barricades/barrels are collision boxes/prisms
so keep them at lane edges — do not block the only path.

## 2. Materials & UE import (Stage 2)

- Reuse road masters: `MAT_Concrete_Sidewalk`, `MAT_Curb` → remap to `/Game/SignatureRequired/Roads/Materials/MAT_*`
  and delete the embedded duplicate textures from each sidewalk GLB folder (same step as the road kit import).
- New citykit materials to create as simple opaque classic-lit UE materials (baseColor (+normal/ORM) + scalar rough/metal):
  - Buildings: `MAT_Bldg_Facade_Brick`, `MAT_Bldg_Facade_Masonry`, `MAT_Bldg_BrickWall` (BaseColor only, like `M_Brownstone`),
    flat `MAT_Bldg_Roof`, `MAT_Bldg_Cornice`.
  - Ramps: `MAT_Kit_SteelDeck`, `MAT_Kit_Plywood` (BaseColor + Normal + ORM), `MAT_Kit_Hazard` (BaseColor),
    flat `MAT_Kit_YellowSteel`, `MAT_Kit_DarkSteel`, `MAT_Kit_OrangePaint`, `MAT_Kit_WhitePaint`.
- All GLBs are opaque, no glTF extensions, textures ≤ 1K (512 for kit ramps, 256–888 for façades); no Nanite/Lumen data.
- Import paths: `/Game/SignatureRequired/CityKit/{Sidewalk,Ramps,Buildings}/<SM_Name>` (or fold road-family pieces into `Roads/`).
- `MAT_Bldg_Facade_Brick` is 256×768 stretched over 5.6×16.6 m (matches its native aspect); `MAT_Bldg_Facade_Masonry`
  384×888 over 16×36 m; brick wall tile = 4 m; keep texture wrap = repeat for façades (bays > 1) and brick walls.
- Budgets on import: total visuals 646 tris / 13 assets; textures new = 10 files (~0.35 MB source JPG). Cook delta expected
  well under 1 MB + 2 sidewalk GLBs' shared textures.

## 3. Stage 2 checklist (do not run until assets are approved)

1. Import citykit GLBs to `/Game/SignatureRequired/...`; remap materials (road masters + new citykit ones).
2. `make_city_map.py`: add `build_dead_end_infill()` (apron + endcap per `CLOSED_ARMS`, replacing generic caps), a gap-fill
   pass for `BUILD_INFO` row gaps using infill/party wall, and a `build_construction_zones()` pass placing ramp sets on
   straight tiles (ramp+deck+ramp and kicker + dressing).
3. Rebuild `Lvl_City`, check actor count / draw calls, test rideability on the 0.90 m ramp + deck + drop.
4. Cook + Wasm + headless Chrome screenshots at dead ends; verify 60 fps and package delta.

## 0. What was actually built (2026-12-25)

- Imported to `/Game/SignatureRequired/CityKit/{Sidewalk,Ramps,Buildings}/<name>/StaticMeshes/<name>`; materials in
  `CityKit/Materials` (`M_Bldg_*`, `M_Kit_*`) + textures in `CityKit/Textures`; sidewalk meshes remap to road
  `MAT_Concrete_Sidewalk`/`MAT_Curb`; embedded duplicate textures deleted.
- `make_city_map.py`: `build_dead_end_covers()` adds 32 `DeadEndApron_*` (placed at `x + dx·12`, yaw `DEAD_END_YAW[d]`)
  + 8 `DeadEndCornerFill_*`; `build_boundary_dressing()` replaces all `Cap_*` with 32 `DeadEndEndCap_*` at `x + dx·13.5`
  (grid arms → `SM_Bldg_EndCap_28x12_Brick`, ring arms → `SM_Bldg_EndCap_24x12_Masonry`) and drops the `Corner_*` towers;
  `build_construction_zones()` places **13 zones** (7 actors each, 91 Zone actors) on clear sidewalks, one per
  distinct clear straight, spread across the city: centre loop L2S1 side −1; outer loops L0S1 −1, L1S1 −1, L3N0 +1,
  L4W1 −1 (one per outer block; L1 fell back to the south side); outer ring quarters R00, R12, R24, R36 side +1; connector avenues C00, C04,
  C08, C12 side +1. Each is ramp up → 4×4 deck → ramp down, plus barricade + 2 barrels in the parking lane and a
  kicker on the opposite sidewalk where clear.
- `audit_city_patch.py`: closed arms=32, missing=0, 16 brick + 16 masonry endcaps, zones=13 (complete, min spacing
  35.8 m), 1924 actors total (1919 static meshes).
- The infill modules (`SM_Bldg_Infill_*`, `SM_Bldg_PartyWall_8m`) are imported and available but **not placed yet** —
  the 13:04 full-width cell rows plus the endcaps left no street-visible gaps in the screenshots, so no gap-fill was
  applied; drop them in if a later audit finds a sliver.

