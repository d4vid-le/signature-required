"""Render 4-view preview sheet of a GLB (Blender headless, Cycles CPU).
Usage: Blender -b --factory-startup -P scripts/render_views.py -- <in.glb> <out.png> [--views front,rear,side,top] [--samples 24]
"""
import bpy, sys, os, math
from mathutils import Vector

def look_at(obj, target):
    d = (Vector(target) - obj.location)
    obj.rotation_euler = d.to_track_quat('-Z', 'Y').to_euler()

def main():
    argv = sys.argv[sys.argv.index("--") + 1:]
    src, out = argv[0], argv[1]
    samples = 24
    if "--samples" in argv: samples = int(argv[argv.index("--samples") + 1])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(src))
    for o in list(bpy.context.scene.objects):
        if o.type == 'MESH' and (o.name.startswith('UCX_') or o.name.startswith('UBX_')):
            bpy.data.objects.remove(o, do_unlink=True)
    meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    mn = Vector((1e9,)*3); mx = Vector((-1e9,)*3)
    for o in meshes:
        for c in o.bound_box:
            w = o.matrix_world @ Vector(c)
            for i in range(3):
                mn[i] = min(mn[i], w[i]); mx[i] = max(mx[i], w[i])
    size = mx - mn; ctr = (mn + mx) / 2
    L = max(size.x, size.y, size.z)
    # ground plane
    bpy.ops.mesh.primitive_plane_add(size=L * 12, location=(ctr.x, ctr.y, mn.z))
    floor = bpy.context.object
    fm = bpy.data.materials.new("floor_render"); fm.use_nodes = True
    fm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.22, 0.23, 0.25, 1)
    fm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.85
    floor.data.materials.append(fm)
    # world + sun
    w = bpy.data.worlds.new("W"); bpy.context.scene.world = w; w.use_nodes = True
    w.node_tree.nodes["Background"].inputs["Color"].default_value = (0.62, 0.70, 0.82, 1)
    w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8
    bpy.ops.object.light_add(type='SUN', location=(0, 0, 10))
    sun = bpy.context.object; sun.data.energy = 3.2; sun.data.angle = math.radians(6)
    sun.rotation_euler = (math.radians(52), 0, math.radians(35))
    # camera
    cam_data = bpy.data.cameras.new("Cam"); cam = bpy.data.objects.new("Cam", cam_data)
    bpy.context.scene.collection.objects.link(cam); bpy.context.scene.camera = cam
    cam_data.lens = 55
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.samples = samples; sc.cycles.use_denoising = True
    sc.render.resolution_x = 640; sc.render.resolution_y = 420; sc.render.resolution_percentage = 100
    sc.view_settings.view_transform = 'AgX'
    sc.render.image_settings.file_format = 'PNG'
    views = [
        ("frontR", Vector(( 0.95,  1.25, 0.55))),
        ("frontL", Vector((-0.95,  1.25, 0.55))),
        ("rearR",  Vector(( 0.95, -1.25, 0.55))),
        ("rearL",  Vector((-0.95, -1.25, 0.55))),
    ]
    import tempfile
    tmp = tempfile.mkdtemp()
    paths = []
    for name, dirv in views:
        dist = L * 1.55
        pos = Vector((ctr.x, ctr.y, mn.z + size.z * 0.45)) + dirv.normalized() * dist
        cam.location = pos; look_at(cam, (ctr.x, ctr.y, mn.z + size.z * 0.42))
        p = os.path.join(tmp, name + ".png"); sc.render.filepath = p
        bpy.ops.render.render(write_still=True); paths.append(p)
    # compose 2x2 sheet via bpy images + numpy
    import numpy as np
    imgs = []
    for p in paths:
        im = bpy.data.images.load(p); w_, h_ = im.size
        a = np.empty(w_ * h_ * 4, dtype=np.float32); im.pixels.foreach_get(a)
        imgs.append(a.reshape(h_, w_, 4)); bpy.data.images.remove(im)
    h_, w_ = imgs[0].shape[:2]
    sheet = np.zeros((h_ * 2, w_ * 2, 4), dtype=np.float32)
    sheet[h_:, :w_] = imgs[0]; sheet[h_:, w_:] = imgs[1]; sheet[:h_, :w_] = imgs[2]; sheet[:h_, w_:] = imgs[3]
    outp = bpy.data.images.new("sheet", w_ * 2, h_ * 2)
    outp.pixels.foreach_set(sheet.ravel())
    outp.filepath_raw = os.path.abspath(out); outp.file_format = 'PNG'; outp.save()
    print("SHEET", out)

main()
