"""Trim vehicle v2 materials/textures for the Web build:
- drop normal maps from all M_Veh_* materials
- keep ORM (packed roughness/metal) only for the hero body/wheel mats, scalar rough/metal elsewhere
- clamp every VehiclesV2 texture to 512 px and delete now-unreferenced textures
Run: UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=tools/ue/optimize_vehicle_mats.py ...
"""
import unreal, traceback
OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/optimize_veh_out.txt"
LOG = []
def L(s):
    LOG.append(str(s)); open(OUT, "w").write("\n".join(LOG))
VEH = "/Game/SignatureRequired/City/VehiclesV2"
VEH_MAT = VEH + "/Materials"
ROLES = ["taxi", "police", "sedan", "van", "box_truck", "city_bus"]
KEEP_MR = {
    "Taxi_main_frame", "Taxi_wheels_and_parts",
    "Police_main_frame_001", "Police_wheels_and_parts_001",
    "Van_CGphong16SG1", "Van_CGphong2SG1", "Van_CGphong3SG1", "Van_CGphong15SG1",
    "BoxTruck_UCB_BOTTOM", "BoxTruck_RB1c_Tire_1k",
}
# Fixed materials that are built with their own scalar PBR values (not rebuilt here).
SHARED_VEH_MATS = {
    "M_Veh_Glass", "M_Veh_Palette_Matte", "M_Veh_Palette_Metal",
    "M_Veh_Sedan_Paint", "M_Veh_Sedan_Rim", "M_Veh_Sedan_Chrome", "M_Veh_Sedan_Trim",
}
# BaseColor-only materials that should keep a specific roughness/metallic instead of the fallback.
SCALARS = {
    "Sedan_Veh_Sedan_Details": (0.36, 0.15),
}
MAT = unreal.MaterialProperty
ST = unreal.MaterialSamplerType
FX = unreal.MaterialEditingLibrary
AR = unreal.AssetRegistryHelpers.get_asset_registry()
EAL = unreal.EditorAssetLibrary

try:
    # gather material assets named M_Veh_<Role>_*
    mats = []
    for a in AR.get_assets_by_path(VEH_MAT, recursive=True):
        if str(a.asset_class_path.asset_name) == "Material":
            name = str(a.package_name).split("/")[-1]
            if name.startswith("M_Veh_") and name not in SHARED_VEH_MATS:
                mats.append((name, str(a.package_name)))
    L("vehicle mats: %d" % len(mats))
    USED = set()
    for name, path in mats:
        mat = unreal.load_asset(path)
        key = name[len("M_Veh_"):]
        def tex_of(expr):
            if expr is None:
                return None
            try:
                if isinstance(expr, unreal.MaterialExpressionTextureSample):
                    return expr.get_editor_property("texture")
            except Exception:
                pass
            return None
        bc_in = FX.get_material_property_input_node(mat, MAT.MP_BASE_COLOR)
        mr_in = FX.get_material_property_input_node(mat, MAT.MP_METALLIC)
        bc_tex = tex_of(bc_in)
        mr_tex = tex_of(mr_in)
        if bc_tex is None:
            L("SKIP %s: no base texture found" % name); continue
        keep_mr = key in KEEP_MR and mr_tex is not None
        USED.add(bc_tex.get_path_name().split(".")[0])
        if keep_mr:
            USED.add(mr_tex.get_path_name().split(".")[0])
        FX.delete_all_material_expressions(mat)
        bc = FX.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, -100)
        bc.set_editor_property("texture", bc_tex)
        bc.set_editor_property("sampler_type", ST.SAMPLERTYPE_COLOR)
        FX.connect_material_property(bc, "RGB", MAT.MP_BASE_COLOR)
        if keep_mr:
            orm = FX.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -600, -420)
            orm.set_editor_property("texture", mr_tex)
            orm.set_editor_property("sampler_type", ST.SAMPLERTYPE_MASKS)
            FX.connect_material_property(orm, "R", MAT.MP_AMBIENT_OCCLUSION)
            FX.connect_material_property(orm, "G", MAT.MP_ROUGHNESS)
            FX.connect_material_property(orm, "B", MAT.MP_METALLIC)
        else:
            fallback_rough, fallback_metal = SCALARS.get(key, (0.55, 0.15))
            for (pname, val, y) in (("Roughness", fallback_rough, 200), ("Metallic", fallback_metal, 320), ("Specular", 0.4, 440)):
                p = FX.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, y)
                p.set_editor_property("parameter_name", pname)
                p.set_editor_property("default_value", val)
                FX.connect_material_property(p, "", getattr(MAT, "MP_" + pname.upper()))
        EAL.save_loaded_asset(mat)
        L("REBUILT %-44s base=%-28s mr=%s" % (name, bc_tex.get_name(), (mr_tex.get_name() if keep_mr else "-")))
    # clamp used textures to 512; delete every texture asset no rebuilt material references
    L("USED textures=%d" % len(USED))
    for role in ROLES:
        tdir = VEH + "/" + role + "/Textures"
        kept = 0; n_del = 0
        for a in list(AR.get_assets_by_path(tdir, recursive=True)):
            p = str(a.package_name); nm = p.split("/")[-1]
            if p in USED:
                t = unreal.load_asset(p)
                try:
                    t.set_editor_property("max_texture_size", 512)
                    EAL.save_loaded_asset(t)
                except Exception as ex:
                    L("maxsize err %s %r" % (nm, ex))
                kept += 1
            else:
                try:
                    if EAL.delete_asset(p):
                        n_del += 1
                except Exception as ex:
                    L("del err %s %r" % (nm, ex))
        L("role %-10s textures kept=%d deleted=%d" % (role, kept, n_del))
    L("ALL DONE")
except Exception:
    L(traceback.format_exc())
