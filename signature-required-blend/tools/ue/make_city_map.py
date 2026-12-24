"""Build Lvl_City: a 2x3-block Manhattan-style courier loop (288 m lap) from the road kit + City assets.

Run headless:
  UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=tools/ue/make_city_map.py -unattended -nosplash -nullrhi -nopause

Layout (metres, UE world X/Y; loop road centre lines at x=0/72, y=0/72):
  - 4x SM_Road_Intersection_24x24 at the corners (0,0) (72,0) (72,72) (0,72)
  - 2 straights per side (24 m each) -> 288 m lap; one-way loop: bottom +X, right +Y, top -X, left -Y
  - two-way street: double-white centre line, player spawns and rides down the middle; moving traffic both ways
    (C++ ASignatureTraffic drives CCW inner lane / CW outer lane); parking lane (+4.7 m local X) on the outside
  - 1 straight + 2 sidewalks continuing outwards from each outward intersection arm (cross-street stubs)
  - inner block (52x52 m) lined with brownstones / classic home rows / towers; outer ring behind the sidewalk
  - 8 Arizona can pickups + 8 pothole decals along the street centre / lanes + 4 green trash cans + traffic
"""
import math
import os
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
    "taxi": parts(CITY + "/Vehicles/taxi_checker", ["Object_4", "Object_6", "Object_8", "Object_10", "Object_12"]),
    "boxtruck": parts(CITY + "/Vehicles/box_truck", ["Truck_TruckMt_0", "Truck_glassmt_0"]),
    "bus": [CITY + "/Vehicles/city_bus/StaticMeshes/city_bus"],
    "car_green": parts(CITY + "/Vehicles/car_pack", ["Object_4", "Object_6", "Object_8", "Object_10", "Object_12"]),
    "car_police": parts(CITY + "/Vehicles/car_pack", ["Object_14", "Object_16", "Object_18", "Object_20", "Object_22"]),
    "car_van": parts(CITY + "/Vehicles/car_pack", ["Object_24", "Object_26", "Object_28", "Object_30", "Object_32", "Object_34"]),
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
def setup():
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    # ground material
    FX = unreal.MaterialEditingLibrary
    EAL = unreal.EditorAssetLibrary
    gpath = MATS + "/M_CityGround"
    if not EAL.does_asset_exist(gpath):
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_CityGround", MATS, unreal.Material, unreal.MaterialFactoryNew())
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        vp = FX.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 0)
        vp.set_editor_property("default_value", unreal.LinearColor(0.13, 0.14, 0.155, 1.0))
        FX.connect_material_property(vp, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
        r = FX.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, 200)
        r.set_editor_property("parameter_name", "Roughness")
        r.set_editor_property("default_value", 0.95)
        FX.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
        EAL.save_loaded_asset(mat)
    return eas, world, EAL


EAS, WORLD, EAL = None, None, None
SPAWN_COUNT = 0


def spawn_part(label, mesh_path, loc_m, yaw, scale, tags=None, collision="mesh", ignore_pawn=False):
    global SPAWN_COUNT
    mesh = get_mesh(mesh_path)
    loc = unreal.Vector(loc_m[0] * 100.0, loc_m[1] * 100.0, loc_m[2] * 100.0)
    rot = unreal.Rotator(roll=0.0, pitch=0.0, yaw=float(yaw))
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
    if ignore_pawn:
        try:
            smc.set_collision_response_to_channel(unreal.CollisionChannel.ECC_PAWN, unreal.CollisionResponseType.ECR_IGNORE)
        except Exception as ex:
            L("ignore_pawn failed: %r" % (ex,))
    SPAWN_COUNT += 1
    return a


def spawn_tile(label, mesh_name, loc_m, yaw, ignore_pawn=False):
    return spawn_part(label, TILE_MESH.format(mesh_name), (loc_m[0], loc_m[1], 0.0), yaw, 1.0, ignore_pawn=ignore_pawn)


# ---------------------------------------------------------------------------------------------
# Layout: road tiles
# ---------------------------------------------------------------------------------------------
INTERSECTIONS = [
    ("I_SW", (0.0, 0.0)),
    ("I_SE", (72.0, 0.0)),
    ("I_NE", (72.0, 72.0)),
    ("I_NW", (0.0, 72.0)),
]

# loop straights: (id, centre, yaw, tile mesh, variant)   -- local +Y = travel direction
LOOP_STRAIGHTS = [
    ("S1", (24.0, 0.0), 270.0, "SM_Road_Straight_12x24_B"),
    ("S2", (48.0, 0.0), 270.0, "SM_Road_Straight_12x24_B"),
    ("S3", (72.0, 24.0), 0.0, "SM_Road_Straight_12x24_B"),
    ("S4", (72.0, 48.0), 0.0, "SM_Road_Straight_12x24_B"),
    ("S5", (48.0, 72.0), 90.0, "SM_Road_Straight_12x24_B"),
    ("S6", (24.0, 72.0), 90.0, "SM_Road_Straight_12x24_B"),
    ("S7", (0.0, 48.0), 180.0, "SM_Road_Straight_12x24_B"),
    ("S8", (0.0, 24.0), 180.0, "SM_Road_Straight_12x24_B"),
]

# outward cross-street stubs: (id, centre, yaw, mesh)
ARM_STRAIGHTS = [
    ("A_SW_W", (-24.0, 0.0), 90.0, "SM_Road_Straight_12x24_A"),
    ("A_SW_S", (0.0, -24.0), 0.0, "SM_Road_Straight_12x24_B"),
    ("A_SE_S", (72.0, -24.0), 0.0, "SM_Road_Straight_12x24_A"),
    ("A_SE_E", (96.0, 0.0), 90.0, "SM_Road_Straight_12x24_B"),
    ("A_NE_N", (72.0, 96.0), 0.0, "SM_Road_Straight_12x24_B"),
    ("A_NE_E", (96.0, 72.0), 90.0, "SM_Road_Straight_12x24_A"),
    ("A_NW_N", (0.0, 96.0), 0.0, "SM_Road_Straight_12x24_A"),
    ("A_NW_W", (-24.0, 72.0), 90.0, "SM_Road_Straight_12x24_B"),
]

ALL_STRAIGHTS = LOOP_STRAIGHTS + ARM_STRAIGHTS


def build_roads():
    for name, c in INTERSECTIONS:
        spawn_tile("Inter_" + name, "SM_Road_Intersection_24x24", c, 0.0, ignore_pawn=True)
    for sid, c, yaw, mesh in ALL_STRAIGHTS:
        spawn_tile("Road_" + sid, mesh, c, yaw)
        # sidewalks: east local (+8,0) yaw, west local (-8,0) yaw+180
        ex, ey = local_to_world(c, yaw, 8.0, 0.0)
        wx, wy = local_to_world(c, yaw, -8.0, 0.0)
        spawn_tile("Walk_%s_E" % sid, "SM_Sidewalk_Straight_4x24", (ex, ey), yaw, ignore_pawn=True)
        spawn_tile("Walk_%s_W" % sid, "SM_Sidewalk_Straight_4x24", (wx, wy), yaw + 180.0, ignore_pawn=True)

    # manholes: one per loop straight, on the car lanes (local x -140 or +180)
    manholes = [
        ("S1", -140.0, 500.0, "SM_Manhole_Cover_A"),
        ("S2", 180.0, -400.0, "SM_Manhole_Cover_B"),
        ("S3", -140.0, -600.0, "SM_Manhole_Cover_A"),
        ("S4", 180.0, 500.0, "SM_Manhole_Cover_B"),
        ("S5", -140.0, 450.0, "SM_Manhole_Cover_A"),
        ("S6", 180.0, -350.0, "SM_Manhole_Cover_B"),
        ("S7", -140.0, -520.0, "SM_Manhole_Cover_A"),
        ("S8", 180.0, 600.0, "SM_Manhole_Cover_B"),
    ]
    ll = {s[0]: s for s in LOOP_STRAIGHTS}
    for sid, lx, ly, mesh in manholes:
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx / 100.0, ly / 100.0)
        spawn_part("Manhole_" + sid, TILE_MESH.format(mesh), (x, y, 0.0), yaw + 20.0, 1.0, collision="none")

    # storm drains along the curbs near each intersection end
    drains = [
        ("S1", -575.0, -950.0, 180.0, "SM_StormDrain_A"),
        ("S2", 575.0, 950.0, 0.0, "SM_StormDrain_A"),
        ("S3", 575.0, -950.0, 0.0, "SM_StormDrain_A"),
        ("S4", -575.0, 950.0, 180.0, "SM_StormDrain_A"),
        ("S5", 575.0, 950.0, 0.0, "SM_StormDrain_A"),
        ("S6", -575.0, -950.0, 180.0, "SM_StormDrain_A"),
        ("S7", -575.0, 950.0, 180.0, "SM_StormDrain_A"),
        ("S8", 575.0, -950.0, 0.0, "SM_StormDrain_A"),
    ]
    for sid, lx, ly, extra_yaw, mesh in drains:
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx / 100.0, ly / 100.0)
        spawn_part("Drain_" + sid, TILE_MESH.format(mesh), (x, y, 0.0), yaw + extra_yaw, 1.0, collision="none")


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
    BUILD_INFO[label] = deps = {
        "kind": kind, "scale": scale, "yaw": yaw, "loc": loc, "facade": facade_pt,
        "facing": facing_deg, "z": z,
        "mn": mn, "mx": mx,
    }
    return deps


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
    """Facade plane midpoint -> building 'center' point (used to compute roof centres)."""
    mn, mx = aabb_for(kind)
    axis, _ = FACADE[kind]
    depth = ((mx[0] - mn[0]) if axis == "X" else (mx[1] - mn[1])) / 100.0 * scale
    height = (mx[2] - mn[2]) / 100.0 * scale
    c, s = cos_sin(facing_deg)
    # push backwards from facade along -facing by depth/2
    cx = pt[0] - c * depth * 0.5
    cy = pt[1] - s * depth * 0.5
    return cx, cy, height


def pack_span(side_label, start_pt, along_unit, span_len, facing_deg, items, gap=0.15):
    """Lay items [(kind, scale), ...] along the facade line from start_pt in direction along_unit."""
    widths = [width_of(k, s) for k, s in items]
    total = sum(widths)
    if len(items) > 1:
        avail = span_len - gap * (len(items) - 1)
    else:
        avail = span_len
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


def build_buildings():
    # ------------------------------------------------ inner block (10..62 x 10..62)
    # south side: fronts at y=10, facing -Y (270 deg), span x 10..62
    pack_span("InS", (10.0, 10.0), (1.0, 0.0), 52.0, 270.0, [("homes", 1.25), ("brown", 1.2), ("tower", 1.0)])
    # north side: fronts at y=62, facing +Y (90 deg), span x 10..62
    pack_span("InN", (10.0, 62.0), (1.0, 0.0), 52.0, 90.0, [("homes", 1.2), ("brown", 1.2), ("tower", 1.2)])
    # west side: fronts at x=10, facing -X (180 deg), span y 21..51
    pack_span("InW", (10.0, 21.0), (0.0, 1.0), 30.0, 180.0, [("homes", 1.0), ("tower", 1.25)])
    # east side: fronts at x=62, facing +X (0 deg), span y 21..51
    pack_span("InE", (62.0, 21.0), (0.0, 1.0), 30.0, 0.0, [("tower", 1.2), ("brown", 1.0)])

    # ------------------------------------------------ outer ring (taller)
    # south: fronts at y=-10, facing +Y (90), span x 8..64
    pack_span("OutS", (8.0, -10.0), (1.0, 0.0), 56.0, 90.0, [("homes", 1.3), ("brown", 1.25), ("tower", 1.6)])
    # north: fronts at y=82, facing -Y (270), span x 8..64
    pack_span("OutN", (8.0, 82.0), (1.0, 0.0), 56.0, 270.0, [("homes", 1.3), ("brown", 1.25), ("tower", 1.7)])
    # west: fronts at x=-10, facing +X (0), span y 8..64
    pack_span("OutW", (-10.0, 8.0), (0.0, 1.0), 56.0, 0.0, [("homes", 1.3), ("brown", 1.25), ("tower", 1.5)])
    # east: fronts at x=82, facing -X (180), span y 8..64
    pack_span("OutE", (82.0, 8.0), (0.0, 1.0), 56.0, 180.0, [("homes", 1.3), ("brown", 1.25), ("tower", 1.7)])

    # ------------------------------------------------ corner towers (outside corners)
    place_centered("tower", (-19.0, -19.0), 0.0, 1.9, "Corner_SW")
    place_centered("tower", (91.0, -19.0), 90.0, 1.9, "Corner_SE")
    # Corner_NE omitted: that far tower instance rendered with broken WebGPU geometry (thin rods)
    place_centered("tower", (-19.0, 91.0), 90.0, 1.9, "Corner_NW")

    # ------------------------------------------------ cross-street end caps (close the 8 outward arm vistas)
    # outward arm end is 36 m from intersection centre; put the facade ~0.5 m past it facing the loop
    endcaps = [
        ("Cap_W1", (-36.6, 0.0), 0.0, "homes", 1.35),     # SW west arm (faces east)
        ("Cap_S1", (0.0, -36.6), 90.0, "homes", 1.35),    # SW south arm (faces north)
        ("Cap_S2", (72.0, -36.6), 90.0, "homes", 1.3),    # SE south arm
        ("Cap_E1", (108.6, 0.0), 180.0, "homes", 1.35),   # SE east arm (faces west)
        ("Cap_N1", (72.0, 108.6), 270.0, "homes", 1.35),  # NE north arm (faces south)
        ("Cap_E2", (108.6, 72.0), 180.0, "tower", 1.5),   # NE east arm
        ("Cap_N2", (0.0, 108.6), 270.0, "homes", 1.3),    # NW north arm
        ("Cap_W2", (-36.6, 72.0), 0.0, "homes", 1.35),    # NW west arm
    ]
    for lbl, pt, facing, kind, sc in endcaps:
        place_building(kind, pt, facing, sc, lbl)

    # ------------------------------------------------ back-row skyline towers (depth behind the outer ring)
    sky = [
        (8.0, -32.0, 10.0, 2.2), (42.0, -34.0, 45.0, 2.5), (76.0, -31.0, 0.0, 2.0),
        (104.0, 8.0, 90.0, 2.2), (106.0, 42.0, 0.0, 2.6), (103.0, 76.0, 90.0, 2.1),
        (10.0, 104.0, 0.0, 2.3), (46.0, 106.0, 30.0, 2.7), (80.0, 104.0, 0.0, 2.1),
        (-32.0, 14.0, 45.0, 2.4), (-34.0, 50.0, 0.0, 2.2), (-31.0, 84.0, 45.0, 2.3),
        (24.0, -50.0, 0.0, 2.8), (84.0, -50.0, 0.0, 2.4), (-48.0, 36.0, 0.0, 2.6),
        (118.0, 36.0, 0.0, 2.5), (36.0, 118.0, 0.0, 2.7), (-46.0, 104.0, 0.0, 2.5),
    ]
    for i, (x, y, yaw, sc) in enumerate(sky):
        if i == 8:  # far tower instance glitched on WebGPU (rods/blade) - omit
            continue
        place_centered("tower", (x, y), yaw, sc, "Sky_%02d" % i)


# ---------------------------------------------------------------------------------------------
# Gameplay props
# ---------------------------------------------------------------------------------------------
CAN_MESH = PROPS + "/arizona_can_merged/StaticMeshes/ArizonaCan"
TRASH_MESH = PROPS + "/trash_can_merged/StaticMeshes/TrashCan"


def build_gameplay():
    ll = {s[0]: s for s in LOOP_STRAIGHTS}
    # Arizona cans on the bike lane (local x -4.9 m), one per loop straight
    cans = [
        ("S1", 0.2, -5.8), ("S2", -0.2, 6.0), ("S3", 0.1, -5.2), ("S4", 0.3, 5.2),
        ("S5", 0.0, 6.4), ("S6", -0.3, -6.0), ("S7", 0.2, 4.4), ("S8", 0.0, -4.6),
    ]
    for i, (sid, lx, ly) in enumerate(cans):
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        spawn_part("Pickup_ArizonaCan_%d" % (i + 1), CAN_MESH, (x, y, 0.213), yaw + i * 37.0, 2.3,
                   tags=["ArizonaCan"], collision="none")

    # pothole decals on the bike lane (flat overlays, hazard detected by tag)
    pot = [
        ("S1", -1.2, -3.2, 0.82, "A_Decal"),
        ("S2", 1.4, -4.4, 0.82, "B_Decal"),
        ("S3", 0.0, 5.6, 0.82, "C_Decal"),
        ("S4", -1.6, -3.2, 0.82, "A_Decal"),
        ("S5", 1.2, -5.4, 0.82, "B_Decal"),
        ("S6", 0.3, 3.4, 0.82, "C_Decal"),
        ("S7", -0.8, -5.6, 0.82, "A_Decal"),
        ("S8", 1.0, 5.0, 0.82, "B_Decal"),
    ]
    for i, (sid, lx, ly, sc, var) in enumerate(pot):
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        spawn_part("Pothole_%d" % (i + 1), TILE_MESH.format("SM_Pothole_" + var), (x, y, 0.0),
                   yaw + 20.0 + i * 47.0, sc, tags=["Pothole"], collision="none")

    # 4 green mesh trash cans (obstacles) on the sidewalk near the curb
    tc = [
        ("S1", 6.75, -3.5, 15.0), ("S3", -6.75, 3.2, -35.0),
        ("S5", 6.75, 4.2, 40.0), ("S7", -6.75, -4.0, 10.0),
    ]
    for i, (sid, lx, ly, extra_yaw) in enumerate(tc):
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        spawn_part("TrashCan_%d" % (i + 1), TRASH_MESH, (x, y, 0.15), yaw + extra_yaw, 1.0,
                   tags=["TrashCan"], collision="mesh")

    # concrete street bins (decor, solid)
    for i, (sid, lx, ly, extra_yaw) in enumerate([
        ("S2", -6.75, 4.5, 20.0), ("S4", 6.75, 5.0, 0.0), ("S6", -6.75, -4.6, 60.0),
        ("S8", 6.75, -4.3, 10.0), ("S2", 6.75, -6.2, 0.0), ("S6", 6.75, 5.8, 35.0),
    ]):
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        for j, p in enumerate(GROUPS["bin"]):
            spawn_part("StreetBin_%d" % (i + 1), p, (x, y, 0.15), yaw + extra_yaw, 1.0)

    # hydrants
    for i, (sid, lx, ly) in enumerate([
        ("S1", -6.85, -7.5), ("S3", 6.85, -7.2), ("S5", -6.85, 7.0), ("S7", 6.85, 7.6),
    ]):
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        for p in GROUPS["hydrant"]:
            spawn_part("Hydrant_%d" % (i + 1), p, (x, y, 0.15), yaw, 1.0)

    # street lights: one per loop straight, alternating sides, arm over the road
    for i, (sid, c, yaw, mesh) in enumerate(LOOP_STRAIGHTS):
        east = (i % 2 == 0)
        side = 1.0 if east else -1.0
        lx = side * 7.6
        ly = -5.5 if east else 5.5
        x, y = local_to_world(c, yaw, lx, ly)
        phi = 90.0 if east else 270.0
        ayaw = yaw + phi
        for j, p in enumerate(GROUPS["streetlight"]):
            spawn_part("StreetLight_%s_%d" % (sid, j), p, (x, y, 0.15), ayaw, 1.0)

    # traffic lights: 2 per intersection on diagonal sidewalk corners, arms over the road
    for name, c in INTERSECTIONS:
        for k, (ox, oy, yaw_extra) in enumerate([(-8.6, -8.6, 0.0), (8.6, 8.6, 180.0)]):
            x, y = c[0] + ox, c[1] + oy
            for j, p in enumerate(GROUPS["trafficlight"]):
                spawn_part("TrafficLight_%s_%d_%d" % (name, k, j), p, (x, y, 0.15), yaw_extra, 1.0)


# ---------------------------------------------------------------------------------------------
# Vehicles
# ---------------------------------------------------------------------------------------------
def place_group_center(kind, anchor_m, yaw, scale, label, z=0.0, collision="mesh"):
    """Place a multi-part group by its combined local bottom-centre at anchor_m."""
    mn, mx = aabb_for(kind)
    pivot = ((mn[0] + mx[0]) * 0.5, (mn[1] + mx[1]) * 0.5, mn[2])
    rx, ry = rot2(pivot[0] * scale / 100.0, pivot[1] * scale / 100.0, yaw)
    loc = (anchor_m[0] - rx, anchor_m[1] - ry, z - pivot[2] * scale / 100.0)
    for i, p in enumerate(GROUPS[kind]):
        spawn_part("%s_%d" % (label, i), p, loc, yaw, scale, collision=collision)


def build_vehicles():
    ll = {s[0]: s for s in LOOP_STRAIGHTS}
    # (label, kind, straight id, local x, local y, yaw offset, scale)
    # parking lane at local +4.7 m (outer side of the loop)
    cars = [
        ("Truck_Parked", "boxtruck", "S1", 4.65, -7.0, 0.0, 1.0),
        ("Taxi_Parked", "taxi", "S2", 4.65, -5.6, 0.0, 1.0),
        ("Bus_Parked", "bus", "S6", 4.65, 0.0, 90.0, 1.0),
        ("Car_Green", "car_green", "S3", 4.70, 4.2, 0.0, 2.4),
        ("Car_Police", "car_police", "S5", 4.70, 3.0, 0.0, 2.4),
        ("Car_Van", "car_van", "S8", 4.70, -3.8, 0.0, 2.4),
        ("Taxi_Parked_2", "taxi", "S5", 4.65, -6.4, 180.0, 1.0),
    ]
    for label, kind, sid, lx, ly, yaw_off, sc in cars:
        _, c, yaw, _ = ll[sid]
        x, y = local_to_world(c, yaw, lx, ly)
        place_group_center(kind, (x, y), yaw + yaw_off, sc, label, z=0.0)


# ---------------------------------------------------------------------------------------------
# Roadwork blockade on S1 (bottom street, world x ~ 26..31 m): closes the whole roadway so the
# rider has to hop the curb and take the sidewalk (traffic detours onto the north sidewalk via path).
# ---------------------------------------------------------------------------------------------
BARRIER_MESH = CITY + "/Streetscape/barrier_cone_pack/StaticMeshes/"


def place_prop_center(label, mesh_path, anchor_m, yaw, scale, collision="mesh", tags=None):
    a = local_aabb(mesh_path)
    pivot = ((a[0] + a[3]) * 0.5, (a[1] + a[4]) * 0.5, a[2])
    rx, ry = rot2(pivot[0] * scale / 100.0, pivot[1] * scale / 100.0, yaw)
    loc = (anchor_m[0] - rx, anchor_m[1] - ry, (anchor_m[2] if len(anchor_m) > 2 else 0.0) - pivot[2] * scale / 100.0)
    return spawn_part(label, mesh_path, loc, yaw, scale, tags=tags, collision=collision)


def build_roadblock():
    # jersey barriers across the full road width at world x = 29.5 m (alternating yellow painted / concrete)
    for i, y in enumerate((-4.8, -2.4, 0.0, 2.4, 4.8)):
        mesh = "Object_7" if i % 2 == 0 else "Object_6"
        place_prop_center("Roadblock_Barrier_%d" % i, BARRIER_MESH + mesh, (29.5, y, 0.0), 90.0, 10.0, collision="mesh")
    # striped barrels just before the barriers
    for i, y in enumerate((-3.6, 0.0, 3.6)):
        place_prop_center("Roadblock_Barrel_%d" % i, BARRIER_MESH + "Object_14", (26.9, y, 0.0), 15.0 * i, 10.0, collision="mesh")
    # cones scattered on the approach
    cones = [(25.8, -5.3, "Object_3"), (27.4, -2.0, "Object_4"), (25.6, 2.6, "Object_5"),
             (27.6, 5.4, "Object_3"), (24.6, -1.8, "Object_3"), (24.8, 4.1, "Object_4")]
    for i, (x, y, m) in enumerate(cones):
        place_prop_center("Roadblock_Cone_%d" % i, BARRIER_MESH + m, (x, y, 0.0), 20.0 * i, 10.0, collision="none")


# ---------------------------------------------------------------------------------------------
# Roof water towers on selected buildings
# ---------------------------------------------------------------------------------------------
def build_roof_props():
    picks = []
    for lbl, info in BUILD_INFO.items():
        if "facade" in info and info["kind"] in ("homes", "brown", "tower"):
            picks.append((lbl, info))
    # choose a few well-spread roofs (inner-south homes, outer-north homes, outer-west brownstone, inner-east tower)
    chosen = []
    for pref in ("InS_homes", "OutN_homes", "OutW_brown", "InE_tower", "OutE_brown"):
        for lbl in BUILD_INFO:
            if lbl.startswith(pref) and "facade" in BUILD_INFO[lbl]:
                chosen.append(lbl)
                break
    # fallback: pick by kind if names differ
    if not chosen:
        for want in ("homes", "homes", "brown", "tower"):
            for lbl, info in picks:
                if info["kind"] == want and lbl not in chosen:
                    chosen.append(lbl)
                    break
    L("water tower roofs: %s" % chosen)
    for i, lbl in enumerate(chosen[:5]):
        info = BUILD_INFO[lbl]
        cx, cy, height = facade_axis_point(info["kind"], info["facade"], info["facing"], info["scale"])
        # place near a roof corner to look natural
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
    map_file = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required_ue/SignatureRequired/Content/SignatureRequired/Maps/Lvl_City.umap"
    if os.path.exists(map_file):
        os.remove(map_file)
        L("removed stale Lvl_City.umap")
    ok = EAL.duplicate_asset(src, dst)
    L("duplicate Lvl_FeelTest -> Lvl_City: %r" % ok)
    unreal.EditorLoadingAndSavingUtils.load_map(dst)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    keep_classes = ("DirectionalLight", "SkyLight", "SkyAtmosphere")
    fallback_floor = None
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
            fallback_floor = a
            continue
        EAS.destroy_actor(a)

    if fallback_floor is not None:
        fallback_floor.set_actor_location(unreal.Vector(3600.0, 3600.0, -12.0), False, False)
        fallback_floor.set_actor_scale3d(unreal.Vector(420.0, 420.0, 0.2))
        try:
            smc = fallback_floor.static_mesh_component
            smc.set_material(0, unreal.load_asset(MATS + "/M_CityGround"))
        except Exception as ex:
            L("floor material error %r" % (ex,))
        fallback_floor.set_actor_label("CityGround")
    if dome is not None:
        L("skydome kept: mesh=%s scale=%s" % (dome.static_mesh_component.static_mesh.get_name() if dome.static_mesh_component.static_mesh else None, tuple(dome.get_actor_scale3d().to_tuple())))

    # sun: a bit lower/warmer for a late-afternoon city feel
    for a in EAS.get_all_level_actors():
        cls = a.get_class().get_name()
        if cls == "DirectionalLight":
            a.set_actor_rotation(unreal.Rotator(roll=0.0, pitch=-38.0, yaw=35.0), False)
            try:
                a.light_component.set_intensity(7.5)
                a.light_component.set_light_color(unreal.LinearColor(1.0, 0.95, 0.86, 1.0), True)
            except Exception as ex:
                L("sun tweak err %r" % (ex,))
            L("sun set")
        elif cls == "SkyLight":
            try:
                a.light_component.set_intensity(1.35)
            except Exception as ex:
                L("skylight tweak err %r" % (ex,))

    # exponential height fog
    try:
        fog = EAS.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 300.0),
                                         unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
        fog.set_actor_label("CityFog")
        comp = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
        for k, v in (("fog_density", 0.018), ("fog_height_falloff", 0.12), ("start_distance", 1800.0),
                     ("fog_max_opacity", 0.72)):
            try:
                comp.set_editor_property(k, v)
            except Exception as ex:
                L("fog prop %s err %r" % (k, ex))
        L("fog spawned: density=%s start=%s" % (comp.get_editor_property("fog_density"), comp.get_editor_property("start_distance")))
    except Exception:
        L("fog spawn failed: " + traceback.format_exc())

    # PlayerStart at the city spawn (bike lane on S3, facing +Y)
    ps = EAS.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(7200.0, 1800.0, 70.0),
                                    unreal.Rotator(roll=0.0, pitch=0.0, yaw=90.0))
    ps.set_actor_label("PlayerStart")
    return world


def main():
    global EAS, WORLD, EAL
    try:
        EAL = unreal.EditorAssetLibrary
        world = build_shell()
        build_roads()
        build_buildings()
        build_gameplay()
        build_roadblock()
        build_vehicles()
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
