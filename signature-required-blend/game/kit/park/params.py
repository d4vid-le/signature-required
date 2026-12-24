"""Signature Required - Park Kit parameters (single source of tunables).

All dimensions are metres. Blender coordinates: +Z up, asset forward = -Y.
GLB export converts to Y-up. No absolute paths; everything is relative to KIT_DIR.
"""
from pathlib import Path

KIT_DIR = Path(__file__).resolve().parent
ROOT = KIT_DIR.parents[2]
EXPORT_DIR = ROOT / "game" / "exports" / "park"
TEX_DIR = KIT_DIR / "textures"
RENDER_DIR = KIT_DIR / "renders"
SPLINE_EXPORT = EXPORT_DIR / "splines" / "park_splines.json"
PLACEMENT_EXPORT = EXPORT_DIR / "placement" / "park_layout.json"
LAYOUT_SRC = KIT_DIR / "park_layout.json"
BLEND_PATH = KIT_DIR / "park_kit.blend"

KIT_NAME = "Park"
SEED = 20261223

# Fixed 12-material palette. Demo assembly excludes SIGN and SKYLINE (Option A).
PALETTE = [
    "MAT_Park_Asphalt",
    "MAT_Park_PathDirt",
    "MAT_Park_Grass",
    "MAT_Park_Rock",
    "MAT_Park_Stone_Block",
    "MAT_Park_Iron",
    "MAT_Park_Wood",
    "MAT_Park_Foliage",
    "MAT_Park_Bark",
    "MAT_Park_Water",
    "MAT_Park_Sign",
    "MAT_Park_Skyline_Card",
]
DEMO_EXCLUDED_MATERIALS = {"MAT_Park_Sign", "MAT_Park_Skyline_Card"}

# material -> texture files, base tile size (m) for UV0, scalar PBR values
MATERIALS = {
    "MAT_Park_Asphalt":      dict(base="asphalt.png", normal=None, tile=3.0, rough=0.82, metal=0.0, vcol=True),
    "MAT_Park_PathDirt":     dict(base="pathdirt.png", normal=None, tile=3.0, rough=0.90, metal=0.0, vcol=False),
    "MAT_Park_Grass":        dict(base="grass.png", normal=None, tile=4.0, rough=0.92, metal=0.0, vcol=True),
    "MAT_Park_Rock":         dict(base="rock.png", normal="rock_n.png", tile=3.0, rough=0.86, metal=0.0, vcol=False),
    "MAT_Park_Stone_Block":  dict(base="stone.png", normal="stone_n.png", tile=3.0, rough=0.84, metal=0.0, vcol=False),
    "MAT_Park_Iron":         dict(base="iron.png", normal=None, tile=2.0, rough=0.50, metal=0.72, vcol=False),
    "MAT_Park_Wood":         dict(base="wood.png", normal=None, tile=1.0, rough=0.78, metal=0.0, vcol=False),
    "MAT_Park_Foliage":      dict(base="foliage.png", normal=None, tile=1.0, rough=0.85, metal=0.0, vcol=False, alpha_clip=True),
    "MAT_Park_Bark":         dict(base="bark.png", normal=None, tile=1.5, rough=0.90, metal=0.0, vcol=False),
    "MAT_Park_Water":        dict(base="water.png", normal="water_n.png", tile=4.0, rough=0.22, metal=0.0, vcol=False),
    "MAT_Park_Sign":         dict(base="sign.png", normal=None, tile=1.0, rough=0.62, metal=0.0, vcol=False),
    "MAT_Park_Skyline_Card": dict(base="skyline.png", normal=None, tile=6.0, rough=0.90, metal=0.0, vcol=False),
}

# Atlas regions (u0, v0, u1, v1) in Blender UV space, origin bottom-left.
IRON_REGIONS = {
    "black": (0.0, 0.0, 0.5, 1.0),    # tileable cast iron
    "white": (0.5, 0.0, 0.75, 1.0),   # chipped cream-white bridge enamel
    "glass": (0.75, 0.0, 1.0, 1.0),   # opaque frosted lantern pane
}
WOOD_REGIONS = {
    "light": (0.0, 0.5, 0.5, 1.0),
    "weathered": (0.5, 0.5, 1.0, 1.0),
    "splitrail": (0.0, 0.0, 0.5, 0.5),
    "boat": (0.5, 0.0, 1.0, 0.5),
}


def _px_region(x0, y0, x1, y1, w=1024, h=1024):
    """Top-left pixel rect -> Blender UV rect (v up)."""
    return (x0 / w, 1.0 - y1 / h, x1 / w, 1.0 - y0 / h)


SIGN_REGIONS = {
    "info_panel":   _px_region(20, 20, 500, 340),
    "blank_cream":  _px_region(520, 20, 740, 300),
    "banner_ramble": _px_region(760, 20, 1000, 500),
    "finger_lake":  _px_region(20, 360, 380, 420),
    "finger_ramble": _px_region(20, 440, 380, 500),
    "finger_bridge": _px_region(20, 520, 380, 580),
    "paint_green":  _px_region(20, 620, 260, 900),
    "paint_red":    _px_region(280, 620, 420, 900),
    "cart_yellow":  _px_region(440, 540, 700, 700),
    "cart_red":     _px_region(440, 720, 700, 800),
    "cart_cream":   _px_region(440, 820, 700, 900),
    "cart_sign":    _px_region(720, 540, 1000, 660),
    "plaque":       _px_region(720, 700, 1000, 820),
}

# Foliage atlas: 2048x2048, 4x4 cells of 512 px, indexed PNG with binary alpha.
# (col, row_from_top) -> name; sub-cells split the 2x2 inside the cell.
FOLIAGE_CELLS = {
    "oak_gold":      (0, 0),
    "oak_amber":     (1, 0),
    "oak_lod1":      (2, 0),
    "elm_olive":     (3, 0),
    "elm_yellow":    (0, 1),
    "elm_lod1":      (1, 1),
    "orn_red":       (2, 1),
    "orn_orange":    (3, 1),
    "orn_lod1":      (0, 2),
    "conifer_dark":  (1, 2),
    "conifer_lit":   (2, 2),
    "conifer_lod1":  (3, 2),
    "dead_twig":     (0, 3),
    "dead_lod1":     (1, 3),
    "bush_2x2":      (2, 3),
    "ground_2x2":    (3, 3),
}


def cell_uv(name):
    """Full cell UV rect in Blender coords."""
    c, r = FOLIAGE_CELLS[name]
    return (c * 0.25, 1.0 - (r + 1) * 0.25, (c + 1) * 0.25, 1.0 - r * 0.25)


def subcell_uv(name, ix, iy):
    """2x2 sub-cell inside a cell. ix=0 left/1 right, iy=0 top/1 bottom."""
    u0, v0, u1, v1 = cell_uv(name)
    w = (u1 - u0) * 0.5
    h = (v1 - v0) * 0.5
    return (u0 + ix * w, v1 - (iy + 1) * h, u0 + (ix + 1) * w, v1 - iy * h)


# Target budgets (visible render triangles, LOD0)
BUDGETS = {
    "SM_Park_Demo_Terrain": 20000,   # combined base terrain+paths+aprons
    "SM_Park_Path_Walk_Str": 400, "SM_Park_Path_Walk_Curve_L": 400, "SM_Park_Path_Walk_Curve_R": 400,
    "SM_Park_Path_Ramble_Str": 400, "SM_Park_Path_Ramble_Curve_L": 400, "SM_Park_Path_Ramble_Curve_R": 400,
    "SM_Park_Junction_Y": 400, "SM_Park_Junction_T": 400,
    "SM_Park_Lamppost_CentralPark_A": 800, "SM_Park_Lamppost_CentralPark_B": 800,
    "SM_Park_Bench_Park_A": 400, "SM_Park_Bench_Park_B": 400,
    "SM_Park_Fence_IronPicket_2m_Str": 80, "SM_Park_Fence_IronPicket_2m_Curve": 80,
    "SM_Park_Fence_IronHoop_2m": 300, "SM_Park_Fence_SplitRail_2m": 240,
    "SM_Park_RetainingWall_Stone_2m_Str": 120, "SM_Park_RetainingWall_Stone_2m_Corner": 120,
    "SM_Park_Bollard": 160, "SM_Park_Sign_Park_Info": 400, "SM_Park_Sign_Direction": 400,
    "SM_Park_TrashCan_Park": 400, "SM_Park_Hydrant_Park": 400,
    "SM_Park_StoneBridge_BowBridge": 9000, "SM_Park_Arch_Stone_Rustic": 3500,
    "SM_Park_Bethesda_Terrace_Arcade": 8000, "SM_Park_StoneCoping_1m": 120, "SM_Park_RockStep_1p8m": 160,
    "SM_Park_Tree_AutumnOak_Large_V1": 2500, "SM_Park_Tree_AutumnOak_Large_V2": 2500,
    "SM_Park_Tree_AutumnOak_Large_V3": 2500, "SM_Park_Tree_AutumnOak_Large_V4": 2500,
    "SM_Park_Tree_Elm_Medium_V1": 2500, "SM_Park_Tree_Elm_Medium_V2": 2500,
    "SM_Park_Tree_Elm_Medium_V3": 2500, "SM_Park_Tree_Elm_Medium_V4": 2500,
    "SM_Park_Tree_Ornamental_Small_V1": 2500, "SM_Park_Tree_Ornamental_Small_V2": 2500,
    "SM_Park_Tree_Ornamental_Small_V3": 2500, "SM_Park_Tree_Ornamental_Small_V4": 2500,
    "SM_Park_Tree_Conifer_V1": 2500, "SM_Park_Tree_Conifer_V2": 2500,
    "SM_Park_Tree_Conifer_V3": 2500, "SM_Park_Tree_Conifer_V4": 2500,
    "SM_Park_Tree_Dead_V1": 2500,
    "SM_Park_Bush_V1": 500, "SM_Park_Bush_V2": 500, "SM_Park_Bush_V3": 500, "SM_Park_Bush_V4": 500,
    "SM_Park_Fern": 120, "SM_Park_GrassTuft_A": 80, "SM_Park_GrassTuft_B": 80, "SM_Park_Reeds": 160,
    "SM_Park_Rock_Schist_01": 1400, "SM_Park_Rock_Schist_02": 1400, "SM_Park_Rock_Schist_03": 1400,
    "SM_Park_Rock_Schist_04": 1400, "SM_Park_Rock_Schist_05": 1400, "SM_Park_Rock_Schist_06": 1400,
    "SM_Park_RockCluster_Ramble": 4500,
    "SM_Park_FallenLog": 300, "SM_Park_LeafLitter_Patch_A": 80, "SM_Park_LeafLitter_Patch_B": 80,
    "SM_Park_LeafLitter_Patch_C": 80, "SM_Park_LeafHeap": 180, "SM_Park_RootHeave": 200,
    "SM_Park_Water_Plane": 64, "SM_Park_Rowboat": 700,
    "SM_Park_ParkWall_Perimeter_4m_A": 400, "SM_Park_ParkWall_Perimeter_4m_B": 500,
    "SM_Park_Park_Gate_Entrance": 1500,
    "SM_Park_Skyline_Card_01": 1500, "SM_Park_Skyline_Card_02": 1500,
    "SM_Park_Skyline_Card_03": 1500, "SM_Park_Skyline_Card_04": 1500,
    "SM_Park_VendorCart_HotDog": 1200,
}

TREE_TRUNK_BUDGET = 900
TREE_LOD0_BUDGET = 2500
HERO_GLBS = {"SM_Park_StoneBridge_BowBridge", "SM_Park_Bethesda_Terrace_Arcade"}
GLB_LIMIT_DEFAULT = 3 * 1024 * 1024
GLB_LIMIT_HERO = 6 * 1024 * 1024
KIT_TRI_LIMIT = 150000
DEMO_TRI_LIMIT = 180000
DEMO_BASE_TRI_LIMIT = 20000

# Demo route definitions are authored in scripts/build_layout.py into park_layout.json.
PATH_STYLE = {
    "drive":  dict(width=5.0, curb=0.0, verge=0.9, color=(0.72, 0.74, 0.78, 1.0)),
    "walk":   dict(width=2.6, curb=0.15, verge=0.75, color=(0.72, 0.74, 0.78, 1.0)),
    "ramble": dict(width=1.8, curb=0.0, verge=0.65, color=(0.88, 0.86, 0.82, 1.0)),
}
SPEED_FACTORS = {"drive": 1.0, "walk": 0.8, "ramble": 0.55}
TARGET_3LAP_SECONDS = 84.0

# Opaque demo lake water patch outline (world XY, CCW) and its local origin.
WATER_ORIGIN = (38.5, -24.5)
WATER_LEVEL_Z = -0.12
WATER_OUTLINE = [
    (24.5, -20.0), (21.0, -25.0), (18.2, -29.2), (14.8, -31.5), (12.3, -35.5), (11.2, -40.5),
    (13.5, -45.2), (18.5, -46.8), (23.2, -45.8), (25.0, -36.0), (26.5, -28.5), (31.0, -33.0),
    (36.0, -35.1), (41.0, -35.5), (46.0, -33.5), (51.0, -29.5), (54.5, -24.2), (54.6, -18.2),
    (51.5, -13.2), (46.0, -9.8), (40.0, -8.6), (34.0, -9.6), (29.0, -12.5), (25.5, -16.5),
]
