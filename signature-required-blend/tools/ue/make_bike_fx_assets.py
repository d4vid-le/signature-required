#!/usr/bin/env python3
"""Create/refresh the bike FX assets in the UE project (run inside the editor's Python, e.g. via
MCP execute_python or the Python console):

  /Game/SignatureRequired/Bike/FX/T_SpeedLines    radial speed-line mask (generated PNG)
  /Game/SignatureRequired/Bike/FX/T_Halo          marbled halo ring mask (generated PNG)
  /Game/SignatureRequired/Bike/FX/M_Halo          unlit translucent golden ring quad (HaloTex, Color, Intensity)
  /Game/SignatureRequired/Bike/FX/M_SkidMark      unlit translucent soft-edged strip; reads
                                                  PerInstanceCustomData(0)=intensity, (1)=birth time,
                                                  fades over 1/FadeRate seconds; params Opacity, FadeRate
  /Game/SignatureRequired/Bike/FX/M_Dust          unlit translucent radial puff (Opacity, Color params)
  /Game/SignatureRequired/Bike/FX/M_SpeedLines    unlit translucent overlay quad (Tex, Color, Intensity)
  /Game/SignatureRequired/Bike/FX/Audio/SW_TireScrub   looping tyre scrub bed
  /Game/SignatureRequired/Bike/FX/Audio/SW_Wind        looping wind bed
  /Game/SignatureRequired/Bike/FX/Audio/SW_ChainWhir   looping chain/pedal whirr (1 pedal revolution)
  /Game/SignatureRequired/Bike/FX/Audio/SW_SkidChirp   one-shot lock-up chirp
  /Game/SignatureRequired/Bike/FX/Audio/SW_ExitWhoosh  one-shot slingshot whoosh

Idempotent: rebuilds materials in place and re-imports the WAV/PNG sources from
tools/ue/audio_src/ and tools/ue/fx_src/ (generate those with make_bike_audio.py and
make_bike_textures.py). Safe to run while the editor is in PIE.
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend/tools/ue"
AUDIO_SRC = os.path.join(HERE, "audio_src")
FX_SRC = os.path.join(HERE, "fx_src")
FX_PATH = "/Game/SignatureRequired/Bike/FX"
AUDIO_PATH = FX_PATH + "/Audio"

mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
log = []


def _inputs(expr):
    return [str(n) for n in mel.get_material_expression_input_names(expr)]


def _outputs(expr):
    return [str(n) for n in mel.get_material_expression_output_names(expr)]


def add(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def connect(from_expr, from_out, to_expr, to_in):
    ok = mel.connect_material_expressions(from_expr, from_out, to_expr, to_in)
    if not ok:
        raise RuntimeError("connect failed: %s[%r] -> %s[%r]; outs=%s ins=%s" % (
            type(from_expr).__name__, from_out, type(to_expr).__name__, to_in, _outputs(from_expr), _inputs(to_expr)))
    return ok


def connect_prop(from_expr, from_out, prop):
    ok = mel.connect_material_property(from_expr, from_out, prop)
    if not ok:
        raise RuntimeError("connect property failed: %s[%r] -> %s; outs=%s" % (type(from_expr).__name__, from_out, prop, _outputs(from_expr)))
    return ok


def fresh_asset(name, path, cls, factory):
    full = path + "/" + name
    # Rebuild in place when it already exists (EditorAssetLibrary refuses deletes/saves during PIE).
    if eal.does_asset_exist(full):
        mat = unreal.load_asset(full)
        if mat is not None:
            mel.delete_all_material_expressions(mat)
            return mat
    mat = tools.create_asset(name, path, cls, factory)
    if mat is None:
        raise RuntimeError("could not create asset " + full)
    return mat


def save_package(asset):
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False)
    if not ok:
        raise RuntimeError("failed to save package for " + asset.get_path_name())
    return ok


def new_unlit_material(name):
    mat = fresh_asset(name, FX_PATH, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    return mat


def import_asset(src, dest_path, dest_name):
    if not os.path.exists(src):
        raise RuntimeError("missing source " + src)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True
    tools.import_asset_tasks([task])
    asset = unreal.load_asset(dest_path + "/" + dest_name)
    if asset is None:
        raise RuntimeError("import produced no asset for " + dest_name)
    return asset


# --------------------------------------------------------------------------- textures & audio

def import_textures():
    tex = import_asset(os.path.join(FX_SRC, "speed_lines.png"), FX_PATH, "T_SpeedLines")
    save_package(tex)
    log.append("texture T_SpeedLines -> %s (%s)" % (tex.get_path_name(), tex.get_class().get_name()))
    halo = import_asset(os.path.join(FX_SRC, "halo_ring.png"), FX_PATH, "T_Halo")
    save_package(halo)
    log.append("texture T_Halo -> %s (%s)" % (halo.get_path_name(), halo.get_class().get_name()))
    return tex, halo


def import_audio():
    sounds = [
        ("SW_TireScrub", True),
        ("SW_Wind", True),
        ("SW_ChainWhir", True),
        ("SW_SkidChirp", False),
        ("SW_ExitWhoosh", False),
    ]
    for name, looping in sounds:
        src = os.path.join(AUDIO_SRC, name + ".wav")
        asset = import_asset(src, AUDIO_PATH, name)
        try:
            asset.set_editor_property("looping", bool(looping))
        except Exception as e:
            log.append("looping prop failed on %s: %r" % (name, e))
        save_package(asset)
        log.append("audio %s (%s) looping=%s" % (name, asset.get_class().get_name(), asset.get_editor_property("looping")))


# --------------------------------------------------------------------------- materials

def build_dust():
    mat = new_unlit_material("M_Dust")
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    half = add(mat, unreal.MaterialExpressionConstant2Vector, -900, 160, r=0.5, g=0.5)
    sub = add(mat, unreal.MaterialExpressionSubtract, -660, 40)
    connect(uv, "", sub, "A")
    connect(half, "", sub, "B")
    dot = add(mat, unreal.MaterialExpressionDotProduct, -480, 40)
    connect(sub, "", dot, "A")
    connect(sub, "", dot, "B")
    four = add(mat, unreal.MaterialExpressionConstant, -480, 200, r=4.0)
    mul = add(mat, unreal.MaterialExpressionMultiply, -300, 80)
    connect(dot, "", mul, "A")
    connect(four, "", mul, "B")
    om = add(mat, unreal.MaterialExpressionOneMinus, -140, 80)
    connect(mul, "", om, "")
    sat = add(mat, unreal.MaterialExpressionSaturate, 20, 80)
    connect(om, "", sat, "")
    op = add(mat, unreal.MaterialExpressionScalarParameter, -140, 240, parameter_name="Opacity", default_value=1.0)
    opmul = add(mat, unreal.MaterialExpressionMultiply, 180, 120)
    connect(sat, "", opmul, "A")
    connect(op, "", opmul, "B")
    connect_prop(opmul, "", unreal.MaterialProperty.MP_OPACITY)
    col = add(mat, unreal.MaterialExpressionVectorParameter, 180, 300,
              parameter_name="Color", default_value=unreal.LinearColor(0.62, 0.58, 0.52, 1.0))
    connect_prop(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_Dust built")


def build_skid_mark():
    mat = new_unlit_material("M_SkidMark")
    mat.set_editor_property("used_with_instanced_static_meshes", True)

    # soft strip across the tyre width: falloff = saturate(1 - (V - 0.5)^2 * 4)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -1400, 0)
    axis = add(mat, unreal.MaterialExpressionConstant2Vector, -1400, 160, r=0.0, g=1.0)
    v = add(mat, unreal.MaterialExpressionDotProduct, -1160, 40)
    connect(uv, "", v, "A")
    connect(axis, "", v, "B")
    half = add(mat, unreal.MaterialExpressionConstant, -1160, 200, r=0.5)
    sub = add(mat, unreal.MaterialExpressionSubtract, -960, 100)
    connect(v, "", sub, "A")
    connect(half, "", sub, "B")
    d2 = add(mat, unreal.MaterialExpressionMultiply, -780, 100)
    connect(sub, "", d2, "A")
    connect(sub, "", d2, "B")
    four = add(mat, unreal.MaterialExpressionConstant, -780, 260, r=4.0)
    d4 = add(mat, unreal.MaterialExpressionMultiply, -600, 140)
    connect(d2, "", d4, "A")
    connect(four, "", d4, "B")
    om = add(mat, unreal.MaterialExpressionOneMinus, -440, 140)
    connect(d4, "", om, "")
    strip = add(mat, unreal.MaterialExpressionSaturate, -280, 140)
    connect(om, "", strip, "")

    # per-instance data: 0 = slip intensity, 1 = birth time (world seconds)
    inten = add(mat, unreal.MaterialExpressionPerInstanceCustomData, -1160, 380, data_index=0, const_default_value=1.0)
    birth = add(mat, unreal.MaterialExpressionPerInstanceCustomData, -1160, 540, data_index=1, const_default_value=0.0)
    # fade = saturate(1 - (Time - birth) * FadeRate)
    tm = add(mat, unreal.MaterialExpressionTime, -1160, 700)
    age = add(mat, unreal.MaterialExpressionSubtract, -960, 640)
    connect(tm, "", age, "A")
    connect(birth, "", age, "B")
    fade_rate = add(mat, unreal.MaterialExpressionScalarParameter, -960, 780, parameter_name="FadeRate", default_value=0.0625)
    fade_t = add(mat, unreal.MaterialExpressionMultiply, -760, 700)
    connect(age, "", fade_t, "A")
    connect(fade_rate, "", fade_t, "B")
    fade_om = add(mat, unreal.MaterialExpressionOneMinus, -580, 700)
    connect(fade_t, "", fade_om, "")
    fade = add(mat, unreal.MaterialExpressionSaturate, -420, 700)
    connect(fade_om, "", fade, "")

    # opacity = strip * intensity * fade * Opacity
    m1 = add(mat, unreal.MaterialExpressionMultiply, -120, 200)
    connect(strip, "", m1, "A")
    connect(inten, "", m1, "B")
    m2 = add(mat, unreal.MaterialExpressionMultiply, 60, 300)
    connect(m1, "", m2, "A")
    connect(fade, "", m2, "B")
    base_op = add(mat, unreal.MaterialExpressionScalarParameter, 60, 500, parameter_name="Opacity", default_value=0.85)
    m3 = add(mat, unreal.MaterialExpressionMultiply, 240, 340)
    connect(m2, "", m3, "A")
    connect(base_op, "", m3, "B")
    connect_prop(m3, "", unreal.MaterialProperty.MP_OPACITY)

    col = add(mat, unreal.MaterialExpressionVectorParameter, 240, 520,
              parameter_name="Color", default_value=unreal.LinearColor(0.018, 0.017, 0.015, 1.0))
    connect_prop(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_SkidMark built (strip=%s age=%s)" % (_inputs(age), _inputs(fade_t)))


def build_speed_lines(tex):
    mat = new_unlit_material("M_SpeedLines")
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    samp = add(mat, unreal.MaterialExpressionTextureSampleParameter2D, -660, 0, parameter_name="SpeedLinesTex", texture=tex)
    outs = _outputs(samp)
    r_out = "R" if "R" in outs else ("RGB" if "RGB" in outs else "")
    connect(uv, "", samp, "UVs")
    inten = add(mat, unreal.MaterialExpressionScalarParameter, -660, 260, parameter_name="Intensity", default_value=0.0)
    mul = add(mat, unreal.MaterialExpressionMultiply, -420, 100)
    connect(samp, r_out, mul, "A")
    connect(inten, "", mul, "B")
    connect_prop(mul, "", unreal.MaterialProperty.MP_OPACITY)
    col = add(mat, unreal.MaterialExpressionVectorParameter, -420, 320,
              parameter_name="Color", default_value=unreal.LinearColor(0.86, 0.93, 1.0, 1.0))
    connect_prop(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_SpeedLines built (tex outs=%s input=%s)" % (outs, _inputs(samp)))


def build_halo(tex):
    mat = new_unlit_material("M_Halo")
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -900, 0)
    samp = add(mat, unreal.MaterialExpressionTextureSampleParameter2D, -660, 0, parameter_name="HaloTex", texture=tex)
    outs = _outputs(samp)
    r_out = "R" if "R" in outs else ("RGB" if "RGB" in outs else "")
    connect(uv, "", samp, "UVs")
    inten = add(mat, unreal.MaterialExpressionScalarParameter, -660, 260, parameter_name="Intensity", default_value=0.95)
    mul = add(mat, unreal.MaterialExpressionMultiply, -420, 100)
    connect(samp, r_out, mul, "A")
    connect(inten, "", mul, "B")
    connect_prop(mul, "", unreal.MaterialProperty.MP_OPACITY)
    col = add(mat, unreal.MaterialExpressionVectorParameter, -420, 320,
              parameter_name="Color", default_value=unreal.LinearColor(1.0, 0.76, 0.20, 1.0))
    connect_prop(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_Halo built (tex outs=%s input=%s)" % (outs, _inputs(samp)))


def main():
    tex, halo_tex = import_textures()
    build_dust()
    build_skid_mark()
    build_speed_lines(tex)
    build_halo(halo_tex)
    import_audio()
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([FX_PATH], True)
    return "\n".join(log)


main()
