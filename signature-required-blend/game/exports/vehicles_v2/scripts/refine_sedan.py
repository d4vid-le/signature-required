"""Refine the red civilian sedan (Crown Victoria) from the archived raw Sketchfab GLB.

The generic `process_vehicle.py` pipeline joined every raw part (lights, glass, tyres,
rims, trim, underbody) and collapsed the lot from ~39.7k to 4.8k tris. That budget was
spent on thin trim and tubing rather than the body, and the old export relied on
vertex-colour palette materials that the Web material optimiser flattened to one
roughness. The result was a wavy, half-melted red car with muddy lamps and matte glass.

This pass keeps the good raw geometry and processes by part:
  - welds each part before decimating (keeps seams closed),
  - gives the body 5.2k tris and keeps full glass/lamps (front + rear screens restored),
  - drops only invisible underbody rails,
  - uses real named PBR materials (candy red paint, alloy rims, chrome, rubber, dark glass)
    plus the raw baked headlight/grille/taillight atlas for details.

Usage (from game/exports/vehicles_v2):
  Blender -b --factory-startup -P scripts/refine_sedan.py [-- <raw.glb>]

The raw GLB is archived (git-ignored) at
  ../../_archive/vehicles_v2_source_20261225/sedan_raw.glb
or restore it to source/sedan_raw.glb.
"""
import bpy
import bmesh
import json
import math
import os
import sys
from mathutils import Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, "sedan.glb")

# Raw node groups, target triangle budgets and final part roles. Raw nodes are in
# centimetre-like original orientation; process() rotates front to +Y at the end.
#   Object_2  windscreen + rear glass          (glass)
#   Object_3  headlight / taillight / grille lenses (baked atlas)
#   Object_4  rear trim/plate piece            (baked atlas)
#   Object_5  outer body shell                 (red paint)
#   Object_6  four tyres                       (rubber)
#   Object_7  four alloy rims                  (alloy)
#   Object_8  rubber seals, mirror shells, chassis tray / wheel wells (dark trim)
#   Object_9  side glass + window surrounds    (glass)
#   Object_10 chrome bumper strips, grille bars, handles, badge (bright trim)
#   Object_11/12 hidden underbody rails        (dropped)
PARTS = {
    "Object_2": ("glass", 520),
    "Object_3": ("details", 1600),
    "Object_4": ("details", 250),
    "Object_5": ("paint", 5200),
    "Object_6": ("trim", 760),
    "Object_7": ("rim", 1300),
    "Object_8": ("trim", 1350),
    "Object_9": ("glass", 760),
    "Object_10": ("chrome", 1050),
    "Object_11": None,
    "Object_12": None,
}
DROP = [k for k, v in PARTS.items() if v is None]

# Linear RGB + roughness + metallic (matches the UE materials built in
# tools/ue/import_citykit_and_vehicles.py for SHARED_VEH).
MATERIALS = {
    "Veh_Sedan_Paint": dict(color=(0.40, 0.014, 0.011), rough=0.24, metal=0.55, tex=False),
    "Veh_Sedan_Details": dict(color=(1.0, 1.0, 1.0), rough=0.36, metal=0.15, tex=True),
    "Veh_Glass": dict(color=(0.045, 0.060, 0.075), rough=0.14, metal=0.25, tex=False),
    "Veh_Sedan_Rim": dict(color=(0.55, 0.57, 0.60), rough=0.26, metal=0.80, tex=False),
    "Veh_Sedan_Chrome": dict(color=(0.72, 0.74, 0.78), rough=0.16, metal=0.92, tex=False),
    "Veh_Sedan_Trim": dict(color=(0.018, 0.020, 0.024), rough=0.78, metal=0.0, tex=False),
}
ROLE_MAT = {
    "paint": "Veh_Sedan_Paint",
    "details": "Veh_Sedan_Details",
    "glass": "Veh_Glass",
    "rim": "Veh_Sedan_Rim",
    "chrome": "Veh_Sedan_Chrome",
    "trim": "Veh_Sedan_Trim",
}


def tri_count(mesh):
    return sum(len(p.vertices) - 2 for p in mesh.polygons)


def raw_path(argv):
    if argv:
        return os.path.abspath(argv[0])
    candidates = [
        os.path.join(ROOT, "source", "sedan_raw.glb"),
        os.path.join(ROOT, "..", "..", "..", "_archive", "vehicles_v2_source_20261225", "sedan_raw.glb"),
    ]
    for c in candidates:
        if os.path.exists(c):
            return os.path.abspath(c)
    raise SystemExit("sedan_raw.glb not found; restore it to source/sedan_raw.glb or pass its path")


def make_material(name, spec, atlas):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = next(n for n in nt.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*spec["color"], 1.0)
    bsdf.inputs["Roughness"].default_value = spec["rough"]
    bsdf.inputs["Metallic"].default_value = spec["metal"]
    if spec["tex"]:
        # Use the packed atlas image directly so the glTF exporter embeds it.
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = atlas
        nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    m.use_backface_culling = False
    return m


def clean_mesh(mesh, weld_dist):
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=weld_dist)
    bmesh.ops.dissolve_degenerate(bm, dist=1e-5, edges=bm.edges)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def process(argv):
    raw = raw_path(argv)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=raw)

    atlas = bpy.data.images.get("Material.050_baseColor")
    if atlas is None:
        atlas = next((im for im in bpy.data.images if im.size[0] > 0), None)
    if atlas is None:
        raise SystemExit("headlight/grille atlas image not found in raw GLB")
    print("REFINE_SEDAN raw=%s atlas=%s %s" % (raw, atlas.name, tuple(atlas.size)))

    mats = {name: make_material(name, spec, atlas if spec["tex"] else None) for name, spec in MATERIALS.items()}

    meshes = {o.name: o for o in bpy.context.scene.objects if o.type == "MESH"}
    raw_parts = len(meshes)
    raw_tris = sum(tri_count(o.data) for o in meshes.values())

    # Unparent + bake transforms, drop non-mesh helpers.
    for o in meshes.values():
        if o.parent is not None:
            mw = o.matrix_world.copy()
            o.parent = None
            o.matrix_world = mw
    for o in list(bpy.context.scene.objects):
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)

    kept = []
    part_stats = {}
    for name in sorted(meshes.keys()):
        obj = meshes[name]
        rule = PARTS.get(name)
        if rule is None:
            print("REFINE_SEDAN drop %s (%d tris)" % (name, tri_count(obj.data)))
            bpy.data.objects.remove(obj, do_unlink=True)
            continue
        role, target = rule
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        me = obj.data
        before = tri_count(me)

        # Weld tiny seams first so collapse decimation cannot tear cracks between islands.
        clean_mesh(me, 0.0004 if role == "paint" else 0.0002)
        if tri_count(me) > target:
            mod = obj.modifiers.new("SedanDecimate", "DECIMATE")
            mod.decimate_type = "COLLAPSE"
            mod.ratio = target / float(max(1, tri_count(me)))
            mod.use_collapse_triangulate = True
            bpy.ops.object.modifier_apply(modifier=mod.name)
            me = obj.data
            clean_mesh(me, 0.0002)

        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(me)
        bm.free()
        for p in me.polygons:
            p.use_smooth = True
        me.materials.clear()
        me.materials.append(mats[ROLE_MAT[role]])
        for p in me.polygons:
            p.material_index = 0
        part_stats[name] = [role, before, tri_count(me)]
        print("REFINE_SEDAN part %-10s %-7s %5d -> %4d" % (name, role, before, tri_count(me)))
        kept.append(obj)

    # Join into the single mesh the UE import expects.
    bpy.ops.object.select_all(action="DESELECT")
    for o in kept:
        o.select_set(True)
    bpy.context.view_layer.objects.active = kept[0]
    bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = "SM_Vehicle_Sedan"
    me = obj.data
    me.name = "SM_Vehicle_Sedan"

    # Front +Y, origin bottom-centre, same convention as process_vehicle.py.
    me.transform(Matrix.Rotation(math.radians(180.0), 4, "Z"))
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    try:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(38.0))
    except Exception as exc:
        print("REFINE_SEDAN smooth-by-angle skipped: %r" % (exc,))

    def bounds():
        xs = [v.co.x for v in me.vertices]
        ys = [v.co.y for v in me.vertices]
        zs = [v.co.z for v in me.vertices]
        return min(xs), max(xs), min(ys), max(ys), min(zs), max(zs)

    x0, x1, y0, y1, z0, z1 = bounds()
    me.transform(Matrix.Translation((-(x0 + x1) * 0.5, -(y0 + y1) * 0.5, -z0)))
    me.update()
    x0, x1, y0, y1, z0, z1 = bounds()
    size = (x1 - x0, y1 - y0, z1 - z0)

    # Simple convex collision box (inset 6 cm sides / 11 cm ends), named for UE collision import.
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = (v.co.x + 0.5) * (size[0] - 0.12) + x0 + 0.06
        v.co.y = (v.co.y + 0.5) * (size[1] - 0.12) + y0 + 0.06
        v.co.z = v.co.z * (size[2] - 0.22) + 0.11 + (size[2] - 0.22) * 0.5
    cme = bpy.data.meshes.new("UCX_SM_Vehicle_Sedan_01")
    bm.to_mesh(cme)
    bm.free()
    cobj = bpy.data.objects.new("UCX_SM_Vehicle_Sedan_01", cme)
    bpy.context.scene.collection.objects.link(cobj)
    cobj.hide_render = True

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    cobj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.gltf(
        filepath=OUT, export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
        export_texcoords=True, export_normals=True, export_tangents=False, export_materials="EXPORT",
        export_image_format="JPEG", export_jpeg_quality=88, export_image_quality=88,
        export_vertex_color="NONE", export_all_vertex_colors=False, export_cameras=False,
        export_lights=False, export_animations=False, export_extras=False, export_skins=False,
        export_morph=False, export_def_bones=False, use_visible=False, use_renderable=False, check_existing=False,
    )

    final_tris = tri_count(me)
    final_mats = [m.name for m in me.materials]
    print("REFINE_SEDAN DONE tris=%d size=(%.3f, %.3f, %.3f) glb=%.1fKB mats=%s" % (
        final_tris, size[0], size[1], size[2], os.path.getsize(OUT) / 1024.0, final_mats))

    # Keep the shared stats file accurate.
    stats_path = os.path.join(HERE, "vehicle_stats.json")
    stats = {}
    if os.path.exists(stats_path):
        try:
            stats = json.load(open(stats_path))
        except Exception:
            stats = {}
    stats["sedan"] = dict(
        name="sedan",
        refined_by="scripts/refine_sedan.py",
        dropped_meshes=len(DROP),
        tris_before=raw_tris,
        tris_after=final_tris,
        materials=final_mats,
        size_m=[round(v, 3) for v in size],
        glb_mb=round(os.path.getsize(OUT) / 1e6, 3),
        textures=[[atlas.name, list(atlas.size)]],
        parts=part_stats,
    )
    json.dump(stats, open(stats_path, "w"), indent=1)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    process(argv)
