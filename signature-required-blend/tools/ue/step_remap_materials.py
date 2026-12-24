import unreal
import os
import time
import traceback

BASE = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend"
LOG = os.path.join(BASE, "tools", "ue", "logs", "12_remap.log")
f = open(LOG, "w")
ar = unreal.AssetRegistryHelpers.get_asset_registry()
eal = unreal.EditorAssetLibrary


def assets_in(path):
    return [(str(a.asset_class_path.asset_name), str(a.package_name)) for a in ar.get_assets_by_path(path, recursive=True)]


def remap(folder, mat_folder, keep_prefixes, log_prefix):
    assets = assets_in(folder)
    sms = [p for c, p in assets if c == "StaticMesh"]
    ok = 0
    unknown = set()
    for p in sms:
        mesh = unreal.load_asset(p)
        if mesh is None:
            f.write("  LOAD FAIL %s\n" % p); continue
        mats = list(mesh.get_editor_property("static_materials"))
        changed = False
        for sm in mats:
            slot = str(sm.material_slot_name)
            mp = mat_folder + "/" + slot
            m = unreal.load_asset(mp)
            if m is None:
                unknown.add(slot)
                continue
            sm.material_interface = m
            changed = True
        if changed:
            mesh.set_editor_property("static_materials", mats)
            eal.save_loaded_asset(mesh)
            ok += 1
    f.write("%s: remapped %d/%d static meshes; unknown slots: %s\n" % (log_prefix, ok, len(sms), sorted(unknown)))
    # delete duplicate MIs / textures / materials outside canonical folders
    to_del = []
    for c, p in assets:
        if c in ("MaterialInstanceConstant", "Texture2D", "Material"):
            if not any(p.startswith(kp) for kp in keep_prefixes):
                to_del.append(p)
    f.write("%s: deleting %d duplicate assets\n" % (log_prefix, len(to_del))); f.flush()
    deleted, failed = 0, 0
    for p in to_del:
        try:
            if eal.delete_asset(p):
                deleted += 1
            else:
                failed += 1
        except Exception:
            failed += 1
    f.write("%s: deleted %d failed %d\n" % (log_prefix, deleted, failed)); f.flush()
    # collision stats
    conv = total = 0
    for c, p in assets:
        if c == "StaticMesh":
            mesh = unreal.load_asset(p)
            try:
                bs = mesh.get_editor_property("body_setup")
                n = len(bs.get_editor_property("agg_geom").get_editor_property("convex_elems"))
            except Exception:
                n = 0
            conv += n; total += 1
    f.write("%s: static meshes with collision: total convex hulls=%d across %d meshes\n" % (log_prefix, conv, total))
    f.flush()


try:
    t0 = time.time()
    remap("/Game/SignatureRequired/Roads", "/Game/SignatureRequired/Roads/Materials",
          ["/Game/SignatureRequired/Roads/Materials/", "/Game/SignatureRequired/Roads/Textures/"], "ROADS")
    remap("/Game/SignatureRequired/Park", "/Game/SignatureRequired/Park/Materials",
          ["/Game/SignatureRequired/Park/Materials/", "/Game/SignatureRequired/Park/Textures/"], "PARK")
    # final counts
    for folder in ("/Game/SignatureRequired/Roads", "/Game/SignatureRequired/Park"):
        assets = assets_in(folder)
        by = {}
        for c, p in assets:
            by[c] = by.get(c, 0) + 1
        f.write("FINAL %s: %d assets %s\n" % (folder, len(assets), by))
    # sample slot verification
    for sp in ["/Game/SignatureRequired/Roads/SM_Road_Straight_12x24_A/StaticMeshes/SM_Road_Straight_12x24_A"]:
        m = unreal.load_asset(sp)
        if m:
            mats = m.get_editor_property("static_materials")
            f.write("SAMPLE %s -> %s\n" % (sp.split("/")[-1], [(str(mm.material_slot_name), str(mm.material_interface.get_path_name()) if mm.material_interface else None) for mm in mats]))
    f.write("elapsed %.1fs\nDONE\n" % (time.time() - t0))
except Exception:
    f.write(traceback.format_exc())
finally:
    f.close()
