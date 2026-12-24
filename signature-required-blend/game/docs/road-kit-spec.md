# dblab — Road Kit Specification

Version 1.1.0 · kit `dblab-road-kit` · Blender 5.3.0 · target UE 5.9 Web (WebAssembly + WebGPU, mobile tier).

v1.1.0 is a data/docs update (no geometry or GLB changes): `road_splines.json` adds `hazard_zones` (pothole trigger volumes), `prop_anchors` (manhole steam mounts, drain outlet), a T-intersection footprint/offset placement hint, and sidewalk-to-prop snap rules.

Source files: `game/kit/roads/` · Exports: `game/exports/roads/` · Manifest: `game/docs/asset-manifest.md`.

---

## 1. Conventions

- **Units:** metres, 1:1. **Axes (tile-local):** forward `−Y`, up `+Z`, rider's right `−X`. Right-handed.
- **Origin:** ground centre of the tile; `z = 0` is the road surface. All transforms applied (rotation 0, scale 1).
- **Edges:** `N = +Y`, `S = −Y`, `E = +X`, `W = −X`.
- **Collections in `road_kit.blend`:** one `SM_<TileName>` collection per GLB containing visual mesh `SM_<TileName>` plus `UCX_SM_<TileName>_NN` collision hulls; all editable splines live in `SPLINES` (not exported to GLB). No cameras, lights, empties or simulations.
- **GLB:** glTF 2.0 binary, Y-up (`export_yup=True`), one GLB per tile, `export_apply=True`, Principled-only materials, opaque, no extensions.
- **Design language:** stylised-realistic, readable at 30 km/h, neutral black/white/road palette with a muted bike-lane green and warm-yellow tactile accents. No brands, no real-world logos.

### 1.1 Road tiles vs sidewalk tiles (constraint resolution)

Road straights and crosswalk tiles are **12 m carriageway modules** (`x ∈ [−6, 6]`, `y ∈ [−12, 12]`), carrying only road + paint (`Asphalt`, `White`, `Green` = 3 slots). Sidewalk modules are separate 4 × 24 m tiles placed at `x = ±8`, whose curb face sits at `x = ±6`, completing the corridor to the building line at `x = ±10`. Baking sidewalks into straight road tiles would require five material slots and violate the three-slot cap.

The 24 × 24 intersections include their corner sidewalks and approach strips because they are intrinsic to the junction. Their curb/ramp/tactile faces use the `MAT_Concrete_Sidewalk` slot (using `MAT_Curb` would be a fourth slot); standalone sidewalk tiles use `MAT_Curb` for curb faces, tuned to the same concrete family.

### 1.2 Palette / marking decisions

- Fixed palette: `MAT_Asphalt`, `MAT_RoadPaint_White`, `MAT_RoadPaint_Green`, `MAT_Concrete_Sidewalk`, `MAT_Curb`, `MAT_CastIron_Steel`. Max 3 slots per tile.
- The palette has no yellow, so `Straight_B` is the **double-white + no-parking hatch + dashed bike buffer** variant (confirmed decision). No seventh material was added.
- E-W traffic is **one-way westbound (`−X`)** (confirmed decision): the canonical N-S cross-section rotated −90°. N and E edges are incoming; S and W edges are outgoing. N-approach car left-turn arcs exit E against the one-way and are tagged `flow: "counter"`.

---

## 2. Street cross-section (single source of truth: `params.py`)

Canonical N-S orientation (traffic flows toward −Y):

| Element | Range (x, m) | Width | Centre | Notes |
|---|---|---:|---:|---|
| Bike lane | −6.0 … −3.8 | 2.2 | −4.9 | green field −5.88…−3.90, white edge lines 0.10 m at each side |
| Buffer | −3.8 … −3.0 | 0.8 | −3.4 | diagonal white hatch, band −3.74…−3.06 |
| Car lane 1 | −3.0 … +0.2 | 3.2 | −1.4 | right-hand lane, one-way forward |
| Car lane 2 | +0.2 … +3.4 | 3.2 | +1.8 | left-hand lane, one-way forward |
| Parking / loading | +3.4 … +6.0 | 2.6 | +4.7 | solid white parking line at x = 3.40 |
| Sidewalk | ±6.0 … ±10.0 | 4.0 | ±8.0 | separate 4 × 24 m tile; building line at x = ±10 |

- **E-W rotation −90°:** `(x, y) → (y, −x)`; lane offsets become `y = −x`: bike `+4.9`, car1 `+1.4`, car2 `−1.8`, parking `−4.7`.
- **Curb:** 0.15 m high, 0.15 m top width; vertical face to z = 0.12, 45° bevel to z = 0.15 (0.03 m), flat top to the inner edge.
- **Sidewalk:** top at `z = 0.15` at the curb top inner edge, 1% cross-slope toward the curb, rising to `z = 0.1885` at the building line. Collision boxes use a nominal top at `z = 0.15`.
- **Expansion joints:** every 1.5 m along Y, carried by `MAT_Concrete_Sidewalk` BaseColor/Normal/ORM. The concrete texture covers 2.0 m (U) × 3.0 m (V); joints sit at V = 0 and 0.5 (every 1.5 m) plus a longitudinal joint at U = 0.5 (every 1.0 m across).

### 2.1 Paint layers

- Green paint top at `z = +0.002`; white paint on asphalt at `+0.002`; the bike glyph sits on the green field at `+0.004` (white-on-green overlap only, 2 mm apart; no coplanar paint).
- All paint is inset from tile borders: minimum 0.100 m from N/S ends; curb-side bike line ends at x = −5.98 (0.020 m from the road/sidewalk seam). QA minimum paint border clearance: straights 0.020 m, intersection/T 0.550 m.
- **Lane dashes:** 3 m dash / 9 m gap at x = 0.20 (0.12 m wide). Two dashes per 24 m tile at `y ∈ [−11, −8]` and `[1, 4]` (1 m clear at both ends, 12 m period wraps seamlessly across tiles).
- **Buffer hatch:** y = x + c stripes, 0.10 m perpendicular width, c pitch 1.2 m, x band −3.74…−3.06.
- **Dashed buffer (B):** stripe groups gated by `(y + 12) mod 1.5 < 0.75` (0.75 m active per 1.5 m period).
- **Bike glyph:** centred at (−4.89, 0); 2 wheel rings Ø 0.46 m + 0.06 m stroke, frame tubes 0.055 m, handlebar and saddle; 14-segment rings.
- **Straight B extras:** double-white lines x ∈ [0.05, 0.15] and [0.25, 0.35] (solid, full length); no-parking hatch band x ∈ [3.55, 3.95], stripes 0.08 m wide at 0.90 m pitch, plus the solid parking boundary line.
- **Crosswalk tile:** 10 zebra bars 0.60 m wide × 4.0 m long, 0.60 m gaps, x start −5.70 (11.4 m total, 0.30 m margins), y ∈ [−11.6, −7.6]; stop bar 0.40 m wide at y ∈ [−7.1, −6.7] across car lanes only (x ∈ [−3.0, 3.4]); green lane/edges end at y = −6.4, buffer at −6.2; single lane dash at y ∈ [1, 4].
- **Intersection paint:** 4 zebra crosswalks (N at y 6.6…10.6, S at −10.6…−6.6, E at x 6.6…10.6, W at −10.6…−6.6), each 10 bars, same 0.6/0.6 pattern; stop bars on incoming arms only: N approach x ∈ [−3.0, 3.4], y ∈ [11.05, 11.45]; E approach x ∈ [11.05, 11.45], y ∈ [−3.4, 3.0]. Centre box clean; no green paint in the intersection.
- **T-intersection paint:** 3 crosswalks (N, E, W), 2 stop bars (N, E incoming), no paint on the closed south side.

---

## 3. Corner sidewalk, curb return, ramp, tactile

Sidewalk-corner local coordinates `x, y ∈ [−2, 2]`; road-facing edges are local `−X` and `−Y`; curb return centre `(0.5, 0.5)`.

- **Curb return:** outer face radius 2.50 m, tangent at local (−2, 0.5) and (0.5, −2); bevel ring radius 2.47 m; top inner radius 2.35 m. Outer arc is cut from 203° to 247° (P1 to P2) to receive the ramp chord.
- **Ramp:** chord half-angle 22°, chord width `2 × 2.5 × sin 22° = 1.8726 m`; run 1.8 m toward NE (`d = (√0.5, √0.5)`); bottom chord at z = 0; top edge Q1–M–Q2 follows sidewalk height: 0.16322 m at Q1/Q2, 0.16984 m at the midpoint M = (0.13375, 0.13375); effective slope ≈ 9.44% at centre. Side walls are closed triangular banks down to z = 0.
- **Sidewalk surface:** `z = 0.15 + 0.01 · min(u, v)`, `u = x + 1.85`, `v = y + 1.85` (valley crease along y = x). The top is built as two planar patches split along the crease from M to the NE corner (2, 2), ear-clipped in 2D; this makes the ramp top edge and the tactile strip flush with no interpolation gaps. Small top cap triangles close the two slivers where the ramp cut meets the inner curb arc.
- **Collision wedge:** convex wedge P1–P2–Q2–Q1, bottom z = 0, top z = 0.16653 m (planar top between the visual edge heights), matching the ramp slope.
- **Tactile paving:** plate from a = 0.02…0.64 m along the ramp direction beyond M, width ±0.82 m; 4 × 5 = 20 raised truncated domes (base square 0.144 m, top square 0.064 m, height 8 mm above the plate at +1.6 mm). Same `MAT_Concrete_Sidewalk` slot, tinted via vertex colour `(1.0, 0.78, 0.16)` (warm yellow) against the neutral-white concrete.
- **Standalone tile placement (`SM_Sidewalk_Corner_4x4`):**

| Intersection corner | Location (x, y, z) | Rotation Z |
|---|---|---:|
| NE | (8, 8, 0) | 0° |
| NW | (−8, 8, 0) | 90° |
| SW | (−8, −8, 0) | 180° |
| SE | (8, −8, 0) | 270° |

- **Intersection quadrants:** each intersection corner = one 4 × 4 corner generator placed at (±8, ±8) with the rotation above, plus two 4 × 2 m approach strips (N and E in NE base orientation) rotated with the quadrant. This fills the 24 × 24 tile to `x/y = ±12` at the arm edges.
- **T-intersection:** quadrants k = 0 (NE) and k = 1 (NW) plus the same approach strips; continuous south sidewalk band `x ∈ [−12, 12]`, `y ∈ [−10, −6]` with curb at y = −6. Footprint 24 × 22 m (`x ∈ [−12, 12]`, `y ∈ [−10, 12]`).

---

## 4. Tile catalog

All numbers below are from `qa_report.md` (exported GLBs, not Blender estimates).

| Tile | Footprint (m) | Visual tris / budget | Slots | Hulls (coll. tris) | Export bounds X × Y × Z (m) | GLB bytes |
|---|---|---:|---:|---:|---|---:|
| `SM_Road_Straight_12x24_A` | x −6…6, y −12…12 | 127 / 2500 | 3 | 1 (12) | 12.000 × 24.000 × 0.004 | 1,725,672 |
| `SM_Road_Straight_12x24_B` | x −6…6, y −12…12 | 156 / 2500 | 3 | 1 (12) | 12.000 × 24.000 × 0.004 | 1,730,020 |
| `SM_Road_Crosswalk_12x24` | x −6…6, y −12…12 | 137 / 3000 | 3 | 1 (12) | 12.000 × 24.000 × 0.004 | 1,727,168 |
| `SM_Road_Intersection_24x24` | cross + corners in 24×24 | 1378 / 5000 | 3 | 54 (632) | 24.000 × 24.000 × 0.189 | 2,391,296 |
| `SM_Road_TIntersection_24x24` | x −12…12, y −10…12 (S edge closed) | 718 / 5000 | 3 | 31 (364) | 24.000 × 22.000 × 0.189 | 2,266,948 |
| `SM_Sidewalk_Straight_4x24` | x −2…2, y −12…12 | 8 / 1200 | 2 | 1 (12) | 4.000 × 24.000 × 0.189 | 1,391,276 |
| `SM_Sidewalk_Corner_4x4` | x −2…2, y −2…2 | 305 / 1200 | 2 | 11 (128) | 4.000 × 4.000 × 0.189 | 1,446,848 |
| `SM_Manhole_Cover_A` | ±0.41 | 538 / 800 | 1 | 1 (60) | 0.820 × 0.820 × 0.036 | 1,132,908 |
| `SM_Manhole_Cover_B` | ±0.41 | 656 / 800 | 1 | 1 (60) | 0.820 × 0.820 × 0.038 | 1,150,588 |
| `SM_StormDrain_A` | x ±0.25, y ±0.60 | 108 / 800 | 1 | 1 (12) | 0.500 × 1.200 × 0.012 | 1,066,308 |
| `SM_Pothole_A` | ±1.20 | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.040 | 1,386,424 |
| `SM_Pothole_B` | ±1.20 | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.038 | 1,386,420 |
| `SM_Pothole_C` | ±1.20 | 168 / 800 | 1 | 1 (12) | 2.396 × 2.391 × 0.045 | 1,386,424 |
| `SM_Pothole_A_Decal` | ±1.20 | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.006 | 1,386,448 |
| `SM_Pothole_B_Decal` | ±1.20 | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.006 | 1,386,444 |
| `SM_Pothole_C_Decal` | ±1.20 | 168 / 800 | 1 | 1 (12) | 2.396 × 2.391 × 0.006 | 1,386,448 |

Totals: **16 tiles**, **5,139 visual tris**, **1,376 collision tris**, **109 convex hulls**, **24,347,640 bytes** of GLBs on disk (textures embedded per tile for portability; shared in UE after remap). Budgets: straight ≤ 2,500, crosswalk ≤ 3,000, intersection/T ≤ 5,000, sidewalk ≤ 1,200, props ≤ 800; GLB ≤ 2,500,000 bytes. Visual `z_max`: roads include +0.004 m white-over-green glyph paint; intersection/T/corner reach 0.189 m at the highest domes.

### 4.1 Props

- **Manholes A/B:** lathe covers Ø 0.82 m; overlay, lowest face at +0.002 m; outer frame top at 0.038 m. A = 5×5 waffle lugs; B = two raised rings + centre hub + 8 spokes. Collision: 16-gon convex prism, 60 tris, top at z = 0 (flush with road).
- **Storm drain A:** 1.2 m (Y) × 0.5 m (X); frame + 11 crossbars; opaque `MAT_CastIron_Steel`; curb side on local **+X**. Placement: east curb at `(5.75, y, 0)` rotation 0; west curb at `(−5.75, y, 0)` rotation 180. Collision box, 12 tris, top z = 0.
- **Potholes A/B/C (3D):** 2.4 m overlay patches with wavy boundary; apron at +0.002 m; shoulder ring → steep broken collar → jagged lip (max 0.040–0.045 m) → crater wall → dark floor at +0.004…0.005 m; 24 segments, 168 tris. Serpentine outer boundary, three distinct crater outlines (A round-ish, B elongated two-lobe, C large jagged). Collision box 2.4 × 2.4, top z = 0.
- **Pothole decals A/B/C:** same 2.4 m overlay footprint at +0.003 m, lip 5–10 mm, crater flattened and darkened via vertex colour; 168 tris; opaque geometry (not a translucent decal material). Intended as drop-on decals for straight tiles. Collision box, top z = 0.
- **Placement rule:** props sit on top of straight road tiles; since their collision top is z = 0, a bicycle passes over them without a physical step. Gameplay effects (pothole hazard, steam vent trigger) belong to level/set-piece logic, not the static hull.

---

## 5. Materials, textures, UVs

### 5.1 Shared material / texture sets

Six Principled BSDF materials, generated in `scripts/roadlib.py` from 18 source JPEGs in `game/kit/roads/textures/`:

| Material | Slots used on | Image res | UV coverage per repeat | Texel density | Notes |
|---|---|---:|---|---|---|
| `MAT_Asphalt` | roads, potholes | 1024² | 2.0 × 2.0 m | 512 px/m | BaseColor, Normal, ORM; **multiplies Base Color by Vertex Color** |
| `MAT_Concrete_Sidewalk` | sidewalk slabs, curbs on intersections, tactile | 1024² | 2.0 × 3.0 m | 512 × 341 px/m (geo. mean 418) | 1.5 m joint period in V; **multiplies Base Color by Vertex Color** |
| `MAT_Curb` | curb faces/tops on sidewalk tiles | 1024² | 2.0 × 2.0 m | 512 px/m | slightly darker concrete/granite family |
| `MAT_CastIron_Steel` | manholes, storm drain | 1024² | 2.0 × 2.0 m | 512 px/m | cast iron + light rust patina; metallic/roughness in ORM |
| `MAT_RoadPaint_White` | white markings | 512² | 2.0 × 2.0 m | 256 px/m | opaque thermoplastic white |
| `MAT_RoadPaint_Green` | bike-lane field | 512² | 2.0 × 2.0 m | 256 px/m | muted green, wear/scuffs |

- All maps: sRGB BaseColor + OpenGL (+Y) tangent-space Normal + ORM (R = AO, G = Roughness, B = Metallic). Opaque (`alphaMode` omitted/OPAQUE), single-sided (`doubleSided` omitted), no extensions, no emissive, no transmission/clearcoat/sheen. Principled only.
- Total shared pool: **12 × 1024² maps + 6 × 512² maps = 18 maps** (4.03 MB JPEG source); **0 × 2K, 0 × 4K** in this kit. QA verifies the pool after deduplication.
- Each GLB embeds its used sets for standalone portability (e.g. Asphalt + Concrete + White in the intersection); embedded files are byte-identical copies of the shared sources. The UE import step must remap by material name to six shared assets and delete duplicates.
- glTF material channels: `baseColorTexture` (texCoord 0), `metallicRoughnessTexture` + `occlusionTexture` (same ORM image), `normalTexture`; all texture references omit `texCoord` (= 0) or use 0. No reference to UV1.

### 5.2 Vertex colour (`COLOR_0`)

- Exported on every visual primitive via `export_vertex_color='ACTIVE'`; stored as linear RGBA.
- Neutral white `(1,1,1,1)` everywhere except:
  - **Asphalt pothole crater walls/floors:** dark gradient down to 0.07 (3D and decal variants) → dark hole reads on any asphalt texture.
  - **Concrete tactile plate + domes:** `(1.0, 0.78, 0.16)` → warm yellow warning strip on the same concrete material slot.
- Blender materials multiply Base Color via a `ShaderNodeVertexColor("Color")` × BaseColor MixRGB node for `MAT_Asphalt` and `MAT_Concrete_Sidewalk`; the glTF file relies on standard `COLOR_0 × baseColor` semantics. The shared UE masters for those two materials must implement the same multiply; the other four materials ignore vertex colour.

### 5.3 UV channels

- **UV0 — `UV_Base`:** world-space box projection per face, scaled by the material's UV coverage; active/render layer; all textures use it. Measured medians: Asphalt 510–512, Concrete 414–418, Curb 508–512, CastIron 492–512, White 256, Green 256 px/m — all within 256–512.
- **UV1 — `UV_Lightmap`:** present on every visual primitive as `TEXCOORD_1`; packed non-overlapping with Blender's `lightmap_pack` (`ALL_FACES`, one pack, box-div 12, margin 0.02); bounds 0.0002–0.9998; **0 overlapping pixels at 256² rasterisation** for all 16 tiles. No material references it. Reserved for UE static lighting bakes; can be regenerated in UE if a different texel density is wanted.
- Starting UE lightmap resolution caps: **256²** for 24 m tiles (straights, crosswalk, intersection, T, sidewalk straight), **128²** for the 4×4 sidewalk corner, **64²** for small props. These are lightmap assets, separate from the shared base-texture pool.

---

## 6. Collision contract

- Collision hulls are separate mesh objects/nodes inside the same GLB, named `UCX_<TileName>_01`, `_02`, … (zero-padded two digits). They have no materials and no render visibility in Blender (`hide_render=True`, wire display); they are exported as plain meshes.
- Hull types: axis-aligned boxes, convex prisms, ramp wedges. No triangle-mesh/complex-as-simple collision on curbs. QA verifies every hull is a closed manifold, ≤ 32 unique vertices, named correctly, and that hull tops match the class rules.

| Tile class | Hulls | Construction | Top z |
|---|---:|---|---|
| Straights, crosswalk | 1 | thin box 12 × 24 × 0.20 (z −0.20…0) | 0.0 (road) |
| Intersection | 54 | 2 road boxes (N-S 12×24, E-W 24×12) + 4 × (10 corner boxes + 1 ramp wedge + 2 approach-strip boxes) | 0.0 road, 0.15 sidewalk/curb, 0.16653 ramp wedge |
| T-intersection | 31 | 2 road boxes (E-W 24×12, N arm 12×6) + 2 × 13 quadrant hulls + 3 south-band boxes | 0.0, 0.15, 0.16653 |
| Sidewalk straight | 1 | box 4 × 24, z −0.10…0.15 | 0.15 (nominal curb step) |
| Sidewalk corner | 11 | 10 boxes (curb top strips, raised blocks, slivers beside ramp, upper triangle pieces) + 1 ramp wedge | 0.15 boxes, 0.16653 wedge |
| Manholes | 1 | 16-gon prism radius 0.41, z −0.12…0 | 0.0 (flush with road) |
| Storm drain | 1 | box 0.5 × 1.2, z −0.08…0 | 0.0 |
| Potholes (3D + decal) | 1 | box 2.4 × 2.4, z −0.10…0 | 0.0 |

- Sidewalk visual cross-slope rises to 0.1885 m while the collision top stays 0.15 m; the bike rides on the nominal curb step.
- Corner collision boxes are conservative approximations inside the sidewalk region; the ramp wedge is the only sloped walkable surface and owns the ramp corridor, so no box caps the ramp. Boxes near the ramp top stay below the wedge surface where they touch.
- Ramp wedge top = 0.16653 m = mean of visual Q1/Q2 (0.16322) and midpoint M (0.16984); collision slope ≈ 9.25% versus visual 9.07–9.44%.

---

## 7. Connectors and `road_splines.json`

Export path: `game/exports/roads/splines/road_splines.json` (84,231 bytes, 16 tiles). Generated by `scripts/export_splines.py` from the same `params.py` used to build the meshes. Splines in `road_kit.blend` (`SPLINES` collection) are editable 3D Bezier curves with auto handles at z = 0 and are **not** exported to GLB.

### 7.1 Top-level schema

`kit`, `version` (`1.1.0`), `units` (`"meters"`), `axes` (`forward -Y`, `up +Z`, `rider_right -X`, edge names N +Y / S −Y / E +X / W −X), `lanes`, `cross_section`, `direction_semantics`, `tiles`, `materials`, `hazard_zones`, `prop_anchors`, `placement_hints`, `ue_import_contract`.

```json
"lanes": [
  {"id": "bike", "x": -4.9, "x_min": -6.0, "x_max": -3.8, "width": 2.2,
   "direction": "forward", "direction_vector": [0.0, -1.0], "kind": "lane"},
  ...
]
```

Lane table ids: `bike`, `car1`, `car2`, `parking`. Buffer is documented under `cross_section.buffer` (x −3.8…−3.0).

### 7.2 Per-tile entry and connectors

Each of the 16 tiles has `file`, `kind`, `category`, `nominal`, `size {x, y, z_max}`, `footprint {x:[min,max], y:[min,max]}`, `material_slots` and `connectors` for all four edges `N`, `S`, `E`, `W`.

```json
"N": {
  "edge_name": "N", "kind": "road", "edge": 12.0, "axis": "x", "z": 0.0,
  "lanes": [
    {"id": "bike", "coord": -4.9, "span": [-6.0, -3.8], "width": 2.2, "dir": "in"},
    {"id": "car1", "coord": -1.4, "span": [-3.0, 0.2], "width": 3.2, "dir": "in"}
  ],
  "sidewalk_spans": []
}
```

- `edge` is the local coordinate of the edge plane (N/S `y`, E/W `x`, seams `±6` or `±2`).
- `axis` tells which local coordinate the lane `coord`/`span` use: **x** on N/S edges, **y** on E/W edges.
- `dir` is tile-relative: **`in`** = traffic enters this tile through that edge; **`out`** = traffic exits through that edge.
- `z` is 0.0 for road connectors (road surface).

| Tile group | N | S | E | W |
|---|---|---|---|---|
| Straights, crosswalk | road, `y=+12`, x-coords, all lanes `in` | road, `y=−12`, x-coords, all lanes `out` | `sidewalk_seam`, `x=+6`, axis y, lanes `[]` | `sidewalk_seam`, `x=−6`, axis y, lanes `[]` |
| Intersection 24×24 | road, `y=+12`, x-coords, `in`, sidewalk spans ±6…±10 | road, `y=−12`, x-coords, `out`, sidewalk spans | road, `x=+12`, y-coords, `in`, sidewalk spans | road, `x=−12`, y-coords, `out`, sidewalk spans |
| T-intersection 24×22 | road, `y=+12`, x-coords, `in` | `closed_building`, edge −12, lanes `[]` | road, `x=+12`, y-coords, `in` | road, `x=−12`, y-coords, `out` |
| Sidewalk straight 4×24 | `sidewalk`, `y=+12`, profile | `sidewalk`, `y=−12`, profile | `building_line`, `x=+2` | `curb`, `x=−2` |
| Sidewalk corner 4×4 | `sidewalk`, `y=+2` | `curb_return`, `y=−2` | `sidewalk`, `x=+2` | `curb_return`, `x=−2` |
| Props / potholes | `kind: "none"` | `kind: "none"` | `kind: "none"` | `kind: "none"` |

Straights also carry `sidewalk_attachment` (east at (8, 0, 0) rotation 0°; west at (−8, 0, 0) rotation 180°). Intersection/T connectors list `sidewalk_spans` and `sidewalk_z [0.15, 0.1885]`; the sidewalk profile is `[[-2,0],[-2,0.12],[-1.97,0.15],[-1.85,0.15],[2,0.1885]]` in local x/z.

**Seam verification:** full block (intersection + 4 arms + 8 sidewalk tiles) checked from exported GLB vertices: N/S/E/W seams each have 27 boundary points per side and a maximum nearest-vertex gap of **2.38e-7 m** (float32 round-off; tolerance 1e-5 m). Tile boundary exactness from QA: 0.00e+00 m for all rectangular modules, 5.27e-8 m for the sidewalk corner (curb-return ring float32). Paint never reaches a boundary.

### 7.3 Turning arcs (N approach, southbound)

`tiles["SM_Road_Intersection_24x24"].turning_arcs` is keyed by lane → maneuver, each with `from`, `to`, `flow`, and `polyline` as `[x, y]` pairs at tile-local metres. Turn paths include the straight lead-in from the N edge and lead-out to the exit edge; arcs are sampled from analytic circles at 16 segments.

| Lane | Maneuver | From → To | Flow | Arc centre | Radius | Exit lane coord |
|---|---|---|---|---|---:|---|
| car1 | through | N → S | with | — | — | x = −1.4 |
| car1 | right | N → W | with | (−6.4, 6.4) | 5.0 | y = +1.4 |
| car1 | left | N → E | counter | (4.2, 7.0) | 5.6 | y = +1.4 |
| car2 | through | N → S | with | — | — | x = +1.8 |
| car2 | right | N → W | with | (−5.2, 5.2) | 7.0 | y = −1.8 |
| car2 | left | N → E | counter | (8.2, 4.6) | 6.4 | y = −1.8 |
| bike | through | N → S | with | — | — | x = −4.9 |
| bike | right | N → W | with | (−8.4, 8.4) | 3.5 | y = +4.9 |

- Car `left` arcs exit E against the westbound one-way; they are supplied for AI/illegal-turn or rival-courier manoeuvres and tagged `flow: "counter"`. Right turns and through paths flow with traffic.
- Bike right-turn arc (R = 3.5 m) stays **1.110 m** clear of the NW curb return (centre (−8.5, 8.5), R = 2.5 m) at its closest point; QA enforces ≥ 0.9 m.
- **T-intersection arcs:** `car1`/`car2`: `through` E→W at y = +1.4 / −1.8 (`with`), `right` N→W (same arcs as the 4-way), `left` N→E (`counter`); `bike`: `through` E→W at y = +4.9 (`with`), `right` N→W (R = 3.5 m, `with`).

### 7.4 Editable curves in `road_kit.blend`

`SPLINES` collection, 28 Bezier curves (z = 0, auto handles):

- Straights A/B and Crosswalk × lanes `bike`, `car1`, `car2`, `parking`: `SPL_<Tile>_<lane>` (12 curves, two-point lines through lane centres).
- Intersection: `SPL_SM_Road_Intersection_24x24_<lane>_<through|left|right>` (8 curves).
- T-intersection: `SPL_SM_Road_TIntersection_24x24_<lane>_<through|left|right>` (8 curves).
- Curves are authored from the same analytic definitions as the JSON polylines. They are excluded from GLB export.

### 7.5 Gameplay data: hazard zones and prop anchors

`hazard_zones` is the trigger list for gameplay (potholes are overlays; the kit supplies trigger geometry, not the gameplay code). Each entry carries `id`, `tile`, `type: "pothole"`, `hazard: true`, `offset` (crater centre in prop-local XY), `radius` (trigger radius around `offset`, sampled lip radius + 0.10 m margin), `origin_radius` (trigger radius centred on the prop origin, for engines that place triggers at the prop transform), `visual_lip_radius`, `visual_relief_m`, `collision_top_z: 0.0`, `effect_hint: "bike_bump"`, and `placement`.

| id | tile | offset (x, y) | radius | origin_radius | lip radius | visual relief |
|---|---|---|---:|---:|---:|---:|
| `pothole_a_3d` | `SM_Pothole_A` | (0.05, −0.06) | 0.88 | 0.89 | 0.775 | 0.040 m |
| `pothole_a_decal` | `SM_Pothole_A_Decal` | (0.05, −0.06) | 0.88 | 0.89 | 0.775 | 0.006 m |
| `pothole_b_3d` | `SM_Pothole_B` | (−0.05, 0.03) | 0.89 | 0.88 | 0.792 | 0.038 m |
| `pothole_b_decal` | `SM_Pothole_B_Decal` | (−0.05, 0.03) | 0.89 | 0.88 | 0.792 | 0.006 m |
| `pothole_c_3d` | `SM_Pothole_C` | (0, 0) | 0.96 | 0.96 | 0.858 | 0.045 m |
| `pothole_c_decal` | `SM_Pothole_C_Decal` | (0, 0) | 0.96 | 0.96 | 0.858 | 0.006 m |

- To place a hazard: `world_center = tile_transform(prop_location + rotate(offset, prop_rot_z))`; trigger sphere/capsule radius = `radius` at `world_center` (or radius `origin_radius` at the prop origin). Values are derived analytically from the same `params.POTHOLE_SPECS` used to build the meshes; QA cross-checks exact equality.
- `prop_anchors` provides non-hazard sockets: `manhole_A_steam_mount` / `manhole_B_steam_mount` (`SM_Manhole_Cover_A/B`, offset (0, 0), radius 0.41, `surface_z` 0.038, for the steam-vent set-piece emitter) and `storm_drain_outlet` (`SM_StormDrain_A`, radius 0.30, `surface_z` 0.012, curb side local +X).
- Hazard triggers are hints only; the static collision hull top remains z = 0 (no physical bump). Severity, slow-down, steam occlusion and respawn logic are game-side.

### 7.6 Placement hints: T-intersection footprint and sidewalk snap

**T-intersection (`placement_hints.t_intersection`).** The T tile is **24 × 22 m**, not square: footprint `x ∈ [−12, 12]`, `y ∈ [−10, 12]`. The tile origin `(0, 0)` is the E-W road centreline and the N-arm centreline; the north edge is `y = +12`; the closed side is south, with building line at `y = −10` and a 2 m void at `y ∈ [−12, −10]`. The bounding-box centre is therefore offset from the origin by `(0, +1.0)`. Align by tile origin/connectors, never by bounding box; if an importer re-centres the 24 × 22 bbox on a 24 × 24 slot, translate by `(0, −1.0)` m to restore origin alignment. Do not attach a straight south arm at `y = −12` without a custom filler.

**Sidewalk-to-prop snap (`placement_hints.sidewalk_snap`).** Straight sidewalk tiles (`SM_Sidewalk_Straight_4x24`, curb on local −X):

- Local: curb face `x = −2.0`; flat curb top `x ∈ [−2.0, −1.85]` at `z = 0.15`; slab `x ∈ [−1.85, 2.0]` with `z = 0.15 + 0.01 · (x + 1.85)` (at building line `x = 2.0`, `z = 0.1885`).
- World, N-S arms (sidewalk tiles at `x = +8` rot 0° / `x = −8` rot 180°): `z = 0.15` for `|x| ∈ [6.0, 6.15]` (curb top); `z = 0.15 + 0.01 · (|x| − 6.15)` for `|x| ∈ [6.15, 10.0]`.
- World, E-W arms (sidewalk tiles at `y = ±8`, rot 90°/270°): `z = 0.15` for `|y| ∈ [6.0, 6.15]`; `z = 0.15 + 0.01 · (|y| − 6.15)` for `|y| ∈ [6.15, 10.0]`.
- Corner tiles and intersection quadrants: valley surface `z = 0.15 + 0.01 · min(u, v)` with `u = x_local + 1.85`, `v = y_local + 1.85` in corner-local coords (curb on local −X/−Y), excluding ramps/tactile. Put furniture on straight strips or approach strips instead.
- Recommended street-furniture anchor: the flat curb top strip (0.15 m wide, `z = 0.15`) or compute `z` from the formulas so bases do not float. Visual sidewalk tops rise to 0.1885 m at the building line while collision boxes stay at a nominal 0.15 m. The road kit provides these surface rules, not prop sockets; individual streetscape kits define their own attachment points using these rules.

---

## 8. UE 5.9 Web import contract

**Wall rules:** 2 GB wasm memory; tiny texture pool (1K default, 2K only bike/rider hero, 0 × 4K after optimisation); no Nanite/Lumen content; compact ~400 m district; mobile renderer only (baked/static lighting + unlit emissive signs, ≤ 2–4 dynamic lights, cheap fog, opaque over translucent); single-player only.

1. **Import:** glTF Y-up → UE (Z-up), scale 1. Each GLB contains one visual static mesh `SM_<TileName>` plus its `UCX_<TileName>_NN` hulls. Import collision as simple/convex from the `UCX_` nodes; do not use complex-as-simple. Disable Nanite; do not author Lumen cards or distance fields; no LOD chain is required (single LOD0, 8–1,378 visual tris per tile).
2. **Materials — dedupe mandatory:** remap every material slot by its fixed name to six shared UE material assets and discard the embedded duplicates the GLB importer creates. Shared pool: `MAT_Asphalt` (1024), `MAT_Concrete_Sidewalk` (1024), `MAT_Curb` (1024), `MAT_CastIron_Steel` (1024), `MAT_RoadPaint_White` (512), `MAT_RoadPaint_Green` (512), each with BaseColor/Normal/ORM. Source texture pool: 12 × 1K + 6 × 512; 0 × 2K/4K. Use BC1/BC3 for colour/ORM and BC5 for normals, mips on.
3. **Vertex colour masters:** `MAT_Asphalt` and `MAT_Concrete_Sidewalk` multiply Base Color by Vertex Color. All meshes carry `COLOR_0`; non-decal concrete/asphalt is white, pothole craters are dark, tactile domes/plate are yellow. The other four materials ignore vertex colour.
4. **UVs:** UV0 (`UV_Base`, `TEXCOORD_0`) is tiling world-space material UV; UV1 (`UV_Lightmap`, `TEXCOORD_1`) is already packed, non-overlapping and unused by materials. In UE, either import UV1 as the lightmap UV channel or regenerate it at the caps below; keep material textures on UV0.
5. **Lighting / shading:** static bake only. Suggested lightmap caps: 256² for 24 m tiles, 128² for the 4×4 corner, 64² for props. All materials opaque, zero emissive, zero lights in the kit; no translucent pothole decals (decals are opaque vertex-coloured geometry). No fog/reflection/post-process assets ship in the kit. No dynamic-light dependency for road surfaces.
6. **Scale:** 24 m per straight tile; a compact loop of ~400 m is about 17 straight-equivalents. Instance tile meshes instead of duplicating assets; keep the six shared materials referenced by all instances.
7. **Data:** `road_splines.json` is static local gameplay data (no netcode). Load once; drive traffic/rival couriers, minimap and pathing from `lanes`, `connectors`, `turning_arcs`; drive pothole hazards and steam-vent/steam mounts from `hazard_zones` and `prop_anchors`; respect `placement_hints.t_intersection` and `placement_hints.sidewalk_snap`. Leaderboard endpoints are outside this kit.
8. **Extras not present:** no decals with alpha, no 4K, no external/downloaded content, no real brands, no cameras/lights/animation/sims, no Splines exported in GLB.

---

## 9. QA summary

Full table: `game/kit/roads/qa_report.md` (machine-readable `qa_report.json`). **Result: PASS** — 16 tiles, 0 issues.

- **Budgets:** visual tris 8–1,378 per tile vs 800–5,000 caps; material slots 1–3; every GLB ≤ 2.5 MB (largest 2,391,296 bytes, intersection).
- **Boundary exactness:** 0.00 m (rectangular modules), 5.27e-8 m (corner curb-return ring); seam gaps 2.38e-7 m on all four sides.
- **Paint:** no paint on any boundary; clearance 0.020 m (bike lane white line to curb seam) and 0.100 m at tile ends; 0.550 m on intersection/T. No coplanar overlapping paint (white-over-green glyph at +0.004 vs green +0.002; white-on-green crosswalk not used — green lane ends before zebra).
- **Textures:** 6 shared sets, 12 × 1K + 6 × 512, 0 > 1K; all images byte-identical to `textures/`; all materials OPAQUE, no extensions, no emissive, texCoord 0.
- **UV0 density:** medians 256–512 px/m (Asphalt 510–512, Concrete 414–418, Curb 508–512, CastIron 492–512, Paint 256). **UV1:** 0 overlap pixels at 256², bounds 0.0002–0.9998.
- **Collision:** 109 hulls total, all closed manifolds, ≤ 32 unique verts; top-z checks: road/prop hulls 0.0, sidewalk boxes 0.15, ramp wedges 0.16653, intersection/T allowed {0.0, 0.15, 0.16653}.
- **JSON (v1.1.0, 84,231 bytes):** 16 tiles, lane table offset/width matches `params.py`, N/S/E/W connectors present, in/out directions balanced, E-W offsets = −x, 8 intersection arcs + 8 T arcs, all arc endpoints on connector lane centres at edges, bike clearance 1.110 m; 6 hazard zones + 3 prop anchors match `params.py`; T 24 × 22 footprint/offset hint and sidewalk snap formula validated.
- **Renders:** `renders/01_straight_level_1p5m.png` (camera 1.5 m), `02_straight_topdown.png`, `03_assembly_4tiles_topdown.png` (Intersection + Straight_A N + Straight_B S + rotated Crosswalk W), `04_block_chase_1p5m.png` (full block with sidewalks + props), `05_pothole_closeup.png` (3D Pothole_C + Pothole_A_Decal), `06_props_topdown.png`, `07_tintersection_topdown.png`, `08_sidewalk_corner_topdown.png`.

---

## 10. How to extend the kit

All additions go through `params.py`; never hand-edit `road_kit.blend` or GLBs.

1. **Params first.** Add constants, lane/marking data, tile spec in `TILE_SPECS` (kind, footprint, budget key, `z_max`, allowed `mats` in slot order), placement hint, and `BUDGETS` entry if a new class is needed. Update `KIT_VERSION`.
2. **Builder.** Implement `build_<tile>(mb, ...)` in `scripts/build_road_kit.py`, returning `(mb, hulls)` via `_tile_entry`; register in `TILE_BUILDERS`. Follow the invariants: palette-only materials ≤ 3 slots; paint at +0.002/+0.004 with ≥ 20 mm border clearance and no coplanar overlaps; boundary vertices exactly at `x/y = ±6/±12` (or footprint extents); collision hulls as separate convex boxes/prisms/wedges in the same `SM_` collection; UVs automatic via `MeshBuilder` projection + lightmap pack.
3. **Splines/data.** Add lanes/arcs to `params.py`; if they need editable curves, extend `build_splines()` in `build_road_kit.py`; add connector logic in `scripts/export_splines.py`.
4. **Rebuild:** steps in `game/kit/roads/README.md`. QA auto-discovers every tile that has a GLB and spec. Run `qa_glb.py`; it must exit 0.
5. **Renders + docs:** add a view to `qa_renders.py` if the asset needs visual proof; append the tile to `asset-manifest.md` and update this spec + README.
6. **Hard rules for new tiles:** 1K max textures (2K hero only elsewhere), no 4K; ≤ 3 palette slots; opaque Principled-only materials; budgets hold ("not just this once"); no brands; no downloaded assets; no Nanite/Lumen/emissive/translucency; no changes to bike/character/existing exports.
7. **New lanes:** add to `LANES` in `params.py`; the lane table, `export_splines.py`, connector checks in `qa_glb.py` and paint builders read the table, but any paint geometry or turning arcs for the lane must be added explicitly. Re-check E-W offsets (`y = −x`).

### 10.1 Known trade-offs / notes

- Straights are road-only; sidewalks are separate modules (see §1.1). Intersection/T carry their own corner sidewalks so the 24 × 24 tile is a complete junction.
- `Straight_B` is double-white/no-parking rather than double-yellow because the fixed palette has no yellow.
- Intersection/T use `MAT_Concrete_Sidewalk` for curbs/ramps (3-slot cap); `MAT_Curb` appears on sidewalk tiles.
- Tactile warning strips are yellow via vertex-colour tint of `MAT_Concrete_Sidewalk`, not a separate material. If UE masters ignore vertex colour, the strips still read as raised geometry but lose the yellow tint; implement the multiply in the two masters as specified.
- Pothole/manhole relief is modelled as raised overlays (no host cut-out) with flush collision at z = 0; gameplay hazards live in `hazard_zones` (pothole offset/radius), not in collision bumps. Potholes are 2.4 m overlay patches (gameplay-scale readable at speed), not realistic 0.5 m craters.
- Kit GLBs embed duplicate copies of shared textures for portability (24.35 MB on disk across 16 files); runtime texture memory is governed by the six shared UE materials after remap, not by the embedded copies.
