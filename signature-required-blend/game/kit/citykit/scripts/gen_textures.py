"""Author citykit textures.

- Building facades: crops from the existing CC-BY city building atlases (ny_buildings_set, lenox_brownstones)
- Ramps: procedural steel diamond plate, construction plywood, hazard stripe paint
Run: Blender -b --factory-startup -P scripts/gen_textures.py
"""
import bpy, os, sys, json, struct, math
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
EXPORTS = os.path.abspath(os.path.join(KIT, "..", "..", "exports"))
TEX = os.path.join(KIT, "textures")
os.makedirs(TEX, exist_ok=True)
TMP = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/citykit_tex"
os.makedirs(TMP, exist_ok=True)


def glb_image_bytes(glb_path, name_substr):
    with open(glb_path, "rb") as f:
        f.read(12)
        clen, _ = struct.unpack("<I4s", f.read(8))
        j = json.loads(f.read(clen))
        blen, _ = struct.unpack("<I4s", f.read(8))
        buf = f.read(blen)
    for im in j.get("images", []):
        if name_substr.lower() in (im.get("name", "").lower()):
            bv = j["bufferViews"][im["bufferView"]]
            off = bv.get("byteOffset", 0)
            data = buf[off:off + bv["byteLength"]]
            ext = ".jpg" if "jpeg" in im.get("mimeType", "") else ".png"
            p = os.path.join(TMP, "src_" + name_substr + ext)
            open(p, "wb").write(data)
            return p
    raise RuntimeError("image %s not found in %s" % (name_substr, glb_path))


def load_img(path):
    im = bpy.data.images.load(path)
    w, h = im.size
    a = np.empty(w * h * 4, dtype=np.float32)
    im.pixels.foreach_get(a)
    a = a.reshape(h, w, 4).copy()
    bpy.data.images.remove(im)
    return a  # row 0 = bottom


def save_img(arr, path, quality=None):
    """arr float [h,w,3 or 4] row0=bottom, values 0..1 raw pixel values."""
    h, w = arr.shape[:2]
    if arr.shape[2] == 3:
        arr = np.concatenate([arr, np.ones((h, w, 1), dtype=np.float32)], axis=2)
    arr = np.clip(arr, 0.0, 1.0).astype(np.float32)
    im = bpy.data.images.new("tmp_save", w, h, alpha=False)
    im.colorspace_settings.name = 'sRGB'
    im.pixels.foreach_set(arr.ravel())
    ext = os.path.splitext(path)[1].lower()
    im.filepath_raw = path
    if ext in (".jpg", ".jpeg"):
        im.file_format = 'JPEG'
        bpy.context.scene.render.image_settings.file_format = 'JPEG'
        bpy.context.scene.render.image_settings.quality = int(quality or 88)
    else:
        im.file_format = 'PNG'
    im.save()
    bpy.data.images.remove(im)
    print("saved", os.path.basename(path), w, h, os.path.getsize(path) // 1024, "KB")


def save_normal(height, path, strength=2.0):
    """height [h,w] 0..1 -> OpenGL +Y normal map (green up)."""
    gy, gx = np.gradient(height)
    nx = -gx * strength
    ny = gy * strength   # row index increases upward (row0=bottom) -> +Y up
    nz = np.ones_like(nx)
    l = np.sqrt(nx * nx + ny * ny + nz * nz)
    n = np.stack([nx / l, ny / l, nz / l], axis=2)
    save_img(n * 0.5 + 0.5, path, 90)


def resize_bilinear(arr, w, h):
    sh, sw = arr.shape[:2]
    ys = np.linspace(0, sh - 1, h)
    xs = np.linspace(0, sw - 1, w)
    y0 = np.floor(ys).astype(int); x0 = np.floor(xs).astype(int)
    y1 = np.minimum(y0 + 1, sh - 1); x1 = np.minimum(x0 + 1, sw - 1)
    wy = (ys - y0)[:, None, None]; wx = (xs - x0)[None, :, None]
    a = arr[y0][:, x0] * (1 - wx) + arr[y0][:, x1] * wx
    b = arr[y1][:, x0] * (1 - wx) + arr[y1][:, x1] * wx
    return a * (1 - wy) + b * wy


# ---------------------------------------------------------------------------
# 1. Building facade crops (from existing CC-BY atlases)
# ---------------------------------------------------------------------------
def make_building_textures():
    # ny_buildings_set 1024x1024 diffuse
    src = glb_image_bytes(os.path.join(EXPORTS, "buildings", "ny_buildings_set.glb"), "diffuse")
    a = load_img(src)  # row0 = bottom
    h, w = a.shape[:2]
    # pixel top-down coords -> row0-bottom index: y_bottom = h - y_top
    def crop_topdown(x0, y0, x1, y1):
        return a[h - y1:h - y0, x0:x1].copy()
    # Brick townhouse facade (x 785..1024, y_top 280..1024), flip vertically so cornice is at top
    b = crop_topdown(785, 280, 1024, 1024)[::-1]  # now row0=bottom, cornice top
    # after flip, strip the top 22 px (blue roof/sky sliver) -> keep lower 722 rows
    b = b[:744 - 22]
    b = resize_bilinear(b, 256, 768)
    save_img(b[:, :, :3], os.path.join(TEX, "MAT_Bldg_Facade_Brick_BaseColor.jpg"), 88)
    # Masonry tower facade (x 0..350, y_top 215..1024) - already upright
    m = crop_topdown(0, 215, 350, 1024)
    m = resize_bilinear(m, 384, 888)
    save_img(m[:, :, :3], os.path.join(TEX, "MAT_Bldg_Facade_Masonry_BaseColor.jpg"), 88)
    # Brick wall field from lenox_brownstones baseColor (2048x512): x 0..430 full height
    src2 = glb_image_bytes(os.path.join(EXPORTS, "buildings", "lenox_brownstones.glb"), "baseColor")
    a2 = load_img(src2)
    hh, ww = a2.shape[:2]
    bw = a2[:, 0:430].copy()
    bw = resize_bilinear(bw, 512, 512)
    save_img(bw[:, :, :3], os.path.join(TEX, "MAT_Bldg_BrickWall_BaseColor.jpg"), 88)


# ---------------------------------------------------------------------------
# 2. Procedural noise helpers
# ---------------------------------------------------------------------------
def value_noise(w, h, cells, seed):
    rng = np.random.default_rng(seed)
    g = rng.random((cells + 1, cells + 1)).astype(np.float32)
    ys = np.linspace(0, cells, h, endpoint=False); xs = np.linspace(0, cells, w, endpoint=False)
    y0 = np.floor(ys).astype(int); x0 = np.floor(xs).astype(int)
    y1 = np.minimum(y0 + 1, cells); x1 = np.minimum(x0 + 1, cells)
    fy = (ys - y0)[:, None]; fx = (xs - x0)[None, :]
    fy = fy * fy * (3 - 2 * fy); fx = fx * fx * (3 - 2 * fx)
    a = g[y0][:, x0] * (1 - fx) + g[y0][:, x1] * fx
    b = g[y1][:, x0] * (1 - fx) + g[y1][:, x1] * fx
    return a * (1 - fy) + b * fy


def fbm(w, h, cells, octaves, seed):
    out = np.zeros((h, w), dtype=np.float32)
    amp = 1.0; tot = 0.0
    for o in range(octaves):
        out += amp * value_noise(w, h, cells * (2 ** o), seed + o * 17)
        tot += amp; amp *= 0.5
    return out / tot


def make_steel_deck():
    n = 512
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32) / n  # 0..1, row0=bottom
    # diamond-plate lozenges: 12x12 cells, alternating +-45 deg
    cells = 12
    cu = xx * cells; cv = yy * cells
    ci = np.floor(cu).astype(int); cj = np.floor(cv).astype(int)
    fu = (cu - ci) * 2 - 1; fv = (cv - cj) * 2 - 1
    # local coords inside the unit cell, rotate by 45 in alternating parity
    sgn = np.where((ci + cj) % 2 == 0, 1.0, -1.0)
    ru = (fu * sgn + fv * 0.0)  # placeholder
    # rotate (fu,fv) by sgn*45deg
    c = math.cos(math.pi / 4); s = math.sin(math.pi / 4) * sgn
    rx = fu * c - fv * s; ry = fu * s + fv * c
    # lozenge: ellipse rx^2/a^2 + ry^2/b^2 <= 1  (long along rx)
    a_, b_ = 0.78, 0.26
    d = 1.0 - (rx * rx) / (a_ * a_) - (ry * ry) / (b_ * b_)
    hgt = np.clip(d * 2.4, 0.0, 1.0)
    hgt = hgt * hgt * (3 - 2 * hgt)
    # base grime / brushed variation
    grain = fbm(n, n, 6, 4, 11)
    blot = fbm(n, n, 3, 3, 47)
    height = 0.32 + 0.45 * hgt + 0.10 * (grain - 0.5) + 0.06 * (blot - 0.5)
    # base colour: cold galvanised steel with darker dirt baked in
    steel = np.array([0.43, 0.46, 0.49], dtype=np.float32)
    dark = np.array([0.17, 0.18, 0.19], dtype=np.float32)
    grime = np.clip((blot - 0.45) * 1.3, 0, 1)[..., None]
    base = steel[None, None, :] * (0.72 + 0.28 * hgt[..., None]) + (grain[..., None] - 0.5) * 0.10
    base = base * (1 - 0.45 * grime) + dark[None, None, :] * (0.45 * grime)
    # micro scratches
    rng = np.random.default_rng(5)
    for _ in range(38):
        x0 = rng.integers(0, n); y0 = rng.integers(0, n); ln = rng.integers(20, 120); ang = rng.uniform(0, math.pi)
        for t in range(ln):
            xi = int(x0 + math.cos(ang) * t) % n; yi = int(y0 + math.sin(ang) * t) % n
            base[yi, xi] = np.clip(base[yi, xi] * 1.25 + 0.06, 0, 1)
    save_img(base, os.path.join(TEX, "MAT_Kit_SteelDeck_BaseColor.jpg"), 88)
    save_normal(height, os.path.join(TEX, "MAT_Kit_SteelDeck_Normal.jpg"), strength=3.2)
    rough = np.clip(0.46 + 0.20 * (grain - 0.5) + 0.10 * (1 - hgt) + 0.20 * grime[..., 0], 0.25, 0.85)
    orm = np.stack([np.ones_like(rough), rough, np.full_like(rough, 0.86)], axis=2)
    save_img(orm, os.path.join(TEX, "MAT_Kit_SteelDeck_ORM.jpg"), 88)


def make_plywood():
    n = 512
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32) / n
    # wood grain: stretched noise + sine rings
    g1 = fbm(n, n, 4, 4, 23)
    grain = 0.5 + 0.5 * np.sin((yy * 26.0 + g1 * 5.0) * 2 * math.pi * 0.5 + np.sin(xx * 9.0) * 0.8)
    grain = grain ** 1.6
    fine = fbm(n, n, 8, 3, 71)
    # construction plywood colour: warm tan, darker streaks, worn grey patches
    light = np.array([0.66, 0.50, 0.32], dtype=np.float32)
    dark = np.array([0.40, 0.28, 0.16], dtype=np.float32)
    base = dark[None, None, :] + (light - dark)[None, None, :] * (0.45 + 0.55 * grain[..., None])
    base += (fine[..., None] - 0.5) * 0.10
    # sheet seams: 4 panels (2x2) per tile
    seam = np.zeros((n, n), dtype=np.float32)
    for p in (0.0, 0.5):
        seam += np.exp(-((xx - p) ** 2) / (2 * 0.006 ** 2)) + np.exp(-((yy - p) ** 2) / (2 * 0.006 ** 2))
    seam = np.clip(seam, 0, 1)
    base *= (1 - 0.55 * seam[..., None])
    # worn grey scuffs & grime blotches
    blot = fbm(n, n, 3, 4, 91)
    w = np.clip((blot - 0.56) * 3.0, 0, 1)[..., None]
    base = base * (1 - 0.55 * w) + np.array([0.42, 0.40, 0.36], dtype=np.float32)[None, None, :] * 0.55 * w
    save_img(base, os.path.join(TEX, "MAT_Kit_Plywood_BaseColor.jpg"), 88)
    height = 0.5 + 0.25 * grain + 0.10 * (fine - 0.5) - 0.35 * seam
    save_normal(height, os.path.join(TEX, "MAT_Kit_Plywood_Normal.jpg"), strength=1.6)
    rough = np.clip(0.78 + 0.12 * (fine - 0.5) + 0.08 * (1 - grain), 0.6, 0.95)
    orm = np.stack([np.ones_like(rough), rough, np.zeros_like(rough)], axis=2)
    save_img(orm, os.path.join(TEX, "MAT_Kit_Plywood_ORM.jpg"), 88)


def make_hazard():
    n = 512
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32) / n
    # 45-degree stripes, 8 pairs
    s = (xx + yy) * 8.0
    band = (np.floor(s) % 2).astype(np.float32)
    yellow = np.array([0.92, 0.68, 0.08], dtype=np.float32)
    black = np.array([0.06, 0.06, 0.055], dtype=np.float32)
    base = black[None, None, :] * (1 - band[..., None]) + yellow[None, None, :] * band[..., None]
    # wear, dirt, scratches (keep readable from distance)
    blot = fbm(n, n, 4, 4, 33)
    wear = np.clip((blot - 0.58) * 2.6, 0, 1)[..., None]
    base = base * (1 - 0.45 * wear) + np.array([0.36, 0.33, 0.28], dtype=np.float32)[None, None, :] * 0.45 * wear
    rng = np.random.default_rng(7)
    for _ in range(70):
        x0 = rng.integers(0, n); y0 = rng.integers(0, n); ln = rng.integers(10, 90); ang = rng.uniform(0, math.pi)
        for t in range(ln):
            xi = int(x0 + math.cos(ang) * t) % n; yi = int(y0 + math.sin(ang) * t) % n
            base[yi, xi] = np.clip(base[yi, xi] * 1.18 + 0.04, 0, 1)
    save_img(base, os.path.join(TEX, "MAT_Kit_Hazard_BaseColor.jpg"), 88)


def main():
    make_building_textures()
    make_steel_deck()
    make_plywood()
    make_hazard()
    print("TEXTURES_DONE")


main()
