"""Spline-driven path ribbons, hub/fillet junction aprons and terrain generator for the demo slice."""
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402
from pk_common import MB, WHITE, build_mesh_object, make_ucx, convex_hull_ucx_mesh, tile_uv, iron_uv  # noqa: E402
from build_layout import derive_route  # noqa: E402

# linear-space vertex colours (multiplied by neutral grass detail texture)
GRASS = (0.24, 0.36, 0.13, 1.0)
GRASS_DRY = (0.34, 0.38, 0.15, 1.0)
GRASS_COOL = (0.20, 0.31, 0.12, 1.0)
DIRT = (0.27, 0.19, 0.11, 1.0)
LEAF_GOLD = (0.58, 0.36, 0.10, 1.0)
LEAF_RUST = (0.48, 0.20, 0.07, 1.0)
SHORE = (0.30, 0.25, 0.18, 1.0)
ASPHALT = (0.72, 0.75, 0.80, 1.0)
ASPHALT_DAMP = (0.52, 0.56, 0.64, 1.0)
DASH = (1.0, 0.94, 0.80, 1.0)


def sstep(a, b, x):
    if a == b:
        return 1.0 if x >= b else 0.0
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def mixc(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(4))


# ------------------------------------------------------------ water shapes
def _ellipse_sd(x, y, c, rx, ry):
    dx = (x - c[0]) / rx; dy = (y - c[1]) / ry
    q = math.sqrt(dx * dx + dy * dy)
    return (q - 1.0) * min(rx, ry)


def _poly_sd(x, y, pts):
    """Signed distance (negative inside) to closed polygon (approx)."""
    inside = False
    n = len(pts)
    dmin = 1e18
    for i in range(n):
        x0, y0 = pts[i]; x1, y1 = pts[(i + 1) % n]
        if ((y0 > y) != (y1 > y)) and (x < (x1 - x0) * (y - y0) / (y1 - y0 + 1e-12) + x0):
            inside = not inside
        vx, vy = x1 - x0, y1 - y0
        ll = vx * vx + vy * vy
        t = max(0.0, min(1.0, ((x - x0) * vx + (y - y0) * vy) / ll)) if ll > 1e-12 else 0.0
        d = math.hypot(x - (x0 + t * vx), y - (y0 + t * vy))
        if d < dmin:
            dmin = d
    return -dmin if inside else dmin


def lake_sd(x, y, layout):
    """Signed distance to the union of water bodies (negative inside)."""
    sds = []
    for wb in layout["water_bodies"]:
        if wb["kind"] == "ellipse":
            sds.append(_ellipse_sd(x, y, wb["center"], wb["rx"], wb["ry"]))
        else:
            sds.append(_poly_sd(x, y, wb["points"]))
    return min(sds)


# ------------------------------------------------------------ elevation & colour
def base_height(x, y):
    h = 1.15 + 0.42 * math.sin(x * 0.043 + 0.4) + 0.36 * math.cos(y * 0.052 - 0.3) + 0.26 * math.sin((x + y) * 0.031 + 1.1)
    # broad gentle hills, clamped 0..2.5 m
    h += 0.55 * math.exp(-(((x + 62) / 24) ** 2 + ((y - 34) / 20) ** 2))
    h += 0.65 * math.exp(-(((x - 36) / 26) ** 2 + ((y - 18) / 20) ** 2))
    h += 0.35 * math.exp(-(((x + 12) / 22) ** 2 + ((y + 22) / 18) ** 2))
    return max(0.05, min(2.5, h))


def nearest_path_info(x, y, route, include_bridge=False):
    best = (1e18, None, 0.0, 0.0)
    for pid, p in route["paths"].items():
        if p.get("bridge") and not include_bridge:
            continue
        s0, s1 = p["s0"], p["s1"]
        pts = p["points"]; ss = p["s"]
        for i in range(len(pts) - 1):
            if ss[i + 1] < s0 or ss[i] > s1:
                continue
            ax, ay = pts[i][0], pts[i][1]; bx, by = pts[i + 1][0], pts[i + 1][1]
            vx, vy = bx - ax, by - ay
            ll = vx * vx + vy * vy
            if ll < 1e-12:
                continue
            t = max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / ll))
            dx = x - (ax + t * vx); dy = y - (ay + t * vy)
            d = math.hypot(dx, dy)
            if d < best[0]:
                z = pts[i][2] + (pts[i + 1][2] - pts[i][2]) * t
                # side relative to travel tangent
                tx, ty = p["tx"][i], p["ty"][i]
                side = (-ty) * dx + tx * dy  # positive = left of travel
                best = (d, p, z, side)
    return best


def corridor_radius(p):
    """Outer lip of the grass verge skirt (hidden under terrain)."""
    if p["bridge"]:
        return 0.0
    if p["surface"] == "drive":
        return p["width"] * 0.5 + 0.88
    if p["surface"] == "walk":
        return p["width"] * 0.5 + 0.15 + 0.80
    return p["width"] * 0.5 + 0.70


def hole_halfwidth(p):
    """Half-width of the terrain cut under a ribbon (inside the verge skirt)."""
    if p["bridge"]:
        return 0.0
    if p["surface"] == "drive":
        return p["width"] * 0.5 + 0.50
    if p["surface"] == "walk":
        return p["width"] * 0.5 + 0.15 + 0.50
    return p["width"] * 0.5 + 0.46


def _skirt_lip(p):
    return -0.10 if p["surface"] == "drive" else (-0.12 if p["surface"] == "walk" else -0.11)


def terrain_eval(x, y, route, layout):
    """Terrain height/colour outside corridor cut loops. Inside cut loops the value is unused (triangles removed)."""
    base = base_height(x, y)
    sd = lake_sd(x, y, layout)
    water_z = -0.12
    if sd <= 0:
        z = water_z - 0.65
    elif sd < 3.2:
        z = lerp(water_z - 0.65, base, sstep(0.0, 3.2, sd))
    else:
        z = base
    d, p, pz, side = nearest_path_info(x, y, route)
    if p is not None:
        rh = hole_halfwidth(p)
        lip = _skirt_lip(p)
        bank_w = 3.2 if p["surface"] == "ramble" else (1.5 if p["surface"] == "walk" else 1.2)
        t0 = 0.30
        if d < rh + t0:
            z = pz + lip + 0.035 * sstep(0.0, 1.0, (d - rh) / t0)
        elif d < rh + t0 + bank_w:
            t = (d - (rh + t0)) / bank_w
            outer = z
            st = sstep(0.0, 1.0, t)
            z = lerp(pz + lip + 0.035, outer, st)
            if p["surface"] == "ramble":
                # uphill bank on the left/north-west side, lower on the lake side
                side_f = 1.0 if side > 0 else 0.55
                z += (0.50 * side_f) * math.sin(math.pi * t) * (1.0 - 0.25 * t)
            elif p["surface"] == "walk":
                z += 0.05 * math.sin(math.pi * t)
    # colour
    col = GRASS
    n1 = 0.5 + 0.5 * math.sin(x * 0.11 + 1.3) * math.cos(y * 0.09 - 0.4)
    col = mixc(GRASS_COOL, GRASS, n1)
    col = mixc(col, GRASS_DRY, 0.30 * (0.5 + 0.5 * math.sin(x * 0.21 - y * 0.13)))
    if sd < 3.2:
        t = 1.0 - sstep(0.0, 3.2, max(0.0, sd))
        col = mixc(col, SHORE, 0.75 * t)
        if sd < 0.4:
            col = mixc(col, DIRT, 0.55)
    if p is not None:
        if p["surface"] == "ramble":
            leaf_w = 0.50 + 0.35 * (0.5 + 0.5 * math.sin(x * 0.33 + y * 0.27))
            if d < rh + 3.2:
                t = 1.0 - sstep(rh - 0.2, rh + 3.2, d)
                col = mixc(col, mixc(LEAF_GOLD, LEAF_RUST, 0.5 + 0.5 * math.sin(x * 0.7)), leaf_w * t)
        elif p["surface"] == "walk":
            if d < rh + 1.9:
                t = 1.0 - sstep(rh - 0.2, rh + 1.9, d)
                col = mixc(col, mixc(GRASS_DRY, LEAF_GOLD, 0.35), 0.50 * t)
        else:
            if d < rh + 1.3:
                t = 1.0 - sstep(rh - 0.2, rh + 1.3, d)
                col = mixc(col, GRASS_DRY, 0.35 * t)
    for sc in route["shortcuts"]:
        dmin = 1e18
        pts = sc["samples"]
        for i in range(len(pts) - 1):
            ax, ay = pts[i][0], pts[i][1]; bx, by = pts[i + 1][0], pts[i + 1][1]
            vx, vy = bx - ax, by - ay; ll = vx * vx + vy * vy
            t = max(0.0, min(1.0, ((x - ax) * vx + (y - ay) * vy) / ll)) if ll > 1e-12 else 0.0
            dd = math.hypot(x - (ax + t * vx), y - (ay + t * vy))
            if dd < dmin:
                dmin = dd
        if dmin < 1.9:
            t = 1.0 - sstep(0.35, 1.9, dmin)
            col = mixc(col, mixc(DIRT, LEAF_GOLD, 0.38), 0.78 * t)
    shade = 0.93 + 0.09 * math.sin(x * 0.37) * math.cos(y * 0.31)
    return z, (col[0] * shade, col[1] * shade, col[2] * shade, 1.0)


def corridor_hole_loops(route):
    """Closed 2D loops (xy) bounding every terrain cut: path strips + junction hubs."""
    loops = []
    for pid, p in route["paths"].items():
        if p.get("bridge"):
            continue
        s0, s1 = p["s0"], p["s1"]
        if s1 - s0 < 0.5:
            continue
        n = max(2, int(math.ceil((s1 - s0) / 1.5)))
        rh = hole_halfwidth(p)
        left = []; right = []
        for i in range(n + 1):
            s = s0 + (s1 - s0) * i / n
            x, y, z, tx, ty = route["at"](pid, s)
            nx, ny = -ty, tx
            left.append((x + nx * rh, y + ny * rh))
            right.append((x - nx * rh, y - ny * rh))
        loops.append(left + right[::-1])
    for junc in route["junctions"]:
        J, boundary, cz = _hub_boundary(junc)
        loops.append([(float(p.x), float(p.y)) for p, z in boundary])
    return loops


def point_in_poly(x, y, poly):
    inside = False; n = len(poly)
    for i in range(n):
        x0, y0 = poly[i]; x1, y1 = poly[(i + 1) % n]
        if ((y0 > y) != (y1 > y)) and (x < (x1 - x0) * (y - y0) / (y1 - y0 + 1e-12) + x0):
            inside = not inside
    return inside


def point_in_loops(x, y, loops, eps=0.02):
    for poly in loops:
        if point_in_poly(x, y, poly):
            return True
    return False


def asphalt_col(s, x=0.0, y=0.0):
    damp = 0.5 + 0.5 * math.sin(s * 0.137 + 0.7) * math.cos(s * 0.053 + x * 0.07)
    t = sstep(0.55, 0.9, damp) * 0.65
    return mixc(ASPHALT, ASPHALT_DAMP, t)


# ------------------------------------------------------------ path ribbons
def _ring(route, pid, s):
    x, y, z, tx, ty = route["at"](pid, s)
    return x, y, z, tx, ty, -ty, tx  # cx,cy,cz,tx,ty,nx,ny (left normal)


def _pt(r, lat, dz=0.0):
    return (r[0] + r[5] * lat, r[1] + r[6] * lat, r[2] + dz)


def _strip(mb, pid, route, s0, s1, step, lat_a, lat_b, z_a, z_b, mat, color_fn, uv_fn, smooth=True, flip=None):
    n = max(1, int(math.ceil((s1 - s0) / step)))
    ss = [s0 + (s1 - s0) * i / n for i in range(n + 1)]
    for i in range(n):
        sa, sb = ss[i], ss[i + 1]
        ra, rb = _ring(route, pid, sa), _ring(route, pid, sb)
        pa0, pa1 = _pt(ra, lat_a, z_a), _pt(ra, lat_b, z_b)
        pb0, pb1 = _pt(rb, lat_a, z_a), _pt(rb, lat_b, z_b)
        # Upward-facing winding for horizontal strips; vertical strips follow lat direction/sign convention.
        rev = (lat_b > lat_a) if flip is None else flip
        if rev:
            pts = (pa0, pb0, pb1, pa1)
            uvs = [uv_fn(sa, lat_a, z_a), uv_fn(sb, lat_a, z_a), uv_fn(sb, lat_b, z_b), uv_fn(sa, lat_b, z_b)]
        else:
            pts = (pa0, pa1, pb1, pb0)
            uvs = [uv_fn(sa, lat_a, z_a), uv_fn(sa, lat_b, z_b), uv_fn(sb, lat_b, z_b), uv_fn(sb, lat_a, z_a)]
        mb.quad(*pts, mat, uv=uvs, color=color_fn(sa, lat_a), smooth=smooth)
        mb.cols[-1] = color_fn((sa + sb) * 0.5, (lat_a + lat_b) * 0.5)


def _asphalt_uv(s, lat, z=0.0):
    return ((lat + 2.5) / P.MATERIALS["MAT_Park_Asphalt"]["tile"], s / P.MATERIALS["MAT_Park_Asphalt"]["tile"])


def _stone_uv(s, lat, z=0.0, tile=1.5):
    return (s / tile, (lat + z * 0.85 + 0.5) * 0.35)


def _grass_uv(s, lat, z=0.0, tile=4.0):
    return ((lat + z * 0.3) / tile, s / tile)


def add_drive_ribbon(mb, pid, route, s0, s1):
    w = route["paths"][pid]["width"]; hw = w * 0.5
    lats = [-hw, -hw * 0.5, 0.0, hw * 0.5, hw]
    zs = [0.012, 0.035, 0.045, 0.035, 0.012]
    for j in range(len(lats) - 1):
        _strip(mb, pid, route, s0, s1, 2.0, lats[j], lats[j + 1], zs[j], zs[j + 1], "MAT_Park_Asphalt",
               lambda s, lat: asphalt_col(s), _asphalt_uv)
    # grass verge skirts, two strips each side
    for sign in (-1, 1):
        _strip(mb, pid, route, s0, s1, 2.0, sign * hw, sign * (hw + 0.35), 0.008, -0.035, "MAT_Park_Grass",
               lambda s, lat: GRASS, _grass_uv)
        _strip(mb, pid, route, s0, s1, 2.0, sign * (hw + 0.35), sign * (hw + 0.88), -0.035, -0.24, "MAT_Park_Grass",
               lambda s, lat: GRASS, _grass_uv)
    # worn dashed bike-lane edge (right side, slightly raised; same asphalt material, cream vertex colour)
    dash_lat = -2.22; dash_w = 0.15; step = 4.2; dash_len = 1.65
    s = s0 + 2.2
    while s + dash_len < s1 - 1.2:
        for k in range(2):
            sa = s + dash_len * k / 2; sb = s + dash_len * (k + 1) / 2
            ra, rb = _ring(route, pid, sa), _ring(route, pid, sb)
            za = 0.045 * (1 - (abs(dash_lat) / hw) ** 2) + 0.012
            pa0, pa1 = _pt(ra, dash_lat - dash_w * 0.5, za), _pt(ra, dash_lat + dash_w * 0.5, za)
            pb0, pb1 = _pt(rb, dash_lat - dash_w * 0.5, za), _pt(rb, dash_lat + dash_w * 0.5, za)
            uv = [((dash_lat - dash_w * 0.5 + 2.5) / 3.0, sa / 3.0), ((dash_lat + dash_w * 0.5 + 2.5) / 3.0, sa / 3.0),
                  ((dash_lat + dash_w * 0.5 + 2.5) / 3.0, sb / 3.0), ((dash_lat - dash_w * 0.5 + 2.5) / 3.0, sb / 3.0)]
            # Worn paint: break some dashes at low-frequency intervals
            wear = 0.5 + 0.5 * math.sin(s * 0.31 + 1.7) * math.cos(s * 0.12)
            uv_r = [uv[0], uv[3], uv[2], uv[1]]
            mb.quad(pa0, pb0, pb1, pa1, "MAT_Park_Asphalt", uv=uv_r, color=DASH if wear > 0.22 else ASPHALT, smooth=True)
        s += step


def add_walk_ribbon(mb, pid, route, s0, s1):
    w = route["paths"][pid]["width"]; hw = w * 0.5
    tile = P.MATERIALS["MAT_Park_Asphalt"]["tile"]
    lats = [-hw, -hw * 0.34, hw * 0.34, hw]
    zs = [0.03, 0.048, 0.048, 0.03]
    for j in range(len(lats) - 1):
        _strip(mb, pid, route, s0, s1, 2.0, lats[j], lats[j + 1], zs[j], zs[j + 1], "MAT_Park_Asphalt",
               lambda s, lat: asphalt_col(s + 13.0), lambda s, lat, z=0.0: ((lat + z * 0.15) / tile, s / tile))
    # 15 cm stone curbs (inner face, top, outer face), raised 0.10 above asphalt
    for sign in (-1, 1):
        a = sign * hw; b = sign * (hw + 0.15)
        _strip(mb, pid, route, s0, s1, 2.0, a, a, 0.015, 0.125, "MAT_Park_Stone_Block", lambda s, l: WHITE, _stone_uv, flip=(sign > 0))
        _strip(mb, pid, route, s0, s1, 2.0, a, b, 0.125, 0.125, "MAT_Park_Stone_Block", lambda s, l: WHITE, _stone_uv)
        _strip(mb, pid, route, s0, s1, 2.0, b, b, 0.125, -0.12, "MAT_Park_Stone_Block", lambda s, l: WHITE, _stone_uv)
        # grass verge (two strips), outer lip buried below terrain
        _strip(mb, pid, route, s0, s1, 2.0, b, b + 0.32, 0.10, -0.06, "MAT_Park_Grass", lambda s, l: GRASS, _grass_uv)
        _strip(mb, pid, route, s0, s1, 2.0, b + 0.32, b + 0.80, -0.06, -0.22, "MAT_Park_Grass", lambda s, l: GRASS, _grass_uv)


def add_ramble_ribbon(mb, pid, route, s0, s1):
    w = route["paths"][pid]["width"]; hw = w * 0.5
    tile = P.MATERIALS["MAT_Park_PathDirt"]["tile"]
    lats = [-hw, -hw * 0.33, hw * 0.33, hw]
    zs = [0.025, 0.05, 0.05, 0.025]
    for j in range(len(lats) - 1):
        _strip(mb, pid, route, s0, s1, 2.0, lats[j], lats[j + 1], zs[j], zs[j + 1], "MAT_Park_PathDirt",
               lambda s, lat: WHITE, lambda s, lat, z=0.0: ((lat + hw + z * 0.12) / tile, s / tile))
    for sign in (-1, 1):
        b = sign * hw
        _strip(mb, pid, route, s0, s1, 2.0, b, b + sign * 0.28, 0.035, -0.05, "MAT_Park_Grass", lambda s, l: GRASS, _grass_uv)
        _strip(mb, pid, route, s0, s1, 2.0, b + sign * 0.28, b + sign * 0.70, -0.05, -0.22, "MAT_Park_Grass", lambda s, l: GRASS, _grass_uv)
    # irregular rock edging blocks
    rng = __import__("random").Random(77 + int(s0 * 10))
    s = s0 + 0.8
    while s < s1 - 0.8:
        for sign in (-1, 1):
            if rng.random() < 0.14:
                continue
            lat = sign * (hw + 0.07) + rng.uniform(-0.025, 0.025)
            r = _ring(route, pid, s + rng.uniform(-0.18, 0.18))
            yaw = math.atan2(r[3], -r[4]) + rng.uniform(-0.12, 0.12)
            sx = rng.uniform(0.20, 0.30); sy = rng.uniform(0.35, 0.55); sz = rng.uniform(0.10, 0.16)
            cx, cy, cz = _pt(r, lat, 0.02 + sz * 0.25)
            mb.box((cx, cy, cz), (sx, sy, sz), "MAT_Park_Stone_Block", rot=(0, 0, yaw),
                   uv_region=None, uv_scale=1.0, color=WHITE)
        s += rng.uniform(1.6, 2.3)


def _hub_boundary(junc):
    J = Vector(junc["center"])
    arms = []
    for a in junc["arms"]:
        C = Vector((a["pos"][0], a["pos"][1])); d = Vector((a["out_dir"][0], a["out_dir"][1])).normalized()
        n = Vector((-d.y, d.x))
        hw = a["half_width"]
        z = a["pos"][2]
        theta = math.atan2(d.y, d.x)
        arms.append(dict(a=a, C=C, d=d, n=n, hw=hw, z=z, theta=theta, left=C + n * hw, right=C - n * hw))
    arms.sort(key=lambda x: x["theta"])
    boundary = []  # (Vector xy, z)

    def fillet(p0, p1, d0, d1, z0, z1, k=5):
        den = d0.x * d1.y - d0.y * d1.x
        M = None
        if abs(den) > 1e-5:
            diff = p1 - p0
            t = (diff.x * d1.y - diff.y * d1.x) / den
            u = (diff.x * d0.y - diff.y * d0.x) / den
            cand = p0 + d0 * t
            if t > 0.05 and u > 0.05 and (cand - p0).length < 8.0 and (cand - p1).length < 8.0:
                M = cand
        if M is None:
            mid = (p0 + p1) * 0.5
            M = mid - (p0 - p1).normalized() * 0.15
        pts = []
        for i in range(1, k + 1):
            t = i / (k + 1)
            q = p0 * ((1 - t) ** 2) + M * (2 * t * (1 - t)) + p1 * (t ** 2)
            pts.append((q, z0 + (z1 - z0) * t))
        return pts

    n_arms = len(arms)
    for i, arm in enumerate(arms):
        nxt = arms[(i + 1) % n_arms]
        boundary.append((arm["right"], arm["z"]))
        boundary.append((arm["left"], arm["z"]))
        boundary.extend(fillet(arm["left"], nxt["right"], arm["d"], nxt["d"], arm["z"], nxt["z"]))
    cz = sum(a["z"] for a in arms) / n_arms
    return J, boundary, cz


def build_hub(mb, junc, route=None):
    J, boundary, cz = _hub_boundary(junc)
    tile = P.MATERIALS["MAT_Park_Asphalt"]["tile"]
    center = (J.x, J.y, cz)
    n = len(boundary)
    for i in range(n):
        (p0, z0), (p1, z1) = boundary[i], boundary[(i + 1) % n]
        a = Vector((p0.x, p0.y, z0)); b = Vector((p1.x, p1.y, z1))
        uv = [(J.x / tile, J.y / tile), (a.x / tile, a.y / tile), (b.x / tile, b.y / tile)]
        mb.tri(center, tuple(a), tuple(b), "MAT_Park_Asphalt", uv=uv, color=asphalt_col(i * 1.7 + J.x), smooth=True)


# ------------------------------------------------------------ collision generators
def ribbon_ucx(name_sm, idx, pid, route, s0, s1, width, z_top=0.06, chunk=9.0, curb=False):
    out = []
    s = s0
    k = idx
    while s < s1 - 0.01:
        e = min(s1, s + chunk)
        mid = (s + e) * 0.5
        # split into 2m wedges to follow slopes
        verts = []
        n = max(1, int(math.ceil((e - s) / 4.0)))
        for j in range(n + 1):
            sj = s + (e - s) * j / n
            r = _ring(route, pid, sj)
            l = _pt(r, width * 0.5, z_top); rr = _pt(r, -width * 0.5, z_top)
            lb = _pt(r, width * 0.5, -0.30); rb = _pt(r, -width * 0.5, -0.30)
            verts.extend([l, rr, lb, rb])
        v, f = convex_hull_ucx_mesh(verts)
        out.append(make_ucx(name_sm, k, [("hull", v, f)], _ucx_collection()))
        k += 1
        if curb and width < 4.0:
            # left & right curb strip hulls as their own hulls
            for side in (-1, 1):
                cv = []
                for j in range(n + 1):
                    sj = s + (e - s) * j / n
                    r = _ring(route, pid, sj)
                    lat_i = side * width * 0.5; lat_o = side * (width * 0.5 + 0.16)
                    cv.extend([_pt(r, lat_i, 0.12), _pt(r, lat_o, 0.12), _pt(r, lat_i, -0.05), _pt(r, lat_o, -0.05)])
                v2, f2 = convex_hull_ucx_mesh(cv)
                out.append(make_ucx(name_sm, k, [("hull", v2, f2)], _ucx_collection()))
                k += 1
        s = e
    return out


def _ucx_collection():
    col = bpy.data.collections.get("PARK_COLLISION_TMP")
    if col is None:
        col = bpy.data.collections.new("PARK_COLLISION_TMP")
        bpy.context.scene.collection.children.link(col)
    return col


# ------------------------------------------------------------ demo base generator
def _triangulate_terrain(route, layout, step=4.0):
    """Constrained-Delaunay terrain with corridor loops cut out cleanly (triangles inside loops removed)."""
    from mathutils.geometry import delaunay_2d_cdt
    x0, x1, y0, y1 = -95.0, 90.0, -78.0, 72.0
    loops = corridor_hole_loops(route)
    pts = []; edges = []
    # outer rectangle boundary loop
    nx = int(round((x1 - x0) / step)); ny = int(round((y1 - y0) / step))
    outer = []
    for i in range(nx): outer.append((x0 + (x1 - x0) * i / nx, y0))
    for j in range(ny): outer.append((x1, y0 + (y1 - y0) * j / ny))
    for i in range(nx): outer.append((x1 - (x1 - x0) * i / nx, y1))
    for j in range(ny): outer.append((x0, y1 - (y1 - y0) * j / ny))
    base = len(pts); pts.extend(outer)
    for i in range(len(outer)): edges.append((base + i, base + (i + 1) % len(outer)))
    # hole boundary loops (path corridors + hubs)
    for lp in loops:
        base = len(pts); pts.extend(lp)
        for i in range(len(lp)): edges.append((base + i, base + (i + 1) % len(lp)))
    # interior grid points outside holes
    for j in range(1, ny):
        y = y0 + (y1 - y0) * j / ny
        for i in range(1, nx):
            x = x0 + (x1 - x0) * i / nx
            if not point_in_loops(x, y, loops):
                pts.append((x, y))
    res = delaunay_2d_cdt([Vector((p[0], p[1])) for p in pts], edges, [], 1, 1e-5)
    out_v, out_e, out_f = res[0], res[1], res[2]
    mb = MB()
    tile_g = P.MATERIALS["MAT_Park_Grass"]["tile"]
    for f in out_f:
        pa, pb, pc = out_v[f[0]], out_v[f[1]], out_v[f[2]]
        cx, cy = (pa.x + pb.x + pc.x) / 3.0, (pa.y + pb.y + pc.y) / 3.0
        if point_in_loops(cx, cy, loops):
            continue
        area = abs((pb.x - pa.x) * (pc.y - pa.y) - (pb.y - pa.y) * (pc.x - pa.x))
        if area < 1e-6:
            continue
        za, ca = terrain_eval(pa.x, pa.y, route, layout)
        zb, cb = terrain_eval(pb.x, pb.y, route, layout)
        zc, cc = terrain_eval(pc.x, pc.y, route, layout)
        A = (pa.x, pa.y, za); B = (pb.x, pb.y, zb); C = (pc.x, pc.y, zc)
        # enforce CCW winding seen from +Z so normals face up
        if ((pb.x - pa.x) * (pc.y - pa.y) - (pb.y - pa.y) * (pc.x - pa.x)) < 0:
            B, C = C, B; cb, cc = cc, cb
        col = tuple((ca[k] + cb[k] + cc[k]) / 3.0 for k in range(4))
        uv = [tile_uv("MAT_Park_Grass", p[0], p[1]) for p in (A, B, C)]
        mb.tri(A, B, C, "MAT_Park_Grass", uv=uv, color=col, smooth=True)
    return mb, loops


def build_demo_base(collection_terrain, collection_paths, materials, route, layout):
    """Builds demo terrain, ribbons, aprons + UCX. Returns list of record dicts."""
    records = []
    # --- terrain constrained triangulation cut around corridor loops
    mb, loops = _triangulate_terrain(route, layout, step=4.0)
    ter = build_mesh_object("SM_Park_Demo_Terrain", mb, collection_terrain, materials, asset=True)
    ter["pk_demo_only"] = True; ter["pk_category"] = "PARK_TERRAIN"; ter["pk_budget"] = P.BUDGETS["SM_Park_Demo_Terrain"]
    ter["pk_notes"] = "Constrained-Delaunay terrain (4m grid + corridor cut loops, 2.7-4k tris), vertex-colour grass/dirt/leaf blend"
    ucx_ter = []
    # terrain collision chunks from the 4.5m design grid (hidden under path slabs inside corridors)
    step_c = 4.5; x0, x1, y0, y1 = -95.0, 90.0, -78.0, 72.0
    nx_c = int(round((x1 - x0) / step_c)) + 1; ny_c = int(round((y1 - y0) / step_c)) + 1
    hgt = [[terrain_eval(x0 + i * step_c, y0 + j * step_c, route, layout)[0] for i in range(nx_c)] for j in range(ny_c)]
    csize = 4; k = 1
    for cj in range(0, ny_c - 1, csize):
        for ci in range(0, nx_c - 1, csize):
            j2 = min(ny_c - 1, cj + csize); i2 = min(nx_c - 1, ci + csize)
            pts = []
            for jj in range(cj, j2 + 1):
                for ii in range(ci, i2 + 1):
                    pts.append((x0 + ii * step_c, y0 + jj * step_c, hgt[jj][ii]))
            pts += [(px, py, pz - 0.8) for (px, py, pz) in list(pts)]
            v, f = convex_hull_ucx_mesh(pts)
            ucx_ter.append(make_ucx("SM_Park_Demo_Terrain", k, [("hull", v, f)], _ucx_collection()))
            k += 1
    ter["pk_ucx_count"] = len(ucx_ter)

    # --- path ribbons grouped by surface
    groups = {
        "SM_Park_Demo_Path_Drive": [("P01_Drive", add_drive_ribbon), ("S01_DriveStub_N", add_drive_ribbon), ("S02_DriveStub_S", add_drive_ribbon)],
        "SM_Park_Demo_Path_Walk": [("P02_Walk", add_walk_ribbon), ("P04_LakeEdge", add_walk_ribbon)],
        "SM_Park_Demo_Path_Ramble": [("P03_Ramble", add_ramble_ribbon)],
    }
    for name, parts in groups.items():
        mb = MB()
        for pid, fn in parts:
            p = route["paths"][pid]
            fn(mb, pid, route, p["s0"], p["s1"])
        ob = build_mesh_object(name, mb, collection_paths, materials, asset=True)
        ob["pk_demo_only"] = True; ob["pk_category"] = "PARK_PATHS"; ob["pk_budget"] = 20000; ob["pk_notes"] = "Spline ribbon generated from park_layout.json"
        # collision
        ucx = []
        for pid, _fn in parts:
            p = route["paths"][pid]
            ucx += ribbon_ucx(name, len(ucx) + 1, pid, route, p["s0"], p["s1"], p["width"], z_top=0.06, chunk=10.0, curb=(p["surface"] == "walk"))
        ob["pk_ucx_count"] = len(ucx)
        records.append(dict(name=name, obj=ob, ucx=len(ucx), category="PARK_PATHS", demo_only=True, budget=20000, notes=ob["pk_notes"]))
    # --- junction aprons
    for junc in route["junctions"]:
        name = f"SM_Park_Demo_Apron_{junc['id']}"
        mb = MB()
        build_hub(mb, junc, route)
        ob = build_mesh_object(name, mb, collection_paths, materials, asset=True)
        ob["pk_demo_only"] = True; ob["pk_category"] = "PARK_PATHS"; ob["pk_budget"] = 400
        ucx = []
        # hub collision as one flat convex hull octagon-ish at z of J1/J2
        cx, cy, cz = junc["center"]
        pts = []
        for arm in junc["arms"]:
            px, py, pz = arm["pos"]; dx, dy = arm["out_dir"]
            nx, ny = -dy, dx; hw = arm["half_width"]
            for sg in (-1, 1):
                p = (px + nx * hw * sg, py + ny * hw * sg, pz + 0.06)
                pts.append(p); pts.append((p[0], p[1], p[2] - 0.4))
        pts += [(cx, cy, cz + 0.06), (cx, cy, cz - 0.4)]
        v, f = convex_hull_ucx_mesh(pts)
        ucx.append(make_ucx(name, 1, [("hull", v, f)], _ucx_collection()))
        ob["pk_ucx_count"] = 1
        records.append(dict(name=name, obj=ob, ucx=1, category="PARK_PATHS", demo_only=True, budget=400, notes="Hub + quadratic fillet junction apron"))
    # terrain record first
    records.insert(0, dict(name="SM_Park_Demo_Terrain", obj=ter, ucx=len(ucx_ter), category="PARK_TERRAIN", demo_only=True, budget=20000, notes=ter["pk_notes"]))
    return records


def build_splines_collection(collection, route):
    """Create SPL_Park_* editable curves (not exported)."""
    for pid, p in route["paths"].items():
        cu = bpy.data.curves.new(f"SPL_Park_{pid}", "CURVE")
        cu.dimensions = "3D"; cu.resolution_u = 4; cu.bevel_depth = 0.04; cu.bevel_resolution = 0
        sp = cu.splines.new("POLY")
        pts = p["points"]
        sp.points.add(len(pts) - 1)
        for i, pt in enumerate(pts):
            sp.points[i].co = (pt[0], pt[1], pt[2] + 0.06, 1.0)
        ob = bpy.data.objects.new(f"SPL_Park_{pid}", cu)
        collection.objects.link(ob)
        ob["pk_spline_path"] = pid
        ob.hide_render = True
    for sc in route["shortcuts"]:
        cu = bpy.data.curves.new(f"SPL_Park_{sc['id']}", "CURVE")
        cu.dimensions = "3D"; cu.bevel_depth = 0.03
        sp = cu.splines.new("POLY"); pts = sc["samples"]; sp.points.add(len(pts) - 1)
        for i, pt in enumerate(pts):
            sp.points[i].co = (pt[0], pt[1], pt[2], 1.0)
        ob = bpy.data.objects.new(f"SPL_Park_{sc['id']}", cu)
        collection.objects.link(ob); ob.hide_render = True
