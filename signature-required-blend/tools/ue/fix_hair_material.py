#!/usr/bin/env python3
"""Fix the rider hair looking translucent / patchy-white in UE + browser.

The glTF exports `Ch31_hair` with alphaMode=BLEND (Blender: alpha hashed). Unreal's Interchange
import turns that into a Substrate "Colored Transmittance" translucent material with Subsurface
Profile shading, so the hair shell is backlit/transparent (white crescent from behind, white
patches on the crown in the mobile/web renderer).

This script builds a classic opaque-masked hair material that matches the Blender source
(Base Color RGB x Tint, Alpha -> Opacity Mask, two-sided, Default Lit, Roughness 0.5,
Specular 0.4) and assigns it to the hair material slot of Ch31_Hair and Ch31_Eyelashes.
Idempotent: reuse the same material asset and rebuild its graph in place.

Run headless (commandlet):
  UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=fix_hair_material.py -unattended -nullrhi
"""
import unreal

FX = unreal.MaterialEditingLibrary
RIDER = "/Game/SignatureRequired/Rider_v2/rider"
MAT_PATH = RIDER + "/Materials"
MAT_NAME = "M_Hair_Masked"
HAIR_TEX = RIDER + "/Textures/Ch31_hair_BaseColor"
TARGET_MESHES = ["Ch31_Hair", "Ch31_Eyelashes"]
OLD_MAT = MAT_PATH + "/Ch31_hair"

out = []


def add(mat, cls, x, y, **props):
    e = FX.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def conn(a, ao, b, bi):
    if not FX.connect_material_expressions(a, ao, b, bi):
        raise RuntimeError("connect failed %s[%s] -> %s[%s] outs=%s ins=%s" % (
            a.get_class().get_name(), ao, b.get_class().get_name(), bi,
            [str(n) for n in FX.get_material_expression_output_names(a)],
            [str(n) for n in FX.get_material_expression_input_names(b)]))


def prop(a, ao, p):
    if not FX.connect_material_property(a, ao, p):
        raise RuntimeError("property connect failed %s -> %s" % (a.get_class().get_name(), p))


tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
full = MAT_PATH + "/" + MAT_NAME
if not eal.does_directory_exist(MAT_PATH):
    eal.make_directory(MAT_PATH)

if eal.does_asset_exist(full):
    mat = unreal.load_asset(full)
    FX.delete_all_material_expressions(mat)
else:
    mat = tools.create_asset(MAT_NAME, MAT_PATH, unreal.Material, unreal.MaterialFactoryNew())
if mat is None:
    raise RuntimeError("could not create " + full)

mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
mat.set_editor_property("two_sided", True)
mat.set_editor_property("opacity_mask_clip_value", 0.33)
mat.set_editor_property("used_with_skeletal_mesh", True)

hair_tex = unreal.load_asset(HAIR_TEX)
if hair_tex is None:
    raise RuntimeError("missing hair texture " + HAIR_TEX)

uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
samp = add(mat, unreal.MaterialExpressionTextureSampleParameter2D, -760, 0,
           parameter_name="BaseColorTex", texture=hair_tex)
conn(uv, "", samp, "UVs")

tint = add(mat, unreal.MaterialExpressionVectorParameter, -760, 320,
           parameter_name="Tint", default_value=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
base_mul = add(mat, unreal.MaterialExpressionMultiply, -420, 60)
conn(samp, "RGB", base_mul, "A")
conn(tint, "RGB", base_mul, "B")
prop(base_mul, "", unreal.MaterialProperty.MP_BASE_COLOR)

prop(samp, "A", unreal.MaterialProperty.MP_OPACITY_MASK)

rough = add(mat, unreal.MaterialExpressionScalarParameter, -420, 320,
            parameter_name="Roughness", default_value=0.5)
prop(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
spec = add(mat, unreal.MaterialExpressionScalarParameter, -420, 440,
           parameter_name="Specular", default_value=0.4)
prop(spec, "", unreal.MaterialProperty.MP_SPECULAR)

# No renderer in a commandlet: the graph is saved and the editor/cook compiles the shaders on load.
try:
    FX.recompile_material(mat)
except Exception as e:
    out.append("recompile skipped (%s)" % str(e).splitlines()[0][:90])
try:
    FX.layout_material_expressions(mat)
except Exception:
    pass
out.append("material built: %s (exprs=%d)" % (full, FX.get_num_material_expressions(mat)))

# save material
ok = unreal.EditorLoadingAndSavingUtils.save_packages([mat.get_outermost()], False)
out.append("material saved=%r" % ok)

# --- assign to the two hair meshes via the SkeletalMesh editor subsystem (MaterialInterface slot property)
old = unreal.load_asset(OLD_MAT)
sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
new_ref = "/Script/Engine.Material'/Game/SignatureRequired/Rider_v2/rider/Materials/" + MAT_NAME + "." + MAT_NAME + "'"
for name in TARGET_MESHES:
    mesh = unreal.load_asset(RIDER + "/SkeletalMeshes/" + name)
    if mesh is None:
        out.append("MISSING mesh " + name)
        continue
    changed = 0
    for slot in sub.list_material_slots(mesh):
        slot_name = str(slot.editor_property.name) if hasattr(slot, "editor_property") else None
    # slot names: use get_material_slot_properties on each known slot name from the mesh's materials array
    for mi in mesh.get_editor_property("materials"):
        cur = mi.get_editor_property("material_interface")
        slot = str(mi.get_editor_property("material_slot_name"))
        if cur is not None and (cur == old or "Ch31_hair" in cur.get_name() or slot == "Ch31_hair"):
            sub.set_material_slot_properties(mesh, slot, {"MaterialInterface": new_ref})
            changed += 1
    if changed > 0:
        try:
            unreal.EditorLoadingAndSavingUtils.save_packages([mesh.get_outermost()], False)
        except Exception as e:
            out.append("  mesh save err %r" % (e,))
    now = [str(mi.get_editor_property("material_interface").get_name()) if mi.get_editor_property("material_interface") else None for mi in mesh.get_editor_property("materials")]
    out.append("%s: changed=%d mats=%s" % (name, changed, now))

open("/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/fix_hair_out.txt", "w").write("\n".join(out))
print("\n".join(out))
