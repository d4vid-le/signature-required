import unreal
import os
import glob
import traceback

BASE = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend"
LOG = os.path.join(BASE, "tools", "ue", "logs", "13_saveall.log")
f = open(LOG, "w")
ar = unreal.AssetRegistryHelpers.get_asset_registry()
elsu = unreal.EditorLoadingAndSavingUtils
TS = unreal.TextureCompressionSettings

ROAD_TEX = "/Game/SignatureRequired/Roads/Textures/"
PARK_TEX = "/Game/SignatureRequired/Park/Textures/"
ROAD_MAT = "/Game/SignatureRequired/Roads/Materials/"
PARK_MAT = "/Game/SignatureRequired/Park/Materials/"

ROAD_NAMES = ["MAT_Asphalt", "MAT_Concrete_Sidewalk", "MAT_Curb", "MAT_CastIron_Steel", "MAT_RoadPaint_White", "MAT_RoadPaint_Green"]
PARK_NAMES = ["MAT_Park_Asphalt", "MAT_Park_PathDirt", "MAT_Park_Grass", "MAT_Park_Rock", "MAT_Park_Stone_Block",
              "MAT_Park_Iron", "MAT_Park_Wood", "MAT_Park_Foliage", "MAT_Park_Bark", "MAT_Park_Water",
              "MAT_Park_Sign", "MAT_Park_Skyline_Card"]

packages = []


def add_pkg(obj):
    try:
        packages.append(obj.get_outermost())
    except Exception:
        pass


try:
    # 1. textures: re-apply settings and queue save
    for prefix, names in [(ROAD_TEX, [n + s for n in ROAD_NAMES for s in ("_BaseColor", "_Normal", "_ORM")]),
                          (PARK_TEX, ["asphalt", "bark", "foliage", "grass", "iron", "pathdirt", "rock", "rock_n", "sign", "skyline", "stone", "stone_n", "water", "water_n", "wood"])]:
        for n in names:
            t = unreal.load_asset(prefix + n)
            if t is None:
                f.write("MISSING TEX %s%s\n" % (prefix, n)); continue
            low = n.lower()
            if low.endswith("_normal") or low.endswith("_n"):
                t.set_editor_property("srgb", False)
                t.set_editor_property("compression_settings", TS.TC_NORMALMAP)
            elif low.endswith("_orm"):
                t.set_editor_property("srgb", False)
                t.set_editor_property("compression_settings", TS.TC_MASKS)
            else:
                t.set_editor_property("srgb", True)
                t.set_editor_property("compression_settings", TS.TC_DEFAULT)
            add_pkg(t)
    f.write("textures queued: %d\n" % len(packages)); f.flush()

    # 2. materials: queue save
    mat_before = len(packages)
    for prefix, names in [(ROAD_MAT, ROAD_NAMES), (PARK_MAT, PARK_NAMES)]:
        for n in names:
            m = unreal.load_asset(prefix + n)
            if m is None:
                f.write("MISSING MAT %s%s\n" % (prefix, n)); continue
            try:
                unreal.MaterialEditingLibrary.recompile_material(m)
            except Exception:
                pass
            add_pkg(m)
    f.write("materials queued: %d\n" % (len(packages) - mat_before)); f.flush()

    # 3. remap static meshes + queue save
    remapped = 0
    for folder, mat_folder in [("/Game/SignatureRequired/Roads", ROAD_MAT), ("/Game/SignatureRequired/Park", PARK_MAT)]:
        for a in ar.get_assets_by_path(folder, recursive=True):
            if str(a.asset_class_path.asset_name) != "StaticMesh":
                continue
            p = str(a.package_name)
            mesh = unreal.load_asset(p)
            if mesh is None:
                f.write("MESH LOAD FAIL %s\n" % p); continue
            mats = list(mesh.get_editor_property("static_materials"))
            for sm in mats:
                slot = str(sm.material_slot_name)
                master = unreal.load_asset(mat_folder + slot)
                if master is not None:
                    sm.material_interface = master
            mesh.set_editor_property("static_materials", mats)
            add_pkg(mesh)
            remapped += 1
    f.write("static meshes remapped+queued: %d\n" % remapped); f.flush()

    # 4. save all packages
    uniq = []
    seen = set()
    for p in packages:
        key = p.get_name()
        if key not in seen:
            seen.add(key); uniq.append(p)
    f.write("saving %d unique packages...\n" % len(uniq)); f.flush()
    ok = elsu.save_packages(uniq, False)
    f.write("save_packages -> %s\n" % ok)
    f.write("DONE\n")
except Exception:
    f.write(traceback.format_exc())
finally:
    f.close()
