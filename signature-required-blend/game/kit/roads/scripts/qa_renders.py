"""Render QA views by re-importing the exported GLBs into a throwaway scene.

    Blender --background --factory-startup --python scripts/qa_renders.py -- [--only view1,view2] [--samples 32]
"""
from __future__ import annotations

import math
import os
import sys
import time

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
PROJECT = os.path.dirname(os.path.dirname(os.path.dirname(KIT)))
if KIT not in sys.path:
    sys.path.insert(0, KIT)
import params  # noqa: E402

EXPORT_DIR = os.path.join(PROJECT, "game", "exports", "roads")
RENDER_DIR = os.path.join(KIT, "renders")
LIB_IMPORT_COLL = None
LIB = {}
PLACED = []


def log(*a):
    print("[renders]", *a, flush=True)


def reset_scene(samples=32, res=(1280, 800)):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.render.engine = 'CYCLES'
    scene.cycles.device = 'CPU'
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 4
    scene.cycles.diffuse_bounces = 2
    scene.cycles.glossy_bounces = 2
    scene.cycles.transmission_bounces = 0
    scene.cycles.use_adaptive_sampling = True
    scene.cycles.adaptive_threshold = 0.02
    scene.render.resolution_x, scene.render.resolution_y = res
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = 'PNG'
    scene.render.image_settings.color_mode = 'RGB'
    scene.render.film_transparent = False
    try:
        scene.view_settings.view_transform = 'AgX'
        scene.view_settings.look = 'AgX - Medium High Contrast'
    except Exception:
        pass
    scene.view_settings.exposure = 0.15

    # World: cheap cool sky fill
    world = bpy.data.worlds.new("QA_World")
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.42, 0.52, 0.68, 1.0)
    bg.inputs["Strength"].default_value = 0.55
    scene.world = world

    # Sun
    sun_data = bpy.data.lights.new("QA_Sun", 'SUN')
    sun_data.energy = 3.6
    sun_data.angle = math.radians(4.0)
    sun_data.color = (1.0, 0.95, 0.86)
    sun = bpy.data.objects.new("QA_Sun", sun_data)
    scene.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(48), math.radians(6), math.radians(32))
    scene["qa_sun"] = sun.name

    # Secondary soft fill from the opposite side (no baked lighting in QA preview)
    fill_data = bpy.data.lights.new("QA_Fill", 'SUN')
    fill_data.energy = 0.55
    fill_data.angle = math.radians(35.0)
    fill_data.color = (0.72, 0.82, 1.0)
    fill = bpy.data.objects.new("QA_Fill", fill_data)
    scene.collection.objects.link(fill)
    fill.rotation_euler = (math.radians(62), 0.0, math.radians(215))
    return scene


def set_sun(scene, rot_deg, energy=3.6):
    sun = bpy.data.objects.get("QA_Sun")
    if sun:
        sun.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        sun.data.energy = energy


def import_library():
    global LIB_IMPORT_COLL
    LIB_IMPORT_COLL = bpy.data.collections.new("QA_LIB")
    bpy.context.scene.collection.children.link(LIB_IMPORT_COLL)
    col = bpy.context.view_layer.layer_collection.children.get("QA_LIB")
    if col:
        col.exclude = True
    return


def load_tile(name):
    if name in LIB:
        return LIB[name]
    path = os.path.join(EXPORT_DIR, f"{name}.glb")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    vis = None
    for o in new:
        if o.type == 'MESH' and o.name.startswith(name):
            vis = o
            break
    if vis is None:
        raise RuntimeError(f"no visual mesh found in {path}")
    # keep imported original out of render; instances copy this object and share its mesh
    for o in new:
        o.hide_render = True
        o.hide_viewport = True
    LIB[name] = vis
    return vis


def clear_placed():
    global PLACED
    for o in PLACED:
        if o and o.name in bpy.data.objects:
            bpy.data.objects.remove(o, do_unlink=True)
    PLACED = []


def place(name, loc=(0.0, 0.0, 0.0), rz_deg=0.0):
    src = load_tile(name)
    ob = src.copy()
    bpy.context.scene.collection.objects.link(ob)
    ob.hide_render = False
    ob.hide_viewport = False
    ob.location = (loc[0], loc[1], loc[2])
    ob.rotation_euler = (0.0, 0.0, math.radians(rz_deg))
    PLACED.append(ob)
    return ob


def add_camera(name, loc, target, lens=24.0, ortho_scale=None):
    cam_data = bpy.data.cameras.new(name)
    cam_data.lens = lens
    cam_data.sensor_width = 36.0
    cam_data.clip_start = 0.05
    cam_data.clip_end = 500.0
    cam = bpy.data.objects.new(name, cam_data)
    bpy.context.scene.collection.objects.link(cam)
    PLACED.append(cam)
    if ortho_scale is not None:
        cam_data.type = 'ORTHO'
        cam_data.ortho_scale = ortho_scale
        cam.location = (loc[0], loc[1], loc[2])
        cam.rotation_euler = (0.0, 0.0, 0.0)
    else:
        cam.location = (loc[0], loc[1], loc[2])
        direction = Vector(target) - Vector(loc)
        cam.rotation_euler = direction.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.scene.camera = cam
    return cam


def render_to(scene, filename, res=None):
    if res:
        scene.render.resolution_x, scene.render.resolution_y = res
    path = os.path.join(RENDER_DIR, filename)
    scene.render.filepath = path
    t = time.time()
    bpy.ops.render.render(write_still=True)
    log(f"wrote {filename} ({scene.render.resolution_x}x{scene.render.resolution_y}) in {time.time() - t:.1f}s")


def render_straight_eye(scene):
    clear_placed()
    place("SM_Road_Straight_12x24_A")
    set_sun(scene, (52, 4, 28), 3.8)
    add_camera("cam_straight_eye", (-4.35, 6.2, 1.5), (-1.2, -4.0, 0.10), lens=20.0)
    render_to(scene, "01_straight_level_1p5m.png", (1400, 850))


def render_straight_top(scene):
    clear_placed()
    place("SM_Road_Straight_12x24_A")
    set_sun(scene, (42, 0, 22), 3.6)
    add_camera("cam_straight_top", (0, 0, 40), (0, 0, 0), ortho_scale=26.5)
    render_to(scene, "02_straight_topdown.png", (760, 1320))


def render_assembly_top(scene):
    clear_placed()
    place("SM_Road_Intersection_24x24", (0, 0, 0), 0)
    place("SM_Road_Straight_12x24_A", (0, 24, 0), 0)
    place("SM_Road_Straight_12x24_B", (0, -24, 0), 0)
    place("SM_Road_Crosswalk_12x24", (-24, 0, 0), 270)
    set_sun(scene, (42, 0, 25), 3.6)
    add_camera("cam_assembly_top", (-12, 0, 50), (-12, 0, 0), ortho_scale=77.0)
    render_to(scene, "03_assembly_4tiles_topdown.png", (1040, 1320))


def place_full_block(with_props=True):
    """Complete 4-way block: 5 road tiles + 8 sidewalk tiles + props for chase view."""
    place("SM_Road_Intersection_24x24", (0, 0, 0), 0)
    place("SM_Road_Straight_12x24_A", (0, 24, 0), 0)
    place("SM_Road_Straight_12x24_B", (0, -24, 0), 0)
    place("SM_Road_Crosswalk_12x24", (-24, 0, 0), 270)
    place("SM_Road_Straight_12x24_B", (24, 0, 0), 270)
    # N-S arm sidewalks
    place("SM_Sidewalk_Straight_4x24", (8, 24, 0), 0)
    place("SM_Sidewalk_Straight_4x24", (-8, 24, 0), 180)
    place("SM_Sidewalk_Straight_4x24", (8, -24, 0), 0)
    place("SM_Sidewalk_Straight_4x24", (-8, -24, 0), 180)
    # E-W arm sidewalks (curb toward the road)
    place("SM_Sidewalk_Straight_4x24", (24, 8, 0), 90)
    place("SM_Sidewalk_Straight_4x24", (24, -8, 0), 270)
    place("SM_Sidewalk_Straight_4x24", (-24, 8, 0), 90)
    place("SM_Sidewalk_Straight_4x24", (-24, -8, 0), 270)
    if with_props:
        place("SM_Manhole_Cover_A", (-1.4, 29.0, 0), 0)
        place("SM_Manhole_Cover_B", (1.8, 33.0, 0), 0)
        place("SM_StormDrain_A", (5.75, 27.5, 0), 0)
        place("SM_Pothole_C_Decal", (1.6, 20.5, 0), 0)
        place("SM_Pothole_A", (-1.5, -20.5, 0), 0)
        place("SM_Pothole_B", (24.0 - 4.9, -2.0, 0), 0)
        place("SM_Manhole_Cover_B", (-4.9, 24.0 - 5.0, 0), 0)


def render_chase(scene):
    clear_placed()
    place_full_block(with_props=True)
    set_sun(scene, (54, 4, 24), 3.8)
    add_camera("cam_chase", (-2.2, 30.8, 1.5), (-0.4, 8.5, -0.15), lens=23.0)
    render_to(scene, "04_block_chase_1p5m.png", (1440, 820))


def render_pothole_closeup(scene):
    clear_placed()
    place("SM_Road_Straight_12x24_A")
    place("SM_Pothole_C", (1.5, 2.1, 0), 0)
    place("SM_Pothole_A_Decal", (1.3, -2.2, 0), 0)
    set_sun(scene, (58, 0, -38), 4.2)
    add_camera("cam_pothole", (-0.15, 5.0, 1.15), (1.45, 1.25, 0.0), lens=33.0)
    render_to(scene, "05_pothole_closeup.png", (1360, 850))


def render_props_top(scene):
    clear_placed()
    # QA-only backdrop plane
    bpy.ops.mesh.primitive_plane_add(size=1, location=(0, 0, -0.012))
    plane = bpy.context.object
    plane.name = "QA_Backdrop"
    plane.scale = (17.0, 9.5, 1.0)
    mat = bpy.data.materials.new("QA_BackdropMat")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    bsdf.inputs["Base Color"].default_value = (0.08, 0.085, 0.09, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.9
    plane.data.materials.append(mat)
    PLACED.append(plane)
    # row 1
    place("SM_Manhole_Cover_A", (-5.0, 2.4, 0), 0)
    place("SM_Manhole_Cover_B", (-3.2, 2.4, 0), 0)
    place("SM_StormDrain_A", (-1.2, 2.4, 0), 0)
    place("SM_Pothole_A", (1.4, 2.4, 0), 0)
    place("SM_Pothole_B", (4.4, 2.4, 0), 0)
    # row 2
    place("SM_Pothole_C", (-5.2, -2.3, 0), 0)
    place("SM_Pothole_A_Decal", (-2.4, -2.3, 0), 0)
    place("SM_Pothole_B_Decal", (0.4, -2.3, 0), 0)
    place("SM_Pothole_C_Decal", (3.2, -2.3, 0), 0)
    place("SM_Manhole_Cover_A", (5.6, 2.4, 0), 0) if False else None
    set_sun(scene, (64, 0, -52), 4.2)
    add_camera("cam_props", (0, 0, 30), (0, 0, 0), ortho_scale=17.0)
    render_to(scene, "06_props_topdown.png", (1600, 900))


def render_corner_top(scene):
    """QA: standalone sidewalk corner tile (curb return, ramp, tactile strip) top-down."""
    clear_placed()
    bpy.ops.mesh.primitive_plane_add(size=1, location=(0, 0, -0.012))
    plane = bpy.context.object
    plane.name = "QA_Backdrop"
    plane.scale = (6.0, 6.0, 1.0)
    mat = bpy.data.materials.new("QA_BackdropMat2")
    mat.use_nodes = True
    bsdf = next(n for n in mat.node_tree.nodes if n.type == 'BSDF_PRINCIPLED')
    bsdf.inputs["Base Color"].default_value = (0.05, 0.05, 0.055, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.9
    plane.data.materials.append(mat)
    PLACED.append(plane)
    place("SM_Sidewalk_Corner_4x4", (0.0, 0.0, 0.0), 0)
    set_sun(scene, (52, 0, -40), 4.2)
    add_camera("cam_corner", (0.0, 0.0, 20), (0, 0, 0), ortho_scale=5.4)
    render_to(scene, "08_sidewalk_corner_topdown.png", (1000, 1000))


def render_t_top(scene):
    clear_placed()
    place("SM_Road_TIntersection_24x24", (0, 0, 0), 0)
    set_sun(scene, (42, 0, 25), 3.6)
    add_camera("cam_t_top", (0, 1, 40), (0, 1, 0), ortho_scale=27.0)
    render_to(scene, "07_tintersection_topdown.png", (1000, 1000))


VIEWS = {
    "straight_eye": render_straight_eye,
    "straight_top": render_straight_top,
    "assembly_top": render_assembly_top,
    "chase": render_chase,
    "pothole": render_pothole_closeup,
    "props": render_props_top,
    "t_top": render_t_top,
    "corner_top": render_corner_top,
}


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only = None
    samples = 32
    if "--only" in argv:
        only = argv[argv.index("--only") + 1].split(",")
    if "--samples" in argv:
        samples = int(argv[argv.index("--samples") + 1])
    os.makedirs(RENDER_DIR, exist_ok=True)
    scene = reset_scene(samples=samples)
    import_library()
    for name, fn in VIEWS.items():
        if only and name not in only:
            continue
        log("rendering", name)
        fn(scene)
    log("done")


if __name__ == "__main__":
    main()
