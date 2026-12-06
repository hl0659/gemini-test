#!/usr/bin/env python3
"""
Ashen Spire — Phase 2C Canonical SOMA (77-joint) -> Rival Knight Retargeter & Biomechanics QA
=============================================================================================
Retargets canonical SOMA v0.3.3 world-space joint transforms (`*_soma.npz` from NVIDIA GEM-X
or Kimodo) onto `SKM_Enemy_Swordsman` (22-bone rig today, extensible to Phase 2D full-finger
canonical humanoid) with:
  1. True world-space delta retargeting + exact T/A-pose rest-offset alignment Q_align(b)
  2. Canonical +Y forward heading normalization
  3. 30 FPS -> 60 FPS continuous quaternion SLERP / cubic spline resampling
  4. Zero-phase Gaussian smoothing on torso/neck/head/clavicles (kills monocular jitter)
  5. Per-frame lowest-foot Z=0 ground clamping (measured against real rest boot sole height)
  6. Mode-specific root & loop handling:
       - idle_loop         : drift removal + cyclic loop closure
       - walk_inplace      : automatic 2-step stride cycle extraction + linear forward speed
                             removal + natural_walk_speed_cm_s measurement + cyclic loop closure
       - attack_rootmotion : grounded horizontal lunge extracted onto `root` bone (`root.z=0`)
  7. 100x UE 5.9 cm FBX export (`tools/blender/lib/ue5_fbx_export.py`)
  8. Deterministic Biomechanics QA JSON + dense 12-16 frame (~8-10 FPS) contact strip render!

Usage (Blender 5.2 headless):
  blender -b --python tools/blender/retarget_soma_to_knight.py -- \
      --manifest ArtSource/Motion/gemx_test/retarget_core3.json
"""

from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path
from typing import Any

import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector
import os
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO_ROOT = Path(_REPO)
sys.path.insert(0, str(REPO_ROOT / "tools" / "blender"))

BLEND_PATH = REPO_ROOT / "ArtSource" / "Blends" / "SKM_Enemy_Swordsman.blend"
OUT_ANIM_DIR = REPO_ROOT / "ArtSource" / "Exports" / "Phase2C_RivalKnight"

# SOMA 77-joint -> SKM_Enemy_Swordsman bone map:
# target_bone: (soma_joint, soma_child_for_axis_align)
BONE_MAP: dict[str, tuple[str, str | None]] = {
    "pelvis":     ("Hips",          "Spine1"),
    "spine_01":   ("Spine2",        "Chest"),
    "spine_02":   ("Chest",         "Neck1"),
    "neck_01":    ("Neck1",         "Head"),
    "head":       ("Head",          "HeadEnd"),
    "clavicle_l": ("LeftShoulder",  "LeftArm"),
    "upperarm_l": ("LeftArm",       "LeftForeArm"),
    "lowerarm_l": ("LeftForeArm",   "LeftHand"),
    "hand_l":     ("LeftHand",      None),
    "clavicle_r": ("RightShoulder", "RightArm"),
    "upperarm_r": ("RightArm",      "RightForeArm"),
    "lowerarm_r": ("RightForeArm",  "RightHand"),
    "hand_r":     ("RightHand",     None),
    "thigh_l":    ("LeftLeg",       "LeftShin"),
    "calf_l":     ("LeftShin",      "LeftFoot"),
    "foot_l":     ("LeftFoot",      "LeftToeBase"),
    "thigh_r":    ("RightLeg",      "RightShin"),
    "calf_r":     ("RightShin",     "RightFoot"),
    "foot_r":     ("RightFoot",     "RightToeBase"),
}

# Hierarchical evaluation order
BONE_ORDER = [
    "pelvis",
    "spine_01", "spine_02", "neck_01", "head",
    "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l",
    "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
    "thigh_l", "calf_l", "foot_l",
    "thigh_r", "calf_r", "foot_r",
]


# ---------------------------------------------------------------------------
# Rotation / Signal Utilities (pure NumPy + mathutils)
# ---------------------------------------------------------------------------

def mat3_to_quat_np(R: np.ndarray) -> np.ndarray:
    """Convert (..., 3, 3) rotation matrices to unit quaternions (w, x, y, z)."""
    shape = R.shape[:-2]
    R_flat = R.reshape(-1, 3, 3)
    out = np.empty((R_flat.shape[0], 4), dtype=np.float64)
    for i in range(R_flat.shape[0]):
        m = Matrix((
            (float(R_flat[i, 0, 0]), float(R_flat[i, 0, 1]), float(R_flat[i, 0, 2])),
            (float(R_flat[i, 1, 0]), float(R_flat[i, 1, 1]), float(R_flat[i, 1, 2])),
            (float(R_flat[i, 2, 0]), float(R_flat[i, 2, 1]), float(R_flat[i, 2, 2])),
        ))
        q = m.to_quaternion()
        out[i] = (q.w, q.x, q.y, q.z)
    return out.reshape(*shape, 4)


def ensure_quat_continuity(q: np.ndarray) -> np.ndarray:
    """Flip quaternion signs along axis 0 so consecutive dot products are >= 0."""
    q = q.copy()
    for t in range(1, q.shape[0]):
        if np.dot(q[t - 1], q[t]) < 0.0:
            q[t] = -q[t]
    return q


def quat_slerp(q0: np.ndarray, q1: np.ndarray, alpha: float) -> np.ndarray:
    d = float(np.dot(q0, q1))
    if d < 0.0:
        q1 = -q1
        d = -d
    d = min(1.0, max(-1.0, d))
    if d > 0.9995:
        res = (1.0 - alpha) * q0 + alpha * q1
        return res / (np.linalg.norm(res) + 1e-12)
    theta = math.acos(d)
    sin_t = math.sin(theta)
    w0 = math.sin((1.0 - alpha) * theta) / sin_t
    w1 = math.sin(alpha * theta) / sin_t
    res = w0 * q0 + w1 * q1
    return res / (np.linalg.norm(res) + 1e-12)


def gaussian_smooth_1d(arr: np.ndarray, sigma: float, cyclic: bool = False) -> np.ndarray:
    """Zero-phase Gaussian filter along axis 0."""
    if sigma <= 0.1 or arr.shape[0] < 3:
        return arr.copy()
    radius = max(1, int(math.ceil(3.0 * sigma)))
    x = np.arange(-radius, radius + 1, dtype=np.float64)
    k = np.exp(-0.5 * (x / sigma) ** 2)
    k /= k.sum()
    mode = "wrap" if cyclic else "edge"
    pad_width = [(radius, radius)] + [(0, 0)] * (arr.ndim - 1)
    padded = np.pad(arr, pad_width, mode=mode)
    out = np.zeros_like(arr, dtype=np.float64)
    for i, w in enumerate(k):
        out += w * padded[i:i + arr.shape[0]]
    return out


def gaussian_smooth_quats(q_seq: np.ndarray, sigma: float, cyclic: bool = False) -> np.ndarray:
    """Smooth continuous quaternion sequence via normalized weighted average (accurate for small windows)."""
    if sigma <= 0.1 or q_seq.shape[0] < 3:
        return q_seq.copy()
    q = ensure_quat_continuity(q_seq)
    if cyclic and np.dot(q[0], q[-1]) < 0.0:
        # Avoid antipodal wrap discontinuity
        q = q.copy()
    sm = gaussian_smooth_1d(q, sigma=sigma, cyclic=cyclic)
    norms = np.linalg.norm(sm, axis=-1, keepdims=True)
    return sm / np.maximum(norms, 1e-12)


def resample_positions(pos: np.ndarray, src_fps: float, dst_fps: float) -> np.ndarray:
    """Linear/Catmull-Rom resample (T, ...) positions from src_fps to dst_fps."""
    T = pos.shape[0]
    dur = (T - 1) / max(1.0, src_fps)
    n_dst = max(2, int(round(dur * dst_fps)) + 1)
    t_dst = np.linspace(0.0, T - 1.0, n_dst)
    out = np.empty((n_dst,) + pos.shape[1:], dtype=np.float64)
    for i, tf in enumerate(t_dst):
        i0 = int(math.floor(tf))
        i1 = min(T - 1, i0 + 1)
        a = tf - i0
        # Catmull-Rom 4-point cubic spline for C1 smoothness
        im1 = max(0, i0 - 1)
        i2 = min(T - 1, i1 + 1)
        p0, p1, p2, p3 = pos[im1], pos[i0], pos[i1], pos[i2]
        a2, a3 = a * a, a * a * a
        out[i] = 0.5 * (
            (2.0 * p1)
            + (-p0 + p2) * a
            + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * a2
            + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * a3
        )
    return out


def resample_quats(q_seq: np.ndarray, src_fps: float, dst_fps: float) -> np.ndarray:
    """SLERP resample (T, 4) unit quaternions from src_fps to dst_fps."""
    q = ensure_quat_continuity(q_seq)
    T = q.shape[0]
    dur = (T - 1) / max(1.0, src_fps)
    n_dst = max(2, int(round(dur * dst_fps)) + 1)
    t_dst = np.linspace(0.0, T - 1.0, n_dst)
    out = np.empty((n_dst, 4), dtype=np.float64)
    for i, tf in enumerate(t_dst):
        i0 = int(math.floor(tf))
        i1 = min(T - 1, i0 + 1)
        a = tf - i0
        out[i] = quat_slerp(q[i0], q[i1], a)
    return ensure_quat_continuity(out)


def quat_angle_deg(q0: np.ndarray, q1: np.ndarray) -> float:
    d = min(1.0, abs(float(np.dot(q0, q1))))
    return math.degrees(2.0 * math.acos(d))


def make_z_rot_mat4(yaw_rad: float) -> np.ndarray:
    c, s = math.cos(yaw_rad), math.sin(yaw_rad)
    return np.array([
        [c, -s, 0.0, 0.0],
        [s,  c, 0.0, 0.0],
        [0.0, 0.0, 1.0, 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ], dtype=np.float64)


# ---------------------------------------------------------------------------
# Heading & Walk Cycle Detection
# ---------------------------------------------------------------------------

def estimate_facing_yaw_ashen(world_mats: np.ndarray, names: list[str], frames: slice) -> float:
    """Estimate character horizontal forward azimuth (rad from +Y toward -X, i.e. rot around Z).
    In Ashen coords (Right=+X, Fwd=+Y, Up=+Z):
      right_vec = normalize(RightArm - LeftArm) (averaged with RightLeg - LeftLeg)
      fwd_vec   = cross(Up, right_vec) -> Wait: Up(+Z) x Right(+X) = +Y! YES!
    Returns yaw_correction such that rotating by Z(yaw_correction) makes fwd_vec == (0, +1, 0).
    """
    idx_la = names.index("LeftArm")
    idx_ra = names.index("RightArm")
    idx_ll = names.index("LeftLeg")
    idx_rl = names.index("RightLeg")

    r_arm = world_mats[frames, idx_ra, :3, 3] - world_mats[frames, idx_la, :3, 3]
    r_hip = world_mats[frames, idx_rl, :3, 3] - world_mats[frames, idx_ll, :3, 3]
    r_avg = (0.5 * r_arm + 0.5 * r_hip).mean(axis=0)
    r_avg[2] = 0.0
    n = np.linalg.norm(r_avg)
    if n < 1e-4:
        return 0.0
    r_avg /= n
    # fwd = Up x Right = (0,0,1) x (rx, ry, 0) = (-ry, rx, 0)
    fwd = np.array([-r_avg[1], r_avg[0]], dtype=np.float64)
    # Current angle of fwd relative to +Y: atan2(-fx, fy) so Rz(yaw) @ fwd = (0, 1)
    # Check: Rz(theta) @ (fx, fy) = (fx cos - fy sin, fx sin + fy cos) = (0, 1)
    # => sin = fx, cos = fy => theta = atan2(fx, fy)
    return math.atan2(float(fwd[0]), float(fwd[1]))


def detect_walk_stride_window(
    world_mats: np.ndarray,
    names: list[str],
    fps: float,
) -> tuple[int, int, float]:
    """Find cleanest 2-step (1 full cycle) walk window in +Y-aligned world_mats.
    Returns (start_idx, end_idx, natural_speed_m_per_s).
    """
    T = world_mats.shape[0]
    i_hips = names.index("Hips")
    i_lf = names.index("LeftFoot")
    i_rf = names.index("RightFoot")

    # Compute forward velocity (m/s) along +Y
    hips_y = world_mats[:, i_hips, 1, 3]
    vel_y = np.gradient(hips_y) * fps
    vel_y_sm = gaussian_smooth_1d(vel_y, sigma=max(1.5, fps * 0.08))

    # Relative foot separation along walking axis: (RightFoot.y - LeftFoot.y)
    sep = world_mats[:, i_rf, 1, 3] - world_mats[:, i_lf, 1, 3]
    sep_sm = gaussian_smooth_1d(sep, sigma=max(1.0, fps * 0.05))

    # Find local maxima of sep_sm where character is actually moving forward (> 0.35 m/s)
    peaks: list[int] = []
    margin = max(2, int(round(fps * 0.15)))
    for t in range(margin, T - margin):
        if vel_y_sm[t] < 0.30:
            continue
        if sep_sm[t] > 0.12 and sep_sm[t] >= sep_sm[t - 1] and sep_sm[t] > sep_sm[t + 1]:
            if not peaks or (t - peaks[-1]) >= int(round(fps * 0.55)):
                peaks.append(t)

    # Pick the pair of consecutive peaks with best steady walk duration [0.85s..1.65s]
    best_pair = None
    best_score = -1e9
    for a, b in zip(peaks[:-1], peaks[1:]):
        dur = (b - a) / fps
        if not (0.70 <= dur <= 1.90):
            continue
        spd = float(hips_y[b] - hips_y[a]) / dur
        if spd < 0.40:
            continue
        # Prefer middle of clip with steady speed and matching sep amplitudes
        mid_bias = -abs(0.5 * (a + b) - 0.5 * T) / T
        amp_match = -abs(sep_sm[b] - sep_sm[a])
        vel_std = -float(np.std(vel_y_sm[a:b + 1]))
        score = 2.0 * spd + 1.5 * mid_bias + 3.0 * amp_match + 1.0 * vel_std
        if score > best_score:
            best_score = score
            best_pair = (a, b, spd)

    if best_pair is not None:
        return best_pair

    # Fallback: pick central 1.15s moving window
    moving = np.where(vel_y_sm > 0.35)[0]
    if len(moving) >= int(fps * 0.9):
        mid = int(moving[len(moving) // 2])
        half = int(round(0.58 * fps))
        a = max(int(moving[0]), mid - half)
        b = min(int(moving[-1]), a + 2 * half)
        dur = max(0.2, (b - a) / fps)
        spd = float(hips_y[b] - hips_y[a]) / dur
        return a, b, max(0.5, spd)

    a, b = int(0.15 * T), int(0.85 * T)
    dur = max(0.2, (b - a) / fps)
    return a, b, max(0.5, float(hips_y[b] - hips_y[a]) / dur)


# ---------------------------------------------------------------------------
# Core Retargeter on SKM_Enemy_Swordsman
# ---------------------------------------------------------------------------

def load_knight_blend():
    bpy.ops.wm.open_mainfile(filepath=str(BLEND_PATH))
    arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    mono_obj = bpy.data.objects["SKM_Enemy_Swordsman"]
    for obj in list(bpy.data.objects):
        if obj.name.startswith("SKM_Rival_"):
            obj.hide_render = True
            obj.hide_viewport = True
    mono_obj.hide_render = False
    mono_obj.hide_viewport = False

    # Measure exact rest boot sole height below foot_l/foot_r head from mesh vertices
    rest_mesh_min_z = min(v.co.z for v in mono_obj.data.vertices)
    foot_l_head_z = arm_obj.data.bones["foot_l"].head_local.z
    foot_r_head_z = arm_obj.data.bones["foot_r"].head_local.z
    ankle_to_sole = 0.5 * (foot_l_head_z + foot_r_head_z) - rest_mesh_min_z
    print(f"[RIG] Loaded {arm_obj.name}: rest_min_z={rest_mesh_min_z:.4f}m, ankle_z={0.5*(foot_l_head_z+foot_r_head_z):.4f}m, ankle_to_sole={ankle_to_sole:.4f}m", flush=True)
    return arm_obj, mono_obj, float(ankle_to_sole)


def build_basis_y_up(y_axis: Vector, z_hint: Vector) -> Matrix:
    """Build right-handed 3x3 rotation matrix with local +Y = y_axis and local +Z aligned toward z_hint."""
    y = y_axis.normalized()
    z = z_hint - y * z_hint.dot(y)
    if z.length < 1e-4:
        alt = Vector((0.0, 0.0, 1.0)) if abs(y.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        z = alt - y * alt.dot(y)
    z.normalize()
    x = y.cross(z).normalized()
    z = x.cross(y).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def compute_rest_alignment(
    arm_obj,
    soma_names: list[str],
    bind_world: np.ndarray,
) -> tuple[dict[str, Matrix], dict[str, Matrix], dict[str, Matrix]]:
    """Precompute exact rest matrices and Q_align(b) aligning SKM_Enemy_Swordsman rest pose
    onto SOMA's exact bind pose bone directions (eliminates T/A-pose rest offset!).
    """
    rest_world_rot: dict[str, Matrix] = {}
    q_align: dict[str, Matrix] = {}
    soma_bind_rot_inv: dict[str, Matrix] = {}

    for t_name, (s_name, s_child) in BONE_MAP.items():
        bone = arm_obj.data.bones[t_name]
        r_rest = bone.matrix_local.to_3x3().normalized()
        rest_world_rot[t_name] = r_rest

        s_idx = soma_names.index(s_name)
        s_mat = bind_world[s_idx, :3, :3]
        m_soma_bind = Matrix((
            (float(s_mat[0, 0]), float(s_mat[0, 1]), float(s_mat[0, 2])),
            (float(s_mat[1, 0]), float(s_mat[1, 1]), float(s_mat[1, 2])),
            (float(s_mat[2, 0]), float(s_mat[2, 1]), float(s_mat[2, 2])),
        ))
        soma_bind_rot_inv[t_name] = m_soma_bind.transposed()

        # Compute minimal swing rotation Q_align(b) aligning target rest vector -> SOMA bind vector
        qa = Matrix.Identity(3)
        if s_child is not None and s_child in soma_names:
            c_idx = soma_names.index(s_child)
            v_soma = Vector(bind_world[c_idx, :3, 3] - bind_world[s_idx, :3, 3])
            v_targ = (bone.tail_local - bone.head_local)
            if v_soma.length > 1e-4 and v_targ.length > 1e-4:
                v_soma.normalize()
                v_targ.normalize()
                dq = v_targ.rotation_difference(v_soma)
                # Keep full alignment on arms & legs & torso; avoid wild flips on tiny bones
                if math.degrees(dq.angle) < 75.0:
                    qa = dq.to_matrix()
        q_align[t_name] = qa

    return rest_world_rot, q_align, soma_bind_rot_inv


def retarget_clip(
    arm_obj,
    mono_obj,
    ankle_to_sole: float,
    spec: dict[str, Any],
) -> dict[str, Any]:
    npz_path = Path(spec["soma_npz"])
    clip_name = spec["name"]
    mode = spec["mode"]  # idle_loop | walk_inplace | attack_rootmotion
    target_fps = 60.0
    trim_start_s = float(spec.get("trim_start_s", 0.0))
    trim_end_s = spec.get("trim_end_s", None)
    speed_scale = float(spec.get("speed_scale", 1.0))

    d = np.load(str(npz_path), allow_pickle=True)
    src_fps = float(d["fps"])
    soma_names = [str(x) for x in d["joint_names"].tolist()]
    bind_world = d["bind_world"].astype(np.float64)    # (J, 4, 4)
    world_mats = d["world_mats"].astype(np.float64)    # (T, J, 4, 4)
    contacts = d["foot_contacts"].astype(np.float64)   # (T, 6)

    T_raw = world_mats.shape[0]
    s0 = max(0, int(round(trim_start_s * src_fps)))
    s1 = T_raw if trim_end_s is None else min(T_raw, int(round(float(trim_end_s) * src_fps)))
    world_mats = world_mats[s0:s1].copy()
    contacts = contacts[s0:s1].copy()

    # 1. Align canonical forward heading to +Y
    hips_idx = soma_names.index("Hips")
    if mode == "walk_inplace":
        # First align by principal travel direction along horizontal plane
        hips_xy = world_mats[:, hips_idx, :2, 3]
        i0 = int(0.15 * len(hips_xy))
        i1 = max(i0 + 2, int(0.85 * len(hips_xy)))
        delta_xy = hips_xy[i1] - hips_xy[i0]
        if np.linalg.norm(delta_xy) > 0.25:
            yaw_corr = math.atan2(float(delta_xy[0]), float(delta_xy[1]))
        else:
            yaw_corr = estimate_facing_yaw_ashen(world_mats, soma_names, slice(0, min(10, len(world_mats))))
    else:
        yaw_corr = estimate_facing_yaw_ashen(world_mats, soma_names, slice(0, min(8, len(world_mats))))

    Rz = make_z_rot_mat4(yaw_corr)
    world_mats = np.einsum("ab,tjbc->tjac", Rz, world_mats)

    # Translate XY origin to frame 0 hips
    origin_xy = world_mats[0, hips_idx, :2, 3].copy()
    world_mats[:, :, 0, 3] -= origin_xy[0]
    world_mats[:, :, 1, 3] -= origin_xy[1]

    # 2. For walk_inplace, extract cleanest 2-step cyclic stride window & measure natural speed
    natural_walk_speed_cm_s = 0.0
    if mode == "walk_inplace":
        wa, wb, spd_m_s = detect_walk_stride_window(world_mats, soma_names, src_fps)
        world_mats = world_mats[wa:wb + 1].copy()
        contacts = contacts[wa:wb + 1].copy()
        natural_walk_speed_cm_s = spd_m_s * 100.0 * speed_scale
        print(f"[{clip_name}] Walk stride window [{wa}..{wb}] ({(wb-wa)/src_fps:.2f}s), natural_speed={natural_walk_speed_cm_s:.1f} cm/s", flush=True)

    # 3. Precompute rest alignment
    rest_world_rot, q_align, soma_bind_rot_inv = compute_rest_alignment(arm_obj, soma_names, bind_world)

    # 4. Compute per-frame target world rotations (as continuous quaternions) for every mapped bone
    T_src = world_mats.shape[0]
    bone_world_quats_src: dict[str, np.ndarray] = {}
    for b_name in BONE_ORDER:
        s_name, _ = BONE_MAP[b_name]
        s_idx = soma_names.index(s_name)
        inv_bind = soma_bind_rot_inv[b_name]
        qa = q_align[b_name]
        r_rest = rest_world_rot[b_name]
        right_factor = qa @ r_rest  # constant per bone

        quats = np.empty((T_src, 4), dtype=np.float64)
        for t in range(T_src):
            Rm = world_mats[t, s_idx, :3, :3]
            M_soma = Matrix((
                (float(Rm[0, 0]), float(Rm[0, 1]), float(Rm[0, 2])),
                (float(Rm[1, 0]), float(Rm[1, 1]), float(Rm[1, 2])),
                (float(Rm[2, 0]), float(Rm[2, 1]), float(Rm[2, 2])),
            ))
            delta_soma = M_soma @ inv_bind
            m_targ = delta_soma @ right_factor
            q = m_targ.to_quaternion()
            quats[t] = (q.w, q.x, q.y, q.z)
        bone_world_quats_src[b_name] = ensure_quat_continuity(quats)

    # Hips world position (scaled to Rival Knight's exact leg/pelvis height ratio!)
    soma_hips_rest_z = float(bind_world[hips_idx, 2, 3])
    knight_pelvis_rest_z = float(arm_obj.data.bones["pelvis"].head_local.z)
    height_scale = knight_pelvis_rest_z / max(0.5, soma_hips_rest_z)
    hips_pos_src = world_mats[:, hips_idx, :3, 3] * height_scale

    # 5. Resample 30 FPS -> 60 FPS (respecting optional speed_scale)
    eff_src_fps = src_fps * speed_scale
    hips_pos_60 = resample_positions(hips_pos_src, eff_src_fps, target_fps)
    N = hips_pos_60.shape[0]
    bone_world_quats_60: dict[str, np.ndarray] = {}
    for b_name in BONE_ORDER:
        bone_world_quats_60[b_name] = resample_quats(bone_world_quats_src[b_name], eff_src_fps, target_fps)

    # 6. Mode-specific horizontal trajectory handling
    is_cyclic = mode in ("idle_loop", "walk_inplace")
    root_xy_60 = np.zeros((N, 2), dtype=np.float64)

    if mode == "idle_loop":
        # Remove global horizontal drift while preserving living weight-shift sway!
        mean_xy = hips_pos_60[:, :2].mean(axis=0)
        hips_pos_60[:, 0] -= mean_xy[0]
        hips_pos_60[:, 1] -= mean_xy[1]
        # Gently remove any tiny linear trend between start and end
        t_u = np.linspace(0.0, 1.0, N)[:, None]
        trend = t_u * (hips_pos_60[-1, :2] - hips_pos_60[0, :2])[None, :]
        hips_pos_60[:, :2] -= trend
    elif mode == "walk_inplace":
        # Remove exact linear forward ramp (making a true In-Place cycle while keeping surge & lateral sway!)
        t_u = np.linspace(0.0, 1.0, N)
        y_ramp = hips_pos_60[0, 1] + t_u * (hips_pos_60[-1, 1] - hips_pos_60[0, 1])
        x_ramp = hips_pos_60[0, 0] + t_u * (hips_pos_60[-1, 0] - hips_pos_60[0, 0])
        hips_pos_60[:, 1] -= y_ramp
        hips_pos_60[:, 0] -= x_ramp
        # Center around X=0, Y=0
        hips_pos_60[:, 0] -= hips_pos_60[:, 0].mean()
        hips_pos_60[:, 1] -= hips_pos_60[:, 1].mean()
    elif mode == "attack_rootmotion":
        # Extract smooth grounded horizontal lunge onto `root` bone; pelvis keeps local offset
        rel_xy = hips_pos_60[:, :2] - hips_pos_60[0, :2]
        # Smooth root trajectory so capsule tracks lunge smoothly with zero micro-jitter
        root_xy_60 = gaussian_smooth_1d(rel_xy, sigma=4.0, cyclic=False)
        root_xy_60 -= root_xy_60[0]
        hips_pos_60[:, :2] -= hips_pos_60[0, :2]  # keep world pos anchored at (0,0) at t=0

    # 7. Head / Chest / Spine / Clavicle anti-jitter smoothing (preserves snappy arm/sword arcs!)
    smooth_sigmas = {
        "pelvis": 1.6,
        "spine_01": 2.2,
        "spine_02": 2.4,
        "neck_01": 2.8,
        "head": 3.0,
        "clavicle_l": 2.2,
        "clavicle_r": 2.2,
        "upperarm_l": 1.2,
        "lowerarm_l": 1.2,
        "hand_l": 1.4,
        "upperarm_r": 1.0,
        "lowerarm_r": 0.9,
        "hand_r": 1.1,
        "thigh_l": 1.3,
        "calf_l": 1.3,
        "foot_l": 1.5,
        "thigh_r": 1.3,
        "calf_r": 1.3,
        "foot_r": 1.5,
    }
    for b_name in BONE_ORDER:
        bone_world_quats_60[b_name] = gaussian_smooth_quats(
            bone_world_quats_60[b_name], sigma=smooth_sigmas[b_name], cyclic=is_cyclic
        )
    hips_pos_60 = gaussian_smooth_1d(hips_pos_60, sigma=1.6, cyclic=is_cyclic)

    # 8. Cyclic loop closure blend for looping clips (eliminates any frame N-1 -> 0 pop!)
    if is_cyclic and N > 16:
        blend_n = min(14 if mode == "idle_loop" else 8, N // 4)
        for b_name in BONE_ORDER:
            qs = bone_world_quats_60[b_name]
            q_end_target = qs[0].copy()
            if np.dot(qs[-1], q_end_target) < 0.0:
                q_end_target = -q_end_target
            # Smoothly distribute closure error across final blend_n frames
            for k in range(blend_n):
                idx = N - blend_n + k
                a = 0.5 * (1.0 - math.cos(math.pi * (k + 1) / blend_n))
                qs[idx] = quat_slerp(qs[idx], q_end_target, a)
            bone_world_quats_60[b_name] = ensure_quat_continuity(qs)
        p_end_target = hips_pos_60[0].copy()
        for k in range(blend_n):
            idx = N - blend_n + k
            a = 0.5 * (1.0 - math.cos(math.pi * (k + 1) / blend_n))
            hips_pos_60[idx] = (1.0 - a) * hips_pos_60[idx] + a * p_end_target

    # 9. Apply top-down FK into Blender PoseBones + exact per-frame lowest-foot Z=0 ground clamp!
    if not arm_obj.animation_data:
        arm_obj.animation_data_create()
    action = bpy.data.actions.new(name=clip_name)
    arm_obj.animation_data.action = action
    bpy.context.scene.frame_start = 1
    bpy.context.scene.frame_end = N
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0

    # Reset all pose bones to clean identity/quaternion mode
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)

    # Precompute rest bone transforms
    rest_mats = {b.name: b.matrix_local.copy() for b in arm_obj.data.bones}
    pelvis_rest_head = arm_obj.data.bones["pelvis"].head_local.copy()

    # Pass A: compute poses & collect raw foot ankle Z to derive smooth exact floor-clamp Z offset
    raw_min_sole_z = np.zeros(N, dtype=np.float64)
    cached_local_rot: list[dict[str, Quaternion]] = []
    cached_pelvis_world_pos: list[Vector] = []

    for t in range(N):
        root_world = Matrix.Translation((float(root_xy_60[t, 0]), float(root_xy_60[t, 1]), 0.0)) @ rest_mats["root"].to_3x3().to_4x4()
        world_m: dict[str, Matrix] = {"root": root_world}
        local_q: dict[str, Quaternion] = {}

        # Pelvis world matrix
        q_pelv = Quaternion((
            float(bone_world_quats_60["pelvis"][t, 0]),
            float(bone_world_quats_60["pelvis"][t, 1]),
            float(bone_world_quats_60["pelvis"][t, 2]),
            float(bone_world_quats_60["pelvis"][t, 3]),
        ))
        p_pelv = Vector((float(hips_pos_60[t, 0]), float(hips_pos_60[t, 1]), float(hips_pos_60[t, 2])))
        m_pelv_world = Matrix.Translation(p_pelv) @ q_pelv.to_matrix().to_4x4()
        world_m["pelvis"] = m_pelv_world
        cached_pelvis_world_pos.append(p_pelv)

        # Compute local pose rotation for every bone in hierarchy
        for b_name in BONE_ORDER:
            bone = arm_obj.data.bones[b_name]
            par_name = bone.parent.name if bone.parent else "root"
            q_w = Quaternion((
                float(bone_world_quats_60[b_name][t, 0]),
                float(bone_world_quats_60[b_name][t, 1]),
                float(bone_world_quats_60[b_name][t, 2]),
                float(bone_world_quats_60[b_name][t, 3]),
            ))
            if b_name != "pelvis":
                # Bone head position comes from parent world transform * rest_local_offset
                rest_rel = rest_mats[par_name].inverted() @ rest_mats[b_name]
                head_w = (world_m[par_name] @ rest_rel).to_translation()
                world_m[b_name] = Matrix.Translation(head_w) @ q_w.to_matrix().to_4x4()

            # Blender pose basis rotation: M_world = M_parent_world @ (M_rest_par^-1 @ M_rest_b) @ M_pose_basis
            # => M_pose_basis_rot = (M_parent_world @ rest_rel)^-1 @ M_world_b
            rest_rel = rest_mats[par_name].inverted() @ rest_mats[b_name]
            expected_no_pose = (world_m[par_name] @ rest_rel).to_3x3()
            basis_rot = (expected_no_pose.inverted() @ world_m[b_name].to_3x3()).to_quaternion()
            local_q[b_name] = basis_rot

        cached_local_rot.append(local_q)

        # Compute anatomically rigid weapon_r (HEMA handshake sword grip on hand_r)
        # and shield_l (heater shield strapped along outer left forearm lowerarm_l)
        # Note: in SKM_Enemy_Swordsman.blend, vertical +Z bones (spine_02) with roll=0 have:
        #   local +Y = +Z (up), local +X = +X (right), local -Z = +Y (FORWARD!)
        if "weapon_r" in rest_mats:
            r_hand = world_m["hand_r"].to_3x3()
            r_chest = world_m["spine_02"].to_3x3()
            chest_fwd = (r_chest @ Vector((0.0, 0.0, -1.0))).normalized()
            hand_dir = (r_hand @ Vector((0.0, 1.0, 0.0))).normalized()     # wrist -> knuckles
            hand_radial = (r_hand @ Vector((0.0, 0.0, 1.0))).normalized()  # thumb/blade exit side (UE5 +Y!)
            # HEMA handshake grip: blade exits UP-and-FORWARD along bone +Y (matches UE5 weapon_r_socket!)
            blade_u = (-hand_dir * 0.55 + hand_radial * 0.83).normalized()
            # Keep blade oriented cleanly forward/up relative to hand swing plane
            if blade_u.dot(Vector((0.0, 0.0, 1.0)) * 0.55 + chest_fwd * 0.45) < -0.65:
                blade_u = (hand_dir * 0.65 + hand_radial * 0.76).normalized()
            edge_u = (hand_dir - blade_u * hand_dir.dot(blade_u))
            if edge_u.length < 1e-4:
                edge_u = r_hand @ Vector((1.0, 0.0, 0.0))
            edge_u.normalize()
            m_weap_w = build_basis_y_up(blade_u, -edge_u)
            rest_rel_w = rest_mats["hand_r"].inverted() @ rest_mats["weapon_r"]
            exp_w = (world_m["hand_r"] @ rest_rel_w).to_3x3()
            local_q["weapon_r"] = (exp_w.inverted() @ m_weap_w).to_quaternion()

        if "shield_l" in rest_mats:
            r_larm = world_m["lowerarm_l"].to_3x3()
            r_chest = world_m["spine_02"].to_3x3()
            larm_dir = (r_larm @ Vector((0.0, 1.0, 0.0))).normalized()
            # spine_02 local -Z = +Y (FORWARD toward opponent!), local +X = +X (character right)
            chest_fwd = (r_chest @ Vector((0.0, 0.0, -1.0))).normalized()
            chest_right = (r_chest @ Vector((1.0, 0.0, 0.0))).normalized()
            shld_up = (Vector((0.0, 0.0, 1.0)) * 0.88 + larm_dir * 0.12).normalized()
            # Steel front face points forward-and-left toward opponent; straps hug left forearm!
            shld_fwd = (chest_fwd * 0.78 - chest_right * 0.62).normalized()
            shld_fwd = (shld_fwd - shld_up * shld_fwd.dot(shld_up)).normalized()
            m_shld_w = build_basis_y_up(shld_up, -shld_fwd)
            rest_rel_s = rest_mats["lowerarm_l"].inverted() @ rest_mats["shield_l"]
            exp_s = (world_m["lowerarm_l"] @ rest_rel_s).to_3x3()
            local_q["shield_l"] = (exp_s.inverted() @ m_shld_w).to_quaternion()

        # Measure lowest foot ankle/toe sole height in world space
        fl_head = world_m["foot_l"].to_translation()
        fr_head = world_m["foot_r"].to_translation()
        foot_l_len = (arm_obj.data.bones["foot_l"].tail_local - arm_obj.data.bones["foot_l"].head_local).length
        foot_r_len = (arm_obj.data.bones["foot_r"].tail_local - arm_obj.data.bones["foot_r"].head_local).length
        fl_toe = fl_head + (world_m["foot_l"].to_3x3() @ Vector((0.0, foot_l_len, 0.0)))
        fr_toe = fr_head + (world_m["foot_r"].to_3x3() @ Vector((0.0, foot_r_len, 0.0)))
        sole_l = min(fl_head.z - ankle_to_sole, fl_toe.z - 0.008)
        sole_r = min(fr_head.z - ankle_to_sole, fr_toe.z - 0.008)
        raw_min_sole_z[t] = min(sole_l, sole_r)

    # Smooth the per-frame floor clamp offset so feet kiss Z=0 cleanly without vertical buzz!
    z_shift = -raw_min_sole_z
    z_shift_sm = gaussian_smooth_1d(z_shift, sigma=2.5, cyclic=is_cyclic)
    # Hard anti-sink guard: never let lowest sole penetrate below -0.004 m (-0.4 cm)
    for t in range(N):
        if raw_min_sole_z[t] + z_shift_sm[t] < -0.004:
            z_shift_sm[t] = -raw_min_sole_z[t]

    # Pass B: bake keyframes onto PoseBones & track final world foot trajectories for QA!
    foot_l_world = np.zeros((N, 3), dtype=np.float64)
    foot_r_world = np.zeros((N, 3), dtype=np.float64)
    sole_min_world_z = np.zeros(N, dtype=np.float64)

    # Keep weapon_r & shield_l cleanly aligned with hand_r / lowerarm_l (matches UE5 socket_contract.json)
    weapon_r_local_q = Quaternion((1.0, 0.0, 0.0, 0.0))
    shield_l_local_q = Quaternion((1.0, 0.0, 0.0, 0.0))

    for t in range(N):
        frame = t + 1
        # Root bone (in world/armature space; root.head=(0,0,0), rest_mat = identity or +Z)
        pb_root = arm_obj.pose.bones["root"]
        root_delta_world = Vector((float(root_xy_60[t, 0]), float(root_xy_60[t, 1]), 0.0))
        root_loc_local = rest_mats["root"].to_3x3().inverted() @ root_delta_world
        pb_root.location = root_loc_local
        pb_root.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
        pb_root.keyframe_insert(data_path="location", frame=frame)
        pb_root.keyframe_insert(data_path="rotation_quaternion", frame=frame)

        # Pelvis location (relative to root + pelvis rest head, with Z floor clamp!)
        pb_pelv = arm_obj.pose.bones["pelvis"]
        p_world = cached_pelvis_world_pos[t] + Vector((0.0, 0.0, float(z_shift_sm[t])))
        pelv_offset_world = p_world - root_delta_world - pelvis_rest_head
        pb_pelv.location = rest_mats["pelvis"].to_3x3().inverted() @ pelv_offset_world
        pb_pelv.rotation_quaternion = cached_local_rot[t]["pelvis"]
        pb_pelv.keyframe_insert(data_path="location", frame=frame)
        pb_pelv.keyframe_insert(data_path="rotation_quaternion", frame=frame)

        for b_name in BONE_ORDER:
            if b_name == "pelvis":
                continue
            pb = arm_obj.pose.bones[b_name]
            pb.rotation_quaternion = cached_local_rot[t][b_name]
            pb.keyframe_insert(data_path="rotation_quaternion", frame=frame)

        if "weapon_r" in arm_obj.pose.bones and "weapon_r" in cached_local_rot[t]:
            pb_w = arm_obj.pose.bones["weapon_r"]
            pb_w.rotation_quaternion = cached_local_rot[t]["weapon_r"]
            pb_w.keyframe_insert(data_path="rotation_quaternion", frame=frame)
        if "shield_l" in arm_obj.pose.bones and "shield_l" in cached_local_rot[t]:
            pb_s = arm_obj.pose.bones["shield_l"]
            pb_s.rotation_quaternion = cached_local_rot[t]["shield_l"]
            pb_s.keyframe_insert(data_path="rotation_quaternion", frame=frame)

        # Evaluate real Blender pose for exact biomechanics metrics
        bpy.context.scene.frame_set(frame)
        dg = bpy.context.evaluated_depsgraph_get()
        arm_eval = arm_obj.evaluated_get(dg)
        fl_m = arm_obj.matrix_world @ arm_eval.pose.bones["foot_l"].matrix
        fr_m = arm_obj.matrix_world @ arm_eval.pose.bones["foot_r"].matrix
        foot_l_world[t] = (fl_m.to_translation().x, fl_m.to_translation().y, fl_m.to_translation().z)
        foot_r_world[t] = (fr_m.to_translation().x, fr_m.to_translation().y, fr_m.to_translation().z)
        sole_min_world_z[t] = min(fl_m.to_translation().z - ankle_to_sole, fr_m.to_translation().z - ankle_to_sole)

    # 10. Compute Deterministic Biomechanics QA Metrics!
    dt = 1.0 / target_fps
    # For walk_inplace, add back natural forward speed to evaluate true world-space stance-foot slide!
    v_add = (natural_walk_speed_cm_s / 100.0) if mode == "walk_inplace" else 0.0
    t_arr = np.arange(N, dtype=np.float64) * dt
    fl_world_real = foot_l_world.copy()
    fr_world_real = foot_r_world.copy()
    fl_world_real[:, 1] += v_add * t_arr
    fr_world_real[:, 1] += v_add * t_arr

    fl_spd_xy = np.linalg.norm(np.diff(fl_world_real[:, :2], axis=0), axis=-1) / dt * 100.0  # cm/s
    fr_spd_xy = np.linalg.norm(np.diff(fr_world_real[:, :2], axis=0), axis=-1) / dt * 100.0  # cm/s
    # Stance foot at each frame = whichever foot is lower (within 4 cm of ground)
    stance_speeds = []
    for t in range(N - 1):
        zl = foot_l_world[t, 2] - ankle_to_sole
        zr = foot_r_world[t, 2] - ankle_to_sole
        if zl <= zr and zl < 0.045:
            stance_speeds.append(float(fl_spd_xy[t]))
        elif zr < 0.045:
            stance_speeds.append(float(fr_spd_xy[t]))
    median_slide = float(np.median(stance_speeds)) if stance_speeds else 0.0
    p95_slide = float(np.percentile(stance_speeds, 95)) if stance_speeds else 0.0

    # Head angular velocity & smoothness check (deg/s^3 jerk)
    hq = bone_world_quats_60["head"]
    head_step_deg = np.array([quat_angle_deg(hq[t], hq[t + 1]) for t in range(N - 1)], dtype=np.float64)
    head_vel = head_step_deg / dt
    head_jerk = np.abs(np.diff(head_vel, n=2)) / (dt * dt) if len(head_vel) > 3 else np.array([0.0])

    # Loop seam error (max bone delta deg between frame N-1 and frame 0)
    loop_seam_deg = 0.0
    if is_cyclic:
        for b_name in BONE_ORDER:
            d_deg = quat_angle_deg(bone_world_quats_60[b_name][0], bone_world_quats_60[b_name][-1])
            loop_seam_deg = max(loop_seam_deg, d_deg)

    root_travel_cm = float(np.linalg.norm(root_xy_60[-1] - root_xy_60[0]) * 100.0)
    root_peak_cm = float(np.linalg.norm(root_xy_60, axis=-1).max() * 100.0)
    min_sole_cm = float(sole_min_world_z.min() * 100.0)
    max_sole_cm = float(sole_min_world_z.max() * 100.0)

    qa = {
        "name": clip_name,
        "mode": mode,
        "source_npz": str(npz_path),
        "fps": target_fps,
        "frames": int(N),
        "duration_s": round((N - 1) / target_fps, 3),
        "natural_walk_speed_cm_s": round(natural_walk_speed_cm_s, 1),
        "root_motion_enabled": (mode == "attack_rootmotion"),
        "root_motion_net_cm": round(root_travel_cm, 1),
        "root_motion_peak_cm": round(root_peak_cm, 1),
        "foot_sole_min_z_cm": round(min_sole_cm, 2),
        "foot_sole_max_hover_cm": round(max_sole_cm, 2),
        "stance_foot_slide_median_cm_s": round(median_slide, 1),
        "stance_foot_slide_p95_cm_s": round(p95_slide, 1),
        "head_mean_vel_deg_s": round(float(head_vel.mean()), 1),
        "head_p95_vel_deg_s": round(float(np.percentile(head_vel, 95)), 1),
        "loop_seam_max_deg": round(loop_seam_deg, 2),
        "gate_pass": (
            min_sole_cm >= -2.5
            and max_sole_cm <= 8.0
            and (not is_cyclic or loop_seam_deg <= 6.0)
        ),
    }

    # 11. Render dense 12-frame (~8-10 FPS) visual QA contact strip BEFORE 100x UE5 export!
    qa_dir = Path(spec["qa_dir"])
    qa_dir.mkdir(parents=True, exist_ok=True)
    strip_path = qa_dir / f"{clip_name}_dense_strip.png"
    render_dense_strip(arm_obj, mono_obj, N, strip_path, clip_name)
    qa["dense_strip_png"] = str(strip_path)

    # 12. Export 100x UE 5.9 cm animation-only FBX (exact same scale contract as SKM_Enemy_Swordsman!)
    OUT_ANIM_DIR.mkdir(parents=True, exist_ok=True)
    fbx_out = OUT_ANIM_DIR / f"{clip_name}.fbx"
    export_anim_ue5_cm(arm_obj, action, N, fbx_out)
    qa["fbx_out"] = str(fbx_out)

    (qa_dir / f"{clip_name}_qa.json").write_text(json.dumps(qa, indent=2), encoding="utf-8")
    print(f"[QA] {clip_name}: {json.dumps(qa)}", flush=True)
    return qa


def render_dense_strip(arm_obj, mono_obj, num_frames: int, out_png: Path, title: str) -> None:
    """Render 12 evenly spaced frames (3 rows x 4 cols) with sword & shield attached using pure NumPy + bpy."""
    # Attach sword + shield meshes onto weapon_r & shield_l via Bone parenting for visual QA!
    tmp_objs = []
    sword_fbx = REPO_ROOT / "ArtSource" / "Exports" / "SM_Weapon_KnightLongsword_01.fbx"
    shield_fbx = REPO_ROOT / "ArtSource" / "Exports" / "SM_Shield_KnightHeater_01.fbx"

    def attach_prop(fbx_p: Path, bone_name: str, target_len: float, col_rgb, loc_off=(0, 0, 0), rot_deg=(0, 0, 0)):
        if not fbx_p.exists() or bone_name not in arm_obj.data.bones:
            return
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(fbx_p))
        added = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        mat = bpy.data.materials.new(f"QA_{bone_name}")
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes["Principled BSDF"]
        bsdf.inputs["Base Color"].default_value = (*col_rgb, 1.0)
        bsdf.inputs["Metallic"].default_value = 0.72
        bsdf.inputs["Roughness"].default_value = 0.35
        bone_len = arm_obj.data.bones[bone_name].length
        for o in added:
            max_d = max(o.dimensions) if max(o.dimensions) > 1e-4 else 1.0
            s = (target_len / max_d) if (max_d > 5.0 or max_d < 0.2) else (target_len / max_d)
            o.data.materials.clear()
            o.data.materials.append(mat)
            o.parent = arm_obj
            o.parent_type = "BONE"
            o.parent_bone = bone_name
            o.matrix_parent_inverse = Matrix.Identity(4)
            # BONE parenting attaches at bone tail; offset -bone_len along local Y to sit at bone head
            o.location = (loc_off[0], loc_off[1] - bone_len, loc_off[2])
            o.rotation_euler = tuple(math.radians(a) for a in rot_deg)
            o.scale = (s, s, s)
            tmp_objs.append(o)

    attach_prop(sword_fbx, "weapon_r", 1.12, (0.68, 0.72, 0.78), loc_off=(0.0, 0.0, 0.0), rot_deg=(-90.0, 0.0, 0.0))
    attach_prop(shield_fbx, "shield_l", 0.64, (0.34, 0.28, 0.24), loc_off=(0.0, 0.0, -0.06), rot_deg=(-90.0, 0.0, 0.0))

    # Ground plane with subtle grid visual + studio lights
    bpy.ops.mesh.primitive_plane_add(size=10.0, location=(0.0, 0.0, 0.0))
    floor = bpy.context.active_object
    fmat = bpy.data.materials.new("QAFloor")
    fmat.use_nodes = True
    fmat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.26, 0.27, 0.29, 1.0)
    fmat.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.85
    floor.data.materials.append(fmat)
    tmp_objs.append(floor)

    # Bright matte armor readability for silhouette QA
    tex_path = REPO_ROOT / "ArtSource" / "Textures" / "T_Ashen_EnemyKnight_ForgedSteel_D.png"
    for mat in mono_obj.data.materials:
        if mat and "RivalArmor" in mat.name and tex_path.exists():
            mat.use_nodes = True
            nt = mat.node_tree
            nt.nodes.clear()
            out_n = nt.nodes.new("ShaderNodeOutputMaterial")
            bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
            nt.links.new(bsdf.outputs["BSDF"], out_n.inputs["Surface"])
            tex_n = nt.nodes.new("ShaderNodeTexImage")
            tex_n.image = bpy.data.images.load(str(tex_path), check_existing=True)
            nt.links.new(tex_n.outputs["Color"], bsdf.inputs["Base Color"])
            bsdf.inputs["Metallic"].default_value = 0.55
            bsdf.inputs["Roughness"].default_value = 0.44

    world = bpy.context.scene.world or bpy.data.worlds.new("QAWorld")
    bpy.context.scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.32, 0.34, 0.37, 1.0)
        bg.inputs["Strength"].default_value = 1.0

    for name, loc, rot_deg, energy in [
        ("QAKey", (2.5, 3.5, 3.6), (52, 0, 145), 420.0),
        ("QAFill", (-2.8, 2.8, 2.4), (65, 0, -135), 220.0),
    ]:
        ldata = bpy.data.lights.new(name, type="AREA")
        ldata.energy = energy
        ldata.size = 2.4
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = loc
        lobj.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        bpy.context.scene.collection.objects.link(lobj)
        tmp_objs.append(lobj)

    cam_data = bpy.data.cameras.new("QACam")
    cam_data.lens = 42.0
    cam_obj = bpy.data.objects.new("QACam", cam_data)
    bpy.context.scene.collection.objects.link(cam_obj)
    cam_pos = Vector((1.85, 3.45, 1.25))
    cam_target = Vector((0.0, 0.25, 0.96))
    cam_obj.location = cam_pos
    cam_obj.rotation_euler = (cam_target - cam_pos).normalized().to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = cam_obj
    tmp_objs.append(cam_obj)

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "GPU"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = True
    scene.cycles.samples = 16
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 420
    scene.render.resolution_y = 320
    scene.render.image_settings.file_format = "PNG"

    n_shots = 12
    cols, rows = 4, 3
    tw, th = 420, 320
    frames = [int(round(1 + i * (num_frames - 1) / (n_shots - 1))) for i in range(n_shots)]
    tmp_frame = out_png.parent / "_tmp_frame.png"
    sheet_arr = np.full((rows * th, cols * tw, 4), (0.06, 0.07, 0.09, 1.0), dtype=np.float32)

    for idx, f in enumerate(frames):
        scene.frame_set(f)
        scene.render.filepath = str(tmp_frame)
        bpy.ops.render.render(write_still=True)
        img = bpy.data.images.load(str(tmp_frame), check_existing=False)
        px = np.array(img.pixels[:], dtype=np.float32).reshape((th, tw, 4))
        bpy.data.images.remove(img)
        # Blender image pixels are bottom-up (row 0 = bottom); place row 0 of strip at top of final image
        r, c = divmod(idx, cols)
        y0 = (rows - 1 - r) * th
        x0 = c * tw
        # Draw subtle 2px frame border
        px[:2, :, :3] = 0.25
        px[-2:, :, :3] = 0.25
        px[:, :2, :3] = 0.25
        px[:, -2:, :3] = 0.25
        sheet_arr[y0:y0 + th, x0:x0 + tw] = px

    if tmp_frame.exists():
        tmp_frame.unlink()

    out_img = bpy.data.images.new(name=f"Strip_{title}", width=cols * tw, height=rows * th, alpha=False)
    out_img.pixels.foreach_set(sheet_arr.ravel())
    out_img.filepath_raw = str(out_png)
    out_img.file_format = "PNG"
    out_img.save()
    bpy.data.images.remove(out_img)

    for o in tmp_objs:
        bpy.data.objects.remove(o, do_unlink=True)


def export_anim_ue5_cm(arm_obj, action, num_frames: int, out_fbx: Path) -> None:
    """Scale armature + action location curves 100x to UE5 cm and export clean 60 FPS anim FBX."""
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01

    # Duplicate armature cleanly for 100x cm scaling without mutating original
    bpy.context.view_layer.objects.active = arm_obj
    if arm_obj.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.duplicate()
    exp_arm = bpy.context.active_object
    exp_arm.data = exp_arm.data.copy()
    exp_act = action.copy()
    exp_arm.animation_data.action = exp_act

    # Snapshot edit-bone head/tail/roll before scaling 100x (per CODEBASE_MAP gotcha!)
    bpy.ops.object.mode_set(mode="EDIT")
    snap = {}
    for eb in exp_arm.data.edit_bones:
        snap[eb.name] = (eb.head.copy(), eb.tail.copy(), eb.roll)
        eb.use_connect = False
    for eb in exp_arm.data.edit_bones:
        h, tl, rl = snap[eb.name]
        eb.head = h * 100.0
        eb.tail = tl * 100.0
        eb.roll = rl
    bpy.ops.object.mode_set(mode="OBJECT")

    # Scale all location FCurves by 100x (handle both Blender 5.2 layered actions & legacy fcurves)
    fcurves = []
    if hasattr(exp_act, "layers") and exp_act.layers:
        for layer in exp_act.layers:
            for strip in layer.strips:
                for cb in strip.channelbags:
                    fcurves.extend(cb.fcurves)
    elif hasattr(exp_act, "fcurves"):
        fcurves.extend(exp_act.fcurves)

    for fc in fcurves:
        if fc.data_path.endswith(".location"):
            for kp in fc.keyframe_points:
                kp.co.y *= 100.0
                kp.handle_left.y *= 100.0
                kp.handle_right.y *= 100.0

    scene.frame_start = 1
    scene.frame_end = num_frames
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    bpy.ops.object.select_all(action="DESELECT")
    exp_arm.select_set(True)
    bpy.context.view_layer.objects.active = exp_arm

    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
        use_selection=True,
        object_types={"ARMATURE"},
        use_mesh_modifiers=False,
        add_leaf_bones=False,
        bake_anim=True,
        bake_anim_use_all_bones=True,
        bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False,
        bake_anim_force_startend_keying=True,
        bake_anim_step=1.0,
        bake_anim_simplify_factor=0.0,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Z",
        axis_up="Y",
        primary_bone_axis="Y",
        secondary_bone_axis="X",
        armature_nodetype="NULL",
    )

    bpy.data.objects.remove(exp_arm, do_unlink=True)
    bpy.data.actions.remove(exp_act, do_unlink=True)


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Retarget SOMA .npz motions onto Rival Knight")
    ap.add_argument("--manifest", type=Path, required=True)
    args = ap.parse_args(argv)

    specs = json.loads(args.manifest.read_text(encoding="utf-8"))
    results = []
    for spec in specs:
        arm_obj, mono_obj, ankle_to_sole = load_knight_blend()
        qa = retarget_clip(arm_obj, mono_obj, ankle_to_sole, spec)
        results.append(qa)

    summary_path = Path(specs[0]["qa_dir"]) / "retarget_summary.json"
    summary_path.write_text(json.dumps(results, indent=2), encoding="utf-8")
    all_pass = all(r["gate_pass"] for r in results)
    print(f"[RETARGET DONE] {len(results)} clips, all_pass={all_pass} -> {summary_path}", flush=True)
    return 0 if all_pass else 1


if __name__ == "__main__":
    sys.exit(main())
