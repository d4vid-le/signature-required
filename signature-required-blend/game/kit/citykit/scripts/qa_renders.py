"""Composite QA renders of the citykit against the real road kit tiles (Cycles CPU, headless).

Outputs to renders/: 01_deadend_mockup.png, 02_ramp_kit_mockup.png, 03_building_kit_mockup.png, 04_parts_sheet.png
Run: Blender -b --factory-startup -P scripts/qa_renders.py
"""
import bpy, os, sys, math, tempfile
import numpy as np
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
BLEND_ROOT = os.path.abspath(os.path.join(KIT, "..", "..", ".."))
ROADS = os.path.join(BLEND_ROOT, "game", "exports", "roads")
CK = os.path.join(BLEND_ROOT, "game", "exports", "citykit")
RENDERS = os.path.join(KIT, "renders")
os.makedirs(RENDERS, exist_ok=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.render.resolution_x = 1280
    sc.render.resolution_y = 800
    sc.view_settings.view_transform = 'AgX'
    sc.render.image_settings.file_format = 'PNG'
    w = bpy.data.worlds.new("W"); sc.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.62, 0.70, 0.82, 1)
    w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8
    bpy.ops.object.light_add(type='SUN', location=(0, 0, 30))
    sun = bpy.context.object; sun.data.energy = 3.4; sun.data.angle = math.radians(4)
    sun.rotation_euler = (math.radians(52), 0, math.radians(35))
    return sc


def imp(path, loc=(0, 0, 0), rot_z=0.0, hide_coll=True):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    roots = [o for o in new if o.parent is None]
    for o in new:
        if hide_coll and o.name.startswith(("UCX_", "UBX_")):
            o.hide_render = True
    # group under an empty and transform it
    for r in roots:
        r.location = (loc[0], loc[1], loc[2])
        r.rotation_euler = (0, 0, math.radians(rot_z))
    return new


def add_floor(size=120.0, z=0.0, color=(0.20, 0.21, 0.23)):
    bpy.ops.mesh.primitive_plane_add(size=size, location=(0, 0, z))
    o = bpy.context.object
    m = bpy.data.materials.new("floor"); m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1)
    b.inputs["Roughness"].default_value = 0.9
    o.data.materials.append(m)
    return o


def add_cam(name, loc, target, lens=28.0):
    cd = bpy.data.cameras.new(name); cd.lens = lens
    cam = bpy.data.objects.new(name, cd); bpy.context.scene.collection.objects.link(cam)
    cam.location = Vector(loc)
    cam.rotation_euler = (Vector(target) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    return cam


def render(cam, out):
    sc = bpy.context.scene
    sc.camera = cam
    sc.render.filepath = os.path.abspath(out)
    bpy.ops.render.render(write_still=True)
    print("RENDERED", out)


def deadend_mockup():
    reset(); add_floor(160, 0.0, (0.16, 0.17, 0.18))
    imp(os.path.join(ROADS, "SM_Road_Intersection_24x24.glb"), (0, 0, 0), 0)
    imp(os.path.join(ROADS, "SM_Road_Straight_12x24_B.glb"), (0, -24, 0), 0)
    imp(os.path.join(ROADS, "SM_Sidewalk_Straight_4x24.glb"), (8, -24, 0), 0)
    imp(os.path.join(ROADS, "SM_Sidewalk_Straight_4x24.glb"), (-8, -24, 0), 180)
    imp(os.path.join(ROADS, "SM_Road_DeadEndCover_12x6.glb"), (0, 0, 0), 0)
    # new: dead-end apron + full-frontage brick end-cap
    imp(os.path.join(CK, "sidewalk", "SM_Sidewalk_DeadEnd_Apron_24x1_5.glb"), (0, 12.0, 0), 0)
    imp(os.path.join(CK, "buildings", "SM_Bldg_EndCap_28x12_Brick.glb"), (0, 13.5, 0), 0)
    # dressing from the ramp/props set
    imp(os.path.join(CK, "ramps", "SM_Kit_Barricade_A.glb"), (-4.6, 12.7, 0.16), 0)
    imp(os.path.join(CK, "ramps", "SM_Kit_Barrel_Construction.glb"), (4.9, 12.6, 0.16), 0)
    imp(os.path.join(CK, "ramps", "SM_Kit_Barrel_Construction.glb"), (-5.9, 12.9, 0.16), 20)
    c1 = add_cam("cam_street", (1.6, -6.5, 1.65), (-0.4, 13.5, 4.2), lens=24)
    render(c1, os.path.join(RENDERS, "01a_deadend_street.png"))
    c2 = add_cam("cam_high", (-10.5, -6.0, 9.0), (0.0, 13.0, 3.5), lens=30)
    render(c2, os.path.join(RENDERS, "01b_deadend_high.png"))


def ramp_mockup():
    reset(); add_floor(80, -0.01, (0.2, 0.21, 0.23))
    imp(os.path.join(ROADS, "SM_Road_Straight_12x24_B.glb"), (0, 0, 0), 0)
    imp(os.path.join(ROADS, "SM_Sidewalk_Straight_4x24.glb"), (8, 0, 0), 0)
    imp(os.path.join(ROADS, "SM_Sidewalk_Straight_4x24.glb"), (-8, 0, 0), 180)
    # ramp up -> 4x4 deck (top 0.90) -> ramp rotated 180 as the down ramp
    rx = -1.6
    foot_y = -4.3
    imp(os.path.join(CK, "ramps", "SM_Kit_Ramp_Construction_3m6.glb"), (rx, foot_y, 0), 0)
    top_y = foot_y + 4.2                      # ramp high edge
    imp(os.path.join(CK, "ramps", "SM_Kit_Deck_Construction_4x4.glb"), (rx, top_y + 2.0, 0), 0)
    imp(os.path.join(CK, "ramps", "SM_Kit_Ramp_Construction_3m6.glb"), (rx, top_y + 4.0 + 4.2, 0), 180)
    # kicker + props on the parking side
    imp(os.path.join(CK, "ramps", "SM_Kit_Ramp_Kicker_2m4.glb"), (3.4, -3.0, 0), 0)
    imp(os.path.join(CK, "ramps", "SM_Kit_Barricade_A.glb"), (3.5, 6.5, 0), 180)
    imp(os.path.join(CK, "ramps", "SM_Kit_Barrel_Construction.glb"), (5.2, -5.6, 0), 0)
    imp(os.path.join(CK, "ramps", "SM_Kit_Barrel_Construction.glb"), (1.4, -5.4, 0), 35)
    imp(os.path.join(CK, "ramps", "SM_Kit_Barrel_Construction.glb"), (-3.6, 0.3, 0), 0)
    c1 = add_cam("cam_st", (5.8, -12.5, 2.4), (0.0, 0.6, 1.1), lens=30)
    render(c1, os.path.join(RENDERS, "02a_ramp_kit_street.png"))
    c2 = add_cam("cam_hi", (-7.5, -10.0, 7.5), (0.0, 0.8, 1.0), lens=32)
    render(c2, os.path.join(RENDERS, "02b_ramp_kit_high.png"))


def building_mockup():
    reset(); add_floor(160, 0.0, (0.21, 0.22, 0.24))
    # row of infill pieces + full-frontage brick endcap, fronts all at y = 0 facing -Y (south)
    for x, nm in [(-22.0, "SM_Bldg_Infill_6x12_Brick"), (-12.9, "SM_Bldg_Infill_11x12_Brick"),
                  (1.2, "SM_Bldg_Infill_16x12_Masonry"), (24.0, "SM_Bldg_EndCap_28x12_Brick"),
                  (43.0, "SM_Bldg_PartyWall_8m")]:
        imp(os.path.join(CK, "buildings", nm + ".glb"), (x, 0.0, 0), 0)
    c1 = add_cam("cam_row", (6.0, -30.0, 1.8), (4.0, 0.0, 8.5), lens=26)
    render(c1, os.path.join(RENDERS, "03a_building_row.png"))
    # tall masonry row: 16x12 infill + 24x12 endcap
    reset(); add_floor(160, 0.0, (0.21, 0.22, 0.24))
    imp(os.path.join(CK, "buildings", "SM_Bldg_Infill_16x12_Masonry.glb"), (-10.0, 0.0, 0), 0)
    imp(os.path.join(CK, "buildings", "SM_Bldg_EndCap_24x12_Masonry.glb"), (10.0, 0.0, 0), 0)
    c2 = add_cam("cam_side", (0.0, -32.0, 2.0), (0.0, 0.0, 14.0), lens=24)
    render(c2, os.path.join(RENDERS, "03b_building_row_wide.png"))


def parts_sheet():
    reset(); add_floor(120, 0.0, (0.23, 0.24, 0.26))
    # row of new assets on the ground for a clean catalogue shot
    row = [("sidewalk", "SM_Sidewalk_DeadEnd_Apron_24x1_5", -11.0, -9.0, 0),
           ("sidewalk", "SM_Sidewalk_Patch_4x2", -2.0, -9.0, 0),
           ("ramps", "SM_Kit_Ramp_Kicker_2m4", 3.0, -9.0, 0),
           ("ramps", "SM_Kit_Barrel_Construction", 6.6, -9.2, 0),
           ("ramps", "SM_Kit_Barricade_A", 8.6, -9.2, 0),
           ("ramps", "SM_Kit_Ramp_Construction_3m6", -8.0, -2.0, 0),
           ("ramps", "SM_Kit_Deck_Construction_4x4", -2.0, 0.2, 0)]
    for sub, nm, x, y, rz in row:
        imp(os.path.join(CK, sub, nm + ".glb"), (x, y, 0), rz)
    c = add_cam("cam_parts", (0.0, -21.0, 6.0), (0.0, -4.0, 0.6), lens=34)
    render(c, os.path.join(RENDERS, "04_parts_sheet.png"))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    fns = dict(deadend=deadend_mockup, ramp=ramp_mockup, building=building_mockup, parts=parts_sheet)
    for k in (argv or list(fns)):
        fns[k]()


main()
