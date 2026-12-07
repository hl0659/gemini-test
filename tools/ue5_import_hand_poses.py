"""
Ashen Spire - import the Hayden-approved hand poses (Blender) as 1-pose AnimSequences on SK_Ashen_MetaHuman.

Source: ArtSource/Exports/Anims/<name>.fbx, written by tools/blender/export_grip_pose_fbx.py from
tools/blender/grip_reference_poses.json. Target: /Game/Art/Animations/JohnAshenSpire/HandPoses/<name>.
Read by UAshenAnimInstance::HandPoseAnims (hand pose layer).

Round-trip check (fails the run, raises): for every bone, the angle of its local rotation away from the
skeleton's reference pose must match Blender's angle (from the saved quaternion; identity for unposed
bones) within TOL_DEG. The angle does not depend on bone axis conventions, so a mangled import shows up.
Run in the editor:  exec(open(r"<repo>/tools/ue5_import_hand_poses.py").read()); result = import_hand_poses()
"""
import json
import math
import os
import unreal

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
POSES_JSON = os.path.join(REPO, "tools", "blender", "grip_reference_poses.json")
FBX_DIR = os.path.join(REPO, "ArtSource", "Exports", "Anims")
DEST = "/Game/Art/Animations/JohnAshenSpire/HandPoses"
SKELETON = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"
TOL_DEG = 0.5

# anim name -> saved pose name (same table as docs/ASSET_SOURCES.md)
HAND_POSES = {
    "A_John_Grip_ArmingSword": "step6_four_fingers_pressed",
    "A_John_Hand_OffhandReady": "offhand_ready_v2_relaxed10",
    "A_John_Hand_FistTight": "fist_tight_v1",
    "A_John_Hand_Relaxed": "relaxed_v1",
}


def _quat_angle_deg(w):
    return math.degrees(2.0 * math.acos(min(1.0, abs(w))))


def _import_one(anim_name, skeleton):
    fbx = os.path.join(FBX_DIR, anim_name + ".fbx")
    if not os.path.isfile(fbx):
        raise RuntimeError(f"missing FBX {fbx} (run tools/blender/export_grip_pose_fbx.py)")
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("skeleton", skeleton)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    ui.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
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
        raise RuntimeError(f"import produced no AnimSequence for {anim_name}: {task.get_editor_property('imported_object_paths')}")
    if seq.get_editor_property("skeleton") != skeleton:
        raise RuntimeError(f"{anim_name} imported onto {seq.get_editor_property('skeleton')}, not {SKELETON}")
    return seq


def _check_round_trip(seq, saved_quats, skeleton):
    ref = unreal.AnimPoseExtensions.get_reference_pose(skeleton)
    opts = unreal.AnimPoseEvaluationOptions()
    pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(seq, 0.0, opts)
    bones = unreal.AnimPoseExtensions.get_bone_names(ref)
    worst, bad = 0.0, []
    for b in bones:
        name = str(b)
        r = unreal.AnimPoseExtensions.get_ref_bone_pose(ref, b, unreal.AnimPoseSpaces.LOCAL).rotation
        p = unreal.AnimPoseExtensions.get_bone_pose(pose, b, unreal.AnimPoseSpaces.LOCAL).rotation
        d = r.inversed() * p
        ue_deg = _quat_angle_deg(d.w)
        want = _quat_angle_deg(saved_quats[name][0]) if name in saved_quats else 0.0
        err = abs(ue_deg - want)
        worst = max(worst, err)
        if err > TOL_DEG:
            bad.append(f"{name}: UE {ue_deg:.2f} deg vs Blender {want:.2f} deg")
    missing = [b for b in saved_quats if b not in {str(x) for x in bones}]
    return worst, bad, missing


def import_hand_poses():
    skeleton = unreal.load_asset(SKELETON)
    if not skeleton:
        raise RuntimeError(f"cannot load {SKELETON}")
    poses = json.load(open(POSES_JSON, encoding="utf-8"))
    report, failures = {}, []
    for anim_name, pose_name in HAND_POSES.items():
        seq = _import_one(anim_name, skeleton)
        worst, bad, missing = _check_round_trip(seq, poses[pose_name]["bone_local_quat_wxyz"], skeleton)
        report[anim_name] = {"pose": pose_name, "worst_angle_err_deg": round(worst, 3), "bad": bad[:8], "missing": missing}
        if bad or missing:
            failures.append(anim_name)
    unreal.log(f"HAND_POSE_IMPORT: {json.dumps(report)}")
    if failures:
        raise RuntimeError(f"hand pose round trip FAILED for {failures}: {json.dumps(report)}")
    return report
