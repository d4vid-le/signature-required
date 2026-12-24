import unreal, traceback
log = []
def L(s):
    log.append(str(s)); open("/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/barrier_mats_out.txt", "w").write("\n".join(log))
try:
    FX = unreal.MaterialEditingLibrary
    ST = unreal.MaterialSamplerType
    MP = unreal.MaterialProperty
    EAL = unreal.EditorAssetLibrary
    AT = unreal.AssetToolsHelpers.get_asset_tools()
    CM = "/Game/SignatureRequired/City/Mats"
    BT = "/Game/SignatureRequired/City/Streetscape/barrier_cone_pack/Textures/"
    BP = "/Game/SignatureRequired/City/Streetscape/barrier_cone_pack/StaticMeshes"
    def make(name, tex, rough=0.7, metal=0.0):
        full = CM + "/" + name
        if EAL.does_asset_exist(full):
            mat = unreal.load_asset(full); FX.delete_all_material_expressions(mat)
        else:
            mat = AT.create_asset(name, CM, unreal.Material, unreal.MaterialFactoryNew())
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        t = unreal.load_asset(BT + tex)
        if t is None: raise RuntimeError("missing tex " + tex)
        s = FX.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -650, 0)
        s.set_editor_property("parameter_name", "BaseColorTex"); s.set_editor_property("texture", t); s.set_editor_property("sampler_type", ST.SAMPLERTYPE_COLOR)
        FX.connect_material_property(s, "RGB", MP.MP_BASE_COLOR)
        r = FX.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, 200)
        r.set_editor_property("parameter_name", "Roughness"); r.set_editor_property("default_value", rough)
        FX.connect_material_property(r, "", MP.MP_ROUGHNESS)
        m = FX.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, 320)
        m.set_editor_property("parameter_name", "Metallic"); m.set_editor_property("default_value", metal)
        FX.connect_material_property(m, "", MP.MP_METALLIC)
        EAL.save_loaded_asset(mat)
        return mat
    defs = {
        "M_BarrierCone1": ("None_001_baseColor", 0.55, 0.0),
        "M_BarrierCone2": ("None_002_baseColor", 0.55, 0.0),
        "M_BarrierCone3": ("None_004_baseColor", 0.55, 0.0),
        "M_BarrierBarrel1": ("None_baseColor", 0.55, 0.0),
        "M_BarrierBarrel2": ("None_003_baseColor", 0.55, 0.0),
        "M_BarrierConcrete": ("barrier_baseColor", 0.85, 0.0),
        "M_BarrierConcretePaint": ("barrier_painted_baseColor", 0.75, 0.05),
        "M_BarrierWall": ("wall_barrier_baseColor", 0.85, 0.0),
        "M_BarrierWallPaint": ("wall_barrier_painted_baseColor", 0.75, 0.05),
        "M_BarrierShort": ("short_barrier_baseColor", 0.75, 0.05),
        "M_BarrierShortPaint": ("short_barrier_painted_baseColor", 0.75, 0.05),
        "M_BarrierShortSign": ("short_barrier_signed_baseColor", 0.75, 0.05),
    }
    mats = {}
    for nm, (tex, rough, metal) in defs.items():
        mats[nm] = make(nm, tex, rough, metal)
    L("mats built: %d" % len(mats))
    # remap barrier meshes (slot name -> material)
    slot_map = {
        "None_001": "M_BarrierCone1", "None_002": "M_BarrierCone2", "None_004": "M_BarrierCone3",
        "Null": "M_BarrierBarrel1", "None_003": "M_BarrierBarrel2",
        "barrier": "M_BarrierConcrete", "barrier_painted": "M_BarrierConcretePaint",
        "wall_barrier": "M_BarrierWall", "wall_barrier_painted": "M_BarrierWallPaint",
        "short_barrier": "M_BarrierShort", "short_barrier_painted": "M_BarrierShortPaint",
        "short_barrier_signed": "M_BarrierShortSign",
    }
    for a in unreal.AssetRegistryHelpers.get_asset_registry().get_assets_by_path(BP, recursive=False):
        if str(a.asset_class_path.asset_name) != "StaticMesh": continue
        name = str(a.asset_name)
        if name not in ("Object_3", "Object_4", "Object_5", "Object_6", "Object_7", "Object_11", "Object_12", "Object_13", "Object_14", "Object_15", "Object_16", "Object_17"):
            continue
        mesh = unreal.load_asset(str(a.package_name))
        slots = []
        for i, sm in enumerate(mesh.static_materials):
            slot = str(sm.material_slot_name)
            tgt = slot_map.get(slot)
            slots.append("%s->%s" % (slot, tgt))
            if tgt:
                mesh.set_material(i, mats[tgt])
        EAL.save_loaded_asset(mesh)
        L("%s slots %s" % (name, slots))
    # cap barrier textures to 512
    caps = ["None_001_baseColor", "None_002_baseColor", "None_004_baseColor", "None_baseColor", "None_003_baseColor",
            "barrier_baseColor", "barrier_painted_baseColor", "wall_barrier_baseColor", "wall_barrier_painted_baseColor",
            "short_barrier_baseColor", "short_barrier_painted_baseColor", "short_barrier_signed_baseColor"]
    n = 0
    for c in caps:
        t = unreal.load_asset(BT + c)
        if t:
            t.set_editor_property("max_texture_size", 512)
            EAL.save_loaded_asset(t); n += 1
    L("capped %d textures" % n)
    L("DONE")
except Exception:
    L(traceback.format_exc())
