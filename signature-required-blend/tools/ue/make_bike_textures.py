#!/usr/bin/env python3
"""Generate the procedural FX textures for the bike FX materials (pure stdlib).

  fx_src/speed_lines.png  - 512x512 radial speed-line mask (white streaks on black, opaque alpha)
                            used by M_SpeedLines (RGB = streak mask, sampled as the opacity).

Run: python3 make_bike_textures.py
"""
import math
import os
import random
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
OUT_DIR = os.path.join(HERE, "fx_src")


def write_png_rgba(path, w, h, rows):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    raw = b"".join(b"\x00" + bytes(row) for row in rows)

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = (b"\x89PNG\r\n\x1a\n"
           + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
           + chunk(b"IDAT", zlib.compress(raw, 9))
           + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(png)
    print("wrote", path)


def make_speed_lines():
    N = 512
    NT = 720
    RMAX = 1.45
    rnd = random.Random(424242)
    grid = [[0.0] * NT for _ in range(N)]

    # radial streaks in polar space: start radius, length, angular width, strength
    for _ in range(190):
        ang = rnd.uniform(0.0, 2.0 * math.pi)
        r0 = rnd.uniform(0.22, 0.95)
        length = rnd.uniform(0.10, 0.38) * (0.6 + 0.6 * r0)
        r1 = min(RMAX - 0.01, r0 + length)
        w = rnd.uniform(0.0025, 0.009) * (0.7 + 0.9 * r0)
        strength = rnd.uniform(0.35, 1.0) * (0.45 + 0.55 * r0)
        half_bins = int(w / (2.0 * math.pi) * NT) + 1
        it_c = int((ang / (2.0 * math.pi)) * NT) % NT
        ir0 = max(0, int(r0 / RMAX * N))
        ir1 = min(N, int(r1 / RMAX * N) + 1)
        for ir in range(ir0, ir1):
            rr = (ir + 0.5) / N * RMAX
            if rr < r0 or rr > r1:
                continue
            u = (rr - r0) / max(1e-6, r1 - r0)
            radial = min(1.0, u / 0.12) * ((1.0 - u) ** 0.6)
            val = strength * radial
            if val <= 0.0:
                continue
            for k in range(-half_bins, half_bins + 1):
                it = (it_c + k) % NT
                d = abs(k) / max(1, half_bins)
                av = max(0.0, 1.0 - d * d) ** 1.5
                v = val * av
                if v > grid[ir][it]:
                    grid[ir][it] = v

    rows = []
    for y in range(N):
        row = bytearray()
        for x in range(N):
            dx = (x + 0.5) / N - 0.5
            dy = (y + 0.5) / N - 0.5
            r = math.sqrt(dx * dx + dy * dy) * 2.0
            m = 0.0
            if r >= 0.16:
                ir = min(N - 1, int(r / RMAX * N))
                a = (math.atan2(dy, dx) % (2.0 * math.pi)) / (2.0 * math.pi)
                it = int(a * NT) % NT
                m = grid[ir][it]
                t = max(0.0, min(1.0, (r - 0.16) / (0.42 - 0.16)))
                m *= t * t * (3.0 - 2.0 * t)   # keep the centre of the screen clear
                m = max(0.0, min(1.0, m))
            v = int(255.0 * m)
            row += bytes((v, v, v, 255))
        rows.append(row)
    write_png_rgba(os.path.join(OUT_DIR, "speed_lines.png"), N, N, rows)


if __name__ == "__main__":
    make_speed_lines()
