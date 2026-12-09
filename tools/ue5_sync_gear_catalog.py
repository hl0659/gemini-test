r"""
Ashen Spire — Canonical UE 5.9 Gear Catalog Importer, Socket Sync & Mutable Compiler
------------------------------------------------------------------------------------
ONE repeatable UE 5.9 onboarding script driven 100% by:
  - Config/Equipment/GearCatalog.json
  - tools/pipeline/socket_contract.json

Run via:
  UnrealEditor-Cmd.exe <repo>/AshenSpire.uproject -RenderOffScreen -Unattended -NoSplash -NoSound
    -ExecutePythonScript=<repo>/tools/ue5_sync_gear_catalog.py
(Delete Content/Art/Gear/Mutable/CO_Ashen_Hero_Base.uasset on disk first when rebuilding CO.)
"""
import json
import os
import sys
import unreal
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))  # repo root, resolved from this file

REPO_ROOT = _REPO
CATALOG_JSON = os.path.join(REPO_ROOT, "Config", "Equipment", "GearCatalog.json")
JOHN_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"

sys.path.insert(0, os.path.join(REPO_ROOT, "tools"))
sys.path.insert(0, os.path.join(REPO_ROOT, "tools", "forma"))
import ue5_apply_socket_contract
import import_forma_to_ue5


def ensure_wool_trousers_material():
    """Creates/calibrates matte dark charcoal-brown medieval wool material MI_Ashen_WoolTrousers."""
    dst_path = "/Game/Art/Materials/MI_Ashen_WoolTrousers"
    parent = unreal.EditorAssetLibrary.load_asset("/Game/Art/Materials/MI_Ashen_GambesonCloth")
    if not parent:
        parent = unreal.EditorAssetLibrary.load_asset("/Game/Art/Materials/M_AshenCloth")
    mi = unreal.EditorAssetLibrary.load_asset(dst_path)
    if not mi and parent:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            "MI_Ashen_WoolTrousers", "/Game/Art/Materials", unreal.MaterialInstanceConstant, factory
        )
    if mi and parent:
        unreal.MaterialEditingLibrary.set_material_instance_parent(mi, parent)
        # Apply dark charcoal-brown woven wool tint across whichever vector param name M_AshenCloth/Master uses
        wool_col = unreal.LinearColor(0.085, 0.078, 0.068, 1.0)
        for vname in unreal.MaterialEditingLibrary.get_vector_parameter_names(mi):
            if any(k in str(vname).lower() for k in ("color", "tint", "albedo", "base")):
                unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, vname, wool_col)
        for sname in unreal.MaterialEditingLibrary.get_scalar_parameter_names(mi):
            sl = str(sname).lower()
            if "roughnessbias" in sl:
                unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, sname, 0.35)
            elif sl == "roughness":
                unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, sname, 0.90)
            elif "normal" in sl:
                unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, sname, 0.55)
        unreal.MaterialEditingLibrary.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi, only_if_is_dirty=False)
        unreal.log("SYNC_MAT_OK: MI_Ashen_WoolTrousers (parent=MI_Ashen_GambesonCloth)")

    # Calibrate MI_Ashen_WornLeather to supple matte oiled medieval leather
    mi_l = unreal.EditorAssetLibrary.load_asset("/Game/Art/Materials/MI_Ashen_WornLeather")
    if mi_l:
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_l, "RoughnessBias", 0.24)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_l, "NormalStrength", 0.45)
        unreal.MaterialEditingLibrary.update_material_instance(mi_l)
        unreal.EditorAssetLibrary.save_loaded_asset(mi_l, only_if_is_dirty=False)
        unreal.log("SYNC_MAT_OK: MI_Ashen_WornLeather")


def reimport_skm(fbx_path, dest_dir, asset_name, john_skel, mi_paths):
    if not os.path.exists(fbx_path):
        raise FileNotFoundError(f"Missing FBX: {fbx_path}")
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = False

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = john_skel
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    try:
        opts.skeletal_mesh_import_data.set_editor_property(
            "normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS
        )
    except Exception:
        pass
    task.options = opts
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    dst_path = f"{dest_dir}/{asset_name}"
    skm = unreal.EditorAssetLibrary.load_asset(dst_path)
    if skm and mi_paths:
        mats = list(skm.get_editor_property("materials"))
        for i in range(len(mats)):
            mpath = mi_paths[min(i, len(mi_paths) - 1)]
            mi = unreal.EditorAssetLibrary.load_asset(mpath)
            if mi:
                sm = mats[i]
                sm.material_interface = mi
                mats[i] = sm
        skm.set_editor_property("materials", mats)
    if skm:
        unreal.EditorAssetLibrary.save_loaded_asset(skm, only_if_is_dirty=False)
        b = skm.get_bounds()
        unreal.log(
            f"SYNC_SKM_OK: {asset_name} mats={len(skm.get_editor_property('materials'))} "
            f"origin=({b.origin.x:.1f},{b.origin.y:.1f},{b.origin.z:.1f}) "
            f"ext=({b.box_extent.x:.1f},{b.box_extent.y:.1f},{b.box_extent.z:.1f})"
        )
    return skm


def reimport_clip_hulls():
    hull_dir = os.path.join(REPO_ROOT, "ArtSource", "Mutable", "ClipHulls")
    dest_dir = "/Game/Art/Gear/Mutable/ClipHulls"
    for name in ("SM_ClipHull_Chest", "SM_ClipHull_Pants", "SM_ClipHull_Boots", "SM_ClipHull_Gloves", "SM_ClipHull_1PBodyMask", "SM_ClipHull_1PUpperBodyMask"):
        fbx = os.path.join(hull_dir, f"{name}.fbx")
        if not os.path.exists(fbx):
            continue
        task = unreal.AssetImportTask()
        task.filename = fbx
        task.destination_path = dest_dir
        task.destination_name = name
        task.automated = True
        task.replace_existing = True
        task.save = True
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_as_skeletal = False
        opts.import_materials = False
        opts.import_textures = False
        opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        try:
            opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
            opts.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
        except Exception:
            pass
        task.options = opts
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
        sm = unreal.EditorAssetLibrary.load_asset(f"{dest_dir}/{name}")
        if sm:
            unreal.EditorAssetLibrary.save_loaded_asset(sm, only_if_is_dirty=False)


def reimport_weapons_and_shield():
    # 1. Option 1 Heater Shield
    sh_fbx = os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Shield_KnightHeater_01.fbx")
    if os.path.exists(sh_fbx):
        sh_task = unreal.AssetImportTask()
        sh_task.filename = sh_fbx
        sh_task.destination_path = "/Game/Art/Meshes/Weapons"
        sh_task.destination_name = "SM_Shield_KnightHeater_01"
        sh_task.automated = True
        sh_task.replace_existing = True
        sh_task.save = False
        sh_opts = unreal.FbxImportUI()
        sh_opts.import_mesh = True
        sh_opts.import_as_skeletal = False
        sh_opts.import_animations = False
        sh_opts.import_materials = False
        sh_opts.import_textures = False
        sh_opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
        try:
            sh_opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
            sh_opts.static_mesh_import_data.set_editor_property("auto_generate_collision", False)
        except Exception:
            pass
        sh_task.options = sh_opts
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([sh_task])
        sh = unreal.EditorAssetLibrary.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")
        if sh:
            for i, mpath in enumerate([
                "/Game/Art/Materials/MI_Ashen_ShieldFace",
                "/Game/Art/Materials/MI_Ashen_AgedOak",
                "/Game/Art/Materials/MI_Ashen_WroughtIron",
                "/Game/Art/Materials/MI_Ashen_WornLeather",
            ]):
                mi = unreal.EditorAssetLibrary.load_asset(mpath)
                if mi and i < len(sh.static_materials):
                    sh.set_material(i, mi)
            unreal.EditorAssetLibrary.save_loaded_asset(sh, only_if_is_dirty=False)
            unreal.log("SYNC_WEAPON_OK: SM_Shield_KnightHeater_01")

    # 2. Forma Longsword & Scabbard
    for glb_rel, asset_name in (
        (r"ArtSource\Forma\SM_Weapon_KnightLongsword_01.glb", "SM_Weapon_KnightLongsword_01"),
        (r"ArtSource\Forma\SM_Gear_StarterScabbard_01.glb", "SM_Gear_StarterScabbard_01"),
    ):
        glb = os.path.join(REPO_ROOT, glb_rel)
        if os.path.exists(glb):
            import_forma_to_ue5.import_forma_glb(glb, "/Game/Art/Meshes/Weapons", asset_name, enable_nanite=False)
            unreal.log(f"SYNC_WEAPON_OK: {asset_name}")


def main():
    mutable_only = ("--mutable-only" in sys.argv)
    if not mutable_only:
        john_skel = unreal.EditorAssetLibrary.load_asset(JOHN_SKEL_PATH)
        if not john_skel:
            raise RuntimeError(f"Missing skeleton: {JOHN_SKEL_PATH}")

        ensure_wool_trousers_material()
    reimport_clip_hulls()

    if not mutable_only:
        with open(CATALOG_JSON, "r", encoding="utf-8") as f:
            catalog = json.load(f)

        for item in catalog.get("items", []):
            out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
            reimport_skm(
                out_fbx,
                item["ue_dest_dir"],
                item["ue_asset_name"],
                john_skel,
                item.get("materials", []),
            )

        reimport_weapons_and_shield()
        ue5_apply_socket_contract.apply_contract()

    dt_ok = unreal.AshenPillar2AssetBuilder.sync_gear_data_table_from_json()
    mut_ok = unreal.AshenPillar2AssetBuilder.build_hero_mutable_object()
    co = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/Mutable/CO_Ashen_Hero_Base")
    co_compiled = bool(co and co.is_compiled()) if co else False
    unreal.log(f"GEAR_CATALOG_SYNC_SUMMARY={json.dumps({'dt_ok': bool(dt_ok), 'mut_ok': bool(mut_ok), 'co_compiled': co_compiled})}")
    if not (dt_ok and mut_ok and co_compiled):
        raise RuntimeError(f"Mutable CO rebuild failed: dt_ok={dt_ok} mut_ok={mut_ok} co_compiled={co_compiled}")


if __name__ == "__main__":
    main()
