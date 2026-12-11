"""Import Floor 1 Highland Troll 54-bone SkeletalMesh, 2K Golden PBR textures, 13/13 gore-bone PhysicsAsset,
A_HighlandTroll_HandPose_Combat, upgraded 2K PBR Troll Maul (SM_Weapon_TrollMaul_01 + UCX collision),
apply canonical weapon_r_socket contract, build NS_Ashen_GroundSlam_Shockwave, and delete legacy 21-bone
A_HighlandTroll_* sequences (AGENTS.md Rule 8).

Run headless via UnrealEditor-Cmd:
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_import_troll_assets.py -Unattended -NoSplash -NullRHI
"""
from __future__ import annotations

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path
from ue5_apply_socket_contract import apply_highland_troll_contract

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mat_lib = unreal.MaterialEditingLibrary

TROLL_DEST = "/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll"
TROLL_ANIM_DEST = "/Game/Art/Animations/HighlandTroll"
LEGACY_ANIM_DIR = "/Game/" + "Art/Animations/Monsters/SKM_Monster_HighlandTroll"
WEAPONS_DEST = "/Game/Art/Meshes/Weapons"
MAUL_MAT_DEST = f"{WEAPONS_DEST}/TrollMaul"

SKM_FBX = str(repo_path("ArtSource", "Exports", "HighlandTroll", "SKM_Monster_HighlandTroll.fbx"))
HANDPOSE_FBX = str(repo_path("ArtSource", "Exports", "HighlandTroll", "A_HighlandTroll_HandPose_Combat.fbx"))
TEX_DIR = str(repo_path("ArtSource", "Textures", "Golden", "HighlandTroll_Golden"))
MAUL_FBX = str(repo_path("ArtSource", "Exports", "Weapons", "SM_Weapon_TrollMaul_01.fbx"))
MAUL_TEX_DIR = str(repo_path("ArtSource", "Exports", "Weapons", "TrollMaulTextures"))


def _import_texture(src_path: str, dest_dir: str, asset_name: str, mode: str):
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing texture source: {src_path}")
    eal.make_directory(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    at.import_asset_tasks([task])

    tex = eal.load_asset(f"{dest_dir}/{asset_name}")
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError(f"Failed importing Texture2D: {dest_dir}/{asset_name}")
    if mode == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif mode == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)  # Already baked DirectX -Y
    elif mode == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    eal.save_loaded_asset(tex, only_if_is_dirty=False)
    return tex


def _create_or_update_mi(dest_dir: str, name: str, parent_path: str, tex_params: dict, scalar_params: dict, vec_params: dict):
    pkg = f"{dest_dir}/{name}"
    mi = eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        eal.make_directory(dest_dir)
        mi = at.create_asset(name, dest_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    parent = eal.load_asset(parent_path)
    if not parent:
        raise RuntimeError(f"Missing parent material: {parent_path}")
    if isinstance(parent, unreal.Material) and not bool(parent.get_editor_property("used_with_skeletal_mesh")):
        parent.set_editor_property("used_with_skeletal_mesh", True)
        mat_lib.recompile_material(parent)
        eal.save_loaded_asset(parent, only_if_is_dirty=False)
    mat_lib.set_material_instance_parent(mi, parent)
    for k, v in tex_params.items():
        mat_lib.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in scalar_params.items():
        mat_lib.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in vec_params.items():
        mat_lib.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mat_lib.update_material_instance(mi)
    eal.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi


def _delete_legacy_troll_anims():
    if eal.does_directory_exist(LEGACY_ANIM_DIR):
        assets = eal.list_assets(LEGACY_ANIM_DIR, recursive=True, include_folder=False)
        for a in assets:
            eal.delete_asset(a)
        eal.delete_directory(LEGACY_ANIM_DIR)
        unreal.log(f"[TROLL_CLEANUP] Deleted {len(assets)} legacy 21-bone anims in {LEGACY_ANIM_DIR}")


def _import_troll_skm():
    if not os.path.exists(SKM_FBX):
        raise RuntimeError(f"Missing rigged Highland Troll FBX: {SKM_FBX}")
    eal.make_directory(TROLL_DEST)

    # Remove stale 21-bone skeleton & physics asset so UE creates the fresh 54-bone skeleton cleanly!
    for stale in (
        f"{TROLL_DEST}/SKM_Monster_HighlandTroll_PhysicsAsset",
        f"{TROLL_DEST}/SKM_Monster_HighlandTroll_Skeleton",
        f"{TROLL_DEST}/SKM_Monster_HighlandTroll",
    ):
        if eal.does_asset_exist(stale):
            eal.delete_asset(stale)

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = False
    opts.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("use_t0_as_ref_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.skeletal_mesh_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = SKM_FBX
    task.destination_path = TROLL_DEST
    task.destination_name = "SKM_Monster_HighlandTroll"
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    skm = eal.load_asset(f"{TROLL_DEST}/SKM_Monster_HighlandTroll")
    if not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError("Failed importing SKM_Monster_HighlandTroll")

    bounds = skm.get_bounds()
    height_cm = float(bounds.box_extent.z) * 2.0
    unreal.log(f"[TROLL_IMPORT] SKM height_cm={height_cm:.1f} skeleton={skm.skeleton.get_path_name() if skm.skeleton else 'None'}")
    if not (215.0 <= height_cm <= 250.0):
        raise RuntimeError(f"TROLL_HEIGHT_GATE_FAIL: expected ~232 cm, got {height_cm:.1f} cm")
    return skm


def _import_troll_handpose(skel):
    if not os.path.exists(HANDPOSE_FBX):
        raise RuntimeError(f"Missing Troll hand pose FBX: {HANDPOSE_FBX}")
    eal.make_directory(TROLL_ANIM_DEST)

    for stray in (
        f"{TROLL_ANIM_DEST}/A_HighlandTroll_HandPose_Combat",
        f"{TROLL_ANIM_DEST}/T_Ashen_HighlandTroll_Golden_N_GL_preview",
        f"{TROLL_ANIM_DEST}/MI_Ashen_HighlandTroll",
    ):
        if eal.does_asset_exist(stray):
            eal.delete_asset(stray)

    opts = unreal.FbxImportUI()
    opts.import_mesh = False
    opts.import_as_skeletal = True
    opts.import_animations = True
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    opts.skeleton = skel
    opts.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    opts.anim_sequence_import_data.set_editor_property("convert_scene", True)
    opts.anim_sequence_import_data.set_editor_property("use_default_sample_rate", False)
    opts.anim_sequence_import_data.set_editor_property("custom_sample_rate", 60)

    task = unreal.AssetImportTask()
    task.filename = HANDPOSE_FBX
    task.destination_path = TROLL_ANIM_DEST
    task.destination_name = "A_HighlandTroll_HandPose_Combat"
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    seq = eal.load_asset(f"{TROLL_ANIM_DEST}/A_HighlandTroll_HandPose_Combat")
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Failed importing A_HighlandTroll_HandPose_Combat (got {type(seq)})")
    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


def _import_troll_maul():
    if not os.path.exists(MAUL_FBX):
        raise RuntimeError(f"Missing Troll Maul FBX: {MAUL_FBX}")
    eal.make_directory(WEAPONS_DEST)
    eal.make_directory(MAUL_MAT_DEST)

    t_d = _import_texture(os.path.join(MAUL_TEX_DIR, "T_TrollMaul_D.png"), MAUL_MAT_DEST, "T_TrollMaul_D", "D")
    t_n = _import_texture(os.path.join(MAUL_TEX_DIR, "T_TrollMaul_N.png"), MAUL_MAT_DEST, "T_TrollMaul_N", "N")
    t_arm = _import_texture(os.path.join(MAUL_TEX_DIR, "T_TrollMaul_ARM.png"), MAUL_MAT_DEST, "T_TrollMaul_ARM", "ARM")

    mi_maul = _create_or_update_mi(
        MAUL_MAT_DEST,
        "MI_Ashen_TrollMaul",
        "/Game/Art/Materials/M_AshenCharacter",
        {"AlbedoMap": t_d, "NormalMap": t_n, "ARMMap": t_arm},
        {"RoughnessScale": 1.0, "NormalIntensity": 1.0},
        {"AlbedoTint": (1.0, 1.0, 1.0, 1.0)},
    )

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
    opts.static_mesh_import_data.set_editor_property("auto_generate_collision", True)
    opts.static_mesh_import_data.set_editor_property("one_convex_hull_per_ucx", True)
    opts.static_mesh_import_data.set_editor_property("build_nanite", False)
    opts.static_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.static_mesh_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = MAUL_FBX
    task.destination_path = WEAPONS_DEST
    task.destination_name = "SM_Weapon_TrollMaul_01"
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    sm = eal.load_asset(f"{WEAPONS_DEST}/SM_Weapon_TrollMaul_01")
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError("Failed importing SM_Weapon_TrollMaul_01")
    for idx in range(max(1, len(sm.get_editor_property("static_materials")))):
        sm.set_material(idx, mi_maul)

    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if sm_sub.get_simple_collision_count(sm) == 0:
        sm_sub.add_simple_collisions(sm, unreal.ScriptCollisionShapeType.BOX)
    if sm_sub.get_simple_collision_count(sm) == 0:
        raise RuntimeError("TROLL_MAUL_COLLISION_FAIL: 0 simple collision hulls on SM_Weapon_TrollMaul_01")

    bounds = sm.get_bounds()
    len_cm = float(bounds.box_extent.z) * 2.0
    if not (175.0 <= len_cm <= 235.0):
        raise RuntimeError(f"TROLL_MAUL_SCALE_GATE_FAIL: expected ~205 cm, got {len_cm:.1f} cm")
    eal.save_loaded_asset(sm, only_if_is_dirty=False)
    unreal.log(f"[TROLL_MAUL_IMPORT] OK len_cm={len_cm:.1f} hulls={sm_sub.get_simple_collision_count(sm)}")
    return sm


def main():
    _delete_legacy_troll_anims()

    # 1. Import 54-bone Troll SKM + Golden 2K PBR maps
    skm = _import_troll_skm()
    t_d = _import_texture(os.path.join(TEX_DIR, "T_Ashen_HighlandTroll_Golden_D.png"), TROLL_DEST, "T_Ashen_HighlandTroll_Golden_D", "D")
    t_n = _import_texture(os.path.join(TEX_DIR, "T_Ashen_HighlandTroll_Golden_N.png"), TROLL_DEST, "T_Ashen_HighlandTroll_Golden_N", "N")
    t_arm = _import_texture(os.path.join(TEX_DIR, "T_Ashen_HighlandTroll_Golden_ARM.png"), TROLL_DEST, "T_Ashen_HighlandTroll_Golden_ARM", "ARM")

    # Bind Golden 2K PBR onto canonical MI_Ashen_HighlandTroll (Hayden-validated Color Wall material!)
    mi_troll = _create_or_update_mi(
        "/Game/Art/Materials",
        "MI_Ashen_HighlandTroll",
        "/Game/Art/Materials/M_AshenCharacter",
        {"AlbedoMap": t_d, "NormalMap": t_n, "ARMMap": t_arm},
        {"RoughnessScale": 1.0, "NormalIntensity": 1.0},
        {"AlbedoTint": (1.0, 1.0, 1.0, 1.0)},
    )
    mats = list(skm.get_editor_property("materials"))
    for m in mats:
        m.set_editor_property("material_interface", mi_troll)
    skm.set_editor_property("materials", mats)
    eal.save_loaded_asset(skm, only_if_is_dirty=False)

    # 2. Build 13/13 gore-bone PhysicsAsset & lock Skeleton translation retargeting
    if not unreal.AshenEnemyAnimBuilder.build_goblin_physics_asset_and_verify_gore_bones(skm):
        raise RuntimeError("TROLL_PHYS_ASSET_FAIL: 13/13 gore-bone gate failed")

    # 3. Import 1-frame A_HighlandTroll_HandPose_Combat
    _import_troll_handpose(skm.skeleton)

    # 4. Apply canonical weapon_r_socket contract (sole writer: socket_contract.json)
    apply_highland_troll_contract(skm)

    # 5. Import upgraded 2K PBR Troll Maul with UCX collision
    _import_troll_maul()

    # 6. Rebuild Niagara VFX so NS_Ashen_GroundSlam_Shockwave exists on disk
    if not unreal.AshenPillar2AssetBuilder.build_all_niagara_vfx():
        raise RuntimeError("BUILD_ALL_NIAGARA_VFX_FAIL")
    if not eal.does_asset_exist("/Game/Art/VFX/NS_Ashen_GroundSlam_Shockwave"):
        raise RuntimeError("MISSING_GROUND_SLAM_VFX: /Game/Art/VFX/NS_Ashen_GroundSlam_Shockwave")

    unreal.log("TROLL_ASSETS_IMPORT_ALL_OK")


if __name__ == "__main__":
    main()
