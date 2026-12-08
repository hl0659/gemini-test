"""Author A16 1P Arms1P clips on John_Preview.blend (Split-Rig camera offset (-9, 0, -163) cm):
  1. A_John_1P_Exouch_Push.fbx          — Sasuke-style open-left-palm flat on the horizontal blade shoving forward
                                          (starts & ends on exact BlockLoop pose with left hand tucked out of frame).
  2. A_John_1P_Kruber_L3_Overhead.fbx   — VT2 Kruber L3 single-target vertical overhead armor-piercing chop
                                          (starts & ends on exact GuardIdle pose, zero shoulder-cut exposure).

Usage:
  blender --background --python-exit-code 1 --python tools/blender/author_1p_kruber_and_push.py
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

OUT_DIR = A.REPO_ROOT / "ArtSource" / "Exports" / "Anims" / "Fab1P"
REPORT_JSON = A.REPO_ROOT / "Saved" / "QA" / "Exouch1P" / "kruber_push_author_report.json"

# Exact Split-Rig camera origin in Blender world meters matching FirstPersonArmsBaseOffsetCm = (-9, 0, -163) cm.
# (UE cam +X fwd -> Blender -Y; UE cam +Y right -> Blender -X; UE cam +Z up -> Blender +Z)
SPLIT_CAM_POS = Vector((0.0, -0.09, 1.63))


def ue_cam_pt(fwd_cm: float, right_cm: float, up_cm: float) -> Vector:
    return SPLIT_CAM_POS + Vector((-right_cm * 0.01, -fwd_cm * 0.01, up_cm * 0.01))


def ue_cam_dir(fwd: float, right: float, up: float) -> Vector:
    v = Vector((-right, -fwd, up))
    return v.normalized() if v.length > 1e-6 else Vector((0.0, -1.0, 0.0))


def load_weapon_in_hand() -> tuple[Matrix, Vector]:
    poses = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
    # Read calibrated weapon_r_socket transform from grip_reference_poses.json (same contract as author_1p_avenue_a.py)
    w_mat = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    w_rot = w_mat.to_3x3().normalized()
    w_pos_m = w_mat.translation * 0.01
    return w_rot.transposed(), w_pos_m


def make_open_palm_left_quats(l_relaxed: dict[str, Quaternion]) -> dict[str, Quaternion]:
    """Straight, flat, closed-together open-palm left hand pose (fingers straight up, thumb parallel along edge)."""
    open_q = {}
    for bname, q in l_relaxed.items():
        if "thumb" in bname:
            # Slightly straighten thumb along palm edge
            open_q[bname] = Quaternion((1.0, 0.0, 0.0, 0.0)).slerp(q, 0.25).normalized()
        else:
            # Completely straight flat fingers for open-palm blade shove!
            open_q[bname] = Quaternion((1.0, 0.0, 0.0, 0.0))
    return open_q


def blend_finger_dicts(a: dict[str, Quaternion], b: dict[str, Quaternion], t: float) -> dict[str, Quaternion]:
    t = max(0.0, min(1.0, t))
    out = {}
    for k, qa in a.items():
        qb = b.get(k, qa)
        if qa.dot(qb) < 0.0:
            qb = -qb
        out[k] = qa.slerp(qb, t).normalized()
    return out


def orient_left_open_palm(arm: bpy.types.Object, rest_cache: dict, finger_up_w: Vector, palm_face_w: Vector) -> float:
    """Orient hand_l so fingers point along finger_up_w and the PALM (measured from actual finger/metacarpal geometry) faces palm_face_w."""
    bpy.context.view_layer.update()
    hl_rest = rest_cache["hand_l"]["rot_rest"]
    # Measure rest-pose finger direction (hand_l -> middle_01_l) and palm normal ((index - pinky) x fingers)
    p_hand = arm.matrix_world @ arm.data.bones["hand_l"].head_local
    p_mid = arm.matrix_world @ arm.data.bones["middle_01_l"].head_local
    p_idx = arm.matrix_world @ arm.data.bones["index_01_l"].head_local
    p_pnk = arm.matrix_world @ arm.data.bones["pinky_01_l"].head_local
    rest_f = (p_mid - p_hand).normalized()
    rest_across = (p_idx - p_pnk).normalized()  # pinky -> index across palm
    # For LEFT hand: with fingers UP (+Z) and palm facing FORWARD (-Y), index is to the RIGHT (-X) of pinky (+X),
    # so (pinky -> index) x fingers = (-X) x (+Z) = (+Y) = BACK of hand, meaning fingers x (pinky -> index) = PALM NORMAL!
    rest_palm = rest_f.cross(rest_across).normalized()
    # Sanity verify rest palm points generally downward/inward (-Z/-X in A-pose)
    if rest_palm.z > 0.2:
        rest_palm = -rest_palm

    f_rest = A.basis_from_dir_and_hint(rest_f, rest_palm)
    f_want = A.basis_from_dir_and_hint(finger_up_w.normalized(), palm_face_w.normalized())
    target_rot = (f_want @ f_rest.transposed()) @ hl_rest
    A.set_bone_world_rot(arm, "hand_l", target_rot)
    A.distribute_forearm_twist(arm, "l")

    # Verify live world palm normal dot product against desired palm_face_w
    bpy.context.view_layer.update()
    ph = arm.matrix_world @ arm.pose.bones["hand_l"].head
    pm = arm.matrix_world @ arm.pose.bones["middle_01_l"].head
    pi = arm.matrix_world @ arm.pose.bones["index_01_l"].head
    pp = arm.matrix_world @ arm.pose.bones["pinky_01_l"].head
    live_f = (pm - ph).normalized()
    live_across = (pi - pp).normalized()
    live_palm = live_f.cross(live_across).normalized()
    # Align sign consistently with rest check
    if (f_rest.transposed() @ rest_palm).y < 0:
        live_palm = -live_palm
    return float(live_palm.dot(palm_face_w.normalized()))


def solve_arms_frame(
    arm: bpy.types.Object,
    rest_cache: dict,
    w_in_hand_rot_inv: Matrix,
    w_in_hand_pos_m: Vector,
    r_quats: dict,
    l_quats: dict,
    *,
    spine_yaw_deg: float,
    spine_pitch_deg: float,
    spine_roll_deg: float,
    sword_grip_w: Vector,
    blade_up_w: Vector,
    blade_edge_w: Vector,
    r_elbow_pole_w: Vector,
    l_hand_w: Vector,
    l_finger_up_w: Vector,
    l_palm_face_w: Vector,
    l_elbow_pole_w: Vector,
    clavicle_r_lift_deg: float = 0.0,
    clavicle_l_lift_deg: float = 0.0,
) -> float:
    A.reset_armature(arm)

    # Subtle upper-body drive (pelvis stays grounded & locked so 1P Split-Rig stays rock-steady)
    spine_bones = [("spine_01", 0.14), ("spine_02", 0.20), ("spine_03", 0.24), ("spine_04", 0.24), ("spine_05", 0.18)]
    for sb, w in spine_bones:
        r_yaw = Matrix.Rotation(math.radians(spine_yaw_deg * w), 3, "Z")
        r_pitch = Matrix.Rotation(math.radians(spine_pitch_deg * w), 3, "X")
        r_roll = Matrix.Rotation(math.radians(spine_roll_deg * w), 3, "Y")
        A.apply_world_rot_delta(arm, sb, r_yaw @ r_pitch @ r_roll)

    if abs(clavicle_r_lift_deg) > 1e-3:
        A.apply_world_rot_delta(arm, "clavicle_r", Matrix.Rotation(math.radians(-clavicle_r_lift_deg), 3, "Y"))
    if abs(clavicle_l_lift_deg) > 1e-3:
        A.apply_world_rot_delta(arm, "clavicle_l", Matrix.Rotation(math.radians(clavicle_l_lift_deg), 3, "Y"))

    # Right Arm (sword grip)
    r_hand_world = A.sword_hand_world_rot(blade_up_w, blade_edge_w, w_in_hand_rot_inv)
    r_wrist_w = sword_grip_w - (r_hand_world @ w_in_hand_pos_m)
    A.solve_two_bone_ik(arm, "upperarm_r", "lowerarm_r", "hand_r", r_wrist_w, r_elbow_pole_w, rest_cache)
    A.set_bone_world_rot(arm, "hand_r", r_hand_world)
    A.distribute_forearm_twist(arm, "r")

    # Left Arm (open palm or tucked off-screen)
    A.solve_two_bone_ik(arm, "upperarm_l", "lowerarm_l", "hand_l", l_hand_w, l_elbow_pole_w, rest_cache)
    palm_dot = orient_left_open_palm(arm, rest_cache, l_finger_up_w, l_palm_face_w)

    A.apply_finger_poses(arm, r_quats, l_quats)
    bpy.context.view_layer.update()
    return palm_dot


def author_sasuke_open_palm_push(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_relaxed, l_open) -> dict:
    """Author A_John_1P_Exouch_Push (19 frames @ 30fps = 0.60s):
       Starts & ends on BlockLoop pose (left hand out of frame); raises open left palm flat against
       the back/side of the horizontal blade (fingers straight up, Sasuke ref) and shoves +26cm forward!"""
    n_frames = 19  # 0..18 -> 0.600 s
    fps = float(A.FPS)
    dur = (n_frames - 1) / fps

    # Exact BlockLoop frame-0 pose measured in UE at FirstPersonArmsBaseOffsetCm=(-9, 0, -163)
    blk_pos = ue_cam_pt(28.62, -10.95, -19.07)
    blk_up  = ue_cam_dir(0.3600, 0.8838, 0.2987)
    blk_edg = ue_cam_dir(0.3395, -0.4224, 0.8404)

    # Sasuke flat horizontal blade orientation:
    # Blade points LEFT (-right), cutting edge DOWN (-up), wide steel FLAT facing straight FORWARD/BACK!
    flat_up_brace = ue_cam_dir(0.05, -0.996, 0.06)
    flat_edg_brace = ue_cam_dir(0.04, 0.06, -0.997)
    flat_up_shove = ue_cam_dir(0.08, -0.995, 0.05)
    flat_edg_shove = ue_cam_dir(0.14, 0.05, -0.988)  # slight forward assertive tilt into the shove!

    # Right-hand sword grip trajectory (0.00 -> 0.60s):
    # Windup (0.00..0.17s): snap right hand to right side & square blade flat horizontally
    # Active (0.17..0.33s): explosive +26 cm forward shove (fwd 37 -> 63 cm, up -11 -> -5 cm)
    # Hold/Recoil (0.33..0.43s): weighty brace at peak extension
    # Recovery (0.43..0.60s): smooth return to BlockLoop frame 0
    r_pos_keys = [
        (0.00, blk_pos),
        (0.08, ue_cam_pt(33.0,  12.0, -14.0)),
        (0.17, ue_cam_pt(37.0,  23.0, -11.0)),  # Brace ready — blade flat horizontal right across center!
        (0.24, ue_cam_pt(54.0,  22.0,  -7.0)),  # Mid-shove surge!
        (0.32, ue_cam_pt(63.0,  21.0,  -5.0)),  # PEAK SHOVE (+26cm forward drive!)
        (0.42, ue_cam_pt(59.0,  21.5,  -6.5)),  # Heavy hold/recoil settle
        (0.51, ue_cam_pt(40.0,   4.0, -14.0)),
        (dur,  blk_pos),
    ]
    r_up_keys = [
        (0.00, blk_up),
        (0.09, ue_cam_dir(0.30, -0.88, 0.28)),
        (0.17, flat_up_brace),
        (0.32, flat_up_shove),
        (0.42, flat_up_shove),
        (0.52, ue_cam_dir(0.40, 0.45, 0.35)),
        (dur,  blk_up),
    ]
    r_edg_keys = [
        (0.00, blk_edg),
        (0.17, flat_edg_brace),
        (0.32, flat_edg_shove),
        (0.42, flat_edg_shove),
        (dur,  blk_edg),
    ]
    r_elbow_keys = [
        (0.00, ue_cam_pt(10.0, 26.0, -40.0)),
        (0.17, ue_cam_pt(16.0, 42.0, -24.0)),
        (0.32, ue_cam_pt(36.0, 40.0, -18.0)),
        (0.42, ue_cam_pt(32.0, 40.0, -20.0)),
        (dur,  ue_cam_pt(10.0, 26.0, -40.0)),
    ]

    # Left hand (tucked completely below frame at t=0 & t=dur; rises swiftly onto the flat back of the horizontal
    # blade near the tip with open palm & fingers straight up, shoving forward in lockstep with the blade!)
    l_tucked = ue_cam_pt(16.0, -28.0, -48.0)
    l_pos_keys = [
        (0.00, l_tucked),
        (0.07, ue_cam_pt(28.0, -22.0, -26.0)),
        (0.17, ue_cam_pt(33.5, -14.0, -14.5)),  # Open left palm meets blade flat (~37cm from hilt, wrist just below blade!)
        (0.24, ue_cam_pt(50.5, -14.5, -10.5)),  # Driving forward locked against blade flat!
        (0.32, ue_cam_pt(59.5, -15.0,  -8.5)),  # PEAK SHOVE — full open-palm press!
        (0.42, ue_cam_pt(55.5, -15.0, -10.0)),  # Hold/recoil settle
        (0.50, ue_cam_pt(30.0, -22.0, -28.0)),
        (dur,  l_tucked),
    ]
    l_elbow_keys = [
        (0.00, ue_cam_pt( 4.0, -42.0, -52.0)),
        (0.17, ue_cam_pt(14.0, -38.0, -30.0)),
        (0.32, ue_cam_pt(34.0, -36.0, -22.0)),
        (0.42, ue_cam_pt(30.0, -36.0, -24.0)),
        (dur,  ue_cam_pt( 4.0, -42.0, -52.0)),
    ]
    open_blend_keys = [
        (0.00, 0.0),
        (0.10, 0.85),
        (0.17, 1.0),
        (0.42, 1.0),
        (0.52, 0.2),
        (dur,  0.0),
    ]
    spine_pitch_keys = [(0.00, 0.0), (0.17, 3.0), (0.32, -8.5), (0.42, -6.5), (dur, 0.0)]
    spine_yaw_keys   = [(0.00, 0.0), (0.17, -4.0), (0.32, 2.0), (0.42, 1.0), (dur, 0.0)]

    act = bpy.data.actions.new(name="A_John_1P_Exouch_Push")
    arm.animation_data_create()
    arm.animation_data.action = act
    scn = bpy.context.scene
    scn.render.fps = A.FPS
    scn.frame_start = 0
    scn.frame_end = n_frames - 1

    prev_q = {}
    peak_fwd_cm = -999.0
    start_fwd_cm = 0.0
    palm_dots = []
    blade_palm_dist_cm = 999.0

    for i in range(n_frames):
        t = i / fps
        r_pos = A.hermite_vec(r_pos_keys, t)
        r_up  = A.hermite_vec(r_up_keys, t).normalized()
        r_edg = A.hermite_vec(r_edg_keys, t).normalized()
        r_elb = A.hermite_vec(r_elbow_keys, t)
        l_pos = A.hermite_vec(l_pos_keys, t)
        l_elb = A.hermite_vec(l_elbow_keys, t)
        ob = A.hermite_scalar(open_blend_keys, t)
        sp_p = A.hermite_scalar(spine_pitch_keys, t)
        sp_y = A.hermite_scalar(spine_yaw_keys, t)

        l_fing = blend_finger_dicts(l_relaxed, l_open, ob)
        # Fingers straight UP (+Z), palm facing straight FORWARD (+cam_fwd -> Blender -Y) into blade flat!
        l_finger_up = ue_cam_dir(0.08 * ob, 0.04, 1.0)
        l_palm_face = ue_cam_dir(1.0, 0.0, 0.05)

        pdot = solve_arms_frame(
            arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_fing,
            spine_yaw_deg=sp_y, spine_pitch_deg=sp_p, spine_roll_deg=0.0,
            sword_grip_w=r_pos, blade_up_w=r_up, blade_edge_w=r_edg, r_elbow_pole_w=r_elb,
            l_hand_w=l_pos, l_finger_up_w=l_finger_up, l_palm_face_w=l_palm_face, l_elbow_pole_w=l_elb,
            clavicle_r_lift_deg=4.0 * ob, clavicle_l_lift_deg=6.0 * ob,
        )
        A.key_all_bones(arm, i, prev_q)

        # Measure camera-forward shove extension & palm-to-blade contact at peak Active
        fwd_cm = -(r_pos.y - SPLIT_CAM_POS.y) * 100.0
        if i == 0:
            start_fwd_cm = fwd_cm
        peak_fwd_cm = max(peak_fwd_cm, fwd_cm)
        if 5 <= i <= 11:
            palm_dots.append(round(pdot, 3))
            # Check palm center (middle_01_l) distance to horizontal blade line (r_pos + s * r_up)
            palm_center = arm.matrix_world @ arm.pose.bones["middle_01_l"].head
            rel = palm_center - r_pos
            s = max(0.0, min(0.76, rel.dot(r_up)))
            closest = r_pos + r_up * s
            blade_palm_dist_cm = min(blade_palm_dist_cm, (palm_center - closest).length * 100.0)

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    A.OUT_DIR = OUT_DIR
    A.export_action_fbx(arm, "A_John_1P_Exouch_Push", 0, n_frames - 1)
    shove_delta_cm = peak_fwd_cm - start_fwd_cm
    print(f"SASUKE_PUSH_OK frames={n_frames} shove_delta={shove_delta_cm:.1f}cm palm_blade_min={blade_palm_dist_cm:.1f}cm palm_dots={palm_dots[:4]}")
    if shove_delta_cm < 20.0 or blade_palm_dist_cm > 8.5:
        raise RuntimeError(f"Sasuke push failed gate: shove_delta={shove_delta_cm:.1f}cm palm_blade_min={blade_palm_dist_cm:.1f}cm")
    return {
        "fbx": str((OUT_DIR / "A_John_1P_Exouch_Push.fbx").relative_to(A.REPO_ROOT)),
        "frames": n_frames,
        "duration_s": round(dur, 4),
        "shove_delta_cm": round(shove_delta_cm, 2),
        "palm_blade_min_cm": round(blade_palm_dist_cm, 2),
        "palm_dots": palm_dots,
    }


def author_kruber_l3_overhead(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_relaxed) -> dict:
    """Author A_John_1P_Kruber_L3_Overhead (22 frames @ 30fps = 0.70s):
       Starts & ends on exact GuardIdle pose; keeps elbow/clavicle low and outside the lens so
       upperarm_r sleeve NEVER blocks the camera, while the blade rises cleanly overhead and
       cleaves straight down through the center crosshair (VT2 Kruber L3 headshot chop)."""
    n_frames = 22  # 0..21 -> 0.700 s (Windup 0.24s, Active 0.15s, Recovery 0.31s)
    fps = float(A.FPS)
    dur = (n_frames - 1) / fps

    # Exact GuardIdle frame-0 pose measured in UE at (-9, 0, -163)
    grd_pos = ue_cam_pt(42.00, 29.52, -16.26)
    grd_up  = ue_cam_dir(-0.1945, 0.3819, 0.9035)
    grd_edg = ue_cam_dir(0.9679, -0.0745, 0.2399)

    r_pos_keys = [
        (0.00, grd_pos),
        (0.11, ue_cam_pt(44.0, 24.0,  -4.0)),   # Clean rise keeping forearm out in front
        (0.24, ue_cam_pt(45.0, 18.0,  +8.0)),   # Windup apex — high crown ready, shoulder stays low below lens!
        (0.29, ue_cam_pt(52.0, 11.0,  +1.0)),   # Active accelerating down center-right!
        (0.34, ue_cam_pt(55.0,  6.0, -11.0)),   # Mid-Active crosshair cleave — gleaming blade right across center!
        (0.39, ue_cam_pt(46.0,  0.0, -27.0)),   # Deep vertical follow-through!
        (0.48, ue_cam_pt(40.0, 12.0, -28.0)),   # Low rebound settle
        (0.60, ue_cam_pt(41.5, 24.0, -20.0)),   # Smooth gather back to right guard
        (dur,  grd_pos),
    ]
    r_up_keys = [
        (0.00, grd_up),
        (0.12, ue_cam_dir(-0.28,  0.14,  0.95)),
        (0.24, ue_cam_dir(-0.38, -0.14,  0.91)), # High overhead cock-back (tip clearly above brow)
        (0.29, ue_cam_dir( 0.42, -0.18,  0.89)), # Starting steep downward slice — full blade visible!
        (0.34, ue_cam_dir( 0.80, -0.16,  0.58)), # Mid-Active cleave through upper crosshair (never foreshortened!)
        (0.39, ue_cam_dir( 0.72, -0.08, -0.69)), # Vertical follow-through down!
        (0.50, ue_cam_dir( 0.45,  0.16, -0.45)),
        (0.61, ue_cam_dir( 0.06,  0.34,  0.76)),
        (dur,  grd_up),
    ]
    r_edg_keys = [
        (0.00, grd_edg),
        (0.24, ue_cam_dir( 0.91, -0.08,  0.40)), # Cutting edge aimed straight forward-down!
        (0.34, ue_cam_dir( 0.58,  0.04, -0.81)), # Cutting edge slicing downward!
        (0.39, ue_cam_dir(-0.69,  0.04, -0.72)),
        (0.55, ue_cam_dir( 0.78,  0.12, -0.10)),
        (dur,  grd_edg),
    ]
    # Keep elbow LOW and OUTWARD (<= -24 cm below camera) throughout entire overhead so upperarm_r NEVER enters the lens!
    r_elbow_keys = [
        (0.00, ue_cam_pt(10.0, 45.0, -27.0)),
        (0.24, ue_cam_pt(16.0, 38.0, -24.0)),
        (0.34, ue_cam_pt(22.0, 34.0, -28.0)),
        (0.39, ue_cam_pt(18.0, 34.0, -36.0)),
        (dur,  ue_cam_pt(10.0, 45.0, -27.0)),
    ]

    l_tucked = ue_cam_pt(18.0, -30.0, -48.0)
    l_elbow = ue_cam_pt(6.0, -44.0, -52.0)
    # Zero spine pitch & zero clavicle lift so Split-Rig torso/shoulder sleeve never pitches into bottom of 1P view!
    spine_yaw_keys = [(0.00, 0.0), (0.24, -3.0), (0.39, 2.5), (dur, 0.0)]

    act = bpy.data.actions.new(name="A_John_1P_Kruber_L3_Overhead")
    arm.animation_data_create()
    arm.animation_data.action = act
    scn = bpy.context.scene
    scn.render.fps = A.FPS
    scn.frame_start = 0
    scn.frame_end = n_frames - 1

    prev_q = {}
    min_tip_up_cm = 999.0
    max_tip_up_cm = -999.0

    for i in range(n_frames):
        t = i / fps
        r_pos = A.hermite_vec(r_pos_keys, t)
        r_up  = A.hermite_vec(r_up_keys, t).normalized()
        r_edg = A.hermite_vec(r_edg_keys, t).normalized()
        r_elb = A.hermite_vec(r_elbow_keys, t)
        sp_y = A.hermite_scalar(spine_yaw_keys, t)

        solve_arms_frame(
            arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_relaxed,
            spine_yaw_deg=sp_y, spine_pitch_deg=0.0, spine_roll_deg=0.0,
            sword_grip_w=r_pos, blade_up_w=r_up, blade_edge_w=r_edg, r_elbow_pole_w=r_elb,
            l_hand_w=l_tucked, l_finger_up_w=ue_cam_dir(0.3, 0.5, 0.8), l_palm_face_w=ue_cam_dir(0.2, 0.9, 0.0), l_elbow_pole_w=l_elbow,
            clavicle_r_lift_deg=0.0,
        )
        A.key_all_bones(arm, i, prev_q)

        tip_w = r_pos + r_up * 0.76
        tip_up_cm = (tip_w.z - SPLIT_CAM_POS.z) * 100.0
        min_tip_up_cm = min(min_tip_up_cm, tip_up_cm)
        max_tip_up_cm = max(max_tip_up_cm, tip_up_cm)

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    A.OUT_DIR = OUT_DIR
    A.export_action_fbx(arm, "A_John_1P_Kruber_L3_Overhead", 0, n_frames - 1)
    arc_z_cm = max_tip_up_cm - min_tip_up_cm
    print(f"KRUBER_L3_OVERHEAD_OK frames={n_frames} tip_z_span={arc_z_cm:.1f}cm ({min_tip_up_cm:.1f}..{max_tip_up_cm:.1f}cm)")
    if arc_z_cm < 90.0:
        raise RuntimeError(f"Kruber L3 overhead vertical arc too small: {arc_z_cm:.1f}cm")
    return {
        "fbx": str((OUT_DIR / "A_John_1P_Kruber_L3_Overhead.fbx").relative_to(A.REPO_ROOT)),
        "frames": n_frames,
        "duration_s": round(dur, 4),
        "tip_z_min_cm": round(min_tip_up_cm, 2),
        "tip_z_max_cm": round(max_tip_up_cm, 2),
        "tip_z_span_cm": round(arc_z_cm, 2),
    }


def main() -> None:
    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    arm = bpy.data.objects["John_Body_root"]
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    A.reset_armature(arm)

    rest_cache = A.build_rest_cache(arm)
    w_rot_inv, w_pos_m = load_weapon_in_hand()
    r_quats, l_relaxed = A.load_finger_poses()
    l_open = make_open_palm_left_quats(l_relaxed)

    push_rep = author_sasuke_open_palm_push(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_relaxed, l_open)
    l3_rep = author_kruber_l3_overhead(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_relaxed)

    REPORT_JSON.parent.mkdir(parents=True, exist_ok=True)
    REPORT_JSON.write_text(json.dumps({"push": push_rep, "kruber_l3": l3_rep}, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
