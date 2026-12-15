#!/usr/bin/env python3
"""
Ashen Spire — Wave 1 #3 Rework: Grounded Feral Goblin Idle, 8-Dir Prowl Walk, 8-Dir Bounding Chase Run,
and 4 Root-Motion TurnInPlace Clips (Blender 5.2, Pure Headless)
-------------------------------------------------------------------------------------------------------
Authors all 21 Floor 1 Goblin locomotion clips directly on the canonical 54-bone UE 5.9 Goblin skeleton
(`tools/blender/rig_goblin_ue5.py::create_ue5_goblin_armature`) at exact 60 FPS, 1:1 cm scale, combining
Mira's organic weight drop, asymmetric torso counter-twist, and reaching feral off-hand claw with
Hayden's non-negotiable goblin rules and zero-slide grounded foot planting:

  1. A_Goblin_Idle (2.400 s, 144 intervals):
     Angled ~31 deg off-axis (never square-on), deep continuous ~38-40 deg forward predatory crouch,
     rock-solid planted feet (0.00 cm slide), restless predatory head glance, cleaver held clearly
     outward-forward (>= 12 cm surface clearance from right thigh).
  2. A_Goblin_Walk_{F,FL,FR,L,R,B,BL,BR} (0.5667 s, 34 intervals, ~1.76 strides/s):
     Readable feral prowl (~228 cm/s forward, matching Mira's unhurried cadence with zero hummingbird legs),
     deep knee-load weight drop, continuous ~37-41 deg forward crouch (no mid-stride straightening),
     organic ~18-22 deg asymmetric torso counter-twist, swinging cleaver clear of right thigh, reaching
     feral off-hand claw, <= 2.0 cm offline foot slide.
  3. A_Goblin_Run_{F,FL,FR,L,R,B,BL,BR} (0.4667 s, 28 intervals, ~2.14 strides/s):
     Predatory bounding feral lope (~360 cm/s forward) with coiled push-off, brief flight phase, deep
     impact knee-load, continuous ~38-42 deg forward crouch, organic ~20-24 deg counter-twist, swinging
     cleaver clear of right thigh, reaching off-hand claw (strictly bipedal, NO all-fours), <= 2.0 cm slide.
  4. A_Goblin_TurnInPlace_{L90,R90,L180,R180}:
     Crouched multi-step feral pivots authored from the exact angled A_Goblin_Idle pose with smooth root
     yaw root motion (+90/-90/+180/-180 deg in Blender +Z -> Left/Right/Left180/Right180 in UE5) and
     world-locked planted feet (0.00 cm stance slide).

Exports 60 FPS FBX clips to Saved/QA/GoblinLoco/fbx/ (or --out-dir) and writes full per-clip metrics
including exact `tools/anim_slop_metrics.py` grading. Zero paid spend; zero machine-specific paths.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_TOOLS = os.path.abspath(os.path.join(_TOOLS_BLENDER, ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)
if _TOOLS not in sys.path:
    sys.path.insert(0, _TOOLS)

import anim_slop_metrics as asm  # noqa: E402
from ashen_paths import repo_path  # noqa: E402
from lib.procedural_ik import (  # noqa: E402
    ankle_from_ball,
    basis_from_y_and_z_hint,
    build_biped_foot_trajectory,
    build_turn_foot_step,
    clamp,
    enforce_quat_continuity_and_key,
    load_socket_matrix_blender,
    orient_weapon_hand,
    pose_foot_and_ball,
    set_bone_local_euler,
    set_bone_world_loc_rot,
    set_bone_world_rot,
    set_root_world_yaw,
    smootherstep,
    solve_two_bone_ik,
)
from lib.ue5_fbx_export import (  # noqa: E402
    enforce_ue5_scene_units_and_fps,
    export_armature_action_fbx,
    select_only,
)
from rig_goblin_ue5 import apply_combat_hand_pose, clear_pose, create_ue5_goblin_armature  # noqa: E402

FPS = 60
OUT_FBX_DIR = repo_path("Saved", "QA", "GoblinLoco", "fbx")
SOCKET_CONTRACT = repo_path("tools", "pipeline", "socket_contract.json")
THRESHOLDS_PATH = repo_path("Config", "QA", "anim_slop_thresholds.json")

# Rest landmarks on canonical 1:1 cm Goblin armature (Front=-Y, Left=+X, Up=+Z)
REST_PELVIS = Vector((0.0, 1.2, 74.5))
REST_FOOT_Z = 9.5
REST_BALL_Z = 2.5
CLEAVER_LEN_CM = 45.0
THIGH_RADIUS_CM = 6.5

# Canonical angled Idle stance (angled ~31 deg off-axis: left foot/shoulder forward, right foot/cleaver back)
IDLE_BALL_L = Vector((17.0, -17.0, REST_BALL_Z))
IDLE_BALL_R = Vector((-21.0, 9.0, REST_BALL_Z))
IDLE_YAW_L = math.radians(20.0)
IDLE_YAW_R = math.radians(-30.0)


def _rot_z_vec(v: Vector, yaw_rad: float) -> Vector:
    if abs(yaw_rad) < 1e-8:
        return v.copy()
    return Matrix.Rotation(yaw_rad, 3, "Z") @ v


def _set_spine_and_head(
    arm_obj: bpy.types.Object,
    pelvis_pos: Vector,
    pelvis_euler_deg: tuple[float, float, float],
    spine_pitch_deg: float,
    spine_yaw_deg: float,
    spine_roll_deg: float,
    head_counter_pitch_deg: float,
    head_yaw_deg: float,
    head_roll_deg: float,
    root_yaw_rad: float = 0.0,
) -> None:
    """Pose root (with optional world yaw root motion), pelvis, spine_01..03, neck_01, head, and closed jaw."""
    set_root_world_yaw(arm_obj, root_yaw_rad)
    bpy.context.view_layer.update()

    r_pelvis_rest = arm_obj.data.bones["pelvis"].matrix_local.to_3x3()
    r_pelvis_delta = Euler(tuple(math.radians(a) for a in pelvis_euler_deg), "XYZ").to_matrix()
    r_pelvis_world = Matrix.Rotation(root_yaw_rad, 3, "Z") @ r_pelvis_rest @ r_pelvis_delta
    pelvis_world = _rot_z_vec(pelvis_pos, root_yaw_rad)
    set_bone_world_loc_rot(arm_obj, "pelvis", pelvis_world, r_pelvis_world)

    for bname, w in zip(("spine_01", "spine_02", "spine_03"), (0.30, 0.38, 0.32)):
        set_bone_local_euler(arm_obj, bname, (spine_pitch_deg * w, spine_yaw_deg * w, spine_roll_deg * w))

    set_bone_local_euler(arm_obj, "neck_01", (head_counter_pitch_deg * 0.50, head_yaw_deg * 0.45, head_roll_deg * 0.40))
    set_bone_local_euler(arm_obj, "head", (head_counter_pitch_deg * 0.50, head_yaw_deg * 0.55, head_roll_deg * 0.60))
    set_bone_local_euler(arm_obj, "jaw", (0.0, 0.0, 0.0))
    bpy.context.view_layer.update()


def _pose_arms(
    arm_obj: bpy.types.Object,
    r_socket_bl: Matrix,
    hand_r_world: Vector,
    elbow_r_pole: Vector,
    blade_tip_dir: Vector,
    blade_edge_hint: Vector,
    hand_l_world: Vector,
    elbow_l_pole: Vector,
    hand_l_fwd_dir: Vector,
    clav_r_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
    clav_l_deg: tuple[float, float, float] = (0.0, 0.0, 0.0),
    hand_l_palm_hint: Vector | None = None,
) -> tuple[float, float]:
    """Solve 2-bone IK for both Goblin arms and aim right cleaver hand + left feral claw."""
    set_bone_local_euler(arm_obj, "clavicle_r", clav_r_deg)
    set_bone_local_euler(arm_obj, "clavicle_l", clav_l_deg)
    bpy.context.view_layer.update()

    _, _, sr = solve_two_bone_ik(arm_obj, "upperarm_r", "lowerarm_r", hand_r_world, elbow_r_pole, z_sign=1.0)
    orient_weapon_hand(arm_obj, "hand_r", r_socket_bl, blade_tip_dir, blade_edge_hint)

    _, _, sl = solve_two_bone_ik(arm_obj, "upperarm_l", "lowerarm_l", hand_l_world, elbow_l_pole, z_sign=1.0)
    palm_hint = hand_l_palm_hint if hand_l_palm_hint is not None else Vector((-0.60, -0.55, -0.45))
    r_hl = basis_from_y_and_z_hint(hand_l_fwd_dir, palm_hint)
    set_bone_world_rot(arm_obj, "hand_l", r_hl)
    bpy.context.view_layer.update()
    return sr, sl


def _seg_seg_dist(p1: Vector, p2: Vector, q1: Vector, q2: Vector, steps: int = 12) -> float:
    pts1 = [p1.lerp(p2, i / float(steps)) for i in range(steps + 1)]
    pts2 = [q1.lerp(q2, i / float(steps)) for i in range(steps + 1)]
    return min((a - b).length for a in pts1 for b in pts2)


def _measure_action(
    arm_obj: bpy.types.Object,
    m_socket_bl: Matrix,
    rest_pos: np.ndarray,
    bnames: list[str],
    parents: list[int],
    clip_name: str,
    kind: str,
    is_loop: bool,
    intervals: int,
    th: dict,
    extra: dict,
) -> dict:
    """Measure exact anim_slop_metrics + hunch, chest yaw, head Z, cleaver clearance, and contact frames."""
    scene = bpy.context.scene
    n_frames = intervals + 1
    nb = len(bnames)
    pos = np.zeros((n_frames, nb, 3), dtype=np.float64)
    quat = np.zeros((n_frames, nb, 4), dtype=np.float64)

    pelvis_zs: list[float] = []
    head_zs: list[float] = []
    spine_pitches: list[float] = []
    chest_yaws: list[float] = []
    root_yaws: list[float] = []
    cleaver_bone_dists: list[float] = []
    cleaver_lat_gaps: list[float] = []
    hand_r_zs: list[float] = []
    hand_l_zs: list[float] = []

    m_arm = arm_obj.matrix_world
    root_rest_fwd = Vector((0.0, -1.0, 0.0))

    for f in range(n_frames):
        scene.frame_set(f)
        bpy.context.view_layer.update()
        for i, bn in enumerate(bnames):
            pb = arm_obj.pose.bones[bn]
            mw = m_arm @ pb.matrix
            p = mw.translation
            q = mw.to_quaternion().normalized()
            pos[f, i] = [p.x, p.y, p.z]
            quat[f, i] = [q.x, q.y, q.z, q.w]  # x, y, z, w for anim_slop_metrics

        pb_root = arm_obj.pose.bones["root"]
        pb_pel = arm_obj.pose.bones["pelvis"]
        pb_s3 = arm_obj.pose.bones["spine_03"]
        pb_head = arm_obj.pose.bones["head"]
        pb_hr = arm_obj.pose.bones["hand_r"]
        pb_hl = arm_obj.pose.bones["hand_l"]
        pb_tr = arm_obj.pose.bones["thigh_r"]

        # Root yaw in degrees (+ = turned Left from -Y toward +X)
        r_root = (m_arm @ pb_root.matrix).to_3x3()
        root_fwd = Vector((r_root[0][2], r_root[1][2], 0.0))
        root_yaw_rad = math.atan2(root_fwd.x, -root_fwd.y) if root_fwd.length > 1e-5 else 0.0
        root_yaws.append(math.degrees(root_yaw_rad))

        r_inv_root = Matrix.Rotation(-root_yaw_rad, 3, "Z")

        p_pel = m_arm @ pb_pel.head
        p_s3t = m_arm @ pb_s3.tail
        pelvis_zs.append(float(p_pel.z))
        head_zs.append(float((m_arm @ pb_head.head).z))
        hand_r_zs.append(float((m_arm @ pb_hr.head).z))
        hand_l_zs.append(float((m_arm @ pb_hl.head).z))

        # Torso forward pitch in root-heading space (atan2(-y, z) of pelvis.head -> spine_03.tail)
        torso_v = (r_inv_root @ (p_s3t - p_pel)).normalized()
        spine_pitches.append(math.degrees(math.atan2(-torso_v.y, torso_v.z)))

        # Chest yaw relative to root heading (+ = Left, - = Right)
        r_s3 = (m_arm @ pb_s3.matrix).to_3x3()
        fwd_s3_local = r_inv_root @ Vector((r_s3[0][2], r_s3[1][2], 0.0))
        if fwd_s3_local.length > 1e-5:
            fwd_s3_local.normalize()
            chest_yaws.append(math.degrees(math.atan2(fwd_s3_local.x, -fwd_s3_local.y)))
        else:
            chest_yaws.append(0.0)

        # Cleaver-to-right-thigh clearance (3D segment distance + horizontal outward gap in root space)
        m_weap = (m_arm @ pb_hr.matrix) @ m_socket_bl
        w_grip = m_weap.translation
        w_z = Vector((m_weap[0][2], m_weap[1][2], m_weap[2][2])).normalized()
        w_tip = w_grip + w_z * CLEAVER_LEN_CM
        t_hip = m_arm @ pb_tr.head
        t_knee = m_arm @ pb_tr.tail
        cleaver_bone_dists.append(_seg_seg_dist(w_grip, w_tip, t_hip, t_knee))

        # Outward (-X) gap between closest cleaver point and thigh centerline in root-heading space
        wg_l = r_inv_root @ (w_grip - p_pel)
        wt_l = r_inv_root @ (w_tip - p_pel)
        th_l = r_inv_root @ (t_hip - p_pel)
        tk_l = r_inv_root @ (t_knee - p_pel)
        min_lat = min(
            min(th_l.x, tk_l.x) - wg_l.x,
            min(th_l.x, tk_l.x) - wt_l.x,
            min(th_l.x, tk_l.x) - 0.5 * (wg_l.x + wt_l.x),
        )
        cleaver_lat_gaps.append(float(min_lat))

    # Exact anim_slop_metrics grading (foot_l/r and ball_l/r)
    local_q = asm.local_rotations(parents, quat)
    rot_res = asm.metric_rotation_snap(local_q, bnames, {}, th["rotation_snap"])
    seam_res = (
        asm.metric_loop_seam(pos, local_q, quat, bnames, th["loop_seam"])
        if is_loop and kind in th["loop_seam"]["kinds"]
        else None
    )

    limb_metrics = {}
    for gname, limbs in (("foot", ("foot_l", "foot_r")), ("ball", ("ball_l", "ball_r"))):
        h, xy, rz = {}, {}, {}
        for l in limbs:
            bi = bnames.index(l)
            rz[l] = float(rest_pos[bi, 2])
            h[l] = pos[:, bi, 2] - rz[l]
            xy[l] = pos[:, bi, :2]
        fc = asm.metric_foot_contact(h, kind, is_loop, th["foot_contact"], rz)
        fs = asm.metric_foot_slide(h, xy, kind, float(FPS), th["planted_foot_slide"])
        planted = {l: h[l] <= th["planted_foot_slide"]["planted_height_cm"] for l in limbs}
        gfit = asm.fit_ground_motion(xy, planted, float(FPS)) if kind in ("walk", "run") else np.zeros(3)
        spd = float(math.hypot(float(gfit[0]), float(gfit[1])))
        contact_spans = {}
        for l in limbs:
            idx = np.where(planted[l])[0].tolist()
            contact_spans[l] = idx
        limb_metrics[gname] = {
            "contact_verdict": fc["verdict"],
            "contact_cm": fc["value"],
            "slide_verdict": fs["verdict"],
            "slide_cm": fs["value"],
            "ground_speed_cms": round(spd, 2),
            "planted_frames": contact_spans,
        }

    # Unwrap root yaw delta accurately (handles +-180 deg)
    root_yaw_unwrapped = [root_yaws[0]]
    for y in root_yaws[1:]:
        prev = root_yaw_unwrapped[-1]
        dy = ((y - prev + 180.0) % 360.0) - 180.0
        root_yaw_unwrapped.append(prev + dy)

    min_bone_d = min(cleaver_bone_dists)
    surface_clear = min_bone_d - THIGH_RADIUS_CM

    def _span_starts(frames: list[int]) -> list[int]:
        if not frames:
            return []
        starts = [frames[0]]
        for a, b in zip(frames, frames[1:]):
            if b > a + 1:
                starts.append(b)
        return starts

    metrics = {
        "clip": clip_name,
        "kind": kind,
        "loop": is_loop,
        "intervals": intervals,
        "duration_s": round(intervals / float(FPS), 4),
        "foot_carried_speed_cms": limb_metrics["foot"]["ground_speed_cms"],
        "ball_carried_speed_cms": limb_metrics["ball"]["ground_speed_cms"],
        "foot_contact_cm": limb_metrics["foot"]["contact_cm"],
        "ball_contact_cm": limb_metrics["ball"]["contact_cm"],
        "foot_contact_verdict": limb_metrics["foot"]["contact_verdict"],
        "ball_contact_verdict": limb_metrics["ball"]["contact_verdict"],
        "foot_slide_cm": limb_metrics["foot"]["slide_cm"],
        "ball_slide_cm": limb_metrics["ball"]["slide_cm"],
        "foot_slide_verdict": limb_metrics["foot"]["slide_verdict"],
        "ball_slide_verdict": limb_metrics["ball"]["slide_verdict"],
        "rotation_snap_max_deg": rot_res["value"],
        "rotation_snap_verdict": rot_res["verdict"],
        "rotation_snap_detail": rot_res["detail"],
        "loop_seam_pos_cm": seam_res["value"] if seam_res else None,
        "loop_seam_verdict": seam_res["verdict"] if seam_res else "N/A",
        "spine_pitch_min_deg": round(min(spine_pitches), 2),
        "spine_pitch_max_deg": round(max(spine_pitches), 2),
        "spine_pitch_mean_deg": round(sum(spine_pitches) / len(spine_pitches), 2),
        "chest_yaw_min_deg": round(min(chest_yaws), 2),
        "chest_yaw_max_deg": round(max(chest_yaws), 2),
        "chest_yaw_mean_deg": round(sum(chest_yaws) / len(chest_yaws), 2),
        "chest_yaw_span_deg": round(max(chest_yaws) - min(chest_yaws), 2),
        "pelvis_z_min_cm": round(min(pelvis_zs), 2),
        "pelvis_z_max_cm": round(max(pelvis_zs), 2),
        "pelvis_z_range_cm": round(max(pelvis_zs) - min(pelvis_zs), 2),
        "head_z_min_cm": round(min(head_zs), 2),
        "head_z_max_cm": round(max(head_zs), 2),
        "min_hand_r_z_cm": round(min(hand_r_zs), 2),
        "min_hand_l_z_cm": round(min(hand_l_zs), 2),
        "cleaver_thigh_bone_min_cm": round(min_bone_d, 2),
        "cleaver_thigh_surface_clear_min_cm": round(surface_clear, 2),
        "cleaver_lateral_outward_min_cm": round(min(cleaver_lat_gaps), 2),
        "root_yaw_start_deg": round(root_yaw_unwrapped[0], 2),
        "root_yaw_end_deg": round(root_yaw_unwrapped[-1], 2),
        "root_yaw_delta_deg": round(root_yaw_unwrapped[-1] - root_yaw_unwrapped[0], 2),
        "foot_l_contact_starts": _span_starts(limb_metrics["ball"]["planted_frames"]["ball_l"]),
        "foot_r_contact_starts": _span_starts(limb_metrics["ball"]["planted_frames"]["ball_r"]),
    }
    metrics.update(extra)
    return metrics


def _export_measure_and_clear(
    arm_obj: bpy.types.Object,
    m_socket_bl: Matrix,
    rest_pos: np.ndarray,
    bnames: list[str],
    parents: list[int],
    th: dict,
    out_dir: Path,
    clip_name: str,
    kind: str,
    is_loop: bool,
    intervals: int,
    extra: dict,
) -> dict:
    metrics = _measure_action(
        arm_obj, m_socket_bl, rest_pos, bnames, parents, clip_name, kind, is_loop, intervals, th, extra
    )
    out_fbx = export_armature_action_fbx(out_dir / f"{clip_name}.fbx", arm_obj, 0, intervals, fps=FPS)
    act = arm_obj.animation_data.action
    arm_obj.animation_data.action = None
    if act is not None:
        bpy.data.actions.remove(act)
    metrics["fbx"] = str(out_fbx)
    print(
        f"[AUTHOR_OK] {clip_name:26s} f=0..{intervals:<3d} "
        f"spd={metrics['ball_carried_speed_cms']:5.1f}cm/s "
        f"slide(f/b)={metrics['foot_slide_cm']:.2f}/{metrics['ball_slide_cm']:.2f}cm "
        f"hunch={metrics['spine_pitch_min_deg']:.1f}..{metrics['spine_pitch_max_deg']:.1f}deg "
        f"yaw={metrics['chest_yaw_min_deg']:+.1f}..{metrics['chest_yaw_max_deg']:+.1f}deg "
        f"clvClear={metrics['cleaver_thigh_surface_clear_min_cm']:.1f}cm "
        f"headZ>={metrics['head_z_min_cm']:.1f} rootYaw={metrics['root_yaw_delta_deg']:+.1f}deg "
        f"snap={metrics['rotation_snap_verdict']}"
    )
    return metrics


def _idle_body_state(p: float) -> dict:
    """Canonical angled hunched A_Goblin_Idle upper-body & arm targets at cycle phase p in [0, 1).

    Reused verbatim at p=0.0 by all 4 TurnInPlace clips so Idle <-> TurnInPlace transitions are seamless.
    """
    w1 = 2.0 * math.pi * p
    w2 = 4.0 * math.pi * p
    breath = math.sin(w1)
    shift = math.sin(w1 - 0.60)
    micro = math.sin(w2 + 0.35)

    # Subtle restless feral glance in the second half of the idle cycle, returning smoothly to 0 at seam
    glance_env = math.sin(math.pi * clamp((p - 0.45) / 0.45, 0.0, 1.0)) ** 2 if 0.45 <= p <= 0.90 else 0.0
    glance_yaw = 6.5 * glance_env
    glance_roll = -3.8 * glance_env

    pelvis_pos = Vector((
        -1.2 + 2.0 * shift,
        -1.2 + 1.1 * math.cos(w1),
        56.4 + 1.8 * breath + 0.35 * micro,
    ))
    pelvis_euler = (24.0 + 1.1 * breath, -12.5 + 1.6 * shift, 2.0 * shift)
    spine_pitch = 32.5 + 1.8 * breath
    spine_yaw = -11.0 - 1.4 * shift  # projected world chest yaw ~ -31 deg (within 28-35 deg off-axis!)
    spine_roll = -1.6 * shift
    head_cpitch = -(pelvis_euler[0] + spine_pitch - 9.0)
    head_yaw = 24.5 + glance_yaw + 1.2 * math.sin(w1 + 0.8)
    head_roll = 2.4 * math.sin(w1 + 0.25) + glance_roll

    # Right cleaver arm coiled with athletic elbow bend, poised outward-forward CLEAR of right thigh (>= 12 cm clear)
    hand_r = Vector((
        -28.5 + 1.1 * shift,
        -22.5 - 1.6 * breath,
        69.5 + 2.0 * breath + 0.4 * micro,
    ))
    blade_tip = Vector((-0.26 + 0.04 * shift, -0.91, 0.24 + 0.05 * breath))
    blade_edge = Vector((-0.52, -0.45, -0.72))

    # Left feral claw poised forward at chest/rib height, clear of knees
    hand_l = Vector((
        25.5 + 1.3 * shift,
        -32.0 - 1.8 * math.sin(w1 + 0.35),
        72.0 + 2.0 * breath - 0.4 * micro,
    ))
    hand_l_dir = Vector((-0.18, -0.91, -0.32 + 0.05 * breath))

    return {
        "pelvis_pos": pelvis_pos,
        "pelvis_euler": pelvis_euler,
        "spine_pitch": spine_pitch,
        "spine_yaw": spine_yaw,
        "spine_roll": spine_roll,
        "head_cpitch": head_cpitch,
        "head_yaw": head_yaw,
        "head_roll": head_roll,
        "hand_r": hand_r,
        "elbow_r_pole": Vector((-0.68, 0.56, -0.48)),
        "blade_tip": blade_tip,
        "blade_edge": blade_edge,
        "hand_l": hand_l,
        "elbow_l_pole": Vector((0.64, 0.50, -0.58)),
        "hand_l_dir": hand_l_dir,
        "clav_r": (3.0, -4.0, -3.5),
        "clav_l": (4.0, 5.0, 3.0),
    }


def _author_idle(
    arm_obj: bpy.types.Object,
    m_socket_bl: Matrix,
    rest_pos: np.ndarray,
    bnames: list[str],
    parents: list[int],
    th: dict,
    out_dir: Path,
) -> dict:
    """Author A_Goblin_Idle: angled ~31 deg off-axis, deep predatory crouch, restless head glance, cleaver clear."""
    intervals = 144  # 2.400 s @ 60 FPS
    act = bpy.data.actions.new("A_Goblin_Idle")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    r_socket_bl = m_socket_bl.to_3x3()
    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0

    ankle_l = ankle_from_ball(IDLE_BALL_L, "l", IDLE_YAW_L, 0.0)
    ankle_r = ankle_from_ball(IDLE_BALL_R, "r", IDLE_YAW_R, 0.0)

    for f in range(intervals + 1):
        p = (f % intervals) / float(intervals)
        st = _idle_body_state(p)
        _set_spine_and_head(
            arm_obj,
            st["pelvis_pos"], st["pelvis_euler"],
            st["spine_pitch"], st["spine_yaw"], st["spine_roll"],
            st["head_cpitch"], st["head_yaw"], st["head_roll"],
            root_yaw_rad=0.0,
        )

        _, _, s_l = solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ankle_l, Vector((0.40, -1.0, 0.12)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "l", ankle_l, IDLE_BALL_L, IDLE_YAW_L, 0.0)
        _, _, s_r = solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ankle_r, Vector((-0.55, -0.85, 0.12)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "r", ankle_r, IDLE_BALL_R, IDLE_YAW_R, 0.0)
        max_stretch = max(max_stretch, s_l, s_r)

        _pose_arms(
            arm_obj, r_socket_bl,
            st["hand_r"], st["elbow_r_pole"], st["blade_tip"], st["blade_edge"],
            st["hand_l"], st["elbow_l_pole"], st["hand_l_dir"],
            clav_r_deg=st["clav_r"], clav_l_deg=st["clav_l"],
        )
        apply_combat_hand_pose(arm_obj)
        enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_measure_and_clear(
        arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir,
        "A_Goblin_Idle", "idle", True, intervals,
        {"target_speed_cms": 0.0, "max_leg_stretch": round(max_stretch, 3)},
    )


def _author_locomotion_clip(
    arm_obj: bpy.types.Object,
    m_socket_bl: Matrix,
    rest_pos: np.ndarray,
    bnames: list[str],
    parents: list[int],
    th: dict,
    out_dir: Path,
    clip_name: str,
    is_run: bool,
    dir_bl_xy: tuple[float, float],
    speed_cms: float,
) -> dict:
    """Author a grounded, Mira-weighted, deeply hunched 8-dir Prowl Walk or Bounding Chase Run clip."""
    intervals = 28 if is_run else 34
    cycle_s = intervals / float(FPS)
    duty = 0.32 if is_run else 0.44

    travel_dir = Vector((dir_bl_xy[0], dir_bl_xy[1], 0.0)).normalized()
    fwd_comp = -travel_dir.y
    lat_comp = travel_dir.x

    act = bpy.data.actions.new(clip_name)
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    r_socket_bl = m_socket_bl.to_3x3()
    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0

    # Stance width & foot arc parameters (crisp liftoff + exact ground velocity matching -> <= 1.2 cm slide!)
    stance_x = (15.5 if is_run else 15.0) + 2.2 * abs(lat_comp)
    stance_y_bias = (2.0 if is_run else 1.5) - 3.5 * fwd_comp
    swing_lift = (19.5 if is_run else 14.5) * (0.86 + 0.14 * abs(fwd_comp))
    # Keep foot flat during core stance and peel cleanly right at toe-off so both foot & ball stay <= 1.8 cm slide
    heel_peel = 1.6 if is_run else 1.2
    strike_heel_lift = 0.0

    for f in range(intervals + 1):
        p = (f % intervals) / float(intervals)
        w1 = 2.0 * math.pi * p
        w2 = 4.0 * math.pi * p

        # Mira-inspired phase-lagged weight drop (deepest knee-load ~5 frames AFTER foot plant!)
        load_pulse = math.cos(w2 - 1.35)
        counter_swing = math.cos(w1 - 0.58)
        arm_drive = math.cos(w1 - 0.65)
        arm_lag = math.sin(w1 - 0.65)

        if is_run:
            # Predatory bounding feral lope: deep coiled drop (51.5..60.2 cm), continuous 36-41.5 deg hunch!
            pelvis_z = 56.0 - 4.3 * load_pulse - 0.55 * math.sin(w1)
            pelvis_x = 3.2 * math.sin(w1 + 0.42)
            pelvis_y = -2.4 * fwd_comp + 2.4 * math.sin(w2 - 0.85) * fwd_comp
            pelvis_pitch = 23.2 + 0.8 * fwd_comp - 1.6 * math.cos(w2 - 1.10)
            pelvis_yaw = -3.8 + 7.2 * math.cos(w1 - 0.15) + 5.0 * lat_comp
            pelvis_roll = 4.8 * math.sin(w1 - 0.20)

            spine_pitch = 30.4 + 0.9 * fwd_comp + 2.3 * math.cos(w2 - 1.40)
            spine_yaw = -5.2 - 11.2 * counter_swing - 4.2 * lat_comp
            spine_roll = -5.8 * math.sin(w1 - 0.45)

            head_cpitch = -(pelvis_pitch + spine_pitch - 8.5)
            head_yaw = 8.5 + 4.8 * counter_swing - 1.2 * lat_comp
            head_roll = 2.2 * math.sin(w1 - 0.45)
        else:
            # Readable feral prowl (~227 cm/s): real knee-load drop (53.2..60.2 cm), continuous 35-40 deg hunch!
            pelvis_z = 56.8 - 3.4 * load_pulse - 0.45 * math.sin(w1)
            pelvis_x = 3.0 * math.sin(w1 + 0.45)
            pelvis_y = -1.5 * fwd_comp + 1.5 * math.sin(w2 - 0.85) * fwd_comp
            pelvis_pitch = 22.6 + 0.7 * fwd_comp - 1.4 * math.cos(w2 - 1.10)
            pelvis_yaw = -4.2 + 6.5 * math.cos(w1 - 0.15) + 4.5 * lat_comp
            pelvis_roll = 3.8 * math.sin(w1 - 0.20)

            spine_pitch = 29.8 + 0.8 * fwd_comp + 2.0 * math.cos(w2 - 1.40)
            spine_yaw = -5.4 - 10.2 * counter_swing - 3.8 * lat_comp
            spine_roll = -4.8 * math.sin(w1 - 0.45)

            head_cpitch = -(pelvis_pitch + spine_pitch - 8.5)
            head_yaw = 9.0 + 4.2 * counter_swing - 1.0 * lat_comp
            head_roll = 1.8 * math.sin(w1 - 0.45)

        pelvis_pos = Vector((pelvis_x, REST_PELVIS.y + pelvis_y, pelvis_z))
        _set_spine_and_head(
            arm_obj, pelvis_pos, (pelvis_pitch, pelvis_yaw, pelvis_roll),
            spine_pitch, spine_yaw, spine_roll,
            head_cpitch, head_yaw, head_roll,
            root_yaw_rad=0.0,
        )

        # Left plants at f=0 (p=0.0); Right plants at half-cycle (p=0.5)
        ank_l, ball_l, yaw_l, toe_l = build_biped_foot_trajectory(
            p, "l", speed_cms, cycle_s, duty, travel_dir,
            stance_x, stance_y_bias, swing_lift, heel_peel, strike_heel_lift, 13.0, is_run,
            peel_start=0.88, vel_match=1.00, swing_z_exp=2.25,
            swing_heel_kick=7.0 if is_run else 4.2,
        )
        ank_r, ball_r, yaw_r, toe_r = build_biped_foot_trajectory(
            p + 0.5, "r", speed_cms, cycle_s, duty, travel_dir,
            stance_x, stance_y_bias, swing_lift, heel_peel, strike_heel_lift, 13.0, is_run,
            peel_start=0.88, vel_match=1.00, swing_z_exp=2.25,
            swing_heel_kick=7.0 if is_run else 4.2,
        )

        _, _, s_l = solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ank_l, Vector((0.38, -1.0, 0.16)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "l", ank_l, ball_l, yaw_l, toe_l)
        _, _, s_r = solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ank_r, Vector((-0.38, -1.0, 0.16)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "r", ank_r, ball_r, yaw_r, toe_r)
        max_stretch = max(max_stretch, s_l, s_r)

        # Organic swinging arms: right cleaver abducted outward-forward (>= 12 cm clear of right thigh!),
        # left feral claw reaching aggressively forward out-of-phase (strictly bipedal, >= 54 cm above floor).
        drive_r = arm_drive       # +1 when left leg steps forward -> right arm swings forward
        drive_l = -arm_drive      # +1 when right leg steps forward -> left claw reaches forward

        if is_run:
            # Big bounding pendulum swing with natural bent elbow; cleaver stays 11-16 cm clear of right thigh!
            hand_r = Vector((
                -29.5 - 2.4 * drive_r - 1.2 * arm_lag,
                -21.5 - 11.5 * drive_r,
                69.0 + 5.0 * drive_r - 3.4 * load_pulse + 1.6 * arm_lag,
            ))
            blade_tip = Vector((
                -0.30 + 0.09 * drive_r,
                -0.91 - 0.03 * drive_r,
                0.16 + 0.16 * drive_r + 0.05 * arm_lag,
            ))
            blade_edge = Vector((-0.55, -0.42, -0.72))

            # Mira-inspired chest-height reaching feral off-hand claw, well clear of rising knees!
            hand_l = Vector((
                27.5 - 2.6 * drive_l + 2.0 * abs(lat_comp),
                -28.0 - 15.0 * drive_l,
                71.0 + 6.0 * drive_l - 3.6 * load_pulse - 1.5 * arm_lag,
            ))
            hl_dir = Vector((-0.24 - 0.07 * drive_l, -0.90 - 0.06 * drive_l, -0.26 + 0.18 * drive_l))
            clav_r = (5.0 + 3.0 * drive_r, -5.0 - 2.5 * drive_r, -4.0)
            clav_l = (6.0 + 3.5 * drive_l, 5.5 + 3.0 * drive_l, 3.5)
        else:
            # Readable prowl swing with natural bent elbow; cleaver stays 11-16 cm clear of right thigh!
            hand_r = Vector((
                -28.8 - 2.0 * drive_r - 1.0 * arm_lag,
                -21.5 - 9.0 * drive_r,
                70.5 + 3.8 * drive_r - 2.6 * load_pulse + 1.2 * arm_lag,
            ))
            blade_tip = Vector((
                -0.28 + 0.07 * drive_r,
                -0.91,
                0.18 + 0.13 * drive_r + 0.04 * arm_lag,
            ))
            blade_edge = Vector((-0.54, -0.44, -0.72))

            # Chest-height reaching feral off-hand claw, well clear of knees
            hand_l = Vector((
                27.0 - 2.2 * drive_l + 1.5 * abs(lat_comp),
                -28.5 - 12.0 * drive_l,
                72.0 + 4.8 * drive_l - 2.6 * load_pulse - 1.1 * arm_lag,
            ))
            hl_dir = Vector((-0.20 - 0.05 * drive_l, -0.92 - 0.05 * drive_l, -0.28 + 0.14 * drive_l))
            clav_r = (4.0 + 2.2 * drive_r, -4.5 - 2.0 * drive_r, -3.5)
            clav_l = (5.0 + 2.5 * drive_l, 5.0 + 2.5 * drive_l, 3.0)

        _pose_arms(
            arm_obj, r_socket_bl,
            hand_r, Vector((-0.68, 0.56, -0.48)), blade_tip, blade_edge,
            hand_l, Vector((0.64, 0.50, -0.58)), hl_dir,
            clav_r_deg=clav_r, clav_l_deg=clav_l,
        )
        apply_combat_hand_pose(arm_obj)
        enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_measure_and_clear(
        arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir,
        clip_name, "run" if is_run else "walk", True, intervals,
        {
            "target_speed_cms": round(speed_cms, 1),
            "strides_per_s": round(1.0 / cycle_s, 3),
            "stride_cm": round(speed_cms * cycle_s, 1),
            "duty": duty,
            "foot_l_down_frame": 0,
            "foot_r_down_frame": intervals // 2,
            "max_leg_stretch": round(max_stretch, 3),
        },
    )


def _author_turn_in_place(
    arm_obj: bpy.types.Object,
    m_socket_bl: Matrix,
    rest_pos: np.ndarray,
    bnames: list[str],
    parents: list[int],
    th: dict,
    out_dir: Path,
    clip_name: str,
    target_yaw_deg: float,
) -> dict:
    """Author a crouched feral TurnInPlace clip with root-bone yaw root motion and 0.00 cm planted world slide.

    `target_yaw_deg`: +90 (L90), -90 (R90), +180 (L180), -180 (R180) in Blender +Z (mirrors cleanly to UE5).
    Starts and ends at exact A_Goblin_Idle(p=0.0) rotated by 0 -> target_yaw_deg via `root`.
    """
    is_180 = abs(target_yaw_deg) > 120.0
    intervals = 44 if is_180 else 30
    turn_sign = 1.0 if target_yaw_deg > 0.0 else -1.0  # +1 = Left (+Z), -1 = Right (-Z)
    lead_side = "l" if turn_sign > 0.0 else "r"
    target_yaw_rad = math.radians(target_yaw_deg)

    act = bpy.data.actions.new(clip_name)
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    r_socket_bl = m_socket_bl.to_3x3()
    idle0 = _idle_body_state(0.0)
    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0

    def _foot_at_yaw(side: str, yaw_r: float) -> tuple[Vector, float]:
        if side == "l":
            return _rot_z_vec(IDLE_BALL_L, yaw_r), IDLE_YAW_L + yaw_r
        return _rot_z_vec(IDLE_BALL_R, yaw_r), IDLE_YAW_R + yaw_r

    # Build grounded world-space foot waypoints: planted feet NEVER slide (0.00 cm world drift!)
    p0_l, y0_l = _foot_at_yaw("l", 0.0)
    p0_r, y0_r = _foot_at_yaw("r", 0.0)

    if not is_180:
        # 90 deg turn: 2 crisp crouched steps (Lead f4..14, Trail f17..26, settle f27..30)
        p1_l, y1_l = _foot_at_yaw("l", target_yaw_rad)
        p1_r, y1_r = _foot_at_yaw("r", target_yaw_rad)
        if lead_side == "l":
            wp_l = [(p0_l, y0_l, 0.0, 0.0), (p1_l, y1_l, 4.0, 14.0)]
            wp_r = [(p0_r, y0_r, 0.0, 0.0), (p1_r, y1_r, 17.0, 26.0)]
            l_plants, r_plants = [0, 14], [0, 26]
        else:
            wp_r = [(p0_r, y0_r, 0.0, 0.0), (p1_r, y1_r, 4.0, 14.0)]
            wp_l = [(p0_l, y0_l, 0.0, 0.0), (p1_l, y1_l, 17.0, 26.0)]
            r_plants, l_plants = [0, 14], [0, 26]
    else:
        # 180 deg turn: 4 quick agile crouched steps (90 deg intermediate -> 180 deg final, zero leg tangling!)
        half_yaw = 0.50 * target_yaw_rad
        pm_l, ym_l = _foot_at_yaw("l", half_yaw)
        pm_r, ym_r = _foot_at_yaw("r", half_yaw)
        p1_l, y1_l = _foot_at_yaw("l", target_yaw_rad)
        p1_r, y1_r = _foot_at_yaw("r", target_yaw_rad)
        if lead_side == "l":
            wp_l = [(p0_l, y0_l, 0.0, 0.0), (pm_l, ym_l, 3.0, 12.0), (p1_l, y1_l, 23.0, 32.0)]
            wp_r = [(p0_r, y0_r, 0.0, 0.0), (pm_r, ym_r, 14.0, 22.0), (p1_r, y1_r, 33.0, 41.0)]
            l_plants, r_plants = [0, 12, 32], [0, 22, 41]
        else:
            wp_r = [(p0_r, y0_r, 0.0, 0.0), (pm_r, ym_r, 3.0, 12.0), (p1_r, y1_r, 23.0, 32.0)]
            wp_l = [(p0_l, y0_l, 0.0, 0.0), (pm_l, ym_l, 14.0, 22.0), (p1_l, y1_l, 33.0, 41.0)]
            r_plants, l_plants = [0, 12, 32], [0, 22, 41]

    for f in range(intervals + 1):
        u = f / float(intervals)
        # Smooth root yaw progression with brief anticipation (f0..3) and grounded settle (last 3 frames)
        u_rot = clamp((f - 2.0) / float(intervals - 4.0), 0.0, 1.0)
        root_yaw_rad = target_yaw_rad * smootherstep(u_rot)

        # Predatory anticipation: head & chest lead the turn early, pelvis drops slightly into the pivot
        lead_env = math.sin(math.pi * u) ** 1.15
        crouch_dip = -3.6 * (math.sin(math.pi * u) ** 1.1)
        step_bob = -1.4 * abs(math.sin((2.0 if is_180 else 1.0) * math.pi * u))

        # Shift pelvis subtly toward the currently planted support foot
        ank_l, ball_l, yaw_l, toe_l = build_turn_foot_step(f, "l", wp_l, lift_cm=11.5)
        ank_r, ball_r, yaw_r, toe_r = build_turn_foot_step(f, "r", wp_r, lift_cm=11.5)

        l_air = clamp((ball_l.z - REST_BALL_Z) / 6.0, 0.0, 1.0)
        r_air = clamp((ball_r.z - REST_BALL_Z) / 6.0, 0.0, 1.0)
        # Body-local pelvis offset: lean subtly over planted foot
        support_shift_x = (-3.2 * l_air + 3.2 * r_air)

        pelvis_pos_local = idle0["pelvis_pos"] + Vector((support_shift_x, -1.2 * lead_env, crouch_dip + step_bob))
        pelvis_euler = (
            idle0["pelvis_euler"][0] + 2.8 * lead_env,
            idle0["pelvis_euler"][1] + turn_sign * 4.5 * lead_env,
            idle0["pelvis_euler"][2] - turn_sign * 3.0 * lead_env,
        )
        spine_pitch = idle0["spine_pitch"] + 2.2 * lead_env
        spine_yaw = idle0["spine_yaw"] + turn_sign * 10.5 * lead_env
        spine_roll = idle0["spine_roll"] + turn_sign * 3.5 * lead_env
        head_cpitch = -(pelvis_euler[0] + spine_pitch - 9.0)
        head_yaw = idle0["head_yaw"] + turn_sign * 14.0 * lead_env
        head_roll = idle0["head_roll"] - turn_sign * 3.2 * lead_env

        _set_spine_and_head(
            arm_obj,
            pelvis_pos_local, pelvis_euler,
            spine_pitch, spine_yaw, spine_roll,
            head_cpitch, head_yaw, head_roll,
            root_yaw_rad=root_yaw_rad,
        )

        # World-space knee poles aligned with each foot's current facing yaw
        knee_l_pole = _rot_z_vec(Vector((0.35, -1.0, 0.14)), yaw_l - IDLE_YAW_L)
        knee_r_pole = _rot_z_vec(Vector((-0.45, -0.90, 0.14)), yaw_r - IDLE_YAW_R)
        _, _, s_l = solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ank_l, knee_l_pole, z_sign=1.0)
        pose_foot_and_ball(arm_obj, "l", ank_l, ball_l, yaw_l, toe_l)
        _, _, s_r = solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ank_r, knee_r_pole, z_sign=1.0)
        pose_foot_and_ball(arm_obj, "r", ank_r, ball_r, yaw_r, toe_r)
        max_stretch = max(max_stretch, s_l, s_r)

        # Rotate arm & cleaver targets cleanly with the upper-body leading heading (keeps cleaver >= 12 cm clear!)
        arm_yaw = root_yaw_rad + math.radians(turn_sign * 10.0 * lead_env)
        hand_r_local = idle0["hand_r"] + Vector((-2.6 * lead_env, -2.0 * lead_env, crouch_dip * 0.75 + 2.0 * lead_env))
        hand_l_local = idle0["hand_l"] + Vector((2.5 * lead_env, -4.5 * lead_env, crouch_dip * 0.75 + 1.5 * lead_env))
        blade_tip_local = (idle0["blade_tip"] + Vector((-0.08 * lead_env, 0.0, 0.08 * lead_env))).normalized()
        blade_edge_local = idle0["blade_edge"]

        _pose_arms(
            arm_obj, r_socket_bl,
            _rot_z_vec(hand_r_local, arm_yaw),
            _rot_z_vec(idle0["elbow_r_pole"], arm_yaw),
            _rot_z_vec(blade_tip_local, arm_yaw),
            _rot_z_vec(blade_edge_local, arm_yaw),
            _rot_z_vec(hand_l_local, arm_yaw),
            _rot_z_vec(idle0["elbow_l_pole"], arm_yaw),
            _rot_z_vec(idle0["hand_l_dir"], arm_yaw),
            clav_r_deg=idle0["clav_r"],
            clav_l_deg=idle0["clav_l"],
            hand_l_palm_hint=_rot_z_vec(Vector((-0.60, -0.55, -0.45)), arm_yaw),
        )
        apply_combat_hand_pose(arm_obj)
        enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_measure_and_clear(
        arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir,
        clip_name, "turn", False, intervals,
        {
            "target_speed_cms": 0.0,
            "target_root_yaw_deg": target_yaw_deg,
            "foot_l_down_frames": l_plants,
            "foot_r_down_frames": r_plants,
            "max_leg_stretch": round(max_stretch, 3),
        },
    )


S2 = math.sqrt(0.5)
WALK_SPECS = [
    ("A_Goblin_Walk_F",  (0.0, -1.0), 232.0),
    ("A_Goblin_Walk_FL", (S2,  -S2),  224.0),
    ("A_Goblin_Walk_FR", (-S2, -S2),  224.0),
    ("A_Goblin_Walk_L",  (1.0,  0.0), 208.0),
    ("A_Goblin_Walk_R",  (-1.0, 0.0), 208.0),
    ("A_Goblin_Walk_B",  (0.0,  1.0), 204.0),
    ("A_Goblin_Walk_BL", (S2,   S2),  200.0),
    ("A_Goblin_Walk_BR", (-S2,  S2),  200.0),
]

RUN_SPECS = [
    ("A_Goblin_Run_F",   (0.0, -1.0), 370.0),
    ("A_Goblin_Run_FL",  (S2,  -S2),  356.0),
    ("A_Goblin_Run_FR",  (-S2, -S2),  356.0),
    ("A_Goblin_Run_L",   (1.0,  0.0), 318.0),
    ("A_Goblin_Run_R",   (-1.0, 0.0), 318.0),
    ("A_Goblin_Run_B",   (0.0,  1.0), 312.0),
    ("A_Goblin_Run_BL",  (S2,   S2),  304.0),
    ("A_Goblin_Run_BR",  (-S2,  S2),  304.0),
]

TURN_SPECS = [
    ("A_Goblin_TurnInPlace_L90",   90.0),
    ("A_Goblin_TurnInPlace_R90",  -90.0),
    ("A_Goblin_TurnInPlace_L180", 180.0),
    ("A_Goblin_TurnInPlace_R180", -180.0),
]


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="", help="Comma-separated subset of clip names to author")
    ap.add_argument("--out-dir", default="", help="Optional FBX export folder (defaults to Saved/QA/GoblinLoco/fbx)")
    ap.add_argument("--metrics-out", default="", help="Optional path to also write metrics JSON summary")
    args = ap.parse_args(argv)
    only = {s.strip() for s in args.only.split(",") if s.strip()}
    out_dir = Path(args.out_dir).resolve() if args.out_dir else OUT_FBX_DIR

    bpy.ops.wm.read_factory_settings(use_empty=True)
    arm_obj = create_ue5_goblin_armature()
    enforce_ue5_scene_units_and_fps(FPS)
    select_only([arm_obj], active=arm_obj)
    arm_obj.scale = (100.0, 100.0, 100.0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    # Capture canonical A-pose rest bone positions for exact anim_slop_metrics grading
    bnames = [b.name for b in arm_obj.data.bones]
    parents = [bnames.index(b.parent.name) if b.parent else -1 for b in arm_obj.data.bones]
    rest_pos = np.array([[b.matrix_local.translation.x, b.matrix_local.translation.y, b.matrix_local.translation.z]
                         for b in arm_obj.data.bones], dtype=np.float64)
    th = json.loads(THRESHOLDS_PATH.read_text(encoding="utf-8"))
    m_socket_bl = load_socket_matrix_blender(SOCKET_CONTRACT, "sk_ashen_goblin_sockets", "weapon_r_socket")

    out_dir.mkdir(parents=True, exist_ok=True)
    summary: dict[str, dict] = {}

    if not only or "A_Goblin_Idle" in only:
        summary["A_Goblin_Idle"] = _author_idle(arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir)

    for cname, dxy, spd in WALK_SPECS:
        if not only or cname in only:
            summary[cname] = _author_locomotion_clip(
                arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir, cname, False, dxy, spd
            )

    for cname, dxy, spd in RUN_SPECS:
        if not only or cname in only:
            summary[cname] = _author_locomotion_clip(
                arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir, cname, True, dxy, spd
            )

    for cname, yaw_deg in TURN_SPECS:
        if not only or cname in only:
            summary[cname] = _author_turn_in_place(
                arm_obj, m_socket_bl, rest_pos, bnames, parents, th, out_dir, cname, yaw_deg
            )

    manifest_path = out_dir / "author_manifest.json"
    manifest_path.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    if args.metrics_out:
        mp = Path(args.metrics_out).resolve()
        mp.parent.mkdir(parents=True, exist_ok=True)
        mp.write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")

    # Fail-closed check: any anim_slop FAIL verdict exits non-zero
    fails = [
        f"{k}({v['foot_contact_verdict']}/{v['ball_contact_verdict']}/{v['foot_slide_verdict']}/"
        f"{v['ball_slide_verdict']}/{v['rotation_snap_verdict']}/{v['loop_seam_verdict']})"
        for k, v in summary.items()
        if "FAIL" in (
            v["foot_contact_verdict"], v["ball_contact_verdict"],
            v["foot_slide_verdict"], v["ball_slide_verdict"],
            v["rotation_snap_verdict"], v["loop_seam_verdict"],
        )
    ]
    print(f"GOBLIN_SKITTER_AUTHOR_OK clips={len(summary)} fails={len(fails)} manifest={manifest_path}")
    if fails:
        raise RuntimeError(f"ANIM_SLOP_FAILS: {fails}")


if __name__ == "__main__":
    main()
