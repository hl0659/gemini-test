#!/usr/bin/env python3
"""
Ashen Spire — Wave 1 #3: Author Grounded Feral Goblin Idle, 8-Dir Skitter Walk & 8-Dir Bounding Run (Blender 5.2)
-----------------------------------------------------------------------------------------------------------------
Authors all 17 Floor 1 Goblin locomotion & combat-idle animation clips directly on the canonical 54-bone UE 5.9
Goblin skeleton (`tools/blender/rig_goblin_ue5.py::create_ue5_goblin_armature`) at exact 60 FPS, 1:1 cm scale:

  1. A_Goblin_Idle (2.000 s, 120 intervals):
     Forward-facing (|chestYaw| <= 15 deg) low hunched feral combat idle, cleaver held clearly readable at
     chest/rib height, feral claw off-hand ready, rock-solid planted feet (zero sink/hover/slide), breathing weight shift.
  2. A_Goblin_Walk_{F,FL,FR,L,R,B,BL,BR} (0.4667 s, 28 intervals, ~2.14 strides/s):
     Option A low hunched feral skitter-trot (Walk_F carrying ~318 cm/s, ~148 cm elastic forefoot stride),
     cleaver held ready at chest/rib height, ground-speed-matched forefoot landings, zero >2 cm foot sink/hover.
  3. A_Goblin_Run_{F,FL,FR,L,R,B,BL,BR} (0.4333 s, 26 intervals, ~2.31 strides/s):
     Option A low two-legged bounding predator lope (NO all-fours; Run_F carrying ~478 cm/s, ~207 cm bounding stride),
     cleaver held forward-ready above waist, off-hand pumping low-forward for predatory balance (>=45 cm above floor),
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
from pathlib import Path

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_TOOLS = os.path.abspath(os.path.join(_TOOLS_BLENDER, ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)
if _TOOLS not in sys.path:
    sys.path.insert(0, _TOOLS)

from ashen_paths import repo_path  # noqa: E402
from lib.ue5_fbx_export import enforce_ue5_scene_units_and_fps, select_only  # noqa: E402
from rig_goblin_ue5 import apply_combat_hand_pose, clear_pose, create_ue5_goblin_armature  # noqa: E402

FPS = 60
OUT_FBX_DIR = repo_path("Saved", "QA", "GoblinLoco", "fbx")
SOCKET_CONTRACT = repo_path("tools", "pipeline", "socket_contract.json")

# Rest landmarks on canonical 1:1 cm Goblin armature (Front=-Y, Left=+X, Up=+Z)
REST_PELVIS = Vector((0.0, 1.2, 74.5))
REST_FOOT_Z = 9.5
REST_BALL_Z = 2.5
REST_TOE_Z = 2.0
# Ankle-to-ball vector in rest pose: (sx*2.9, -14.2, -7.0), len = 16.09 cm
FOOT_FLAT_DY = -14.2
FOOT_FLAT_DZ = -7.0
FOOT_LEN_XY = 14.2


def _load_weapon_socket_rot_bl() -> Matrix:
    """Load weapon_r_socket 3x3 rotation in Blender hand_r space from canonical socket_contract.json."""
    data = json.loads(SOCKET_CONTRACT.read_text(encoding="utf-8"))
    spec = data["sk_ashen_goblin_sockets"]["sockets"]["weapon_r_socket"]
    ux = Vector(spec["axis_x"]).normalized()
    uy = Vector(spec["axis_y"]).normalized()
    uz = Vector(spec["axis_z"]).normalized()
    r_ue = Matrix((
        (ux.x, uy.x, uz.x),
        (ux.y, uy.y, uz.y),
        (ux.z, uy.z, uz.z),
    ))
    # UE5 FBX import mirrors Y: R_bl = S @ R_ue @ S where S = diag(1, -1, 1)
    s = Matrix.Diagonal((1.0, -1.0, 1.0))
    return s @ r_ue @ s


def _clamp(v: float, lo: float, hi: float) -> float:
    return lo if v < lo else (hi if v > hi else v)


def _smoothstep(t: float) -> float:
    t = _clamp(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _smootherstep(t: float) -> float:
    t = _clamp(t, 0.0, 1.0)
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def _basis_from_y_and_z_hint(y_dir: Vector, z_hint: Vector) -> Matrix:
    """Build orthonormal 3x3 rotation matrix with +Y = y_dir and +Z aligned as closely as possible to z_hint."""
    y = y_dir.normalized()
    z = z_hint - y * z_hint.dot(y)
    if z.length < 1e-6:
        fallback = Vector((1.0, 0.0, 0.0)) if abs(y.x) < 0.9 else Vector((0.0, 0.0, 1.0))
        z = fallback - y * fallback.dot(y)
    z.normalize()
    x = y.cross(z).normalized()
    z = x.cross(y).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def _set_bone_world_rot(arm_obj: bpy.types.Object, bone_name: str, target_rot3: Matrix) -> None:
    """Set a pose bone's local quaternion so its armature-space orientation matches target_rot3 exactly."""
    pb = arm_obj.pose.bones[bone_name]
    b = pb.bone
    if pb.parent is not None:
        m_parent_pose = pb.parent.matrix
        m_parent_rest_inv = pb.parent.bone.matrix_local.inverted()
        m_rest_rel = m_parent_rest_inv @ b.matrix_local
        m_ref = m_parent_pose @ m_rest_rel
    else:
        m_ref = b.matrix_local
    r_basis = m_ref.to_3x3().inverted() @ target_rot3
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = r_basis.to_quaternion().normalized()


def _set_bone_world_loc_rot(arm_obj: bpy.types.Object, bone_name: str, world_pos: Vector, target_rot3: Matrix) -> None:
    """Set pose bone's location & quaternion so its armature-space transform matches (world_pos, target_rot3)."""
    pb = arm_obj.pose.bones[bone_name]
    b = pb.bone
    if pb.parent is not None:
        m_ref = pb.parent.matrix @ pb.parent.bone.matrix_local.inverted() @ b.matrix_local
    else:
        m_ref = b.matrix_local
    m_target = target_rot3.to_4x4()
    m_target.translation = world_pos
    m_basis = m_ref.inverted() @ m_target
    pb.location = m_basis.translation
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = m_basis.to_quaternion().normalized()


def _set_bone_local_euler(arm_obj: bpy.types.Object, bone_name: str, deg_xyz: tuple[float, float, float]) -> None:
    pb = arm_obj.pose.bones[bone_name]
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = Euler(tuple(math.radians(a) for a in deg_xyz), "XYZ").to_quaternion()


def _solve_two_bone_ik(
    arm_obj: bpy.types.Object,
    upper_name: str,
    lower_name: str,
    target_world: Vector,
    pole_dir_world: Vector,
    z_sign: float = 1.0,
) -> tuple[Vector, Vector, float]:
    """Exact analytical 2-bone world-space IK solver. Returns (mid_joint, end_pos, stretch_ratio)."""
    pb_u = arm_obj.pose.bones[upper_name]
    pb_l = arm_obj.pose.bones[lower_name]
    p_root = pb_u.matrix.translation.copy()
    l1 = float(pb_u.bone.length)
    l2 = float(pb_l.bone.length)

    to_tgt = target_world - p_root
    raw_dist = to_tgt.length
    min_d = abs(l1 - l2) + 1.5
    max_d = (l1 + l2) * 0.992
    stretch_ratio = raw_dist / max(1e-5, l1 + l2)
    d = _clamp(raw_dist, min_d, max_d)
    u_dir = to_tgt.normalized() if raw_dist > 1e-5 else Vector((0.0, 0.0, -1.0))

    # Pole vector orthogonalized to u_dir -> knee/elbow bends cleanly in this plane
    bend_dir = pole_dir_world - u_dir * pole_dir_world.dot(u_dir)
    if bend_dir.length < 1e-5:
        bend_dir = Vector((0.0, -1.0, 0.0)) - u_dir * (-u_dir.y)
    bend_dir.normalize()

    cos_a = _clamp((l1 * l1 + d * d - l2 * l2) / (2.0 * l1 * d), -1.0, 1.0)
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))
    p_mid = p_root + u_dir * (l1 * cos_a) + bend_dir * (l1 * sin_a)
    p_end = p_root + u_dir * d

    # Plane normal (constant outward normal to the leg/arm bend plane) -> NEVER flips 180 deg at deep flexion!
    plane_n = u_dir.cross(bend_dir)
    if plane_n.length < 1e-5:
        plane_n = Vector((1.0, 0.0, 0.0))
    else:
        plane_n.normalize()

    # For each segment dir y_seg in the bend plane, (plane_n x y_seg) is strictly perpendicular to y_seg
    # and points cleanly along the positive bend_dir side of the plane (verified: plane_n x u_dir = bend_dir!).
    u_seg = (p_mid - p_root).normalized()
    z_u = plane_n.cross(u_seg).normalized()
    r_u = _basis_from_y_and_z_hint(u_seg, z_u * z_sign)
    _set_bone_world_rot(arm_obj, upper_name, r_u)
    bpy.context.view_layer.update()

    # Re-read actual mid joint after upper rotation and orient lower bone using the exact same plane_n
    p_mid_actual = pb_l.matrix.translation.copy()
    l_seg = (p_end - p_mid_actual).normalized()
    z_l = plane_n.cross(l_seg).normalized()
    r_l = _basis_from_y_and_z_hint(l_seg, z_l * z_sign)
    _set_bone_world_rot(arm_obj, lower_name, r_l)
    bpy.context.view_layer.update()
    return p_mid_actual, p_end, stretch_ratio


def _pose_foot_and_ball(
    arm_obj: bpy.types.Object,
    side: str,
    ankle_pos: Vector,
    ball_pos: Vector,
    foot_yaw_rad: float,
    toe_pitch_deg: float = 0.0,
) -> None:
    """Orient foot_{side} from ankle->ball and keep ball_{side} grounded flat on floor during stance."""
    up_hint = Vector((0.0, 0.0, 1.0))
    foot_dir = ball_pos - ankle_pos
    r_foot = _basis_from_y_and_z_hint(foot_dir, up_hint)
    _set_bone_world_rot(arm_obj, f"foot_{side}", r_foot)
    bpy.context.view_layer.update()

    # Toe forward direction in XY plane rotated by foot_yaw_rad around Z (0 = -Y forward)
    fwd_xy = Vector((-math.sin(foot_yaw_rad), -math.cos(foot_yaw_rad), 0.0)).normalized()
    pitch_rad = math.radians(toe_pitch_deg)
    toe_dir = (fwd_xy * math.cos(pitch_rad) + Vector((0.0, 0.0, -math.sin(pitch_rad)))).normalized()
    r_ball = _basis_from_y_and_z_hint(toe_dir, Vector((0.0, 0.0, 1.0)))
    _set_bone_world_rot(arm_obj, f"ball_{side}", r_ball)
    bpy.context.view_layer.update()


def _orient_weapon_hand(
    arm_obj: bpy.types.Object,
    r_socket_bl: Matrix,
    blade_tip_world: Vector,
    edge_hint_world: Vector,
) -> None:
    """Orient hand_r so weapon_r_socket's blade (+Z) aims along blade_tip_world and cutting edge (+X) along edge_hint."""
    z_w = blade_tip_world.normalized()
    x_w = edge_hint_world - z_w * edge_hint_world.dot(z_w)
    if x_w.length < 1e-5:
        x_w = Vector((0.0, -1.0, 0.0)) - z_w * (-z_w.y)
    x_w.normalize()
    y_w = z_w.cross(x_w).normalized()
    x_w = y_w.cross(z_w).normalized()
    r_weap_world = Matrix((
        (x_w.x, y_w.x, z_w.x),
        (x_w.y, y_w.y, z_w.y),
        (x_w.z, y_w.z, z_w.z),
    ))
    r_hand_world = r_weap_world @ r_socket_bl.transposed()
    _set_bone_world_rot(arm_obj, "hand_r", r_hand_world)
    bpy.context.view_layer.update()


def _build_foot_trajectory(
    phase: float,
    side: str,
    speed_cms: float,
    cycle_s: float,
    duty: float,
    travel_dir_bl: Vector,
    stance_x: float,
    stance_y_bias: float,
    swing_lift_cm: float,
    heel_peel_cm: float,
    strike_heel_lift_cm: float,
    foot_yaw_deg: float,
    is_run: bool,
) -> tuple[Vector, Vector, float, float]:
    """Compute world-space (ankle_pos, ball_pos, foot_yaw_rad, toe_pitch_deg) at normalized leg phase p in [0, 1).

    During stance p in [0, duty]:
      - Forefoot ball is LOCKED to ground (Z = REST_BALL_Z = 2.5 cm) moving at EXACT -speed_cms * travel_dir_bl!
      - Initial touch-down (0..0.14*duty): forefoot strikes first, heel cushions down to REST_FOOT_Z (9.5 cm).
      - Mid-stance (0.14..0.68*duty): flat grounded weight-bearing (ankle Z = 9.5 cm, ball Z = 2.5 cm, 0.0 cm slide!).
      - Toe-off heel peel (0.68..1.00*duty): ball stays pinned on floor moving at -v while heel peels upward!
    During swing p in [duty, 1):
      - Hermite position + velocity matching at BOTH p=duty (velocity = -v) and p=1.0 (retraction velocity = -v)
        so central-difference foot velocity across touchdown and lift-off has ZERO braking spike or slide!
    """
    sx = 1.0 if side == "l" else -1.0
    p = phase % 1.0
    t_stance = duty * cycle_s
    t_swing = (1.0 - duty) * cycle_s
    d_stance = speed_cms * t_stance
    v_ground = -travel_dir_bl * speed_cms  # Horizontal velocity of planted foot relative to pelvis (cm/s)

    # Stance center in XY: slightly offset laterally & front/back to avoid leg crossing on strafes
    # Anti-scissor Y stagger on lateral movement: left leg slightly forward (-Y), right leg slightly back (+Y)
    lat_mag = abs(travel_dir_bl.x)
    stagger_y = -sx * 4.5 * lat_mag
    # Foot yaw follows facing (0 deg) with subtle natural feral toe-out (+10 deg L, -10 deg R) and mild turn into travel
    travel_yaw = math.atan2(-travel_dir_bl.x, -travel_dir_bl.y)  # 0 when moving -Y forward
    yaw_blend = 0.16 if not is_run else 0.22
    # Keep foot yaw within [-35, +35] deg of forward facing so strafes & backpedals stay forward-facing combat stance
    clamped_ty = _clamp(math.degrees(travel_yaw), -75.0, 75.0) * yaw_blend
    foot_yaw_rad = math.radians(sx * foot_yaw_deg + clamped_ty)

    # Rest vector from ball -> ankle in XY (rotated by foot_yaw_rad; at yaw=0, ankle is behind ball by +14.2 cm Y)
    ball_to_ankle_xy_flat = Vector((
        -sx * 2.5 * math.cos(foot_yaw_rad) - 14.2 * math.sin(foot_yaw_rad),
        -sx * 2.5 * math.sin(foot_yaw_rad) + 14.2 * math.cos(foot_yaw_rad),
        0.0,
    ))
    ball_to_ankle_len = math.hypot(14.2, 7.0)  # 15.83 cm

    # Ball stance start (at p=0) and end (at p=duty)
    ball_center = Vector((sx * stance_x, stance_y_bias + stagger_y - 7.5, REST_BALL_Z))
    # Bias strike slightly forward of center (52% front, 48% back) for athletic reach
    ball_start = ball_center + travel_dir_bl * (0.50 * d_stance)
    ball_end = ball_center - travel_dir_bl * (0.50 * d_stance)

    def _ankle_from_ball(ball_p: Vector, heel_lift: float) -> Vector:
        """Pivot ankle rigidly around ball_p by lifting ankle Z by heel_lift cm (exact foot bone length preserved)."""
        dz = 7.0 + heel_lift
        dz = _clamp(dz, 3.0, ball_to_ankle_len * 0.96)
        horiz = math.sqrt(max(1.0, ball_to_ankle_len * ball_to_ankle_len - dz * dz))
        dir_xy = ball_to_ankle_xy_flat.normalized()
        return Vector((ball_p.x + dir_xy.x * horiz, ball_p.y + dir_xy.y * horiz, ball_p.z + dz))

    if p <= duty:
        s = p / max(1e-6, duty)
        ball_xy = ball_start.lerp(ball_end, s)
        ball_pos = Vector((ball_xy.x, ball_xy.y, REST_BALL_Z))

        # Smooth forefoot touch-down cushion -> flat grounded mid-stance -> gradual multi-frame toe-off heel peel
        peel_start = 0.45 if is_run else 0.62
        if s < 0.12:
            u = _smootherstep(s / 0.12)
            heel_lift = strike_heel_lift_cm * (1.0 - u)
            toe_pitch = 0.0
        elif s <= peel_start:
            heel_lift = 0.0
            toe_pitch = 0.0
        else:
            u = _smootherstep((s - peel_start) / max(1e-5, 1.0 - peel_start))
            heel_lift = heel_peel_cm * u
            toe_pitch = 0.0  # Toes stay planted flat while heel peels up!

        ankle_pos = _ankle_from_ball(ball_pos, heel_lift)
        return ankle_pos, ball_pos, foot_yaw_rad, toe_pitch
    else:
        # Swing phase: u in [0, 1]
        u = (p - duty) / max(1e-6, 1.0 - duty)
        # Cubic Hermite spline matching EXACT ground velocity v_ground at BOTH u=0 (toe-off) and u=1 (retraction)
        # so central-difference velocity at the first and last planted frames has ZERO skid or speed drag!
        m0 = v_ground * t_swing * 0.96
        m1 = v_ground * t_swing * 0.96
        h00 = 2 * u * u * u - 3 * u * u + 1
        h10 = u * u * u - 2 * u * u + u
        h01 = -2 * u * u * u + 3 * u * u
        h11 = u * u * u - u * u
        ball_xy = ball_end * h00 + m0 * h10 + ball_start * h01 + m1 * h11

        # Subtle outward knee/foot clearance arc during mid-swing so legs never brush on strafes
        outward_arc = Vector((sx * (2.0 + 3.5 * lat_mag) * math.sin(math.pi * u), 0.0, 0.0))
        ball_xy = ball_xy + outward_arc

        # C1-smooth crisp takeoff & landing vertical arc (finite boundary slope, clears 2.5 cm on frame 1 of swing!)
        su = math.sin(math.pi * u)
        z_shape = 1.0 - (1.0 - su) ** 1.85
        ball_z = REST_BALL_Z + swing_lift_cm * z_shape
        ball_pos = Vector((ball_xy.x, ball_xy.y, ball_z))

        # Heel lift during swing: C1-smooth continuation from heel_peel -> rear kick -> strike_heel_lift
        kick_peak = (3.5 if is_run else 2.2) * (su ** 1.6)
        base_lift = heel_peel_cm * (1.0 - _smootherstep(u)) + strike_heel_lift_cm * _smootherstep(u)
        heel_lift = _clamp(base_lift + kick_peak, 0.0, 7.0)
        ankle_pos = _ankle_from_ball(ball_pos, heel_lift)

        # Relaxed toe plantar-flexion during mid-swing, dorsiflexing ready before forefoot strike
        toe_pitch = 10.0 * (su ** 1.4)
        return ankle_pos, ball_pos, foot_yaw_rad, toe_pitch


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
    """Pose root, pelvis, spine_01..03, neck_01, head, jaw (closed scowl) with clean forward hunch."""
    # Root stays locked at origin (in-place locomotion/idle)
    pb_root = arm_obj.pose.bones["root"]
    pb_root.location = Vector((0.0, 0.0, 0.0))
    pb_root.rotation_mode = "QUATERNION"
    pb_root.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))

    # Pelvis world-space transform (keep rest bone orientation + Euler offset: +X pitches forward, +Y twists yaw, +Z rolls)
    # Wait: verify pelvis bone local axes!
    # In create_ue5_goblin_armature(): pelvis head=(0,1.2,74.5)->tail=(0,1.4,83.0), roll_z=(0,-1,0)
    # So bone +Y = world +Z (UP), bone +Z = world -Y (FORWARD), bone +X = world +X (LEFT)!
    # Right-hand rule:
    #   +X rot rotates +Y(up) -> +Z(fwd) => FORWARD PITCH (hunch)!
    #   +Y rot rotates +Z(fwd) -> +X(left) => YAW LEFT!
    #   +Z rot rotates +X(left) -> +Y(up) => ROLL RIGHT (drops right hip)!
    r_pelvis_rest = arm_obj.data.bones["pelvis"].matrix_local.to_3x3()
    r_pelvis_delta = Euler(tuple(math.radians(a) for a in pelvis_euler_deg), "XYZ").to_matrix()
    _set_bone_world_loc_rot(arm_obj, "pelvis", pelvis_pos, r_pelvis_rest @ r_pelvis_delta)

    # Distribute hunch & counter-twist smoothly across spine_01..03 (30%, 38%, 32%)
    weights = (0.30, 0.38, 0.32)
    for bname, w in zip(("spine_01", "spine_02", "spine_03"), weights):
        _set_bone_local_euler(arm_obj, bname, (spine_pitch_deg * w, spine_yaw_deg * w, spine_roll_deg * w))

    # Neck & head counter-pitch upward so eyes glare straight ahead!
    _set_bone_local_euler(arm_obj, "neck_01", (head_counter_pitch_deg * 0.52, head_yaw_deg * 0.45, head_roll_deg * 0.4))
    _set_bone_local_euler(arm_obj, "head", (head_counter_pitch_deg * 0.48, head_yaw_deg * 0.55, head_roll_deg * 0.6))
    _set_bone_local_euler(arm_obj, "jaw", (0.0, 0.0, 0.0))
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
    """Solve 2-bone IK for both arms and aim right cleaver hand + left feral claw."""
    _set_bone_local_euler(arm_obj, "clavicle_r", clav_r_deg)
    _set_bone_local_euler(arm_obj, "clavicle_l", clav_l_deg)
    bpy.context.view_layer.update()

    # Right arm (Cleaver): bend elbow outward/back-down
    _solve_two_bone_ik(arm_obj, "upperarm_r", "lowerarm_r", hand_r_world, elbow_r_pole, z_sign=1.0)
    _orient_weapon_hand(arm_obj, r_socket_bl, blade_tip_dir, blade_edge_hint)

    # Left arm (Feral claw): bend elbow outward/back-down
    _solve_two_bone_ik(arm_obj, "upperarm_l", "lowerarm_l", hand_l_world, elbow_l_pole, z_sign=1.0)
    r_hl = _basis_from_y_and_z_hint(hand_l_fwd_dir, Vector((-0.65, -0.55, -0.40)))
    _set_bone_world_rot(arm_obj, "hand_l", r_hl)
    bpy.context.view_layer.update()


def _enforce_quat_continuity_and_key(arm_obj: bpy.types.Object, frame: int, prev_quats: dict[str, Quaternion]) -> None:
    """Insert clean quaternion + location keyframes with shortest-arc hemisphere continuity."""
    for pb in arm_obj.pose.bones:
        if pb.rotation_mode != "QUATERNION":
            q = pb.rotation_euler.to_quaternion()
            pb.rotation_mode = "QUATERNION"
            pb.rotation_quaternion = q
        q = pb.rotation_quaternion.normalized()
        prev = prev_quats.get(pb.name)
        if prev is not None and q.dot(prev) < 0.0:
            q = -q
        pb.rotation_quaternion = q
        prev_quats[pb.name] = q.copy()
        pb.keyframe_insert(data_path="rotation_quaternion", frame=frame)
        if pb.name in ("root", "pelvis"):
            pb.keyframe_insert(data_path="location", frame=frame)


def _author_idle(arm_obj: bpy.types.Object, r_socket_bl: Matrix) -> dict:
    """Author A_Goblin_Idle: forward-facing (|chestYaw|<=15 deg), low hunched feral combat idle, 2.000 s."""
    intervals = 120  # 2.000 s @ 60 FPS
    act = bpy.data.actions.new("A_Goblin_Idle")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0

    # Wide, coiled, forward-facing feral stance (staggered slightly without blading the chest!)
    ball_l = Vector((17.5, -13.5, REST_BALL_Z))
    ball_r = Vector((-18.0, -3.5, REST_BALL_Z))
    yaw_l = math.radians(14.0)
    yaw_r = math.radians(-16.0)
    ankle_l = Vector((ball_l.x - 2.5 * math.cos(yaw_l) - 14.2 * math.sin(yaw_l),
                      ball_l.y - 2.5 * math.sin(yaw_l) + 14.2 * math.cos(yaw_l), REST_FOOT_Z))
    ankle_r = Vector((ball_r.x + 2.5 * math.cos(yaw_r) - 14.2 * math.sin(yaw_r),
                      ball_r.y + 2.5 * math.sin(yaw_r) + 14.2 * math.cos(yaw_r), REST_FOOT_Z))

    for f in range(intervals + 1):
        p = (f % intervals) / float(intervals)  # Exact periodicity: f=intervals matches f=0 identically!
        w1 = 2.0 * math.pi * p
        w2 = 4.0 * math.pi * p
        breath = math.sin(w1)
        shift = math.sin(w1 - 0.65)
        micro = math.sin(w2 + 0.4)

        # Low coiled pelvis (~59.5 cm) with organic feral breathing & subtle lateral weight shift
        pelvis_pos = Vector((
            1.6 * shift,
            0.6 + 1.1 * math.cos(w1),
            59.8 + 1.6 * breath + 0.35 * micro,
        ))
        pelvis_euler = (
            12.5 + 1.1 * breath,  # forward pitch
            -3.0 + 1.8 * shift,   # slight natural asymmetry, chest stays dead-forward!
            1.4 * shift,          # subtle hip roll
        )
        # Spine hunches forward +28 deg (total ~40.5 deg predatory crouch), counter-yaws so chest faces forward!
        spine_pitch = 28.0 + 2.0 * breath
        spine_yaw = 3.0 - 1.5 * shift
        spine_roll = -1.2 * shift
        head_cpitch = -36.5 - 2.2 * breath
        head_yaw = 1.2 * math.sin(w1 + 0.9)
        head_roll = 2.2 * math.sin(w1 + 0.3)

        _set_spine_and_head(
            arm_obj, pelvis_pos, pelvis_euler,
            spine_pitch, spine_yaw, spine_roll,
            head_cpitch, head_yaw, head_roll,
        )

        # Solve legs to rock-solid stationary feet (0.00 cm contact error, 0.00 cm slide!)
        _, _, s_l = _solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ankle_l, Vector((0.35, -1.0, 0.15)), z_sign=1.0)
        _pose_foot_and_ball(arm_obj, "l", ankle_l, ball_l, yaw_l, 0.0)
        _, _, s_r = _solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ankle_r, Vector((-0.38, -1.0, 0.15)), z_sign=1.0)
        _pose_foot_and_ball(arm_obj, "r", ankle_r, ball_r, yaw_r, 0.0)
        max_stretch = max(max_stretch, s_l, s_r)

        # Right hand: cleaver held clearly readable at mid-chest/rib height (~82 cm, +22 cm above pelvis!)
        hand_r = Vector((
            -22.5 + 1.0 * shift,
            -23.5 - 1.4 * breath,
            82.0 + 2.0 * breath + 0.4 * micro,
        ))
        # Blade points forward-up-and-slightly-inward across right guard; cutting edge forward-down-out
        blade_tip = Vector((0.20 + 0.04 * shift, -0.82, 0.54 + 0.04 * breath))
        blade_edge = Vector((-0.35, -0.82, -0.45))

        # Left hand: feral clawed off-hand poised forward at lower-chest height (~77 cm)
        hand_l = Vector((
            23.0 + 1.1 * shift,
            -25.0 - 1.5 * math.sin(w1 + 0.3),
            76.5 + 1.8 * breath - 0.4 * micro,
        ))
        _pose_arms(
            arm_obj, r_socket_bl,
            hand_r, Vector((-0.45, 0.42, -0.90)), blade_tip, blade_edge,
            hand_l, Vector((0.45, 0.42, -0.90)), Vector((-0.15, -0.92, -0.35)),
            clav_r_deg=(2.0, -3.0, -2.0), clav_l_deg=(2.0, 3.0, 2.0),
        )
        apply_combat_hand_pose(arm_obj)
        _enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_action_fbx(arm_obj, "A_Goblin_Idle", intervals, {"target_speed_cms": 0.0, "max_leg_stretch": round(max_stretch, 3)})


def _author_locomotion_clip(
    arm_obj: bpy.types.Object,
    r_socket_bl: Matrix,
    clip_name: str,
    is_run: bool,
    dir_bl_xy: tuple[float, float],
    speed_cms: float,
) -> dict:
    """Author a grounded 8-dir Goblin skitter-trot Walk or bounding predator Run clip."""
    # Exact even frame intervals for symmetric Foot_L_Down (frame 0) and Foot_R_Down (half-cycle)
    intervals = 26 if is_run else 28
    cycle_s = intervals / float(FPS)
    duty = 0.28 if is_run else 0.42

    travel_dir = Vector((dir_bl_xy[0], dir_bl_xy[1], 0.0)).normalized()
    fwd_comp = -travel_dir.y  # +1 for F, -1 for B, 0 for L/R
    lat_comp = travel_dir.x   # +1 for L, -1 for R

    act = bpy.data.actions.new(clip_name)
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    clear_pose(arm_obj)

    prev_quats: dict[str, Quaternion] = {}
    max_stretch = 0.0
    min_hand_r_z = 999.0
    min_hand_l_z = 999.0

    # Stance geometry calibrated to prevent cross-stepping & hyperextension in all 8 directions
    stance_x = (16.5 if is_run else 16.0) + 1.8 * abs(lat_comp)
    stance_y_bias = (2.5 if is_run else 1.5) - 3.0 * fwd_comp
    swing_lift = (14.5 if is_run else 11.5) * (0.88 + 0.12 * abs(fwd_comp))
    heel_peel = 4.2 if is_run else 3.5
    strike_heel_lift = 1.2 if is_run else 1.0

    for f in range(intervals + 1):
        p = (f % intervals) / float(intervals)  # L strikes at p=0.0, R strikes at p=0.5
        w1 = 2.0 * math.pi * p
        w2 = 4.0 * math.pi * p  # Double-frequency vertical bounce (2 bounces per L+R stride!)

        # Pelvis vertical bounce:
        #   - Cushioned LOWEST right after each footstrike (p ≈ 0.12 and p ≈ 0.62 -> cos(w2 - 0.75) = -1)
        #   - Spring HIGHEST during push-off / bounding flight (p ≈ 0.37 and p ≈ 0.87)
        if is_run:
            # Explosive two-legged bounding lope: deep coiled cushion (54.5 cm) -> soaring bound (62.8 cm)!
            pelvis_z = 58.6 - 4.1 * math.cos(w2 - 0.72)
            pelvis_x = 2.6 * math.sin(w1 + 0.35)
            pelvis_y = -2.2 * fwd_comp + 2.4 * math.sin(w2 - 0.3) * fwd_comp
            pelvis_pitch = 17.5 + 2.5 * fwd_comp - 2.6 * math.cos(w2 - 0.5)
            pelvis_yaw = 10.5 * math.cos(w1) + 7.5 * lat_comp
            pelvis_roll = 4.5 * math.sin(w1)
            spine_pitch = 30.0 + 2.0 * fwd_comp + 2.0 * math.cos(w2 - 0.6)
            # Counter-rotate chest so |chestYaw| stays <= 11 deg (forward-locked hunter!)
            spine_yaw = -7.5 * math.cos(w1) - 6.0 * lat_comp
            spine_roll = -3.8 * math.sin(w1)
            head_cpitch = -(pelvis_pitch + spine_pitch - 6.0)
            head_yaw = -2.5 * math.cos(w1) - 1.5 * lat_comp
            head_roll = -1.5 * math.sin(w1)
        else:
            # Low hunched feral skitter-trot: crisp predatory bob (57.2..61.4 cm), quick elastic forefoot steps!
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

        # Solve both legs via exact ground-locked forefoot trajectories
        ank_l, ball_l, yaw_l, toe_l = _build_foot_trajectory(
            p, "l", speed_cms, cycle_s, duty, travel_dir,
            stance_x, stance_y_bias, swing_lift, heel_peel, strike_heel_lift, 12.0, is_run,
        )
        ank_r, ball_r, yaw_r, toe_r = _build_foot_trajectory(
            p + 0.5, "r", speed_cms, cycle_s, duty, travel_dir,
            stance_x, stance_y_bias, swing_lift, heel_peel, strike_heel_lift, 12.0, is_run,
        )

        # Outward-splayed predatory knees (bow-legged goblin skitter, never knock-kneed!)
        pole_l = Vector((0.42, -1.0, 0.20))
        pole_r = Vector((-0.42, -1.0, 0.20))
        _, _, s_l = _solve_two_bone_ik(arm_obj, "thigh_l", "calf_l", ank_l, pole_l, z_sign=1.0)
        _pose_foot_and_ball(arm_obj, "l", ank_l, ball_l, yaw_l, toe_l)
        _, _, s_r = _solve_two_bone_ik(arm_obj, "thigh_r", "calf_r", ank_r, pole_r, z_sign=1.0)
        _pose_foot_and_ball(arm_obj, "r", ank_r, ball_r, yaw_r, toe_r)
        max_stretch = max(max_stretch, s_l, s_r)

        # Arms & weapon carriage:
        #   - Right arm swings forward when LEFT leg plants (p=0 -> cos(w1)=+1), back when RIGHT leg plants!
        #   - Cleaver hand stays CLEARLY READABLE above pelvis/waist Z on 100% of frames!
        swing_r = math.cos(w1)   # +1 at L strike (R arm forward), -1 at R strike (R arm back)
        swing_l = -math.cos(w1)  # +1 at R strike (L arm forward), -1 at L strike (L arm back)

        if is_run:
            # Bounding predator sprint (two-legged, NO all-fours!):
            #   - Cleaver held forward-ready at chest/rib height (~75-83 cm, ALWAYS > pelvis_z!)
            #   - Off-hand reaches low-forward for predatory balance (~55-68 cm, well above floor!)
            hand_r = Vector((
                -23.5 - 1.5 * swing_r,
                -22.0 - 6.5 * swing_r,
                77.0 + 3.0 * swing_r - 2.2 * math.cos(w2 - 0.72),
            ))
            blade_tip = Vector((0.18 - 0.06 * swing_r, -0.84, 0.48 + 0.08 * swing_r))
            blade_edge = Vector((-0.42, -0.78, -0.46))

            hand_l = Vector((
                23.5 + 2.2 * swing_l,
                -23.0 - 10.0 * swing_l,
                61.0 + 5.5 * swing_l - 2.8 * math.cos(w2 - 0.72),
            ))
            hl_dir = Vector((-0.18, -0.88 - 0.10 * swing_l, -0.42 + 0.12 * swing_l))
            clav_r = (4.0 + 2.0 * swing_r, -4.0, -3.0)
            clav_l = (5.0 + 2.5 * swing_l, 4.0, 3.0)
        else:
            # Hunched skitter-trot walk:
            #   - Cleaver held clearly ready at chest/rib height (~78-85 cm, +20 cm above pelvis!)
            #   - Left feral claw counter-pumps at lower-chest height (~72-80 cm)
            hand_r = Vector((
                -23.0 - 1.5 * swing_r,
                -23.5 - 5.5 * swing_r,
                81.0 + 2.2 * swing_r - 1.6 * math.cos(w2 - 0.65),
            ))
            blade_tip = Vector((0.20 - 0.06 * swing_r, -0.82, 0.52 + 0.07 * swing_r))
            blade_edge = Vector((-0.38, -0.80, -0.46))

            hand_l = Vector((
                23.5 + 1.8 * swing_l,
                -24.0 - 7.5 * swing_l,
                74.5 + 3.5 * swing_l - 1.8 * math.cos(w2 - 0.65),
            ))
            hl_dir = Vector((-0.15, -0.90, -0.38 + 0.08 * swing_l))
            clav_r = (3.0 + 1.5 * swing_r, -3.0, -2.5)
            clav_l = (3.0 + 2.0 * swing_l, 3.0, 2.5)

        min_hand_r_z = min(min_hand_r_z, float(hand_r.z))
        min_hand_l_z = min(min_hand_l_z, float(hand_l.z))

        # Strong downward-outward elbow poles so elbows tuck anatomically beside the ribs (never chicken-winging up!)
        _pose_arms(
            arm_obj, r_socket_bl,
            hand_r, Vector((-0.45, 0.45, -0.92)), blade_tip, blade_edge,
            hand_l, Vector((0.45, 0.45, -0.92)), hl_dir,
            clav_r_deg=clav_r, clav_l_deg=clav_l,
        )
        apply_combat_hand_pose(arm_obj)
        _enforce_quat_continuity_and_key(arm_obj, f, prev_quats)

    return _export_action_fbx(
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


def _export_action_fbx(arm_obj: bpy.types.Object, clip_name: str, intervals: int, meta: dict) -> dict:
    """Export the active action on arm_obj at exact 60 FPS (frames 0..intervals) as UE5-ready FBX."""
    OUT_FBX_DIR.mkdir(parents=True, exist_ok=True)
    out_fbx = OUT_FBX_DIR / f"{clip_name}.fbx"
    scene = bpy.context.scene
    enforce_ue5_scene_units_and_fps(FPS)
    scene.frame_start = 0
    scene.frame_end = intervals
    scene.frame_set(0)

    select_only([arm_obj], active=arm_obj)
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        object_types={"ARMATURE"},
        add_leaf_bones=False,
        primary_bone_axis="Y",
        secondary_bone_axis="X",
        armature_nodetype="NULL",
        bake_anim=True,
        bake_anim_use_all_bones=True,
        bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False,
        bake_anim_force_startend_keying=True,
        bake_anim_step=1.0,
        bake_anim_simplify_factor=0.0,
        path_mode="AUTO",
        embed_textures=False,
    )
    if not out_fbx.is_file() or out_fbx.stat().st_size == 0:
        raise RuntimeError(f"Failed exporting {out_fbx}")

    # Clean up action before next clip
    act = arm_obj.animation_data.action
    arm_obj.animation_data.action = None
    if act is not None:
        bpy.data.actions.remove(act)

    meta["fbx"] = str(out_fbx)
    meta["intervals"] = intervals
    print(f"[AUTHOR_OK] {clip_name:18s} frames=0..{intervals} meta={meta}")
    return meta


# Exact Option A locomotion table (Blender XY: Forward=-Y, Left=+X, Right=-X, Back=+Y)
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
    # Build canonical 54-bone Goblin armature and scale cleanly 100x to UE5 1:1 cm (matches rig_goblin_ue5.py)
    arm_obj = create_ue5_goblin_armature()
    enforce_ue5_scene_units_and_fps(FPS)
    select_only([arm_obj], active=arm_obj)
    arm_obj.scale = (100.0, 100.0, 100.0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    r_socket_bl = _load_weapon_socket_rot_bl()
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
