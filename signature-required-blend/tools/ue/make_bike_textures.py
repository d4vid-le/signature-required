#!/usr/bin/env python3
"""Generate the procedural FX textures for the bike FX materials (pure stdlib).

  fx_src/speed_lines.png  - 512x512 radial speed-line mask (white streaks on black, opaque alpha)
                            used by M_SpeedLines (RGB = streak mask, sampled as the opacity).
  fx_src/halo_ring.png    - 512x512 legacy halo mask (kept for reference; the live M_Halo is procedural)
  fx_src/SM_HaloHoop.glb  - thin torus hoop mesh (46 cm outer radius, 2.4 cm tube) imported as SM_HaloHoop

Run: python3 make_bike_textures.py
"""
import json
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


def smoothstep(e0, e1, x):
    t = max(0.0, min(1.0, (x - e0) / (e1 - e0)))
    return t * t * (3.0 - 2.0 * t)


def make_halo_ring():
    N = 512
    r_in = 0.64
    r_out = 0.92
    rows = []
    for y in range(N):
        row = bytearray()
        for x in range(N):
            dx = (x + 0.5) / N - 0.5
            dy = (y + 0.5) / N - 0.5
            r = math.sqrt(dx * dx + dy * dy) * 2.0
            ang = math.atan2(dy, dx)
            v = 0.0
            if r_in <= r <= r_out:
                t = (r - r_in) / (r_out - r_in)
                edge = smoothstep(r_in, r_in + 0.04, r) * (1.0 - smoothstep(r_out - 0.04, r_out, r))
                # marbled, brushed strokes running around the band (like hand-painted gold)
                s1 = 0.5 + 0.5 * math.sin(ang * 6.0 + t * 10.0 + 1.4 * math.sin(ang * 3.0 + 0.6))
                s2 = 0.5 + 0.5 * math.sin(ang * 11.0 - t * 16.0 + 1.9 * math.sin(ang * 2.0 + 1.7) + 0.8)
                s3 = 0.5 + 0.5 * math.sin(ang * 3.0 + t * 5.0 + 2.4 * math.sin(ang * 5.0 + 2.1))
                patt = 0.45 * s1 + 0.33 * s2 + 0.22 * s3
                rim = math.exp(-((t - 0.13) / 0.09) ** 2) + math.exp(-((t - 0.87) / 0.08) ** 2)
                body = edge * (0.30 + 0.62 * (patt ** 1.5) + 0.20 * min(1.0, rim))
                v = max(v, max(0.0, min(1.0, body)))
            # soft outer / inner halo glow
            if r >= r_out - 0.02:
                v = max(v, 0.22 * math.exp(-((r - r_out) / 0.055) ** 2))
            if r <= r_in + 0.02:
                v = max(v, 0.10 * math.exp(-((r - r_in) / 0.07) ** 2))
            # fade anything near the square corners
            v *= 1.0 - smoothstep(1.14, 1.38, r)
            vv = int(255.0 * max(0.0, min(1.0, v)))
            row += bytes((vv, vv, vv, 255))
        rows.append(row)
    write_png_rgba(os.path.join(OUT_DIR, "halo_ring.png"), N, N, rows)


def make_halo_hoop_glb():
    """Thin torus hoop (glTF, Y-up metres) -> UE imports as a Z-up XY-plane ring.

    Outer radius 46 cm (the old quad mask reached 0.92 of its 50 cm half-size) and a 2.4 cm tube:
    roughly a quarter of the old band's width. UV.x runs around the big circle, UV.y around the
    tube, so the unlit core material can render a metallic gradient and orbit tracers without
    any textures.
    """
    major, minor = 64, 8
    radius, tube = 0.46, 0.024
    positions, uvs, indices = [], [], []
    # Duplicate the closing column (i == major, u == 1) so the UV does not interpolate backwards
    # across the seam; without it the unlit material draws a bright stripe at the top of the hoop.
    for i in range(major + 1):
        theta = 2.0 * math.pi * (i % major) / major
        ct, st = math.cos(theta), math.sin(theta)
        for j in range(minor):
            phi = 2.0 * math.pi * j / minor
            cp, sp = math.cos(phi), math.sin(phi)
            # glTF is Y-up: build the ring in XZ so Unreal's importer lands it in local XY.
            positions.append(((radius + tube * cp) * ct, tube * sp, (radius + tube * cp) * st))
            uvs.append((i / major, j / minor))
    for i in range(major):
        i1 = i + 1
        for j in range(minor):
            j1 = (j + 1) % minor
            a = i * minor + j
            b = i1 * minor + j
            c = i1 * minor + j1
            d = i * minor + j1
            indices += [a, d, c, a, c, b]

    pos_bytes = b"".join(struct.pack("<3f", *p) for p in positions)
    uv_bytes = b"".join(struct.pack("<2f", *t) for t in uvs)
    idx_bytes = struct.pack("<%dH" % len(indices), *indices)
    blob = bytearray()
    views = []
    for data, target in ((pos_bytes, 34962), (uv_bytes, 34962), (idx_bytes, 34963)):
        while len(blob) % 4:
            blob.append(0)
        views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data), "target": target})
        blob += data
    while len(blob) % 4:
        blob.append(0)

    xs, ys, zs = zip(*positions)
    gltf = {
        "asset": {"version": "2.0", "generator": "signature-required/make_bike_textures.py"},
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "HaloHoop", "mesh": 0}],
        "meshes": [{"name": "HaloHoop", "primitives": [{
            "attributes": {"POSITION": 0, "TEXCOORD_0": 1}, "indices": 2, "mode": 4}]}],
        "buffers": [{"byteLength": len(blob)}],
        "bufferViews": views,
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": len(positions), "type": "VEC3",
             "min": [min(xs), min(ys), min(zs)], "max": [max(xs), max(ys), max(zs)]},
            {"bufferView": 1, "componentType": 5126, "count": len(uvs), "type": "VEC2"},
            {"bufferView": 2, "componentType": 5123, "count": len(indices), "type": "SCALAR"},
        ],
    }
    json_bytes = json.dumps(gltf, separators=(",", ":")).encode("utf-8")
    while len(json_bytes) % 4:
        json_bytes += b" "
    total = 12 + 8 + len(json_bytes) + 8 + len(blob)
    path = os.path.join(OUT_DIR, "SM_HaloHoop.glb")
    os.makedirs(OUT_DIR, exist_ok=True)
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"glTF", 2, total))
        f.write(struct.pack("<I4s", len(json_bytes), b"JSON"))
        f.write(json_bytes)
        f.write(struct.pack("<I4s", len(blob), b"BIN\x00"))
        f.write(bytes(blob))
    print("wrote", path)


if __name__ == "__main__":
    make_speed_lines()
    make_halo_hoop_glb()
    make_halo_ring()
