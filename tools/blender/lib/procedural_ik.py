"""Reusable Blender 5.2 procedural IK, grounded foot trajectory, weapon-aim, and quaternion-keying
helpers for UE 5.9 1:1 cm creature locomotion and combat authoring.

Extracted from tools/blender/author_goblin_skitter_loco.py so Wave 2 monster animation reworks
(Highland Troll, etc.) share the exact same singularity-free analytical two-bone IK, ground-speed-
matched forefoot trajectory solver, socket-contract weapon aiming, and shortest-arc keying.
"""
from __future__ import annotations

import json
import math
from pathlib import Path
from typing import Iterable

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector


def clamp(v: float, lo: float, hi: float) -> float:
    return lo if v < lo else (hi if v > hi else v)


def smoothstep(t: float) -> float:
    t = clamp(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def smootherstep(t: float) -> float:
    t = clamp(t, 0.0, 1.0)
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0)


def basis_from_y_and_z_hint(y_dir: Vector, z_hint: Vector) -> Matrix:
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


def set_bone_world_rot(arm_obj: bpy.types.Object, bone_name: str, target_rot3: Matrix) -> None:
    """Set a pose bone's local quaternion so its armature-space orientation matches target_rot3 exactly."""
    pb = arm_obj.pose.bones[bone_name]
    b = pb.bone
    if pb.parent is not None:
        m_ref = pb.parent.matrix @ pb.parent.bone.matrix_local.inverted() @ b.matrix_local
    else:
        m_ref = b.matrix_local
    r_basis = m_ref.to_3x3().inverted() @ target_rot3
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = r_basis.to_quaternion().normalized()


def set_bone_world_loc_rot(
    arm_obj: bpy.types.Object,
    bone_name: str,
    world_pos: Vector,
    target_rot3: Matrix,
) -> None:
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


def set_bone_local_euler(arm_obj: bpy.types.Object, bone_name: str, deg_xyz: tuple[float, float, float]) -> None:
    pb = arm_obj.pose.bones[bone_name]
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = Euler(tuple(math.radians(a) for a in deg_xyz), "XYZ").to_quaternion()


def solve_two_bone_ik(
    arm_obj: bpy.types.Object,
    upper_name: str,
    lower_name: str,
    target_world: Vector,
    pole_dir_world: Vector,
    z_sign: float = 1.0,
) -> tuple[Vector, Vector, float]:
    """Singularity-free analytical 2-bone world-space IK solver using a constant bend-plane normal.

    Returns (mid_joint_world, end_pos_world, raw_stretch_ratio).
    """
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
    d = clamp(raw_dist, min_d, max_d)
    u_dir = to_tgt.normalized() if raw_dist > 1e-5 else Vector((0.0, 0.0, -1.0))

    bend_dir = pole_dir_world - u_dir * pole_dir_world.dot(u_dir)
    if bend_dir.length < 1e-5:
        bend_dir = Vector((0.0, -1.0, 0.0)) - u_dir * (-u_dir.y)
    bend_dir.normalize()

    cos_a = clamp((l1 * l1 + d * d - l2 * l2) / (2.0 * l1 * d), -1.0, 1.0)
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))
    p_mid = p_root + u_dir * (l1 * cos_a) + bend_dir * (l1 * sin_a)
    p_end = p_root + u_dir * d

    # Constant outward normal to the IK bend plane prevents 180 deg twist flips at deep flexion.
    plane_n = u_dir.cross(bend_dir)
    if plane_n.length < 1e-5:
        plane_n = Vector((1.0, 0.0, 0.0))
    else:
        plane_n.normalize()

    u_seg = (p_mid - p_root).normalized()
    z_u = plane_n.cross(u_seg).normalized()
    set_bone_world_rot(arm_obj, upper_name, basis_from_y_and_z_hint(u_seg, z_u * z_sign))
    bpy.context.view_layer.update()

    p_mid_actual = pb_l.matrix.translation.copy()
    l_seg = (p_end - p_mid_actual).normalized()
    z_l = plane_n.cross(l_seg).normalized()
    set_bone_world_rot(arm_obj, lower_name, basis_from_y_and_z_hint(l_seg, z_l * z_sign))
    bpy.context.view_layer.update()
    return p_mid_actual, p_end, stretch_ratio


def pose_foot_and_ball(
    arm_obj: bpy.types.Object,
    side: str,
    ankle_pos: Vector,
    ball_pos: Vector,
    foot_yaw_rad: float,
    toe_pitch_deg: float = 0.0,
) -> None:
    """Orient foot_{side} from ankle->ball and keep ball_{side} grounded flat along foot_yaw_rad."""
    up_hint = Vector((0.0, 0.0, 1.0))
    set_bone_world_rot(arm_obj, f"foot_{side}", basis_from_y_and_z_hint(ball_pos - ankle_pos, up_hint))
    bpy.context.view_layer.update()

    fwd_xy = Vector((-math.sin(foot_yaw_rad), -math.cos(foot_yaw_rad), 0.0)).normalized()
    pitch_rad = math.radians(toe_pitch_deg)
    toe_dir = (fwd_xy * math.cos(pitch_rad) + Vector((0.0, 0.0, -math.sin(pitch_rad)))).normalized()
    set_bone_world_rot(arm_obj, f"ball_{side}", basis_from_y_and_z_hint(toe_dir, up_hint))
    bpy.context.view_layer.update()


def load_socket_matrix_blender(contract_path: str | Path, rig_key: str, socket_name: str) -> Matrix:
    """Load a socket's full 4x4 transform in Blender parent-bone space from canonical socket_contract.json."""
    data = json.loads(Path(contract_path).read_text(encoding="utf-8"))
    rig_block = data[rig_key]
    spec = rig_block["sockets"][socket_name] if "sockets" in rig_block else rig_block[socket_name]
    ux = Vector(spec["axis_x"]).normalized()
    uy = Vector(spec["axis_y"]).normalized()
    uz = Vector(spec["axis_z"]).normalized()
    loc = Vector(spec["location_cm"])
    m_ue = Matrix((
        (ux.x, uy.x, uz.x, loc.x),
        (ux.y, uy.y, uz.y, loc.y),
        (ux.z, uy.z, uz.z, loc.z),
        (0.0,  0.0,  0.0,  1.0),
    ))
    # UE5 FBX import mirrors Y: M_bl = S @ M_ue @ S where S = diag(1, -1, 1, 1)
    s = Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
    return s @ m_ue @ s


def load_socket_rot_blender(contract_path: str | Path, rig_key: str, socket_name: str) -> Matrix:
    """Load a socket's 3x3 rotation in Blender parent-bone space from canonical socket_contract.json."""
    return load_socket_matrix_blender(contract_path, rig_key, socket_name).to_3x3()


def set_root_world_yaw(
    arm_obj: bpy.types.Object,
    yaw_rad: float,
    root_loc: Vector | None = None,
) -> None:
    """Rotate `root` bone around world +Z by `yaw_rad` (+Z = Left in Blender -Y front -> Left in UE5 +Y front)."""
    r_rest = arm_obj.data.bones["root"].matrix_local.to_3x3()
    r_world = Matrix.Rotation(yaw_rad, 3, "Z") @ r_rest
    pos = root_loc if root_loc is not None else Vector((0.0, 0.0, 0.0))
    set_bone_world_loc_rot(arm_obj, "root", pos, r_world)


def ankle_from_ball(
    ball_pos: Vector,
    side: str,
    foot_yaw_rad: float,
    heel_lift_cm: float = 0.0,
    *,
    foot_len_xy: float = 14.2,
    ankle_drop_dz: float = 7.0,
    ball_lat_offset: float = 2.5,
) -> Vector:
    """Compute ankle world position from ball position, foot yaw, and heel lift preserving rigid foot length."""
    sx = 1.0 if side == "l" else -1.0
    ball_to_ankle_xy = Vector((
        -sx * ball_lat_offset * math.cos(foot_yaw_rad) - foot_len_xy * math.sin(foot_yaw_rad),
        -sx * ball_lat_offset * math.sin(foot_yaw_rad) + foot_len_xy * math.cos(foot_yaw_rad),
        0.0,
    ))
    ball_to_ankle_len = math.hypot(foot_len_xy, ankle_drop_dz)
    dz = clamp(ankle_drop_dz + heel_lift_cm, 3.0, ball_to_ankle_len * 0.96)
    horiz = math.sqrt(max(1.0, ball_to_ankle_len * ball_to_ankle_len - dz * dz))
    dir_xy = ball_to_ankle_xy.normalized()
    return Vector((ball_pos.x + dir_xy.x * horiz, ball_pos.y + dir_xy.y * horiz, ball_pos.z + dz))


def build_turn_foot_step(
    frame: float,
    side: str,
    waypoints: list[tuple[Vector, float, float, float]],
    lift_cm: float = 11.5,
    *,
    rest_ball_z: float = 2.5,
    foot_len_xy: float = 14.2,
    ankle_drop_dz: float = 7.0,
    ball_lat_offset: float = 2.5,
) -> tuple[Vector, Vector, float, float]:
    """Compute world-space (ankle_pos, ball_pos, foot_yaw_rad, toe_pitch_deg) for a multi-step grounded pivot turn.

    `waypoints` is a list of `(ball_xy_pos, foot_yaw_rad, step_start_f, step_end_f)` entries:
      - Entry 0 is the initial planted pose (step_start_f/step_end_f ignored).
      - Entry k (k >= 1) lifts the foot on `(step_start_f, step_end_f)` from waypoint k-1 to waypoint k and stays
        100% locked in world XY/Z outside the lift window (0.00 cm planted world slide).
    """
    ball_pos = waypoints[0][0].copy()
    ball_pos.z = rest_ball_z
    foot_yaw = waypoints[0][1]
    heel_lift = 0.0
    toe_pitch = 0.0

    for k in range(1, len(waypoints)):
        prev_p, prev_y, _, _ = waypoints[k - 1]
        next_p, next_y, f0, f1 = waypoints[k]
        if frame <= f0:
            break
        if frame >= f1:
            ball_pos = next_p.copy()
            ball_pos.z = rest_ball_z
            foot_yaw = next_y
            heel_lift = 0.0
            toe_pitch = 0.0
            continue
        u = clamp((frame - f0) / max(1e-6, f1 - f0), 0.0, 1.0)
        s = smootherstep(u)
        ball_xy = prev_p.lerp(next_p, s)
        su = math.sin(math.pi * u)
        z_shape = su ** 1.35
        ball_pos = Vector((ball_xy.x, ball_xy.y, rest_ball_z + lift_cm * z_shape))
        foot_yaw = prev_y + (next_y - prev_y) * s
        heel_lift = 3.0 * (su ** 1.5)
        toe_pitch = 8.0 * (su ** 1.5)
        break

    ank = ankle_from_ball(
        ball_pos, side, foot_yaw, heel_lift,
        foot_len_xy=foot_len_xy, ankle_drop_dz=ankle_drop_dz, ball_lat_offset=ball_lat_offset,
    )
    return ank, ball_pos, foot_yaw, toe_pitch


def orient_weapon_hand(
    arm_obj: bpy.types.Object,
    hand_bone: str,
    r_socket_bl: Matrix,
    blade_tip_world: Vector,
    edge_hint_world: Vector,
) -> None:
    """Orient `hand_bone` so the socket's +Z axis aims along blade_tip_world and +X along edge_hint_world."""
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
    set_bone_world_rot(arm_obj, hand_bone, r_weap_world @ r_socket_bl.transposed())
    bpy.context.view_layer.update()


def build_biped_foot_trajectory(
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
    *,
    rest_ball_z: float = 2.5,
    foot_len_xy: float = 14.2,
    ankle_drop_dz: float = 7.0,
    ball_lat_offset: float = 2.5,
    ball_center_y_offset: float = -7.5,
    lat_stagger_y: float = 4.5,
    peel_start: float | None = None,
    vel_match: float = 0.96,
    swing_z_exp: float = 1.85,
    swing_heel_kick: float | None = None,
) -> tuple[Vector, Vector, float, float]:
    """Compute C1-smooth, ground-speed-matched (ankle_pos, ball_pos, foot_yaw_rad, toe_pitch_deg) at phase in [0, 1).

    During stance p in [0, duty]: forefoot ball stays locked to Z = rest_ball_z moving at exact -speed_cms * travel_dir_bl
    (touch-down cushion -> flat grounded mid-stance -> multi-frame toe-off heel peel).
    During swing p in [duty, 1): cubic Hermite XY matches ground velocity at both toe-off and landing retraction
    while a C1 finite-slope vertical arc clears planted_height_cm on frame 1 without single-frame rotation snaps.
    """
    sx = 1.0 if side == "l" else -1.0
    p = phase % 1.0
    t_stance = duty * cycle_s
    t_swing = (1.0 - duty) * cycle_s
    d_stance = speed_cms * t_stance
    v_ground = -travel_dir_bl * speed_cms

    lat_mag = abs(travel_dir_bl.x)
    stagger_y = -sx * lat_stagger_y * lat_mag
    travel_yaw = math.atan2(-travel_dir_bl.x, -travel_dir_bl.y)
    yaw_blend = 0.22 if is_run else 0.16
    clamped_ty = clamp(math.degrees(travel_yaw), -75.0, 75.0) * yaw_blend
    foot_yaw_rad = math.radians(sx * foot_yaw_deg + clamped_ty)

    ball_to_ankle_xy_flat = Vector((
        -sx * ball_lat_offset * math.cos(foot_yaw_rad) - foot_len_xy * math.sin(foot_yaw_rad),
        -sx * ball_lat_offset * math.sin(foot_yaw_rad) + foot_len_xy * math.cos(foot_yaw_rad),
        0.0,
    ))
    ball_to_ankle_len = math.hypot(foot_len_xy, ankle_drop_dz)

    ball_center = Vector((sx * stance_x, stance_y_bias + stagger_y + ball_center_y_offset, rest_ball_z))
    ball_start = ball_center + travel_dir_bl * (0.50 * d_stance)
    ball_end = ball_center - travel_dir_bl * (0.50 * d_stance)

    def _ankle_from_ball(ball_p: Vector, heel_lift: float) -> Vector:
        dz = clamp(ankle_drop_dz + heel_lift, 3.0, ball_to_ankle_len * 0.96)
        horiz = math.sqrt(max(1.0, ball_to_ankle_len * ball_to_ankle_len - dz * dz))
        dir_xy = ball_to_ankle_xy_flat.normalized()
        return Vector((ball_p.x + dir_xy.x * horiz, ball_p.y + dir_xy.y * horiz, ball_p.z + dz))

    if p <= duty:
        s = p / max(1e-6, duty)
        ball_xy = ball_start.lerp(ball_end, s)
        ball_pos = Vector((ball_xy.x, ball_xy.y, rest_ball_z))

        peel_s = peel_start if peel_start is not None else (0.45 if is_run else 0.62)
        if s < 0.12:
            heel_lift = strike_heel_lift_cm * (1.0 - smootherstep(s / 0.12))
        elif s <= peel_s:
            heel_lift = 0.0
        else:
            heel_lift = heel_peel_cm * smootherstep((s - peel_s) / max(1e-5, 1.0 - peel_s))
        return _ankle_from_ball(ball_pos, heel_lift), ball_pos, foot_yaw_rad, 0.0

    u = (p - duty) / max(1e-6, 1.0 - duty)
    m0 = v_ground * t_swing * vel_match
    m1 = v_ground * t_swing * vel_match
    h00 = 2 * u * u * u - 3 * u * u + 1
    h10 = u * u * u - 2 * u * u + u
    h01 = -2 * u * u * u + 3 * u * u
    h11 = u * u * u - u * u
    ball_xy = ball_end * h00 + m0 * h10 + ball_start * h01 + m1 * h11
    ball_xy = ball_xy + Vector((sx * (2.0 + 3.5 * lat_mag) * math.sin(math.pi * u), 0.0, 0.0))

    su = math.sin(math.pi * u)
    z_shape = 1.0 - (1.0 - su) ** swing_z_exp
    ball_pos = Vector((ball_xy.x, ball_xy.y, rest_ball_z + swing_lift_cm * z_shape))

    kick_amp = swing_heel_kick if swing_heel_kick is not None else (3.5 if is_run else 2.2)
    kick_peak = kick_amp * (su ** 1.45)
    base_lift = heel_peel_cm * (1.0 - smootherstep(u)) + strike_heel_lift_cm * smootherstep(u)
    heel_lift = clamp(base_lift + kick_peak, 0.0, max(9.5, heel_peel_cm + kick_amp + 1.0))
    toe_pitch = (14.0 if is_run else 10.0) * (su ** 1.35)
    return _ankle_from_ball(ball_pos, heel_lift), ball_pos, foot_yaw_rad, toe_pitch


def enforce_quat_continuity_and_key(
    arm_obj: bpy.types.Object,
    frame: int,
    prev_quats: dict[str, Quaternion],
    loc_bones: Iterable[str] = ("root", "pelvis"),
) -> None:
    """Insert quaternion + root/pelvis location keyframes with shortest-arc hemisphere continuity."""
    loc_set = set(loc_bones)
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
        if pb.name in loc_set:
            pb.keyframe_insert(data_path="location", frame=frame)
