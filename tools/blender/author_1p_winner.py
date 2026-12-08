"""A1.5 Hybrid Winner — Body-Driven FK 1P Combat Animation Author (Gemini + Claude Joint Design).

Combines:
- Guard Idle (`A_John_1P_GuardIdle`): Hayden-approved ("good enough for now") 3-finger VT2 framing
  with organic `KBS_Ready_Idle_001` mocap breathing/micro-drift. Untouched once locked.
- Light Slash L1 (`A_John_1P_LightSlash_L1`): Pure body-driven FK right arm (`spine -> clavicle_r ->
  upperarm_r -> lowerarm_r -> hand_r`, forearm twist distributed across `lowerarm_twist_01/02_r`).
  The sword stays rigidly attached to `hand_r` via `weapon_matrix_in_hand_space` and moves purely as
  a physical product of the shoulder, elbow, forearm pronation, and wrist snap.
- Front Kick (`A_John_1P_Kick`): Pure FK kicking left leg (`thigh_l -> calf_l -> foot_l`, zero IK
  pole so knee spin is impossible by construction): knee-lift chamber -> straighten to <=15 deg
  knee bend at belly/lower-sternum height -> pelvis forward push + weighted hold -> retract & plant.
  Planted right leg stays on IK (verified <0.97 reach).

Outputs (30 fps, Blender 5.2 action_slot-safe FBX for SK_Ashen_MetaHuman):
  ArtSource/Exports/Anims/A15_Winner/A_John_1P_GuardIdle.fbx      (0..60, 2.00 s loop)
  ArtSource/Exports/Anims/A15_Winner/A_John_1P_LightSlash_L1.fbx  (0..18, 0.60 s)
  ArtSource/Exports/Anims/A15_Winner/A_John_1P_Kick.fbx           (0..23, 0.767 s -> synced 0.75 s)

Usage:
  blender --background --python-exit-code 1 --python tools/blender/author_1p_winner.py
"""
from __future__ import annotations

import json
import math
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_1p_avenue_a as A
import author_1p_avenue_b as B

OUT_DIR = A.REPO_ROOT / "ArtSource" / "Exports" / "Anims" / "A15_Winner"
FPS = A.FPS
TAN_HALF_HFOV = math.tan(math.radians(92.0 * 0.5))  # 1.03553 (92 deg HFOV)
TAN_HALF_VFOV = TAN_HALF_HFOV * (9.0 / 16.0)        # 0.58249 (16:9)

R_ARM_FK_BONES = ("clavicle_r", "upperarm_r", "lowerarm_r", "lowerarm_twist_01_r", "lowerarm_twist_02_r", "hand_r")
L_LEG_FK_BONES = ("thigh_l", "calf_l", "foot_l")


def quat_angle_deg(q1: Quaternion, q2: Quaternion) -> float:
    dq = q1.normalized().inverted() @ q2.normalized()
    return math.degrees(2.0 * math.acos(min(1.0, abs(dq.w))))


def capture_current_f0_quats(arm) -> tuple[dict[str, Quaternion], dict[str, Vector]]:
    """Capture bone local quaternions and world heads from the currently posed GuardIdle frame 0."""
    bpy.context.view_layer.update()
    quats = {b: arm.pose.bones[b].rotation_quaternion.copy().normalized() for b in (*R_ARM_FK_BONES, *L_LEG_FK_BONES)}
    heads = {b: (arm.matrix_world @ arm.pose.bones[b].head).copy() for b in ("hand_r", "foot_l")}
    return quats, heads


def compute_rest_elbow_bend_deg(arm) -> float:
    """Measure exact anatomical rest elbow flexion on John_Body_root (avoids hard-coded angle)."""
    pu = arm.matrix_world @ arm.data.bones["upperarm_r"].head_local
    pl = arm.matrix_world @ arm.data.bones["lowerarm_r"].head_local
    pe = arm.matrix_world @ arm.data.bones["hand_r"].head_local
    return math.degrees((pl - pu).normalized().angle((pe - pl).normalized()))


def apply_fk_right_arm(
    arm,
    rest_cache: dict,
    guard_f0_quats: dict[str, Quaternion],
    *,
    fk_blend: float,
    clav_lift_deg: float,
    clav_fwd_deg: float,
    sh_raise_deg: float,
    sh_azimuth_deg: float,
    sh_roll_deg: float,
    elbow_bend_deg: float,
    wrist_roll_deg: float,
    wrist_ulnar_deg: float,
    wrist_flex_deg: float,
):
    """Drive right arm strictly from body outward in FK; sword rides hand_r naturally.

    - sh_raise_deg:   0 = straight down (-Z), 90 = horizontal, 115 = raised above shoulder
    - sh_azimuth_deg: 0 = straight forward (-Y), + = right (-X), - = across chest left (+X)
    - sh_roll_deg:    0 = elbow bends straight UP; + = external rot (forearm out-right); - = internal rot (diagonal cut)
    - elbow_bend_deg: anatomical elbow flexion (0 = straight arm, 95 = right-angle cock)
    - wrist_roll_deg: forearm pronation/supination around hand_r local X (distributed to twist bones)
    - wrist_ulnar_deg:+ = radial cock back toward shoulder, - = ulnar snap blade forward/down into cut
    - wrist_flex_deg: + = wrist flexion inward, - = wrist extension outward
    """
    if fk_blend <= 1e-5:
        for b in R_ARM_FK_BONES:
            pb = arm.pose.bones[b]
            pb.rotation_mode = "QUATERNION"
            pb.rotation_quaternion = guard_f0_quats[b].copy()
        bpy.context.view_layer.update()
        return

    # 1. Clavicle elevation + protraction/retraction (relative to spine)
    clav_pb = arm.pose.bones["clavicle_r"]
    clav_pb.rotation_mode = "QUATERNION"
    clav_pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    if abs(clav_lift_deg) > 1e-4 or abs(clav_fwd_deg) > 1e-4:
        r_cl = Matrix.Rotation(math.radians(-clav_lift_deg), 3, "Y") @ Matrix.Rotation(math.radians(clav_fwd_deg), 3, "Z")
        A.apply_world_rot_delta(arm, "clavicle_r", r_cl)

    # 2. Upper arm world direction from intuitive anatomical spherical angles (John faces -Y, -X is right, +Z is up)
    el = math.radians(sh_raise_deg)
    az = math.radians(sh_azimuth_deg)
    # Direction along upperarm (shoulder -> elbow):
    dir1 = Vector((
        -math.sin(el) * math.sin(az),   # -X = right
        -math.sin(el) * math.cos(az),   # -Y = forward
        -math.cos(el),                  # -Z = down at el=0, +Z = up at el>90
    )).normalized()

    # Reference bend-plane normal so sh_roll_deg=0 bends forearm UP/IN naturally (elbow pointing down/back)
    up_ref = Vector((0.0, 0.0, 1.0))
    if abs(dir1.dot(up_ref)) > 0.96:
        up_ref = Vector((0.0, -1.0, 0.0))
    # Default forearm-bend direction perpendicular to dir1 (roughly upward)
    bend_up = (up_ref - dir1 * up_ref.dot(dir1)).normalized()
    # Rotate bend direction around dir1 by sh_roll_deg:
    # +sh_roll_deg tilts forearm outward-right (external rotation); -sh_roll_deg tilts forearm inward-left (internal rotation)
    bend_dir = (Matrix.Rotation(math.radians(sh_roll_deg), 3, dir1) @ bend_up).normalized()
    # Note: in build_rest_cache, frame_rest uses (d1, bend_hint.cross(d1)) where bend_hint is the ELBOW direction (+Y back).
    # Since elbow points opposite to forearm bend direction (-bend_dir), plane_n = (-bend_dir).cross(dir1) = dir1.cross(bend_dir).
    plane_n = dir1.cross(bend_dir).normalized()
    f_rest_1 = rest_cache["upperarm_r"]["frame_rest"]
    r_rest_1 = rest_cache["upperarm_r"]["rot_rest"]
    f_new_1 = A.basis_from_dir_and_hint(dir1, plane_n)
    r_new_1 = (f_new_1 @ f_rest_1.transposed()) @ r_rest_1
    A.set_bone_world_rot(arm, "upperarm_r", r_new_1)

    # 3. Lower arm: PURE single-axis elbow hinge! Derived from rest_cache rest flexion (-Z bends more, +Z straightens).
    la_pb = arm.pose.bones["lowerarm_r"]
    la_pb.rotation_mode = "QUATERNION"
    rest_bend_deg = rest_cache.get("_rest_elbow_bend_deg", 36.6)
    hinge_z_deg = rest_bend_deg - elbow_bend_deg
    la_pb.rotation_quaternion = Quaternion((0.0, 0.0, 1.0), math.radians(hinge_z_deg)).normalized()

    # 4. Hand: forearm pronation/supination (X) + radial/ulnar deviation (Y) + flex/extend (Z)
    ha_pb = arm.pose.bones["hand_r"]
    ha_pb.rotation_mode = "QUATERNION"
    q_x = Quaternion((1.0, 0.0, 0.0), math.radians(wrist_roll_deg))
    q_y = Quaternion((0.0, 1.0, 0.0), math.radians(wrist_ulnar_deg))
    q_z = Quaternion((0.0, 0.0, 1.0), math.radians(wrist_flex_deg))
    ha_pb.rotation_quaternion = (q_x @ q_y @ q_z).normalized()
    A.distribute_forearm_twist(arm, "r")

    # 5. Seamless blend with exact GuardIdle f0 at clip start/end so there is zero blend pop
    if fk_blend < 1.0 - 1e-5:
        for b in R_ARM_FK_BONES:
            pb = arm.pose.bones[b]
            q_fk = pb.rotation_quaternion.normalized()
            q_idle = guard_f0_quats[b]
            if q_fk.dot(q_idle) < 0.0:
                q_fk = -q_fk
            pb.rotation_quaternion = q_idle.slerp(q_fk, fk_blend).normalized()
        bpy.context.view_layer.update()


def apply_fk_left_leg(
    arm,
    guard_f0_quats: dict[str, Quaternion],
    *,
    fk_blend: float,
    thigh_pitch_deg: float,
    thigh_abduct_deg: float,
    thigh_roll_deg: float,
    calf_bend_deg: float,
    foot_dorsi_deg: float,
):
    """Drive kicking left leg purely in FK (zero IK pole -> knee spin impossible by construction).

    - thigh_pitch_deg: +Z local rotation swings thigh forward/up (+90 = horizontal in front)
    - calf_bend_deg:   anatomical knee flexion (0 = straight leg, 10 = almost straight, 100 = tight chamber)
    - foot_dorsi_deg:  +Z local rotation tilts toes toward shin; negative values counter upward shin tilt so boot sole presses flat forward
    """
    if fk_blend <= 1e-5:
        for b in L_LEG_FK_BONES:
            pb = arm.pose.bones[b]
            pb.rotation_mode = "QUATERNION"
            pb.rotation_quaternion = guard_f0_quats[b].copy()
        bpy.context.view_layer.update()
        return

    th_pb = arm.pose.bones["thigh_l"]
    ca_pb = arm.pose.bones["calf_l"]
    fo_pb = arm.pose.bones["foot_l"]
    for pb in (th_pb, ca_pb, fo_pb):
        pb.rotation_mode = "QUATERNION"

    # thigh_l local axes: X = up (+Z), Y = back (+Y), Z = right (-X).
    # +Z rotates thigh forward/up; +Y abducts outward (+X left); +X rotates leg axially.
    q_th = (
        Quaternion((0.0, 0.0, 1.0), math.radians(thigh_pitch_deg))
        @ Quaternion((0.0, 1.0, 0.0), math.radians(thigh_abduct_deg))
        @ Quaternion((1.0, 0.0, 0.0), math.radians(thigh_roll_deg))
    ).normalized()
    # calf_l: pure single-axis knee hinge (-Z bends knee backward; rest angle ~1 deg)
    q_ca = Quaternion((0.0, 0.0, 1.0), math.radians(-max(0.0, calf_bend_deg - 1.0))).normalized()
    # foot_l: +Z pulls toes toward shin; negative values counter the ~22.5 deg upward shin tilt so boot sole presses flat forward
    q_fo = Quaternion((0.0, 0.0, 1.0), math.radians(foot_dorsi_deg)).normalized()

    for b, q_fk in (("thigh_l", q_th), ("calf_l", q_ca), ("foot_l", q_fo)):
        pb = arm.pose.bones[b]
        if fk_blend < 1.0 - 1e-5:
            q_idle = guard_f0_quats[b]
            if q_fk.dot(q_idle) < 0.0:
                q_fk = -q_fk
            pb.rotation_quaternion = q_idle.slerp(q_fk, fk_blend).normalized()
        else:
            pb.rotation_quaternion = q_fk
    bpy.context.view_layer.update()


def project_cam_ndc(pt_w: Vector, pitch_down_deg: float = 0.0) -> tuple[float, float, float]:
    """Return (ndc_x, ndc_y, fwd_m) for UE 92 deg HFOV 16:9 camera; +/-1 are frame edges.

    pitch_down_deg > 0 tilts camera forward axis downward (matching C++ KickCameraPitchDipDeg).
    """
    d = pt_w - A.CAM_POS
    r, f, u = -d.x, -d.y, d.z
    if abs(pitch_down_deg) > 1e-5:
        rad = math.radians(pitch_down_deg)
        c, s = math.cos(rad), math.sin(rad)
        # Tilting camera DOWN by +rad moves a point at (f, u) to (f*c - u*s, f*s + u*c) in camera frame
        f, u = f * c - u * s, f * s + u * c
    if f <= 1e-4:
        return (0.0, 0.0, f)
    return (r / (f * TAN_HALF_HFOV), u / (f * TAN_HALF_VFOV), f)


def kick_cam_pitch_dip_deg(u: float, peak_deg: float = 7.5) -> float:
    """Deterministic local-1P kick camera pitch dip curve matching AAshenCharacter::CalcCamera."""
    def smoothstep(a: float, b: float, x: float) -> float:
        t = max(0.0, min(1.0, (x - a) / max(1e-5, b - a)))
        return t * t * (3.0 - 2.0 * t)
    if u < 0.06 or u > 0.87:
        return 0.0
    if u < 0.24:
        return peak_deg * smoothstep(0.06, 0.24, u)
    if u <= 0.54:
        return peak_deg
    return peak_deg * (1.0 - smoothstep(0.54, 0.87, u))


def winner_guard_base() -> dict:
    """Polished VT2 1P guard base shared as frame 0 / end pose across all clips."""
    base = A.guard_idle_params(0.0)

    # Right sword hand (Hayden 2026-12-07): pulled back ~8 cm so only thumb + first 3 fingers
    # (index/middle/ring-top) + crossguard stay in frame; pinky/pommel sit below bottom edge;
    # forearm-to-hand wrist bend <10 deg (straight, natural).
    base["sword_grip_w"] = A.cam_to_world(0.24, 0.34, -0.22)
    base["r_elbow_pole_w"] = A.cam_to_world(0.42, -0.06, -0.34)
    base["blade_up_w"] = A.cam_dir_to_world(0.14, -0.04, 0.99)
    base["blade_edge_w"] = A.cam_dir_to_world(-0.42, 0.89, 0.16)

    # Left free off-hand (Hayden 2026-12-07): pulled back slightly less (~5 cm) since it's empty;
    # keeps thumb/index ridge facing up-inward (+Z pinky edge aimed down-out) and straight wrist.
    base["l_hand_w"] = A.cam_to_world(-0.25, 0.36, -0.19)
    base["l_elbow_pole_w"] = A.cam_to_world(-0.45, -0.02, -0.34)
    base["l_hand_finger_w"] = A.cam_dir_to_world(0.32, 0.86, 0.39)
    base["l_hand_palm_w"] = A.cam_dir_to_world(-0.25, 0.25, -0.94)

    base["l_foot_pitch_deg"] = 0.0
    base["r_foot_pitch_deg"] = 0.0
    base["pelvis_offset_w"] = Vector((0.0, 0.0, -0.045))
    return base


def _wrist_bend_deg(arm, side: str) -> float:
    lr = (arm.matrix_world @ arm.pose.bones[f"lowerarm_{side}"].matrix).to_3x3().col[0].normalized()
    hr = (arm.matrix_world @ arm.pose.bones[f"hand_{side}"].matrix).to_3x3().col[0].normalized()
    return math.degrees(lr.angle(hr))


def bake_winner(arm, ctx, anim_name: str, n_frames: int, params_fn, frame_hook=None, post_solve_fn=None) -> Path:
    act = bpy.data.actions.new(anim_name)
    arm.animation_data_create().action = act
    prev_quats: dict = {}
    for f in range(n_frames + 1):
        t = f / float(FPS)
        p = params_fn(t)
        A.solve_frame_pose(arm, *ctx, **p)
        if post_solve_fn is not None:
            post_solve_fn(f, t, p)
        A.key_all_bones(arm, f, prev_quats)
        if frame_hook is not None:
            frame_hook(f, t, p)
    prev_out = A.OUT_DIR
    A.OUT_DIR = OUT_DIR
    try:
        return A.export_action_fbx(arm, anim_name, 0, n_frames)
    finally:
        A.OUT_DIR = prev_out


def author_winner_idle(arm, ctx, idle_clip) -> tuple[Path, dict]:
    """Organic KBS_Ready_Idle_001 mocap breathing/weight over the 3-finger VT2 guard pose."""
    n = 60
    dur = n / float(FPS)
    fr = idle_clip["frames"]
    span = dur * idle_clip["fps"]
    max_s = len(fr) - 1 - int(math.ceil(span))
    if max_s < 0:
        raise RuntimeError(f"Idle mocap too short: {len(fr)} frames")

    def seam_cost(s):
        a, b = B.sample(idle_clip, s), B.sample(idle_clip, s + span)
        return sum((a[k] - b[k]).length for k in ("hips", "hand_r", "hand_l"))

    s0 = min(range(max_s + 1), key=seam_cost)
    pairs = [(0.0, float(s0)), (dur, s0 + span)]
    D = B.deltas(idle_clip, pairs, dur)
    base = winner_guard_base()
    g = {
        "hip": (0.45, 0.65, 0.020),
        "yaw": (0.35, 3.0),
        "pitch": (0.40, 2.5),
        "roll": (0.35, 2.0),
        "hand_r": (0.25, 0.012),
        "hand_l": (0.25, 0.012),
    }

    def params(t):
        p = B.add_body(dict(base), D, t, g)
        ph = 2.0 * math.pi * (t / dur)
        p["blade_up_w"] = A.cam_dir_to_world(0.14 + 0.010 * math.sin(ph), -0.04 + 0.010 * math.cos(ph), 0.99)
        return p

    gate = {"max_r_bend": 0.0, "max_l_bend": 0.0, "f0_fingers_ndc_y": {}, "max_pinky_ndc_y": -9.9}
    idle_f0_quats: dict[str, Quaternion] = {}
    idle_f0_heads: dict[str, Vector] = {}

    def hook(f, _t, _p):
        nonlocal idle_f0_quats, idle_f0_heads
        gate["max_r_bend"] = max(gate["max_r_bend"], _wrist_bend_deg(arm, "r"))
        gate["max_l_bend"] = max(gate["max_l_bend"], _wrist_bend_deg(arm, "l"))
        _, py, _ = project_cam_ndc(arm.matrix_world @ arm.pose.bones["pinky_02_r"].head)
        gate["max_pinky_ndc_y"] = max(gate["max_pinky_ndc_y"], py)
        if f == 0:
            idle_f0_quats, idle_f0_heads = capture_current_f0_quats(arm)
            for b in ("thumb_02_r", "index_02_r", "middle_02_r", "ring_02_r", "pinky_02_r"):
                _, ny, _ = project_cam_ndc(arm.matrix_world @ arm.pose.bones[b].head)
                gate["f0_fingers_ndc_y"][b] = round(ny, 3)

    out = bake_winner(arm, ctx, "A_John_1P_GuardIdle", n, params, hook)

    # Fail-closed GuardIdle framing & wrist-straightness gate (checks solved bones across full loop)
    fy = gate["f0_fingers_ndc_y"]
    errs = []
    if gate["max_r_bend"] > 14.0:
        errs.append(f"right wrist bend {gate['max_r_bend']:.1f} deg > 14 deg")
    if gate["max_l_bend"] > 18.0:
        errs.append(f"left wrist bend {gate['max_l_bend']:.1f} deg > 18 deg")
    for b in ("thumb_02_r", "index_02_r", "middle_02_r"):
        if fy[b] <= -1.0:
            errs.append(f"{b} fell below bottom edge (ndc_y={fy[b]})")
    if gate["max_pinky_ndc_y"] > -1.0:
        errs.append(f"pinky_02_r rose onto screen during loop (max_ndc_y={gate['max_pinky_ndc_y']:.3f} > -1.0)")
    if errs:
        raise RuntimeError(f"GuardIdle gate FAILED: {errs} | gate={gate}")

    return out, {
        "loop_src": [s0, round(s0 + span, 1)],
        "seam_cost": round(seam_cost(s0), 4),
        "max_r_wrist_bend_deg": round(gate["max_r_bend"], 1),
        "max_l_wrist_bend_deg": round(gate["max_l_bend"], 1),
        "max_pinky_ndc_y": round(gate["max_pinky_ndc_y"], 3),
        "f0_fingers_ndc_y": fy,
    }, (idle_f0_quats, idle_f0_heads)


def author_winner_l1(
    arm,
    ctx,
    slash_clip,
    guard_f0_quats: dict[str, Quaternion],
    guard_f0_heads: dict[str, Vector],
) -> tuple[Path, dict]:
    """Body-driven FK diagonal Oberhau cleave (spine -> clavicle -> shoulder -> elbow -> forearm/wrist)."""
    n = 18
    dur = n / float(FPS)  # 0.60 s (f0..6 windup, f6..11 active cleave, f11..18 recovery)
    ta, tb = 6 / float(FPS), 11 / float(FPS)
    base = winner_guard_base()
    rest_cache = ctx[0]

    # Organic pelvis/body weight only from mocap slash (timing reference)
    fr = slash_clip["frames"]
    last = len(fr) - 1
    sp = [0.0] + [(fr[i]["hand_r"] - fr[i - 1]["hand_r"]).length for i in range(1, len(fr))]
    pk = max(range(2, last - 1), key=sp.__getitem__)
    apex = max(range(1, pk), key=lambda i: fr[i]["hand_r"].z)
    ft = min(last - 1, pk + max(2, (pk - apex) // 2))
    pairs = [(0.0, 0.0), (ta, float(apex)), (tb, float(ft)), (dur, float(last))]
    D = B.deltas(slash_clip, pairs, dur)
    body_g = {
        "hip": (0.28, 0.40, 0.025),
        "yaw": (0.0, 0.0),
        "pitch": (0.0, 0.0),
        "roll": (0.0, 0.0),
        "hand_r": (0.0, 0.0),
        "hand_l": (0.0, 0.0),
    }

    # Core torso rotation drives the swing from the body outward (wider windup coil + follow-through)
    spine_yaw_keys = [(0.00, 3.0), (0.10, -4.0), (0.20, -9.0), (0.233, -1.0), (0.267, 10.0), (0.30, 19.0), (0.35, 24.0), (0.433, 18.0), (dur, 3.0)]
    spine_pitch_keys = [(0.00, -3.0), (0.20, -5.0), (0.267, 2.5), (0.333, 6.0), (0.433, 4.0), (dur, -3.0)]
    spine_roll_keys = [(0.00, 0.0), (0.20, -4.5), (0.30, 5.5), (0.433, 3.5), (dur, 0.0)]

    # Left off-hand: brief counterbalance brace during L1 windup (Hayden 2026-12-07), then clears cleanly out of frame during slash
    l_hand_keys = [
        (0.00,  base["l_hand_w"]),
        (0.08,  A.cam_to_world(-0.20, 0.35, -0.15)),  # f02-03: crisp inward brace while coiling torso
        (0.14,  A.cam_to_world(-0.24, 0.32, -0.20)),  # f04: holding brace briefly before clearing
        (0.20,  A.cam_to_world(-0.44, 0.20, -0.38)),  # f06: clears bottom-left before blade crosses
        (0.34,  A.cam_to_world(-0.50, 0.14, -0.44)),  # f10: stays completely out of frame during cleave
        (0.48,  A.cam_to_world(-0.36, 0.26, -0.30)),  # f14: smooth return
        (dur,   base["l_hand_w"]),
    ]

    # Pure FK right-arm curves (clavicle -> upperarm -> single-hinge elbow -> forearm pronation + wrist snap)
    # Hayden 2026-12-07: VT2-style visible upper-right 2-o'clock cock-back anticipation (f03-f06, hand out at ~0.38m
    # so pommel never shoves into camera), longer & wider ~40 deg diagonal cleave (f07-f11, never vertical at f08),
    # and clean low-arc recovery (f12-f18) well below center reticle.
    fk_blend_keys = [(0.000, 0.0), (0.067, 0.85), (0.133, 1.0), (0.467, 1.0), (0.533, 0.55), (dur, 0.0)]
    clav_lift_keys = [(0.000, 3.5), (0.133, 11.0), (0.200, 14.0), (0.267, 12.0), (0.300, 9.0), (0.333, 5.0), (0.433, 0.0), (dur, 3.5)]
    clav_fwd_keys = [(0.000, 0.0), (0.100, 6.0), (0.200, 7.0), (0.267, 11.0), (0.333, 14.0), (0.433, 8.0), (dur, 0.0)]
    sh_raise_keys = [
        (0.000, 52.0),
        (0.100, 76.0),   # f03: lifting sword smoothly up-right into 2-o'clock anticipation
        (0.167, 88.0),   # f05: coiled high-right cock-back (gleaming blade angled ~45 deg up-right!)
        (0.200, 94.0),   # f06: peak high-right anticipation brace
        (0.233, 98.0),   # f07: elbow whips open from upper-right, hand & hilt elevated on screen
        (0.267, 96.0),   # f08: bold ~40 deg diagonal cleave sweeping upper-right -> center (hand + tip on screen!)
        (0.300, 90.0),   # f09: driving diagonally across center crosshair -> left
        (0.333, 76.0),   # f10: wide sweeping follow-through across lower-left
        (0.367, 58.0),   # f11: full low-left cleave finish
        (0.433, 34.0),   # f13: low-arc recovery (keeps blade well below center reticle!)
        (0.467, 32.0),   # f14: passing low underneath reticle
        (0.517, 42.0),   # f15.5: back on right side, lifting toward guard
        (dur,   52.0),
    ]
    sh_azimuth_keys = [
        (0.000,  28.0),
        (0.100,  16.0),  # f03: hand stays comfortably right of center (never shoving pommel at nose!)
        (0.167,  14.0),  # f05: high-right VT2 cock-back framing (crossguard + blade clearly visible)
        (0.200,  16.0),  # f06: peak coiled anticipation at right third
        (0.233,  14.0),  # f07: unleashing from upper-right
        (0.267,   8.0),  # f08: entering clearly in upper-right quadrant (long R->L diagonal arc!)
        (0.300, -16.0),  # f09: driving aggressively across center -> left
        (0.333, -28.0),  # f10: wide follow-through lower-left (tip cleanly inside left frame!)
        (0.367, -34.0),  # f11: extended low-left finish
        (0.433, -22.0),  # f13: low-arc return starting right
        (0.467,   4.0),  # f14: crossing low underneath
        (0.517,  22.0),  # f15.5: back on right side before lifting to guard
        (dur,    28.0),
    ]
    sh_roll_keys = [
        (0.000, -12.0),
        (0.100, -28.0),  # f03: tilts blade cleanly up-right (~2 o'clock) from the start of windup!
        (0.167, -34.0),  # f05: crisp VT2 2-o'clock cock-back silhouette (like f07 gold pose!)
        (0.200, -36.0),  # f06: coiled diagonal chamber ready to cleave
        (0.233, -44.0),  # f07: internal rotation drives into diagonal cut
        (0.267, -56.0),  # f08: committed diagonal Oberhau plane entering upper-right
        (0.300, -68.0),  # f09: full diagonal drive through center
        (0.333, -68.0),  # f10: wide low-left follow-through
        (0.367, -58.0),  # f11: low-left finish
        (0.433, -48.0),  # f13: keeps blade tilted low-outward during recovery
        (0.467, -42.0),  # f14: blade flat/low underneath reticle
        (0.517, -20.0),  # f15.5: easing toward guard angle on right side
        (dur,   -12.0),
    ]
    elbow_bend_keys = [
        (0.000, 68.0),
        (0.100, 50.0),   # f03: pushes hand smoothly forward-out (~0.40m) as blade cocks up-right
        (0.167, 44.0),   # f05: athletic VT2 high-right cock-back (zero pommel crowding!)
        (0.200, 44.0),   # f06: held coil at top of windup
        (0.233, 22.0),   # f07: elbow whips open FIRST (22 deg/frame!)
        (0.267, 18.0),   # f08: wide reach arc across upper-right -> center
        (0.300, 17.0),   # f09: extended while wrist/forearm whips!
        (0.333, 22.0),   # f10: wide extended follow-through
        (0.367, 28.0),   # f11: absorbing momentum low-left
        (0.433, 52.0),   # f13: tucking arm low underneath reticle
        (0.500, 64.0),   # f15: smooth return
        (dur,   68.0),
    ]
    # Strictly inside [-80, +80] forearm twist clamp! Positive +X pronation whips blade RIGHT -> LEFT.
    wrist_roll_keys = [
        (0.000, -76.0),
        (0.100, -72.0),
        (0.167, -70.0),  # f05: blade angled up-right at ~45 deg (clean gleaming steel!)
        (0.200, -72.0),  # f06: supinated cock (clean 2-o'clock blade silhouette!)
        (0.233, -68.0),  # f07: holding wrist lag while elbow opens first!
        (0.267, -52.0),  # f08: entering upper-right on diagonal slash plane!
        (0.300,  -4.0),  # f09: PEAK forearm pronation + wrist whip (+48 deg/frame RIGHT -> LEFT!)
        (0.333,  +8.0),  # f10: wide low-left finish (well inside +/-80 clamp)
        (0.367,  +4.0),  # f11: held follow-through
        (0.433, -18.0),  # f13: sweeping low underneath
        (0.467, -30.0),  # f14: still tilted low-right underneath reticle
        (0.517, -58.0),  # f15.5: rotating back toward guard on right side
        (dur,   -76.0),
    ]
    wrist_ulnar_keys = [
        (0.000,   0.0),
        (0.100,   0.0),  # f03: blade rises cleanly without flopping horizontal
        (0.167,  +2.0),  # f05: blade points cleanly up-right (~2 o'clock)
        (0.200,  +2.0),  # f06: coiled wrist ready to whip
        (0.233,  -2.0),  # f07: wrist lags behind elbow extension!
        (0.267, -28.0),  # f08: diagonal blade enters upper-right quadrant (tip cleanly inside top edge!)
        (0.300, -58.0),  # f09: PEAK 3D wrist whip (pronation + ulnar AFTER elbow peak!)
        (0.333, -66.0),  # f10: wide sweep through lower-left
        (0.367, -64.0),  # f11: low-left finish
        (0.433, -60.0),  # f13: keep blade angled low-down so tip NEVER pokes up through center reticle!
        (0.467, -54.0),  # f14: still low beneath reticle
        (0.517, -24.0),  # f15.5: back on right side, smoothly lifting to guard
        (dur,     0.0),
    ]
    wrist_flex_keys = [
        (0.000,  3.0),
        (0.167, -4.0),
        (0.200, -5.0),
        (0.267,  5.0),
        (0.333, 12.0),
        (0.433,  8.0),
        (dur,    3.0),
    ]

    def params(t):
        p = B.add_body(dict(base), D, t, body_g)
        p["spine_yaw_deg"] = A.hermite_scalar(spine_yaw_keys, t)
        p["spine_pitch_deg"] = A.hermite_scalar(spine_pitch_keys, t)
        p["spine_roll_deg"] = A.hermite_scalar(spine_roll_keys, t)
        p["l_hand_w"] = A.hermite_vec(l_hand_keys, t)
        return p

    max_abs_wrist_roll = 0.0

    def post_solve(_f, t, _p):
        nonlocal max_abs_wrist_roll
        wr = A.hermite_scalar(wrist_roll_keys, t)
        max_abs_wrist_roll = max(max_abs_wrist_roll, abs(wr))
        apply_fk_right_arm(
            arm,
            rest_cache,
            guard_f0_quats,
            fk_blend=max(0.0, min(1.0, A.hermite_scalar(fk_blend_keys, t))),
            clav_lift_deg=A.hermite_scalar(clav_lift_keys, t),
            clav_fwd_deg=A.hermite_scalar(clav_fwd_keys, t),
            sh_raise_deg=A.hermite_scalar(sh_raise_keys, t),
            sh_azimuth_deg=A.hermite_scalar(sh_azimuth_keys, t),
            sh_roll_deg=A.hermite_scalar(sh_roll_keys, t),
            elbow_bend_deg=A.hermite_scalar(elbow_bend_keys, t),
            wrist_roll_deg=wr,
            wrist_ulnar_deg=A.hermite_scalar(wrist_ulnar_keys, t),
            wrist_flex_deg=A.hermite_scalar(wrist_flex_keys, t),
        )

    w_rot = ctx[1].transposed()  # exact weapon rotation in hand_r space
    w_pos_m = ctx[2]             # exact weapon grip translation in hand_r space (meters)
    active_tips: list[tuple[int, float, float, float]] = []
    active_hands: list[tuple[int, float, float, float]] = []
    windup_guards: list[tuple[int, float, float, float]] = []
    recovery_reticle_hits: list[tuple[int, float, float]] = []
    grip_pts: list[Vector] = []
    tip_pts: list[Vector] = []
    elb_interior_deg: list[float] = []
    hand_local_quats: list[Quaternion] = []
    min_cam_dist_m = 999.0
    max_grip_fwd = 0.0
    f0_world_err_m = 9.9
    fend_world_err_m = 9.9
    f6_blade_right = 0.0

    def hook(f, _t, _p):
        nonlocal min_cam_dist_m, max_grip_fwd, f0_world_err_m, fend_world_err_m, f6_blade_right
        ua = arm.matrix_world @ arm.pose.bones["upperarm_r"].head
        la = arm.matrix_world @ arm.pose.bones["lowerarm_r"].head
        ha = arm.matrix_world @ arm.pose.bones["hand_r"].head
        if f == 0:
            f0_world_err_m = (ha - guard_f0_heads["hand_r"]).length
        if f == n:
            fend_world_err_m = (ha - guard_f0_heads["hand_r"]).length

        hr_m = arm.matrix_world @ arm.pose.bones["hand_r"].matrix
        hr_rot = hr_m.to_3x3().normalized()
        solved_grip_w = hr_m.translation + hr_rot @ w_pos_m
        solved_blade_up_w = (hr_rot @ w_rot).col[2].normalized()
        solved_guard_w = solved_grip_w + solved_blade_up_w * 0.08
        solved_mid_w = solved_grip_w + solved_blade_up_w * 0.42
        solved_tip_w = solved_grip_w + solved_blade_up_w * 0.76

        grip_pts.append(solved_grip_w.copy())
        tip_pts.append(solved_tip_w.copy())
        elb_interior_deg.append(180.0 - math.degrees((la - ua).normalized().angle((ha - la).normalized())))
        hand_local_quats.append(arm.pose.bones["hand_r"].rotation_quaternion.copy().normalized())
        min_cam_dist_m = min(min_cam_dist_m, (ha - A.CAM_POS).length, (la - A.CAM_POS).length)

        hx, hy, hf = project_cam_ndc(solved_grip_w)
        max_grip_fwd = max(max_grip_fwd, hf)
        if 3 <= f <= 6:
            gx, gy, gf = project_cam_ndc(solved_guard_w)
            windup_guards.append((f, round(gx, 3), round(gy, 3), round(gf, 3)))
        if f == 6:
            f6_blade_right = -solved_blade_up_w.x  # cam +right is world -X
        if 6 <= f <= 11:
            nx, ny, tf = project_cam_ndc(solved_tip_w)
            active_tips.append((f, round(nx, 3), round(ny, 3), round(tf, 3)))
        if 7 <= f <= 10:
            active_hands.append((f, round(hx, 3), round(hy, 3), round(hf, 3)))
        if 12 <= f <= 16:
            for pt in (solved_mid_w, solved_tip_w):
                rx, ry, rf = project_cam_ndc(pt)
                if rf > 0.05 and abs(rx) < 0.25 and abs(ry) < 0.35:
                    recovery_reticle_hits.append((f, round(rx, 3), round(ry, 3)))
                    break

    out = bake_winner(arm, ctx, "A_John_1P_LightSlash_L1", n, params, hook, post_solve_fn=post_solve)

    # Hayden-approved + Claude-hardened FK arm-whip & cleave gates (2026-12-07)
    g_travel = sum((grip_pts[i] - grip_pts[i - 1]).length for i in range(7, 12))
    t_travel = sum((tip_pts[i] - tip_pts[i - 1]).length for i in range(7, 12))
    tip_to_grip_ratio = t_travel / max(g_travel, 1e-6)
    elb_vel = [elb_interior_deg[i] - elb_interior_deg[i - 1] for i in range(1, len(elb_interior_deg))]
    # Full 3D hand_r local quaternion velocity captures BOTH forearm pronation and wrist ulnar/flex snap!
    wri_vel = [quat_angle_deg(hand_local_quats[i - 1], hand_local_quats[i]) for i in range(1, len(hand_local_quats))]
    elb_pk_f = max(range(5, 11), key=lambda i: elb_vel[i]) + 1
    wri_pk_f = max(range(5, 11), key=lambda i: wri_vel[i]) + 1
    on_screen_windup = [g for g in windup_guards if g[3] > 0.05 and 0.0 <= g[1] <= 1.0 and -1.0 <= g[2] <= 1.0]
    on_screen_active = [t for t in active_tips if t[3] > 0.05 and -1.0 <= t[1] <= 1.0 and -1.0 <= t[2] <= 1.0]
    on_screen_hands = [h for h in active_hands if h[3] > 0.05 and -1.0 <= h[1] <= 1.0 and -1.0 <= h[2] <= 1.0]

    errs = []
    if f0_world_err_m > 0.015 or fend_world_err_m > 0.015:
        errs.append(f"L1 baked GuardIdle f0 world mismatch: f0={f0_world_err_m:.4f} m fend={fend_world_err_m:.4f} m (> 0.015 m)")
    if max_abs_wrist_roll > 80.0:
        errs.append(f"L1 wrist_roll exceeded +/-80 deg twist clamp: {max_abs_wrist_roll:.1f} deg")
    if min_cam_dist_m < 0.22:
        errs.append(f"L1 arm clipped near camera: min_cam_dist={min_cam_dist_m:.3f} m (< 0.22 m)")
    if len(on_screen_windup) < 2:
        errs.append(f"L1 windup f03..f06 crossguard vanished off right edge ({len(on_screen_windup)}/4 on screen): {windup_guards}")
    if recovery_reticle_hits:
        errs.append(f"L1 recovery f12..f16 blade poked through center reticle: {recovery_reticle_hits}")
    if f6_blade_right <= 0.0:
        errs.append(f"L1 windup f06 blade already pointed left: blade_up_cam_right={f6_blade_right:.3f} (<= 0)")
    if tip_to_grip_ratio < 2.5:
        errs.append(f"L1 tip-to-grip travel ratio {tip_to_grip_ratio:.2f} < 2.5 (no blade whip!)")
    if not (elb_pk_f < wri_pk_f):
        errs.append(f"L1 kinetic chain inverted: elbow peak f{elb_pk_f} not before 3D wrist peak f{wri_pk_f}")
    if len(on_screen_hands) < 2:
        errs.append(f"L1 hand_r on screen only {len(on_screen_hands)} active frames (< 2): {active_hands}")
    if len(on_screen_active) < 3:
        errs.append(f"L1 blade tip on screen only {len(on_screen_active)} active frames (< 3): {active_tips}")
    else:
        if (on_screen_active[-1][1] - on_screen_active[0][1]) > -0.8:
            errs.append(f"L1 on-screen tip horizontal sweep too small: {on_screen_active}")
        if (on_screen_active[-1][2] - on_screen_active[0][2]) > -0.5:
            errs.append(f"L1 on-screen tip downward drop too small: {on_screen_active}")
    if errs:
        raise RuntimeError(
            f"L1 FK gate FAILED: {errs} | ratio={tip_to_grip_ratio:.2f} elb_pk=f{elb_pk_f} "
            f"wri_pk=f{wri_pk_f} f6_right={f6_blade_right:.3f} min_cam={min_cam_dist_m:.3f} "
            f"windup_guards={windup_guards} active_hands={active_hands} active_tips={active_tips}"
        )

    return out, {
        "mocap_body_events": {"apex": apex, "peak": pk, "follow": ft},
        "max_grip_fwd_m": round(max_grip_fwd, 3),
        "max_abs_wrist_roll_deg": round(max_abs_wrist_roll, 1),
        "tip_to_grip_ratio": round(tip_to_grip_ratio, 2),
        "elbow_peak_frame": elb_pk_f,
        "wrist_3d_peak_frame": wri_pk_f,
        "f6_blade_right": round(f6_blade_right, 3),
        "min_cam_dist_m": round(min_cam_dist_m, 3),
        "guard_f0_world_err_m": [round(f0_world_err_m, 4), round(fend_world_err_m, 4)],
        "windup_guard_ndc": windup_guards,
        "windup_guard_on_screen_frames": len(on_screen_windup),
        "recovery_reticle_hits": recovery_reticle_hits,
        "active_hand_ndc": active_hands,
        "active_hand_on_screen_frames": len(on_screen_hands),
        "active_tip_ndc": active_tips,
        "active_tip_on_screen_frames": len(on_screen_active),
    }


def author_winner_kick(
    arm,
    ctx,
    kick_clip,
    guard_f0_quats: dict[str, Quaternion],
    guard_f0_heads: dict[str, Vector],
) -> tuple[Path, dict]:
    """Left-leg FK Muay Thai Teep: cock at knee -> extend almost straight (<=15 deg) -> hip push & hold -> retract."""
    n = 23
    dur = n / float(FPS)  # 0.767 s at 30 fps (synced via PlayRate scale to 0.75 s KickProfile in AshenAnimInstance)
    base = winner_guard_base()
    rest_cache = ctx[0]

    # Extract mirrored organic torso micro-bounce from Mixamo kick
    fr = kick_clip["frames"]
    last = len(fr) - 1
    e = [f["foot_r"].z - f["foot_l"].z for f in fr]
    pk = max(range(len(e)), key=e.__getitem__)
    hot = [i for i in range(len(e)) if e[i] >= 0.6 * e[pk]]
    a0, a1 = hot[0], hot[-1]
    pairs = [(0.0, 0.0), (0.18, float(a0)), (0.45, float(a1)), (dur, float(last))]
    D = B.deltas(kick_clip, pairs, dur)

    # 3-beat FK Teep synchronized to KickProfile (0.18s windup / 0.12s active [f5.5..f9.2] / 0.45s recovery = 0.75s):
    #   f0..f5  (0.00 -> 0.167s): COCK UP BY THE KNEE (thigh +113 deg, calf tucked 102 deg)
    #   f5..f7  (0.167 -> 0.233s): SNAP STRAIGHT AT KNEE entering Active window (calf 102 -> 11 deg!)
    #   f7..f9  (0.233 -> 0.300s): PEAK HIP PUSH INSIDE ACTIVE WINDOW (pelvis drives forward ~9.5 cm; foot_z ~1.31-1.33 m,
    #                              stays inside approved [1.18, 1.34] m belly/lower-sternum gate; combined with -7.5 deg
    #                              local 1P camera pitch dip, full boot sole + shin rise cleanly into lower-center 1P!)
    #   f9..f12 (0.300 -> 0.400s): WEIGHTED IMPACT HOLD (solid hang on target)
    #   f12..f23(0.400 -> 0.767s): RE-CHAMBER & PLANT to baked GuardIdle f0
    fk_blend_keys = [(0.000, 0.0), (0.067, 0.75), (0.133, 1.0), (0.600, 1.0), (0.667, 0.65), (dur, 0.0)]
    thigh_pitch_keys = [
        (0.000, 19.8),
        (0.067, 68.0),
        (0.167, 111.0),  # f05: knee lifted high in chamber
        (0.233, 110.0),  # f07: snapping straight out at upper-belly / lower-sternum height
        (0.300, 107.5),  # f09: PEAK ACTIVE PUSH (with -15.0 deg pelvis lean-back -> ankle z ~1.31-1.33 m!)
        (0.400, 107.5),  # f12: rock-steady weighted hold end
        (0.533,  80.0),  # f16: re-chambering knee
        (0.667,  38.0),  # f20: lowering toward floor
        (dur,    19.8),
    ]
    thigh_abduct_keys = [(0.000, 0.0), (0.167, 2.0), (0.233, +6.0), (0.300, +7.5), (0.400, +7.5), (0.533, 2.0), (dur, 0.0)]
    thigh_roll_keys = [(0.000, 6.0), (0.167, 2.0), (0.300, 0.0), (0.400, 0.0), (dur, 6.0)]
    calf_bend_keys = [
        (0.000, 35.9),
        (0.067, 74.0),
        (0.167, 102.0),  # f05: tight knee chamber (heel tucked beneath thigh)
        (0.200,  56.0),  # f06: rapid snap-out entering Active window (step <= 46 deg)
        (0.233,  12.0),  # f07: straightened almost flat at knee (<= 15 deg!)
        (0.300,  10.0),  # f09: straight peak impact push inside Active window
        (0.400,  10.0),  # f12: held steady through weighted impact delay
        (0.533,  84.0),  # f16: snaps back into chamber on retract
        (0.667,  46.0),
        (dur,    35.9),
    ]
    # At f09 the shin angles ~22.5 deg above horizontal; negative foot_dorsi (-16 deg) counters that upward tilt
    # so the boot sole presses flat forward into the enemy's gut/chest instead of curling the toes back toward the player.
    foot_dorsi_keys = [
        (0.000,  14.8),
        (0.167,   0.0),  # relaxed foot during knee chamber
        (0.233, -15.0),  # boot sole vertical/flat forward entering Active window
        (0.300, -16.0),  # peak Active push: ball/sole leading flat forward (toes never point back at player!)
        (0.400, -16.0),  # steady weighted hold
        (0.533,   0.0),  # relaxed re-chamber
        (dur,    14.8),
    ]

    # Pelvis shifts over planted right leg (-X), then THRUSTS FORWARD (-Y) during Active f06->f09!
    # Kept low enough so planted right leg reach stays comfortably < 0.965.
    pelvis_keys = [
        (0.000, base["pelvis_offset_w"]),
        (0.167, Vector((-0.05,  0.015, -0.055))),  # f05: chamber balance over right foot
        (0.200, Vector((-0.055,-0.015, -0.062))),  # f06: beginning forward hip drive
        (0.233, Vector((-0.06, -0.055, -0.074))),  # f07: leg straightened, driving hip forward
        (0.300, Vector((-0.06, -0.115, -0.095))),  # f09: +10 cm forward pelvis push inside Active window!
        (0.400, Vector((-0.06, -0.115, -0.095))),  # f12: rock-steady weighted hold
        (0.533, Vector((-0.03, -0.025, -0.058))),  # f16: retracting
        (dur,   base["pelvis_offset_w"]),
    ]
    # -15.0 deg lean-back raises boot naturally toward top of belly/sternum window while keeping 3P athletic
    pelvis_pitch_keys = [(0.000, 0.0), (0.167, -7.0), (0.233, -12.0), (0.300, -15.0), (0.400, -15.0), (0.533, -5.0), (dur, 0.0)]
    spine_pitch_keys = [(0.000, -3.0), (0.167, -3.0), (0.233, -3.0), (0.300, -3.0), (0.400, -3.0), (0.533, -3.0), (dur, -3.0)]
    spine_yaw_keys = [(0.000, 3.0), (0.167, 6.0), (0.300, 12.0), (0.400, 11.0), (dur, 3.0)]
    spine_roll_keys = [(0.000, 0.0), (0.167, -3.5), (0.300, -6.0), (0.400, -5.0), (dur, 0.0)]

    # Arms flare wider outward-down for athletic balance, opening lower-center clearly for the left boot!
    grip_keys = [
        (0.000, base["sword_grip_w"]),
        (0.167, A.cam_to_world(0.32, 0.28, -0.26)),
        (0.300, A.cam_to_world(0.38, 0.24, -0.29)),
        (0.400, A.cam_to_world(0.36, 0.26, -0.28)),
        (0.567, A.cam_to_world(0.28, 0.31, -0.23)),
        (dur,   base["sword_grip_w"]),
    ]
    l_hand_keys = [
        (0.000, base["l_hand_w"]),
        (0.167, A.cam_to_world(-0.36, 0.26, -0.28)),
        (0.300, A.cam_to_world(-0.44, 0.18, -0.35)),
        (0.400, A.cam_to_world(-0.42, 0.20, -0.33)),
        (0.567, A.cam_to_world(-0.30, 0.31, -0.22)),
        (dur,   base["l_hand_w"]),
    ]

    def params(t):
        p = dict(base)
        d_hip = D["hips"](t)
        p["pelvis_offset_w"] = A.hermite_vec(pelvis_keys, t) + Vector((-d_hip.x * 0.10, d_hip.y * 0.08, d_hip.z * 0.12))
        p["pelvis_pitch_deg"] = A.hermite_scalar(pelvis_pitch_keys, t)
        p["spine_pitch_deg"] = A.hermite_scalar(spine_pitch_keys, t)
        p["spine_yaw_deg"] = A.hermite_scalar(spine_yaw_keys, t)
        p["spine_roll_deg"] = A.hermite_scalar(spine_roll_keys, t)
        # Keep right foot solidly planted on ground via IK
        p["r_foot_w"] = base["r_foot_w"]
        p["r_knee_pole_w"] = Vector((-0.18, -0.52, 0.50))
        p["r_foot_pitch_deg"] = 0.0
        p["sword_grip_w"] = A.hermite_vec(grip_keys, t)
        p["l_hand_w"] = A.hermite_vec(l_hand_keys, t)
        return p

    def post_solve(_f, t, _p):
        apply_fk_left_leg(
            arm,
            guard_f0_quats,
            fk_blend=max(0.0, min(1.0, A.hermite_scalar(fk_blend_keys, t))),
            thigh_pitch_deg=A.hermite_scalar(thigh_pitch_keys, t),
            thigh_abduct_deg=A.hermite_scalar(thigh_abduct_keys, t),
            thigh_roll_deg=A.hermite_scalar(thigh_roll_keys, t),
            calf_bend_deg=A.hermite_scalar(calf_bend_keys, t),
            foot_dorsi_deg=A.hermite_scalar(foot_dorsi_keys, t),
        )
        # Counter-pitch neck/head against pelvis_pitch so John keeps eyes level on target during teep
        pp = A.hermite_scalar(pelvis_pitch_keys, t)
        if abs(pp) > 1e-4:
            A.apply_world_rot_delta(arm, "neck_01", Matrix.Rotation(math.radians(-pp * 0.50), 3, "X"))
            A.apply_world_rot_delta(arm, "head", Matrix.Rotation(math.radians(-pp * 0.50), 3, "X"))

    r_leg_len = rest_cache["thigh_r"]["len"] + rest_cache["calf_r"]["len"]
    max_planted_r_reach = 0.0
    max_thigh_from_f0_deg = 0.0
    max_thigh_step_deg = 0.0
    max_calf_step_deg = 0.0
    prev_thigh_q = None
    prev_calf_q = None
    q_thigh_0 = None
    chamber_knee_bend_deg = 0.0
    chamber_knee_z = 0.0
    push_knee_bends: list[float] = []
    foot_pos_by_f: dict[int, Vector] = {}
    pelvis_pos_by_f: dict[int, Vector] = {}
    ball_1p_push: list[tuple[int, float, float]] = []
    ball_1p_push_dipped: list[tuple[int, float, float]] = []
    min_torso_cam_dist_m = 999.0
    f0_world_err_m = 9.9
    fend_world_err_m = 9.9

    def hook(f, _t, _p):
        nonlocal max_planted_r_reach, max_thigh_from_f0_deg, max_thigh_step_deg, max_calf_step_deg
        nonlocal prev_thigh_q, prev_calf_q, q_thigh_0, chamber_knee_bend_deg, chamber_knee_z
        nonlocal f0_world_err_m, fend_world_err_m, min_torso_cam_dist_m
        r_hip_w = arm.matrix_world @ arm.pose.bones["thigh_r"].head
        r_foot_w = arm.matrix_world @ arm.pose.bones["foot_r"].head
        max_planted_r_reach = max(max_planted_r_reach, (r_foot_w - r_hip_w).length / r_leg_len)

        pel_w = arm.matrix_world @ arm.pose.bones["pelvis"].head
        th_w = arm.matrix_world @ arm.pose.bones["thigh_l"].head
        ca_w = arm.matrix_world @ arm.pose.bones["calf_l"].head
        fo_w = arm.matrix_world @ arm.pose.bones["foot_l"].head
        ball_w = arm.matrix_world @ arm.pose.bones["ball_l"].head if "ball_l" in arm.pose.bones else fo_w
        sp_w = arm.matrix_world @ arm.pose.bones["spine_05"].head if "spine_05" in arm.pose.bones else pel_w
        min_torso_cam_dist_m = min(min_torso_cam_dist_m, (sp_w - A.CAM_POS).length)
        if f == 0:
            f0_world_err_m = (fo_w - guard_f0_heads["foot_l"]).length
        if f == n:
            fend_world_err_m = (fo_w - guard_f0_heads["foot_l"]).length

        knee_bend_deg = math.degrees((ca_w - th_w).normalized().angle((fo_w - ca_w).normalized()))
        foot_pos_by_f[f] = fo_w.copy()
        pelvis_pos_by_f[f] = pel_w.copy()
        if f == 5:
            chamber_knee_bend_deg = knee_bend_deg
            chamber_knee_z = ca_w.z
        if 7 <= f <= 12:
            push_knee_bends.append(knee_bend_deg)
            bx, by, bf = project_cam_ndc(ball_w)
            dip_deg = kick_cam_pitch_dip_deg(f / float(n))
            dx, dy, df = project_cam_ndc(ball_w, pitch_down_deg=dip_deg)
            if bf > 0.1:
                ball_1p_push.append((f, round(bx, 3), round(by, 3)))
            if df > 0.1:
                ball_1p_push_dipped.append((f, round(dx, 3), round(dy, 3)))

        qt = arm.pose.bones["thigh_l"].rotation_quaternion.normalized()
        qc = arm.pose.bones["calf_l"].rotation_quaternion.normalized()
        if q_thigh_0 is None:
            q_thigh_0 = qt.copy()
        else:
            max_thigh_from_f0_deg = max(max_thigh_from_f0_deg, quat_angle_deg(q_thigh_0, qt))
        if prev_thigh_q is not None:
            max_thigh_step_deg = max(max_thigh_step_deg, quat_angle_deg(prev_thigh_q, qt))
            max_calf_step_deg = max(max_calf_step_deg, quat_angle_deg(prev_calf_q, qc))
        prev_thigh_q = qt.copy()
        prev_calf_q = qc.copy()

    out = bake_winner(arm, ctx, "A_John_1P_Kick", n, params, hook, post_solve_fn=post_solve)

    # Hayden-approved + Claude-hardened FK Teep Kick gates (2026-12-07; peak aligned to Active window f06..f09)
    max_push_knee_bend = max(push_knee_bends) if push_knee_bends else 999.0
    pelvis_push_fwd_m = -(pelvis_pos_by_f[9].y - pelvis_pos_by_f[6].y)  # -Y is forward!
    foot_push_fwd_m = -(foot_pos_by_f[9].y - foot_pos_by_f[6].y)
    hold_drift_m = max((foot_pos_by_f[f] - foot_pos_by_f[9]).length for f in (9, 10, 11, 12))
    foot_f09_z = foot_pos_by_f[9].z
    ball_on_screen = [b for b in ball_1p_push if abs(b[1]) <= 0.45 and b[2] > -1.0]
    ball_dipped_prominent = [b for b in ball_1p_push_dipped if abs(b[1]) <= 0.45 and b[2] >= -0.60]
    errs = []
    if f0_world_err_m > 0.015 or fend_world_err_m > 0.015:
        errs.append(f"Kick baked GuardIdle f0 world mismatch: f0={f0_world_err_m:.4f} m fend={fend_world_err_m:.4f} m (> 0.015 m)")
    if min_torso_cam_dist_m < 0.20:
        errs.append(f"Kick torso clipped near camera: min_torso_cam_dist={min_torso_cam_dist_m:.3f} m (< 0.20 m)")
    if chamber_knee_bend_deg < 80.0:
        errs.append(f"Kick chamber f05 knee bend {chamber_knee_bend_deg:.1f} deg < 80 deg (weak chamber)")
    if max_push_knee_bend > 15.0:
        errs.append(f"Kick push/hold knee bend {max_push_knee_bend:.1f} deg > 15 deg (leg did not straighten!)")
    if not (1.18 <= foot_f09_z <= 1.34):
        errs.append(f"Kick belly/lower-sternum height out of window [1.18, 1.34] m: foot_f09_z={foot_f09_z:.3f} m")
    if len(ball_on_screen) < 3:
        errs.append(f"Kick boot forefoot visible in undipped 1P lower-center only {len(ball_on_screen)} frames (< 3): {ball_1p_push}")
    if len(ball_dipped_prominent) < 3:
        errs.append(f"Kick boot forefoot prominent (>= -0.60 NDC) in dipped 1P only {len(ball_dipped_prominent)} frames (< 3): {ball_1p_push_dipped}")
    if pelvis_push_fwd_m < 0.06:
        errs.append(f"Kick pelvis push f06->f09 forward travel {pelvis_push_fwd_m:.3f} m < 0.06 m")
    if foot_push_fwd_m < 0.06:
        errs.append(f"Kick foot push f06->f09 forward travel {foot_push_fwd_m:.3f} m < 0.06 m")
    if hold_drift_m > 0.03:
        errs.append(f"Kick hold f09..f12 drift {hold_drift_m:.3f} m > 0.03 m")
    if max_planted_r_reach >= 0.97:
        errs.append(f"Planted right leg overstretched: reach={max_planted_r_reach:.4f} >= 0.97")
    if max_thigh_step_deg > 40.0:
        errs.append(f"thigh_l frame step {max_thigh_step_deg:.1f} deg > 40 deg (spin risk)")
    if max_calf_step_deg > 48.0:
        errs.append(f"calf_l frame step {max_calf_step_deg:.1f} deg > 48 deg (spin risk)")
    if max_thigh_from_f0_deg > 125.0:
        errs.append(f"thigh_l max rotation from f0 {max_thigh_from_f0_deg:.1f} deg > 125 deg")
    if errs:
        raise RuntimeError(
            f"Kick FK gate FAILED: {errs} | chamber_bend={chamber_knee_bend_deg:.1f} "
            f"push_bend={max_push_knee_bend:.1f} pelvis_push_m={pelvis_push_fwd_m:.3f} "
            f"foot_push_m={foot_push_fwd_m:.3f} hold_drift={hold_drift_m:.3f} "
            f"planted_r_reach={max_planted_r_reach:.4f} foot_f09_z={foot_f09_z:.3f} "
            f"ball_1p={ball_1p_push} ball_dipped={ball_1p_push_dipped} "
            f"thigh_step={max_thigh_step_deg:.1f} calf_step={max_calf_step_deg:.1f}"
        )

    return out, {
        "mocap_kick_events": {"a0": a0, "peak": pk, "a1": a1},
        "chamber_knee_bend_deg": round(chamber_knee_bend_deg, 1),
        "chamber_knee_z_m": round(chamber_knee_z, 3),
        "max_push_knee_bend_deg": round(max_push_knee_bend, 1),
        "pelvis_push_fwd_m": round(pelvis_push_fwd_m, 3),
        "foot_push_fwd_m": round(foot_push_fwd_m, 3),
        "foot_f09_pos_m": [round(foot_pos_by_f[9].x, 3), round(foot_pos_by_f[9].y, 3), round(foot_f09_z, 3)],
        "ball_1p_push_ndc": ball_1p_push,
        "ball_1p_push_dipped_ndc": ball_1p_push_dipped,
        "min_torso_cam_dist_m": round(min_torso_cam_dist_m, 3),
        "hold_drift_m": round(hold_drift_m, 4),
        "max_planted_r_reach": round(max_planted_r_reach, 4),
        "guard_f0_world_err_m": [round(f0_world_err_m, 4), round(fend_world_err_m, 4)],
        "max_thigh_from_f0_deg": round(max_thigh_from_f0_deg, 1),
        "max_thigh_l_step_deg": round(max_thigh_step_deg, 1),
        "max_calf_l_step_deg": round(max_calf_step_deg, 1),
    }


def main() -> int:
    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    arm = bpy.data.objects["John_Body_root"]
    A.reset_armature(arm)
    rest_cache = A.build_rest_cache(arm)
    rest_cache["_rest_elbow_bend_deg"] = compute_rest_elbow_bend_deg(arm)
    r_quats, l_quats = A.load_finger_poses()
    poses = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
    wm = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    ctx = (rest_cache, wm.to_3x3().normalized().transposed(), wm.translation * 0.01, r_quats, l_quats)

    # Import real mocap references once, then immediately delete temp objects before baking
    idle_clip = B.import_mocap(B.IDLE_FBX, "ue4")
    slash_clip = B.import_mocap(B.SLASH_FBX, "mixamo")
    kick_clip = B.import_mocap(B.KICK_FBX, "mixamo")

    outs, meta = {}, {}
    outs["idle"], meta["idle"], (guard_f0_quats, guard_f0_heads) = author_winner_idle(arm, ctx, idle_clip)
    outs["l1"], meta["l1"] = author_winner_l1(arm, ctx, slash_clip, guard_f0_quats, guard_f0_heads)
    outs["kick"], meta["kick"] = author_winner_kick(arm, ctx, kick_clip, guard_f0_quats, guard_f0_heads)

    print(json.dumps({
        "avenue": "Hybrid_Winner_v4_FK",
        "outputs": {k: str(v) for k, v in outs.items()},
        "meta": meta,
    }, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
