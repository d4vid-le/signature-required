"""Shared helpers for Unreal Engine 5.9 editor Python (run via EngineWire execute_python)."""
import unreal
import os
import time

LOG_DIR = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend/tools/ue/logs"
SRC_ROOT = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend"
GAME_ROOT = "/Game/SignatureRequired"


def log_open(name):
    os.makedirs(LOG_DIR, exist_ok=True)
    p = os.path.join(LOG_DIR, name)
    return open(p, "w"), p


def import_file(path, dest_path, dest_name=None, save=True, options=None):
    """Import a file with AssetImportTask (Interchange handles glb/fbx/...). Returns (task, imported_paths, error)."""
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = dest_path
    task.destination_name = dest_name or os.path.splitext(os.path.basename(path))[0]
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = save
    if options is not None:
        task.options = options
    try:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    except Exception as e:
        return task, [], "EXC: %r" % (e,)
    paths = [str(p) for p in task.imported_object_paths]
    return task, paths, None


def assets_under(path):
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    out = []
    for a in ar.get_assets_by_path(path, recursive=True):
        out.append((str(a.asset_class_path.asset_name), str(a.package_name)))
    return out
