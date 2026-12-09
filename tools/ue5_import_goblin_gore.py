"""Import Floor 1 Goblin plane-cut gore meshes (9 stumps, 5 rigid gibs, 4 articulated skinned gibs),
create wet visceral flesh & bone materials, ensure physical drop collision on enemy weapons,
compute exact UE 5.9 ref-pose bone-local transforms, and build /Game/Data/AI/DA_Gore_Goblin_Floor1.

Run headless via UnrealEditor-Cmd:
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_import_goblin_gore.py -Unattended -NoSplash -NullRHI
"""
from __future__ import annotations

import json
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mat_lib = unreal.MaterialEditingLibrary

GORE_CONFIG_PATH = repo_path("Config", "Gore", "Goblin.json")
GORE_MANIFEST_PATH = repo_path("ArtSource", "Exports", "Goblin", "Gore", "goblin_gore_manifest.json")

GOBLIN_DIR = "/Game/Art/Characters/Monsters/Goblin_Floor1"
GORE_DEST = f"{GOBLIN_DIR}/Gore"
MAT_DEST = "/Game/Art/Materials"
DATA_DEST = "/Game/Data/AI"

GOBLIN_SKM_PATH = f"{GOBLIN_DIR}/SKM_Monster_Goblin_Floor1"
GOBLIN_MI_PATH = f"{GOBLIN_DIR}/MI_Ashen_Goblin_Floor1"
GORE_PROFILE_NAME = "DA_Gore_Goblin_Floor1"
GORE_PROFILE_PATH = f"{DATA_DEST}/{GORE_PROFILE_NAME}"


def _create_gore_material(name: str, base_rgb: tuple[float, float, float], roughness: float, specular: float):
    pkg = f"{MAT_DEST}/{name}"
    mat = eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None
    if not isinstance(mat, unreal.Material):
        eal.make_directory(MAT_DEST)
        mat = at.create_asset(name, MAT_DEST, unreal.Material, unreal.MaterialFactoryNew())
    if not isinstance(mat, unreal.Material):
        raise RuntimeError(f"Failed creating material {pkg}")

    mat_lib.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_skeletal_mesh", True)

    col_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -360, -120)
    col_node.set_editor_property("constant", unreal.LinearColor(base_rgb[0], base_rgb[1], base_rgb[2], 1.0))
    mat_lib.connect_material_property(col_node, "", unreal.MaterialProperty.MP_BASE_COLOR)

    met_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 40)
    met_node.set_editor_property("r", 0.0)
    mat_lib.connect_material_property(met_node, "", unreal.MaterialProperty.MP_METALLIC)

    spec_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 120)
    spec_node.set_editor_property("r", float(specular))
    mat_lib.connect_material_property(spec_node, "", unreal.MaterialProperty.MP_SPECULAR)

    rough_node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, 200)
    rough_node.set_editor_property("r", float(roughness))
    mat_lib.connect_material_property(rough_node, "", unreal.MaterialProperty.MP_ROUGHNESS)

    mat_lib.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[GORE_MAT] Built {pkg} rgb={base_rgb} rough={roughness}")
    return mat


def _resolve_gore_material(slot_name: str, mi_skin, m_flesh, m_bone):
    s = slot_name.lower()
    if "flesh" in s:
        return m_flesh
    if "bone" in s:
        return m_bone
    return mi_skin


def _import_static_mesh(fbx_rel: str, asset_name: str, with_collision: bool, mi_skin, m_flesh, m_bone):
    src_path = str(repo_path(*fbx_rel.split("/")))
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing gore StaticMesh FBX: {src_path}")
    eal.make_directory(GORE_DEST)

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    opts.static_mesh_import_data.set_editor_property("combine_meshes", True)
    opts.static_mesh_import_data.set_editor_property("auto_generate_collision", bool(with_collision))
    opts.static_mesh_import_data.set_editor_property("one_convex_hull_per_ucx", True)
    opts.static_mesh_import_data.set_editor_property("build_nanite", False)
    opts.static_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.static_mesh_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = GORE_DEST
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    sm = eal.load_asset(f"{GORE_DEST}/{asset_name}")
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError(f"Failed importing StaticMesh {GORE_DEST}/{asset_name}")

    mats = sm.get_editor_property("static_materials")
    for idx, slot in enumerate(mats):
        sm.set_material(idx, _resolve_gore_material(str(slot.material_slot_name), mi_skin, m_flesh, m_bone))

    if with_collision:
        sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        if sm_sub.get_simple_collision_count(sm) == 0:
            shape = unreal.ScriptCollisionShapeType.SPHERE if "Head" in asset_name else unreal.ScriptCollisionShapeType.BOX
            sm_sub.add_simple_collisions(sm, shape)
        if sm_sub.get_simple_collision_count(sm) == 0:
            raise RuntimeError(f"GORE_COLLISION_FAIL: {asset_name} has 0 simple collision bodies")

    eal.save_loaded_asset(sm, only_if_is_dirty=False)
    unreal.log(f"[GORE_SM] {asset_name} mats={len(mats)} col={with_collision}")
    return sm


def _import_skinned_gib(fbx_rel: str, asset_name: str, hide_bone: str, goblin_skeleton, mi_skin, m_flesh, m_bone):
    src_path = str(repo_path(*fbx_rel.split("/")))
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing gore SkeletalMesh FBX: {src_path}")
    eal.make_directory(GORE_DEST)

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = goblin_skeleton
    opts.create_physics_asset = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", False)
    opts.skeletal_mesh_import_data.set_editor_property("use_t0_as_ref_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.skeletal_mesh_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = GORE_DEST
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    skm = eal.load_asset(f"{GORE_DEST}/{asset_name}")
    if not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError(f"Failed importing SkeletalMesh {GORE_DEST}/{asset_name}")

    skm_mats = list(skm.get_editor_property("materials"))
    new_mats = []
    for slot in skm_mats:
        m = unreal.SkeletalMaterial()
        m.material_slot_name = slot.material_slot_name
        m.material_interface = _resolve_gore_material(str(slot.material_slot_name), mi_skin, m_flesh, m_bone)
        new_mats.append(m)
    skm.set_editor_property("materials", new_mats)
    eal.save_loaded_asset(skm, only_if_is_dirty=False)

    # Build a dedicated limb-only PhysicsAsset (ONLY hide_bone & descendants — zero phantom torso/head collision!)
    if not unreal.AshenEnemyAnimBuilder.build_goblin_gib_physics_asset(skm, unreal.Name(hide_bone)):
        raise RuntimeError(f"BuildGoblinGibPhysicsAsset FAILED for {asset_name} (root={hide_bone})")
    unreal.log(f"[GORE_SKM] {asset_name} mats={len(new_mats)} limb_phys_root={hide_bone}")
    return skm


def _ensure_dropped_weapon_collision():
    """Ensure all droppable enemy weapons have simple collision hulls so AAshenDroppedWeaponPickup simulates & traces cleanly."""
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    weapon_paths = [
        "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinCleaver_01",
        "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShiv_01",
        "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01",
        "/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01",
        "/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01",
        "/Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01",
        "/Game/Art/Meshes/Weapons/SM_Weapon_VaultHalberd_01",
    ]
    for path in weapon_paths:
        if not eal.does_asset_exist(path):
            continue
        sm = eal.load_asset(path)
        if not isinstance(sm, unreal.StaticMesh):
            continue
        if sm_sub.get_simple_collision_count(sm) == 0:
            sm_sub.add_simple_collisions(sm, unreal.ScriptCollisionShapeType.BOX)
            eal.save_loaded_asset(sm, only_if_is_dirty=False)
            unreal.log(f"[WEAPON_COL] Added BOX simple collision to {path}")


def _norm3(v: tuple[float, float, float]) -> tuple[float, float, float]:
    l = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / l, v[1] / l, v[2] / l) if l > 1e-6 else (0.0, 0.0, 1.0)


def _cross3(a: tuple[float, float, float], b: tuple[float, float, float]) -> tuple[float, float, float]:
    return (
        a[1] * b[2] - a[2] * b[1],
        a[2] * b[0] - a[0] * b[2],
        a[0] * b[1] - a[1] * b[0],
    )


def _build_ue_cut_basis(cut_normal_ue: list[float]) -> tuple[unreal.Vector, unreal.Vector, unreal.Vector]:
    """Reproduce build_goblin_gore_parts.py's Blender cut basis mapped into UE5 component space (x, -y, z).
    In Blender right-handed space: t1 = up x n, t2 = n x t1.
    Under FBX scene conversion (x, y, z)_Bl -> (x, -y, z)_UE:
      u_x = M(t1), u_y = -M(t2), u_z = M(n)  (proper orthonormal rotation, det = +1)."""
    # Convert cut_normal_ue back to Blender coords (x, -y, z)
    n_bl = _norm3((float(cut_normal_ue[0]), -float(cut_normal_ue[1]), float(cut_normal_ue[2])))
    up_bl = (0.0, 0.0, 1.0) if abs(n_bl[2]) < 0.92 else (1.0, 0.0, 0.0)
    t1_bl = _norm3(_cross3(up_bl, n_bl))
    t2_bl = _norm3(_cross3(n_bl, t1_bl))

    ux = unreal.Vector(t1_bl[0], -t1_bl[1], t1_bl[2])
    uy = unreal.Vector(-t2_bl[0], t2_bl[1], -t2_bl[2])
    uz = unreal.Vector(n_bl[0], -n_bl[1], n_bl[2])
    return ux, uy, uz


def _make_transform_from_axes(loc_ue: list[float], ux: unreal.Vector, uy: unreal.Vector, uz: unreal.Vector) -> unreal.Transform:
    rot = unreal.MathLibrary.make_rotation_from_axes(ux, uy, uz)
    return unreal.Transform(
        location=unreal.Vector(float(loc_ue[0]), float(loc_ue[1]), float(loc_ue[2])),
        rotation=rot,
        scale=unreal.Vector(1.0, 1.0, 1.0),
    )


def _sample_ref_pose_bone_transforms(skm, bone_names: set[str]) -> dict[str, unreal.Transform]:
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    out: dict[str, unreal.Transform] = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        comp.set_forced_lod(1)
        comp.set_animation(None)
        for bn in sorted(bone_names):
            idx = comp.get_bone_index(unreal.Name(bn))
            if idx == -1:
                raise RuntimeError(f"GORE_BONE_MISSING: bone '{bn}' not found on {skm.get_name()}")
            out[bn] = comp.get_socket_transform(unreal.Name(bn), unreal.RelativeTransformSpace.RTS_COMPONENT)
    finally:
        actor_sub.destroy_actor(actor)
    return out


def _map_effect_enum(effect_str: str):
    mapping = {
        "InstantKill": unreal.AshenGoreEffect.INSTANT_KILL,
        "DropWeaponAndDisarm": unreal.AshenGoreEffect.DROP_WEAPON_AND_DISARM,
        "BleedStagger": unreal.AshenGoreEffect.BLEED_STAGGER,
        "DownedBleedOut": unreal.AshenGoreEffect.DOWNED_BLEED_OUT,
    }
    if effect_str not in mapping:
        raise RuntimeError(f"Unknown gameplay_effect '{effect_str}' in Config/Gore/Goblin.json")
    return mapping[effect_str]


def main():
    if not GORE_CONFIG_PATH.exists():
        raise RuntimeError(f"Missing gore config: {GORE_CONFIG_PATH}")
    if not GORE_MANIFEST_PATH.exists():
        raise RuntimeError(f"Missing gore manifest (run build_goblin_gore_parts.py first): {GORE_MANIFEST_PATH}")

    cfg = json.loads(GORE_CONFIG_PATH.read_text(encoding="utf-8"))
    manifest = json.loads(GORE_MANIFEST_PATH.read_text(encoding="utf-8"))

    goblin_skm = eal.load_asset(GOBLIN_SKM_PATH)
    mi_skin = eal.load_asset(GOBLIN_MI_PATH)
    if not isinstance(goblin_skm, unreal.SkeletalMesh) or not mi_skin:
        raise RuntimeError(f"Missing Goblin SKM or material: skm={goblin_skm} mi={mi_skin}")

    goblin_skel = goblin_skm.get_editor_property("skeleton")
    goblin_phys = goblin_skm.get_editor_property("physics_asset")
    if not goblin_skel or not goblin_phys:
        raise RuntimeError(f"Goblin SKM missing skeleton ({goblin_skel}) or physics_asset ({goblin_phys})")

    # 1. Create dark wet arterial gore flesh & damp bone materials (both bUsedWithSkeletalMesh=True)
    m_flesh = _create_gore_material("M_Ashen_GoreFlesh", (0.085, 0.004, 0.004), roughness=0.11, specular=0.78)
    m_bone = _create_gore_material("M_Ashen_GoreBone", (0.58, 0.51, 0.40), roughness=0.42, specular=0.40)

    # 2. Ensure droppable weapons have simple collision hulls
    _ensure_dropped_weapon_collision()

    # 3. Sample exact UE 5.9 ref-pose bone transforms on SKM_Monster_Goblin_Floor1
    needed_bones: set[str] = set()
    for z in cfg["zones"]:
        needed_bones.add(z["hide_bone"])
        needed_bones.add(z["parent_bone"])
    bone_comp_xforms = _sample_ref_pose_bone_transforms(goblin_skm, needed_bones)

    # 4. Import all 9 stumps & 9 gibs and populate DA_Gore_Goblin_Floor1
    eal.make_directory(DATA_DEST)
    profile = eal.load_asset(GORE_PROFILE_PATH) if eal.does_asset_exist(GORE_PROFILE_PATH) else None
    if not isinstance(profile, unreal.AshenGoreProfile):
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.AshenGoreProfile)
        profile = at.create_asset(GORE_PROFILE_NAME, DATA_DEST, unreal.AshenGoreProfile, factory)
    if not isinstance(profile, unreal.AshenGoreProfile):
        raise RuntimeError(f"Failed creating {GORE_PROFILE_PATH}")

    rules = cfg.get("trigger_rules", {})
    profile.set_editor_property("min_strength_for_live_sever", float(rules.get("min_strength_for_live_sever", 12.0)))
    profile.set_editor_property("heavy_live_sever_chance", float(rules.get("heavy_live_sever_chance", 0.45)))
    profile.set_editor_property("guard_broken_or_riposte_sever_chance", float(rules.get("guard_broken_or_riposte_sever_chance", 0.75)))
    profile.set_editor_property("heavy_lethal_sever_chance", float(rules.get("heavy_lethal_sever_chance", 0.50)))
    profile.set_editor_property("light_lethal_sever_chance", float(rules.get("light_lethal_sever_chance", 0.25)))
    profile.set_editor_property("max_world_gibs", int(cfg.get("max_world_gibs", 20)))
    profile.set_editor_property("gib_lifetime_sec", float(cfg.get("gib_lifetime_sec", 35.0)))

    ue_zones = []
    for z in cfg["zones"]:
        zid = z["zone_id"]
        mz = manifest["zones"][zid]
        hide_bone = z["hide_bone"]
        parent_bone = z["parent_bone"]

        stump_sm = _import_static_mesh(
            mz["stump_fbx"], f"SM_Goblin_Stump_{zid}", with_collision=False,
            mi_skin=mi_skin, m_flesh=m_flesh, m_bone=m_bone,
        )

        ux, uy, uz = _build_ue_cut_basis(mz["cut_normal_ue"])
        t_cut_comp = _make_transform_from_axes(mz["cut_center_ue_cm"], ux, uy, uz)
        t_parent_comp = bone_comp_xforms[parent_bone]
        t_hide_comp = bone_comp_xforms[hide_bone]

        # HideBoneByName collapses vertices toward HideBone's joint pivot (t_hide_comp.translation), NOT mid-bone cut_center!
        # Seat the stump cap flush at the HideBone joint pivot tucked 0.8 cm into parent_bone so it never floats proud.
        tuck_cm = 0.8
        stump_loc_ue = [
            float(t_hide_comp.translation.x) - float(uz.x) * tuck_cm,
            float(t_hide_comp.translation.y) - float(uz.y) * tuck_cm,
            float(t_hide_comp.translation.z) - float(uz.z) * tuck_cm,
        ]
        t_stump_comp = _make_transform_from_axes(stump_loc_ue, ux, uy, uz)

        stump_local = unreal.MathLibrary.make_relative_transform(t_stump_comp, t_parent_comp)
        stump_local.scale3d = unreal.Vector(0.74, 0.74, 0.88)
        rigid_gib_local = unreal.MathLibrary.make_relative_transform(t_cut_comp, t_hide_comp)

        zone_struct = unreal.AshenGoreZoneConfig()
        zone_struct.set_editor_property("zone_id", unreal.Name(zid))
        zone_struct.set_editor_property("hide_bone", unreal.Name(hide_bone))
        zone_struct.set_editor_property("parent_bone", unreal.Name(parent_bone))
        zone_struct.set_editor_property("hit_bones", [unreal.Name(b) for b in z["hit_bones"]])
        zone_struct.set_editor_property("stump_mesh", stump_sm)
        zone_struct.set_editor_property("stump_local_transform", stump_local)
        zone_struct.set_editor_property("gameplay_effect", _map_effect_enum(z["gameplay_effect"]))
        zone_struct.set_editor_property("bleed_dps", float(z["bleed_dps"]))
        zone_struct.set_editor_property("sever_impulse", float(z["sever_impulse"]))

        if z["gib_type"] == "SkeletalMesh":
            skm_gib = _import_skinned_gib(
                mz["gib_fbx"], f"SKM_Goblin_Gib_{zid}", hide_bone, goblin_skel,
                mi_skin=mi_skin, m_flesh=m_flesh, m_bone=m_bone,
            )
            zone_struct.set_editor_property("skinned_gib_mesh", skm_gib)
            zone_struct.set_editor_property("rigid_gib_mesh", None)
        else:
            sm_gib = _import_static_mesh(
                mz["gib_fbx"], f"SM_Goblin_Gib_{zid}", with_collision=True,
                mi_skin=mi_skin, m_flesh=m_flesh, m_bone=m_bone,
            )
            zone_struct.set_editor_property("rigid_gib_mesh", sm_gib)
            zone_struct.set_editor_property("rigid_gib_local_transform", rigid_gib_local)
            zone_struct.set_editor_property("skinned_gib_mesh", None)

        ue_zones.append(zone_struct)
        unreal.log(
            f"[GORE_ZONE] {zid}: hide={hide_bone} parent={parent_bone} "
            f"stump_loc=({stump_local.translation.x:.2f},{stump_local.translation.y:.2f},{stump_local.translation.z:.2f})"
        )

    profile.set_editor_property("zones", ue_zones)
    eal.save_loaded_asset(profile, only_if_is_dirty=False)

    # 5. Rebuild archetypes & link DA_Gore_Goblin_Floor1 onto VP_Ashen_Goblin_Floor1 via canonical C++ builder
    if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
        raise RuntimeError("AshenEnemyAIBuilder.build_enemy_archetypes() FAILED after Gore import")

    unreal.log(f"GOBLIN_GORE_IMPORT_ALL_OK zones={len(ue_zones)} profile={GORE_PROFILE_PATH}")


if __name__ == "__main__":
    main()
