"""Import Floor 1 Highland Troll plane-cut gore meshes (9 stumps, 5 rigid gibs, 4 articulated skinned gibs),
compute exact UE 5.9 ref-pose bone-local transforms, and build /Game/Data/AI/DA_Gore_HighlandTroll.

Run headless via UnrealEditor-Cmd:
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_import_troll_gore.py -Unattended -NoSplash -NullRHI
"""
from __future__ import annotations

import json
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()

GORE_CONFIG_PATH = repo_path("Config", "Gore", "HighlandTroll.json")
GORE_MANIFEST_PATH = repo_path("ArtSource", "Exports", "HighlandTroll", "Gore", "highland_troll_gore_manifest.json")

TROLL_DIR = "/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll"
GORE_DEST = f"{TROLL_DIR}/Gore"
MAT_DEST = "/Game/Art/Materials"
DATA_DEST = "/Game/Data/AI"

TROLL_SKM_PATH = f"{TROLL_DIR}/SKM_Monster_HighlandTroll"
TROLL_MI_PATH = f"{MAT_DEST}/MI_Ashen_HighlandTroll"
GORE_PROFILE_NAME = "DA_Gore_HighlandTroll"
GORE_PROFILE_PATH = f"{DATA_DEST}/{GORE_PROFILE_NAME}"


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
            raise RuntimeError(f"TROLL_GORE_COLLISION_FAIL: 0 hulls on {asset_name}")

    eal.save_loaded_asset(sm, only_if_is_dirty=False)
    return sm


def _import_skinned_gib(fbx_rel: str, asset_name: str, root_limb_bone: str, troll_skel, mi_skin, m_flesh, m_bone):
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
    opts.create_physics_asset = False
    opts.skeleton = troll_skel
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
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

    mats = list(skm.get_editor_property("materials"))
    for slot in mats:
        slot.set_editor_property("material_interface", _resolve_gore_material(str(slot.material_slot_name), mi_skin, m_flesh, m_bone))
    skm.set_editor_property("materials", mats)
    eal.save_loaded_asset(skm, only_if_is_dirty=False)

    if not unreal.AshenEnemyAnimBuilder.build_goblin_gib_physics_asset(skm, unreal.Name(root_limb_bone)):
        raise RuntimeError(f"TROLL_GIB_PHYS_FAIL: {asset_name} root={root_limb_bone}")
    return skm


def _build_ue_cut_basis(normal_arr):
    uz = unreal.Vector(float(normal_arr[0]), float(normal_arr[1]), float(normal_arr[2])).normal()
    ref = unreal.Vector(0.0, 0.0, 1.0) if abs(uz.z) < 0.9 else unreal.Vector(1.0, 0.0, 0.0)
    ux = ref.cross(uz).normal()
    uy = uz.cross(ux).normal()
    ux = uy.cross(uz).normal()
    return ux, uy, uz


def _make_transform_from_axes(loc_arr, ux, uy, uz):
    rot = unreal.MathLibrary.make_rotation_from_axes(ux, uy, uz)
    loc = unreal.Vector(float(loc_arr[0]), float(loc_arr[1]), float(loc_arr[2]))
    return unreal.Transform(location=loc, rotation=rot, scale=unreal.Vector(1.0, 1.0, 1.0))


def _sample_ref_pose_bone_transforms(skm, bone_names):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    out = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        comp.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        comp.set_forced_lod(1)
        comp.set_animation(None)
        for bn in sorted(bone_names):
            idx = comp.get_bone_index(unreal.Name(bn))
            if idx == -1:
                raise RuntimeError(f"TROLL_GORE_BONE_MISSING: bone '{bn}' not found on {skm.get_name()}")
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
        raise RuntimeError(f"Unknown gameplay_effect '{effect_str}' in Config/Gore/HighlandTroll.json")
    return mapping[effect_str]


def main():
    if not GORE_CONFIG_PATH.exists():
        raise RuntimeError(f"Missing gore config: {GORE_CONFIG_PATH}")
    if not GORE_MANIFEST_PATH.exists():
        raise RuntimeError(f"Missing gore manifest: {GORE_MANIFEST_PATH}")

    cfg = json.loads(GORE_CONFIG_PATH.read_text(encoding="utf-8"))
    manifest = json.loads(GORE_MANIFEST_PATH.read_text(encoding="utf-8"))

    troll_skm = eal.load_asset(TROLL_SKM_PATH)
    mi_skin = eal.load_asset(TROLL_MI_PATH)
    m_flesh = eal.load_asset(f"{MAT_DEST}/M_Ashen_GoreFlesh")
    m_bone = eal.load_asset(f"{MAT_DEST}/M_Ashen_GoreBone")
    if not isinstance(troll_skm, unreal.SkeletalMesh) or not mi_skin or not m_flesh or not m_bone:
        raise RuntimeError(f"Missing Troll gore prerequisites: skm={troll_skm} mi={mi_skin} flesh={m_flesh} bone={m_bone}")

    troll_skel = troll_skm.get_editor_property("skeleton")
    troll_phys = troll_skm.get_editor_property("physics_asset")
    if not troll_skel or not troll_phys:
        raise RuntimeError(f"Troll SKM missing skeleton ({troll_skel}) or physics_asset ({troll_phys})")

    needed_bones = set()
    for z in cfg["zones"]:
        needed_bones.add(z["hide_bone"])
        needed_bones.add(z["parent_bone"])
    bone_comp_xforms = _sample_ref_pose_bone_transforms(troll_skm, needed_bones)

    eal.make_directory(DATA_DEST)
    profile = eal.load_asset(GORE_PROFILE_PATH) if eal.does_asset_exist(GORE_PROFILE_PATH) else None
    if not isinstance(profile, unreal.AshenGoreProfile):
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.AshenGoreProfile)
        profile = at.create_asset(GORE_PROFILE_NAME, DATA_DEST, unreal.AshenGoreProfile, factory)
    if not isinstance(profile, unreal.AshenGoreProfile):
        raise RuntimeError(f"Failed creating {GORE_PROFILE_PATH}")

    rules = cfg.get("trigger_rules", {})
    profile.set_editor_property("min_strength_for_live_sever", float(rules.get("min_strength_for_live_sever", 16.0)))
    profile.set_editor_property("heavy_live_sever_chance", float(rules.get("heavy_live_sever_chance", 0.25)))
    profile.set_editor_property("guard_broken_or_riposte_sever_chance", float(rules.get("guard_broken_or_riposte_sever_chance", 0.55)))
    profile.set_editor_property("heavy_lethal_sever_chance", float(rules.get("heavy_lethal_sever_chance", 0.50)))
    profile.set_editor_property("light_lethal_sever_chance", float(rules.get("light_lethal_sever_chance", 0.0)))
    profile.set_editor_property("max_world_gibs", int(rules.get("max_world_gibs", 20)))
    profile.set_editor_property("gib_lifetime_sec", float(rules.get("gib_lifetime_sec", 35.0)))

    ue_zones = []
    for z in cfg["zones"]:
        zid = z["zone_id"]
        mz = manifest["zones"][zid]
        hide_bone = z["hide_bone"]
        parent_bone = z["parent_bone"]

        stump_sm = _import_static_mesh(
            mz["stump_fbx"], f"SM_HighlandTroll_Stump_{zid}", with_collision=False,
            mi_skin=mi_skin, m_flesh=m_flesh, m_bone=m_bone,
        )

        ux, uy, uz = _build_ue_cut_basis(mz["cut_normal_ue"])
        t_cut_comp = _make_transform_from_axes(mz["cut_center_ue_cm"], ux, uy, uz)
        t_parent_comp = bone_comp_xforms[parent_bone]
        t_hide_comp = bone_comp_xforms[hide_bone]

        tuck_cm = 1.4
        stump_loc_ue = [
            float(t_hide_comp.translation.x) - float(uz.x) * tuck_cm,
            float(t_hide_comp.translation.y) - float(uz.y) * tuck_cm,
            float(t_hide_comp.translation.z) - float(uz.z) * tuck_cm,
        ]
        t_stump_comp = _make_transform_from_axes(stump_loc_ue, ux, uy, uz)

        stump_local = unreal.MathLibrary.make_relative_transform(t_stump_comp, t_parent_comp)
        stump_local.scale3d = unreal.Vector(0.76, 0.76, 0.90)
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
                mz["gib_fbx"], f"SKM_HighlandTroll_Gib_{zid}", hide_bone, troll_skel,
                mi_skin=mi_skin, m_flesh=m_flesh, m_bone=m_bone,
            )
            zone_struct.set_editor_property("skinned_gib_mesh", skm_gib)
            zone_struct.set_editor_property("rigid_gib_mesh", None)
        else:
            sm_gib = _import_static_mesh(
                mz["gib_fbx"], f"SM_HighlandTroll_Gib_{zid}", with_collision=True,
                mi_skin=mi_skin, m_flesh=m_flesh, m_bone=m_bone,
            )
            zone_struct.set_editor_property("rigid_gib_mesh", sm_gib)
            zone_struct.set_editor_property("rigid_gib_local_transform", rigid_gib_local)
            zone_struct.set_editor_property("skinned_gib_mesh", None)

        ue_zones.append(zone_struct)
        unreal.log(f"[TROLL_GORE_ZONE] {zid}: hide={hide_bone} parent={parent_bone}")

    profile.set_editor_property("zones", ue_zones)
    eal.save_loaded_asset(profile, only_if_is_dirty=False)
    unreal.log(f"TROLL_GORE_IMPORT_ALL_OK zones={len(ue_zones)} profile={GORE_PROFILE_PATH}")


if __name__ == "__main__":
    main()
