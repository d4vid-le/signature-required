# Park Kit QA Report

Generated: 2026-12-23 08:18:24  |  Blender 5.3.0  |  Overall: **PASS**

## Summary

| Metric | Value | Limit | Status |
|---|---:|---:|---|
| Kit unique visible tris (LOD0+LOD1) | 34,561 | 150,000 | PASS |
| Demo base terrain+paths tris | 8,890 | 20,000 | PASS |
| Demo assembled visible tris | 79,863 | 180,000 | PASS |
| Demo active materials / draw batches | 10 | 10 | PASS |
| Kit palette materials | 12 | 12 named (Option A) | PASS |
| Demo-selected game time (3 laps) | 84.0 s (421.63 m loop) | 75-90 s / 350-450 m | PASS |
| Texture pool (unique, raw RGBA8 equivalent) | 52.0 MB, max 2048 px | ~60 MB, 2K foliage only | PASS |
| GLB assets exported | 77 files (incl. demo slice) | one per asset | PASS |
| Largest asset GLB (non-hero) | 0.77 MB | 3 MB | PASS |
| park_demo_slice.glb | 2.43 MB | 3 MB | PASS |
| Demo placements | 383 (deferred 15) | - | PASS |
| Demo trees | 72 (66 LOD0 / 6 LOD1) | - | PASS |

**Option A palette reporting:** kit total = 12 named materials; measured demo active = `MAT_Park_Asphalt`, `MAT_Park_Bark`, `MAT_Park_Foliage`, `MAT_Park_Grass`, `MAT_Park_Iron`, `MAT_Park_PathDirt`, `MAT_Park_Rock`, `MAT_Park_Stone_Block`, `MAT_Park_Water`, `MAT_Park_Wood`. `MAT_Park_Sign` and `MAT_Park_Skyline_Card` assets are exported, budgeted and shown on the contact sheet, and are listed under `deferred_dressing` (not placed in the measured demo).

## Data / route validation

- Loop: 421.63 m, 3 laps = 84.0 s at speed_reference 18.981 m/s; lap = 28.0 s.
- Path speed factors: {'P01_Drive': 1.0, 'P02_Walk': 0.8, 'P03_Ramble': 0.55, 'P04_LakeEdge': 0.8, 'P05_Bridge': 0.8}
- Chain endpoint gaps (m): [0.0, 0.0, 0.0, 0.0, 0.0]; junction arm max error: 0.0 m.
- Shortcuts: [{'id': 'SC01_Lawn_Cut', 'length_m': 45.79, 'speed_factor': 0.42}, {'id': 'SC02_Ramble_Bypass', 'length_m': 69.57, 'speed_factor': 0.4}] (both slower than ramble 0.55).
- Landmarks: L_Arch, L_RockGardenPinch, L_LakeOverlook, L_BowBridge, L_J1, L_J2.
- Hazards: HZ_RootHeave_1 (root_heave) on P02_Walk @ 30.0 m; HZ_RootHeave_2 (root_heave) on P02_Walk @ 56.0 m; HZ_RockPinch (rock_pinch) on P03_Ramble @ 65.15 m; HZ_LeafHeap (leaf_pile) on P03_Ramble @ 74.1 m; HZ_WetStone (wet_stone) on P05_Bridge @ 8.89 m
- Arch opening clear: 1.6 x 2.42 m (required 1.6 x 2.4 m); UCX leaves centre clear.
- Scatter clearance violations (trees/bushes/rocks): 0.

## Asset table

| Asset | Category | LOD0 tris / budget | Trunk | LOD1 | Material slots | Max tex | Bounds min → max (m) | UCX | UV1 overlap | GLB KB | Normals/Manifold | Status |
|---|---|---:|---:|---:|---|---:|---|---:|---:|---:|---|---|
| `SM_Park_Demo_Terrain` | PARK_TERRAIN | 3838 / 20000 |  |  | 1 | 1024 | [-95.0, -78.0, -0.77] → [90.0, 72.0, 2.5] | 99 | 0.000 |  | ngon 0, degen 0, multi 0, open 11514 | PASS |
| `SM_Park_Demo_Path_Drive` | PARK_PATHS | 1760 / 20000 |  |  | 2 | 1024 | [-34.38, -66.844, 0.11] → [68.27, 70.4, 2.108] | 21 | 0.000 |  | ngon 0, degen 0, multi 0, open 3520 | PASS |
| `SM_Park_Demo_Path_Walk` | PARK_PATHS | 1820 / 20000 |  |  | 3 | 1024 | [-65.514, -44.415, -0.06] → [16.186, 55.445, 1.886] | 45 | 0.000 |  | ngon 0, degen 0, multi 0, open 3640 | PASS |
| `SM_Park_Demo_Path_Ramble` | PARK_PATHS | 1430 / 20000 |  |  | 3 | 1024 | [-63.725, -44.588, -0.22] → [-21.808, 5.416, 0.533] | 9 | 0.000 |  | ngon 0, degen 0, multi 0, open 2860 | PASS |
| `SM_Park_Demo_Apron_J1` | PARK_PATHS | 21 / 400 |  |  | 1 | 1024 | [-20.636, 47.541, 1.223] → [-8.784, 55.73, 1.266] | 1 | 0.000 |  | ngon 0, degen 0, multi 0, open 63 | PASS |
| `SM_Park_Demo_Apron_J2` | PARK_PATHS | 21 / 400 |  |  | 1 | 1024 | [18.01, -54.541, 0.435] → [28.54, -45.458, 0.568] | 1 | 0.000 |  | ngon 0, degen 0, multi 0, open 63 | PASS |
| `SM_Park_Path_Walk_Str` | PARK_PATHS | 52 / 400 |  |  | 3 | 1024 | [-1.45, -2.0, -0.22] → [2.25, 2.0, 0.125] | 3 | 0.000 | 689 | ngon 0, degen 0, multi 0, open 104 | PASS |
| `SM_Park_Path_Walk_Curve_L` | PARK_PATHS | 130 / 400 |  |  | 3 | 1024 | [-4.45, -4.45, -0.22] → [3.0, 3.0, 0.125] | 3 | 0.000 | 700 | ngon 0, degen 0, multi 0, open 260 | PASS |
| `SM_Park_Path_Walk_Curve_R` | PARK_PATHS | 130 / 400 |  |  | 3 | 1024 | [-3.0, -5.25, -0.22] → [5.25, 3.0, 0.125] | 3 | 0.000 | 700 | ngon 0, degen 0, multi 0, open 260 | PASS |
| `SM_Park_Path_Ramble_Str` | PARK_PATHS | 76 / 400 |  |  | 3 | 1024 | [-1.6, -2.0, -0.22] → [1.6, 2.0, 0.138] | 1 | 0.000 | 782 | ngon 0, degen 0, multi 0, open 152 | PASS |
| `SM_Park_Path_Ramble_Curve_L` | PARK_PATHS | 116 / 400 |  |  | 3 | 1024 | [-3.6, -3.6, -0.22] → [2.0, 2.0, 0.138] | 1 | 0.000 | 787 | ngon 0, degen 0, multi 0, open 232 | PASS |
| `SM_Park_Path_Ramble_Curve_R` | PARK_PATHS | 116 / 400 |  |  | 3 | 1024 | [-2.0, -3.6, -0.22] → [3.6, 2.0, 0.138] | 1 | 0.000 | 787 | ngon 0, degen 0, multi 0, open 232 | PASS |
| `SM_Park_Junction_T` | PARK_PATHS | 27 / 400 |  |  | 1 | 1024 | [-1.3, -5.9, 0.02] → [5.9, 5.9, 0.035] | 1 | 0.000 | 226 | ngon 0, degen 0, multi 0, open 75 | PASS |
| `SM_Park_Junction_Y` | PARK_PATHS | 27 / 400 |  |  | 1 | 1024 | [-5.76, -4.076, 0.02] → [5.76, 5.9, 0.035] | 1 | 0.000 | 226 | ngon 0, degen 0, multi 0, open 75 | PASS |
| `SM_Park_Tree_AutumnOak_Large_V1` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-4.57, -4.208, -0.021] → [3.959, 4.156, 13.979] | 1 | 0.004 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_AutumnOak_Large_V2` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-4.804, -4.226, -0.014] → [4.323, 4.144, 14.275] | 1 | 0.001 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_AutumnOak_Large_V3` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-4.419, -5.033, -0.018] → [4.641, 4.622, 15.771] | 1 | 0.001 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_AutumnOak_Large_V4` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-4.802, -5.086, -0.005] → [4.315, 5.167, 16.308] | 1 | 0.001 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_Elm_Medium_V1` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-3.273, -3.092, -0.011] → [3.289, 3.419, 9.504] | 1 | 0.000 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_Elm_Medium_V2` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-3.488, -3.4, -0.008] → [3.672, 3.373, 10.677] | 1 | 0.001 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_Elm_Medium_V3` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-3.736, -3.717, -0.016] → [3.627, 3.537, 11.613] | 1 | 0.001 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_Elm_Medium_V4` | PARK_NATURE | 484 / 2500 | 444 | 2 | 2 | 2048 | [-3.659, -3.711, -0.006] → [3.39, 3.61, 12.034] | 1 | 0.000 | 339 | ngon 0, degen 0, multi 0, open 984 | PASS |
| `SM_Park_Tree_Ornamental_Small_V1` | PARK_NATURE | 468 / 2500 | 428 | 2 | 2 | 2048 | [-1.718, -1.677, -0.006] → [1.75, 2.003, 5.139] | 1 | 0.000 | 337 | ngon 0, degen 0, multi 0, open 948 | PASS |
| `SM_Park_Tree_Ornamental_Small_V2` | PARK_NATURE | 468 / 2500 | 428 | 2 | 2 | 2048 | [-2.02, -1.869, -0.004] → [1.919, 1.786, 5.661] | 1 | 0.003 | 337 | ngon 0, degen 0, multi 0, open 948 | PASS |
| `SM_Park_Tree_Ornamental_Small_V3` | PARK_NATURE | 468 / 2500 | 428 | 2 | 2 | 2048 | [-1.929, -1.894, -0.008] → [2.228, 1.962, 6.104] | 1 | 0.000 | 337 | ngon 0, degen 0, multi 0, open 948 | PASS |
| `SM_Park_Tree_Ornamental_Small_V4` | PARK_NATURE | 468 / 2500 | 428 | 2 | 2 | 2048 | [-2.078, -1.962, -0.011] → [2.108, 2.181, 6.335] | 1 | 0.002 | 337 | ngon 0, degen 0, multi 0, open 948 | PASS |
| `SM_Park_Tree_Conifer_V1` | PARK_NATURE | 620 / 2500 | 580 | 2 | 2 | 2048 | [-2.893, -3.165, -0.14] → [2.773, 3.152, 9.347] | 1 | 0.000 | 352 | ngon 0, degen 0, multi 0, open 1252 | PASS |
| `SM_Park_Tree_Conifer_V2` | PARK_NATURE | 620 / 2500 | 580 | 2 | 2 | 2048 | [-3.014, -3.184, -0.246] → [3.018, 3.064, 10.255] | 1 | 0.000 | 352 | ngon 0, degen 0, multi 0, open 1252 | PASS |
| `SM_Park_Tree_Conifer_V3` | PARK_NATURE | 620 / 2500 | 580 | 2 | 2 | 2048 | [-3.064, -3.186, -0.226] → [3.184, 3.214, 11.285] | 1 | 0.000 | 352 | ngon 0, degen 0, multi 0, open 1252 | PASS |
| `SM_Park_Tree_Conifer_V4` | PARK_NATURE | 620 / 2500 | 580 | 2 | 2 | 2048 | [-3.22, -3.315, -0.155] → [3.321, 3.435, 12.111] | 1 | 0.000 | 352 | ngon 0, degen 0, multi 0, open 1252 | PASS |
| `SM_Park_Tree_Dead` | PARK_NATURE | 504 / 2500 | 480 | 2 | 2 | 2048 | [-3.023, -2.786, -0.001] → [3.02, 2.824, 7.722] | 1 | 0.000 | 341 | ngon 0, degen 0, multi 0, open 1020 | PASS |
| `SM_Park_Bush_V1` | PARK_NATURE | 34 / 500 |  |  | 2 | 2048 | [-0.601, -0.662, -0.051] → [0.718, 0.665, 1.16] | 0 | 0.000 | 291 | ngon 0, degen 0, multi 0, open 68 | PASS |
| `SM_Park_Bush_V2` | PARK_NATURE | 34 / 500 |  |  | 2 | 2048 | [-0.724, -0.65, -0.006] → [0.701, 0.74, 1.3] | 0 | 0.000 | 291 | ngon 0, degen 0, multi 0, open 68 | PASS |
| `SM_Park_Bush_V3` | PARK_NATURE | 34 / 500 |  |  | 2 | 2048 | [-0.667, -0.65, -0.049] → [0.576, 0.621, 1.111] | 0 | 0.000 | 291 | ngon 0, degen 0, multi 0, open 68 | PASS |
| `SM_Park_Bush_V4` | PARK_NATURE | 34 / 500 |  |  | 2 | 2048 | [-0.695, -0.762, -0.056] → [0.626, 0.667, 1.213] | 0 | 0.000 | 291 | ngon 0, degen 0, multi 0, open 68 | PASS |
| `SM_Park_Fern` | PARK_NATURE | 12 / 160 |  |  | 1 | 2048 | [-0.475, -0.411, 0.0] → [0.475, 0.411, 0.78] | 0 | 0.000 | 199 | ngon 0, degen 0, multi 0, open 24 | PASS |
| `SM_Park_GrassTuft_A` | PARK_NATURE | 12 / 160 |  |  | 1 | 2048 | [-0.353, -0.341, 0.0] → [0.353, 0.341, 0.62] | 0 | 0.001 | 199 | ngon 0, degen 0, multi 0, open 24 | PASS |
| `SM_Park_GrassTuft_B` | PARK_NATURE | 12 / 160 |  |  | 1 | 2048 | [-0.368, -0.397, 0.0] → [0.368, 0.397, 0.86] | 0 | 0.000 | 199 | ngon 0, degen 0, multi 0, open 24 | PASS |
| `SM_Park_Reeds` | PARK_NATURE | 12 / 160 |  |  | 1 | 2048 | [-0.473, -0.523, 0.0] → [0.473, 0.523, 1.65] | 0 | 0.000 | 199 | ngon 0, degen 0, multi 0, open 24 | PASS |
| `SM_Park_Lamppost_CentralPark_A` | PARK_HARDSCAPE | 466 / 800 |  |  | 1 | 1024 | [-0.25, -0.25, 0.0] → [0.25, 0.25, 4.54] | 1 | 0.000 | 141 | ngon 0, degen 0, multi 0, open 1040 | PASS |
| `SM_Park_Lamppost_CentralPark_B` | PARK_HARDSCAPE | 530 / 800 |  |  | 2 | 1024 | [-0.32, -0.52, 0.0] → [0.4, 0.25, 4.54] | 1 | 0.000 | 162 | ngon 0, degen 0, multi 0, open 1184 | PASS |
| `SM_Park_Bench_Park_A` | PARK_HARDSCAPE | 228 / 400 |  |  | 2 | 1024 | [-0.8, -0.37, 0.0] → [0.8, 0.371, 0.959] | 2 | 0.000 | 215 | ngon 0, degen 0, multi 0, open 456 | PASS |
| `SM_Park_Bench_Park_B` | PARK_HARDSCAPE | 228 / 400 |  |  | 2 | 1024 | [-0.8, -0.37, 0.0] → [0.8, 0.371, 0.959] | 2 | 0.000 | 215 | ngon 0, degen 0, multi 0, open 456 | PASS |
| `SM_Park_Fence_IronPicket_2m_Str` | PARK_HARDSCAPE | 80 / 80 |  |  | 1 | 1024 | [-0.032, -1.003, 0.0] → [0.032, 1.003, 0.9] | 1 | 0.000 | 98 | ngon 0, degen 0, multi 0, open 160 | PASS |
| `SM_Park_Fence_IronPicket_2m_Curve` | PARK_HARDSCAPE | 72 / 80 |  |  | 1 | 1024 | [-1.728, 1.013, 0.0] → [0.209, 1.366, 0.9] | 1 | 0.000 | 98 | ngon 0, degen 0, multi 0, open 144 | PASS |
| `SM_Park_Fence_IronHoop_2m` | PARK_HARDSCAPE | 148 / 300 |  |  | 1 | 1024 | [-0.03, -1.033, 0.018] → [0.03, 1.033, 0.442] | 1 | 0.000 | 104 | ngon 0, degen 0, multi 0, open 296 | PASS |
| `SM_Park_Fence_SplitRail_2m` | PARK_HARDSCAPE | 60 / 240 |  |  | 1 | 1024 | [-0.07, -0.96, 0.0] → [0.07, 0.96, 1.114] | 1 | 0.000 | 109 | ngon 0, degen 0, multi 0, open 120 | PASS |
| `SM_Park_RetainingWall_Stone_2m_Str` | PARK_HARDSCAPE | 36 / 120 |  |  | 1 | 1024 | [-0.24, -1.03, 0.0] → [0.24, 1.03, 0.6] | 1 | 0.000 | 282 | ngon 0, degen 0, multi 0, open 72 | PASS |
| `SM_Park_RetainingWall_Stone_2m_Corner` | PARK_HARDSCAPE | 72 / 120 |  |  | 1 | 1024 | [-0.24, -1.03, 0.0] → [1.03, 0.24, 0.6] | 2 | 0.000 | 287 | ngon 0, degen 0, multi 0, open 144 | PASS |
| `SM_Park_Bollard` | PARK_HARDSCAPE | 112 / 160 |  |  | 1 | 1024 | [-0.11, -0.11, 0.0] → [0.11, 0.11, 1.0] | 1 | 0.000 | 101 | ngon 0, degen 0, multi 0, open 240 | PASS |
| `SM_Park_Sign_Park_Info` | PARK_HARDSCAPE | 84 / 400 |  |  | 2 | 1024 | [-0.515, -0.231, 0.0] → [0.515, 0.271, 1.375] | 3 | 0.000 | 114 | ngon 0, degen 0, multi 0, open 168 | PASS |
| `SM_Park_Sign_Direction` | PARK_HARDSCAPE | 172 / 400 |  |  | 2 | 1024 | [-0.075, -0.245, 0.0] → [0.653, 0.364, 2.34] | 1 | 0.000 | 121 | ngon 0, degen 0, multi 0, open 360 | PASS |
| `SM_Park_TrashCan_Park` | PARK_HARDSCAPE | 138 / 400 |  |  | 2 | 1024 | [-0.322, -0.322, 0.08] → [0.322, 0.322, 0.965] | 1 | 0.000 | 118 | ngon 0, degen 0, multi 0, open 286 | PASS |
| `SM_Park_Hydrant_Park` | PARK_HARDSCAPE | 224 / 400 |  |  | 2 | 1024 | [-0.25, -0.23, 0.0] → [0.25, 0.25, 0.86] | 1 | 0.000 | 129 | ngon 0, degen 0, multi 0, open 516 | PASS |
| `SM_Park_StoneBridge_BowBridge` | PARK_HARDSCAPE | 2080 / 9000 |  |  | 2 | 1024 | [-2.21, -10.225, -0.91] → [2.21, 10.225, 1.673] | 16 | 0.000 | 598 | ngon 0, degen 0, multi 0, open 4296 | PASS |
| `SM_Park_Arch_Stone_Rustic` | PARK_HARDSCAPE | 732 / 3500 |  |  | 1 | 1024 | [-2.982, -0.89, -0.039] → [2.982, 0.92, 3.371] | 3 | 0.000 | 354 | ngon 0, degen 0, multi 0, open 1464 | PASS |
| `SM_Park_Bethesda_Terrace_Arcade` | PARK_HARDSCAPE | 1724 / 8000 |  |  | 1 | 1024 | [-12.2, -4.19, 0.0] → [12.2, 6.3, 6.8] | 3 | 0.000 | 456 | ngon 0, degen 0, multi 0, open 3528 | PASS |
| `SM_Park_StoneCoping_1m` | PARK_HARDSCAPE | 24 / 120 |  |  | 1 | 1024 | [-0.23, -0.5, 0.0] → [0.23, 0.5, 0.117] | 1 | 0.000 | 281 | ngon 0, degen 0, multi 0, open 48 | PASS |
| `SM_Park_RockStep_1p8m` | PARK_HARDSCAPE | 40 / 160 |  |  | 1 | 1024 | [-0.9, -0.36, 0.0] → [0.9, 0.36, 0.161] | 1 | 0.000 | 210 | ngon 0, degen 0, multi 0, open 80 | PASS |
| `SM_Park_Rock_Schist_01` | PARK_NATURE | 320 / 1400 |  |  | 1 | 1024 | [-1.047, -0.785, 0.0] → [0.891, 0.781, 1.227] | 1 | 0.000 | 263 | ngon 0, degen 0, multi 0, open 960 | PASS |
| `SM_Park_Rock_Schist_02` | PARK_NATURE | 320 / 1400 |  |  | 1 | 1024 | [-1.485, -1.013, 0.0] → [1.294, 0.987, 0.933] | 1 | 0.000 | 263 | ngon 0, degen 0, multi 0, open 960 | PASS |
| `SM_Park_Rock_Schist_03` | PARK_NATURE | 320 / 1400 |  |  | 1 | 1024 | [-1.267, -0.958, 0.0] → [1.402, 1.048, 1.665] | 1 | 0.000 | 263 | ngon 0, degen 0, multi 0, open 960 | PASS |
| `SM_Park_Rock_Schist_04` | PARK_NATURE | 320 / 1400 |  |  | 1 | 1024 | [-1.765, -0.899, 0.0] → [1.807, 1.073, 1.085] | 1 | 0.000 | 263 | ngon 0, degen 0, multi 0, open 960 | PASS |
| `SM_Park_Rock_Schist_05` | PARK_NATURE | 1280 / 1400 |  |  | 1 | 1024 | [-1.858, -1.756, 0.0] → [2.265, 1.456, 2.542] | 1 | 0.000 | 421 | ngon 0, degen 0, multi 0, open 3840 | PASS |
| `SM_Park_Rock_Schist_06` | PARK_NATURE | 1280 / 1400 |  |  | 1 | 1024 | [-1.351, -1.289, 0.0] → [1.444, 1.089, 3.383] | 1 | 0.000 | 418 | ngon 0, degen 0, multi 0, open 3840 | PASS |
| `SM_Park_RockCluster_Ramble` | PARK_NATURE | 2240 / 4500 |  |  | 1 | 1024 | [-3.62, -2.779, 0.0] → [4.0, 2.021, 2.906] | 4 | 0.000 | 596 | ngon 0, degen 0, multi 0, open 6720 | PASS |
| `SM_Park_FallenLog` | PARK_NATURE | 156 / 300 |  |  | 1 | 1024 | [-1.929, -0.745, 0.0] → [2.043, 0.577, 0.829] | 1 | 0.000 | 108 | ngon 0, degen 0, multi 0, open 348 | PASS |
| `SM_Park_LeafLitter_Patch_A` | PARK_NATURE | 24 / 80 |  |  | 1 | 1024 | [-1.015, -0.731, 0.012] → [0.929, 0.674, 0.055] | 0 | 0.000 | 186 | ngon 0, degen 0, multi 0, open 72 | PASS |
| `SM_Park_LeafLitter_Patch_B` | PARK_NATURE | 24 / 80 |  |  | 1 | 1024 | [-1.162, -0.783, 0.012] → [1.329, 0.767, 0.055] | 0 | 0.000 | 186 | ngon 0, degen 0, multi 0, open 72 | PASS |
| `SM_Park_LeafLitter_Patch_C` | PARK_NATURE | 24 / 80 |  |  | 1 | 1024 | [-0.693, -0.675, 0.012] → [0.727, 0.539, 0.055] | 0 | 0.000 | 186 | ngon 0, degen 0, multi 0, open 72 | PASS |
| `SM_Park_LeafHeap` | PARK_NATURE | 51 / 180 |  |  | 2 | 2048 | [-0.818, -0.78, -0.017] → [0.836, 0.637, 0.691] | 1 | 0.000 | 387 | ngon 0, degen 0, multi 0, open 111 | PASS |
| `SM_Park_RootHeave` | PARK_NATURE | 148 / 200 |  |  | 2 | 1024 | [-0.87, -0.416, -0.006] → [0.865, 0.417, 0.245] | 1 | 0.000 | 421 | ngon 0, degen 0, multi 0, open 328 | PASS |
| `SM_Park_Water_Plane` | PARK_WATER | 22 / 64 |  |  | 1 | 1024 | [-27.3, -22.3, 0.0] → [16.1, 15.9, 0.0] | 0 | 0.000 | 214 | ngon 0, degen 0, multi 0, open 66 | PASS |
| `SM_Park_Rowboat` | PARK_WATER | 204 / 700 |  |  | 1 | 1024 | [-0.66, -2.0, 0.0] → [0.66, 2.0, 0.559] | 1 | 0.000 | 125 | ngon 0, degen 0, multi 0, open 428 | PASS |
| `SM_Park_ParkWall_Perimeter_4m_A` | PARK_BORDER | 60 / 400 |  |  | 1 | 1024 | [-0.29, -2.24, 0.0] → [0.29, 2.24, 0.89] | 1 | 0.000 | 284 | ngon 0, degen 0, multi 0, open 120 | PASS |
| `SM_Park_ParkWall_Perimeter_4m_B` | PARK_BORDER | 184 / 500 |  |  | 2 | 1024 | [-0.43, -2.01, 0.0] → [0.43, 2.02, 1.86] | 3 | 0.000 | 387 | ngon 0, degen 0, multi 0, open 368 | PASS |
| `SM_Park_Park_Gate_Entrance` | PARK_BORDER | 1028 / 1500 |  |  | 2 | 1024 | [-3.215, -1.98, 0.0] → [3.215, 2.355, 3.66] | 4 | 0.000 | 477 | ngon 0, degen 0, multi 0, open 2164 | PASS |
| `SM_Park_Skyline_Card_01` | PARK_BORDER | 72 / 1500 |  |  | 1 | 1024 | [-10.0, -4.75, 0.0] → [12.7, 4.75, 46.0] | 0 | 0.000 | 54 | ngon 0, degen 0, multi 0, open 144 | PASS |
| `SM_Park_Skyline_Card_02` | PARK_BORDER | 72 / 1500 |  |  | 1 | 1024 | [-9.0, -5.0, 0.0] → [10.5, 5.0, 45.0] | 0 | 0.000 | 54 | ngon 0, degen 0, multi 0, open 144 | PASS |
| `SM_Park_Skyline_Card_03` | PARK_BORDER | 84 / 1500 |  |  | 1 | 1024 | [-11.5, -5.0, 0.0] → [11.5, 5.0, 37.0] | 0 | 0.000 | 56 | ngon 0, degen 0, multi 0, open 168 | PASS |
| `SM_Park_Skyline_Card_04` | PARK_BORDER | 84 / 1500 |  |  | 1 | 1024 | [-13.75, -4.75, 0.0] → [10.0, 4.75, 42.5] | 0 | 0.000 | 56 | ngon 0, degen 0, multi 0, open 168 | PASS |
| `SM_Park_VendorCart_HotDog` | PARK_HARDSCAPE | 484 / 1200 |  |  | 2 | 1024 | [-1.392, -1.272, 0.0] → [1.392, 1.512, 3.18] | 1 | 0.000 | 157 | ngon 0, degen 0, multi 0, open 1084 | PASS |

Notes: `open` boundary edges are expected on ribbons, cards, terrain cut shells, foliage planes, leaf overlays and water. Failure criteria are n-gons, degenerate faces, edges shared by >2 faces, UV1 outside 0-1 or overlapping >1.5% at 128² raster, budget or GLB size violations, non-palette materials, alphaMode other than OPAQUE except MAT_Park_Foliage = MASK.

## Renders

- `renders/park_kit_contact_sheet.png`
- `renders/park_demo_topdown.png`
- `renders/park_eye_walk.png`
- `renders/park_eye_ramble_arch.png`
- `renders/park_eye_lake_edge.png`
- `renders/park_foliage_lod0_vs_lod1.png`

## Warnings / Notes

- Normal maps are 512 px (rock, stone, water) to keep GLB size and texture pool inside budget; base colour atlases are 1K (512 for wood, bark, iron), foliage atlas is 2K (1K fallback not required: every GLB stays < 3 MB).
- The demo slice GLB contains terrain, path ribbons, junction aprons and their UCX only; props, plants, rocks, bridge, arch, gate, walls, water and rowboat are instanced from `placement/park_layout.json` for the measured assembled demo and renders.
- Master asset objects are hidden in `park_kit.blend` viewport/render so the file opens on the assembled demo (`PARK_DEMO` linked duplicates); toggle the library objects or run `qa.py`/`export_glb.py` to work with them.
