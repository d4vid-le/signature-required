"""Headless audit of Lvl_City after the city patch + vehicle swap (read-only).
Run: UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=tools/ue/audit_city_patch.py -unattended -nosplash -nullrhi -nopause
"""
import unreal, math, collections, traceback

OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/audit_city_patch.txt"
LOG = []
def L(s):
    LOG.append(str(s)); open(OUT, "w").write("\n".join(LOG))

try:
    unreal.EditorLoadingAndSavingUtils.load_map("/Game/SignatureRequired/Maps/Lvl_City")
    EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actors = EAS.get_all_level_actors()
    L("actors=%d" % len(actors))
    by_prefix = collections.Counter()
    labels = {}
    for a in actors:
        lab = a.get_actor_label()
        labels[lab] = a
        for p in ("DeadEndCover_", "DeadEndApron_", "DeadEndEndCap_", "DeadEndCornerFill_", "DeadEndBarrier_",
                  "Zone", "Cap_", "Corner_", "Sky_", "Halo_", "Pickup_", "Pothole_",
                  "Truck_Parked", "Taxi_Parked", "Bus_Parked", "Car_Green", "Car_Van", "Police_Parked"):
            if lab.startswith(p):
                by_prefix[p] += 1
                break
    for k in sorted(by_prefix):
        L("  %-22s %d" % (k, by_prefix[k]))
    # closed arms from same constants
    GRID = (-108.0, -36.0, 36.0, 108.0)
    LOOPS = [(-72.0, -72.0), (72.0, -72.0), (0.0, 0.0), (-72.0, 72.0), (72.0, 72.0)]
    RING_CORNERS = [(-180.0, -180.0), (180.0, -180.0), (180.0, 180.0), (-180.0, 180.0)]
    RING_JUNCTIONS = [(-36.0, -180.0), (36.0, -180.0), (180.0, -36.0), (180.0, 36.0),
                      (36.0, 180.0), (-36.0, 180.0), (-180.0, 36.0), (-180.0, -36.0)]
    ALL = [(x, y) for x in GRID for y in GRID] + RING_CORNERS + RING_JUNCTIONS
    RING_RUNS = [((-180.0, -180.0), (-36.0, -180.0)), ((-36.0, -180.0), (36.0, -180.0)), ((36.0, -180.0), (180.0, -180.0)),
                 ((180.0, -180.0), (180.0, -36.0)), ((180.0, -36.0), (180.0, 36.0)), ((180.0, 36.0), (180.0, 180.0)),
                 ((180.0, 180.0), (36.0, 180.0)), ((36.0, 180.0), (-36.0, 180.0)), ((-36.0, 180.0), (-180.0, 180.0)),
                 ((-180.0, 180.0), (-180.0, 36.0)), ((-180.0, 36.0), (-180.0, -36.0)), ((-180.0, -36.0), (-180.0, -180.0))]
    CONN_RUNS = [((-36.0, -108.0), (-36.0, -180.0)), ((36.0, -108.0), (36.0, -180.0)), ((-36.0, 108.0), (-36.0, 180.0)),
                 ((36.0, 108.0), (36.0, 180.0)), ((-108.0, 36.0), (-180.0, 36.0)), ((-108.0, -36.0), (-180.0, -36.0)),
                 ((108.0, 36.0), (180.0, 36.0)), ((108.0, -36.0), (180.0, -36.0))]
    arms = {p: set() for p in ALL}
    edges = []
    for (cx, cy) in LOOPS:
        cs = [(cx - 36.0, cy - 36.0), (cx + 36.0, cy - 36.0), (cx + 36.0, cy + 36.0), (cx - 36.0, cy + 36.0)]
        for i in range(4):
            edges.append((cs[i], cs[(i + 1) % 4]))
    edges += RING_RUNS + CONN_RUNS
    for a, b in edges:
        dx, dy = b[0] - a[0], b[1] - a[1]
        if abs(dx) >= abs(dy):
            arms[a].add("E" if dx > 0 else "W"); arms[b].add("W" if dx > 0 else "E")
        else:
            arms[a].add("N" if dy > 0 else "S"); arms[b].add("S" if dy > 0 else "N")
    closed = [(p, d) for p in ALL for d in ("N", "E", "S", "W") if d not in arms[p]]
    L("closed arms=%d" % len(closed))
    missing = []
    VEC = {"N": (0, 1), "E": (1, 0), "S": (0, -1), "W": (-1, 0)}
    for i, ((x, y), d) in enumerate(closed):
        need = ["DeadEndCover_%02d_%s" % (i, d), "DeadEndApron_%02d_%s" % (i, d), "DeadEndBarrier_%02d_%s" % (i, d)]
        for n in need:
            if n not in labels: missing.append(n)
        # endcap label index differs from arm index; find by position
        dx, dy = VEC[d]
        # building local -Y extends 12 m outward from the facade line -> AABB centre ~19.5 m out
        fx, fy = (x + dx * 19.5) * 100.0, (y + dy * 19.5) * 100.0
        ok = False
        for lab, a in labels.items():
            if lab.startswith("DeadEndEndCap_"):
                org, ext = a.get_actor_bounds(False)
                if abs(org.x - fx) < 160 and abs(org.y - fy) < 160:
                    ok = True
                    # facade-side edge should sit at 13.5 m (+/- 0.6 m for cornice overhang)
                    # facade = the inner AABB edge (closest to the intersection)
                    edge = (org.y - ext.y) if d == "N" else (org.y + ext.y) if d == "S" else (org.x - ext.x) if d == "E" else (org.x + ext.x)
                    want = (y * 100.0 + dy * 1350.0) if d in ("N", "S") else (x * 100.0 + dx * 1350.0)
                    if abs(edge - want) > 80:
                        missing.append("EndCapEdge@%s,%s %s edge=%.0f want=%.0f" % (x, y, d, edge, want))
                    break
        if not ok: missing.append("EndCap@%s,%s %s" % (x, y, d))
    # construction zones: 13 complete sets (7 actors each), spread around different blocks/streets
    zones = {}
    for lab in labels:
        if lab.startswith("Zone") and "_" in lab:
            zid, part = lab.split("_", 1)
            zones.setdefault(zid, set()).add(part)
    want_parts = {"RampUp", "Deck", "RampDown", "Barricade", "Barrel_1", "Barrel_2", "Kicker"}
    z_centers = []
    for zid in sorted(zones, key=lambda s: int(s[4:]) if s[4:].isdigit() else 0):
        if zones[zid] != want_parts:
            missing.append("ZoneParts@%s %s" % (zid, sorted(zones[zid])))
        if ("%s_RampUp" % zid) in labels and ("%s_RampDown" % zid) in labels:
            p1 = labels["%s_RampUp" % zid].get_actor_location()
            p3 = labels["%s_RampDown" % zid].get_actor_location()
            z_centers.append((zid, round((p1.x + p3.x) / 200.0, 1), round((p1.y + p3.y) / 200.0, 1)))
    mind = 999.0
    for i in range(len(z_centers)):
        for j in range(i + 1, len(z_centers)):
            mind = min(mind, math.hypot(z_centers[i][1] - z_centers[j][1], z_centers[i][2] - z_centers[j][2]))
    L("zones=%d min_spacing=%.1fm %s" % (len(zones), mind, z_centers))
    if len(zones) != 13 or mind < 25.0:
        missing.append("ZoneSpread zones=%d min=%.1fm" % (len(zones), mind))
    L("missing=%d %s" % (len(missing), missing[:8]))
    # endcap counts per mesh, bounds sample
    meshes = collections.Counter()
    for lab, a in labels.items():
        if lab.startswith("DeadEndEndCap_") or lab.startswith("Zone") or lab.startswith("DeadEndApron_"):
            smc = a.static_mesh_component
            m = smc.static_mesh
            meshes[m.get_name() if m else None] += 1
    L("mesh usage: %s" % dict(meshes))
    # sample bounds of a few new actors
    for lab in ("DeadEndApron_00_S", "DeadEndCover_00_S", "DeadEndCornerFill_01", "Zone1_RampUp", "Zone1_Deck", "Zone1_RampDown", "Zone13_RampUp"):
        if lab in labels:
            org, ext = labels[lab].get_actor_bounds(False)
            L("  %-24s loc=(%.0f,%.0f) bounds_ext=(%.0f,%.0f,%.0f)" % (lab, org.x, org.y, ext.x, ext.y, ext.z))
    # parked + old vehicle actors
    old = [l for l in labels if l.startswith(("Truck_Parked", "Taxi_Parked", "Bus_Parked", "Car_Green", "Car_Van", "Police_Parked"))]
    L("parked actor labels=%d %s" % (len(old), sorted(old)[:4]))
    L("DONE")
except Exception:
    L(traceback.format_exc())
