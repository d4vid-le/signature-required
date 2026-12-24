"""Export runtime data: splines/park_splines.json and placement/park_layout.json.

Run:  Blender -b park_kit.blend -P scripts/export_data.py
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402
import build_layout  # noqa: E402
import pk_placement  # noqa: E402


def sample_elevations(p, step=8.0):
    out = []
    s = 0.0
    while s < p["length"]:
        x, y, z, tx, ty = route["at"](p["id"], s)
        out.append({"s_m": round(s, 2), "z_m": round(z, 3)})
        s += step
    x, y, z, tx, ty = route["at"](p["id"], p["length"])
    out.append({"s_m": round(p["length"], 2), "z_m": round(z, 3)})
    return out


def main():
    global route
    layout = json.loads(P.LAYOUT_SRC.read_text()) if P.LAYOUT_SRC.exists() else build_layout.build_layout_definition()
    route = build_layout.derive_route(layout)
    path_ends = {}
    for j in route["junctions"]:
        for a in j["arms"]:
            path_ends.setdefault(a["path"], []).append({"end": a["end"], "junction": j["id"], "port_radius_m": a["port_radius"], "port_s_m": round(a["port_s"], 2)})
    paths_out = []
    for pid, p in route["paths"].items():
        pts = [[round(q[0], 4), round(q[1], 4), round(q[2], 4)] for q in p["points"]]
        tang = [[round(p["tx"][i], 5), round(p["ty"][i], 5)] for i in range(len(pts))]
        paths_out.append({
            "id": pid, "surface": p["surface"], "width_m": p["width"], "speed_factor": p["speed_factor"],
            "loop_id": p["loop_id"], "loop": p["loop_id"] == "main", "shortcut": bool(p.get("shortcut", False)),
            "closed": False, "bridge": bool(p.get("bridge", False)), "direction": "forward",
            "direction_note": "s increases from first to last centreline point; travel tangent in @direction_tangents; asset local -Y aligned to travel",
            "length_m": round(p["length"], 3), "geometry_range_m": [round(p["s0"], 2), round(p["s1"], 2)],
            "trim_start_m": round(p.get("trim_start", 0.0), 2), "trim_end_m": round(p.get("trim_end", 0.0), 2),
            "elevation_samples": sample_elevations(p, 8.0),
            "centreline": pts, "direction_tangents_xy": tang, "s_samples_m": [round(v, 3) for v in p["s"]],
            "ends": path_ends.get(pid, []), "control_points": p["control_points"],
        })
    juncs_out = []
    for j in route["junctions"]:
        juncs_out.append({
            "id": j["id"], "center": [round(v, 3) for v in j["center"]],
            "arms": [{"path": a["path"], "end": a["end"], "port_s_m": round(a["port_s"], 2), "port_radius_m": a["port_radius"],
                      "port_position": [round(v, 3) for v in a["pos"]], "outward_dir_xy": [round(v, 4) for v in a["out_dir"]],
                      "half_width_m": a["half_width"]} for a in j["arms"]],
            "merge_geometry": "hub_and_quadratic_fillet_apron",
        })
    t = route["timing"]
    doc = {
        "schema": "signature-required/park-splines/v1",
        "kit": "park", "scene": "SCENE 2 - The Park Run",
        "units": "metres", "up": "+Z", "axes": "Blender right-handed authoring space (x east, y north, z up); GLBs are Y-up; see spec for UE conversion",
        "forward": "-Y (asset local)", "layout_source": "game/kit/park/park_layout.json",
        "speed_model": {"speed_factors": {"drive": 1.0, "walk": 0.8, "ramble": 0.55, "grass_shortcut": [0.42, 0.40]},
                        "time_formula": "t = sum(length_m / (speed_factor * speed_reference_mps))",
                        "speed_reference_mps": round(t["speed_reference_mps"], 4)},
        "timing": {"loop_id": "main", "loop_ids": t["loop_ids"], "loop_length_m": round(t["loop_length_m"], 2),
                   "weighted_length_m": round(t["weighted_length_m"], 2), "lap_seconds": round(t["lap_seconds"], 2),
                   "three_lap_seconds": round(t["three_lap_seconds"], 2), "per_path_seconds": {k: round(v, 2) for k, v in t["per_path_seconds"].items()},
                   "lap_time_range_required": [75.0, 90.0]},
        "paths": paths_out, "junctions": juncs_out,
        "shortcuts": [{"id": s["id"], "surface": s["surface"], "width_m": s["width"], "speed_factor": s["speed_factor"], "bumpiness": s["bumpiness"],
                       "shortcut": True, "from": s["from"], "to": s["to"], "length_m": round(s["length"], 2),
                       "control_points": s["control_points"], "samples": [[round(v, 3) for v in q] for q in s["samples"]]} for s in route["shortcuts"]],
        "landmarks": route["landmarks"],
        "hazards": [{**h, "pos": [round(v, 3) for v in h["pos"]]} for h in route["hazards"]],
        "water": {"bodies": layout["water_bodies"], "outline_world_xy": [list(p) for p in P.WATER_OUTLINE], "level_z": P.WATER_LEVEL_Z,
                  "boundary": "water is non-traversable; shoreline rocks/curbs are collision boundaries; water plane has no UCX"},
        "bridge": route["bridge"],
        "collision_contract": {"ucx_pattern": "UCX_<SM name>_NN", "water": "boundary only, no walkable collision", "terrain": "18m convex chunks + recessed under path slabs"},
    }
    P.SPLINE_EXPORT.parent.mkdir(parents=True, exist_ok=True)
    P.SPLINE_EXPORT.write_text(json.dumps(doc, indent=2))
    # placement
    pdoc = pk_placement.generate_placements(route, layout)
    pdoc["meta"]["summary"] = pk_placement.summarize_placements(pdoc["placements"])
    pdoc["meta"]["deferred_count"] = len(pdoc["deferred_dressing"])
    pdoc["meta"]["schema"] = "signature-required/park-placement/v1"
    pdoc["meta"]["units"] = "metres, Blender Z-up authoring space (glTF/UE conversion in park-kit-spec.md)"
    pdoc["meta"]["option_A"] = "kit has 12 named materials; demo assembly places no MAT_Park_Sign or MAT_Park_Skyline_Card props, so active demo materials <= 10"
    pdoc["meta"]["lod_contract"] = "use_object is the object to instance; trees carry LOD0 master and *_LOD1 billboard in the same GLB; lod_preferred selects visible LOD for the demo budget"
    P.PLACEMENT_EXPORT.parent.mkdir(parents=True, exist_ok=True)
    P.PLACEMENT_EXPORT.write_text(json.dumps(pdoc, indent=2))
    print("DATA_OK", P.SPLINE_EXPORT, "|", P.PLACEMENT_EXPORT, "| placements", len(pdoc["placements"]), "deferred", len(pdoc["deferred_dressing"]))


if __name__ == "__main__":
    main()
