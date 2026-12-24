"""dblab procedural road kit - single source of truth.

Pure Python (no bpy). Imported by the mesh builder, spline exporter and QA.
Units: metres. Tile-local axes: forward = -Y, up = +Z, rider right = -X.
Origin: ground centre of the tile, z = 0 is the road surface.
"""
from __future__ import annotations

import math

KIT_NAME = "dblab-road-kit"
KIT_VERSION = "1.1.0"
UNITS = "meters"
FORWARD = "-Y"
UP = "+Z"
RIDER_RIGHT = "-X"

# ---------------------------------------------------------------------------
# Cross-section (canonical N-S orientation)
# ---------------------------------------------------------------------------
ROAD_WIDTH = 12.0
HALF_ROAD = 6.0
TILE_LEN = 24.0
HALF_LEN = 12.0
SIDEWALK_WIDTH = 4.0
BUILDING_HALF = 10.0
CORNER_SIZE = 4.0
INTERSECTION_SIZE = 24.0

CURB_H = 0.15
CURB_TOP_W = 0.15
CURB_BEVEL = 0.03
CURB_FACE_TOP_Z = 0.12          # vertical face height before the bevel
BEVEL_Z = CURB_H                # bevel ends on the curb top at z = 0.15
SIDEWALK_Z0 = 0.15              # sidewalk height at the curb inner edge
SIDEWALK_SLOPE = 0.01           # 1% cross-slope toward the curb
SIDEWALK_Z1 = SIDEWALK_Z0 + SIDEWALK_SLOPE * (SIDEWALK_WIDTH - CURB_TOP_W)  # 0.1885

# Curb return + corner ramp (sidewalk corner local coords, x/y in [-2, 2]).
CORNER_CENTER = (0.5, 0.5)
CORNER_R = 2.5
CORNER_INNER_R = 2.35           # curb top inner radius
CORNER_BEVEL_R = 2.47           # bevel meets curb top at z = 0.15
CORNER_CURB_INNER = -1.85       # straight curb inner line (x=-1.85 / y=-1.85)
RAMP_HALF_ANGLE_DEG = 22.0      # chord half-angle on the 2.5 m return
RAMP_RUN = 1.8
RAMP_ARC_START_DEG = 180.0 + 45.0 - RAMP_HALF_ANGLE_DEG   # 203 deg (P1, left)
RAMP_ARC_END_DEG = 270.0 - 45.0 + RAMP_HALF_ANGLE_DEG     # 247 deg (P2, right)
RAMP_TOPDIR = (math.sqrt(0.5), math.sqrt(0.5))            # from chord toward NE (sidewalk)

# ---------------------------------------------------------------------------
# Lanes
# ---------------------------------------------------------------------------
LANES = [
    {"id": "bike", "x": -4.9, "x_min": -6.0, "x_max": -3.8, "width": 2.2, "direction": "forward", "kind": "lane"},
    {"id": "car1", "x": -1.4, "x_min": -3.0, "x_max": 0.2, "width": 3.2, "direction": "forward", "kind": "lane"},
    {"id": "car2", "x": 1.8, "x_min": 0.2, "x_max": 3.4, "width": 3.2, "direction": "forward", "kind": "lane"},
    {"id": "parking", "x": 4.7, "x_min": 3.4, "x_max": 6.0, "width": 2.6, "direction": "forward", "kind": "parking"},
]
LANE_BY_ID = {lane["id"]: lane for lane in LANES}
LANE_IDS = [lane["id"] for lane in LANES]

BUFFER = {"x_min": -3.8, "x_max": -3.0, "x": -3.4, "width": 0.8}

# E-W road is the canonical section rotated -90 deg (westbound, forward = -X).
# (x_ns, y_ns) -> (y_ns, -x_ns); lane offsets map to y = -x.
def ew_lane_y(lane_id: str) -> float:
    return -LANE_BY_ID[lane_id]["x"]


# ---------------------------------------------------------------------------
# Paint geometry (canonical N-S coordinates). Paint never touches a tile edge.
# ---------------------------------------------------------------------------
PAINT_MARGIN = 0.10
PAINT_Z = 0.002                 # paint on asphalt / green field
PAINT_OVER_GREEN_Z = 0.004      # white paint that must sit on top of green (bike glyph)

# Bike lane: green field between two white edge lines.
BIKE_EDGE_CURB = (-5.98, -5.88)
BIKE_GREEN_X = (-5.88, -3.90)
BIKE_EDGE_BUFFER = (-3.90, -3.80)
BIKE_PAINT_Y = (-HALF_LEN + PAINT_MARGIN, HALF_LEN - PAINT_MARGIN)

# Buffer hatch between bike lane and car lane 1.
BUFFER_HATCH_X = (-3.74, -3.06)
BUFFER_HATCH_WIDTH = 0.10       # perpendicular stripe width
BUFFER_HATCH_PITCH = 1.2
BUFFER_DASH_PITCH = 1.5
BUFFER_DASH_ACTIVE = 0.75       # active fraction of each 1.5 m dash period (variant B)
BUFFER_DASH_PHASE = -HALF_LEN

# Car lane divider (3 m dash / 9 m gap, two complete cycles per 24 m tile).
CAR_DIVIDER_X = 0.20
CAR_DIVIDER_W = 0.12
CAR_DASH_LEN = 3.0
CAR_GAP_LEN = 9.0
CAR_DASH_SEGMENTS = [(-11.0, -8.0), (1.0, 4.0)]     # 1 m margins, period 12 m

# Variant B: double-white centre line, no-parking hatch.
B_DOUBLE_LINES = [(0.05, 0.15), (0.25, 0.35)]       # 2 x 0.10 m lines, 0.10 m gap, centre 0.20
B_NO_PARKING_HATCH_X = (3.55, 3.95)
B_NO_PARKING_HATCH_WIDTH = 0.08
B_NO_PARKING_HATCH_PITCH = 0.90

PARKING_LINE_X = 3.40
PARKING_LINE_W = 0.10
PARKING_PAINT_Y = (-HALF_LEN + PAINT_MARGIN, HALF_LEN - PAINT_MARGIN)

# Painted bike glyph on the green field.
GLYPH_CENTER = (-4.89, 0.0)
GLYPH_WHEEL_R = 0.23
GLYPH_WHEEL_STROKE = 0.060
GLYPH_WHEEL_DY = 0.50
GLYPH_STROKE = 0.055
GLYPH_SEGMENTS = 14

# Crosswalk tile: zebra at the S (intersection) end + stop bar upstream of it.
CROSSWALK_Y = (-11.6, -7.6)      # 4 m long bars
CROSSWALK_X_MARGIN = 0.30
CROSSWALK_BAR_W = 0.60
CROSSWALK_BAR_GAP = 0.60
CROSSWALK_BARS = 10             # 10*0.6 + 9*0.6 = 11.4 m, 0.30 m margins
CROSSWALK_X_START = -5.7
CROSSWALK_TILE_GREEN_END_Y = -6.4
CROSSWALK_TILE_BUFFER_END_Y = -6.2
STOP_BAR_Y = (-7.1, -6.7)        # 0.4 m wide, 0.5 m upstream of the zebra
STOP_BAR_X = (-3.0, 3.4)         # spans car1 + car2 only

# Intersection markings.
INTERSECTION_CROSSWALKS = {
    # arm: (axis of bars' width, bar length along traffic, road span for bars, stop bar rect or None)
    "N": {"bars": 10, "bar_w": 0.6, "bar_len": 4.0, "bar_start": -5.7, "bar_span": (-11.0, -7.0),
          "stop_bar": (-3.0, 3.4, 11.1, 11.5)},
    "S": {"bars": 10, "bar_w": 0.6, "bar_len": 4.0, "bar_start": -5.7, "bar_span": (-11.0, -7.0),
          "stop_bar": None},
    "W": {"bars": 10, "bar_w": 0.6, "bar_len": 4.0, "bar_start": -5.7, "bar_span": (-11.0, -7.0),
          "stop_bar": None},
    "E": {"bars": 10, "bar_w": 0.6, "bar_len": 4.0, "bar_start": -5.7, "bar_span": (-11.0, -7.0),
          "stop_bar": (-3.4, 3.0, 11.1, 11.5)},
}
# Explicit rectangles (x0, x1, y0, y1) for the four crosswalks + stop bars.
def _zebra_rect_ns(y0, y1):
    """N/S arm crosswalk: bars are narrow in X (0.6 m), 4 m long in Y."""
    rects = []
    for k in range(CROSSWALK_BARS):
        bx0 = CROSSWALK_X_START + k * (CROSSWALK_BAR_W + CROSSWALK_BAR_GAP)
        rects.append((bx0, bx0 + CROSSWALK_BAR_W, y0, y1))
    return rects


def _zebra_rect_ew(x0, x1):
    """E/W arm crosswalk: bars are narrow in Y (0.6 m), 4 m long in X."""
    rects = []
    for k in range(CROSSWALK_BARS):
        by0 = CROSSWALK_X_START + k * (CROSSWALK_BAR_W + CROSSWALK_BAR_GAP)
        rects.append((x0, x1, by0, by0 + CROSSWALK_BAR_W))
    return rects

INTERSECTION_PAINT_RECTS = []
# N and S crosswalks.
INTERSECTION_PAINT_RECTS += _zebra_rect_ns(6.6, 10.6)
INTERSECTION_PAINT_RECTS += _zebra_rect_ns(-10.6, -6.6)
# E and W crosswalks.
INTERSECTION_PAINT_RECTS += _zebra_rect_ew(6.6, 10.6)
INTERSECTION_PAINT_RECTS += _zebra_rect_ew(-10.6, -6.6)
# Stop bars on incoming arms only: N approach and E approach (E-W is westbound).
INTERSECTION_PAINT_RECTS.append((-3.0, 3.4, 11.05, 11.45))
INTERSECTION_PAINT_RECTS.append((11.05, 11.45, -3.4, 3.0))

# ---------------------------------------------------------------------------
# Corner ramp helpers (sidewalk-corner local coordinates)
# ---------------------------------------------------------------------------
def corner_pt(angle_deg: float, radius: float) -> tuple[float, float]:
    a = math.radians(angle_deg)
    return (CORNER_CENTER[0] + radius * math.cos(a), CORNER_CENTER[1] + radius * math.sin(a))

RAMP_P1 = corner_pt(RAMP_ARC_START_DEG, CORNER_R)
RAMP_P2 = corner_pt(RAMP_ARC_END_DEG, CORNER_R)
RAMP_Q1 = (RAMP_P1[0] + RAMP_RUN * RAMP_TOPDIR[0], RAMP_P1[1] + RAMP_RUN * RAMP_TOPDIR[1])
RAMP_Q2 = (RAMP_P2[0] + RAMP_RUN * RAMP_TOPDIR[0], RAMP_P2[1] + RAMP_RUN * RAMP_TOPDIR[1])
RAMP_TOP_MID = ((RAMP_Q1[0] + RAMP_Q2[0]) * 0.5, (RAMP_Q1[1] + RAMP_Q2[1]) * 0.5)


def corner_surface_z(x: float, y: float) -> float:
    """Sidewalk height in sidewalk-corner local coords (valley along x==y)."""
    u = max(0.0, x - CORNER_CURB_INNER)
    v = max(0.0, y - CORNER_CURB_INNER)
    return SIDEWALK_Z0 + SIDEWALK_SLOPE * min(u, v)


RAMP_Z_TOP = corner_surface_z(*RAMP_TOP_MID)
RAMP_HULL_Z_TOP = round(0.5 * (corner_surface_z(*RAMP_Q1) + RAMP_Z_TOP), 5)


def straight_sidewalk_z(distance_from_curb_inner: float) -> float:
    """Sidewalk height for a straight strip: distance is measured from the curb top inner edge."""
    return SIDEWALK_Z0 + SIDEWALK_SLOPE * max(0.0, min(distance_from_curb_inner, SIDEWALK_WIDTH - CURB_TOP_W))


# ---------------------------------------------------------------------------
# Splines: lane centre lines and intersection turning arcs
# ---------------------------------------------------------------------------
def sample_circular_arc(center, radius, start_deg, end_deg, ccw=True, n=16):
    """Sample an arc. Angles are standard math degrees; end_deg may be less than start_deg for clockwise."""
    pts = []
    if ccw:
        span = end_deg - start_deg
        if span < 0:
            span += 360.0
    else:
        span = end_deg - start_deg
        if span > 0:
            span -= 360.0
    for i in range(n + 1):
        a = math.radians(start_deg + span * i / n)
        pts.append((center[0] + radius * math.cos(a), center[1] + radius * math.sin(a)))
    return pts


def _round_polyline(points, nd=4):
    return [[round(float(x), nd), round(float(y), nd)] for x, y in points]


def build_turn_arcs():
    """Intersection turn/through arcs for the N approach (southbound).

    E-W road is one-way westbound: N->W right turns and N->S through paths flow with
    traffic; N->E left turns exit against the one-way and are tagged flow='counter'.
    """
    arcs = {}
    # Through paths: straight lane centres from N edge to S edge.
    for lane_id in ("car1", "car2"):
        x = LANE_BY_ID[lane_id]["x"]
        arcs[lane_id] = {
            "through": {"from": "N", "to": "S", "flow": "with", "polyline": _round_polyline([(x, HALF_LEN), (x, -HALF_LEN)])}
        }
    bx = LANE_BY_ID["bike"]["x"]
    arcs["bike"] = {
        "through": {"from": "N", "to": "S", "flow": "with", "polyline": _round_polyline([(bx, HALF_LEN), (bx, -HALF_LEN)])}
    }

    def turn_path(x0, y_edge_in, y_exit, edge_x_out, center, radius, start_deg, end_deg, ccw, flow, from_e="N", to_e="W"):
        start = (center[0] + radius * math.cos(math.radians(start_deg)),
                 center[1] + radius * math.sin(math.radians(start_deg)))
        pts = []
        # lead-in from the N edge to the arc start
        if abs(start[1] - y_edge_in) > 1e-9:
            pts.append((x0, y_edge_in))
        arc = sample_circular_arc(center, radius, start_deg, end_deg, ccw=ccw, n=16)
        if not pts or (abs(pts[-1][0] - arc[0][0]) + abs(pts[-1][1] - arc[0][1])) > 1e-9:
            pts.extend(arc)
        else:
            pts.extend(arc[1:])
        # lead-out to the exit edge
        last = pts[-1]
        if abs(last[0] - edge_x_out) > 1e-9:
            pts.append((edge_x_out, y_exit))
        return {"from": from_e, "to": to_e, "flow": flow, "center": [round(center[0], 4), round(center[1], 4)],
                "radius": round(radius, 4), "polyline": _round_polyline(pts)}

    # car1 right: N approach x=-1.4 -> W exit car1 lane y=+1.4. centre (-6.4, 6.4), r=5.0, 0 -> -90 cw.
    arcs["car1"]["right"] = turn_path(-1.4, HALF_LEN, 1.4, -HALF_LEN, (-6.4, 6.4), 5.0, 0.0, -90.0, False, "with", "N", "W")
    # car1 left: N approach -> E exit car1 lane y=+1.4. centre (4.2, 7.0), r=5.6, 180 -> 270 ccw.
    arcs["car1"]["left"] = turn_path(-1.4, HALF_LEN, 1.4, HALF_LEN, (4.2, 7.0), 5.6, 180.0, 270.0, True, "counter", "N", "E")
    # car2 right: x=+1.8 -> W exit car2 lane y=-1.8. centre (-5.2, 5.2), r=7.0, 0 -> -90 cw.
    arcs["car2"]["right"] = turn_path(1.8, HALF_LEN, -1.8, -HALF_LEN, (-5.2, 5.2), 7.0, 0.0, -90.0, False, "with", "N", "W")
    # car2 left: x=+1.8 -> E exit car2 lane y=-1.8. centre (8.2, 4.6), r=6.4, 180 -> 270 ccw.
    arcs["car2"]["left"] = turn_path(1.8, HALF_LEN, -1.8, HALF_LEN, (8.2, 4.6), 6.4, 180.0, 270.0, True, "counter", "N", "E")
    # bike right: x=-4.9 -> W exit bike lane y=+4.9. band centre (-8.4, 8.4), r=3.5, 0 -> -90 cw.
    arcs["bike"]["right"] = turn_path(-4.9, HALF_LEN, 4.9, -HALF_LEN, (-8.4, 8.4), 3.5, 0.0, -90.0, False, "with", "N", "W")
    return arcs


TURN_ARCS = build_turn_arcs()


def build_t_turn_arcs():
    """T-intersection (arms N, E, W; south closed): E->W through + N->W right / N->E left."""
    out = {}
    for lane_id in ("car1", "car2"):
        y = ew_lane_y(lane_id)
        out[lane_id] = {
            "through": {"from": "E", "to": "W", "flow": "with", "polyline": _round_polyline([(HALF_LEN, y), (-HALF_LEN, y)])},
            "right": TURN_ARCS[lane_id]["right"],
            "left": TURN_ARCS[lane_id]["left"],
        }
    yb = ew_lane_y("bike")
    out["bike"] = {
        "through": {"from": "E", "to": "W", "flow": "with", "polyline": _round_polyline([(HALF_LEN, yb), (-HALF_LEN, yb)])},
        "right": TURN_ARCS["bike"]["right"],
    }
    return out


TURN_ARCS_T = build_t_turn_arcs()

# Straight-tile splines (through lane centres).
STRAIGHT_SPLINES = {
    lane_id: _round_polyline([(LANE_BY_ID[lane_id]["x"], HALF_LEN), (LANE_BY_ID[lane_id]["x"], -HALF_LEN)])
    for lane_id in LANE_IDS
}

# ---------------------------------------------------------------------------
# Tiles, budgets, material palette and texture sets
# ---------------------------------------------------------------------------
MATERIAL_NAMES = [
    "MAT_Asphalt",
    "MAT_RoadPaint_White",
    "MAT_RoadPaint_Green",
    "MAT_Concrete_Sidewalk",
    "MAT_Curb",
    "MAT_CastIron_Steel",
]

# Shared texture sets (source maps under kit/textures/).
# name: (base_px, normal_px, orm_px, uv_meters_x, uv_meters_y, base_srgb_mean_approx)
TEXTURE_SETS = {
    "MAT_Asphalt": {"res": 1024, "uv_m": (2.0, 2.0), "density": (512.0, 512.0), "px_per_m": 512.0},
    "MAT_RoadPaint_White": {"res": 512, "uv_m": (2.0, 2.0), "density": (256.0, 256.0), "px_per_m": 256.0},
    "MAT_RoadPaint_Green": {"res": 512, "uv_m": (2.0, 2.0), "density": (256.0, 256.0), "px_per_m": 256.0},
    "MAT_Concrete_Sidewalk": {"res": 1024, "uv_m": (2.0, 3.0), "density": (512.0, 341.333), "px_per_m": 341.333},
    "MAT_Curb": {"res": 1024, "uv_m": (2.0, 2.0), "density": (512.0, 512.0), "px_per_m": 512.0},
    "MAT_CastIron_Steel": {"res": 1024, "uv_m": (2.0, 2.0), "density": (512.0, 512.0), "px_per_m": 512.0},
}

# Texture files: all six shared sets use JPEG (small GLB payloads; flat paint compresses cleanly).
TEXTURE_EXT = {
    "MAT_Asphalt": "jpg",
    "MAT_Concrete_Sidewalk": "jpg",
    "MAT_Curb": "jpg",
    "MAT_CastIron_Steel": "jpg",
    "MAT_RoadPaint_White": "jpg",
    "MAT_RoadPaint_Green": "jpg",
}


def texture_files(mat_name: str) -> dict:
    ext = TEXTURE_EXT[mat_name]
    return {
        "base": f"textures/{mat_name}_BaseColor.{ext}",
        "normal": f"textures/{mat_name}_Normal.{ext}",
        "orm": f"textures/{mat_name}_ORM.{ext}",
    }


BUDGETS = {
    "straight": 2500,
    "crosswalk": 3000,
    "intersection": 5000,
    "tintersection": 5000,
    "sidewalk": 1200,
    "prop": 800,
}

# GLB limits
MAX_MATERIAL_SLOTS = 3
MAX_GLB_BYTES = 2_500_000
MAX_TEXTURE_PX = 1024
BOUNDARY_TOL_M = 1e-5

# Tile registry. "footprint" is the visual/collision XY bounds, z_max is the visual max height.
TILE_SPECS = {
    "SM_Road_Straight_12x24_A": {
        "kind": "straight", "category": "road", "budget_key": "straight", "optional": False,
        "footprint": (-6.0, 6.0, -12.0, 12.0), "nominal": "12x24", "z_max": 0.004,
        "mats": ["MAT_Asphalt", "MAT_RoadPaint_White", "MAT_RoadPaint_Green"],
        "desc": "Straight 12x24: full 12 m carriageway, lane dashes, buffer hatch, green bike lane, bike glyph.",
    },
    "SM_Road_Straight_12x24_B": {
        "kind": "straight", "category": "road", "budget_key": "straight", "optional": False,
        "footprint": (-6.0, 6.0, -12.0, 12.0), "nominal": "12x24", "z_max": 0.004,
        "mats": ["MAT_Asphalt", "MAT_RoadPaint_White", "MAT_RoadPaint_Green"],
        "desc": "Straight 12x24 variant: double-white centre line, no-parking hatch, dashed bike buffer, green bike lane + glyph.",
    },
    "SM_Road_Crosswalk_12x24": {
        "kind": "crosswalk", "category": "road", "budget_key": "crosswalk", "optional": False,
        "footprint": (-6.0, 6.0, -12.0, 12.0), "nominal": "12x24", "z_max": 0.004,
        "mats": ["MAT_Asphalt", "MAT_RoadPaint_White", "MAT_RoadPaint_Green"],
        "desc": "Straight 12x24 with 4 m zebra crosswalk at S end, stop bar upstream, green bike lane interrupted.",
    },
    "SM_Road_Intersection_24x24": {
        "kind": "intersection", "category": "road", "budget_key": "intersection", "optional": False,
        "footprint": (-12.0, 12.0, -12.0, 12.0), "nominal": "24x24", "z_max": 0.20,
        "mats": ["MAT_Asphalt", "MAT_RoadPaint_White", "MAT_Concrete_Sidewalk"],
        "desc": "4-way intersection: one-way N-S southbound and E-W westbound, four corner quadrants, 2.5 m curb returns, ramps, tactile domes, crosswalks and stop bars.",
    },
    "SM_Road_TIntersection_24x24": {
        "kind": "tintersection", "category": "road", "budget_key": "tintersection", "optional": True,
        "footprint": (-12.0, 12.0, -10.0, 12.0), "nominal": "24x22", "z_max": 0.20,
        "mats": ["MAT_Asphalt", "MAT_RoadPaint_White", "MAT_Concrete_Sidewalk"],
        "desc": "Optional T-intersection: N arm meets E-W road; two corner quadrants + continuous south sidewalk band.",
    },
    "SM_Sidewalk_Straight_4x24": {
        "kind": "sidewalk_straight", "category": "sidewalk", "budget_key": "sidewalk", "optional": False,
        "footprint": (-2.0, 2.0, -12.0, 12.0), "nominal": "4x24", "z_max": 0.1885,
        "mats": ["MAT_Concrete_Sidewalk", "MAT_Curb"],
        "desc": "4x24 sidewalk + curb strip; local curb on -X; 1.5 m expansion joints in concrete material; 1% cross-slope.",
    },
    "SM_Sidewalk_Corner_4x4": {
        "kind": "sidewalk_corner", "category": "sidewalk", "budget_key": "sidewalk", "optional": False,
        "footprint": (-2.0, 2.0, -2.0, 2.0), "nominal": "4x4", "z_max": 0.20,
        "mats": ["MAT_Concrete_Sidewalk", "MAT_Curb"],
        "desc": "L-shaped corner sidewalk with 2.5 m curb return, ramp and tactile strip; local road-facing edges -X and -Y.",
    },
    "SM_Manhole_Cover_A": {
        "kind": "manhole", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-0.41, 0.41, -0.41, 0.41), "nominal": "0.82 m dia", "z_max": 0.038,
        "mats": ["MAT_CastIron_Steel"],
        "desc": "0.82 m lathe manhole cover, waffle lug pattern, 3.6 cm relief, flush collision top z=0.",
    },
    "SM_Manhole_Cover_B": {
        "kind": "manhole", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-0.41, 0.41, -0.41, 0.41), "nominal": "0.82 m dia", "z_max": 0.038,
        "mats": ["MAT_CastIron_Steel"],
        "desc": "0.82 m lathe manhole cover, concentric rings + radial spokes, 3.6 cm relief, flush collision top z=0.",
    },
    "SM_StormDrain_A": {
        "kind": "stormdrain", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-0.25, 0.25, -0.60, 0.60), "nominal": "1.2x0.5", "z_max": 0.016,
        "mats": ["MAT_CastIron_Steel"],
        "desc": "Curb-side cast-iron storm drain grate 1.2x0.5 m, curb on local +X, low relief, flush collision top z=0.",
    },
    "SM_Pothole_A": {
        "kind": "pothole3d", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-1.2, 1.2, -1.2, 1.2), "nominal": "2.4x2.4", "z_max": 0.052,
        "mats": ["MAT_Asphalt"],
        "desc": "Pothole A overlay: 2.4 m patch, broken asphalt lip (max +5.0 cm), crater floor at +0.4 cm, dark vertex-colour crater.",
    },
    "SM_Pothole_B": {
        "kind": "pothole3d", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-1.2, 1.2, -1.2, 1.2), "nominal": "2.4x2.4", "z_max": 0.052,
        "mats": ["MAT_Asphalt"],
        "desc": "Pothole B overlay: elongated double-lobe crater, broken lip, dark vertex-colour crater.",
    },
    "SM_Pothole_C": {
        "kind": "pothole3d", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-1.2, 1.2, -1.2, 1.2), "nominal": "2.4x2.4", "z_max": 0.052,
        "mats": ["MAT_Asphalt"],
        "desc": "Pothole C overlay: large jagged crater, high broken lip, dark vertex-colour crater.",
    },
    "SM_Pothole_A_Decal": {
        "kind": "pothole_decal", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-1.2, 1.2, -1.2, 1.2), "nominal": "2.4x2.4", "z_max": 0.011,
        "mats": ["MAT_Asphalt"],
        "desc": "Pothole A flat variant: opaque 2.4 m overlay, 3-10 mm relief, dark vertex-colour crater, for straight-tile decals.",
    },
    "SM_Pothole_B_Decal": {
        "kind": "pothole_decal", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-1.2, 1.2, -1.2, 1.2), "nominal": "2.4x2.4", "z_max": 0.011,
        "mats": ["MAT_Asphalt"],
        "desc": "Pothole B flat variant: opaque overlay, elongated crater, dark vertex-colour interior.",
    },
    "SM_Pothole_C_Decal": {
        "kind": "pothole_decal", "category": "prop", "budget_key": "prop", "optional": False,
        "footprint": (-1.2, 1.2, -1.2, 1.2), "nominal": "2.4x2.4", "z_max": 0.011,
        "mats": ["MAT_Asphalt"],
        "desc": "Pothole C flat variant: opaque overlay, jagged crater, dark vertex-colour interior.",
    },
}

MANDATORY_TILES = [name for name, spec in TILE_SPECS.items() if not spec["optional"]]
OPTIONAL_TILES = [name for name, spec in TILE_SPECS.items() if spec["optional"]]

# Sidewalk placement hints for level assembly.
SIDEWALK_PLACEMENT_HINTS = {
    "east": {"tile": "SM_Sidewalk_Straight_4x24", "location": [8.0, 0.0, 0.0], "rotation_z_deg": 0.0},
    "west": {"tile": "SM_Sidewalk_Straight_4x24", "location": [-8.0, 0.0, 0.0], "rotation_z_deg": 180.0},
    "corner_NE": {"tile": "SM_Sidewalk_Corner_4x4", "location": [8.0, 8.0, 0.0], "rotation_z_deg": 0.0},
    "corner_NW": {"tile": "SM_Sidewalk_Corner_4x4", "location": [-8.0, 8.0, 0.0], "rotation_z_deg": 90.0},
    "corner_SW": {"tile": "SM_Sidewalk_Corner_4x4", "location": [-8.0, -8.0, 0.0], "rotation_z_deg": 180.0},
    "corner_SE": {"tile": "SM_Sidewalk_Corner_4x4", "location": [8.0, 8.0 - 16.0, 0.0], "rotation_z_deg": 270.0},
}

# ---------------------------------------------------------------------------
# Pothole geometry parameters (shared by mesh builder, hazard data and QA)
# ---------------------------------------------------------------------------
POTHOLE_SPECS = {
    "A": dict(center=(0.05, -0.06), base=0.62, harm=[(0.08, 2, 0.4), (0.05, 5, 1.0), (0.03, 7, 0.2)],
              lip_min=0.020, lip_max=0.046, outer_z=0.002, floor_z=0.0040, shape_phase=0.3),
    "B": dict(center=(-0.05, 0.03), base=0.56, harm=[(0.17, 2, 1.4), (0.06, 3, 0.5), (0.04, 7, 2.1)],
              lip_min=0.018, lip_max=0.044, outer_z=0.002, floor_z=0.0040, shape_phase=1.1),
    "C": dict(center=(0.0, 0.0), base=0.72, harm=[(0.07, 3, 0.2), (0.055, 7, 1.3), (0.03, 11, 0.4)],
              lip_min=0.022, lip_max=0.050, outer_z=0.002, floor_z=0.0038, shape_phase=2.2),
}


def pothole_lip_xy(kind: str, theta: float) -> tuple[float, float]:
    """Lip-ring XY in prop-local metres for angle theta (matches build_road_kit.build_pothole)."""
    P = POTHOLE_SPECS[kind]
    cx, cy = P["center"]
    c, s_ = math.cos(theta), math.sin(theta)
    r = P["base"]
    for amp, freq, phh in P["harm"]:
        r += amp * math.sin(freq * theta + phh)
    r = max(0.36, min(0.90, r))
    x, y = cx + r * c, cy + r * s_
    if max(abs(x), abs(y)) > 1.02:
        sc = 1.02 / max(abs(x), abs(y))
        x, y = x * sc, y * sc
    return x, y


def pothole_metrics(kind: str, decal: bool = False) -> dict:
    """Crater centre, lip radius and visual relief for hazard-zone data (no Blender needed)."""
    P = POTHOLE_SPECS[kind]
    cx, cy = P["center"]
    ph = P["shape_phase"]
    if decal:
        lip_min, lip_max, floor_z, outer_z = 0.0050, 0.0100, 0.0040, 0.003
    else:
        lip_min, lip_max, floor_z, outer_z = P["lip_min"], P["lip_max"], P["floor_z"], P["outer_z"]
    rmax_center = 0.0
    rmax_origin = 0.0
    max_z = 0.0
    n = 24
    for i in range(720):
        th = 2 * math.pi * i / 720
        x, y = pothole_lip_xy(kind, th)
        rmax_center = max(rmax_center, math.hypot(x - cx, y - cy))
        rmax_origin = max(rmax_origin, math.hypot(x, y))
    for i in range(n):
        th = 2 * math.pi * i / n
        lowf = 0.5 + 0.5 * math.sin(3 * th + ph + 0.6)
        jag = 0.5 + 0.5 * math.sin(9 * th + ph * 2.0)
        razh = 0.5 + 0.5 * math.sin(15 * th + ph * 3.1)
        lz = lip_min + (lip_max - lip_min) * (0.45 * lowf + 0.35 * jag + 0.20 * razh)
        max_z = max(max_z, lz)
    return {
        "center": [round(cx, 3), round(cy, 3)],
        "lip_radius_center": round(rmax_center, 3),
        "origin_radius": round(rmax_origin, 3),
        "trigger_radius": round(rmax_center + 0.10, 2),
        "trigger_origin_radius": round(rmax_origin + 0.10, 2),
        "relief_height": round(max_z - outer_z, 3),
    }


def _build_hazard_zones():
    zones = []
    for kind in ("A", "B", "C"):
        for decal in (False, True):
            m = pothole_metrics(kind, decal)
            tile = f"SM_Pothole_{kind}_Decal" if decal else f"SM_Pothole_{kind}"
            zones.append({
                "id": f"pothole_{kind.lower()}_{'decal' if decal else '3d'}",
                "tile": tile,
                "type": "pothole",
                "hazard": True,
                "offset": m["center"],
                "radius": m["trigger_radius"],
                "origin_radius": m["trigger_origin_radius"],
                "visual_lip_radius": m["lip_radius_center"],
                "visual_relief_m": m["relief_height"],
                "collision_top_z": 0.0,
                "effect_hint": "bike_bump",
                "placement": "overlay on a straight road tile; add tile world position + rotation to offset/origin",
            })
    return zones


HAZARD_ZONES = _build_hazard_zones()

PROP_ANCHORS = [
    {"id": "manhole_A_steam_mount", "tile": "SM_Manhole_Cover_A", "type": "steam_vent_mount",
     "offset": [0.0, 0.0], "radius": 0.41, "surface_z": 0.038, "origin_radius": 0.41,
     "note": "local origin / surface anchor for a set-piece steam emitter"},
    {"id": "manhole_B_steam_mount", "tile": "SM_Manhole_Cover_B", "type": "steam_vent_mount",
     "offset": [0.0, 0.0], "radius": 0.41, "surface_z": 0.038, "origin_radius": 0.41,
     "note": "local origin / surface anchor for a set-piece steam emitter"},
    {"id": "storm_drain_outlet", "tile": "SM_StormDrain_A", "type": "drain_outlet",
     "offset": [0.0, 0.0], "radius": 0.30, "surface_z": 0.012, "origin_radius": 0.30,
     "note": "grate centre anchor; curb side is local +X"},
]

T_PLACEMENT_HINT = {
    "tile": "SM_Road_TIntersection_24x24",
    "footprint": {"x": [-12.0, 12.0], "y": [-10.0, 12.0]},
    "nominal_cell": "24x24",
    "open_arms": {"N": "y=+12 road x -6..6 + sidewalks x +-6..+-10", "E": "x=+12 road y -6..6 + sidewalks y +-6..+-10", "W": "x=-12 road y -6..6 + sidewalks y +-6..+-10"},
    "closed_side": {"edge": "S", "building_line_y": -10.0, "void_y": [-12.0, -10.0]},
    "bbox_center_offset_from_origin": [0.0, 1.0],
    "rule": "Align by tile origin / road centrelines, not by bounding box. Origin (0,0) is the E-W road centreline and the N-arm centreline. North edge is y=+12; the 2 m footprint deficit is entirely on the closed south side (y -12..-10). If an importer or grid tool re-centres the 24x22 bounding box on a slot, translate by (0,-1.0) m to restore origin alignment; attaching a straight south arm at y=-12 is not supported without a custom filler.",
}

SIDEWALK_SNAP = {
    "units": "meters",
    "note": "Road kit (kit/roads) ships the surface rule, not street-furniture sockets. Streetscape props should snap to the formulas below or to the curb top strip.",
    "straight_tile_local": {
        "tile": "SM_Sidewalk_Straight_4x24",
        "curb_face_x": -2.0,
        "curb_top_x": [-2.0, -1.85],
        "curb_top_z": 0.15,
        "sidewalk_x": [-1.85, 2.0],
        "building_line_x": 2.0,
        "slope_dz_dx": 0.01,
        "z_at_curb_top_inner": 0.15,
        "z_at_building_line": 0.1885,
        "z_formula_local": "z = 0.15 for x in [-2.0,-1.85]; z = 0.15 + 0.01*(x + 1.85) for x in [-1.85,2.0]",
    },
    "world_rule_straight_sidewalk": {
        "N-S arms (sidewalk tiles at x=+8 rot 0 / x=-8 rot 180)": "z = 0.15 for |x| in [6.0,6.15] (curb top); z = 0.15 + 0.01*(|x| - 6.15) for |x| in [6.15,10.0]",
        "E-W arms (sidewalk tiles at y=+-8, rot 90/270)": "z = 0.15 for |y| in [6.0,6.15] (curb top); z = 0.15 + 0.01*(|y| - 6.15) for |y| in [6.15,10.0]",
        "max_height_delta_over_4m": 0.0385,
        "collision_top_z": 0.15,
    },
    "corner_tiles": {
        "rule": "SM_Sidewalk_Corner_4x4 and intersection quadrants use a valley surface: z = 0.15 + 0.01*min(u,v), u=x_local+1.85, v=y_local+1.85 in corner-local coords (curb on -X/-Y). Ramp/tactile area is excluded; place street furniture on the straight strips or intersection approach strips instead.",
    },
    "recommended_street_furniture": "Place slim props (lamps, hydrants, sign posts, scaffold posts) on the curb top strip (0.15 m wide, z=0.15, flat) or compute z from the formulas above; base must not float. Stored collision top on sidewalk boxes is 0.15, so visuals rising to 0.1885 at the building line sit slightly above the nominal hull top.",
}

PLACEMENT_HINTS = {
    "sidewalk_tiles": SIDEWALK_PLACEMENT_HINTS,
    "storm_drain": {
        "east_curb": {"location": [5.75, 0.0, 0.0], "rotation_z_deg": 0.0},
        "west_curb": {"location": [-5.75, 0.0, 0.0], "rotation_z_deg": 180.0},
    },
    "manhole": {"rule": "place on straight tile road surface; collision hull top is z=0 (flush with road)"},
    "potholes": {"rule": "place overlays on straight tile road surface; collision hull top is z=0 (flush with road)"},
    "t_intersection": T_PLACEMENT_HINT,
    "sidewalk_snap": SIDEWALK_SNAP,
}

# UE import contract (documented in road-kit-spec.md).
UE_IMPORT_CONTRACT = {
    "materials": "Remap the six fixed material names to six shared UE material assets; discard embedded per-GLB duplicates.",
    "shared_texture_sets": 6,
    "total_maps": {"1024": 12, "512": 6},
    "lightmap_uv_channel": 1,
    "lightmap_uv_name": "UV_Lightmap",
    "lightmap_resolution_caps": {"24m_tiles": "256x256", "corner_4x4": "128x128", "props": "64x64"},
    "no_nanite": True,
    "no_lumen": True,
    "no_emissive_in_kit": True,
    "opaque_only": True,
}

if __name__ == "__main__":
    print("lanes:", [(l["id"], l["x"], l["width"]) for l in LANES])
    print("ew y:", {l["id"]: ew_lane_y(l["id"]) for l in LANES})
    print("ramp P1/P2/Q1/Q2/M:", RAMP_P1, RAMP_P2, RAMP_Q1, RAMP_Q2, RAMP_TOP_MID, "ztop", RAMP_Z_TOP, "hull", RAMP_HULL_Z_TOP)
    print("turn arcs:", {k: {m: (v["flow"], len(v["polyline"])) for m, v in d.items()} for k, d in TURN_ARCS.items()})
    print("tiles:", len(TILE_SPECS), "mandatory:", len(MANDATORY_TILES), "optional:", len(OPTIONAL_TILES))
