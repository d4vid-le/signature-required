"""PURE-PYTHON QA for the citykit exported GLBs (no Blender needed).

Usage: python3 scripts/qa_glb.py
Writes qa_report.json + qa_report.md and exits non-zero on any FAIL.
"""
import os, sys, json, struct, glob

HERE = os.path.dirname(os.path.abspath(__file__))
KIT = os.path.dirname(HERE)
sys.path.insert(0, KIT)
import params

EXPORTS = os.path.abspath(os.path.join(KIT, "..", "..", "exports", "citykit"))


def parse_glb(path):
    with open(path, "rb") as f:
        magic, ver, total = struct.unpack("<4sII", f.read(12))
        clen, ctype = struct.unpack("<I4s", f.read(8))
        j = json.loads(f.read(clen))
        blen, btype = struct.unpack("<I4s", f.read(8))
        buf = f.read(blen)
    return j, buf


def img_size(data):
    if data[:8] == b"\x89PNG\r\n\x1a\n":
        w, h = struct.unpack(">II", data[16:24]); return "png", w, h
    if data[:2] == b"\xff\xd8":
        i = 2
        while i < len(data) - 8:
            if data[i] != 0xFF: i += 1; continue
            marker = data[i + 1]
            if marker in (0xC0, 0xC1, 0xC2):
                h, w = struct.unpack(">HH", data[i + 5:i + 9]); return "jpg", w, h
            if marker in (0xD8, 0xD9) or 0xD0 <= marker <= 0xD7: i += 2; continue
            seglen = struct.unpack(">H", data[i + 2:i + 4])[0]; i += 2 + seglen
    return "?", 0, 0


def check(name, cat):
    sub = params.EXPORT_SUBDIR[cat]
    path = os.path.join(EXPORTS, sub, name + ".glb")
    issues = []
    if not os.path.exists(path):
        return dict(name=name, issues=["missing GLB"], ok=False)
    j, buf = parse_glb(path)
    prims = []
    hull_meshes = []
    for m in j.get("meshes", []):
        if m.get("name", "").startswith("UCX_") or m.get("name", "").startswith("UBX_"):
            hull_meshes.append(m)
        else:
            prims.append(m)
    tris = 0
    for m in prims:
        for pr in m["primitives"]:
            if "indices" in pr:
                tris += j["accessors"][pr["indices"]]["count"] // 3
            else:
                tris += j["accessors"][pr["attributes"]["POSITION"]]["count"] // 3
    hud_tris = 0
    for m in hull_meshes:
        for pr in m["primitives"]:
            hud_tris += (j["accessors"][pr["indices"]]["count"] // 3) if "indices" in pr else (j["accessors"][pr["attributes"]["POSITION"]]["count"] // 3)
    mats = j.get("materials", [])
    mat_names = [m.get("name") for m in mats]
    ext = sorted({k for m in mats for k in m.get("extensions", {}).keys()} | set(j.get("extensionsUsed", [])))
    alpha = sorted({m.get("alphaMode", "OPAQUE") for m in mats})
    used = sorted({mat_names[pr["material"]] for m in prims for pr in m["primitives"] if "material" in pr})
    imgs = []
    maxdim = 0
    for im in j.get("images", []):
        bv = j["bufferViews"][im["bufferView"]]
        data = buf[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
        fmt, w, h = img_size(data)
        imgs.append(dict(name=im.get("name"), fmt=fmt, w=w, h=h, kb=bv["byteLength"] // 1024))
        maxdim = max(maxdim, w, h)
    # bounds from visual POSITION accessors
    mn = [1e9] * 3; mx = [-1e9] * 3
    for m in prims:
        for pr in m["primitives"]:
            acc = j["accessors"][pr["attributes"]["POSITION"]]
            for i in range(3):
                mn[i] = min(mn[i], acc["min"][i]); mx[i] = max(mx[i], acc["max"][i])
    size = [round(mx[i] - mn[i], 3) for i in range(3)]
    budget = params.BUDGETS[cat]
    if tris > budget: issues.append("visual tris %d > budget %d" % (tris, budget))
    if not hull_meshes: issues.append("no UCX collision mesh")
    if ext: issues.append("glTF extensions present: %s" % ext)
    if alpha != ["OPAQUE"]: issues.append("non-opaque alpha modes: %s" % alpha)
    if maxdim > 1024: issues.append("texture > 1024 (%d)" % maxdim)
    for m in mats:
        if "baseColorTexture" in m.get("pbrMetallicRoughness", {}) or "baseColorFactor" in m.get("pbrMetallicRoughness", {}):
            pass
    return dict(name=name, category=cat, ok=len(issues) == 0, issues=issues, tris=tris, hull_tris=hud_tris,
                hulls=len(hull_meshes), materials=mat_names, used_materials=used, images=imgs, max_tex=maxdim,
                size_xyz=size, min_z=round(mn[2], 3), max_z=round(mx[2], 3), kb=os.path.getsize(path) // 1024,
                extensions=ext, alpha_modes=alpha)


def main():
    rep = []
    for name, cat in params.ASSETS.items():
        rep.append(check(name, cat))
    fails = [r for r in rep if not r["ok"]]
    out = dict(kit="citykit", version=params.KIT_VERSION, assets=len(rep), fails=len(fails), results=rep)
    json.dump(out, open(os.path.join(KIT, "qa_report.json"), "w"), indent=1)
    lines = ["# citykit QA report", "", "Version %s · %d assets · %d fails" % (params.KIT_VERSION, len(rep), len(fails)), "",
             "| Asset | Cat | Tris | Hulls | Mats | Max tex | Size X×Y×Z (m) | KB | Issues |", "|---|---|---:|---:|---:|---:|---|---:|---|"]
    for r in rep:
        if "tris" not in r:
            lines.append("| `%s` | %s | - | - | - | - | - | - | %s |" % (r["name"], r.get("category", "?"), r["issues"])); continue
        lines.append("| `%s` | %s | %d | %d | %d | %d | %s | %d | %s |" % (
            r["name"], r["category"], r["tris"], r["hulls"], len(r["used_materials"]), r["max_tex"],
            " × ".join(str(v) for v in r["size_xyz"]), r["kb"], "; ".join(r["issues"]) or "—"))
    tot_tris = sum(r.get("tris", 0) for r in rep)
    tot_kb = sum(r.get("kb", 0) for r in rep)
    lines += ["", "Totals: %d visual tris, %d KB of GLBs (textures embedded per GLB; shared materials/textures dedupe in engine)." % (tot_tris, tot_kb), ""]
    for r in rep:
        if r.get("images"):
            lines.append("- `%s` textures: %s" % (r["name"], ", ".join("%s %dx%d" % (i["name"], i["w"], i["h"]) for i in r["images"])))
    open(os.path.join(KIT, "qa_report.md"), "w").write("\n".join(lines) + "\n")
    print("QA assets=%d fails=%d tris=%d kb=%d" % (len(rep), len(fails), tot_tris, tot_kb))
    for f in fails:
        print("FAIL", f["name"], f["issues"])
    sys.exit(1 if fails else 0)


main()
