"""Report object/material/bounds for raw vehicle GLBs. Run: Blender -b --factory-startup -P scripts/inspect_raw.py -- <glb...>"""
import bpy, sys, os
from mathutils import Vector
argv = sys.argv[sys.argv.index("--") + 1:]
for path in argv:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(path))
    print("\n=====", os.path.basename(path))
    mn = Vector((1e9,)*3); mx = Vector((-1e9,)*3)
    tot = 0
    for o in bpy.context.scene.objects:
        if o.type != 'MESH': continue
        me = o.data
        tris = sum(len(p.vertices) - 2 for p in me.polygons)
        tot += tris
        bb = [o.matrix_world @ Vector(c) for c in o.bound_box]
        for v in bb:
            for i in range(3):
                mn[i] = min(mn[i], v[i]); mx[i] = max(mx[i], v[i])
        mats = [s.material.name if s.material else None for s in o.material_slots]
        print("  MESH %-42s tris=%-6d verts=%-6d mats=%s" % (o.name[:42], tris, len(me.vertices), mats))
    print("  TOTAL tris=%d bounds X[%.2f,%.2f] Y[%.2f,%.2f] Z[%.2f,%.2f] size=(%.2f, %.2f, %.2f)" % (tot, mn.x, mx.x, mn.y, mx.y, mn.z, mx.z, mx.x-mn.x, mx.y-mn.y, mx.z-mn.z))
    for m in bpy.data.materials:
        imgs = []
        if m.use_nodes:
            for n in m.node_tree.nodes:
                if n.type == 'TEX_IMAGE' and n.image:
                    imgs.append("%s:%dx%d" % (n.label or n.name, n.image.size[0], n.image.size[1]))
        print("  MAT %-34s %s" % (m.name, ", ".join(imgs)))
