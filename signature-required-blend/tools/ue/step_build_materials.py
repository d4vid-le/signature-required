import unreal
import os
import traceback

BASE = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend"
LOG = os.path.join(BASE, "tools", "ue", "logs", "11_materials.log")
f = open(LOG, "w")

mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
ST = unreal.MaterialSamplerType

ROAD_TEX = "/Game/SignatureRequired/Roads/Textures/"
ROAD_MAT = "/Game/SignatureRequired/Roads/Materials"
PARK_TEX = "/Game/SignatureRequired/Park/Textures/"
PARK_MAT = "/Game/SignatureRequired/Park/Materials"


def new_mat(folder, name):
    path = folder + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return at.create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())


def add_sample(mat, tex_path, sampler, x, y):
    tex = unreal.load_asset(tex_path)
    if tex is None:
        raise RuntimeError("missing texture " + tex_path)
    e = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
    e.set_editor_property("texture", tex)
    e.set_editor_property("sampler_type", sampler)
    return e


def add_const(mat, value, x, y):
    e = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
    e.set_editor_property("r", float(value))
    return e


def finish(mat, path):
    mel.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    f.write("  BUILT %s\n" % path)


def build_pbr(folder, name, tex_prefix, tex_dir, has_textures=True, vc=False, rough=None, metallic=None,
              normal_suffix="_Normal", emissive=None, masked=False, two_sided=False):
    mat = new_mat(folder, name)
    if masked:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    if two_sided:
        mat.set_editor_property("two_sided", True)
    bc = add_sample(mat, tex_dir + tex_prefix + "_BaseColor" if has_textures and tex_dir.endswith("Roads/Textures/") else tex_dir + tex_prefix, ST.SAMPLERTYPE_COLOR, -500, -100)
    if vc:
        v = mel.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -500, 80)
        mul = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -220, -40)
        mel.connect_material_expressions(bc, "RGB", mul, "A")
        mel.connect_material_expressions(v, "RGB", mul, "B")
        mel.connect_material_property(mul, "", MP.MP_BASE_COLOR)
    else:
        mel.connect_material_property(bc, "RGB", MP.MP_BASE_COLOR)
    if masked:
        mel.connect_material_property(bc, "A", MP.MP_OPACITY_MASK)
    if tex_dir.endswith("Roads/Textures/"):
        orm = add_sample(mat, tex_dir + tex_prefix + "_ORM", ST.SAMPLERTYPE_LINEAR_COLOR, -500, -420)
        mel.connect_material_property(orm, "R", MP.MP_AMBIENT_OCCLUSION)
        mel.connect_material_property(orm, "G", MP.MP_ROUGHNESS)
        mel.connect_material_property(orm, "B", MP.MP_METALLIC)
        nm = add_sample(mat, tex_dir + tex_prefix + "_Normal", ST.SAMPLERTYPE_NORMAL, -500, -740)
        mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
    else:
        if rough is not None:
            mel.connect_material_property(add_const(mat, rough, -250, 200), "", MP.MP_ROUGHNESS)
        if metallic is not None:
            mel.connect_material_property(add_const(mat, metallic, -250, 300), "", MP.MP_METALLIC)
        if normal_suffix:
            npath = tex_dir + tex_prefix + normal_suffix
            if unreal.EditorAssetLibrary.does_asset_exist(npath):
                nm = add_sample(mat, npath, ST.SAMPLERTYPE_NORMAL, -500, -740)
                mel.connect_material_property(nm, "RGB", MP.MP_NORMAL)
        if emissive is not None:
            cv = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -250, 420)
            cv.set_editor_property("constant", unreal.LinearColor(emissive[0], emissive[1], emissive[2], 1.0))
            mel.connect_material_property(cv, "", MP.MP_EMISSIVE_COLOR)
    finish(mat, folder + "/" + name)


try:
    f.write("== ROADS\n"); f.flush()
    for nm, vc in [("MAT_Asphalt", True), ("MAT_Concrete_Sidewalk", True), ("MAT_Curb", False),
                   ("MAT_CastIron_Steel", False), ("MAT_RoadPaint_White", False), ("MAT_RoadPaint_Green", False)]:
        try:
            build_pbr(ROAD_MAT, nm, nm, ROAD_TEX, has_textures=True, vc=vc)
        except Exception:
            f.write("  ERR %s %s\n" % (nm, traceback.format_exc().splitlines()[-1]))
    f.write("== PARK\n"); f.flush()
    defs = [
        # name, tex, rough, metallic, vc, normal_suffix, emissive, masked, two_sided
        ("MAT_Park_Asphalt", "asphalt", 0.82, 0.0, True, None, None, False, False),
        ("MAT_Park_PathDirt", "pathdirt", 0.88, 0.0, False, None, None, False, False),
        ("MAT_Park_Grass", "grass", 0.92, 0.0, True, None, None, False, False),
        ("MAT_Park_Rock", "rock", 0.80, 0.0, False, "_n", None, False, False),
        ("MAT_Park_Stone_Block", "stone", 0.78, 0.0, False, "_n", None, False, False),
        ("MAT_Park_Iron", "iron", 0.50, 0.72, False, None, None, False, False),
        ("MAT_Park_Wood", "wood", 0.70, 0.0, False, None, None, False, False),
        ("MAT_Park_Foliage", "foliage", 0.85, 0.0, False, None, None, True, True),
        ("MAT_Park_Bark", "bark", 0.80, 0.0, False, None, None, False, False),
        ("MAT_Park_Water", "water", 0.22, 0.0, False, "_n", (0.012, 0.024, 0.029), False, False),
        ("MAT_Park_Sign", "sign", 0.50, 0.0, False, None, None, False, False),
        ("MAT_Park_Skyline_Card", "skyline", 0.90, 0.0, False, None, None, False, False),
    ]
    for (nm, tex, rough, metallic, vc, nsfx, emis, masked, two) in defs:
        try:
            build_pbr(PARK_MAT, nm, tex, PARK_TEX, has_textures=True, vc=vc, rough=rough, metallic=metallic,
                      normal_suffix=nsfx, emissive=emis, masked=masked, two_sided=two)
        except Exception:
            f.write("  ERR %s %s\n" % (nm, traceback.format_exc().splitlines()[-1]))
    f.write("DONE\n")
except Exception:
    f.write(traceback.format_exc())
finally:
    f.close()
