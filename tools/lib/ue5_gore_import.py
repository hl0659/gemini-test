"""Shared UE 5.9 creature gore import (C3 phase 1): stumps, rigid and skinned gibs, cut basis, ref-pose sampling,
and the DA_Gore_* profile built from Config/Gore/<id>.json.

Single sources: zones, trigger rules, the SKM and every stump/gib asset path come from the gore config; cut
centers/normals and source FBXs come from the Blender gore manifest; the creature profile's "gore" section holds
only the stump seat (tuck, scale), the cut-basis convention, the data-asset path and named optional steps.
Fails closed (raises) on any missing input, failed import, missing bone or failed C++ builder.
"""
from __future__ import annotations

import json
import math
import os

import unreal

from ashen_paths import repo_path

eal = unreal.EditorAssetLibrary
mat_lib = unreal.MaterialEditingLibrary

GORE_MAT_DIR = "/Game/Art/Materials"
# Shared gore materials (one pair for every creature): name -> (base rgb, roughness, specular)
GORE_MATERIALS = {
    "M_Ashen_GoreFlesh": ((0.085, 0.004, 0.004), 0.11, 0.78),
    "M_Ashen_GoreBone": ((0.58, 0.51, 0.40), 0.42, 0.40),
}
# Every droppable enemy weapon needs simple collision so AAshenDroppedWeaponPickup simulates and traces.
DROPPABLE_ENEMY_WEAPONS = (
    "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinCleaver_01",
    "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShiv_01",
    "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01",
    "/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01",
    "/Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01",
    "/Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01",
    "/Game/Art/Meshes/Weapons/SM_Weapon_VaultHalberd_01",
)


def _at():
    return unreal.AssetToolsHelpers.get_asset_tools()


def _pkg(obj_path: str) -> str:
    return obj_path.split(".")[0]


def _src(rel: str) -> str:
    p = str(repo_path(*rel.split("/")))
    if not os.path.exists(p):
        raise RuntimeError(f"Missing gore source file: {p}")
    return p


# ---------------------------------------------------------------- optional steps
def build_gore_material(name: str):
    base_rgb, roughness, specular = GORE_MATERIALS[name]
    pkg = f"{GORE_MAT_DIR}/{name}"
    mat = eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None
    if not isinstance(mat, unreal.Material):
        eal.make_directory(GORE_MAT_DIR)
        mat = _at().create_asset(name, GORE_MAT_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if not isinstance(mat, unreal.Material):
        raise RuntimeError(f"Failed creating material {pkg}")
    mat_lib.delete_all_material_expressions(mat)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    col = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -360, -120)
    col.set_editor_property("constant", unreal.LinearColor(base_rgb[0], base_rgb[1], base_rgb[2], 1.0))
    mat_lib.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
    for value, y, prop in ((0.0, 40, unreal.MaterialProperty.MP_METALLIC),
                           (specular, 120, unreal.MaterialProperty.MP_SPECULAR),
                           (roughness, 200, unreal.MaterialProperty.MP_ROUGHNESS)):
        node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -360, y)
        node.set_editor_property("r", float(value))
        mat_lib.connect_material_property(node, "", prop)
    mat_lib.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[GORE_MAT] Built {pkg} rgb={base_rgb} rough={roughness}")
    return mat


def load_gore_materials(build: bool):
    out = []
    for name in GORE_MATERIALS:
        mat = build_gore_material(name) if build else eal.load_asset(f"{GORE_MAT_DIR}/{name}")
        if not mat:
            raise RuntimeError(f"Missing shared gore material {GORE_MAT_DIR}/{name} (set gore.build_gore_materials)")
        out.append(mat)
    return out  # flesh, bone


def ensure_dropped_weapon_collision() -> None:
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    for path in DROPPABLE_ENEMY_WEAPONS:
        if not eal.does_asset_exist(path):
            continue
        sm = eal.load_asset(path)
        if isinstance(sm, unreal.StaticMesh) and sm_sub.get_simple_collision_count(sm) == 0:
            sm_sub.add_simple_collisions(sm, unreal.ScriptCollisionShapeType.BOX)
            eal.save_loaded_asset(sm, only_if_is_dirty=False)
            unreal.log(f"[WEAPON_COL] Added BOX simple collision to {path}")


# ---------------------------------------------------------------- mesh imports
def _resolve_material(slot_name: str, mi_skin, m_flesh, m_bone):
    s = slot_name.lower()
    if "flesh" in s:
        return m_flesh
    if "bone" in s:
        return m_bone
    return mi_skin


def import_static_gore_mesh(fbx_rel: str, dest_dir: str, asset_name: str, with_collision: bool, mi_skin, m_flesh, m_bone):
    path = _src(fbx_rel)
    eal.make_directory(dest_dir)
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
    task.filename, task.destination_path, task.destination_name = path, dest_dir, asset_name
    task.replace_existing, task.automated, task.save, task.options = True, True, True, opts
    _at().import_asset_tasks([task])

    sm = eal.load_asset(f"{dest_dir}/{asset_name}")
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError(f"Failed importing StaticMesh {dest_dir}/{asset_name}")
    mats = sm.get_editor_property("static_materials")
    for idx, slot in enumerate(mats):
        sm.set_material(idx, _resolve_material(str(slot.material_slot_name), mi_skin, m_flesh, m_bone))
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


def import_skinned_gib(fbx_rel: str, dest_dir: str, asset_name: str, limb_root_bone: str, skeleton, mi_skin, m_flesh, m_bone):
    path = _src(fbx_rel)
    eal.make_directory(dest_dir)
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = skeleton
    opts.create_physics_asset = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", False)
    opts.skeletal_mesh_import_data.set_editor_property("use_t0_as_ref_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.skeletal_mesh_import_data.set_editor_property("convert_scene", True)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = path, dest_dir, asset_name
    task.replace_existing, task.automated, task.save, task.options = True, True, True, opts
    _at().import_asset_tasks([task])

    skm = eal.load_asset(f"{dest_dir}/{asset_name}")
    if not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError(f"Failed importing SkeletalMesh {dest_dir}/{asset_name}")
    new_mats = []
    for slot in list(skm.get_editor_property("materials")):
        m = unreal.SkeletalMaterial()
        m.material_slot_name = slot.material_slot_name
        m.material_interface = _resolve_material(str(slot.material_slot_name), mi_skin, m_flesh, m_bone)
        new_mats.append(m)
    skm.set_editor_property("materials", new_mats)
    eal.save_loaded_asset(skm, only_if_is_dirty=False)
    # Limb-only PhysicsAsset: limb_root_bone and its descendants, no phantom torso/head bodies.
    if not unreal.AshenEnemyAnimBuilder.build_goblin_gib_physics_asset(skm, unreal.Name(limb_root_bone)):
        raise RuntimeError(f"GIB_PHYSICS_FAIL: BuildGoblinGibPhysicsAsset failed for {asset_name} (root={limb_root_bone})")
    unreal.log(f"[GORE_SKM] {asset_name} mats={len(new_mats)} limb_phys_root={limb_root_bone}")
    return skm


# ---------------------------------------------------------------- cut basis and ref pose
def _norm3(v):
    length = math.sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2])
    return (v[0] / length, v[1] / length, v[2] / length) if length > 1e-6 else (0.0, 0.0, 1.0)


def _cross3(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def cut_basis(cut_normal_ue, convention: str):
    """Orthonormal (ux, uy, uz) with uz = the cut normal, in UE component space.

    blender_fbx_mirror_y: reproduces build_goblin_gore_parts.py's Blender basis (t1 = up x n, t2 = n x t1) under
      FBX scene conversion (x, y, z)_Bl -> (x, -y, z)_UE: ux = M(t1), uy = -M(t2), uz = M(n) (det = +1).
    ue_normal_ref_up: basis built directly in UE space from a world-up reference (troll branch convention)."""
    if convention == "blender_fbx_mirror_y":
        n_bl = _norm3((float(cut_normal_ue[0]), -float(cut_normal_ue[1]), float(cut_normal_ue[2])))
        up_bl = (0.0, 0.0, 1.0) if abs(n_bl[2]) < 0.92 else (1.0, 0.0, 0.0)
        t1 = _norm3(_cross3(up_bl, n_bl))
        t2 = _norm3(_cross3(n_bl, t1))
        return (unreal.Vector(t1[0], -t1[1], t1[2]), unreal.Vector(-t2[0], t2[1], -t2[2]),
                unreal.Vector(n_bl[0], -n_bl[1], n_bl[2]))
    if convention == "ue_normal_ref_up":
        uz = unreal.Vector(float(cut_normal_ue[0]), float(cut_normal_ue[1]), float(cut_normal_ue[2])).normal()
        ref = unreal.Vector(0.0, 0.0, 1.0) if abs(uz.z) < 0.9 else unreal.Vector(1.0, 0.0, 0.0)
        ux = ref.cross(uz).normal()
        uy = uz.cross(ux).normal()
        return uy.cross(uz).normal(), uy, uz
    raise RuntimeError(f"Unknown cut_basis {convention!r}")


def transform_from_axes(loc, ux, uy, uz):
    rot = unreal.MathLibrary.make_rotation_from_axes(ux, uy, uz)
    return unreal.Transform(location=unreal.Vector(float(loc[0]), float(loc[1]), float(loc[2])),
                            rotation=rot, scale=unreal.Vector(1.0, 1.0, 1.0))


def sample_ref_pose(skm, bone_names) -> dict:
    """Component-space ref-pose transform of each bone, read from a spawned SkeletalMeshActor."""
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
            if comp.get_bone_index(unreal.Name(bn)) == -1:
                raise RuntimeError(f"GORE_BONE_MISSING: bone '{bn}' not found on {skm.get_name()}")
            out[bn] = comp.get_socket_transform(unreal.Name(bn), unreal.RelativeTransformSpace.RTS_COMPONENT)
    finally:
        actor_sub.destroy_actor(actor)
    return out


EFFECTS = {
    "InstantKill": "INSTANT_KILL",
    "DropWeaponAndDisarm": "DROP_WEAPON_AND_DISARM",
    "BleedStagger": "BLEED_STAGGER",
    "DownedBleedOut": "DOWNED_BLEED_OUT",
}
TRIGGER_FLOATS = ("min_strength_for_live_sever", "heavy_live_sever_chance", "guard_broken_or_riposte_sever_chance",
                  "heavy_lethal_sever_chance", "light_lethal_sever_chance", "gib_lifetime_sec")


# ---------------------------------------------------------------- the gore step
def run_gore_step(profile: dict, gore_cfg: dict, gore_cfg_rel: str) -> None:
    g = profile["gore"]
    manifest = json.loads(open(_src(g["manifest"]), encoding="utf-8").read())

    skm = eal.load_asset(_pkg(gore_cfg["skeletal_mesh"]))
    mesh_dir = _pkg(gore_cfg["skeletal_mesh"]).rsplit("/", 1)[0]
    skin = next(m for m in profile["import"]["materials"] if m["name"] == profile["import"]["skin_material"])
    mi_skin = eal.load_asset(f"{skin.get('dest', mesh_dir)}/{skin['name']}")
    if not isinstance(skm, unreal.SkeletalMesh) or not mi_skin:
        raise RuntimeError(f"Missing SKM or skin material (run --steps import first): skm={skm} mi={mi_skin}")
    skel = skm.get_editor_property("skeleton")
    if not skel or not skm.get_editor_property("physics_asset"):
        raise RuntimeError(f"{skm.get_name()} has no skeleton or physics_asset")

    m_flesh, m_bone = load_gore_materials(g["build_gore_materials"])
    if g["ensure_dropped_weapon_collision"]:
        ensure_dropped_weapon_collision()

    bones = {z["hide_bone"] for z in gore_cfg["zones"]} | {z["parent_bone"] for z in gore_cfg["zones"]}
    ref = sample_ref_pose(skm, bones)

    da_pkg = g["profile_asset"]
    da_dir, da_name = da_pkg.rsplit("/", 1)
    eal.make_directory(da_dir)
    da = eal.load_asset(da_pkg) if eal.does_asset_exist(da_pkg) else None
    if not isinstance(da, unreal.AshenGoreProfile):
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.AshenGoreProfile)
        da = _at().create_asset(da_name, da_dir, unreal.AshenGoreProfile, factory)
    if not isinstance(da, unreal.AshenGoreProfile):
        raise RuntimeError(f"Failed creating {da_pkg}")

    rules = gore_cfg["trigger_rules"]
    missing = [k for k in TRIGGER_FLOATS + ("max_world_gibs",) if k not in rules]
    if missing:
        raise RuntimeError(f"{gore_cfg_rel} trigger_rules missing {missing}")
    for k in TRIGGER_FLOATS:
        da.set_editor_property(k, float(rules[k]))
    da.set_editor_property("max_world_gibs", int(rules["max_world_gibs"]))

    tuck = float(g["stump_tuck_cm"])
    sx, sy, sz = (float(v) for v in g["stump_scale"])
    zones = []
    for z in gore_cfg["zones"]:
        zid, hide_bone, parent_bone = z["zone_id"], z["hide_bone"], z["parent_bone"]
        if zid not in manifest["zones"]:
            raise RuntimeError(f"Zone {zid} missing from gore manifest {g['manifest']}")
        mz = manifest["zones"][zid]
        if z["gameplay_effect"] not in EFFECTS:
            raise RuntimeError(f"Unknown gameplay_effect '{z['gameplay_effect']}' in {gore_cfg_rel}")
        stump_dir, stump_name = _pkg(z["stump_mesh"]).rsplit("/", 1)
        gib_dir, gib_name = _pkg(z["gib_mesh"]).rsplit("/", 1)
        is_skinned = z["gib_type"] == "SkeletalMesh"
        if z["gib_type"] not in ("SkeletalMesh", "StaticMesh") or gib_name.startswith("SKM_") != is_skinned:
            raise RuntimeError(f"{gore_cfg_rel} zone {zid}: gib_type {z['gib_type']} does not match gib_mesh {gib_name}")

        stump_sm = import_static_gore_mesh(mz["stump_fbx"], stump_dir, stump_name, False, mi_skin, m_flesh, m_bone)

        ux, uy, uz = cut_basis(mz["cut_normal_ue"], g["cut_basis"])
        t_cut = transform_from_axes(mz["cut_center_ue_cm"], ux, uy, uz)
        t_parent, t_hide = ref[parent_bone], ref[hide_bone]
        # HideBoneByName collapses vertices to the hide bone's joint pivot, so seat the stump cap there,
        # tucked stump_tuck_cm back into the parent bone so it never floats proud.
        p = t_hide.translation
        t_stump = transform_from_axes([float(p.x) - float(uz.x) * tuck, float(p.y) - float(uz.y) * tuck,
                                       float(p.z) - float(uz.z) * tuck], ux, uy, uz)
        stump_local = unreal.MathLibrary.make_relative_transform(t_stump, t_parent)
        stump_local.scale3d = unreal.Vector(sx, sy, sz)
        rigid_gib_local = unreal.MathLibrary.make_relative_transform(t_cut, t_hide)

        zs = unreal.AshenGoreZoneConfig()
        zs.set_editor_property("zone_id", unreal.Name(zid))
        zs.set_editor_property("hide_bone", unreal.Name(hide_bone))
        zs.set_editor_property("parent_bone", unreal.Name(parent_bone))
        zs.set_editor_property("hit_bones", [unreal.Name(b) for b in z["hit_bones"]])
        zs.set_editor_property("stump_mesh", stump_sm)
        zs.set_editor_property("stump_local_transform", stump_local)
        zs.set_editor_property("gameplay_effect", getattr(unreal.AshenGoreEffect, EFFECTS[z["gameplay_effect"]]))
        zs.set_editor_property("bleed_dps", float(z["bleed_dps"]))
        zs.set_editor_property("sever_impulse", float(z["sever_impulse"]))
        if is_skinned:
            gib = import_skinned_gib(mz["gib_fbx"], gib_dir, gib_name, hide_bone, skel, mi_skin, m_flesh, m_bone)
            zs.set_editor_property("skinned_gib_mesh", gib)
            zs.set_editor_property("rigid_gib_mesh", None)
        else:
            gib = import_static_gore_mesh(mz["gib_fbx"], gib_dir, gib_name, True, mi_skin, m_flesh, m_bone)
            zs.set_editor_property("rigid_gib_mesh", gib)
            zs.set_editor_property("rigid_gib_local_transform", rigid_gib_local)
            zs.set_editor_property("skinned_gib_mesh", None)
        zones.append(zs)
        t = stump_local.translation
        unreal.log(f"[GORE_ZONE] {zid}: hide={hide_bone} parent={parent_bone} stump_loc=({t.x:.2f},{t.y:.2f},{t.z:.2f})")

    da.set_editor_property("zones", zones)
    if not eal.save_loaded_asset(da, only_if_is_dirty=False):
        raise RuntimeError(f"SAVE_FAIL: {da_pkg}")

    if g["rebuild_enemy_archetypes"]:
        # Re-links the gore profile onto the archetypes through the canonical C++ builder.
        if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
            raise RuntimeError("AshenEnemyAIBuilder.build_enemy_archetypes() FAILED after gore import")
    unreal.log(f"CREATURE_GORE_OK creature={profile['id']} zones={len(zones)} profile={da_pkg}")
