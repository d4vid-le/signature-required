"""Build Lvl_City: a 5-loop quincunx ("5" on a die) Manhattan-style courier map from the road kit + City assets.

Run headless:
  UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=tools/ue/make_city_map.py -unattended -nosplash -nullrhi -nopause

Layout (metres, world origin at the centre of the map):
  - 4x4 intersection grid at x,y in {-108, -36, 36, 108} (16 intersections, 24x24 m each)
  - 5 loops (72 m pitch): centres (-72,-72) (72,-72) (0,0) (-72,72) (72,72); corner loops share one
    intersection with the centre loop -> 40 straights (2 per side), 80 sidewalk straights, 288 m per loop
  - 9 city blocks (72x72 m cells): the 5 loop interiors + the 4 edge-middle cells (solid infill blocks) so the
    map is a continuous 3x3 city; building rows line every cell edge, outer ring rows/caps/back towers close
    the horizon, ground slab + fog blend the far edge
  - outer perimeter ring: square loop at +-180 m (1440 m perimeter, 4 corner + 8 junction intersections) tied
    into the quincunx by 8 connector avenues from the boundary edge-middle intersections; perimeter building
    rows line both sides of the ring and connectors, caps/corner towers close all outward arms, skyline towers
    sit beyond the ring, bigger fog
  - two-way streets (Straight_B, double-white centre line); the rider spawns in the middle of the centre loop's
    east side; C++ ASignatureTraffic runs two-way traffic + the police pursuit around the quincunx + outer ring tour
  - pothole decals, green trash cans, street/ traffic lights, hydrants, bins,
    parked cars, roof water towers. (Arizona can pickups were removed from the map.)
"""
import math
import os
import random
import traceback
import unreal

OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/build_city_out.txt"
LOG = []


def L(s):
    LOG.append(str(s))
    with open(OUT, "w") as f:
        f.write("\n".join(LOG))


ROOT = "/Game/SignatureRequired"
TILE_MESH = ROOT + "/Roads/{0}/StaticMeshes/{0}"
CITY = ROOT + "/City"
MATS = CITY + "/Mats"
PROPS = ROOT + "/Props/CityProps"
CITYKIT = ROOT + "/CityKit"
VEH_ROOT = CITY + "/VehiclesV2"


def ck_mesh(cat, name):
    return "%s/%s/%s/StaticMeshes/%s" % (CITYKIT, cat, name, name)


MESH_CACHE = {}


def get_mesh(path):
    if path not in MESH_CACHE:
        MESH_CACHE[path] = unreal.load_asset(path)
        if MESH_CACHE[path] is None:
            raise RuntimeError("missing mesh " + path)
    return MESH_CACHE[path]


def cos_sin(deg):
    r = math.radians(deg)
    return math.cos(r), math.sin(r)


def rot2(x, y, yaw):
    c, s = cos_sin(yaw)
    return (x * c - y * s, x * s + y * c)


def local_to_world(center_m, yaw, lx, ly):
    dx, dy = rot2(lx, ly, yaw)
    return (center_m[0] + dx, center_m[1] + dy)


def local_aabb(mesh_path):
    b = get_mesh(mesh_path).get_bounds()
    o, e = b.origin, b.box_extent
    return (o.x - e.x, o.y - e.y, o.z - e.z, o.x + e.x, o.y + e.y, o.z + e.z)


# ---------------------------------------------------------------------------------------------
# Asset groups (multi-part Sketchfab scene sets that share one actor transform)
# ---------------------------------------------------------------------------------------------
def parts(folder, names):
    return [folder + "/StaticMeshes/" + n for n in names]


GROUPS = {
    "brown": [CITY + "/Buildings/lenox_brownstones/StaticMeshes/lenox_brownstones"],
    "homes": parts(CITY + "/Buildings/ny_classic_homes", [
        "jg_001_Building3_0", "jg_002_Construction_0", "jg_003_Walls_0",
        "jg_004_Building1_0", "jg_005_Fence_Trimsheet_0", "jg_006_Building2_0"]),
    "tower": [CITY + "/Buildings/ny_buildings_set/StaticMeshes/Object_4"],
    "taxi": [VEH_ROOT + "/taxi/StaticMeshes/taxi"],
    "boxtruck": [VEH_ROOT + "/box_truck/StaticMeshes/box_truck"],
    "bus": [VEH_ROOT + "/city_bus/StaticMeshes/city_bus"],
    "car_green": [VEH_ROOT + "/sedan/StaticMeshes/sedan"],
    "car_police": [VEH_ROOT + "/police/StaticMeshes/police"],
    "car_van": [VEH_ROOT + "/van/StaticMeshes/van"],
    "watertower": parts(CITY + "/Streetscape/water_tower", [
        "Water_tower_Water_tower_0", "Water_tower_001_Water_tower_0", "Water_tower_002_Water_tower_0",
        "Water_tower_003_Water_tower_0", "Water_tower_004_Water_tower_0", "Water_tower_005_Water_tower_0",
        "Water_tower_006_Water_tower_0", "Water_tower_007_Water_tower_0", "Water_tower_008_Water_tower_0",
        "Water_tower_009_Water_tower_0", "Water_tower_010_Water_tower_0", "Water_tower_011_Water_tower_0",
        "Water_tower_012_Water_tower_0", "Water_tower_013_Water_tower_0", "Water_tower_014_Water_tower_0",
        "Water_tower_015_Water_tower_0"]),
    "streetlight": parts(CITY + "/Streetscape/street_light", ["Cube_0", "Cube_1"]),
    "trafficlight": parts(CITY + "/Streetscape/traffic_light", ["Obj_Pole_0", "Obj_TrafficLight_0", "Obj_TrafficLight_001_0"]),
    "hydrant": [CITY + "/Streetscape/fire_hydrant/StaticMeshes/fire_hydrant"],
    "bin": [CITY + "/Streetscape/trash_can/StaticMeshes/trash_can"],
}


def group_bounds(name):
    mn = [1e18, 1e18, 1e18]
    mx = [-1e18, -1e18, -1e18]
    for p in GROUPS[name]:
        a = local_aabb(p)
        for i in range(3):
            mn[i] = min(mn[i], a[i])
            mx[i] = max(mx[i], a[i + 3])
    return mn, mx


BOUNDS = {k: group_bounds(k) for k in GROUPS}

# building facade conventions (local space, UE cm): which side is the front
#   brown: long row along local Y, front facade faces local +X
#   homes/tower: front faces local +Y
FACADE = {
    "brown": ("X", 18.0),
    "homes": ("Y", 16.0),
    "tower": ("Y", 6.56),
}


# ---------------------------------------------------------------------------------------------
# Layout constants (metres)
# ---------------------------------------------------------------------------------------------
GRID = (-108.0, -36.0, 36.0, 108.0)
LOOPS = [(-72.0, -72.0), (72.0, -72.0), (0.0, 0.0), (-72.0, 72.0), (72.0, 72.0)]
# Outer perimeter ring (square loop at +-180 m, 1440 m perimeter) tied into the quincunx by 8 connector
# avenues from the boundary edge-middle intersections.
RING = 180.0
RING_CORNERS = [(-RING, -RING), (RING, -RING), (RING, RING), (-RING, RING)]
RING_JUNCTIONS = [(-36.0, -RING), (36.0, -RING), (RING, -36.0), (RING, 36.0),
                  (36.0, RING), (-36.0, RING), (-RING, 36.0), (-RING, -36.0)]
RING_RUNS = [
    ((-180.0, -180.0), (-36.0, -180.0), 270.0), ((-36.0, -180.0), (36.0, -180.0), 270.0), ((36.0, -180.0), (180.0, -180.0), 270.0),
    ((180.0, -180.0), (180.0, -36.0), 0.0), ((180.0, -36.0), (180.0, 36.0), 0.0), ((180.0, 36.0), (180.0, 180.0), 0.0),
    ((180.0, 180.0), (36.0, 180.0), 90.0), ((36.0, 180.0), (-36.0, 180.0), 90.0), ((-36.0, 180.0), (-180.0, 180.0), 90.0),
    ((-180.0, 180.0), (-180.0, 36.0), 180.0), ((-180.0, 36.0), (-180.0, -36.0), 180.0), ((-180.0, -36.0), (-180.0, -180.0), 180.0),
]
CONNECTOR_RUNS = [
    ((-36.0, -108.0), (-36.0, -180.0), 180.0), ((36.0, -108.0), (36.0, -180.0), 180.0),
    ((-36.0, 108.0), (-36.0, 180.0), 0.0), ((36.0, 108.0), (36.0, 180.0), 0.0),
    ((-108.0, 36.0), (-180.0, 36.0), 90.0), ((-108.0, -36.0), (-180.0, -36.0), 90.0),
    ((108.0, 36.0), (180.0, 36.0), 270.0), ((108.0, -36.0), (180.0, -36.0), 270.0),
]
ALL_INTERSECTIONS = ([(x, y) for x in GRID for y in GRID]
                     + RING_CORNERS + RING_JUNCTIONS)
# Closed dead-end approaches get an asphalt cover over the generic 4-way tile's crosswalk/stop-bar paint.
DEAD_END_COVER_MESH = "SM_Road_DeadEndCover_12x6"
# Blender -> UE import mirrors local Y, so the cover mesh's closed arm sits at local -Y. These yaws
# rotate that -Y arm onto the missing world direction (N=+Y, E=+X, S=-Y, W=-X).
DEAD_END_YAW = {"N": 180.0, "E": 90.0, "S": 0.0, "W": -90.0}
# 3x3 block cells: centre, variant, open side ("S","N","W","E" = outer edge with no road; None = all roads)
CELLS = [
    ((-72.0, -72.0), 0, None),
    ((72.0, -72.0), 1, None),
    ((0.0, 0.0), 2, None),
    ((-72.0, 72.0), 3, None),
    ((72.0, 72.0), 4, None),
    ((0.0, -72.0), 5, "S"),
    ((0.0, 72.0), 6, "N"),
    ((-72.0, 0.0), 7, "W"),
    ((72.0, 0.0), 8, "E"),
]

# ---------------------------------------------------------------------------------------------
EAS, WORLD, EAL = None, None, None
SPAWN_COUNT = 0


def spawn_part(label, mesh_path, loc_m, yaw, scale, tags=None, collision="mesh", pitch=0.0, roll=0.0):
    global SPAWN_COUNT
    mesh = get_mesh(mesh_path)
    loc = unreal.Vector(loc_m[0] * 100.0, loc_m[1] * 100.0, loc_m[2] * 100.0)
    rot = unreal.Rotator(roll=float(roll), pitch=float(pitch), yaw=float(yaw))
    a = EAS.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    a.set_actor_label(label)
    a.set_actor_scale3d(unreal.Vector(float(scale), float(scale), float(scale)))
    smc = a.static_mesh_component
    smc.set_static_mesh(mesh)
    if tags:
        a.set_editor_property("tags", [unreal.Name(t) for t in tags])
    if collision == "none":
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    elif collision == "mesh":
        smc.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
    SPAWN_COUNT += 1
    return a


def spawn_tile(label, mesh_name, loc_m, yaw):
    return spawn_part(label, TILE_MESH.format(mesh_name), (loc_m[0], loc_m[1], 0.0), yaw, 1.0)


def place_prop_center(label, mesh_path, anchor_m, yaw, scale, collision="mesh", tags=None):
    a = local_aabb(mesh_path)
    pivot = ((a[0] + a[3]) * 0.5, (a[1] + a[4]) * 0.5, a[2])
    rx, ry = rot2(pivot[0] * scale / 100.0, pivot[1] * scale / 100.0, yaw)
    loc = (anchor_m[0] - rx, anchor_m[1] - ry, (anchor_m[2] if len(anchor_m) > 2 else 0.0) - pivot[2] * scale / 100.0)
    return spawn_part(label, mesh_path, loc, yaw, scale, tags=tags, collision=collision)


# ---------------------------------------------------------------------------------------------
# Roads: shared intersections, loop straights, sidewalks
# ---------------------------------------------------------------------------------------------
def _run_straights(a, b, yaw, li, sname_prefix, sid_prefix, out):
    """Lay 24 m straight tiles between two consecutive intersections a and b."""
    dx, dy = b[0] - a[0], b[1] - a[1]
    D = math.hypot(dx, dy)
    n = int(round((D - 24.0) / 24.0))
    ux, uy = dx / D, dy / D
    base = sum(1 for st in out if st[3].startswith(sid_prefix))
    for k in range(n):
        d = 24.0 + 24.0 * k
        c = (a[0] + ux * d, a[1] + uy * d)
        sid = "%s%02d" % (sid_prefix, base + k)
        out.append((li, sname_prefix, k, sid, c, yaw))


def _road_arm_map():
    """Connected directions for every intersection, derived from the same edges the straights use."""
    arms = {tuple(p): set() for p in ALL_INTERSECTIONS}
    edges = []
    for (cx, cy) in LOOPS:
        cs = [(cx - 36.0, cy - 36.0), (cx + 36.0, cy - 36.0), (cx + 36.0, cy + 36.0), (cx - 36.0, cy + 36.0)]
        for i in range(4):
            edges.append((cs[i], cs[(i + 1) % 4]))
    for a, b, _yaw in RING_RUNS:
        edges.append((a, b))
    for a, b, _yaw in CONNECTOR_RUNS:
        edges.append((a, b))
    for a, b in edges:
        a = tuple(a)
        b = tuple(b)
        if a not in arms or b not in arms:
            continue
        dx, dy = b[0] - a[0], b[1] - a[1]
        if abs(dx) >= abs(dy):
            arms[a].add("E" if dx > 0 else "W")
            arms[b].add("W" if dx > 0 else "E")
        else:
            arms[a].add("N" if dy > 0 else "S")
            arms[b].add("S" if dy > 0 else "N")
    return arms


ROAD_ARMS = _road_arm_map()
CLOSED_ARMS = [(p, d) for p in ALL_INTERSECTIONS for d in ("N", "E", "S", "W") if d not in ROAD_ARMS[tuple(p)]]


_CORE_MAT = None


def _ensure_core_material():
    """Flat charcoal material for the collision-only mass placed behind facade gaps."""
    global _CORE_MAT
    if _CORE_MAT is not None:
        return _CORE_MAT
    path = CITY + "/Mats/M_BlockCore"
    mel = unreal.MaterialEditingLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()
    if EAL.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = at.create_asset("M_BlockCore", CITY + "/Mats", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    col = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -350, 0)
    col.set_editor_property("constant", unreal.LinearColor(0.050, 0.046, 0.040, 1.0))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -350, 160)
    rough.set_editor_property("r", 0.94)
    mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    EAL.save_loaded_asset(mat)
    _CORE_MAT = mat
    return mat


def spawn_blocking_mass(label, center_m, yaw, size_m, mat, tags=None, hidden=False):
    """Backing/collision cube (Engine cube is 100 cm, so scale = size in metres). hidden = collision only."""
    mesh = get_mesh("/Engine/BasicShapes/Cube.Cube")
    loc = unreal.Vector(center_m[0] * 100.0, center_m[1] * 100.0, center_m[2] * 100.0)
    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw))
    a = EAS.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    a.set_actor_label(label)
    a.set_actor_scale3d(unreal.Vector(float(size_m[0]), float(size_m[1]), float(size_m[2])))
    smc = a.static_mesh_component
    smc.set_static_mesh(mesh)
    smc.set_material(0, mat)
    smc.set_collision_profile_name("BlockAll")
    if hidden:
        a.set_actor_hidden_in_game(True)
    if tags:
        a.set_editor_property("tags", [unreal.Name(t) for t in tags])
    global SPAWN_COUNT
    SPAWN_COUNT += 1
    return a


DIR_VEC = {"N": (0.0, 1.0), "E": (1.0, 0.0), "S": (0.0, -1.0), "W": (-1.0, 0.0)}
DIR_LETTER = {(0.0, 1.0): "N", (1.0, 0.0): "E", (0.0, -1.0): "S", (-1.0, 0.0): "W"}


def build_dead_end_covers():
    """Seal every closed arm: asphalt cover over the phantom crosswalk/stop-bar paint, then the sidewalk
    apron from 12 m to the 13.5 m facade line, a corner-fill slab on two-arm corners, and a collision backstop.
    (The end-cap buildings themselves are spawned in build_boundary_dressing.)"""
    apron_i = 0
    for i, ((x, y), d) in enumerate(CLOSED_ARMS):
        dx, dy = DIR_VEC[d]
        # raised sidewalk plaza slab (12 x 6 m, top z 0.150) replacing the old asphalt DeadEndCover:
        # fills the closed arm mouth with concrete from the intersection corner to the end-cap apron
        spawn_part("DeadEndPlaza_%02d_%s" % (i, d), ck_mesh("Sidewalk", "SM_Sidewalk_DeadEnd_Plaza_12x6"), (x, y, 0.0),
                   DEAD_END_YAW[d], 1.0, tags=["DeadEndPlaza"], collision="mesh")
        # sidewalk apron: origin at the tile edge (12 m out), local -Y in UE points outward along the arm
        spawn_part("DeadEndApron_%02d_%s" % (i, d), ck_mesh("Sidewalk", "SM_Sidewalk_DeadEnd_Apron_24x1_5"),
                   (x + dx * 12.0, y + dy * 12.0, 0.0), DEAD_END_YAW[d], 1.0,
                   tags=["DeadEndApron"], collision="mesh")
        apron_i += 1
        # Collision-only backstop just in front of the end-cap facade (13.5 m from the intersection centre).
        spawn_blocking_mass("DeadEndBarrier_%02d_%s" % (i, d), (x + dx * 13.65, y + dy * 13.65, 4.5),
                            DEAD_END_YAW[d], (24.4, 0.4, 9.0), _ensure_core_material(),
                            tags=["CollisionBarrier"], hidden=True)
    # two-arm corners: fill the 1.5 x 1.5 m notch between the two aprons
    corner_i = 0
    for (x, y) in ALL_INTERSECTIONS:
        closed = [d for d in ("N", "E", "S", "W") if d not in ROAD_ARMS[tuple((x, y))]]
        if len(closed) == 2:
            dx = DIR_VEC[closed[0]][0] + DIR_VEC[closed[1]][0]
            dy = DIR_VEC[closed[0]][1] + DIR_VEC[closed[1]][1]
            corner_i += 1
            spawn_part("DeadEndCornerFill_%02d" % corner_i, ck_mesh("Sidewalk", "SM_Sidewalk_CornerFill_2x2"),
                       (x + dx * 12.75, y + dy * 12.75, 0.0), 0.0, 1.0, tags=["DeadEndCornerFill"], collision="mesh")
    L("closed arms covered: %d aprons=%d cornerfills=%d" % (len(CLOSED_ARMS), apron_i, corner_i))


def build_roads():
    for i, (x, y) in enumerate(ALL_INTERSECTIONS):
        spawn_tile("Inter_%02d" % i, "SM_Road_Intersection_24x24", (x, y), 0.0)

    straights = []  # (li, side, k, id, center, yaw); li >= 0 quincunx loop, -1 ring, -2 connector
    for li, (cx, cy) in enumerate(LOOPS):
        side_defs = [
            ("S", [(cx - 12.0, cy - 36.0), (cx + 12.0, cy - 36.0)], 270.0),
            ("E", [(cx + 36.0, cy - 12.0), (cx + 36.0, cy + 12.0)], 0.0),
            ("N", [(cx + 12.0, cy + 36.0), (cx - 12.0, cy + 36.0)], 90.0),
            ("W", [(cx - 36.0, cy + 12.0), (cx - 36.0, cy - 12.0)], 180.0),
        ]
        for sname, centers, yaw in side_defs:
            for k, c in enumerate(centers):
                sid = "L%d%s%d" % (li, sname, k)
                straights.append((li, sname, k, sid, c, yaw))

    # outer ring straights
    ring_sids = []
    before = len(straights)
    for a, b, yaw in RING_RUNS:
        _run_straights(a, b, yaw, -1, "R", "R", straights)
    ring_sids = [st[3] for st in straights[before:]]

    # connector avenue straights
    conn_sids = []
    before = len(straights)
    for a, b, yaw in CONNECTOR_RUNS:
        _run_straights(a, b, yaw, -2, "C", "C", straights)
    conn_sids = [st[3] for st in straights[before:]]

    for li, sname, k, sid, c, yaw in straights:
        spawn_tile("Road_" + sid, "SM_Road_Straight_12x24_B", c, yaw)
        ex, ey = local_to_world(c, yaw, 8.0, 0.0)
        wx, wy = local_to_world(c, yaw, -8.0, 0.0)
        spawn_tile("Walk_%s_E" % sid, "SM_Sidewalk_Straight_4x24", (ex, ey), yaw)
        spawn_tile("Walk_%s_W" % sid, "SM_Sidewalk_Straight_4x24", (wx, wy), yaw + 180.0)
    RING_SIDS.extend(ring_sids)
    CONN_SIDS.extend(conn_sids)
    build_dead_end_covers()
    return straights


# ---------------------------------------------------------------------------------------------
# Buildings
# ---------------------------------------------------------------------------------------------
BUILD_INFO = {}


def aabb_for(kind):
    return BOUNDS[kind]


def place_building(kind, facade_pt, facing_deg, scale, label, z=0.0, collision="mesh"):
    """Pin the building's front facade midpoint to facade_pt (metres) and face facing_deg (0=+X)."""
    mn, mx = aabb_for(kind)
    axis, _ = FACADE[kind]
    if axis == "X":
        fc_local = (mx[0], (mn[1] + mx[1]) * 0.5, mn[2])
        yaw = facing_deg
    else:
        fc_local = ((mn[0] + mx[0]) * 0.5, mx[1], mn[2])
        yaw = facing_deg - 90.0
    rx, ry = rot2(fc_local[0] * scale / 100.0, fc_local[1] * scale / 100.0, yaw)
    loc = (facade_pt[0] - rx, facade_pt[1] - ry, z - fc_local[2] * scale / 100.0)
    for i, p in enumerate(GROUPS[kind]):
        spawn_part("%s_%d" % (label, i), p, loc, yaw, scale, collision=collision)
    BUILD_INFO[label] = {
        "kind": kind, "scale": scale, "yaw": yaw, "loc": loc, "facade": facade_pt,
        "facing": facing_deg, "z": z, "mn": mn, "mx": mx,
    }
    return BUILD_INFO[label]


def place_centered(kind, center_pt, yaw, scale, label, z=0.0, collision="mesh"):
    mn, mx = aabb_for(kind)
    pivot = ((mn[0] + mx[0]) * 0.5, (mn[1] + mx[1]) * 0.5, mn[2])
    rx, ry = rot2(pivot[0] * scale / 100.0, pivot[1] * scale / 100.0, yaw)
    loc = (center_pt[0] - rx, center_pt[1] - ry, z - pivot[2] * scale / 100.0)
    for i, p in enumerate(GROUPS[kind]):
        spawn_part("%s_%d" % (label, i), p, loc, yaw, scale, collision=collision)
    BUILD_INFO[label] = {"kind": kind, "scale": scale, "yaw": yaw, "loc": loc, "mn": mn, "mx": mx, "z": z}
    return BUILD_INFO[label]


def width_of(kind, scale):
    # FACADE axis = front normal axis -> the along-facade width is the OTHER horizontal extent
    axis, _ = FACADE[kind]
    mn, mx = aabb_for(kind)
    full = (mx[1] - mn[1]) if axis == "X" else (mx[0] - mn[0])
    return full / 100.0 * scale


def facade_axis_point(kind, pt, facing_deg, scale):
    """Facade plane midpoint -> building roof centre (used for water towers)."""
    mn, mx = aabb_for(kind)
    axis, _ = FACADE[kind]
    depth = ((mx[0] - mn[0]) if axis == "X" else (mx[1] - mn[1])) / 100.0 * scale
    height = (mx[2] - mn[2]) / 100.0 * scale
    c, s = cos_sin(facing_deg)
    cx = pt[0] - c * depth * 0.5
    cy = pt[1] - s * depth * 0.5
    return cx, cy, height


def pack_span(side_label, start_pt, along_unit, span_len, facing_deg, items, gap=0.15):
    """Lay items [(kind, scale), ...] along the facade line from start_pt in direction along_unit."""
    widths = [width_of(k, s) for k, s in items]
    total = sum(widths)
    avail = span_len - gap * (len(items) - 1) if len(items) > 1 else span_len
    if total > avail:
        f = avail / total * 0.999
        items = [(k, s * f) for k, s in items]
        widths = [width_of(k, s) for k, s in items]
        total = sum(widths)
    span_used = total + gap * (len(items) - 1)
    pos = max(0.0, (span_len - span_used) * 0.5)
    out = []
    for (kind, sc), w in zip(items, widths):
        d = pos + w * 0.5
        pt = (start_pt[0] + along_unit[0] * d, start_pt[1] + along_unit[1] * d)
        lbl = "%s_%s_%d" % (side_label, kind, len(out))
        place_building(kind, pt, facing_deg, sc, lbl)
        out.append((lbl, pt, kind, sc))
        pos += w + gap
    return out


# --- safe building sequences (brownstone's protruding fire-escape end is always buried in a neighbour) ---
X1 = [("homes", 1.25), ("brown", 1.2), ("tower", 1.2)]
X2 = [("homes", 1.2), ("brown", 1.25), ("tower", 1.1)]
Y1 = [("tower", 1.25), ("brown", 1.2), ("homes", 1.25)]
Y2 = [("tower", 1.15), ("brown", 1.25), ("homes", 1.2)]
W_A = [("brown", 1.0), ("tower", 1.2)]
W_B = [("brown", 1.05), ("homes", 1.1)]
E_A = [("tower", 1.2), ("brown", 1.0)]
E_B = [("homes", 1.1), ("brown", 1.05)]
OPEN_S = [("homes", 1.35), ("brown", 1.3), ("tower", 1.5)]
OPEN_N = [("tower", 1.5), ("brown", 1.3), ("homes", 1.35)]
OPEN_W = [("brown", 1.4), ("tower", 1.7)]
OPEN_E = [("tower", 1.7), ("brown", 1.4)]
# Full 52 m W/E facade rows (4 items, scaled to fit by pack_span). The old 30 m rows left 11 m of bare
# cell edge at both ends; collision was there, so corner cuts hit an invisible wall. These fill the corners
# with real facades, and the collision shell follows them.
W_FULL_A = W_A + [("tower", 1.15), ("brown", 1.0)]
W_FULL_B = W_B + [("homes", 1.05), ("tower", 1.15)]
E_FULL_A = E_A + [("homes", 1.05), ("brown", 1.0)]
E_FULL_B = E_B + [("tower", 1.15), ("brown", 1.0)]
OPEN_W_FULL = OPEN_W + [("brown", 1.0), ("homes", 1.05)]
OPEN_E_FULL = OPEN_E + [("homes", 1.05), ("brown", 1.0)]

CELL_PATTERNS = [
    (X1, Y1, W_A, E_A),
    (Y1, X1, W_B, E_B),
    (X2, Y2, W_A, E_B),
    (Y2, X2, W_B, E_A),
    (X1, X2, W_A, E_B),
    (X2, Y1, W_B, E_A),
    (Y1, X2, W_A, E_B),
    (Y2, X1, W_B, E_A),
    (X1, Y2, W_A, E_B),
]


def build_cells():
    core_mat = _ensure_core_material()
    for ci, ((cx, cy), variant, open_side) in enumerate(CELLS):
        xmin, xmax = cx - 26.0, cx + 26.0
        ymin, ymax = cy - 26.0, cy + 26.0
        # Backing set 2.5 m behind the facade line: keeps architectural depth/porches visible, while every
        # hole between kit parts looks into a dark party wall instead of an empty building shell.
        spawn_blocking_mass("Cell%d_BlockCore" % ci, (cx, cy, 2.75), 0.0, (46.3, 46.3, 5.5), core_mat,
                            tags=["BlockCore"], hidden=True)
        # Invisible collision shell exactly on the facade line: the bike can never enter a gap or doorway.
        for bside, bcx, bcy, bsx, bsy in (
            ("S", cx, cy - 25.85, 52.0, 0.3), ("N", cx, cy + 25.85, 52.0, 0.3),
            ("W", cx - 25.85, cy, 0.3, 52.0), ("E", cx + 25.85, cy, 0.3, 52.0),
        ):
            spawn_blocking_mass("Cell%d_BlockBarrier_%s" % (ci, bside), (bcx, bcy, 5.0), 0.0, (bsx, bsy, 10.0),
                                core_mat, tags=["CollisionBarrier"], hidden=True)
        s_items, n_items, w_items, e_items = CELL_PATTERNS[variant % len(CELL_PATTERNS)]
        orig_w, orig_e = w_items, e_items
        if open_side == "S":
            s_items = OPEN_S
        elif open_side == "N":
            n_items = OPEN_N
        w_items = OPEN_W_FULL if open_side == "W" else (W_FULL_A if orig_w is W_A else W_FULL_B)
        e_items = OPEN_E_FULL if open_side == "E" else (E_FULL_A if orig_e is E_A else E_FULL_B)
        base = "Cell%d" % ci
        # S side: facing -Y (270), facade y=ymin, span xmin..xmax along +X
        pack_span(base + "S", (xmin, ymin), (1.0, 0.0), 52.0, 270.0, s_items)
        # N side: facing +Y (90), facade y=ymax, span xmin..xmax along +X
        pack_span(base + "N", (xmin, ymax), (1.0, 0.0), 52.0, 90.0, n_items)
        # W side: facing -X (180), facade x=xmin, full span y cy-26..cy+26 along +Y
        pack_span(base + "W", (xmin, cy - 26.0), (0.0, 1.0), 52.0, 180.0, w_items)
        # E side: facing +X (0), facade x=xmax, full span y cy-26..cy+26 along +Y
        pack_span(base + "E", (xmax, cy - 26.0), (0.0, 1.0), 52.0, 0.0, e_items)
        if open_side is not None:
            # infill blocks (no loop inside): fill the interior with a mid-block tower pair so the
            # block reads as solid city massing and the courtyard is not an empty pale lot
            place_centered("tower", (cx - 8.5, cy), 0.0, 1.85, base + "CoreA")
            place_centered("tower", (cx + 8.5, cy), 0.0, 1.75, base + "CoreB")

    # ------------------------------------------------ outer perimeter rows along the outer loop edges
    perim_patterns = [
        [("brown", 1.35)], [("tower", 1.9), ("tower", 1.6)], [("brown", 1.3)], [("homes", 1.4)],
        [("tower", 1.75), ("tower", 1.8)], [("brown", 1.32)], [("tower", 1.85), ("tower", 1.65)], [("homes", 1.35)],
        [("brown", 1.35)], [("tower", 1.7), ("tower", 1.9)],
    ]
    pi = 0
    for li, sname, k, sid, c, yaw in STRAIGHTS:
        for side in ("E", "W"):
            local_x = 12.0 if side == "E" else -12.0
            sx, sy = local_to_world(c, yaw, local_x, 0.0)
            if inside_any_cell(sx, sy):
                continue
            # outer side -> perimeter row at building line 10 m from the road centreline, facing the road;
            # span starts at the local -12 m edge of the straight tile
            bx, by = local_to_world(c, yaw, 10.0 if side == "E" else -10.0, -12.0)
            # along direction = local +Y rotated
            ux, uy = rot2(0.0, 1.0, yaw)
            facing = (yaw + 180.0) if side == "E" else yaw
            items = perim_patterns[pi % len(perim_patterns)]
            pi += 1
            pack_span("Perim%02d" % pi, (bx, by), (ux, uy), 24.0, facing, items)
            # Invisible collision shell on the facade line (kept collision-only so the skyline stays unchanged).
            sgn = 1.0 if side == "E" else -1.0
            bcx, bcy = local_to_world(c, yaw, sgn * 10.15, 0.0)
            spawn_blocking_mass("PerimBarrier_%02d_%s" % (pi, side), (bcx, bcy, 5.0), yaw, (0.3, 24.3, 10.0),
                                core_mat, tags=["CollisionBarrier"], hidden=True)




def build_boundary_dressing():
    # graph edges of the whole road network (quincunx loops + ring + connectors)
    edges = set()
    for (cx, cy) in LOOPS:
        cs = [(cx - 36.0, cy - 36.0), (cx + 36.0, cy - 36.0), (cx + 36.0, cy + 36.0), (cx - 36.0, cy + 36.0)]
        for i in range(4):
            edges.add(tuple(sorted([cs[i], cs[(i + 1) % 4]])))
    for a, b, _ in RING_RUNS:
        edges.add(tuple(sorted([a, b])))
    for a, b, _ in CONNECTOR_RUNS:
        edges.add(tuple(sorted([a, b])))
    used = {}
    for a, b in edges:
        dx, dy = b[0] - a[0], b[1] - a[1]
        ELen = math.hypot(dx, dy)
        u = (int(round(dx / ELen)), int(round(dy / ELen)))
        used.setdefault(a, set()).add(u)
        used.setdefault(b, set()).add((-u[0], -u[1]))

    endcap_i = 0
    corner_i = 0
    for (x, y) in ALL_INTERSECTIONS:
        uds = used.get((x, y), set())
        outward = [d for d in ((1, 0), (-1, 0), (0, 1), (0, -1)) if d not in uds]
        # outer ring dead ends get the taller masonry block; grid dead ends the brick family
        on_ring = (abs(abs(x) - RING) < 0.01) or (abs(abs(y) - RING) < 0.01)
        endcap_name = "SM_Bldg_EndCap_24x12_Masonry" if on_ring else "SM_Bldg_EndCap_28x12_Brick"
        for (ux, uy) in outward:
            d = DIR_LETTER[(float(ux), float(uy))]
            fx = x + ux * 13.5
            fy = y + uy * 13.5
            spawn_part("DeadEndEndCap_%02d_%s" % (endcap_i, d), ck_mesh("Buildings", endcap_name),
                       (fx, fy, 0.0), DEAD_END_YAW[d], 1.0, tags=["DeadEndEndCap"], collision="mesh")
            endcap_i += 1
        if len(outward) == 2:
            corner_i += 1  # corner tower removed: the two end-caps own the corner now
            # Ring corners: the two 24 m masonry end-caps leave a ~1.5 m diagonal slot through to the
            # empty lot behind the city. Seal it with a hidden collision-only wall between their corners.
            if on_ring:
                dx = 1.0 if x > 0 else -1.0
                dy = 1.0 if y > 0 else -1.0
                c_yaw = math.degrees(math.atan2(dx, -dy))
                spawn_blocking_mass("RingCornerBlock_%02d" % corner_i,
                                    (x + dx * 12.75, y + dy * 12.75, 4.5), c_yaw, (3.8, 0.5, 9.0),
                                    _ensure_core_material(), tags=["CollisionBarrier", "RingCornerBlock"], hidden=True)

    # back-row skyline towers beyond the outer ring
    sky = []
    for k, x in enumerate((-160.0, -80.0, 0.0, 80.0, 160.0)):
        sky.append((x, -224.0 - (k % 2) * 12.0, 0.0, 1.9 + 0.15 * (k % 3)))
        sky.append((x, 224.0 + (k % 2) * 12.0, 0.0, 2.0 + 0.15 * ((k + 1) % 3)))
    for k, y in enumerate((-160.0, -80.0, 0.0, 80.0, 160.0)):
        sky.append((-224.0 - (k % 2) * 12.0, y, 90.0, 2.0 + 0.15 * (k % 3)))
        sky.append((224.0 + (k % 2) * 12.0, y, 90.0, 1.9 + 0.15 * ((k + 1) % 3)))
    for (sx, sy) in ((-1, -1), (1, -1), (-1, 1), (1, 1)):
        sky.append((sx * 220.0, sy * 220.0, 0.0, 2.4))
    for i, (x, y, yaw, sc) in enumerate(sky):
        place_centered("tower", (x, y), yaw, sc, "Sky_%02d" % i)
    L("boundary dressing: endcaps=%d two_arm_corners=%d sky=%d" % (endcap_i, corner_i, len(sky)))


def inside_any_cell(x, y):
    for (cx, cy), _, _ in CELLS:
        if abs(x - cx) <= 26.01 and abs(y - cy) <= 26.01:
            return True
    return False


# ---------------------------------------------------------------------------------------------
# Gameplay props
# ---------------------------------------------------------------------------------------------
CAN_MESH = PROPS + "/arizona_can_merged/StaticMeshes/ArizonaCan"  # kept for reference; no pickups are spawned now
TRASH_MESH = PROPS + "/trash_can_merged/StaticMeshes/TrashCan"
HALO_MESH = "/Engine/BasicShapes/Plane"
HALO_MAT = ROOT + "/Bike/FX/M_Halo"
HALO_SCALE = 3.6          # 100 cm plane -> 3.6 m ring (ring art fills ~90% of the quad)
HALO_CENTER_Z = 1.50      # metres: lowered so the ring arcs almost into the road and you ride through it
# Lane-aligned rings: one at every intersection arm exit, sitting in the right-hand car lane
# just past the crosswalk. Lane centre offsets come from the road-kit cross-section
# (car1 = -1.4 m, car2 = +1.8 m); inset is measured inward from the straight-tile edge.
HALO_CAR1_X = -1.4        # proper-side car lane for traffic running local -Y (outgoing at end +1)
HALO_CAR2_X = 1.8         # proper-side car lane for traffic running local +Y (outgoing at end -1)
HALO_LANE_INSET = 2.4     # metres past the 12 m intersection edge (14.4 m from intersection centre)
HALO_RAMP_Z = 1.50        # ring centre above the construction deck top (world 2.55 m)
HALO_AIR_Z = 1.70         # world centre for kicker air rings (1.55 m above the 0.15 m sidewalk)
HALO_AIR_LIP_PAST = 1.9   # metres past the kicker high edge


def spawn_halo(label, x_m, y_m, nx, ny, center_z=HALO_CENTER_Z, extra_tags=None):
    """Golden loop ring: vertical two-sided ring quad spanning its path, normal along the travel direction."""
    global SPAWN_COUNT
    loc = unreal.Vector(x_m * 100.0, y_m * 100.0, center_z * 100.0)
    # Plane normal is local +Z. Pitch 90 stands it vertical; the actor yaw points the
    # plane's normal along the direction the rider crosses.
    yaw = math.degrees(math.atan2(ny, nx))
    rot = unreal.Rotator(roll=0.0, pitch=90.0, yaw=yaw)
    a = EAS.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    a.set_actor_label(label)
    a.set_actor_scale3d(unreal.Vector(HALO_SCALE, HALO_SCALE, 1.0))
    smc = a.static_mesh_component
    smc.set_static_mesh(get_mesh(HALO_MESH))
    mat = unreal.load_asset(HALO_MAT)
    if mat is None:
        raise RuntimeError("missing halo material " + HALO_MAT)
    smc.set_material(0, mat)
    smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    tags = [unreal.Name("Halo")]
    for t in (extra_tags or []):
        tags.append(unreal.Name(t))
    a.set_editor_property("tags", tags)
    SPAWN_COUNT += 1
    return a


def build_gameplay():
    pots = []
    # potholes spread over all 5 loops (Arizona can pickups removed)
    for li, sname, k, sid, c, yaw in STRAIGHTS:
        if li == 2:  # centre loop: one pothole on every straight
            pots.append((sid, (-1.2, 0.8, -0.6, 1.1)[(k + STRAIGHT_INDEX[sid]) % 4], -520.0, (k + li) % 3))
        elif li >= 0:
            if k == 1:
                pots.append((sid, (-1.2, 1.3, 0.0, -0.7)[li % 4], -420.0, li % 3))
        elif li == -1:  # outer ring: 8 potholes
            num = int(sid[1:])
            if num % 6 == 4:
                pots.append((sid, (-1.1, 1.2, 0.0, -0.8)[(num // 6) % 4], 300.0, num % 3))
        else:  # connectors: 4 potholes
            num = int(sid[1:])
            if num % 4 == 3:
                pots.append((sid, (0.9, -1.0, 0.3, -0.4)[(num // 4) % 4], -300.0, num % 3))
    for i, (sid, lx, ly, var) in enumerate(pots):
        c = STRAIGHT_CENTER[sid]
        yaw = STRAIGHT_YAW[sid]
        x, y = local_to_world(c, yaw, lx, ly / 100.0)
        vnames = ("A_Decal", "B_Decal", "C_Decal")
        spawn_part("Pothole_%d" % (i + 1), TILE_MESH.format("SM_Pothole_" + vnames[var % 3]), (x, y, 0.0),
                   yaw + 20.0 + i * 37.0, 0.82, tags=["Pothole"], collision="none")

    # Golden lane rings: one at every open intersection arm, placed at the outgoing end of the
    # straight tile in that direction's right-hand car lane. A rider who turns right into the
    # street (or rides straight through in-lane) passes through the ring just past the crosswalk
    # and gets the speed boost without leaving the carriageway / proper side of the centre line.
    intersection_keys = {(int(round(px)), int(round(py))) for (px, py) in ALL_INTERSECTIONS}
    halo_spots = []
    halo_i = 0
    halo_log = []
    for li, sname, k, sid, c, yaw in STRAIGHTS:
        for end_sign in (-1, 1):
            inter = local_to_world(c, yaw, 0.0, end_sign * 24.0)
            if (int(round(inter[0])), int(round(inter[1]))) not in intersection_keys:
                continue  # mid-block seam between two straights, not an intersection arm
            # end_sign +1: traffic leaves the intersection toward local -Y on the local -X side (car1)
            # end_sign -1: traffic leaves toward local +Y on the local +X side (car2)
            lane_x = HALO_CAR1_X if end_sign > 0 else HALO_CAR2_X
            lane_y = end_sign * (12.0 - HALO_LANE_INSET)
            nx, ny = rot2(0.0, -float(end_sign), yaw)
            hx, hy = local_to_world(c, yaw, lane_x, lane_y)
            halo_i += 1
            spawn_halo("Halo_%02d" % halo_i, hx, hy, nx, ny)
            halo_spots.append((sid, end_sign, lane_x, hx, hy, nx, ny))
            if len(halo_log) < 12:
                halo_log.append("%s/%+d(%.1f,%.1f)" % (sid, end_sign, hx, hy))
    car1_n = sum(1 for h in halo_spots if h[2] == HALO_CAR1_X)
    car2_n = sum(1 for h in halo_spots if h[2] == HALO_CAR2_X)
    L("halos=%d lane-arms=%d car1=%d car2=%d inset=%.1f sample=%s" %
      (halo_i, len(halo_spots), car1_n, car2_n, HALO_LANE_INSET, " ".join(halo_log)))

    # green mesh trash cans (solid obstacles) + concrete street bins + hydrants + street lights + traffic lights
    trashcar_i = 0
    for li, (cx, cy) in enumerate(LOOPS):
        spots = [("S", 0, 6.75, 3.4, 20.0), ("E", 1, -6.75, -4.2, 0.0)]
        for sname, k, lx, ly, extra in spots:
            sid = "L%d%s%d" % (li, sname, k)
            c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
            x, y = local_to_world(c, yaw, lx, ly)
            trashcar_i += 1
            spawn_part("TrashCan_%d" % trashcar_i, TRASH_MESH, (x, y, 0.15), yaw + extra, 1.0,
                       tags=["TrashCan"], collision="mesh")
            SIDEWALK_PROPS.append((x, y, 0.7))
        for sname, k, lx, ly, extra in [("N", 0, -6.75, 4.0, 15.0), ("W", 1, 6.75, 4.4, 40.0)]:
            sid = "L%d%s%d" % (li, sname, k)
            c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
            x, y = local_to_world(c, yaw, lx, ly)
            for p in GROUPS["bin"]:
                spawn_part("StreetBin_%d" % trashcar_i, p, (x, y, 0.15), yaw + extra, 1.0)
            SIDEWALK_PROPS.append((x, y, 0.7))

    # hydrants: one per corner loop + a couple on centre loop
    hyd = [("L0N0", 6.85, 6.2), ("L1W0", -6.85, -6.4), ("L3E0", 6.85, -6.0), ("L4S1", -6.85, 6.0), ("L2S1", 6.85, -6.2)]
    for i, (sid, lx, ly) in enumerate(hyd):
        c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        for p in GROUPS["hydrant"]:
            spawn_part("Hydrant_%d" % (i + 1), p, (x, y, 0.15), yaw, 1.0)
        SIDEWALK_PROPS.append((x, y, 0.6))

    # a few ring / connector bins, trash cans and hydrants
    extra_props = [("R03", 6.75, 3.2, 20.0, "trash"), ("R27", -6.75, -3.4, 0.0, "trash"),
                   ("R15", -6.75, 4.0, 15.0, "bin"), ("R39", 6.75, 4.2, 40.0, "bin"),
                   ("R08", 6.85, -5.6, 0.0, "hydrant"), ("R31", -6.85, 5.8, 0.0, "hydrant"),
                   ("C03", -6.75, 3.0, 25.0, "trash"), ("C11", 6.75, -3.0, 10.0, "bin")]
    for i, (sid, lx, ly, extra, kind) in enumerate(extra_props):
        c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        if kind == "trash":
            trashcar_i += 1
            spawn_part("TrashCan_%d" % trashcar_i, TRASH_MESH, (x, y, 0.15), yaw + extra, 1.0, tags=["TrashCan"], collision="mesh")
        elif kind == "bin":
            for p in GROUPS["bin"]:
                spawn_part("StreetBin_R%d" % i, p, (x, y, 0.15), yaw + extra, 1.0)
        else:
            for p in GROUPS["hydrant"]:
                spawn_part("Hydrant_R%d" % i, p, (x, y, 0.15), yaw, 1.0)
        SIDEWALK_PROPS.append((x, y, 0.7))

    # street lights: quincunx one per straight, ring every other straight, one per connector, at the curb
    idx = 0
    ring_i = 0
    conn_i = 0
    for li, sname, k, sid, c, yaw in STRAIGHTS:
        if li == -1:
            ring_i += 1
            if ring_i % 2 == 0:
                continue
        elif li == -2:
            conn_i += 1
            if conn_i % 2 == 0:
                continue
        idx += 1
        east = (idx % 2 == 0)
        lx = (6.3 if east else -6.3)   # curb-side: 0.30 m from the 6.0 m road edge
        ly = (-5.5 if east else 5.5)
        x, y = local_to_world(c, yaw, lx, ly)
        ayaw = yaw + (90.0 if east else 270.0)
        for p in GROUPS["streetlight"]:
            spawn_part("StreetLight_%s" % sid, p, (x, y, 0.15), ayaw, 1.0)
        SIDEWALK_PROPS.append((x, y, 0.7))

    # traffic lights (corner signal poles): removed from the map at the user's request — no TrafficLight_* actors spawned

    # manholes + storm drains scattered on loop straights (+ a few on the ring)
    man_i = 0
    drain_i = 0
    for li, sname, k, sid, c, yaw in STRAIGHTS:
        if li < 0:
            continue
        gi = int(sid[1]) + int(k) + (ord(sname) % 7) + li
        if gi % 2 == 0:
            mx = -140.0 if gi % 4 == 0 else 180.0
            my = 450.0 if gi % 3 == 0 else -350.0
            x, y = local_to_world(c, yaw, mx / 100.0, my / 100.0)
            man_i += 1
            mesh = "SM_Manhole_Cover_A" if man_i % 2 == 0 else "SM_Manhole_Cover_B"
            spawn_part("Manhole_%s" % sid, TILE_MESH.format(mesh), (x, y, 0.0), yaw + 20.0, 1.0, collision="none")
        if gi % 4 == 1:
            dx, dy, extra = (5.75, 9.5, 0.0) if gi % 8 == 1 else (-5.75, -9.5, 180.0)
            x, y = local_to_world(c, yaw, dx, dy)
            drain_i += 1
            spawn_part("Drain_%s" % sid, TILE_MESH.format("SM_StormDrain_A"), (x, y, 0.0), yaw + extra, 1.0, collision="none")
    for ri, sid in enumerate(RING_SIDS):
        c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
        if ri % 6 == 1:
            x, y = local_to_world(c, yaw, -1.4 if ri % 12 == 1 else 1.8, 0.4 if ri % 3 == 0 else -0.35)
            man_i += 1
            mesh = "SM_Manhole_Cover_A" if man_i % 2 == 0 else "SM_Manhole_Cover_B"
            spawn_part("Manhole_%s" % sid, TILE_MESH.format(mesh), (x, y, 0.0), yaw + 20.0, 1.0, collision="none")
        if ri % 10 == 5:
            x, y = local_to_world(c, yaw, 5.75 if ri % 20 == 5 else -5.75, 9.5 if ri % 20 == 5 else -9.5)
            drain_i += 1
            spawn_part("Drain_%s" % sid, TILE_MESH.format("SM_StormDrain_A"), (x, y, 0.0), yaw + (0.0 if ri % 20 == 5 else 180.0), 1.0, collision="none")
    L("straights=%d potholes=%d manholes=%d drains=%d" % (len(STRAIGHTS), len(pots), man_i, drain_i))


# ---------------------------------------------------------------------------------------------
# Parked vehicles
# ---------------------------------------------------------------------------------------------
def place_group_center(kind, anchor_m, yaw, scale, label, z=0.0, collision="mesh"):
    mn, mx = aabb_for(kind)
    pivot = ((mn[0] + mx[0]) * 0.5, (mn[1] + mx[1]) * 0.5, mn[2])
    rx, ry = rot2(pivot[0] * scale / 100.0, pivot[1] * scale / 100.0, yaw)
    loc = (anchor_m[0] - rx, anchor_m[1] - ry, z - pivot[2] * scale / 100.0)
    for i, p in enumerate(GROUPS[kind]):
        spawn_part("%s_%d" % (label, i), p, loc, yaw, scale, collision=collision)


PARKED_SIDS = set()
SIDEWALK_PROPS = []


def build_vehicles():
    # (label, kind, straight id, local x, local y, yaw offset, scale) - parking lane at local +4.65 m.
    # Vehicles v2 are single meshes authored in metres, front local -Y after glTF import -> yaw + 180 to match
    # the old mesh orientation (old front was +Y).
    cars = [
        ("Truck_Parked", "boxtruck", "L2S0", 4.65, -3.0, 0.0, 1.0),
        ("Taxi_Parked_C", "taxi", "L2E1", 4.65, 5.6, 0.0, 1.0),
        ("Bus_Parked", "bus", "L2W0", 4.65, 0.0, 0.0, 1.0),
        ("Taxi_Parked_TL", "taxi", "L0N0", 4.65, 4.6, 0.0, 1.0),
        ("Car_Green_TL", "car_green", "L0W1", 4.70, -3.6, 0.0, 1.0),
        ("Car_Van_TR", "car_van", "L1N1", 4.70, 3.4, 0.0, 1.0),
        ("Taxi_Parked_TR", "taxi", "L1E0", 4.65, -4.2, 0.0, 1.0),
        ("Truck_Parked_BL", "boxtruck", "L3S0", 4.65, 3.2, 0.0, 1.0),
        ("Car_Green_BL", "car_green", "L3E1", 4.70, 4.2, 0.0, 1.0),
        ("Car_Van_BR", "car_van", "L4W0", 4.70, -3.8, 0.0, 1.0),
        ("Taxi_Parked_BR", "taxi", "L4S1", 4.65, -4.4, 0.0, 1.0),
        # parked police car (same mesh as the runtime chase car)
        ("Police_Parked", "car_police", "L4N1", 4.70, 3.4, 0.0, 1.0),
        # outer ring parked cars
        ("Taxi_Parked_R1", "taxi", "R02", 4.65, -4.0, 0.0, 1.0),
        ("Car_Van_R2", "car_van", "R20", 4.70, 3.6, 0.0, 1.0),
        ("Truck_Parked_R3", "boxtruck", "R32", 4.65, 2.2, 0.0, 1.0),
        ("Car_Green_R4", "car_green", "R42", 4.70, -3.0, 0.0, 1.0),
    ]
    for label, kind, sid, lx, ly, yaw_off, sc in cars:
        c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        place_group_center(kind, (x, y), yaw + 180.0 + yaw_off, sc, label, z=0.0)
        PARKED_SIDS.add(sid)


# ---------------------------------------------------------------------------------------------
# Construction ramp zones on clear sidewalks
# ---------------------------------------------------------------------------------------------
def _tile_local(c, yaw, px, py):
    dx, dy = px - c[0], py - c[1]
    a = math.radians(yaw)
    cs, sn = math.cos(a), math.sin(a)
    return (dx * cs + dy * sn, -dx * sn + dy * cs)


def _sidewalk_clear(sid, side, x_lo, x_hi, y_lo, y_hi):
    c, yaw = STRAIGHT_CENTER[sid], STRAIGHT_YAW[sid]
    for (px, py, r) in SIDEWALK_PROPS:
        lx, ly = _tile_local(c, yaw, px, py)
        if (side * lx) > x_lo - r and (side * lx) < x_hi + r and ly > y_lo - r and ly < y_hi + r:
            return False
    return True


def build_construction_zones():
    """Ramp sets live on the sidewalks (lane traffic untouched): ramp up -> 4x4 scaffold deck (top 0.90 m above
    the sidewalk) -> ramp rotated 180 as the down ramp, with a barricade + two barrels in the parking lane
    beside the foot, plus a plywood kicker on the opposite sidewalk where it is clear.

    Spread across 13 clear straights: 1 centre loop (Zone1 = L2S1, anchor for -BikeRampTest), 4 outer loops
    (different sides of each block), 4 outer-ring quarters, 4 connector avenues. Each straight is used once,
    parked-car straights are skipped, and footprints are checked against every sidewalk prop."""
    ramp = ck_mesh("Ramps", "SM_Kit_Ramp_Construction_3m6")
    deck = ck_mesh("Ramps", "SM_Kit_Deck_Construction_4x4")
    kicker = ck_mesh("Ramps", "SM_Kit_Ramp_Kicker_2m4")
    barrel = ck_mesh("Ramps", "SM_Kit_Barrel_Construction")
    zs = 0.15

    used = set()

    def pick(cands, side_order=(1.0, -1.0)):
        for (li, sname, k, sid, c, yaw) in cands:
            if sid in used or sid in PARKED_SIDS:
                continue
            for side in side_order:
                if _sidewalk_clear(sid, side, 6.0, 10.0, -6.6, 6.6):
                    used.add(sid)
                    return (sid, side, c, yaw)
        return None

    picks = []
    # 1) centre loop first (Zone1 stays on L2S1 for the -BikeRampTest anchor)
    z = pick([st for st in STRAIGHTS if st[0] == 2])
    if z:
        picks.append(z)
    else:
        L("construction zone centre loop: no clear straight")
    # 2) one per outer loop, preferring a different block side each (S / E / N / W), alternating the sidewalk side;
    #    falls back to another clear straight on the same block (e.g. loop 1's east side is blocked)
    for li, (lside, so) in ((0, ("S", (1.0, -1.0))), (1, ("E", (-1.0, 1.0))),
                            (3, ("N", (1.0, -1.0))), (4, ("W", (-1.0, 1.0)))):
        z = pick([st for st in STRAIGHTS if st[0] == li and st[1] == lside], so)
        if z is None:
            z = pick([st for st in STRAIGHTS if st[0] == li], so)
        if z:
            picks.append(z)
        else:
            L("construction zone loop %d: no clear straight" % li)
    # 3) outer ring: one per quarter (the four sides of the ring)
    ring = [st for st in STRAIGHTS if st[0] == -1]
    for qi in range(4):
        z = pick(ring[qi * 12:(qi + 1) * 12], (1.0, -1.0) if qi % 2 == 0 else (-1.0, 1.0))
        if z:
            picks.append(z)
        else:
            L("construction zone ring quarter %d: no clear straight" % qi)
    # 4) connectors: one per direction pair of avenues (south / north / west / east)
    conn = [st for st in STRAIGHTS if st[0] == -2]
    for gi in range(4):
        z = pick(conn[gi * 4:(gi + 1) * 4], (1.0, -1.0) if gi % 2 == 0 else (-1.0, 1.0))
        if z:
            picks.append(z)
        else:
            L("construction zone connector group %d: no clear straight" % gi)

    zone_i = 0
    ramp_loops = 0
    air_loops = 0
    for (sid, side, c, yaw) in picks:
        zone_i += 1
        bx = side * 8.0
        nx, ny = rot2(0.0, 1.0, yaw)  # tile-local +Y travel direction (ramp up -> deck -> ramp down)
        # ramp up: mesh foot at its origin; Blender +Y is uphill -> yaw + 180 points uphill along tile +Y
        x, y = local_to_world(c, yaw, bx, -6.2)
        spawn_part("Zone%d_RampUp" % zone_i, ramp, (x, y, zs), yaw + 180.0, 1.0, tags=["ConstructionRamp"])
        # deck centre at tile y 0: ramp high edge lands at y = -2.0, down-ramp high edge at y = +2.0
        x, y = local_to_world(c, yaw, bx, 0.0)
        spawn_part("Zone%d_Deck" % zone_i, deck, (x, y, zs), yaw, 1.0, tags=["ConstructionRamp"])
        # golden ramp loop: ride up the ramp and straight through the ring over the deck
        spawn_halo("Halo_Ramp%02d" % zone_i, x, y, nx, ny, center_z=zs + 0.90 + HALO_RAMP_Z,
                   extra_tags=["HaloRamp"])
        ramp_loops += 1
        # ramp down: rotated 180, its foot at tile y +6.2
        x, y = local_to_world(c, yaw, bx, 6.2)
        spawn_part("Zone%d_RampDown" % zone_i, ramp, (x, y, zs), yaw, 1.0, tags=["ConstructionRamp"])
        # parking-lane dressing beside the foot (road level) — barricades removed at the user's request
        for bi, ly in enumerate((-8.5, 8.6)):
            x, y = local_to_world(c, yaw, side * 5.15, ly)
            spawn_part("Zone%d_Barrel_%d" % (zone_i, bi + 1), barrel, (x, y, 0.0), 0.0, 1.0, tags=["ConstructionProp"])
        # loose traffic cones: removed from the map at the user's request — no Zone*_Cone_* actors spawned
        # kicker on the opposite sidewalk if clear (2.4 x 2.0 m, 0.50 m rise)
        if _sidewalk_clear(sid, -side, 6.6, 9.4, -9.9, -7.3):
            x, y = local_to_world(c, yaw, -side * 8.0, -8.6)
            spawn_part("Zone%d_Kicker" % zone_i, kicker, (x, y, zs), yaw + 180.0, 1.0, tags=["ConstructionRamp"])
            # golden air loop past the kicker lip (only collects while airborne)
            ax, ay = local_to_world(c, yaw, -side * 8.0, -8.6 + 2.0 + HALO_AIR_LIP_PAST)
            spawn_halo("Halo_Air%02d" % zone_i, ax, ay, nx, ny, center_z=HALO_AIR_Z,
                       extra_tags=["HaloAir"])
            air_loops += 1
        L("construction zone %d: %s side=%+d" % (zone_i, sid, int(side)))
    L("construction zones=%d ramp_loops=%d air_loops=%d" % (zone_i, ramp_loops, air_loops))


def build_custom_sidewalk_ramp():
    """Player-built sky ramp on the south sidewalk of the C08/C09 avenue: three
    SM_Sidewalk_DeadEnd_Apron_24x1_5 slabs form an up ramp (10 deg), a flat top at z ~= 4.25 m,
    and a down ramp, spanning x = -9363..-16437 at y ~= 2683. The gold loop sits on the flat top."""
    apron = ck_mesh("Sidewalk", "SM_Sidewalk_DeadEnd_Apron_24x1_5")
    tags = ["DeadEndApron", "CustomRamp"]
    # up ramp (east end on the sidewalk, rising west to the plateau)
    spawn_part("DeadEndApron_03_S3", apron, (-105.62959564208984, 27.5574929, 2.0942391990625), 0.0, 1.0,
               tags=tags, collision="mesh", pitch=-10.0)
    # flat top
    spawn_part("DeadEndApron_03_S2", apron, (-129.11390655517578, 27.557492904663086, 4.088649139404297), 0.0, 1.0,
               tags=tags, collision="mesh")
    # down ramp (descending west back to the sidewalk)
    spawn_part("DeadEndApron_03_S5", apron, (-152.37092086766388, 27.5574929, 2.0362589293714905),
               -0.3486433025780116, 1.0, tags=tags, collision="mesh",
               pitch=9.862030191412146, roll=1.5905707157515248)
    # ring centred on the flat top, normal along the ramp travel direction (X), 1.50 m above the deck top
    spawn_halo("Halo_CustomRamp", -129.11390655517578, 26.832492904663086, 1.0, 0.0,
               center_z=5.754149139404297, extra_tags=["HaloRamp"])
    L("custom sidewalk ramp + ring: top=(%.2f, %.2f, %.2f) ring_z=%.2f" %
      (-129.11390655517578, 26.832492904663086, 4.254149139404297, 5.754149139404297))


# ---------------------------------------------------------------------------------------------
# Roof water towers on selected buildings
# ---------------------------------------------------------------------------------------------
def build_roof_props():
    chosen = []
    for pref in ("Cell0S_homes", "Cell1N_homes", "Cell3S_homes", "Cell4N_brown", "Cell2N_homes"):
        for lbl in BUILD_INFO:
            if lbl.startswith(pref) and "facade" in BUILD_INFO[lbl]:
                chosen.append(lbl)
                break
    L("water tower roofs: %s" % chosen)
    for i, lbl in enumerate(chosen[:5]):
        info = BUILD_INFO[lbl]
        cx, cy, height = facade_axis_point(info["kind"], info["facade"], info["facing"], info["scale"])
        off = 1.8 if i % 2 == 0 else -1.8
        rx, ry = rot2(off, off * 0.4, info["facing"])
        place_group_center("watertower", (cx + rx, cy + ry), 25.0 + i * 62.0, 1.0, "WaterTower_%d" % (i + 1),
                           z=height - 0.1, collision="none")


# ---------------------------------------------------------------------------------------------
# Map shell: duplicate Lvl_FeelTest -> Lvl_City, strip old actors, keep sky rig, retune sun/fog/floor
# ---------------------------------------------------------------------------------------------
def build_shell():
    global EAS
    src = ROOT + "/Maps/Lvl_FeelTest"
    dst = ROOT + "/Maps/Lvl_City"
    map_file = ("/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/"
                "signature-required_ue/SignatureRequired/Content/SignatureRequired/Maps/Lvl_City.umap")
    if os.path.exists(map_file):
        os.remove(map_file)
        L("removed stale Lvl_City.umap")
    ok = EAL.duplicate_asset(src, dst)
    L("duplicate Lvl_FeelTest -> Lvl_City: %r" % ok)
    unreal.EditorLoadingAndSavingUtils.load_map(dst)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    keep_classes = ("DirectionalLight", "SkyLight", "SkyAtmosphere")
    floor = None
    dome = None
    for a in list(EAS.get_all_level_actors()):
        cls = a.get_class().get_name()
        lab = a.get_actor_label()
        if cls in keep_classes:
            continue
        if lab == "SkyDome":
            dome = a
            continue
        if lab in ("Floor", "CityGround"):
            floor = a
            continue
        EAS.destroy_actor(a)
    if floor is not None:
        floor.set_actor_location(unreal.Vector(0.0, 0.0, -12.0), False, False)
        floor.set_actor_scale3d(unreal.Vector(700.0, 700.0, 0.2))
        try:
            floor.static_mesh_component.set_material(0, unreal.load_asset(MATS + "/M_CityGround"))
        except Exception as ex:
            L("floor material error %r" % (ex,))
        floor.set_actor_label("CityGround")
    if dome is not None:
        L("skydome kept scale=%s" % (tuple(dome.get_actor_scale3d().to_tuple()),))
    for a in EAS.get_all_level_actors():
        cls = a.get_class().get_name()
        if cls == "DirectionalLight":
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-38.0, yaw=35.0), False)
            try:
                a.light_component.set_intensity(6.75)  # sun dimmed 10% (7.5 -> 6.75): hard light was a touch too bright
                a.light_component.set_light_color(unreal.LinearColor(1.0, 0.95, 0.86, 1.0), True)
            except Exception as ex:
                L("sun tweak err %r" % (ex,))
        elif cls == "SkyLight":
            try:
                a.light_component.set_intensity(1.35)
            except Exception as ex:
                L("skylight tweak err %r" % (ex,))
    try:
        fog = EAS.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 300.0),
                                         unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
        fog.set_actor_label("CityFog")
        comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        for k, v in (("fog_density", 0.0085), ("fog_height_falloff", 0.10), ("start_distance", 3200.0),
                     ("fog_max_opacity", 0.82)):
            try:
                comp.set_editor_property(k, v)
            except Exception as ex:
                L("fog prop %s err %r" % (k, ex))
        L("fog spawned density=%s start=%s" % (comp.get_editor_property("fog_density"), comp.get_editor_property("start_distance")))
    except Exception:
        L("fog spawn failed: " + traceback.format_exc())

    # PlayerStart: centre loop east side (x=36 m), facing +Y, clear of pickups/police
    ps = EAS.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(3600.0, 1200.0, 70.0),
                                    unreal.Rotator(roll=0.0, pitch=0.0, yaw=270.0))
    ps.set_actor_label("PlayerStart")
    return world


STRAIGHTS = []
RING_SIDS = []
CONN_SIDS = []
STRAIGHT_CENTER = {}
STRAIGHT_YAW = {}
STRAIGHT_INDEX = {}


def main():
    global EAS, WORLD, EAL, STRAIGHTS
    try:
        EAL = unreal.EditorAssetLibrary
        world = build_shell()
        STRAIGHTS = build_roads()
        for i, (li, sname, k, sid, c, yaw) in enumerate(STRAIGHTS):
            STRAIGHT_CENTER[sid] = c
            STRAIGHT_YAW[sid] = yaw
            STRAIGHT_INDEX[sid] = i
        L("straights: %d" % len(STRAIGHTS))
        build_cells()
        build_boundary_dressing()
        build_gameplay()
        build_vehicles()
        build_construction_zones()
        build_custom_sidewalk_ramp()
        build_roof_props()
        L("spawned actors: %d" % SPAWN_COUNT)
        pk = world.get_outermost()
        ok1 = unreal.EditorLoadingAndSavingUtils.save_packages([pk], False)
        ok2 = unreal.EditorLoadingAndSavingUtils.save_current_level()
        L("saved packages=%r level=%r" % (ok1, ok2))
        actors = EAS.get_all_level_actors()
        L("total actors in Lvl_City: %d" % len(actors))
        counts = {}
        for a in actors:
            cls = a.get_class().get_name()
            counts[cls] = counts.get(cls, 0) + 1
        L("classes: %s" % counts)
        L("DONE")
    except Exception:
        L(traceback.format_exc())


main()
