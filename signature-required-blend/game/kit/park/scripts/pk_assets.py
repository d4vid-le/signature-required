"""Procedural hardscape, nature props, border, skyline, vendor cart and generic path pieces.

All builders append faces to pk_common.MB and return asset records. Units metres; forward -Y; origin on ground.
"""
import math
import random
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
from pk_common import (MB, WHITE, build_mesh_object, make_ucx, convex_hull_ucx_mesh, iron_uv, wood_uv, tile_uv,  # noqa: E402
                       region_uv, _mb_box_raw, ensure_collection)
import pk_paths  # noqa: E402
from build_foliage import _card, PALETTES  # noqa: E402

IRON = "MAT_Park_Iron"; STONE = "MAT_Park_Stone_Block"; WOOD = "MAT_Park_Wood"; SIGN = "MAT_Park_Sign"
GRASS = "MAT_Park_Grass"; ASPHALT = "MAT_Park_Asphalt"; DIRT = "MAT_Park_PathDirt"; ROCK = "MAT_Park_Rock"
BARK = "MAT_Park_Bark"; FOLIAGE = "MAT_Park_Foliage"; WATER = "MAT_Park_Water"; SKY = "MAT_Park_Skyline_Card"
IB = P.IRON_REGIONS["black"]; IW = P.IRON_REGIONS["white"]; IG = P.IRON_REGIONS["glass"]


def finish(name, mb, col, materials, ucx_specs, category, budget, notes=""):
    ob = build_mesh_object(name, mb, col, materials, asset=True)
    ob["pk_category"] = category; ob["pk_budget"] = budget; ob["pk_notes"] = notes
    for i, spec in enumerate(ucx_specs or []):
        make_ucx(name, i + 1, spec, col)
    ob["pk_ucx_count"] = len(ucx_specs or [])
    # Masters live in the library (hidden in the assembled demo view); demo instances are linked duplicates in PARK_DEMO.
    ob.hide_render = True
    try:
        ob.hide_set(True)
    except Exception:
        pass
    return dict(name=name, obj=ob, ucx=len(ucx_specs or []), category=category, budget=budget, notes=notes)


def irc(region): return P.IRON_REGIONS[region]
def wrc(region): return P.WOOD_REGIONS[region]
def src(region): return P.SIGN_REGIONS[region]


# ====================================================================== generic path pieces
def _fake_route(frame_fn, width):
    return {"paths": {"X": {"width": width}}, "at": lambda pid, s: frame_fn(s)}


def _straight_frame(L):
    def f(s):
        s = max(0.0, min(L, s))
        return (0.0, L * 0.5 - s, 0.0, 0.0, -1.0)
    return f


def _curve_frame(R, direction):
    L = R * math.pi * 0.5
    def f(s):
        a = max(0.0, min(math.pi * 0.5, s / R))
        if direction == "L":
            x = R - R * math.cos(a) - R * 0.5; y = -R * math.sin(a) + R * 0.5
            tx, ty = math.sin(a), -math.cos(a)
        else:
            x = -R + R * math.cos(a) + R * 0.5; y = -R * math.sin(a) + R * 0.5
            tx, ty = -math.sin(a), -math.cos(a)
        return (x, y, 0.0, tx, ty)
    return f, L


def _generic_ucx(frame_fn, L, hw, curb):
    specs = []
    pts = []
    for i in range(9):
        s = L * i / 8.0
        x, y, z, tx, ty = frame_fn(s)
        nx, ny = -ty, tx
        for sg in (-1, 1):
            px = x + nx * hw * sg; py = y + ny * hw * sg
            pts.append((px, py, 0.07)); pts.append((px, py, -0.20))
    v, f = convex_hull_ucx_mesh(pts)
    specs.append([("hull", v, f)])
    if curb:
        for sg in (-1, 1):
            cpts = []
            for i in range(7):
                s = L * i / 6.0
                x, y, z, tx, ty = frame_fn(s)
                nx, ny = -ty, tx
                for lat in (hw, hw + 0.17):
                    px = x + nx * lat * sg; py = y + ny * lat * sg
                    cpts.append((px, py, 0.13)); cpts.append((px, py, 0.0))
            v2, f2 = convex_hull_ucx_mesh(cpts)
            specs.append([("hull", v2, f2)])
    return specs


def build_generic_paths(col, materials):
    recs = []
    # --- walk straight
    L = 4.0; fr = _straight_frame(L); fake = _fake_route(fr, 2.6)
    for name, kind in [("SM_Park_Path_Walk_Str", "walk_str")]:
        mb = MB(); pk_paths.add_walk_ribbon(mb, "X", fake, 0.0, L)
        recs.append(finish(name, mb, col, materials, _generic_ucx(fr, L, 1.3, True), "PARK_PATHS", 400,
                           "Generic walk greybox: 4.0m along Y, 2.6m asphalt + 0.15m curbs, 0.8m verge; ports (0,+2)->(0,-2)"))
    for name, d in [("SM_Park_Path_Walk_Curve_L", "L"), ("SM_Park_Path_Walk_Curve_R", "R")]:
        R = 6.0; fr, Lc = _curve_frame(R, d); fake = _fake_route(fr, 2.6)
        mb = MB(); pk_paths.add_walk_ribbon(mb, "X", fake, 0.0, Lc)
        rec = finish(name, mb, col, materials, _generic_ucx(fr, Lc, 1.3, True), "PARK_PATHS", 400,
                     f"Generic walk 90deg curve R={R:.1f}m, length {Lc:.2f}m; local ports at (-3,+3) and (+3,-3) (L) / (+3,+3) to (-3,-3) (R), width 2.6m")
        recs.append(rec)
    # --- ramble straight + curves
    Rspec = 1.8
    L = 4.0; fr = _straight_frame(L); fake = _fake_route(fr, Rspec)
    mb = MB(); pk_paths.add_ramble_ribbon(mb, "X", fake, 0.0, L)
    recs.append(finish("SM_Park_Path_Ramble_Str", mb, col, materials, _generic_ucx(fr, L, 0.9, False), "PARK_PATHS", 400,
                       "Generic Ramble greybox: 4.0m along Y, 1.8m dirt + irregular rock edge + 0.7m verge; ports (0,+2)->(0,-2)"))
    for name, d in [("SM_Park_Path_Ramble_Curve_L", "L"), ("SM_Park_Path_Ramble_Curve_R", "R")]:
        R = 4.0; fr, Lc = _curve_frame(R, d); fake = _fake_route(fr, Rspec)
        mb = MB(); pk_paths.add_ramble_ribbon(mb, "X", fake, 0.0, Lc)
        recs.append(finish(name, mb, col, materials, _generic_ucx(fr, Lc, 0.9, False), "PARK_PATHS", 400,
                           f"Generic Ramble 90deg curve R={R:.1f}m, length {Lc:.2f}m, width 1.8m; ports at (+-2 offset) as documented"))
    # --- junctions Y and T (asphalt hub, 3 ports, 2.6m width)
    jdefs = {
        "SM_Park_Junction_T": [("S", 0, -1), ("N", 0, 1), ("E", 1, 0)],
        "SM_Park_Junction_Y": [("N", 0, 1), ("SW", -math.cos(math.radians(30)), -math.sin(math.radians(30))), ("SE", math.cos(math.radians(30)), -math.sin(math.radians(30)))],
    }
    for name, arms0 in jdefs.items():
        mb = MB(); PR = 5.0; hw = 1.3; port_list = []
        arms = []
        for aid, dx, dy in arms0:
            ln = math.hypot(dx, dy); dx /= ln; dy /= ln
            px, py = dx * PR, dy * PR
            arms.append(dict(path=aid, end="start", pos=[px, py, 0.02], out_dir=[dx, dy], half_width=hw))
            port_list.append((aid, px, py, dx, dy))
        junc = dict(id=name, center=[0, 0, 0.02], arms=arms)
        pk_paths.build_hub(mb, junc, None)
        # close the port mouths with short straight pads out to PR+1.0 so pieces overlap ribbon ends cleanly
        tile = P.MATERIALS[ASPHALT]["tile"]
        for aid, px, py, dx, dy in port_list:
            nx, ny = -dy, dx
            e = 0.9
            pts = [(px - nx * hw, py - ny * hw), (px + nx * hw, py + ny * hw),
                   (px + dx * e + nx * hw, py + dy * e + ny * hw), (px + dx * e - nx * hw, py + dy * e - ny * hw)]
            uv = [((q[0]) / tile, (q[1]) / tile) for q in pts]
            z = 0.035
            mb.quad((*pts[0], z), (*pts[1], z), (*pts[2], z), (*pts[3], z), ASPHALT, uv=[uv[0], uv[1], uv[2], uv[3]], color=(0.72, 0.75, 0.8, 1), smooth=False)
        # collision: convex hull of hub+ports
        vv = []
        for aid, px, py, dx, dy in port_list:
            nx, ny = -dy, dx
            for sg in (-1, 1):
                x = px + dx * 0.9 + nx * hw * sg; y = py + dy * 0.9 + ny * hw * sg
                vv.append((x, y, 0.07)); vv.append((x, y, -0.2))
        v, f = convex_hull_ucx_mesh(vv)
        rec = finish(name, mb, col, materials, [[("hull", v, f)]], "PARK_PATHS", 400,
                     f"Generic 3-arm asphalt junction, arms {', '.join(a[0] for a in arms0)}; port centers radius {PR + 0.9:.1f}m, width 2.6m; hub+fillet, no curbs, hide 0.2m overlaps")
        recs.append(rec)
    return recs


# ====================================================================== lamps
def build_lamp(name, banner, col, materials, ucx_col):
    mb = MB()
    # base plinth, pedestal, fluted shaft, collars
    mb.tube([(0, 0, 0), (0, 0, 0.10), (0, 0, 0.24), (0, 0, 0.90)], [0.25, 0.25, 0.21, 0.13], 8, IRON, cap=True, tile_region=IB)
    mb.tube([(0, 0, 0.90), (0, 0, 1.00), (0, 0, 1.12), (0, 0, 3.42)], [0.105, 0.085, 0.060, 0.050], 8, IRON, cap=False, tile_region=IB)
    for z in (1.02, 2.20, 3.36, 3.48):
        mb.tube([(0, 0, z - 0.035), (0, 0, z + 0.035)], [0.085, 0.085], 8, IRON, cap=True, tile_region=IB)
    # lantern body: acorn shape, octagonal-ish 6 sides, black ribs + opaque glass panels inset
    z0, z1, z2, z3 = 3.50, 3.64, 4.02, 4.22
    r_base, r_mid, r_top = 0.15, 0.235, 0.165
    sides = 6
    # glass shell (slightly inset radii)
    rings = [(z0, r_base * 0.82), (z1, r_mid * 0.88), (z2, r_top * 0.88)]
    prev = None
    for zi, ri in rings:
        ring = [(math.cos(2 * math.pi * j / sides + 0.26) * ri, math.sin(2 * math.pi * j / sides + 0.26) * ri, zi) for j in range(sides)]
        if prev is not None:
            for j in range(sides):
                j2 = (j + 1) % sides
                u0, v0, u1, v1 = IG
                mb.quad(prev[j], prev[j2], ring[j2], ring[j], IRON, uv=[(u0 + (j / sides) * (u1 - u0), v0), (u0 + ((j + 1) / sides) * (u1 - u0), v0),
                                                                             (u0 + ((j + 1) / sides) * (u1 - u0), v1), (u0 + (j / sides) * (u1 - u0), v1)], smooth=True)
        prev = ring
    # glass bottom cap fan
    for j in range(sides):
        j2 = (j + 1) % sides
        u0, v0, u1, v1 = IG
        p0 = (0, 0, z0); a = prev[j] if False else [(math.cos(2 * math.pi * k / sides + 0.26) * r_base * 0.82, math.sin(2 * math.pi * k / sides + 0.26) * r_base * 0.82, z0) for k in range(sides)]
        mb.tri(p0, a[j2], a[j], IRON, uv=[(u0, v0), (u1, v0), (u1, v1)], smooth=False)
    # black cage ribs
    for j in range(sides):
        ang = 2 * math.pi * j / sides + 0.26
        pts = []
        for zi, ri in ((z0, r_base), (z1, r_mid), (z2, r_top), (z3, 0.045)):
            pts.append((math.cos(ang) * ri, math.sin(ang) * ri, zi))
        mb.tube(pts, [0.022, 0.020, 0.018, 0.022], 4, IRON, cap=False, tile_region=IB)
    # bottom rim + acorn cap + finial
    rim = [(math.cos(2 * math.pi * j / sides + 0.26) * r_base, math.sin(2 * math.pi * j / sides + 0.26) * r_base, z0) for j in range(sides)]
    for j in range(sides):
        j2 = (j + 1) % sides
        mb.tri((0, 0, z0 - 0.02), rim[j], rim[j2], IRON, uv_rect=IB, smooth=False)
    cap_b = [(math.cos(2 * math.pi * j / sides + 0.26) * r_top, math.sin(2 * math.pi * j / sides + 0.26) * r_top, z2) for j in range(sides)]
    for j in range(sides):
        j2 = (j + 1) % sides
        mb.tri((0, 0, z3 + 0.05), cap_b[j], cap_b[j2], IRON, uv_rect=IB, smooth=True)
    mb.tube([(0, 0, z3 + 0.04), (0, 0, z3 + 0.12), (0, 0, z3 + 0.24), (0, 0, z3 + 0.32)], [0.055, 0.035, 0.028, 0.006], 5, IRON, cap=True, tile_region=IB)
    # crossarm supporting lantern (decorative)
    for ang in (0.0, math.pi / 2):
        dx, dy = math.cos(ang + 0.26) * 0.0, 0
    # banner variant: bracket + cloth (Sign material)
    if banner:
        # bracket arm toward -Y and slightly +X (viewer side)
        bz = 3.12
        mb.box((0.0, -0.26, bz), (0.035, 0.52, 0.035), IRON, uv_region="iron")
        mb.tube([(0, 0, bz - 0.25), (0, -0.22, bz - 0.02), (0, -0.48, bz - 0.02)], [0.022, 0.020, 0.018], 4, IRON, tile_region=IB)
        # hanging banner: 0.62 wide (x) x 1.25 high, front/back two quads, slightly waving
        bw, bh, top = 0.62, 1.25, bz - 0.04
        xb = 0.03; yb = -0.45
        reg = src("banner_ramble")
        u0, v0, u1, v1 = reg
        for side, flip in ((0, False), (1, True)):
            yoff = yb + side * 0.012
            wave = 0.035 if side == 0 else 0.0
            pts = [(xb - bw / 2, yoff + wave, top - bh), (xb + bw / 2, yoff - wave, top - bh),
                   (xb + bw / 2 + 0.03, yoff + wave, top), (xb - bw / 2 + 0.03, yoff - wave, top)]
            uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            if flip:
                mb.quad(pts[1], pts[0], pts[3], pts[2], SIGN, uv=[uv[1], uv[0], uv[3], uv[2]])
            else:
                mb.quad(pts[0], pts[1], pts[2], pts[3], SIGN, uv=uv)
        # top/bottom banner rods
        mb.tube([(xb - bw / 2 - 0.04, yb, top + 0.01), (xb + bw / 2 + 0.06, yb, top + 0.01)], [0.016, 0.016], 4, IRON, cap=True, tile_region=IB)
        mb.tube([(xb - bw / 2 - 0.02, yb, top - bh - 0.01), (xb + bw / 2 + 0.04, yb, top - bh - 0.01)], [0.016, 0.016], 4, IRON, cap=True, tile_region=IB)
        notes = "Central Park style black cast-iron acorn lantern, 4.2m + hanging autumn banner (Sign)"
    else:
        notes = "Central Park style black cast-iron acorn lantern, 4.2m, plain; opaque cream glass panes (Iron atlas)"
    specs = [[((0, 0, 1.55), (0.36, 0.36, 3.10))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 800, notes)


# ====================================================================== benches
def build_bench(name, tone, col, materials):
    mb = MB()
    wreg = wrc(tone)
    # seat slats (4) and back slats (3): length 1.6m along X, depth along Y. Front = -Y.
    for i in range(4):
        y = -0.24 + i * 0.13
        mb.box((0, y, 0.45), (1.6, 0.105, 0.045), WOOD, uv_rect=wreg)
    for i in range(3):
        y = 0.27 + i * 0.035
        z = 0.56 + i * 0.13
        mb.box((0, y, z), (1.6, 0.045, 0.105), WOOD, rot=(-0.16, 0, 0), uv_rect=wreg)
    # cast-iron ends: two side frames built from slim boxes
    for sx in (-0.72, 0.72):
        mb.box((sx, -0.22, 0.23), (0.055, 0.06, 0.46), IRON, uv_rect=IB)              # front leg
        mb.box((sx, 0.22, 0.48), (0.055, 0.06, 0.96), IRON, rot=(-0.16, 0, 0), uv_rect=IB)  # back upright
        mb.box((sx, 0.0, 0.62), (0.065, 0.60, 0.055), IRON, uv_rect=IB)              # armrest
        mb.box((sx, 0.02, 0.26), (0.05, 0.50, 0.05), IRON, rot=(0.0, 0, 0), uv_rect=IB)  # side stretcher
        mb.box((sx, -0.28, 0.05), (0.085, 0.18, 0.06), IRON, uv_rect=IB)             # front foot
        mb.box((sx, 0.28, 0.05), (0.085, 0.18, 0.06), IRON, uv_rect=IB)              # back foot
    # bolt heads on slats (visual, tiny boxes) -> skip to keep budget
    specs = [[((-0.0, -0.03, 0.30), (1.78, 0.62, 0.58))], [((0.0, 0.33, 0.66), (1.78, 0.10, 0.68))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 400,
                  f"Park bench 1.6m, {'light oak' if tone == 'light' else 'weathered brown'} slats + cast-iron ends; faces -Y")


# ====================================================================== fences & walls
def build_picket_straight(name, col, materials):
    mb = MB()
    L = 2.0; H = 0.90
    for sy in (-0.97, 0.97):
        mb.box((0, sy, H * 0.5), (0.065, 0.065, H), IRON, uv_rect=IB)
    for z in (0.18, 0.78):
        mb.box((0, 0, z), (0.035, 1.88, 0.035), IRON, uv_rect=IB)
    # 8 flat pickets, two single-sided quads each (4 tris/picket, front/back) -> 2*12 + 2*12 + 8*4 = 80 tris
    for i in range(8):
        y = -0.77 + i * 0.22
        for nx in (-0.017, 0.017):
            if nx < 0:
                pts = [(nx, y - 0.022, 0.18), (nx, y + 0.022, 0.18), (nx, y + 0.022, 0.86), (nx, y - 0.022, 0.86)]
            else:
                pts = [(nx, y + 0.022, 0.18), (nx, y - 0.022, 0.18), (nx, y - 0.022, 0.86), (nx, y + 0.022, 0.86)]
            mb.quad(*pts, IRON, uv_rect=IB)
    specs = [[((0, 0, H * 0.5), (0.10, 2.02, H))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 80, "Iron picket fence 2m straight, 0.9m high, 8 double-sided flat pickets, <=80 tris")


def build_picket_curve(name, col, materials):
    # 72 degree arc, radius 1.6m, arc length 2.01m; runs along +Y curve (local plane XZ?)
    mb = MB(); R = 1.6; ang_tot = 2.0 / R; segs = 2
    def pos(a, off=0.0, z=0.0):
        r = R + off
        return (r * math.sin(a) - R * math.sin(ang_tot) * 0.5, r * math.cos(a) - R * math.cos(ang_tot) * 0.5, z)
    a0, a1 = -ang_tot * 0.5, ang_tot * 0.5
    # posts
    for a in (a0, a1):
        x, y, _ = pos(a)
        mb.box((x, y, 0.45), (0.065, 0.065, 0.90), IRON, uv_rect=IB)
    # curved top & bottom rails: 2 segments x 2 radial faces = 4 tris/segment/rail = 16 tris total
    for z in (0.18, 0.78):
        for k in range(segs):
            aa = a0 + ang_tot * k / segs; ab = a0 + ang_tot * (k + 1) / segs
            w = 0.018
            for off, flip in ((w, False), (-w, True)):
                pts = [pos(aa, off, z - w), pos(ab, off, z - w), pos(ab, off, z + w), pos(aa, off, z + w)]
                if flip:
                    pts = [pts[1], pts[0], pts[3], pts[2]]
                mb.quad(*pts, IRON, uv_rect=IB)
    # 8 pickets flat panels, 4 tris each = 32; rails 16; posts 24 => 72 tris
    for i in range(8):
        a = a0 + (i + 0.5) * ang_tot / 8
        for off in (-0.017, 0.017):
            p0 = pos(a - 0.012 / R, off, 0.18); p1 = pos(a + 0.012 / R, off, 0.18)
            p2 = pos(a + 0.012 / R, off, 0.86); p3 = pos(a - 0.012 / R, off, 0.86)
            if off < 0:
                mb.quad(p0, p1, p2, p3, IRON, uv_rect=IB)
            else:
                mb.quad(p1, p0, p3, p2, IRON, uv_rect=IB)
    # collision hull: arc convex hull
    cp = []
    for k in range(7):
        a = a0 + ang_tot * k / 6
        for off in (-0.06, 0.06):
            x, y, _ = pos(a, off)
            cp.append((x, y, 0.92)); cp.append((x, y, 0.0))
    v, f = convex_hull_ucx_mesh(cp)
    return finish(name, mb, col, materials, [[("hull", v, f)]], "PARK_HARDSCAPE", 80,
                  "Iron picket fence curved piece: 72deg arc R=1.6m, 2.0m arc length, 0.9m high, 8 pickets, <=80 tris")


def build_hoop_fence(name, col, materials):
    mb = MB()
    hoops = 6; L = 2.0; hw = 0.20; h = 0.38; seg = 6
    # every hoop is a semicircular flat ribbon (two sides) in the YZ plane, with hoop spacing along Y
    # hoop run across the fence? image 5: scalloped loops along fence => band spans between y0 and y0+hoop_w in Y, arc up in Z
    for i in range(hoops):
        yc = -L * 0.5 + (i + 0.5) * L / hoops
        pts = []
        for k in range(seg + 1):
            a = math.pi * k / seg
            yy = yc - math.cos(a) * hw
            zz = 0.04 + math.sin(a) * h
            pts.append((yy, zz))
        for side in (-1, 1):
            x = side * 0.014
            for k in range(seg):
                (ya, za), (yb, zb) = pts[k], pts[k + 1]
                w = 0.022
                if side > 0:
                    pa = [(x, ya, za - w), (x, yb, zb - w), (x, yb, zb + w), (x, ya, za + w)]
                else:
                    pa = [(x, yb, zb - w), (x, ya, za - w), (x, ya, za + w), (x, yb, zb + w)]
                # quad orientation mostly arbitrary for iron, double faces
                mb.quad(*pa, IRON, uv_rect=IB)
    # low horizontal tie rail (flat strip, both faces) along ground at z=0.12
    for side in (-1, 1):
        x = side * 0.03
        z0, z1 = 0.105, 0.135
        if side > 0:
            q = [(x, -1.0, z0), (x, 1.0, z0), (x, 1.0, z1), (x, -1.0, z1)]
        else:
            q = [(x, 1.0, z0), (x, -1.0, z0), (x, -1.0, z1), (x, 1.0, z1)]
        mb.quad(*q, IRON, uv_rect=IB)
    specs = [[((0, 0, 0.20), (0.12, 2.0, 0.42))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 300, "Low black iron hoop fence 2m, 0.38m high, 6 scalloped hoops, iron atlas")


def build_splitrail(name, col, materials):
    mb = MB(); wr = wrc("splitrail")
    for sy in (-0.86, 0.86):
        mb.box((0, sy, 0.50), (0.14, 0.14, 1.0), WOOD, uv_rect=wr)
    for z in (0.42, 0.78):
        mb.box((0, 0, z), (0.10, 1.92, 0.14), WOOD, rot=(0, 0, 0), uv_rect=wr)
    mb.box((0, 0, 0.60), (0.07, 1.75, 0.10), WOOD, rot=(0.57, 0, 0), uv_rect=wr)
    specs = [[((0, 0, 0.5), (0.16, 2.0, 1.0))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 240, "Split-rail wood fence 2m, 1.0m high, two posts/two rails/diagonal brace")


def build_retaining(name, kind, col, materials):
    mb = MB()
    def wall_seg(x0, y0, x1, y1, th=0.34, h=0.60):
        dx, dy = x1 - x0, y1 - y0; L = math.hypot(dx, dy); yaw = math.atan2(dx, -dy)
        cx, cy = (x0 + x1) * 0.5, (y0 + y1) * 0.5
        # body slightly battered (two boxes: lower wider, upper narrower) + cap
        mb.box((cx, cy, h * 0.36), (th, L, h * 0.72), STONE, rot=(0, 0, yaw), uv_scale=1.0)
        mb.box((cx, cy, h * 0.83), (th + 0.08, L + 0.03, h * 0.16), STONE, rot=(0, 0, yaw))
        mb.box((cx, cy, h * 0.955), (th + 0.14, L + 0.06, h * 0.09), STONE, rot=(0, 0, yaw))
    if kind == "Str":
        wall_seg(0, -1.0, 0, 1.0)
        specs = [[((0, 0, 0.3), (0.50, 2.04, 0.62))]]
        return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 120, "Stone retaining wall 2m straight, 0.6m high, 0.34-0.48m thick with coping")
    else:
        # L corner: leg along -Y and leg along +X from the corner at origin-ish
        wall_seg(0, 0, 0, -1.0)
        wall_seg(0, 0, 1.0, 0)
        specs = [[((0, -0.5, 0.3), (0.50, 1.08, 0.62))], [((0.5, 0, 0.3), (1.08, 0.50, 0.62))]]
        return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 120, "Stone retaining wall 90deg corner, two 1m legs, 0.6m high; ports at (0,-1) and (+1,0)")


# ====================================================================== small props
def build_bollard(name, col, materials):
    mb = MB()
    mb.tube([(0, 0, 0), (0, 0, 0.06), (0, 0, 0.10), (0, 0, 0.88), (0, 0, 0.93), (0, 0, 0.97), (0, 0, 1.00)],
            [0.11, 0.11, 0.095, 0.075, 0.085, 0.055, 0.006], 8, IRON, cap=True, tile_region=IB)
    specs = [[((0, 0, 0.5), (0.20, 0.20, 1.0))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 160, "Black iron park bollard, 1.0m high, domed cap")


def build_sign_info(name, col, materials):
    mb = MB()
    for sx in (-0.36, 0.36):
        mb.box((sx, 0.0, 0.58), (0.06, 0.06, 1.16), IRON, uv_rect=IB)
        mb.box((sx, 0.0, 0.03), (0.11, 0.18, 0.06), IRON, uv_rect=IB)
    # tilted panel: top surface toward -Y/up, centered at z=1.10, tilt about X by -52deg?
    # local top normal after rot X: (0, -sin a, cos a); we want normal tilted toward -Y -> a>0? Rx(a)*(0,0,1)=(0,-sin a, cos a), yes a=+50deg
    reg = src("info_panel")
    panel_rot = (math.radians(48), 0, 0)
    # frame back + panel
    mb.box((0, 0.02, 1.10), (1.03, 0.70, 0.045), IRON, rot=panel_rot, uv_rect=IB)
    # front face plate slightly above (build thin box with Sign texture mapped whole)
    mb.box((0, -0.005, 1.122), (0.97, 0.64, 0.022), SIGN, rot=panel_rot, uv_rect=reg)
    # support bracket crossbar
    mb.box((0, 0.0, 0.62), (0.80, 0.045, 0.045), IRON, uv_rect=IB)
    specs = [[((-0.18, 0, 0.58), (0.12, 0.12, 1.18))], [((0.18, 0, 0.58), (0.12, 0.12, 1.18))], [((0, 0, 1.05), (1.06, 0.78, 0.26))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 400, "Park info lectern sign on two iron posts, tilted panel, generic 'THE RAMBLE' map + braille-like dashes")


def build_sign_direction(name, col, materials):
    mb = MB()
    # post with decorative finial
    mb.tube([(0, 0, 0), (0, 0, 0.08), (0, 0, 0.16), (0, 0, 2.05), (0, 0, 2.14), (0, 0, 2.26), (0, 0, 2.34)],
            [0.075, 0.075, 0.052, 0.045, 0.065, 0.038, 0.006], 8, IRON, cap=True, tile_region=IB)
    boards = [("finger_lake", 1.80, 0.25, 0.64, 1.0), ("finger_ramble", 1.56, -0.35, 0.64, -1.0), ("finger_bridge", 1.32, 0.55, 0.64, 1.0)]
    for regname, z, yaw, length, sgn in boards:
        # board along local +X from the post, pointed tip toward +X; approximate with box + triangular tip
        c, s = math.cos(yaw), math.sin(yaw)
        reg = src(regname)
        # offset center from post along board direction (sgn mostly flip); board center 0.36m from post
        x0, x1 = 0.03, 0.03 + length
        # construct board as two quads (front/back) + top/bottom/ends using MB.quad; use full Sign region on front/back
        # local coordinates then rotate yaw
        def P2(lx, lz, off=0.0):
            wx = lx * c + off * s; wy = lx * s - off * c
            return (wx, wy, z + lz)
        w2, h2 = length * 0.5, 0.105
        u0, v0, u1, v1 = reg
        for off, flip in ((0.016, False), (-0.016, True)):
            a = P2(x0, -h2, off); b = P2(x0 + length, -h2, off); cc = P2(x0 + length, h2, off); d = P2(x0, h2, off)
            if off > 0:
                mb.quad(a, b, cc, d, SIGN, uv=[(u0, v0), (u1, v0), (u1, v1), (u0, v1)])
            else:
                mb.quad(b, a, d, cc, SIGN, uv=[(u1, v0), (u0, v0), (u0, v1), (u1, v1)])
        # thin top/bottom edges iron-colored (use IB)
        for zz, dz in ((h2, 0.018), (-h2, 0.018)):
            a = P2(x0, zz, 0.016); b = P2(x0 + length, zz, 0.016); cc = P2(x0 + length, zz - dz, 0.016) if False else P2(x0 + length, zz, -0.016); d = P2(x0, zz, -0.016)
            mb.quad(a, b, cc, d, IRON, uv_rect=IB)
        # collar bracket
        mb.box((0.02, 0, z), (0.10, 0.12, 0.24), IRON, rot=(0, 0, yaw), uv_rect=IB)
    specs = [[((0, 0, 1.15), (0.30, 0.30, 2.3))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 400, "Iron fingerpost sign, 2.3m, 3 directional blades: THE LAKE / RAMBLE PATH / BOW BRIDGE")


def build_trashcan(name, col, materials):
    mb = MB()
    sides = 10
    # body: tapered 10-sided drum in green mesh-paint atlas region
    green = src("paint_green"); u0, v0, u1, v1 = green
    rings = [(0.08, 0.25), (0.22, 0.27), (0.82, 0.32), (0.95, 0.32)]
    prev = None
    for z, r in rings:
        ring = [(math.cos(2 * math.pi * j / sides) * r, math.sin(2 * math.pi * j / sides) * r, z) for j in range(sides)]
        if prev is not None:
            for j in range(sides):
                j2 = (j + 1) % sides
                ua = u0 + (j / sides) * (u1 - u0); ub = u0 + ((j + 1) / sides) * (u1 - u0)
                va = v0 + ((z - 0.08) / 0.87) * (v1 - v0); vb = v0 + ((prev_z - 0.08) / 0.87) * (v1 - v0)
                # ring prev at lower z, current at higher z
                mb.quad(prev[j], prev[j2], ring[j2], ring[j], SIGN, uv=[(ua, va), (ub, va), (ub, vb), (ua, vb)], smooth=True)
        prev = ring; prev_z = z
    # top iron rim (flat ring strip) + bottom skirt
    for j in range(sides):
        j2 = (j + 1) % sides
        p0 = (math.cos(2 * math.pi * j / sides) * 0.32, math.sin(2 * math.pi * j / sides) * 0.32, 0.95)
        p1 = (math.cos(2 * math.pi * j2 / sides) * 0.32, math.sin(2 * math.pi * j2 / sides) * 0.32, 0.95)
        p2 = (math.cos(2 * math.pi * j2 / sides) * 0.30, math.sin(2 * math.pi * j2 / sides) * 0.30, 0.965)
        p3 = (math.cos(2 * math.pi * j / sides) * 0.30, math.sin(2 * math.pi * j / sides) * 0.30, 0.965)
        mb.quad(p0, p1, p2, p3, IRON, uv_rect=IB)
    # 4 vertical iron ribs
    for k in range(4):
        ang = k * math.pi * 0.5 + 0.15
        mb.box((math.cos(ang) * 0.30, math.sin(ang) * 0.30, 0.48), (0.045, 0.045, 0.78), IRON, rot=(0, 0, ang), uv_rect=IB)
    # dark inner lid disc at 0.86 (opaque, keeps bin readable)
    lid = [(math.cos(2 * math.pi * j / sides) * 0.285, math.sin(2 * math.pi * j / sides) * 0.285, 0.86) for j in range(sides)]
    for j in range(sides):
        mb.tri((0, 0, 0.862), lid[j], lid[(j + 1) % sides], IRON, uv_rect=IB)
    specs = [[((0, 0, 0.5), (0.62, 0.62, 0.98))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 400, "Green mesh park litter bin, 0.98m, iron rim/ribs, paint-mesh texture swatch")


def build_hydrant(name, col, materials):
    mb = MB(); red = src("paint_red")
    mb.tube([(0, 0, 0), (0, 0, 0.06), (0, 0, 0.12), (0, 0, 0.55), (0, 0, 0.62), (0, 0, 0.70), (0, 0, 0.78)],
            [0.17, 0.17, 0.13, 0.115, 0.14, 0.11, 0.035], 8, SIGN, cap=True, tile_region=None, uv_v_scale=1.0)
    # repaint body UVs from tube are arbitrary (tiled sign atlas would show random regions) -> overlay red paint shell? Use full-red by mapping with region via custom rebuild not available.
    # Simpler: matte red body added as 8-sided drum with region mapping (replaces tube visuals)
    mb = MB()
    sides = 8; u0, v0, u1, v1 = red
    rings = [(0.0, 0.20), (0.08, 0.20), (0.14, 0.13), (0.56, 0.12), (0.64, 0.145), (0.72, 0.11), (0.80, 0.04)]
    prev = None
    for z, r in rings:
        ring = [(math.cos(2 * math.pi * j / sides + 0.39) * r, math.sin(2 * math.pi * j / sides + 0.39) * r, z) for j in range(sides)]
        if prev is not None:
            for j in range(sides):
                j2 = (j + 1) % sides
                ua = u0 + (j / sides) * (u1 - u0); ub = u0 + ((j + 1) / sides) * (u1 - u0)
                va = v0 + ((prev_z) / 0.80) * (v1 - v0); vb = v0 + (z / 0.80) * (v1 - v0)
                mb.quad(prev[j], prev[j2], ring[j2], ring[j], SIGN, uv=[(ua, va), (ub, va), (ub, vb), (ua, vb)], smooth=True)
        prev = ring; prev_z = z
    for j in range(sides):
        mb.tri((0, 0, 0.805), ring[j], ring[(j + 1) % sides], IRON, uv_rect=IB)
    # base flange and side caps/nozzles
    mb.tube([(0, 0, 0.0), (0, 0, 0.07)], [0.23, 0.23], 8, IRON, cap=True, tile_region=IB)
    mb.tube([(-0.24, 0, 0.42), (-0.13, 0, 0.42)], [0.062, 0.062], 6, SIGN, cap=True, tile_region=None)
    # fix side nozzle colors: Sign needs region; easiest cover with iron caps + red? Rebuild side nozzle with IRON (dark cap)
    mb = MB()
    prev = None
    for z, r in rings:
        ring = [(math.cos(2 * math.pi * j / sides + 0.39) * r, math.sin(2 * math.pi * j / sides + 0.39) * r, z) for j in range(sides)]
        if prev is not None:
            for j in range(sides):
                j2 = (j + 1) % sides
                ua = u0 + (j / sides) * (u1 - u0); ub = u0 + ((j + 1) / sides) * (u1 - u0)
                va = v0 + (max(0.0, prev_z) / 0.80) * (v1 - v0); vb = v0 + (z / 0.80) * (v1 - v0)
                mb.quad(prev[j], prev[j2], ring[j2], ring[j], SIGN, uv=[(ua, va), (ub, va), (ub, vb), (ua, vb)], smooth=True)
        prev = ring; prev_z = z
    for j in range(sides):
        mb.tri((0, 0, 0.805), ring[j], ring[(j + 1) % sides], IRON, uv_rect=IB)
    mb.tube([(0, 0, 0.0), (0, 0, 0.08)], [0.23, 0.23], 8, IRON, cap=True, tile_region=IB)
    for sx in (-1, 1):
        mb.tube([(sx * 0.08, 0, 0.42), (sx * 0.25, 0, 0.42)], [0.07, 0.062], 6, IRON, cap=True, tile_region=IB)
    mb.tube([(0, 0.08, 0.30), (0, 0.25, 0.30)], [0.07, 0.062], 6, IRON, cap=True, tile_region=IB)
    mb.tube([(0, 0, 0.80), (0, 0, 0.86)], [0.045, 0.045], 4, IRON, cap=True, tile_region=IB)
    specs = [[((0, 0, 0.4), (0.52, 0.52, 0.86))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 400, "Park hydrant, 0.86m, muted red body (Sign paint) + iron caps/flange")


# ====================================================================== nature props
def _ico_data(subdiv):
    import bmesh
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=subdiv, radius=1.0)
    bm.verts.ensure_lookup_table()
    idx = {v: i for i, v in enumerate(bm.verts)}
    verts = [v.co.copy() for v in bm.verts]
    faces = [tuple(idx[v] for v in f.verts) for f in bm.faces]
    bm.free()
    return verts, faces


def _rock_geometry(seed, dims, subdiv=2, style=0):
    """Returns (verts, faces) of a faceted Manhattan-schist style mass, bottom at z=0."""
    rng = random.Random(seed)
    vs, fs = _ico_data(subdiv)
    sx, sy, sz = dims
    ph = rng.uniform(0, 6.28); ph2 = rng.uniform(0, 6.28)
    out = []
    for p in vs:
        x, y, z = p.x, p.y, p.z
        # anisotropic + stepped schist distortion (keep faces planar)
        ang = math.atan2(y, x)
        rad = 1.0 + 0.15 * math.sin(3 * ang + ph) + 0.10 * math.sin(5 * ang + ph2) + 0.09 * math.sin(4 * z + ph)
        # blocky vertical layering / ledges
        step = 0.10 * math.sin(7.0 * z + ph) + 0.08 * math.sin(5.0 * x + 3.0 * y + ph2)
        x = x * rad + step * 0.45; y = y * rad * (1.0 + 0.08 * math.sin(5 * z + ph)); z = z * rad
        out.append((x * sx * 0.5, y * sy * 0.5, z * sz * 0.5))
    zmin = min(v[2] for v in out)
    out = [(v[0], v[1], v[2] - zmin) for v in out]
    return out, fs


def _add_rock_mb(mb, seed, dims, offset=(0, 0, 0), subdiv=2, yaw=0.0):
    vs, fs = _rock_geometry(seed, dims, subdiv)
    cy, sy_ = math.cos(yaw), math.sin(yaw)
    tv = []
    for x, y, z in vs:
        tv.append((offset[0] + x * cy - y * sy_, offset[1] + x * sy_ + y * cy, offset[2] + z))
    for f in fs:
        pts = [tv[i] for i in f]
        mb.poly(pts, ROCK, uv=None, color=WHITE, smooth=False)
    return tv


ROCK_SPECS = [
    ("SM_Park_Rock_Schist_01", (1.9, 1.5, 1.05), 3, 0.2, (1.15, 0.35, 0.10, 0, 0, 0.1)),
    ("SM_Park_Rock_Schist_02", (2.7, 1.9, 0.80), 3, 0.4, (1.30, 0.25, 0.10, 0, 0, 0.55)),
    ("SM_Park_Rock_Schist_03", (2.2, 1.7, 1.55), 3, 0.6, (1.15, 0.35, 0.10, 0, 0, -0.2)),
    ("SM_Park_Rock_Schist_04", (3.0, 1.7, 0.95), 3, 0.8, (1.25, 0.28, 0.10, 0, 0, 0.05)),
    ("SM_Park_Rock_Schist_05", (3.7, 2.5, 2.25), 4, 1.0, (1.28, 0.55, 0.16, 0, 0, 0.3)),
    ("SM_Park_Rock_Schist_06", (2.5, 1.9, 2.85), 4, 1.2, (1.20, 0.50, 0.18, 0, 0, -0.4)),
]


def build_rocks(col, materials):
    recs = []
    for i, (name, dims, subdiv, seed, fl) in enumerate(ROCK_SPECS):
        mb = MB()
        tv = _add_rock_mb(mb, 500 + i * 17, dims, subdiv=subdiv)
        v, f = convex_hull_ucx_mesh(tv)
        recs.append(finish(name, mb, col, materials, [[("hull", v, f)]], "PARK_NATURE", 1400,
                           f"Manhattan-schist faceted {'outcrop' if subdiv >= 4 else 'boulder/slab'}; dimensions {dims[0]}x{dims[1]}x{dims[2]}m; single Rock material"))
    # integrated Ramble rock cluster: four overlapping masses, one visual object, four UCX hulls
    mb = MB(); specs = []
    parts = [
        ((0.0, 0.0, 0.0), (4.4, 3.0, 2.6), 4, 0.0, 601),
        ((2.6, 0.9, 0.0), (2.4, 1.8, 1.5), 3, 0.6, 602),
        ((-2.5, 0.4, 0.0), (2.3, 1.7, 1.15), 3, -0.5, 603),
        ((0.7, -1.8, 0.0), (2.0, 1.5, 1.05), 3, 0.3, 604),
    ]
    for (off, dims, subdiv, yaw, seed) in parts:
        tv = _add_rock_mb(mb, seed, dims, offset=off, subdiv=subdiv, yaw=yaw)
        v, f = convex_hull_ucx_mesh(tv)
        specs.append([("hull", v, f)])
    recs.append(finish("SM_Park_RockCluster_Ramble", mb, col, materials, specs, "PARK_NATURE", 4500,
                       "Integrated Ramble outcrop cluster: 4 overlapping schist masses, 4 convex UCX hulls, 4.4m footprint"))
    return recs


def build_nature_props(col, materials):
    recs = []
    # --- fallen log
    mb = MB()
    pts = [(-1.9, 0.12, 0.29), (-1.2, 0.05, 0.31), (-0.3, 0.0, 0.30), (0.7, -0.05, 0.28), (1.5, 0.05, 0.26), (2.0, 0.18, 0.23)]
    mb.tube(pts, [0.29, 0.30, 0.29, 0.26, 0.23, 0.17], 8, BARK, cap=True, uv_v_scale=1.0)
    mb.tube([(0.45, -0.05, 0.40), (0.75, -0.42, 0.62), (0.95, -0.72, 0.78)], [0.10, 0.075, 0.045], 5, BARK, cap=True)
    mb.tube([(-0.7, 0.05, 0.42), (-0.95, 0.38, 0.66), (-1.15, 0.55, 0.80)], [0.085, 0.06, 0.035], 5, BARK, cap=True)
    recs.append(finish("SM_Park_FallenLog", mb, col, materials, [[((0, 0, 0.3), (4.0, 0.75, 0.55))]], "PARK_NATURE", 300,
                       "Fallen park log 4m, 0.58m diameter, two branch stubs, Bark material"))
    # --- leaf litter overlays (opaque low-poly discoloured patches, Grass material vertex colours)
    lspecs = [("SM_Park_LeafLitter_Patch_A", 0.95, 0.70, 0.55, 0.24, 0.08, 901),
              ("SM_Park_LeafLitter_Patch_B", 1.15, 0.78, 0.45, 0.21, 0.10, 902),
              ("SM_Park_LeafLitter_Patch_C", 0.80, 0.60, 0.62, 0.30, 0.06, 903)]
    for name, rx, ry, cr, cg, cb, seed in lspecs:
        rng = random.Random(seed); mb = MB(); n = 12
        center = (0, 0, 0.055); col_c = (max(0.0, cr - 0.06), cg + 0.03, cb + 0.02, 1.0)
        ring = []
        for i in range(n):
            a = 2 * math.pi * i / n
            rr = 1.0 + rng.uniform(-0.16, 0.16)
            ring.append((math.cos(a) * rx * rr, math.sin(a) * ry * rr, 0.012 + 0.018 * (i % 2)))
        for i in range(n):
            a, b = ring[i], ring[(i + 1) % n]
            col_f = (cr + rng.uniform(-0.08, 0.08), cg + rng.uniform(-0.05, 0.06), cb + rng.uniform(-0.02, 0.04), 1.0)
            mid = ((a[0] + b[0]) * 0.5, (a[1] + b[1]) * 0.5, 0.045)
            uv_c = (0.0, 0.0); uva = tile_uv(GRASS, a[0], a[1]); uvb = tile_uv(GRASS, b[0], b[1]); uvm = tile_uv(GRASS, mid[0], mid[1])
            mb.tri(center, a, mid, GRASS, uv=[uv_c, uva, uvm], color=col_c)
            mb.tri(center, mid, b, GRASS, uv=[uv_c, uvm, uvb], color=col_f)
        recs.append(finish(name, mb, col, materials, [], "PARK_NATURE", 80, "Low-poly leaf-litter overlay patch (opaque raised fan, leaf-tone vertex colours on Grass material); place 2-3cm above surface"))
    # --- leaf heap hazard
    mb = MB(); rng = random.Random(911); seg = 9
    rings = [(0.80, 0.0), (0.62, 0.26), (0.36, 0.44)]
    # elliptical footprint 0.95 x 0.70
    ring_pts = []
    for rr, zz in rings:
        ring_pts.append([(math.cos(2 * math.pi * i / seg) * rr * 1.05 + rng.uniform(-0.05, 0.05), math.sin(2 * math.pi * i / seg) * rr * 0.78 + rng.uniform(-0.04, 0.04), zz + rng.uniform(-0.02, 0.02)) for i in range(seg)])
    cols_leaf = [(0.58, 0.33, 0.09, 1), (0.50, 0.21, 0.07, 1), (0.64, 0.42, 0.12, 1), (0.42, 0.17, 0.06, 1)]
    for k in range(len(ring_pts) - 1):
        for i in range(seg):
            i2 = (i + 1) % seg
            a, b, c, d = ring_pts[k][i], ring_pts[k][i2], ring_pts[k + 1][i2], ring_pts[k + 1][i]
            uva = tile_uv(GRASS, a[0] * 2, a[1] * 2); uvb = tile_uv(GRASS, b[0] * 2, b[1] * 2); uvc = tile_uv(GRASS, c[0] * 2, c[1] * 2); uvd = tile_uv(GRASS, d[0] * 2, d[1] * 2)
            mb.quad(a, b, c, d, GRASS, uv=[uva, uvb, uvc, uvd], color=cols_leaf[(i + k) % 4], smooth=True)
    top = (0.0, 0.0, 0.50)
    for i in range(seg):
        i2 = (i + 1) % seg
        a, b = ring_pts[-1][i], ring_pts[-1][i2]
        mb.tri(a, b, top, GRASS, uv=[tile_uv(GRASS, a[0] * 2, a[1] * 2), tile_uv(GRASS, b[0] * 2, b[1] * 2), tile_uv(GRASS, 0, 0)], color=(0.62, 0.38, 0.10, 1), smooth=True)
    # a few alpha-clip leaf cards to feather the silhouette
    from params import subcell_uv
    for i in range(3):
        ang = i * 2.1 + 0.3
        _card(mb, (math.cos(ang) * 0.25, math.sin(ang) * 0.25, 0.40), 1.05, 0.62, yaw=ang, cell=subcell_uv("bush_2x2", 1, 0), tilt=0.35, bend=0.05, nx=1, nz=1)
    recs.append(finish("SM_Park_LeafHeap", mb, col, materials, [[((0, 0, 0.18), (1.75, 1.25, 0.40))]], "PARK_NATURE", 180,
                       "Leaf heap gameplay hazard, 0.5m high low-poly mound + 3 cutout cards; convex bump hull"))
    # --- root heave overlay (crosses path laterally along X)
    mb = MB()
    # low dirt mound 5x3 grid
    cols_m = []
    nx, ny = 5, 3; Lx, Ly = 1.7, 0.62; Hmax = 0.14
    def mz(x, y):
        return Hmax * (1 - (2 * x / Lx) ** 2) * (1 - (2 * y / Ly) ** 2) + 0.005
    for j in range(ny - 1):
        for i in range(nx - 1):
            xa, xb = -Lx / 2 + Lx * i / (nx - 1), -Lx / 2 + Lx * (i + 1) / (nx - 1)
            ya, yb = -Ly / 2 + Ly * j / (ny - 1), -Ly / 2 + Ly * (j + 1) / (ny - 1)
            ps = [(xa, ya, mz(xa, ya)), (xb, ya, mz(xb, ya)), (xb, yb, mz(xb, yb)), (xa, yb, mz(xa, yb))]
            uv = [tile_uv(DIRT, p[0], p[1]) for p in ps]
            mb.quad(*ps, DIRT, uv=uv, smooth=True)
    # exposed gnarled root tube across the mound, plus side rootlets
    root_pts = [(-0.85, -0.05, 0.04), (-0.55, 0.05, 0.12), (-0.15, -0.02, 0.15), (0.22, 0.06, 0.13), (0.55, -0.04, 0.12), (0.85, 0.03, 0.035)]
    mb.tube(root_pts, [0.055, 0.095, 0.11, 0.10, 0.08, 0.045], 6, BARK, cap=True)
    mb.tube([(-0.25, 0.0, 0.12), (-0.5, 0.28, 0.055), (-0.7, 0.4, 0.02)], [0.06, 0.045, 0.02], 5, BARK, cap=True)
    mb.tube([(0.2, 0.02, 0.12), (0.38, -0.28, 0.06), (0.55, -0.4, 0.02)], [0.055, 0.04, 0.02], 5, BARK, cap=True)
    recs.append(finish("SM_Park_RootHeave", mb, col, materials, [[((0, 0, 0.06), (1.6, 0.55, 0.14))]], "PARK_NATURE", 200,
                       "Root-heave bump overlay: low dirt mound + gnarled bark root, 1.7m across path; small collision bump"))
    return recs


# ====================================================================== water & rowboat
def build_water(col, materials):
    from mathutils.geometry import tessellate_polygon
    mb = MB()
    ox, oy = P.WATER_ORIGIN
    local = [(x - ox, y - oy) for x, y in P.WATER_OUTLINE]
    # subdivide long edges lightly so the opaque plane follows the shallow basin and bakes evenly
    tris = tessellate_polygon([[Vector((x, y, 0.0)) for x, y in local]])
    for (ia, ib, ic) in tris:
        pa, pb, pc = local[ia], local[ib], local[ic]
        # ensure upward normal
        if ((pb[0] - pa[0]) * (pc[1] - pa[1]) - (pb[1] - pa[1]) * (pc[0] - pa[0])) < 0:
            pb, pc = pc, pb
        A = (pa[0], pa[1], 0.0); B = (pb[0], pb[1], 0.0); C = (pc[0], pc[1], 0.0)
        uv = [tile_uv(WATER, p[0], p[1]) for p in (A, B, C)]
        mb.tri(A, B, C, WATER, uv=uv, smooth=True)
    rec = finish("SM_Park_Water_Plane", mb, col, materials, [], "PARK_WATER", 64,
                 "Opaque lake-shaped water patch (~9k m2 outline incl. south inlet), MAT_Park_Water (no translucency; low roughness + subtle emissive tint fake reflection); no collision")
    rec["obj"]["pk_note_origin"] = "waterline at z=0 (place at z=-0.12)"
    return [rec]


def build_rowboat(col, materials):
    mb = MB(); wr = wrc("boat")
    ys = [-2.0, -1.55, -0.85, 0.0, 0.85, 1.55, 2.0]
    hw = [0.06, 0.36, 0.58, 0.66, 0.58, 0.36, 0.06]
    stations = []
    for y, w in zip(ys, hw):
        outer = [(-w, y, 0.44), (-w * 0.76, y, 0.19), (0.0, y, 0.0), (w * 0.76, y, 0.19), (w, y, 0.44)]
        inner = [(-w * 0.85, y, 0.42), (-w * 0.64, y, 0.23), (0.0, y, 0.10), (w * 0.64, y, 0.23), (w * 0.85, y, 0.42)]
        stations.append((outer, inner))
    def uvp(x, y): return region_uv(wr, x * 0.9 + 0.4, y * 0.45 + 0.5, 1.0)
    for k in range(len(ys) - 1):
        o0, i0 = stations[k]; o1, i1 = stations[k + 1]
        # outer hull panels (outward faces)
        for j in range(4):
            mb.quad(o0[j], o0[j + 1], o1[j + 1], o1[j], WOOD, uv=[uvp(o0[j][0], o0[j][1]), uvp(o0[j + 1][0], o0[j + 1][1]), uvp(o1[j + 1][0], o1[j + 1][1]), uvp(o1[j][0], o1[j][1])], smooth=True)
            mb.quad(i0[j + 1], i0[j], i1[j], i1[j + 1], WOOD, uv=[uvp(i0[j + 1][0], i0[j + 1][1]), uvp(i0[j][0], i0[j][1]), uvp(i1[j][0], i1[j][1]), uvp(i1[j + 1][0], i1[j + 1][1])], smooth=True)
        # gunwale rims left/right
        mb.quad(o0[0], i0[0], i1[0], o1[0], WOOD, uv=[uvp(o0[0][0], o0[0][1]), uvp(i0[0][0], i0[0][1]), uvp(i1[0][0], i1[0][1]), uvp(o1[0][0], o1[0][1])], smooth=True)
        mb.quad(i0[4], o0[4], o1[4], i1[4], WOOD, uv=[uvp(i0[4][0], i0[4][1]), uvp(o0[4][0], o0[4][1]), uvp(o1[4][0], o1[4][1]), uvp(i1[4][0], i1[4][1])], smooth=True)
    for y in (-0.7, 0.7):
        mb.box((0, y, 0.34), (1.14, 0.24, 0.05), WOOD, uv_rect=wr)
    for sx in (-0.24, 0.24):
        mb.tube([(sx, -1.55, 0.50), (sx, 0.0, 0.53), (sx, 1.55, 0.50)], [0.03, 0.03, 0.03], 5, WOOD, cap=True, tile_region=wr)
    rec = finish("SM_Park_Rowboat", mb, col, materials, [[((0, 0, 0.20), (1.34, 3.9, 0.44))]], "PARK_WATER", 700,
                 "Low-poly park rowboat, 4.0m x 1.32m, painted planked hull + thwarts + oars, Wood atlas 'boat' swatch; origin at keel bottom")
    rec["obj"]["pk_note_origin"] = "hull bottom (place slightly below waterline)"
    return [rec]


# ====================================================================== hero landmarks
def _arch_deck_z(y, half=9.0, rise=0.42):
    return rise * (1.0 - (y / half) ** 2)


def build_bow_bridge(col, materials):
    mb = MB(); half = 9.0; L = 18.0; w = 1.6; rise = 0.42
    nseg = 18
    ys = [-half + 2 * half * i / nseg for i in range(nseg + 1)]
    xs = [-w, -w * 0.5, 0.0, w * 0.5, w]
    def topz(x, y): return _arch_deck_z(y, half, rise) + 0.025 * (1.0 - (x / w) ** 2)
    def wuv(x, y): return region_uv(IW, x * 0.5 + 0.25, y * 0.5 + 0.5, 1.0)
    # deck top
    for i in range(nseg):
        ya, yb = ys[i], ys[i + 1]
        for j in range(4):
            xa, xb = xs[j], xs[j + 1]
            ps = [(xa, ya, topz(xa, ya)), (xb, ya, topz(xb, ya)), (xb, yb, topz(xb, yb)), (xa, yb, topz(xa, yb))]
            mb.quad(*ps, IRON, uv=[wuv(p[0], p[1]) for p in ps], smooth=True)
    # deck underside + side fascia
    for i in range(nseg):
        ya, yb = ys[i], ys[i + 1]
        for j in range(4):
            xa, xb = xs[j], xs[j + 1]
            zta, ztb = topz(xa, ya) - 0.16, topz(xb, ya) - 0.16
            ps = [(xa, yb, topz(xa, yb) - 0.16), (xb, yb, topz(xb, yb) - 0.16), (xb, ya, ztb), (xa, ya, zta)]
            mb.quad(*ps, IRON, uv=[wuv(p[0], p[1]) for p in ps], smooth=True)
        for sg in (-1, 1):
            x = sg * w
            za0, zb0 = topz(x, ya), topz(x, yb)
            ps = [(x, ya, za0), (x, yb, zb0), (x, yb, zb0 - 0.17), (x, ya, za0 - 0.17)] if sg > 0 else [(x, yb, zb0), (x, ya, za0), (x, ya, za0 - 0.17), (x, yb, zb0 - 0.17)]
            mb.quad(*ps, IRON, uv=[region_uv(IW, pt[1] * 0.5 + 0.25, pt[2] * 2.0, 1.0) for pt in ps], smooth=True)
    # handrails & lower stringers
    for sg in (-1, 1):
        xr = sg * (w - 0.08)
        for zoff, rad in ((1.06, 0.058), (0.18, 0.032)):
            pts = [(xr, y, _arch_deck_z(y, half, rise) + zoff) for y in ys[::2]]
            mb.tube(pts, [rad] * len(pts), 5, IRON, cap=True, tile_region=IW, uv_v_scale=1.0)
        # balusters
        for i in range(23):
            y = -8.25 + i * 0.75
            z0 = _arch_deck_z(y, half, rise) + 0.16
            z1 = z0 + 0.88
            mb.tube([(xr, y, z0), (xr + sg * 0.015, y, z0 + 0.44), (xr, y, z1)], [0.022, 0.020, 0.022], 3, IRON, cap=False, tile_region=IW)
        # newel posts
        for y in (-8.85, -3.0, 3.0, 8.85):
            zb = _arch_deck_z(y, half, rise) + 0.0
            mb.tube([(xr, y, zb - 0.05), (xr, y, zb + 0.10), (xr, y, zb + 1.22), (xr, y, zb + 1.30)], [0.095, 0.075, 0.072, 0.04], 4, IRON, cap=True, tile_region=IW)
            mb.box((xr, y, zb + 0.62), (0.17, 0.17, 0.06), IRON, uv_rect=IW)
    # cast-iron arch ribs under the deck
    rib_x = [-1.32, -0.44, 0.44, 1.32]
    for xr in rib_x:
        pts = [(xr, y, _arch_deck_z(y, half, rise) - 0.42 * (1.0 - abs(y / half) ** 3)) for y in ys[::3]]
        mb.tube(pts, [0.10] * len(pts), 4, IRON, cap=True, tile_region=IW, uv_v_scale=1.0)
    # cross braces
    for y in (-6.5, -4.0, -1.5, 1.5, 4.0, 6.5):
        z = _arch_deck_z(y, half, rise) - 0.20
        mb.box((0, y, z), (2.72, 0.12, 0.11), IRON, uv_rect=IW)
    # stone abutments / cheek walls
    for sy in (-8.72, 8.72):
        for sx in (-1.14, 1.14):
            mb.box((sx, sy, -0.42), (1.62, 1.62, 0.95), STONE)
        for sx in (-1.98, 1.98):
            mb.box((sx, sy + (0.28 if sy > 0 else -0.28), -0.30), (0.46, 2.45, 0.72), STONE)
        mb.box((0, sy + (0.42 if sy > 0 else -0.42), -0.55), (1.05, 0.42, 0.72), STONE)
    # collision: 6 deck chunks, 8 rail barrier chunks, 4 abutments
    specs = []
    for k in range(6):
        ia = k * 3; ib = ia + 3
        pts = []
        for iy in (ys[ia], ys[ib]):
            for x in (-w, 0, w):
                pts.append((x, iy, topz(x, iy))); pts.append((x, iy, topz(x, iy) - 0.20))
        v, f = convex_hull_ucx_mesh(pts); specs.append([("hull", v, f)])
    for sg in (-1, 1):
        xr = sg * (w - 0.06)
        for k in range(4):
            ia = k * (nseg // 4); ib = (k + 1) * (nseg // 4)
            pts = []
            for iy in (ys[ia], ys[ib]):
                za = _arch_deck_z(iy, half, rise)
                for dx in (-0.07, 0.07):
                    pts.append((xr + dx, iy, za + 0.02)); pts.append((xr + dx, iy, za + 1.10))
            v, f = convex_hull_ucx_mesh(pts); specs.append([("hull", v, f)])
    for sy in (-8.72, 8.72):
        pts = []
        for xx in (-2.0, -0.3, 0.3, 2.0):
            for yy in (sy - 0.95, sy + 0.95):
                pts.append((xx, yy, 0.09)); pts.append((xx, yy, -0.85))
        v, f = convex_hull_ucx_mesh(pts); specs.append([("hull", v, f)])
    rec = finish("SM_Park_StoneBridge_BowBridge", mb, col, materials, specs, "PARK_HARDSCAPE", 9000,
                 "Bow Bridge hero landmark: 18m white cast-iron low arch bridge, 3.2m deck, 0.42m rise, white enamel swatch + stone abutments; origin at deck ends (approach elevation), local -Y forward")
    rec["obj"]["pk_note_origin"] = "approach deck elevation (deck end top z=0, arch rises +0.42)"
    return rec


def build_stone_arch(col, materials):
    mb = MB(); rng = random.Random(1201)
    depth = 1.4; hw_pier = 1.45; top_open = 2.42; total_h = 3.12
    # left/right piers and lintel (opening 1.6 x 2.42 clear)
    for sx in (-1, 1):
        cx = sx * (0.8 + hw_pier * 0.5)
        mb.box((cx, 0, top_open * 0.5), (hw_pier, depth, top_open), STONE)
    mb.box((0, 0, top_open + (total_h - top_open) * 0.5), (2.25 * 2, depth, total_h - top_open), STONE)
    # projecting quoins / rough blocks on front & back faces of piers (relief only)
    for sx in (-1, 1):
        for k in range(6):
            z = 0.24 + k * 0.38 + rng.uniform(-0.04, 0.04)
            for face in (-1, 1):
                w = rng.uniform(0.35, 0.55); h = rng.uniform(0.26, 0.36); xoff = sx * (0.8 + rng.uniform(0.25, 0.9))
                mb.box((xoff, face * (depth * 0.5 + 0.045), z), (w, 0.12, h), STONE, rot=(rng.uniform(-0.04, 0.04), 0, rng.uniform(-0.05, 0.05)))
    # voussoir arch ring on both faces (decorative relief; inner radius 1.26m clears the 1.6 x 2.42m opening corner at R=1.20m)
    nv = 11; zc = 1.52; Rv = 1.44
    for face in (-1, 1):
        for i in range(nv):
            a = math.radians(17 + (180 - 34) * i / (nv - 1))
            x = math.cos(a) * Rv; z = zc + math.sin(a) * Rv
            ang_y = math.pi * 0.5 - a
            size = (0.23, 0.14, 0.36)
            mb.box((x, face * (depth * 0.5 + 0.06), z), size, STONE, rot=(0, ang_y, 0))
            # front texture mapping for rotated boxes uses local faces -> stone tiling, fine
    # irregular top capstones
    x = -2.12
    while x < 2.12:
        w = rng.uniform(0.42, 0.72); h = rng.uniform(0.14, 0.24)
        cx = min(2.25 - w * 0.5, max(-2.25 + w * 0.5, x + w * 0.5))
        mb.box((cx, rng.uniform(-0.14, 0.14), total_h + h * 0.42), (w, depth + rng.uniform(0.04, 0.22), h), STONE, rot=(rng.uniform(-0.04, 0.04), rng.uniform(-0.05, 0.05), rng.uniform(-0.06, 0.06)))
        x += w * 0.92
    # rough wing rocks at the outer flanks (blend into banks)
    for sx in (-1, 1):
        for k in range(2):
            mb.box((sx * (2.25 + 0.22 + k * 0.16), 0.1 * (-1 if k else 1), 0.34 - k * 0.10), (0.58, 1.45 - k * 0.25, 0.68 - k * 0.18), STONE, rot=(0.02, 0.06 * sx, 0.08 * (-sx if k else sx)))
    # collision hulls: two piers + top (opening stays clear)
    specs = [[((-1.525, 0, 1.21), (1.45, 1.42, 2.42))],
             [((1.525, 0, 1.21), (1.45, 1.42, 2.42))],
             [((0, 0, top_open + 0.36), (4.5, 1.42, 0.74))]]
    return finish("SM_Park_Arch_Stone_Rustic", mb, col, materials, specs, "PARK_HARDSCAPE", 3500,
                  "Rustic stone arch 4.5m wide x ~3.2m high x 1.4m deep, clear opening 1.6m x 2.42m; rough-cut blocks, decorative voussoirs, 3 UCX hulls (opening clear); local -Y through arch")


def build_bethesda(col, materials):
    mb = MB(); W = 24.0; top = 2.2
    # podium/terrace and recessed back wall
    mb.box((0, 2.6, top * 0.5), (W, 7.4, top), STONE)
    mb.box((0, 2.2, top + 0.12), (W + 0.4, 7.8, 0.24), STONE)
    mb.box((0, 4.05, top + 1.55), (22.0, 0.7, 3.1), STONE)
    # arcade: 8 piers, 7 bays, entablature, voussoir rings
    bay = 20.0 / 7.0
    for i in range(8):
        x = -10.0 + i * bay
        mb.box((x, 0.35, top + 1.55), (0.58, 0.82, 3.1), STONE)
        mb.box((x, 0.35, top + 0.20), (0.76, 1.0, 0.40), STONE)  # pier base
        mb.box((x, 0.35, top + 2.96), (0.72, 0.96, 0.24), STONE)  # capital
    mb.box((0, 0.35, top + 3.42), (22.6, 1.0, 0.62), STONE)
    mb.box((0, 0.35, top + 3.85), (23.2, 1.25, 0.24), STONE)
    for b in range(7):
        xc = -10.0 + (b + 0.5) * bay
        for k in range(7):
            a = math.radians(22 + (180 - 44) * k / 6)
            R = 0.78
            x = xc + math.cos(a) * R; z = top + 2.15 + math.sin(a) * R
            mb.box((x, -0.10, z), (0.21, 0.24, 0.30), STONE, rot=(0, math.pi * 0.5 - a, 0))
    # balustrade
    mb.box((0, 0.35, top + 3.97 + 0.36), (22.8, 0.30, 0.16), STONE)
    mb.box((0, 0.35, top + 3.97 + 0.08), (22.8, 0.34, 0.12), STONE)
    for i in range(19):
        x = -10.6 + i * 21.2 / 18.0
        if i in (0, 6, 12, 18):
            mb.box((x, 0.35, top + 3.97 + 0.27), (0.48, 0.5, 0.54), STONE)
            mb.box((x, 0.35, top + 3.97 + 0.58), (0.60, 0.6, 0.10), STONE)
        else:
            mb.box((x, 0.35, top + 3.97 + 0.24), (0.15, 0.16, 0.40), STONE, rot=(0, 0.28, 0))
    # central stairs (8 steps) descending toward -Y
    for k in range(8):
        y = -1.35 - k * 0.36
        ztop = top - k * (top / 8.0)
        mb.box((0, y, ztop * 0.5), (9.0, 0.40, ztop), STONE)
    # stair cheek walls
    for sx in (-4.8, 4.8):
        for k in range(4):
            y = -1.65 - k * 0.72
            ztop = top - k * 0.54 + 0.55
            mb.box((sx, y, ztop * 0.5), (0.6, 0.76, ztop), STONE)
    # fountain silhouette on terrace
    base_z = top + 0.24
    mb.tube([(0, 2.6, base_z), (0, 2.6, base_z + 0.22), (0, 2.6, base_z + 0.52)], [1.95, 1.95, 1.75], 12, STONE, cap=True)
    mb.tube([(0, 2.6, base_z + 0.52), (0, 2.6, base_z + 0.60)], [1.62, 1.62], 12, STONE, cap=True)
    mb.tube([(0, 2.6, base_z + 0.58), (0, 2.6, base_z + 1.15), (0, 2.6, base_z + 1.45)], [0.62, 0.46, 0.32], 8, STONE)
    mb.tube([(0, 2.6, base_z + 1.38), (0, 2.6, base_z + 1.55), (0, 2.6, base_z + 1.68)], [0.34, 1.05, 1.25], 10, STONE, cap=True)
    mb.tube([(0, 2.6, base_z + 1.68), (0, 2.6, base_z + 2.35), (0, 2.6, base_z + 2.85)], [0.26, 0.20, 0.11], 6, STONE)
    # abstract finial wings (generic silhouette, not a copy of any sculpture)
    for sx in (-1, 1):
        mb.box((sx * 0.48, 2.6, base_z + 2.42), (0.86, 0.14, 0.42), STONE, rot=(0, sx * 0.58, 0))
    mb.tube([(0, 2.6, base_z + 2.82), (0, 2.6, base_z + 3.25), (0, 2.6, base_z + 3.45)], [0.15, 0.10, 0.02], 6, STONE, cap=True)
    specs = [[((0, 2.6, top * 0.5), (W, 7.4, top))], [((0, 0.4, top + 1.9), (22.8, 1.1, 3.8))], [((0, 2.6, base_z + 1.5), (4.0, 4.0, 3.0))]]
    rec = finish("SM_Park_Bethesda_Terrace_Arcade", mb, col, materials, specs, "PARK_HARDSCAPE", 8000,
                 "Simplified Bethesda-style terrace backdrop: 24m sandstone arcade (7 bays), balustrade, 8 front steps, abstract fountain silhouette; single Stone_Block material")
    rec["obj"]["pk_note_origin"] = "ground at front centre of terrace steps"
    return rec


def build_coping_step(col, materials):
    recs = []
    # stone coping 1m (along Y), 0.46m wide, 0.12m high, chamfered top via 2 stacked slabs
    mb = MB()
    mb.box((0, 0, 0.045), (0.46, 1.0, 0.09), STONE)
    mb.box((0, 0, 0.100), (0.38, 0.98, 0.035), STONE)
    recs.append(finish("SM_Park_StoneCoping_1m", mb, col, materials, [[((0, 0, 0.06), (0.46, 1.0, 0.12))]], "PARK_HARDSCAPE", 120,
                       "Stone curb/coping block 1.0m along Y, 0.46m wide, 0.12m high, chamfered cap"))
    # rock step 1.8m (along X), 0.72m deep, 0.16m high, faceted irregular block
    mb = MB(); rng = random.Random(1301)
    xs = [-0.9, -0.45, 0.0, 0.5, 0.9]; ys = [-0.36, 0.0, 0.36]
    top_z = [[0.15 + rng.uniform(-0.012, 0.012) for _ in range(5)] for _ in range(3)]
    for j in range(2):
        for i in range(4):
            xa, xb = xs[i], xs[i + 1]; ya, yb = ys[j], ys[j + 1]
            ps = [(xa, ya, top_z[j][i]), (xb, ya, top_z[j][i + 1]), (xb, yb, top_z[j + 1][i + 1]), (xa, yb, top_z[j + 1][i])]
            mb.quad(*ps, ROCK, uv=planar_uv_pts(ps), smooth=False)
    # skirt faces down to 0
    def skirt_face(p0, p1, z0, z1):
        q = [p0, p1, (p1[0], p1[1], 0.0), (p0[0], p0[1], 0.0)]
        mb.quad(*q, ROCK, uv=planar_uv_pts(q), smooth=False)
    for i in range(4):
        skirt_face((xs[i], ys[0], top_z[0][i]), (xs[i + 1], ys[0], top_z[0][i + 1]), 0, 0)
        skirt_face((xs[i + 1], ys[2], top_z[2][i + 1]), (xs[i], ys[2], top_z[2][i]), 0, 0)
    for j in range(2):
        skirt_face((xs[0], ys[j + 1], top_z[j + 1][0]), (xs[0], ys[j], top_z[j][0]), 0, 0)
        skirt_face((xs[4], ys[j], top_z[j][4]), (xs[4], ys[j + 1], top_z[j + 1][4]), 0, 0)
    recs.append(finish("SM_Park_RockStep_1p8m", mb, col, materials, [[((0, 0, 0.075), (1.82, 0.74, 0.15))]], "PARK_HARDSCAPE", 160,
                       "Irregular schist rock step 1.8m wide along X, 0.72m deep, ~0.15m high, hand-fitted top facets, Rock material"))
    return recs


def planar_uv_pts(ps, tile=None):
    tile = tile or P.MATERIALS[ROCK]["tile"]
    n = Vector((0, 0, 0))
    for i in range(len(ps)):
        a = Vector(ps[i]); b = Vector(ps[(i + 1) % len(ps)])
        n += Vector(((a.y - b.y) * (a.z + b.z), (a.z - b.z) * (a.x + b.x), (a.x - b.x) * (a.y + b.y)))
    n = Vector((abs(n.x), abs(n.y), abs(n.z)))
    if n.z >= n.x and n.z >= n.y:
        return [(p[0] / tile, p[1] / tile) for p in ps]
    if n.x >= n.y:
        return [(p[1] / tile, p[2] / tile) for p in ps]
    return [(p[0] / tile, p[2] / tile) for p in ps]


# ====================================================================== border, skyline, vendor cart
def build_border(col, materials):
    recs = []
    # Perimeter wall A: 4m stone wall, 1.05m high, 0.45 thick with coping
    for variant in ("A", "B"):
        name = f"SM_Park_ParkWall_Perimeter_4m_{variant}"; mb = MB()
        if variant == "A":
            mb.box((0, 0, 0.13), (0.56, 4.0, 0.26), STONE)
            mb.box((0, 0, 0.50), (0.45, 4.0, 0.50), STONE)
            for sy in (-1.5, 0.0, 1.5):
                mb.box((0, sy, 0.82), (0.58, 1.48, 0.14), STONE)
            specs = [[((0, 0, 0.45), (0.58, 4.02, 0.90))]]
            rec = finish(name, mb, col, materials, specs, "PARK_BORDER", 400, "Perimeter park wall module A: 4m low stone wall, 0.9m high, coping, no gate")
        else:
            # 2m wall + gate pier + 1.2m iron gate
            mb.box((0, -1.0, 0.13), (0.56, 2.0, 0.26), STONE)
            mb.box((0, -1.0, 0.50), (0.45, 2.0, 0.50), STONE)
            mb.box((0, -1.0, 0.82), (0.58, 2.02, 0.14), STONE)
            # pier at y=0.35
            mb.box((0, 0.35, 0.20), (0.86, 0.86, 0.40), STONE)
            mb.box((0, 0.35, 0.95), (0.70, 0.70, 1.10), STONE)
            mb.box((0, 0.35, 1.56), (0.84, 0.84, 0.14), STONE)
            mb.box((0, 0.35, 1.71), (0.50, 0.50, 0.16), STONE)
            mb.box((0, 0.35, 1.82), (0.30, 0.30, 0.08), STONE)
            # iron gate leaf y=0.70..1.90, x=0 plane, bars double quads (or boxes)
            gy0, gy1 = 0.72, 1.92; gh = 1.55
            for z in (0.22, 1.35, 1.52):
                mb.box((0, (gy0 + gy1) * 0.5, z), (0.055, gy1 - gy0, 0.055), IRON, uv_rect=IB)
            nbars = 7
            for i in range(nbars):
                y = gy0 + (i + 0.5) * (gy1 - gy0) / nbars
                top = 1.70 if i == nbars // 2 else 1.62
                mbtips = 0
                for nx in (-0.012, 0.012):
                    if nx < 0:
                        pts = [(nx, y - 0.022, 0.22), (nx, y + 0.022, 0.22), (nx, y + 0.022, top), (nx, y - 0.022, top)]
                    else:
                        pts = [(nx, y + 0.022, 0.22), (nx, y - 0.022, 0.22), (nx, y - 0.022, top), (nx, y + 0.022, top)]
                    mb.quad(*pts, IRON, uv_rect=IB)
            # lower hinge post and latch
            mb.box((0, gy0 - 0.02, 0.85), (0.16, 0.16, 1.65), IRON, uv_rect=IB)
            mb.box((0, gy1 + 0.02, 0.85), (0.16, 0.16, 1.65), IRON, uv_rect=IB)
            specs = [[((0, -1.0, 0.45), (0.58, 2.02, 0.90))], [((0, 0.35, 0.92), (0.86, 0.86, 1.84))], [((0, 1.32, 0.86), (0.14, 1.30, 1.62))]]
            rec = finish(name, mb, col, materials, specs, "PARK_BORDER", 500, "Perimeter wall module B: 2m stone wall + 0.8m gate pier + 1.2m closed iron gate leaf; 4m module, Stone_Block + Iron")
        recs.append(rec)
    # Park gate entrance
    mb = MB(); name = "SM_Park_Park_Gate_Entrance"
    # stone piers at x = +-2.5, threshold slab
    for sx in (-1, 1):
        x = sx * 2.55
        mb.box((x, 0, 0.20), (1.33, 1.33, 0.40), STONE)
        mb.box((x, 0, 1.55), (1.05, 1.05, 2.30), STONE)
        mb.box((x, 0, 2.78), (1.26, 1.26, 0.16), STONE)
        mb.box((x, 0, 2.94), (0.82, 0.82, 0.18), STONE)
        mb.box((x, 0, 3.10), (0.48, 0.48, 0.14), STONE)
        mb.tube([(x, 0, 3.16), (x, 0, 3.36), (x, 0, 3.50), (x, 0, 3.58)], [0.11, 0.09, 0.06, 0.01], 6, IRON, cap=True, tile_region=IB)
    # stone threshold pavers (opening width 4.0m)
    for k in range(4):
        y = -1.5 + k * 1.0
        mb.box((0, y, 0.055), (4.0, 0.96, 0.11), STONE)
    # iron arch spanning the piers: two curved chords and central scroll plaque
    def arch_z(x): return 2.74 + 0.66 * (1 - (x / 2.9) ** 2)
    for zoff, rad in ((0.0, 0.075), (-0.32, 0.04)):
        pts = [(-2.95 + 5.9 * i / 14, 0.0, arch_z(-2.95 + 5.9 * i / 14) + zoff) for i in range(15)]
        mb.tube(pts, [rad] * len(pts), 5, IRON, cap=True, tile_region=IB)
    # vertical scroll struts
    for x in (-1.8, -1.0, 0.0, 1.0, 1.8):
        zt = arch_z(x) - 0.32; zb = arch_z(x)
        mb.tube([(x, 0, zt), (x, 0, zb)], [0.03, 0.03], 4, IRON, cap=False, tile_region=IB)
    # center plaque ring (generic sunburst) - octagonal iron frame with stone centre
    for i in range(8):
        a0 = i * math.pi / 4; a1 = (i + 1) * math.pi / 4
        r0, r1 = 0.30, 0.46
        zc = 3.20
        pa = (math.cos(a0) * r0, -0.02, zc + math.sin(a0) * r0); pb = (math.cos(a1) * r0, -0.02, zc + math.sin(a1) * r0)
        pc = (math.cos(a1) * r1, -0.02, zc + math.sin(a1) * r1); pd = (math.cos(a0) * r1, -0.02, zc + math.sin(a0) * r1)
        mb.quad(pa, pb, pc, pd, IRON, uv_rect=IB)
        mb.quad(pb, pa, pd, pc, IRON, uv_rect=IB)
    # open gate leaves (swung inward along the sides, out of the 4m walk corridor)
    for sx in (-1, 1):
        x = sx * 1.98
        for yb in (0.45, 0.95, 1.45, 1.95):
            mb.tube([(x, 0.0, 0.22), (x, yb, 0.22)], [0.035, 0.035], 4, IRON, cap=True, tile_region=IB)
        for z in (0.22, 0.82, 1.45):
            mb.box((x, 1.18, z), (0.055, 2.35, 0.055), IRON, uv_rect=IB)
        for i in range(8):
            y = 0.20 + i * 0.28
            top = 1.72 if i == 7 else 1.56
            mb.box((x, y, (0.22 + top) * 0.5), (0.035, 0.035, top - 0.22), IRON, uv_rect=IB)
    specs = [[((-2.55, 0, 1.6), (1.35, 1.35, 3.2))], [((2.55, 0, 1.6), (1.35, 1.35, 3.2))], [((-1.98, 1.18, 0.88), (0.14, 2.45, 1.70))], [((1.98, 1.18, 0.88), (0.14, 2.45, 1.70))]]
    recs.append(finish(name, mb, col, materials, specs, "PARK_BORDER", 1500,
                       "Park gate entrance: two stone piers (3.5m), 4m clear threshold, iron arch + scroll plaque, open iron gate leaves; local -Y into the park, Stone_Block + Iron"))
    return recs


def build_skyline(col, materials):
    recs = []
    layouts = [
        [  # 01: twin stepped towers + low block
            ("main", -6.5, 0.0, 7.0, 9.5, 38.0, 0), ("set1", -6.5, 0.0, 5.0, 7.5, 43.0, 0), ("set2", -6.5, 0.0, 3.0, 5.0, 46.0, 0),
            ("wing", 3.4, 0.0, 8.5, 9.5, 24.0, 0), ("wing2", 10.5, 0.0, 4.4, 9.5, 17.0, 0),
        ],
        [  # 02: slab tower + lower podium + spire
            ("main", -2.0, 0.0, 10.0, 9.0, 34.0, 0), ("set1", -2.0, 0.0, 7.0, 7.0, 39.0, 0), ("spire", -2.0, 0.0, 1.2, 1.2, 45.0, 0),
            ("podium", -2.0, 0.0, 14.0, 10.0, 12.0, 0), ("wing", 7.5, 0.0, 6.0, 9.0, 23.0, 0),
        ],
        [  # 03: three mid-rise towers
            ("a", -8.0, 0.0, 7.0, 8.5, 28.0, 0), ("a2", -8.0, 0.0, 5.0, 6.5, 33.0, 0),
            ("b", 0.0, 0.0, 7.5, 9.0, 24.0, 0), ("c", 8.0, 0.0, 7.0, 8.5, 31.0, 0), ("c2", 8.0, 0.0, 4.5, 6.0, 37.0, 0),
            ("base", 0.0, 0.0, 23.0, 10.0, 10.0, 0),
        ],
        [  # 04: wide stepped hotel block + water tank silhouettes
            ("main", 0.0, 0.0, 20.0, 9.5, 27.0, 0), ("set1", 0.0, 0.0, 15.0, 8.2, 33.0, 0), ("set2", -2.0, 0.0, 8.0, 6.0, 39.0, 0),
            ("tank1", 5.5, 0.0, 3.0, 3.0, 41.5, 0), ("tank2", -2.0, 0.0, 2.4, 2.4, 42.5, 0), ("wing", -11.5, 0.0, 4.5, 9.0, 18.0, 0),
        ],
    ]
    for i, lay in enumerate(layouts):
        name = f"SM_Park_Skyline_Card_{i + 1:02d}"; mb = MB()
        for tag, cx, cy, w, d, h, _ in lay:
            cy2 = (i - 1.5) * 0.35 if tag.startswith("set") else 0.0
            mb.box((cx, cy + cy2, h * 0.5), (w, d if tag.startswith("set") else d, h), SKY)
        # a few roof rails / antennas (opaque boxes)
        top_h = max(b[4] for b in lay)
        mb.box((lay[0][1], 0, top_h + 1.0), (0.25, 0.25, 2.0), SKY)
        specs = []
        rec = finish(name, mb, col, materials, specs, "PARK_BORDER", 1500,
                     f"Opaque stepped far-skyline massing piece {i + 1}/4 (no alpha, no interiors), footprint ~24-28 x 6-10m, height {top_h:.0f}m+, MAT_Park_Skyline_Card 1K facade tiles 6m")
        recs.append(rec)
    return recs


def build_vendor_cart(col, materials):
    mb = MB(); name = "SM_Park_VendorCart_HotDog"
    # cart box 1.7 x 0.9 x 0.8, bottom 0.62, top 1.42
    mb.box((0, 0, 1.02), (1.7, 0.9, 0.8), SIGN, uv_rect=src("cart_yellow"))
    mb.box((0, 0, 1.32), (1.74, 0.94, 0.14), SIGN, uv_rect=src("cart_red"))
    # stainless worktop + front rail
    mb.box((0, 0, 1.45), (1.84, 1.0, 0.06), IRON, uv_rect=IB)
    mb.box((0, -0.49, 1.15), (1.40, 0.035, 0.24), SIGN, uv_rect=src("cart_sign"))
    mb.box((0, -0.49, 1.37), (1.50, 0.045, 0.055), IRON, uv_rect=IB)
    mb.box((0, 0.49, 0.72), (1.4, 0.045, 0.06), IRON, uv_rect=IB)
    # wheels: two big spoked rear wheels at x=+-0.93, y=0.15, z=0.34, radius .34, thickness .07
    for sx in (-1, 1):
        x = sx * 0.93
        pts = [(x - 0.035 * sx, 0.15, 0.34), (x + 0.035 * sx, 0.15, 0.34)]
        mb.tube(pts, [0.34, 0.34], 12, IRON, cap=True, tile_region=IB)
        # hub + spokes
        mb.tube([(x, 0.15, 0.34), (x + sx * 0.07, 0.15, 0.34)], [0.08, 0.06], 6, SIGN, cap=True, tile_region=None) if False else None
        for k in range(4):
            a = k * math.pi / 4
            mb.box((x + sx * 0.037, 0.15, 0.34), (0.03, 0.62, 0.035), SIGN, rot=(a, 0, 0), uv_rect=src("cart_cream"))
    # two front caster blocks
    for sx in (-0.65, 0.65):
        mb.box((sx, -0.34, 0.16), (0.10, 0.22, 0.32), IRON, uv_rect=IB)
    # push handles at back (+Y)
    for sx in (-0.55, 0.55):
        mb.tube([(sx, 0.45, 1.30), (sx, 0.95, 1.55), (sx, 1.05, 1.68)], [0.032, 0.032, 0.032], 5, IRON, cap=True, tile_region=IB)
    mb.tube([(-0.6, 1.05, 1.68), (0.6, 1.05, 1.68)], [0.032, 0.032], 5, IRON, cap=True, tile_region=IB)
    # umbrella pole and 8-panel canopy
    mb.tube([(0, 0.12, 1.45), (0, 0.12, 2.55), (0, 0.12, 3.02), (0, 0.12, 3.10)], [0.035, 0.03, 0.025, 0.012], 6, IRON, cap=True, tile_region=IB)
    nsec = 8; R = 1.42; zrim = 2.50; zapex = 3.04; ux, uy = 0.0, 0.12
    for i in range(nsec):
        a0 = 2 * math.pi * i / nsec + 0.2; a1 = 2 * math.pi * (i + 1) / nsec + 0.2
        p0 = (ux + math.cos(a0) * R, uy + math.sin(a0) * R, zrim); p1 = (ux + math.cos(a1) * R, uy + math.sin(a1) * R, zrim)
        apex = (ux, uy, zapex)
        # alternate panels yellow / cream / red / cream
        reg = src(["cart_yellow", "cart_cream", "cart_red", "cart_cream"][i % 4])
        mb.tri(p0, p1, apex, SIGN, uv_rect=reg, smooth=False)
        mb.tri(p1, p0, apex, SIGN, uv_rect=reg, smooth=False)  # double-sided opaque
        # valance strip
        q0 = (ux + math.cos(a0) * R, uy + math.sin(a0) * R, zrim - 0.16)
        q1 = (ux + math.cos(a1) * R, uy + math.sin(a1) * R, zrim - 0.16)
        mb.quad(q0, q1, p1, p0, SIGN, uv_rect=reg)
        mb.quad(q1, q0, p0, p1, SIGN, uv_rect=reg)
    # top finial
    mb.tube([(ux, uy, zapex - 0.02), (ux, uy, zapex + 0.14)], [0.04, 0.02], 5, IRON, cap=True, tile_region=IB)
    specs = [[((0, 0, 0.85), (1.9, 1.15, 1.65))]]
    return finish(name, mb, col, materials, specs, "PARK_HARDSCAPE", 1200,
                  "Hot-dog vendor cart: steel cart, 8-panel yellow/cream/red umbrella, spoked wheels, handles, generic 'HOT DOGS' strip; Sign paint + Iron; 2 UCX? 1 body hull")
