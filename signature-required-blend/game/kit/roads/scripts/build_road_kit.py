"""Build the dblab procedural road kit in Blender 5.3 (headless).

    Blender --background --factory-startup --python scripts/build_road_kit.py -- [--with-t]

Creates game/kit/roads/road_kit.blend and exports one GLB per tile to game/exports/roads/.
Geometry is built with the Blender data API; operators are used only for lightmap UV packing
and the glTF exporter.
"""
from __future__ import annotations

import math
import os
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
PROJECT = os.path.dirname(os.path.dirname(os.path.dirname(KIT)))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
if KIT not in sys.path:
    sys.path.insert(0, KIT)
import params  # noqa: E402
import roadlib  # noqa: E402
from roadlib import MeshBuilder, CollisionSet, WHITE  # noqa: E402

ASPHALT = "MAT_Asphalt"
WHITE_PAINT = "MAT_RoadPaint_White"
GREEN = "MAT_RoadPaint_Green"
CONCRETE = "MAT_Concrete_Sidewalk"
CURB = "MAT_Curb"
IRON = "MAT_CastIron_Steel"

EXPORT_DIR = os.path.join(PROJECT, "game", "exports", "roads")


# ---------------------------------------------------------------------------
# Small geometry helpers
# ---------------------------------------------------------------------------
def poly_area(poly):
    a = 0.0
    for i in range(len(poly)):
        x0, y0 = poly[i]
        x1, y1 = poly[(i + 1) % len(poly)]
        a += x0 * y1 - x1 * y0
    return 0.5 * a


def clip_halfplane(poly, f):
    """Clip a 2D polygon keeping f(point) >= 0. Sutherland-Hodgman."""
    out = []
    n = len(poly)
    for i in range(n):
        a = poly[i]
        b = poly[(i + 1) % n]
        fa, fb = f(a), f(b)
        ina, inb = fa >= -1e-12, fb >= -1e-12
        if ina:
            out.append(a)
        if ina != inb:
            t = fa / (fa - fb)
            out.append((a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t))
    return out


def triangulate_polygon_2d(poly):
    """Ear-clipping triangulation of a simple polygon. Returns index triples (CCW)."""
    n = len(poly)
    if n < 3:
        return []
    idx = list(range(n))
    if poly_area(poly) < 0:
        idx.reverse()

    def cross2(a, b, c):
        return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])

    def point_in_tri(p, a, b, c, eps=1e-10):
        d1 = cross2(a, b, p)
        d2 = cross2(b, c, p)
        d3 = cross2(c, a, p)
        neg = (d1 < -eps) or (d2 < -eps) or (d3 < -eps)
        pos = (d1 > eps) or (d2 > eps) or (d3 > eps)
        return not (neg and pos)

    tris = []
    guard = 0
    while len(idx) > 3 and guard < 10000:
        guard += 1
        m = len(idx)
        ear_found = False
        for i in range(m):
            ia, ib, ic = idx[(i - 1) % m], idx[i], idx[(i + 1) % m]
            a, b, c = poly[ia], poly[ib], poly[ic]
            if cross2(a, b, c) <= 1e-12:
                continue
            blocked = False
            for j in idx:
                if j in (ia, ib, ic):
                    continue
                if point_in_tri(poly[j], a, b, c):
                    blocked = True
                    break
            if blocked:
                continue
            tris.append((ia, ib, ic))
            idx.pop(i)
            ear_found = True
            break
        if not ear_found:
            # drop a collinear vertex if one exists, otherwise fail loudly
            removed = False
            for i in range(m):
                ia, ib, ic = idx[(i - 1) % m], idx[i], idx[(i + 1) % m]
                if abs(cross2(poly[ia], poly[ib], poly[ic])) <= 1e-10:
                    idx.pop(i)
                    removed = True
                    break
            if not removed:
                print("EARFAIL remaining:", [(i, tuple(round(c, 4) for c in poly[i])) for i in idx])
                raise ValueError(f"ear clipping failed on polygon with {len(idx)} verts")
    if len(idx) == 3:
        tris.append(tuple(idx))
    return tris


def add_diagonal_hatch(mb, x0, x1, y0, y1, pitch, width_perp, z, mat, active_fn=None):
    """Diagonal white stripes (y = x + c band) clipped to the rectangle."""
    dw = width_perp * math.sqrt(2.0)
    c_min = y0 - x1 - dw
    c_max = y1 - x0 + 1e-9
    c = math.floor(c_min / pitch) * pitch
    count = 0
    while c <= c_max:
        poly = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        poly = clip_halfplane(poly, lambda p, c=c: (p[1] - p[0]) - c)
        poly = clip_halfplane(poly, lambda p, c=c: (c + dw) - (p[1] - p[0]))
        if len(poly) >= 3 and abs(poly_area(poly)) > 1e-6:
            cy = sum(p[1] for p in poly) / len(poly)
            if active_fn is None or active_fn(cy):
                mb.add_poly([(p[0], p[1], z) for p in poly], mat, hint=(0, 0, 1))
                count += 1
        c += pitch
    return count


def stroke_segment(mb, p0, p1, width, z, mat, hint=(0, 0, 1)):
    dx, dy = p1[0] - p0[0], p1[1] - p0[1]
    ln = math.hypot(dx, dy)
    if ln < 1e-9:
        return
    nx, ny = -dy / ln * width * 0.5, dx / ln * width * 0.5
    pts = [(p0[0] + nx, p0[1] + ny, z), (p0[0] - nx, p0[1] - ny, z),
           (p1[0] - nx, p1[1] - ny, z), (p1[0] + nx, p1[1] + ny, z)]
    mb.add_poly(pts, mat, hint=hint)


def add_bike_glyph(mb, cx, cy, z):
    G = params
    segs = G.GLYPH_SEGMENTS

    def ring(center_y):
        r_o = G.GLYPH_WHEEL_R + G.GLYPH_WHEEL_STROKE * 0.5
        r_i = G.GLYPH_WHEEL_R - G.GLYPH_WHEEL_STROKE * 0.5
        for i in range(segs):
            a0 = 2 * math.pi * i / segs
            a1 = 2 * math.pi * (i + 1) / segs
            pts = [
                (cx + r_o * math.cos(a0), cy + center_y + r_o * math.sin(a0), z),
                (cx + r_o * math.cos(a1), cy + center_y + r_o * math.sin(a1), z),
                (cx + r_i * math.cos(a1), cy + center_y + r_i * math.sin(a1), z),
                (cx + r_i * math.cos(a0), cy + center_y + r_i * math.sin(a0), z),
            ]
            mb.add_poly(pts, WHITE_PAINT, hint=(0, 0, 1))

    ring(+G.GLYPH_WHEEL_DY)   # rear wheel
    ring(-G.GLYPH_WHEEL_DY)   # front wheel
    w = G.GLYPH_STROKE
    rear = (0.0, +0.50)
    front = (0.0, -0.50)
    bb = (-0.045, 0.06)
    seat = (0.035, 0.33)
    head = (-0.035, -0.24)
    strokes = [
        (rear, bb, w * 0.9),          # chainstay
        (rear, seat, w * 0.85),       # seatstay
        (bb, seat, w),                # seat tube
        (seat, head, w),              # top tube
        (bb, head, w),                # down tube
        (head, front, w * 0.95),      # fork
        ((-0.21, -0.245), (0.21, -0.245), w),   # handlebar
        ((-0.125, 0.315), (0.125, 0.345), w * 1.05),  # saddle
    ]
    for a, b, ww in strokes:
        stroke_segment(mb, (cx + a[0], cy + a[1]), (cx + b[0], cy + b[1]), ww, z, WHITE_PAINT)


def add_rect(mb, x0, x1, y0, y1, z, mat, color=WHITE):
    mb.add_rect(x0, x1, y0, y1, z, mat, color=color)


# ---------------------------------------------------------------------------
# Road markings
# ---------------------------------------------------------------------------
def add_bike_lane(mb, y0, y1, glyph_center=None):
    add_rect(mb, params.BIKE_GREEN_X[0], params.BIKE_GREEN_X[1], y0, y1, params.PAINT_Z, GREEN)
    add_rect(mb, params.BIKE_EDGE_CURB[0], params.BIKE_EDGE_CURB[1], y0, y1, params.PAINT_Z, WHITE_PAINT)
    add_rect(mb, params.BIKE_EDGE_BUFFER[0], params.BIKE_EDGE_BUFFER[1], y0, y1, params.PAINT_Z, WHITE_PAINT)
    if glyph_center is not None:
        add_bike_glyph(mb, glyph_center[0], glyph_center[1], params.PAINT_OVER_GREEN_Z)


def add_car_dashes(mb, segments):
    x0 = params.CAR_DIVIDER_X - params.CAR_DIVIDER_W * 0.5
    x1 = params.CAR_DIVIDER_X + params.CAR_DIVIDER_W * 0.5
    for y0, y1 in segments:
        add_rect(mb, x0, x1, y0, y1, params.PAINT_Z, WHITE_PAINT)


def buffer_dash_active(cy):
    t = (cy - params.BUFFER_DASH_PHASE) % params.BUFFER_DASH_PITCH
    return t < params.BUFFER_DASH_ACTIVE


def build_straight_a(mb):
    add_rect(mb, -6.0, 6.0, -12.0, 12.0, 0.0, ASPHALT)
    y0, y1 = params.BIKE_PAINT_Y
    add_bike_lane(mb, y0, y1, params.GLYPH_CENTER)
    add_diagonal_hatch(mb, params.BUFFER_HATCH_X[0], params.BUFFER_HATCH_X[1], y0, y1,
                       params.BUFFER_HATCH_PITCH, params.BUFFER_HATCH_WIDTH, params.PAINT_Z, WHITE_PAINT)
    add_car_dashes(mb, params.CAR_DASH_SEGMENTS)
    add_rect(mb, params.PARKING_LINE_X - 0.05, params.PARKING_LINE_X + 0.05, y0, y1, params.PAINT_Z, WHITE_PAINT)
    return [hull_box(-6.0, 6.0, -12.0, 12.0, -0.20, 0.0)]


def build_straight_b(mb):
    add_rect(mb, -6.0, 6.0, -12.0, 12.0, 0.0, ASPHALT)
    y0, y1 = params.BIKE_PAINT_Y
    add_bike_lane(mb, y0, y1, params.GLYPH_CENTER)
    # dashed bike buffer
    add_diagonal_hatch(mb, params.BUFFER_HATCH_X[0], params.BUFFER_HATCH_X[1], y0, y1,
                       params.BUFFER_HATCH_PITCH, params.BUFFER_HATCH_WIDTH, params.PAINT_Z, WHITE_PAINT,
                       active_fn=buffer_dash_active)
    # double-white centre line
    for x0, x1 in params.B_DOUBLE_LINES:
        add_rect(mb, x0, x1, y0, y1, params.PAINT_Z, WHITE_PAINT)
    # no-parking hatch band + parking boundary line
    add_diagonal_hatch(mb, params.B_NO_PARKING_HATCH_X[0], params.B_NO_PARKING_HATCH_X[1], y0, y1,
                       params.B_NO_PARKING_HATCH_PITCH, params.B_NO_PARKING_HATCH_WIDTH, params.PAINT_Z, WHITE_PAINT)
    add_rect(mb, params.PARKING_LINE_X - 0.05, params.PARKING_LINE_X + 0.05, y0, y1, params.PAINT_Z, WHITE_PAINT)
    return [hull_box(-6.0, 6.0, -12.0, 12.0, -0.20, 0.0)]


def build_crosswalk_tile(mb):
    add_rect(mb, -6.0, 6.0, -12.0, 12.0, 0.0, ASPHALT)
    y0 = params.CROSSWALK_TILE_GREEN_END_Y
    y1 = params.BIKE_PAINT_Y[1]
    add_bike_lane(mb, y0, y1, (params.GLYPH_CENTER[0], 2.0))
    add_diagonal_hatch(mb, params.BUFFER_HATCH_X[0], params.BUFFER_HATCH_X[1], params.CROSSWALK_TILE_BUFFER_END_Y, y1,
                       params.BUFFER_HATCH_PITCH, params.BUFFER_HATCH_WIDTH, params.PAINT_Z, WHITE_PAINT)
    add_car_dashes(mb, [(1.0, 4.0)])
    add_rect(mb, params.PARKING_LINE_X - 0.05, params.PARKING_LINE_X + 0.05,
             params.CROSSWALK_TILE_BUFFER_END_Y, y1, params.PAINT_Z, WHITE_PAINT)
    # zebra bars
    cy0, cy1 = params.CROSSWALK_Y
    for k in range(params.CROSSWALK_BARS):
        bx0 = params.CROSSWALK_X_START + k * (params.CROSSWALK_BAR_W + params.CROSSWALK_BAR_GAP)
        add_rect(mb, bx0, bx0 + params.CROSSWALK_BAR_W, cy0, cy1, params.PAINT_Z, WHITE_PAINT)
    # stop bar upstream of the zebra (spans car lanes only)
    add_rect(mb, params.STOP_BAR_X[0], params.STOP_BAR_X[1], params.STOP_BAR_Y[0], params.STOP_BAR_Y[1],
             params.PAINT_Z, WHITE_PAINT)
    return [hull_box(-6.0, 6.0, -12.0, 12.0, -0.20, 0.0)]


# ---------------------------------------------------------------------------
# Collision hull helpers
# ---------------------------------------------------------------------------
def hull_box(x0, x1, y0, y1, z0, z1):
    c = CollisionSet("hull")
    c.add_box(x0, x1, y0, y1, z0, z1)
    return c


def hull_ngon(cx, cy, radius, n, z0, z1):
    c = CollisionSet("hull")
    c.add_ngon_prism(cx, cy, radius, n, z0, z1)
    return c


def hull_wedge(p1, p2, q2, q1, z0, ztop):
    c = CollisionSet("hull")
    c.add_wedge(p1, p2, q2, q1, z0, ztop)
    return c


def hull_xform(hull, fn):
    c = CollisionSet("hull")
    c.add_transformed(hull, fn)
    return c


# ---------------------------------------------------------------------------
# Sidewalk straight
# ---------------------------------------------------------------------------
def build_sidewalk_straight(mb):
    y0, y1 = -12.0, 12.0
    x_face = -2.0
    x_bev = -2.0 + params.CURB_BEVEL           # -1.97
    x_top_in = -2.0 + params.CURB_TOP_W        # -1.85
    z_bev_top = params.CURB_H                  # 0.15
    z_face_top = params.CURB_FACE_TOP_Z        # 0.12
    z_back = params.SIDEWALK_Z0 + params.SIDEWALK_SLOPE * (params.SIDEWALK_WIDTH - params.CURB_TOP_W)
    # curb face
    mb.add_poly([(x_face, y0, 0.0), (x_face, y1, 0.0), (x_face, y1, z_face_top), (x_face, y0, z_face_top)],
                CURB, hint=(-1, 0, 0))
    # bevel
    mb.add_poly([(x_face, y0, z_face_top), (x_face, y1, z_face_top), (x_bev, y1, z_bev_top), (x_bev, y0, z_bev_top)],
                CURB, hint=(-0.7, 0, 0.7))
    # curb top
    mb.add_poly([(x_bev, y0, z_bev_top), (x_bev, y1, z_bev_top), (x_top_in, y1, z_bev_top), (x_top_in, y0, z_bev_top)],
                CURB, hint=(0, 0, 1))
    # concrete sidewalk slab with 1% cross-slope
    mb.add_poly([(x_top_in, y0, params.SIDEWALK_Z0), (2.0, y0, z_back), (2.0, y1, z_back), (x_top_in, y1, params.SIDEWALK_Z0)],
                CONCRETE, hint=(0, 0, 1))
    return [hull_box(-2.0, 2.0, -12.0, 12.0, -0.10, params.CURB_H)]


# ---------------------------------------------------------------------------
# Corner sidewalk + ramp + tactile strip (local coords [-2, 2])
# ---------------------------------------------------------------------------
def _solve_line_circle(p, d, center, radius):
    ox, oy = p[0] - center[0], p[1] - center[1]
    A = d[0] * d[0] + d[1] * d[1]
    B = 2 * (ox * d[0] + oy * d[1])
    C = ox * ox + oy * oy - radius * radius
    disc = B * B - 4 * A * C
    if disc < 0:
        raise ValueError("ramp side does not meet inner curb arc")
    sq = math.sqrt(disc)
    t1 = (-B - sq) / (2 * A)
    t2 = (-B + sq) / (2 * A)
    ts = sorted([t for t in (t1, t2) if t > 1e-9])
    return p[0] + ts[0] * d[0], p[1] + ts[0] * d[1]


# Precompute where the ramp sides cross the inner curb arc (radius 2.35).
_RAMP_DIR = (params.RAMP_Q1[0] - params.RAMP_P1[0], params.RAMP_Q1[1] - params.RAMP_P1[1])
_S1 = _solve_line_circle(params.RAMP_P1, _RAMP_DIR, params.CORNER_CENTER, params.CORNER_INNER_R)
_S2 = _solve_line_circle(params.RAMP_P2, _RAMP_DIR, params.CORNER_CENTER, params.CORNER_INNER_R)
_ANG_S1 = math.degrees(math.atan2(_S1[1] - params.CORNER_CENTER[1], _S1[0] - params.CORNER_CENTER[0])) % 360.0
_ANG_S2 = math.degrees(math.atan2(_S2[1] - params.CORNER_CENTER[1], _S2[0] - params.CORNER_CENTER[0])) % 360.0
_ANG_P1 = params.RAMP_ARC_START_DEG
_ANG_P2 = params.RAMP_ARC_END_DEG


def _arc_angles(a0, a1, step=5.0):
    """Inclusive sample angles from a0 to a1 (a1 > a0)."""
    n = max(1, int(math.ceil(abs(a1 - a0) / step)))
    return [a0 + (a1 - a0) * i / n for i in range(n + 1)]


def add_corner_visual(mb, T, curb_mat):
    """Add one corner sidewalk (local [-2,2]) transformed by T(x,y,z)->(x,y,z).

    Curb return R=2.5, ramp chord across 203..247 deg, 1.8 m run, tactile domes, 1% cross-slope.
    """
    C = params.CORNER_CENTER
    R_in = params.CORNER_INNER_R
    R_bv = params.CORNER_BEVEL_R
    R_out = params.CORNER_R
    inner = params.CORNER_CURB_INNER  # -1.85
    S1, S2 = _S1, _S2

    def P(x, y, z=0.0):
        return T(x, y, z)

    def sz(x, y):
        return params.corner_surface_z(x, y)

    # --- sidewalk top region, built as two planar patches split along the valley crease y==x ---
    # South/east of the crease (u >= v): z = 0.15 + slope * (y + 1.85). North/west (u <= v): z = 0.15 + slope * (x + 1.85).
    # Splitting along the crease (from ramp top midpoint M to the NE corner) makes every triangle exact on its plane,
    # so the ramp top edge Q1-M-Q2 and the tactile strip sit flush with zero interpolation gaps.
    Mpt = params.RAMP_TOP_MID
    arc_right = [params.corner_pt(a, R_in) for a in _arc_angles(_ANG_S2, 270.0, 6.0)][1:-1]
    arc_left = [params.corner_pt(a, R_in) for a in reversed(_arc_angles(180.0, _ANG_S1, 6.0))][1:-1]
    loop_a = [Mpt, params.RAMP_Q2, S2] + arc_right + [(C[0], inner), (2.0, inner), (2.0, 2.0)]
    loop_b = [params.RAMP_Q1, S1] + arc_left + [(inner, C[1]), (inner, 2.0), (2.0, 2.0), Mpt]

    def z_south_east(x, y):
        return params.SIDEWALK_Z0 + params.SIDEWALK_SLOPE * max(0.0, y - inner)

    def z_north_west(x, y):
        return params.SIDEWALK_Z0 + params.SIDEWALK_SLOPE * max(0.0, x - inner)

    total_loop_area = abs(poly_area(loop_a)) + abs(poly_area(loop_b))
    tri_area = 0.0
    for loop, zfn in ((loop_a, z_south_east), (loop_b, z_north_west)):
        tris = triangulate_polygon_2d(loop)
        for ia, ib, ic in tris:
            a, b, c = loop[ia], loop[ib], loop[ic]
            tri_area += abs(0.5 * ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])))
            mb.add_tri(P(a[0], a[1], zfn(*a)), P(b[0], b[1], zfn(*b)), P(c[0], c[1], zfn(*c)),
                       CONCRETE, hint=(0, 0, 1))
    if abs(tri_area - total_loop_area) > 1e-6:
        raise RuntimeError(f"corner sidewalk triangulation area mismatch: {tri_area} vs {total_loop_area}")

    # --- straight curb on the west edge (y from tangent 0.5 to 2.0) ---
    y0, y1 = C[1], 2.0
    mb.add_poly([P(-2.0, y0, 0.0), P(-2.0, y1, 0.0), P(-2.0, y1, 0.12), P(-2.0, y0, 0.12)], curb_mat, hint=(-1, 0, 0))
    mb.add_poly([P(-2.0, y0, 0.12), P(-2.0, y1, 0.12), P(-1.97, y1, 0.15), P(-1.97, y0, 0.15)], curb_mat, hint=(-0.7, 0, 0.7))
    mb.add_poly([P(-1.97, y0, 0.15), P(-1.97, y1, 0.15), P(inner, y1, 0.15), P(inner, y0, 0.15)], curb_mat, hint=(0, 0, 1))
    # --- straight curb on the south edge (x from tangent 0.5 to 2.0) ---
    x0, x1 = C[0], 2.0
    mb.add_poly([P(x0, -2.0, 0.0), P(x1, -2.0, 0.0), P(x1, -2.0, 0.12), P(x0, -2.0, 0.12)], curb_mat, hint=(0, -1, 0))
    mb.add_poly([P(x0, -2.0, 0.12), P(x1, -2.0, 0.12), P(x1, -1.97, 0.15), P(x0, -1.97, 0.15)], curb_mat, hint=(0, -0.7, 0.7))
    mb.add_poly([P(x0, -1.97, 0.15), P(x1, -1.97, 0.15), P(x1, inner, 0.15), P(x0, inner, 0.15)], curb_mat, hint=(0, 0, 1))

    # --- curb return arcs outside the ramp cut (180..203 and 247..270) ---
    for a_start, a_end in ((180.0, _ANG_P1), (_ANG_P2, 270.0)):
        angs = _arc_angles(a_start, a_end, 5.0)
        for i in range(len(angs) - 1):
            a0, a1 = angs[i], angs[i + 1]
            am = math.radians((a0 + a1) * 0.5)
            rad_hint = (math.cos(am), math.sin(am))
            # profile points at each angle
            def ringpt(a, r, z):
                x = C[0] + r * math.cos(math.radians(a))
                y = C[1] + r * math.sin(math.radians(a))
                return P(x, y, z)
            def innerpt(a):
                x = C[0] + R_in * math.cos(math.radians(a))
                y = C[1] + R_in * math.sin(math.radians(a))
                return P(x, y, sz(x, y))
            # face
            mb.add_quad(ringpt(a0, R_out, 0.0), ringpt(a1, R_out, 0.0), ringpt(a1, R_out, 0.12), ringpt(a0, R_out, 0.12),
                        curb_mat, hint=(rad_hint[0], rad_hint[1], 0.0))
            # bevel
            mb.add_quad(ringpt(a0, R_out, 0.12), ringpt(a1, R_out, 0.12), ringpt(a1, R_bv, 0.15), ringpt(a0, R_bv, 0.15),
                        curb_mat, hint=(rad_hint[0] * 0.7, rad_hint[1] * 0.7, 0.7))
            # top (flows into the sloping sidewalk at the inner arc)
            mb.add_quad(ringpt(a0, R_bv, 0.15), ringpt(a1, R_bv, 0.15), innerpt(a1), innerpt(a0),
                        curb_mat, hint=(0, 0, 1))

    # --- close the two small top-view gaps where the ramp cut meets the inner curb arc ---
    for p_ang, Spt in ((_ANG_P1, S1), (_ANG_P2, S2)):
        ob = params.corner_pt(p_ang, R_bv)
        ib = params.corner_pt(p_ang, R_in)
        mb.add_tri(P(ob[0], ob[1], 0.15), P(ib[0], ib[1], sz(*ib)), P(Spt[0], Spt[1], sz(*Spt)),
                   CONCRETE, hint=(0, 0, 1))

    # --- ramp visual: bottom chord P1-P2 at z=0, top edge Q1-M-Q2 at sidewalk height ---
    P1_2, P2_2 = params.RAMP_P1, params.RAMP_P2
    Q1_2, Q2_2, M_2 = params.RAMP_Q1, params.RAMP_Q2, params.RAMP_TOP_MID
    p1 = P(P1_2[0], P1_2[1], 0.0)
    p2 = P(P2_2[0], P2_2[1], 0.0)
    q1 = P(Q1_2[0], Q1_2[1], sz(*Q1_2))
    q2 = P(Q2_2[0], Q2_2[1], sz(*Q2_2))
    mm = P(M_2[0], M_2[1], sz(*M_2))
    mb.add_tri(p1, p2, mm, CONCRETE, hint=(0, 0, 1))
    mb.add_tri(p1, mm, q1, CONCRETE, hint=(0, 0, 1))
    mb.add_tri(p2, q2, mm, CONCRETE, hint=(0, 0, 1))
    # ramp side walls (closed cut banks down to z=0)
    mb.add_tri(p1, q1, P(Q1_2[0], Q1_2[1], 0.0), CONCRETE, hint=(-0.707, 0.707, 0.0))
    mb.add_tri(p2, P(Q2_2[0], Q2_2[1], 0.0), q2, CONCRETE, hint=(0.707, -0.707, 0.0))

    # --- tactile paving strip at the top of the ramp (plate + 20 domes), warm yellow via vertex colour ---
    TACTILE_COL = (1.0, 0.78, 0.16, 1.0)
    dvec = params.RAMP_TOPDIR
    vvec = (dvec[0], -dvec[1])

    def strip_pt(a, w):
        return (M_2[0] + a * dvec[0] + w * vvec[0], M_2[1] + a * dvec[1] + w * vvec[1])

    a_vals = [0.02, 0.23, 0.43, 0.64]
    w_vals = [-0.82, 0.0, 0.82]
    for ia in range(len(a_vals) - 1):
        for iw in range(len(w_vals) - 1):
            corners2 = []
            for a, w in ((a_vals[ia], w_vals[iw]), (a_vals[ia], w_vals[iw + 1]),
                         (a_vals[ia + 1], w_vals[iw + 1]), (a_vals[ia + 1], w_vals[iw])):
                x, y = strip_pt(a, w)
                corners2.append(P(x, y, sz(x, y) + 0.0012))
            mb.add_poly(corners2, CONCRETE, hint=(0, 0, 1), colors=[TACTILE_COL] * 4)
    dome_w = [-0.60, -0.20, 0.20, 0.60]
    dome_a = [0.09, 0.21, 0.33, 0.45, 0.57]
    for a in dome_a:
        for w in dome_w:
            cx, cy = strip_pt(a, w)
            zb = sz(cx, cy) + 0.0016
            zt = zb + 0.0080
            hb, ht = 0.072, 0.032

            center_w = P(cx, cy, zb)
            base2 = []
            for da, dw_ in ((-hb, -hb), (hb, -hb), (hb, hb), (-hb, hb)):
                x, y = strip_pt(a + da, w + dw_)
                base2.append(P(x, y, zb))
            top2 = []
            for da, dw_ in ((-ht, -ht), (ht, -ht), (ht, ht), (-ht, ht)):
                x, y = strip_pt(a + da, w + dw_)
                top2.append(P(x, y, zt))
            mb.add_poly(top2, CONCRETE, hint=(0, 0, 1), colors=[TACTILE_COL] * 4)
            for k in range(4):
                j = (k + 1) % 4
                mx = 0.5 * (base2[k][0] + base2[j][0]) - center_w[0]
                my = 0.5 * (base2[k][1] + base2[j][1]) - center_w[1]
                mb.add_quad(base2[k], base2[j], top2[j], top2[k], CONCRETE, hint=(mx, my, 0.3), colors=[TACTILE_COL] * 4)

    return mb


# Collision hulls for one corner sidewalk in local coords (curb on -X/-Y, ramp to SW).
def corner_local_hulls():
    z0 = -0.05
    ztop = params.CURB_H
    hulls = []
    # curb top strips
    hulls.append(hull_box(-2.0, -1.85, 0.5, 2.0, z0, ztop))
    hulls.append(hull_box(0.5, 2.0, -2.0, -1.85, z0, ztop))
    # raised sidewalk regions away from the ramp
    hulls.append(hull_box(0.80, 2.0, -1.85, 2.0, 0.0, ztop))      # east block
    hulls.append(hull_box(-1.85, 2.0, 0.80, 2.0, 0.0, ztop))      # north block
    hulls.append(hull_box(0.50, 0.80, -1.85, -0.53, 0.0, ztop))   # SE sliver beside ramp
    hulls.append(hull_box(-1.85, -0.90, 0.50, 0.80, 0.0, ztop))   # NW sliver beside ramp
    # upper triangle between ramp top edge (x+y=0.268) and the blocks
    hulls.append(hull_box(-0.528, 0.0, 0.532, 0.80, 0.0, ztop))
    hulls.append(hull_box(-0.264, 0.0, 0.268, 0.532, 0.0, ztop))
    hulls.append(hull_box(0.0, 0.268, 0.268, 0.80, 0.0, ztop))
    hulls.append(hull_box(0.268, 0.80, 0.0, 0.80, 0.0, ztop))
    # ramp wedge (top edge Q1-Q2 at z=0.16653)
    hulls.append(hull_wedge(params.RAMP_P1, params.RAMP_P2, params.RAMP_Q2, params.RAMP_Q1, 0.0, params.RAMP_HULL_Z_TOP))
    return hulls


def _affine_from_local_corner(center=(0.0, 0.0), k=0):
    """Map corner-local coords to tile coords: shift by center after rotation k*90 about local origin."""
    def fn(x, y, z):
        rx, ry = roadlib.rot_z(x, y, k)
        return (rx + center[0], ry + center[1], z)
    return fn


def _ne_quadrant_xform(k):
    """For intersection corners: local corner [-2,2] -> NE world (+8,+8), then rotate k*90 about tile origin."""
    def fn(x, y, z):
        return roadlib.rot_z(x + 8.0, y + 8.0, k) + (z,)
    return fn


def _ne_strip_xform(k):
    def fn(x, y, z):
        return roadlib.rot_z(x, y, k) + (z,)
    return fn


def build_sidewalk_corner(mb):
    add_corner_visual(mb, _affine_from_local_corner((0, 0), 0), CURB)
    return corner_local_hulls()


def add_approach_strip_visual(mb, k, curb_mat):
    """NE-base approach strips of the intersection, rotated k*90 about origin."""
    T = _ne_strip_xform(k)
    x_top = params.HALF_ROAD + params.CURB_TOP_W      # 6.15
    slope = params.SIDEWALK_SLOPE
    # North approach strip: x in [6,10], y in [10,12], curb along x=6
    def P(x, y, z):
        return T(x, y, z)
    y0, y1 = 10.0, 12.0
    mb.add_quad(P(6.0, y0, 0.0), P(6.0, y1, 0.0), P(6.0, y1, 0.12), P(6.0, y0, 0.12), curb_mat, hint=(-1, 0, 0))
    mb.add_quad(P(6.0, y0, 0.12), P(6.0, y1, 0.12), P(6.03, y1, 0.15), P(6.03, y0, 0.15), curb_mat, hint=(-0.7, 0, 0.7))
    mb.add_quad(P(6.03, y0, 0.15), P(6.03, y1, 0.15), P(x_top, y1, 0.15), P(x_top, y0, 0.15), curb_mat, hint=(0, 0, 1))
    z_back = params.SIDEWALK_Z0 + slope * (10.0 - x_top)
    mb.add_quad(P(x_top, y0, params.SIDEWALK_Z0), P(10.0, y0, z_back), P(10.0, y1, z_back), P(x_top, y1, params.SIDEWALK_Z0),
                CONCRETE, hint=(0, 0, 1))
    # East approach strip: x in [10,12], y in [6,10], curb along y=6
    x0, x1 = 10.0, 12.0
    mb.add_quad(P(x0, 6.0, 0.0), P(x1, 6.0, 0.0), P(x1, 6.0, 0.12), P(x0, 6.0, 0.12), curb_mat, hint=(0, -1, 0))
    mb.add_quad(P(x0, 6.0, 0.12), P(x1, 6.0, 0.12), P(x1, 6.03, 0.15), P(x0, 6.03, 0.15), curb_mat, hint=(0, -0.7, 0.7))
    mb.add_quad(P(x0, 6.03, 0.15), P(x1, 6.03, 0.15), P(x1, x_top, 0.15), P(x0, x_top, 0.15), curb_mat, hint=(0, 0, 1))
    mb.add_quad(P(x0, x_top, params.SIDEWALK_Z0), P(x1, x_top, params.SIDEWALK_Z0), P(x1, 10.0, z_back), P(x0, 10.0, z_back),
                CONCRETE, hint=(0, 0, 1))


def add_approach_strip_hulls(hulls, k):
    def xf(x, y, z):
        return roadlib.rot_z(x, y, k) + (z,)
    # north strip [6,10]x[10,12], east strip [10,12]x[6,10]
    hulls.append(hull_xform(hull_box(6.0, 10.0, 10.0, 12.0, 0.0, params.CURB_H), xf))
    hulls.append(hull_xform(hull_box(10.0, 12.0, 6.0, 10.0, 0.0, params.CURB_H), xf))


def build_intersection(mb):
    # asphalt cross: five rectangles meeting on shared edges
    add_rect(mb, -6, 6, -6, 6, 0.0, ASPHALT)
    add_rect(mb, -6, 6, 6, 12, 0.0, ASPHALT)
    add_rect(mb, -6, 6, -12, -6, 0.0, ASPHALT)
    add_rect(mb, 6, 12, -6, 6, 0.0, ASPHALT)
    add_rect(mb, -12, -6, -6, 6, 0.0, ASPHALT)
    # crosswalks + stop bars
    for (x0, x1, y0, y1) in params.INTERSECTION_PAINT_RECTS:
        add_rect(mb, x0, x1, y0, y1, params.PAINT_Z, WHITE_PAINT)
    # corners + approach strips (concrete slot carries curb/ramp/tactile on the intersection)
    hulls = [hull_box(-6.0, 6.0, -12.0, 12.0, -0.20, 0.0), hull_box(-12.0, 12.0, -6.0, 6.0, -0.20, 0.0)]
    local_hulls = corner_local_hulls()
    for k in range(4):
        add_corner_visual(mb, _ne_quadrant_xform(k), CONCRETE)
        add_approach_strip_visual(mb, k, CONCRETE)
        add_approach_strip_hulls(hulls, k)
        xf = _ne_quadrant_xform(k)
        for h in local_hulls:
            hulls.append(hull_xform(h, xf))
    return hulls


# ---------------------------------------------------------------------------
# Props: manholes, storm drain, potholes
# ---------------------------------------------------------------------------
def add_lathe(mb, profile, segs, mat, smooth=True, color=WHITE):
    """Lathe a profile [(r,z), ...] outer->inner around Z. Handles r==0 center points."""
    rings = []
    for (r, z) in profile:
        if r <= 1e-9:
            rings.append(("center", mb.add_vertex((0.0, 0.0, z), color)))
        else:
            ids = []
            for s in range(segs):
                a = 2 * math.pi * s / segs
                ids.append(mb.add_vertex((r * math.cos(a), r * math.sin(a), z), color))
            rings.append(("ring", ids))
    for i in range(len(rings) - 1):
        kind0, r0 = rings[i]
        kind1, r1 = rings[i + 1]
        (ra, za) = profile[i]
        (rb, zb) = profile[i + 1]
        dr, dz = rb - ra, zb - za
        ln = math.hypot(dr, dz)
        nr, nz = (dz / ln, -dr / ln) if ln > 1e-12 else (0.0, 1.0)
        if kind0 == "ring" and kind1 == "ring":
            for s in range(segs):
                s2 = (s + 1) % segs
                am = 2 * math.pi * (s + 0.5) / segs
                hint = (nr * math.cos(am), nr * math.sin(am), nz)
                mb.add_indexed_poly([r0[s], r0[s2], r1[s2], r1[s]], mat, hint=hint, smooth=smooth)
        elif kind0 == "ring" and kind1 == "center":
            c = r1
            for s in range(segs):
                s2 = (s + 1) % segs
                mb.add_indexed_poly([r0[s], r0[s2], c], mat, hint=(nr * 0.2, 0.2, nz), smooth=smooth)


def add_bar(mb, x0, x1, y0, y1, z0, z1, mat, top_only=False):
    """Axis-aligned raised block: top + 4 walls down to z0."""
    mb.add_poly([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], mat, hint=(0, 0, 1))
    if top_only:
        return
    mb.add_poly([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], mat, hint=(0, -1, 0))
    mb.add_poly([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], mat, hint=(1, 0, 0))
    mb.add_poly([(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)], mat, hint=(0, 1, 0))
    mb.add_poly([(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], mat, hint=(-1, 0, 0))


def build_manhole_a(mb):
    segs = 32
    profile = [(0.41, 0.002), (0.405, 0.018), (0.375, 0.038), (0.345, 0.038), (0.325, 0.005), (0.0, 0.005)]
    add_lathe(mb, profile, segs, IRON, smooth=True)
    # 5 x 5 raised waffle lugs inside the recessed field
    base_z, top_z = 0.005, 0.038
    half = 0.024
    for iy in range(-2, 3):
        for ix in range(-2, 3):
            cx, cy = ix * 0.095, iy * 0.095
            mb.add_poly([(cx - half, cy - half, top_z), (cx + half, cy - half, top_z),
                         (cx + half, cy + half, top_z), (cx - half, cy + half, top_z)], IRON, hint=(0, 0, 1))
            # side walls from field up to the lug top
            x0, x1, y0, y1 = cx - half, cx + half, cy - half, cy + half
            mb.add_poly([(x0, y0, base_z), (x1, y0, base_z), (x1, y0, top_z), (x0, y0, top_z)], IRON, hint=(0, -1, 0))
            mb.add_poly([(x1, y0, base_z), (x1, y1, base_z), (x1, y1, top_z), (x1, y0, top_z)], IRON, hint=(1, 0, 0))
            mb.add_poly([(x1, y1, base_z), (x0, y1, base_z), (x0, y1, top_z), (x1, y1, top_z)], IRON, hint=(0, 1, 0))
            mb.add_poly([(x0, y1, base_z), (x0, y0, base_z), (x0, y0, top_z), (x0, y1, top_z)], IRON, hint=(-1, 0, 0))
    return [hull_ngon(0.0, 0.0, 0.41, 16, -0.12, 0.0)]


def build_manhole_b(mb):
    segs = 24
    base_z, top_z = 0.005, 0.038
    # recessed disc + raised frame
    profile = [(0.41, 0.002), (0.405, 0.018), (0.375, 0.038), (0.345, 0.038), (0.325, 0.005), (0.0, 0.005)]
    add_lathe(mb, profile, segs, IRON, smooth=True)
    # two raised concentric rings (annular bands with walls)
    for r_in, r_out in ((0.095, 0.145), (0.205, 0.255)):
        ring_profile = [(r_out, base_z), (r_out, top_z), (r_in, top_z), (r_in, base_z)]
        add_lathe(mb, ring_profile, segs, IRON, smooth=False)
    # center hub disc
    add_lathe(mb, [(0.075, base_z), (0.075, top_z), (0.0, top_z)], segs, IRON, smooth=False)
    # 8 radial spokes (axis-aligned/45deg bars constructed in local frame)
    for i in range(8):
        ang = math.radians(22.5 + 45.0 * i)
        ux, uy = math.cos(ang), math.sin(ang)
        vx, vy = -uy, ux
        r0, r1, hw = 0.06, 0.31, 0.0225
        def pt(r, h, z):
            return (r * ux + h * vx, r * uy + h * vy, z)
        c = [pt(r0, -hw, 0), pt(r1, -hw, 0), pt(r1, hw, 0), pt(r0, hw, 0)]
        t = [pt(r0, -hw, top_z), pt(r1, -hw, top_z), pt(r1, hw, top_z), pt(r0, hw, top_z)]
        mb.add_quad(t[0], t[1], t[2], t[3], IRON, hint=(0, 0, 1))
        # long side walls
        mb.add_quad(c[0], c[1], t[1], t[0], IRON, hint=(vx, vy, 0))
        mb.add_quad(c[2], c[3], t[3], t[2], IRON, hint=(-vx, -vy, 0))
        # end walls
        mb.add_quad(c[1], c[2], t[2], t[1], IRON, hint=(ux, uy, 0))
        mb.add_quad(c[3], c[0], t[0], t[3], IRON, hint=(-ux, -uy, 0))
    return [hull_ngon(0.0, 0.0, 0.41, 16, -0.12, 0.0)]


def build_storm_drain(mb):
    base_z, top_z = 0.002, 0.014
    frame_w = 0.045
    # cavity floor (dark cast iron)
    mb.add_rect(-0.205, 0.205, -0.555, 0.555, 0.003, IRON, color=(1, 1, 1, 1))
    # frame: left/right rails + end rails
    add_bar(mb, -0.25, -0.25 + frame_w, -0.60, 0.60, base_z, top_z, IRON)
    add_bar(mb, 0.25 - frame_w, 0.25, -0.60, 0.60, base_z, top_z, IRON)
    add_bar(mb, -0.205, 0.205, -0.60, -0.60 + frame_w, base_z, top_z, IRON)
    add_bar(mb, -0.205, 0.205, 0.60 - frame_w, 0.60, base_z, top_z, IRON)
    # 11 cross bars
    bar_top = 0.012
    for k in range(11):
        yc = -0.50 + k * 0.10
        mb.add_poly([(-0.205, yc - 0.0175, bar_top), (0.205, yc - 0.0175, bar_top),
                     (0.205, yc + 0.0175, bar_top), (-0.205, yc + 0.0175, bar_top)], IRON, hint=(0, 0, 1))
        mb.add_poly([(-0.205, yc - 0.0175, 0.003), (0.205, yc - 0.0175, 0.003),
                     (0.205, yc - 0.0175, bar_top), (-0.205, yc - 0.0175, bar_top)], IRON, hint=(0, -1, 0))
        mb.add_poly([(0.205, yc + 0.0175, 0.003), (-0.205, yc + 0.0175, 0.003),
                     (-0.205, yc + 0.0175, bar_top), (0.205, yc + 0.0175, bar_top)], IRON, hint=(0, 1, 0))
    return [hull_box(-0.25, 0.25, -0.60, 0.60, -0.08, 0.0)]


def _pothole_params(kind):
    # Geometry and hazard-zone data share params.POTHOLE_SPECS.
    return params.POTHOLE_SPECS[kind]


def build_pothole(mb, kind, decal=False):
    P = _pothole_params(kind)
    n = 24
    cx, cy = P["center"]
    base = P["base"]
    is_decal = decal
    ph = P["shape_phase"]
    if is_decal:
        outer_z = 0.003
        shoulder_z = (0.0035, 0.0050)
        lip_min, lip_max = 0.0050, 0.0100
        floor_z = 0.0040
    else:
        outer_z = P["outer_z"]
        shoulder_z = (0.004, 0.010)
        lip_min, lip_max = P["lip_min"], P["lip_max"]
        floor_z = P["floor_z"]
    outer_pts, shoulder_pts, shoulder_zv = [], [], []
    lip_pts, lip_z, floor_ring = [], [], []
    for i in range(n):
        th = 2 * math.pi * i / n
        c, s = math.cos(th), math.sin(th)
        m = max(abs(c), abs(s))
        R_out = (1.15 + 0.05 * math.sin(5 * th + ph * 1.7)) / m
        ox, oy = max(-1.20, min(1.20, R_out * c)), max(-1.20, min(1.20, R_out * s))
        outer_pts.append((ox, oy))
        r = base
        for amp, freq, phh in P["harm"]:
            r += amp * math.sin(freq * th + phh)
        r = max(0.36, min(0.90, r))
        x, y = cx + r * c, cy + r * s
        if max(abs(x), abs(y)) > 1.02:
            sc = 1.02 / max(abs(x), abs(y))
            x, y = x * sc, y * sc
            r = math.hypot(x - cx, y - cy)
        lip_pts.append((x, y))
        # jagged broken lip height: low chunks, raised chunks
        lowf = 0.5 + 0.5 * math.sin(3 * th + ph + 0.6)
        jag = 0.5 + 0.5 * math.sin(9 * th + ph * 2.0)
        razh = 0.5 + 0.5 * math.sin(15 * th + ph * 3.1)
        lz = lip_min + (lip_max - lip_min) * (0.45 * lowf + 0.35 * jag + 0.20 * razh)
        lip_z.append(lz)
        # shoulder ring just outside the lip (where the asphalt slab breaks upward)
        rs = r * (1.13 + 0.035 * math.sin(4 * th + ph * 1.3))
        sx, sy = cx + rs * c, cy + rs * s
        if max(abs(sx), abs(sy)) > 1.12:
            sc = 1.12 / max(abs(sx), abs(sy))
            sx, sy = sx * sc, sy * sc
        shoulder_pts.append((sx, sy))
        rz = 0.5 + 0.5 * math.sin(6 * th + ph * 2.4)
        shoulder_zv.append(shoulder_z[0] + (shoulder_z[1] - shoulder_z[0]) * rz)
        rr = r * (0.62 + 0.03 * math.sin(4 * th + ph))
        floor_ring.append((cx + rr * c, cy + rr * s))

    light = WHITE
    apron_col = (0.96, 0.96, 0.96, 1.0)
    lip_top_col = (1.0, 1.0, 1.0, 1.0)
    floor_col = (0.07, 0.07, 0.07, 1.0)
    for i in range(n):
        j = (i + 1) % n
        fzi = floor_z + 0.0010 * (0.5 + 0.5 * math.sin(5 * 2 * math.pi * i / n + ph))
        fzj = floor_z + 0.0010 * (0.5 + 0.5 * math.sin(5 * 2 * math.pi * j / n + ph))
        thm = 2 * math.pi * (i + 0.5) / n
        # flat-ish outer apron
        mb.add_quad((outer_pts[i][0], outer_pts[i][1], outer_z), (outer_pts[j][0], outer_pts[j][1], outer_z),
                    (shoulder_pts[j][0], shoulder_pts[j][1], shoulder_zv[j]), (shoulder_pts[i][0], shoulder_pts[i][1], shoulder_zv[i]),
                    ASPHALT, hint=(0, 0, 1), colors=[light, light, apron_col, apron_col])
        # steep broken collar from shoulder up to lip top
        mb.add_quad((shoulder_pts[i][0], shoulder_pts[i][1], shoulder_zv[i]), (shoulder_pts[j][0], shoulder_pts[j][1], shoulder_zv[j]),
                    (lip_pts[j][0], lip_pts[j][1], lip_z[j]), (lip_pts[i][0], lip_pts[i][1], lip_z[i]),
                    ASPHALT, hint=(-math.cos(thm) * 0.55, -math.sin(thm) * 0.55, 0.85),
                    colors=[apron_col, apron_col, lip_top_col, lip_top_col])
        # crater wall: lip top down to floor ring, shaded dark
        mb.add_quad((lip_pts[i][0], lip_pts[i][1], lip_z[i]), (lip_pts[j][0], lip_pts[j][1], lip_z[j]),
                    (floor_ring[j][0], floor_ring[j][1], fzj), (floor_ring[i][0], floor_ring[i][1], fzi),
                    ASPHALT, hint=(-math.cos(thm) * 0.5, -math.sin(thm) * 0.5, 0.8),
                    colors=[lip_top_col, lip_top_col, floor_col, floor_col])
        # dark crater floor
        mb.add_tri((floor_ring[i][0], floor_ring[i][1], fzi), (floor_ring[j][0], floor_ring[j][1], fzj),
                   (cx, cy, floor_z + 0.0004), ASPHALT, hint=(0, 0, 1), colors=[floor_col, floor_col, floor_col])
    return [hull_box(-1.20, 1.20, -1.20, 1.20, -0.10, 0.0)]


# ---------------------------------------------------------------------------
# Optional T-intersection (same corner/ramp language, 3 arms: N, E, W)
# ---------------------------------------------------------------------------
def build_tintersection(mb):
    """T-intersection: N arm meets the E-W road; continuous south sidewalk below the E-W road."""
    # Asphalt: E-W strip + N arm
    add_rect(mb, -12, 12, -6, 6, 0.0, ASPHALT)
    add_rect(mb, -6, 6, 6, 12, 0.0, ASPHALT)
    # Three crosswalks (N, E, W approaches) + two stop bars on incoming arms (N and E).
    from params import _zebra_rect_ns, _zebra_rect_ew
    rects = []
    rects += _zebra_rect_ns(6.6, 10.6)          # across the N arm
    rects += _zebra_rect_ew(6.6, 10.6)          # across the E arm
    rects += _zebra_rect_ew(-10.6, -6.6)        # across the W arm
    rects.append((-3.0, 3.4, 11.05, 11.45))     # N stop bar
    rects.append((11.05, 11.45, -3.4, 3.0))     # E stop bar (westbound incoming)
    for (x0, x1, y0, y1) in rects:
        add_rect(mb, x0, x1, y0, y1, params.PAINT_Z, WHITE_PAINT)
    # North-west and north-east corner quadrants + approach strips (k=1 NW, k=0 NE)
    hulls = [hull_box(-12.0, 12.0, -6.0, 6.0, -0.20, 0.0), hull_box(-6.0, 6.0, 6.0, 12.0, -0.20, 0.0)]
    local_hulls = corner_local_hulls()
    for k in (0, 1):
        add_corner_visual(mb, _ne_quadrant_xform(k), CONCRETE)
        add_approach_strip_visual(mb, k, CONCRETE)
        add_approach_strip_hulls(hulls, k)
        for h in local_hulls:
            hulls.append(hull_xform(h, _ne_quadrant_xform(k)))
    # Continuous south sidewalk band: x in [-12, 12], y in [-10, -6], curb along y = -6 facing north (road side)
    x0, x1 = -12.0, 12.0
    y_face, y_top_in = -6.0, -6.0 + params.CURB_TOP_W   # -5.85
    y_bev = -6.0 + params.CURB_BEVEL
    z_back = params.SIDEWALK_Z0 + params.SIDEWALK_SLOPE * (params.SIDEWALK_WIDTH - params.CURB_TOP_W)
    # curb face faces +Y (toward road)
    mb.add_poly([(x0, y_face, 0.0), (x1, y_face, 0.0), (x1, y_face, 0.12), (x0, y_face, 0.12)], CONCRETE, hint=(0, 1, 0))
    mb.add_poly([(x0, y_face, 0.12), (x1, y_face, 0.12), (x1, y_bev, 0.15), (x0, y_bev, 0.15)], CONCRETE, hint=(0, 0.7, 0.7))
    mb.add_poly([(x0, y_bev, 0.15), (x1, y_bev, 0.15), (x1, y_top_in, 0.15), (x0, y_top_in, 0.15)], CONCRETE, hint=(0, 0, 1))
    # sidewalk slab slopes down to the south building line at y=-10
    mb.add_poly([(x0, y_top_in, params.SIDEWALK_Z0), (x0, -10.0, z_back), (x1, -10.0, z_back), (x1, y_top_in, params.SIDEWALK_Z0)],
                CONCRETE, hint=(0, 0, 1))
    # split south band into 3 collision boxes for the 3 sidewalk sections
    for bx0, bx1 in ((-12.0, -4.0), (-4.0, 4.0), (4.0, 12.0)):
        hulls.append(hull_box(bx0, bx1, -10.0, -6.0, -0.05, params.CURB_H))
    return hulls


# ---------------------------------------------------------------------------
# Tile registry
# ---------------------------------------------------------------------------
def _tile_entry(name, builder, *args):
    mb = MeshBuilder(name)
    hulls = builder(mb, *args)
    return mb, hulls


TILE_BUILDERS = {
    "SM_Road_Straight_12x24_A": lambda name: _tile_entry(name, build_straight_a),
    "SM_Road_Straight_12x24_B": lambda name: _tile_entry(name, build_straight_b),
    "SM_Road_Crosswalk_12x24": lambda name: _tile_entry(name, build_crosswalk_tile),
    "SM_Road_Intersection_24x24": lambda name: _tile_entry(name, build_intersection),
    "SM_Road_TIntersection_24x24": lambda name: _tile_entry(name, build_tintersection),
    "SM_Sidewalk_Straight_4x24": lambda name: _tile_entry(name, build_sidewalk_straight),
    "SM_Sidewalk_Corner_4x4": lambda name: _tile_entry(name, build_sidewalk_corner),
    "SM_Manhole_Cover_A": lambda name: _tile_entry(name, build_manhole_a),
    "SM_Manhole_Cover_B": lambda name: _tile_entry(name, build_manhole_b),
    "SM_StormDrain_A": lambda name: _tile_entry(name, build_storm_drain),
    "SM_Pothole_A": lambda name: _tile_entry(name, build_pothole, "A", False),
    "SM_Pothole_B": lambda name: _tile_entry(name, build_pothole, "B", False),
    "SM_Pothole_C": lambda name: _tile_entry(name, build_pothole, "C", False),
    "SM_Pothole_A_Decal": lambda name: _tile_entry(name, build_pothole, "A", True),
    "SM_Pothole_B_Decal": lambda name: _tile_entry(name, build_pothole, "B", True),
    "SM_Pothole_C_Decal": lambda name: _tile_entry(name, build_pothole, "C", True),
}


# ---------------------------------------------------------------------------
# Splines (editable Bezier curves, kept in SPLINES collection; not exported)
# ---------------------------------------------------------------------------
def make_curve(collection, name, pts):
    cu = bpy.data.curves.new(name, 'CURVE')
    cu.dimensions = '3D'
    cu.resolution_u = 12
    sp = cu.splines.new('BEZIER')
    sp.bezier_points.add(len(pts) - 1)
    for bp, (x, y) in zip(sp.bezier_points, pts):
        bp.co = (float(x), float(y), 0.0)
        bp.handle_left_type = 'AUTO'
        bp.handle_right_type = 'AUTO'
    ob = bpy.data.objects.new(name, cu)
    collection.objects.link(ob)
    return ob


def build_splines(with_t=False):
    coll = bpy.data.collections.new("SPLINES")
    bpy.context.scene.collection.children.link(coll)
    for tile in ("SM_Road_Straight_12x24_A", "SM_Road_Straight_12x24_B", "SM_Road_Crosswalk_12x24"):
        for lane_id in params.LANE_IDS:
            make_curve(coll, f"SPL_{tile}_{lane_id}", params.STRAIGHT_SPLINES[lane_id])
    ti = "SM_Road_Intersection_24x24"
    for lane_id, maneuvers in params.TURN_ARCS.items():
        for man, data in maneuvers.items():
            make_curve(coll, f"SPL_{ti}_{lane_id}_{man}", data["polyline"])
    if with_t and "TURN_ARCS_T" in params.__dict__:
        for lane_id, maneuvers in params.TURN_ARCS_T.items():
            for man, data in maneuvers.items():
                make_curve(coll, f"SPL_SM_Road_TIntersection_24x24_{lane_id}_{man}", data["polyline"])
    return coll


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------
def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = 'METRIC'
    scene.unit_settings.scale_length = 1.0
    scene.render.fps = 30


def export_tile(name, coll, out_path):
    for o in bpy.context.selected_objects:
        o.select_set(False)
    visual = None
    for o in coll.objects:
        o.hide_set(False)
        o.select_set(True)
        if o.name == name:
            visual = o
    bpy.context.view_layer.objects.active = visual or coll.objects[0]
    kwargs = dict(
        filepath=out_path, export_format='GLB', use_selection=True, export_apply=True,
        export_yup=True, export_texcoords=True, export_normals=True, export_tangents=False,
        export_materials='EXPORT', export_image_format='AUTO', export_jpeg_quality=86,
        export_image_quality=86, export_vertex_color='ACTIVE', export_all_vertex_colors=False,
        export_cameras=False, export_lights=False, export_animations=False, export_extras=False,
        export_skins=False, export_morph=False, use_visible=False, use_renderable=False,
        use_mesh_edges=False, use_mesh_vertices=False, check_existing=False,
    )
    bpy.ops.export_scene.gltf(**kwargs)
    for o in coll.objects:
        o.select_set(False)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    with_t = "--with-t" in argv
    os.makedirs(EXPORT_DIR, exist_ok=True)
    os.makedirs(os.path.join(EXPORT_DIR, "splines"), exist_ok=True)
    reset_scene()
    mats = roadlib.make_materials()
    tiles = list(params.MANDATORY_TILES)
    if with_t:
        tiles += [t for t in params.OPTIONAL_TILES if t == "SM_Road_TIntersection_24x24"]
    else:
        stale_t = os.path.join(EXPORT_DIR, "SM_Road_TIntersection_24x24.glb")
        if os.path.exists(stale_t):
            os.remove(stale_t)

    summary = []
    for name in tiles:
        spec = params.TILE_SPECS[name]
        mb, hulls = TILE_BUILDERS[name](name)
        # sanity: only allowed materials and within declared slot budget
        used_mats = [m for m in spec["mats"] if m in set(mb.face_mats)]
        extra = set(mb.face_mats) - set(spec["mats"])
        if extra:
            raise RuntimeError(f"{name}: undeclared materials {extra}")
        if len(used_mats) > params.MAX_MATERIAL_SLOTS:
            raise RuntimeError(f"{name}: too many material slots")
        coll = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(coll)
        obj = roadlib.build_mesh_object(name, mb, coll, mats, used_mats)
        for i, h in enumerate(hulls, start=1):
            cname = f"UCX_{name}_{i:02d}"
            roadlib.build_collision_object(cname, h, coll)
        summary.append((name, mb.tri_count(), len(hulls), sum(h.tri_count() for h in hulls), len(used_mats)))

    build_splines(with_t=with_t)
    # tidy: make a TILE_INFO text block? Not needed. Save blend.
    blend_path = os.path.join(KIT, "road_kit.blend")
    for o in bpy.context.selected_objects:
        o.select_set(False)
    bpy.ops.wm.save_as_mainfile(filepath=blend_path, compress=True)

    # export GLBs
    for name in tiles:
        coll = bpy.data.collections[name]
        out_path = os.path.join(EXPORT_DIR, f"{name}.glb")
        export_tile(name, coll, out_path)
        sz = os.path.getsize(out_path)
        print(f"EXPORTED {name}: {sz} bytes")

    print("\nBUILD SUMMARY")
    for name, tris, nh, ctris, nm in summary:
        print(f"  {name}: visual_tris={tris} hulls={nh} collision_tris={ctris} mats={nm}")
    print(f"blend: {blend_path} ({os.path.getsize(blend_path)} bytes)")


if __name__ == "__main__":
    main()
