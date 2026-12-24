"""Shared Blender 5.3 helpers: procedural MeshBuilder, materials, UV1 lightmap packing, UCX helpers."""
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector, Euler

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402

WHITE = (1.0, 1.0, 1.0, 1.0)


# ---------------------------------------------------------------- UV helpers
def region_uv(region, u_m, v_m, tile=1.0):
    """Tile a surface inside an atlas region. u_m/v_m metres."""
    u0, v0, u1, v1 = region
    u = (u_m / tile) % 1.0
    v = (v_m / tile) % 1.0
    return (u0 + u * (u1 - u0), v0 + v * (v1 - v0))


def iron_uv(region, u_m, v_m, tile=2.0):
    return region_uv(P.IRON_REGIONS[region], u_m, v_m, tile)


def wood_uv(region, u_m, v_m, tile=1.0):
    return region_uv(P.WOOD_REGIONS[region], u_m, v_m, tile)


def tile_uv(mat, um, vm, tile=None):
    t = tile or P.MATERIALS[mat]["tile"]
    return (um / t, vm / t)


# ---------------------------------------------------------------- mesh builder
class MB:
    """Accumulates faces with UV0, per-face colour, smooth flag and material name."""

    def __init__(self, default_color=WHITE):
        self.verts = []
        self.faces = []
        self.uvs = []          # per face: list of (u,v) per corner
        self.cols = []         # per face: rgba
        self.mats = []         # per face: material name or None
        self.smooth = []
        self.default_color = default_color

    def v(self, p):
        self.verts.append((float(p[0]), float(p[1]), float(p[2])))
        return len(self.verts) - 1

    def _add(self, idxs, mat, uvs, color, smooth):
        self.faces.append(tuple(idxs))
        self.uvs.append(list(uvs))
        self.cols.append(color if color is not None else self.default_color)
        self.mats.append(mat)
        self.smooth.append(bool(smooth))

    def tri(self, p0, p1, p2, mat, uv=None, uv_rect=None, color=WHITE, smooth=False):
        ps = [p0, p1, p2]
        if uv is None:
            if uv_rect is not None:
                uv = [(uv_rect[0], uv_rect[1]), (uv_rect[2], uv_rect[1]), (uv_rect[2], uv_rect[3])]
            else:
                uv = [(0, 0), (1, 0), (1, 1)]
        idx = [self.v(p) for p in ps]
        self._add(idx, mat, uv, color, smooth)

    def quad(self, p0, p1, p2, p3, mat, uv=None, uv_rect=None, color=WHITE, smooth=False):
        ps = [p0, p1, p2, p3]
        if uv is None:
            if uv_rect is not None:
                u0, v0, u1, v1 = uv_rect
                uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            else:
                uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
        idx = [self.v(p) for p in ps]
        self._add(idx, mat, uv, color, smooth)

    def poly(self, pts, mat, uv=None, uv_rect=None, color=WHITE, smooth=False):
        """Add convex polygon as tri fan (no n-gons exported). UV list per point or use planar projected UV."""
        n = len(pts)
        if uv is None:
            if uv_rect is None:
                uv = planar_uv(pts, mat)
            else:
                # project along dominant normal to planar 0..1 into rect
                p2 = project_2d(pts)
                xs = [q[0] for q in p2]; ys = [q[1] for q in p2]
                x0, x1 = min(xs), max(xs); y0, y1 = min(ys), max(ys)
                u0, v0, u1, v1 = uv_rect
                uv = [(u0 + (q[0] - x0) / max(1e-6, x1 - x0) * (u1 - u0), v0 + (q[1] - y0) / max(1e-6, y1 - y0) * (v1 - v0)) for q in p2]
        if n == 3:
            self.tri(pts[0], pts[1], pts[2], mat, uv=uv, color=color, smooth=smooth); return
        if n == 4:
            self.quad(pts[0], pts[1], pts[2], pts[3], mat, uv=uv, color=color, smooth=smooth); return
        for i in range(1, n - 1):
            self.tri(pts[0], pts[i], pts[i + 1], mat, uv=[uv[0], uv[i], uv[i + 1]], color=color, smooth=smooth)

    def box(self, center, size, mat, rot=None, uv_rect=None, uv_region=None, region_tile=None, color=WHITE, uv_scale=1.0, skip_faces=()):
        """Axis-aligned or rotated cuboid. uv_rect maps every face into a rect; uv_region tiles per material tile."""
        cx, cy, cz = center; sx, sy, sz = size
        R = euler_matrix(rot) if rot is not None else Matrix.Identity(3)
        c = Vector((cx, cy, cz))
        corners = []
        for dx, dy, dz in [(-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]:
            corners.append(c + R @ Vector((dx * sx * 0.5, dy * sy * 0.5, dz * sz * 0.5)))
        face_defs = [
            ("z-", (0, 3, 2, 1), (sx, sy)), ("z+", (4, 5, 6, 7), (sx, sy)),
            ("y-", (0, 1, 5, 4), (sx, sz)), ("y+", (2, 3, 7, 6), (sx, sz)),
            ("x-", (0, 4, 7, 3), (sy, sz)), ("x+", (1, 2, 6, 5), (sy, sz)),
        ]
        for fname, idx, (du, dv) in face_defs:
            if fname in skip_faces:
                continue
            pts = [corners[i] for i in idx]
            if uv_rect is not None:
                u0, v0, u1, v1 = uv_rect
                uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            elif uv_region == "iron":
                u0, v0, u1, v1 = P.IRON_REGIONS["black"]
                mu = du * uv_scale; mv = dv * uv_scale
                # keep UV inside black sub-region using modular metres
                a = (mu / P.MATERIALS["MAT_Park_Iron"]["tile"]) % 1.0; b = (mv / P.MATERIALS["MAT_Park_Iron"]["tile"]) % 1.0
                # cannot wrap across region edge on one quad; scale to fit instead (small faces)
                uv = [(u0, v0), (u0 + (u1 - u0), v0), (u0 + (u1 - u0), v1), (u0, v1)]
            else:
                t = P.MATERIALS[mat]["tile"] if mat in P.MATERIALS else 1.0
                u = du * uv_scale / t; v = dv * uv_scale / t
                uv = [(0, 0), (u, 0), (u, v), (0, v)]
            self.quad(pts[0], pts[1], pts[2], pts[3], mat, uv=uv, color=color)

    def tube(self, pts, radii, sides, mat, cap=False, tile_region=None, color=WHITE, smooth=True, uv_v_scale=1.0, phase=0.0):
        """Low-poly tube along polyline. radii scalar or list. UV wraps around and repeats along length."""
        pts = [Vector(p) for p in pts]
        if not isinstance(radii, (list, tuple)):
            radii = [radii] * len(pts)
        rings = []
        prev_b = None
        dist = 0.0
        vs = [0.0]
        for i, p in enumerate(pts):
            if i > 0:
                dist += (pts[i] - pts[i - 1]).length; vs.append(dist)
            if i == 0:
                tang = (pts[1] - pts[0]).normalized()
            elif i == len(pts) - 1:
                tang = (pts[-1] - pts[-2]).normalized()
            else:
                tang = (pts[i + 1] - pts[i - 1]).normalized()
            ref = Vector((0, 1, 0)) if abs(tang.z) > 0.85 else Vector((0, 0, 1))
            n = tang.cross(ref).normalized()
            b = tang.cross(n).normalized()
            if prev_b is not None:
                # stabilize frame
                if n.dot(prev_b) < -0.9:
                    n = -n; b = -b
            prev_b = b
            ring = []
            for j in range(sides):
                a = 2 * math.pi * j / sides + phase
                ring.append(p + (n * math.cos(a) + b * math.sin(a)) * radii[i])
            rings.append(ring)
        t = P.MATERIALS.get(mat, {}).get("tile", 1.0) if mat else 1.0
        for i in range(len(rings) - 1):
            for j in range(sides):
                j2 = (j + 1) % sides
                p00, p10, p11, p01 = rings[i][j], rings[i + 1][j], rings[i + 1][j2], rings[i][j2]
                if tile_region is not None:
                    u0, v0, u1, v1 = tile_region
                    ua = u0 + (j / sides) * (u1 - u0); ub = u0 + ((j + 1) / sides) * (u1 - u0)
                    va = v0 + ((vs[i] * uv_v_scale / 2.0) % 1.0) * (v1 - v0)
                    vb = v0 + ((vs[i + 1] * uv_v_scale / 2.0) % 1.0) * (v1 - v0)
                    # avoid wrap artifacts by not wrapping within a single segment; use continuous
                    va = v0 + (vs[i] * uv_v_scale / 2.0 % 1.0) * (v1 - v0)
                    vb = v0 + (vs[i + 1] * uv_v_scale / 2.0 % 1.0) * (v1 - v0)
                    uv = [(ua, va), (ub, va), (ub, vb), (ua, vb)]
                else:
                    ua, ub = j / sides, (j + 1) / sides
                    va, vb = vs[i] * uv_v_scale / t, vs[i + 1] * uv_v_scale / t
                    uv = [(ua, va), (ub, va), (ub, vb), (ua, vb)]
                self.quad(p00, p10, p11, p01, mat, uv=uv, color=color, smooth=smooth)
        if cap:
            for ring, p, flip in ((rings[0], pts[0], True), (rings[-1], pts[-1], False)):
                for j in range(sides):
                    j2 = (j + 1) % sides
                    # ring orientation: normal out from tube
                    if not flip:
                        self.tri(p, ring[j], ring[j2], mat, color=color)
                    else:
                        self.tri(p, ring[j2], ring[j], mat, color=color)
        return rings


def euler_matrix(rot):
    if isinstance(rot, Matrix):
        return rot.to_3x3()
    return Euler(rot, "XYZ").to_matrix()


def face_normal(pts):
    n = Vector((0, 0, 0))
    for i in range(len(pts)):
        a = Vector(pts[i]); b = Vector(pts[(i + 1) % len(pts)])
        n += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
    return n.normalized() if n.length > 1e-9 else Vector((0, 0, 1))


def project_2d(pts):
    n = face_normal(pts)
    ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
    if az >= ax and az >= ay:
        return [(p[0], p[1]) for p in pts]
    if ax >= ay:
        return [(p[1], p[2]) for p in pts]
    return [(p[0], p[2]) for p in pts]


def planar_uv(pts, mat, scale=1.0):
    t = P.MATERIALS.get(mat, {}).get("tile", 1.0) if mat else 1.0
    p2 = project_2d(pts)
    return [(q[0] * scale / t, q[1] * scale / t) for q in p2]


def transform_mb(mb, matrix):
    mb.verts = [tuple(matrix @ Vector(v)) for v in mb.verts]


# ---------------------------------------------------------------- materials
def make_materials():
    mats = {}
    for name, cfg in P.MATERIALS.items():
        old = bpy.data.materials.get(name)
        if old:
            bpy.data.materials.remove(old)
        mat = bpy.data.materials.new(name)
        mat.use_nodes = True
        nt = mat.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial"); out.location = (500, 0)
        bs = nt.nodes.new("ShaderNodeBsdfPrincipled"); bs.location = (180, 0)
        nt.links.new(bs.outputs["BSDF"], out.inputs["Surface"])
        bs.inputs["Roughness"].default_value = cfg["rough"]
        bs.inputs["Metallic"].default_value = cfg["metal"]
        tex = nt.nodes.new("ShaderNodeTexImage"); tex.location = (-460, 80)
        img = bpy.data.images.load(str(P.TEX_DIR / cfg["base"]), check_existing=True)
        img.colorspace_settings.name = "sRGB"
        tex.image = img
        tex.extension = "REPEAT"
        tex.interpolation = "Linear"
        col_out = tex.outputs["Color"]
        if cfg.get("vcol"):
            vc = nt.nodes.new("ShaderNodeVertexColor"); vc.location = (-460, -180); vc.layer_name = "Col"
            mix = nt.nodes.new("ShaderNodeMix"); mix.data_type = "RGBA"; mix.blend_type = "MULTIPLY"; mix.location = (-160, 60)
            mix.inputs["Factor"].default_value = 1.0
            nt.links.new(col_out, mix.inputs[6]); nt.links.new(vc.outputs["Color"], mix.inputs[7])
            col_out = mix.outputs[2]
        nt.links.new(col_out, bs.inputs["Base Color"])
        if cfg.get("normal"):
            ntex = nt.nodes.new("ShaderNodeTexImage"); ntex.location = (-460, -420)
            nimg = bpy.data.images.load(str(P.TEX_DIR / cfg["normal"]), check_existing=True)
            nimg.colorspace_settings.name = "Non-Color"
            ntex.image = nimg
            nmap = nt.nodes.new("ShaderNodeNormalMap"); nmap.location = (-160, -420)
            nmap.inputs["Strength"].default_value = 0.45 if name == "MAT_Park_Water" else 1.0
            nt.links.new(ntex.outputs["Color"], nmap.inputs["Color"])
            nt.links.new(nmap.outputs["Normal"], bs.inputs["Normal"])
        if cfg.get("alpha_clip"):
            # Alpha -> Math GREATER_THAN 0.5 -> Alpha : glTF exporter emits alphaMode MASK + cutoff 0.5
            gt = nt.nodes.new("ShaderNodeMath"); gt.operation = "GREATER_THAN"; gt.location = (-160, -160)
            gt.inputs[1].default_value = 0.5
            nt.links.new(tex.outputs["Alpha"], gt.inputs[0])
            nt.links.new(gt.outputs[0], bs.inputs["Alpha"])
            mat.use_backface_culling = False
            if hasattr(mat, "surface_render_method"):
                mat.surface_render_method = "DITHERED"
        else:
            mat.use_backface_culling = True
        if name == "MAT_Park_Water":
            bs.inputs["Emission Color"].default_value = (0.10, 0.20, 0.24, 1.0)
            bs.inputs["Emission Strength"].default_value = 0.12
        mat["pk_palette"] = True
        mats[name] = mat
    return mats


# ---------------------------------------------------------------- object creation
def ensure_collection(name, parent=None):
    col = bpy.data.collections.get(name)
    if col is None:
        col = bpy.data.collections.new(name)
        (parent or bpy.context.scene.collection).children.link(col)
    return col


def build_mesh_object(name, mb, collection, materials, add_uv1=True, asset=False):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(mb.verts, [], mb.faces)
    mesh.update()
    # material slots
    used = []
    for m in mb.mats:
        if m is not None and m not in used:
            used.append(m)
    for m in used:
        mesh.materials.append(materials[m])
    # UV0
    uv0 = mesh.uv_layers.new(name="UV0")
    uv_flat = []
    for fu in mb.uvs:
        for u, v in fu:
            uv_flat.extend((float(u), float(v)))
    if uv_flat:
        uv0.data.foreach_set("uv", uv_flat)
    # colours + smooth + material index
    ca = mesh.color_attributes.new(name="Col", type="FLOAT_COLOR", domain="CORNER")
    col_flat = []
    for poly, c in zip(mesh.polygons, mb.cols):
        col_flat.extend([float(c[0]), float(c[1]), float(c[2]), float(c[3])] * poly.loop_total)
    ca.data.foreach_set("color", col_flat)
    mesh.color_attributes.active_color = ca
    mesh.color_attributes.render_color_index = 0
    for poly, m, sm in zip(mesh.polygons, mb.mats, mb.smooth):
        poly.material_index = used.index(m) if m is not None else 0
        poly.use_smooth = sm
    ob = bpy.data.objects.new(name, mesh)
    collection.objects.link(ob)
    if add_uv1:
        add_lightmap_uv(ob)
    if asset:
        ob["pk_asset"] = True
    return ob


def add_lightmap_uv(ob):
    """Create UV_Lightmap packed 0-1 non-overlapping with Smart UV Project."""
    mesh = ob.data
    if mesh.uv_layers.get("UV_Lightmap") is None:
        uv1 = mesh.uv_layers.new(name="UV_Lightmap")
    else:
        uv1 = mesh.uv_layers.get("UV_Lightmap")
    prev_active = bpy.context.view_layer.objects.active
    prev_sel = list(bpy.context.selected_objects)
    try:
        bpy.ops.object.select_all(action="DESELECT")
    except Exception:
        pass
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    mesh.uv_layers.active = uv1
    try:
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        res = bpy.ops.uv.smart_project(angle_limit=1.15, island_margin=0.02, area_weight=0.0, correct_aspect=True, scale_to_bounds=False)
        try:
            bpy.ops.uv.pack_islands(margin=0.01)
        except Exception:
            pass
        bpy.ops.object.mode_set(mode="OBJECT")
    finally:
        mesh.uv_layers.active = mesh.uv_layers.get("UV0") or uv1
        ob.select_set(False)
        for o in prev_sel:
            try:
                o.select_set(True)
            except Exception:
                pass
        if prev_active:
            bpy.context.view_layer.objects.active = prev_active
    return res


def make_ucx(name_sm, idx, boxes, collection, rot=None, note=""):
    """boxes: list of (center,size) or ('/path', verts, faces). Returns UCX object."""
    mb = MB()
    if isinstance(boxes, tuple) and len(boxes) == 2 and not isinstance(boxes[0][0], (int, float)) and not isinstance(boxes[0][0], str):
        pass
    for item in boxes:
        if len(item) == 3 and isinstance(item[0], str):
            _, verts, faces = item
            base = len(mb.verts)
            mb.verts.extend([tuple(v) for v in verts])
            for f in faces:
                mb.faces.append(tuple(base + i for i in f))
                mb.uvs.append([(0, 0)] * len(f)); mb.cols.append(WHITE); mb.mats.append(None); mb.smooth.append(False)
        else:
            center, size = item[0], item[1]
            r = item[2] if len(item) > 2 else rot
            _mb_box_raw(mb, center, size, r)
    name = f"UCX_{name_sm}_{idx:02d}"
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(mb.verts, [], mb.faces)
    mesh.update()
    ob = bpy.data.objects.new(name, mesh)
    collection.objects.link(ob)
    ob["pk_collision_for"] = name_sm
    ob.display_type = "WIRE"
    ob.hide_render = True
    try:
        ob.hide_set(True)
    except Exception:
        pass
    return ob


def _mb_box_raw(mb, center, size, rot=None):
    cx, cy, cz = center; sx, sy, sz = size
    R = euler_matrix(rot) if rot is not None else Matrix.Identity(3)
    c = Vector((cx, cy, cz))
    corners = []
    for dx, dy, dz in [(-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]:
        corners.append(c + R @ Vector((dx * sx * 0.5, dy * sy * 0.5, dz * sz * 0.5)))
    for idx in [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (2, 3, 7, 6), (0, 4, 7, 3), (1, 2, 6, 5)]:
        pts = [corners[i] for i in idx]
        base = len(mb.verts)
        mb.verts.extend([tuple(p) for p in pts])
        mb.faces.append((base, base + 1, base + 2, base + 3))
        mb.uvs.append([(0, 0)] * 4); mb.cols.append(WHITE); mb.mats.append(None); mb.smooth.append(False)


def convex_hull_ucx_mesh(points):
    """Return (verts, faces) of the convex hull of 3D points using bmesh.ops.convex_hull."""
    import bmesh
    bm = bmesh.new()
    for p in points:
        bm.verts.new(p)
    bm.verts.ensure_lookup_table()
    res = bmesh.ops.convex_hull(bm, input=list(bm.verts))
    bm.verts.ensure_lookup_table()
    # delete interior geom not used by hull
    interior = [e for e in res.get("geom_interior", []) if isinstance(e, bmesh.types.BMVert)]
    if interior:
        bmesh.ops.delete(bm, geom=interior, context="VERTS")
    bm.verts.ensure_lookup_table(); bm.faces.ensure_lookup_table()
    idx = {v: i for i, v in enumerate(bm.verts)}
    verts = [tuple(v.co) for v in bm.verts]
    faces = [tuple(idx[v] for v in f.verts) for f in bm.faces]
    bm.free()
    return verts, faces


def triangle_count_mesh(mesh):
    return sum(max(1, len(p.vertices) - 2) for p in mesh.polygons)
