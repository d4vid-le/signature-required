"""Small dependency-free PNG writer + numpy noise helpers (no PIL required)."""
import struct
import zlib
import numpy as np


def _chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def write_rgb_png(path, rgb):
    rgb = np.asarray(rgb, dtype=np.uint8)
    h, w, _ = rgb.shape
    raw = np.empty((h, 1 + w * 3), dtype=np.uint8)
    raw[:, 0] = 0
    raw[:, 1:] = rgb.reshape(h, w * 3)
    data = b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    data += _chunk(b"IDAT", zlib.compress(raw.tobytes(), 9)) + _chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


def write_indexed_png(path, idx, palette, transparent_index=None):
    """idx: HxW uint8, palette: Nx3 uint8."""
    idx = np.asarray(idx, dtype=np.uint8)
    palette = np.asarray(palette, dtype=np.uint8)
    h, w = idx.shape
    raw = np.empty((h, 1 + w), dtype=np.uint8)
    raw[:, 0] = 0
    raw[:, 1:] = idx
    data = b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0))
    data += _chunk(b"PLTE", palette.tobytes())
    if transparent_index is not None:
        data += _chunk(b"tRNS", bytes([255 if i != transparent_index else 0 for i in range(len(palette))]))
    data += _chunk(b"IDAT", zlib.compress(raw.tobytes(), 9)) + _chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(data)


# Uniform 6 x 6 x 6 colour quantisation cube (216 colours) + index 0 reserved for transparency.
def palette_252():
    pal = np.zeros((217, 3), dtype=np.uint8)
    for r in range(6):
        for g in range(6):
            for b in range(6):
                i = 1 + r * 36 + g * 6 + b
                pal[i] = (int(round(r * 255 / 5)), int(round(g * 255 / 5)), int(round(b * 255 / 5)))
    return pal


def quantize252(rgb):
    # Accepts uint8/float 0..255 (all texture generators pass 0..255 values).
    rgb = np.clip(np.asarray(rgb), 0, 255).astype(np.uint16)
    r = (rgb[..., 0] * 5 + 127) // 255
    g = (rgb[..., 1] * 5 + 127) // 255
    b = (rgb[..., 2] * 5 + 127) // 255
    return (1 + r * 36 + g * 6 + b).astype(np.uint8)


def write_quant_png(path, rgb):
    write_indexed_png(path, quantize252(rgb), palette_252(), transparent_index=None)


def value_noise(shape, grid, rng):
    """Periodic bilinear value noise in [0,1]. shape (h,w), grid int or (gy,gx)."""
    h, w = shape
    gy, gx = (grid, grid) if isinstance(grid, int) else grid
    lat = rng.random((gy, gx))
    ys = np.linspace(0, gy, h, endpoint=False)
    xs = np.linspace(0, gx, w, endpoint=False)
    y0 = np.floor(ys).astype(int) % gy
    x0 = np.floor(xs).astype(int) % gx
    y1 = (y0 + 1) % gy
    x1 = (x0 + 1) % gx
    fy = (ys - np.floor(ys))[:, None]
    fx = (xs - np.floor(xs))[None, :]
    fy = fy * fy * (3 - 2 * fy)
    fx = fx * fx * (3 - 2 * fx)
    a = lat[np.ix_(y0, x0)]
    b = lat[np.ix_(y0, x0 + 0)]  # placeholder replaced below
    b = lat[np.ix_(y0, x1)]
    c = lat[np.ix_(y1, x0)]
    d = lat[np.ix_(y1, x1)]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def fbm(shape, base=4, octaves=4, persistence=0.5, rng=None, aspect=1.0):
    if rng is None:
        rng = np.random.default_rng(0)
    acc = np.zeros(shape, dtype=np.float32)
    amp = 1.0
    norm = 0.0
    gx = base
    gy = max(1, int(base * aspect))
    for _ in range(octaves):
        acc += amp * value_noise(shape, (gy, gx), rng).astype(np.float32)
        norm += amp
        amp *= persistence
        gx *= 2
        gy *= 2
    return acc / norm


def height_to_normal_rgb(height, strength=8.0):
    h = height.astype(np.float32)
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * 0.5 * strength
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * 0.5 * strength
    nx = -dx
    ny = -dy
    nz = np.ones_like(h)
    ln = np.sqrt(nx * nx + ny * ny + nz * nz)
    rgb = np.stack([(nx / ln) * 0.5 + 0.5, (ny / ln) * 0.5 + 0.5, (nz / ln) * 0.5 + 0.5], axis=-1)
    return np.clip(rgb * 255.0, 0, 255).astype(np.uint8)


def blend(c0, c1, t):
    c0 = np.asarray(c0, dtype=np.float32)
    c1 = np.asarray(c1, dtype=np.float32)
    t = np.asarray(t, dtype=np.float32)
    if t.ndim == 2:
        t = t[..., None]
    return c0 * (1 - t) + c1 * t
