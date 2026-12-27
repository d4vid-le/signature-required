#!/usr/bin/env python3
"""Import the game audio sources into the UE project (headless-safe, idempotent).

Run:
  UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript \
    -script=tools/ue/import_audio_assets.py -unattended -nosplash -nullrhi -nopause

Sources:
  tools/ue/audio_src/*.wav           -> /Game/SignatureRequired/Bike/FX/Audio/SW_*
  tools/ue/audio_src/music/*.ogg     -> /Game/SignatureRequired/Audio/Music/SW_Music_*

The live-editor helper `make_bike_fx_assets.py` imports the same SFX list; this script exists so
audio can be refreshed from a commandlet without touching materials.
"""
import os
import tempfile
import unreal

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else \
    "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend/tools/ue"
AUDIO_SRC = os.path.join(HERE, "audio_src")
MUSIC_SRC = os.path.join(AUDIO_SRC, "music")
SFX_PATH = "/Game/SignatureRequired/Bike/FX/Audio"
MUSIC_PATH = "/Game/SignatureRequired/Audio/Music"
OUT = os.path.join(tempfile.gettempdir(), "sr_audio_import.txt")

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
log = []


def L(msg):
    line = str(msg)
    log.append(line)
    print("[AudioImport] " + line)
    with open(OUT, "w") as f:
        f.write("\n".join(log) + "\n")


def ensure_dir(path):
    try:
        if not eal.does_directory_exist(path):
            eal.make_directory(path)
    except Exception as e:
        L("make_directory %s failed: %r" % (path, e))


def import_wave(src, dest_path, dest_name, looping, kind):
    if not os.path.exists(src):
        raise RuntimeError("missing audio source: " + src)
    task = unreal.AssetImportTask()
    task.filename = src
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.replace_existing = True
    task.replace_existing_settings = True
    task.save = True
    tools.import_asset_tasks([task])
    asset = unreal.load_asset(dest_path + "/" + dest_name)
    if asset is None:
        raise RuntimeError("import produced no asset for %s/%s" % (dest_path, dest_name))
    asset.set_editor_property("looping", bool(looping))
    try:
        asset.set_editor_property("compression_quality", 80)
    except Exception as e:
        L("compression_quality failed on %s: %r" % (dest_name, e))
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([asset.get_outermost()], False)
    if not ok:
        raise RuntimeError("failed to save " + asset.get_path_name())
    info = ""
    for prop in ("duration", "sample_rate", "num_channels", "raw_pcm_resample_frames"):
        try:
            info += " %s=%s" % (prop, asset.get_editor_property(prop))
        except Exception:
            pass
    L("%-4s %-22s looping=%-5s class=%s%s" % (kind, dest_name, asset.get_editor_property("looping"),
                                             asset.get_class().get_name(), info))
    return asset


def main():
    ensure_dir(SFX_PATH)
    ensure_dir(MUSIC_PATH)

    sfx = [
        ("SW_TireScrub", True),
        ("SW_Wind", True),
        ("SW_ChainWhir", True),
        ("SW_SkidChirp", False),
        ("SW_ExitWhoosh", False),
        ("SW_CanClank", False),
        ("SW_TireThump", False),
        ("SW_ImpactThud", False),
        ("SW_HaloChime", False),
        ("SW_Siren", True),
    ]
    for name, looping in sfx:
        import_wave(os.path.join(AUDIO_SRC, name + ".wav"), SFX_PATH, name, looping, "sfx")

    music = [
        ("SW_Music_Runner2088", True),
        ("SW_Music_TheChase", True),
        ("SW_Music_TropicalDream", True),
        ("SW_Music_SunnyHolidays", True),
        ("SW_Music_HappyTrails", True),
    ]
    for name, looping in music:
        import_wave(os.path.join(MUSIC_SRC, name + ".ogg"), MUSIC_PATH, name, looping, "music")

    L("DONE sfx=%d music=%d" % (len(sfx), len(music)))


try:
    main()
except Exception as exc:
    import traceback
    L("FAILED: " + repr(exc))
    L(traceback.format_exc())
    raise
