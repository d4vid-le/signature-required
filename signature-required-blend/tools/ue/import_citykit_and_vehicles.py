"""Import citykit (14 assets) + vehicles v2 (6) with classic UE materials, remap mesh slots, delete duplicates.

Run: UnrealEditor-Cmd SignatureRequired.uproject -run=pythonscript -script=tools/ue/import_citykit_and_vehicles.py -unattended -nosplash -nullrhi -nopause
Idempotent: re-imports GLBs (replace_existing) and rebuilds the materials in place.
"""
import unreal, os, time, traceback

OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/import_city2_out.txt"
WS = "/Users/dblab/Development/Operations/unreal-engine/Unreal Project/signature-required/signature-required-blend"
LOG = []


def L(s):
    LOG.append(str(s))
    open(OUT, "w").write("\n".join(LOG))


ROOT = "/Game/SignatureRequired"
CK = ROOT + "/CityKit"
CK_TEX = CK + "/Textures"
CK_MAT = CK + "/Materials"
VEH = ROOT + "/City/VehiclesV2"
VEH_MAT = VEH + "/Materials"
ROAD_MATS = ROOT + "/Roads/Materials"
ROAD_TEX = ROOT + "/Roads/Textures"

CITYKIT_GLBS = {
    "Sidewalk": ["SM_Sidewalk_DeadEnd_Apron_24x1_5", "SM_Sidewalk_Patch_4x2", "SM_Sidewalk_CornerFill_2x2"],
    "Ramps": ["SM_Kit_Ramp_Construction_3m6", "SM_Kit_Deck_Construction_4x4", "SM_Kit_Ramp_Kicker_2m4",
              "SM_Kit_Barricade_A", "SM_Kit_Barrel_Construction", "SM_Kit_Cone_Construction"],
    "Buildings": ["SM_Bldg_Infill_6x12_Brick", "SM_Bldg_Infill_11x12_Brick", "SM_Bldg_Infill_16x12_Masonry",
                  "SM_Bldg_EndCap_24x12_Masonry", "SM_Bldg_EndCap_28x12_Brick", "SM_Bldg_PartyWall_8m"],
}
VEHICLES = ["taxi", "police", "sedan", "van", "box_truck", "city_bus"]

CITYKIT_TEXTURES = [
    "MAT_Bldg_Facade_Brick_BaseColor", "MAT_Bldg_Facade_Masonry_BaseColor", "MAT_Bldg_BrickWall_BaseColor",
    "MAT_Kit_SteelDeck_BaseColor", "MAT_Kit_SteelDeck_Normal", "MAT_Kit_SteelDeck_ORM",
    "MAT_Kit_Plywood_BaseColor", "MAT_Kit_Plywood_Normal", "MAT_Kit_Plywood_ORM",
    "MAT_Kit_Hazard_BaseColor",
]

# slot name (as authored in the GLBs) -> UE material asset path
CITYKIT_SLOTS = {
    "MAT_Concrete_Sidewalk": ROAD_MATS + "/MAT_Concrete_Sidewalk",
    "MAT_Curb": ROAD_MATS + "/MAT_Curb",
    "MAT_Bldg_Facade_Brick": CK_MAT + "/M_Bldg_Facade_Brick",
    "MAT_Bldg_Facade_Masonry": CK_MAT + "/M_Bldg_Facade_Masonry",
    "MAT_Bldg_BrickWall": CK_MAT + "/M_Bldg_BrickWall",
    "MAT_Bldg_Roof": CK_MAT + "/M_Bldg_Roof",
    "MAT_Bldg_Cornice": CK_MAT + "/M_Bldg_Cornice",
    "MAT_Kit_SteelDeck": CK_MAT + "/M_Kit_SteelDeck",
    "MAT_Kit_Plywood": CK_MAT + "/M_Kit_Plywood",
    "MAT_Kit_Hazard": CK_MAT + "/M_Kit_Hazard",
    "MAT_Kit_YellowSteel": CK_MAT + "/M_Kit_YellowSteel",
    "MAT_Kit_DarkSteel": CK_MAT + "/M_Kit_DarkSteel",
    "MAT_Kit_OrangePaint": CK_MAT + "/M_Kit_OrangePaint",
    "MAT_Kit_WhitePaint": CK_MAT + "/M_Kit_WhitePaint",
}

SHARED_VEH = {
    "Veh_Glass": VEH_MAT + "/M_Veh_Glass",
    "Veh_Palette_Matte": VEH_MAT + "/M_Veh_Palette_Matte",
    "Veh_Palette_Metal": VEH_MAT + "/M_Veh_Palette_Metal",
    # Refined red sedan (exports/vehicles_v2/sedan.glb, built by scripts/refine_sedan.py):
    "Veh_Sedan_Paint": VEH_MAT + "/M_Veh_Sedan_Paint",
    "Veh_Sedan_Rim": VEH_MAT + "/M_Veh_Sedan_Rim",
    "Veh_Sedan_Chrome": VEH_MAT + "/M_Veh_Sedan_Chrome",
    "Veh_Sedan_Trim": VEH_MAT + "/M_Veh_Sedan_Trim",
}

MAT = unreal.MaterialProperty
ST = unreal.MaterialSamplerType


def _safe_name(s):
    return s.replace(".", "_").replace("-", "_")


class Kit:
    pass


def build(Kit):
    K = Kit()
    K.FX = unreal.MaterialEditingLibrary
    K.EAL = unreal.EditorAssetLibrary
    K.AR = unreal.AssetRegistryHelpers.get_asset_registry()
    K.AT = unreal.AssetToolsHelpers.get_asset_tools()

    def new_mat(path, name):
        full = path + "/" + name
        if K.EAL.does_asset_exist(full):
            mat = unreal.load_asset(full)
            K.FX.delete_all_material_expressions(mat)
        else:
            mat = K.AT.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())
        mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_SURFACE)
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        mat.set_editor_property("two_sided", False)
        try:
            mat.set_editor_property("used_with_static_lighting", False)
        except Exception:
            pass
        return mat

    def add(mat, cls, x, y, **props):
        e = K.FX.create_material_expression(mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def conn(a, ao, b, bi):
        if not K.FX.connect_material_expressions(a, ao, b, bi):
            raise RuntimeError("connect failed %s[%s] -> %s[%s]" % (a.get_class().get_name(), ao, b.get_class().get_name(), bi))

    def prop(a, ao, p):
        if not K.FX.connect_material_property(a, ao, p):
            raise RuntimeError("prop connect failed %s -> %s" % (a.get_class().get_name(), p))

    def tex(path):
        t = unreal.load_asset(path)
        if t is None:
            raise RuntimeError("missing texture " + path)
        return t

    def base(sample, port="RGB"):
        return sample, port

    def mat_base_only(path, name, bctex, rough=0.85, metal=0.0, spec=0.4):
        mat = new_mat(path, name)
        s = add(mat, unreal.MaterialExpressionTextureSample, -600, -100, texture=tex(bctex), sampler_type=ST.SAMPLERTYPE_COLOR)
        prop(s, "RGB", MAT.MP_BASE_COLOR)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 200, parameter_name="Roughness", default_value=rough), "", MAT.MP_ROUGHNESS)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 320, parameter_name="Metallic", default_value=metal), "", MAT.MP_METALLIC)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 440, parameter_name="Specular", default_value=spec), "", MAT.MP_SPECULAR)
        K.EAL.save_loaded_asset(mat)
        return mat

    def mat_pbr(path, name, bctex, ormtex=None, nrmtex=None, rough=0.8, metal=0.0):
        """Classic lit PBR material: BaseColor (+ ORM as masks + Normal), road-material wiring."""
        mat = new_mat(path, name)
        bc = add(mat, unreal.MaterialExpressionTextureSample, -600, -100, texture=tex(bctex), sampler_type=ST.SAMPLERTYPE_COLOR)
        prop(bc, "RGB", MAT.MP_BASE_COLOR)
        if ormtex:
            orm = add(mat, unreal.MaterialExpressionTextureSample, -600, -420, texture=tex(ormtex), sampler_type=ST.SAMPLERTYPE_MASKS)
            prop(orm, "R", MAT.MP_AMBIENT_OCCLUSION)
            prop(orm, "G", MAT.MP_ROUGHNESS)
            prop(orm, "B", MAT.MP_METALLIC)
        else:
            prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 200, parameter_name="Roughness", default_value=rough), "", MAT.MP_ROUGHNESS)
            prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 320, parameter_name="Metallic", default_value=metal), "", MAT.MP_METALLIC)
        if nrmtex:
            nm = add(mat, unreal.MaterialExpressionTextureSample, -600, -740, texture=tex(nrmtex), sampler_type=ST.SAMPLERTYPE_NORMAL)
            prop(nm, "RGB", MAT.MP_NORMAL)
        K.EAL.save_loaded_asset(mat)
        return mat

    def mat_flat(path, name, color, rough=0.7, metal=0.0, spec=0.4):
        mat = new_mat(path, name)
        vp = add(mat, unreal.MaterialExpressionVectorParameter, -650, 0, parameter_name="Color",
                 default_value=unreal.LinearColor(color[0], color[1], color[2], 1.0))
        prop(vp, "RGB", MAT.MP_BASE_COLOR)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 200, parameter_name="Roughness", default_value=rough), "", MAT.MP_ROUGHNESS)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 320, parameter_name="Metallic", default_value=metal), "", MAT.MP_METALLIC)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 440, parameter_name="Specular", default_value=spec), "", MAT.MP_SPECULAR)
        K.EAL.save_loaded_asset(mat)
        return mat

    def mat_vcol(path, name, rough, metal):
        mat = new_mat(path, name)
        vc = add(mat, unreal.MaterialExpressionVertexColor, -650, 0)
        prop(vc, "RGB", MAT.MP_BASE_COLOR)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 200, parameter_name="Roughness", default_value=rough), "", MAT.MP_ROUGHNESS)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 320, parameter_name="Metallic", default_value=metal), "", MAT.MP_METALLIC)
        prop(add(mat, unreal.MaterialExpressionScalarParameter, -400, 440, parameter_name="Specular", default_value=0.4), "", MAT.MP_SPECULAR)
        K.EAL.save_loaded_asset(mat)
        return mat

    def import_file(src, dest, name):
        t = unreal.AssetImportTask()
        t.filename = src
        t.destination_path = dest
        t.destination_name = name
        t.automated = True
        t.replace_existing = True
        t.replace_existing_settings = True
        t.save = True
        K.AT.import_asset_tasks([t])
        return [str(p) for p in t.imported_object_paths]

    def assets_under(path, cls=None):
        out = []
        for a in K.AR.get_assets_by_path(path, recursive=True):
            c = str(a.asset_class_path.asset_name)
            if cls is None or c == cls:
                out.append(str(a.package_name))
        return out

    def find_mesh(root):
        for p in assets_under(root, "StaticMesh"):
            return p
        return None

    def remap_mesh(mesh_path, slot_map):
        mesh = unreal.load_asset(mesh_path)
        mats = list(mesh.get_editor_property("static_materials"))
        unknown = []
        for i, sm in enumerate(mats):
            slot = str(sm.material_slot_name)
            tgt = slot_map.get(slot)
            if tgt is None:
                # tolerate suffixes / variants
                for k, v in slot_map.items():
                    if slot.startswith(k):
                        tgt = v
                        break
            if tgt is None:
                unknown.append(slot)
                continue
            m = unreal.load_asset(tgt)
            if m is None:
                raise RuntimeError("missing material %s for slot %s" % (tgt, slot))
            sm.material_interface = m          # mutate the struct copy, then write the whole array back
        mesh.set_editor_property("static_materials", mats)
        K.EAL.save_loaded_asset(mesh)
        return unknown

    def delete_folder_assets(path, classes=("Material", "MaterialInstanceConstant", "Texture2D")):
        n = 0
        for p in assets_under(path):
            a = K.AR.get_assets_by_path(path, recursive=True)
        for a in K.AR.get_assets_by_path(path, recursive=True):
            c = str(a.asset_class_path.asset_name)
            if c in classes:
                try:
                    if K.EAL.delete_asset(str(a.package_name)):
                        n += 1
                except Exception as ex:
                    L("  delete warn %s %r" % (a.package_name, ex))
        return n

    return dict(K=K, new_mat=new_mat, add=add, conn=conn, prop=prop, tex=tex, mat_base_only=mat_base_only,
                mat_pbr=mat_pbr, mat_flat=mat_flat, mat_vcol=mat_vcol, import_file=import_file,
                assets_under=assets_under, find_mesh=find_mesh, remap_mesh=remap_mesh,
                delete_folder_assets=delete_folder_assets)


def main():
    t0 = time.time()
    K_ = build(Kit)
    # ---------------- 1. citykit textures + materials
    for nm in CITYKIT_TEXTURES:
        src = os.path.join(WS, "game", "kit", "citykit", "textures", nm + ".jpg")
        if not os.path.exists(src):
            raise RuntimeError("missing " + src)
        p = K_["import_file"](src, CK_TEX, nm)
        L("tex %-34s -> %s" % (nm, [x.split(".")[-1] for x in p][:1]))
    T = CK_TEX + "/"
    K_["mat_base_only"](CK_MAT, "M_Bldg_Facade_Brick", T + "MAT_Bldg_Facade_Brick_BaseColor", rough=0.86)
    K_["mat_base_only"](CK_MAT, "M_Bldg_Facade_Masonry", T + "MAT_Bldg_Facade_Masonry_BaseColor", rough=0.86)
    K_["mat_base_only"](CK_MAT, "M_Bldg_BrickWall", T + "MAT_Bldg_BrickWall_BaseColor", rough=0.88)
    K_["mat_pbr"](CK_MAT, "M_Kit_SteelDeck", T + "MAT_Kit_SteelDeck_BaseColor", T + "MAT_Kit_SteelDeck_ORM", T + "MAT_Kit_SteelDeck_Normal")
    K_["mat_pbr"](CK_MAT, "M_Kit_Plywood", T + "MAT_Kit_Plywood_BaseColor", T + "MAT_Kit_Plywood_ORM", T + "MAT_Kit_Plywood_Normal")
    K_["mat_base_only"](CK_MAT, "M_Kit_Hazard", T + "MAT_Kit_Hazard_BaseColor", rough=0.62, metal=0.05)
    K_["mat_flat"](CK_MAT, "M_Bldg_Roof", (0.035, 0.037, 0.042), 0.92, 0.0)
    K_["mat_flat"](CK_MAT, "M_Bldg_Cornice", (0.14, 0.13, 0.12), 0.86, 0.0)
    K_["mat_flat"](CK_MAT, "M_Kit_YellowSteel", (0.74, 0.46, 0.03), 0.46, 0.32)
    K_["mat_flat"](CK_MAT, "M_Kit_DarkSteel", (0.045, 0.05, 0.055), 0.50, 0.60)
    K_["mat_flat"](CK_MAT, "M_Kit_OrangePaint", (0.78, 0.18, 0.015), 0.56, 0.08)
    K_["mat_flat"](CK_MAT, "M_Kit_WhitePaint", (0.80, 0.80, 0.78), 0.58, 0.05)
    # shared vehicle materials
    K_["mat_flat"](VEH_MAT, "M_Veh_Glass", (0.045, 0.06, 0.075), 0.14, 0.25, spec=0.6)
    K_["mat_vcol"](VEH_MAT, "M_Veh_Palette_Matte", 0.72, 0.0)
    K_["mat_vcol"](VEH_MAT, "M_Veh_Palette_Metal", 0.26, 0.85)
    # Refined sedan fixed materials (linear colours matched to exports/vehicles_v2/sedan.glb)
    K_["mat_flat"](VEH_MAT, "M_Veh_Sedan_Paint", (0.40, 0.014, 0.011), 0.24, 0.55, spec=0.5)
    K_["mat_flat"](VEH_MAT, "M_Veh_Sedan_Rim", (0.55, 0.57, 0.60), 0.26, 0.80, spec=0.5)
    K_["mat_flat"](VEH_MAT, "M_Veh_Sedan_Chrome", (0.72, 0.74, 0.78), 0.16, 0.92, spec=0.5)
    K_["mat_flat"](VEH_MAT, "M_Veh_Sedan_Trim", (0.018, 0.020, 0.024), 0.78, 0.0, spec=0.4)
    L("materials built: citykit 12 + shared veh 3 + sedan 4  (%.1fs)" % (time.time() - t0))

    # ---------------- 2. citykit GLBs
    ck_results = {}
    for cat, names in CITYKIT_GLBS.items():
        for name in names:
            src = os.path.join(WS, "game", "exports", "citykit", cat.lower(), name + ".glb")
            paths = K_["import_file"](src, CK + "/" + cat, name)
            root = CK + "/" + cat + "/" + name
            mesh_path = root + "/StaticMeshes/" + name
            if not K_["K"].EAL.does_asset_exist(mesh_path):
                found = K_["find_mesh"](root)
                if not found:
                    raise RuntimeError("no static mesh imported for " + name + " paths=" + str(paths[:3]))
                mesh_path = found
            unknown = K_["remap_mesh"](mesh_path, CITYKIT_SLOTS)
            ndel = K_["delete_folder_assets"](root)
            ck_results[name] = dict(mesh=mesh_path, unknown=unknown, deleted=ndel)
            L("GLB %-34s mesh=%s unknown_slots=%s deleted=%d" % (name, mesh_path.split("/")[-1], unknown, ndel))
        # end cat

    # ---------------- 3. vehicles
    import json as _json, struct as _struct

    def glb_mat_images(src):
        """Map normalised glTF material name -> (baseColorImage, mrImage, normalImage) image names."""
        with open(src, "rb") as f:
            f.read(12)
            clen, _ = _struct.unpack("<I4s", f.read(8))
            j = _json.loads(f.read(clen))
        texs = j.get("textures", [])

        def iname(ti):
            if ti is None:
                return None
            s = texs[ti].get("source")
            return j["images"][s].get("name") if s is not None else None

        out = {}
        for m in j.get("materials", []):
            pbr = m.get("pbrMetallicRoughness", {})
            bc = iname(pbr.get("baseColorTexture", {}).get("index"))
            mr = iname(pbr.get("metallicRoughnessTexture", {}).get("index")) if "metallicRoughnessTexture" in pbr else None
            nr = iname(m.get("normalTexture", {}).get("index")) if "normalTexture" in m else None
            out[m["name"].replace(".", "_")] = (bc, mr, nr)
        return out

    def norm_t(s):
        return None if s is None else s.replace(".", "_")

    veh_results = {}
    for role in VEHICLES:
        src = os.path.join(WS, "game", "exports", "vehicles_v2", role + ".glb")
        paths = K_["import_file"](src, VEH, role)
        root = VEH + "/" + role
        mesh_path = K_["find_mesh"](root)
        if not mesh_path:
            raise RuntimeError("no static mesh for vehicle " + role)
        mesh = unreal.load_asset(mesh_path)
        slots = [(str(s.material_slot_name), str(s.material_interface.get_path_name()) if s.material_interface else None)
                 for s in mesh.get_editor_property("static_materials")]
        tex_names = {p.split("/")[-1]: p for p in K_["assets_under"](root + "/Textures", "Texture2D")}
        gmap = glb_mat_images(src)
        slot_map = {}
        for slot, _ in slots:
            if slot in SHARED_VEH:
                slot_map[slot] = SHARED_VEH[slot]
                continue
            info = gmap.get(slot) or gmap.get(_safe_name(slot))
            if info is None:
                raise RuntimeError("%s: no glTF material info for slot %s (have %s)" % (role, slot, sorted(gmap)))
            bc_img, mr_img, nr_img = info
            def resolve(img, kind):
                if img is None:
                    return None
                p = tex_names.get(norm_t(img))
                if p is not None:
                    return p
                # tolerant: strip role-ish suffixes and match
                for k, v in tex_names.items():
                    if norm_t(img).lower() in k.lower() or k.lower() in norm_t(img).lower():
                        return v
                raise RuntimeError("%s %s: texture %s (%s) not in %s" % (role, slot, img, kind, sorted(tex_names)))
            bc = resolve(bc_img, "base")
            mr = resolve(mr_img, "mr")
            nr = resolve(nr_img, "normal")
            mname = "M_Veh_%s_%s" % (role.title().replace("_", ""), _safe_name(slot))
            K_["mat_pbr"](VEH_MAT, mname, bc, mr, nr)
            slot_map[slot] = VEH_MAT + "/" + mname
            L("   %s %-26s bc=%s mr=%s nr=%s -> %s" % (role, slot, bc.split("/")[-1], mr.split("/")[-1] if mr else None, nr.split("/")[-1] if nr else None, mname))
        unknown = K_["remap_mesh"](mesh_path, slot_map)
        # Web/mobile cook strips Nanite and renders the auto-generated fallback, which crushes
        # these low-poly cars (cars looked melted/broken on the WebGPU build). Keep the full
        # authored mesh as LOD0 by disabling Nanite on every vehicle static mesh.
        try:
            sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
            ns = sms.get_nanite_settings(mesh)
            if ns.enabled:
                ns.enabled = False
                sms.set_nanite_settings(mesh, ns)
                K_["K"].EAL.save_loaded_asset(mesh)
                L("   %s: Nanite disabled (full LOD0 kept for Web)" % role)
        except Exception as ex:
            L("   %s: Nanite disable warning %r" % (role, ex))
        # delete Interchange MaterialInstanceConstants only (keep Textures we reference)
        ndel = K_["delete_folder_assets"](root, classes=("Material", "MaterialInstanceConstant"))
        veh_results[role] = dict(mesh=mesh_path, slots=[s for s, _ in slots], maps=slot_map, unknown=unknown, deleted=ndel)
        L("VEH %-10s mesh=%s slots=%s unknown=%s deletedMIC=%d" % (role, mesh_path.split("/")[-1], [s for s, _ in slots], unknown, ndel))

    # Re-importing can leave materials from an older slot layout behind (e.g. the old
    # M_Veh_Sedan_Material_050/051 pair after the refined sedan moved to dedicated
    # paint/rim/chrome/trim materials). Remove any M_Veh_<Role>_* not used by this import.
    stale_removed = 0
    for role in VEHICLES:
        prefix = "M_Veh_%s_" % role.title().replace("_", "")
        valid = set(p.rsplit("/", 1)[-1] for p in veh_results[role]["maps"].values() if p.startswith(VEH_MAT + "/"))
        for p in list(K_["assets_under"](VEH_MAT, "Material")):
            nm = p.rsplit("/", 1)[-1]
            if nm.startswith(prefix) and nm not in valid:
                try:
                    if K_["K"].EAL.delete_asset(p):
                        stale_removed += 1
                        L("purged stale material %s" % nm)
                except Exception as ex:
                    L("purge warn %s %r" % (nm, ex))
    L("stale vehicle materials removed: %d" % stale_removed)

    L("ALL DONE %.1fs  citykit=%d vehicles=%d" % (time.time() - t0, len(ck_results), len(veh_results)))


try:
    main()
except Exception:
    L(traceback.format_exc())
