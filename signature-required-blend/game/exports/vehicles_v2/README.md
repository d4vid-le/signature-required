# Vehicles v2 — replacement traffic / parked vehicle set

Six lightweight, realistic NYC-style vehicles, one per role (no duplicates, no colour-variant spares).
Replaces the old Sketchfab sets in `game/exports/vehicles/` (taxi_checker, box_truck, city_bus, car_pack, police_mondeo).

| Role | File | Source (Sketchfab, CC-BY 4.0) | Author | Raw tris | Final tris | Final size | Materials | Size X × Y × Z (m) |
|---|---|---|---:|---:|---:|---:|---:|---|
| Taxi | `taxi.glb` | [2001 Crown Victoria Taxi Game Prop](https://sketchfab.com/3d-models/2001-crown-victoria-taxi-game-prop-2429a825ff1646568e8e6e1453f9c501) (uid `2429a825…`) | haoliu95 | 33,866 | 5,200 | 0.80 MB | 5 | 1.95 × 4.80 × 1.48 |
| Police | `police.glb` | [2001 Crown Victoria Police Interceptor Game Prop](https://sketchfab.com/3d-models/2001-crown-victoria-police-interceptor-game-prop-9f30d360cee343efb5a441978ddb57bd) (uid `9f30d360…`) | haoliu95 | 42,362 | 5,199 | 0.86 MB | 5 | 2.00 × 4.99 × 1.54 |
| Civilian sedan | `sedan.glb` | [\[FREE\] Ford Crown Victoria 2005](https://sketchfab.com/3d-models/free-ford-crown-victoria-2005-91b2d4d7fe5b4197928c2f0315e24a67) (uid `91b2d4d7…`) | Velrifea | 39,668 | 12,786 | 0.45 MB | 6 | 1.98 × 4.89 × 1.36 |
| Cargo van | `van.glb` | [2003 Chevrolet Express GMC Savana 2500 Cargo Van](https://sketchfab.com/3d-models/2003-chevrolet-express-gmc-savana-2500-cargo-van-ed2a0b37a01e4e51ba5b82c35d4a9dae) (uid `ed2a0b37…`) | ddiaz-design | 31,238 | 5,200 | 0.96 MB | 9 | 2.40 × 5.60 × 1.98 |
| Box truck | `box_truck.glb` | [LCT 3000 '07 - Low poly model](https://sketchfab.com/3d-models/lct-3000-07-low-poly-model-3be03b6a43aa41898c9ca806b8787052) (uid `3be03b6a…`) | DanielZhabotinsky | 15,846 | 6,500 | 0.68 MB | 7 | 2.89 × 7.00 × 3.40 |
| City bus | `city_bus.glb` | [Generic Town Bus](https://sketchfab.com/3d-models/generic-town-bus-14fe03d792914d51b6c6250b393c44fd) (uid `14fe03d7…`) | own.guest | 54,483 | 7,500 | 0.73 MB | 6 | 2.55 × 10.50 × 2.60 |

**Totals:** 42,385 tris across all six (old set: ~55k tris in a mismatched mix + 30 MB source), **4.51 MB** of GLBs total (old source: ~30 MB), largest texture 1024 px, all JPEG, no alpha/blend/mask, no glTF extensions.

**Red sedan refinement (2026-12-27).** The sedan is the red civilian car (`car_green` traffic role and the parked `Car_Green_*` cars). Its first pass joined every part and collapsed 39.7k → 4.8k tris, leaving wavy body panels, muddy lamps and matte glass; on top of that UE imported all vehicles with **Nanite on**, so the WebGPU build rendered the auto-generated Nanite fallback (~3k tris) and the car looked broken. `scripts/refine_sedan.py` now:
- welds each raw part before decimating (body 5.2k tris, lights/grille atlas 1.6k, glass 1.3k, rims 1.3k, trim 1.35k, chrome 1.05k, tyres 760),
- drops only the hidden underbody rails (`Object_11/12`), keeps both glass groups (windscreen + rear screen from `Object_2`, side glass from `Object_9`) and the full baked headlight/grille/taillight atlas,
- exports six named PBR materials instead of the vertex-colour palette: `Veh_Sedan_Paint` (candy red, metallic 0.55 / rough 0.24), `Veh_Sedan_Details` (atlas), `Veh_Glass`, `Veh_Sedan_Chrome`, `Veh_Sedan_Trim`, `Veh_Sedan_Rim`.
All VehiclesV2 meshes now have **Nanite disabled** in the UE import so Web/phone builds keep the authored LOD0 triangles instead of the crushed fallback.

## Conventions (for Stage 2 UE import)

- **Axes:** Blender Z-up, glTF Y-up export. **Front = +Y** for every vehicle (taxi/police/sedan/van were rotated 180°, truck/bus rotated 90° from their source orientations).
- **Origin:** bottom-centre of the bounding box (ground at z = 0), centred in X/Y.
- **Collision:** one convex box hull `UCX_SM_Vehicle_<Role>_01` in each GLB (0.12 m inset X/Y, 0.11 m inset bottom/top).
- **Opaque only:** glass meshes are mapped to `Veh_Glass` (flat dark blue-grey, roughness 0.14, metallic 0.25). Interiors and seats were stripped.
- **Material budget per vehicle:** 4–9 materials. On taxi / police / van / box truck / city bus, flat-colour parts (trim, wheels paint, paintwork, chrome etc.) are folded into up to two vertex-coloured palette materials:
  - `Veh_Palette_Matte` — dielectric, roughness 0.72
  - `Veh_Palette_Metal` — metallic 0.85, roughness 0.26
  - Colours live in `COLOR_0` (linear float RGBA, alpha 1). In UE build materials that multiply Base Color by Vertex Colour (like the road kit masters); a plain glTF viewer also gets the colours because `COLOR_0` multiplies `baseColorFactor`.
  The refined sedan uses named fixed PBR materials instead (see the refinement note above): `Veh_Sedan_Paint`, `Veh_Sedan_Rim`, `Veh_Sedan_Chrome`, `Veh_Sedan_Trim` (shared UE materials `M_Veh_Sedan_*`, built in `import_citykit_and_vehicles.py`) plus `Veh_Glass` and one textured `Veh_Sedan_Details` atlas.
- **Textures:** kept textured materials use BaseColor + MetallicRoughness/ORM + Normal (JPEG, quality 82–84; body at 1024 or 512, details 256–512). No occlusion map is exported separately (ORM packed by exporter).
- **Suggested UE material names:** `M_Veh_<Role>_<Part>` for textured mats, `M_Veh_Glass`, `M_Veh_Palette_Matte`, `M_Veh_Palette_Metal` (shared).

## Preview renders

`previews/contact_sheet.png` — one hero 3/4 view per role (3×2 sheet, exactly one image per vehicle); `previews/<role>.png` — individual 840×560 hero renders (`scripts/render_hero.py`). Previews render from the exported GLB with `UCX_*` meshes hidden.

## Rebuild / reprocess

```
# 1. raw downloads (already done via Blender MCP Sketchfab import -> exported raw GLB)
#    raw downloads are archived (git-ignored) at signature-required-blend/_archive/vehicles_v2_source_20261225/;
#    move them back to game/exports/vehicles_v2/source/<role>_raw.glb to re-run the script (~90 MB, not for shipping)
# 2. process + export final GLBs (writes vehicle_stats.json)
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup \
    -P scripts/process_vehicle.py -- taxi police van box_truck city_bus
# refined red sedan (do NOT run process_vehicle.py -- sedan; it would overwrite the refinement)
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup \
    -P scripts/refine_sedan.py
# 3. preview sheets
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup \
    -P scripts/render_hero.py     # all previews + contact_sheet.png
# or a single 4-view sheet: render_views.py -- sedan.glb previews/sedan.png --samples 24
```

Script: `scripts/process_vehicle.py` (`VEHICLES` config: raw path, tri budget, yaw, dropped meshes, glass materials, texture caps). `scripts/inspect_raw.py` prints raw object/material/bounds info.

## Attribution (CC-BY 4.0)

- Taxi & Police: "2001 Crown Victoria Taxi Game Prop" / "2001 Crown Victoria Police Interceptor Game Prop" by **haoliu95**.
- Sedan: "[FREE] Ford Crown Victoria 2005" by **Velrifea**.
- Van: "2003 Chevrolet Express GMC Savana 2500 Cargo Van" by **ddiaz-design**.
- Box truck: "LCT 3000 '07- Low poly model" by **DanielZhabotinsky**.
- City bus: "Generic Town Bus" by **own.guest**.

Research candidates and their metadata: `research/shortlist_details.json`, `research/candidates_raw.json`.

## Imported in UE (2026-12-25)

Imported to `/Game/SignatureRequired/City/VehiclesV2/<role>/StaticMeshes/<role>` via `tools/ue/import_citykit_and_vehicles.py`.
Materials rebuilt as classic lit `M_Veh_<Role>_<Slot>` (baseColor + ORM; normal maps dropped for the Web trim, ORM kept
only on 10 body/wheel sets, scalar rough/metal elsewhere); all kept textures clamped to 512 px; shared `M_Veh_Glass`,
`M_Veh_Palette_Matte`, `M_Veh_Palette_Metal`, plus `M_Veh_Sedan_Paint/Rim/Chrome/Trim` for the refined sedan. **Nanite is
disabled on every VehiclesV2 mesh** (the Web Cook drops Nanite; its auto fallback was what turned the cars — especially
the sedan — into broken meshes in the browser build). `SignatureTraffic.cpp MakeVehicle` uses one mesh per role, `Scale=1`,
`FrontYawOffset=90` (glTF import mirrors Y → mesh front is local −Y). Parked fleet in `make_city_map.py` uses yaw+180, scale 1.
Re-importing assets: run `import_citykit_and_vehicles.py`, then `optimize_vehicle_mats.py` (it skips the shared/sedan fixed
materials and keeps `M_Veh_Sedan_Veh_Sedan_Details` at rough 0.36 / metal 0.15).

