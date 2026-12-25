"""Set correct sRGB/compression on citykit + vehicle v2 PBR support textures (so Masks/Normal samplers compile)."""
import unreal, traceback
OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/fix_city2_tex_out.txt"
LOG = []
def L(s):
    LOG.append(str(s)); open(OUT, "w").write("\n".join(LOG))
TC = unreal.TextureCompressionSettings
AR = unreal.AssetRegistryHelpers.get_asset_registry()
EAL = unreal.EditorAssetLibrary
try:
    n = 0
    # citykit ORM -> masks, normals -> normalmap
    for a in AR.get_assets_by_path("/Game/SignatureRequired/CityKit/Textures", recursive=True):
        p = str(a.package_name); nm = p.split("/")[-1]
        t = unreal.load_asset(p)
        if nm.endswith("_ORM"):
            t.set_editor_property("srgb", False); t.set_editor_property("compression_settings", TC.TC_MASKS)
            t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
            EAL.save_loaded_asset(t); n += 1; L("ORM  %s" % nm)
        elif nm.endswith("_Normal"):
            t.set_editor_property("srgb", False); t.set_editor_property("compression_settings", TC.TC_NORMALMAP)
            t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP)
            EAL.save_loaded_asset(t); n += 1; L("NRM  %s" % nm)
        elif nm.endswith("_BaseColor"):
            t.set_editor_property("srgb", True); t.set_editor_property("compression_settings", TC.TC_DEFAULT)
            EAL.save_loaded_asset(t)
    # vehicles: kept metallicRoughness -> masks
    for role in ["taxi", "police", "sedan", "van", "box_truck", "city_bus"]:
        for a in AR.get_assets_by_path("/Game/SignatureRequired/City/VehiclesV2/%s/Textures" % role, recursive=True):
            p = str(a.package_name); nm = p.split("/")[-1]
            if nm.endswith("_metallicRoughness"):
                t = unreal.load_asset(p)
                t.set_editor_property("srgb", False); t.set_editor_property("compression_settings", TC.TC_MASKS)
                t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
                EAL.save_loaded_asset(t); n += 1; L("MR   %s/%s" % (role, nm))
            elif nm.endswith("_baseColor"):
                t = unreal.load_asset(p)
                t.set_editor_property("srgb", True); t.set_editor_property("compression_settings", TC.TC_DEFAULT)
                try: t.set_editor_property("max_texture_size", 512)
                except Exception: pass
                EAL.save_loaded_asset(t)
    L("DONE changed=%d" % n)
except Exception:
    L(traceback.format_exc())
