import unreal
import os
import glob
import time
import traceback

BASE = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend"
LOG = os.path.join(BASE, "tools", "ue", "logs", "10_textures.log")
f = open(LOG, "w")

def import_tex(src, dest, name):
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest
    task.destination_name = name
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in task.imported_object_paths]

def configure_tex(asset_path, kind):
    tex = unreal.load_asset(asset_path)
    if tex is None:
        return "LOAD_FAIL"
    if kind == "normal":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
    elif kind == "mask":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    elif kind == "color":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return "ok"

try:
    for label, pat, dest in [("ROADS", os.path.join(BASE, "game/kit/roads/textures/*.jpg"), "/Game/SignatureRequired/Roads/Textures"),
                             ("PARK", os.path.join(BASE, "game/kit/park/textures/*.png"), "/Game/SignatureRequired/Park/Textures")]:
        f.write("== %s -> %s\n" % (label, dest)); f.flush()
        for src in sorted(glob.glob(pat)):
            base = os.path.splitext(os.path.basename(src))[0]
            low = base.lower()
            if low.endswith("_normal") or low.endswith("_n"):
                kind = "normal"
            elif low.endswith("_orm"):
                kind = "mask"
            else:
                kind = "color"
            try:
                paths = import_tex(src, dest, base)
                asset_path = paths[0].split(".")[0] if paths else None
                status = configure_tex(asset_path, kind) if asset_path else "NO_PATH"
                f.write("  %-34s %-6s -> %s\n" % (base, kind, status))
            except Exception:
                f.write("  %-34s ERR %s\n" % (base, traceback.format_exc().splitlines()[-1]))
            f.flush()
    f.write("DONE\n")
except Exception:
    f.write(traceback.format_exc())
finally:
    f.close()
