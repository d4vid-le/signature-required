"""Shared Blender helpers for the dblab road kit: MeshBuilder, materials, collision hulls."""
from __future__ import annotations

import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
if KIT not in sys.path:
    sys.path.insert(0, KIT)
import params  # noqa: E402

WHITE = (1.0, 1.0, 1.0, 1.0)


# ---------------------------------------------------------------------------
# Math helpers
# ---------------------------------------------------------------------------
def v_add(a, b):
    return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def v_sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def v_cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def v_dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def v_len(a):
    return math.sqrt(v_dot(a, a))


def v_norm(a):
    l = v_len(a)
    return (a[0] / l, a[1] / l, a[2] / l) if l > 1e-12 else (0.0, 0.0, 1.0)


def newell_normal(pts):
    nx = ny = nz = 0.0
    n = len(pts)
    for i in range(n):
        a = pts[i]
        b = pts[(i + 1) % n]
        nx += (a[1] - b[1]) * (a[2] + b[2])
        ny += (a[2] - b[2]) * (a[0] + b[0])
        nz += (a[0] - b[0]) * (a[1] + b[1])
    return (nx, ny, nz)


def rot_z(x, y, k):
    """Rotate (x, y) by k*90 degrees counter-clockwise."""
    for _ in range(k % 4):
        x, y = -y, x
    return x, y


def project_uv(mat, p, normal):
    ux, uy = params.TEXTURE_SETS[mat]["uv_m"]
    nx, ny, nz = normal
    ax, ay, az = abs(nx), abs(ny), abs(nz)
    if az >= ax and az >= ay:
        return (p[0] / ux, p[1] / uy)
    if ax >= ay:
        return (p[1] / ux, p[2] / uy)
    return (p[0] / ux, p[2] / uy)


# ---------------------------------------------------------------------------
# Visual mesh builder
# ---------------------------------------------------------------------------
class MeshBuilder:
    def __init__(self, name="mesh"):
        self.name = name
        self.verts = []
        self.colors = []
        self.faces = []
        self.face_mats = []
        self.face_smooth = []
        self.loop_uvs = []

    def add_vertex(self, p, color=WHITE):
        self.verts.append((float(p[0]), float(p[1]), float(p[2])))
        self.colors.append(tuple(color))
        return len(self.verts) - 1

    def _emit_tri(self, ids, pts, mat, normal, smooth):
        self.faces.append(tuple(ids))
        self.face_mats.append(mat)
        self.face_smooth.append(bool(smooth))
        for p in pts:
            self.loop_uvs.append(project_uv(mat, p, normal))

    def add_poly(self, pts, mat, hint=None, smooth=False, colors=None):
        """Add a convex polygon (fan triangulated). Face normal is flipped to agree with hint."""
        pts = [tuple(float(c) for c in p) for p in pts]
        n = len(pts)
        assert n >= 3, "polygon needs >= 3 points"
        cols = list(colors) if colors is not None else [WHITE] * n
        normal = newell_normal(pts)
        if v_len(normal) < 1e-14:
            raise ValueError(f"degenerate polygon for {mat}: {pts}")
        if hint is not None and v_dot(normal, hint) < 0:
            pts = pts[::-1]
            cols = cols[::-1]
            normal = (-normal[0], -normal[1], -normal[2])
        normal = v_norm(normal)
        ids = [self.add_vertex(p, c) for p, c in zip(pts, cols)]
        for i in range(1, n - 1):
            self._emit_tri((ids[0], ids[i], ids[i + 1]), (pts[0], pts[i], pts[i + 1]), mat, normal, smooth)
        return ids

    def add_tri(self, a, b, c, mat, hint=None, smooth=False, colors=None):
        return self.add_poly([a, b, c], mat, hint=hint, smooth=smooth, colors=colors)

    def add_quad(self, a, b, c, d, mat, hint=None, smooth=False, colors=None):
        return self.add_poly([a, b, c, d], mat, hint=hint, smooth=smooth, colors=colors)

    def add_rect(self, x0, x1, y0, y1, z, mat, color=WHITE, hint=(0, 0, 1)):
        return self.add_poly([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], mat, hint=hint, colors=[color] * 4)

    def add_indexed_poly(self, ids, mat, hint=None, smooth=False):
        pts = [self.verts[i] for i in ids]
        normal = newell_normal(pts)
        if v_len(normal) < 1e-14:
            return
        if hint is not None and v_dot(normal, hint) < 0:
            ids = list(ids)[::-1]
            pts = pts[::-1]
            normal = (-normal[0], -normal[1], -normal[2])
        normal = v_norm(normal)
        ids = list(ids)
        for i in range(1, len(ids) - 1):
            self._emit_tri((ids[0], ids[i], ids[i + 1]), (pts[0], pts[i], pts[i + 1]), mat, normal, smooth)

    def transform_all(self, fn):
        """Transform all vertices in place with fn(x,y,z)->(x,y,z); UVs are left untouched."""
        self.verts = [tuple(fn(*v)) for v in self.verts]

    def tri_count(self):
        return len(self.faces)


def build_mesh_object(name, mb: MeshBuilder, collection, materials, mat_order):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(mb.verts, [], mb.faces)
    mesh.update()
    # materials
    for m in mat_order:
        mesh.materials.append(materials[m])
    mat_index = {m: i for i, m in enumerate(mat_order)}
    for i, poly in enumerate(mesh.polygons):
        poly.material_index = mat_index[mb.face_mats[i]]
        poly.use_smooth = mb.face_smooth[i]
    # vertex color attribute (neutral white on all geometry; dark inside pothole decals)
    cattr = mesh.color_attributes.new(name="Color", type='FLOAT_COLOR', domain='POINT')
    flat = []
    for c in mb.colors:
        flat.extend((c[0], c[1], c[2], c[3] if len(c) > 3 else 1.0))
    cattr.data.foreach_set("color", flat)
    mesh.color_attributes.active_color = cattr
    mesh.color_attributes.render_color_index = 0
    # UV0: world-space material UVs
    uv0 = mesh.uv_layers.new(name="UV_Base")
    for i, uv in enumerate(mb.loop_uvs):
        uv0.data[i].uv = uv
    # UV1: unused lightmap channel, packed non-overlapping by Blender's lightmap pack
    uv1 = mesh.uv_layers.new(name="UV_Lightmap")
    mesh.uv_layers.active = uv1
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    for o in bpy.context.selected_objects:
        o.select_set(False)
    obj.select_set(True)
    try:
        bpy.ops.object.mode_set(mode='EDIT')
        bpy.ops.mesh.select_all(action='SELECT')
        bpy.ops.uv.lightmap_pack(PREF_CONTEXT='ALL_FACES', PREF_PACK_IN_ONE=True, PREF_NEW_UVLAYER=False,
                                 PREF_BOX_DIV=12, PREF_MARGIN_DIV=0.02)
        bpy.ops.object.mode_set(mode='OBJECT')
    finally:
        if obj.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
    # restore UV0 as the active/render layer; UV1 stays present and unreferenced by materials
    uv0.active = True
    uv0.active_render = True
    uv1.active_render = False
    mesh.uv_layers.active = uv0
    obj.select_set(False)
    mesh.update()
    return obj


# ---------------------------------------------------------------------------
# Collision hull builders (simple boxes / convex prisms / wedges)
# ---------------------------------------------------------------------------
class CollisionSet:
    def __init__(self, name):
        self.name = name
        self.verts = []
        self.faces = []

    def add(self, verts, faces):
        off = len(self.verts)
        self.verts.extend([tuple(float(c) for c in v) for v in verts])
        self.faces.extend([tuple(i + off for i in f) for f in faces])

    def add_box(self, x0, x1, y0, y1, z0, z1):
        vs = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
              (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        fs = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        self.add(vs, fs)

    def add_box_bounds(self, bounds, z0, z1):
        self.add_box(bounds[0], bounds[1], bounds[2], bounds[3], z0, z1)

    def add_prism(self, pts2d, z0, z1):
        """Convex polygon prism: pts2d must be CCW; caps triangulated, sides quads."""
        n = len(pts2d)
        vs = [(x, y, z0) for x, y in pts2d] + [(x, y, z1) for x, y in pts2d]
        fs = []
        for i in range(1, n - 1):
            fs.append((0, i + 1, i))                       # bottom (normal down)
            fs.append((n, n + i, n + i + 1))               # top (normal up)
        for i in range(n):
            j = (i + 1) % n
            fs.append((i, j, n + j, n + i))
        self.add(vs, fs)

    def add_ngon_prism(self, cx, cy, radius, n, z0, z1):
        pts = [(cx + radius * math.cos(2 * math.pi * i / n), cy + radius * math.sin(2 * math.pi * i / n)) for i in range(n)]
        self.add_prism(pts, z0, z1)

    def add_wedge(self, p1, p2, q2, q1, z0, ztop):
        """Ramp wedge: footprint p1->p2->q2->q1 CCW, top edge q1--q2 at ztop, bottom at z0."""
        vs = [(p1[0], p1[1], z0), (p2[0], p2[1], z0), (q2[0], q2[1], z0), (q1[0], q1[1], z0),
              (q2[0], q2[1], ztop), (q1[0], q1[1], ztop)]
        fs = [(0, 3, 2, 1),          # bottom
              (0, 1, 4, 5),          # sloped ramp top
              (0, 5, 3),             # left side triangle
              (1, 2, 4),             # right side triangle
              (3, 5, 4, 2)]          # back vertical face
        self.add(vs, fs)

    def add_transformed(self, other: "CollisionSet", fn):
        self.add([fn(*v) for v in other.verts], other.faces)

    def tri_count(self):
        return sum(len(f) - 2 for f in self.faces)


def build_collision_object(name, cset: CollisionSet, collection):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(cset.verts, [], cset.faces)
    mesh.update()
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    collection.objects.link(obj)
    obj.hide_render = True
    obj.display_type = 'WIRE'
    return obj


# ---------------------------------------------------------------------------
# Materials
# ---------------------------------------------------------------------------
def _load_image(path, colorspace):
    img = bpy.data.images.load(path, check_existing=True)
    img.colorspace_settings.name = colorspace
    return img


def _get_gltf_output_group():
    grp = bpy.data.node_groups.get("glTF Material Output")
    if grp:
        return grp
    grp = bpy.data.node_groups.new("glTF Material Output", "ShaderNodeTree")
    grp.interface.new_socket("Occlusion", in_out='INPUT', socket_type='NodeSocketFloat')
    gin = grp.nodes.new("NodeGroupInput")
    gout = grp.nodes.new("NodeGroupOutput")
    grp.links.new(gin.outputs[0], gout.inputs[0])
    return grp


def make_materials():
    mats = {}
    occl_group = _get_gltf_output_group()
    for mat_name in params.MATERIAL_NAMES:
        files = params.texture_files(mat_name)
        mat = bpy.data.materials.get(mat_name) or bpy.data.materials.new(mat_name)
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        out.location = (520, 0)
        bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
        bsdf.location = (180, 0)
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        bsdf.inputs["Alpha"].default_value = 1.0
        bsdf.inputs["Emission Strength"].default_value = 0.0
        if "Coat Weight" in bsdf.inputs:
            bsdf.inputs["Coat Weight"].default_value = 0.0
        if "Transmission Weight" in bsdf.inputs:
            bsdf.inputs["Transmission Weight"].default_value = 0.0

        # Explicit UV0 (UV_Base) input for every texture so glTF writes texCoord 0, never UV1.
        uv_node = nt.nodes.new("ShaderNodeUVMap")
        uv_node.uv_map = "UV_Base"
        uv_node.location = (-900, 200)

        # BaseColor
        img_base = _load_image(os.path.join(KIT, files["base"]), 'sRGB')
        n_base = nt.nodes.new("ShaderNodeTexImage")
        n_base.image = img_base
        n_base.label = "BaseColor"
        n_base.location = (-640, 260)
        nt.links.new(uv_node.outputs["UV"], n_base.inputs["Vector"])
        if mat_name in ("MAT_Asphalt", "MAT_Concrete_Sidewalk"):
            vcol = nt.nodes.new("ShaderNodeVertexColor")
            vcol.layer_name = "Color"
            vcol.location = (-640, 60)
            mix = nt.nodes.new("ShaderNodeMixRGB")
            mix.blend_type = 'MULTIPLY'
            mix.inputs[0].default_value = 1.0
            mix.location = (-260, 200)
            nt.links.new(n_base.outputs["Color"], mix.inputs[1])
            nt.links.new(vcol.outputs["Color"], mix.inputs[2])
            nt.links.new(mix.outputs["Color"], bsdf.inputs["Base Color"])
        else:
            nt.links.new(n_base.outputs["Color"], bsdf.inputs["Base Color"])

        # Normal
        img_n = _load_image(os.path.join(KIT, files["normal"]), 'Non-Color')
        n_norm = nt.nodes.new("ShaderNodeTexImage")
        n_norm.image = img_n
        n_norm.label = "Normal"
        n_norm.location = (-640, -200)
        nt.links.new(uv_node.outputs["UV"], n_norm.inputs["Vector"])
        n_nmap = nt.nodes.new("ShaderNodeNormalMap")
        n_nmap.location = (-260, -200)
        n_nmap.inputs["Strength"].default_value = 1.0
        nt.links.new(n_norm.outputs["Color"], n_nmap.inputs["Color"])
        nt.links.new(n_nmap.outputs["Normal"], bsdf.inputs["Normal"])

        # ORM
        img_o = _load_image(os.path.join(KIT, files["orm"]), 'Non-Color')
        n_orm = nt.nodes.new("ShaderNodeTexImage")
        n_orm.image = img_o
        n_orm.label = "ORM"
        n_orm.location = (-640, -520)
        nt.links.new(uv_node.outputs["UV"], n_orm.inputs["Vector"])
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        sep.location = (-260, -520)
        nt.links.new(n_orm.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
        g = nt.nodes.new("ShaderNodeGroup")
        g.node_tree = occl_group
        g.location = (180, -340)
        nt.links.new(sep.outputs["Red"], g.inputs["Occlusion"])

        mat.use_backface_culling = True
        mat["dblab_material"] = True
        mat["texture_set_res"] = params.TEXTURE_SETS[mat_name]["res"]
        mats[mat_name] = mat
    return mats
