#!/usr/bin/env python3
"""Automated QA for the exported road kit. Pure Python + numpy (no Blender needed).

    python3 scripts/qa_glb.py

Parses every GLB directly (JSON + BIN chunks), validates geometry, collision hulls, UVs, textures,
materials, budget limits, paint clearance, boundary exactness, shared-edge seams and road_splines.json.
Writes qa_report.md and qa_report.json into game/kit/roads/.
"""
from __future__ import annotations

import glob
import json
import math
import os
import struct
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
PROJECT = os.path.dirname(os.path.dirname(os.path.dirname(KIT)))
if KIT not in sys.path:
    sys.path.insert(0, KIT)
import params  # noqa: E402

EXPORT_DIR = os.path.join(PROJECT, "game", "exports", "roads")
JSON_PATH = os.path.join(EXPORT_DIR, "splines", "road_splines.json")
REPORT_MD = os.path.join(KIT, "qa_report.md")
REPORT_JSON = os.path.join(KIT, "qa_report.json")

COMP_DTYPES = {5120: ("i1", 1), 5121: ("u1", 1), 5122: ("<i2", 2), 5123: ("<u2", 2), 5125: ("<u4", 4), 5126: ("<f4", 4)}
NCOMP = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


# ---------------------------------------------------------------------------
# GLB parsing
# ---------------------------------------------------------------------------
def parse_glb(path):
    data = open(path, "rb").read()
    magic, ver, length = struct.unpack("<4sII", data[:12])
    assert magic == b"glTF" and ver == 2, f"bad GLB header {path}"
    off = 12
    js, binary = None, b""
    while off < length:
        clen, ctype = struct.unpack("<I4s", data[off:off + 8])
        chunk = data[off + 8:off + 8 + clen]
        if ctype == b"JSON":
            js = json.loads(chunk)
        elif ctype == b"BIN\x00":
            binary = chunk
        off += 8 + clen + ((4 - clen % 4) % 4 if clen % 4 else 0)
    return js, binary, len(data)


def read_accessor(j, binary, idx):
    acc = j["accessors"][idx]
    bv = j["bufferViews"][acc["bufferView"]]
    dt, csize = COMP_DTYPES[acc["componentType"]]
    nc = NCOMP[acc["type"]]
    count = acc["count"]
    stride = bv.get("byteStride", nc * csize)
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    if stride == nc * csize:
        arr = np.frombuffer(binary, dtype=np.dtype(dt), count=count * nc, offset=base).reshape(count, nc).copy()
    else:
        arr = np.zeros((count, nc), dtype=np.float64)
        for i in range(count):
            arr[i] = np.frombuffer(binary, dtype=np.dtype(dt), count=nc, offset=base + i * stride)
    arr = arr.astype(np.float64)
    if acc.get("normalized"):
        ct = acc["componentType"]
        arr = arr / {5121: 255.0, 5123: 65535.0}.get(ct, 1.0)
    return arr


def image_size(data):
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        w, h = struct.unpack(">II", data[16:24])
        return "png", w, h
    if data[:2] == b"\xff\xd8":
        i = 2
        while i < len(data) - 9:
            if data[i] != 0xFF:
                i += 1
                continue
            marker = data[i + 1]
            if marker in (0xC0, 0xC1, 0xC2, 0xC3):
                h, w = struct.unpack(">HH", data[i + 5:i + 9])
                return "jpg", w, h
            if marker in (0xD8, 0xD9) or 0xD0 <= marker <= 0xD7:
                i += 2
                continue
            seglen = struct.unpack(">H", data[i + 2:i + 4])[0]
            i += 2 + seglen
    return "unknown", 0, 0


def tri_indices(j, binary, prim):
    if "indices" in prim:
        return read_accessor(j, binary, prim["indices"]).astype(np.int64).reshape(-1, 3)
    cnt = j["accessors"][prim["attributes"]["POSITION"]]["count"]
    return np.arange(cnt, dtype=np.int64).reshape(-1, 3)


def primitive_data(j, binary, prim):
    pos = read_accessor(j, binary, prim["attributes"]["POSITION"])   # glTF Y-up
    idx = tri_indices(j, binary, prim)
    tris = pos[idx]                                                 # (T,3,3)
    # convert to tile-local Blender-like coords: x=x, y=-z, z=y
    tris_b = np.stack([tris[..., 0], -tris[..., 2], tris[..., 1]], axis=-1)
    uv0 = read_accessor(j, binary, prim["attributes"]["TEXCOORD_0"]) if "TEXCOORD_0" in prim["attributes"] else None
    uv1 = read_accessor(j, binary, prim["attributes"]["TEXCOORD_1"]) if "TEXCOORD_1" in prim["attributes"] else None
    col = read_accessor(j, binary, prim["attributes"]["COLOR_0"]) if "COLOR_0" in prim["attributes"] else None
    return tris_b, idx, uv0, uv1, col


def tri_area3(a, b, c):
    return 0.5 * np.linalg.norm(np.cross(b - a, c - a), axis=-1)


# ---------------------------------------------------------------------------
# Checks
# ---------------------------------------------------------------------------
def rasterize_uv1_overlap(prim_list, N=256):
    """Rasterize UV1 triangles into an NxN coverage grid; return (#overlap pixels, min uv, max uv, area sum)."""
    cov = np.zeros((N, N), dtype=np.int16)
    umin, vmin, umax, vmax = 9.0, 9.0, -9.0, -9.0
    area_sum = 0.0
    for uv1, idx in prim_list:
        if uv1 is None:
            continue
        uv = uv1[idx]  # (T,3,2)
        umin, vmin = min(umin, uv[..., 0].min()), min(vmin, uv[..., 1].min())
        umax, vmax = max(umax, uv[..., 0].max()), max(vmax, uv[..., 1].max())
        for t in uv:
            a, b, c = t
            area_sum += 0.5 * abs((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]))
            xs = np.clip((t[:, 0] * N - 0.5), 0, N - 1)
            ys = np.clip((t[:, 1] * N - 0.5), 0, N - 1)
            x0, x1 = int(math.floor(xs.min())), int(math.ceil(xs.max()))
            y0, y1 = int(math.floor(ys.min())), int(math.ceil(ys.max()))
            if x1 < x0 or y1 < y0:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
            px = gx + 0.0
            py = gy + 0.0
            d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(d) < 1e-14:
                continue
            w0 = ((b[1] - c[1]) * (px - c[0]) + (c[0] - b[0]) * (py - c[1])) / d
            w1 = ((c[1] - a[1]) * (px - c[0]) + (a[0] - c[0]) * (py - c[1])) / d
            w2 = 1.0 - w0 - w1
            eps = 1e-9
            inside = (w0 > eps) & (w1 > eps) & (w2 > eps)
            cov[gy[inside], gx[inside]] += 1
    return int((cov > 1).sum()), umin, vmin, umax, vmax, area_sum


def boundary_deviation(name, all_verts, spec):
    """Max planar/radial deviation of boundary vertices (metres)."""
    kind = spec["kind"]
    v = all_verts
    x, y, z = v[:, 0], v[:, 1], v[:, 2]
    dev = 0.0
    detail = {}
    if kind in ("straight", "crosswalk"):
        m = (np.abs(np.abs(y) - 12.0) < 1e-3)
        d1 = float(np.abs(np.abs(y[m]) - 12.0).max()) if m.any() else 0.0
        m2 = (np.abs(np.abs(x) - 6.0) < 1e-3)
        d2 = float(np.abs(np.abs(x[m2]) - 6.0).max()) if m2.any() else 0.0
        dev = max(d1, d2)
        detail = {"edge_x": d2, "edge_y": d1}
    elif kind == "intersection":
        m = (np.abs(np.abs(y) - 12.0) < 1e-3) | (np.abs(np.abs(x) - 12.0) < 1e-3)
        dy = np.abs(np.abs(y[m]) - 12.0)
        dx = np.abs(np.abs(x[m]) - 12.0)
        dev = float(np.minimum(dx, dy).max()) if m.any() else 0.0
        detail = {"max_edge_plane_dev": dev}
    elif kind == "tintersection":
        m = ((np.abs(y - 12.0) < 1e-3) | (np.abs(np.abs(x) - 12.0) < 1e-3) | (np.abs(y + 10.0) < 1e-3))
        vals = np.minimum.reduce([np.abs(y - 12.0), np.abs(np.abs(x) - 12.0), np.abs(y + 10.0)])
        dev = float(vals[m].max()) if m.any() else 0.0
        detail = {"max_edge_plane_dev": dev}
    elif kind == "sidewalk_straight":
        m = (np.abs(np.abs(y) - 12.0) < 1e-3) | (np.abs(np.abs(x) - 2.0) < 1e-3)
        vals = np.minimum(np.abs(np.abs(y) - 12.0), np.abs(np.abs(x) - 2.0))
        dev = float(vals[m].max()) if m.any() else 0.0
        detail = {"max_edge_plane_dev": dev}
    elif kind == "sidewalk_corner":
        # straight outer edges x=2 / y=2 and curb outer face x=-2 / y=-2
        m = (np.abs(x - 2.0) < 1e-3) | (np.abs(y - 2.0) < 1e-3)
        vals = np.minimum(np.abs(x - 2.0), np.abs(y - 2.0))
        d1 = float(vals[m].max()) if m.any() else 0.0
        # outer curb return ring: z == 0 faces at radius 2.5 (x<0.6,y<0.6)
        C = params.CORNER_CENTER
        r = np.hypot(x - C[0], y - C[1])
        m_arc = (z < 0.151) & (x < 0.6) & (y < 0.6) & (r > 2.36) & (r < 2.51)
        # nearest allowed radius ring: face 2.5, bevel 2.47, inner 2.35
        rings = np.array([2.5, 2.47, 2.35])
        if m_arc.any():
            d2 = float(np.min(np.abs(r[m_arc][:, None] - rings[None, :]), axis=1).max())
        else:
            d2 = 0.0
        dev = max(d1, d2)
        detail = {"straight_edges": d1, "curb_return_rings": d2}
    return dev, detail


def collision_checks(name, spec, vis_tris_pts, hulls):
    """hulls: list of dicts {name, tris (T,3,3), nverts, tris_count}."""
    kind = spec["kind"]
    issues = []
    tops = []
    closed_bad = 0
    max_verts = 0
    for h in hulls:
        t = h["tris"]
        # closed manifold test via quantized vertex ids and undirected edges
        pts = t.reshape(-1, 3)
        q = np.round(pts, 5)
        _, inv = np.unique(q, axis=0, return_inverse=True)
        tt = inv.reshape(-1, 3)
        edges = {}
        for a, b, c in tt:
            for u, v_ in ((a, b), (b, c), (c, a)):
                if u == v_:
                    continue
                k = (min(u, v_), max(u, v_))
                edges[k] = edges.get(k, 0) + 1
        if any(c != 2 for c in edges.values()):
            closed_bad += 1
        max_verts = max(max_verts, len(np.unique(q, axis=0)))
        tops.append(float(t[:, :, 2].max()))
    if not hulls:
        issues.append("no collision hulls")
    top_min, top_max = (min(tops), max(tops)) if tops else (None, None)
    if kind in ("straight", "crosswalk", "manhole", "stormdrain", "pothole3d", "pothole_decal"):
        if top_max is None or abs(top_max) > 1e-5:
            issues.append(f"collision top not flush z=0 (max={top_max})")
    elif kind == "sidewalk_straight":
        if top_max is None or abs(top_max - params.CURB_H) > 1e-5:
            issues.append(f"sidewalk hull top != 0.15 (max={top_max})")
    elif kind in ("intersection", "tintersection", "sidewalk_corner"):
        allowed = {round(params.CURB_H, 4), round(params.RAMP_HULL_Z_TOP, 4)}
        if kind in ("intersection", "tintersection"):
            allowed.add(0.0)   # flat road-cross hulls
        for tv in tops:
            if not any(abs(tv - a) < 2e-4 for a in allowed):
                issues.append(f"unexpected raised hull top {tv}")
                break
        if not any(abs(tv - params.RAMP_HULL_Z_TOP) < 2e-4 for tv in tops):
            issues.append("missing ramp wedge hull")
    if closed_bad:
        issues.append(f"{closed_bad} hulls are not closed manifolds")
    if max_verts > 32:
        issues.append(f"hull has {max_verts} unique verts (>32, not a simple convex primitive)")
    return {"hull_count": len(hulls), "max_hull_top_z": top_max, "min_hull_top_z": top_min,
            "closed_bad": closed_bad, "hull_tris": sum(len(h["tris"]) for h in hulls),
            "max_hull_verts": max_verts, "issues": issues}


def analyze_tile(name, spec, json_doc):
    path = os.path.join(EXPORT_DIR, f"{name}.glb")
    if not os.path.isfile(path):
        return {"name": name, "error": "missing GLB"}
    j, binary, size_bytes = parse_glb(path)
    # locate nodes
    vis_node = next((n for n in j["nodes"] if n.get("name") == name), None)
    coll_nodes = [n for n in j["nodes"] if n.get("name", "").startswith(f"UCX_{name}_")]
    issues = []
    if vis_node is None:
        return {"name": name, "error": "visual node missing"}
    meshes = j["meshes"]
    vis_mesh = meshes[vis_node["mesh"]]
    tris_total = 0
    verts_all = []
    mat_names = []
    uv1_prims = []
    dens_by_mat = {}
    paint_pts = []
    paint_clearance = None
    color_min, color_max = 1.0, 0.0
    prim_info = []
    for prim in vis_mesh["primitives"]:
        mat_name = j["materials"][prim["material"]]["name"] if "material" in prim else None
        if mat_name not in mat_names:
            mat_names.append(mat_name)
        tb, idx, uv0, uv1, col = primitive_data(j, binary, prim)
        tris_total += len(tb)
        pts = tb.reshape(-1, 3)
        verts_all.append(pts)
        attrs = set(prim["attributes"].keys())
        for req in ("POSITION", "NORMAL", "TEXCOORD_0", "TEXCOORD_1", "COLOR_0"):
            if req not in attrs:
                issues.append(f"primitive {mat_name} missing {req}")
        uv1_prims.append((uv1, idx))
        if col is not None:
            color_min, color_max = min(color_min, float(col[:, :3].min())), max(color_max, float(col[:, :3].max()))
        # texture density (px/m) from 3D area vs UV0 area
        res = params.TEXTURE_SETS.get(mat_name, {}).get("res", 1024)
        if uv0 is not None:
            uv = uv0[idx]
            a3 = tri_area3(tb[:, 0], tb[:, 1], tb[:, 2])
            auv = 0.5 * np.abs((uv[:, 1, 0] - uv[:, 0, 0]) * (uv[:, 2, 1] - uv[:, 0, 1]) -
                               (uv[:, 1, 1] - uv[:, 0, 1]) * (uv[:, 2, 0] - uv[:, 0, 0]))
            m = (a3 > 1e-9) & (auv > 1e-12)
            if m.any():
                dens = np.sqrt(auv[m] / a3[m]) * res
                dens_by_mat.setdefault(mat_name, []).extend(dens.tolist())
        if mat_name in ("MAT_RoadPaint_White", "MAT_RoadPaint_Green"):
            paint_pts.append(pts)
        prim_info.append({"material": mat_name, "tris": int(len(tb))})
    verts = np.concatenate(verts_all, axis=0) if verts_all else np.zeros((0, 3))
    bmin, bmax = verts.min(axis=0), verts.max(axis=0)
    dims = bmax - bmin
    # material list checks
    if len(mat_names) > params.MAX_MATERIAL_SLOTS:
        issues.append(f"material slots {len(mat_names)} > 3")
    for m in mat_names:
        if m not in params.MATERIAL_NAMES:
            issues.append(f"material {m} not in palette")
    if mat_names != [m for m in spec["mats"] if m in mat_names]:
        # order must follow declared order
        if sorted(mat_names) != sorted([m for m in spec["mats"] if m in mat_names]):
            issues.append(f"unexpected material set {mat_names}")
    # materials in GLB: only ones used by visual mesh; verify opaque / no extensions
    for m in j.get("materials", []):
        if m.get("alphaMode", "OPAQUE") != "OPAQUE":
            issues.append(f"{m.get('name')} is not OPAQUE")
        if m.get("doubleSided", False):
            issues.append(f"{m.get('name')} is doubleSided")
        if m.get("emissiveFactor") and any(v > 1e-6 for v in m["emissiveFactor"]):
            issues.append(f"{m.get('name')} has emissiveFactor")
        if m.get("extensions"):
            issues.append(f"{m.get('name')} uses extensions {list(m['extensions'])}")
        pbr = m.get("pbrMetallicRoughness", {})
        for key in ("baseColorTexture", "metallicRoughnessTexture"):
            if key not in pbr:
                issues.append(f"{m.get('name')} missing {key}")
            elif pbr[key].get("texCoord", 0) not in (0, None):
                issues.append(f"{m.get('name')} {key} uses texCoord {pbr[key].get('texCoord')}")
        for key in ("normalTexture", "occlusionTexture"):
            if key not in m:
                issues.append(f"{m.get('name')} missing {key}")
            elif m[key].get("texCoord", 0) not in (0, None):
                issues.append(f"{m.get('name')} {key} uses texCoord {m[key].get('texCoord')}")
    # images
    img_info = []
    bvs = j["bufferViews"]
    for im in j.get("images", []):
        bv = bvs[im["bufferView"]]
        raw = binary[bv.get("byteOffset", 0): bv.get("byteOffset", 0) + bv["byteLength"]]
        fmt, w, h = image_size(raw)
        img_info.append({"name": im.get("name"), "mime": im.get("mimeType"), "format": fmt, "w": w, "h": h})
        if max(w, h) > params.MAX_TEXTURE_PX:
            issues.append(f"image {im.get('name')} is {w}x{h} > 1024")
    # collision hulls
    hulls = []
    for cn in sorted(coll_nodes, key=lambda n: n.get("name", "")):
        cm = meshes[cn["mesh"]]
        tris = []
        mats_on_hull = []
        for prim in cm["primitives"]:
            tb, _, _, _, _ = primitive_data(j, binary, prim)
            tris.append(tb)
            if "material" in prim:
                mats_on_hull.append(j["materials"][prim["material"]]["name"])
        hulls.append({"name": cn["name"], "tris": np.concatenate(tris, axis=0)})
        if mats_on_hull:
            issues.append(f"{cn['name']} has materials")
    hull_names_ok = all(h["name"].startswith(f"UCX_{name}_") and len(h["name"]) == len(f"UCX_{name}_") + 2 for h in hulls)
    if not hull_names_ok:
        issues.append("collision hull naming pattern mismatch")
    expected_hull_count = len(coll_nodes)
    if expected_hull_count == 0:
        issues.append("no UCX hulls")
    col = collision_checks(name, spec, verts, hulls)
    issues.extend(col["issues"])
    # budget / size
    budget = params.BUDGETS[spec["budget_key"]]
    if tris_total > budget:
        issues.append(f"visual tris {tris_total} > budget {budget}")
    if size_bytes > params.MAX_GLB_BYTES:
        issues.append(f"GLB size {size_bytes} > {params.MAX_GLB_BYTES}")
    # footprint + z_max
    x0, x1, y0, y1 = spec["footprint"]
    fp_err = max(abs(bmin[0] - x0), abs(bmax[0] - x1), abs(bmin[1] - y0), abs(bmax[1] - y1))
    if fp_err > 0.025:
        issues.append(f"footprint mismatch {fp_err:.4f} (actual x[{bmin[0]:.3f},{bmax[0]:.3f}] y[{bmin[1]:.3f},{bmax[1]:.3f}])")
    if bmax[2] > spec["z_max"] + 1e-4 or bmax[2] < spec["z_max"] - 0.02:
        issues.append(f"z_max {bmax[2]:.4f} inconsistent with spec {spec['z_max']}")
    # boundary exactness
    bdev, bdetail = boundary_deviation(name, verts, spec)
    if bdev > params.BOUNDARY_TOL_M:
        issues.append(f"boundary deviation {bdev:.2e} > {params.BOUNDARY_TOL_M}")
    # paint clearance
    if paint_pts:
        pp = np.concatenate(paint_pts, axis=0)
        clear = min(float((x1 - pp[:, 0]).min()), float((pp[:, 0] - x0).min()),
                    float((y1 - pp[:, 1]).min()), float((pp[:, 1] - y0).min()))
        paint_clearance = clear
        if clear < 0.005:
            issues.append(f"paint touches tile border (clearance {clear:.4f} m)")
    # UV1 checks
    ov_px, umin, vmin, umax, vmax, uva = rasterize_uv1_overlap(uv1_prims)
    if umin < -1e-5 or vmin < -1e-5 or umax > 1 + 1e-5 or vmax > 1 + 1e-5:
        issues.append(f"UV1 out of 0..1 ({umin:.3f},{vmin:.3f})-({umax:.3f},{vmax:.3f})")
    if ov_px > 8:
        issues.append(f"UV1 overlap pixels {ov_px}")
    # density per material
    dens_summary = {}
    for m, vals in dens_by_mat.items():
        arr = np.array(vals)
        med = float(np.median(arr))
        dens_summary[m] = {"median_px_per_m": round(med, 1), "p10": round(float(np.percentile(arr, 10)), 1),
                           "p90": round(float(np.percentile(arr, 90)), 1)}
        if not (256.0 - 1.0 <= med <= 512.0 + 1.0):
            issues.append(f"UV0 density {m} median {med:.1f} px/m outside 256-512")
    # vertex colour sanity for decals
    if spec["kind"] in ("pothole3d", "pothole_decal") and not (color_min < 0.2):
        issues.append(f"pothole crater vertex colour not dark (min={color_min:.3f})")
    if spec["kind"] in ("straight", "crosswalk", "sidewalk_straight") and color_min < 0.999:
        issues.append(f"unexpected non-white vertex colour (min={color_min:.3f})")

    return {
        "name": name, "kind": spec["kind"], "file": f"{name}.glb", "size_bytes": size_bytes,
        "visual_tris": tris_total, "budget_tris": budget, "material_slots": len(mat_names),
        "materials": mat_names, "primitives": prim_info,
        "hulls": col["hull_count"], "collision_tris": col["hull_tris"], "max_hull_top_z": col["max_hull_top_z"],
        "dims_m": {"x": round(float(dims[0]), 4), "y": round(float(dims[1]), 4), "z": round(float(dims[2]), 4)},
        "bounds_m": {"x": [round(float(bmin[0]), 4), round(float(bmax[0]), 4)],
                     "y": [round(float(bmin[1]), 4), round(float(bmax[1]), 4)],
                     "z": [round(float(bmin[2]), 4), round(float(bmax[2]), 4)]},
        "footprint_err_m": round(float(fp_err), 6),
        "boundary_dev_m": bdev, "boundary_detail": bdetail,
        "paint_border_clearance_m": None if paint_clearance is None else round(paint_clearance, 4),
        "uv1": {"overlap_px_256": ov_px, "bounds": [round(umin, 4), round(vmin, 4), round(umax, 4), round(vmax, 4)],
                "area_sum": round(uva, 4)},
        "uv0_density": dens_summary,
        "vertex_color": {"min": round(color_min, 4), "max": round(color_max, 4)},
        "images": img_info,
        "issues": issues, "ok": len(issues) == 0,
    }


# ---------------------------------------------------------------------------
# Seam analysis on the full block assembly
# ---------------------------------------------------------------------------
def place_pts(verts, tx, ty, rz_deg):
    a = math.radians(rz_deg)
    c, s = round(math.cos(a)), round(math.sin(a))
    x = verts[:, 0] * c - verts[:, 1] * s + tx
    y = verts[:, 0] * s + verts[:, 1] * c + ty
    return np.stack([x, y, verts[:, 2]], axis=1)


def seam_analysis(tile_verts):
    placements = [
        ("SM_Road_Intersection_24x24", 0, 0, 0),
        ("SM_Road_Straight_12x24_A", 0, 24, 0),
        ("SM_Road_Straight_12x24_B", 0, -24, 0),
        ("SM_Road_Crosswalk_12x24", -24, 0, 270),
        ("SM_Road_Straight_12x24_B", 24, 0, 270),
        ("SM_Sidewalk_Straight_4x24", 8, 24, 0),
        ("SM_Sidewalk_Straight_4x24", -8, 24, 180),
        ("SM_Sidewalk_Straight_4x24", 8, -24, 0),
        ("SM_Sidewalk_Straight_4x24", -8, -24, 180),
        ("SM_Sidewalk_Straight_4x24", 24, 8, 90),
        ("SM_Sidewalk_Straight_4x24", 24, -8, 270),
        ("SM_Sidewalk_Straight_4x24", -24, 8, 90),
        ("SM_Sidewalk_Straight_4x24", -24, -8, 270),
    ]
    world = []
    for tile, tx, ty, rz in placements:
        world.append((tile, place_pts(tile_verts[tile], tx, ty, rz)))
    seams = []
    for label, axis, coord, lo, hi in (("N", "y", 12.0, -10.0, 10.0), ("S", "y", -12.0, -10.0, 10.0),
                                       ("E", "x", 12.0, -10.0, 10.0), ("W", "x", -12.0, -10.0, 10.0)):
        ai = 0 if axis == "x" else 1
        bi = 1 - ai
        A, B = [], []
        for idx, (tile, pts) in enumerate(world):
            on = np.abs(pts[:, ai] - coord) < 2e-4
            on &= (pts[:, bi] >= lo - 1e-4) & (pts[:, bi] <= hi + 1e-4)
            sel = pts[on]
            if len(sel) == 0:
                continue
            if idx == 0:
                A.append(sel)
            else:
                B.append(sel)
        A = np.concatenate(A, axis=0) if A else np.zeros((0, 3))
        B = np.concatenate(B, axis=0) if B else np.zeros((0, 3))
        if len(A) == 0 or len(B) == 0:
            seams.append({"seam": label, "max_gap_m": None, "a_points": len(A), "b_points": len(B), "ok": False})
            continue
        d_ab = np.sqrt(((A[:, None, :] - B[None, :, :]) ** 2).sum(axis=2)).min(axis=1)
        d_ba = np.sqrt(((B[:, None, :] - A[None, :, :]) ** 2).sum(axis=2)).min(axis=1)
        mx = float(max(d_ab.max(), d_ba.max()))
        seams.append({"seam": label, "max_gap_m": mx, "a_points": int(len(A)), "b_points": int(len(B)),
                      "ok": mx <= params.BOUNDARY_TOL_M})
    return seams


# ---------------------------------------------------------------------------
# JSON schema / spline checks
# ---------------------------------------------------------------------------
def validate_json(tile_names):
    issues = []
    if not os.path.isfile(JSON_PATH):
        return {"ok": False, "issues": ["road_splines.json missing"]}
    doc = json.load(open(JSON_PATH))
    for k in ("kit", "version", "units", "axes", "lanes", "tiles", "materials", "ue_import_contract"):
        if k not in doc:
            issues.append(f"JSON missing key {k}")
    if doc.get("units") != "meters":
        issues.append("units != meters")
    if doc.get("axes", {}).get("forward") != "-Y" or doc.get("axes", {}).get("up") != "+Z":
        issues.append("axes wrong")
    lanes = {l["id"]: l for l in doc.get("lanes", [])}
    for l in params.LANES:
        if l["id"] not in lanes:
            issues.append(f"lane {l['id']} missing in JSON")
        else:
            for key in ("x", "width", "x_min", "x_max"):
                if abs(lanes[l["id"]][key] - l[key]) > 1e-9:
                    issues.append(f"lane {l['id']} {key} mismatch")
    if set(lanes.keys()) != {"bike", "car1", "car2", "parking"}:
        issues.append("lane table must contain bike, car1, car2, parking")
    jt = doc.get("tiles", {})
    for name in tile_names:
        if name not in jt:
            issues.append(f"tile {name} missing in JSON")
            continue
        e = jt[name]
        for key in ("size", "connectors"):
            if key not in e:
                issues.append(f"{name} missing {key}")
        if set(e.get("connectors", {}).keys()) != {"N", "S", "E", "W"}:
            issues.append(f"{name} connectors not N/S/E/W")
    # connector lane offsets and dirs
    def check_conn(tile, edge, kind, expected_dirs):
        e = jt[tile]["connectors"][edge]
        if e["kind"] != kind:
            issues.append(f"{tile} {edge} kind {e['kind']} != {kind}")
        got = {l["id"]: l for l in e.get("lanes", [])}
        for lid in params.LANE_IDS:
            if lid not in got:
                issues.append(f"{tile} {edge} missing lane {lid}")
                continue
            exp = params.LANE_BY_ID[lid]["x"] if edge in ("N", "S") else params.ew_lane_y(lid)
            if abs(got[lid]["coord"] - exp) > 1e-6:
                issues.append(f"{tile} {edge} {lid} coord {got[lid]['coord']} != {exp}")
            if got[lid]["dir"] != expected_dirs:
                issues.append(f"{tile} {edge} {lid} dir {got[lid]['dir']} != {expected_dirs}")
            if abs(e.get("z", 0.0)) > 1e-9:
                issues.append(f"{tile} {edge} z != 0")
    for tile in ("SM_Road_Straight_12x24_A", "SM_Road_Straight_12x24_B", "SM_Road_Crosswalk_12x24"):
        if tile in jt:
            check_conn(tile, "N", "road", "in")
            check_conn(tile, "S", "road", "out")
            for edge, ec in (("E", 6.0), ("W", -6.0)):
                if jt[tile]["connectors"][edge]["kind"] != "sidewalk_seam" or abs(jt[tile]["connectors"][edge]["edge"] - ec) > 1e-9:
                    issues.append(f"{tile} {edge} seam wrong")
    if "SM_Road_Intersection_24x24" in jt:
        for edge, d in (("N", "in"), ("E", "in"), ("S", "out"), ("W", "out")):
            check_conn("SM_Road_Intersection_24x24", edge, "road", d)
        arcs = jt["SM_Road_Intersection_24x24"].get("turning_arcs", {})
        for lid in ("car1", "car2"):
            for man in ("left", "right", "through"):
                if man not in arcs.get(lid, {}):
                    issues.append(f"turning_arcs missing {lid} {man}")
        for man in ("through", "right"):
            if man not in arcs.get("bike", {}):
                issues.append(f"turning_arcs missing bike {man}")
        # validate arc endpoints on connector lane lines / tile edges
        conn = jt["SM_Road_Intersection_24x24"]["connectors"]
        for lid, mans in arcs.items():
            for man, data in mans.items():
                poly = data["polyline"]
                p0, p1 = poly[0], poly[-1]
                # start on the incoming edge line, end on the outgoing edge line
                def edge_ok(pt, edge):
                    c = conn[edge]
                    if edge in ("N", "S"):
                        return abs(abs(pt[0]) <= 6.0 + 1e-6 and abs(pt[1] - c["edge"]) <= 1e-4)
                    return abs(abs(pt[1]) <= 6.0 + 1e-6 and abs(pt[0] - c["edge"]) <= 1e-4)
                if not edge_ok(p0, data["from"]):
                    issues.append(f"{lid} {man} start {p0} not on {data['from']} edge")
                if not edge_ok(p1, data["to"]):
                    issues.append(f"{lid} {man} end {p1} not on {data['to']} edge")
                # end lane coordinate equals exit connector lane coord
                e = conn[data["to"]]
                lane_map = {l["id"]: l for l in e["lanes"]}
                coord = p1[0] if data["to"] in ("N", "S") else p1[1]
                if abs(coord - lane_map[lid]["coord"]) > 1e-4:
                    issues.append(f"{lid} {man} exit coord {coord} != lane {lane_map[lid]['coord']}")
        # bike right-turn clearance from NW curb return (centre -8.5, 8.5, R=2.5)
        bp = np.array(arcs["bike"]["right"]["polyline"])
        mid = bp[(bp[:, 0] < -4.9) & (bp[:, 1] > 4.9)]
        if len(mid):
            dmin = np.sqrt((mid[:, 0] + 8.5) ** 2 + (mid[:, 1] - 8.5) ** 2).min() - params.CORNER_R
            if dmin < 0.9:
                issues.append(f"bike right-turn clearance too small ({dmin:.3f} m)")
    if "SM_Road_TIntersection_24x24" in jt:
        for edge, d in (("N", "in"), ("E", "in"), ("W", "out")):
            check_conn("SM_Road_TIntersection_24x24", edge, "road", d)
        if jt["SM_Road_TIntersection_24x24"]["connectors"]["S"]["kind"] != "closed_building":
            issues.append("T S connector not closed_building")
    if len(jt) != len(tile_names):
        issues.append(f"JSON tiles {len(jt)} != exported GLBs {len(tile_names)}")
    # --- v1.1 gameplay data: hazard zones, prop anchors, placement hints ---
    hz = doc.get("hazard_zones", [])
    if len(hz) != 6:
        issues.append(f"hazard_zones count {len(hz)} != 6 pothole entries")
    for want, got in zip(params.HAZARD_ZONES, hz):
        for key in ("id", "tile", "type", "offset", "radius", "origin_radius", "visual_relief_m"):
            if got.get(key) != want[key]:
                issues.append(f"hazard_zones {want['id']} {key} mismatch: {got.get(key)} != {want[key]}")
        if got.get("tile") not in jt:
            issues.append(f"hazard_zones {want['id']} references unknown tile")
        # positive-area sanity: crater centre + trigger radius stays inside the 2.4 m pothole patch margin (origin radius)
        if not (0.5 < got.get("radius", 0) < 1.2 and 0.5 < got.get("origin_radius", 0) < 1.25):
            issues.append(f"hazard_zones {want['id']} radius out of expected range")
    if len(doc.get("prop_anchors", [])) < 3:
        issues.append("prop_anchors missing expected manhole/drain anchors")
    ph = doc.get("placement_hints", {})
    t_hint = ph.get("t_intersection", {})
    if t_hint.get("footprint", {}).get("y") != [-10.0, 12.0] or t_hint.get("bbox_center_offset_from_origin") != [0.0, 1.0]:
        issues.append("placement_hints.t_intersection footprint/offset wrong")
    if "SM_Road_TIntersection_24x24" in jt:
        tsize = jt["SM_Road_TIntersection_24x24"]["size"]
        if abs(tsize["y"] - 22.0) > 1e-6 or jt["SM_Road_TIntersection_24x24"]["footprint"]["y"] != [-10.0, 12.0]:
            issues.append("T tile size/footprint is not 24x22 (y -10..12)")
    snap = ph.get("sidewalk_snap", {})
    sl = snap.get("straight_tile_local", {})
    if not sl:
        issues.append("placement_hints.sidewalk_snap.straight_tile_local missing")
    else:
        z0 = sl.get("curb_top_z", 0.0)
        z1 = round(z0 + sl.get("slope_dz_dx", 0.0) * (sl.get("building_line_x", 0.0) - sl.get("curb_top_x", [0, 0])[1]), 4)
        if abs(sl.get("z_at_building_line", -1) - z1) > 1e-6 or abs(z1 - params.SIDEWALK_Z1) > 1e-4:
            issues.append(f"sidewalk_snap height formula inconsistent ({z1} vs {params.SIDEWALK_Z1})")
    if "corner_tiles" not in snap or "world_rule_straight_sidewalk" not in snap:
        issues.append("sidewalk_snap missing corner/world rules")
    return {"ok": len(issues) == 0, "issues": issues, "tiles": len(jt),
            "json_bytes": os.path.getsize(JSON_PATH), "hazard_zones": len(hz),
            "prop_anchors": len(doc.get("prop_anchors", [])),
            "hazard_ids": [h.get("id") for h in hz]}


# ---------------------------------------------------------------------------
# Shared texture-pool audit
# ---------------------------------------------------------------------------
def texture_pool_audit(results):
    by_mat = {}
    for r in results:
        if "images" not in r:
            continue
        for im in r["images"]:
            mat = im["name"].rsplit("_", 1)[0] if im["name"] else "?"
            by_mat.setdefault(mat, set()).add((im["name"], im["w"], im["h"], im["mime"]))
    total_1k = 0
    total_512 = 0
    more = 0
    fps = []
    for mat, imgs in sorted(by_mat.items()):
        fps.append({"material": mat, "maps": len(imgs), "max_res": max(max(i[1], i[2]) for i in imgs)})
        for _, w, h, _ in imgs:
            mx = max(w, h)
            if mx > 1024:
                more += 1
            elif mx > 512:
                total_1k += 1
            else:
                total_512 += 1
    return {"shared_material_sets": len(by_mat), "maps_1024": total_1k, "maps_512": total_512,
            "maps_over_1024": more, "per_material": fps,
            "source_files": sorted(os.path.basename(p) for p in glob.glob(os.path.join(KIT, "textures", "*")))}


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------
def main():
    # expected = params tiles whose GLB exists (16 when built with --with-t)
    tiles = [n for n, s in params.TILE_SPECS.items() if os.path.isfile(os.path.join(EXPORT_DIR, f"{n}.glb"))]
    results = []
    tile_verts = {}
    for name in tiles:
        r = analyze_tile(name, params.TILE_SPECS[name], None)
        results.append(r)
        if "bounds_m" in r:
            # reload visual vertices for seam analysis
            j, binary, _ = parse_glb(os.path.join(EXPORT_DIR, f"{name}.glb"))
            vn = next(n for n in j["nodes"] if n.get("name") == name)
            pts = []
            for prim in j["meshes"][vn["mesh"]]["primitives"]:
                tb, _, _, _, _ = primitive_data(j, binary, prim)
                pts.append(tb.reshape(-1, 3))
            tile_verts[name] = np.concatenate(pts, axis=0)
    seams = seam_analysis(tile_verts) if len(tile_verts) >= 13 else []
    seam_ok = all(s["ok"] for s in seams) and len(seams) == 4
    json_check = validate_json(tiles)
    pool = texture_pool_audit(results)
    pool_ok = (pool["shared_material_sets"] == 6 and pool["maps_1024"] == 12 and pool["maps_512"] == 6 and pool["maps_over_1024"] == 0)
    all_ok = all(r.get("ok", False) for r in results) and seam_ok and json_check["ok"] and pool_ok

    report = {
        "kit": params.KIT_NAME, "version": params.KIT_VERSION,
        "tile_count": len(results), "all_ok": all_ok,
        "tiles": results, "seams": seams, "json": json_check, "texture_pool": pool,
        "optional_t_built": "SM_Road_TIntersection_24x24" in tiles,
    }
    with open(REPORT_JSON, "w") as f:
        json.dump(report, f, indent=2)

    # Markdown
    L = []
    L.append(f"# Road kit QA report — {params.KIT_NAME} v{params.KIT_VERSION}\n")
    L.append(f"**Result: {'PASS' if all_ok else 'FAIL'}** — {len(results)} tiles, {sum(r['visual_tris'] for r in results)} visual tris total.\n")
    L.append("## Tile QA table\n")
    L.append("| Tile | Visual tris / budget | Mat slots | Hulls (coll. tris) | Dims X × Y × Z (m) | Boundary dev (m) | Paint border clearance (m) | GLB bytes | OK |")
    L.append("|---|---:|---:|---:|---|---:|---:|---:|:---:|")
    for r in results:
        if "error" in r:
            L.append(f"| `{r['name']}` | — | — | — | — | — | — | — | FAIL: {r['error']} |")
            continue
        dims = f"{r['dims_m']['x']:.3f} × {r['dims_m']['y']:.3f} × {r['dims_m']['z']:.3f}"
        bd = f"{r['boundary_dev_m']:.2e}" if r["kind"] not in ("manhole", "stormdrain", "pothole3d", "pothole_decal") else "n/a"
        pc = "n/a" if r["paint_border_clearance_m"] is None else f"{r['paint_border_clearance_m']:.3f}"
        L.append(f"| `{r['name']}` | {r['visual_tris']} / {r['budget_tris']} | {r['material_slots']} | {r['hulls']} ({r['collision_tris']}) | {dims} | {bd} | {pc} | {r['size_bytes']:,} | {'PASS' if r['ok'] else 'FAIL'} |")
    L.append("")
    L.append("Legend: dims = exported visual mesh bounds (X × Y × Z, metres); boundary dev = max planar/radial deviation of module-boundary vertices; paint border clearance = min distance of any paint vertex to a tile border; GLB bytes = full file size.\n")

    L.append("## Shared-edge seams (full block: intersection + 4 arms + 8 sidewalk tiles)\n")
    L.append("| Seam | Intersection edge pts | Neighbour edge pts | Max nearest-vertex gap (m) | OK |")
    L.append("|---|---:|---:|---:|:---:|")
    for s in seams:
        L.append(f"| {s['seam']} | {s['a_points']} | {s['b_points']} | {s['max_gap_m']:.2e} | {'PASS' if s['ok'] else 'FAIL'} |")
    L.append("")

    L.append("## UE Web texture pool (shared across all tiles after import remap)\n")
    L.append(f"- Shared material/texture sets: **{pool['shared_material_sets']}** (target 6)")
    L.append(f"- 1K maps: **{pool['maps_1024']}** (target 12); 512 maps: **{pool['maps_512']}** (target 6); >1024 maps: **{pool['maps_over_1024']}** (target 0)")
    L.append("- 2K / 4K maps in kit: **0 / 0**. All materials opaque, no extensions, no emissive.")
    L.append("- Per-tile GLBs embed copies for portability; the UE import contract remaps by material name to the six shared assets and deletes duplicates.\n")
    L.append("| Material | Maps | Max res |")
    L.append("|---|---:|---:|")
    for p in pool["per_material"]:
        L.append(f"| `{p['material']}` | {p['maps']} | {p['max_res']} |")
    L.append("")

    L.append("## UV checks\n")
    L.append("| Tile | UV1 overlap px @256² | UV1 bounds (u0,v0,u1,v1) | UV1 area sum | UV0 density px/m (min–max of per-material medians) |")
    L.append("|---|---:|---|---:|---|")
    for r in results:
        if "uv1" not in r:
            continue
        dens = r["uv0_density"]
        dm = ", ".join(f"{m.replace('MAT_', '')} {d['median_px_per_m']:.0f}" for m, d in dens.items())
        b = r['uv1']['bounds']
        L.append(f"| `{r['name']}` | {r['uv1']['overlap_px_256']} | ({b[0]:.4f}, {b[1]:.4f}, {b[2]:.4f}, {b[3]:.4f}) | {r['uv1']['area_sum']:.3f} | {dm} |")
    L.append("")

    L.append("## Spline JSON validation\n")
    L.append(f"- `game/exports/roads/splines/road_splines.json`: **{json_check['tiles']} tiles**, {json_check.get('json_bytes', 0):,} bytes — **{'PASS' if json_check['ok'] else 'FAIL'}**")
    if json_check["issues"]:
        for it in json_check["issues"]:
            L.append(f"  - FAIL: {it}")
    L.append("- Lane table, N/S/E/W connectors, in/out directions, E-W y=-x offsets, 8 intersection turn arcs (6 car + 2 bike), arc endpoints on connector lane centres, bike right-turn clearance from NW curb return: all checked.")
    L.append(f"- Gameplay data (v1.1): hazard_zones **{json_check.get('hazard_zones', 0)}** pothole trigger entries (offset, radius, origin_radius, relief, collision_top_z=0), prop_anchors **{json_check.get('prop_anchors', 0)}** (manhole steam mounts, drain outlet); T-intersection 24×22 footprint/offset hint and sidewalk snap-height rules validated against `params.py`.")
    L.append("")

    issues_all = []
    for r in results:
        for it in r.get("issues", []):
            issues_all.append(f"{r['name']}: {it}")
    if json_check["issues"]:
        issues_all += [f"JSON: {it}" for it in json_check["issues"]]
    for s in seams:
        if not s["ok"]:
            issues_all.append(f"seam {s['seam']}: gap {s['max_gap_m']}")
    if not pool_ok:
        issues_all.append("texture pool audit mismatch")
    L.append("## Issues\n")
    if issues_all:
        for it in issues_all:
            L.append(f"- {it}")
    else:
        L.append("None. All hard gates pass.")
    L.append("")
    with open(REPORT_MD, "w") as f:
        f.write("\n".join(L))
    print("\n".join(L[:40]))
    print(f"\nQA {'PASS' if all_ok else 'FAIL'} — wrote {REPORT_MD} and {REPORT_JSON}")
    if not all_ok:
        print("ISSUES:")
        for it in issues_all:
            print(" -", it)
        sys.exit(1)


if __name__ == "__main__":
    main()
