#!/usr/bin/env python3
"""
Ashen Spire — Wave 1 #3: Author Grounded Feral Goblin Idle, 8-Dir Skitter Walk & 8-Dir Bounding Run (Blender 5.2)
-----------------------------------------------------------------------------------------------------------------
Authors all 17 Floor 1 Goblin locomotion & combat-idle animation clips directly on the canonical 54-bone UE 5.9
Goblin skeleton (`tools/blender/rig_goblin_ue5.py::create_ue5_goblin_armature`) at exact 60 FPS, 1:1 cm scale,
using the reusable procedural IK & FBX action export primitives in `tools/blender/lib/`:

  1. A_Goblin_Idle (2.000 s, 120 intervals):
     Forward-facing (|chestYaw| <= 15 deg) low hunched feral combat idle, cleaver held clearly readable at
     chest/rib height, feral claw off-hand ready, rock-solid planted feet (zero sink/hover/slide), breathing weight shift.
  2. A_Goblin_Walk_{F,FL,FR,L,R,B,BL,BR} (0.4667 s, 28 intervals, ~2.14 strides/s):
     Option A low hunched feral skitter-trot (Walk_F carrying ~315 cm/s, ~147 cm elastic forefoot stride),
     cleaver held ready at chest/rib height, ground-speed-matched forefoot landings, zero >2 cm foot sink/hover.
  3. A_Goblin_Run_{F,FL,FR,L,R,B,BL,BR} (0.4333 s, 26 intervals, ~2.31 strides/s):
     Option A low two-legged bounding predator lope (NO all-fours; Run_F carrying ~476 cm/s, ~206 cm bounding stride),
     cleaver held forward-ready above waist, off-hand pumping low-forward for predatory balance (>=50 cm above floor),
     cushioned forefoot landings & explosive toe-off flight phases.

Exports 60 FPS FBX clips to Saved/QA/GoblinLoco/fbx/ (gitignored) for headless UE 5.9 import via
tools/ue5_import_goblin_skitter_loco.py. Zero paid spend; zero machine-specific paths.
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_TOOLS = os.path.abspath(os.path.join(_TOOLS_BLENDER, ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)
if _TOOLS not in sys.path:
    sys.path.insert(0, _TOOLS)

from ashen_paths import repo_path  # noqa: E402
from lib.procedural_ik import (  # noqa: E402
    basis_from_y_and_z_hint,
    build_biped_foot_trajectory,
    enforce_quat_continuity_and_key,
    load_socket_rot_blender,
    orient_weapon_hand,
    pose_foot_and_ball,
    set_bone_local_euler,
    set_bone_world_loc_rot,
    set_bone_world_rot,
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

# Rest landmarks on canonical 1:1 cm Goblin armature (Front=-Y, Left=+X, Up=+Z)
REST_PELVIS = Vector((0.0, 1.2, 74.5))
REST_FOOT_Z = 9.5
REST_BALL_Z = 2.5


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
) -> None:
    """Pose root, pelvis, spine_01..03, neck_01, head, and closed-scowl jaw with forward Goblin hunch."""
    pb_root = arm_obj.pose.bones["root"]
    pb_root.location = Vector((0.0, 0.0, 0.0))
    pb_root.rotation_mode = "QUATERNION"
    pb_root.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))

    r_pelvis_rest = arm_obj.data.bones["pelvis"].matrix_local.to_3x3()
    r_pelvis_delta = Euler(tuple(math.radians(a) for a in pelvis_euler_deg), "XYZ").to_matrix()
    set_bone_world_loc_rot(arm_obj, "pelvis", pelvis_pos, r_pelvis_rest @ r_pelvis_delta)

    for bname, w in zip(("spine_01", "spine_02", "spine_03"), (0.30, 0.38, 0.32)):
        set_bone_local_euler(arm_obj, bname, (spine_pitch_deg * w, spine_yaw_deg * w, spine_roll_deg * w))

    set_bone_local_euler(arm_obj, "neck_01", (head_counter_pitch_deg * 0.52, head_yaw_deg * 0.45, head_roll_deg * 0.4))
    set_bone_local_euler(arm_obj, "head", (head_counter_pitch_deg * 0.48, head_yaw_deg * 0.55, head_roll_deg * 0.6))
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
) -> None:
    """Solve 2-bone IK for both Goblin arms and aim right cleaver hand + left feral claw."""
    set_bone_local_euler(arm_obj, "clavicle_r", clav_r_deg)
    set_bone_local_euler(arm_obj, "clavicle_l", clav_l_deg)
    bpy.context.view_layer.update()

    solve_two_bone_ik(arm_obj, "upperarm_r", "lowerarm_r", hand_r_world, elbow_r_pole, z_sign=1.0)
    orient_weapon_hand(arm_obj, "hand_r", r_socket_bl, blade_tip_dir, blade_edge_hint)

    solve_two_bone_ik(arm_obj, "upperarm_l", "lowerarm_l", hand_l_world, elbow_l_pole, z_sign=1.0)
    r_hl = basis_from_y_and_z_hint(hand_l_fwd_dir, Vector((-0.65, -0.55, -0.40)))
    set_bone_world_rot(arm_obj, "hand_l", r_hl)
    bpy.context.view_layer.update()


def _export_and_clear(arm_obj: bpy.types.Object, clip_name: str, intervals: int, meta: dict) -> dict:
    out_fbx = export_armature_action_fbx(OUT_FBX_DIR / f"{clip_name}.fbx", arm_obj, 0, intervals, fps=FPS)
    act = arm_obj.animation_data.action
    arm_obj.animation_data.action = None
    if act is not None:
        bpy.data.actions.remove(act)
    meta["fbx"] = str(out_fbx)
    meta["intervals"] = intervals
    print(f"[AUTHOR_OK] {clip_name:18s} frames=0..{intervals} meta={meta}")
    return meta


def _author_idle(arm_obj: bpy.types.Object, r_socket_bl: Matrix) -> dict:
    """Author A_Goblin_Idle: forward-facing (|chestYaw|<=15 deg), low hunched feral combat idle, 2.000 s."""
    intervals = 120  # 2.000 s @ 60 FPS
    act = bpy.data.actions.new("A_Goblin_Idle")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0

    ball_l = Vector((17.5, -13.5, REST_BALL_Z))
    ball_r = Vector((-18.0, -3.5, REST_BALL_Z))
    yaw_l = math.radians(14.0)
    yaw_r = math.radians(-16.0)
    ankle_l = Vector((ball_l.x - 2.5 * math.cos(yaw_l) - 14.2 * math.sin(yaw_l),
                      ball_l.y - 2.5 * math.sin(yaw_l) + 14.2 * math.cos(yaw_l), REST_FOOT_Z))
    ankle_r = Vector((ball_r.x + 2.5 * math.cos(yaw_r) - 14.2 * math.sin(yaw_r),
                      ball_r.y + 2.5 * math.sin(yaw_r) + 14.2 * math.cos(yaw_r), REST_FOOT_Z))

    for f in range(intervals + 1):
        p = (f % intervals) / float(intervals)
        w1 = 2.0 * math.pi * p
        w2 = 4.0 * math.pi * p
        breath = math.sin(w1)
        shift = math.sin(w1 - 0.65)
        micro = math.sin(w2 + 0.4)

        pelvis_pos = Vector((
            1.6 * shift,
            0.6 + 1.1 * math.cos(w1),
            59.8 + 1.6 * breath + 0.35 * micro,
        ))
        pelvis_euler = (12.5 + 1.1 * breath, -3.0 + 1.8 * shift, 1.4 * shift)
        _set_spine_and_head(
            arm_obj, pelvis_pos, pelvis_euler,
            28.0 + 2.0 * breath, 3.0 - 1.5 * shift, -1.2 * shift,
            -36.5 - 2.2 * breath, 1.2 * math.sin(w1 + 0.9), 2.2 * math.sin(w1 + 0.3),
        )

        _, _, s_l = solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ankle_l, Vector((0.35, -1.0, 0.15)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "l", ankle_l, ball_l, yaw_l, 0.0)
        _, _, s_r = solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ankle_r, Vector((-0.38, -1.0, 0.15)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "r", ankle_r, ball_r, yaw_r, 0.0)
        max_stretch = max(max_stretch, s_l, s_r)

        hand_r = Vector((-22.5 + 1.0 * shift, -23.5 - 1.4 * breath, 82.0 + 2.0 * breath + 0.4 * micro))
        blade_tip = Vector((0.20 + 0.04 * shift, -0.82, 0.54 + 0.04 * breath))
        blade_edge = Vector((-0.35, -0.82, -0.45))
        hand_l = Vector((23.0 + 1.1 * shift, -25.0 - 1.5 * math.sin(w1 + 0.3), 76.5 + 1.8 * breath - 0.4 * micro))

        _pose_arms(
            arm_obj, r_socket_bl,
            hand_r, Vector((-0.45, 0.42, -0.90)), blade_tip, blade_edge,
            hand_l, Vector((0.45, 0.42, -0.90)), Vector((-0.15, -0.92, -0.35)),
            clav_r_deg=(2.0, -3.0, -2.0), clav_l_deg=(2.0, 3.0, 2.0),
        )
        apply_combat_hand_pose(arm_obj)
        enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_and_clear(arm_obj, "A_Goblin_Idle", intervals, {"target_speed_cms": 0.0, "max_leg_stretch": round(max_stretch, 3)})


def _author_locomotion_clip(
    arm_obj: bpy.types.Object,
    r_socket_bl: Matrix,
    clip_name: str,
    is_run: bool,
    dir_bl_xy: tuple[float, float],
    speed_cms: float,
) -> dict:
    """Author a grounded 8-dir Goblin skitter-trot Walk or two-legged bounding predator Run clip."""
    intervals = 26 if is_run else 28
    cycle_s = intervals / float(FPS)
    duty = 0.28 if is_run else 0.42

    travel_dir = Vector((dir_bl_xy[0], dir_bl_xy[1], 0.0)).normalized()
    fwd_comp = -travel_dir.y
    lat_comp = travel_dir.x

    act = bpy.data.actions.new(clip_name)
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0
    min_hand_r_z = 999.0
    min_hand_l_z = 999.0

    stance_x = (16.5 if is_run else 16.0) + 1.8 * abs(lat_comp)
    stance_y_bias = (2.5 if is_run else 1.5) - 3.0 * fwd_comp
    swing_lift = (14.5 if is_run else 11.5) * (0.88 + 0.12 * abs(fwd_comp))
    heel_peel = 4.2 if is_run else 3.5
    strike_heel_lift = 1.2 if is_run else 1.0

    for f in range(intervals + 1):
        p = (f % intervals) / float(intervals)
        w1 = 2.0 * math.pi * p
        w2 = 4.0 * math.pi * p

        if is_run:
            pelvis_z = 58.6 - 4.1 * math.cos(w2 - 0.72)
            pelvis_x = 2.6 * math.sin(w1 + 0.35)
            pelvis_y = -2.2 * fwd_comp + 2.4 * math.sin(w2 - 0.3) * fwd_comp
            pelvis_pitch = 17.5 + 2.5 * fwd_comp - 2.6 * math.cos(w2 - 0.5)
            pelvis_yaw = 10.5 * math.cos(w1) + 7.5 * lat_comp
            pelvis_roll = 4.5 * math.sin(w1)
            spine_pitch = 30.0 + 2.0 * fwd_comp + 2.0 * math.cos(w2 - 0.6)
            spine_yaw = -7.5 * math.cos(w1) - 6.0 * lat_comp
            spine_roll = -3.8 * math.sin(w1)
            head_cpitch = -(pelvis_pitch + spine_pitch - 6.0)
            head_yaw = -2.5 * math.cos(w1) - 1.5 * lat_comp
            head_roll = -1.5 * math.sin(w1)
        else:
            pelvis_z = 59.4 - 2.2 * math.cos(w2 - 0.65)
            pelvis_x = 2.4 * math.sin(w1 + 0.30)
            pelvis_y = -1.2 * fwd_comp + 1.2 * math.sin(w2 - 0.3) * fwd_comp
            pelvis_pitch = 14.0 + 1.8 * fwd_comp - 1.5 * math.cos(w2 - 0.5)
            pelvis_yaw = 8.5 * math.cos(w1) + 6.5 * lat_comp
            pelvis_roll = 3.2 * math.sin(w1)
            spine_pitch = 29.0 + 1.5 * fwd_comp + 1.2 * math.cos(w2 - 0.6)
            spine_yaw = -6.2 * math.cos(w1) - 5.2 * lat_comp
            spine_roll = -2.6 * math.sin(w1)
            head_cpitch = -(pelvis_pitch + spine_pitch - 6.0)
            head_yaw = -2.0 * math.cos(w1) - 1.3 * lat_comp
            head_roll = -1.0 * math.sin(w1)

        pelvis_pos = Vector((pelvis_x, REST_PELVIS.y + pelvis_y, pelvis_z))
        _set_spine_and_head(
            arm_obj, pelvis_pos, (pelvis_pitch, pelvis_yaw, pelvis_roll),
            spine_pitch, spine_yaw, spine_roll,
            head_cpitch, head_yaw, head_roll,
        )

        ank_l, ball_l, yaw_l, toe_l = build_biped_foot_trajectory(
            p, "l", speed_cms, cycle_s, duty, travel_dir,
            stance_x, stance_y_bias, swing_lift, heel_peel, strike_heel_lift, 12.0, is_run,
        )
        ank_r, ball_r, yaw_r, toe_r = build_biped_foot_trajectory(
            p + 0.5, "r", speed_cms, cycle_s, duty, travel_dir,
            stance_x, stance_y_bias, swing_lift, heel_peel, strike_heel_lift, 12.0, is_run,
        )

        _, _, s_l = solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ank_l, Vector((0.42, -1.0, 0.20)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "l", ank_l, ball_l, yaw_l, toe_l)
        _, _, s_r = solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ank_r, Vector((-0.42, -1.0, 0.20)), z_sign=1.0)
        pose_foot_and_ball(arm_obj, "r", ank_r, ball_r, yaw_r, toe_r)
        max_stretch = max(max_stretch, s_l, s_r)

        swing_r = math.cos(w1)
        swing_l = -math.cos(w1)

        if is_run:
            hand_r = Vector((-23.5 - 1.5 * swing_r, -22.0 - 6.5 * swing_r, 77.0 + 3.0 * swing_r - 2.2 * math.cos(w2 - 0.72)))
            blade_tip = Vector((0.18 - 0.06 * swing_r, -0.84, 0.48 + 0.08 * swing_r))
            blade_edge = Vector((-0.42, -0.78, -0.46))
            hand_l = Vector((23.5 + 2.2 * swing_l, -23.0 - 10.0 * swing_l, 61.0 + 5.5 * swing_l - 2.8 * math.cos(w2 - 0.72)))
            hl_dir = Vector((-0.18, -0.88 - 0.10 * swing_l, -0.42 + 0.12 * swing_l))
            clav_r, clav_l = (4.0 + 2.0 * swing_r, -4.0, -3.0), (5.0 + 2.5 * swing_l, 4.0, 3.0)
        else:
            hand_r = Vector((-23.0 - 1.5 * swing_r, -23.5 - 5.5 * swing_r, 81.0 + 2.2 * swing_r - 1.6 * math.cos(w2 - 0.65)))
            blade_tip = Vector((0.20 - 0.06 * swing_r, -0.82, 0.52 + 0.07 * swing_r))
            blade_edge = Vector((-0.38, -0.80, -0.46))
            hand_l = Vector((23.5 + 1.8 * swing_l, -24.0 - 7.5 * swing_l, 74.5 + 3.5 * swing_l - 1.8 * math.cos(w2 - 0.65)))
            hl_dir = Vector((-0.15, -0.90, -0.38 + 0.08 * swing_l))
            clav_r, clav_l = (3.0 + 1.5 * swing_r, -3.0, -2.5), (3.0 + 2.0 * swing_l, 3.0, 2.5)

        min_hand_r_z = min(min_hand_r_z, float(hand_r.z))
        min_hand_l_z = min(min_hand_l_z, float(hand_l.z))

        _pose_arms(
            arm_obj, r_socket_bl,
            hand_r, Vector((-0.45, 0.45, -0.92)), blade_tip, blade_edge,
            hand_l, Vector((0.45, 0.45, -0.92)), hl_dir,
            clav_r_deg=clav_r, clav_l_deg=clav_l,
        )
        apply_combat_hand_pose(arm_obj)
        enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_and_clear(
        arm_obj,
        clip_name,
        intervals,
        {
            "target_speed_cms": round(speed_cms, 1),
            "cycle_s": round(cycle_s, 4),
            "strides_per_s": round(1.0 / cycle_s, 3),
            "stride_cm": round(speed_cms * cycle_s, 1),
            "duty": duty,
            "foot_l_down_frame": 0,
            "foot_r_down_frame": intervals // 2,
            "max_leg_stretch": round(max_stretch, 3),
            "min_hand_r_z_cm": round(min_hand_r_z, 1),
            "min_hand_l_z_cm": round(min_hand_l_z, 1),
        },
    )


S2 = math.sqrt(0.5)
WALK_SPECS = [
    ("A_Goblin_Walk_F",  (0.0, -1.0), 328.0),
    ("A_Goblin_Walk_FL", (S2,  -S2),  306.0),
    ("A_Goblin_Walk_FR", (-S2, -S2),  306.0),
    ("A_Goblin_Walk_L",  (1.0,  0.0), 270.0),
    ("A_Goblin_Walk_R",  (-1.0, 0.0), 270.0),
    ("A_Goblin_Walk_B",  (0.0,  1.0), 274.0),
    ("A_Goblin_Walk_BL", (S2,   S2),  264.0),
    ("A_Goblin_Walk_BR", (-S2,  S2),  264.0),
]

RUN_SPECS = [
    ("A_Goblin_Run_F",   (0.0, -1.0), 496.0),
    ("A_Goblin_Run_FL",  (S2,  -S2),  464.0),
    ("A_Goblin_Run_FR",  (-S2, -S2),  464.0),
    ("A_Goblin_Run_L",   (1.0,  0.0), 390.0),
    ("A_Goblin_Run_R",   (-1.0, 0.0), 390.0),
    ("A_Goblin_Run_B",   (0.0,  1.0), 394.0),
    ("A_Goblin_Run_BL",  (S2,   S2),  378.0),
    ("A_Goblin_Run_BR",  (-S2,  S2),  378.0),
]


def main() -> None:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", default="", help="Comma-separated subset of clip names to author")
    args = ap.parse_args(argv)
    only = {s.strip() for s in args.only.split(",") if s.strip()}

    bpy.ops.wm.read_factory_settings(use_empty=True)
    arm_obj = create_ue5_goblin_armature()
    enforce_ue5_scene_units_and_fps(FPS)
    select_only([arm_obj], active=arm_obj)
    arm_obj.scale = (100.0, 100.0, 100.0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    r_socket_bl = load_socket_rot_blender(SOCKET_CONTRACT, "sk_ashen_goblin_sockets", "weapon_r_socket")
    summary = {}

    if not only or "A_Goblin_Idle" in only:
        summary["A_Goblin_Idle"] = _author_idle(arm_obj, r_socket_bl)

    for cname, dxy, spd in WALK_SPECS:
        if not only or cname in only:
            summary[cname] = _author_locomotion_clip(arm_obj, r_socket_bl, cname, False, dxy, spd)

    for cname, dxy, spd in RUN_SPECS:
        if not only or cname in only:
            summary[cname] = _author_locomotion_clip(arm_obj, r_socket_bl, cname, True, dxy, spd)

    OUT_FBX_DIR.mkdir(parents=True, exist_ok=True)
    manifest_path = OUT_FBX_DIR / "author_manifest.json"
    manifest_path.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"GOBLIN_SKITTER_AUTHOR_OK clips={len(summary)} manifest={manifest_path}")


if __name__ == "__main__":
    main()
