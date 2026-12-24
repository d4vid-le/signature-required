"""Procedural foliage atlas + tree / bush / groundcover builders.

Standalone (Blender's bundled python) use: writes the indexed 2K cutout atlas.
Inside Blender: build_foliage_assets() creates all SM_Park_Tree_*, SM_Park_Bush_*,
groundcover and returns asset records in the same form as pk_common.AssetBuilder.
"""
import math
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import pk_png  # noqa: E402

CELL = 512
ATLAS = 2048

# Autumn palettes in display sRGB bytes
PALETTES = {
    "oak_gold":     [(117, 74, 20), (190, 132, 30), (228, 178, 52), (245, 208, 96), (154, 98, 28)],
    "oak_amber":    [(112, 55, 18), (180, 91, 26), (219, 133, 42), (241, 166, 69), (150, 72, 26)],
    "oak_lod1":     [(103, 66, 20), (178, 122, 30), (220, 168, 50), (239, 198, 86), (144, 91, 28)],
    "elm_olive":    [(65, 82, 32), (110, 124, 44), (153, 149, 58), (194, 183, 86), (88, 100, 38)],
    "elm_yellow":   [(102, 88, 24), (170, 142, 36), (216, 187, 65), (241, 219, 114), (136, 112, 34)],
    "elm_lod1":     [(74, 86, 30), (128, 131, 44), (177, 160, 59), (220, 199, 98), (105, 108, 42)],
    "orn_red":      [(92, 27, 22), (152, 42, 30), (198, 63, 39), (232, 92, 52), (122, 50, 34)],
    "orn_orange":   [(105, 48, 18), (180, 82, 24), (219, 110, 32), (243, 148, 48), (149, 66, 26)],
    "orn_lod1":     [(97, 33, 21), (165, 50, 30), (211, 80, 34), (238, 123, 50), (137, 55, 30)],
    "conifer_dark": [(24, 43, 30), (38, 66, 41), (52, 86, 50), (82, 110, 63), (31, 55, 38)],
    "conifer_lit":  [(39, 61, 31), (61, 88, 43), (86, 112, 54), (122, 135, 68), (51, 76, 41)],
    "conifer_lod1": [(27, 47, 32), (43, 72, 44), (59, 92, 52), (92, 117, 64), (35, 60, 40)],
    "dead":         [(65, 49, 36), (90, 69, 49), (117, 90, 64), (149, 116, 83), (79, 59, 43)],
    "bush_green":   [(48, 72, 33), (84, 105, 42), (123, 130, 49), (165, 151, 67), (68, 88, 36)],
    "bush_gold":    [(91, 72, 25), (145, 112, 30), (190, 146, 42), (223, 178, 68), (122, 92, 29)],
    "bush_rust":    [(83, 39, 23), (134, 63, 30), (176, 86, 36), (211, 119, 48), (108, 52, 27)],
    "bush_olive":   [(54, 68, 35), (92, 102, 44), (133, 127, 56), (171, 154, 80), (73, 84, 38)],
    "grass_a":      [(65, 83, 35), (100, 117, 44), (139, 144, 57), (181, 165, 76), (83, 99, 40)],
    "grass_b":      [(102, 90, 44), (145, 124, 55), (184, 155, 76), (215, 188, 107), (125, 104, 49)],
    "reed":         [(66, 78, 36), (101, 108, 45), (140, 133, 59), (95, 66, 39), (168, 154, 85)],
    "fern":         [(48, 70, 31), (75, 99, 38), (111, 127, 48), (151, 150, 66), (62, 85, 35)],
}


def _col(c, rng, jitter=10):
    return tuple(int(np.clip(v + rng.integers(-jitter, jitter + 1), 0, 255)) for v in c)


def _ellipse(rgb, mask, cx, cy, rx, ry, ang, color, pointed=False, box=None):
    h, w = mask.shape[:2]
    if box is None:
        x0 = max(int(cx - max(rx, ry) - 2), 0); x1 = min(int(cx + max(rx, ry) + 3), w)
        y0 = max(int(cy - max(rx, ry) - 2), 0); y1 = min(int(cy + max(rx, ry) + 3), h)
    else:
        x0, y0, x1, y1 = box
    if x1 <= x0 or y1 <= y0:
        return
    yy, xx = np.mgrid[y0:y1, x0:x1]
    dx = xx - cx; dy = yy - cy
    ca, sa = math.cos(ang), math.sin(ang)
    lx = dx * ca + dy * sa
    ly = -dx * sa + dy * ca
    if pointed:
        m = (np.abs(lx) / max(rx, 0.5)) + (ly / max(ry, 0.5)) ** 2 <= 1.0
    else:
        m = (lx / max(rx, 0.5)) ** 2 + (ly / max(ry, 0.5)) ** 2 <= 1.0
    if not m.any():
        return
    sub = rgb[y0:y1, x0:x1]
    sub[m] = color
    mask[y0:y1, x0:x1][m] = True


def _line(rgb, mask, x0, y0, x1, y1, width, color, box=None):
    h, w = mask.shape[:2]
    if box is None:
        bx0 = max(int(min(x0, x1) - width - 2), 0); bx1 = min(int(max(x0, x1) + width + 3), w)
        by0 = max(int(min(y0, y1) - width - 2), 0); by1 = min(int(max(y0, y1) + width + 3), h)
    else:
        bx0, by0, bx1, by1 = box
    if bx1 <= bx0 or by1 <= by0:
        return
    yy, xx = np.mgrid[by0:by1, bx0:bx1]
    vx, vy = x1 - x0, y1 - y0
    ll = vx * vx + vy * vy
    if ll < 1e-6:
        return
    t = np.clip(((xx - x0) * vx + (yy - y0) * vy) / ll, 0, 1)
    dx = xx - (x0 + t * vx); dy = yy - (y0 + t * vy)
    m = dx * dx + dy * dy <= (width * 0.5) ** 2
    if not m.any():
        return
    rgb[by0:by1, bx0:bx1][m] = color
    mask[by0:by1, bx0:bx1][m] = True


def _leaf(rgb, mask, cx, cy, length, width, ang, color, rng, box):
    # two-tone pointed leaf: main leaf + central vein hint
    _ellipse(rgb, mask, cx, cy, length * 0.5, width * 0.5, ang, color, pointed=True, box=box)
    vein = tuple(max(0, c - 24) for c in color)
    ca, sa = math.cos(ang), math.sin(ang)
    _line(rgb, mask, cx - ca * length * 0.3, cy - sa * length * 0.3,
          cx + ca * length * 0.28, cy + sa * length * 0.28, max(1.0, width * 0.08), vein, box=box)


def _branch(rgb, mask, x0, y0, x1, y1, w0, w1, color, rng, box, curve=0.15):
    # slightly curved 3 segment branch
    mx = (x0 + x1) * 0.5 + (y1 - y0) * curve + rng.uniform(-8, 8)
    my = (y0 + y1) * 0.5 - (x1 - x0) * curve + rng.uniform(-8, 8)
    pts = [(x0, y0), (mx, my), (x1, y1)]
    for i in range(2):
        t0, t1 = i / 2, (i + 1) / 2
        w = w0 * (1 - t0) + w1 * t0
        _line(rgb, mask, *pts[i], *pts[i + 1], max(1.5, w), color, box=box)


def _draw_bough(rgb, mask, ox, oy, size, seed, pal_key, conifer=False, count=260, leaf_scale=1.0, lod=False, dead=False, narrow=False):
    rng = np.random.default_rng(seed)
    pal = PALETTES[pal_key]
    box = (ox, oy, ox + size, oy + size)
    cx, cy = ox + size * 0.5, oy + size * 0.47
    # branch skeleton radiating from a bottom-centre knot
    bx, by = ox + size * (0.5 + rng.uniform(-0.04, 0.04)), oy + size * 0.94
    nbr = 7 if not lod else 9
    tips = []
    for i in range(nbr):
        a = -math.pi * (0.12 + 0.76 * (i + rng.uniform(0.15, 0.85)) / nbr)
        # angle around upward fan
        ang = (-math.pi / 2) + (i - (nbr - 1) / 2) * (1.55 / max(1, nbr - 1)) + rng.uniform(-0.12, 0.12)
        r = size * (0.34 if not narrow else 0.25) * rng.uniform(0.75, 1.05)
        tx = cx + math.cos(ang) * r
        ty = cy + math.sin(ang) * r * (0.85 if not narrow else 1.25)
        tips.append((tx, ty))
        _branch(rgb, mask, bx, by, tx, ty, size * 0.018, size * 0.005, _col(pal[0], rng, 8), rng, box, curve=rng.uniform(-0.2, 0.2))
        # secondary twigs
        for _ in range(3):
            f = rng.uniform(0.35, 0.85)
            sx, sy = bx + (tx - bx) * f, by + (ty - by) * f
            ta = ang + rng.uniform(-0.7, 0.7)
            tr = r * rng.uniform(0.22, 0.42)
            _line(rgb, mask, sx, sy, sx + math.cos(ta) * tr, sy + math.sin(ta) * tr, size * 0.005, _col(pal[1], rng, 8), box=box)
    if dead:
        # extra fine twigs, no leaves
        for _ in range(46):
            tx, ty = tips[rng.integers(len(tips))]
            f = rng.uniform(0.25, 1.0)
            sx, sy = bx + (tx - bx) * f, by + (ty - by) * f
            a = math.atan2(ty - by, tx - bx) + rng.uniform(-0.9, 0.9)
            l = size * rng.uniform(0.06, 0.16)
            _line(rgb, mask, sx, sy, sx + math.cos(a) * l * 0.5, sy + math.sin(a) * l * 0.5, size * 0.004, _col(pal[2], rng, 10), box=box)
            _line(rgb, mask, sx + math.cos(a) * l * 0.5, sy + math.sin(a) * l * 0.5, sx + math.cos(a) * l, sy + math.sin(a) * l, max(1.2, size * 0.0025), _col(pal[3], rng, 10), box=box)
        return

    # conifer: needle sprays along branches
    if conifer:
        for i, (tx, ty) in enumerate(tips):
            _line(rgb, mask, bx, by, tx, ty, size * 0.012, _col(pal[0], rng, 6), box=box)
            for j in range(44):
                f = rng.uniform(0.05, 1.0)
                px = bx + (tx - bx) * f; py = by + (ty - by) * f
                base_a = math.atan2(ty - by, tx - bx)
                side = 1 if j % 2 else -1
                a = base_a + side * rng.uniform(0.45, 1.1)
                ln = size * rng.uniform(0.045, 0.085) * (1.15 - 0.5 * f)
                ci = rng.choice([1, 2, 2, 3, 4, 0])
                _line(rgb, mask, px, py, px + math.cos(a) * ln, py + math.sin(a) * ln * 0.8,
                      max(2.0, size * 0.011), _col(pal[ci], rng, 9), box=box)
                # small needles along spray
                for k in range(2):
                    px2 = px + math.cos(a) * ln * (0.45 + 0.3 * k)
                    py2 = py + math.sin(a) * ln * 0.8 * (0.45 + 0.3 * k)
                    _line(rgb, mask, px2, py2, px2 + math.cos(a + side * 0.7) * ln * 0.35, py2 + math.sin(a + side * 0.7) * ln * 0.35,
                          max(1.8, size * 0.008), _col(pal[ci], rng, 8), box=box)
        return

    # leaves: back/shadow then mid then highlight
    leaves = []
    for _ in range(count):
        # sample in 3-4 overlapping lobes around trunk top
        lobe = rng.integers(0, 3)
        if narrow:
            ang = rng.uniform(-math.pi, math.pi)
            rr = math.sqrt(rng.random())
            px = cx + math.cos(ang) * rr * size * 0.24
            py = cy + rng.uniform(-0.02, 0.12) * size + math.sin(ang) * rr * size * 0.33
        else:
            lx = [0.0, -0.17, 0.17][lobe] * size
            ly = [-0.04, 0.06, 0.05][lobe] * size
            ang = rng.uniform(-math.pi, math.pi)
            rr = math.sqrt(rng.random()) * 0.28 * size
            px = cx + lx + math.cos(ang) * rr * 1.15
            py = cy + ly + math.sin(ang) * rr * 0.9
        px = float(np.clip(px, ox + size * 0.06, ox + size * 0.94))
        py = float(np.clip(py, oy + size * 0.06, oy + size * 0.92))
        leaves.append((px, py))
    # draw depth passes: back leaves big and dark; middle main; front highlights
    for idx, (px, py) in enumerate(leaves):
        f = idx / max(1, len(leaves) - 1)
        if f < 0.28:
            ci = 0 if rng.random() < 0.75 else 4
            ll = size * 0.095 * leaf_scale
            ww = ll * 0.52
        elif f < 0.82:
            ci = 1 if rng.random() < 0.5 else (2 if rng.random() < 0.75 else 4)
            ll = size * 0.085 * leaf_scale
            ww = ll * 0.50
        else:
            ci = 2 if rng.random() < 0.45 else 3
            ll = size * 0.075 * leaf_scale
            ww = ll * 0.48
        a = rng.uniform(-math.pi, math.pi)
        _leaf(rgb, mask, px, py, ll, ww, a, _col(pal[ci], rng, 7), rng, box)


def _draw_lod1(rgb, mask, ox, oy, size, seed, pal_key, kind="oak"):
    rng = np.random.default_rng(seed)
    pal = PALETTES[pal_key]
    box = (ox, oy, ox + size, oy + size)
    cx = ox + size * 0.5
    base_y = oy + size * 0.97
    # trunk silhouette
    top_y = oy + size * (0.56 if kind != "conifer" else 0.32)
    _line(rgb, mask, cx, base_y, cx + rng.uniform(-8, 8), top_y, size * 0.055, _col(pal[0], rng, 8), box=box)
    _line(rgb, mask, cx - size * 0.02, base_y, cx - size * 0.025, top_y, size * 0.022, _col(pal[2], rng, 6), box=box)
    if kind == "dead":
        # recursive bare branches
        def branch(x, y, ang, length, width, depth):
            if depth <= 0 or length < size * 0.03:
                return
            x1 = x + math.cos(ang) * length * rng.uniform(0.85, 1.05)
            y1 = y + math.sin(ang) * length * rng.uniform(0.85, 1.05)
            x1 = float(np.clip(x1, ox + 10, ox + size - 10)); y1 = float(np.clip(y1, oy + 10, oy + size - 10))
            _line(rgb, mask, x, y, x1, y1, width, _col(pal[rng.integers(0, 4)], rng, 8), box=box)
            for _ in range(2):
                branch(x1, y1, ang + rng.uniform(-0.75, 0.75), length * rng.uniform(0.58, 0.75), max(1.5, width * 0.62), depth - 1)
        branch(cx, base_y, -math.pi / 2, size * 0.30, size * 0.055, 5)
        branch(cx, base_y + size * 0.15, -math.pi / 2 - 0.6, size * 0.22, size * 0.032, 4)
        branch(cx, base_y + size * 0.15, -math.pi / 2 + 0.65, size * 0.22, size * 0.032, 4)
        return
    if kind == "conifer":
        # tiered conifer silhouette: needle fans
        tiers = 5
        for ti in range(tiers):
            ty = oy + size * (0.14 + ti * 0.145)
            halfw = size * (0.10 + ti * 0.075)
            n = 55
            for _ in range(n):
                side = 1 if rng.random() < 0.5 else -1
                f = rng.uniform(0.15, 1.0)
                px = cx + side * f * halfw
                py = ty + f * halfw * 0.43 + rng.uniform(-size * 0.035, size * 0.035)
                a = math.pi * 0.5 - side * rng.uniform(0.25, 0.95) + math.pi  # downward/outward needles
                a = (math.pi * 0.5) + side * rng.uniform(-0.95, 0.15)
                ln = size * rng.uniform(0.035, 0.08)
                ci = [0, 1, 2, 2, 3, 4][rng.integers(0, 6)]
                _line(rgb, mask, px, py, px + math.cos(a) * ln * 0.45, py + math.sin(a) * ln * 0.45 + ln * 0.35,
                      size * 0.014, _col(pal[ci], rng, 7), box=box)
                _line(rgb, mask, px, py, px + math.cos(a) * ln * 0.35, py + math.sin(a) * ln * 0.25 + ln * 0.45,
                      size * 0.012, _col(pal[ci], rng, 7), box=box)
            _line(rgb, mask, cx, ty, cx + halfw, ty + halfw * 0.32, size * 0.018, _col(pal[1], rng, 6), box=box)
            _line(rgb, mask, cx, ty, cx - halfw, ty + halfw * 0.32, size * 0.018, _col(pal[1], rng, 6), box=box)
        return
    # broadleaf: branch fan then overlapping leaf lobes
    tips = []
    for i in range(6):
        ang = -math.pi / 2 + (i - 2.5) * 0.40 + rng.uniform(-0.1, 0.1)
        r = size * rng.uniform(0.20, 0.30)
        x1 = cx + math.cos(ang) * r; y1 = top_y + math.sin(ang) * r * 0.8
        tips.append((x1, y1))
        _line(rgb, mask, cx, top_y + size * 0.05, x1, y1, size * 0.022, _col(pal[0], rng, 8), box=box)
    lobes = [(cx, oy + size * 0.31, 0.29), (cx - size * 0.17, oy + size * 0.39, 0.23),
             (cx + size * 0.17, oy + size * 0.38, 0.23), (cx, oy + size * 0.48, 0.24),
             (cx - size * 0.07, oy + size * 0.23, 0.20), (cx + size * 0.09, oy + size * 0.25, 0.19)]
    for li, (lx, ly, lr) in enumerate(lobes):
        n = 68 if li < 4 else 46
        for _ in range(n):
            a = rng.uniform(-math.pi, math.pi)
            rr = math.sqrt(rng.random())
            px = lx + math.cos(a) * rr * size * lr * 1.08
            py = ly + math.sin(a) * rr * size * lr * 0.78
            depth = (py - (oy + size * 0.10)) / (size * 0.55)
            if depth > 0.55 and rng.random() < 0.5:
                ci = 0
            else:
                ci = [0, 1, 2, 2, 3, 4][rng.integers(0, 6)]
            ll = size * rng.uniform(0.045, 0.068)
            _leaf(rgb, mask, px, py, ll, ll * 0.55, rng.uniform(-math.pi, math.pi), _col(pal[ci], rng, 8), rng, box)


def _draw_bush(rgb, mask, ox, oy, size, seed, pal_key):
    rng = np.random.default_rng(seed)
    pal = PALETTES[pal_key]
    box = (ox, oy, ox + size, oy + size)
    cx, base = ox + size * 0.5, oy + size * 0.93
    # twig fan
    for i in range(6):
        a = -math.pi / 2 + (i - 2.5) * 0.28
        _line(rgb, mask, cx, base, cx + math.cos(a) * size * 0.32, base + math.sin(a) * size * 0.45, size * 0.025, _col(pal[0], rng, 7), box=box)
    lobes = [(cx, oy + size * 0.48, 0.28), (cx - size * 0.20, oy + size * 0.62, 0.23), (cx + size * 0.20, oy + size * 0.60, 0.23)]
    for li, (lx, ly, lr) in enumerate(lobes):
        for _ in range(95 if li == 0 else 62):
            a = rng.uniform(-math.pi, math.pi); rr = math.sqrt(rng.random())
            px = lx + math.cos(a) * rr * size * lr; py = ly + math.sin(a) * rr * size * lr * 0.82
            if py > base - 3:
                continue
            ci = [0, 1, 1, 2, 2, 3, 4][rng.integers(0, 7)]
            ll = size * rng.uniform(0.075, 0.105)
            _leaf(rgb, mask, px, py, ll, ll * 0.55, rng.uniform(-math.pi, math.pi), _col(pal[ci], rng, 8), rng, box)


def _draw_fern(rgb, mask, ox, oy, size, seed):
    rng = np.random.default_rng(seed)
    pal = PALETTES["fern"]
    box = (ox, oy, ox + size, oy + size)
    cx, by = ox + size * 0.5, oy + size * 0.96
    for f in range(7):
        ang = -math.pi / 2 + (f - 3) * 0.31 + rng.uniform(-0.08, 0.08)
        length = size * rng.uniform(0.52, 0.74)
        prev = (cx, by)
        for s in range(1, 12):
            t = s / 11.0
            a = ang + (t ** 1.8) * (0.9 if ang > -math.pi / 2 else -0.9)
            x = cx + math.cos(ang) * length * t + math.cos(a) * length * 0.25 * t * t
            y = by + math.sin(ang) * length * t + abs(math.sin(a)) * length * 0.10 * t * t
            col = _col(pal[1 + (s % 3)], rng, 6)
            _line(rgb, mask, *prev, x, y, max(2.0, size * 0.012), col, box=box)
            # leaflets
            for side in (-1, 1):
                la = math.atan2(y - prev[1], x - prev[0]) + side * 1.05
                ll = size * 0.085 * (1.0 - 0.55 * t) + 3
                _leaf(rgb, mask, x + math.cos(la) * ll * 0.35, y + math.sin(la) * ll * 0.35, ll, max(3, ll * 0.25), la, col, rng, box)
            prev = (x, y)


def _draw_grass(rgb, mask, ox, oy, size, seed, pal_key, tall=False):
    rng = np.random.default_rng(seed)
    pal = PALETTES[pal_key]
    box = (ox, oy, ox + size, oy + size)
    cx, by = ox + size * 0.5, oy + size * 0.98
    n = 34 if not tall else 24
    for i in range(n):
        ang = -math.pi / 2 + rng.uniform(-0.55, 0.55)
        length = size * rng.uniform(0.45, 0.88)
        lean = rng.uniform(-0.5, 0.5)
        px, py = cx + rng.uniform(-0.16, 0.16) * size, by
        prev = (px, py)
        for s in range(1, 6):
            t = s / 5.0
            nx = px + math.sin(ang + lean * t) * length * t + math.cos(ang) * length * 0.15 * t
            ny = py - math.cos(ang + lean * t) * length * t
            a = math.atan2(ny - prev[1], nx - prev[0])
            _ellipse(rgb, mask, (prev[0] + nx) * 0.5, (prev[1] + ny) * 0.5, math.hypot(nx - prev[0], ny - prev[1]) * 0.58, max(2.0, size * 0.012 * (1.1 - t * 0.6)), a, _col(pal[rng.integers(0, 4)], rng, 8), pointed=True, box=box)
            prev = (nx, ny)
        if tall and i % 3 == 0:
            # seed head
            _ellipse(rgb, mask, prev[0], prev[1], size * 0.045, size * 0.022, ang + lean, _col(pal[2], rng, 5), box=box)


def _draw_reeds(rgb, mask, ox, oy, size, seed):
    rng = np.random.default_rng(seed)
    pal = PALETTES["reed"]
    box = (ox, oy, ox + size, oy + size)
    cx, by = ox + size * 0.5, oy + size * 0.98
    for i in range(11):
        px = cx + rng.uniform(-0.26, 0.26) * size
        topx = px + rng.uniform(-0.10, 0.10) * size
        topy = by - size * rng.uniform(0.62, 0.94)
        prevx, prevy = px, by
        for s in range(1, 5):
            t = s / 4.0
            nx = px + (topx - px) * t + math.sin(t * 3.0) * size * 0.018
            ny = by + (topy - by) * t
            _line(rgb, mask, prevx, prevy, nx, ny, max(2.2, size * 0.014), _col(pal[rng.integers(0, 3)], rng, 5), box=box)
            prevx, prevy = nx, ny
        if i < 5:
            _ellipse(rgb, mask, prevx, prevy + size * 0.07, size * 0.030, size * 0.095, rng.uniform(-0.15, 0.15), _col(pal[3], rng, 8), box=box)
    # side blades
    for _ in range(10):
        px = cx + rng.uniform(-0.20, 0.20) * size
        a = rng.uniform(-0.8, 0.8)
        _line(rgb, mask, px, by, px + math.sin(a) * size * 0.38, by - math.cos(a) * size * 0.52, max(2.5, size * 0.02), _col(pal[rng.integers(0, 3)], rng, 8), box=box)


def draw_foliage_atlas(path):
    """Draw and write the 2048 indexed RGBA cutout atlas. Returns path."""
    rgb = np.zeros((ATLAS, ATLAS, 3), dtype=np.uint8)
    mask = np.zeros((ATLAS, ATLAS), dtype=bool)
    from params import FOLIAGE_CELLS  # local import

    def cell_origin(name):
        c, r = FOLIAGE_CELLS[name]
        return c * CELL, r * CELL

    boughs = [
        ("oak_gold", 101, dict(pal_key="oak_gold", count=300, leaf_scale=1.06)),
        ("oak_amber", 102, dict(pal_key="oak_amber", count=300, leaf_scale=1.05)),
        ("elm_olive", 103, dict(pal_key="elm_olive", count=270, leaf_scale=0.95)),
        ("elm_yellow", 104, dict(pal_key="elm_yellow", count=280, leaf_scale=0.95)),
        ("orn_red", 105, dict(pal_key="orn_red", count=320, leaf_scale=0.78, narrow=True)),
        ("orn_orange", 106, dict(pal_key="orn_orange", count=320, leaf_scale=0.78, narrow=True)),
        ("conifer_dark", 107, dict(pal_key="conifer_dark", conifer=True, narrow=True)),
        ("conifer_lit", 108, dict(pal_key="conifer_lit", conifer=True, narrow=True)),
        ("dead_twig", 109, dict(pal_key="dead", dead=True, narrow=True)),
    ]
    for name, seed, kw in boughs:
        ox, oy = cell_origin(name)
        _draw_bough(rgb, mask, ox, oy, CELL, seed, **kw)
    lods = [("oak_lod1", 201, "oak_lod1", "oak"), ("elm_lod1", 202, "elm_lod1", "oak"),
            ("orn_lod1", 203, "orn_lod1", "oak"), ("conifer_lod1", 204, "conifer_lod1", "conifer"),
            ("dead_lod1", 205, "dead", "dead")]
    for name, seed, pal, kind in lods:
        ox, oy = cell_origin(name)
        _draw_lod1(rgb, mask, ox, oy, CELL, seed, pal, kind)
    # bush 2x2
    ox, oy = cell_origin("bush_2x2")
    for iy in range(2):
        for ix in range(2):
            idx = iy * 2 + ix
            _draw_bush(rgb, mask, ox + ix * 256, oy + iy * 256, 256, 301 + idx, ["bush_green", "bush_gold", "bush_rust", "bush_olive"][idx])
    # ground 2x2: fern, grass A, grass B, reeds
    ox, oy = cell_origin("ground_2x2")
    _draw_fern(rgb, mask, ox, oy, 256, 401)
    _draw_grass(rgb, mask, ox + 256, oy, 256, 402, "grass_a", tall=False)
    _draw_grass(rgb, mask, ox, oy + 256, 256, 403, "grass_b", tall=True)
    _draw_reeds(rgb, mask, ox + 256, oy + 256, 256, 404)
    idx = pk_png.quantize252(rgb)
    idx[~mask] = 0
    pk_png.write_indexed_png(path, idx, pk_png.palette_252(), transparent_index=0)
    return path


if __name__ == "__main__" and "--atlas-only" in sys.argv:
    out = Path(sys.argv[sys.argv.index("--atlas-only") + 1]) if "--atlas-only" in sys.argv else HERE.parent / "textures" / "foliage.png"
    print(draw_foliage_atlas(out))


# ============================================================================
# Blender geometry builders (imported only when running inside Blender)
# ============================================================================
TREE_SPECS = {
    "AutumnOak_Large": dict(
        name="SM_Park_Tree_AutumnOak_Large", kind="broad", heights=[13.2, 13.9, 14.6, 15.4],
        trunk_r=[0.42, 0.46, 0.48, 0.52], canopy_r=[4.5, 4.8, 5.0, 5.2], trunk_frac=0.56,
        cells=["oak_gold", "oak_amber"], lod="oak_lod1", variants=4),
    "Elm_Medium": dict(
        name="SM_Park_Tree_Elm_Medium", kind="broad", heights=[9.4, 10.0, 10.8, 11.5],
        trunk_r=[0.30, 0.33, 0.35, 0.37], canopy_r=[3.4, 3.6, 3.8, 3.9], trunk_frac=0.55,
        cells=["elm_olive", "elm_yellow"], lod="elm_lod1", variants=4),
    "Ornamental_Small": dict(
        name="SM_Park_Tree_Ornamental_Small", kind="broad", heights=[4.6, 5.0, 5.4, 5.8],
        trunk_r=[0.16, 0.18, 0.19, 0.20], canopy_r=[1.9, 2.0, 2.1, 2.2], trunk_frac=0.50,
        cells=["orn_red", "orn_orange"], lod="orn_lod1", variants=4),
    "Conifer": dict(
        name="SM_Park_Tree_Conifer", kind="conifer", heights=[9.0, 9.8, 10.8, 11.6],
        trunk_r=[0.24, 0.26, 0.28, 0.30], canopy_r=[2.3, 2.5, 2.6, 2.8], trunk_frac=0.94,
        cells=["conifer_dark", "conifer_lit"], lod="conifer_lod1", variants=4),
    "Dead": dict(
        name="SM_Park_Tree_Dead", kind="dead", heights=[7.8], trunk_r=[0.34], canopy_r=[2.9],
        trunk_frac=0.82, cells=["dead_twig"], lod="dead_lod1", variants=1),
}


def _cell_uv(name):
    from params import cell_uv
    return cell_uv(name)


def _card(mb, center, w, h, yaw, cell, tilt=0.0, roll=0.0, bend=0.18, mat="MAT_Park_Foliage", nx=2, nz=2, color=(1, 1, 1, 1)):
    """Bent, double-sided-by-material cutout card in local XZ plane, facing local -Y, mapped to one atlas cell."""
    import math
    u0, v0, u1, v1 = _cell_uv(cell) if isinstance(cell, str) else cell
    cx, cy, cz = center
    cyaw, syaw = math.cos(yaw), math.sin(yaw)
    cr, sr = math.cos(roll), math.sin(roll)
    ct, st = math.cos(tilt), math.sin(tilt)

    def xf(lx, lz, ly):
        # tilt about local X, roll about local Y, yaw about Z
        y1 = ly * ct - lz * st; z1 = ly * st + lz * ct; x1 = lx
        x2 = x1 * cr + z1 * sr; z2 = -x1 * sr + z1 * cr; y2 = y1
        x3 = x2 * cyaw - y2 * syaw; y3 = x2 * syaw + y2 * cyaw
        return (cx + x3, cy + y3, cz + z2)

    grid = []
    for j in range(nz + 1):
        row = []
        fz = j / nz
        z = (fz - 0.5) * h
        for i in range(nx + 1):
            fx = i / nx
            x = (fx - 0.5) * w
            # bow toward viewer (local -Y) in the middle horizontally, cup slightly vertically
            ly = -bend * (1.0 - (2 * fx - 1) ** 2) * (0.65 + 0.35 * (1 - abs(2 * fz - 1)))
            row.append((xf(x, z, ly), (u0 + (u1 - u0) * fx, v0 + (v1 - v0) * fz)))
        grid.append(row)
    for j in range(nz):
        for i in range(nx):
            p00, t00 = grid[j][i]; p10, t10 = grid[j][i + 1]; p11, t11 = grid[j + 1][i + 1]; p01, t01 = grid[j + 1][i]
            # winding gives local -Y normal: BL(x-,z-) -> BR -> TR -> TL
            mb.quad(p00, p10, p11, p01, mat, uv=[t00, t10, t11, t01], color=color, smooth=True)


def _make_tree(species, cfg, variant, collection, materials, ucx_col, seed):
    import random
    import math
    from pk_common import MB, build_mesh_object, make_ucx, WHITE
    rng = random.Random(seed)
    idx = variant - 1
    H = cfg["heights"][idx]; br = cfg["trunk_r"][idx]; R = cfg["canopy_r"][idx]
    k = cfg["kind"]; tf = cfg["trunk_frac"]
    var_name = f"{cfg['name']}_V{variant}" if cfg["variants"] > 1 else cfg["name"]
    mb = MB()
    leanx = rng.uniform(-0.5, 0.5) * (H / 14.0); leany = rng.uniform(-0.5, 0.5) * (H / 14.0)
    trunk_top = (leanx, leany, H * tf)
    # trunk: root flare, 4 points, capped top
    tp = [(0, 0, 0), (leanx * 0.18, leany * 0.18, H * tf * 0.33), (leanx * 0.55, leany * 0.55, H * tf * 0.70), trunk_top]
    trad = [br * 1.35, br * 0.94, br * 0.74, br * 0.56]
    t_sides = 8 if k == "broad" and R > 3.0 else 6
    mb.tube(tp, trad, t_sides, "MAT_Park_Bark", cap=True, uv_v_scale=1.0)

    def rand_dir(angle, el):
        return (math.cos(angle) * math.cos(el), math.sin(angle) * math.cos(el), math.sin(el))

    if k in ("broad", "dead"):
        nprim = 5 if k == "broad" else 6
        canopy_cz = H * (0.72 if k == "broad" else 0.62)
        for i in range(nprim):
            ang = 2 * math.pi * (i + rng.uniform(-0.12, 0.12)) / nprim + 0.4 * variant
            f0 = 0.42 if i < 3 else 0.72
            org = (leanx * f0, leany * f0, H * tf * (0.45 + 0.50 * f0) + (0.12 * H if i == nprim - 1 else 0.0))
            reach = R * rng.uniform(0.42, 0.66) * (0.55 if i == nprim - 1 and k == "broad" else 1.0)
            rise = (canopy_cz - org[2]) * rng.uniform(0.45, 0.8) + (0.08 * H if k == "dead" else 0.0)
            mid = (org[0] + math.cos(ang) * reach * 0.5, org[1] + math.sin(ang) * reach * 0.5,
                   org[2] + rise * 0.72 + rng.uniform(-0.15, 0.15))
            end = (org[0] + math.cos(ang) * reach, org[1] + math.sin(ang) * reach,
                   org[2] + rise + rng.uniform(-0.25, 0.35) * (H / 13.0))
            mb.tube([org, mid, end], [br * 0.42, br * 0.27, br * 0.10], 5 if k == "broad" else 4, "MAT_Park_Bark", cap=False)
            # secondary branches
            for s in range(2):
                f = 0.45 + 0.33 * s + rng.uniform(-0.06, 0.06)
                sx = org[0] + (mid[0] - org[0]) * f * 2 if f < 0.5 else mid[0] + (end[0] - mid[0]) * (f - 0.5) * 2
                sy = org[1] + (mid[1] - org[1]) * f * 2 if f < 0.5 else mid[1] + (end[1] - mid[1]) * (f - 0.5) * 2
                sz = org[2] + (mid[2] - org[2]) * f * 2 if f < 0.5 else mid[2] + (end[2] - mid[2]) * (f - 0.5) * 2
                a2 = ang + (0.55 if s == 0 else -0.55) + rng.uniform(-0.25, 0.25)
                l2 = R * rng.uniform(0.26, 0.40) * (0.8 if k == "dead" else 1.0)
                e2 = (sx + math.cos(a2) * l2, sy + math.sin(a2) * l2, sz + l2 * rng.uniform(0.25, 0.60))
                m2 = ((sx + e2[0]) * 0.5 + rng.uniform(-0.2, 0.2), (sy + e2[1]) * 0.5 + rng.uniform(-0.2, 0.2), (sz + e2[2]) * 0.5 + 0.15)
                mb.tube([(sx, sy, sz), m2, e2], [br * 0.19, br * 0.12, br * 0.045], 4, "MAT_Park_Bark", cap=False)
                # twigs
                for tt in range(2):
                    ft = 0.45 + 0.3 * tt
                    px = m2[0] + (e2[0] - m2[0]) * ft; py = m2[1] + (e2[1] - m2[1]) * ft; pz = m2[2] + (e2[2] - m2[2]) * ft
                    a3 = a2 + rng.uniform(-0.75, 0.75)
                    l3 = l2 * rng.uniform(0.38, 0.6)
                    e3 = (px + math.cos(a3) * l3, py + math.sin(a3) * l3, pz + l3 * rng.uniform(0.15, 0.65))
                    mb.tube([(px, py, pz), e3], [br * 0.07, br * 0.025], 3, "MAT_Park_Bark", cap=False)
    elif k == "conifer":
        # whorls of drooping conifer boughs
        levels = 5
        for li in range(levels):
            f = li / (levels - 1)
            z0 = H * (0.24 + 0.66 * f)
            rad = R * (1.0 - 0.78 * f) * rng.uniform(0.9, 1.05)
            nb = 4 if li < levels - 1 else 3
            for bi in range(nb):
                ang = 2 * math.pi * bi / nb + li * 0.8 + rng.uniform(-0.15, 0.15) + variant * 0.25
                ox, oy = leanx * f, leany * f
                ex, ey = ox + math.cos(ang) * rad, oy + math.sin(ang) * rad
                ez = z0 - rad * rng.uniform(0.18, 0.32)
                mx, my, mz = ox + math.cos(ang) * rad * 0.5, oy + math.sin(ang) * rad * 0.5, z0 + 0.05
                mb.tube([(ox, oy, z0), (mx, my, mz), (ex, ey, ez)], [br * 0.26 * (1 - 0.5 * f), br * 0.16, br * 0.035], 4, "MAT_Park_Bark", cap=False)
                # two twigs along bough
                for tt in range(2):
                    ft = 0.4 + 0.3 * tt
                    px = mx + (ex - mx) * (ft - 0.5) * 2 if ft > 0.5 else ox + (mx - ox) * ft * 2
                    py = my + (ey - my) * ft * 1.5 if ft > 0.5 else oy + (my - oy) * ft * 2
                    pz = mz + (ez - mz) * ft if ft > 0.5 else z0 + (mz - z0) * ft * 2
                    a3 = ang + (0.6 if tt == 0 else -0.6) + rng.uniform(-0.2, 0.2)
                    l3 = rad * 0.36
                    mb.tube([(px, py, pz), (px + math.cos(a3) * l3, py + math.sin(a3) * l3, pz - l3 * 0.3)], [br * 0.08, br * 0.025], 3, "MAT_Park_Bark", cap=False)

    trunk_branch_tris = sum(max(1, len(f) - 2) for f in mb.faces)
    trunk_top_z = H * tf

    # canopy cards (3-5 intersecting cutouts)
    cells = cfg["cells"]
    if k == "broad":
        canopy_cz = H * 0.715
        ncards = 5
        for i in range(ncards):
            ang = 2 * math.pi * (i + 0.35 * variant) / ncards + rng.uniform(-0.15, 0.15)
            # cards tangent to canopy shell -> radial look from outside
            pos = (math.cos(ang) * R * 0.16 + leanx * 0.6, math.sin(ang) * R * 0.16 + leany * 0.6, canopy_cz + rng.uniform(-0.06, 0.06) * H)
            cell = cells[i % 2] if i < 4 else cells[(variant + 1) % 2]
            _card(mb, pos, R * 1.76, R * 1.64, yaw=ang + math.pi / 2 + rng.uniform(-0.15, 0.15),
                  cell=cell, tilt=rng.uniform(-0.24, 0.16), roll=rng.uniform(-0.15, 0.15), bend=R * 0.08)
    elif k == "conifer":
        # 5 radial cutout cards mapped to the whole-pine sprite: reads as a layered pine from every angle
        canopy_cz = H * 0.512
        for i in range(5):
            ang = 2 * math.pi * i / 5 + variant * 0.3
            _card(mb, (math.cos(ang + 1.57) * 0.06, math.sin(ang + 1.57) * 0.06, canopy_cz + rng.uniform(-0.015, 0.015) * H),
                  R * 2.40, H * 1.035, yaw=ang + math.pi / 2, cell=cfg["lod"], tilt=rng.uniform(-0.035, 0.035), roll=rng.uniform(-0.03, 0.03), bend=0.10)
    else:  # dead twig cards
        for i in range(3):
            ang = 2 * math.pi * i / 3 + 0.4
            _card(mb, (leanx * 0.6, leany * 0.6, H * 0.63), R * 2.1, H * 0.72, yaw=ang + math.pi / 2, cell="dead_twig", bend=0.05)

    ob = build_mesh_object(var_name, mb, collection, materials, asset=True)
    ob.hide_render = True
    try:
        ob.hide_set(True)
    except Exception:
        pass
    ob["pk_category"] = "PARK_NATURE"; ob["pk_budget"] = 2500; ob["pk_notes"] = f"{species} V{variant}; trunk/branches {trunk_branch_tris} tris; 3-5 alpha-clip cards; LOD1 billboard"
    ob["pk_trunk_branch_tris"] = trunk_branch_tris
    ob["pk_height_m"] = H
    # LOD1 billboard
    mb1 = MB()
    bw, bh = R * 2.15, H * 1.03
    _card(mb1, (0, 0, bh * 0.5), bw, bh, 0.0, cfg["lod"], bend=0.0, nx=1, nz=1)
    lod1 = build_mesh_object(var_name + "_LOD1", mb1, collection, materials, asset=False)
    lod1["pk_lod_parent"] = var_name
    lod1.hide_render = True
    ob["pk_lod1"] = lod1.name
    # trunk UCX
    ucx = make_ucx(var_name, 1, [((0, 0, min(1.1, H * 0.12)), (br * 2.4, br * 2.4, min(2.2, H * 0.24)))], ucx_col)
    ob["pk_ucx_count"] = 1
    return dict(name=var_name, obj=ob, lod1=lod1, ucx=1, category="PARK_NATURE", budget=2500,
                notes=ob["pk_notes"], trunk_tris=trunk_branch_tris, height=H)


def build_foliage_assets(col_nature, materials, ucx_col, seed=None):
    """Create all trees, bushes and groundcover. Returns list of record dicts."""
    from pk_common import MB, build_mesh_object, make_ucx, WHITE
    seed = seed if seed is not None else 20261223
    records = []
    n = 0
    for sp, cfg in TREE_SPECS.items():
        for v in range(1, cfg["variants"] + 1):
            n += 1
            rec = _make_tree(sp, cfg, v, col_nature, materials, ucx_col, seed * 31 + n * 101)
            records.append(rec)
    # bushes: 5 vertical cards + twig core
    bush_specs = [("SM_Park_Bush_V1", (0, 0), 1.0), ("SM_Park_Bush_V2", (0, 1), 1.1), ("SM_Park_Bush_V3", (1, 0), 0.95), ("SM_Park_Bush_V4", (1, 1), 1.05)]
    import random, math
    from params import subcell_uv
    for bi, (name, (ix, iy), sc) in enumerate(bush_specs):
        rng = random.Random(seed + 700 + bi)
        mb = MB()
        uvr = subcell_uv("bush_2x2", ix, iy)
        ncards = 5
        for i in range(ncards):
            ang = 2 * math.pi * i / ncards + 0.25 * bi
            rad = 0.26 * sc
            _card(mb, (math.cos(ang) * rad, math.sin(ang) * rad, 0.58 * sc + rng.uniform(-0.05, 0.05)),
                  sc * 1.18, sc * 1.05, yaw=ang + math.pi / 2, cell=uvr, tilt=rng.uniform(-0.12, 0.12), roll=rng.uniform(-0.15, 0.15), bend=0.10 * sc, nx=1, nz=1)
        # small twig cage (Bark)
        for i in range(4):
            ang = math.pi * 0.25 + i * math.pi * 0.5
            mb.tube([(math.cos(ang) * 0.08, math.sin(ang) * 0.08, 0.0), (math.cos(ang) * 0.22 * sc, math.sin(ang) * 0.22 * sc, 0.55 * sc)], [0.025, 0.012], 3, "MAT_Park_Bark")
        ob = build_mesh_object(name, mb, col_nature, materials, asset=True)
        ob.hide_render = True
        try:
            ob.hide_set(True)
        except Exception:
            pass
        ob["pk_category"] = "PARK_NATURE"; ob["pk_budget"] = 500; ob["pk_notes"] = "Shrub, 5 alpha-clip cards from shared foliage atlas"
        ob["pk_ucx_count"] = 0
        records.append(dict(name=name, obj=ob, ucx=0, category="PARK_NATURE", budget=500, notes=ob["pk_notes"]))
    # groundcover cards
    ground = [
        ("SM_Park_Fern", "ground_2x2", 0, 0, 0.95, 0.78, 0.75),
        ("SM_Park_GrassTuft_A", "ground_2x2", 1, 0, 0.72, 0.62, 0.55),
        ("SM_Park_GrassTuft_B", "ground_2x2", 0, 1, 0.80, 0.86, 0.72),
        ("SM_Park_Reeds", "ground_2x2", 1, 1, 1.05, 1.65, 0.85),
    ]
    for gi, (name, cell, ix, iy, w, h, sc) in enumerate(ground):
        mb = MB()
        uvr = subcell_uv(cell, ix, iy)
        for i in range(3):
            ang = i * math.pi / 3 + 0.2 * gi
            _card(mb, (0, 0, h * 0.5), w, h, yaw=ang, cell=uvr, bend=0.07, nx=2, nz=1)
        ob = build_mesh_object(name, mb, col_nature, materials, asset=True)
        ob.hide_render = True
        try:
            ob.hide_set(True)
        except Exception:
            pass
        ob["pk_category"] = "PARK_NATURE"; ob["pk_budget"] = 160; ob["pk_notes"] = "Groundcover / reed card clump, shared foliage atlas"
        ob["pk_ucx_count"] = 0
        records.append(dict(name=name, obj=ob, ucx=0, category="PARK_NATURE", budget=160, notes=ob["pk_notes"]))
    return records
