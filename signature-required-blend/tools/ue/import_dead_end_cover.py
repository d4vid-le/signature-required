"""Import the Blender-authored dead-end asphalt cover and remap it to the shared road material.

Run: UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=tools/ue/import_dead_end_cover.py ...
"""
import os
import traceback
import unreal

OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/import_cover_out.txt"
WS = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required"
SRC = WS + "/signature-required-blend/game/exports/roads/SM_Road_DeadEndCover_12x6.glb"
DEST = "/Game/SignatureRequired/Roads"
NAME = "SM_Road_DeadEndCover_12x6"
ROAD_MAT = "/Game/SignatureRequired/Roads/Materials/MAT_Asphalt"
LOG = []


def L(s):
    LOG.append(str(s))
    with open(OUT, "w") as f:
        f.write("\n".join(LOG))


try:
    eal = unreal.EditorAssetLibrary
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = DEST
    task.destination_name = NAME
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = [str(p) for p in task.imported_object_paths]
    L("imported paths: %s" % paths)

    # Find every static mesh under the new asset's package.
    mesh_path = None
    to_delete = []
    for a in ar.get_assets_by_path(DEST, recursive=True):
        pkg = str(a.package_name)
        cls = str(a.asset_class_path.asset_name)
        if NAME in pkg:
            L("asset %s : %s" % (cls, pkg))
            if cls == "StaticMesh" and mesh_path is None:
                mesh_path = pkg
            if cls in ("Material", "MaterialInstanceConstant", "Texture2D"):
                to_delete.append(pkg)
    if not mesh_path:
        raise RuntimeError("imported static mesh not found under " + DEST)

    mesh = unreal.load_asset(mesh_path)
    mat = unreal.load_asset(ROAD_MAT)
    if mat is None:
        raise RuntimeError("missing road material " + ROAD_MAT)
    mats = list(mesh.get_editor_property("static_materials"))
    for sm in mats:
        sm.material_interface = mat
    mesh.set_editor_property("static_materials", mats)
    eal.save_loaded_asset(mesh)
    L("remapped %s slots on %s" % (len(mats), mesh_path))

    for p in to_delete:
        try:
            L("delete %s -> %s" % (p, eal.delete_asset(p)))
        except Exception as e:
            L("delete failed %s: %r" % (p, e))
    L("DONE")
except Exception:
    L(traceback.format_exc())
