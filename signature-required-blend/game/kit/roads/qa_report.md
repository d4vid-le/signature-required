# Road kit QA report — dblab-road-kit v1.1.0

**Result: PASS** — 16 tiles, 5139 visual tris total.

## Tile QA table

| Tile | Visual tris / budget | Mat slots | Hulls (coll. tris) | Dims X × Y × Z (m) | Boundary dev (m) | Paint border clearance (m) | GLB bytes | OK |
|---|---:|---:|---:|---|---:|---:|---:|:---:|
| `SM_Road_Straight_12x24_A` | 127 / 2500 | 3 | 1 (12) | 12.000 × 24.000 × 0.004 | 0.00e+00 | 0.020 | 1,725,672 | PASS |
| `SM_Road_Straight_12x24_B` | 156 / 2500 | 3 | 1 (12) | 12.000 × 24.000 × 0.004 | 0.00e+00 | 0.020 | 1,730,020 | PASS |
| `SM_Road_Crosswalk_12x24` | 137 / 3000 | 3 | 1 (12) | 12.000 × 24.000 × 0.004 | 0.00e+00 | 0.020 | 1,727,168 | PASS |
| `SM_Road_Intersection_24x24` | 1378 / 5000 | 3 | 54 (632) | 24.000 × 24.000 × 0.189 | 0.00e+00 | 0.550 | 2,391,296 | PASS |
| `SM_Road_TIntersection_24x24` | 718 / 5000 | 3 | 31 (364) | 24.000 × 22.000 × 0.189 | 0.00e+00 | 0.550 | 2,266,948 | PASS |
| `SM_Sidewalk_Straight_4x24` | 8 / 1200 | 2 | 1 (12) | 4.000 × 24.000 × 0.189 | 0.00e+00 | n/a | 1,391,276 | PASS |
| `SM_Sidewalk_Corner_4x4` | 305 / 1200 | 2 | 11 (128) | 4.000 × 4.000 × 0.189 | 5.27e-08 | n/a | 1,446,848 | PASS |
| `SM_Manhole_Cover_A` | 538 / 800 | 1 | 1 (60) | 0.820 × 0.820 × 0.036 | n/a | n/a | 1,132,908 | PASS |
| `SM_Manhole_Cover_B` | 656 / 800 | 1 | 1 (60) | 0.820 × 0.820 × 0.038 | n/a | n/a | 1,150,588 | PASS |
| `SM_StormDrain_A` | 108 / 800 | 1 | 1 (12) | 0.500 × 1.200 × 0.012 | n/a | n/a | 1,066,308 | PASS |
| `SM_Pothole_A` | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.040 | n/a | n/a | 1,386,424 | PASS |
| `SM_Pothole_B` | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.038 | n/a | n/a | 1,386,420 | PASS |
| `SM_Pothole_C` | 168 / 800 | 1 | 1 (12) | 2.396 × 2.391 × 0.045 | n/a | n/a | 1,386,424 | PASS |
| `SM_Pothole_A_Decal` | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.006 | n/a | n/a | 1,386,448 | PASS |
| `SM_Pothole_B_Decal` | 168 / 800 | 1 | 1 (12) | 2.397 × 2.394 × 0.006 | n/a | n/a | 1,386,444 | PASS |
| `SM_Pothole_C_Decal` | 168 / 800 | 1 | 1 (12) | 2.396 × 2.391 × 0.006 | n/a | n/a | 1,386,448 | PASS |

Legend: dims = exported visual mesh bounds (X × Y × Z, metres); boundary dev = max planar/radial deviation of module-boundary vertices; paint border clearance = min distance of any paint vertex to a tile border; GLB bytes = full file size.

## Shared-edge seams (full block: intersection + 4 arms + 8 sidewalk tiles)

| Seam | Intersection edge pts | Neighbour edge pts | Max nearest-vertex gap (m) | OK |
|---|---:|---:|---:|:---:|
| N | 27 | 27 | 2.38e-07 | PASS |
| S | 27 | 27 | 2.38e-07 | PASS |
| E | 27 | 27 | 2.38e-07 | PASS |
| W | 27 | 27 | 2.38e-07 | PASS |

## UE Web texture pool (shared across all tiles after import remap)

- Shared material/texture sets: **6** (target 6)
- 1K maps: **12** (target 12); 512 maps: **6** (target 6); >1024 maps: **0** (target 0)
- 2K / 4K maps in kit: **0 / 0**. All materials opaque, no extensions, no emissive.
- Per-tile GLBs embed copies for portability; the UE import contract remaps by material name to the six shared assets and deletes duplicates.

| Material | Maps | Max res |
|---|---:|---:|
| `MAT_Asphalt` | 3 | 1024 |
| `MAT_CastIron_Steel` | 3 | 1024 |
| `MAT_Concrete_Sidewalk` | 3 | 1024 |
| `MAT_Curb` | 3 | 1024 |
| `MAT_RoadPaint_Green` | 3 | 512 |
| `MAT_RoadPaint_White` | 3 | 512 |

## UV checks

| Tile | UV1 overlap px @256² | UV1 bounds (u0,v0,u1,v1) | UV1 area sum | UV0 density px/m (min–max of per-material medians) |
|---|---:|---|---:|---|
| `SM_Road_Straight_12x24_A` | 0 | (0.0002, 0.0004, 0.9998, 0.9998) | 0.910 | Asphalt 512, RoadPaint_White 256, RoadPaint_Green 256 |
| `SM_Road_Straight_12x24_B` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.915 | Asphalt 512, RoadPaint_White 256, RoadPaint_Green 256 |
| `SM_Road_Crosswalk_12x24` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.951 | Asphalt 512, RoadPaint_White 256, RoadPaint_Green 256 |
| `SM_Road_Intersection_24x24` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.969 | Asphalt 512, RoadPaint_White 256, Concrete_Sidewalk 414 |
| `SM_Road_TIntersection_24x24` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.961 | Asphalt 512, RoadPaint_White 256, Concrete_Sidewalk 414 |
| `SM_Sidewalk_Straight_4x24` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.697 | Concrete_Sidewalk 418, Curb 512 |
| `SM_Sidewalk_Corner_4x4` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.883 | Concrete_Sidewalk 414, Curb 508 |
| `SM_Manhole_Cover_A` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.903 | CastIron_Steel 512 |
| `SM_Manhole_Cover_B` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.937 | CastIron_Steel 492 |
| `SM_StormDrain_A` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.902 | CastIron_Steel 512 |
| `SM_Pothole_A` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.928 | Asphalt 510 |
| `SM_Pothole_B` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.940 | Asphalt 510 |
| `SM_Pothole_C` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.954 | Asphalt 511 |
| `SM_Pothole_A_Decal` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.928 | Asphalt 512 |
| `SM_Pothole_B_Decal` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.958 | Asphalt 512 |
| `SM_Pothole_C_Decal` | 0 | (0.0002, 0.0002, 0.9998, 0.9998) | 0.916 | Asphalt 512 |

## Spline JSON validation

- `game/exports/roads/splines/road_splines.json`: **16 tiles**, 84,231 bytes — **PASS**
- Lane table, N/S/E/W connectors, in/out directions, E-W y=-x offsets, 8 intersection turn arcs (6 car + 2 bike), arc endpoints on connector lane centres, bike right-turn clearance from NW curb return: all checked.
- Gameplay data (v1.1): hazard_zones **6** pothole trigger entries (offset, radius, origin_radius, relief, collision_top_z=0), prop_anchors **3** (manhole steam mounts, drain outlet); T-intersection 24×22 footprint/offset hint and sidewalk snap-height rules validated against `params.py`.

## Issues

None. All hard gates pass.
