"""Build the citykit GLBs + citykit.blend.

Run: Blender -b --factory-startup -P scripts/build_citykit.py [-- name ...]
Outputs: ../../exports/citykit/{sidewalk,ramps,buildings}/<name>.glb + ../citykit.blend
"""
import bpy, os, sys, math, json, time

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
if KIT not in sys.path:
    sys.path.insert(0, KIT)
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import params
import kitlib
from kitlib import MeshBuilder, CollisionSet

EXPORTS = os.path.abspath(os.path.join(KIT, "..", "..", "exports", "citykit"))

CURB = "MAT_Curb"
CONC = "MAT_Concrete_Sidewalk"
STEEL = "MAT_Kit_SteelDeck"
PLY = "MAT_Kit_Plywood"
HAZ = "MAT_Kit_Hazard"
DARK = "MAT_Kit_DarkSteel"
YEL = "MAT_Kit_YellowSteel"
ORANGE = "MAT_Kit_OrangePaint"
WHITEP = "MAT_Kit_WhitePaint"
BRICKW = "MAT_Bldg_BrickWall"
ROOF = "MAT_Bldg_Roof"
CORNICE = "MAT_Bldg_Cornice"
B_TILE = 4.0  # metres per brick wall texture repeat


def hull_box(x0, x1, y0, y1, z0, z1):
    c = CollisionSet("h"); c.add_box(x0, x1, y0, y1, z0, z1); return c


# ---------------------------------------------------------------------------
# Sidewalk patches
# ---------------------------------------------------------------------------
def build_apron():
    a = params.APRON
    x0, x1, y0, y1 = a["x0"], a["x1"], a["y0"], a["y1"]
    zc, sl = a["z_curb"], a["slope"]
    zt = lambda y: zc + sl * (y - y0)
    mb = MeshBuilder("apron")
    # top (1% slope toward the building line)
    mb.add_poly([(x0, y0, zt(y0)), (x1, y0, zt(y0)), (x1, y1, zt(y1)), (x0, y1, zt(y1))], CONC, hint=(0, 0, 1))
    # curb face (road-facing, low edge) + back + sides + bottom
    mb.add_poly([(x0, y0, 0), (x1, y0, 0), (x1, y0, zt(y0)), (x0, y0, zt(y0))], CURB, hint=(0, -1, 0))
    mb.add_poly([(x0, y1, 0), (x1, y1, 0), (x1, y1, zt(y1)), (x0, y1, zt(y1))], CURB, hint=(0, 1, 0))
    mb.add_poly([(x0, y0, 0), (x0, y1, 0), (x0, y1, zt(y1)), (x0, y0, zt(y0))], CURB, hint=(-1, 0, 0))
    mb.add_poly([(x1, y0, 0), (x1, y1, 0), (x1, y1, zt(y1)), (x1, y0, zt(y0))], CURB, hint=(1, 0, 0))
    mb.add_poly([(x0, y0, 0), (x1, y0, 0), (x1, y1, 0), (x0, y1, 0)], CURB, hint=(0, 0, -1))
    return mb, [hull_box(x0, x1, y0, y1, a["hull_z0"], a["hull_top"])], [CONC, CURB]


def build_patch():
    p = params.PATCH
    hw, hd = p["w"] / 2.0, p["d"] / 2.0
    zt, zb = p["z_top"], p["z_top"] - p["thick"]
    mb = MeshBuilder("patch")
    mb.add_poly([(-hw, -hd, zt), (hw, -hd, zt), (hw, hd, zt), (-hw, hd, zt)], CONC, hint=(0, 0, 1))
    mb.add_poly([(-hw, -hd, zb), (hw, -hd, zb), (hw, hd, zb), (-hw, hd, zb)], CURB, hint=(0, 0, -1))
    mb.add_poly([(-hw, -hd, zb), (hw, -hd, zb), (hw, -hd, zt), (-hw, -hd, zt)], CURB, hint=(0, -1, 0))
    mb.add_poly([(-hw, hd, zb), (hw, hd, zb), (hw, hd, zt), (-hw, hd, zt)], CURB, hint=(0, 1, 0))
    mb.add_poly([(-hw, -hd, zb), (-hw, hd, zb), (-hw, hd, zt), (-hw, -hd, zt)], CURB, hint=(-1, 0, 0))
    mb.add_poly([(hw, -hd, zb), (hw, hd, zb), (hw, hd, zt), (hw, -hd, zt)], CURB, hint=(1, 0, 0))
    return mb, [hull_box(-hw, hw, -hd, hd, zb - 0.02, zt)], [CONC, CURB]


def build_corner_fill():
    c = params.CORNER_FILL
    hw = c["size"] / 2.0
    zt, zb = c["z_top"], c["z_top"] - c["thick"]
    mb = MeshBuilder("cornerfill")
    mb.add_poly([(-hw, -hw, zt), (hw, -hw, zt), (hw, hw, zt), (-hw, hw, zt)], CONC, hint=(0, 0, 1))
    mb.add_poly([(-hw, -hw, zb), (hw, -hw, zb), (hw, hw, zb), (-hw, hw, zb)], CURB, hint=(0, 0, -1))
    mb.add_poly([(-hw, -hw, zb), (hw, -hw, zb), (hw, -hw, zt), (-hw, -hw, zt)], CURB, hint=(0, -1, 0))
    mb.add_poly([(-hw, hw, zb), (hw, hw, zb), (hw, hw, zt), (-hw, hw, zt)], CURB, hint=(0, 1, 0))
    mb.add_poly([(-hw, -hw, zb), (-hw, hw, zb), (-hw, hw, zt), (-hw, -hw, zt)], CURB, hint=(-1, 0, 0))
    mb.add_poly([(hw, -hw, zb), (hw, hw, zb), (hw, hw, zt), (hw, -hw, zt)], CURB, hint=(1, 0, 0))
    return mb, [hull_box(-hw, hw, -hw, hw, zb - 0.02, 0.15)], [CONC, CURB]


# ---------------------------------------------------------------------------
# Ramps / construction props
# ---------------------------------------------------------------------------
def _wedge_sides(mb, half, outer, L, H, deck_t, mat):
    """Outboard triangular side plates (yellow steel for ramp, plywood for kicker) + closing rim faces."""
    for sgn in (-1.0, 1.0):
        xi, xo = sgn * half, sgn * outer
        # outer / inner triangles
        mb.add_tri((xo, 0, 0), (xo, L, 0), (xo, L, H), mat, hint=(sgn, 0, 0))
        mb.add_tri((xi, 0, 0), (xi, L, 0), (xi, L, H), mat, hint=(-sgn, 0, 0))
        # top rim strip (flush with the deck plane)
        mb.add_poly([(xi, 0, 0), (xo, 0, 0), (xo, L, H), (xi, L, H)], mat, hint=(0, 0, 1))
        # high-end rim face
        mb.add_poly([(xi, L, 0), (xo, L, 0), (xo, L, H), (xi, L, H)], mat, hint=(0, 1, 0))
        # low-end (zero height at y=0) - add a tiny vertical strip down to z=-deck_t for a clean foot
        mb.add_poly([(xi, 0, -deck_t), (xo, 0, -deck_t), (xo, 0, 0), (xi, 0, 0)], mat, hint=(0, -1, 0))


def build_ramp_construction():
    r = params.RAMP
    half = r["w"] / 2.0; outer = r["outer_w"] / 2.0
    L, H, t, lip = r["length"], r["rise"], r["deck_t"], r["lip"]
    z = lambda y: H * y / L
    mb = MeshBuilder("ramp")
    # deck top: hazard low lip + steel tread
    mb.add_poly([(-half, 0, 0), (half, 0, 0), (half, lip, z(lip)), (-half, lip, z(lip))], HAZ, hint=(0, 0, 1))
    mb.add_poly([(-half, lip, z(lip)), (half, lip, z(lip)), (half, L, H), (-half, L, H)], STEEL, hint=(0, 0, 1))
    # underside + end faces
    mb.add_poly([(-half, 0, -t), (half, 0, -t), (half, L, H - t), (-half, L, H - t)], DARK, hint=(0, 0, -1))
    mb.add_poly([(-half, 0, -t), (half, 0, -t), (half, 0, 0), (-half, 0, 0)], DARK, hint=(0, -1, 0))
    mb.add_poly([(-half, L, H - t), (half, L, H - t), (half, L, H), (-half, L, H)], YEL, hint=(0, 1, 0))
    _wedge_sides(mb, half, outer, L, H, t, YEL)
    hull = CollisionSet("h"); hull.add_wedge_x(-outer, outer, 0.0, L, 0.0, H)
    return mb, [hull], [STEEL, HAZ, YEL, DARK]


def build_deck_construction():
    d = params.DECK
    hw, hd, h = d["w"] / 2.0, d["d"] / 2.0, d["h"]
    slab, b, leg, bh, rh, rz = d["slab"], d["border"], d["leg"], d["beam_h"], d["rail_h"], d["rail_z"]
    mb = MeshBuilder("deck")
    inner = hw - b
    # top: hazard end borders, steel side borders, plywood interior
    mb.add_poly([(-hw, -hd, h), (hw, -hd, h), (hw, -hd + b, h), (-hw, -hd + b, h)], HAZ, hint=(0, 0, 1))
    mb.add_poly([(-hw, hd - b, h), (hw, hd - b, h), (hw, hd, h), (-hw, hd, h)], HAZ, hint=(0, 0, 1))
    mb.add_poly([(-hw, -inner, h), (-inner, -inner, h), (-inner, inner, h), (-hw, inner, h)], STEEL, hint=(0, 0, 1))
    mb.add_poly([(inner, -inner, h), (hw, -inner, h), (hw, inner, h), (inner, inner, h)], STEEL, hint=(0, 0, 1))
    mb.add_poly([(-inner, -inner, h), (inner, -inner, h), (inner, inner, h), (-inner, inner, h)], PLY, hint=(0, 0, 1))
    # slab edge faces + underside
    mb.add_poly([(-hw, -hd, h - slab), (hw, -hd, h - slab), (hw, -hd, h), (-hw, -hd, h)], DARK, hint=(0, -1, 0))
    mb.add_poly([(-hw, hd, h - slab), (hw, hd, h - slab), (hw, hd, h), (-hw, hd, h)], DARK, hint=(0, 1, 0))
    mb.add_poly([(-hw, -hd, h - slab), (-hw, hd, h - slab), (-hw, hd, h), (-hw, -hd, h)], DARK, hint=(-1, 0, 0))
    mb.add_poly([(hw, -hd, h - slab), (hw, hd, h - slab), (hw, hd, h), (hw, -hd, h)], DARK, hint=(1, 0, 0))
    mb.add_poly([(-hw, -hd, h - slab), (hw, -hd, h - slab), (hw, hd, h - slab), (-hw, hd, h - slab)], DARK, hint=(0, 0, -1))
    # legs (4 corner posts)
    lc = hw - 0.16
    for sx in (-1, 1):
        for sy in (-1, 1):
            cx, cy = sx * lc, sy * lc
            mb.add_box(cx - leg / 2, cx + leg / 2, cy - leg / 2, cy + leg / 2, 0.0, h - slab, YEL)
    # rim beams under the deck edges
    zb0, zb1 = h - slab - bh, h - slab
    mb.add_box(-hw, hw, -hw + 0.02, -hw + 0.02 + 0.10, zb0, zb1, YEL)
    mb.add_box(-hw, hw, hw - 0.12, hw - 0.02, zb0, zb1, YEL)
    mb.add_box(-hw + 0.02, -hw + 0.12, -hw, hw, zb0, zb1, YEL)
    mb.add_box(hw - 0.12, hw - 0.02, -hw, hw, zb0, zb1, YEL)
    # lower rails
    lc2 = hw - 0.16
    mb.add_box(-hw + 0.02, hw - 0.02, -lc2 - 0.03, -lc2 + 0.03, rz, rz + rh, YEL)
    mb.add_box(-hw + 0.02, hw - 0.02, lc2 - 0.03, lc2 + 0.03, rz, rz + rh, YEL)
    mb.add_box(-lc2 - 0.03, -lc2 + 0.03, -hw + 0.02, hw - 0.02, rz, rz + rh, YEL)
    mb.add_box(lc2 - 0.03, lc2 + 0.03, -hw + 0.02, hw - 0.02, rz, rz + rh, YEL)
    return mb, [hull_box(-hw, hw, -hw, hw, -0.10, h)], [PLY, STEEL, HAZ, YEL, DARK]


def build_kicker():
    k = params.KICKER
    half = k["w"] / 2.0; outer = k["outer_w"] / 2.0
    L, H, t, lip, nose = k["length"], k["rise"], k["deck_t"], k["lip"], k["nose"]
    z = lambda y: H * y / L
    yn = L - nose
    mb = MeshBuilder("kicker")
    mb.add_poly([(-half, 0, 0), (half, 0, 0), (half, lip, z(lip)), (-half, lip, z(lip))], HAZ, hint=(0, 0, 1))
    mb.add_poly([(-half, lip, z(lip)), (half, lip, z(lip)), (half, yn, z(yn)), (-half, yn, z(yn))], PLY, hint=(0, 0, 1))
    mb.add_poly([(-half, yn, z(yn)), (half, yn, z(yn)), (half, L, H), (-half, L, H)], STEEL, hint=(0, 0, 1))
    mb.add_poly([(-half, 0, -t), (half, 0, -t), (half, L, H - t), (-half, L, H - t)], DARK, hint=(0, 0, -1))
    mb.add_poly([(-half, 0, -t), (half, 0, -t), (half, 0, 0), (-half, 0, 0)], DARK, hint=(0, -1, 0))
    mb.add_poly([(-half, L, H - t), (half, L, H - t), (half, L, H), (-half, L, H)], PLY, hint=(0, 1, 0))
    _wedge_sides(mb, half, outer, L, H, t, PLY)
    hull = CollisionSet("h"); hull.add_wedge_x(-outer, outer, 0.0, L, 0.0, H)
    return mb, [hull], [PLY, STEEL, HAZ, DARK]


def build_barricade():
    b = params.BARRICADE
    hw = b["w"] / 2.0
    ht, hb, bt = b["h_top"], b["h_bot"], b["board_t"]
    mb = MeshBuilder("barricade")
    # two hazard boards (top 0.22 m, bottom 0.14 m)
    mb.add_box(-hw, hw, -bt, 0.0, ht - 0.22, ht, HAZ)
    mb.add_box(-hw, hw, -bt, 0.0, hb - 0.14, hb, HAZ)
    # upright legs + feet
    for sx in (-1, 1):
        cx = sx * (hw - 0.12)
        mb.add_box(cx - 0.03, cx + 0.03, 0.0, 0.06, 0.0, ht, YEL)
        mb.add_box(cx - 0.04, cx + 0.04, -0.30, 0.30, 0.0, 0.05, DARK)
    return mb, [hull_box(-hw - 0.02, hw + 0.02, -0.32, 0.32, -0.05, ht + 0.02)], [HAZ, YEL, DARK]


def build_barrel():
    b = params.BARREL
    n = b["n"]
    rb, rbot, rtop, h, bh = b["r_base"], b["r_bot"], b["r_top"], b["h"], b["base_h"]
    mb = MeshBuilder("barrel")

    def ring_side(r0, z0, r1, z1, mat):
        for i in range(n):
            a0 = 2 * math.pi * i / n; a1 = 2 * math.pi * (i + 1) / n
            p00 = (r0 * math.cos(a0), r0 * math.sin(a0), z0); p01 = (r0 * math.cos(a1), r0 * math.sin(a1), z0)
            p11 = (r1 * math.cos(a1), r1 * math.sin(a1), z1); p10 = (r1 * math.cos(a0), r1 * math.sin(a0), z1)
            mid = ((math.cos(a0) + math.cos(a1)) * 0.5, (math.sin(a0) + math.sin(a1)) * 0.5, 0.1)
            mb.add_poly([p00, p01, p11, p10], mat, hint=mid)

    def ring_top(r0, r1, z, mat):
        for i in range(n):
            a0 = 2 * math.pi * i / n; a1 = 2 * math.pi * (i + 1) / n
            p00 = (r0 * math.cos(a0), r0 * math.sin(a0), z); p01 = (r0 * math.cos(a1), r0 * math.sin(a1), z)
            p11 = (r1 * math.cos(a1), r1 * math.sin(a1), z); p10 = (r1 * math.cos(a0), r1 * math.sin(a0), z)
            mb.add_poly([p00, p01, p11, p10], mat, hint=(0, 0, 1))

    # base drum + its annular shoulder
    ring_side(rb, 0.0, rb, bh, DARK)
    ring_top(rb, rbot, bh, DARK)
    # tapered body with two contrasting bands (slightly proud radius for a readable reflective stripe)
    ring_side(rbot, bh, 0.268, 0.28, ORANGE)
    ring_side(0.272, 0.28, 0.268, 0.42, WHITEP)
    ring_side(0.268, 0.42, 0.260, 0.58, ORANGE)
    ring_side(0.264, 0.58, 0.258, 0.72, WHITEP)
    ring_side(0.258, 0.72, rtop, h, ORANGE)
    # top disc
    for i in range(n):
        a0 = 2 * math.pi * i / n; a1 = 2 * math.pi * (i + 1) / n
        mb.add_tri((0, 0, h), (rtop * math.cos(a0), rtop * math.sin(a0), h), (rtop * math.cos(a1), rtop * math.sin(a1), h),
                   ORANGE, hint=(0, 0, 1))
    hull = CollisionSet("h"); hull.add_ngon_prism(0.0, 0.0, rb, n, -0.05, h + 0.01)
    return mb, [hull], [ORANGE, WHITEP, DARK]


def build_cone():
    """Low-poly road cone: 34 cm square rubber base, 62 cm tall, two reflective white bands, 12 sides (~90 tris)."""
    c = params.CONE
    n = c["n"]
    h, bh = c["h"], c["base_h"]
    B = c["base"]
    mb = MeshBuilder("cone")
    # dark rubber foot (full 4 cm) with an orange collar on top so it reads from chase height
    mb.add_box(-B / 2, B / 2, -B / 2, B / 2, 0.0, bh, DARK)

    def ring(r0, z0, r1, z1, mat):
        for i in range(n):
            a0 = 2 * math.pi * i / n; a1 = 2 * math.pi * (i + 1) / n
            p00 = (r0 * math.cos(a0), r0 * math.sin(a0), z0); p01 = (r0 * math.cos(a1), r0 * math.sin(a1), z0)
            p11 = (r1 * math.cos(a1), r1 * math.sin(a1), z1); p10 = (r1 * math.cos(a0), r1 * math.sin(a0), z1)
            mid = ((math.cos(a0) + math.cos(a1)) * 0.5, (math.sin(a0) + math.sin(a1)) * 0.5, 0.1)
            mb.add_poly([p00, p01, p11, p10], mat, hint=mid)

    r0 = c["r_base"]
    r1 = c["r_top"]
    def r_at(z):
        t = (z - bh) / max(h - bh, 1e-6)
        return r0 + (r1 - r0) * t

    # slightly proud bands (2 mm) avoid z-fighting and catch light down the length of the cone
    z_b1, z_b2 = 0.105, 0.235
    z_w1, z_w2 = 0.305, 0.425
    ring(r0, bh, r_at(bh) + 0.004, bh + 0.012, ORANGE)   # collar
    ring(r_at(bh + 0.012), bh + 0.012, r_at(z_b1), z_b1, ORANGE)
    ring(r_at(z_b1) + 0.002, z_b1, r_at(z_b2) + 0.002, z_b2, WHITEP)
    ring(r_at(z_b2), z_b2, r_at(z_w1), z_w1, ORANGE)
    ring(r_at(z_w1) + 0.002, z_w1, r_at(z_w2) + 0.002, z_w2, WHITEP)
    ring(r_at(z_w2), z_w2, r1, h, ORANGE)
    # top cap
    for i in range(n):
        a0 = 2 * math.pi * i / n; a1 = 2 * math.pi * (i + 1) / n
        mb.add_tri((0.0, 0.0, h), (r1 * math.cos(a0), r1 * math.sin(a0), h), (r1 * math.cos(a1), r1 * math.sin(a1), h),
                   ORANGE, hint=(0, 0, 1))
    hull = CollisionSet("h"); hull.add_box(-B / 2, B / 2, -B / 2, B / 2, 0.0, h)
    return mb, [hull], [ORANGE, WHITEP, DARK]


# ---------------------------------------------------------------------------
# Buildings
# ---------------------------------------------------------------------------
def build_building(name):
    s = params.BLDG[name]
    W, D, H = s["w"], s["d"], s["h"]
    facade, bays, flip_alt, vmax = s["facade"], s["bays"], s["flip_alt"], s["vmax"]
    x0, x1 = -W / 2.0, W / 2.0
    mb = MeshBuilder(name)
    bw = W / bays
    # front facade panels (photo atlas, 0..1 per bay)
    for i in range(bays):
        xa = x0 + i * bw; xb = xa + bw
        u0, u1 = (0.0, 1.0)
        if flip_alt and (i % 2 == 1):
            u0, u1 = 1.0, 0.0
        mb.add_poly([(xa, 0.0, 0.0), (xb, 0.0, 0.0), (xb, 0.0, H), (xa, 0.0, H)], facade, hint=(0, -1, 0),
                    uvs=[(u0, 0.0), (u1, 0.0), (u1, vmax), (u0, vmax)])
    # side walls + back wall (tiled brick)
    mb.add_poly([(x0, 0.0, 0.0), (x0, D, 0.0), (x0, D, H), (x0, 0.0, H)], BRICKW, hint=(-1, 0, 0),
                uvs=[(0.0, 0.0), (D / B_TILE, 0.0), (D / B_TILE, H / B_TILE), (0.0, H / B_TILE)])
    mb.add_poly([(x1, 0.0, 0.0), (x1, D, 0.0), (x1, D, H), (x1, 0.0, H)], BRICKW, hint=(1, 0, 0),
                uvs=[(0.0, 0.0), (D / B_TILE, 0.0), (D / B_TILE, H / B_TILE), (0.0, H / B_TILE)])
    mb.add_poly([(x0, D, 0.0), (x1, D, 0.0), (x1, D, H), (x0, D, H)], BRICKW, hint=(0, 1, 0),
                uvs=[(0.0, 0.0), (W / B_TILE, 0.0), (W / B_TILE, H / B_TILE), (0.0, H / B_TILE)])
    # roof + underside
    mb.add_poly([(x0, 0.0, H), (x1, 0.0, H), (x1, D, H), (x0, D, H)], ROOF, hint=(0, 0, 1),
                uvs=[(0, 0), (W / B_TILE, 0), (W / B_TILE, D / B_TILE), (0, D / B_TILE)])
    mb.add_poly([(x0, 0.0, 0.0), (x1, 0.0, 0.0), (x1, D, 0.0), (x0, D, 0.0)], ROOF, hint=(0, 0, -1))
    # protruding cornice / parapet cap
    mb.add_box(x0 - 0.16, x1 + 0.16, -0.34, 0.10, H - 0.32, H + 0.10, CORNICE)
    return mb, [hull_box(x0, x1, 0.0, D, -0.5, H)], [facade, BRICKW, ROOF, CORNICE]


def build_partywall():
    p = params.PARTYWALL
    hw, h, t = p["w"] / 2.0, p["h"], p["t"] / 2.0
    mb = MeshBuilder("partywall")
    uv = [(0.0, 0.0), ((2 * hw) / B_TILE, 0.0), ((2 * hw) / B_TILE, h / B_TILE), (0.0, h / B_TILE)]
    mb.add_poly([(-hw, -t, 0.0), (hw, -t, 0.0), (hw, -t, h), (-hw, -t, h)], BRICKW, hint=(0, -1, 0), uvs=uv)
    mb.add_poly([(-hw, t, 0.0), (hw, t, 0.0), (hw, t, h), (-hw, t, h)], BRICKW, hint=(0, 1, 0), uvs=uv)
    # thin edge faces
    mb.add_poly([(-hw, -t, 0.0), (-hw, t, 0.0), (-hw, t, h), (-hw, -t, h)], BRICKW, hint=(-1, 0, 0),
                uvs=[(0, 0), ((2 * t) / B_TILE, 0), ((2 * t) / B_TILE, h / B_TILE), (0, h / B_TILE)])
    mb.add_poly([(hw, -t, 0.0), (hw, t, 0.0), (hw, t, h), (hw, -t, h)], BRICKW, hint=(1, 0, 0),
                uvs=[(0, 0), ((2 * t) / B_TILE, 0), ((2 * t) / B_TILE, h / B_TILE), (0, h / B_TILE)])
    # stone coping cap
    mb.add_box(-hw - 0.05, hw + 0.05, -t - 0.07, t + 0.07, h, h + 0.14, CORNICE)
    return mb, [hull_box(-hw, hw, -t, t, -0.5, h)], [BRICKW, CORNICE]


BUILDERS = {
    "SM_Sidewalk_DeadEnd_Apron_24x1_5": build_apron,
    "SM_Sidewalk_Patch_4x2": build_patch,
    "SM_Sidewalk_CornerFill_2x2": build_corner_fill,
    "SM_Kit_Ramp_Construction_3m6": build_ramp_construction,
    "SM_Kit_Deck_Construction_4x4": build_deck_construction,
    "SM_Kit_Ramp_Kicker_2m4": build_kicker,
    "SM_Kit_Barricade_A": build_barricade,
    "SM_Kit_Barrel_Construction": build_barrel,
    "SM_Kit_Cone_Construction": build_cone,
    "SM_Bldg_PartyWall_8m": build_partywall,
    **{k: (lambda n=k: build_building(n)) for k in params.BLDG},
}


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    sc.unit_settings.system = 'METRIC'
    sc.unit_settings.scale_length = 1.0


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    names = argv or list(params.ASSETS)
    reset_scene()
    mats = kitlib.make_materials()
    stats = {}
    for name in names:
        cat = params.ASSETS[name]
        mb, hulls, mat_order = BUILDERS[name]()
        extra = set(mb.face_mats) - set(mat_order)
        if extra:
            raise RuntimeError("%s: undeclared materials %s" % (name, extra))
        used = [m for m in mat_order if m in set(mb.face_mats)]
        coll = bpy.data.collections.new(name)
        bpy.context.scene.collection.children.link(coll)
        obj = kitlib.build_mesh_object(name, mb, coll, mats, used)
        for i, h in enumerate(hulls, start=1):
            kitlib.build_collision_object("UCX_%s_%02d" % (name, i), h, coll)
        out_dir = os.path.join(EXPORTS, params.EXPORT_SUBDIR[cat])
        os.makedirs(out_dir, exist_ok=True)
        out_path = os.path.join(out_dir, name + ".glb")
        kitlib.export_glb(name, coll, out_path)
        xs = [v[0] for v in mb.verts]; ys = [v[1] for v in mb.verts]; zs = [v[2] for v in mb.verts]
        stats[name] = dict(category=cat, tris=mb.tri_count(), mats=used, hulls=len(hulls),
                           size=[round(max(xs) - min(xs), 3), round(max(ys) - min(ys), 3), round(max(zs) - min(zs), 3)],
                           zmin=round(min(zs), 3), zmax=round(max(zs), 3), bytes=os.path.getsize(out_path))
        print("BUILT %-34s tris=%-4d mats=%d hulls=%-2d bytes=%d" % (name, mb.tri_count(), len(used), len(hulls), os.path.getsize(out_path)))
    json.dump(stats, open(os.path.join(HERE, "build_stats.json"), "w"), indent=1)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(KIT, "citykit.blend"))
    print("CITYKIT_DONE", len(stats))


main()
