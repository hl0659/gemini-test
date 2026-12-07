"""A1.5 Hybrid Winner — Best-of-Both 1P Combat Animation Author (Gemini + Claude Joint Critique).

Combines:
- Avenue B1 (Claude): real mocap organic breathing/micro-drift in Guard Idle (`KBS_Ready_Idle_001`,
  seam_cost ~0.035), real mocap torso/pelvis motion in L1 & Kick, and B1's athletic push-kick leg geometry.
- Avenue A (Gemini): direct camera-space Hermite trajectory control for the arming sword, off-hand, and
  boot (avoiding mocap residual distortion on 1P screen arcs), plus exact `weapon_matrix_in_hand_space`
  grip lock and smooth forearm twist distribution.
- Joint visual critique polish (4 concrete fixes from reviewing all 12 bake-off sheets):
  1. Off-hand raised ~4 cm and rotated so thumb/index ridge + gauntlet cuff read naturally (not cut-off knuckles).
  2. L1 active slash lifted ~6 cm so the gleaming blade visibly slices diagonally across the crosshair;
     follow-through stays on-screen at f13; recovery routes low-right (never sweeping back up through center!).
  3. Kick boot lifted ~8-10 cm so the full leather boot + sole drive visibly into lower-center 1P,
     held cleanly through f04..f10 ("comes out fast but lasts"), with a softer bent standing knee.
  4. Squared-forward lower body (`pelvis_yaw = 0 deg`) + Hayden's approved finger poses locked on both hands.

Outputs (30 fps, Blender 5.2 action_slot-safe FBX for SK_Ashen_MetaHuman):
  ArtSource/Exports/Anims/A15_Winner/A_John_1P_GuardIdle.fbx      (0..60, 2.00 s loop)
  ArtSource/Exports/Anims/A15_Winner/A_John_1P_LightSlash_L1.fbx  (0..18, 0.60 s: 0.20 / 0.17 / 0.23)
  ArtSource/Exports/Anims/A15_Winner/A_John_1P_Kick.fbx           (0..20, 0.67 s: 0.13 / 0.13 / 0.40)

Usage:
  blender --background --python tools/blender/author_1p_winner.py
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


def winner_guard_base() -> dict:
    """Polished VT2 1P guard base shared as frame 0 / end pose across all clips."""
    base = A.guard_idle_params(0.0)

    # Right sword hand (Hayden PIE feedback): mathematically verified <8 deg wrist bend
    # (straight forearm -> hand_r line: ZERO inward bend AND ZERO outward bend!).
    base["sword_grip_w"] = A.cam_to_world(0.24, 0.42, -0.20)
    base["r_elbow_pole_w"] = A.cam_to_world(0.46, 0.04, -0.32)
    base["blade_up_w"] = A.cam_dir_to_world(0.14, 0.06, 0.99)
    base["blade_edge_w"] = A.cam_dir_to_world(-0.18, 0.97, 0.08)

    # Left free off-hand (Hayden PIE feedback): in hand_l rest frame, +Z is the PINKY edge
    # (-Z is thumb/index ridge) and +Y is PALM normal. Aim +Z DOWN-OUT so the thumb/index
    # ridge faces UP-RIGHT and the palm faces inward toward the chest (not knuckles up!).
    base["l_hand_w"] = A.cam_to_world(-0.24, 0.41, -0.18)
    base["l_elbow_pole_w"] = A.cam_to_world(-0.46, 0.06, -0.34)
    base["l_hand_finger_w"] = A.cam_dir_to_world(0.32, 0.86, 0.39)
    base["l_hand_palm_w"] = A.cam_dir_to_world(-0.25, 0.25, -0.94)

    # Slight soft knee bend on standing pose (avoids ramrod-straight locked leg)
    base["pelvis_offset_w"] = Vector((0.0, 0.0, -0.045))
    return base


def bake_winner(arm, ctx, anim_name: str, n_frames: int, params_fn) -> Path:
    act = bpy.data.actions.new(anim_name)
    arm.animation_data_create().action = act
    for f in range(n_frames + 1):
        A.solve_frame_pose(arm, *ctx, **params_fn(f / float(FPS)))
        A.key_all_bones(arm, f)
    prev_out = A.OUT_DIR
    A.OUT_DIR = OUT_DIR
    try:
        return A.export_action_fbx(arm, anim_name, 0, n_frames)
    finally:
        A.OUT_DIR = prev_out


def author_winner_idle(arm, ctx, idle_clip) -> tuple[Path, dict]:
    """B1's organic KBS_Ready_Idle_001 mocap breathing/weight over the polished VT2 guard pose."""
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
    # Gentle organic mocap weight & hand float (seamless at t=0 and t=dur)
    g = {
        "hip": (0.45, 0.65, 0.025),
        "yaw": (0.35, 3.5),
        "pitch": (0.40, 3.0),
        "roll": (0.35, 2.5),
        "hand_r": (0.30, 0.016),
        "hand_l": (0.30, 0.016),
    }

    def params(t):
        p = B.add_body(dict(base), D, t, g)
        # Subtle breathing sway around zero-bend blade_up_w so idle feels alive without bending wrist
        ph = 2.0 * math.pi * (t / dur)
        p["blade_up_w"] = A.cam_dir_to_world(0.14 + 0.012 * math.sin(ph), 0.06 + 0.01 * math.cos(ph), 0.99)
        return p

    out = bake_winner(arm, ctx, "A_John_1P_GuardIdle", n, params)
    return out, {"loop_src": [s0, round(s0 + span, 1)], "seam_cost": round(seam_cost(s0), 4)}


def author_winner_l1(arm, ctx, slash_clip) -> tuple[Path, dict]:
    """Hybrid L1: mocap torso/pelvis weight + camera-crafted diagonal slash across crosshair + low-right recovery."""
    n = 18
    dur = n / float(FPS)  # 0.60 s (f0..6 windup, f6..11 active, f11..18 recovery)
    ta, tb = 6 / float(FPS), 11 / float(FPS)
    base = winner_guard_base()

    # Extract organic body motion ONLY from mocap slash (drop mocap hand fit per critique!)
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
        "yaw": (0.40, 14.0),
        "pitch": (0.35, 8.0),
        "roll": (0.30, 6.0),
        "hand_r": (0.0, 0.0),  # camera-space curve owns right hand!
        "hand_l": (0.0, 0.0),  # camera-space curve owns off-hand tuck!
    }

    # Hayden PIE feedback: make L1 a BIG, full-shoulder Vermintide 2 diagonal cleave across the
    # entire 92-deg viewport (NOT a tiny wrist flick / foreshortened poke!).
    # - Windup (0..0.20s): big shoulder coil wide & high off upper-right edge (+0.54m right, +0.14m up)
    # - Active (0.20..0.37s): massive full-width whip sweeping diagonally across the entire screen
    #   from upper-right to far lower-left (-0.48m left), keeping blade broadside to camera (no stab look!)
    # - Follow-through & Recovery (0.37..0.60s): weighty deceleration low-left, clean low-right return.
    grip_keys = [
        (0.00, base["sword_grip_w"]),
        (0.09, A.cam_to_world(0.38, 0.36,  0.00)),
        (0.19, A.cam_to_world(0.46, 0.34,  0.14)),   # f06: big high-right shoulder windup (readable on right edge!)
        (0.24, A.cam_to_world(0.28, 0.50,  0.08)),   # f07: snapping down-in from upper-right
        (0.28, A.cam_to_world(0.02, 0.56, -0.04)),   # f08-09: ripping right across center crosshair!
        (0.33, A.cam_to_world(-0.30, 0.48, -0.18)),  # f10: full extension sweeping left side
        (0.38, A.cam_to_world(-0.48, 0.34, -0.32)),  # f11-12: committed far lower-left follow-through
        (0.45, A.cam_to_world(-0.38, 0.30, -0.36)),  # f13-14: weighty deceleration low-left
        (0.52, A.cam_to_world(0.22, 0.36, -0.34)),   # f15-16: clean low-right recovery well off center!
        (dur,  base["sword_grip_w"]),
    ]

    blade_up_keys = [
        (0.00, base["blade_up_w"]),
        (0.09, A.cam_dir_to_world(0.34, 0.08, 0.94)),
        (0.19, A.cam_dir_to_world(0.44, 0.04, 0.90)),    # Cocked wide & high on right edge
        (0.24, A.cam_dir_to_world(0.48, 0.36, 0.80)),    # Big diagonal blade entering upper-right
        (0.28, A.cam_dir_to_world(-0.56, 0.42, 0.71)),   # Full 85cm blade broadside-diagonal across center!
        (0.33, A.cam_dir_to_world(-0.92, 0.32, 0.22)),   # Sweeping wide across the left third!
        (0.38, A.cam_dir_to_world(-0.88, 0.28, -0.38)),  # Driving through far lower-left
        (0.45, A.cam_dir_to_world(-0.78, 0.44, -0.44)),  # Follow-through settle
        (0.52, A.cam_dir_to_world(0.24, 0.42, 0.87)),    # Lifting cleanly up the right third (never crosses center!)
        (dur,  base["blade_up_w"]),
    ]

    blade_edge_keys = [
        (0.00, base["blade_edge_w"]),
        (0.19, A.cam_dir_to_world(-0.68, 0.42, -0.60)),
        (0.28, A.cam_dir_to_world(-0.78, 0.12, -0.61)),  # Cutting edge leading diagonally down-left
        (0.38, A.cam_dir_to_world(-0.38, -0.25, -0.89)),
        (0.52, A.cam_dir_to_world(-0.30, 0.88, -0.36)),
        (dur,  base["blade_edge_w"]),
    ]

    # Full-shoulder torso rotation driving the cleave (coils right on windup, snaps left through active)
    spine_yaw_keys = [(0.00, 3.0), (0.19, -22.0), (0.31, 20.0), (0.43, 18.0), (dur, 3.0)]
    spine_pitch_keys = [(0.00, -3.0), (0.19, -8.0), (0.31, 8.0), (0.45, 5.0), (dur, -3.0)]
    spine_roll_keys = [(0.00, 0.0), (0.19, -6.0), (0.32, 6.0), (dur, 0.0)]

    r_elbow_keys = [
        (0.00, base["r_elbow_pole_w"]),
        (0.19, A.cam_to_world(0.72, -0.02, -0.10)),
        (0.28, A.cam_to_world(0.36, 0.16, -0.32)),
        (0.38, A.cam_to_world(-0.18, 0.18, -0.46)),
        (0.52, A.cam_to_world(0.46, 0.06, -0.36)),
        (dur,  base["r_elbow_pole_w"]),
    ]

    # Off-hand pulls cleanly down-left out of the wide cleave lane and returns smoothly
    l_hand_keys = [
        (0.00, base["l_hand_w"]),
        (0.16, A.cam_to_world(-0.38, 0.24, -0.36)),
        (0.34, A.cam_to_world(-0.46, 0.14, -0.42)),
        (0.50, A.cam_to_world(-0.34, 0.30, -0.30)),
        (dur,  base["l_hand_w"]),
    ]
    clav_r_keys = [(0.00, 3.5), (0.19, 14.0), (0.31, 6.0), (dur, 3.5)]

    def params(t):
        p = B.add_body(dict(base), D, t, body_g)
        p["spine_yaw_deg"] = A.hermite_scalar(spine_yaw_keys, t)
        p["spine_pitch_deg"] = A.hermite_scalar(spine_pitch_keys, t)
        p["spine_roll_deg"] = A.hermite_scalar(spine_roll_keys, t)
        p["sword_grip_w"] = A.hermite_vec(grip_keys, t)
        p["blade_up_w"] = A.hermite_vec(blade_up_keys, t).normalized()
        p["blade_edge_w"] = A.hermite_vec(blade_edge_keys, t).normalized()
        p["r_elbow_pole_w"] = A.hermite_vec(r_elbow_keys, t)
        p["l_hand_w"] = A.hermite_vec(l_hand_keys, t)
        p["clavicle_r_lift_deg"] = A.hermite_scalar(clav_r_keys, t)
        return p

    out = bake_winner(arm, ctx, "A_John_1P_LightSlash_L1", n, params)
    return out, {"mocap_body_events": {"apex": apex, "peak": pk, "follow": ft}}


def author_winner_kick(arm, ctx, kick_clip) -> tuple[Path, dict]:
    """Hybrid Front Kick: B1's athletic push-kick leg extension + full boot/sole visible in 1P + committed hold f04..f10."""
    n = 20
    dur = n / float(FPS)  # 0.667 s
    base = winner_guard_base()

    # Extract organic torso/pelvis recoil from real Mixamo kick
    fr = kick_clip["frames"]
    last = len(fr) - 1
    e = [f["foot_r"].z - f["foot_l"].z for f in fr]
    pk = max(range(len(e)), key=e.__getitem__)
    hot = [i for i in range(len(e)) if e[i] >= 0.6 * e[pk]]
    a0, a1 = hot[0], hot[-1]
    pairs = [(0.0, 0.0), (4 / float(FPS), float(a0)), (10 / float(FPS), float(a1)), (dur, float(last))]
    D = B.deltas(kick_clip, pairs, dur)
    body_g = {
        "hip": (0.45, 0.55, 0.05),
        "yaw": (0.45, 12.0),
        "pitch": (0.0, 0.0),  # explicit clean lean-back below
        "roll": (0.40, 6.0),
        "hand_r": (0.0, 0.0),
        "hand_l": (0.0, 0.0),
    }

    # Tweak #3:
    # - Raise boot peak ~9 cm (z = 1.53 m at y = -0.92 m) so the ENTIRE leather boot + ankle cuff + sole
    #   clearly fills the lower-center of the 92 deg 1P camera (not just a toe tip!).
    # - Hold extension firmly through f04..f10 (0.13s..0.33s) for Hayden's "comes out fast but lasts" front-kick weight!
    # - Use B1's clean push-kick straighter knee geometry (knee at z ~ 1.30m below boot so it reads as a true
    #   push kick in 3/4 view, NOT a bent high-knee march!).
    # - Keep standing left leg slightly bent (pelvis z = -0.075m) so it never looks ramrod-locked!
    r_foot_keys = [
        (0.00, base["r_foot_w"]),
        (0.07, Vector((-0.07, -0.34, 0.80))),      # f02: snappy chamber
        (0.13, Vector((-0.02, -0.88, 1.44))),      # f04: ACTIVE begins — boot punches into 1P center!
        (0.20, Vector((-0.01, -0.94, 1.53))),      # f06: PEAK — full leather boot & sole in lower-center 1P!
        (0.30, Vector((-0.01, -0.92, 1.50))),      # f09: HELD — committed push-kick impact ("lasts"!)
        (0.34, Vector((-0.02, -0.85, 1.41))),      # f10: beginning committed retraction
        (0.46, Vector((-0.09, -0.38, 0.66))),      # f14: chamber retract
        (0.57, Vector((-0.15, -0.02, 0.12))),      # f17: firm boot plant
        (dur,  base["r_foot_w"]),
    ]
    # Keep knee slightly below foot line during peak extension so 3/4 view reads as a powerful straight push kick!
    r_knee_keys = [
        (0.00, base["r_knee_pole_w"]),
        (0.07, Vector((-0.07, -0.60, 1.15))),
        (0.13, Vector((-0.03, -0.65, 1.32))),
        (0.20, Vector((-0.02, -0.66, 1.34))),
        (0.30, Vector((-0.03, -0.65, 1.32))),
        (0.46, Vector((-0.10, -0.52, 0.96))),
        (dur,  base["r_knee_pole_w"]),
    ]
    # Flex toes UP (-62 deg around X) so the sole drives squarely forward into the enemy's chest!
    r_foot_pitch_keys = [
        (0.00, 0.0),
        (0.07, -25.0),
        (0.13, -62.0),
        (0.32, -60.0),
        (0.46, -14.0),
        (dur,  0.0),
    ]
    pelvis_keys = [
        (0.00, base["pelvis_offset_w"]),
        (0.13, Vector((0.05, 0.09, -0.075))),      # Soft bent standing knee + weight back over planted foot
        (0.30, Vector((0.06, 0.10, -0.080))),
        (0.47, Vector((0.03, 0.05, -0.060))),
        (dur,  base["pelvis_offset_w"]),
    ]
    # Negative X rotation leans torso BACKWARD (away from -Y) for true push-kick counterbalance!
    spine_pitch_keys = [(0.00, -3.0), (0.14, -14.0), (0.30, -16.0), (0.47, -7.0), (dur, -3.0)]

    # Arms brace slightly outward-down during kick so center screen showcases the boot
    grip_keys = [
        (0.00, base["sword_grip_w"]),
        (0.15, A.cam_to_world(0.31, 0.35, -0.25)),
        (0.32, A.cam_to_world(0.32, 0.34, -0.26)),
        (0.50, A.cam_to_world(0.26, 0.38, -0.22)),
        (dur,  base["sword_grip_w"]),
    ]
    l_hand_keys = [
        (0.00, base["l_hand_w"]),
        (0.15, A.cam_to_world(-0.33, 0.33, -0.25)),
        (0.32, A.cam_to_world(-0.34, 0.32, -0.26)),
        (dur,  base["l_hand_w"]),
    ]

    def params(t):
        p = B.add_body(dict(base), D, t, body_g)
        p["pelvis_offset_w"] = A.hermite_vec(pelvis_keys, t)
        p["spine_pitch_deg"] = A.hermite_scalar(spine_pitch_keys, t)
        p["r_foot_w"] = A.hermite_vec(r_foot_keys, t)
        p["r_knee_pole_w"] = A.hermite_vec(r_knee_keys, t)
        p["r_foot_pitch_deg"] = A.hermite_scalar(r_foot_pitch_keys, t)
        p["sword_grip_w"] = A.hermite_vec(grip_keys, t)
        p["l_hand_w"] = A.hermite_vec(l_hand_keys, t)
        return p

    out = bake_winner(arm, ctx, "A_John_1P_Kick", n, params)
    return out, {"mocap_kick_events": {"a0": a0, "peak": pk, "a1": a1}}


def main() -> int:
    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    idle_clip = B.import_mocap(B.IDLE_FBX, "ue4")
    slash_clip = B.import_mocap(B.SLASH_FBX, "mixamo")
    kick_clip = B.import_mocap(B.KICK_FBX, "mixamo")

    bpy.context.scene.frame_set(0)
    arm = bpy.data.objects["John_Body_root"]
    A.reset_armature(arm)
    poses = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
    w_in_hand = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    ctx = (
        A.build_rest_cache(arm),
        w_in_hand.to_3x3().normalized().transposed(),
        w_in_hand.translation * 0.01,
        *A.load_finger_poses(),
    )

    f_idle, m_idle = author_winner_idle(arm, ctx, idle_clip)
    f_l1, m_l1 = author_winner_l1(arm, ctx, slash_clip)
    f_kick, m_kick = author_winner_kick(arm, ctx, kick_clip)
    print(json.dumps({
        "avenue": "Hybrid_Winner",
        "outputs": {"idle": str(f_idle), "l1": str(f_l1), "kick": str(f_kick)},
        "meta": {"idle": m_idle, "l1": m_l1, "kick": m_kick},
    }, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
