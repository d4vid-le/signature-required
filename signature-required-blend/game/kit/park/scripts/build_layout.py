"""Author + validate the demo park layout (single source: park_layout.json) and derive splines.

Usable inside Blender or standalone Python (numpy only required for sampling helpers).
"""
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402

J1 = (-15.0, 50.0, 1.20)
J2 = (22.0, -49.0, 0.45)

PATH_DEFS = [
    dict(id="P01_Drive", surface="drive", width=5.0, loop_id="main", speed_factor=1.0,
         trim_start=6.2, trim_end=6.2, control=[J2, (46, -43, 0.95), (62, -26, 1.55), (64, -2, 2.05), (52, 22, 1.90), (32, 40, 1.65), (8, 49, 1.38), J1]),
    dict(id="P02_Walk", surface="walk", width=2.6, loop_id="main", speed_factor=0.8,
         trim_start=4.2, trim_end=0.0, control=[J1, (-30, 54, 1.45), (-48, 50, 1.75), (-62, 38, 1.65), (-63, 25, 1.20), (-52, 18, 0.80), (-48, 8, 0.55), (-38, 4, 0.40)]),
    dict(id="P03_Ramble", surface="ramble", width=1.8, loop_id="main", speed_factor=0.55,
         trim_start=0.0, trim_end=0.0, control=[(-38, 4, 0.40), (-52, -4, 0.30), (-62, -18, 0.12), (-57, -29, 0.0), (-42, -40, 0.08), (-22, -43, 0.20)]),
    dict(id="P04_LakeEdge", surface="walk", width=2.6, loop_id="main", speed_factor=0.8,
         trim_start=0.0, trim_end=0.0, control=[(-22, -43, 0.20), (-10, -40, 0.16), (4, -33, 0.22), (16, -31, 0.45)]),
    dict(id="P05_Bridge", surface="walk", width=3.0, loop_id="main", speed_factor=0.8,
         trim_start=0.0, trim_end=1.2, bridge=True, control=[(16, -31, 0.45), (19, -40, 0.86), J2]),
    dict(id="S01_DriveStub_N", surface="drive", width=5.0, loop_id="stub", speed_factor=1.0,
         trim_start=5.4, trim_end=0.0, control=[J1, (-22, 58, 1.25), (-32, 68, 1.35)]),
    dict(id="S02_DriveStub_S", surface="drive", width=5.0, loop_id="stub", speed_factor=1.0,
         trim_start=5.0, trim_end=0.0, control=[J2, (19, -57, 0.42), (14, -65, 0.35)]),
]

JUNCTION_DEFS = [
    dict(id="J1", center=J1, arms=[
        dict(path="P01_Drive", end="end", port_radius=6.2),
        dict(path="P02_Walk", end="start", port_radius=4.2),
        dict(path="S01_DriveStub_N", end="start", port_radius=5.4),
    ]),
    dict(id="J2", center=J2, arms=[
        dict(path="P01_Drive", end="start", port_radius=6.2),
        dict(path="P05_Bridge", end="end", port_radius=1.2),
        dict(path="S02_DriveStub_S", end="start", port_radius=5.0),
    ]),
]


def _catmull_rom(points, samples=26):
    pts = [tuple(float(c) for c in p) for p in points]
    if len(pts) < 2:
        return pts
    out = []
    ext = [pts[0]] + pts + [pts[-1]]
    for i in range(1, len(ext) - 2):
        p0, p1, p2, p3 = ext[i - 1], ext[i], ext[i + 1], ext[i + 2]
        for k in range(samples):
            t = k / samples
            t2, t3 = t * t, t * t * t
            q = []
            for c in range(3):
                q.append(0.5 * ((2 * p1[c]) + (-p0[c] + p2[c]) * t + (2 * p0[c] - 5 * p1[c] + 4 * p2[c] - p3[c]) * t2 + (-p0[c] + 3 * p1[c] - 3 * p2[c] + p3[c]) * t3))
            out.append(tuple(q))
    out.append(pts[-1])
    return out


def _resample(dense, step=1.0):
    # cumulative arc length in XY (Z carried along)
    s = [0.0]
    for i in range(1, len(dense)):
        dx = dense[i][0] - dense[i - 1][0]; dy = dense[i][1] - dense[i - 1][1]
        s.append(s[-1] + math.hypot(dx, dy))
    total = s[-1]
    n = max(2, int(round(total / step)) + 1)
    targets = [total * i / (n - 1) for i in range(n)]
    out = []
    j = 0
    for t in targets:
        while j < len(s) - 2 and s[j + 1] < t:
            j += 1
        seg = s[j + 1] - s[j]
        f = (t - s[j]) / seg if seg > 1e-9 else 0.0
        out.append(tuple(dense[j][c] + (dense[j + 1][c] - dense[j][c]) * f for c in range(3)))
    return out, total


def sample_path(control, step=1.0):
    dense = _catmull_rom(control)
    pts, total = _resample(dense, step)
    n = len(pts)
    ss = [0.0]
    for i in range(1, n):
        ss.append(ss[-1] + math.hypot(pts[i][0] - pts[i - 1][0], pts[i][1] - pts[i - 1][1]))
    # recompute length aligned to samples
    total = ss[-1]
    tx, ty = [], []
    for i in range(n):
        a = pts[max(0, i - 1)]; b = pts[min(n - 1, i + 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy) or 1.0
        tx.append(dx / ln); ty.append(dy / ln)
    return dict(points=pts, s=ss, tx=tx, ty=ty, length=total)


def build_layout_definition():
    paths = []
    for pd in PATH_DEFS:
        paths.append({
            "id": pd["id"], "surface": pd["surface"], "width": pd["width"], "speed_factor": pd["speed_factor"],
            "loop_id": pd["loop_id"], "shortcut": False, "closed": False,
            "trim_start": pd["trim_start"], "trim_end": pd["trim_end"],
            "bridge": bool(pd.get("bridge", False)),
            "control_points": [list(map(float, c)) for c in pd["control"]],
        })
    return {
        "schema": "signature-required/park-layout/v1",
        "units": "metres", "up": "+Z", "forward": "-Y", "authoring_space": "blender_z_up",
        "seed": P.SEED,
        "demo": {"name": "The Park Run - Demo Loop", "loop_id": "main", "target_3lap_seconds": P.TARGET_3LAP_SECONDS},
        "paths": paths,
        "junctions": JUNCTION_DEFS,
        "water_bodies": [
            {"id": "lake_main", "kind": "ellipse", "center": [40.0, -22.0], "rx": 15.5, "ry": 13.5, "level_z": -0.12},
            {"id": "lake_inlet", "kind": "polygon", "points": [[22, -27], [26.5, -28.5], [25, -36], [23.2, -45.8], [18.5, -46.8], [13.5, -45.2], [11.2, -40.5], [12.3, -35.5], [14.8, -31.5], [18.2, -29.2]], "level_z": -0.12},
        ],
        "theme": {"season": "autumn", "zones": ["lawn", "ramble", "lake", "border"]},
    }


def derive_route(layout=None):
    """Return derived runtime geometry: samples, trimmed paths, junctions, landmarks, hazards, shortcuts, water, timing."""
    if layout is None:
        layout = json.loads(P.LAYOUT_SRC.read_text()) if P.LAYOUT_SRC.exists() else build_layout_definition()
    paths = {}
    for pd in layout["paths"]:
        samp = sample_path(pd["control_points"], step=1.0)
        pd2 = dict(pd)
        samp.update(pd2)
        samp["s0"] = float(pd.get("trim_start", 0.0))
        samp["s1"] = float(samp["length"] - pd.get("trim_end", 0.0))
        paths[pd["id"]] = samp

    def at(path_id, s, lateral=0.0):
        p = paths[path_id]
        s = max(0.0, min(p["length"], s))
        # linear interpolation along samples
        idx = 0
        ss = p["s"]
        lo, hi = 0, len(ss) - 1
        while lo + 1 < hi:
            mid = (lo + hi) // 2
            if ss[mid] <= s: lo = mid
            else: hi = mid
        idx = lo
        seg = max(1e-9, ss[idx + 1] - ss[idx])
        f = (s - ss[idx]) / seg
        x = p["points"][idx][0] + (p["points"][idx + 1][0] - p["points"][idx][0]) * f
        y = p["points"][idx][1] + (p["points"][idx + 1][1] - p["points"][idx][1]) * f
        z = p["points"][idx][2] + (p["points"][idx + 1][2] - p["points"][idx][2]) * f
        tx = p["tx"][idx] * (1 - f) + p["tx"][idx + 1] * f; ty = p["ty"][idx] * (1 - f) + p["ty"][idx + 1] * f
        ln = math.hypot(tx, ty) or 1.0; tx /= ln; ty /= ln
        lx, ly = -ty, tx
        return (x + lx * lateral, y + ly * lateral, z, tx, ty)

    def nearest_s(path_id, xy):
        p = paths[path_id]
        best = (1e18, 0.0)
        for i, pt in enumerate(p["points"]):
            d = (pt[0] - xy[0]) ** 2 + (pt[1] - xy[1]) ** 2
            if d < best[0]:
                best = (d, p["s"][i])
        return best[1]

    junctions = []
    for jd in layout["junctions"]:
        cx, cy, cz = jd["center"]
        arms = []
        for a in jd["arms"]:
            p = paths[a["path"]]
            r = a["port_radius"]
            if a["end"] == "start":
                s_port = r
            else:
                s_port = p["length"] - r
            px, py, pz, tx, ty = at(a["path"], s_port)
            # outward direction from junction to port
            dx, dy = px - cx, py - cy
            ln = math.hypot(dx, dy) or 1.0
            dx /= ln; dy /= ln
            arms.append({
                "path": a["path"], "end": a["end"], "port_radius": r, "port_s": s_port,
                "pos": [px, py, pz], "out_dir": [dx, dy], "half_width": p["width"] * 0.5,
                "travel_tangent": [tx, ty],
            })
        # keep original order for data; geometry generator sorts by angle itself
        junctions.append({"id": jd["id"], "center": [cx, cy, cz], "arms": arms})

    # Lift bridge centerline Z slightly to match the arch profile for data samples (visual deck handled by asset)
    p5 = paths["P05_Bridge"]
    if not p5.get("bridge_mesh_synced"):
        L5 = p5["length"]
        for i, pt in enumerate(p5["points"]):
            f = p5["s"][i] / L5
            arch = 0.40 * (1.0 - (2.0 * f - 1.0) ** 2)
            pt2 = (pt[0], pt[1], pt[2] + arch)
            p5["points"][i] = pt2
        p5["bridge_mesh_synced"] = True

    arch_s = nearest_s("P03_Ramble", (-57, -29))
    pinch_s = nearest_s("P03_Ramble", (-42, -40))
    leaf_s = min(p3_len - 6.0 if (p3_len := paths["P03_Ramble"]["length"]) else 1e9, arch_s + 28.0)
    walk_len = paths["P02_Walk"]["length"]
    sc1_a = at("P02_Walk", walk_len * 0.46)
    sc1_b = at("P03_Ramble", paths["P03_Ramble"]["length"] * 0.14)
    sc2_a = at("P02_Walk", walk_len * 0.80)
    sc2_b = at("P04_LakeEdge", 9.0)
    shortcuts = [
        {"id": "SC01_Lawn_Cut", "from": {"path": "P02_Walk", "s": walk_len * 0.46}, "to": {"path": "P03_Ramble", "s": paths["P03_Ramble"]["length"] * 0.14},
         "surface": "grass", "width": 1.6, "speed_factor": 0.42, "bumpiness": 0.7, "shortcut": True,
         "control_points": [list(sc1_a[:3]), [(sc1_a[0] + sc1_b[0]) * 0.5 - 4, (sc1_a[1] + sc1_b[1]) * 0.5 + 3, 0.35], list(sc1_b[:3])]},
        {"id": "SC02_Ramble_Bypass", "from": {"path": "P02_Walk", "s": walk_len * 0.80}, "to": {"path": "P04_LakeEdge", "s": 9.0},
         "surface": "grass", "width": 1.6, "speed_factor": 0.40, "bumpiness": 0.8, "shortcut": True,
         "control_points": [list(sc2_a[:3]), [(sc2_a[0] + sc2_b[0]) * 0.5 + 3, (sc2_a[1] + sc2_b[1]) * 0.5 + 2, 0.30], list(sc2_b[:3])]},
    ]
    for sc in shortcuts:
        sm = sample_path(sc["control_points"], step=1.5)
        sc["length"] = sm["length"]; sc["samples"] = sm["points"]

    # bridge asset placement anchor
    bridge_path = paths["P05_Bridge"]
    b_start = bridge_path["points"][0]
    b_end = at("P05_Bridge", bridge_path["length"] - 1.2)
    bridge_anchor = {
        "id": "L_BowBridge", "asset": "SM_Park_StoneBridge_BowBridge", "path": "P05_Bridge",
        "s_start": 0.0, "s_end": bridge_path["length"] - 1.2, "length": bridge_path["length"] - 1.2,
        "start": list(b_start), "end": list(b_end), "mid_s": (bridge_path["length"] - 1.2) * 0.5,
    }
    landmarks = [
        {"id": "L_Arch", "name": "Rustic Stone Arch", "kind": "arch", "path": "P03_Ramble", "s": arch_s, "pos": list(at("P03_Ramble", arch_s)[:3])},
        {"id": "L_RockGardenPinch", "name": "Rock Garden Pinch", "kind": "pinch", "path": "P03_Ramble", "s": pinch_s, "pos": list(at("P03_Ramble", pinch_s)[:3])},
        {"id": "L_LakeOverlook", "name": "Lake Overlook", "kind": "overlook", "path": "P04_LakeEdge", "s": 10.0, "pos": list(at("P04_LakeEdge", 10.0)[:3])},
        {"id": "L_BowBridge", "name": "Bow Bridge", "kind": "bridge", "path": "P05_Bridge", "s": bridge_anchor["mid_s"], "pos": [round((b_start[0] + b_end[0]) / 2, 3), round((b_start[1] + b_end[1]) / 2, 3), 0.45]},
        {"id": "L_J1", "name": "Ramble Junction", "kind": "junction", "path": "P02_Walk", "s": 4.2, "pos": [J1[0], J1[1], J1[2]]},
        {"id": "L_J2", "name": "Bridge Junction", "kind": "junction", "path": "P01_Drive", "s": 6.2, "pos": [J2[0], J2[1], J2[2]]},
    ]
    hazards = [
        {"id": "HZ_RootHeave_1", "type": "root_heave", "path": "P02_Walk", "s": 30.0, "lateral": 0.45, "radius": 1.1, "severity": 0.5, "speed_penalty": 0.20},
        {"id": "HZ_RootHeave_2", "type": "root_heave", "path": "P02_Walk", "s": 56.0, "lateral": -0.35, "radius": 1.1, "severity": 0.6, "speed_penalty": 0.25},
        {"id": "HZ_RockPinch", "type": "rock_pinch", "path": "P03_Ramble", "s": pinch_s, "lateral": 0.0, "radius": 2.4, "severity": 0.9, "speed_penalty": 0.35},
        {"id": "HZ_LeafHeap", "type": "leaf_pile", "path": "P03_Ramble", "s": leaf_s, "lateral": 0.25, "radius": 1.2, "severity": 0.6, "speed_penalty": 0.25},
        {"id": "HZ_WetStone", "type": "wet_stone", "path": "P05_Bridge", "s": bridge_anchor["mid_s"], "lateral": 0.0, "radius": 1.8, "severity": 0.7, "speed_penalty": 0.30},
    ]
    for hz in hazards:
        hz["pos"] = list(at(hz["path"], hz["s"], hz.get("lateral", 0.0))[:3])

    loop_ids = ["P01_Drive", "P02_Walk", "P03_Ramble", "P04_LakeEdge", "P05_Bridge"]
    weighted = sum(paths[i]["length"] / paths[i]["speed_factor"] for i in loop_ids)
    lap_len = sum(paths[i]["length"] for i in loop_ids)
    lap_target = P.TARGET_3LAP_SECONDS / 3.0
    speed_ref = weighted / lap_target
    timing = {
        "loop_ids": loop_ids, "loop_length_m": lap_len, "weighted_length_m": weighted,
        "speed_reference_mps": speed_ref, "lap_seconds": lap_target, "three_lap_seconds": lap_target * 3.0,
        "per_path_seconds": {i: paths[i]["length"] / (paths[i]["speed_factor"] * speed_ref) for i in loop_ids},
    }
    return dict(layout=layout, paths=paths, junctions=junctions, shortcuts=shortcuts, landmarks=landmarks,
                hazards=hazards, bridge=bridge_anchor, timing=timing, at=at)


if __name__ == "__main__":
    layout = build_layout_definition()
    P.LAYOUT_SRC.write_text(json.dumps(layout, indent=2))
    route = derive_route(layout)
    print("Wrote", P.LAYOUT_SRC)
    for pid, p in route["paths"].items():
        print(f"  {pid:18s} {p['surface']:6s} L={p['length']:6.2f}  geom=[{p['s0']:.1f},{p['s1']:.1f}]")
    print("  loop", round(route["timing"]["loop_length_m"], 1), "m; 3-lap", round(route["timing"]["three_lap_seconds"], 1), "s; v_ref", round(route["timing"]["speed_reference_mps"], 2), "m/s")
