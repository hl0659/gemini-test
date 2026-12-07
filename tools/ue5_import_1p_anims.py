"""
Ashen Spire - import the A1.5 winning 1P combat animations (Blender) onto SK_Ashen_MetaHuman.

Source: ArtSource/Exports/Anims/A15_Winner/<name>.fbx (authored by tools/blender/author_1p_winner.py).
Target: /Game/Art/Animations/JohnAshenSpire/FirstPerson/<name>.

Fail-closed round-trip checks (raises on any failure):
  1. AnimSequence exists and targets /Game/MetaHumans/Common/SK_Ashen_MetaHuman.
  2. Play length matches expected clip duration within 0.05 s.
  3. Motion check: key effector bone actually moves across the clip (catches static-export bugs).
  4. Finger grip check: right-hand fingers at t=0 match step6_four_fingers_pressed within TOL_DEG.

Run headless:
  UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=tools/ue5_import_1p_anims.py -unattended -nop4 -nosplash -NullRHI
"""
import json
import math
import os
import sys
import unreal

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
POSES_JSON = os.path.join(REPO, "tools", "blender", "grip_reference_poses.json")
FBX_DIR = os.path.join(REPO, "ArtSource", "Exports", "Anims", "A15_Winner")
DEST = "/Game/Art/Animations/JohnAshenSpire/FirstPerson"
SKELETON = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"
RETARGET_SOURCE_MESH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body"
GRIP_REF_ANIM = "/Game/Art/Animations/JohnAshenSpire/HandPoses/A_John_Grip_ArmingSword"
FINGER_TOL_DEG = 1.0

# anim_name -> (expected_duration_sec, motion_check_bone, min_motion_deg)
CLIPS = {
    "A_John_1P_GuardIdle":     (2.000, "hand_r",     0.5),
    "A_John_1P_LightSlash_L1": (0.600, "upperarm_r", 25.0),
    "A_John_1P_Kick":          (0.767, "thigh_l",    35.0),
}

RIGHT_FINGER_PREFIXES = ("index_", "middle_", "ring_", "pinky_", "thumb_")


def _quat_angle_deg(w):
    return math.degrees(2.0 * math.acos(min(1.0, abs(w))))


def _import_one(anim_name, skeleton, retarget_mesh):
    fbx = os.path.join(FBX_DIR, anim_name + ".fbx")
    if not os.path.isfile(fbx):
        raise RuntimeError(f"missing FBX {fbx} (run tools/blender/author_1p_winner.py)")
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("skeleton", skeleton)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    ui.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
    ui.anim_sequence_import_data.set_editor_property("do_not_import_curve_with_zero", False)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", fbx)
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("destination_name", anim_name)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", ui)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    seq = unreal.load_asset(f"{DEST}/{anim_name}")
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(
            f"import produced no AnimSequence for {anim_name}: "
            f"{task.get_editor_property('imported_object_paths')}"
        )
    if seq.get_editor_property("skeleton") != skeleton:
        raise RuntimeError(f"{anim_name} imported onto {seq.get_editor_property('skeleton')}, not {SKELETON}")
    # Animations are authored directly on John's 6'4" rig (MHC_JohnAshenSpire_Body).
    # Without retarget_source_asset, UE's AnimationRelative / AnimationScaled modes on the shorter
    # SK_Ashen_MetaHuman base skeleton double-add John's height delta (+30 cm upward shift in 1P!).
    seq.set_editor_property("retarget_source_asset", retarget_mesh)
    if seq.get_editor_property("retarget_source_asset") != retarget_mesh:
        raise RuntimeError(f"{anim_name}: failed to set retarget_source_asset to {RETARGET_SOURCE_MESH}")
    unreal.EditorAssetLibrary.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


def _check_clip(seq, skeleton, expected_dur, motion_bone, min_motion_deg, grip_ref_pose, saved_grip_quats):
    dur = float(seq.get_play_length())
    errors = []
    if abs(dur - expected_dur) > 0.05:
        errors.append(f"duration {dur:.3f}s != expected {expected_dur:.3f}s")

    opts = unreal.AnimPoseEvaluationOptions()
    p0 = unreal.AnimPoseExtensions.get_anim_pose_at_time(seq, 0.0, opts)

    # Check motion on primary bone across 24 evenly spaced samples (+ anti-spin step gate on Kick leg!)
    q0 = unreal.AnimPoseExtensions.get_bone_pose(p0, unreal.Name(motion_bone), unreal.AnimPoseSpaces.LOCAL).rotation
    q_prev = q0
    max_delta_deg = 0.0
    max_step_deg = 0.0
    for i in range(1, 25):
        t = dur * (i / 24.0)
        pt = unreal.AnimPoseExtensions.get_anim_pose_at_time(seq, t, opts)
        qt = unreal.AnimPoseExtensions.get_bone_pose(pt, unreal.Name(motion_bone), unreal.AnimPoseSpaces.LOCAL).rotation
        dq = q0.inversed() * qt
        max_delta_deg = max(max_delta_deg, _quat_angle_deg(dq.w))
        dstep = q_prev.inversed() * qt
        max_step_deg = max(max_step_deg, _quat_angle_deg(dstep.w))
        q_prev = qt
    if max_delta_deg < min_motion_deg:
        errors.append(f"motion on {motion_bone} only {max_delta_deg:.2f} deg (< {min_motion_deg} deg)")
    if motion_bone == "thigh_l" and max_step_deg > 42.0:
        errors.append(f"anti-spin FAILED on thigh_l: max step {max_step_deg:.1f} deg (> 42 deg)")
    if motion_bone == "thigh_l" and max_delta_deg > 130.0:
        errors.append(f"hip over-rotation on thigh_l: {max_delta_deg:.1f} deg (> 130 deg)")

    # Check full 3D local rotation of every right-hand finger bone directly against Hayden-approved A_John_Grip_ArmingSword
    # (same UE bone axis convention, so wrong-direction bends fail immediately, not just magnitude!).
    worst_finger_err = 0.0
    bad_fingers = []
    for bname in saved_grip_quats:
        if not (bname.endswith("_r") and bname.startswith(RIGHT_FINGER_PREFIXES)):
            continue
        bn = unreal.Name(bname)
        q_want = unreal.AnimPoseExtensions.get_bone_pose(grip_ref_pose, bn, unreal.AnimPoseSpaces.LOCAL).rotation
        q_got = unreal.AnimPoseExtensions.get_bone_pose(p0, bn, unreal.AnimPoseSpaces.LOCAL).rotation
        err = _quat_angle_deg((q_want.inversed() * q_got).w)
        worst_finger_err = max(worst_finger_err, err)
        if err > FINGER_TOL_DEG:
            bad_fingers.append(f"{bname}: 3D rot err {err:.2f} deg")
    if bad_fingers:
        errors.append(f"finger 3D rotation mismatch vs A_John_Grip_ArmingSword: {bad_fingers[:6]}")

    return {
        "duration_s": round(dur, 4),
        "motion_bone": motion_bone,
        "max_motion_deg": round(max_delta_deg, 2),
        "max_step_deg": round(max_step_deg, 2),
        "worst_finger_3d_rot_err_deg": round(worst_finger_err, 3),
        "errors": errors,
    }


def import_1p_anims():
    skeleton = unreal.load_asset(SKELETON)
    if not skeleton:
        raise RuntimeError(f"cannot load {SKELETON}")
    retarget_mesh = unreal.load_asset(RETARGET_SOURCE_MESH)
    if not retarget_mesh:
        raise RuntimeError(f"cannot load {RETARGET_SOURCE_MESH}")
    grip_ref_seq = unreal.load_asset(GRIP_REF_ANIM)
    if not isinstance(grip_ref_seq, unreal.AnimSequence):
        raise RuntimeError(f"cannot load {GRIP_REF_ANIM}")
    grip_ref_pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(
        grip_ref_seq, 0.0, unreal.AnimPoseEvaluationOptions()
    )
    with open(POSES_JSON, encoding="utf-8") as f:
        saved_grip = json.load(f)["step6_four_fingers_pressed"]["bone_local_quat_wxyz"]

    report, failures = {}, []
    for anim_name, (exp_dur, mbone, min_deg) in CLIPS.items():
        seq = _import_one(anim_name, skeleton, retarget_mesh)
        info = _check_clip(seq, skeleton, exp_dur, mbone, min_deg, grip_ref_pose, saved_grip)
        report[anim_name] = info
        if info["errors"]:
            failures.append(anim_name)

    unreal.log(f"A15_1P_ANIM_IMPORT: {json.dumps(report)}")
    if failures:
        raise RuntimeError(f"1P anim import FAILED for {failures}: {json.dumps(report)}")
    return report


if __name__ == "__main__":
    try:
        import_1p_anims()
    except Exception as exc:
        unreal.log_error(f"A15_1P_ANIM_IMPORT_ERROR: {exc}")
        sys.exit(1)
