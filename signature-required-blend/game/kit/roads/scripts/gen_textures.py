#!/usr/bin/env python3
"""Generate the six shared tileable road-kit texture sets.

Run with system python3 (needs numpy + macOS sips):
    python3 scripts/gen_textures.py

Outputs to ../textures/ (relative to this script). All maps are <= 1024 px.
BaseColor is sRGB, Normal is OpenGL (+Y up) tangent space, ORM = R:AO G:Roughness B:Metallic.
"""
from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile
import zlib

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
sys.path.insert(0, KIT)
import params  # noqa: E402

OUT = os.path.join(KIT, "textures")


# ---------------------------------------------------------------------------
# IO helpers
# ---------------------------------------------------------------------------
def save_png(path: str, arr: np.ndarray) -> None:
    """Write an 8-bit RGB PNG (arr shape HxWx3, values 0..1, row 0 = top)."""
    a = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
    h, w, _ = a.shape
    raw = b"".join(b"\x00" + a[y].tobytes() for y in range(h))

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def save_jpeg(path: str, arr: np.ndarray, quality: int) -> None:
    """Write an 8-bit RGB JPEG via a temporary PNG + macOS sips."""
    fd, tmp = tempfile.mkstemp(suffix=".png", prefix="roadtex_")
    os.close(fd)
    try:
        save_png(tmp, arr)
        subprocess.run(["/usr/bin/sips", "-s", "format", "jpeg", "-s", "formatOptions", str(int(quality)), tmp, "--out", path],
                       check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)


def save_map(mat: str, kind: str, arr: np.ndarray, quality: int) -> str:
    ext = params.TEXTURE_EXT[mat]
    path = os.path.join(OUT, f"{mat}_{kind}.{ext}")
    if ext == "jpg":
        save_jpeg(path, arr, quality)
    else:
        save_png(path, arr)
    return path


# ---------------------------------------------------------------------------
# Tileable noise helpers (FFT Gaussian blur keeps everything periodic)
# ---------------------------------------------------------------------------
def blur_periodic(a: np.ndarray, sigma: float) -> np.ndarray:
    h, w = a.shape
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-2.0 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))


def norm(a: np.ndarray) -> np.ndarray:
    s = a.std()
    return (a - a.mean()) / (s if s > 1e-9 else 1.0)


def noise(shape, seed, sigma, aniso=1.0):
    """Periodic blurred noise, zero mean / unit std. aniso<1 blurs less along rows (vertical streaks)."""
    rng = np.random.default_rng(seed)
    h, w = shape
    white = rng.standard_normal((h, w))
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-2.0 * (np.pi ** 2) * (sigma ** 2) * ((fx * aniso) ** 2 + (fy * 1.0) ** 2))
    out = np.real(np.fft.ifft2(np.fft.fft2(white) * g))
    return norm(out)


def clamp01(a):
    return np.clip(a, 0.0, 1.0)


def normal_from_height(height: np.ndarray, strength: float) -> np.ndarray:
    """OpenGL tangent-space normal map from a periodic height field (0..1)."""
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 0.5
    dy_row = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 0.5
    nx = -dx * strength
    ny = dy_row * strength          # +Y up in UV = -row direction
    nz = np.ones_like(height)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    return np.stack([nx / ln * 0.5 + 0.5, ny / ln * 0.5 + 0.5, nz / ln * 0.5 + 0.5], axis=-1)


def orm(ao, rough, metal):
    return np.stack([clamp01(ao), clamp01(rough), clamp01(metal)], axis=-1)


def rgb(r, g, b, shape):
    return np.stack([np.full(shape, r), np.full(shape, g), np.full(shape, b)], axis=-1)


# ---------------------------------------------------------------------------
# Material texture generators
# ---------------------------------------------------------------------------
def gen_asphalt():
    S = 1024
    shape = (S, S)
    coarse = noise(shape, 101, 48)
    mid = noise(shape, 102, 10)
    agg = noise(shape, 103, 1.35)
    grain = noise(shape, 104, 0.55)
    # sparse bright aggregate stones
    stones_raw = noise(shape, 105, 1.0) + 0.45 * noise(shape, 106, 3.0)
    stones = np.clip((stones_raw - 1.55) * 1.4, 0.0, 1.0)
    dark_stones = np.clip((-stones_raw - 1.65) * 1.5, 0.0, 1.0)

    g = 0.162 + coarse * 0.012 + mid * 0.012 + agg * 0.034 + grain * 0.018
    g = g + stones * 0.10 - dark_stones * 0.045
    # subtle wheel-polished lighter bands (very low frequency, periodic)
    polish = 0.005 * np.sin(2 * np.pi * (np.arange(S)[None, :] / S) * 2.0 + 0.4)
    g = g + polish
    base = np.stack([g * 0.98, g * 1.0, g * 1.035], axis=-1)

    height = 0.50 + 0.20 * agg + 0.06 * grain + 0.05 * mid + 0.16 * stones - 0.08 * dark_stones
    nm = normal_from_height(clamp01(height), 2.6)

    ao = clamp01(0.86 + 0.10 * norm(agg) * 0.5 + 0.06 * norm(coarse))
    rough = clamp01(0.86 + 0.020 * coarse + 0.022 * grain - 0.055 * stones + 0.018 * agg)
    metal = np.zeros(shape)
    save_map("MAT_Asphalt", "BaseColor", clamp01(base), 82)
    save_map("MAT_Asphalt", "Normal", nm, 80)
    save_map("MAT_Asphalt", "ORM", orm(ao, rough, metal), 80)


def gen_concrete():
    S = 1024
    shape = (S, S)
    yy, xx = np.mgrid[0:S, 0:S].astype(np.float64)
    u = xx / S              # 2.0 m
    v = yy / S              # 3.0 m; row 0 = v 0 in image space
    # Joints: horizontal at v=0 and v=0.5 (every 1.5 m in world Y), vertical at u=0.5 (every 1.0 m in world X).
    # Distance in metres (approx, using local texel size).
    px_u = 2.0 / S
    px_v = 3.0 / S
    dv1 = np.abs(((v + 0.5) % 1.0) - 0.5) * 3.0            # distance to nearest v=0 / 0.5 line (m)
    dv2 = np.abs(v - 0.25) * 3.0
    dv_joint = np.minimum(dv1, dv2)
    du_joint = np.abs(u - 0.5) * 2.0
    du_joint = np.minimum(du_joint, np.abs(u - 1.0) * 2.0)
    half_j = 0.009
    groove_v = np.clip(1.0 - dv_joint / half_j, 0.0, 1.0) ** 1.3
    groove_u = np.clip(1.0 - du_joint / half_j, 0.0, 1.0) ** 1.3
    groove = np.maximum(groove_v, groove_u)
    # chipped / dirt halo around grooves
    halo_v = np.exp(-(dv_joint / 0.045) ** 2)
    halo_u = np.exp(-(du_joint / 0.045) ** 2)
    halo = np.maximum(halo_v, halo_u)

    coarse = noise(shape, 201, 64)
    mottled = noise(shape, 202, 18)
    fine = noise(shape, 203, 2.2)
    pores = np.clip(noise(shape, 204, 0.9) - 1.25, 0.0, 1.0)
    stain = noise(shape, 205, 34)
    # slab tints (2 rows x 2 cols), changes across joints
    row_id = (v >= 0.0) & (v < 0.5)
    row2 = (v >= 0.5) & (v < 1.0)
    col1 = u < 0.5
    tint = np.zeros(shape)
    tint += np.where(row_id, 0.014, -0.012)
    tint += np.where(col1, 0.006, -0.006)
    # slab-level low-frequency tint variation that tiles (use row/col flags only + coarse noise)
    base_v = 0.535 + tint + coarse * 0.015 + mottled * 0.020 + fine * 0.012
    base_v -= np.clip(stain - 0.35, 0, 2) * 0.035          # damp dirt patches
    base_v -= pores * 0.10
    base_v -= groove * 0.30
    base_v -= halo * 0.026 * (0.6 + 0.4 * noise(shape, 206, 5))
    base_v += 0.016 * np.where(row_id, 1.0, 0.0) * 0.0
    r = base_v * 1.00
    g = base_v * 0.985
    b = base_v * 0.955
    base = np.stack([r, g, b], axis=-1)

    height = 0.52 + 0.04 * mottled + 0.035 * fine - 0.08 * pores - 0.55 * groove + 0.015 * coarse
    nm = normal_from_height(clamp01(height), 3.2)

    ao = clamp01(0.94 + 0.04 * norm(mottled) * 0.5 - 0.62 * groove - 0.10 * pores - 0.04 * halo)
    rough = clamp01(0.83 + 0.025 * coarse + 0.025 * mottled + 0.05 * halo + 0.03 * groove)
    metal = np.zeros(shape)
    save_map("MAT_Concrete_Sidewalk", "BaseColor", clamp01(base), 82)
    save_map("MAT_Concrete_Sidewalk", "Normal", nm, 82)
    save_map("MAT_Concrete_Sidewalk", "ORM", orm(ao, rough, metal), 80)


def gen_curb():
    S = 1024
    shape = (S, S)
    coarse = noise(shape, 301, 56)
    mottled = noise(shape, 302, 14)
    fine = noise(shape, 303, 1.8)
    streak = noise(shape, 304, 6.0, aniso=0.12)            # elongated along rows (vertical on curb face)
    pores = np.clip(noise(shape, 305, 0.8) - 1.3, 0, 1)
    chip = np.clip(noise(shape, 306, 4.5) - 1.7, 0, 1)
    g = 0.385 + coarse * 0.03 + mottled * 0.028 + fine * 0.018 + streak * 0.018 - pores * 0.07 - chip * 0.08
    base = np.stack([g * 1.01, g * 0.995, g * 0.955], axis=-1)
    height = 0.52 + 0.10 * mottled + 0.07 * fine - 0.10 * pores - 0.18 * chip + 0.05 * streak
    nm = normal_from_height(clamp01(height), 2.8)
    ao = clamp01(0.93 + 0.04 * norm(coarse) * 0.5 - 0.20 * chip - 0.10 * pores)
    rough = clamp01(0.83 + 0.04 * coarse + 0.04 * mottled + 0.05 * chip - 0.03 * streak)
    metal = np.zeros(shape)
    save_map("MAT_Curb", "BaseColor", clamp01(base), 82)
    save_map("MAT_Curb", "Normal", nm, 82)
    save_map("MAT_Curb", "ORM", orm(ao, rough, metal), 80)


def gen_castiron():
    S = 1024
    shape = (S, S)
    coarse = noise(shape, 401, 42)
    mid = noise(shape, 402, 9)
    pit = noise(shape, 403, 1.4)
    fine = noise(shape, 404, 0.6)
    rust_low = noise(shape, 405, 60) + 0.4 * noise(shape, 406, 18)
    rust_mask = np.clip((rust_low - 0.15) * 1.3, 0.0, 1.0)
    rust_mask *= 0.75 + 0.25 * noise(shape, 407, 6)
    rust_mask = np.clip(rust_mask, 0.0, 1.0)

    base_iron = 0.105 + coarse * 0.018 + mid * 0.022 + pit * 0.016 + fine * 0.008
    iron = np.stack([base_iron * 0.96, base_iron * 1.0, base_iron * 1.08], axis=-1)
    rust_col = np.stack([0.255 + coarse * 0.03, 0.125 + coarse * 0.02, 0.060 + coarse * 0.012], axis=-1)
    base = iron * (1.0 - rust_mask[..., None] * 0.72) + rust_col * rust_mask[..., None] * 0.72
    # edge-worn lighter metal flecks
    fleck = np.clip(noise(shape, 408, 1.6) - 1.8, 0.0, 1.0) * (1.0 - rust_mask)
    base += fleck[..., None] * 0.10

    height = 0.52 + 0.16 * pit + 0.10 * mid + 0.06 * fine + 0.05 * coarse - 0.10 * rust_mask
    nm = normal_from_height(clamp01(height), 2.4)
    ao = clamp01(0.92 + 0.05 * norm(mid) * 0.5 - 0.07 * rust_mask - 0.07 * np.clip(-pit, 0, 2))
    rough = clamp01(0.56 + 0.055 * coarse + 0.035 * mid + 0.20 * rust_mask - 0.08 * fleck)
    metal = clamp01(0.86 - 0.55 * rust_mask)
    save_map("MAT_CastIron_Steel", "BaseColor", clamp01(base), 84)
    save_map("MAT_CastIron_Steel", "Normal", nm, 82)
    save_map("MAT_CastIron_Steel", "ORM", orm(ao, rough, metal), 82)


def gen_paint_white():
    S = 512
    shape = (S, S)
    coarse = noise(shape, 501, 28)
    mottled = noise(shape, 502, 8)
    fine = noise(shape, 503, 1.2)
    scar = np.clip(noise(shape, 504, 3.0) - 1.25, 0.0, 1.0)
    dirt = np.clip(noise(shape, 505, 22) - 0.2, 0.0, 1.5)
    g = 0.845 + coarse * 0.010 + mottled * 0.012 + fine * 0.010 - scar * 0.18 - dirt * 0.035
    base = np.stack([g * 1.0, g * 0.995, g * 0.96], axis=-1)
    height = 0.52 + 0.08 * mottled + 0.06 * fine - 0.22 * scar + 0.03 * coarse
    nm = normal_from_height(clamp01(height), 2.2)
    ao = clamp01(0.95 + 0.03 * norm(coarse) * 0.5 - 0.15 * scar)
    rough = clamp01(0.60 + 0.05 * coarse + 0.04 * mottled + 0.12 * scar + 0.04 * dirt)
    metal = np.zeros(shape)
    save_map("MAT_RoadPaint_White", "BaseColor", clamp01(base), 85)
    save_map("MAT_RoadPaint_White", "Normal", nm, 85)
    save_map("MAT_RoadPaint_White", "ORM", orm(ao, rough, metal), 82)


def gen_paint_green():
    S = 512
    shape = (S, S)
    coarse = noise(shape, 601, 28)
    mottled = noise(shape, 602, 8)
    fine = noise(shape, 603, 1.2)
    scar = np.clip(noise(shape, 604, 2.8) - 1.25, 0.0, 1.0)
    dirt = np.clip(noise(shape, 605, 24) - 0.1, 0.0, 1.6)
    # medium desaturated NYC-style bike-lane green (sRGB)
    r = 0.135 + coarse * 0.010 + mottled * 0.012 + fine * 0.008 - dirt * 0.010 + scar * 0.10
    g = 0.395 + coarse * 0.016 + mottled * 0.018 + fine * 0.010 - dirt * 0.040 + scar * 0.08
    b = 0.255 + coarse * 0.012 + mottled * 0.014 + fine * 0.009 - dirt * 0.020 + scar * 0.07
    base = np.stack([r, g, b], axis=-1)
    height = 0.52 + 0.08 * mottled + 0.06 * fine - 0.22 * scar + 0.03 * coarse
    nm = normal_from_height(clamp01(height), 2.2)
    ao = clamp01(0.95 + 0.03 * norm(coarse) * 0.5 - 0.15 * scar)
    rough = clamp01(0.67 + 0.03 * coarse + 0.03 * mottled + 0.12 * scar + 0.04 * dirt)
    metal = np.zeros(shape)
    save_map("MAT_RoadPaint_Green", "BaseColor", clamp01(base), 85)
    save_map("MAT_RoadPaint_Green", "Normal", nm, 85)
    save_map("MAT_RoadPaint_Green", "ORM", orm(ao, rough, metal), 82)


def main():
    os.makedirs(OUT, exist_ok=True)
    gen_asphalt()
    gen_concrete()
    gen_curb()
    gen_castiron()
    gen_paint_white()
    gen_paint_green()
    total = 0
    for mat in params.MATERIAL_NAMES:
        files = params.texture_files(mat)
        sizes = []
        for key in ("base", "normal", "orm"):
            p = os.path.join(KIT, files[key])
            sz = os.path.getsize(p)
            total += sz
            sizes.append(f"{key}={sz // 1024}KB")
        print(f"{mat}: res={params.TEXTURE_SETS[mat]['res']} " + " ".join(sizes))
    print(f"total texture files: {total / 1024:.1f} KB")


if __name__ == "__main__":
    main()
