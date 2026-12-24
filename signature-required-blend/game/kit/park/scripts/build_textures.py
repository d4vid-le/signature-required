"""Generate every park-kit texture procedurally (numpy only, no external assets).

Run with Blender's bundled Python:
  /Applications/Blender.app/Contents/Resources/5.3/python/bin/python3.13 scripts/build_textures.py
Outputs indexed PNGs (pixel-art-free stylised gradients, small files) plus truecolor normal maps.
"""
import json
import math
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import pk_png  # noqa: E402
from pk_png import fbm, value_noise, blend, write_quant_png, write_rgb_png, height_to_normal_rgb  # noqa: E402
import build_foliage  # noqa: E402

TEX = HERE.parent / "textures"
TEX.mkdir(parents=True, exist_ok=True)

FONT = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "B": ["11110", "10001", "10001", "11110", "10001", "10001", "11110"],
    "C": ["01111", "10000", "10000", "10000", "10000", "10000", "01111"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "F": ["11111", "10000", "10000", "11110", "10000", "10000", "10000"],
    "G": ["01111", "10000", "10000", "10111", "10001", "10001", "01111"],
    "H": ["10001", "10001", "10001", "11111", "10001", "10001", "10001"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    "J": ["00111", "00010", "00010", "00010", "10010", "10010", "01100"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "L": ["10000", "10000", "10000", "10000", "10000", "10000", "11111"],
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "Q": ["01110", "10001", "10001", "10001", "10101", "10010", "01101"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "V": ["10001", "10001", "10001", "10001", "10001", "01010", "00100"],
    "W": ["10001", "10001", "10001", "10101", "10101", "10101", "01010"],
    "X": ["10001", "10001", "01010", "00100", "01010", "10001", "10001"],
    "Y": ["10001", "10001", "01010", "00100", "00100", "00100", "00100"],
    "Z": ["11111", "00001", "00010", "00100", "01000", "10000", "11111"],
    "0": ["01110", "10001", "10011", "10101", "11001", "10001", "01110"],
    "1": ["00100", "01100", "00100", "00100", "00100", "00100", "01110"],
    "2": ["01110", "10001", "00001", "00010", "00100", "01000", "11111"],
    "3": ["11110", "00001", "00001", "01110", "00001", "00001", "11110"],
    "4": ["00010", "00110", "01010", "10010", "11111", "00010", "00010"],
    "5": ["11111", "10000", "10000", "11110", "00001", "00001", "11110"],
    "6": ["01110", "10000", "10000", "11110", "10001", "10001", "01110"],
    "7": ["11111", "00001", "00010", "00100", "01000", "01000", "01000"],
    "8": ["01110", "10001", "10001", "01110", "10001", "10001", "01110"],
    "9": ["01110", "10001", "10001", "01111", "00001", "00001", "01110"],
    "-": ["00000", "00000", "00000", "11111", "00000", "00000", "00000"],
    ".": ["00000", "00000", "00000", "00000", "00000", "00110", "00110"],
    "/": ["00001", "00010", "00010", "00100", "01000", "01000", "10000"],
    ":": ["00000", "00110", "00110", "00000", "00110", "00110", "00000"],
    " ": ["00000"] * 7,
}


def text_width(text, scale, spacing=1):
    return len(text) * (5 * scale + spacing * scale) - spacing * scale


def draw_text(img, text, x, y, scale, color, spacing=1, shadow=None):
    h, w = img.shape[:2]
    cx = int(x)
    for ch in text.upper():
        g = FONT.get(ch, FONT[" "])
        for r, row in enumerate(g):
            for c, v in enumerate(row):
                if v == "1":
                    x0 = cx + c * scale; y0 = int(y) + r * scale
                    if 0 <= x0 < w and 0 <= y0 < h:
                        img[y0:min(y0 + scale, h), x0:min(x0 + scale, w)] = color
                        if shadow is not None and x0 + 1 < w and y0 + 1 < h:
                            pass
        cx += (5 + spacing) * scale


def draw_text_shadow(img, text, x, y, scale, color, shadow=(20, 24, 20), spacing=1):
    draw_text(img, text, x + max(1, scale // 2), y + max(1, scale // 2), scale, shadow, spacing)
    draw_text(img, text, x, y, scale, color, spacing)


def rect(img, x0, y0, x1, y1, color):
    img[max(0, y0):min(img.shape[0], y1), max(0, x0):min(img.shape[1], x1)] = color


def frame(img, x0, y0, x1, y1, color, t=4):
    rect(img, x0, y0, x1, y0 + t, color); rect(img, x0, y1 - t, x1, y1, color)
    rect(img, x0, y0, x0 + t, y1, color); rect(img, x1 - t, y0, x1, y1, color)


def sstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def leaf_glyph(img, cx, cy, length, width, ang, color, vein=None):
    h, w = img.shape[:2]
    r = int(max(length, width)) + 4
    x0, x1 = max(0, int(cx - r)), min(w, int(cx + r)); y0, y1 = max(0, int(cy - r)), min(h, int(cy + r))
    yy, xx = np.mgrid[y0:y1, x0:x1]
    dx, dy = xx - cx, yy - cy
    ca, sa = math.cos(ang), math.sin(ang)
    lx = dx * ca + dy * sa; ly = -dx * sa + dy * ca
    m = (np.abs(lx) / (length * 0.5)) + (ly / (width * 0.5)) ** 2 <= 1.0
    img[y0:y1, x0:x1][m] = color
    if vein is not None:
        v = (np.abs(ly) < max(1.0, width * 0.05)) & (np.abs(lx) < length * 0.38)
        img[y0:y1, x0:x1][v] = vein


def save_tex(name, rgb, alpha=None):
    # Truecolor PNG posterised to 24 levels/channel: smooth gradients, no colour-cube camo, still compact.
    arr = np.clip(np.asarray(rgb, dtype=np.float32), 0, 255)
    arr = np.round(arr / 255.0 * 23.0) / 23.0 * 255.0
    write_rgb_png(TEX / name, arr.astype(np.uint8))
    return name


def save_tex_indexed(name, rgb, alpha=None):
    write_quant_png(TEX / name, np.clip(np.asarray(rgb, dtype=np.float32), 0, 255))
    return name


def gen_asphalt():
    h = w = 1024
    rng = np.random.default_rng(11)
    big = fbm((h, w), 3, 4, 0.55, rng)
    med = fbm((h, w), 12, 4, 0.5, rng)
    fine = value_noise((h, w), 160, rng)
    g = 0.60 + 0.16 * (med - 0.5) + 0.08 * (big - 0.5) + 0.06 * (fine - 0.5)
    rgb = np.stack([g * 0.97, g * 0.99, g * 1.03], axis=-1)
    # aggregate flecks
    fleck = rng.random((h, w))
    light = fleck > 0.986
    dark = fleck < 0.012
    rgb[light] += np.array([0.12, 0.12, 0.11])
    rgb[dark] -= np.array([0.10, 0.10, 0.09])
    # damp, cool dark patches
    damp = sstep(0.55, 0.78, fbm((h, w), 2, 3, 0.5, rng))
    # subtle cool/dark damp mottling (kept near-neutral to avoid quantised colour speckle)
    rgb = rgb * (1 - 0.15 * damp[..., None]) + np.array([-0.004, -0.002, 0.004]) * damp[..., None]
    # hairline cracks
    crack = np.zeros((h, w), dtype=np.float32)
    yy, xx = np.mgrid[0:h, 0:w]
    for _ in range(7):
        x0 = rng.integers(0, w); y0 = rng.integers(0, h); ln = rng.uniform(80, 240); a = rng.uniform(-0.8, 0.8)
        d = np.abs((xx - x0) * math.sin(a) - (yy - y0) * math.cos(a))
        along = (xx - x0) * math.cos(a) + (yy - y0) * math.sin(a)
        wob = np.sin(along * 0.045 + x0) * 5
        m = (d + wob < 1.2) & (np.abs(along) < ln * 0.5)
        rgb[m] *= 0.70
    rgb = rgb * 255.0
    return save_tex("asphalt.png", rgb)


def gen_pathdirt():
    h = w = 1024
    rng = np.random.default_rng(21)
    big = fbm((h, w), 4, 4, 0.55, rng)
    med = fbm((h, w), 18, 4, 0.5, rng)
    fine = value_noise((h, w), 220, rng)
    t = np.clip(0.5 + 0.55 * (big - 0.5) + 0.5 * (med - 0.5), 0, 1)
    c0 = np.array([0.53, 0.45, 0.36]); c1 = np.array([0.68, 0.61, 0.51])
    rgb = blend(c0, c1, t) * (0.88 + 0.22 * fine[..., None])
    # damp dark patches
    damp = sstep(0.60, 0.80, fbm((h, w), 3, 3, 0.5, rng))
    rgb *= (1 - 0.26 * damp[..., None])
    # gravel pebbles
    peb = rng.random((h, w))
    rgb[peb > 0.992] = np.array([0.78, 0.74, 0.66])
    rgb[peb < 0.010] = np.array([0.25, 0.22, 0.19])
    # scattered fallen leaf specks
    fleck = fbm((h, w), 28, 2, 0.5, rng)
    lm = fleck > 0.70
    rgb[lm] = rgb[lm] * 0.35 + np.array([0.82, 0.55, 0.18]) * 0.65
    lm2 = fbm((h, w), 34, 2, 0.5, rng) > 0.72
    rgb[lm2] = rgb[lm2] * 0.45 + np.array([0.63, 0.34, 0.16]) * 0.55
    return save_tex("pathdirt.png", rgb * 255.0)


def gen_grass():
    h = w = 1024
    rng = np.random.default_rng(31)
    blades = value_noise((h, w), (120, 22), rng)
    blades2 = value_noise((h, w), (180, 40), rng)
    med = fbm((h, w), 8, 4, 0.5, rng)
    fine = value_noise((h, w), 200, rng)
    # near-neutral light detail map: hue comes from vertex colour multiply
    v = 0.80 + 0.08 * (med - 0.5) + 0.05 * (fine - 0.5) - 0.14 * (blades > 0.65) - 0.07 * (blades2 > 0.70)
    rgb = np.stack([v * 0.97, v * 0.99, v * 0.93], axis=-1)
    return save_tex("grass.png", np.clip(rgb, 0, 1) * 255.0)


def gen_rock():
    h = w = 1024
    rng = np.random.default_rng(41)
    # slaty schist: stretched bands + blocky fractures
    band = value_noise((h, w), (90, 10), rng)
    band2 = value_noise((h, w), (44, 14), rng)
    med = fbm((h, w), 10, 4, 0.5, rng)
    fine = value_noise((h, w), 180, rng)
    height = 0.55 * band + 0.25 * band2 + 0.2 * med
    g = 0.43 + 0.24 * (med - 0.4) + 0.13 * (band - 0.5) + 0.05 * (fine - 0.5)
    rgb = np.stack([g * 0.98, g * 1.0, g * 0.97], axis=-1)
    # warm lichen / iron staining
    stain = sstep(0.60, 0.82, fbm((h, w), 5, 3, 0.5, rng))
    rgb = blend(rgb, np.array([0.47, 0.38, 0.25]), stain * 0.45)
    # dark fracture lines
    frac = np.abs(value_noise((h, w), (38, 12), rng) - 0.5) < 0.012
    rgb[frac] *= 0.55
    save_tex("rock.png", rgb * 255.0)
    hn = height.reshape(512, 2, 512, 2).mean(axis=(1, 3))
    write_quant_png(TEX / "rock_n.png", height_to_normal_rgb(hn, 14.0))
    return "rock.png"


def gen_stone():
    h = w = 1024
    rng = np.random.default_rng(51)
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    height = np.zeros((h, w), dtype=np.float32)
    mortar = np.array([0.22, 0.20, 0.17])
    rgb[:] = mortar
    height[:] = 0.10
    y = 0
    row_heights = [216, 200, 208, 196, 204]
    for rh in row_heights:
        x = int(rng.integers(-80, 0))
        while x < w:
            bw = int(rng.integers(150, 270))
            x0 = max(0, x + 5); x1 = min(w, x + bw - 5); y0 = y + 5; y1 = min(h, y + rh - 5)
            if x1 > x0 + 10:
                tone = rng.uniform(0.50, 0.70)
                warm = rng.uniform(0.0, 0.07)
                col = np.array([tone + warm, tone + warm * 0.65, tone * 0.86 + warm * 0.2])
                rgb[y0:y1, x0:x1] = col
                height[y0:y1, x0:x1] = rng.uniform(0.72, 0.85)
            x += bw
        y += rh
    # add stone texture + bevel from distance to mortar
    med = fbm((h, w), 14, 4, 0.5, rng)
    fine = value_noise((h, w), 210, rng)
    blockmask = height > 0.3
    rgb = rgb * (0.86 + 0.24 * med[..., None]) * (0.94 + 0.12 * fine[..., None])
    # edge darkening using simple 4-neighbour blur threshold
    blur = (np.roll(height, 2, 0) + np.roll(height, -2, 0) + np.roll(height, 2, 1) + np.roll(height, -2, 1)) * 0.25
    edge = blockmask & (blur < 0.55)
    rgb[edge] *= 0.74
    # dark cracks / chipped spots
    chip = fbm((h, w), 28, 3, 0.5, rng)
    rgb[(chip > 0.76) & blockmask] *= 0.86
    # faint green-brown weathering
    wth = sstep(0.62, 0.82, fbm((h, w), 5, 3, 0.5, rng)) * blockmask
    rgb = blend(np.clip(rgb, 0, 1), np.array([0.37, 0.35, 0.27]), wth * 0.14)
    save_tex("stone.png", np.clip(rgb, 0, 1) * 255.0)
    hn = height * 0.75 + (med - 0.5) * 0.18 + (fine - 0.5) * 0.05
    hn = hn.reshape(512, 2, 512, 2).mean(axis=(1, 3))
    write_quant_png(TEX / "stone_n.png", height_to_normal_rgb(hn, 22.0))
    return "stone.png"


def gen_iron():
    h, w = 512, 1024
    rng = np.random.default_rng(61)
    rgb = np.zeros((h, w, 3), dtype=np.float32)
    # black cast iron region (left 512)
    big = fbm((h, 512), 5, 4, 0.5, rng)
    fine = value_noise((h, 512), 140, rng)
    g = 0.115 + 0.055 * (big - 0.5) + 0.03 * (fine - 0.5)
    rgb[:, :512] = np.stack([g * 1.0, g * 1.03, g * 1.08], axis=-1)
    rust = fbm((h, 512), 10, 3, 0.5, rng) > 0.72
    rgb[:, :512][rust] = np.array([0.28, 0.18, 0.11]) * (0.7 + 0.5 * fine[rust][:, None] if False else 1.0)
    # edge highlight flecks
    rgb[:, :512] += (fine[..., None] - 0.5) * 0.015
    # white enamel region (middle 256)
    bigw = fbm((h, 256), 4, 3, 0.5, rng); finew = value_noise((h, 256), 110, rng)
    base = np.array([0.83, 0.80, 0.71])[None, None, :] * (0.93 + 0.10 * bigw[..., None]) * (0.95 + 0.10 * finew[..., None])
    chips = fbm((h, 256), 16, 3, 0.5, rng) > 0.765
    base[chips] = np.array([0.29, 0.27, 0.24])
    rgb[:, 512:768] = base
    # frosted lantern glass region (right 256)
    bg = fbm((h, 256), 6, 3, 0.5, rng)
    glass = np.array([0.90, 0.82, 0.61])[None, None, :] * (0.90 + 0.12 * bg[..., None])
    # leading lattice
    yy, xx = np.mgrid[0:h, 0:256]
    lat = (np.abs((xx % 64) - 32) < 3) | (np.abs((yy % 128) - 64) < 3) | ((np.abs(xx - 128) + np.abs(yy - 256)) < 4)
    glass[lat] = np.array([0.23, 0.20, 0.16])
    rgb[:, 768:1024] = glass
    return save_tex("iron.png", np.clip(rgb, 0, 1) * 255.0)


def gen_wood():
    S = 512
    rng = np.random.default_rng(71)
    rgb = np.zeros((S, S, 3), dtype=np.float32)
    yy, xx = np.mgrid[0:256, 0:256]
    # helper for horizontal grain tile
    def grain(base, dark, light, seed, rough=0.0):
        r = np.random.default_rng(seed)
        n1 = value_noise((256, 256), (18, 3), r)
        n2 = value_noise((256, 256), (46, 8), r)
        f = value_noise((256, 256), 120, r)
        wave = 0.5 + 0.5 * np.sin((yy / 256.0) * math.pi * 12 + n1 * 5.0)
        t = np.clip(0.55 * wave + 0.3 * n2 + 0.15 * n1, 0, 1)
        out = blend(dark, base, t[..., None]) * (0.9 + 0.2 * f[..., None])
        out = out + (light - base) * (t[..., None] ** 4) * 0.55
        if rough > 0:
            cr = value_noise((256, 256), (40, 6), r)
            out = out * (1.0 - rough * (cr > 0.68)[..., None] * 0.55)
        return out
    rgb[0:256, 0:256] = grain(np.array([0.60, 0.43, 0.25]), np.array([0.38, 0.25, 0.13]), np.array([0.74, 0.56, 0.34]), 72)        # top-left light bench oak
    rgb[0:256, 256:512] = grain(np.array([0.49, 0.42, 0.34]), np.array([0.30, 0.25, 0.20]), np.array([0.63, 0.55, 0.44]), 73, 0.3)   # top-right weathered brown
    rgb[256:512, 0:256] = grain(np.array([0.54, 0.50, 0.42]), np.array([0.32, 0.29, 0.24]), np.array([0.69, 0.64, 0.54]), 74, 0.55) # bottom-left split rail grey
    rgb[256:512, 256:512] = grain(np.array([0.78, 0.72, 0.58]), np.array([0.62, 0.56, 0.44]), np.array([0.88, 0.82, 0.67]), 75, 0.18) # bottom-right boat paint
    # boat green trim lines
    rgb[256 + 6:256 + 20, 256:512] = np.array([0.29, 0.44, 0.34])
    rgb[256 + 236:256 + 250, 256:512] = np.array([0.29, 0.44, 0.34])
    return save_tex("wood.png", np.clip(rgb, 0, 1) * 255.0)


def gen_bark():
    S = 512
    rng = np.random.default_rng(81)
    ridges = value_noise((S, S), (9, 46), rng)
    ridges2 = value_noise((S, S), (4, 22), rng)
    fine = value_noise((S, S), 140, rng)
    t = np.clip(0.6 * ridges + 0.3 * ridges2 + 0.1 * fine, 0, 1)
    dark = np.array([0.22, 0.17, 0.12]); mid = np.array([0.40, 0.32, 0.23]); lite = np.array([0.56, 0.47, 0.36])
    rgb = blend(dark, mid, sstep(0.25, 0.6, t))
    rgb = blend(rgb, lite, sstep(0.62, 0.82, t) * 0.7)
    rgb *= (0.86 + 0.24 * fine[..., None])
    return save_tex("bark.png", np.clip(rgb, 0, 1) * 255.0)


def gen_water():
    S = 512
    rng = np.random.default_rng(91)
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float32)
    waves = (np.sin(2 * math.pi * (3 * xx + 2 * yy) / S) * 0.35 +
             np.sin(2 * math.pi * (-2 * xx + 5 * yy) / S + 1.2) * 0.25 +
             np.sin(2 * math.pi * (7 * xx - 3 * yy) / S + 0.4) * 0.15)
    f = fbm((S, S), 6, 4, 0.5, rng)
    height = waves + (f - 0.5) * 1.2
    t = np.clip(0.5 + 0.28 * waves + 0.2 * (f - 0.5), 0, 1)
    rgb = blend(np.array([0.10, 0.24, 0.28]), np.array([0.22, 0.40, 0.41]), t)
    # cool sky sheen streaks
    sheen = sstep(0.58, 0.82, t)
    rgb = blend(rgb, np.array([0.48, 0.61, 0.62]), sheen * 0.35)
    save_tex("water.png", np.clip(rgb, 0, 1) * 255.0)
    write_rgb_png(TEX / "water_n.png", height_to_normal_rgb(height.astype(np.float32), 4.0))
    return "water.png"


def gen_sign():
    S = 1024
    rng = np.random.default_rng(101)
    rgb = np.zeros((S, S, 3), dtype=np.float32)
    rgb[:] = np.array([56.0, 64.0, 51.0])
    # subtle woven background noise
    noise = fbm((S, S), 14, 4, 0.5, rng)
    rgb *= (0.9 + 0.2 * noise[..., None])
    GREEN = (34, 70, 50); CREAM = (231, 216, 181); GOLD = (219, 167, 62); RUST = (165, 69, 33); DARK = (22, 34, 28); RED = (169, 51, 36); YEL = (233, 181, 48)
    # --- info panel (20,20)-(500,340)
    rect(rgb, 20, 20, 500, 340, GREEN)
    frame(rgb, 20, 20, 500, 340, CREAM, 8)
    rect(rgb, 40, 40, 480, 86, RUST)
    draw_text(rgb, "THE RAMBLE", 58, 49, 5, CREAM)
    draw_text(rgb, "ROCK GARDEN LOOP", 44, 104, 2, GOLD)
    draw_text(rgb, "TRAIL 0.4 KM", 44, 128, 2, CREAM)
    # simple trail map lines
    pts = [(60, 190), (120, 168), (182, 184), (240, 164), (296, 188), (350, 170)]
    for i in range(len(pts) - 1):
        x0, y0 = pts[i]; x1, y1 = pts[i + 1]
        steps = 30
        for s in range(steps + 1):
            px = int(x0 + (x1 - x0) * s / steps) + i * 20; py = int(y0 + (y1 - y0) * s / steps + math.sin(s * 0.6 + i) * 5)
            rect(rgb, px - 3, py - 3, px + 3, py + 3, GOLD)
    rect(rgb, 56, 222, 144, 286, (51, 91, 68)); frame(rgb, 56, 222, 144, 286, CREAM, 3)
    draw_text(rgb, "LAKE", 68, 243, 2, CREAM)
    draw_text(rgb, "ARCH", 188, 236, 2, CREAM)
    draw_text(rgb, "TRAIL MAP", 388, 246, 2, GOLD)
    # braille-like dash rows
    for row in range(2):
        y = 304 + row * 14
        x = 52
        while x < 470:
            ln = 12 + (int(rng.integers(0, 4)) * 6)
            rect(rgb, x, y, min(470, x + ln), y + 5, CREAM)
            x += ln + 8
    # --- blank cream (520,20)-(740,300)
    rect(rgb, 520, 20, 740, 300, CREAM)
    weave = (np.sin(np.mgrid[20:300, 520:740][0] * 1.3) * 6.0 + np.sin(np.mgrid[20:300, 520:740][1] * 1.3) * 6.0)[..., None]
    rgb[20:300, 520:740] = np.clip(rgb[20:300, 520:740] + weave, 0, 255)
    frame(rgb, 520, 20, 740, 300, (190, 170, 127), 4)
    # --- banner_ramble (760,20)-(1000,500)
    rect(rgb, 760, 20, 1000, 500, RUST)
    frame(rgb, 760, 20, 1000, 500, GOLD, 7)
    rect(rgb, 774, 34, 986, 92, GREEN)
    draw_text(rgb, "PARK", 826, 45, 5, GOLD)
    draw_text_shadow(rgb, "AUTUMN", 790, 120, 4, CREAM, DARK)
    leaf_glyph(rgb, 880, 252, 126, 64, -0.55, GOLD, RUST)
    leaf_glyph(rgb, 846, 292, 92, 46, 0.45, YEL, RUST)
    draw_text(rgb, "IN THE", 802, 340, 3, GOLD)
    draw_text(rgb, "RAMBLE", 802, 384, 3, CREAM)
    draw_text(rgb, "LOOP TRAIL", 802, 444, 2, GOLD)
    # --- finger boards
    for (y0, label) in [(360, "THE LAKE"), (440, "RAMBLE PATH"), (520, "BOW BRIDGE")]:
        rect(rgb, 20, y0, 380, y0 + 60, GREEN)
        frame(rgb, 20, y0, 380, y0 + 60, GOLD, 4)
        draw_text(rgb, label, 42, y0 + 18, 3, CREAM)
        # arrow head
        for k in range(12):
            rect(rgb, 330 + k, y0 + 30 - k, 334 + k, y0 + 30 + k, GOLD)
    # --- paint_green (20,620)-(260,900): green mesh bin texture
    gx0, gy0, gx1, gy1 = 20, 620, 260, 900
    rect(rgb, gx0, gy0, gx1, gy1, (38, 82, 55))
    pn = fbm((gy1 - gy0, gx1 - gx0), 8, 3, 0.5, rng)
    rgb[gy0:gy1, gx0:gx1] = np.clip(rgb[gy0:gy1, gx0:gx1] * (0.9 + 0.2 * pn[..., None]), 0, 255)
    for yy in range(gy0 + 10, gy1, 18):
        rect(rgb, gx0, yy, gx1, yy + 3, (22, 46, 34))
    for xx in range(gx0 + 10, gx1, 18):
        rect(rgb, xx, gy0, xx + 3, gy1, (22, 46, 34))
    frame(rgb, gx0, gy0, gx1, gy1, (76, 112, 80), 5)
    # --- paint_red (280,620)-(420,900)
    rect(rgb, 280, 620, 420, 900, RED)
    rn = fbm((900 - 620, 420 - 280), 8, 3, 0.5, rng)
    rgb[620:900, 280:420] = np.clip(rgb[620:900, 280:420] * (0.88 + 0.24 * rn[..., None]), 0, 255)
    rect(rgb, 280, 620, 420, 640, (206, 133, 72)); frame(rgb, 280, 620, 420, 900, (112, 34, 26), 5)
    # --- cart paint swatches
    for (x0, y0, x1, y1, col) in [(440, 540, 700, 700, YEL), (440, 720, 700, 800, RED), (440, 820, 700, 900, CREAM)]:
        rect(rgb, x0, y0, x1, y1, col)
        fn = fbm((y1 - y0, x1 - x0), 8, 3, 0.5, rng)
        rgb[y0:y1, x0:x1] = np.clip(rgb[y0:y1, x0:x1] * (0.9 + 0.2 * fn[..., None]), 0, 255)
    # --- cart sign (720,540)-(1000,660)
    rect(rgb, 720, 540, 1000, 660, CREAM)
    frame(rgb, 720, 540, 1000, 660, RED, 7)
    draw_text(rgb, "HOT DOGS", 744, 580, 4, RED)
    # --- plaque (720,700)-(1000,820)
    rect(rgb, 720, 700, 1000, 820, GREEN); frame(rgb, 720, 700, 1000, 820, GOLD, 6)
    draw_text(rgb, "THE PARK", 754, 742, 4, CREAM)
    return save_tex_indexed("sign.png", np.clip(rgb, 0, 255))


def gen_skyline():
    S = 1024
    rng = np.random.default_rng(111)
    rgb = np.zeros((S, S, 3), dtype=np.float32)
    # tileable facade: 4 bays x 5 floors, warm stone/precast, lit windows
    cols, rows = 4, 5
    cw, ch = S // cols, S // rows
    base_cols = [np.array([0.52, 0.47, 0.41]), np.array([0.58, 0.51, 0.42]), np.array([0.45, 0.46, 0.48]), np.array([0.63, 0.57, 0.48])]
    for r in range(rows):
        for c in range(cols):
            x0, y0 = c * cw, r * ch
            bc = base_cols[(r * cols + c + int(rng.integers(0, 4))) % len(base_cols)] * rng.uniform(0.88, 1.08)
            rgb[y0:y0 + ch, x0:x0 + cw] = bc
            # horizontal floor band / cornice
            rgb[y0:y0 + 14, x0:x0 + cw] *= 0.72
            rgb[y0 + 14:y0 + 20, x0:x0 + cw] *= 1.16
            # window frame
            wx0, wy0, wx1, wy1 = x0 + 44, y0 + 44, x0 + cw - 44, y0 + ch - 38
            rgb[wy0 - 8:wy1 + 8, wx0 - 8:wx1 + 8] = bc * 0.55
            lit = rng.random() < 0.22
            if lit:
                wc = np.array([0.86, 0.65, 0.34]) * rng.uniform(0.75, 1.05)
            else:
                wc = np.array([0.13, 0.18, 0.25]) * rng.uniform(0.75, 1.25) + rng.uniform(0, 0.06)
            rgb[wy0:wy1, wx0:wx1] = wc
            # mullions
            midx = (wx0 + wx1) // 2
            rgb[wy0:wy1, midx - 4:midx + 4] = bc * 0.45
            midy = (wy0 + wy1) // 2
            rgb[midy - 3:midy + 3, wx0:wx1] = bc * 0.45
            # ledge highlight
            rgb[wy1 + 8:wy1 + 14, wx0 - 12:wx1 + 12] = bc * 1.25
    # vertical piers
    for c in range(cols + 1):
        x = c * cw
        rgb[:, max(0, x - 10):min(S, x + 6)] *= 0.62
    fine = value_noise((S, S), 130, rng)
    rgb *= (0.90 + 0.2 * fine[..., None])
    return save_tex_indexed("skyline.png", np.clip(rgb, 0, 1) * 255.0)


def main():
    print("build_textures: generating...")
    gen_asphalt(); gen_pathdirt(); gen_grass(); gen_rock(); gen_stone(); gen_iron(); gen_wood(); gen_bark(); gen_water(); gen_sign(); gen_skyline()
    build_foliage.draw_foliage_atlas(TEX / "foliage.png")
    # manifest
    manifest = {}
    for f in sorted(TEX.glob("*.png")):
        head = f.read_bytes()[:32]
        w = int.from_bytes(head[16:20], "big"); h = int.from_bytes(head[20:24], "big")
        manifest[f.name] = {"width": w, "height": h, "bytes": f.stat().st_size, "color_type": head[25]}
    (TEX / "texture_manifest.json").write_text(json.dumps(manifest, indent=2))
    print(json.dumps(manifest, indent=2))


if __name__ == "__main__":
    main()
