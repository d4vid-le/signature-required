import unreal, traceback
log = []
def L(s): log.append(str(s)); open("/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/city_mats_out.txt", "w").write("\n".join(log))
try:
    FX = unreal.MaterialEditingLibrary
    ST = unreal.MaterialSamplerType
    MP = unreal.MaterialProperty
    EAL = unreal.EditorAssetLibrary
    AT = unreal.AssetToolsHelpers.get_asset_tools()

    def add(mat, cls, x, y, **props):
        e = FX.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(a, ao, b, bi):
        if not FX.connect_material_expressions(a, ao, b, bi):
            raise RuntimeError("connect failed %s[%s] -> %s[%s]" % (a.get_class().get_name(), ao, b.get_class().get_name(), bi))

    def prop(a, ao, p):
        if not FX.connect_material_property(a, ao, p):
            raise RuntimeError("prop connect failed %s -> %s" % (a.get_class().get_name(), p))

    def new_mat(path, name):
        full = path + "/" + name
        if EAL.does_asset_exist(full):
            mat = unreal.load_asset(full)
            FX.delete_all_material_expressions(mat)
        else:
            mat = AT.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        mat.set_editor_property("two_sided", False)
        return mat

    def tex_mat(folder, name, tex_path=None, color=None, rough=0.75, metal=0.0, spec=0.4):
        mat = new_mat(folder, name)
        if tex_path:
            tex = unreal.load_asset(tex_path)
            if tex is None:
                raise RuntimeError("missing texture " + tex_path)
            samp = add(mat, unreal.MaterialExpressionTextureSampleParameter2D, -650, 0, parameter_name="BaseColorTex", texture=tex, sampler_type=ST.SAMPLERTYPE_COLOR)
            prop(samp, "RGB", MP.MP_BASE_COLOR)
        else:
            c = color or (0.5, 0.5, 0.5)
            vp = add(mat, unreal.MaterialExpressionVectorParameter, -650, 0, parameter_name="Color", default_value=unreal.LinearColor(c[0], c[1], c[2], 1.0))
            prop(vp, "RGB", MP.MP_BASE_COLOR)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 200, parameter_name="Roughness", default_value=rough), "", MP.MP_ROUGHNESS)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 320, parameter_name="Metallic", default_value=metal), "", MP.MP_METALLIC)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 440, parameter_name="Specular", default_value=spec), "", MP.MP_SPECULAR)
        return mat

    # ---- 1) road materials (ORM sampled as MASKS)
    ROAD_TEX = "/Game/SignatureRequired/Roads/Textures/"
    ROAD_MAT = "/Game/SignatureRequired/Roads/Materials"
    for nm, vc in [("MAT_Asphalt", True), ("MAT_Concrete_Sidewalk", True), ("MAT_Curb", False),
                   ("MAT_CastIron_Steel", False), ("MAT_RoadPaint_White", False), ("MAT_RoadPaint_Green", False)]:
        mat = new_mat(ROAD_MAT, nm)
        bc = add(mat, unreal.MaterialExpressionTextureSample, -600, -100, texture=unreal.load_asset(ROAD_TEX + nm + "_BaseColor"), sampler_type=ST.SAMPLERTYPE_COLOR)
        if vc:
            v = add(mat, unreal.MaterialExpressionVertexColor, -600, 80)
            mul = add(mat, unreal.MaterialExpressionMultiply, -250, -40)
            conn(bc, "RGB", mul, "A"); conn(v, "RGB", mul, "B")
            prop(mul, "", MP.MP_BASE_COLOR)
        else:
            prop(bc, "RGB", MP.MP_BASE_COLOR)
        orm = add(mat, unreal.MaterialExpressionTextureSample, -600, -420, texture=unreal.load_asset(ROAD_TEX + nm + "_ORM"), sampler_type=ST.SAMPLERTYPE_MASKS)
        prop(orm, "R", MP.MP_AMBIENT_OCCLUSION)
        prop(orm, "G", MP.MP_ROUGHNESS)
        prop(orm, "B", MP.MP_METALLIC)
        nrm = add(mat, unreal.MaterialExpressionTextureSample, -600, -740, texture=unreal.load_asset(ROAD_TEX + nm + "_Normal"), sampler_type=ST.SAMPLERTYPE_NORMAL)
        prop(nrm, "RGB", MP.MP_NORMAL)
        EAL.save_loaded_asset(mat)
    L("road materials rebuilt: 6")

    # ---- 2) city classic materials
    CM = "/Game/SignatureRequired/City/Mats"
    defs = {
        "M_Brownstone": ("/Game/SignatureRequired/City/Buildings/lenox_brownstones/Textures/Material_baseColor", 0.88, 0.0),
        "M_ClassicBuilding1": ("/Game/SignatureRequired/City/Buildings/ny_classic_homes/Textures/Building1_baseColor", 0.85, 0.0),
        "M_ClassicBuilding2": ("/Game/SignatureRequired/City/Buildings/ny_classic_homes/Textures/Building2_baseColor", 0.85, 0.0),
        "M_ClassicBuilding3": ("/Game/SignatureRequired/City/Buildings/ny_classic_homes/Textures/Building3_baseColor", 0.85, 0.0),
        "M_ClassicWalls": ("/Game/SignatureRequired/City/Buildings/ny_classic_homes/Textures/Walls_baseColor", 0.9, 0.0),
        "M_ClassicConstruction": ("/Game/SignatureRequired/City/Buildings/ny_classic_homes/Textures/Construction_baseColor", 0.85, 0.0),
        "M_ClassicFence": ("/Game/SignatureRequired/City/Buildings/ny_classic_homes/Textures/Fence_Trimsheet_baseColor", 0.7, 0.25),
        "M_NyBuilding": ("/Game/SignatureRequired/City/Buildings/ny_buildings_set/Textures/Material_003_diffuse", 0.82, 0.0),
        "M_Scaffolding": ("/Game/SignatureRequired/City/Streetscape/ny_scaffolding/Textures/DefaultMaterial_baseColor", 0.8, 0.1),
        "M_WaterTower": ("/Game/SignatureRequired/City/Streetscape/water_tower/Textures/Water_tower_baseColor", 0.85, 0.0),
        "M_FireHydrant": ("/Game/SignatureRequired/City/Streetscape/fire_hydrant/Textures/Base_baseColor", 0.55, 0.3),
        "M_StreetBin": ("/Game/SignatureRequired/City/Streetscape/trash_can/Textures/Material_baseColor", 0.75, 0.0),
        "M_BoxTruck": ("/Game/SignatureRequired/City/Vehicles/box_truck/Textures/TruckMt_baseColor", 0.55, 0.15),
        "M_CityBus": ("/Game/SignatureRequired/City/Vehicles/city_bus/Textures/standard_baseColor", 0.5, 0.2),
        "M_Taxi1": ("/Game/SignatureRequired/City/Vehicles/taxi_checker/Textures/Material_001_baseColor", 0.45, 0.2),
        "M_Taxi2": ("/Game/SignatureRequired/City/Vehicles/taxi_checker/Textures/Material_001_baseColor1", 0.45, 0.2),
        "M_CarPack1": ("/Game/SignatureRequired/City/Vehicles/car_pack/Textures/Material_001_baseColor", 0.4, 0.3),
        "M_CarPack2": ("/Game/SignatureRequired/City/Vehicles/car_pack/Textures/Material_002_baseColor", 0.4, 0.3),
        "M_CarPack3": ("/Game/SignatureRequired/City/Vehicles/car_pack/Textures/material_baseColor", 0.4, 0.3),
        "M_CarWheel": ("/Game/SignatureRequired/City/Vehicles/car_pack/Textures/wheel_baseColor", 0.8, 0.1),
    }
    mats = {}
    for nm, (tex, rough, metal) in defs.items():
        mats[nm] = tex_mat(CM, nm, tex, rough=rough, metal=metal)
        EAL.save_loaded_asset(mats[nm])
    mats["M_StreetLight"] = tex_mat(CM, "M_StreetLight", None, color=(0.09, 0.11, 0.10), rough=0.5, metal=0.65)
    mats["M_StreetLightGlass"] = tex_mat(CM, "M_StreetLightGlass", None, color=(0.92, 0.86, 0.68), rough=0.35, metal=0.0)
    mats["M_TrafficLight"] = tex_mat(CM, "M_TrafficLight", None, color=(0.07, 0.08, 0.09), rough=0.55, metal=0.35)
    mats["M_CarGlass"] = tex_mat(CM, "M_CarGlass", None, color=(0.05, 0.07, 0.09), rough=0.12, metal=0.25, spec=0.6)
    for nm in ("M_StreetLight", "M_StreetLightGlass", "M_TrafficLight", "M_CarGlass"):
        EAL.save_loaded_asset(mats[nm])
    L("city mats: %d" % len(mats))

    # ---- 3) remap meshes
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    def remap_folder(folder, slot_to_mat, default=None):
        n = 0; missing = set()
        for a in ar.get_assets_by_path(folder, recursive=True):
            if str(a.asset_class_path.asset_name) != "StaticMesh":
                continue
            p = str(a.package_name)
            m = unreal.load_asset(p)
            if not m:
                L("FAIL load " + p); continue
            for i, sm in enumerate(m.static_materials):
                slot = str(sm.material_slot_name)
                key = slot
                target = slot_to_mat.get(key) or slot_to_mat.get(key.lower()) or default
                if target is None:
                    missing.add(slot); continue
                m.set_material(i, mats[target])
            EAL.save_loaded_asset(m)
            n += 1
        L("remap %s: %d meshes, missing slots=%s" % (folder, n, sorted(missing)))

    remap_folder("/Game/SignatureRequired/City/Buildings/lenox_brownstones", {"Material": "M_Brownstone"})
    remap_folder("/Game/SignatureRequired/City/Buildings/ny_classic_homes", {
        "Building1": "M_ClassicBuilding1", "Building2": "M_ClassicBuilding2", "Building3": "M_ClassicBuilding3",
        "Walls": "M_ClassicWalls", "Construction": "M_ClassicConstruction", "Fence_Trimsheet": "M_ClassicFence"})
    remap_folder("/Game/SignatureRequired/City/Buildings/ny_buildings_set", {"Material_003": "M_NyBuilding", "material_0": "M_NyBuilding"})
    remap_folder("/Game/SignatureRequired/City/Streetscape/ny_scaffolding", {"DefaultMaterial": "M_Scaffolding"})
    remap_folder("/Game/SignatureRequired/City/Streetscape/water_tower", {"Water_tower": "M_WaterTower"})
    remap_folder("/Game/SignatureRequired/City/Streetscape/fire_hydrant", {"Base": "M_FireHydrant"})
    remap_folder("/Game/SignatureRequired/City/Streetscape/trash_can", {"Material": "M_StreetBin"})
    remap_folder("/Game/SignatureRequired/City/Streetscape/street_light", {"Street_Light_Mat": "M_StreetLight", "Glass": "M_StreetLightGlass"})
    remap_folder("/Game/SignatureRequired/City/Streetscape/traffic_light", {"White": "M_TrafficLight"})
    remap_folder("/Game/SignatureRequired/City/Vehicles/box_truck", {"TruckMt": "M_BoxTruck", "glassmt": "M_CarGlass"})
    remap_folder("/Game/SignatureRequired/City/Vehicles/city_bus", {"standard": "M_CityBus"})
    remap_folder("/Game/SignatureRequired/City/Vehicles/taxi_checker", {"Material_001": "M_Taxi1", "Material_002": "M_Taxi2"})
    remap_folder("/Game/SignatureRequired/City/Vehicles/car_pack", {"Material_001": "M_CarPack1", "Material_002": "M_CarPack2", "material_0011": "M_CarPack3", "wheel": "M_CarWheel"})

    # ---- 4) cap texture sizes on the textures used by the new city materials
    caps = {
        "Buildings/lenox_brownstones/Textures/Material_baseColor": 1024,
        "Buildings/ny_classic_homes/Textures/Building1_baseColor": 1024,
        "Buildings/ny_classic_homes/Textures/Building2_baseColor": 1024,
        "Buildings/ny_classic_homes/Textures/Building3_baseColor": 1024,
        "Buildings/ny_classic_homes/Textures/Walls_baseColor": 512,
        "Buildings/ny_classic_homes/Textures/Construction_baseColor": 512,
        "Buildings/ny_classic_homes/Textures/Fence_Trimsheet_baseColor": 512,
        "Buildings/ny_buildings_set/Textures/Material_003_diffuse": 1024,
        "Streetscape/ny_scaffolding/Textures/DefaultMaterial_baseColor": 512,
        "Streetscape/water_tower/Textures/Water_tower_baseColor": 512,
        "Streetscape/fire_hydrant/Textures/Base_baseColor": 512,
        "Streetscape/trash_can/Textures/Material_baseColor": 512,
        "Vehicles/box_truck/Textures/TruckMt_baseColor": 512,
        "Vehicles/city_bus/Textures/standard_baseColor": 512,
        "Vehicles/taxi_checker/Textures/Material_001_baseColor": 512,
        "Vehicles/taxi_checker/Textures/Material_001_baseColor1": 512,
        "Vehicles/car_pack/Textures/Material_001_baseColor": 512,
        "Vehicles/car_pack/Textures/Material_002_baseColor": 512,
        "Vehicles/car_pack/Textures/material_baseColor": 512,
        "Vehicles/car_pack/Textures/wheel_baseColor": 512,
    }
    for rel, sz in caps.items():
        tp = "/Game/SignatureRequired/City/" + rel
        t = unreal.load_asset(tp)
        if not t:
            L("MISSING TEX " + tp); continue
        t.set_editor_property("max_texture_size", sz)
        EAL.save_loaded_asset(t)
    L("capped %d textures" % len(caps))
    L("DONE")
except Exception:
    L(traceback.format_exc())
