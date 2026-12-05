"""
Ashen Spire — Stage 2 Pillar 2 First-Person "Life in the Hands" Animations (Pass 2 — Weighty & Anatomical)
==========================================================================================================
Authors 3 grounded, anatomically real 60 FPS animations on the exact canonical `SKM_FP_KnightArms` rig:
  1. A_FP_Knight_Inspect    (270 frames = 4.50s): Unhurried, weighty forged-steel Longsword inspection
     using natural forearm pronation/supination (flat-side gleam -> reverse bevel -> subtle balance heft
     -> grounded settle). ZERO impossible wrist-clipping palm spins!
  2. A_FP_Knight_IdleFidget (240 frames = 4.00s): Slow, heavy knight breathing, subtle Heater Shield
     weight-settle, and unhurried leather hilt re-grip.
  3. A_FP_Knight_ShieldBash ( 46 frames = 0.77s): Dedicated punchy Vermintide H1 Shield Bash / RMB+LMB Push.

Renders a real-time 60 FPS split-screen H.264 `.mp4` review reel (`ArtSource/QA/fp_pillar2_motion_reel.mp4`)
and exports 1:1 cm FBX (`ArtSource/Exports/SKM_FP_KnightArms_Pillar2Anims.fbx`).
"""

import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import ashen_normalize_qa as qa
import build_fp_knight_arms_anims as fp
import render_fp_motion_reel as reel


READY = {
    "hand_r":           Vector((0.30, 0.46, 0.21)),
    "blade_dir":        Vector((0.38, -0.16, 0.91)).normalized(),
    "blade_edge":       Vector((-0.24, 0.95, 0.20)).normalized(),
    "elbow_r_pole":     Vector((0.50, 0.14, 0.02)),
    "shoulder_r_shift": Vector((0.00, 0.06, -0.01)),
    "wrist_straight":   0.92,

    "hand_l":           Vector((-0.36, 0.44, 0.04)),
    "shield_up":        Vector((0.18, 0.10, 0.98)).normalized(),
    "shield_fwd":       Vector((-0.64, 0.76, 0.08)).normalized(),
    "elbow_l_pole":     Vector((-0.56, 0.14, -0.10)),
    "shoulder_l_shift": Vector((-0.01, 0.07, -0.02)),
}


def make_pose(**kw):
    p = {k: (v.copy() if hasattr(v, "copy") else v) for k, v in READY.items()}
    for k, v in kw.items():
        if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd"):
            p[k] = Vector(v).normalized()
        elif k == "wrist_straight":
            p[k] = float(v)
        else:
            p[k] = Vector(v)
    return p


def _apply_subtle_regrip(arm_obj, frame, finger_relax=0.0):
    """Subtle, anatomically honest finger relaxation & re-clench on leather hilt (never opens palm)."""
    if finger_relax < 1e-4:
        return
    pbs = arm_obj.pose.bones
    bpy.context.scene.frame_set(frame)
    bpy.context.view_layer.update()
    relax_q = Matrix.Rotation(math.radians(-10.0 * finger_relax), 3, Vector((0.0, 0.0, 1.0))).to_quaternion()
    for fname in ("index", "middle", "ring", "pinky"):
        for ph in ("01", "02"):
            bname = f"{fname}_{ph}_r"
            if bname in pbs:
                pb_f = pbs[bname]
                pb_f.rotation_quaternion = (pb_f.rotation_quaternion @ relax_q).normalized()
                pb_f.keyframe_insert(data_path="rotation_quaternion", frame=frame)


def build_pillar2_animations(arm_obj):
    created_actions = {}

    # ------------------------------------------------------------------
    # 1. A_FP_Knight_Inspect (270 frames = 4.50s: Weighty, Anatomical Blade Inspection)
    #    1-54   (0.90s): Unhurried lift into inspection frame
    #    55-116 (1.03s): Slow inward forearm roll inspecting flat & fuller
    #    117-184(1.12s): Deliberate outward forearm supination inspecting reverse bevel + subtle balance heft
    #    185-220(0.58s): Grounded poise beat
    #    221-270(0.83s): Heavy settle seamlessly back into READY
    # ------------------------------------------------------------------
    inspect_raise = make_pose(
        hand_r=(0.17, 0.50, 0.23),
        blade_dir=(-0.22, 0.14, 0.96),
        blade_edge=(-0.62, 0.76, -0.18),
        elbow_r_pole=(0.46, 0.20, -0.02),
        shoulder_r_shift=(-0.01, 0.08, 0.005),
        wrist_straight=0.88,

        hand_l=(-0.42, 0.41, -0.02),
        shield_up=(0.22, 0.12, 0.97),
        shield_fwd=(-0.70, 0.70, 0.10),
        elbow_l_pole=(-0.58, 0.11, -0.14),
        shoulder_l_shift=(-0.02, 0.04, -0.025),
    )

    inspect_flat_in = make_pose(
        hand_r=(0.14, 0.51, 0.245),
        blade_dir=(-0.30, 0.18, 0.94),
        blade_edge=(-0.22, 0.95, -0.22),    # Natural ~45 deg pronation catching torchlight on blade flat
        elbow_r_pole=(0.44, 0.22, -0.01),
        shoulder_r_shift=(-0.02, 0.09, 0.01),
        wrist_straight=0.86,

        hand_l=(-0.43, 0.40, -0.03),
        shield_up=(0.22, 0.12, 0.97),
        shield_fwd=(-0.72, 0.68, 0.10),
        elbow_l_pole=(-0.59, 0.10, -0.15),
        shoulder_l_shift=(-0.02, 0.03, -0.028),
    )

    inspect_flat_out = make_pose(
        hand_r=(0.21, 0.50, 0.235),
        blade_dir=(-0.08, 0.14, 0.985),
        blade_edge=(-0.95, 0.26, -0.14),    # Natural ~85 deg outward supination inspecting opposite bevel
        elbow_r_pole=(0.49, 0.19, 0.00),
        shoulder_r_shift=(0.00, 0.085, 0.005),
        wrist_straight=0.88,

        hand_l=(-0.42, 0.41, -0.02),
        shield_up=(0.22, 0.12, 0.97),
        shield_fwd=(-0.70, 0.70, 0.10),
        elbow_l_pole=(-0.58, 0.11, -0.14),
        shoulder_l_shift=(-0.02, 0.04, -0.025),
    )

    inspect_heft_up = make_pose(
        hand_r=(0.23, 0.51, 0.268),         # Subtle 3.3 cm balance-check heft
        blade_dir=(0.06, 0.06, 0.996),
        blade_edge=(-0.74, 0.67, -0.04),
        elbow_r_pole=(0.50, 0.18, 0.02),
        shoulder_r_shift=(0.005, 0.09, 0.015),
        wrist_straight=0.90,

        hand_l=(-0.40, 0.42, 0.00),
        shield_up=(0.20, 0.11, 0.97),
        shield_fwd=(-0.68, 0.72, 0.09),
        elbow_l_pole=(-0.57, 0.12, -0.12),
        shoulder_l_shift=(-0.015, 0.05, -0.02),
    )

    inspect_heft_catch = make_pose(
        hand_r=(0.24, 0.49, 0.225),         # Authoritative heavy steel catch settle
        blade_dir=(0.18, -0.04, 0.98),
        blade_edge=(-0.44, 0.89, 0.10),
        elbow_r_pole=(0.50, 0.16, 0.00),
        shoulder_r_shift=(0.005, 0.075, -0.008),
        wrist_straight=0.92,

        hand_l=(-0.38, 0.43, 0.02),
        shield_up=(0.19, 0.10, 0.98),
        shield_fwd=(-0.66, 0.74, 0.08),
        elbow_l_pole=(-0.56, 0.13, -0.11),
        shoulder_l_shift=(-0.01, 0.06, -0.02),
    )

    inspect_kf = [
        (1,   READY, None),
        (54,  inspect_raise, fp.ease_inout_cubic),
        (92,  inspect_flat_in, fp.ease_inout_cubic),
        (114, inspect_flat_in, fp.ease_smooth),      # Calm hold to read the fuller
        (164, inspect_flat_out, fp.ease_inout_cubic),
        (182, inspect_flat_out, fp.ease_smooth),     # Calm hold on opposite bevel
        (202, inspect_heft_up, fp.ease_inout_cubic),
        (218, inspect_heft_catch, fp.ease_out_cubic),
        (232, inspect_heft_catch, fp.ease_smooth),
        (270, READY, fp.ease_inout_cubic),
    ]

    act_inspect = bpy.data.actions.new(name="A_FP_Knight_Inspect")
    if not arm_obj.animation_data:
        arm_obj.animation_data_create()
    arm_obj.animation_data.action = act_inspect
    bpy.context.scene.frame_start = 1
    bpy.context.scene.frame_end = 270
    for f in range(1, 271):
        st = fp.eval_track(f, inspect_kf)
        fp.apply_ik_pose_frame(arm_obj, f, st)
        if 194 <= f <= 216:
            u = float(f - 194) / 22.0
            _apply_subtle_regrip(arm_obj, f, 0.65 * math.sin(math.pi * u))
    created_actions["A_FP_Knight_Inspect"] = (act_inspect, 1, 270)
    print("[AshenFP2] Authored A_FP_Knight_Inspect: 270 frames (4.50s @ 60fps)")

    # ------------------------------------------------------------------
    # 2. A_FP_Knight_IdleFidget (240 frames = 4.00s: Slow, Heavy Knight Breathing & Weight Shift)
    #    1-70   (1.17s): Slow inhale + gentle 2.2 cm shield weight-settle
    #    71-116 (0.75s): Gradual exhale back to neutral
    #    117-182(1.08s): Unhurried sword balance shift & subtle grip re-seat
    #    183-240(0.97s): Imperceptible return to READY
    # ------------------------------------------------------------------
    fidget_shield_heft = make_pose(
        hand_r=(0.303, 0.458, 0.207),
        blade_dir=(0.39, -0.165, 0.905),
        blade_edge=(-0.23, 0.955, 0.195),
        elbow_r_pole=(0.50, 0.14, 0.015),
        shoulder_r_shift=(0.00, 0.058, -0.011),
        wrist_straight=0.92,

        hand_l=(-0.342, 0.452, 0.064),      # Subtle, heavy 2.2 cm shield comfort heft
        shield_up=(0.215, 0.075, 0.974),
        shield_fwd=(-0.60, 0.79, 0.10),
        elbow_l_pole=(-0.55, 0.16, -0.08),
        shoulder_l_shift=(0.002, 0.08, -0.008),
    )

    fidget_sword_regrip = make_pose(
        hand_r=(0.288, 0.472, 0.224),       # Slow subtle blade balance shift (~5 deg cant)
        blade_dir=(0.32, -0.10, 0.942),
        blade_edge=(-0.32, 0.93, 0.18),
        elbow_r_pole=(0.49, 0.16, 0.025),
        shoulder_r_shift=(-0.006, 0.07, -0.002),
        wrist_straight=0.90,

        hand_l=(-0.362, 0.439, 0.037),
        shield_up=(0.175, 0.105, 0.979),
        shield_fwd=(-0.645, 0.755, 0.075),
        elbow_l_pole=(-0.56, 0.135, -0.105),
        shoulder_l_shift=(-0.01, 0.068, -0.021),
    )

    fidget_kf = [
        (1,   READY, None),
        (56,  fidget_shield_heft, fp.ease_inout_cubic),
        (72,  fidget_shield_heft, fp.ease_smooth),
        (114, READY, fp.ease_inout_cubic),
        (164, fidget_sword_regrip, fp.ease_inout_cubic),
        (184, fidget_sword_regrip, fp.ease_smooth),
        (240, READY, fp.ease_inout_cubic),
    ]

    act_fidget = bpy.data.actions.new(name="A_FP_Knight_IdleFidget")
    arm_obj.animation_data.action = act_fidget
    bpy.context.scene.frame_start = 1
    bpy.context.scene.frame_end = 240
    for f in range(1, 241):
        st = fp.eval_track(f, fidget_kf)
        fp.apply_ik_pose_frame(arm_obj, f, st)
        if 148 <= f <= 192:
            u = float(f - 148) / 44.0
            _apply_subtle_regrip(arm_obj, f, 0.45 * math.sin(math.pi * u))
    created_actions["A_FP_Knight_IdleFidget"] = (act_fidget, 1, 240)
    print("[AshenFP2] Authored A_FP_Knight_IdleFidget: 240 frames (4.00s @ 60fps)")

    # ------------------------------------------------------------------
    # 3. A_FP_Knight_ShieldBash (46 frames = 0.77s: Dedicated H1 Shield Bash & Push)
    # ------------------------------------------------------------------
    bash_windup = make_pose(
        hand_r=(0.38, 0.39, 0.21),
        blade_dir=(0.52, -0.22, 0.82),
        blade_edge=(-0.28, 0.94, 0.20),
        elbow_r_pole=(0.58, 0.06, 0.00),
        shoulder_r_shift=(0.04, -0.02, -0.02),
        wrist_straight=0.90,

        hand_l=(-0.40, 0.35, 0.08),
        shield_up=(0.14, 0.06, 0.99),
        shield_fwd=(-0.54, 0.84, 0.06),
        elbow_l_pole=(-0.60, 0.06, -0.06),
        shoulder_l_shift=(-0.04, 0.00, -0.01),
    )

    bash_slam = make_pose(
        hand_r=(0.40, 0.38, 0.19),
        blade_dir=(0.55, -0.24, 0.80),
        blade_edge=(-0.30, 0.93, 0.22),
        elbow_r_pole=(0.60, 0.04, -0.02),
        shoulder_r_shift=(0.06, -0.04, -0.02),
        wrist_straight=0.90,

        hand_l=(-0.13, 0.67, 0.13),
        shield_up=(0.24, -0.20, 0.95),
        shield_fwd=(0.08, 0.98, 0.18),
        elbow_l_pole=(-0.46, 0.36, -0.02),
        shoulder_l_shift=(0.08, 0.22, 0.01),
    )

    bash_hold = make_pose(
        hand_r=(0.37, 0.40, 0.20),
        blade_dir=(0.48, -0.20, 0.85),
        blade_edge=(-0.27, 0.95, 0.19),
        elbow_r_pole=(0.56, 0.08, 0.00),
        shoulder_r_shift=(0.04, -0.01, -0.01),
        wrist_straight=0.90,

        hand_l=(-0.16, 0.63, 0.12),
        shield_up=(0.22, -0.16, 0.96),
        shield_fwd=(0.02, 0.99, 0.16),
        elbow_l_pole=(-0.48, 0.32, -0.03),
        shoulder_l_shift=(0.06, 0.18, 0.00),
    )

    bash_kf = [
        (1,  READY, None),
        (12, bash_windup, fp.ease_in_quad),
        (21, bash_slam, fp.ease_whip),
        (28, bash_hold, fp.ease_smooth),
        (46, READY, fp.ease_inout_cubic),
    ]

    act_bash = bpy.data.actions.new(name="A_FP_Knight_ShieldBash")
    arm_obj.animation_data.action = act_bash
    bpy.context.scene.frame_start = 1
    bpy.context.scene.frame_end = 46
    for f in range(1, 47):
        st = fp.eval_track(f, bash_kf)
        fp.apply_ik_pose_frame(arm_obj, f, st)
    created_actions["A_FP_Knight_ShieldBash"] = (act_bash, 1, 46)
    print("[AshenFP2] Authored A_FP_Knight_ShieldBash: 46 frames (0.77s @ 60fps)")

    return created_actions


def main():
    fp.clear_scene()
    arm_obj, mesh_obj = fp.build_armature_and_mesh()
    created_actions = build_pillar2_animations(arm_obj)

    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    export_root = os.path.join(REPO_ROOT, "ArtSource", "Exports")
    os.makedirs(qa_dir, exist_ok=True)
    os.makedirs(export_root, exist_ok=True)

    pillar2_seq = [
        ("A_FP_Knight_Inspect",    "WEAPON INSPECT [H] (4.5s)", 270, [
            (1,   54,  "RAISE",    "0xE8B84B"),
            (55,  116, "FLAT-IN",  "0x60A8F0"),
            (117, 184, "FLAT-OUT", "0x72C4E8"),
            (185, 220, "HEFT",     "0xFFD452"),
            (221, 270, "SETTLE",   "0x6BBF7A"),
        ]),
        ("A_FP_Knight_IdleFidget", "IDLE FIDGET (4.0s)",        240, [
            (1,   114, "SHIELD",   "0x90B8D8"),
            (115, 240, "RE-GRIP",  "0x6BBF7A"),
        ]),
        ("A_FP_Knight_ShieldBash", "SHIELD BASH / PUSH",         46, [
            (1,   12,  "WINDUP",   "0xE8B84B"),
            (13,  22,  "SLAM",     "0xF05248"),
            (23,  46,  "RECOVER",  "0x6BBF7A"),
        ]),
    ]
    reel_mp4 = os.path.join(qa_dir, "fp_pillar2_motion_reel_v2.mp4")
    reel.render_split_screen_motion_reel(
        arm_obj, created_actions, REPO_ROOT, reel_mp4,
        pass_label="PILLAR 2 PASS 2", reel_seq=pillar2_seq,
    )

    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0

    req_bones = [
        "root", "spine_fp",
        "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "weapon_r",
        "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "shield_l",
    ] + [f"{s}_r" for s in fp.FINGER_BONE_SUFFIXES] + [f"{s}_l" for s in fp.FINGER_BONE_SUFFIXES]

    actions_list = [act for act, _, _ in created_actions.values()]
    report = qa.run_skeletal_qa_gate(
        asset_name="SKM_FP_KnightArms_Pillar2Anims",
        arm_obj=arm_obj,
        mesh_objs=[mesh_obj],
        required_bones=req_bones,
        expected_height_cm=None,
        expected_z_min_cm=None,
        export_dir=export_root,
        qa_dir=qa_dir,
        render_qa_sheet=False,
        do_export=True,
        scale_to_cm=True,
        actions=actions_list,
        frame_end=270,
        pose_action=created_actions["A_FP_Knight_Inspect"][0],
    )
    print(f"[AshenFP2] Exported 3 Pillar 2 Pass 2 Actions -> {report['fbx_path']} ({report['status']})")
    print("PILLAR2_FP_ANIMS_DONE")


if __name__ == "__main__":
    main()
