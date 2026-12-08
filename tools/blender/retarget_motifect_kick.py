"""Retarget Motifect Combat front_kick.fbx onto MHC_JohnAshenSpire_Body (left-leg teep, 0.767s @ 30fps).

Source: ArtSource/Motion/Fab/Motifect/Combat/front_kick.fbx (frames 24..47, real optical mocap front kick).
Mirrors the mocap right-leg kick cleanly onto John's left leg (thigh_l -> calf_l -> foot_l) so the right
sword hand stays balanced in guard, clamps horizontal root/pelvis travel so 1P body never slides off the
capsule, preserves Hayden's approved right-hand sword grip, and exports FBX ready for UE 5.9 import.

Usage:
  blender --background --python-exit-code 1 --python tools/blender/retarget_motifect_kick.py
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_1p_avenue_a as A  # noqa: E402

MOTIFECT_KICK_FBX = A.REPO_ROOT / "ArtSource" / "Motion" / "Fab" / "Motifect" / "Combat" / "front_kick.fbx"
OUT_FBX = A.REPO_ROOT / "ArtSource" / "Exports" / "Anims" / "Fab1P" / "A_John_1P_Kick.fbx"
REPORT_JSON = A.REPO_ROOT / "Saved" / "QA" / "Exouch1P" / "motifect_kick_retarget.json"

SRC_START_FRAME = 28
SRC_END_FRAME = 51  # 24 frames @ 30 fps = 0.767 s; peak at frame 37 -> out frame 9 (u=0.39, inside Kick Active window!)
Z_VECTOR_SCALE = 1.0  # True Motifect mocap limb directions (no distortion)


def _sample_motifect_kick() -> list[dict]:
    if not MOTIFECT_KICK_FBX.is_file():
        raise FileNotFoundError(f"Missing Motifect front_kick.fbx: {MOTIFECT_KICK_FBX}")

    obj0 = {o.name for o in bpy.data.objects}
    act0 = {a.name for a in bpy.data.actions}
    bpy.ops.import_scene.fbx(filepath=str(MOTIFECT_KICK_FBX), use_anim=True, ignore_leaf_bones=True)
    new_objs = [o for o in bpy.data.objects if o.name not in obj0]
    src = next((o for o in new_objs if o.type == "ARMATURE"), None)
    if src is None or not src.animation_data or not src.animation_data.action:
        raise RuntimeError("Motifect front_kick.fbx imported without animated armature")

    req = ["Spine1", "Chest", "LeftLeg", "LeftShin", "LeftFoot", "RightLeg", "RightShin", "RightFoot", "RightToeBase"]
    missing = [b for b in req if b not in src.pose.bones]
    if missing:
        raise RuntimeError(f"Motifect front_kick.fbx missing expected bones: {missing}")

    scn = bpy.context.scene
    raw = []
    for f in range(SRC_START_FRAME, SRC_END_FRAME + 1):
        scn.frame_set(f)
        bpy.context.view_layer.update()
        entry = {}
        for b in req:
            pb = src.pose.bones[b]
            entry[b] = (src.matrix_world @ pb.head).copy()
        entry["RightFootTail"] = (src.matrix_world @ src.pose.bones["RightFoot"].tail).copy()
        entry["LeftFootTail"] = (src.matrix_world @ src.pose.bones["LeftFoot"].tail).copy()
        raw.append(entry)

    # Align the ACTUAL peak kick extension vector (Chest -> RightFoot at peak Z) straight along -Y (John's aim),
    # NOT the averaged bladed martial-arts hip line (which skewed the kick ~20 deg front-left!).
    peak_i = max(range(len(raw)), key=lambda idx: raw[idx]["RightFoot"].z)
    kick_dir = raw[peak_i]["RightFoot"] - raw[peak_i]["Chest"]
    kick_dir.z = 0.0
    if kick_dir.length < 1e-4:
        side = raw[0]["LeftLeg"] - raw[0]["RightLeg"]
        side.z = 0.0
        kick_dir = side.cross(Vector((0.0, 0.0, 1.0)))
    phi = math.atan2(kick_dir.y, kick_dir.x)
    rot_z = Matrix.Rotation(-math.pi / 2.0 - phi, 3, "Z")

    hip0 = (raw[0]["LeftLeg"] + raw[0]["RightLeg"]) * 0.5
    hip0.z = 0.0

    # Mirror across X (X -> -X) so the mocap right-leg front kick becomes a crisp left-leg front kick!
    frames = []
    for r in raw:
        c = {}
        for k, v in r.items():
            p = rot_z @ (v - hip0)
            c[k] = Vector((-p.x, p.y, p.z))
        # After X-mirror: original RightLeg/RightShin/RightFoot/RightToeBase -> kicking LEFT leg!
        frames.append({
            "hips": (c["LeftLeg"] + c["RightLeg"]) * 0.5,
            "spine": c["Spine1"],
            "chest": c["Chest"],
            "kick_hip": c["RightLeg"],
            "kick_knee": c["RightShin"],
            "kick_foot": c["RightFoot"],
            "kick_toe": c["RightToeBase"],
            "plant_hip": c["LeftLeg"],
            "plant_knee": c["LeftShin"],
            "plant_foot": c["LeftFoot"],
        })

    # Clean up temporary Motifect import objects & actions
    for o in new_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    for a in list(bpy.data.actions):
        if a.name not in act0:
            bpy.data.actions.remove(a, do_unlink=True)

    return frames


def _aim_bone_world_dir(arm, bone_name: str, child_bone_name: str, target_dir: Vector, blend: float = 1.0) -> None:
    pb = arm.pose.bones[bone_name]
    cb = arm.pose.bones[child_bone_name]
    bpy.context.view_layer.update()
    head_w = arm.matrix_world @ pb.head
    child_w = arm.matrix_world @ cb.head
    cur_dir = (child_w - head_w).normalized()
    want_dir = target_dir.normalized()
    if cur_dir.length < 1e-6 or want_dir.length < 1e-6:
        return
    dq_w = cur_dir.rotation_difference(want_dir)
    if blend < 1.0:
        dq_w = Quaternion((1.0, 0.0, 0.0, 0.0)).slerp(dq_w, blend)
    A.apply_world_rot_delta(arm, bone_name, dq_w.to_matrix())


def main() -> None:
    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    arm = bpy.data.objects["John_Body_root"]
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    A.reset_armature(arm)

    frames = _sample_motifect_kick()
    n_frames = len(frames)

    # Use calibrated Z_VECTOR_SCALE so peak boot lands cleanly in 1.24-1.34 m on 6'4" John without hip over-rotation
    scale_z = Z_VECTOR_SCALE

    r_quats, l_quats = A.load_finger_poses()

    act = bpy.data.actions.new(name="A_John_1P_Kick")
    arm.animation_data_create()
    arm.animation_data.action = act

    scn = bpy.context.scene
    scn.render.fps = A.FPS
    scn.frame_start = 0
    scn.frame_end = n_frames - 1

    # Capture neutral standing base pose (arms stay in clean neutral guard, right fingers hold sword grip)
    A.apply_finger_poses(arm, r_quats, l_quats)
    bpy.context.view_layer.update()
    guard_quats = {pb.name: pb.rotation_quaternion.copy().normalized() for pb in arm.pose.bones}
    guard_pelvis_loc = arm.pose.bones["pelvis"].location.copy()

    # Measure John's rest torso lean from pelvis -> spine_03
    hip0 = frames[0]["hips"]
    chest0 = frames[0]["chest"]
    rest_torso_dir = (chest0 - hip0).normalized()

    foot_z_trace = []
    foot_x_trace = []
    thigh_deg_trace = []

    # Measure John's left hip X offset (+X = left in Blender) so the left-leg kick adducts slightly toward
    # centerline X=0 (dead center crosshair) instead of firing 10+ cm left of aim!
    hip_l_x = float((arm.matrix_world @ arm.pose.bones["thigh_l"].head).x)
    # Approximate horizontal kick reach (~0.75m) -> inward yaw angle bringing foot_l from +hip_l_x to X~0.00m
    center_adduct_rad = math.atan2(hip_l_x, 0.78)
    adduct_mat = Matrix.Rotation(-center_adduct_rad, 3, "Z")

    for i, fr in enumerate(frames):
        # Smooth envelope at start/end (3 frames in/out) so kick blends seamlessly from/to standing idle
        env_in = min(1.0, i / 3.0)
        env_out = min(1.0, (n_frames - 1 - i) / 4.0)
        env = A.smoothstep(min(env_in, env_out))

        # Reset to GuardIdle pose
        for pb in arm.pose.bones:
            pb.rotation_mode = "QUATERNION"
            pb.rotation_quaternion = guard_quats[pb.name].copy()
            pb.location = Vector((0.0, 0.0, 0.0))
        arm.pose.bones["pelvis"].location = guard_pelvis_loc.copy()

        # Subtle organic pelvis counter-drop & forward hip drive (clamped <= 7 cm XY so capsule stays locked!)
        dp = (fr["hips"] - hip0) * env
        pelv_pb = arm.pose.bones["pelvis"]
        pelv_shift_w = Vector((
            max(-0.04, min(0.04, dp.x * 0.45)),
            max(-0.07, min(0.04, dp.y * 0.55)),
            max(-0.05, min(0.04, dp.z * 0.65)),
        ))
        pelv_rest_inv = (arm.matrix_world.to_3x3() @ pelv_pb.bone.matrix_local.to_3x3()).inverted()
        pelv_pb.location = guard_pelvis_loc + (pelv_rest_inv @ pelv_shift_w)

        # Organic torso counter-lean from Motifect mocap (scaled gently so 1P arms stay composed)
        cur_torso = (fr["chest"] - fr["hips"]).normalized()
        torso_dq = rest_torso_dir.rotation_difference(cur_torso)
        torso_part = Quaternion((1.0, 0.0, 0.0, 0.0)).slerp(torso_dq, 0.45 * env)
        A.apply_world_rot_delta(arm, "spine_01", torso_part.to_matrix())
        A.apply_world_rot_delta(arm, "spine_02", torso_part.to_matrix())

        # Kicking LEFT leg: aim thigh_l -> calf_l -> foot_l along centered Motifect kick vector (adducted to X~0 crosshair!)
        v_thigh = adduct_mat @ (fr["kick_knee"] - fr["kick_hip"])
        v_thigh = Vector((v_thigh.x, v_thigh.y, v_thigh.z * scale_z))
        v_calf = adduct_mat @ (fr["kick_foot"] - fr["kick_knee"])
        v_calf = Vector((v_calf.x, v_calf.y, v_calf.z * scale_z))
        v_foot = adduct_mat @ (fr["kick_toe"] - fr["kick_foot"])

        _aim_bone_world_dir(arm, "thigh_l", "calf_l", v_thigh, blend=env)
        _aim_bone_world_dir(arm, "calf_l", "foot_l", v_calf, blend=env)
        _aim_bone_world_dir(arm, "foot_l", "ball_l", v_foot, blend=env * 0.85)

        # Planted RIGHT leg: slight natural knee bend matching Motifect's planted stance
        v_pthigh = fr["plant_knee"] - fr["plant_hip"]
        v_pcalf = fr["plant_foot"] - fr["plant_knee"]
        _aim_bone_world_dir(arm, "thigh_r", "calf_r", v_pthigh, blend=env * 0.65)
        _aim_bone_world_dir(arm, "calf_r", "foot_r", v_pcalf, blend=env * 0.65)

        # Re-apply Hayden's approved right-hand sword grip & offhand pose
        A.apply_finger_poses(arm, r_quats, l_quats)
        bpy.context.view_layer.update()

        foot_w = arm.matrix_world @ arm.pose.bones["foot_l"].head
        fz = float(foot_w.z)
        fx = float(foot_w.x)
        dq_th = guard_quats["thigh_l"].inverted() @ arm.pose.bones["thigh_l"].rotation_quaternion
        th_deg = math.degrees(2.0 * math.acos(min(1.0, abs(dq_th.w))))
        foot_z_trace.append(round(fz, 3))
        foot_x_trace.append(round(fx, 3))
        thigh_deg_trace.append(round(th_deg, 1))

        A.key_all_bones(arm, i)

    OUT_FBX.parent.mkdir(parents=True, exist_ok=True)
    A.OUT_DIR = OUT_FBX.parent
    A.export_action_fbx(arm, "A_John_1P_Kick", 0, n_frames - 1)

    peak_z = max(foot_z_trace)
    peak_idx = foot_z_trace.index(peak_z)
    peak_x = foot_x_trace[peak_idx]
    peak_u = round(peak_idx / max(1, n_frames - 1), 3)
    max_thigh = max(thigh_deg_trace)
    report = {
        "source": str(MOTIFECT_KICK_FBX.relative_to(A.REPO_ROOT)),
        "out_fbx": str(OUT_FBX.relative_to(A.REPO_ROOT)),
        "frames": n_frames,
        "duration_s": round((n_frames - 1) / float(A.FPS), 4),
        "peak_foot_z_m": peak_z,
        "peak_foot_x_m": peak_x,
        "peak_frame": peak_idx,
        "peak_u": peak_u,
        "max_thigh_l_deg": max_thigh,
        "foot_z_trace": foot_z_trace,
        "foot_x_trace": foot_x_trace,
    }
    REPORT_JSON.parent.mkdir(parents=True, exist_ok=True)
    REPORT_JSON.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"MOTIFECT_KICK_RETARGET_OK peak_z={peak_z:.3f}m peak_x={peak_x:+.3f}m peak_frame={peak_idx} (u={peak_u}) max_thigh={max_thigh:.1f}deg")
    if max_thigh < 35.0 or peak_z < 0.85 or abs(peak_x) > 0.08:
        raise RuntimeError(f"Motifect kick retarget failed sanity gate: {report}")


if __name__ == "__main__":
    main()
