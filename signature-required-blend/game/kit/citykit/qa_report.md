# citykit QA report

Version 1.0.0 · 15 assets · 0 fails

| Asset | Cat | Tris | Hulls | Mats | Max tex | Size X×Y×Z (m) | KB | Issues |
|---|---|---:|---:|---:|---:|---|---:|---|
| `SM_Sidewalk_DeadEnd_Apron_24x1_5` | sidewalk | 12 | 1 | 2 | 1024 | 24 × 0.166 × 1.55 | 1357 | — |
| `SM_Sidewalk_Patch_4x2` | sidewalk | 12 | 1 | 2 | 1024 | 4 × 0.06 × 2 | 1357 | — |
| `SM_Sidewalk_CornerFill_2x2` | sidewalk | 12 | 1 | 2 | 1024 | 2 × 0.06 × 2 | 1357 | — |
| `SM_Kit_Ramp_Construction_3m6` | ramp | 26 | 1 | 4 | 512 | 3.72 × 0.94 × 4.2 | 153 | — |
| `SM_Kit_Deck_Construction_4x4` | ramp | 164 | 1 | 5 | 512 | 4 × 0.9 × 4 | 223 | — |
| `SM_Kit_Ramp_Kicker_2m4` | ramp | 28 | 1 | 4 | 512 | 2.5 × 0.535 × 2 | 213 | — |
| `SM_Kit_Barricade_A` | prop | 72 | 1 | 3 | 512 | 1.8 × 1 × 0.6 | 53 | — |
| `SM_Kit_Barrel_Construction` | prop | 180 | 1 | 3 | 0 | 0.64 × 1.02 × 0.64 | 17 | — |
| `SM_Kit_Cone_Construction` | prop | 168 | 1 | 3 | 0 | 0.34 × 0.62 × 0.34 | 16 | — |
| `SM_Bldg_Infill_6x12_Brick` | building | 24 | 1 | 4 | 768 | 5.92 × 16.7 × 12.34 | 111 | — |
| `SM_Bldg_Infill_11x12_Brick` | building | 26 | 1 | 4 | 768 | 11.52 × 16.7 × 12.34 | 111 | — |
| `SM_Bldg_Infill_16x12_Masonry` | building | 24 | 1 | 4 | 888 | 16.32 × 36.1 × 12.34 | 140 | — |
| `SM_Bldg_EndCap_24x12_Masonry` | building | 26 | 1 | 4 | 888 | 24.32 × 28.1 × 12.34 | 140 | — |
| `SM_Bldg_EndCap_28x12_Brick` | building | 32 | 1 | 4 | 768 | 28.32 × 16.7 × 12.34 | 112 | — |
| `SM_Bldg_PartyWall_8m` | partywall | 20 | 1 | 2 | 512 | 8.1 × 16.74 × 0.64 | 40 | — |

Totals: 826 visual tris, 5400 KB of GLBs (textures embedded per GLB; shared materials/textures dedupe in engine).

- `SM_Sidewalk_DeadEnd_Apron_24x1_5` textures: MAT_Concrete_Sidewalk_Normal 1024x1024, MAT_Concrete_Sidewalk_ORM 1024x1024, MAT_Concrete_Sidewalk_BaseColor 1024x1024, MAT_Curb_Normal 1024x1024, MAT_Curb_ORM 1024x1024, MAT_Curb_BaseColor 1024x1024
- `SM_Sidewalk_Patch_4x2` textures: MAT_Concrete_Sidewalk_Normal 1024x1024, MAT_Concrete_Sidewalk_ORM 1024x1024, MAT_Concrete_Sidewalk_BaseColor 1024x1024, MAT_Curb_Normal 1024x1024, MAT_Curb_ORM 1024x1024, MAT_Curb_BaseColor 1024x1024
- `SM_Sidewalk_CornerFill_2x2` textures: MAT_Concrete_Sidewalk_Normal 1024x1024, MAT_Concrete_Sidewalk_ORM 1024x1024, MAT_Concrete_Sidewalk_BaseColor 1024x1024, MAT_Curb_Normal 1024x1024, MAT_Curb_ORM 1024x1024, MAT_Curb_BaseColor 1024x1024
- `SM_Kit_Ramp_Construction_3m6` textures: MAT_Kit_SteelDeck_Normal 512x512, MAT_Kit_SteelDeck_ORM 512x512, MAT_Kit_SteelDeck_BaseColor 512x512, MAT_Kit_Hazard_BaseColor 512x512
- `SM_Kit_Deck_Construction_4x4` textures: MAT_Kit_Plywood_Normal 512x512, MAT_Kit_Plywood_ORM 512x512, MAT_Kit_Plywood_BaseColor 512x512, MAT_Kit_SteelDeck_Normal 512x512, MAT_Kit_SteelDeck_ORM 512x512, MAT_Kit_SteelDeck_BaseColor 512x512, MAT_Kit_Hazard_BaseColor 512x512
- `SM_Kit_Ramp_Kicker_2m4` textures: MAT_Kit_Plywood_Normal 512x512, MAT_Kit_Plywood_ORM 512x512, MAT_Kit_Plywood_BaseColor 512x512, MAT_Kit_SteelDeck_Normal 512x512, MAT_Kit_SteelDeck_ORM 512x512, MAT_Kit_SteelDeck_BaseColor 512x512, MAT_Kit_Hazard_BaseColor 512x512
- `SM_Kit_Barricade_A` textures: MAT_Kit_Hazard_BaseColor 512x512
- `SM_Bldg_Infill_6x12_Brick` textures: MAT_Bldg_Facade_Brick_BaseColor 256x768, MAT_Bldg_BrickWall_BaseColor 512x512
- `SM_Bldg_Infill_11x12_Brick` textures: MAT_Bldg_Facade_Brick_BaseColor 256x768, MAT_Bldg_BrickWall_BaseColor 512x512
- `SM_Bldg_Infill_16x12_Masonry` textures: MAT_Bldg_Facade_Masonry_BaseColor 384x888, MAT_Bldg_BrickWall_BaseColor 512x512
- `SM_Bldg_EndCap_24x12_Masonry` textures: MAT_Bldg_Facade_Masonry_BaseColor 384x888, MAT_Bldg_BrickWall_BaseColor 512x512
- `SM_Bldg_EndCap_28x12_Brick` textures: MAT_Bldg_Facade_Brick_BaseColor 256x768, MAT_Bldg_BrickWall_BaseColor 512x512
- `SM_Bldg_PartyWall_8m` textures: MAT_Bldg_BrickWall_BaseColor 512x512
