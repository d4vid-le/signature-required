"""Render one hero 3/4 view per vehicle + a 3x2 contact sheet (one image per role, no duplicates).
Run: Blender -b --factory-startup -P scripts/render_hero.py
"""
import bpy, os, sys, math, tempfile
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
PREV = os.path.join(ROOT, "previews")
os.makedirs(PREV, exist_ok=True)
ORDER = ["taxi", "police", "sedan", "van", "box_truck", "city_bus"]
TMP = tempfile.mkdtemp()


def render_one(name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(ROOT, name + ".glb"))
    for o in list(bpy.context.scene.objects):
        if o.type == 'MESH' and (o.name.startswith('UCX_') or o.name.startswith('UBX_')):
            bpy.data.objects.remove(o, do_unlink=True)
    mn = Vector((1e9,)*3); mx = Vector((-1e9,)*3)
    for o in bpy.context.scene.objects:
        if o.type != 'MESH': continue
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c)
            for i in range(3):
                mn[i] = min(mn[i], w[i]); mx[i] = max(mx[i], w[i])
    size = mx - mn; ctr = (mn + mx) / 2
    L = max(size.x, size.y, size.z)
    bpy.ops.mesh.primitive_plane_add(size=L * 14, location=(ctr.x, ctr.y, mn.z))
    fm = bpy.data.materials.new("floor"); fm.use_nodes = True
    fm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.20, 0.21, 0.24, 1)
    fm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.88
    bpy.context.object.data.materials.append(fm)
    w = bpy.data.worlds.new("W"); bpy.context.scene.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.60, 0.68, 0.82, 1)
    w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.85
    bpy.ops.object.light_add(type='SUN', location=(0, 0, 10)); sun = bpy.context.object
    sun.data.energy = 3.2; sun.data.angle = math.radians(5)
    sun.rotation_euler = (math.radians(50), 0, math.radians(35))
    cd = bpy.data.cameras.new("Cam"); cam = bpy.data.objects.new("Cam", cd)
    bpy.context.scene.collection.objects.link(cam); bpy.context.scene.camera = cam
    cd.lens = 58
    # uniform 3/4 front-left-ish view (car nose +Y); camera on the +X/+Y side
    cam.location = Vector((ctr.x + L * 0.95, ctr.y + L * 1.15, mn.z + size.z * 0.72 + L * 0.18))
    cam.rotation_euler = (Vector((ctr.x, ctr.y, mn.z + size.z * 0.45)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.samples = 32; sc.cycles.use_denoising = True
    sc.render.resolution_x = 840; sc.render.resolution_y = 560
    sc.view_settings.view_transform = 'AgX'
    sc.render.image_settings.file_format = 'PNG'
    p = os.path.join(PREV, name + ".png")
    sc.render.filepath = p
    bpy.ops.render.render(write_still=True)
    print("HERO", p)


def sheet():
    imgs = []
    for n in ORDER:
        im = bpy.data.images.load(os.path.join(PREV, n + ".png"))
        w, h = im.size
        a = np.empty(w * h * 4, dtype=np.float32); im.pixels.foreach_get(a)
        imgs.append(a.reshape(h, w, 4)[:, :, :3]); bpy.data.images.remove(im)
    h, w = imgs[0].shape[:2]
    cols, rows = 3, 2
    out = np.zeros((rows * h, cols * w, 3), dtype=np.float32)
    for i, a in enumerate(imgs):
        r, c = divmod(i, cols); rr = rows - 1 - r
        out[rr * h:(rr + 1) * h, c * w:(c + 1) * w] = a
    im = bpy.data.images.new("sheet", cols * w, rows * h)
    rgba = np.ones((rows * h, cols * w, 4), dtype=np.float32); rgba[:, :, :3] = out
    im.pixels.foreach_set(rgba.ravel())
    im.filepath_raw = os.path.join(PREV, "contact_sheet.png"); im.file_format = 'PNG'; im.save()
    print("SHEET", im.filepath_raw)


for n in ORDER:
    render_one(n)
sheet()
