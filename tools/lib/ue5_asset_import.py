"""Shared UE 5.9 creature import (C3 phase 1): textures, material instances, skeletal mesh, hand pose, weapons.

Driven by a validated Config/Creatures/<id>.json (tools/lib/creature_profile.py) through
tools/ue5_onboard_creature.py. Every function fails closed (raises) on a missing source, a failed import or a
failed gate; nothing falls back to another asset (AGENTS honesty rule 6). Optional steps (cleanup, socket grip
verify, pbr_emissive material, Niagara rebuild) run only when the profile asks for them.
"""
from __future__ import annotations

import math
import os

import unreal

from ashen_paths import repo_path

eal = unreal.EditorAssetLibrary
mat_lib = unreal.MaterialEditingLibrary


def _at():
    return unreal.AssetToolsHelpers.get_asset_tools()


def src_path(rel: str) -> str:
    p = str(repo_path(*rel.split("/")))
    if not os.path.exists(p):
        raise RuntimeError(f"Missing source file: {p}")
    return p


def _run_import(filename: str, dest_dir: str, asset_name: str, options=None):
    eal.make_directory(dest_dir)
    task = unreal.AssetImportTask()
    task.filename = filename
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    if options is not None:
        task.options = options
    _at().import_asset_tasks([task])
    return eal.load_asset(f"{dest_dir}/{asset_name}")


def _save(asset, what: str):
    if not eal.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"SAVE_FAIL: {what} (is an editor holding a file lock?)")


# ---------------------------------------------------------------- optional cleanup (troll legacy assets)
def cleanup(spec: dict) -> None:
    for folder in spec.get("delete_folders", []):
        if eal.does_directory_exist(folder):
            assets = eal.list_assets(folder, recursive=True, include_folder=False)
            for a in assets:
                if not eal.delete_asset(a):
                    raise RuntimeError(f"CLEANUP_FAIL: could not delete {a}")
            eal.delete_directory(folder)
            unreal.log(f"[CREATURE_CLEANUP] deleted {len(assets)} assets in {folder}")
    for asset in spec.get("delete_assets", []):
        if eal.does_asset_exist(asset):
            if not eal.delete_asset(asset):
                raise RuntimeError(f"CLEANUP_FAIL: could not delete {asset}")
            unreal.log(f"[CREATURE_CLEANUP] deleted {asset}")


# ---------------------------------------------------------------- textures and materials
def import_texture(src_rel: str, dest_dir: str, mode: str):
    """Import one PNG as Texture2D named after the file stem. mode: D (sRGB color), N (DX normal), ARM (masks)."""
    path = src_path(src_rel)
    name = os.path.splitext(os.path.basename(path))[0]
    tex = _run_import(path, dest_dir, name)
    if not isinstance(tex, unreal.Texture2D):
        raise RuntimeError(f"Failed importing Texture2D: {dest_dir}/{name}")
    if mode == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif mode == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)  # baked DirectX -Y already
    elif mode == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    else:
        raise RuntimeError(f"Unknown texture mode {mode!r}")
    _save(tex, f"{dest_dir}/{name}")
    return tex


def create_or_update_mi(dest_dir: str, name: str, parent_path: str, tex_params: dict, scalar_params: dict, vec_params: dict):
    pkg = f"{dest_dir}/{name}"
    mi = eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        eal.make_directory(dest_dir)
        mi = _at().create_asset(name, dest_dir, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        raise RuntimeError(f"Failed creating material instance {pkg}")
    parent = eal.load_asset(parent_path)
    if not parent:
        raise RuntimeError(f"Missing parent material: {parent_path}")
    if isinstance(parent, unreal.Material) and not bool(parent.get_editor_property("used_with_skeletal_mesh")):
        parent.set_editor_property("used_with_skeletal_mesh", True)
        mat_lib.recompile_material(parent)
        _save(parent, parent_path)
        unreal.log(f"[CREATURE_MAT] Enabled bUsedWithSkeletalMesh on {parent_path}")
    mat_lib.set_material_instance_parent(mi, parent)
    for k, v in tex_params.items():
        mat_lib.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in scalar_params.items():
        mat_lib.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in vec_params.items():
        mat_lib.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v))
    mat_lib.update_material_instance(mi)
    _save(mi, pkg)
    return mi


def build_pbr_emissive_material(dest_dir: str, name: str, tex_d, tex_n, tex_arm, tex_e, emissive_gain: float):
    """Material with D/N/ARM samplers (AO=R, Roughness=G, Metallic=B) and emissive = E.rgb * gain."""
    eal.make_directory(dest_dir)
    pkg = f"{dest_dir}/{name}"
    mat = eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None
    if not isinstance(mat, unreal.Material):
        mat = _at().create_asset(name, dest_dir, unreal.Material, unreal.MaterialFactoryNew())
    if not isinstance(mat, unreal.Material):
        raise RuntimeError(f"Failed creating material {pkg}")
    mat_lib.delete_all_material_expressions(mat)

    def tex_node(tex, sampler_type, x, y):
        node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
        node.texture = tex
        node.sampler_type = sampler_type
        return node

    n_d = tex_node(tex_d, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -480, -280)
    n_n = tex_node(tex_n, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -480, -40)
    n_arm = tex_node(tex_arm, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -480, 200)
    n_e = tex_node(tex_e, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -480, 440)
    e_gain = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 560)
    e_gain.set_editor_property("r", float(emissive_gain))
    e_mul = mat_lib.create_material_expression(mat, unreal.MaterialExpressionMultiply, -180, 460)
    mat_lib.connect_material_expressions(n_e, "RGB", e_mul, "A")
    mat_lib.connect_material_expressions(e_gain, "", e_mul, "B")
    mat_lib.connect_material_property(n_d, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    mat_lib.connect_material_property(n_n, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mat_lib.connect_material_property(n_arm, "R", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    mat_lib.connect_material_property(n_arm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mat_lib.connect_material_property(n_arm, "B", unreal.MaterialProperty.MP_METALLIC)
    mat_lib.connect_material_property(e_mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mat_lib.recompile_material(mat)
    _save(mat, pkg)
    unreal.log(f"[CREATURE_MAT] Built PBR+emissive material {pkg}")
    return mat


# ---------------------------------------------------------------- skeletal mesh, physics, hand pose
def import_skeletal_mesh(fbx_rel: str, dest_dir: str, asset_name: str, height_cm_range):
    """Import a rigged creature FBX (new skeleton, no physics asset) and gate its height."""
    path = src_path(fbx_rel)
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = False  # built and gore-gated by build_gore_physics_asset
    opts.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("use_t0_as_ref_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.skeletal_mesh_import_data.set_editor_property("convert_scene", True)
    skm = _run_import(path, dest_dir, asset_name, opts)
    if not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError(f"Failed importing {dest_dir}/{asset_name}")
    height_cm = float(skm.get_bounds().box_extent.z) * 2.0
    unreal.log(f"[CREATURE_IMPORT] {asset_name} height_cm={height_cm:.1f} skeleton={skm.skeleton.get_path_name() if skm.skeleton else 'None'}")
    lo, hi = height_cm_range
    if not (lo <= height_cm <= hi):
        raise RuntimeError(f"HEIGHT_GATE_FAIL: {asset_name} expected {lo}-{hi} cm, got {height_cm:.1f} cm")
    return skm


def assign_all_slots(skm, material) -> None:
    new_mats = []
    for slot in list(skm.get_editor_property("materials")):
        m = unreal.SkeletalMaterial()
        m.material_interface = material
        m.material_slot_name = slot.material_slot_name
        new_mats.append(m)
    skm.set_editor_property("materials", new_mats)
    _save(skm, skm.get_path_name())


def build_gore_physics_asset(skm) -> None:
    """C++ builder: PhysicsAsset with bodies + constraints on every gore bone (13/13 gate)."""
    if not unreal.AshenEnemyAnimBuilder.build_goblin_physics_asset_and_verify_gore_bones(skm):
        raise RuntimeError(f"GORE_PHYSICS_GATE_FAIL: BuildGoblinPhysicsAssetAndVerifyGoreBones failed on {skm.get_name()}")


def import_hand_pose(fbx_rel: str, dest_dir: str, skeleton):
    """Import a 1-frame combat hand pose AnimSequence onto the creature skeleton (60 fps, root locked)."""
    path = src_path(fbx_rel)
    name = os.path.splitext(os.path.basename(path))[0]
    opts = unreal.FbxImportUI()
    opts.import_mesh = False
    opts.import_as_skeletal = True
    opts.import_animations = True
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = skeleton
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    opts.anim_sequence_import_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    opts.anim_sequence_import_data.set_editor_property("use_default_sample_rate", False)
    opts.anim_sequence_import_data.set_editor_property("custom_sample_rate", 60)
    opts.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    opts.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
    opts.anim_sequence_import_data.set_editor_property("convert_scene", True)
    seq = _run_import(path, dest_dir, name, opts)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Failed importing {dest_dir}/{name}")
    seq.set_editor_property("enable_root_motion", False)
    seq.set_editor_property("force_root_lock", True)
    _save(seq, f"{dest_dir}/{name}")
    unreal.log(f"[CREATURE_IMPORT] {name} len={seq.get_play_length():.3f}s")
    return seq


# ---------------------------------------------------------------- socket grip verification
def _norm(v):
    length = float((v.x * v.x + v.y * v.y + v.z * v.z) ** 0.5)
    return unreal.Vector(v.x / length, v.y / length, v.z / length) if length > 1e-6 else unreal.Vector(0, 0, 1)


def _dot(a, b) -> float:
    return float(a.x * b.x + a.y * b.y + a.z * b.z)


def _cross(a, b):
    return unreal.Vector(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x)


def _dist(a, b) -> float:
    return float(((a.x - b.x) ** 2 + (a.y - b.y) ** 2 + (a.z - b.z) ** 2) ** 0.5)


def verify_grip(skm, hand_pose_seq, apply_contract, spec: dict) -> None:
    """Apply the socket contract, then pose the mesh with its hand pose and fail closed unless the socket sits in
    the fist: blade +Z pinky->index with spec cant, edge +X out of the knuckles, fingertips within max_wrap_cm."""
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, hand_pose_seq, 0.0)

        def at(bone):
            return comp.get_socket_transform(unreal.Name(bone), unreal.RelativeTransformSpace.RTS_COMPONENT)

        p_hand, p_pelvis = at("hand_r").translation, at("pelvis").translation
        p_idx1, p_pnk1 = at("index_01_r").translation, at("pinky_01_r").translation
        p_mid1, p_mid2, p_mid3 = at("middle_01_r").translation, at("middle_02_r").translation, at("middle_03_r").translation

        z_palm = _norm(p_idx1 - p_pnk1)
        palm_in = _norm(_cross(p_mid2 - p_hand, z_palm))
        if _dot(palm_in, _norm(p_pelvis - p_hand)) < 0.0:
            palm_in = unreal.Vector(-palm_in.x, -palm_in.y, -palm_in.z)
        knuckle_raw = _norm(p_mid1 - p_hand)
        proj = _dot(knuckle_raw, z_palm)
        knuckle = _norm(unreal.Vector(knuckle_raw.x - z_palm.x * proj, knuckle_raw.y - z_palm.y * proj, knuckle_raw.z - z_palm.z * proj))
        c, s = math.cos(math.radians(spec["cant_deg"])), math.sin(math.radians(spec["cant_deg"]))
        z_comp = _norm(unreal.Vector(z_palm.x * c + knuckle.x * s, z_palm.y * c + knuckle.y * s, z_palm.z * c + knuckle.z * s))
        proj2 = _dot(knuckle, z_comp)
        x_comp = _norm(unreal.Vector(knuckle.x - z_comp.x * proj2, knuckle.y - z_comp.y * proj2, knuckle.z - z_comp.z * proj2))
        y_comp = _norm(_cross(z_comp, x_comp))
        x_comp = _norm(_cross(y_comp, z_comp))
        mid = unreal.Vector((p_idx1.x + p_pnk1.x) * 0.5, (p_idx1.y + p_pnk1.y) * 0.5, (p_idx1.z + p_pnk1.z) * 0.5)
        a, b = spec["palm_in_cm"], spec["along_cm"]
        grip = unreal.Vector(mid.x + palm_in.x * a + z_comp.x * b, mid.y + palm_in.y * a + z_comp.y * b, mid.z + palm_in.z * a + z_comp.z * b)

        apply_contract(skm)

        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, hand_pose_seq, 0.0)
        t_sock = at(spec["socket"])
        p_idx3 = at("index_03_r").translation
        s_pos = t_sock.translation
        dot_z = _dot(t_sock.rotation.get_axis_z(), z_comp)
        dot_x = _dot(t_sock.rotation.get_axis_x(), x_comp)
        pos_err = _dist(s_pos, grip)
        idx_wrap, mid_wrap = _dist(p_idx3, s_pos), _dist(p_mid3, s_pos)
        unreal.log(f"[CREATURE_SOCKET_VERIFY] dot_blade_Z={dot_z:.4f} dot_edge_X={dot_x:.4f} pos_err_cm={pos_err:.3f} "
                   f"grip_wrap_cm=(idx={idx_wrap:.2f},mid={mid_wrap:.2f})")
        lim = spec["min_axis_dot"]
        if dot_z < lim or dot_x < lim or pos_err > spec["max_pos_err_cm"] or max(idx_wrap, mid_wrap) > spec["max_wrap_cm"]:
            raise RuntimeError(f"SOCKET_ALIGN_FAIL: dot_z={dot_z:.4f} dot_x={dot_x:.4f} pos_err={pos_err:.3f}cm "
                               f"wrap=({idx_wrap:.2f},{mid_wrap:.2f})cm")
    finally:
        actor_sub.destroy_actor(actor)


# ---------------------------------------------------------------- weapons
def import_weapon(fbx_rel: str, dest_dir: str, default_material, slot_rules, length_cm_range=None):
    """Import a weapon StaticMesh (UCX collision, no Nanite) named after the FBX stem. Slots bind by the first
    rule whose match string is in the slot name, else default_material. Fails on 0 simple collision bodies."""
    path = src_path(fbx_rel)
    name = os.path.splitext(os.path.basename(path))[0]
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
    sm = _run_import(path, dest_dir, name, opts)
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError(f"Failed importing StaticMesh: {dest_dir}/{name}")

    mats = sm.get_editor_property("static_materials")
    for idx, slot in enumerate(mats):
        sname = str(slot.material_slot_name)
        chosen = default_material
        for match, material in slot_rules:
            if any(m in sname for m in match):
                chosen = material
                break
        sm.set_material(idx, chosen)
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if sm_sub.get_simple_collision_count(sm) == 0:
        sm_sub.add_simple_collisions(sm, unreal.ScriptCollisionShapeType.BOX)
    col_cnt = int(sm_sub.get_simple_collision_count(sm))
    if col_cnt <= 0:
        raise RuntimeError(f"WEAPON_COLLISION_FAIL: {name} has 0 simple collision bodies (would fall through floor on drop)")
    b = sm.get_bounds()
    if length_cm_range:
        length = float(b.box_extent.z) * 2.0
        if not (length_cm_range[0] <= length <= length_cm_range[1]):
            raise RuntimeError(f"WEAPON_SCALE_GATE_FAIL: {name} expected {length_cm_range} cm, got {length:.1f} cm")
    _save(sm, f"{dest_dir}/{name}")
    unreal.log(f"[CREATURE_WEAPON] {name}: dims=({b.box_extent.x*2:.1f}x{b.box_extent.y*2:.1f}x{b.box_extent.z*2:.1f})cm "
               f"mats={len(mats)} simple_col={col_cnt}")
    return sm


def build_niagara_vfx(require_assets) -> None:
    if not unreal.AshenPillar2AssetBuilder.build_all_niagara_vfx():
        raise RuntimeError("BUILD_ALL_NIAGARA_VFX_FAIL")
    missing = [a for a in require_assets if not eal.does_asset_exist(a)]
    if missing:
        raise RuntimeError(f"MISSING_REQUIRED_ASSETS after Niagara build: {missing}")


# ---------------------------------------------------------------- the import step
def run_import_step(profile: dict, gore_cfg: dict, apply_contract) -> None:
    """Import everything in profile['import']. The SKM path comes from the gore config (its single source)."""
    imp = profile["import"]
    skm_pkg = gore_cfg["skeletal_mesh"].split(".")[0]
    mesh_dir, skm_name = skm_pkg.rsplit("/", 1)

    if "cleanup" in imp:
        cleanup(imp["cleanup"])

    skm = import_skeletal_mesh(imp["mesh"]["fbx"], mesh_dir, skm_name, imp["mesh"]["height_cm_range"])
    expected_skel = gore_cfg["skeleton"].split(".")[0]
    if not skm.skeleton or skm.skeleton.get_path_name().split(".")[0] != expected_skel:
        raise RuntimeError(f"SKELETON_MISMATCH: {skm_name} skeleton {skm.skeleton.get_path_name() if skm.skeleton else None} "
                           f"!= gore config skeleton {expected_skel}")

    textures = {}
    for group in imp["textures"]:
        dest = group.get("dest", mesh_dir)
        for fname, mode in group["files"].items():
            tex = import_texture(f"{group['dir'].rstrip('/')}/{fname}", dest, mode)
            textures[os.path.splitext(fname)[0]] = tex

    materials = {}
    for m in imp["materials"]:
        dest = m.get("dest", mesh_dir)
        if m["kind"] == "material_instance":
            materials[m["name"]] = create_or_update_mi(
                dest, m["name"], m["parent"],
                {k: textures[v] for k, v in m.get("textures", {}).items()}, m.get("scalars", {}), m.get("vectors", {}))
        else:
            materials[m["name"]] = build_pbr_emissive_material(
                dest, m["name"], textures[m["base_color"]], textures[m["normal"]], textures[m["arm"]],
                textures[m["emissive"]], m["emissive_gain"])

    assign_all_slots(skm, materials[imp["skin_material"]])
    if imp["mesh"]["build_gore_physics_asset"]:
        build_gore_physics_asset(skm)

    hand_pose = import_hand_pose(imp["hand_pose"]["fbx"], imp["hand_pose"]["dest"], skm.skeleton) if "hand_pose" in imp else None

    if "socket" in imp:
        if "verify_grip" in imp["socket"]:
            verify_grip(skm, hand_pose, apply_contract, imp["socket"]["verify_grip"])
        else:
            apply_contract(skm)

    def resolve(ref):
        if ref in materials:
            return materials[ref]
        mat = eal.load_asset(ref)
        if not mat:
            raise RuntimeError(f"Missing weapon material {ref}")
        return mat

    for w in imp.get("weapons", []):
        rules = [(r["match"], resolve(r["material"])) for r in w.get("slot_rules", [])]
        import_weapon(w["fbx"], imp["weapons_dir"], resolve(w["default_material"]), rules, w.get("length_cm_range"))

    if imp.get("build_niagara_vfx"):
        build_niagara_vfx(imp.get("require_assets", []))
    elif imp.get("require_assets"):
        missing = [a for a in imp["require_assets"] if not eal.does_asset_exist(a)]
        if missing:
            raise RuntimeError(f"MISSING_REQUIRED_ASSETS: {missing}")
    unreal.log(f"CREATURE_IMPORT_OK creature={profile['id']} skm={skm_pkg}")
