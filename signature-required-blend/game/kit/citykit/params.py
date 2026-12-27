"""dblab citykit — patch pieces for the Signature Required city (sidewalk patches, building infill, construction ramps/props).

Units: metres, +Z up, forward -Y (local). Road-kit palette materials are reused (MAT_Curb, MAT_Concrete_Sidewalk).
"""

KIT_VERSION = "1.0.0"

# ---------------------------------------------------------------------------
# Palette — names used in GLB material slots (fixed, remapped in UE)
# ---------------------------------------------------------------------------
ROAD_MATS = ["MAT_Concrete_Sidewalk", "MAT_Curb"]          # reused from ../roads (same textures)

TEX_MATS = {
    # name: base / normal / orm files under textures/ ; uv_m = metres per UV tile (tiling projection)
    "MAT_Bldg_Facade_Brick":   {"base": "MAT_Bldg_Facade_Brick_BaseColor.jpg",   "uv_m": None},
    "MAT_Bldg_Facade_Masonry": {"base": "MAT_Bldg_Facade_Masonry_BaseColor.jpg", "uv_m": None},
    "MAT_Bldg_BrickWall":      {"base": "MAT_Bldg_BrickWall_BaseColor.jpg",      "uv_m": None},
    "MAT_Kit_SteelDeck":       {"base": "MAT_Kit_SteelDeck_BaseColor.jpg", "normal": "MAT_Kit_SteelDeck_Normal.jpg",
                                "orm": "MAT_Kit_SteelDeck_ORM.jpg", "uv_m": (2.0, 2.0), "rough": 0.55, "metal": 0.85},
    "MAT_Kit_Plywood":         {"base": "MAT_Kit_Plywood_BaseColor.jpg", "normal": "MAT_Kit_Plywood_Normal.jpg",
                                "orm": "MAT_Kit_Plywood_ORM.jpg", "uv_m": (2.0, 2.0), "rough": 0.82, "metal": 0.0},
    "MAT_Kit_Hazard":          {"base": "MAT_Kit_Hazard_BaseColor.jpg", "uv_m": (1.4, 1.4), "rough": 0.62, "metal": 0.05},
}

FLAT_MATS = {
    # name: (linear RGB base, roughness, metallic)
    "MAT_Bldg_Roof":        ((0.035, 0.037, 0.042), 0.92, 0.0),
    "MAT_Bldg_Cornice":     ((0.14, 0.13, 0.12), 0.86, 0.0),
    "MAT_Kit_YellowSteel":  ((0.74, 0.46, 0.03), 0.46, 0.32),
    "MAT_Kit_DarkSteel":    ((0.045, 0.05, 0.055), 0.50, 0.60),
    "MAT_Kit_OrangePaint":  ((0.78, 0.18, 0.015), 0.56, 0.08),
    "MAT_Kit_WhitePaint":   ((0.80, 0.80, 0.78), 0.58, 0.05),
}

ALL_MATS = ROAD_MATS + list(TEX_MATS) + list(FLAT_MATS)

# Tiling uv scales for road mats reused by patch pieces (matches game/kit/roads/params.py)
ROAD_UV_M = {"MAT_Concrete_Sidewalk": (2.0, 3.0), "MAT_Curb": (2.0, 2.0)}

# ---------------------------------------------------------------------------
# Sidewalk patches
# ---------------------------------------------------------------------------
# Dead-end apron: fills the 1.5 m strip between a 4-way intersection tile edge (12 m) and the cap facade (13.5 m)
# across the full 24 m tile frontage. Local x = -12..12, +y = away from the intersection (toward the facade).
APRON = {
    "x0": -12.0, "x1": 12.0, "y0": -0.05, "y1": 1.50,
    "z_curb": 0.150, "slope": 0.010,          # top = 0.150 + 0.01 * (y + 0.05) m  (0.1495 .. 0.165)
    "hull_z0": -0.10, "hull_top": 0.15,
}
# Generic flat sidewalk patch (fills small gaps; 4 x 2 m, top at sidewalk level)
PATCH = {"w": 4.0, "d": 2.0, "z_top": 0.15, "thick": 0.06}
# Corner pocket slab for two-arm dead-end corners (fills the 1.5 x 1.5 m notch between two aprons);
# top sits 1 mm under the apron curb level so overlapping edges never z-fight.
CORNER_FILL = {"size": 2.0, "z_top": 0.149, "thick": 0.06}

# ---------------------------------------------------------------------------
# Construction ramps / props (rideable: collision top = visual deck plane)
# ---------------------------------------------------------------------------
RAMP = {"w": 3.6, "outer_w": 3.72, "length": 4.2, "rise": 0.90, "deck_t": 0.04, "side_t": 0.06, "lip": 0.45}
DECK = {"w": 4.0, "d": 4.0, "h": 0.90, "slab": 0.06, "border": 0.12, "leg": 0.09, "beam_h": 0.12,
        "rail_h": 0.07, "rail_z": 0.24}
KICKER = {"w": 2.4, "outer_w": 2.5, "length": 2.0, "rise": 0.50, "deck_t": 0.035, "side_t": 0.05,
          "lip": 0.28, "nose": 0.12}
BARRICADE = {"w": 1.8, "h_top": 1.00, "h_bot": 0.44, "board_t": 0.03, "leg": 0.06, "foot": 0.05}
BARREL = {"r_base": 0.32, "r_bot": 0.275, "r_top": 0.245, "h": 1.02, "base_h": 0.10, "n": 12}
CONE = {"base": 0.34, "base_h": 0.032, "r_base": 0.13, "r_top": 0.028, "h": 0.62, "n": 12}

# ---------------------------------------------------------------------------
# Building infill (solid closed blocks: front facade at y = 0 facing -Y, body extends to +y)
# ---------------------------------------------------------------------------
BLDG = {
    "SM_Bldg_Infill_6x12_Brick":    {"w": 5.6,  "d": 12.0, "h": 16.6, "facade": "MAT_Bldg_Facade_Brick",   "bays": 1, "flip_alt": False, "vmax": 1.0},
    "SM_Bldg_Infill_11x12_Brick":   {"w": 11.2, "d": 12.0, "h": 16.6, "facade": "MAT_Bldg_Facade_Brick",   "bays": 2, "flip_alt": False, "vmax": 1.0},
    "SM_Bldg_Infill_16x12_Masonry": {"w": 16.0, "d": 12.0, "h": 36.0, "facade": "MAT_Bldg_Facade_Masonry", "bays": 1, "flip_alt": False, "vmax": 0.97},
    "SM_Bldg_EndCap_24x12_Masonry": {"w": 24.0, "d": 12.0, "h": 28.0, "facade": "MAT_Bldg_Facade_Masonry", "bays": 2, "flip_alt": True,  "vmax": 0.97},
    "SM_Bldg_EndCap_28x12_Brick":   {"w": 28.0, "d": 12.0, "h": 16.6, "facade": "MAT_Bldg_Facade_Brick",   "bays": 5, "flip_alt": False, "vmax": 1.0},
}
PARTYWALL = {"w": 8.0, "h": 16.6, "t": 0.5}

BUDGETS = {
    "sidewalk": 600, "ramp": 500, "prop": 400, "building": 400, "partywall": 100,
}

# Asset registry: name -> category
ASSETS = {
    "SM_Sidewalk_DeadEnd_Apron_24x1_5": "sidewalk",
    "SM_Sidewalk_Patch_4x2": "sidewalk",
    "SM_Sidewalk_CornerFill_2x2": "sidewalk",
    "SM_Kit_Ramp_Construction_3m6": "ramp",
    "SM_Kit_Deck_Construction_4x4": "ramp",
    "SM_Kit_Ramp_Kicker_2m4": "ramp",
    "SM_Kit_Barricade_A": "prop",
    "SM_Kit_Barrel_Construction": "prop",
    "SM_Kit_Cone_Construction": "prop",
    **{k: "building" for k in BLDG},
    "SM_Bldg_PartyWall_8m": "partywall",
}

EXPORT_SUBDIR = {"sidewalk": "sidewalk", "ramp": "ramps", "prop": "ramps", "building": "buildings", "partywall": "buildings"}
