"""Self-contained Blender helpers for the citykit: MeshBuilder (explicit/tiling UVs), collision hulls, materials, GLB export."""
import os, sys, math
import bpy, bmesh
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
if KIT not in sys.path:
    sys.path.insert(0, KIT)
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import params  # citykit params

ROAD_TEX = os.path.abspath(os.path.join(KIT, "..", "roads", "textures"))
KIT_TEX = os.path.join(KIT, "textures")


def v_dot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def v_len(a): return math.sqrt(v_dot(a, a))
def v_norm(a):
    l = v_len(a)
    return (a[0]/l, a[1]/l, a[2]/l) if l > 1e-12 else (0.0, 0.0, 1.0)


def newell_normal(pts):
    nx = ny = nz = 0.0
    n = len(pts)
    for i in range(n):
        a = pts[i]; b = pts[(i + 1) % n]
        nx += (a[1] - b[1]) * (a[2] + b[2])
        ny += (a[2] - b[2]) * (a[0] + b[0])
        nz += (a[0] - b[0]) * (a[1] + b[1])
    return (nx, ny, nz)


def uv_scale(mat):
    if mat in params.TEX_MATS and params.TEX_MATS[mat].get("uv_m"):
        return params.TEX_MATS[mat]["uv_m"]
    if mat in params.ROAD_UV_M:
        return params.ROAD_UV_M[mat]
    return (1.0, 1.0)


def project_uv(mat, p, normal):
    ux, uy = uv_scale(mat)
    nx, ny, nz = normal
    ax, ay, az = abs(nx), abs(ny), abs(nz)
    if az >= ax and az >= ay:
        return (p[0] / ux, p[1] / uy)
    if ax >= ay:
        return (p[1] / ux, p[2] / uy)
    return (p[0] / ux, p[2] / uy)


class MeshBuilder:
    def __init__(self, name="mesh"):
        self.name = name
        self.verts = []; self.faces = []; self.face_mats = []; self.face_smooth = []; self.loop_uvs = []

    def _emit(self, ids, pts, mat, normal, uvs, smooth):
        self.faces.append(tuple(ids)); self.face_mats.append(mat); self.face_smooth.append(bool(smooth))
        if uvs is None:
            uvs = [project_uv(mat, p, normal) for p in pts]
        self.loop_uvs.extend(uvs)

    def add_poly(self, pts, mat, hint=None, uvs=None, smooth=False):
        pts = [tuple(float(c) for c in p) for p in pts]
        n = len(pts)
        assert n >= 3
        if uvs is not None:
            assert len(uvs) == n
            uvs = [tuple(u) for u in uvs]
        normal = newell_normal(pts)
        if v_len(normal) < 1e-14:
            raise ValueError("degenerate polygon %s %s" % (mat, pts))
        if hint is not None and v_dot(normal, hint) < 0:
            pts = pts[::-1]
            if uvs is not None:
                uvs = uvs[::-1]
            normal = (-normal[0], -normal[1], -normal[2])
        normal = v_norm(normal)
        ids = []
        for p in pts:
            ids.append(len(self.verts)); self.verts.append(p)
        for i in range(1, n - 1):
            if uvs is None:
                self._emit((ids[0], ids[i], ids[i + 1]), (pts[0], pts[i], pts[i + 1]), mat, normal, None, smooth)
            else:
                self._emit((ids[0], ids[i], ids[i + 1]), (pts[0], pts[i], pts[i + 1]), mat, normal,
                           [uvs[0], uvs[i], uvs[i + 1]], smooth)
        return ids

    def add_quad(self, a, b, c, d, mat, hint=None, uvs=None, smooth=False):
        return self.add_poly([a, b, c, d], mat, hint=hint, uvs=uvs, smooth=smooth)

    def add_tri(self, a, b, c, mat, hint=None, uvs=None, smooth=False):
        return self.add_poly([a, b, c], mat, hint=hint, uvs=uvs, smooth=smooth)

    def add_box(self, x0, x1, y0, y1, z0, z1, mat):
        self.add_poly([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], mat, hint=(0, -1, 0))
        self.add_poly([(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], mat, hint=(0, 1, 0))
        self.add_poly([(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)], mat, hint=(-1, 0, 0))
        self.add_poly([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], mat, hint=(1, 0, 0))
        self.add_poly([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], mat, hint=(0, 0, 1))
        self.add_poly([(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)], mat, hint=(0, 0, -1))

    def tri_count(self):
        return len(self.faces)


class CollisionSet:
    def __init__(self, name):
        self.name = name; self.verts = []; self.faces = []

    def add(self, verts, faces):
        off = len(self.verts)
        self.verts.extend([tuple(float(c) for c in v) for v in verts])
        self.faces.extend([tuple(i + off for i in f) for f in faces])

    def add_box(self, x0, x1, y0, y1, z0, z1):
        vs = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
              (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        fs = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        self.add(vs, fs)

    def add_prism(self, pts2d, z0, z1):
        n = len(pts2d)
        vs = [(x, y, z0) for x, y in pts2d] + [(x, y, z1) for x, y in pts2d]
        fs = []
        for i in range(1, n - 1):
            fs.append((0, i + 1, i)); fs.append((n, n + i, n + i + 1))
        for i in range(n):
            j = (i + 1) % n
            fs.append((i, j, n + j, n + i))
        self.add(vs, fs)

    def add_ngon_prism(self, cx, cy, radius, n, z0, z1):
        pts = [(cx + radius * math.cos(2 * math.pi * i / n), cy + radius * math.sin(2 * math.pi * i / n)) for i in range(n)]
        self.add_prism(pts, z0, z1)

    def add_wedge_x(self, x0, x1, y0, y1, z0, z1):
        """Ramp wedge: low edge at y0 (z0), high edge at y1 (z1), full width x0..x1."""
        vs = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
              (x0, y1, z1), (x1, y1, z1)]
        fs = [(0, 3, 2, 1), (0, 1, 5, 4), (0, 4, 3), (1, 2, 5), (3, 4, 5, 2)]
        self.add(vs, fs)

    def tri_count(self):
        return sum(len(f) - 2 for f in self.faces)


def build_mesh_object(name, mb, coll, mats, mat_order):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(mb.verts, [], mb.faces)
    mesh.update()
    for m in mat_order:
        mesh.materials.append(mats[m])
    midx = {m: i for i, m in enumerate(mat_order)}
    for i, poly in enumerate(mesh.polygons):
        assert mb.face_mats[i] in midx, "material %s not in mat_order %s for %s" % (mb.face_mats[i], mat_order, name)
        poly.material_index = midx[mb.face_mats[i]]
        poly.use_smooth = mb.face_smooth[i]
    uv = mesh.uv_layers.new(name="UV_Base")
    for i, uv_ in enumerate(mb.loop_uvs):
        uv.data[i].uv = uv_
    mesh.uv_layers.active = uv
    obj = bpy.data.objects.new(name, mesh)
    coll.objects.link(obj)
    mesh.update()
    return obj


def build_collision_object(name, cset, coll):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(cset.verts, [], cset.faces)
    mesh.update()
    bm = bmesh.new(); bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh); bm.free(); mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    coll.objects.link(obj)
    obj.hide_render = True
    obj.display_type = 'WIRE'
    return obj


# ---------------------------------------------------------------------------
# Materials
# ---------------------------------------------------------------------------
def _gltf_out_group():
    grp = bpy.data.node_groups.get("glTF Material Output")
    if grp: return grp
    grp = bpy.data.node_groups.new("glTF Material Output", "ShaderNodeTree")
    grp.interface.new_socket("Occlusion", in_out='INPUT', socket_type='NodeSocketFloat')
    gi = grp.nodes.new("NodeGroupInput"); go = grp.nodes.new("NodeGroupOutput")
    grp.links.new(gi.outputs[0], go.inputs[0])
    return grp


def _load(path, cs):
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = cs
    return img


def make_tex_material(name, base_dir, base_file, normal_file=None, orm_file=None, rough=0.8, metal=0.0):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (520, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (180, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    bsdf.inputs["Alpha"].default_value = 1.0
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Specular IOR Level"].default_value = 0.5
    uv = nt.nodes.new("ShaderNodeUVMap"); uv.uv_map = "UV_Base"; uv.location = (-900, 100)
    nb = nt.nodes.new("ShaderNodeTexImage"); nb.image = _load(os.path.join(base_dir, base_file), 'sRGB')
    nb.label = "BaseColor"; nb.location = (-620, 200)
    nt.links.new(uv.outputs["UV"], nb.inputs["Vector"])
    nt.links.new(nb.outputs["Color"], bsdf.inputs["Base Color"])
    if normal_file:
        nn = nt.nodes.new("ShaderNodeTexImage"); nn.image = _load(os.path.join(base_dir, normal_file), 'Non-Color')
        nn.label = "Normal"; nn.location = (-620, -120)
        nt.links.new(uv.outputs["UV"], nn.inputs["Vector"])
        nm = nt.nodes.new("ShaderNodeNormalMap"); nm.location = (-260, -120)
        nt.links.new(nn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    if orm_file:
        no = nt.nodes.new("ShaderNodeTexImage"); no.image = _load(os.path.join(base_dir, orm_file), 'Non-Color')
        no.label = "ORM"; no.location = (-620, -420)
        nt.links.new(uv.outputs["UV"], no.inputs["Vector"])
        sep = nt.nodes.new("ShaderNodeSeparateColor"); sep.location = (-260, -420)
        nt.links.new(no.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
        g = nt.nodes.new("ShaderNodeGroup"); g.node_tree = _gltf_out_group(); g.location = (180, -360)
        nt.links.new(sep.outputs["Red"], g.inputs["Occlusion"])
    mat.use_backface_culling = True
    return mat


def make_flat_material(name, color, rough, metal):
    mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (320, 0)
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled"); bsdf.location = (0, 0)
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    bsdf.inputs["Base Color"].default_value = (color[0], color[1], color[2], 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    mat.use_backface_culling = True
    return mat


def make_materials():
    mats = {}
    for nm in params.ROAD_MATS:
        mats[nm] = make_tex_material(nm, ROAD_TEX, "%s_BaseColor.jpg" % nm, "%s_Normal.jpg" % nm, "%s_ORM.jpg" % nm,
                                     rough=0.8, metal=0.0)
    for nm, spec in params.TEX_MATS.items():
        mats[nm] = make_tex_material(nm, KIT_TEX, spec["base"], spec.get("normal"), spec.get("orm"),
                                     rough=spec.get("rough", 0.85), metal=spec.get("metal", 0.0))
    for nm, (col, rough, metal) in params.FLAT_MATS.items():
        mats[nm] = make_flat_material(nm, col, rough, metal)
    return mats


# ---------------------------------------------------------------------------
# Export
# ---------------------------------------------------------------------------
def export_glb(name, coll, out_path):
    for o in bpy.context.selected_objects:
        o.select_set(False)
    for o in coll.objects:
        o.hide_set(False); o.select_set(True)
    bpy.context.view_layer.objects.active = coll.objects[0]
    kwargs = dict(
        filepath=out_path, export_format='GLB', use_selection=True, export_apply=True,
        export_yup=True, export_texcoords=True, export_normals=True, export_tangents=False,
        export_materials='EXPORT', export_image_format='AUTO', export_jpeg_quality=88,
        export_image_quality=88, export_vertex_color='NONE', export_all_vertex_colors=False,
        export_cameras=False, export_lights=False, export_animations=False, export_extras=False,
        export_skins=False, export_morph=False, use_visible=False, use_renderable=False,
        use_mesh_edges=False, use_mesh_vertices=False, check_existing=False,
    )
    bpy.ops.export_scene.gltf(**kwargs)
    for o in coll.objects:
        o.select_set(False)
