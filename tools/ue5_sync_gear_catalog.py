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


def _import_pbr_texture(png_path, dest_dir, asset_name, kind):
    """Import a 2K PBR PNG (kind in 'D', 'N', 'ARM') with strict UE 5.9 sRGB/Compression settings."""
    if not os.path.exists(png_path):
        raise FileNotFoundError(f"Missing PBR texture: {png_path}")
    task = unreal.AssetImportTask()
    task.filename = png_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

    tex = unreal.EditorAssetLibrary.load_asset(f"{dest_dir}/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed to import texture {dest_dir}/{asset_name}")
    if kind == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        try:
            tex.set_editor_property("flip_green_channel", False)  # Already DirectX -Y baked!
        except Exception:
            pass
    elif kind == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    unreal.EditorAssetLibrary.save_loaded_asset(tex, only_if_is_dirty=False)
    return tex


def _ensure_mi(dest_dir, mi_name, parent_path):
    full = f"{dest_dir}/{mi_name}"
    parent = unreal.EditorAssetLibrary.load_asset(parent_path)
    if not parent:
        raise RuntimeError(f"Missing parent material for {full}: {parent_path}")
    mi = unreal.EditorAssetLibrary.load_asset(full)
    if not mi:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            mi_name, dest_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
        )
    unreal.MaterialEditingLibrary.set_material_instance_parent(mi, parent)
    unreal.MaterialEditingLibrary.clear_all_material_instance_parameters(mi)
    return mi


def ensure_climber_variety_materials():
    """Imports 2K Notch B PBR maps for GothicPlate & GothicGauntlets and builds Climber variety MIs (never edits master materials)."""
    # 1. Gothic Plate & Gothic Gauntlets (untainted M_AshenCharacter instances — Notch B baked into 2K textures!)
    for folder, name in (("GothicPlate", "GothicPlate"), ("GothicGauntlets", "GothicGauntlets")):
        src_dir = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", folder)
        tex_ue_dir = "/Game/Art/Gear/GothicPlate/Textures"
        td = _import_pbr_texture(os.path.join(src_dir, f"T_Ashen_{name}_D.png"), tex_ue_dir, f"T_Ashen_{name}_D", "D")
        tn = _import_pbr_texture(os.path.join(src_dir, f"T_Ashen_{name}_N.png"), tex_ue_dir, f"T_Ashen_{name}_N", "N")
        ta = _import_pbr_texture(os.path.join(src_dir, f"T_Ashen_{name}_ARM.png"), tex_ue_dir, f"T_Ashen_{name}_ARM", "ARM")

        mi = _ensure_mi("/Game/Art/Gear/GothicPlate", f"MI_Ashen_{name}", "/Game/Art/Materials/M_AshenCharacter")
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi, "AlbedoMap", td)
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi, "NormalMap", tn)
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi, "ARMMap", ta)
        unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(0.84, 0.86, 0.90, 1.0))
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", 0.44)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "Desaturation", 0.12)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", 0.34)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 0.92)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", 0.12)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "MetallicMax", 0.72)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "AOStrength", 0.92)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", 0.88)
        unreal.MaterialEditingLibrary.update_material_instance(mi)
        unreal.EditorAssetLibrary.save_loaded_asset(mi, only_if_is_dirty=False)
        unreal.log(f"SYNC_MAT_OK: /Game/Art/Gear/GothicPlate/MI_Ashen_{name}")

    # 2. Kettle Helm forged steel (Notch B #484E56 weathered forged iron/steel on M_AshenCharacter -> Mutable-safe!)
    mi_kh = _ensure_mi("/Game/Art/Gear/Headwear", "MI_Ashen_KettleHelm_Steel", "/Game/Art/Materials/M_AshenCharacter")
    t_plate_d = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/GothicPlate/Textures/T_Ashen_GothicPlate_D")
    t_plate_n = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/GothicPlate/Textures/T_Ashen_GothicPlate_N")
    t_plate_a = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/GothicPlate/Textures/T_Ashen_GothicPlate_ARM")
    if t_plate_d: unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_kh, "AlbedoMap", t_plate_d)
    if t_plate_n: unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_kh, "NormalMap", t_plate_n)
    if t_plate_a: unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_kh, "ARMMap", t_plate_a)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi_kh, "AlbedoTint", unreal.LinearColor(0.76, 0.78, 0.82, 1.0))
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "UV_Tiling", 1.8)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "AlbedoGain", 0.42)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "Desaturation", 0.28)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "CreviceDarken", 0.30)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "RoughnessScale", 0.92)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "RoughnessBias", 0.14)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "MetallicMin", 0.42)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "MetallicMax", 0.72)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_kh, "NormalIntensity", 0.52)
    unreal.MaterialEditingLibrary.update_material_instance(mi_kh)
    unreal.EditorAssetLibrary.save_loaded_asset(mi_kh, only_if_is_dirty=False)
    unreal.log("SYNC_MAT_OK: /Game/Art/Gear/Headwear/MI_Ashen_KettleHelm_Steel")

    # 3. Dedicated 1K Notch B Woven Wool maps for Frontier Hood & Pyro Hood (NEVER falls back to white cloth -> zero pastel pink!)
    hw_src = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", "Headwear")
    hw_tex_dir = "/Game/Art/Gear/Headwear/Textures"
    fh_d = _import_pbr_texture(os.path.join(hw_src, "T_Ashen_FrontierHood_D.png"), hw_tex_dir, "T_Ashen_FrontierHood_D", "D")
    fh_n = _import_pbr_texture(os.path.join(hw_src, "T_Ashen_FrontierHood_N.png"), hw_tex_dir, "T_Ashen_FrontierHood_N", "N")
    fh_a = _import_pbr_texture(os.path.join(hw_src, "T_Ashen_FrontierHood_ARM.png"), hw_tex_dir, "T_Ashen_FrontierHood_ARM", "ARM")

    mi_fh = _ensure_mi("/Game/Art/Gear/Headwear", "MI_Ashen_FrontierHood_Cloth", "/Game/Art/Materials/M_AshenCharacter")
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_fh, "AlbedoMap", fh_d)
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_fh, "NormalMap", fh_n)
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_fh, "ARMMap", fh_a)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi_fh, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "UV_Tiling", 1.5)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "AlbedoGain", 0.72)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "Desaturation", 0.08)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "CreviceDarken", 0.34)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "RoughnessScale", 1.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "RoughnessBias", 0.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "MetallicMin", 0.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "MetallicMax", 0.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "AOStrength", 0.90)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_fh, "NormalIntensity", 0.80)
    unreal.MaterialEditingLibrary.update_material_instance(mi_fh)
    unreal.EditorAssetLibrary.save_loaded_asset(mi_fh, only_if_is_dirty=False)
    unreal.log("SYNC_MAT_OK: /Game/Art/Gear/Headwear/MI_Ashen_FrontierHood_Cloth")

    # 4. Pyro Hood Cloth (dark charred soot-crimson / oxblood-umber wool, sRGB max <= 0.25, sat <= 0.35, matte 0.88-0.94!)
    ph_d = _import_pbr_texture(os.path.join(hw_src, "T_Ashen_PyroHood_D.png"), hw_tex_dir, "T_Ashen_PyroHood_D", "D")
    ph_n = _import_pbr_texture(os.path.join(hw_src, "T_Ashen_PyroHood_N.png"), hw_tex_dir, "T_Ashen_PyroHood_N", "N")
    ph_a = _import_pbr_texture(os.path.join(hw_src, "T_Ashen_PyroHood_ARM.png"), hw_tex_dir, "T_Ashen_PyroHood_ARM", "ARM")

    mi_ph = _ensure_mi("/Game/Art/Gear/Headwear", "MI_Ashen_PyroHood_Cloth", "/Game/Art/Materials/M_AshenCharacter")
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_ph, "AlbedoMap", ph_d)
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_ph, "NormalMap", ph_n)
    unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi_ph, "ARMMap", ph_a)
    unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi_ph, "AlbedoTint", unreal.LinearColor(0.92, 0.82, 0.80, 1.0))
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "UV_Tiling", 1.5)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "AlbedoGain", 0.56)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "Desaturation", 0.10)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "CreviceDarken", 0.38)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "RoughnessScale", 1.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "RoughnessBias", 0.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "MetallicMin", 0.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "MetallicMax", 0.0)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "AOStrength", 0.92)
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_ph, "NormalIntensity", 0.82)
    unreal.MaterialEditingLibrary.update_material_instance(mi_ph)
    unreal.EditorAssetLibrary.save_loaded_asset(mi_ph, only_if_is_dirty=False)
    unreal.log("SYNC_MAT_OK: /Game/Art/Gear/Headwear/MI_Ashen_PyroHood_Cloth")

    # 5. Pyro Gambeson (shared Meshy Gambeson in deep charred soot-umber dye — zero skin clobber!)
    mi_pg = _ensure_mi("/Game/Art/Gear/Headwear", "MI_Ashen_PyroGambeson", "/Game/Art/Gear/StarterMeshy/MI_Ashen_StarterGambeson_Meshy")
    pyro_tint = unreal.LinearColor(0.24, 0.14, 0.13, 1.0)
    for vname in unreal.MaterialEditingLibrary.get_vector_parameter_names(mi_pg):
        if any(k in str(vname).lower() for k in ("color", "tint", "albedo", "base")):
            unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(mi_pg, vname, pyro_tint)
    for sname in unreal.MaterialEditingLibrary.get_scalar_parameter_names(mi_pg):
        if "albedogain" in str(sname).lower():
            unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi_pg, sname, 0.24)
    unreal.MaterialEditingLibrary.update_material_instance(mi_pg)
    unreal.EditorAssetLibrary.save_loaded_asset(mi_pg, only_if_is_dirty=False)
    unreal.log("SYNC_MAT_OK: /Game/Art/Gear/Headwear/MI_Ashen_PyroGambeson")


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
    for name in ("SM_ClipHull_Chest", "SM_ClipHull_Pants", "SM_ClipHull_Boots", "SM_ClipHull_Gloves", "SM_ClipHull_Gauntlets", "SM_ClipHull_1PBodyMask", "SM_ClipHull_1PUpperBodyMask"):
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
        ensure_climber_variety_materials()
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
