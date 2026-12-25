"""Assign the classic UE materials to the already-imported citykit + VehiclesV2 meshes (fixes slot remap that
was overwritten by a stale struct array on first import). Safe to re-run."""
import unreal, traceback
OUT = "/private/var/folders/zl/qbyskrpj507fndltc1kgdxrc0000gn/T/opencode/fix_city2_mats_out.txt"
LOG = []
def L(s):
    LOG.append(str(s)); open(OUT, "w").write("\n".join(LOG))
ROOT = "/Game/SignatureRequired"
CK = ROOT + "/CityKit"
CK_MAT = CK + "/Materials"
ROAD_MATS = ROOT + "/Roads/Materials"
VEH = ROOT + "/City/VehiclesV2"
VEH_MAT = VEH + "/Materials"
CK_SLOTS = {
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
VEH_SHARED = {
    "Veh_Glass": VEH_MAT + "/M_Veh_Glass",
    "Veh_Palette_Matte": VEH_MAT + "/M_Veh_Palette_Matte",
    "Veh_Palette_Metal": VEH_MAT + "/M_Veh_Palette_Metal",
}
VEHICLES = ["taxi", "police", "sedan", "van", "box_truck", "city_bus"]
CITYKIT = {
    "Sidewalk": ["SM_Sidewalk_DeadEnd_Apron_24x1_5", "SM_Sidewalk_Patch_4x2", "SM_Sidewalk_CornerFill_2x2"],
    "Ramps": ["SM_Kit_Ramp_Construction_3m6", "SM_Kit_Deck_Construction_4x4", "SM_Kit_Ramp_Kicker_2m4",
              "SM_Kit_Barricade_A", "SM_Kit_Barrel_Construction"],
    "Buildings": ["SM_Bldg_Infill_6x12_Brick", "SM_Bldg_Infill_11x12_Brick", "SM_Bldg_Infill_16x12_Masonry",
                  "SM_Bldg_EndCap_24x12_Masonry", "SM_Bldg_EndCap_28x12_Brick", "SM_Bldg_PartyWall_8m"],
}
def safe_name(s): return s.replace(".", "_").replace("-", "_")
def assign(mesh_path, slot_map, tag):
    mesh = unreal.load_asset(mesh_path)
    if mesh is None:
        L("MISSING MESH " + mesh_path); return False
    mats = list(mesh.get_editor_property("static_materials"))
    bad = 0
    for sm in mats:
        slot = str(sm.material_slot_name)
        tgt = slot_map(slot)
        m = unreal.load_asset(tgt) if tgt else None
        if m is None:
            bad += 1; L("  %s %s: slot %s -> target %s MISSING" % (tag, mesh_path.split("/")[-1], slot, tgt)); continue
        sm.material_interface = m
    mesh.set_editor_property("static_materials", mats)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh)
    # verify
    mats2 = list(mesh.get_editor_property("static_materials"))
    names = [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None) for s in mats2]
    L("OK %-28s %-38s -> %s" % (tag, mesh_path.split("/")[-1], names))
    return bad == 0
try:
    allok = True
    for cat, names in CITYKIT.items():
        for n in names:
            mp = "%s/%s/%s/StaticMeshes/%s" % (CK, cat, n, n)
            allok &= assign(mp, lambda slot: CK_SLOTS.get(slot), cat)
    for role in VEHICLES:
        mp = "%s/%s/StaticMeshes/%s" % (VEH, role, role)
        def lookup(slot, role=role):
            if slot in VEH_SHARED:
                return VEH_SHARED[slot]
            mname = "M_Veh_%s_%s" % (role.title().replace("_", ""), safe_name(slot))
            return VEH_MAT + "/" + mname
        allok &= assign(mp, lookup, "VehiclesV2")
    L("ALL_OK=%s" % allok)
except Exception:
    L(traceback.format_exc())
