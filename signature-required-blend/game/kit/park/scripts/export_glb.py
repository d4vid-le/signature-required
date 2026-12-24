"""Export one GLB per SM_Park_* asset (with its UCX_* hulls and optional _LOD1) plus park_demo_slice.glb.

Run:  Blender -b park_kit.blend -P scripts/export_glb.py
"""
import json
import struct
import sys
from pathlib import Path

import bpy

HERE = Path(__file__).resolve().parent
KIT = HERE.parent
for _p in (str(HERE), str(KIT)):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import params as P  # noqa: E402
from pk_common import triangle_count_mesh  # noqa: E402

EXPORT_DIR = P.EXPORT_DIR


def parse_glb(path):
    b = Path(path).read_bytes()
    magic, ver, length = struct.unpack("<4sII", b[:12])
    jlen, jtype = struct.unpack("<I4s", b[12:20])
    j = json.loads(b[20:20 + jlen].decode("utf-8"))
    bin_start = 20 + jlen + 8
    images = []
    for img in j.get("images", []):
        bv = j["bufferViews"][img["bufferView"]]
        off = bin_start + bv.get("byteOffset", 0)
        images.append({"name": img.get("name"), "bytes": bv["byteLength"], "mime": img.get("mimeType")})
    mats = []
    for m in j.get("materials", []):
        mats.append({"name": m.get("name"), "alphaMode": m.get("alphaMode", "OPAQUE"), "alphaCutoff": m.get("alphaCutoff"),
                     "doubleSided": m.get("doubleSided", False), "hasBaseTex": "baseColorTexture" in m.get("pbrMetallicRoughness", {}),
                     "hasNormalTex": "normalTexture" in m})
    nodes = [n.get("name") for n in j.get("nodes", [])]
    prims = sum(len(m.get("primitives", [])) for m in j.get("meshes", []))
    return {"bytes": len(b), "nodes": nodes, "materials": mats, "images": images, "primitives": prims,
            "meshes": len(j.get("meshes", [])), "accessors": len(j.get("accessors", []))}


def select_only(objs):
    for o in bpy.context.view_layer.objects:
        try:
            if o.select_get():
                o.select_set(False)
        except Exception:
            pass
    for o in objs:
        try:
            o.hide_set(False)
        except Exception:
            pass
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]


def export_selection(path, objs):
    select_only(objs)
    bpy.ops.export_scene.gltf(
        filepath=str(path), export_format="GLB", use_selection=True, export_yup=True, export_apply=False,
        export_texcoords=True, export_normals=True, export_tangents=False, export_materials="EXPORT",
        export_image_format="AUTO", export_vertex_color="ACTIVE", export_all_vertex_colors=False,
        export_animations=False, export_extras=False,
    )


def all_ucx(name, objects):
    pre = f"UCX_{name}_"
    out = []
    for o in objects:
        if o.name.startswith(pre) and o.name[len(pre):].isdigit():
            out.append(o)
    return sorted(out, key=lambda o: o.name)


def main():
    EXPORT_DIR.mkdir(parents=True, exist_ok=True)
    (EXPORT_DIR / "splines").mkdir(exist_ok=True)
    (EXPORT_DIR / "placement").mkdir(exist_ok=True)
    reg = json.loads((KIT / "asset_registry.json").read_text())["assets"]
    objects = list(bpy.data.objects)
    report = {}
    # per-asset GLBs (skip generated demo base objects; those go to the demo slice)
    asset_names = [a["name"] for a in reg if not a.get("demo_only")]
    for name in asset_names:
        ob = bpy.data.objects.get(name)
        if ob is None:
            print("MISSING MASTER", name); continue
        objs = [ob]
        entry = next(a for a in reg if a["name"] == name)
        lod1_name = entry.get("lod1")
        if lod1_name:
            l1 = bpy.data.objects.get(lod1_name)
            if l1: objs.append(l1)
        objs += all_ucx(name, objects)
        out = EXPORT_DIR / f"{name}.glb"
        export_selection(out, objs)
        info = parse_glb(out)
        info["asset"] = name; info["exported_objects"] = [o.name for o in objs]
        report[f"{name}.glb"] = info
        flag = ""
        lim = P.GLB_LIMIT_HERO if name in P.HERO_GLBS else P.GLB_LIMIT_DEFAULT
        if info["bytes"] > lim:
            flag = f"  OVER LIMIT {info['bytes'] / 1048576:.2f}MB"
        print(f"GLB {name:42s} {info['bytes'] / 1024:8.1f} KB mats={[m['name'] for m in info['materials']]} nodes={len(info['nodes'])}{flag}")
    # demo slice (terrain + paths + aprons + their UCX; no props)
    demo_objs = []
    for a in reg:
        if a.get("demo_only"):
            ob = bpy.data.objects.get(a["name"])
            if ob:
                demo_objs.append(ob)
                demo_objs += all_ucx(a["name"], objects)
    out = EXPORT_DIR / "park_demo_slice.glb"
    export_selection(out, demo_objs)
    info = parse_glb(out); info["asset"] = "park_demo_slice"
    report["park_demo_slice.glb"] = info
    print(f"GLB park_demo_slice {info['bytes'] / 1024:.1f} KB mats={[m['name'] for m in info['materials']]} nodes={len(info['nodes'])}")
    # sample check of foliage alphaMode
    fol_alpha = {}
    for fn, inf in report.items():
        for m in inf["materials"]:
            if m["name"] == "MAT_Park_Foliage":
                fol_alpha[fn] = (m["alphaMode"], m["alphaCutoff"], m["doubleSided"])
    report["_meta"] = {"foliage_alpha": fol_alpha, "asset_count": len(asset_names)}
    (KIT / "export_report.json").write_text(json.dumps(report, indent=2))
    print("EXPORT_OK files=", len(report) - 1)


if __name__ == "__main__":
    main()
