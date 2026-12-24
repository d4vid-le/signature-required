#!/usr/bin/env python3
"""Export game/exports/roads/splines/road_splines.json from params.py (no Blender needed).

    python3 scripts/export_splines.py
"""
from __future__ import annotations

import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
PROJECT = os.path.dirname(os.path.dirname(os.path.dirname(KIT)))
if KIT not in sys.path:
    sys.path.insert(0, KIT)
import params  # noqa: E402

EXPORT_DIR = os.path.join(PROJECT, "game", "exports", "roads")
OUT_PATH = os.path.join(EXPORT_DIR, "splines", "road_splines.json")


def _lane_entry(lane_id, dir_, axis):
    l = params.LANE_BY_ID[lane_id]
    if axis == "x":
        coord, span = l["x"], [l["x_min"], l["x_max"]]
    else:
        coord = params.ew_lane_y(lane_id)
        span = sorted([-l["x_min"], -l["x_max"]])
    return {"id": lane_id, "coord": round(coord, 4), "span": [round(span[0], 4), round(span[1], 4)],
            "width": l["width"], "dir": dir_}


def road_connector(edge, road_cfg="ew_westbound"):
    """Connector dict for a road module edge. N/S use x coords, E/W use y coords."""
    if edge in ("N", "S"):
        axis = "x"
        edge_coord = params.HALF_LEN if edge == "N" else -params.HALF_LEN
        dir_ = "in" if edge == "N" else "out"
    else:
        axis = "y"
        edge_coord = params.HALF_LEN if edge == "E" else -params.HALF_LEN
        # E-W road is one-way westbound: entering from E, exiting W
        dir_ = "in" if edge == "E" else "out"
    return {
        "edge_name": edge, "kind": "road", "edge": edge_coord, "axis": axis, "z": 0.0,
        "lanes": [_lane_entry(lid, dir_, axis) for lid in params.LANE_IDS],
        "sidewalk_spans": [],
    }


def straight_connectors():
    return {
        "N": road_connector("N"),
        "S": road_connector("S"),
        "E": {"edge_name": "E", "kind": "sidewalk_seam", "edge": params.HALF_ROAD, "axis": "y", "z": 0.0,
              "lanes": [], "join_span": [-params.HALF_LEN, params.HALF_LEN],
              "note": "Road edge x=+6. Attach SM_Sidewalk_Straight_4x24 at x=+8 (curb faces the road)."},
        "W": {"edge_name": "W", "kind": "sidewalk_seam", "edge": -params.HALF_ROAD, "axis": "y", "z": 0.0,
              "lanes": [], "join_span": [-params.HALF_LEN, params.HALF_LEN],
              "note": "Road edge x=-6. Attach SM_Sidewalk_Straight_4x24 at x=-8 rotated 180 deg."},
    }


def intersection_connectors():
    spans = [[-params.BUILDING_HALF, -params.HALF_ROAD], [params.HALF_ROAD, params.BUILDING_HALF]]
    out = {}
    for edge in ("N", "S", "E", "W"):
        c = road_connector(edge)
        c["sidewalk_spans"] = spans
        c["sidewalk_z"] = [params.SIDEWALK_Z0, round(params.SIDEWALK_Z1, 4)]
        out[edge] = c
    return out


def tintersection_connectors():
    spans = [[-params.BUILDING_HALF, -params.HALF_ROAD], [params.HALF_ROAD, params.BUILDING_HALF]]
    out = {}
    for edge in ("N", "E", "W"):
        c = road_connector(edge)
        c["sidewalk_spans"] = spans
        c["sidewalk_z"] = [params.SIDEWALK_Z0, round(params.SIDEWALK_Z1, 4)]
        out[edge] = c
    out["S"] = {"edge_name": "S", "kind": "closed_building", "edge": -params.HALF_LEN, "axis": "x", "z": 0.0,
                "lanes": [], "sidewalk_spans": [], "note": "Closed side of the T; south sidewalk band building line is y=-10."}
    return out


def sidewalk_straight_connectors():
    prof = [[-2.0, 0.0], [-2.0, 0.12], [-1.97, 0.15], [-1.85, 0.15], [2.0, round(params.SIDEWALK_Z1, 4)]]
    return {
        "N": {"edge_name": "N", "kind": "sidewalk", "edge": params.HALF_LEN, "axis": "x", "z": 0.0, "lanes": [],
              "profile_xz": prof},
        "S": {"edge_name": "S", "kind": "sidewalk", "edge": -params.HALF_LEN, "axis": "x", "z": 0.0, "lanes": [],
              "profile_xz": prof},
        "E": {"edge_name": "E", "kind": "building_line", "edge": 2.0, "axis": "y", "z": params.SIDEWALK_Z1, "lanes": []},
        "W": {"edge_name": "W", "kind": "curb", "edge": -2.0, "axis": "y", "z": 0.0, "lanes": [],
              "note": "Curb face at local x=-2; place against the road edge x=+-6."},
    }


def sidewalk_corner_connectors():
    return {
        "N": {"edge_name": "N", "kind": "sidewalk", "edge": 2.0, "axis": "x", "z": 0.0, "lanes": []},
        "S": {"edge_name": "S", "kind": "curb_return", "edge": -2.0, "axis": "x", "z": 0.0, "lanes": [],
              "note": "Road-facing edge: 2.5 m curb return and ramp to SW."},
        "E": {"edge_name": "E", "kind": "sidewalk", "edge": 2.0, "axis": "y", "z": 0.0, "lanes": []},
        "W": {"edge_name": "W", "kind": "curb_return", "edge": -2.0, "axis": "y", "z": 0.0, "lanes": [],
              "note": "Road-facing edge: 2.5 m curb return and ramp to SW."},
    }


def none_connectors():
    return {e: {"edge_name": e, "kind": "none", "edge": None, "axis": None, "z": None, "lanes": []} for e in ("N", "S", "E", "W")}


def flatten_turns(turns):
    out = {}
    for lane_id, mans in turns.items():
        for man, data in mans.items():
            out[f"{lane_id}_{man}"] = data["polyline"]
    return out


def footprint_dict(name):
    x0, x1, y0, y1 = params.TILE_SPECS[name]["footprint"]
    return {"x": [x0, x1], "y": [y0, y1]}


def main():
    tiles = {}
    built = []
    for name, spec in params.TILE_SPECS.items():
        glb = os.path.join(EXPORT_DIR, f"{name}.glb")
        if not os.path.isfile(glb):
            continue
        built.append(name)
        fp = footprint_dict(name)
        entry = {
            "file": f"{name}.glb",
            "kind": spec["kind"],
            "category": spec["category"],
            "nominal": spec["nominal"],
            "size": {"x": round(fp["x"][1] - fp["x"][0], 4), "y": round(fp["y"][1] - fp["y"][0], 4),
                     "z_max": spec["z_max"]},
            "footprint": fp,
            "material_slots": spec["mats"],
        }
        kind = spec["kind"]
        if kind in ("straight", "crosswalk"):
            entry["connectors"] = straight_connectors()
            entry["splines"] = params.STRAIGHT_SPLINES
            entry["sidewalk_attachment"] = {
                "east": {"tile": "SM_Sidewalk_Straight_4x24", "location": [8.0, 0.0, 0.0], "rotation_z_deg": 0.0},
                "west": {"tile": "SM_Sidewalk_Straight_4x24", "location": [-8.0, 0.0, 0.0], "rotation_z_deg": 180.0},
            }
        elif kind == "intersection":
            entry["connectors"] = intersection_connectors()
            entry["turning_arcs"] = params.TURN_ARCS
            entry["splines"] = flatten_turns(params.TURN_ARCS)
        elif kind == "tintersection":
            entry["connectors"] = tintersection_connectors()
            turns_t = getattr(params, "TURN_ARCS_T", {})
            entry["turning_arcs"] = turns_t
            entry["splines"] = flatten_turns(turns_t)
        elif kind == "sidewalk_straight":
            entry["connectors"] = sidewalk_straight_connectors()
        elif kind == "sidewalk_corner":
            entry["connectors"] = sidewalk_corner_connectors()
        else:
            entry["connectors"] = none_connectors()
        tiles[name] = entry

    doc = {
        "kit": params.KIT_NAME,
        "version": params.KIT_VERSION,
        "units": params.UNITS,
        "axes": {
            "forward": params.FORWARD, "up": params.UP, "rider_right": params.RIDER_RIGHT,
            "handedness": "right",
            "edge_names": {"N": "+Y", "S": "-Y", "E": "+X", "W": "-X"},
            "note": "Coordinates are tile-local. Origin = ground centre, z=0 is the road surface.",
        },
        "lanes": [
            {"id": l["id"], "x": l["x"], "x_min": l["x_min"], "x_max": l["x_max"], "width": l["width"],
             "direction": l["direction"], "direction_vector": [0.0, -1.0], "kind": l["kind"]}
            for l in params.LANES
        ],
        "cross_section": {
            "road_width": params.ROAD_WIDTH, "road_x": [-params.HALF_ROAD, params.HALF_ROAD],
            "sidewalk_width": params.SIDEWALK_WIDTH, "building_line_x": [-params.BUILDING_HALF, params.BUILDING_HALF],
            "buffer": params.BUFFER,
            "curb": {"height": params.CURB_H, "top_width": params.CURB_TOP_W, "bevel": params.CURB_BEVEL},
            "sidewalk": {"z_at_curb_top": params.SIDEWALK_Z0, "z_at_building_line": round(params.SIDEWALK_Z1, 4),
                         "cross_slope": params.SIDEWALK_SLOPE},
            "ew_road": {"direction": "westbound (-X)", "rotation_from_ns_deg": -90,
                        "lane_offsets_y": {lid: params.ew_lane_y(lid) for lid in params.LANE_IDS}},
            "corner": {"curb_return_radius": params.CORNER_R, "ramp_run": params.RAMP_RUN,
                       "ramp_chord_angle_deg": params.RAMP_ARC_START_DEG,
                       "ramp_top_z": round(params.RAMP_Z_TOP, 5)},
        },
        "direction_semantics": {
            "edge_fields": "connectors on N/S use axis='x' with coord in metres; E/W use axis='y'. edge is the local edge coordinate (+12 or -12, or +-6/+-2 for seams).",
            "dir": "'in' = lane enters this tile through that edge; 'out' = lane exits this tile through that edge.",
            "oneway": "N-S is one-way southbound (-Y); E-W is one-way westbound (-X). N and E edges are incoming; S and W are outgoing.",
        },
        "tiles": tiles,
        "materials": {
            "palette": params.MATERIAL_NAMES,
            "texture_sets": params.TEXTURE_SETS,
            "shared_pool": {"count": 6, "maps_1024": 12, "maps_512": 6},
        },
        "hazard_zones": params.HAZARD_ZONES,
        "prop_anchors": params.PROP_ANCHORS,
        "placement_hints": params.PLACEMENT_HINTS,
        "ue_import_contract": params.UE_IMPORT_CONTRACT,
    }
    os.makedirs(os.path.dirname(OUT_PATH), exist_ok=True)
    with open(OUT_PATH, "w") as f:
        json.dump(doc, f, indent=2)
    print(f"wrote {OUT_PATH} ({os.path.getsize(OUT_PATH)} bytes), tiles={len(built)}")


if __name__ == "__main__":
    main()
