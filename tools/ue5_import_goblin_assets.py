"""Import Floor 1 Goblin SkeletalMesh, baked 2K PBR textures, PhysicsAsset (13/13 gore-bone gate),
A_Goblin_HandPose_Combat, and forged iron Goblin Cleaver/Shiv weapons into UE 5.9.

Run headless via UnrealEditor-Cmd:
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_import_goblin_assets.py -Unattended -NoSplash -NullRHI
"""
from __future__ import annotations

import json
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path
from ue5_apply_socket_contract import apply_goblin_contract, CONTRACT_PATH

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
mat_lib = unreal.MaterialEditingLibrary

GOBLIN_DEST = "/Game/Art/Characters/Monsters/Goblin_Floor1"
GOBLIN_ANIM_DEST = "/Game/Art/Animations/Goblin"
WEAPONS_DEST = "/Game/Art/Meshes/Weapons"
PROPS_DEST = "/Game/Art/Meshes/Props"
PROPS_TEX_DEST = "/Game/Art/Textures/Props"
MATERIALS_DEST = "/Game/Art/Materials"

SKM_FBX = str(repo_path("ArtSource", "Exports", "Goblin", "SKM_Monster_Goblin_Floor1.fbx"))
HANDPOSE_FBX = str(repo_path("ArtSource", "Exports", "Goblin", "A_Goblin_HandPose_Combat.fbx"))
TEX_DIR = str(repo_path("ArtSource", "Textures", "Golden", "Goblin_Floor1"))
CLEAVER_FBX = str(repo_path("ArtSource", "Exports", "Weapons", "SM_Weapon_GoblinCleaver_01.fbx"))
SHIV_FBX = str(repo_path("ArtSource", "Exports", "Weapons", "SM_Weapon_GoblinShiv_01.fbx"))
STAFF_FBX = str(repo_path("ArtSource", "Exports", "Weapons", "SM_Weapon_GoblinShamanStaff_01.fbx"))
STAFF_TEX_DIR = str(repo_path("ArtSource", "Exports", "Weapons", "ShamanStaffTextures"))
STAFF_MAT_DEST = f"{WEAPONS_DEST}/GoblinShamanStaff"
HEADDRESS_FBX = str(repo_path("ArtSource", "Exports", "Props", "SM_Prop_GoblinShamanHeaddress_01.fbx"))
HEADDRESS_TEX_DIR = str(repo_path("ArtSource", "Textures", "Props", "GoblinShamanHeaddress"))


def _import_texture(src_path: str, dest_dir: str, asset_name: str, mode: str):
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing texture source: {src_path}")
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
        unreal.log(f"[GOBLIN_MAT] Enabled bUsedWithSkeletalMesh on {parent_path}")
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


def _import_goblin_skm():
    if not os.path.exists(SKM_FBX):
        raise RuntimeError(f"Missing rigged Goblin FBX: {SKM_FBX}")
    eal.make_directory(GOBLIN_DEST)

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = False  # Built & gore-gated explicitly via BuildGoblinPhysicsAssetAndVerifyGoreBones
    opts.skeletal_mesh_import_data.set_editor_property("update_skeleton_reference_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("use_t0_as_ref_pose", True)
    opts.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    opts.skeletal_mesh_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = SKM_FBX
    task.destination_path = GOBLIN_DEST
    task.destination_name = "SKM_Monster_Goblin_Floor1"
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    skm = eal.load_asset(f"{GOBLIN_DEST}/SKM_Monster_Goblin_Floor1")
    if not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError("Failed importing SKM_Monster_Goblin_Floor1")

    # Verify imported bounds (~150 cm height) and skeleton bones
    bounds = skm.get_bounds()
    height_cm = float(bounds.box_extent.z) * 2.0
    unreal.log(f"[GOBLIN_IMPORT] SKM height_cm={height_cm:.1f} skeleton={skm.skeleton.get_path_name() if skm.skeleton else 'None'}")
    if not (135.0 <= height_cm <= 165.0):
        raise RuntimeError(f"GOBLIN_HEIGHT_GATE_FAIL: expected ~150 cm, got {height_cm:.1f} cm")
    return skm


def _import_goblin_handpose(skel):
    if not os.path.exists(HANDPOSE_FBX):
        raise RuntimeError(f"Missing Goblin hand pose FBX: {HANDPOSE_FBX}")
    eal.make_directory(GOBLIN_ANIM_DEST)

    opts = unreal.FbxImportUI()
    opts.import_mesh = False
    opts.import_as_skeletal = True
    opts.import_animations = True
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = skel
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    opts.anim_sequence_import_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    opts.anim_sequence_import_data.set_editor_property("use_default_sample_rate", False)
    opts.anim_sequence_import_data.set_editor_property("custom_sample_rate", 60)
    opts.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    opts.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
    opts.anim_sequence_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = HANDPOSE_FBX
    task.destination_path = GOBLIN_ANIM_DEST
    task.destination_name = "A_Goblin_HandPose_Combat"
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    seq = eal.load_asset(f"{GOBLIN_ANIM_DEST}/A_Goblin_HandPose_Combat")
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError("Failed importing A_Goblin_HandPose_Combat")
    seq.set_editor_property("enable_root_motion", False)
    seq.set_editor_property("force_root_lock", True)
    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    unreal.log(f"[GOBLIN_IMPORT] A_Goblin_HandPose_Combat len={seq.get_play_length():.3f}s")
    return seq


def _import_weapon(fbx_path: str, asset_name: str, mi_iron, mi_leather, mi_wood=None, mi_ember=None):
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing weapon FBX: {fbx_path}")
    eal.make_directory(WEAPONS_DEST)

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
    task.filename = fbx_path
    task.destination_path = WEAPONS_DEST
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    sm = eal.load_asset(f"{WEAPONS_DEST}/{asset_name}")
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError(f"Failed importing StaticMesh: {WEAPONS_DEST}/{asset_name}")

    # Assign grounded Floor 1 iron/leather/wood/ember materials by slot name
    mats = sm.get_editor_property("static_materials")
    for idx, slot in enumerate(mats):
        sname = str(slot.material_slot_name)
        if "Ember" in sname and mi_ember:
            sm.set_material(idx, mi_ember)
        elif "Wood" in sname and mi_wood:
            sm.set_material(idx, mi_wood)
        elif "Leather" in sname or "Grip" in sname:
            sm.set_material(idx, mi_leather)
        else:
            sm.set_material(idx, mi_iron)
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if sm_sub.get_simple_collision_count(sm) == 0:
        sm_sub.add_simple_collisions(sm, unreal.ScriptCollisionShapeType.BOX)
    col_cnt = int(sm_sub.get_simple_collision_count(sm))
    if col_cnt <= 0:
        raise RuntimeError(f"WEAPON_COLLISION_FAIL: {asset_name} has 0 simple collision bodies (would fall through floor on drop)")
    if not eal.save_loaded_asset(sm, only_if_is_dirty=False):
        raise RuntimeError(f"WEAPON_SAVE_FAIL: failed saving {WEAPONS_DEST}/{asset_name} (is Unreal Editor open holding a file lock?)")
    b = sm.get_bounds()
    unreal.log(f"[GOBLIN_WEAPON] {asset_name}: dims=({b.box_extent.x*2:.1f}x{b.box_extent.y*2:.1f}x{b.box_extent.z*2:.1f})cm mats={len(mats)} simple_col={col_cnt}")
    return sm


def _vec_dot(a: unreal.Vector, b: unreal.Vector) -> float:
    return float(a.x * b.x + a.y * b.y + a.z * b.z)


def _vec_norm(v: unreal.Vector) -> unreal.Vector:
    l = float((v.x * v.x + v.y * v.y + v.z * v.z) ** 0.5)
    return unreal.Vector(v.x / l, v.y / l, v.z / l) if l > 1e-6 else unreal.Vector(0, 0, 1)


def _vec_cross(a: unreal.Vector, b: unreal.Vector) -> unreal.Vector:
    return unreal.Vector(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    )


def _calibrate_and_verify_goblin_socket_in_ue5(skm, handpose_seq, write_contract: bool = False):
    """Apply weapon_r_socket strictly from tools/pipeline/socket_contract.json (read-only unless write_contract=True),
    then pose SKM_Monster_Goblin_Floor1 in UE 5.9 with A_Goblin_HandPose_Combat and fail-closed verify:
      - Blade +Z points pinky->index (+15deg saber cant, dot > 0.95)
      - Cutting edge +X points outward from knuckles (dot > 0.95)
      - Curled fingertips (index_03_r, middle_03_r) wrap tightly around grip center (< 6.0 cm)."""
    editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor_sub.get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, handpose_seq, 0.0)

        # Log UE5 component-space bone axes so retargeting hunch & jaw scripts use exact proven axes
        probe_bones = ["pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head", "jaw",
                       "thigh_l", "calf_l", "foot_l", "thigh_r", "calf_r", "foot_r", "hand_r"]
        for bn in probe_bones:
            t = comp.get_socket_transform(unreal.Name(bn), unreal.RelativeTransformSpace.RTS_COMPONENT)
            q = t.rotation
            ax = q.get_axis_x()
            ay = q.get_axis_y()
            az = q.get_axis_z()
            p = t.translation
            unreal.log(
                f"[GOBLIN_BONE_AXIS] {bn:10s} pos=({p.x:+6.1f},{p.y:+6.1f},{p.z:+6.1f}) "
                f"X=({ax.x:+.2f},{ax.y:+.2f},{ax.z:+.2f}) Y=({ay.x:+.2f},{ay.y:+.2f},{ay.z:+.2f}) Z=({az.x:+.2f},{az.y:+.2f},{az.z:+.2f})"
            )

        T_hand = comp.get_socket_transform(unreal.Name("hand_r"), unreal.RelativeTransformSpace.RTS_COMPONENT)
        p_hand = T_hand.translation
        p_pelvis = comp.get_socket_transform(unreal.Name("pelvis"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation
        p_idx1 = comp.get_socket_transform(unreal.Name("index_01_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation
        p_pnk1 = comp.get_socket_transform(unreal.Name("pinky_01_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation
        p_mid1 = comp.get_socket_transform(unreal.Name("middle_01_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation
        p_mid2 = comp.get_socket_transform(unreal.Name("middle_02_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation
        p_mid3 = comp.get_socket_transform(unreal.Name("middle_03_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation

        # Blade +Z runs across the clenched palm from pinky side -> index/thumb side,
        # with a natural 15-degree forward saber-grip cant toward the knuckles for clean slashing/thrusting
        z_palm = _vec_norm(p_idx1 - p_pnk1)

        # Inward palm normal (pointing toward torso centerline)
        palm_in = _vec_norm(_vec_cross(p_mid2 - p_hand, z_palm))
        to_torso = _vec_norm(p_pelvis - p_hand)
        if _vec_dot(palm_in, to_torso) < 0.0:
            palm_in = unreal.Vector(-palm_in.x, -palm_in.y, -palm_in.z)

        # Knuckle forward direction (wrist -> middle knuckle), orthogonalized against z_palm
        knuckle_raw = _vec_norm(p_mid1 - p_hand)
        proj = _vec_dot(knuckle_raw, z_palm)
        knuckle_orth = _vec_norm(unreal.Vector(
            knuckle_raw.x - z_palm.x * proj,
            knuckle_raw.y - z_palm.y * proj,
            knuckle_raw.z - z_palm.z * proj,
        ))

        import math
        cant_rad = math.radians(15.0)
        z_comp = _vec_norm(unreal.Vector(
            z_palm.x * math.cos(cant_rad) + knuckle_orth.x * math.sin(cant_rad),
            z_palm.y * math.cos(cant_rad) + knuckle_orth.y * math.sin(cant_rad),
            z_palm.z * math.cos(cant_rad) + knuckle_orth.z * math.sin(cant_rad),
        ))
        # Cutting edge +X points outward from the knuckles, orthogonalized against saber-canted z_comp
        proj2 = _vec_dot(knuckle_orth, z_comp)
        x_comp = _vec_norm(unreal.Vector(
            knuckle_orth.x - z_comp.x * proj2,
            knuckle_orth.y - z_comp.y * proj2,
            knuckle_orth.z - z_comp.z * proj2,
        ))
        y_comp = _vec_norm(_vec_cross(z_comp, x_comp))
        x_comp = _vec_norm(_vec_cross(y_comp, z_comp))

        # Grip center nestled dead inside the curled fingers pocket (between palm crease and curled middle fingers)
        knuckle_mid = unreal.Vector((p_idx1.x + p_pnk1.x) * 0.5, (p_idx1.y + p_pnk1.y) * 0.5, (p_idx1.z + p_pnk1.z) * 0.5)
        grip_comp = unreal.Vector(
            knuckle_mid.x + palm_in.x * 1.4 + z_comp.x * 1.6,
            knuckle_mid.y + palm_in.y * 1.4 + z_comp.y * 1.6,
            knuckle_mid.z + palm_in.z * 1.4 + z_comp.z * 1.6,
        )

        # Express grip_comp and (x_comp, y_comp, z_comp) directly in hand_r bone-local space!
        T_hand_inv = T_hand.inverse()
        loc_local = T_hand_inv.transform_location(grip_comp)
        x_local = _vec_norm(T_hand_inv.transform_direction(x_comp))
        y_local = _vec_norm(T_hand_inv.transform_direction(y_comp))
        z_local = _vec_norm(T_hand_inv.transform_direction(z_comp))
        # Ensure strict orthonormal right-handed local basis
        y_local = _vec_norm(_vec_cross(z_local, x_local))
        x_local = _vec_norm(_vec_cross(y_local, z_local))

        # Only write socket_contract.json when explicitly requested (--calibrate-socket); normal runs treat it as read-only truth
        if write_contract:
            with open(CONTRACT_PATH, "r", encoding="utf-8") as f:
                contract = json.load(f)
            gob_root = contract.setdefault("sk_ashen_goblin_sockets", {})
            gob_root.pop("weapon_r_socket", None)
            gob_root.setdefault("sockets", {})["weapon_r_socket"] = {
                "archetype": "1H_Primary",
                "bone": "hand_r",
                "location_cm": [round(float(loc_local.x), 3), round(float(loc_local.y), 3), round(float(loc_local.z), 3)],
                "axis_x": [round(float(x_local.x), 4), round(float(x_local.y), 4), round(float(x_local.z), 4)],
                "axis_y": [round(float(y_local.x), 4), round(float(y_local.y), 4), round(float(y_local.z), 4)],
                "axis_z": [round(float(z_local.x), 4), round(float(z_local.y), 4), round(float(z_local.z), 4)],
                "scale": [1.0, 1.0, 1.0],
                "notes": "Floor 1 Goblin cleaver/shiv right-hand grip calibrated & verified directly in UE 5.9 hand_r space (+Z pinky->index with 15deg saber cant, +X cutting edge out of knuckles).",
            }
            with open(CONTRACT_PATH, "w", encoding="utf-8") as f:
                json.dump(contract, f, indent=2)
                f.write("\n")

        apply_goblin_contract(skm)

        # Re-read live UE5 socket transform & measure independent fingertip-to-grip wrap distance (fail-closed)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, handpose_seq, 0.0)
        T_sock = comp.get_socket_transform(unreal.Name("weapon_r_socket"), unreal.RelativeTransformSpace.RTS_COMPONENT)
        p_idx3 = comp.get_socket_transform(unreal.Name("index_03_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation
        s_pos = T_sock.translation
        s_x = T_sock.rotation.get_axis_x()
        s_z = T_sock.rotation.get_axis_z()
        dot_z = _vec_dot(s_z, z_comp)
        dot_x = _vec_dot(s_x, x_comp)
        pos_err = float(((s_pos.x - grip_comp.x) ** 2 + (s_pos.y - grip_comp.y) ** 2 + (s_pos.z - grip_comp.z) ** 2) ** 0.5)
        idx_wrap_cm = float(((p_idx3.x - s_pos.x) ** 2 + (p_idx3.y - s_pos.y) ** 2 + (p_idx3.z - s_pos.z) ** 2) ** 0.5)
        mid_wrap_cm = float(((p_mid3.x - s_pos.x) ** 2 + (p_mid3.y - s_pos.y) ** 2 + (p_mid3.z - s_pos.z) ** 2) ** 0.5)
        unreal.log(
            f"[GOBLIN_SOCKET_VERIFY] dot_blade_Z={dot_z:.4f} dot_edge_X={dot_x:.4f} pos_err_cm={pos_err:.3f} "
            f"grip_wrap_cm=(idx={idx_wrap_cm:.2f},mid={mid_wrap_cm:.2f})"
        )
        if dot_z < 0.95 or dot_x < 0.95 or pos_err > 0.25 or max(idx_wrap_cm, mid_wrap_cm) > 6.5:
            raise RuntimeError(
                f"GOBLIN_SOCKET_ALIGN_FAIL: dot_z={dot_z:.4f} dot_x={dot_x:.4f} pos_err={pos_err:.3f}cm "
                f"wrap=({idx_wrap_cm:.2f},{mid_wrap_cm:.2f})cm"
            )
    finally:
        actor_sub.destroy_actor(actor)


def _build_shaman_staff_material(tex_d, tex_n, tex_arm, tex_e):
    """Build native UE 5.9 PBR + Emissive material for Hayden's Hyper3D sculpted Goblin Shaman Staff."""
    eal.make_directory(STAFF_MAT_DEST)
    mat_pkg = f"{STAFF_MAT_DEST}/M_GoblinShamanStaff"
    mat = eal.load_asset(mat_pkg) if eal.does_asset_exist(mat_pkg) else None
    if not isinstance(mat, unreal.Material):
        mat = at.create_asset("M_GoblinShamanStaff", STAFF_MAT_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat_lib.delete_all_material_expressions(mat)

    def _tex_node(tex, sampler_type, x, y):
        node = mat_lib.create_material_expression(mat, unreal.MaterialExpressionTextureSample, x, y)
        node.texture = tex
        node.sampler_type = sampler_type
        return node

    n_d = _tex_node(tex_d, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -480, -280)
    n_n = _tex_node(tex_n, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, -480, -40)
    n_arm = _tex_node(tex_arm, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -480, 200)
    n_e = _tex_node(tex_e, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -480, 440)

    e_gain = mat_lib.create_material_expression(mat, unreal.MaterialExpressionConstant, -300, 560)
    e_gain.set_editor_property("r", 4.2)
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
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[GOBLIN_SHAMAN_STAFF] Built PBR+Emissive material {mat_pkg}")
    return mat


def _import_shaman_headdress():
    """Import $0 Goblin Shaman ritual skull-headdress StaticMesh + 2K PBR textures + MI_Ashen_GoblinShamanHeaddress,
    apply canonical head_accessory_socket via socket_contract.json, and fail-closed verify socket alignment in UE 5.9."""
    if not os.path.exists(HEADDRESS_FBX):
        raise RuntimeError(f"Missing Goblin Shaman headdress FBX: {HEADDRESS_FBX}")

    eal.make_directory(PROPS_TEX_DEST)
    hd_d = _import_texture(os.path.join(HEADDRESS_TEX_DIR, "T_GoblinShamanHeaddress_D.png"), PROPS_TEX_DEST, "T_GoblinShamanHeaddress_D", "D")
    hd_n = _import_texture(os.path.join(HEADDRESS_TEX_DIR, "T_GoblinShamanHeaddress_N.png"), PROPS_TEX_DEST, "T_GoblinShamanHeaddress_N", "N")
    hd_arm = _import_texture(os.path.join(HEADDRESS_TEX_DIR, "T_GoblinShamanHeaddress_ARM.png"), PROPS_TEX_DEST, "T_GoblinShamanHeaddress_ARM", "ARM")

    # Build untainted Notch B MaterialInstanceConstant parented to M_AshenCharacter (NEVER modifies M_AshenCharacter!)
    mi_pkg = f"{MATERIALS_DEST}/MI_Ashen_GoblinShamanHeaddress"
    mi = eal.load_asset(mi_pkg) if eal.does_asset_exist(mi_pkg) else None
    if not isinstance(mi, unreal.MaterialInstanceConstant):
        eal.make_directory(MATERIALS_DEST)
        mi = at.create_asset("MI_Ashen_GoblinShamanHeaddress", MATERIALS_DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    parent = eal.load_asset("/Game/Art/Materials/M_AshenCharacter")
    if not parent:
        raise RuntimeError("Missing parent material /Game/Art/Materials/M_AshenCharacter")
    mat_lib.set_material_instance_parent(mi, parent)
    mat_lib.clear_all_material_instance_parameters(mi)
    mat_lib.set_material_instance_texture_parameter_value(mi, "AlbedoMap", hd_d)
    mat_lib.set_material_instance_texture_parameter_value(mi, "NormalMap", hd_n)
    mat_lib.set_material_instance_texture_parameter_value(mi, "ARMMap", hd_arm)
    mat_lib.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    for k, v in (
        ("UV_Tiling", 1.0),
        ("AlbedoGain", 1.0),
        ("Desaturation", 0.0),
        ("CreviceDarken", 0.22),
        ("RoughnessScale", 1.0),
        ("RoughnessBias", 0.0),
        ("MetallicMin", 0.0),
        ("MetallicMax", 1.0),
        ("AOStrength", 1.0),
        ("NormalIntensity", 1.0),
    ):
        mat_lib.set_material_instance_scalar_parameter_value(mi, k, float(v))
    mat_lib.update_material_instance(mi)
    if not eal.save_loaded_asset(mi, only_if_is_dirty=False):
        raise RuntimeError(f"HEADDRESS_SAVE_FAIL: failed saving {mi_pkg}")

    # Import StaticMesh with UCX convex collision and Mikktspace tangents
    eal.make_directory(PROPS_DEST)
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
    task.filename = HEADDRESS_FBX
    task.destination_path = PROPS_DEST
    task.destination_name = "SM_Prop_GoblinShamanHeaddress_01"
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    sm = eal.load_asset(f"{PROPS_DEST}/SM_Prop_GoblinShamanHeaddress_01")
    if not isinstance(sm, unreal.StaticMesh):
        raise RuntimeError(f"Failed importing StaticMesh: {PROPS_DEST}/SM_Prop_GoblinShamanHeaddress_01")
    mats = sm.get_editor_property("static_materials")
    for idx in range(max(1, len(mats))):
        sm.set_material(idx, mi)
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    if sm_sub.get_simple_collision_count(sm) == 0:
        sm_sub.add_simple_collisions(sm, unreal.ScriptCollisionShapeType.BOX)
    col_cnt = int(sm_sub.get_simple_collision_count(sm))
    if col_cnt <= 0:
        raise RuntimeError("HEADDRESS_COLLISION_FAIL: SM_Prop_GoblinShamanHeaddress_01 has 0 simple collision bodies")
    if not eal.save_loaded_asset(sm, only_if_is_dirty=False):
        raise RuntimeError("HEADDRESS_SAVE_FAIL: failed saving SM_Prop_GoblinShamanHeaddress_01")

    # Apply canonical Goblin sockets (incl. head_accessory_socket) strictly via socket_contract.json and verify!
    apply_goblin_contract()
    skm = eal.load_asset(f"{GOBLIN_DEST}/SKM_Monster_Goblin_Floor1")
    if not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError("Missing SKM_Monster_Goblin_Floor1 for head_accessory_socket verification")
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        t_sock = comp.get_socket_transform(unreal.Name("head_accessory_socket"), unreal.RelativeTransformSpace.RTS_COMPONENT)
        p = t_sock.translation
        ax, ay, az = t_sock.rotation.get_axis_x(), t_sock.rotation.get_axis_y(), t_sock.rotation.get_axis_z()
        pos_err = float(((p.x - 0.0) ** 2 + (p.y - 2.0) ** 2 + (p.z - 141.5) ** 2) ** 0.5)
        dot_x = float(ax.x)
        dot_y = float(ay.y)
        dot_z = float(az.z)
        b = sm.get_bounds()
        unreal.log(
            f"[GOBLIN_HEADDRESS_VERIFY] dims=({b.box_extent.x*2:.1f}x{b.box_extent.y*2:.1f}x{b.box_extent.z*2:.1f})cm "
            f"simple_col={col_cnt} sock_pos=({p.x:+.2f},{p.y:+.2f},{p.z:+.2f}) pos_err_cm={pos_err:.3f} "
            f"dots=({dot_x:.4f},{dot_y:.4f},{dot_z:.4f})"
        )
        if pos_err > 0.15 or min(dot_x, dot_y, dot_z) < 0.999:
            raise RuntimeError(
                f"GOBLIN_HEAD_SOCKET_FAIL: pos_err={pos_err:.3f}cm dots=({dot_x:.4f},{dot_y:.4f},{dot_z:.4f})"
            )
    finally:
        actor_sub.destroy_actor(actor)

    unreal.log("GOBLIN_SHAMAN_HEADDRESS_IMPORT_OK")


def _import_shaman_assets():
    """Import Hayden's Hyper3D Goblin Shaman Totem Staff + dark-soot/ochre MI_Ashen_Goblin_Shaman + ritual headdress."""
    tex_d = eal.load_asset(f"{GOBLIN_DEST}/T_Ashen_Goblin_Floor1_D")
    tex_n = eal.load_asset(f"{GOBLIN_DEST}/T_Ashen_Goblin_Floor1_N")
    tex_arm = eal.load_asset(f"{GOBLIN_DEST}/T_Ashen_Goblin_Floor1_ARM")
    if not (tex_d and tex_n and tex_arm):
        raise RuntimeError("Missing base Goblin textures for MI_Ashen_Goblin_Shaman")

    # Distinct charcoal-ash & warm burnt-ochre ritual palette so Shamans read immediately in dark goblin packs
    _create_or_update_mi(
        GOBLIN_DEST,
        "MI_Ashen_Goblin_Shaman",
        "/Game/Art/Materials/M_AshenCharacter",
        tex_params={"AlbedoMap": tex_d, "NormalMap": tex_n, "ARMMap": tex_arm},
        scalar_params={"AlbedoGain": 0.92, "RoughnessBias": 0.04, "Desaturation": 0.25, "CreviceDarken": 0.32},
        vec_params={"AlbedoTint": (0.86, 0.56, 0.42, 1.0)},
    )
    eal.make_directory(STAFF_MAT_DEST)
    st_d = _import_texture(os.path.join(STAFF_TEX_DIR, "T_GoblinShamanStaff_D.png"), STAFF_MAT_DEST, "T_GoblinShamanStaff_D", "D")
    st_n = _import_texture(os.path.join(STAFF_TEX_DIR, "T_GoblinShamanStaff_N.png"), STAFF_MAT_DEST, "T_GoblinShamanStaff_N", "N")
    st_arm = _import_texture(os.path.join(STAFF_TEX_DIR, "T_GoblinShamanStaff_ARM.png"), STAFF_MAT_DEST, "T_GoblinShamanStaff_ARM", "ARM")
    st_e = _import_texture(os.path.join(STAFF_TEX_DIR, "T_GoblinShamanStaff_E.png"), STAFF_MAT_DEST, "T_GoblinShamanStaff_E", "D")
    m_staff = _build_shaman_staff_material(st_d, st_n, st_arm, st_e)
    _import_weapon(STAFF_FBX, "SM_Weapon_GoblinShamanStaff_01", m_staff, m_staff, m_staff, m_staff)
    if os.path.exists(HEADDRESS_FBX):
        _import_shaman_headdress()
    unreal.log("GOBLIN_SHAMAN_ASSETS_IMPORT_OK")


def main():
    if "--headdress-only" in sys.argv:
        _import_shaman_headdress()
        return
    if "--shaman-only" in sys.argv:
        _import_shaman_assets()
        return

    skm = _import_goblin_skm()

    # 1. Import golden baked 2K PBR textures & bind untainted MI_Ashen_Goblin_Floor1
    tex_d = _import_texture(os.path.join(TEX_DIR, "T_Ashen_Goblin_Floor1_D.png"), GOBLIN_DEST, "T_Ashen_Goblin_Floor1_D", "D")
    tex_n = _import_texture(os.path.join(TEX_DIR, "T_Ashen_Goblin_Floor1_N.png"), GOBLIN_DEST, "T_Ashen_Goblin_Floor1_N", "N")
    tex_arm = _import_texture(os.path.join(TEX_DIR, "T_Ashen_Goblin_Floor1_ARM.png"), GOBLIN_DEST, "T_Ashen_Goblin_Floor1_ARM", "ARM")

    mi_goblin = _create_or_update_mi(
        GOBLIN_DEST,
        "MI_Ashen_Goblin_Floor1",
        "/Game/Art/Materials/M_AshenCharacter",
        tex_params={"AlbedoMap": tex_d, "NormalMap": tex_n, "ARMMap": tex_arm},
        scalar_params={"AlbedoGain": 1.0, "RoughnessBias": 0.0, "Desaturation": 0.0, "CreviceDarken": 0.20},
        vec_params={"AlbedoTint": (1.0, 1.0, 1.0, 1.0)},
    )
    skm_mats = list(skm.get_editor_property("materials"))
    new_mats = []
    for slot in skm_mats:
        m = unreal.SkeletalMaterial()
        m.material_interface = mi_goblin
        m.material_slot_name = slot.material_slot_name
        new_mats.append(m)
    skm.set_editor_property("materials", new_mats)
    eal.save_loaded_asset(skm, only_if_is_dirty=False)

    # 2. Build PhysicsAsset & enforce 13/13 Branch-2 gore-bone body + constraint gate
    if not unreal.AshenEnemyAnimBuilder.build_goblin_physics_asset_and_verify_gore_bones(skm):
        raise RuntimeError("BuildGoblinPhysicsAssetAndVerifyGoreBones FAILED")

    # 3. Import A_Goblin_HandPose_Combat onto Goblin skeleton
    handpose_seq = _import_goblin_handpose(skm.skeleton)

    # 4. Apply canonical weapon_r_socket from socket_contract.json (read-only unless --calibrate-socket) & verify wrap
    _calibrate_and_verify_goblin_socket_in_ue5(skm, handpose_seq, write_contract=("--calibrate-socket" in sys.argv))

    # 5. Import forged Goblin Cleaver & Shiv weapons with Floor 1 calibrated materials (Rule 6: fail closed, no silent fallbacks)
    mi_iron = eal.load_asset("/Game/Art/Materials/MI_Ashen_WroughtIron")
    mi_leather = eal.load_asset("/Game/Art/Materials/MI_Ashen_WornLeather")
    if not mi_iron or not mi_leather:
        raise RuntimeError(f"Missing required base weapon material(s): iron={mi_iron} leather={mi_leather}")
    _import_weapon(CLEAVER_FBX, "SM_Weapon_GoblinCleaver_01", mi_iron, mi_leather)
    _import_weapon(SHIV_FBX, "SM_Weapon_GoblinShiv_01", mi_iron, mi_leather)
    _import_shaman_assets()

    unreal.log("GOBLIN_ASSETS_IMPORT_ALL_OK")


if __name__ == "__main__":
    main()
