"""
Ashen Spire — Live UE 5.8 M1 Polish Importer (EngineWire / Editor Python)
-------------------------------------------------------------------------
Re-imports:
  1. Calibrated 2K PBR textures: T_Ashen_GauntletMeshy_D/N/ARM & T_Ashen_EnemyKnightMeshy_D/N/ARM
  2. Material Instances: MI_Ashen_FP_Gauntlet & MI_Ashen_RivalArmor (M_AshenMaster)
  3. SM_Shield_KnightHeater_01 (180-deg fixed, +Y front, -Y straps)
  4. SKM_FP_KnightArms + 7 60-FPS A_FP_Knight_* anims (clean finger grip, MI_Ashen_FP_Gauntlet bound!)
  5. SKM_Enemy_Swordsman + 10 60-FPS A_Enemy_* anims + modular SKM_Rival_* + Meshy severed head/arm meshes
Preserves all sockets, skeletons, and saves every modified package cleanly.
"""

import os
import unreal

REPO = r"e:\AshenSpire"
EXPORTS = os.path.join(REPO, "ArtSource", "Exports")
TEXTURES = os.path.join(REPO, "ArtSource", "Textures")

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MAT_LIB = unreal.MaterialEditingLibrary


def import_texture(src_path, dest_folder, asset_name, kind="D"):
    if not os.path.exists(src_path):
        print(f"[SKIP] Missing texture: {src_path}")
        return None
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = dest_folder
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    ASSET_TOOLS.import_asset_tasks([task])

    tex = EAL.load_asset(f"{dest_folder}/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed to import texture {dest_folder}/{asset_name}")

    if kind == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)
    elif kind == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    EAL.save_loaded_asset(tex)
    print(f"[TEX] Imported {dest_folder}/{asset_name} ({kind})")
    return tex


def ensure_master_mi(mi_path, tex_d, tex_n, tex_arm, crevice=0.12, rough_scale=1.0, rough_bias=0.0):
    master = EAL.load_asset("/Game/Art/Materials/M_AshenMaster")
    if not master:
        raise RuntimeError("Missing /Game/Art/Materials/M_AshenMaster")
    mi = EAL.load_asset(mi_path)
    if not mi:
        pkg, name = mi_path.rsplit("/", 1)
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = ASSET_TOOLS.create_asset(name, pkg, unreal.MaterialInstanceConstant, factory)
    MAT_LIB.set_material_instance_parent(mi, master)
    if tex_d:
        MAT_LIB.set_material_instance_texture_parameter_value(mi, "AlbedoMap", tex_d)
    if tex_n:
        MAT_LIB.set_material_instance_texture_parameter_value(mi, "NormalMap", tex_n)
    if tex_arm:
        MAT_LIB.set_material_instance_texture_parameter_value(mi, "ARMMap", tex_arm)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "GroundGrimeStrength", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "Desaturation", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", rough_scale)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", rough_bias)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "MetallicMax", 1.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", 1.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", crevice)
    MAT_LIB.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    MAT_LIB.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    print(f"[MI] Saved {mi_path}")
    return mi


def _resolve_slot_material(sname, idx, slot_map):
    if sname in slot_map:
        return slot_map[sname]
    for k, v in slot_map.items():
        if isinstance(k, str) and sname.startswith(k):
            return v
    return slot_map.get(idx)


def bind_static_mesh_materials(sm, slot_map):
    if not sm:
        return
    static_mats = list(sm.get_editor_property("static_materials"))
    new_mats = []
    for idx, smat in enumerate(static_mats):
        sname = str(smat.material_slot_name)
        mat_path = _resolve_slot_material(sname, idx, slot_map)
        if mat_path:
            mi = EAL.load_asset(mat_path)
            if mi:
                smat.set_editor_property("material_interface", mi)
        new_mats.append(smat)
    sm.set_editor_property("static_materials", new_mats)
    EAL.save_loaded_asset(sm)
    bound = [(str(m.material_slot_name), m.material_interface.get_name() if m.material_interface else None) for m in sm.get_editor_property("static_materials")]
    print(f"[SM-MATS] {sm.get_name()} -> {bound}")


def bind_skeletal_mesh_materials(skm, slot_map):
    if not skm:
        return
    mats = list(skm.get_editor_property("materials"))
    new_mats = []
    for idx, smat in enumerate(mats):
        sname = str(smat.material_slot_name)
        mat_path = _resolve_slot_material(sname, idx, slot_map)
        if mat_path:
            mi = EAL.load_asset(mat_path)
            if mi:
                smat.set_editor_property("material_interface", mi)
        new_mats.append(smat)
    skm.set_editor_property("materials", new_mats)
    EAL.save_loaded_asset(skm)
    bound = [(str(m.material_slot_name), m.material_interface.get_name() if m.material_interface else None) for m in skm.get_editor_property("materials")]
    print(f"[SKM-MATS] {skm.get_name()} -> {bound}")


def import_static_fbx(fbx_path, dest_folder, asset_name):
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    opts.static_mesh_import_data.combine_meshes = True
    opts.static_mesh_import_data.auto_generate_collision = False
    opts.static_mesh_import_data.import_uniform_scale = 1.0
    opts.static_mesh_import_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_folder
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    task.options = opts
    ASSET_TOOLS.import_asset_tasks([task])
    sm = EAL.load_asset(f"{dest_folder}/{asset_name}")
    if not sm:
        raise RuntimeError(f"Failed to import static mesh {dest_folder}/{asset_name}")
    print(f"[SM] Imported {dest_folder}/{asset_name}")
    return sm


def import_skeletal_mesh_and_anims(fbx_path, mesh_folder, mesh_name, skel_path, anim_folder, anim_prefix, import_anims=True, update_skel_ref_pose=True):
    skel = EAL.load_asset(skel_path) if skel_path else None
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = (skel is None)
    if skel:
        opts.skeleton = skel
    sm_data = opts.skeletal_mesh_import_data
    for prop, val in (
        ("import_morph_targets", True),
        ("update_skeleton_reference_pose", update_skel_ref_pose),
        ("use_t0_as_ref_pose", False),
        ("import_uniform_scale", 1.0),
        ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS),
    ):
        try:
            sm_data.set_editor_property(prop, val)
        except Exception:
            pass

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = mesh_folder
    task.destination_name = mesh_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    task.options = opts
    ASSET_TOOLS.import_asset_tasks([task])
    skm = EAL.load_asset(f"{mesh_folder}/{mesh_name}")
    if not skm:
        raise RuntimeError(f"Failed to import skeletal mesh {mesh_folder}/{mesh_name}")
    skel = skm.get_editor_property("skeleton")
    print(f"[SKM] Imported {mesh_folder}/{mesh_name} (skeleton={skel.get_path_name() if skel else None})")

    if import_anims and skel and anim_folder:
        # Import animations into a temporary staging folder then replace canonical names cleanly
        stage = f"{anim_folder}/_StageReimport"
        if EAL.does_directory_exist(stage):
            EAL.delete_directory(stage)

        aopts = unreal.FbxImportUI()
        aopts.import_mesh = False
        aopts.import_as_skeletal = True
        aopts.import_materials = False
        aopts.import_textures = False
        aopts.import_animations = True
        aopts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        aopts.skeleton = skel
        an_data = aopts.anim_sequence_import_data
        for prop, val in (
            ("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME),
            ("use_default_sample_rate", False),
            ("custom_sample_rate", 60),
            ("import_uniform_scale", 1.0),
        ):
            try:
                an_data.set_editor_property(prop, val)
            except Exception:
                pass

        atask = unreal.AssetImportTask()
        atask.filename = fbx_path
        atask.destination_path = stage
        atask.replace_existing = True
        atask.replace_existing_settings = True
        atask.automated = True
        atask.save = False
        atask.options = aopts
        ASSET_TOOLS.import_asset_tasks([atask])

        staged_assets = EAL.list_assets(stage, recursive=False)
        print(f"[ANIM] Staged {len(staged_assets)} animations in {stage}")
        for sa in staged_assets:
            obj = EAL.load_asset(sa)
            if not isinstance(obj, unreal.AnimSequence):
                continue
            raw_name = obj.get_name()
            # Extract canonical clip name containing anim_prefix (e.g. A_FP_Knight_Idle or A_Enemy_IdleGuard)
            if anim_prefix in raw_name:
                canon_name = raw_name[raw_name.index(anim_prefix):]
            else:
                canon_name = raw_name
            target_path = f"{anim_folder}/{canon_name}"
            if EAL.does_asset_exist(target_path):
                # Reimport or replace in place via delete + rename
                EAL.delete_asset(target_path)
            ok = EAL.rename_asset(sa.split(".")[0], target_path)
            if ok:
                EAL.save_asset(target_path)
                print(f"  [ANIM] Updated {target_path}")
            else:
                print(f"  [ANIM-WARN] Could not rename {sa} -> {target_path}")
        if EAL.does_directory_exist(stage):
            EAL.delete_directory(stage)

    return skm


def run_import(include_enemy=True):
    print("=== Ashen Spire M1 Polish Live Import ===")

    # 1. Calibrated PBR Textures & Material Instances
    g_d = import_texture(os.path.join(TEXTURES, "T_Ashen_GauntletMeshy_D.png"), "/Game/Art/Textures", "T_Ashen_GauntletMeshy_D", "D")
    g_n = import_texture(os.path.join(TEXTURES, "T_Ashen_GauntletMeshy_N.png"), "/Game/Art/Textures", "T_Ashen_GauntletMeshy_N", "N")
    g_a = import_texture(os.path.join(TEXTURES, "T_Ashen_GauntletMeshy_ARM.png"), "/Game/Art/Textures", "T_Ashen_GauntletMeshy_ARM", "ARM")
    ensure_master_mi("/Game/Art/Materials/MI_Ashen_FP_Gauntlet", g_d, g_n, g_a, crevice=0.14, rough_scale=1.0, rough_bias=-0.04)

    e_d = import_texture(os.path.join(TEXTURES, "T_Ashen_EnemyKnightMeshy_D.png"), "/Game/Art/Textures", "T_Ashen_EnemyKnightMeshy_D", "D")
    e_n = import_texture(os.path.join(TEXTURES, "T_Ashen_EnemyKnightMeshy_N.png"), "/Game/Art/Textures", "T_Ashen_EnemyKnightMeshy_N", "N")
    e_a = import_texture(os.path.join(TEXTURES, "T_Ashen_EnemyKnightMeshy_ARM.png"), "/Game/Art/Textures", "T_Ashen_EnemyKnightMeshy_ARM", "ARM")
    ensure_master_mi("/Game/Art/Materials/MI_Ashen_RivalArmor", e_d, e_n, e_a, crevice=0.14, rough_scale=1.0, rough_bias=-0.02)

    # 2. Shield (180-deg fixed!)
    sm_shield = import_static_fbx(
        os.path.join(EXPORTS, "SM_Shield_KnightHeater_01.fbx"),
        "/Game/Art/Meshes/Weapons",
        "SM_Shield_KnightHeater_01",
    )
    bind_static_mesh_materials(sm_shield, {
        "MI_Ashen_ShieldFace": "/Game/Art/Materials/MI_Ashen_ShieldFace",
        "MI_Ashen_AgedOak": "/Game/Art/Materials/MI_Ashen_AgedOak",
        "MI_Ashen_WroughtIron": "/Game/Art/Materials/MI_Ashen_WroughtIron",
        "MI_Ashen_WornLeather": "/Game/Art/Materials/MI_Ashen_WornLeather",
        0: "/Game/Art/Materials/MI_Ashen_ShieldFace",
        1: "/Game/Art/Materials/MI_Ashen_AgedOak",
        2: "/Game/Art/Materials/MI_Ashen_WroughtIron",
        3: "/Game/Art/Materials/MI_Ashen_WornLeather",
    })

    # 3. FP Knight Arms + 7 60-FPS Animations (FIXES WorldGridMaterial & Clean Finger Grip!)
    skm_fp = import_skeletal_mesh_and_anims(
        os.path.join(EXPORTS, "SKM_FP_KnightArms.fbx"),
        "/Game/Art/Characters/FP_Knight",
        "SKM_FP_KnightArms",
        "/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms_Skeleton",
        "/Game/Art/Animations/FP_Knight",
        "A_FP_Knight_",
        import_anims=True,
        update_skel_ref_pose=True,
    )
    bind_skeletal_mesh_materials(skm_fp, {
        "MI_Ashen_FP_Gauntlet": "/Game/Art/Materials/MI_Ashen_FP_Gauntlet",
        "MI_Ashen_WroughtIron": "/Game/Art/Materials/MI_Ashen_WroughtIron",
        "MI_Ashen_WornLeather": "/Game/Art/Materials/MI_Ashen_WornLeather",
        "MI_Ashen_AgedBronze": "/Game/Art/Materials/MI_Ashen_AgedBronze",
        0: "/Game/Art/Materials/MI_Ashen_FP_Gauntlet",
        1: "/Game/Art/Materials/MI_Ashen_WroughtIron",
        2: "/Game/Art/Materials/MI_Ashen_WornLeather",
        3: "/Game/Art/Materials/MI_Ashen_AgedBronze",
    })

    # 4. Enemy Swordsman + Modular Meshy Armor + Severed Meshes
    if include_enemy and os.path.exists(os.path.join(EXPORTS, "SKM_Rival_Helm.fbx")):
        enemy_slot_map = {
            "MI_Ashen_RivalArmor": "/Game/Art/Materials/MI_Ashen_RivalArmor",
            "MI_Ashen_WornLeather": "/Game/Art/Materials/MI_Ashen_WornLeather",
            "MI_Ashen_WroughtIron": "/Game/Art/Materials/MI_Ashen_WroughtIron",
            0: "/Game/Art/Materials/MI_Ashen_RivalArmor",
            1: "/Game/Art/Materials/MI_Ashen_WornLeather",
            2: "/Game/Art/Materials/MI_Ashen_WroughtIron",
        }
        skm_enemy = import_skeletal_mesh_and_anims(
            os.path.join(EXPORTS, "SKM_Enemy_Swordsman.fbx"),
            "/Game/Art/Characters/Enemy_Swordsman",
            "SKM_Enemy_Swordsman",
            "/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman_Skeleton",
            "/Game/Art/Animations/Enemy_Swordsman",
            "A_Enemy_",
            import_anims=True,
            update_skel_ref_pose=True,
        )
        bind_skeletal_mesh_materials(skm_enemy, enemy_slot_map)

        for mod_name in ("SKM_Rival_BaseBody", "SKM_Rival_Helm", "SKM_Rival_Cuirass", "SKM_Rival_Arms", "SKM_Rival_Greaves"):
            fbx_p = os.path.join(EXPORTS, f"{mod_name}.fbx")
            if os.path.exists(fbx_p):
                mod_skm = import_skeletal_mesh_and_anims(
                    fbx_p,
                    "/Game/Art/Characters/Enemy_Swordsman",
                    mod_name,
                    "/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman_Skeleton",
                    None,
                    "",
                    import_anims=False,
                    update_skel_ref_pose=False,
                )
                bind_skeletal_mesh_materials(mod_skm, enemy_slot_map)

        for sev_name in ("SM_Enemy_SeveredHelm_01", "SM_Enemy_SeveredArmR_01"):
            fbx_p = os.path.join(EXPORTS, f"{sev_name}.fbx")
            if os.path.exists(fbx_p):
                sm_sev = import_static_fbx(fbx_p, "/Game/Art/Meshes/Dismemberment", sev_name)
                bind_static_mesh_materials(sm_sev, enemy_slot_map)
    else:
        print("[INFO] Enemy modular FBXs not ready yet; skipped enemy import.")

    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)
    print("=== M1 Polish Live Import COMPLETE ===")


if __name__ == "__main__":
    run_import(include_enemy=True)
