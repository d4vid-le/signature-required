"""Process a raw Sketchfab vehicle GLB into a lightweight game-ready GLB.

Steps: import raw -> drop interior meshes -> join -> decimate -> opaque glass ->
fold flat-colour materials into 2 vertex-coloured palette materials -> resize textures ->
orient (front +Y, Z up, ground origin) -> optional UCX box -> export JPEG-textured GLB.

Usage: Blender -b --factory-startup -P scripts/process_vehicle.py -- <name> [<name>...]
"""
import bpy, bmesh, sys, os, json, math, time
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
os.chdir(ROOT)

PALETTE_MATTE = "Veh_Palette_Matte"
PALETTE_METAL = "Veh_Palette_Metal"
GLASS = "Veh_Glass"

VEHICLES = {
    "taxi": dict(
        raw="source/taxi_raw.glb", out="taxi.glb", tris=5200, yaw=180.0,
        drop=["interior"], glass=["glass", "glass_window"],
        tex_max={"main_frame": 1024, "default": 512, "plate": 256, "taxi_sign": 256},
    ),
    "police": dict(
        raw="source/police_raw.glb", out="police.glb", tris=5200, yaw=180.0,
        drop=["interior"], glass=["glass.001"],
        tex_max={"main_frame.001": 1024, "fs_vector": 512, "wheels_and_parts.001": 512, "plate.001": 256, "default": 512},
    ),
    "sedan": dict(
        raw="source/sedan_raw.glb", out="sedan.glb", tris=4800, yaw=180.0,
        drop=[], glass=[], tex_max={"default": 512},
    ),
    "van": dict(
        raw="source/van_raw.glb", out="van.glb", tris=5200, yaw=180.0,
        drop=[], glass=["CGphong1SG1", "CGphong8SG1", "orange_glass"],
        tex_max={"CGphong10SG1": 1024, "CGphong16SG1": 512, "default": 512},
    ),
    "box_truck": dict(
        raw="source/box_truck_raw.glb", out="box_truck.glb", tris=6500, yaw=90.0,
        drop=["interior", "steering"], glass=["UCB_Lights_and_Glass_Transperent"],
        tex_max={"UCB_BOTTOM": 512, "LCT13_07_Bodymat": 512, "default": 256},
    ),
    "city_bus": dict(
        raw="source/city_bus_raw.glb", out="city_bus.glb", tris=7500, yaw=90.0,
        drop=["seat"], glass=["glass.002"],
        tex_max={"material": 1024, "material_4": 1024, "1616862037160": 512, "default": 256},
    ),
}


def find_principled(mat):
    for n in mat.node_tree.nodes:
        if n.type == 'BSDF_PRINCIPLED':
            return n
    return None


def base_color_input(node):
    return node.inputs.get("Base Color")


def trace_base_tex(mat, bsdf):
    inp = base_color_input(bsdf)
    if inp is None or not inp.is_linked:
        return None
    seen = set(); stack = [l.from_node for l in inp.links]
    while stack:
        n = stack.pop()
        if n in seen: continue
        seen.add(n)
        if n.type == 'TEX_IMAGE' and n.image is not None:
            return n.image
        for i in n.inputs:
            for l in i.links:
                stack.append(l.from_node)
    return None



def sanitize_bsdf(mat):
    """Force opaque, extension-free Principled BSDF (Web mobile renderer friendly)."""
    b = find_principled(mat)
    if b is None:
        return
    nt = mat.node_tree
    for nm, val in (("Alpha", 1.0), ("Transmission Weight", 0.0), ("Coat Weight", 0.0),
                    ("Sheen Weight", 0.0), ("Specular IOR Level", 0.5), ("IOR", 1.5)):
        if nm in b.inputs:
            for l in list(b.inputs[nm].links):
                nt.links.remove(l)
            try: b.inputs[nm].default_value = val
            except Exception: pass
    if "Specular Tint" in b.inputs:
        for l in list(b.inputs["Specular Tint"].links):
            nt.links.remove(l)
        b.inputs["Specular Tint"].default_value = (1.0, 1.0, 1.0, 1.0)


def mat_has_any_image(mat):
    for n in mat.node_tree.nodes:
        if n.type == 'TEX_IMAGE' and n.image is not None:
            return True
    return False


def clean_material_nodes(mat, keep_tex_only_kinds=None):
    """Remove every image texture node from a material and disconnect links (flat material)."""
    nt = mat.node_tree
    for n in list(nt.nodes):
        if n.type == 'TEX_IMAGE':
            nt.nodes.remove(n)
    for n in list(nt.nodes):
        if n.type in ('NORMAL_MAP', 'SEPARATE_COLOR', 'GROUP') and n.name not in ('glTF Material Output',):
            pass
    # rewire a clean Principled so no dangling texture links remain
    bsdf = find_principled(mat)
    if bsdf is None:
        return
    for inp in bsdf.inputs:
        for l in list(inp.links):
            nt.links.remove(l)


def make_simple_mat(name, color=(1, 1, 1, 1), rough=0.6, metal=0.0, use_vcol=False):
    m = bpy.data.materials.get(name)
    if m is not None:
        bpy.data.materials.remove(m)
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt = m.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (320, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (0, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    bsdf.inputs["Base Color"].default_value = color
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if use_vcol:
        vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-260, 0)
        vc.layer_name = "Color"
        nt.links.new(vc.outputs["Color"], bsdf.inputs["Base Color"])
    m.use_backface_culling = True
    return m


def world_bbox(obj):
    me = obj.data
    xs = [v.co.x for v in me.vertices]; ys = [v.co.y for v in me.vertices]; zs = [v.co.z for v in me.vertices]
    return (min(xs), min(ys), min(zs), max(xs), max(ys), max(zs))


def tri_count(me):
    return sum(len(p.vertices) - 2 for p in me.polygons)


def process(name):
    cfg = VEHICLES[name]
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=os.path.join(ROOT, cfg["raw"]))
    mesh_objs = [o for o in bpy.context.scene.objects if o.type == 'MESH']
    # drop interior / seat meshes by object name or material name
    drop_terms = [t.lower() for t in cfg["drop"]]
    keep = []
    dropped = 0
    for o in mesh_objs:
        nm = o.name.lower()
        mats = [s.material.name.lower() for s in o.material_slots if s.material]
        if any(t in nm for t in drop_terms) or any(any(t in mn for t in drop_terms) for mn in mats):
            bpy.data.objects.remove(o, do_unlink=True); dropped += 1
        else:
            keep.append(o)
    mesh_objs = keep
    # unparent, bake world transforms
    for o in bpy.context.scene.objects:
        o.select_set(False)
    for o in mesh_objs:
        o.select_set(True)
        if o.parent is not None:
            mw = o.matrix_world.copy(); o.parent = None; o.matrix_world = mw
    bpy.context.view_layer.objects.active = mesh_objs[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    # delete non-mesh leftovers
    for o in list(bpy.context.scene.objects):
        if o.type != 'MESH':
            bpy.data.objects.remove(o, do_unlink=True)
    # join
    for o in bpy.context.scene.objects: o.select_set(True)
    bpy.context.view_layer.objects.active = mesh_objs[0]
    bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = "SM_Vehicle_" + name.title().replace("_", "")
    me = obj.data
    me.name = obj.name
    tris_before = tri_count(me)
    # orient: front -> +Y
    yaw = math.radians(cfg.get("yaw", 0.0))
    if abs(yaw) > 1e-6:
        me.transform(Matrix.Rotation(yaw, 4, 'Z'))
    # materials: glass first, then flatten candidates
    glass_names = set(cfg.get("glass", []))
    mats = list(me.materials)
    glass_slot = None
    palette_matte = make_simple_mat(PALETTE_MATTE, (1, 1, 1, 1), rough=0.72, metal=0.0, use_vcol=True)
    palette_metal = make_simple_mat(PALETTE_METAL, (1, 1, 1, 1), rough=0.26, metal=0.85, use_vcol=True)
    glass_mat = make_simple_mat(GLASS, (0.045, 0.06, 0.075, 1.0), rough=0.14, metal=0.25)
    # describe each current material
    infos = []
    for m in mats:
        b = find_principled(m)
        bc_tex = trace_base_tex(m, b) if b else None
        base = tuple(b.inputs["Base Color"].default_value) if (b and not base_color_input(b).is_linked) else (1, 1, 1, 1)
        rough = float(b.inputs["Roughness"].default_value) if b else 0.6
        metal = float(b.inputs["Metallic"].default_value) if b else 0.0
        is_glass = m.name in glass_names
        textured = (bc_tex is not None) or mat_has_any_image(m)
        # materials with no base-colour texture are folded into the palette, even if they carry a stray normal map
        flat = (bc_tex is None) and (not is_glass)
        infos.append(dict(mat=m, base=base, rough=rough, metal=metal, glass=is_glass, flat=flat, textured=textured,
                          keep_tex=(bc_tex is not None)))
    # keep retained textured materials opaque and free of glTF extensions
    for inf in infos:
        if (not inf["flat"]) and (not inf["glass"]):
            sanitize_bsdf(inf["mat"])
    # build colour attribute (CORNER, float linear) + final material remap
    for ca in list(me.color_attributes):
        if ca.name == "Color":
            me.color_attributes.remove(ca)
    col = me.color_attributes.new(name="Color", type='FLOAT_COLOR', domain='CORNER')
    col_data = col.data
    # final slot plan: [textured materials..., glass?, palette_matte?, palette_metal?]
    final_mats = []
    slot_of = {}
    for i, inf in enumerate(infos):
        if inf["flat"] or inf["glass"]:
            continue
        final_mats.append(inf["mat"]); slot_of[i] = len(final_mats) - 1
    if any(inf["glass"] for inf in infos):
        final_mats.append(glass_mat); glass_slot = len(final_mats) - 1
    p_matte_slot = len(final_mats); final_mats.append(palette_matte)
    p_metal_slot = len(final_mats); final_mats.append(palette_metal)
    for inf in infos:
        if inf["flat"]:
            inf["dest"] = p_metal_slot if inf["metal"] >= 0.35 else p_matte_slot
        elif inf["glass"]:
            inf["dest"] = glass_slot
    # assign polygon material indices and colours (record first; clearing slots resets indices)
    new_idx = [0] * len(me.polygons)
    for pi, poly in enumerate(me.polygons):
        inf = infos[poly.material_index]
        if inf["flat"]:
            r, g, b_, a = inf["base"]
            c = (r, g, b_, 1.0)
            for li in poly.loop_indices:
                col_data[li].color = c
            new_idx[pi] = inf["dest"]
        elif inf["glass"]:
            for li in poly.loop_indices:
                col_data[li].color = (1.0, 1.0, 1.0, 1.0)
            new_idx[pi] = inf["dest"]
        else:
            for li in poly.loop_indices:
                col_data[li].color = (1.0, 1.0, 1.0, 1.0)
            new_idx[pi] = slot_of[poly.material_index]
    # rebuild material slots, then restore per-face indices
    me.materials.clear()
    for m in final_mats:
        me.materials.append(m)
    me.polygons.foreach_set("material_index", new_idx)
    me.update()
    # remove flattened materials and their now-unused images from the file
    for inf in infos:
        if (inf["flat"] or inf["glass"]) and inf["mat"] not in final_mats:
            try: bpy.data.materials.remove(inf["mat"])
            except Exception: pass
    # drop images no longer used by any material
    used_imgs = set()
    for m in bpy.data.materials:
        if m.use_nodes:
            for n in m.node_tree.nodes:
                if n.type == 'TEX_IMAGE' and n.image: used_imgs.add(n.image)
    for img in list(bpy.data.images):
        if img.users == 0 and img not in used_imgs and img.name not in ("Render Result", "Viewer Node"):
            bpy.data.images.remove(img)
    # decimate
    ratio = min(1.0, float(cfg["tris"]) / max(1, tri_count(me)))
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    mod = obj.modifiers.new("Decimate", 'DECIMATE')
    mod.decimate_type = 'COLLAPSE'
    mod.ratio = ratio
    mod.use_collapse_triangulate = True
    bpy.ops.object.modifier_apply(modifier=mod.name)
    me = obj.data
    tris_after = tri_count(me)
    # purge orphan images (removed materials)
    for img in list(bpy.data.images):
        if img.users == 0 and img.name not in ("Render Result", "Viewer Node"):
            bpy.data.images.remove(img)
    # resize textures
    tex_report = []
    seen = set()
    for img in list(bpy.data.images):
        if img.name in ("Render Result", "Viewer Node") or img.size[0] == 0: continue
        # find max target among materials that use it
        tgt = 0
        for m in bpy.data.materials:
            if not m.use_nodes: continue
            hit = any(n.type == 'TEX_IMAGE' and n.image == img for n in m.node_tree.nodes)
            if hit:
                cfg_max = cfg.get("tex_max", {})
                t = cfg_max.get(m.name, cfg_max.get("default", 512))
                tgt = max(tgt, t)
        if tgt == 0: tgt = cfg.get("tex_max", {}).get("default", 512)
        w, h = img.size
        m_ = max(w, h)
        if m_ > tgt:
            sc = tgt / float(m_)
            img.scale(max(1, int(round(w * sc))), max(1, int(round(h * sc))))
            try: img.pack()
            except Exception: pass
        tex_report.append((img.name, tuple(img.size)))
    # center XY, ground Z=0
    x0, y0, z0, x1, y1, z1 = world_bbox(obj)
    me.transform(Matrix.Translation((-(x0 + x1) / 2.0, -(y0 + y1) / 2.0, -z0)))
    me.update()
    x0, y0, z0, x1, y1, z1 = world_bbox(obj)
    size = (x1 - x0, y1 - y0, z1 - z0)
    # UCX collision box (slightly inset)
    cset_name = "UCX_SM_Vehicle_%s_01" % name.title().replace("_", "")
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = (v.co.x + 0.5) * (size[0] - 0.12) + x0 + 0.06
        v.co.y = (v.co.y + 0.5) * (size[1] - 0.12) + y0 + 0.06
        v.co.z = (v.co.z) * (size[2] - 0.22) + 0.11 + (size[2] - 0.22) * 0.5
    cme = bpy.data.meshes.new(cset_name); bm.to_mesh(cme); bm.free()
    cobj = bpy.data.objects.new(cset_name, cme); bpy.context.scene.collection.objects.link(cobj)
    cobj.hide_render = True; cobj.display_type = 'WIRE'
    # export
    out_path = os.path.join(ROOT, cfg["out"])
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True); cobj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    kwargs = dict(
        filepath=out_path, export_format='GLB', use_selection=True, export_apply=True,
        export_yup=True, export_texcoords=True, export_normals=True, export_tangents=False,
        export_materials='EXPORT', export_image_format='JPEG', export_jpeg_quality=82,
        export_image_quality=82, export_vertex_color='ACTIVE', export_all_vertex_colors=False,
        export_cameras=False, export_lights=False, export_animations=False, export_extras=False,
        export_skins=False, export_morph=False, export_def_bones=False, use_visible=False,
        use_renderable=False, check_existing=False,
    )
    bpy.ops.export_scene.gltf(**kwargs)
    filesize = os.path.getsize(out_path)
    stats = dict(name=name, dropped_meshes=dropped, tris_before=tris_before, tris_after=tris_after,
                 materials=[m.name for m in final_mats], size_m=[round(v, 3) for v in size],
                 glb_mb=round(filesize / 1e6, 3), textures=tex_report,
                 images_kept=[(i.name, tuple(i.size)) for i in bpy.data.images if i.size[0] > 0],
                 seconds=round(time.time() - t0, 1))
    print("VEHICLE_STATS " + json.dumps(stats))
    return stats


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    names = argv or list(VEHICLES)
    allst = {}
    for n in names:
        allst[n] = process(n)
    p = os.path.join(HERE, "vehicle_stats.json")
    old = {}
    if os.path.exists(p):
        try: old = json.load(open(p))
        except Exception: old = {}
    old.update(allst)
    json.dump(old, open(p, "w"), indent=1)

main()
