#!/usr/bin/env python3
"""Create/refresh the bike FX assets in the UE project (run inside the editor's Python, e.g. via
MCP execute_python or the Python console):

  /Game/SignatureRequired/Bike/FX/T_SpeedLines    radial speed-line mask (generated PNG)
  /Game/SignatureRequired/Bike/FX/T_Halo          legacy halo mask (the live M_Halo is procedural)
  /Game/SignatureRequired/Bike/FX/M_Halo          additive halo card: breathing glow, orbit tracers, 3-arc primed motif
  /Game/SignatureRequired/Bike/FX/M_HaloCore      unlit thin-hoop material: metallic body + orbit tracers (SM_HaloHoop)
  /Game/SignatureRequired/Bike/FX/M_HaloBurst     additive hit wavefront (triple ring + spokes + flash)
  /Game/SignatureRequired/Bike/FX/SM_HaloHoop/StaticMeshes/SM_HaloHoop  thin torus hoop imported from fx_src/SM_HaloHoop.glb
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
  /Game/SignatureRequired/Bike/FX/Audio/SW_CanClank    one-shot aluminium can strike
  /Game/SignatureRequired/Bike/FX/Audio/SW_TireThump   one-shot curb / pothole / landing thump
  /Game/SignatureRequired/Bike/FX/Audio/SW_ImpactThud  one-shot hard body impact
  /Game/SignatureRequired/Bike/FX/Audio/SW_HaloChime   one-shot halo reward chime
  /Game/SignatureRequired/Bike/FX/Audio/SW_Siren       looping police cruiser two-tone wail

Music lives in /Game/SignatureRequired/Audio/Music (see import_audio_assets.py).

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


def new_unlit_material(name, blend=unreal.BlendMode.BLEND_TRANSLUCENT):
    mat = fresh_asset(name, FX_PATH, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    return mat


def scalar_param(mat, name, default, x, y):
    return add(mat, unreal.MaterialExpressionScalarParameter, x, y, parameter_name=name, default_value=default)


def vector_param(mat, name, default, x, y):
    return add(mat, unreal.MaterialExpressionVectorParameter, x, y, parameter_name=name, default_value=default)


def custom_expression(mat, desc, code, output_type, input_names, x=-180, y=0):
    node = add(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("description", desc)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", output_type)
    inputs = []
    for name in input_names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", name)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    return node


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
        ("SW_CanClank", False),
        ("SW_TireThump", False),
        ("SW_ImpactThud", False),
        ("SW_HaloChime", False),
        ("SW_Siren", True),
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


HALO_GOLD = unreal.LinearColor(1.0, 0.40, 0.025, 1.0)
HALO_HOT = unreal.LinearColor(1.0, 0.78, 0.32, 1.0)

HALO_CARD_HLSL = """
float2 p = UV - 0.5;
float r = length(p) * 2.0;
float ang = atan2(p.y, p.x);
// The halo card is 1.25x the old quad; the hoop sits at 0.92 / 1.25 = 0.736.
float d = abs(r - 0.736);

// Soft two-layer glow; the torus core sits on top and supplies the crisp line.
float breathe = 0.88 + 0.12 * sin(Time * 2.2 + r * 17.0 + Phase * 6.2831853);
float halo = exp(-pow(d / 0.040, 2.0)) * 0.22;
float tight = exp(-pow(d / 0.013, 2.0)) * 0.18;
float glow = (halo + tight) * breathe;

// Two comets chase around the rim; Phase is advanced by the pawn on nearby rings.
float tracerA = pow(saturate(0.5 + 0.5 * cos(ang - Phase * 6.2831853)), 22.0);
float tracerB = pow(saturate(0.5 + 0.5 * cos(ang - Phase * 6.2831853 + 2.1)), 34.0);

// Primed link motif: three arcs. Two are solid; the third opens into a dim gap that closes as
// Gap -> 0, giving the rider a visible "one more ring" target.
float spin = ang / 6.2831853 + 0.0833 + Phase;
float ringPos = frac(spin) * 3.0;
float sector = frac(ringPos);
float sectorId = floor(ringPos);
float seg = abs(sector - 0.5) * 2.0;
float isThird = step(1.5, sectorId);
float gap = saturate(Gap);
float width = lerp(0.94, lerp(0.96, 0.80, gap), isThird);
float arcShape = 1.0 - smoothstep(width - 0.03, width, seg);
float arcR = exp(-pow((r - 0.875) / 0.0075, 2.0));
float thirdLit = lerp(0.32 + 0.34 * Pulse, 1.0, 1.0 - gap);
float arcLevel = lerp(1.0, thirdLit, isThird);
float arcPulse = 0.82 + 0.18 * Pulse;
float arcVis = Primed * (0.72 + 0.28 * Wake);

float hotMix = saturate(Primed * (1.0 - gap) * 0.9 + Commit);
float3 baseCol = lerp(Color, HotColor, saturate(hotMix * 0.6 + 0.20 * tracerA + 0.35 * Commit));
float3 col = baseCol * glow * (0.85 + 0.50 * Wake + 0.45 * Commit) * Intensity;
col += HotColor * tight * (tracerA + 0.55 * tracerB) * (0.9 + 0.6 * Wake + 0.5 * Commit) * Intensity * 1.3;
col += HotColor * (0.18 * Commit) * exp(-pow(d / 0.08, 2.0));
col *= 1.0 - smoothstep(0.88, 0.95, r);
// The arcs sit on their own outer ring, clearly separated from the hoop: the "one more" motif.
float3 arcs = lerp(Color, HotColor, 0.25 + 0.35 * Pulse) * arcShape * arcR * arcLevel * arcPulse * arcVis * (2.0 + 0.8 * Wake + 0.6 * Commit) * Intensity;
arcs *= 1.0 - smoothstep(0.95, 0.99, r);
return col + arcs;
"""

HALO_CORE_HLSL = """
// UV.x = around the hoop, UV.y = around the tube. Fake a polished gold tube: a bright crown,
// a dark underside and two comet tracers racing around the rim.
float th = UV.y * 6.2831853;
float light = 0.5 + 0.5 * cos(th);
float metal = 0.035 + 0.80 * pow(saturate(light), 2.3) + 0.17 * pow(saturate(light), 7.0);
float tracerA = pow(saturate(0.5 + 0.5 * cos((UV.x - Phase) * 6.2831853)), 26.0);
float tracerB = pow(saturate(0.5 + 0.5 * cos((UV.x - Phase + 0.37) * 6.2831853)), 44.0);
float shimmer = 0.90 + 0.10 * sin((UV.x * 2.0 - Phase * 2.0) * 6.2831853 + 0.9);
float pulseBoost = 0.5 + 0.5 * Pulse;
float energy = 0.72 + 0.18 * Wake + 0.22 * Primed * (0.55 + 0.45 * pulseBoost) + 0.45 * Commit;
float3 body = lerp(Color, HotColor, saturate(0.02 + 0.16 * pow(saturate(light), 3.0) + 0.22 * Commit + 0.07 * Primed * pulseBoost));
float3 col = body * metal * energy * shimmer;
col += lerp(Color, HotColor, 0.80) * (tracerA * 0.95 + tracerB * 0.50) * (0.65 + 0.55 * Wake + 0.35 * Primed + 0.6 * Commit);
return col * Intensity;
"""

HALO_BURST_HLSL = """
// Expanding gate breakup: three thin wavefronts, radial glints and a short hot flash.
float2 p = UV - 0.5;
float r = length(p) * 2.0;
float ang = atan2(p.y, p.x);
float t = saturate(Progress);
float radius = lerp(0.14, 0.92, 1.0 - pow(1.0 - t, 2.2));
float fade = pow(1.0 - t, 1.7);
float w = 0.012 + 0.010 * t;
float rings = exp(-pow((r - radius) / w, 2.0))
            + 0.45 * exp(-pow((r - radius * 0.85) / w, 2.0))
            + 0.26 * exp(-pow((r - radius * 0.70) / w, 2.0));
float spokes = pow(saturate(cos(ang * 8.0 + 0.35)), 24.0) * exp(-pow((r - radius) / (0.07 + 0.07 * t), 2.0)) * 0.22;
float core = exp(-pow(r / (0.24 + 0.24 * t), 2.0)) * pow(1.0 - t, 5.0) * 0.40;
float3 c = lerp(HotColor, Color, smoothstep(0.05, 0.45, t));
float atten = 1.0 - smoothstep(0.94, 0.99, r);
return c * (rings * 0.50 + spokes + core) * fade * Strength * atten;
"""


def build_halo(tex):
    mat = new_unlit_material("M_Halo", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -1300, -40)
    tm = add(mat, unreal.MaterialExpressionTime, -1300, 90)
    col = vector_param(mat, "Color", HALO_GOLD, -1300, 200)
    hot = vector_param(mat, "HotColor", HALO_HOT, -1300, 360)
    inten = scalar_param(mat, "Intensity", 1.0, -1300, 520)
    wake = scalar_param(mat, "Wake", 0.0, -1300, 610)
    primed = scalar_param(mat, "Primed", 0.0, -1300, 700)
    gap = scalar_param(mat, "Gap", 1.0, -1300, 790)
    phase = scalar_param(mat, "Phase", 0.0, -1300, 880)
    pulse = scalar_param(mat, "Pulse", 0.5, -1300, 970)
    commit = scalar_param(mat, "Commit", 0.0, -1300, 1060)
    node = custom_expression(mat, "HaloCard", HALO_CARD_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                             ["UV", "Time", "Color", "HotColor", "Intensity", "Wake", "Primed", "Gap", "Phase", "Pulse", "Commit"])
    connect(uv, "", node, "UV")
    connect(tm, "", node, "Time")
    connect(col, "", node, "Color")
    connect(hot, "", node, "HotColor")
    connect(inten, "", node, "Intensity")
    connect(wake, "", node, "Wake")
    connect(primed, "", node, "Primed")
    connect(gap, "", node, "Gap")
    connect(phase, "", node, "Phase")
    connect(pulse, "", node, "Pulse")
    connect(commit, "", node, "Commit")
    connect_prop(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_Halo built (procedural additive card, 3-arc primed)")


def build_halo_core():
    mat = new_unlit_material("M_HaloCore", unreal.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -1300, -40)
    col = vector_param(mat, "Color", HALO_GOLD, -1300, 180)
    hot = vector_param(mat, "HotColor", HALO_HOT, -1300, 340)
    inten = scalar_param(mat, "Intensity", 1.15, -1300, 500)
    wake = scalar_param(mat, "Wake", 0.0, -1300, 590)
    primed = scalar_param(mat, "Primed", 0.0, -1300, 680)
    phase = scalar_param(mat, "Phase", 0.0, -1300, 770)
    pulse = scalar_param(mat, "Pulse", 0.5, -1300, 860)
    commit = scalar_param(mat, "Commit", 0.0, -1300, 950)
    node = custom_expression(mat, "HaloHoopCore", HALO_CORE_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                             ["UV", "Color", "HotColor", "Intensity", "Wake", "Primed", "Phase", "Pulse", "Commit"])
    connect(uv, "", node, "UV")
    connect(col, "", node, "Color")
    connect(hot, "", node, "HotColor")
    connect(inten, "", node, "Intensity")
    connect(wake, "", node, "Wake")
    connect(primed, "", node, "Primed")
    connect(phase, "", node, "Phase")
    connect(pulse, "", node, "Pulse")
    connect(commit, "", node, "Commit")
    connect_prop(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_HaloCore built (thin hoop, unlit gold + tracers)")


def build_halo_burst():
    mat = new_unlit_material("M_HaloBurst", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("used_with_instanced_static_meshes", False)
    uv = add(mat, unreal.MaterialExpressionTextureCoordinate, -1300, -40)
    col = vector_param(mat, "Color", HALO_GOLD, -1300, 180)
    hot = vector_param(mat, "HotColor", HALO_HOT, -1300, 340)
    prog = scalar_param(mat, "Progress", 0.0, -1300, 500)
    strength = scalar_param(mat, "Strength", 1.0, -1300, 590)
    node = custom_expression(mat, "HaloBurst", HALO_BURST_HLSL, unreal.CustomMaterialOutputType.CMOT_FLOAT3,
                             ["UV", "Color", "HotColor", "Progress", "Strength"])
    connect(uv, "", node, "UV")
    connect(col, "", node, "Color")
    connect(hot, "", node, "HotColor")
    connect(prog, "", node, "Progress")
    connect(strength, "", node, "Strength")
    connect_prop(node, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.recompile_material(mat)
    save_package(mat)
    log.append("M_HaloBurst built (triple wavefront hit)")


def import_halo_hoop():
    """Import the generated thin torus. Interchange lands a glTF file in a folder named after it."""
    src = os.path.join(FX_SRC, "SM_HaloHoop.glb")
    if not os.path.exists(src):
        raise RuntimeError("missing source " + src)
    # Interchange names the subfolder after the source file; SM_HaloHoop.glb therefore lands here.
    dest_path = FX_PATH + "/SM_HaloHoop/StaticMeshes"
    full = dest_path + "/SM_HaloHoop"
    if eal.does_asset_exist(full):
        asset = unreal.load_asset(full)
        if asset is not None:
            log.append("mesh SM_HaloHoop -> %s (existing)" % asset.get_path_name())
            return asset
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = FX_PATH
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
    asset = None
    if paths:
        asset = unreal.load_asset(paths[0].split(".")[0])
    if asset is None:
        asset = unreal.load_asset(full)
    if asset is None:
        raise RuntimeError("halo hoop import produced no asset (%s)" % paths)
    log.append("mesh SM_HaloHoop -> %s (%s)" % (asset.get_path_name(), asset.get_class().get_name()))
    return asset


def main():
    tex, halo_tex = import_textures()
    import_halo_hoop()
    build_dust()
    build_skid_mark()
    build_speed_lines(tex)
    build_halo(halo_tex)
    build_halo_core()
    build_halo_burst()
    import_audio()
    unreal.AssetRegistryHelpers.get_asset_registry().scan_paths_synchronous([FX_PATH], True)
    return "\n".join(log)


main()
