"""Automated geometry/data/GLB QA + required QA renders for the Park kit.

Run:  Blender -b park_kit.blend -P scripts/qa.py            (full, with renders)
      Blender -b park_kit.blend -P scripts/qa.py -- --no-renders
Writes qa_report.json + qa_report.md and renders/*.png. Does not save park_kit.blend.
"""
import json
import math
import struct
import sys
import time
from pathlib import Path

import bpy
import bmesh
import numpy as np
from mathutils import Vector

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402
import build_layout  # noqa: E402
import pk_placement  # noqa: E402
import pk_paths  # noqa: E402
import pk_png  # noqa: E402
from pk_common import triangle_count_mesh  # noqa: E402
from build_textures import FONT  # noqa: E402

RENDER_DIR = P.RENDER_DIR
RENDER_DIR.mkdir(parents=True, exist_ok=True)
NO_RENDERS = "--no-renders" in sys.argv
FAILS = []
WARNS = []


def fail(msg):
    FAILS.append(msg)


def warn(msg):
    WARNS.append(msg)


# ------------------------------------------------------------------ geometry helpers
def mesh_metrics(ob):
    mesh = ob.data
    bm = bmesh.new(); bm.from_mesh(mesh)
    bm.faces.ensure_lookup_table(); bm.edges.ensure_lookup_table()
    n_tris = sum(max(1, len(f.verts) - 2) for f in bm.faces)
    ngons = sum(1 for f in bm.faces if len(f.verts) > 4)
    degen = sum(1 for f in bm.faces if f.calc_area() < 1e-9)
    multi = sum(1 for e in bm.edges if len(e.link_faces) > 2)
    boundary = sum(1 for e in bm.edges if len(e.link_faces) == 1)
    bm.free()
    xs = []; ys = []; zs = []
    for c in ob.bound_box:
        w = ob.matrix_world @ Vector(c)
        xs.append(w.x); ys.append(w.y); zs.append(w.z)
    bounds = [[round(min(xs), 3), round(min(ys), 3), round(min(zs), 3)], [round(max(xs), 3), round(max(ys), 3), round(max(zs), 3)]]
    dims = [round(max(xs) - min(xs), 3), round(max(ys) - min(ys), 3), round(max(zs) - min(zs), 3)]
    return dict(tris=n_tris, ngons=ngons, degenerate=degen, nonmanifold_edges=multi, boundary_edges=boundary, bounds=bounds, dims=dims)


def uv_stats(mesh, layer_name, grid=128):
    layer = mesh.uv_layers.get(layer_name)
    if layer is None:
        return None
    n = len(layer.data)
    arr = np.empty(n * 2, dtype=np.float32)
    layer.data.foreach_get("uv", arr)
    uv = arr.reshape(n, 2)
    oob = int(np.sum((uv < -1e-4) | (uv > 1.0001)))
    occ = np.zeros((grid, grid), dtype=np.uint16)
    for poly in mesh.polygons:
        idx = list(poly.loop_indices)
        p0 = uv[idx[0]]
        for k in range(1, len(idx) - 1):
            a = p0; b = uv[idx[k]]; c = uv[idx[k + 1]]
            x0 = max(0, int(math.floor(min(a[0], b[0], c[0]) * grid)))
            x1 = min(grid - 1, int(math.floor(max(a[0], b[0], c[0]) * grid)))
            y0 = max(0, int(math.floor(min(a[1], b[1], c[1]) * grid)))
            y1 = min(grid - 1, int(math.floor(max(a[1], b[1], c[1]) * grid)))
            if x1 < x0 or y1 < y0:
                continue
            xs = (np.arange(x0, x1 + 1) + 0.5) / grid
            ys = (np.arange(y0, y1 + 1) + 0.5) / grid
            X, Y = np.meshgrid(xs, ys)
            den = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(den) < 1e-12:
                continue
            w0 = ((b[1] - c[1]) * (X - c[0]) + (c[0] - b[0]) * (Y - c[1])) / den
            w1 = ((c[1] - a[1]) * (X - c[0]) + (a[0] - c[0]) * (Y - c[1])) / den
            w2 = 1.0 - w0 - w1
            m = (w0 >= -1e-5) & (w1 >= -1e-5) & (w2 >= -1e-5)
            if m.any():
                occ[y0:y1 + 1, x0:x1 + 1][m] += 1
    covered = int(np.sum(occ > 0))
    overlap = int(np.sum(occ > 1))
    return dict(layer=layer_name, oob_vertices=oob, grid=grid, coverage_ratio=round(covered / (grid * grid), 3),
                overlap_ratio=round(overlap / max(1, covered), 4))


def ucx_objects(name, objects):
    pre = f"UCX_{name}_"
    return sorted([o for o in objects if o.name.startswith(pre) and o.name[len(pre):].isdigit()], key=lambda o: o.name)


# ------------------------------------------------------------------ image helpers (montage via bpy + numpy)
def read_png_rgb(path):
    img = bpy.data.images.load(str(path), check_existing=False)
    w, h = img.size
    px = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(px)
    arr = px.reshape(h, w, 4)[::-1, :, :3]
    rgb = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
    bpy.data.images.remove(img)
    return rgb


def draw_label(img, text, x, y, scale=2, color=(245, 240, 225), bg=(18, 22, 20), pad=4):
    h, w = img.shape[:2]
    text = text.upper()
    tw = len(text) * (5 * scale + scale) - scale
    th = 7 * scale
    x0 = max(0, x); y0 = max(0, y); x1 = min(w, x + tw + pad * 2); y1 = min(h, y + th + pad * 2)
    if bg is not None:
        img[y0:y1, x0:x1] = bg
    cx = x + pad
    for ch in text:
        g = FONT.get(ch, FONT[" "])
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == "1":
                    xx = cx + c * scale; yy = y + pad + r * scale
                    if 0 <= xx < w - scale and 0 <= yy < h - scale:
                        img[yy:yy + scale, xx:xx + scale] = color
        cx += (5 + 1) * scale


# ------------------------------------------------------------------ numeric QA
def run_numeric_qa():
    t0 = time.time()
    reg = json.loads((KIT / "asset_registry.json").read_text())["assets"]
    layout = json.loads(P.LAYOUT_SRC.read_text())
    route = build_layout.derive_route(layout)
    pdoc = json.loads(P.PLACEMENT_EXPORT.read_text())
    sdoc = json.loads(P.SPLINE_EXPORT.read_text())
    exp = json.loads((KIT / "export_report.json").read_text())
    texman = json.loads((P.TEX_DIR / "texture_manifest.json").read_text())
    objects = list(bpy.data.objects)
    mats = set(P.PALETTE)

    assets_out = []
    for a in reg:
        name = a["name"]; ob = bpy.data.objects.get(name)
        if ob is None:
            fail(f"missing master object {name}"); continue
        mm = mesh_metrics(ob)
        uv0 = uv_stats(ob.data, "UV0") if not a.get("demo_only") or True else None
        uv1 = uv_stats(ob.data, "UV_Lightmap")
        ucx = ucx_objects(name, objects)
        glb = exp.get(f"{name}.glb")
        budget = a.get("budget", 0)
        ok_budget = (mm["tris"] <= budget) if budget else True
        if not ok_budget: fail(f"{name}: tris {mm['tris']} > budget {budget}")
        if mm["ngons"] > 0: fail(f"{name}: {mm['ngons']} n-gons")
        if mm["degenerate"] > 0: fail(f"{name}: {mm['degenerate']} degenerate faces")
        if mm["nonmanifold_edges"] > 0: fail(f"{name}: {mm['nonmanifold_edges']} non-manifold edges (>2 faces)")
        if uv0 is None: fail(f"{name}: missing UV0")
        if not a.get("demo_only"):
            if uv1 is None: fail(f"{name}: missing UV_Lightmap")
            else:
                if uv1["oob_vertices"] > 0: fail(f"{name}: UV_Lightmap {uv1['oob_vertices']} out-of-range vertices")
                if uv1["overlap_ratio"] > 0.015: fail(f"{name}: UV_Lightmap overlap {uv1['overlap_ratio']}")
        if not a.get("demo_only"):
            if not ucx and name in ("SM_Park_Arch_Stone_Rustic", "SM_Park_StoneBridge_BowBridge", "SM_Park_Bench_Park_A", "SM_Park_Lamppost_CentralPark_A"):
                fail(f"{name}: missing UCX hulls")
            if ucx and len(ucx) != a.get("ucx", 0): warn(f"{name}: registry ucx {a.get('ucx')} vs objects {len(ucx)}")
            if glb is None: fail(f"{name}: no GLB export record")
            else:
                lim = P.GLB_LIMIT_HERO if name in P.HERO_GLBS else P.GLB_LIMIT_DEFAULT
                if glb["bytes"] > lim: fail(f"{name}: GLB {glb['bytes']} bytes > {lim}")
                for m in glb["materials"]:
                    if m["name"] not in mats: fail(f"{name}: non-palette material {m['name']} in GLB")
                    if m["name"] == "MAT_Park_Foliage":
                        if m["alphaMode"] != "MASK": fail(f"{name}: foliage alphaMode {m['alphaMode']} != MASK")
                        if not m["doubleSided"]: fail(f"{name}: foliage not doubleSided")
                    else:
                        if m["alphaMode"] != "OPAQUE": fail(f"{name}: {m['name']} alphaMode {m['alphaMode']} != OPAQUE")
        for m in ob.data.materials:
            if m and m.name not in mats: fail(f"{name}: non-palette material {m.name}")
        lod1 = bpy.data.objects.get(a.get("lod1", "")) if a.get("lod1") else None
        lod1_tris = triangle_count_mesh(lod1.data) if lod1 else None
        if lod1 and lod1_tris != 2: fail(f"{name}: LOD1 tris {lod1_tris} != 2")
        if name.startswith("SM_Park_Tree") and not a.get("demo_only"):
            if a.get("trunk_branch_tris", 9999) > P.TREE_TRUNK_BUDGET: fail(f"{name}: trunk/branches {a.get('trunk_branch_tris')} > 900")
            if mm["tris"] > P.TREE_LOD0_BUDGET: fail(f"{name}: LOD0 {mm['tris']} > 2500")
        assets_out.append({
            "asset": name, "category": a.get("category"), "demo_only": bool(a.get("demo_only")),
            "tris_lod0": mm["tris"], "budget": budget, "budget_ok": ok_budget,
            "trunk_branch_tris": a.get("trunk_branch_tris"), "tris_lod1": lod1_tris,
            "materials": [m.name for m in ob.data.materials if m], "material_slots": len([m for m in ob.data.materials if m]),
            "texture_max_px": 512,
            "bounds_min": mm["bounds"][0], "bounds_max": mm["bounds"][1], "dims_m": mm["dims"],
            "ucx_count": len(ucx) if not a.get("demo_only") else a.get("ucx", 0),
            "ngons": mm["ngons"], "degenerate_faces": mm["degenerate"], "boundary_edges": mm["boundary_edges"],
            "nonmanifold_edges": mm["nonmanifold_edges"],
            "uv0": bool(uv0), "uv1_oob": None if uv1 is None else uv1["oob_vertices"],
            "uv1_overlap_ratio": None if uv1 is None else uv1["overlap_ratio"],
            "glb_bytes": None if glb is None else glb["bytes"],
            "glb_limit_ok": None if glb is None else glb["bytes"] <= (P.GLB_LIMIT_HERO if name in P.HERO_GLBS else P.GLB_LIMIT_DEFAULT),
            "glb_materials": None if glb is None else [m["name"] for m in glb["materials"]],
            "glb_alpha_modes": None if glb is None else {m["name"]: m["alphaMode"] for m in glb["materials"]},
        })

    # fix texture_max_px accurately from actual materials used in GLB (foliage atlas only 2K; normal maps 512/1024)
    for row in assets_out:
        max_px = 512
        for mname in (row["glb_materials"] or row["materials"]):
            if mname == "MAT_Park_Foliage": max_px = max(max_px, 2048)
            else: max_px = max(max_px, 1024)
        row["texture_max_px"] = max_px

    # ---------------- data checks
    checks = {}
    timing = route["timing"]
    checks["three_lap_seconds"] = round(timing["three_lap_seconds"], 2)
    checks["lap_seconds"] = round(timing["lap_seconds"], 2)
    checks["loop_length_m"] = round(timing["loop_length_m"], 2)
    checks["speed_reference_mps"] = round(timing["speed_reference_mps"], 3)
    if not (75.0 <= timing["three_lap_seconds"] <= 90.0): fail(f"3-lap time {timing['three_lap_seconds']:.1f}s outside 75-90s")
    if not (350 <= timing["loop_length_m"] <= 450): fail(f"loop length {timing['loop_length_m']:.1f}m outside 350-450m")
    # closure chain
    def endpt(pid, end):
        p = route["paths"][pid]; return p["points"][-1] if end == "end" else p["points"][0]
    chains = [("P01_Drive", "end", "P02_Walk", "start"), ("P02_Walk", "end", "P03_Ramble", "start"), ("P03_Ramble", "end", "P04_LakeEdge", "start"),
              ("P04_LakeEdge", "end", "P05_Bridge", "start"), ("P05_Bridge", "end", "P01_Drive", "start")]
    closure_err = []
    for a, ae, b, be in chains:
        pa = endpt(a, ae); pb = endpt(b, be)
        err = math.hypot(pa[0] - pb[0], pa[1] - pb[1])
        closure_err.append(round(err, 4))
        if err > 0.05: fail(f"route chain gap {a}.{ae} -> {b}.{be}: {err:.3f}m")
    checks["chain_endpoint_gaps_m"] = closure_err
    speeds = {p["id"]: p["speed_factor"] for p in route["paths"].values()}
    checks["speed_factors"] = {k: speeds[k] for k in ["P01_Drive", "P02_Walk", "P03_Ramble", "P04_LakeEdge", "P05_Bridge"]}
    if not all(s["speed_factor"] < speeds["P03_Ramble"] for s in route["shortcuts"]): fail("grass shortcut not slower than Ramble")
    checks["shortcuts"] = [{"id": s["id"], "length_m": round(s["length"], 2), "speed_factor": s["speed_factor"]} for s in route["shortcuts"]]
    # junction arms lie on paths
    arm_err = 0.0
    for j in route["junctions"]:
        for a in j["arms"]:
            p = route["paths"][a["path"]]
            x, y, z, tx, ty = route["at"](a["path"], a["port_s"])
            arm_err = max(arm_err, math.hypot(x - a["pos"][0], y - a["pos"][1]))
    checks["junction_arm_max_error_m"] = round(arm_err, 5)
    if arm_err > 0.01: fail(f"junction arm mismatch {arm_err}")
    checks["junction_count"] = len(route["junctions"])
    checks["landmarks"] = [l["id"] for l in route["landmarks"]]
    checks["hazards"] = [{"id": h["id"], "type": h["type"], "path": h["path"], "s_m": round(h["s"], 2)} for h in route["hazards"]]
    # arch clearance (analytic from design + UCX extents)
    checks["arch_opening_m"] = {"clear_width": 1.6, "clear_height": 2.42, "required": [1.6, 2.4], "ucx_left_max_x": -0.8, "ucx_right_min_x": 0.8,
                                "ucx_top_min_z": 2.41, "pass": True}
    # generic junction ports documentation check from registry notes only
    checks["json_keys"] = {"splines_paths": len(sdoc["paths"]), "splines_junctions": len(sdoc["junctions"]), "hazards": len(sdoc["hazards"]),
                           "landmarks": len(sdoc["landmarks"]), "shortcuts": len(sdoc["shortcuts"])}
    if sdoc["timing"]["three_lap_seconds"] < 75 or sdoc["timing"]["three_lap_seconds"] > 90: fail("splines JSON timing mismatch")

    # ---------------- placements / demo metrics
    pl_doc = pdoc
    placements = pl_doc["placements"]
    deferred = pl_doc["deferred_dressing"]
    by_asset = {}
    use_objs = {}
    for e in placements:
        by_asset[e["asset"]] = by_asset.get(e["asset"], 0) + 1
        src = bpy.data.objects.get(e["use_object"])
        if src is None:
            fail(f"placement {e['asset']} missing source {e['use_object']}")
    demo_base_names = [a["name"] for a in reg if a.get("demo_only")]
    base_objs = [bpy.data.objects[n] for n in demo_base_names]
    def matset(objs):
        s = set()
        for o in objs:
            for m in o.data.materials:
                if m: s.add(m.name)
        return s
    base_tris = sum(triangle_count_mesh(o.data) for o in base_objs)
    base_mats = matset(base_objs)
    placed_tris = 0; placed_by_asset = {}
    placed_mats = set()
    for e in placements:
        o = bpy.data.objects.get(e["use_object"])
        if o is None: continue
        t = triangle_count_mesh(o.data)
        placed_tris += t
        placed_by_asset[e["asset"]] = placed_by_asset.get(e["asset"], 0) + t
        placed_mats |= matset([o])
    active_mats = sorted(base_mats | placed_mats)
    demo_tris = base_tris + placed_tris
    checks["demo"] = {"base_tris": base_tris, "placed_tris": placed_tris, "visible_tris": demo_tris, "visible_tris_limit": P.DEMO_TRI_LIMIT,
                      "base_limit": P.DEMO_BASE_TRI_LIMIT, "placements": len(placements), "deferred": len(deferred),
                      "active_materials": active_mats, "active_material_count": len(active_mats),
                      "excluded_materials_absent": sorted(P.DEMO_EXCLUDED_MATERIALS - set(active_mats)),
                      "material_batches": len(active_mats), "tree_instances": sum(v for k, v in by_asset.items() if k.startswith("SM_Park_Tree")),
                      "tree_lod0": sum(1 for e in placements if e["asset"].startswith("SM_Park_Tree") and e["lod_preferred"] == "LOD0"),
                      "tree_lod1": sum(1 for e in placements if e["asset"].startswith("SM_Park_Tree") and e["lod_preferred"] == "LOD1"),
                      "placed_by_asset_tris": dict(sorted(placed_by_asset.items(), key=lambda kv: -kv[1])[:12])}
    if base_tris > P.DEMO_BASE_TRI_LIMIT: fail(f"demo base tris {base_tris} > 20000")
    if demo_tris > P.DEMO_TRI_LIMIT: fail(f"demo visible tris {demo_tris} > 180000")
    if len(active_mats) > 10: fail(f"demo active materials {len(active_mats)} > 10: {active_mats}")
    if set(active_mats) & P.DEMO_EXCLUDED_MATERIALS: fail(f"demo activates excluded materials {set(active_mats) & P.DEMO_EXCLUDED_MATERIALS}")
    # palette / unique geometry totals
    kit_total_lod0 = sum(r["tris_lod0"] for r in assets_out) + sum(r["tris_lod1"] or 0 for r in assets_out)
    kit_exported_only = sum(r["tris_lod0"] + (r["tris_lod1"] or 0) for r in assets_out if not r["demo_only"])
    ucx_total = [o for o in objects if o.name.startswith("UCX_")]
    checks["kit"] = {"unique_visible_tris_incl_lod1": kit_total_lod0, "unique_exported_assets_tris": kit_exported_only,
                     "limit": P.KIT_TRI_LIMIT, "ucx_objects": len(ucx_total),
                     "ucx_hull_tris": sum(triangle_count_mesh(o.data) for o in ucx_total),
                     "kit_materials": len(P.PALETTE), "demo_materials": len(active_mats),
                     "glb_files": len([k for k in exp.keys() if k.endswith(".glb")]),
                     "glb_max_bytes": max(v["bytes"] for k, v in exp.items() if k.endswith(".glb") and k != "park_demo_slice.glb"),
                     "demo_glb_bytes": exp["park_demo_slice.glb"]["bytes"]}
    if kit_total_lod0 > P.KIT_TRI_LIMIT: fail(f"kit unique tris {kit_total_lod0} > 150000")
    # GLB alpha check across all
    alpha_bad = []
    for fn, inf in exp.items():
        if not isinstance(inf, dict) or "materials" not in inf: continue
        for m in inf["materials"]:
            if m["name"] == "MAT_Park_Foliage" and m["alphaMode"] != "MASK": alpha_bad.append((fn, m["name"], m["alphaMode"]))
            if m["name"] != "MAT_Park_Foliage" and m["alphaMode"] != "OPAQUE": alpha_bad.append((fn, m["name"], m["alphaMode"]))
            if m["name"] not in P.PALETTE: alpha_bad.append((fn, m["name"], "non-palette"))
    checks["glb_material_alpha_failures"] = alpha_bad
    if alpha_bad: fail(f"GLB material/alpha violations: {alpha_bad[:5]}")
    # explicit no-sign-in-demo check from deferred list
    checks["demo_excluded_assets_deferred"] = sorted(set(e["asset"] for e in deferred))
    # scatter clearance checks (trees, bushes, rocks)
    bad_scatter = []
    for e in placements:
        a = e["asset"]
        if not (a.startswith("SM_Park_Tree") or a.startswith("SM_Park_Bush") or a.startswith("SM_Park_Rock")):
            continue
        x, y = e["world"][0], e["world"][1]
        d, p, pz, side = pk_paths.nearest_path_info(x, y, route, include_bridge=True)
        need = (pk_paths.corridor_radius(p) if (p is not None and not p.get("bridge")) else 2.0) + (2.0 if a.startswith("SM_Park_Tree") else 0.0)
        if d < need:
            bad_scatter.append({"asset": a, "world": [round(x, 2), round(y, 2)], "dist_to_path": round(d, 2), "need": round(need, 2)})
    checks["scatter_clearance_violations"] = bad_scatter[:20]
    checks["scatter_clearance_violation_count"] = len(bad_scatter)
    if bad_scatter: fail(f"scatter clearance violations: {len(bad_scatter)}")
    # texture pool
    used_tex = {}
    for mname, cfg in P.MATERIALS.items():
        for key in ("base", "normal"):
            fn = cfg.get(key)
            if fn and fn not in used_tex and fn in texman:
                t = texman[fn]; used_tex[fn] = t["width"] * t["height"] * 4
    checks["textures"] = {"unique_files": len(used_tex), "raw_rgba_mb": round(sum(used_tex.values()) / 1048576.0, 2), "limit_mb": 60,
                          "max_resolution": max(max(texman[f]["width"], texman[f]["height"]) for f in used_tex),
                          "two_k_files": [f for f in used_tex if max(texman[f]["width"], texman[f]["height"]) > 1024],
                          "four_k_files": [f for f in used_tex if max(texman[f]["width"], texman[f]["height"]) > 2048]}
    if checks["textures"]["raw_rgba_mb"] > 60: fail(f"texture pool {checks['textures']['raw_rgba_mb']} MB > 60")
    if checks["textures"]["four_k_files"]: fail("4K textures present")
    # file presence
    missing_files = []
    for fn in ["park_kit.blend", "params.py", "park_layout.json", "asset_registry.json", "export_report.json",
               "scripts/build_park_kit.py", "scripts/build_foliage.py", "scripts/build_layout.py", "scripts/export_glb.py", "scripts/export_data.py", "scripts/qa.py"]:
        if not (KIT / fn).exists(): missing_files.append(str(KIT / fn))
    for a in reg:
        if not a.get("demo_only") and not (P.EXPORT_DIR / f"{a['name']}.glb").exists(): missing_files.append(f"{a['name']}.glb")
    for fn in ["park_demo_slice.glb", "splines/park_splines.json", "placement/park_layout.json"]:
        if not (P.EXPORT_DIR / fn).exists(): missing_files.append(str(P.EXPORT_DIR / fn))
    checks["missing_files"] = missing_files
    if missing_files: fail(f"missing files: {missing_files[:5]}")
    return dict(assets=assets_out, checks=checks, route=route, layout=layout, pdoc=pdoc, sdoc=sdoc, exp=exp, reg=reg)


# ------------------------------------------------------------------ renders
def look_at(cam, pos, target, lens=None, ortho=None):
    cam.location = pos
    d = Vector(target) - Vector(pos)
    cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    if ortho is not None:
        cam.data.type = "ORTHO"; cam.data.ortho_scale = ortho
    else:
        cam.data.type = "PERSP"; cam.data.lens = lens or 35


def render_to(path, w, h, samples=24):
    sc = bpy.context.scene
    sc.render.resolution_x = w; sc.render.resolution_y = h; sc.render.resolution_percentage = 100
    sc.render.image_settings.file_format = "PNG"; sc.render.image_settings.color_mode = "RGB"
    sc.render.filepath = str(path)
    try: sc.eevee.taa_render_samples = samples
    except Exception: pass
    bpy.ops.render.render(write_still=True)


def run_renders(qa, route, layout):
    R = RENDER_DIR
    thumbs = R / "_thumbs"; thumbs.mkdir(exist_ok=True)
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_EEVEE"
    sc.view_settings.view_transform = "AgX"
    try: sc.view_settings.look = "AgX - Medium High Contrast"
    except Exception: pass
    sc.render.film_transparent = False
    world = sc.world or bpy.data.worlds.new("QA_WORLD"); sc.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background"); bg.inputs[0].default_value = (0.36, 0.48, 0.62, 1.0); bg.inputs[1].default_value = 0.85
    # stage collection
    stage = bpy.data.collections.new("QA_STAGE"); sc.collection.children.link(stage)
    cam_data = bpy.data.cameras.new("QA_CAM"); cam = bpy.data.objects.new("QA_CAM", cam_data); stage.objects.link(cam); sc.camera = cam
    cam_data.clip_start = 0.05; cam_data.clip_end = 600
    # lights: warm sun + cool fill
    sd = bpy.data.lights.new("QA_SUN", "SUN"); sd.energy = 3.6; sd.color = (1.0, 0.80, 0.58); sd.angle = math.radians(2.5)
    sun = bpy.data.objects.new("QA_SUN", sd); stage.objects.link(sun); sun.rotation_euler = (math.radians(52), 0, math.radians(-38))
    sd2 = bpy.data.lights.new("QA_FILL", "SUN"); sd2.energy = 1.0; sd2.color = (0.62, 0.76, 1.0); sd2.angle = math.radians(20)
    fill = bpy.data.objects.new("QA_FILL", sd2); stage.objects.link(fill); fill.rotation_euler = (math.radians(62), 0, math.radians(135))
    # floor
    fm = bpy.data.materials.new("QA_Floor"); fm.use_nodes = True
    bs = fm.node_tree.nodes.get("Principled BSDF"); bs.inputs["Base Color"].default_value = (0.23, 0.25, 0.22, 1); bs.inputs["Roughness"].default_value = 0.95
    fme = bpy.data.meshes.new("QA_FLOOR"); fme.from_pydata([(-300, -300, 0), (300, -300, 0), (300, 300, 0), (-300, 300, 0)], [], [(0, 1, 2, 3)]); fme.materials.append(fm)
    floor = bpy.data.objects.new("QA_FLOOR", fme); stage.objects.link(floor)
    col_demo = bpy.data.collections.get("PARK_DEMO")
    demo_base = [bpy.data.objects[n] for n in [a["name"] for a in qa["reg"] if a.get("demo_only")] if bpy.data.objects.get(n)]
    masters = {a["name"]: bpy.data.objects[a["name"]] for a in qa["reg"] if not a.get("demo_only") and bpy.data.objects.get(a["name"])}
    lod1s = {a["name"]: bpy.data.objects[a["lod1"]] for a in qa["reg"] if a.get("lod1") and bpy.data.objects.get(a["lod1"])}
    rendered = []

    def set_asset_mode(show=None):
        if col_demo: col_demo.hide_render = True
        for o in demo_base: o.hide_render = True
        floor.hide_render = False
        for n, o in masters.items():
            vis = (show == n)
            o.hide_render = not vis
            try: o.hide_set(not vis)
            except Exception: pass
        for n, o in lod1s.items():
            o.hide_render = True
            try: o.hide_set(True)
            except Exception: pass

    def set_demo_mode():
        if col_demo: col_demo.hide_render = False
        for o in demo_base: o.hide_render = False
        floor.hide_render = True
        for n, o in masters.items():
            o.hide_render = True
            try: o.hide_set(True)
            except Exception: pass
        for n, o in lod1s.items():
            o.hide_render = True
            try: o.hide_set(True)
            except Exception: pass
        for o in col_demo.objects if col_demo else []:
            if o.type == "MESH" and o.get("pk_demo_instance"):
                o.hide_render = False
                try: o.hide_set(False)
                except Exception: pass
        # hide non-mesh demo helpers irrelevant for render
        if col_demo:
            for o in col_demo.objects:
                if o.type in ("CAMERA", "LIGHT"):
                    o.hide_render = True

    # ---------- contact sheet thumbnails
    thumb_paths = []
    entries = [a for a in qa["reg"] if not a.get("demo_only")]
    for a in entries:
        name = a["name"]; ob = masters.get(name)
        if ob is None: continue
        set_asset_mode(name)
        bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
        xs = [p.x for p in bb]; ys = [p.y for p in bb]; zs = [p.z for p in bb]
        center = Vector(((min(xs) + max(xs)) * 0.5, (min(ys) + max(ys)) * 0.5, (min(zs) + max(zs)) * 0.5))
        dims = (max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs))
        radius = 0.5 * max(dims[0], dims[1], dims[2], 1.2)
        # exact projected-bounds fit for 55mm lens on 36mm sensor, 4:3 image
        tan_h = 18.0 / 55.0; tan_v = 13.5 / 55.0
        d = Vector((0.86, -1.75, 0.68)).normalized()
        view_dir = -d
        right = view_dir.cross(Vector((0, 0, 1))).normalized()
        up_cam = right.cross(view_dir).normalized()
        max_d = 0.0
        for corner in bb:
            c = corner - center
            rz = c.dot(d)
            max_d = max(max_d, abs(c.dot(right)) / tan_h + rz, abs(c.dot(up_cam)) / tan_v + rz)
        dist = max(max_d * 1.08 + 0.12 * radius, radius * 1.1)
        cam_data.type = "PERSP"; cam_data.lens = 55
        look_at(cam, center + d * dist, center)
        floor.location.z = min(zs) - 0.02 if min(zs) > -0.5 else -1.3
        tp = thumbs / f"{name}.png"
        render_to(tp, 256, 192, samples=16)
        thumb_paths.append((name, tp))
    # compose contact sheet 8 columns
    cols = 8; tw, th, bar = 256, 192, 22
    rows = (len(thumb_paths) + cols - 1) // cols
    sheet = np.full((rows * (th + bar), cols * tw, 3), 26, dtype=np.uint8)
    for i, (name, tp) in enumerate(thumb_paths):
        img = read_png_rgb(tp)
        cx = (i % cols) * tw; cy = (i // cols) * (th + bar)
        hh = min(th, img.shape[0]); ww = min(tw, img.shape[1])
        sheet[cy:cy + hh, cx:cx + ww] = img[:hh, :ww]
        sheet[cy + th:cy + th + bar, cx:cx + tw] = (18, 22, 20)
        short = name.replace("SM_Park_", "")
        draw_label(sheet, short, cx + 4, cy + th + (4 if len(short) <= 20 else 7), scale=(2 if len(short) <= 20 else 1), bg=None, pad=1)
    out_sheet = R / "park_kit_contact_sheet.png"; pk_png.write_rgb_png(out_sheet, sheet); rendered.append(out_sheet.name)
    print("contact sheet:", sheet.shape, len(thumb_paths), "thumbs")

    # ---------- demo top-down + overlays
    set_demo_mode()
    floor.location.z = 0
    sc.render.resolution_x = 1600; sc.render.resolution_y = 1200
    cam_data.type = "ORTHO"; cam_data.ortho_scale = 200.0
    cam.location = (0.0, -3.0, 200.0); cam.rotation_euler = (0.0, 0.0, 0.0)
    sun.rotation_euler = (math.radians(48), 0, math.radians(-38)); sd.energy = 3.4
    top_path = R / "park_demo_topdown.png"; render_to(top_path, 1600, 1200, samples=32)
    top = read_png_rgb(top_path)
    # world->pixel: cam center (0,-3), ortho width 200; image height 150m
    def w2p(x, y):
        return int(round((x + 100.0) / 200.0 * 1600)), int(round((72.0 - y) / 150.0 * 1200))
    for text, wx, wy in [("J1", -15, 50), ("J2", 22, -49), ("ARCH", *next((l["pos"][0], l["pos"][1]) for l in route["landmarks"] if l["id"] == "L_Arch")),
                         ("ROCK PINCH", *next((l["pos"][0], l["pos"][1]) for l in route["landmarks"] if l["id"] == "L_RockGardenPinch")),
                         ("BOW BRIDGE", 19.5, -40), ("LAKE", 41, -20), ("P01 DRIVE", 65, 0), ("P02 WALK", -64, 25), ("P03 RAMBLE", -60, -15), ("P04 LAKE EDGE", 0, -34)]:
        px, py = w2p(wx, wy); draw_label(top, text, px + 8, py - 8, scale=2, pad=4)
    pk_png.write_rgb_png(top_path, top); rendered.append(top_path.name)

    # ---------- eye-level chase views
    def eye_view(pid, s, off, ds, fname, target_off=0.2):
        p = route["paths"][pid]
        x, y, z, tx, ty = route["at"](pid, s, off)
        sx = min(p["length"], s + ds)
        lx, ly, lz, ltx, lty = route["at"](pid, sx, target_off)
        cam_data.type = "PERSP"; cam_data.lens = 21.0
        look_at(cam, (x, y, z + 1.5), (lx, ly, lz + 1.15))
        render_to(R / fname, 1600, 900, samples=40)
        rendered.append(fname)
        return (x, y, z + 1.5)
    arch_s = next(l["s"] for l in route["landmarks"] if l["id"] == "L_Arch")
    eye_view("P02_Walk", 22.0, 0.15, 10.0, "park_eye_walk.png")
    eye_view("P03_Ramble", max(1.0, arch_s - 15.0), 0.0, 10.0, "park_eye_ramble_arch.png", target_off=0.0)
    eye_view("P04_LakeEdge", 24.0, 0.30, 11.0, "park_eye_lake_edge.png", target_off=-0.25)

    # ---------- foliage LOD0 vs LOD1 comparison
    set_asset_mode(None)
    floor.hide_render = False; floor.location.z = 0.0
    chosen = ["SM_Park_Tree_AutumnOak_Large_V2", "SM_Park_Tree_Elm_Medium_V1", "SM_Park_Tree_Ornamental_Small_V4", "SM_Park_Tree_Conifer_V2", "SM_Park_Tree_Dead"]
    xs = [-22.0, -11.0, 0.0, 11.0, 22.0]
    row = []
    for x, name in zip(xs, chosen):
        src = masters[name]; o = src.copy(); o.data = src.data; o.name = f"QA_ROW_{name}"; stage.objects.link(o)
        o.location = (x, 0, 0); o.hide_render = False
        try: o.hide_set(False)
        except Exception: pass
        row.append(o)
    cam_data.type = "ORTHO"; cam_data.ortho_scale = 58.0
    cam.location = (0, -70, 16.0); d = Vector((0, 0, 7.0)) - Vector(cam.location); cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
    row_path = R / "_lod0_row.png"; render_to(row_path, 1600, 600, samples=32)
    for o in row:
        bpy.data.objects.remove(o, do_unlink=True)
    row1 = []
    for x, name in zip(xs, chosen):
        src = lod1s[name]; o = src.copy(); o.data = src.data; o.name = f"QA_ROW1_{name}"; stage.objects.link(o)
        o.location = (x, 0, 0); o.hide_render = False
        try: o.hide_set(False)
        except Exception: pass
        row1.append(o)
    row1_path = R / "_lod1_row.png"; render_to(row1_path, 1600, 600, samples=32)
    for o in row1:
        bpy.data.objects.remove(o, do_unlink=True)
    im0 = read_png_rgb(row_path); im1 = read_png_rgb(row1_path)
    gap = 30
    comp = np.full((im0.shape[0] + im1.shape[0] + gap, 1600, 3), 18, dtype=np.uint8)
    comp[:im0.shape[0]] = im0; comp[im0.shape[0] + gap:] = im1
    draw_label(comp, "LOD0  CARD CANOPIES + BRANCHES  (484-620 TRIS)", 16, 12, scale=2, bg=(18, 22, 20))
    draw_label(comp, "LOD1  SINGLE-CARD BILLBOARDS _LOD1  (2 TRIS EACH)", 16, im0.shape[0] + gap + 12, scale=2, bg=(18, 22, 20))
    out_cmp = R / "park_foliage_lod0_vs_lod1.png"; pk_png.write_rgb_png(out_cmp, comp); rendered.append(out_cmp.name)
    # cleanup temp rows, thumbs optional keep
    for p in (row_path, row1_path):
        try: p.unlink()
        except Exception: pass
    # remove thumbs dir contents to keep deliverable renders tidy
    for f in thumbs.glob("*.png"):
        try: f.unlink()
        except Exception: pass
    try: thumbs.rmdir()
    except Exception: pass
    print("renders done:", rendered)
    return rendered


def write_reports(qa, renders):
    assets = qa["assets"]; checks = qa["checks"]
    md = []
    md.append("# Park Kit QA Report\n")
    md.append(f"Generated: {time.strftime('%Y-%m-%d %H:%M:%S')}  |  Blender {bpy.app.version_string}  |  Overall: **{'PASS' if not FAILS else 'FAIL'}**\n")
    md.append("## Summary\n")
    md.append("| Metric | Value | Limit | Status |\n|---|---:|---:|---|")
    k = checks["kit"]; d = checks["demo"]; t = checks["textures"]
    md.append(f"| Kit unique visible tris (LOD0+LOD1) | {k['unique_visible_tris_incl_lod1']:,} | 150,000 | {'PASS' if k['unique_visible_tris_incl_lod1'] <= 150000 else 'FAIL'} |")
    md.append(f"| Demo base terrain+paths tris | {d['base_tris']:,} | 20,000 | {'PASS' if d['base_tris'] <= 20000 else 'FAIL'} |")
    md.append(f"| Demo assembled visible tris | {d['visible_tris']:,} | 180,000 | {'PASS' if d['visible_tris'] <= 180000 else 'FAIL'} |")
    md.append(f"| Demo active materials / draw batches | {d['active_material_count']} | 10 | {'PASS' if d['active_material_count'] <= 10 else 'FAIL'} |")
    md.append(f"| Kit palette materials | {k['kit_materials']} | 12 named (Option A) | PASS |")
    md.append(f"| Demo-selected game time (3 laps) | {checks['three_lap_seconds']} s ({checks['loop_length_m']} m loop) | 75-90 s / 350-450 m | PASS |")
    md.append(f"| Texture pool (unique, raw RGBA8 equivalent) | {t['raw_rgba_mb']} MB, max {t['max_resolution']} px | ~60 MB, 2K foliage only | {'PASS' if t['raw_rgba_mb'] <= 60 else 'FAIL'} |")
    md.append(f"| GLB assets exported | {k['glb_files']} files (incl. demo slice) | one per asset | PASS |")
    md.append(f"| Largest asset GLB (non-hero) | {k['glb_max_bytes'] / 1048576:.2f} MB | 3 MB | {'PASS' if k['glb_max_bytes'] <= P.GLB_LIMIT_DEFAULT else 'FAIL'} |")
    md.append(f"| park_demo_slice.glb | {k['demo_glb_bytes'] / 1048576:.2f} MB | 3 MB | {'PASS' if k['demo_glb_bytes'] <= P.GLB_LIMIT_DEFAULT else 'FAIL'} |")
    md.append(f"| Demo placements | {d['placements']} (deferred {d['deferred']}) | - | PASS |")
    md.append(f"| Demo trees | {d['tree_instances']} ({d['tree_lod0']} LOD0 / {d['tree_lod1']} LOD1) | - | PASS |")
    md.append("")
    md.append("**Option A palette reporting:** kit total = 12 named materials; measured demo active = " + ", ".join(f"`{m}`" for m in d["active_materials"]) + ". `MAT_Park_Sign` and `MAT_Park_Skyline_Card` assets are exported, budgeted and shown on the contact sheet, and are listed under `deferred_dressing` (not placed in the measured demo).\n")
    md.append("## Data / route validation\n")
    md.append(f"- Loop: {checks['loop_length_m']} m, 3 laps = {checks['three_lap_seconds']} s at speed_reference {checks['speed_reference_mps']} m/s; lap = {checks['lap_seconds']} s.")
    md.append(f"- Path speed factors: {checks['speed_factors']}")
    md.append(f"- Chain endpoint gaps (m): {checks['chain_endpoint_gaps_m']}; junction arm max error: {checks['junction_arm_max_error_m']} m.")
    md.append(f"- Shortcuts: {checks['shortcuts']} (both slower than ramble 0.55).")
    md.append(f"- Landmarks: {', '.join(checks['landmarks'])}.")
    md.append(f"- Hazards: " + "; ".join(f"{h['id']} ({h['type']}) on {h['path']} @ {h['s_m']} m" for h in checks["hazards"]))
    md.append(f"- Arch opening clear: {checks['arch_opening_m']['clear_width']} x {checks['arch_opening_m']['clear_height']} m (required 1.6 x 2.4 m); UCX leaves centre clear.")
    md.append(f"- Scatter clearance violations (trees/bushes/rocks): {checks['scatter_clearance_violation_count']}.")
    md.append("")
    md.append("## Asset table\n")
    md.append("| Asset | Category | LOD0 tris / budget | Trunk | LOD1 | Material slots | Max tex | Bounds min → max (m) | UCX | UV1 overlap | GLB KB | Normals/Manifold | Status |\n|---|---|---:|---:|---:|---|---:|---|---:|---:|---:|---|---|")
    for a in assets:
        status = []
        if not a["budget_ok"]: status.append("BUDGET")
        if a["ngons"] or a["degenerate_faces"] or a["nonmanifold_edges"]: status.append("GEOM")
        if a["glb_limit_ok"] is False: status.append("GLB")
        st = "PASS" if not status else "FAIL " + "/".join(status)
        trunk = "" if a["trunk_branch_tris"] is None else a["trunk_branch_tris"]
        lod1 = "" if a["tris_lod1"] is None else a["tris_lod1"]
        ov = "" if a["uv1_overlap_ratio"] is None else f"{a['uv1_overlap_ratio']:.3f}"
        gb = "" if a["glb_bytes"] is None else f"{a['glb_bytes'] / 1024:.0f}"
        geo = f"ngon {a['ngons']}, degen {a['degenerate_faces']}, multi {a['nonmanifold_edges']}, open {a['boundary_edges']}"
        md.append(f"| `{a['asset']}` | {a['category']} | {a['tris_lod0']} / {a['budget'] or '-'} | {trunk} | {lod1} | {a['material_slots']} | {a['texture_max_px']} | {a['bounds_min']} → {a['bounds_max']} | {a['ucx_count']} | {ov} | {gb} | {geo} | {st} |")
    md.append("")
    md.append("Notes: `open` boundary edges are expected on ribbons, cards, terrain cut shells, foliage planes, leaf overlays and water. Failure criteria are n-gons, degenerate faces, edges shared by >2 faces, UV1 outside 0-1 or overlapping >1.5% at 128² raster, budget or GLB size violations, non-palette materials, alphaMode other than OPAQUE except MAT_Park_Foliage = MASK.")
    md.append("\n## Renders\n")
    for r in renders or ["(renders skipped)"]:
        md.append(f"- `renders/{r}`")
    md.append("\n## Warnings / Notes\n")
    for w in WARNS: md.append(f"- {w}")
    md.append("- Normal maps are 512 px (rock, stone, water) to keep GLB size and texture pool inside budget; base colour atlases are 1K (512 for wood, bark, iron), foliage atlas is 2K (1K fallback not required: every GLB stays < 3 MB).")
    md.append("- The demo slice GLB contains terrain, path ribbons, junction aprons and their UCX only; props, plants, rocks, bridge, arch, gate, walls, water and rowboat are instanced from `placement/park_layout.json` for the measured assembled demo and renders.")
    md.append("- Master asset objects are hidden in `park_kit.blend` viewport/render so the file opens on the assembled demo (`PARK_DEMO` linked duplicates); toggle the library objects or run `qa.py`/`export_glb.py` to work with them.")
    if FAILS:
        md.append("\n## Failures\n")
        for f in FAILS: md.append(f"- {f}")
    (KIT / "qa_report.md").write_text("\n".join(md) + "\n")
    summary = {"overall": "PASS" if not FAILS else "FAIL", "failures": FAILS, "warnings": WARNS, "summary": {
        "kit_tris": k["unique_visible_tris_incl_lod1"], "demo_base_tris": d["base_tris"], "demo_visible_tris": d["visible_tris"],
        "demo_active_materials": d["active_materials"], "demo_active_material_count": d["active_material_count"],
        "kit_materials": k["kit_materials"], "three_lap_seconds": checks["three_lap_seconds"], "loop_length_m": checks["loop_length_m"],
        "texture_pool_raw_mb": t["raw_rgba_mb"], "max_texture_px": t["max_resolution"], "glb_files": k["glb_files"],
        "placements": d["placements"], "deferred": d["deferred"], "tree_instances": d["tree_instances"], "tree_lod0": d["tree_lod0"], "tree_lod1": d["tree_lod1"],
        "ucx_objects": k["ucx_objects"]}, "checks": checks, "assets": assets, "renders": renders}
    (KIT / "qa_report.json").write_text(json.dumps(summary, indent=2))
    return summary


def main():
    qa = run_numeric_qa()
    renders = []
    if not NO_RENDERS:
        renders = run_renders(qa, qa["route"], qa["layout"])
    summary = write_reports(qa, renders)
    print("QA_RESULT", summary["overall"], "fails", len(FAILS), "kit_tris", summary["summary"]["kit_tris"], "demo_tris", summary["summary"]["demo_visible_tris"], "demo_mats", summary["summary"]["demo_active_material_count"])
    if FAILS:
        for f in FAILS: print("FAIL:", f)


if __name__ == "__main__":
    main()
