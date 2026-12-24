"""Rule-based prop, hazard, fence, lamp and vegetation scatter for the measured demo slice.

Produces deterministic placement entries. Option A: sign props and skyline cards go into `deferred_dressing`
(not measured, not placed in the demo assembly), so the demo activates exactly the 10 allowed materials.
"""
import math
import random
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402
from pk_paths import terrain_eval, lake_sd, nearest_path_info, corridor_radius, base_height  # noqa: E402

TREE_VARIANTS = {
    "oak": [f"SM_Park_Tree_AutumnOak_Large_V{i}" for i in range(1, 5)],
    "elm": [f"SM_Park_Tree_Elm_Medium_V{i}" for i in range(1, 5)],
    "orn": [f"SM_Park_Tree_Ornamental_Small_V{i}" for i in range(1, 5)],
    "conifer": [f"SM_Park_Tree_Conifer_V{i}" for i in range(1, 5)],
    "dead": ["SM_Park_Tree_Dead"],
}


def yaw_along(tx, ty):
    """Asset local -Y (forward) aligned with path travel tangent."""
    return math.atan2(tx, -ty)


def yaw_toward(fx, fy):
    """Yaw so local -Y faces direction (fx, fy)."""
    return math.atan2(fx, -fy)


def chunk_of(x, y):
    if y > 35:
        return "north"
    if x > 25 and y < 5:
        return "lake_se"
    if x > 20:
        return "east"
    if x < -25:
        return "west"
    if y < -30:
        return "south"
    return "centre"


def shortcut_min_dist(x, y, route):
    best = 1e18
    for sc in route["shortcuts"]:
        pts = sc["samples"]
        for i in range(len(pts) - 1):
            ax, ay = pts[i][0], pts[i][1]; bx, by = pts[i + 1][0], pts[i + 1][1]
            vx, vy = bx - ax, by - ay; ll = vx * vx + vy * vy
            t = max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / ll)) if ll > 1e-12 else 0.0
            d = math.hypot(x - (ax + t * vx), y - (ay + t * vy))
            if d < best:
                best = d
    return best


def _entry(asset, world, yaw, *, path_id=None, s_m=None, lateral_m=None, variant="A", scale=(1, 1, 1),
           lod="LOD0", use_object=None, note="", extra=None):
    x, y, z = world
    e = {
        "asset": asset, "variant": variant, "path_id": path_id, "s_m": None if s_m is None else round(float(s_m), 2),
        "lateral_m": None if lateral_m is None else round(float(lateral_m), 2),
        "world": [round(x, 3), round(y, 3), round(z, 3)],
        "rot_yaw_rad": round(float(yaw), 4), "rot_pitch_rad": 0.0, "rot_roll_rad": 0.0,
        "scale": [round(float(v), 4) for v in scale],
        "lod_preferred": lod, "use_object": use_object or asset, "chunk": chunk_of(x, y), "set": "demo", "note": note,
    }
    if extra:
        e.update(extra)
    return e


def generate_placements(route, layout):
    rng = random.Random(P.SEED)
    pl = []
    def at(pid, s, lat=0.0):
        return route["at"](pid, s, lat)
    def tz(x, y):
        return terrain_eval(x, y, route, layout)[0]
    def add(asset, world, yaw, **kw):
        pl.append(_entry(asset, world, yaw, **kw))

    # ---------------- landmark anchors
    arch_s = next(l["s"] for l in route["landmarks"] if l["id"] == "L_Arch")
    pinch_s = next(l["s"] for l in route["landmarks"] if l["id"] == "L_RockGardenPinch")
    leaf_s = next(h["s"] for h in route["hazards"] if h["id"] == "HZ_LeafHeap")
    p2 = route["paths"]["P02_Walk"]; p3 = route["paths"]["P03_Ramble"]; p4 = route["paths"]["P04_LakeEdge"]
    sc1_a = p2["length"] * 0.46; sc1_b = p3["length"] * 0.14; sc2_a = p2["length"] * 0.80; sc2_b = 9.0

    # arch instance
    a = at("P03_Ramble", arch_s)
    add("SM_Park_Arch_Stone_Rustic", (a[0], a[1], a[2] + 0.02), yaw_along(a[3], a[4]), path_id="P03_Ramble", s_m=arch_s, lateral_m=0.0,
        note="landmark arch; local -Y through opening")
    # bow bridge instance
    br = route["bridge"]; bs = br["start"]; be = br["end"]
    dx, dy = be[0] - bs[0], be[1] - bs[1]; ln = math.hypot(dx, dy)
    mx, my = (bs[0] + be[0]) * 0.5, (bs[1] + be[1]) * 0.5
    scale_y = ln / 18.0
    add("SM_Park_StoneBridge_BowBridge", (mx, my, 0.45), yaw_along(dx / ln, dy / ln), path_id="P05_Bridge", s_m=ln * 0.5, lateral_m=0.0,
        scale=(1.0, scale_y, 1.0), variant="hero", note="local -Y along travel; origin z = approach deck elevation 0.45")
    # water plane & rowboat
    add("SM_Park_Water_Plane", (P.WATER_ORIGIN[0], P.WATER_ORIGIN[1], P.WATER_LEVEL_Z), 0.0, path_id=None, s_m=None, scale=(1.0, 1.0, 1.0), variant="lake", note="opaque lake-shaped water patch, waterline z=-0.12")
    add("SM_Park_Rowboat", (35.8, -20.4, -0.19), 1.1, path_id=None, s_m=None, scale=(1, 1, 1), variant="A", note="hull bottom slightly below waterline")

    # ---------------- lamps (plain A only in demo)
    lamp_pts = []
    def add_lamp(pid, s, lat, tag=""):
        p = route["paths"][pid]
        x, y, z, tx, ty = at(pid, s, lat)
        zz = z - 0.02 if abs(lat) < 3.0 else tz(x, y)
        yaw = yaw_along(tx, ty) + (0.0 if lat > 0 else math.pi)  # banner bracket faces path when side allows
        if abs(lat) >= 3.0:
            yaw = yaw_along(tx, ty)
        add("SM_Park_Lamppost_CentralPark_A", (x, y, zz), yaw, path_id=pid, s_m=s, lateral_m=lat, variant="A", note=tag or "rule: lamp spacing")
        lamp_pts.append((x, y, pid))
    # drive
    s = 22.0; side = -1
    while s < route["paths"]["P01_Drive"]["length"] - 16:
        add_lamp("P01_Drive", s, side * 3.55, "drive lamp alternating sides")
        side *= -1; s += 27.0
    # walk
    s = 14.0; side = 1
    while s < p2["length"] - 9:
        if abs(s - sc1_a) > 3.0 and abs(s - sc2_a) > 3.0:
            add_lamp("P02_Walk", s, side * 2.35, "walk lamp alternating sides")
        side *= -1; s += 20.5
    # lake edge (land side = right, negative lateral)
    for s in (6.5, p4["length"] - 6.0):
        add_lamp("P04_LakeEdge", s, -2.35, "lake edge lamp on land side")
    # one ramble lamp by the arch
    add_lamp("P03_Ramble", max(3.0, arch_s - 6.2), 2.25, "ramble arch lamp")
    # one drive lamp near J2 start
    add_lamp("P01_Drive", 12.5, 3.55, "junction drive lamp")

    # ---------------- benches
    bench_pts = []
    def bench_side_list(pid, s_list, lat_abs, sides, avoid_shortcuts=True):
        for i, s in enumerate(s_list):
            if s <= 6 or s >= route["paths"][pid]["length"] - 5:
                continue
            if pid == "P02_Walk" and avoid_shortcuts and (abs(s - sc1_a) < 4.0 or abs(s - sc2_a) < 4.0):
                continue
            side = sides[i % len(sides)]
            x, y, z, tx, ty = at(pid, s, side * lat_abs)
            c = at(pid, s)
            fx, fy = c[0] - x, c[1] - y
            yaw = yaw_toward(fx, fy)
            variant = "A" if len([b for b in pl if b["asset"].startswith("SM_Park_Bench")]) % 2 == 0 else "B"
            add(f"SM_Park_Bench_Park_{variant}", (x, y, z - 0.02), yaw, path_id=pid, s_m=s, lateral_m=side * lat_abs, variant=variant, note="bench facing path")
            bench_pts.append((x, y, pid, variant))
    bench_side_list("P01_Drive", [48.0, 74.0, 112.0, 138.0], 3.95, [1, -1, 1, -1])
    bench_side_list("P02_Walk", [22.0, 36.0, 57.0, 72.0, 93.0], 2.78, [1, -1, 1, -1, 1])
    bench_side_list("P04_LakeEdge", [16.0, 29.0], 2.85, [-1, -1])
    # avoid benches colliding lamps: check after; remove any bench within 1.4m of a lamp
    def near_any(x, y, pts, r=1.6):
        return any((x - q[0]) ** 2 + (y - q[1]) ** 2 < r * r for q in pts)
    keep = []
    for b in pl:
        if b["asset"].startswith("SM_Park_Bench") and near_any(b["world"][0], b["world"][1], lamp_pts, 1.65):
            continue
        keep.append(b)
    pl[:] = keep

    def skip_for_props(pid, s, half_gap):
        # returns True if s is too close to an existing bench/lamp on that path
        return any(q[2] == pid and abs(q[1] - s) < half_gap for q in lamp_pts) or \
               any(q[2] == pid and abs(q[1] - s) < half_gap for q in bench_pts)
    def near_xy(x, y, pts, r):
        return any((x - q[0]) ** 2 + (y - q[1]) ** 2 < r * r for q in pts)

    # ---------------- picket fence (P02 right side, 2m segments)
    s = 13.0
    while s < p2["length"] - 8:
        if (abs(s - sc1_a) > 3.4 and abs(s - sc2_a) > 3.4) and not skip_for_props("P02_Walk", s, 1.6):
            # deterministic short garden gaps
            if int(round(s * 10)) % 37 not in (0, 1):
                x, y, z, tx, ty = at("P02_Walk", s, -(1.3 + 0.15 + 0.30))
                add("SM_Park_Fence_IronPicket_2m_Str", (x, y, z - 0.01), yaw_along(tx, ty), path_id="P02_Walk", s_m=s, lateral_m=-1.75,
                    variant="Str", note="picket fence along walk; gaps at shortcuts, benches, lamps")
        s += 2.02
    # ---------------- hoops along Ramble (both sides)
    s = 8.0
    while s < p3["length"] - 7:
        for side in (-1, 1):
            if abs(s - arch_s) < 3.8 or abs(s - pinch_s) < 3.0 or abs(s - leaf_s) < 1.8:
                continue
            if side > 0 and abs(s - sc1_b) < 3.8:
                continue
            if rng.random() < 0.16:
                continue
            x, y, z, tx, ty = at("P03_Ramble", s, side * 1.24)
            add("SM_Park_Fence_IronHoop_2m", (x, y, z + 0.01), yaw_along(tx, ty), path_id="P03_Ramble", s_m=s, lateral_m=side * 1.24,
                variant="A", note="hoop fence along Ramble edge; gaps at arch, pinch, shortcut mouth")
        s += 2.1
    # ---------------- split rail along P02 left side (two garden stretches)
    for s0, n in ((15.0, 4), (61.0, 4)):
        for i in range(n):
            s = s0 + i * 2.03
            if pid_skip := (abs(s - sc1_a) < 3.0 or abs(s - sc2_a) < 3.0 or skip_for_props("P02_Walk", s, 2.2)):
                continue
            x, y, z, tx, ty = at("P02_Walk", s, 2.42)
            add("SM_Park_Fence_SplitRail_2m", (x, y, z - 0.02), yaw_along(tx, ty), path_id="P02_Walk", s_m=s, lateral_m=2.42,
                variant="A", note="split-rail fence, meadow side")
    # ---------------- retaining walls along Ramble uphill (left) bank
    s = 24.0
    while s < p3["length"] - 17:
        if abs(s - arch_s) > 4.2 and abs(s - pinch_s) > 3.2 and abs(s - arch_s + 6.2) > 2.4:
            x, y, z, tx, ty = at("P03_Ramble", s, 2.02)
            add("SM_Park_RetainingWall_Stone_2m_Str", (x, y, z + 0.16), yaw_along(tx, ty), path_id="P03_Ramble", s_m=s, lateral_m=2.02,
                variant="Str", note="retaining wall on uphill bank")
        s += 2.04
    # ---------------- bollards
    boll = [("P02_Walk", 7.4, 1.9), ("P02_Walk", 7.4, -1.9), ("P02_Walk", 12.6, 1.9), ("P04_LakeEdge", p4["length"] - 3.0, 1.95),
            ("P04_LakeEdge", p4["length"] - 3.0, -1.95), ("S01_DriveStub_N", route["paths"]["S01_DriveStub_N"]["length"] - 2.0, 2.8),
            ("S01_DriveStub_N", route["paths"]["S01_DriveStub_N"]["length"] - 2.0, -2.8), ("S02_DriveStub_S", route["paths"]["S02_DriveStub_S"]["length"] - 2.0, 2.8),
            ("S02_DriveStub_S", route["paths"]["S02_DriveStub_S"]["length"] - 2.0, -2.8), ("P01_Drive", 14.0, 3.9)]
    for pid, s, lat in boll:
        x, y, z, tx, ty = at(pid, s, lat)
        add("SM_Park_Bollard", (x, y, tz(x, y) if abs(lat) > 2.0 and pid.startswith("S0") else z - 0.01), yaw_along(tx, ty), path_id=pid, s_m=s, lateral_m=lat,
            variant="A", note="bollard at path mouth / drive edge")

    # ---------------- entrance gate at S01 stub end + flanking perimeter wall
    s1 = route["paths"]["S01_DriveStub_N"]["length"] - 1.4
    gate_x, gate_y, gate_z, gtx, gty = at("S01_DriveStub_N", s1)
    gate_yaw = yaw_along(gtx, gty)
    add("SM_Park_Park_Gate_Entrance", (gate_x, gate_y, gate_z - 0.07), gate_yaw, path_id="S01_DriveStub_N", s_m=s1, lateral_m=0.0, variant="A",
        note="city-to-park threshold at north stub exit; local -Y into park")
    ux, uy = math.cos(gate_yaw), math.sin(gate_yaw)  # gate local +X in world
    for side in (-1, 1):
        for k in range(3):
            dist = 3.25 + 2.0 + k * 4.0
            wx = gate_x + side * ux * dist; wy = gate_y + side * uy * dist
            add("SM_Park_ParkWall_Perimeter_4m_A", (wx, wy, gate_z - 0.06), gate_yaw - math.pi * 0.5, path_id=None, s_m=None, variant="A",
                note="perimeter wall flanking entrance gate")
    # south border wall modules (A/B alternation)
    for k in range(7):
        wx = -41.0 + k * 4.0; wy = -72.5
        variant = "B" if k in (2, 4) else "A"
        add(f"SM_Park_ParkWall_Perimeter_4m_{variant}", (wx, wy, base_height(wx, wy) - 0.05), -math.pi * 0.5, path_id=None, s_m=None, variant=variant,
            note="south park border wall module")

    # ---------------- hazards overlays
    for hz in route["hazards"]:
        if hz["type"] == "root_heave":
            p = route["paths"][hz["path"]]
            x, y, z, tx, ty = at(hz["path"], hz["s"], hz.get("lateral", 0.0))
            add("SM_Park_RootHeave", (x, y, z + 0.035), yaw_along(tx, ty), path_id=hz["path"], s_m=hz["s"], lateral_m=hz.get("lateral", 0.0),
                variant=hz["id"], note="root-heave hazard overlay across asphalt walk", extra={"hazard_id": hz["id"]})
        elif hz["type"] == "leaf_pile":
            x, y, z, tx, ty = at(hz["path"], hz["s"], hz.get("lateral", 0.0))
            add("SM_Park_LeafHeap", (x, y, z + 0.055), yaw_along(tx, ty) + 0.35, path_id=hz["path"], s_m=hz["s"], lateral_m=hz.get("lateral", 0.0),
                variant="A", note="leaf-heap hazard overlay on Ramble edge", extra={"hazard_id": hz["id"]})

    # ---------------- rocks: ramble outcrops, pinch, arch flanks, lake shoreline
    rock_dims = {"01": (1.9, 1.5), "02": (2.7, 1.9), "03": (2.2, 1.7), "04": (3.0, 1.7), "05": (3.7, 2.5), "06": (2.5, 1.9)}
    rock_pts = []
    def add_rock(wx, wy, variant, scale=1.0, yaw=0.0, z=None, note="", path_id=None, s_m=None, lateral=None):
        num = variant.split("_")[-1]
        zz = tz(wx, wy) + 0.02 if z is None else z
        add(f"SM_Park_Rock_Schist_{num}", (wx, wy, zz), yaw, path_id=path_id, s_m=s_m, lateral_m=lateral, variant=num, scale=(scale, scale, scale), note=note)
        rock_pts.append((wx, wy, max(num) and rock_dims[num][0] * 0.5 * scale))

    # integrated cluster on uphill side of pinch
    c_s = pinch_s + 1.2
    cx, cy, cz, ctx, cty = at("P03_Ramble", c_s, 4.35)
    add("SM_Park_RockCluster_Ramble", (cx, cy, tz(cx, cy)), yaw_along(ctx, cty) + 0.15, path_id="P03_Ramble", s_m=c_s, lateral_m=4.35, variant="cluster",
        note="integrated Ramble rock outcrop / pinch wall", extra={"hazard_id": "HZ_RockPinch"})
    rock_pts.append((cx, cy, 2.3))
    # opposing boulders at pinch
    for (ds, side, variant, sc) in [(-1.6, -1, "06", 1.05), (2.4, -1, "03", 0.95), (5.2, 1, "05", 0.9), (-4.2, 1, "03", 0.8)]:
        s = pinch_s + ds
        vnum = variant.split("_")[-1]
        half_ext = rock_dims[vnum][0] * 0.5 * sc
        lat = side * (0.9 + 0.75 + half_ext + 0.18)
        x, y, z, tx, ty = at("P03_Ramble", s, lat)
        add_rock(x, y, variant, sc, rng.uniform(-0.6, 0.6) + yaw_along(tx, ty), path_id="P03_Ramble", s_m=s, lateral=lat, note="rock garden pinch flank")
    # other Ramble outcrops
    for (ds, side, variant, sc) in [(-34.0, 1, "04", 0.85), (-27.0, -1, "01", 0.95), (-19.0, 1, "02", 0.85), (-11.0, -1, "03", 0.82), (15.0, 1, "01", 0.9), (24.0, -1, "02", 0.8), (32.0, 1, "04", 0.8)]:
        s = abs(pinch_s + ds)
        if abs(s - arch_s) < 4.5 or s < 2.0 or s > p3["length"] - 3.0:
            continue
        vnum = variant.split("_")[-1]
        half_ext = rock_dims[vnum][0] * 0.5 * sc
        lat = side * (0.9 + 0.70 + half_ext + 0.25)
        x, y, z, tx, ty = at("P03_Ramble", s, lat)
        add_rock(x, y, variant, sc, rng.uniform(-0.5, 0.5) + yaw_along(tx, ty), path_id="P03_Ramble", s_m=s, lateral=lat, note="Ramble bank outcrop")
    # arch flank boulders (outside arch width 2.25m)
    for side, variant, sc in [(-1, "03", 0.85), (1, "01", 0.9)]:
        lat = side * 3.45
        x, y, z, tx, ty = at("P03_Ramble", arch_s, lat)
        add_rock(x, y, variant, sc, rng.uniform(-0.4, 0.4), path_id="P03_Ramble", s_m=arch_s, lateral=lat, note="boulder flanking arch")
    # lake shoreline rocks along allowed arc
    lake_center = (40.0, -22.0); rx, ry = 15.5, 13.5
    for k, ang_deg in enumerate([-82, -55, -28, -5, 22, 55, 96, 128]):
        ang = math.radians(ang_deg)
        variant = ["01", "02", "01", "04", "02", "03", "01", "02"][k % 8]; sc = rng.uniform(0.75, 0.98)
        num = variant.split("_")[-1]
        # push out far enough to stay clear of drive corridor
        ext = rock_dims[num][0] * 0.5 * sc
        ex = lake_center[0] + math.cos(ang) * (rx + 1.6 + ext * 0.35)
        ey = lake_center[1] + math.sin(ang) * (ry + 1.6 + ext * 0.35)
        # skip if inside path corridor
        d, p, pz, side = nearest_path_info(ex, ey, route, include_bridge=True)
        if p is not None and d < max(corridor_radius(p), 2.2) + 1.0:
            continue
        add_rock(ex, ey, variant, sc, rng.uniform(0, 6.28), path_id=None, s_m=None, note="lake shoreline rock")
    # a few extra lawn boulders
    for wx, wy, variant, sc in [(-36.0, 24.0, "01", 0.8), (-44.0, 27.0, "03", 0.7), (34.0, 44.0, "01", 0.85)]:
        d, p, pz, side = nearest_path_info(wx, wy, route, include_bridge=True)
        if p is None or d > max(corridor_radius(p), 2.2) + 1.5:
            add_rock(wx, wy, variant, sc, rng.uniform(0, 6.28), note="lawn boulder")

    # ---------------- trees (deterministic Poisson-ish scatter)
    trees = []
    tree_pts = []
    # candidate grid
    cands = []
    for gy in [y * 10.5 for y in range(-7, 7)]:
        for gx in [x * 10.5 for x in range(-8, 9)]:
            x = gx + rng.uniform(-3.6, 3.6); y = gy + rng.uniform(-3.4, 3.4)
            if not (-86 < x < 84 and -70 < y < 64):
                continue
            d, p, pz, side = nearest_path_info(x, y, route, include_bridge=True)
            need = (corridor_radius(p) if (p is not None and not p.get("bridge")) else 2.6) + 2.5
            if d < need:
                continue
            if lake_sd(x, y, layout) < 1.8:
                continue
            if shortcut_min_dist(x, y, route) < 2.2:
                continue
            if (x - a[0]) ** 2 + (y - a[1]) ** 2 < 6.5 ** 2:
                continue
            if (x - mx) ** 2 + (y - my) ** 2 < 5.5 ** 2:
                continue
            # keep gate/stub exits clear
            if (x - gate_x) ** 2 + (y - gate_y) ** 2 < 8.0 ** 2:
                continue
            prob = 0.64
            if d < 16.0:
                prob = 0.80
            if rng.random() > prob:
                continue
            cands.append((x, y, d))
    rng.shuffle(cands)
    dead_count = 0
    for x, y, d_near in cands:
        if len(tree_pts) >= 72:
            break
        if any((x - t[0]) ** 2 + (y - t[1]) ** 2 < 7.4 ** 2 for t in tree_pts):
            continue
        # local coordinates relative to lake/ramble
        lake_d = math.hypot(x - 40.0, y + 22.0)
        ramble = (x < -18 and y < 8)
        conifer_zone = (y < -48 or x < -58 or y > 55)
        if lake_d < 27:
            sp = rng.choices(["orn", "elm", "oak", "conifer"], weights=[0.42, 0.33, 0.20, 0.05])[0]
        elif ramble:
            sp = rng.choices(["oak", "elm", "orn", "conifer", "dead"], weights=[0.36, 0.24, 0.15, 0.18, 0.07])[0]
        elif conifer_zone:
            sp = rng.choices(["oak", "elm", "orn", "conifer", "dead"], weights=[0.28, 0.26, 0.12, 0.31, 0.03])[0]
        else:
            sp = rng.choices(["oak", "elm", "orn", "conifer", "dead"], weights=[0.41, 0.30, 0.18, 0.10, 0.01])[0]
        if sp == "dead" and dead_count >= 2:
            sp = "oak"
        if sp == "dead":
            dead_count += 1
        asset = rng.choice(TREE_VARIANTS[sp])
        # nearest path sample for billboard facing
        best = (1e18, None)
        for pid, p in route["paths"].items():
            for i, pt in enumerate(p["points"]):
                dd = (pt[0] - x) ** 2 + (pt[1] - y) ** 2
                if dd < best[0]:
                    best = (dd, pt)
        nx, ny = best[1][0], best[1][1]
        d_path = math.sqrt(best[0])
        lod = "LOD0" if d_path <= 30.0 else "LOD1"
        yaw = yaw_toward(nx - x, ny - y) + rng.uniform(-0.18, 0.18)
        sc = rng.uniform(0.93, 1.06)
        zz = tz(x, y) - 0.06
        use_obj = asset if lod == "LOD0" else asset + "_LOD1"
        add(asset, (x, y, zz), yaw, path_id=None, s_m=None, variant=asset.split("_")[-1], scale=(sc, sc, sc), lod=lod, use_object=use_obj,
            note=f"tree scatter; species={sp}; nearest path {d_path:.1f}m; billboard local -Y faces path")
        tree_pts.append((x, y, d_path, sp))

    # ---------------- bushes near edges (36)
    bushes = []
    bush_tries = 0
    while len(bushes) < 36 and bush_tries < 900:
        bush_tries += 1
        pid = rng.choice(["P01_Drive", "P02_Walk", "P03_Ramble", "P04_LakeEdge"])
        p = route["paths"][pid]
        s = rng.uniform(7.0, p["length"] - 6.0)
        side = rng.choice([-1, 1])
        rc = corridor_radius(p)
        lat = side * (rc + rng.uniform(0.9, 2.8))
        x, y, z, tx, ty = at(pid, s, lat)
        if pid == "P02_Walk" and (abs(s - sc1_a) < 1.7 or abs(s - sc2_a) < 1.7):
            continue
        if pid == "P03_Ramble" and abs(s - arch_s) < 3.2:
            continue
        if lake_sd(x, y, layout) < 0.9:
            continue
        if shortcut_min_dist(x, y, route) < 1.5:
            continue
        if near_xy(x, y, rock_pts, 1.5) or near_xy(x, y, [(t[0], t[1]) for t in tree_pts], 1.8):
            continue
        if near_xy(x, y, lamp_pts, 1.2) or near_xy(x, y, [(b[0], b[1]) for b in bench_pts], 1.2):
            continue
        if any((x - b[0]) ** 2 + (y - b[1]) ** 2 < 1.8 ** 2 for b in bushes):
            continue
        var = rng.choice(["V1", "V2", "V3", "V4"])
        sc = rng.uniform(0.85, 1.2)
        add(f"SM_Park_Bush_{var}", (x, y, tz(x, y) - 0.05), rng.uniform(0, 6.28), path_id=pid, s_m=s, lateral_m=lat, variant=var,
            scale=(sc, sc, sc), note="shrub scatter near path edge")
        bushes.append((x, y))

    # ---------------- groundcover: ferns/tufts near edges, reeds along lake shore
    gc_count = 0; tries = 0
    while gc_count < 52 and tries < 500:
        tries += 1
        pid = rng.choice(["P02_Walk", "P03_Ramble", "P04_LakeEdge"])
        p = route["paths"][pid]
        s = rng.uniform(6.0, p["length"] - 5.0)
        side = rng.choice([-1, 1])
        lat = side * (corridor_radius(p) + rng.uniform(0.35, 1.15))
        x, y, z, tx, ty = at(pid, s, lat)
        if lake_sd(x, y, layout) < 0.4:
            continue
        if shortcut_min_dist(x, y, route) < 0.8:
            continue
        if near_xy(x, y, rock_pts, 0.7):
            continue
        asset = rng.choice(["SM_Park_Fern", "SM_Park_Fern", "SM_Park_GrassTuft_A", "SM_Park_GrassTuft_B"])
        var = asset.split("_")[-1]
        sc = rng.uniform(0.8, 1.25)
        add(asset, (x, y, tz(x, y) - 0.03), rng.uniform(0, 6.28), path_id=pid, s_m=s, lateral_m=lat, variant=var, scale=(sc, sc, sc), note="groundcover scatter")
        gc_count += 1
    # reeds along lake ellipse arc (-70..120 deg), skip if in path corridor
    for k in range(16):
        ang = math.radians(-75 + k * 12.5 + rng.uniform(-3, 3))
        ex = lake_center[0] + math.cos(ang) * (rx - 0.2 + rng.uniform(-0.5, 0.6))
        ey = lake_center[1] + math.sin(ang) * (ry - 0.2 + rng.uniform(-0.5, 0.6))
        d, p, pz, side = nearest_path_info(ex, ey, route, include_bridge=True)
        if p is not None and d < max(corridor_radius(p), 1.8) + 0.7:
            continue
        zz = terrain_eval(ex, ey, route, layout)[0]
        if zz > 0.35:
            zz = -0.16
        add("SM_Park_Reeds", (ex, ey, zz), rng.uniform(0, 6.28), path_id=None, s_m=None, variant="Reeds", scale=(rng.uniform(0.85, 1.2),) * 3, note="reed clump on lake shoreline")

    # ---------------- leaf litter overlays along path edges
    for pid, count, mix in [("P01_Drive", 12, ["A", "B", "C"]), ("P02_Walk", 15, ["A", "B", "C"]), ("P03_Ramble", 15, ["B", "C", "A"]), ("P04_LakeEdge", 9, ["A", "C", "B"])]:
        p = route["paths"][pid]
        for k in range(count):
            s = 6.0 + (p["length"] - 12.0) * (k + rng.uniform(0.1, 0.9)) / count
            side = rng.choice([-1, 1])
            lat = side * (p["width"] * 0.5 - 0.18 + rng.uniform(-0.08, 0.22))
            x, y, z, tx, ty = at(pid, s, lat)
            if pid == "P03_Ramble" and (abs(s - arch_s) < 2.5 or abs(s - leaf_s) < 1.8):
                continue
            sc = rng.uniform(0.8, 1.35)
            var = mix[k % 3]
            add(f"SM_Park_LeafLitter_Patch_{var}", (x, y, z + 0.012), yaw_along(tx, ty) + rng.uniform(-0.4, 0.4), path_id=pid, s_m=s, lateral_m=lat,
                variant=var, scale=(sc, sc, 1.0), note="leaf-litter overlay on damp path edge")

    # ---------------- deferred dressing (NOT in demo assembly; showcases Sign / Skyline / optional hero)
    deferred = []
    def dadd(asset, world, yaw, variant="A", scale=(1, 1, 1), path_id=None, s_m=None, lateral_m=None, note="", materials=None):
        e = _entry(asset, world, yaw, path_id=path_id, s_m=s_m, lateral_m=lateral_m, variant=variant, scale=scale, note=note)
        e["set"] = "deferred"; e["in_demo"] = False
        if materials:
            e["materials"] = materials
        deferred.append(e)
    # banner lamp (Sign)
    x, y, z, tx, ty = at("P02_Walk", 31.0, 2.4)
    dadd("SM_Park_Lamppost_CentralPark_B", (x, y, z - 0.02), yaw_along(tx, ty), variant="B", path_id="P02_Walk", s_m=31.0, lateral_m=2.4,
         note="banner lamp showcase (MAT_Park_Sign banner)", materials=["MAT_Park_Iron", "MAT_Park_Sign"])
    # info signs
    for pid, s, lat in [("P02_Walk", 9.5, 2.9), ("P04_LakeEdge", 10.0, -3.2)]:
        x, y, z, tx, ty = at(pid, s, lat)
        c = at(pid, s); yaw = yaw_toward(c[0] - x, c[1] - y)
        dadd("SM_Park_Sign_Park_Info", (x, y, z - 0.02), yaw, path_id=pid, s_m=s, lateral_m=lat, variant="A",
             note="tilted park info lectern (Sign atlas)", materials=["MAT_Park_Iron", "MAT_Park_Sign"])
    # direction fingerposts at both junctions
    for pid, s, lat, yawadd in [("P01_Drive", route["paths"]["P01_Drive"]["length"] - 9.0, 4.1, 0.3), ("P04_LakeEdge", 5.0, -3.3, -0.4)]:
        x, y, z, tx, ty = at(pid, s, lat)
        dadd("SM_Park_Sign_Direction", (x, y, z - 0.02), yaw_along(tx, ty) + yawadd, path_id=pid, s_m=s, lateral_m=lat, variant="A",
             note="3-blade fingerpost (Sign atlas)", materials=["MAT_Park_Iron", "MAT_Park_Sign"])
    # trash cans near benches
    for k, (pid, s, lat) in enumerate([("P02_Walk", 24.5, -2.55), ("P04_LakeEdge", 17.5, -2.6), ("P02_Walk", 59.5, 2.55)]):
        x, y, z, tx, ty = at(pid, s, lat)
        dadd("SM_Park_TrashCan_Park", (x, y, z - 0.01), yaw_along(tx, ty) + 0.3, path_id=pid, s_m=s, lateral_m=lat, variant="A",
             note="green mesh bin (Sign paint green + Iron)", materials=["MAT_Park_Sign", "MAT_Park_Iron"])
    # hydrant near drive
    x, y, z, tx, ty = at("P01_Drive", 34.0, -3.95)
    dadd("SM_Park_Hydrant_Park", (x, y, tz(x, y)), yaw_along(tx, ty) + 0.5, path_id="P01_Drive", s_m=34.0, lateral_m=-3.95, variant="A",
         note="park hydrant (Sign red + Iron)", materials=["MAT_Park_Sign", "MAT_Park_Iron"])
    # hot dog cart at drive edge
    x, y, z, tx, ty = at("P01_Drive", 96.0, 4.3)
    c = at("P01_Drive", 96.0); yaw = yaw_toward(c[0] - x, c[1] - y)
    dadd("SM_Park_VendorCart_HotDog", (x, y, tz(x, y)), yaw, path_id="P01_Drive", s_m=96.0, lateral_m=4.3, variant="A",
         note="iconic vendor cart near lawn (Sign paint + Iron)", materials=["MAT_Park_Sign", "MAT_Park_Iron"])
    # Bethesda backdrop (Stone only) on far north-east rise, faces south toward lake
    dadd("SM_Park_Bethesda_Terrace_Arcade", (86.0, 56.0, base_height(86.0, 56.0) - 0.2), 0.0, variant="hero", note="optional vista backdrop on NE rise; 24m arcade faces south", materials=["MAT_Park_Stone_Block"])
    # skyline set beyond the trees: east and north-east; opaque, not in demo
    sky_layout = [(116.0, -20.0, -1.62), (116.0, 8.0, -1.50), (110.0, 38.0, -1.45), (86.0, 84.0, -1.35)]
    for i, (sx, sy, yaw) in enumerate(sky_layout, 1):
        zz = base_height(max(-92, min(88, sx)), max(-76, min(70, sy)))
        dadd(f"SM_Park_Skyline_Card_{i:02d}", (sx, sy, zz - 0.3), yaw, variant=f"{i:02d}", note="opaque far-skyline massing piece (not in measured demo)", materials=["MAT_Park_Skyline_Card"])

    return dict(placements=pl, deferred_dressing=deferred, meta=dict(seed=P.SEED, active_materials_demo=None))


def summarize_placements(placements):
    counts = {}
    for p in placements:
        counts[p["asset"]] = counts.get(p["asset"], 0) + 1
    return dict(total=len(placements), by_asset=dict(sorted(counts.items())))
