"""
UE 5.9 Native IKRig Auto-Retargeting Pipeline: Mixamo Pro Sword & Shield -> Canonical UE5 Manny (SK_Mannequin).
Imports X Bot + curated 1H Sword & Shield optical mocap clips, builds IK_Mixamo_XBot, IK_UE5_Manny,
RTG_Mixamo_To_Manny using UE 5.9 native auto-retarget + auto-align, retargets all clips onto SK_Mannequin,
and installs exact weapon_r_socket (hand_r) and shield_l_socket (lowerarm_l) onto SK_Mannequin.
"""
import json
import math
import os
import unreal

MIXAMO_DIR = r"e:\AshenSpire\ArtSource\Motion\mixamo_sword_shield"
SRC_PKG = "/Game/Art/Motion/MixamoSource"
SRC_ANIM_PKG = f"{SRC_PKG}/Anims"
RIG_PKG = "/Game/Art/Characters/Mannequins/Rigs"
OUT_ANIM_PKG = "/Game/Art/Animations/Manny_SwordShield"
MANNY_MESH_PATH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"
MANNY_SKEL_PATH = "/Game/Characters/Mannequins/Meshes/SK_Mannequin.SK_Mannequin"

CLIPS = [
    ("MX_Idle_01", "sword and shield idle.fbx"),
    ("MX_Idle_02", "sword and shield idle (2).fbx"),
    ("MX_Idle_03", "sword and shield idle (3).fbx"),
    ("MX_Idle_04", "sword and shield idle (4).fbx"),
    ("MX_Walk_01", "sword and shield walk.fbx"),
    ("MX_Walk_02", "sword and shield walk (2).fbx"),
    ("MX_Run_01", "sword and shield run.fbx"),
    ("MX_Strafe_01", "sword and shield strafe.fbx"),
    ("MX_Slash_01", "sword and shield slash.fbx"),
    ("MX_Slash_02", "sword and shield slash (2).fbx"),
    ("MX_Slash_03", "sword and shield slash (3).fbx"),
    ("MX_Slash_04", "sword and shield slash (4).fbx"),
    ("MX_Slash_05", "sword and shield slash (5).fbx"),
    ("MX_Attack_01", "sword and shield attack.fbx"),
    ("MX_Attack_02", "sword and shield attack (2).fbx"),
    ("MX_Attack_03", "sword and shield attack (3).fbx"),
    ("MX_Attack_04", "sword and shield attack (4).fbx"),
    ("MX_BlockIdle", "sword and shield block idle.fbx"),
    ("MX_Block_01", "sword and shield block.fbx"),
    ("MX_Impact_01", "sword and shield impact.fbx"),
    ("MX_Impact_02", "sword and shield impact (2).fbx"),
    ("MX_Impact_03", "sword and shield impact (3).fbx"),
    ("MX_Cast_01", "sword and shield casting.fbx"),
    ("MX_Death_01", "sword and shield death.fbx"),
]

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
report = {"steps": [], "retargeted": []}


def ensure_xbot():
    xbot_mesh_path = f"{SRC_PKG}/X_Bot.X_Bot"
    if eal.does_asset_exist(xbot_mesh_path):
        skm = unreal.load_asset(xbot_mesh_path)
        if skm:
            return skm

    fbx_path = os.path.join(MIXAMO_DIR, "X Bot.fbx")
    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = SRC_PKG
    task.destination_name = "X_Bot"
    task.automated = True
    task.replace_existing = True
    task.save = True

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_animations = False
    opts.import_materials = False
    opts.import_textures = False
    opts.create_physics_asset = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.skeletal_mesh_import_data.import_mesh_lods = False
    opts.skeletal_mesh_import_data.convert_scene = True
    opts.skeletal_mesh_import_data.force_front_x_axis = False
    task.options = opts

    asset_tools.import_asset_tasks([task])
    skm = unreal.load_asset(xbot_mesh_path)
    if not skm:
        # fallback find first SkeletalMesh in SRC_PKG
        for p in eal.list_assets(SRC_PKG, recursive=False):
            a = unreal.load_asset(p)
            if isinstance(a, unreal.SkeletalMesh):
                skm = a
                break
    return skm


def import_mixamo_anims(xbot_skel):
    imported = []
    tasks = []
    expected_paths = []
    for asset_name, fname in CLIPS:
        fbx_path = os.path.join(MIXAMO_DIR, fname)
        if not os.path.exists(fbx_path):
            report["steps"].append(f"MISSING_FBX: {fname}")
            continue
        dst_obj = f"{SRC_ANIM_PKG}/{asset_name}.{asset_name}"
        if eal.does_asset_exist(dst_obj):
            a = unreal.load_asset(dst_obj)
            if a:
                imported.append(a)
                continue

        task = unreal.AssetImportTask()
        task.filename = fbx_path
        task.destination_path = SRC_ANIM_PKG
        task.destination_name = asset_name
        task.automated = True
        task.replace_existing = True
        task.save = True

        opts = unreal.FbxImportUI()
        opts.import_mesh = False
        opts.import_as_skeletal = True
        opts.import_animations = True
        opts.import_materials = False
        opts.import_textures = False
        opts.skeleton = xbot_skel
        opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        an_data = opts.anim_sequence_import_data
        for prop, val in (
            ("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME),
            ("import_meshes_in_bone_hierarchy", False),
            ("convert_scene", True),
            ("force_front_x_axis", False),
            ("remove_redundant_keys", False),
            ("use_default_sample_rate", False),
            ("custom_sample_rate", 60),
        ):
            try:
                an_data.set_editor_property(prop, val)
            except Exception:
                pass
        task.options = opts

        tasks.append(task)
        expected_paths.append(dst_obj)

    if tasks:
        asset_tools.import_asset_tasks(tasks)
        for p in expected_paths:
            a = unreal.load_asset(p)
            if a:
                imported.append(a)
    return imported


def create_auto_ikrig(name, skm):
    path = f"{RIG_PKG}/{name}.{name}"
    rig = unreal.load_asset(path)
    if not rig:
        rig = asset_tools.create_asset(name, RIG_PKG, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    ctrl.set_skeletal_mesh(skm)
    ok = ctrl.apply_auto_generated_retarget_definition()
    chains = [str(c.chain_name) for c in ctrl.get_retarget_chains()]
    eal.save_asset(path, only_if_is_dirty=False)
    report["steps"].append(f"IKRig {name}: auto={ok}, root={ctrl.get_retarget_root()}, chains={len(chains)}")
    return rig, chains


def create_retargeter(src_rig, dst_rig):
    name = "RTG_Mixamo_To_Manny"
    pkg_path = f"{RIG_PKG}/{name}"
    obj_path = f"{pkg_path}.{name}"
    rtg = unreal.load_asset(obj_path)
    if not rtg:
        rtg = asset_tools.create_asset(name, RIG_PKG, unreal.IKRetargeter, unreal.IKRetargetFactory())
    ctrl = unreal.IKRetargeterController.get_controller(rtg)
    if hasattr(ctrl, "remove_all_ops"):
        ctrl.remove_all_ops()
    ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    ctrl.add_default_ops()
    ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    ctrl.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    # Align Target (Manny A-pose) to match Source (Mixamo T-pose) for clean shoulder & arm retargeting!
    ctrl.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)

    # Configure Root Motion op so Mixamo pelvis horizontal travel transfers cleanly onto Manny's 'root' bone!
    rm_configured = False
    for i in range(ctrl.get_num_retarget_ops()):
        oname = str(ctrl.get_op_name(i))
        if "Root Motion" in oname:
            op_ctrl = ctrl.get_op_controller(i)
            if op_ctrl and hasattr(op_ctrl, "get_settings"):
                s = op_ctrl.get_settings()
                rms_cur = s.get_editor_property("root_motion_source")
                rms_enum = type(rms_cur)
                rms_vals = [k for k in dir(rms_enum) if k.isupper()]
                rhs_cur = s.get_editor_property("root_height_source")
                rhs_enum = type(rhs_cur)
                rhs_vals = [k for k in dir(rhs_enum) if k.isupper()]
                report["steps"].append(f"RM_ENUMS rms={rms_vals} rhs={rhs_vals}")
                # Pick GENERATE_FROM_TARGET_PELVIS (or any GENERATE* enum value) + SNAP_TO_GROUND!
                gen_key = next((k for k in rms_vals if "PELVIS" in k or "GENERATE" in k), None)
                gnd_key = next((k for k in rhs_vals if "GROUND" in k or "SNAP" in k), None)
                if gen_key:
                    s.set_editor_property("root_motion_source", getattr(rms_enum, gen_key))
                if gnd_key:
                    s.set_editor_property("root_height_source", getattr(rhs_enum, gnd_key))
                for prop, val in (
                    ("target_root_bone", "root"),
                    ("target_pelvis_bone", "pelvis"),
                    ("rotate_with_pelvis", False),
                    ("maintain_offset_from_pelvis", True),
                ):
                    try:
                        s.set_editor_property(prop, val)
                    except Exception as e:
                        report["steps"].append(f"RM_PROP_WARN {prop}: {e}")
                op_ctrl.set_settings(s)
                rm_configured = True
                break

    eal.save_asset(obj_path, only_if_is_dirty=False)
    report["steps"].append(f"RTG {name}: ops={ctrl.get_num_retarget_ops()}, aligned=TARGET, rm_gen={rm_configured}")
    return rtg


def install_manny_weapon_sockets(manny_skm):
    """Install permanent weapon_r_socket (hand_r) and shield_l_socket (lowerarm_l) via C++ AshenPillar2AssetBuilder."""
    ang = math.radians(22.0)
    ca, sa = math.cos(ang), math.sin(ang)
    wep_rot = unreal.MathLibrary.make_rotation_from_axes(
        unreal.Vector(-ca, 0.0, -sa),
        unreal.Vector(0.0, -1.0, 0.0),
        unreal.Vector(-sa, 0.0, ca),
    )
    sh_rot = unreal.MathLibrary.make_rotation_from_axes(
        unreal.Vector(1.0, 0.0, 0.0),
        unreal.Vector(0.0, 0.0, -1.0),
        unreal.Vector(0.0, 1.0, 0.0),
    )
    ok_w = unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
        manny_skm, "weapon_r_socket", "hand_r",
        unreal.Vector(-8.2, 2.2, 0.2), wep_rot, unreal.Vector(1.0, 1.0, 1.0),
    )
    ok_s = unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
        manny_skm, "shield_l_socket", "lowerarm_l",
        unreal.Vector(12.5, 0.0, 7.5), sh_rot, unreal.Vector(1.0, 1.0, 1.0),
    )
    eal.save_asset(MANNY_MESH_PATH, only_if_is_dirty=False)
    eal.save_asset(MANNY_SKEL_PATH, only_if_is_dirty=False)
    report["steps"].append(f"Permanent SK_Mannequin sockets: weapon_r_socket={ok_w}, shield_l_socket={ok_s}")


# --- MAIN ---
manny_skm = unreal.load_asset(MANNY_MESH_PATH)
assert manny_skm, f"Failed to load {MANNY_MESH_PATH}"

xbot_skm = ensure_xbot()
assert xbot_skm, "Failed to import X Bot.fbx!"
xbot_skel = xbot_skm.get_editor_property("skeleton")
report["steps"].append(f"XBot loaded: {xbot_skm.get_path_name()}")

src_anims = import_mixamo_anims(xbot_skel)
report["steps"].append(f"Imported Mixamo anims: {len(src_anims)}")

src_rig, src_chains = create_auto_ikrig("IK_Mixamo_XBot", xbot_skm)
dst_rig, dst_chains = create_auto_ikrig("IK_UE5_Manny", manny_skm)
rtg = create_retargeter(src_rig, dst_rig)

# Batch retarget all Mixamo clips onto UE5 Manny!
asset_datas = [eal.find_asset_data(a.get_path_name()) for a in src_anims]
retargeted_datas = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
    assets_to_retarget=asset_datas,
    source_mesh=xbot_skm,
    target_mesh=manny_skm,
    ik_retarget_asset=rtg,
    search="MX_",
    replace="A_Manny_",
    prefix="",
    suffix="",
    target_path=OUT_ANIM_PKG,
    use_source_path=False,
    include_referenced_assets=False,
    overwrite_existing_files=True,
)

root_lock_clips = {"A_Manny_Walk_01", "A_Manny_Walk_02", "A_Manny_Run_01", "A_Manny_Strafe_01", "A_Manny_Idle_01", "A_Manny_Idle_02", "A_Manny_Idle_03", "A_Manny_Idle_04", "A_Manny_BlockIdle"}
root_motion_clips = {"A_Manny_Slash_01", "A_Manny_Slash_03", "A_Manny_Slash_05", "A_Manny_Attack_04"}

for ad in retargeted_datas:
    anim = ad.get_asset()
    if isinstance(anim, unreal.AnimSequence):
        aname = anim.get_name()
        dur = float(anim.get_play_length())
        nframes = int(anim.get_number_of_sampled_keys()) if hasattr(anim, "get_number_of_sampled_keys") else 0
        want_lock = aname in root_lock_clips
        want_rm = aname in root_motion_clips
        try:
            anim.set_editor_property("force_root_lock", want_lock)
            anim.set_editor_property("enable_root_motion", want_rm)
        except Exception as e:
            report["steps"].append(f"FLAG_WARN {aname}: {e}")
        eal.save_asset(anim.get_path_name(), only_if_is_dirty=False)
        report["retargeted"].append({
            "name": aname,
            "path": anim.get_path_name(),
            "duration_s": round(dur, 3),
            "keys": nframes,
            "force_root_lock": want_lock,
            "enable_root_motion": want_rm,
        })

install_manny_weapon_sockets(manny_skm)

out_json = r"e:\AshenSpire\Saved\QA\Phase2C\mixamo_manny_retarget_report.json"
os.makedirs(os.path.dirname(out_json), exist_ok=True)
with open(out_json, "w", encoding="utf-8") as f:
    json.dump(report, f, indent=2)
print("RETARGET_DONE:", len(report["retargeted"]), "clips ->", out_json)
