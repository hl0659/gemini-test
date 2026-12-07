"""A1.5 Hybrid Winner — Best-of-Both 1P Combat Animation Author (Gemini + Claude Joint Design).

Combines:
- Real mocap organic breathing/micro-drift in Guard Idle (`KBS_Ready_Idle_001`) and organic
  torso/pelvis weight in L1 & Kick (mirrored for left-leg kick).
- Exact analytical Two-Bone IK (singularity-free bend-plane normal + quaternion hemisphere
  continuity so knees/wrists never spin 360 deg), `weapon_matrix_in_hand_space` grip lock,
  and smooth forearm twist distribution.
- Hayden PIE round-2 adjustments (2026-12-07):
  1. Guard Idle: right sword hand pulled back ~8 cm so only the first three fingers + thumb
     and crossguard sit in frame (pinky/pommel below bottom edge, <12 deg straight wrist);
     empty left off-hand pulled back slightly less (~5 cm), keeping the thumb-up ridge.
  2. Light Slash L1: blade-tip-driven downward-diagonal cleave (hand stays <=0.46 m forward,
     zero punch; blade tip chops monotonically high-right -> low-left across the crosshair).
  3. Front Kick: left-leg Muay Thai teep (right leg planted on sword side), 0.75 s cadence
     (0.18 s knee-lift chamber -> 0.12 s horizontal push slightly above sternum -> 0.15 s
     weighted hold -> retract & plant), gated against hip over-rotation and knee spin.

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
from mathutils import Matrix, Vector

sys.path.insert(0, str(Path(__file__).resolve().parent))
import author_1p_avenue_a as A
import author_1p_avenue_b as B

OUT_DIR = A.REPO_ROOT / "ArtSource" / "Exports" / "Anims" / "A15_Winner"
FPS = A.FPS
TAN_HALF_HFOV = math.tan(math.radians(92.0 * 0.5))  # 1.03553 (92 deg HFOV)
TAN_HALF_VFOV = TAN_HALF_HFOV * (9.0 / 16.0)        # 0.58249 (16:9)


def project_cam_ndc(pt_w: Vector) -> tuple[float, float, float]:
    """Return (ndc_x, ndc_y, fwd_m) for UE 92 deg HFOV 16:9 camera; +/-1 are frame edges."""
    d = pt_w - A.CAM_POS
    r, f, u = -d.x, -d.y, d.z
    if f <= 1e-4:
        return (0.0, 0.0, f)
    return (r / (f * TAN_HALF_HFOV), u / (f * TAN_HALF_VFOV), f)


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


def bake_winner(arm, ctx, anim_name: str, n_frames: int, params_fn, frame_hook=None) -> Path:
    act = bpy.data.actions.new(anim_name)
    arm.animation_data_create().action = act
    prev_quats: dict = {}
    for f in range(n_frames + 1):
        t = f / float(FPS)
        p = params_fn(t)
        A.solve_frame_pose(arm, *ctx, **p)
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

    def hook(f, _t, _p):
        gate["max_r_bend"] = max(gate["max_r_bend"], _wrist_bend_deg(arm, "r"))
        gate["max_l_bend"] = max(gate["max_l_bend"], _wrist_bend_deg(arm, "l"))
        _, py, _ = project_cam_ndc(arm.matrix_world @ arm.pose.bones["pinky_02_r"].head)
        gate["max_pinky_ndc_y"] = max(gate["max_pinky_ndc_y"], py)
        if f == 0:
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
    }


def author_winner_l1(arm, ctx, slash_clip) -> tuple[Path, dict]:
    """Blade-tip-driven downward-diagonal cleave (high-right -> low-left across enemy, zero punch)."""
    n = 18
    dur = n / float(FPS)  # 0.60 s (f0..6 windup, f6..11 active, f11..18 recovery)
    ta, tb = 6 / float(FPS), 11 / float(FPS)
    base = winner_guard_base()

    # Organic pelvis/body weight only from mocap slash
    fr = slash_clip["frames"]
    last = len(fr) - 1
    sp = [0.0] + [(fr[i]["hand_r"] - fr[i - 1]["hand_r"]).length for i in range(1, len(fr))]
    pk = max(range(2, last - 1), key=sp.__getitem__)
    apex = max(range(1, pk), key=lambda i: fr[i]["hand_r"].z)
    ft = min(last - 1, pk + max(2, (pk - apex) // 2))
    pairs = [(0.0, 0.0), (ta, float(apex)), (tb, float(ft)), (dur, float(last))]
    D = B.deltas(slash_clip, pairs, dur)
    body_g = {
        "hip": (0.30, 0.45, 0.03),
        "yaw": (0.0, 0.0),
        "pitch": (0.0, 0.0),
        "roll": (0.0, 0.0),
        "hand_r": (0.0, 0.0),
        "hand_l": (0.0, 0.0),
    }

    # Grip path: sweeps SIDEWAYS and DOWNWARD without punching forward (fwd stays <= 0.44 m!).
    # Blade tip path (85 cm along blade): kept broadside to the camera (tip_fwd ~ 0.64..0.70 m,
    # NOT 1.16 m!) so 88-95% of the gleaming 85 cm steel blade slices diagonally DOWNWARD across
    # the enemy with ZERO stab foreshortening and ZERO pommel-in-face!
    base_tip = base["sword_grip_w"] + base["blade_up_w"].normalized() * 0.85

    grip_keys = [
        (0.000, base["sword_grip_w"]),
        (0.100, A.cam_to_world(0.35, 0.34, -0.02)),   # f03: lifting up-right into windup
        (0.200, A.cam_to_world(0.38, 0.36,  0.12)),   # f06: high-right chamber apex
        (0.233, A.cam_to_world(0.24, 0.42,  0.06)),   # f07: starting broadside downward chop
        (0.267, A.cam_to_world(0.08, 0.44, -0.04)),   # f08: slashing diagonally down across upper-center
        (0.300, A.cam_to_world(-0.08, 0.44, -0.14)),  # f09: cleaving downward across enemy chest!
        (0.333, A.cam_to_world(-0.22, 0.40, -0.22)),  # f10: driving down-left through follow-through
        (0.367, A.cam_to_world(-0.32, 0.36, -0.28)),  # f11: full downward-left follow-through
        (0.433, A.cam_to_world(-0.28, 0.34, -0.30)),  # f13: weighty settle low-left
        (0.517, A.cam_to_world(0.16, 0.34, -0.30)),   # f15.5: clean low-right recovery well off center
        (dur,   base["sword_grip_w"]),
    ]

    tip_keys = [
        (0.000, base_tip),
        (0.100, A.cam_to_world(0.58, 0.52,  0.76)),   # f03: tip rising high-right
        (0.200, A.cam_to_world(0.64, 0.62,  0.86)),   # f06: blade cocked high-right for downward cut
        (0.233, A.cam_to_world(0.26, 0.88,  0.44)),   # f07: full gleaming blade entering upper-right!
        (0.267, A.cam_to_world(-0.20, 0.92,  0.14)),  # f08: full 85cm blade slashing diagonally across upper-center!
        (0.300, A.cam_to_world(-0.58, 0.90, -0.22)),  # f09: full-length cleave chopping diagonally down-left!
        (0.333, A.cam_to_world(-0.80, 0.82, -0.56)),  # f10: sweeping low-left!
        (0.367, A.cam_to_world(-0.86, 0.74, -0.76)),  # f11: full downward follow-through!
        (0.433, A.cam_to_world(-0.76, 0.72, -0.72)),  # f13: deceleration low-left
        (0.517, A.cam_to_world(0.36, 0.58,  0.48)),   # f15.5: raising cleanly on right third
        (dur,   base_tip),
    ]

    # Cutting edge leads cleanly down-left throughout the active chop
    blade_edge_keys = [
        (0.000, base["blade_edge_w"]),
        (0.200, A.cam_dir_to_world(-0.74, 0.25, -0.62)),
        (0.267, A.cam_dir_to_world(-0.76, 0.08, -0.64)),
        (0.333, A.cam_dir_to_world(-0.68, -0.15, -0.72)),
        (0.433, A.cam_dir_to_world(-0.48, -0.25, -0.84)),
        (0.517, A.cam_dir_to_world(-0.45, 0.85, -0.26)),
        (dur,   base["blade_edge_w"]),
    ]

    spine_yaw_keys = [(0.00, 3.0), (0.20, -20.0), (0.31, 18.0), (0.43, 15.0), (dur, 3.0)]
    spine_pitch_keys = [(0.00, -3.0), (0.20, -7.0), (0.32, 7.0), (0.45, 4.0), (dur, -3.0)]
    spine_roll_keys = [(0.00, 0.0), (0.20, -5.0), (0.32, 5.0), (dur, 0.0)]

    r_elbow_keys = [
        (0.00, base["r_elbow_pole_w"]),
        (0.20, A.cam_to_world(0.62, -0.02, -0.14)),
        (0.28, A.cam_to_world(0.36, 0.08, -0.30)),
        (0.37, A.cam_to_world(-0.08, 0.10, -0.44)),
        (0.52, A.cam_to_world(0.38, -0.04, -0.38)),
        (dur,  base["r_elbow_pole_w"]),
    ]

    l_hand_keys = [
        (0.00, base["l_hand_w"]),
        (0.16, A.cam_to_world(-0.38, 0.22, -0.36)),
        (0.34, A.cam_to_world(-0.46, 0.14, -0.42)),
        (0.50, A.cam_to_world(-0.34, 0.28, -0.30)),
        (dur,  base["l_hand_w"]),
    ]
    clav_r_keys = [(0.00, 3.5), (0.20, 12.0), (0.31, 5.0), (dur, 3.5)]

    def params(t):
        p = B.add_body(dict(base), D, t, body_g)
        grip_w = A.hermite_vec(grip_keys, t)
        tip_w = A.hermite_vec(tip_keys, t)
        p["spine_yaw_deg"] = A.hermite_scalar(spine_yaw_keys, t)
        p["spine_pitch_deg"] = A.hermite_scalar(spine_pitch_keys, t)
        p["spine_roll_deg"] = A.hermite_scalar(spine_roll_keys, t)
        p["sword_grip_w"] = grip_w
        p["blade_up_w"] = (tip_w - grip_w).normalized()
        p["blade_edge_w"] = A.hermite_vec(blade_edge_keys, t).normalized()
        p["r_elbow_pole_w"] = A.hermite_vec(r_elbow_keys, t)
        p["l_hand_w"] = A.hermite_vec(l_hand_keys, t)
        p["clavicle_r_lift_deg"] = A.hermite_scalar(clav_r_keys, t)
        return p

    w_rot = ctx[1].transposed()  # exact weapon rotation in hand_r space
    w_pos_m = ctx[2]             # exact weapon grip translation in hand_r space (meters)
    active_tips: list[tuple[int, float, float, float]] = []
    max_grip_fwd = 0.0

    def hook(f, _t, _p):
        nonlocal max_grip_fwd
        # Measure ACTUAL post-IK solved hand_r + weapon socket transform (not input targets!)
        hr_m = arm.matrix_world @ arm.pose.bones["hand_r"].matrix
        hr_rot = hr_m.to_3x3().normalized()
        solved_grip_w = hr_m.translation + hr_rot @ w_pos_m
        solved_blade_up_w = (hr_rot @ w_rot).col[2].normalized()
        _, _, gf = project_cam_ndc(solved_grip_w)
        max_grip_fwd = max(max_grip_fwd, gf)
        if 6 <= f <= 11:
            # Arming sword tip is +0.76 m along weapon +Z (matches render_1p_anim_review.py)
            solved_tip_w = solved_grip_w + solved_blade_up_w * 0.76
            nx, ny, tf = project_cam_ndc(solved_tip_w)
            active_tips.append((f, round(nx, 3), round(ny, 3), round(tf, 3)))

    out = bake_winner(arm, ctx, "A_John_1P_LightSlash_L1", n, params, hook)

    # Fail-closed L1 downward-chop gate (prevents "punch" regression!)
    errs = []
    if max_grip_fwd > 0.48:
        errs.append(f"L1 grip punched too far forward: {max_grip_fwd:.3f} m (> 0.48 m)")
    on_screen_active = [t for t in active_tips if -1.0 <= t[1] <= 1.0 and -1.0 <= t[2] <= 1.0]
    if len(on_screen_active) < 3:
        errs.append(f"L1 blade tip on screen only {len(on_screen_active)} active frames (< 3): {active_tips}")
    for i in range(1, len(active_tips)):
        f_prev, x_prev, y_prev, _ = active_tips[i - 1]
        f_cur, x_cur, y_cur, _ = active_tips[i]
        if x_cur >= x_prev:
            errs.append(f"L1 tip failed to move left f{f_prev}->f{f_cur}: x {x_prev} -> {x_cur}")
        if y_cur >= y_prev:
            errs.append(f"L1 tip failed to chop downward f{f_prev}->f{f_cur}: y {y_prev} -> {y_cur}")
    if errs:
        raise RuntimeError(f"L1 gate FAILED: {errs} | active_tips={active_tips}")

    return out, {
        "mocap_body_events": {"apex": apex, "peak": pk, "follow": ft},
        "max_grip_fwd_m": round(max_grip_fwd, 3),
        "active_tip_ndc": active_tips,
        "active_tip_on_screen_frames": len(on_screen_active),
    }


def author_winner_kick(arm, ctx, kick_clip) -> tuple[Path, dict]:
    """Left-leg Muay Thai Teep: knee-lift chamber (0.18s) -> push (0.12s) -> weighted hold (0.15s) -> retract & plant (0.30s)."""
    n = 23
    dur = n / float(FPS)  # 0.767 s at 30 fps (synced to KickProfile 0.18 / 0.12 / 0.45 = 0.75 s)
    base = winner_guard_base()

    # Extract mirrored organic torso recoil from Mixamo kick (source is right-leg, mirror to left-leg!)
    fr = kick_clip["frames"]
    last = len(fr) - 1
    e = [f["foot_r"].z - f["foot_l"].z for f in fr]
    pk = max(range(len(e)), key=e.__getitem__)
    hot = [i for i in range(len(e)) if e[i] >= 0.6 * e[pk]]
    a0, a1 = hot[0], hot[-1]
    pairs = [(0.0, 0.0), (0.18, float(a0)), (0.45, float(a1)), (dur, float(last))]
    D = B.deltas(kick_clip, pairs, dur)

    # Left leg (thigh_l/calf_l/foot_l) kicks; right leg (foot_r) stays planted on the sword side!
    # John faces -Y, +Z up, +X = John's LEFT. Left hip rest = (+0.10, -0.03, 0.99), L1+L2 = 0.901 m.
    # 3-beat Teep (Hayden 2026-12-07):
    #   0.00 -> 0.18 s (f0..5.4):  LIFT TO HEIGHT (knee drives high & forward, foot tucked beneath knee)
    #   0.18 -> 0.30 s (f5.4..9):  HORIZONTAL PUSH (boot drives straight forward at raised chest height z=1.36 m)
    #   0.30 -> 0.45 s (f9..13.5): WEIGHTED HOLD / DELAY at full extension (<=1.5 cm drift for heavy feel!)
    #   0.45 -> 0.62 s (f13.5..19): RETRACT cleanly back through chamber
    #   0.62 -> 0.767 s (f19..23): PLANT firmly back into guard
    l_foot_keys = [
        (0.00, base["l_foot_w"]),
        (0.09, Vector((0.10, -0.22, 0.54))),   # Lifting knee up smoothly
        (0.18, Vector((0.08, -0.34, 0.82))),   # Chamber apex: knee high, foot cocked at height!
        (0.24, Vector((0.05, -0.62, 1.12))),   # Driving forward & up into push
        (0.30, Vector((0.02, -0.81, 1.29))),   # Full horizontal push (chest height, anatomical hip angle <=125 deg!)
        (0.38, Vector((0.02, -0.81, 1.28))),   # Weighted hold mid (heavy impact delay)
        (0.45, Vector((0.02, -0.80, 1.27))),   # Weighted hold end
        (0.58, Vector((0.09, -0.36, 0.70))),   # Retracting back through chamber
        (0.68, Vector((0.14, -0.10, 0.22))),   # Lowering to floor
        (dur,  base["l_foot_w"]),
    ]

    # CRITICAL anti-spin invariant: l_knee_pole_w stays STRICTLY IN FRONT (-Y) and ABOVE (+Z)
    # the hip->foot chord on every frame so bend_dir never flips or crosses singularity!
    l_knee_keys = [
        (0.00, base["l_knee_pole_w"]),
        (0.10, Vector((0.10, -0.68, 1.15))),
        (0.18, Vector((0.09, -0.82, 1.52))),   # High knee chamber in front
        (0.30, Vector((0.05, -0.72, 1.85))),   # Strictly above & forward of extended leg!
        (0.45, Vector((0.05, -0.72, 1.83))),
        (0.58, Vector((0.10, -0.76, 1.36))),
        (0.68, Vector((0.14, -0.58, 0.78))),
        (dur,  base["l_knee_pole_w"]),
    ]

    # Negative X pitch pulls toes UP so the leather boot sole drives flat forward!
    l_foot_pitch_keys = [
        (0.00,  0.0),
        (0.10, -24.0),
        (0.18, -42.0),   # Toes cocked up in chamber
        (0.30, -64.0),   # Sole flat forward into chest!
        (0.45, -60.0),   # Held through impact delay
        (0.58, -28.0),
        (0.68, -6.0),
        (dur,   0.0),
    ]

    # Pelvis shifts slightly right (-X) over planted right foot, thrusts slightly forward (-Y) on push
    pelvis_keys = [
        (0.00, base["pelvis_offset_w"]),
        (0.18, Vector((-0.04,  0.02, -0.02))),
        (0.30, Vector((-0.05, -0.06, -0.01))),  # Hip thrust into teep!
        (0.45, Vector((-0.05, -0.05, -0.01))),  # Held with balance over right leg
        (0.62, Vector((-0.02,  0.00, -0.03))),
        (dur,  base["pelvis_offset_w"]),
    ]

    # Negative X pitch tilts pelvis & torso BACK away from -Y for real Muay Thai teep hip thrust!
    pelvis_pitch_keys = [(0.00, 0.0), (0.18, -10.0), (0.30, -14.0), (0.45, -13.0), (0.62, -4.0), (dur, 0.0)]
    spine_pitch_keys = [(0.00, -3.0), (0.18, -5.0), (0.30, -8.0), (0.45, -7.0), (0.62, -4.0), (dur, -3.0)]
    spine_yaw_keys = [(0.00, 3.0), (0.18, 6.0), (0.30, 11.0), (0.45, 10.0), (dur, 3.0)]
    spine_roll_keys = [(0.00, 0.0), (0.18, -3.0), (0.30, -6.0), (0.45, -5.0), (dur, 0.0)]

    # Arms flare slightly outward-down for balance, keeping center clear for the left boot!
    grip_keys = [
        (0.00, base["sword_grip_w"]),
        (0.18, A.cam_to_world(0.30, 0.30, -0.25)),
        (0.30, A.cam_to_world(0.33, 0.28, -0.27)),
        (0.45, A.cam_to_world(0.32, 0.29, -0.26)),
        (0.62, A.cam_to_world(0.27, 0.32, -0.23)),
        (dur,  base["sword_grip_w"]),
    ]
    l_hand_keys = [
        (0.00, base["l_hand_w"]),
        (0.18, A.cam_to_world(-0.34, 0.28, -0.26)),
        (0.30, A.cam_to_world(-0.38, 0.22, -0.32)),
        (0.45, A.cam_to_world(-0.36, 0.24, -0.30)),
        (0.62, A.cam_to_world(-0.29, 0.32, -0.22)),
        (dur,  base["l_hand_w"]),
    ]

    def params(t):
        p = dict(base)
        # Subtle mirrored mocap pelvis micro-bounce (never overrides our clean balance shift)
        d_hip = D["hips"](t)
        p["pelvis_offset_w"] = A.hermite_vec(pelvis_keys, t) + Vector((-d_hip.x * 0.15, d_hip.y * 0.15, d_hip.z * 0.20))
        p["pelvis_pitch_deg"] = A.hermite_scalar(pelvis_pitch_keys, t)
        p["spine_pitch_deg"] = A.hermite_scalar(spine_pitch_keys, t)
        p["spine_yaw_deg"] = A.hermite_scalar(spine_yaw_keys, t)
        p["spine_roll_deg"] = A.hermite_scalar(spine_roll_keys, t)
        p["l_foot_w"] = A.hermite_vec(l_foot_keys, t)
        p["l_knee_pole_w"] = A.hermite_vec(l_knee_keys, t)
        p["l_foot_pitch_deg"] = A.hermite_scalar(l_foot_pitch_keys, t)
        # Keep right foot solidly planted on ground!
        p["r_foot_w"] = base["r_foot_w"]
        p["r_knee_pole_w"] = Vector((-0.18, -0.48, 0.50))
        p["r_foot_pitch_deg"] = 0.0
        p["sword_grip_w"] = A.hermite_vec(grip_keys, t)
        p["l_hand_w"] = A.hermite_vec(l_hand_keys, t)
        return p

    rest_cache = ctx[0]
    leg_len = rest_cache["thigh_l"]["len"] + rest_cache["calf_l"]["len"]
    max_reach_ratio = 0.0
    max_thigh_from_rest_deg = 0.0
    max_thigh_step_deg = 0.0
    max_calf_step_deg = 0.0
    prev_thigh_q = None
    prev_calf_q = None
    q_thigh_0 = None
    hold_foot_positions: list[Vector] = []

    def hook(f, _t, p):
        nonlocal max_reach_ratio, max_thigh_from_rest_deg, max_thigh_step_deg, max_calf_step_deg
        nonlocal prev_thigh_q, prev_calf_q, q_thigh_0
        hip_w = arm.matrix_world @ arm.pose.bones["thigh_l"].head
        foot_w = arm.matrix_world @ arm.pose.bones["foot_l"].head
        max_reach_ratio = max(max_reach_ratio, (foot_w - hip_w).length / leg_len)

        qt = arm.pose.bones["thigh_l"].rotation_quaternion.normalized()
        qc = arm.pose.bones["calf_l"].rotation_quaternion.normalized()
        if q_thigh_0 is None:
            q_thigh_0 = qt.copy()
        else:
            dq0 = q_thigh_0.inverted() @ qt
            ang0 = math.degrees(2.0 * math.acos(min(1.0, abs(dq0.w))))
            max_thigh_from_rest_deg = max(max_thigh_from_rest_deg, ang0)
        if prev_thigh_q is not None:
            dqt = prev_thigh_q.inverted() @ qt
            dqc = prev_calf_q.inverted() @ qc
            max_thigh_step_deg = max(max_thigh_step_deg, math.degrees(2.0 * math.acos(min(1.0, abs(dqt.w)))))
            max_calf_step_deg = max(max_calf_step_deg, math.degrees(2.0 * math.acos(min(1.0, abs(dqc.w)))))
        prev_thigh_q = qt.copy()
        prev_calf_q = qc.copy()
        if 9 <= f <= 13:
            hold_foot_positions.append(foot_w.copy())

    out = bake_winner(arm, ctx, "A_John_1P_Kick", n, params, hook)

    # Fail-closed anti-knee-spin & anatomical hip gate!
    hold_drift_m = max((p - hold_foot_positions[0]).length for p in hold_foot_positions) if hold_foot_positions else 9.9
    errs = []
    if max_reach_ratio > 0.975:
        errs.append(f"left leg reach ratio {max_reach_ratio:.3f} > 0.975 (knee lock risk)")
    if max_thigh_step_deg > 40.0:
        errs.append(f"thigh_l frame step {max_thigh_step_deg:.1f} deg > 40 deg (knee spin!)")
    if max_calf_step_deg > 48.0:
        errs.append(f"calf_l frame step {max_calf_step_deg:.1f} deg > 48 deg (knee spin!)")
    if max_thigh_from_rest_deg > 125.0:
        errs.append(f"thigh_l max rotation {max_thigh_from_rest_deg:.1f} deg > 125 deg (hip over-rotation)")
    if hold_drift_m > 0.03:
        errs.append(f"hold drift {hold_drift_m:.3f} m > 0.03 m")
    if errs:
        raise RuntimeError(
            f"Kick gate FAILED: {errs} | reach={max_reach_ratio:.3f} "
            f"thigh_max={max_thigh_from_rest_deg:.1f} thigh_step={max_thigh_step_deg:.1f} "
            f"calf_step={max_calf_step_deg:.1f} hold_drift={hold_drift_m:.3f}"
        )

    return out, {
        "mocap_kick_events": {"a0": a0, "peak": pk, "a1": a1},
        "max_reach_ratio": round(max_reach_ratio, 3),
        "max_thigh_l_deg": round(max_thigh_from_rest_deg, 1),
        "max_thigh_l_step_deg": round(max_thigh_step_deg, 1),
        "max_calf_l_step_deg": round(max_calf_step_deg, 1),
        "hold_drift_m": round(hold_drift_m, 4),
    }


def main() -> int:
    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    arm = bpy.data.objects["John_Body_root"]
    A.reset_armature(arm)
    rest_cache = A.build_rest_cache(arm)
    r_quats, l_quats = A.load_finger_poses()
    poses = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
    wm = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    ctx = (rest_cache, wm.to_3x3().normalized().transposed(), wm.translation * 0.01, r_quats, l_quats)

    # Import real mocap references once, then immediately delete temp objects before baking
    idle_clip = B.import_mocap(B.IDLE_FBX, "ue4")
    slash_clip = B.import_mocap(B.SLASH_FBX, "mixamo")
    kick_clip = B.import_mocap(B.KICK_FBX, "mixamo")

    outs, meta = {}, {}
    outs["idle"], meta["idle"] = author_winner_idle(arm, ctx, idle_clip)
    outs["l1"], meta["l1"] = author_winner_l1(arm, ctx, slash_clip)
    outs["kick"], meta["kick"] = author_winner_kick(arm, ctx, kick_clip)

    print(json.dumps({
        "avenue": "Hybrid_Winner_v3",
        "outputs": {k: str(v) for k, v in outs.items()},
        "meta": meta,
    }, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
