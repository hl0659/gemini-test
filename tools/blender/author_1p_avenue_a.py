"""Avenue A (Gemini) — Camera-Space Target-Driven IK + Anatomical Overlap 1P Animator.

Authors the 3 Milestone A1.5 benchmark clips directly on John's MetaHuman rig
(`John_Body_root` in `John_Preview.blend`) for the UE 5.9 92 deg HFOV 1P camera:
  1. A_John_1P_GuardIdle.fbx     (frames 0..60, 2.00 s seamless loop)
  2. A_John_1P_LightSlash_L1.fbx (frames 0..18, 0.60 s: 0.20 windup / 0.17 active / 0.23 recovery)
  3. A_John_1P_Kick.fbx          (frames 0..20, 0.67 s: 0.13 windup / 0.13 active / 0.40 recovery)

Design principles:
- Exact world-space analytical Two-Bone IK for both arms and legs + smooth forearm twist
  distribution onto lowerarm_twist_01/02 so gauntlets never candy-wrap.
- Right hand world orientation solved directly from Hayden's approved `weapon_matrix_in_hand_space`
  with anatomically aligned elbow poles so the sword wrist never bends awkwardly outward.
- Squared-forward lower body (`pelvis_yaw ~ 0 deg`) so looking down 60 deg reads straight ahead.
- Right fingers locked to `step6_four_fingers_pressed`; left fingers mirrored to
  `offhand_ready_v2_relaxed10` from `tools/blender/grip_reference_poses.json`.
- Artist-shaped Catmull-Rom / ease-in-out timing with anticipation, whip snap, overshoot, and settle.

Usage:
  blender --background --python tools/blender/author_1p_avenue_a.py
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

import bpy
from mathutils import Euler, Matrix, Quaternion, Vector

REPO_ROOT = Path(__file__).resolve().parents[2]
JOHN_BLEND = REPO_ROOT / "ArtSource" / "Characters" / "JohnAshenSpire" / "BlenderExport" / "John_Preview.blend"
POSES_JSON = REPO_ROOT / "tools" / "blender" / "grip_reference_poses.json"
OUT_DIR = REPO_ROOT / "ArtSource" / "Exports" / "Anims" / "A15_AvenueA"

# UE 1P camera in Blender world meters (John faces -Y, +Z up, -X right, +X left)
CAM_POS = Vector((0.0, -0.17, 1.78))
FPS = 30


def cam_to_world(right_m: float, fwd_m: float, up_m: float) -> Vector:
    """Convert camera-relative (+right, +forward, +up) meters to Blender world meters."""
    return CAM_POS + Vector((-right_m, -fwd_m, up_m))


def cam_dir_to_world(right: float, fwd: float, up: float) -> Vector:
    v = Vector((-right, -fwd, up))
    return v.normalized() if v.length > 1e-6 else Vector((0.0, -1.0, 0.0))


def smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def hermite_vec(keys: list[tuple[float, Vector]], t: float, loop: bool = False) -> Vector:
    """Smooth Catmull-Rom / Hermite interpolation over (time_s, Vector) keyframes."""
    if t <= keys[0][0]:
        return keys[0][1].copy()
    if t >= keys[-1][0]:
        return keys[-1][1].copy()

    n = len(keys)
    idx = 0
    for i in range(n - 1):
        if keys[i][0] <= t <= keys[i + 1][0]:
            idx = i
            break

    t0, p1 = keys[idx]
    t1, p2 = keys[idx + 1]
    dt = max(1e-6, t1 - t0)
    u = (t - t0) / dt

    if idx > 0:
        p0 = keys[idx - 1][1]
        tm = keys[idx - 1][0]
        m1 = (p2 - p0) / max(1e-6, t1 - tm) * dt
    elif loop and n >= 3:
        p0 = keys[-2][1]
        m1 = 0.5 * (p2 - p0)
    else:
        m1 = p2 - p1

    if idx + 2 < n:
        p3 = keys[idx + 2][1]
        tp = keys[idx + 2][0]
        m2 = (p3 - p1) / max(1e-6, tp - t0) * dt
    elif loop and n >= 3:
        p3 = keys[1][1]
        m2 = 0.5 * (p3 - p1)
    else:
        m2 = p2 - p1

    # Clamp tangents slightly (monotone-like damping) so curves never wildly overshoot between uneven keys
    seg = p2 - p1
    seg_len = seg.length
    if seg_len > 1e-5:
        for m_name in ("m1", "m2"):
            m = m1 if m_name == "m1" else m2
            if m.length > seg_len * 2.2:
                m = m.normalized() * (seg_len * 2.2)
            if m_name == "m1":
                m1 = m
            else:
                m2 = m
    else:
        m1 = Vector((0, 0, 0))
        m2 = Vector((0, 0, 0))

    u2 = u * u
    u3 = u2 * u
    h00 = 2 * u3 - 3 * u2 + 1
    h10 = u3 - 2 * u2 + u
    h01 = -2 * u3 + 3 * u2
    h11 = u3 - u2
    return p1 * h00 + m1 * h10 + p2 * h01 + m2 * h11


def hermite_scalar(keys: list[tuple[float, float]], t: float, loop: bool = False) -> float:
    vkeys = [(kt, Vector((kv, 0.0, 0.0))) for kt, kv in keys]
    return hermite_vec(vkeys, t, loop=loop).x


def basis_from_dir_and_hint(primary: Vector, hint: Vector) -> Matrix:
    """Build right-handed 3x3 orthonormal basis [primary, ortho_hint, primary x ortho_hint]."""
    x = primary.normalized()
    y = hint - x * hint.dot(x)
    if y.length < 1e-5:
        alt = Vector((0.0, 0.0, 1.0)) if abs(x.z) < 0.9 else Vector((1.0, 0.0, 0.0))
        y = alt - x * alt.dot(x)
    y.normalize()
    z = x.cross(y).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def set_bone_world_rot(arm: bpy.types.Object, bname: str, target_rot_world: Matrix):
    """Set pose bone local quaternion so its world rotation equals target_rot_world (3x3)."""
    pb = arm.pose.bones[bname]
    bpy.context.view_layer.update()
    cur_m = (arm.matrix_world @ pb.matrix).to_3x3().normalized()
    # Apply world-space delta cleanly in pose space:
    # M_world_new = R_delta @ M_world_cur => in bone local space: Q_new = Q_cur @ Q_local_delta
    r_delta_world = target_rot_world @ cur_m.transposed()
    # Convert world delta into bone's current local frame
    r_local_delta = cur_m.transposed() @ r_delta_world @ cur_m
    pb.rotation_mode = "QUATERNION"
    pb.rotation_quaternion = (pb.rotation_quaternion @ r_local_delta.to_quaternion()).normalized()


def apply_world_rot_delta(arm: bpy.types.Object, bname: str, delta_rot_world: Matrix):
    """Rotate pose bone by delta_rot_world (3x3) around its current world head."""
    pb = arm.pose.bones[bname]
    bpy.context.view_layer.update()
    cur_m = (arm.matrix_world @ pb.matrix).to_3x3().normalized()
    target = delta_rot_world @ cur_m
    set_bone_world_rot(arm, bname, target)


def solve_two_bone_ik(
    arm: bpy.types.Object,
    upper_name: str,
    lower_name: str,
    end_name: str,
    target_world: Vector,
    pole_world: Vector,
    rest_cache: dict,
):
    """Exact analytical 3D Two-Bone IK solved in world space and applied to upper & lower bones."""
    bpy.context.view_layer.update()
    p_upper = arm.matrix_world @ arm.pose.bones[upper_name].head
    l1 = rest_cache[upper_name]["len"]
    l2 = rest_cache[lower_name]["len"]

    to_target = target_world - p_upper
    dist = to_target.length
    min_d = abs(l1 - l2) + 0.02
    max_d = (l1 + l2) - 0.008
    if dist < 1e-5:
        d_hat = Vector((0.0, -1.0, 0.0))
        dist = min_d
    else:
        d_hat = to_target / dist
        dist = max(min_d, min(max_d, dist))

    # Bend plane normal from pole vector
    pole_dir = pole_world - p_upper
    bend_dir = pole_dir - d_hat * pole_dir.dot(d_hat)
    if bend_dir.length < 1e-5:
        bend_dir = Vector((0.0, 0.0, -1.0)) - d_hat * (-d_hat.z)
    bend_dir.normalize()

    # Law of cosines for elbow/knee position
    cos_a = max(-1.0, min(1.0, (l1 * l1 + dist * dist - l2 * l2) / (2.0 * l1 * dist)))
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))
    p_mid = p_upper + d_hat * (l1 * cos_a) + bend_dir * (l1 * sin_a)
    p_end = p_upper + d_hat * dist

    # Compute exact world rotation for upper bone using singularity-free bend-plane normal
    # (bend_dir is unit-length and orthogonal to d_hat, so bend_dir.cross(d_hat) never vanishes or flips!)
    dir1_new = (p_mid - p_upper).normalized()
    plane_n = bend_dir.cross(d_hat).normalized()
    f_rest_1 = rest_cache[upper_name]["frame_rest"]
    r_rest_1 = rest_cache[upper_name]["rot_rest"]
    f_new_1 = basis_from_dir_and_hint(dir1_new, plane_n)
    r_new_1 = (f_new_1 @ f_rest_1.transposed()) @ r_rest_1
    set_bone_world_rot(arm, upper_name, r_new_1)

    # Compute exact world rotation for lower bone
    dir2_new = (p_end - p_mid).normalized()
    f_rest_2 = rest_cache[lower_name]["frame_rest"]
    r_rest_2 = rest_cache[lower_name]["rot_rest"]
    f_new_2 = basis_from_dir_and_hint(dir2_new, plane_n)
    r_new_2 = (f_new_2 @ f_rest_2.transposed()) @ r_rest_2
    set_bone_world_rot(arm, lower_name, r_new_2)


def distribute_forearm_twist(arm: bpy.types.Object, side: str):
    """Smoothly distribute hand roll twist onto lowerarm_twist_01/02 so cuffs never pinch."""
    bpy.context.view_layer.update()
    lower_pb = arm.pose.bones[f"lowerarm_{side}"]
    hand_pb = arm.pose.bones[f"hand_{side}"]
    # Hand local rotation relative to lowerarm: decompose twist around forearm axis (X in MetaHuman!)
    q = hand_pb.rotation_quaternion.normalized()
    # Forearm bone axis from lowerarm head to hand head in lowerarm local space
    axis = (arm.data.bones[f"hand_{side}"].head_local - arm.data.bones[f"lowerarm_{side}"].head_local)
    axis = (arm.data.bones[f"lowerarm_{side}"].matrix_local.to_3x3().transposed() @ axis).normalized()
    # Extract twist angle around axis
    proj = Vector((q.x, q.y, q.z)).dot(axis)
    q_twist = Quaternion((q.w, axis.x * proj, axis.y * proj, axis.z * proj))
    if q_twist.magnitude > 1e-5:
        q_twist.normalize()
        angle = q_twist.angle
        if Vector(q_twist.axis).dot(axis) < 0:
            angle = -angle
        # Clamp twist angle to anatomical forearm pronation/supination range
        angle = max(math.radians(-80.0), min(math.radians(80.0), angle))
        for tname, frac in ((f"lowerarm_twist_01_{side}", 0.72), (f"lowerarm_twist_02_{side}", 0.38)):
            if tname in arm.pose.bones:
                tpb = arm.pose.bones[tname]
                tpb.rotation_mode = "QUATERNION"
                tpb.rotation_quaternion = Quaternion(axis, angle * frac)


def build_rest_cache(arm: bpy.types.Object) -> dict:
    """Precompute exact rest-pose segment lengths, world orientations, and bend frames."""
    arm_rot = arm.matrix_world.to_3x3().normalized()
    pairs = [
        ("upperarm_r", "lowerarm_r", "hand_r"),
        ("upperarm_l", "lowerarm_l", "hand_l"),
        ("thigh_r", "calf_r", "foot_r"),
        ("thigh_l", "calf_l", "foot_l"),
    ]
    cache = {}
    for u, l, e in pairs:
        pu = arm.matrix_world @ arm.data.bones[u].head_local
        pl = arm.matrix_world @ arm.data.bones[l].head_local
        pe = arm.matrix_world @ arm.data.bones[e].head_local
        d1 = (pl - pu).normalized()
        d2 = (pe - pl).normalized()
        # Rest bend plane normal MUST match solve_two_bone_ik's `plane_n = dir1_new.cross(d_hat) = bend_dir.cross(d_hat)`!
        # Arms bend elbow backward (+Y); legs bend knee forward (-Y).
        bend_hint = Vector((0.0, 1.0, 0.0)) if "arm" in u else Vector((0.0, -1.0, 0.0))
        n = bend_hint.cross(d1)
        if n.length < 1e-4:
            n = Vector((1.0, 0.0, 0.0))
        n.normalize()
        cache[u] = {
            "len": (pl - pu).length,
            "rot_rest": arm_rot @ arm.data.bones[u].matrix_local.to_3x3(),
            "frame_rest": basis_from_dir_and_hint(d1, n),
        }
        cache[l] = {
            "len": (pe - pl).length,
            "rot_rest": arm_rot @ arm.data.bones[l].matrix_local.to_3x3(),
            "frame_rest": basis_from_dir_and_hint(d2, n),
        }
        cache[e] = {
            "rot_rest": arm_rot @ arm.data.bones[e].matrix_local.to_3x3(),
            "head_rest": pe,
        }
    return cache


def load_finger_poses() -> tuple[dict[str, Quaternion], dict[str, Quaternion]]:
    """Load Hayden's approved right sword-grip pose and mirrored left offhand-ready pose."""
    poses = json.loads(POSES_JSON.read_text(encoding="utf-8"))
    r_quats = {b: Quaternion(q) for b, q in poses["step6_four_fingers_pressed"]["bone_local_quat_wxyz"].items()}
    # Mirror offhand_ready_v2_relaxed10 (_r -> _l; MetaHuman finger axes mirror directly as in AshenAnimInstance.cpp)
    l_quats = {}
    for b, q in poses["offhand_ready_v2_relaxed10"]["bone_local_quat_wxyz"].items():
        if b.endswith("_r"):
            l_quats[b[:-2] + "_l"] = Quaternion(q)
    return r_quats, l_quats


def reset_armature(arm: bpy.types.Object):
    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"
        pb.location = (0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)
        pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
    bpy.context.view_layer.update()


def apply_finger_poses(arm: bpy.types.Object, r_quats: dict[str, Quaternion], l_quats: dict[str, Quaternion]):
    for bname, q in r_quats.items():
        if bname in arm.pose.bones:
            pb = arm.pose.bones[bname]
            pb.rotation_mode = "QUATERNION"
            pb.rotation_quaternion = q.copy()
    for bname, q in l_quats.items():
        if bname in arm.pose.bones:
            pb = arm.pose.bones[bname]
            pb.rotation_mode = "QUATERNION"
            pb.rotation_quaternion = q.copy()


def sword_hand_world_rot(blade_up_w: Vector, blade_edge_w: Vector, w_in_hand_rot_inv: Matrix) -> Matrix:
    """Compute exact hand_r world 3x3 rotation so the arming sword has blade +Z = blade_up_w and edge +X = blade_edge_w."""
    z = blade_up_w.normalized()
    x = blade_edge_w - z * blade_edge_w.dot(z)
    if x.length < 1e-5:
        x = Vector((0.0, -1.0, 0.0)) - z * (-z.y)
    x.normalize()
    y = z.cross(x).normalized()
    r_sword_world = Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))
    return r_sword_world @ w_in_hand_rot_inv


def solve_frame_pose(
    arm: bpy.types.Object,
    rest_cache: dict,
    w_in_hand_rot_inv: Matrix,
    w_in_hand_pos_m: Vector,
    r_quats: dict,
    l_quats: dict,
    *,
    pelvis_offset_w: Vector,
    pelvis_yaw_deg: float,
    pelvis_pitch_deg: float = 0.0,
    spine_yaw_deg: float,
    spine_pitch_deg: float,
    spine_roll_deg: float,
    sword_grip_w: Vector,
    blade_up_w: Vector,
    blade_edge_w: Vector,
    r_elbow_pole_w: Vector,
    l_hand_w: Vector,
    l_hand_palm_w: Vector,
    l_hand_finger_w: Vector,
    l_elbow_pole_w: Vector,
    r_foot_w: Vector,
    r_knee_pole_w: Vector,
    r_foot_pitch_deg: float,
    l_foot_w: Vector,
    l_knee_pole_w: Vector,
    l_foot_pitch_deg: float = 0.0,
    clavicle_r_lift_deg: float = 0.0,
    clavicle_l_lift_deg: float = 0.0,
):
    """Solve one complete full-body anatomical pose on John_Body_root."""
    reset_armature(arm)

    # 1. Pelvis translation & tiny squared-forward yaw (converted to pelvis local coords via arm scale 0.01)
    pelvis_pb = arm.pose.bones["pelvis"]
    # Armature scale is 0.01 (meters -> cm), and pelvis rest frame translates in its own local axes
    pelvis_rest_rot = (arm.matrix_world.to_3x3().normalized() @ arm.data.bones["pelvis"].matrix_local.to_3x3())
    pelvis_pb.location = (pelvis_rest_rot.transposed() @ pelvis_offset_w) * 100.0
    if abs(pelvis_yaw_deg) > 1e-4 or abs(pelvis_pitch_deg) > 1e-4:
        r_py = Matrix.Rotation(math.radians(pelvis_yaw_deg), 3, "Z")
        r_pp = Matrix.Rotation(math.radians(pelvis_pitch_deg), 3, "X")
        apply_world_rot_delta(arm, "pelvis", r_py @ r_pp)

    # 2. Distribute spine twist, pitch (lean back/forward), and roll smoothly across spine_01..05
    spine_bones = [("spine_01", 0.14), ("spine_02", 0.20), ("spine_03", 0.24), ("spine_04", 0.24), ("spine_05", 0.18)]
    for sb, w in spine_bones:
        r_yaw = Matrix.Rotation(math.radians(spine_yaw_deg * w), 3, "Z")
        r_pitch = Matrix.Rotation(math.radians(spine_pitch_deg * w), 3, "X")
        r_roll = Matrix.Rotation(math.radians(spine_roll_deg * w), 3, "Y")
        apply_world_rot_delta(arm, sb, r_yaw @ r_pitch @ r_roll)

    # Keep head/neck level toward camera target even when torso twists or leans back
    apply_world_rot_delta(
        arm, "neck_01",
        Matrix.Rotation(math.radians(-spine_yaw_deg * 0.55), 3, "Z")
        @ Matrix.Rotation(math.radians(-spine_pitch_deg * 0.45), 3, "X"),
    )
    apply_world_rot_delta(
        arm, "head",
        Matrix.Rotation(math.radians(-spine_yaw_deg * 0.45), 3, "Z")
        @ Matrix.Rotation(math.radians(-spine_pitch_deg * 0.55), 3, "X"),
    )

    # 3. Subtle clavicle elevation/protraction so raised arms look athletic, not detached
    if abs(clavicle_r_lift_deg) > 1e-3:
        apply_world_rot_delta(arm, "clavicle_r", Matrix.Rotation(math.radians(-clavicle_r_lift_deg), 3, "Y"))
    if abs(clavicle_l_lift_deg) > 1e-3:
        apply_world_rot_delta(arm, "clavicle_l", Matrix.Rotation(math.radians(clavicle_l_lift_deg), 3, "Y"))

    # 4. Right Arm: compute exact hand_r world rotation & wrist position from sword grip + orientation
    r_hand_world = sword_hand_world_rot(blade_up_w, blade_edge_w, w_in_hand_rot_inv)
    # sword_grip_w = hand_pos_w + r_hand_world @ w_in_hand_pos_m => hand_pos_w = sword_grip_w - r_hand_world @ w_in_hand_pos_m
    r_wrist_w = sword_grip_w - (r_hand_world @ w_in_hand_pos_m)
    solve_two_bone_ik(arm, "upperarm_r", "lowerarm_r", "hand_r", r_wrist_w, r_elbow_pole_w, rest_cache)
    set_bone_world_rot(arm, "hand_r", r_hand_world)
    distribute_forearm_twist(arm, "r")

    # 5. Left Arm: natural free off-hand target + palm-inward loose ready orientation
    solve_two_bone_ik(arm, "upperarm_l", "lowerarm_l", "hand_l", l_hand_w, l_elbow_pole_w, rest_cache)
    # In rest pose on hand_l: bone +X points roughly wrist->fingers, +Z points roughly palm-outward/back
    # Build clean world rotation from rest hand_l frame
    hl_rest_rot = rest_cache["hand_l"]["rot_rest"]
    # Rest hand_l fingers point roughly along (+0.50, -0.62, -0.60) = +X of rest bone; thumb/up roughly +Z
    rest_f_dir = hl_rest_rot.col[0].normalized()
    rest_p_dir = hl_rest_rot.col[2].normalized()
    f_rest_hl = basis_from_dir_and_hint(rest_f_dir, rest_p_dir)
    f_new_hl = basis_from_dir_and_hint(l_hand_finger_w.normalized(), l_hand_palm_w.normalized())
    set_bone_world_rot(arm, "hand_l", (f_new_hl @ f_rest_hl.transposed()) @ hl_rest_rot)
    distribute_forearm_twist(arm, "l")

    # 6. Legs: squared-forward athletic stance + front kick on either leg
    solve_two_bone_ik(arm, "thigh_l", "calf_l", "foot_l", l_foot_w, l_knee_pole_w, rest_cache)
    l_foot_rot = Matrix.Rotation(math.radians(l_foot_pitch_deg), 3, "X") @ rest_cache["foot_l"]["rot_rest"]
    set_bone_world_rot(arm, "foot_l", l_foot_rot)

    solve_two_bone_ik(arm, "thigh_r", "calf_r", "foot_r", r_foot_w, r_knee_pole_w, rest_cache)
    r_foot_rot = Matrix.Rotation(math.radians(r_foot_pitch_deg), 3, "X") @ rest_cache["foot_r"]["rot_rest"]
    set_bone_world_rot(arm, "foot_r", r_foot_rot)

    # 7. Lock Hayden's approved finger poses last
    apply_finger_poses(arm, r_quats, l_quats)
    bpy.context.view_layer.update()


def key_all_bones(arm: bpy.types.Object, frame: int, prev_quats: dict | None = None):
    for pb in arm.pose.bones:
        q = pb.rotation_quaternion.normalized()
        if prev_quats is not None:
            pq = prev_quats.get(pb.name)
            if pq is not None and pq.dot(q) < 0.0:
                q = -q
            prev_quats[pb.name] = q.copy()
        pb.rotation_quaternion = q
        pb.keyframe_insert("rotation_quaternion", frame=frame)
        if pb.name in ("root", "pelvis"):
            pb.keyframe_insert("location", frame=frame)


def export_action_fbx(arm: bpy.types.Object, anim_name: str, f_start: int, f_end: int) -> Path:
    """Export baked action via the exact export_grip_pose_fbx.py Armature rename contract (Blender 5.2 slot-safe)."""
    src_act = arm.animation_data.action
    src_slot = getattr(arm.animation_data, "action_slot", None)
    dup = arm.copy()
    dup.data = arm.data.copy()
    dup.animation_data_clear()
    dup.name = "Armature"
    bpy.context.scene.collection.objects.link(dup)
    ad = dup.animation_data_create()
    ad.action = src_act
    if src_slot is not None and hasattr(ad, "action_slot"):
        ad.action_slot = src_slot

    scn = bpy.context.scene
    scn.render.fps = FPS
    scn.frame_start = f_start
    scn.frame_end = f_end
    scn.frame_set(f_start)
    bpy.context.view_layer.update()

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    out_fbx = OUT_DIR / f"{anim_name}.fbx"
    if out_fbx.exists():
        out_fbx.unlink()

    try:
        for o in bpy.context.view_layer.objects:
            o.select_set(False)
        dup.select_set(True)
        bpy.context.view_layer.objects.active = dup
        bpy.ops.export_scene.fbx(
            filepath=str(out_fbx),
            use_selection=True,
            object_types={"ARMATURE"},
            add_leaf_bones=False,
            primary_bone_axis="Y",
            secondary_bone_axis="X",
            bake_anim=True,
            bake_anim_use_all_actions=False,
            bake_anim_use_nla_strips=False,
            bake_anim_force_startend_keying=True,
            bake_anim_simplify_factor=0.0,
            apply_scale_options="FBX_SCALE_NONE",
            use_armature_deform_only=False,
        )
    finally:
        dup_data = dup.data
        bpy.data.objects.remove(dup, do_unlink=True)
        bpy.data.armatures.remove(dup_data)

    if not out_fbx.exists() or out_fbx.stat().st_size == 0:
        raise RuntimeError(f"FBX export failed: {out_fbx}")
    return out_fbx


# Shared Guard Idle baseline (used as exact start/end pose for L1 and Kick so clips blend seamlessly!)
def guard_idle_params(phase_rad: float = 0.0) -> dict:
    breath = math.sin(phase_rad)
    breath_lag = math.sin(phase_rad - 0.55)
    sway = math.sin(phase_rad * 0.5)

    # VT2-inspired natural 1H arming-sword guard (Round 2 visual polish):
    # Right gauntlet & crossguard sit comfortably in lower-right with natural bent elbow;
    # blade rises cleanly across right third with a gentle outward VT2 tilt, ZERO outward wrist twist.
    sword_grip = cam_to_world(
        right_m=0.23 + 0.005 * sway,
        fwd_m=0.40 + 0.004 * breath_lag,
        up_m=-0.20 + 0.008 * breath_lag,
    )
    blade_up = cam_dir_to_world(0.06 + 0.015 * sway, 0.30, 0.95)
    blade_edge = cam_dir_to_world(-0.48, 0.86, -0.18)
    r_elbow = cam_to_world(0.35, 0.06, -0.48)

    # Visible relaxed-ready free off-hand in lower-left chest guard:
    # Thumb/index ridge angled up-inward (natural martial guard fist, not flat knuckles-up).
    l_hand = cam_to_world(
        right_m=-0.22 - 0.004 * sway,
        fwd_m=0.39 + 0.004 * breath_lag,
        up_m=-0.21 + 0.007 * breath_lag,
    )
    l_elbow = cam_to_world(-0.36, 0.08, -0.48)

    return dict(
        pelvis_offset_w=Vector((0.0, 0.0, -0.03 + 0.004 * breath)),
        pelvis_yaw_deg=0.0,
        spine_yaw_deg=3.0 + 0.6 * sway,
        spine_pitch_deg=-3.0 + 0.8 * breath,
        spine_roll_deg=0.0,
        sword_grip_w=sword_grip,
        blade_up_w=blade_up,
        blade_edge_w=blade_edge,
        r_elbow_pole_w=r_elbow,
        l_hand_w=l_hand,
        l_hand_finger_w=cam_dir_to_world(0.45, 0.72, 0.52),
        l_hand_palm_w=cam_dir_to_world(0.15, -0.42, 0.89),
        l_elbow_pole_w=l_elbow,
        r_foot_w=Vector((-0.16, 0.03, 0.094)),
        r_knee_pole_w=Vector((-0.18, -0.45, 0.50)),
        r_foot_pitch_deg=0.0,
        l_foot_w=Vector((0.16, -0.05, 0.094)),
        l_knee_pole_w=Vector((0.18, -0.48, 0.50)),
        clavicle_r_lift_deg=3.5 + 0.8 * breath,
        clavicle_l_lift_deg=3.0 + 0.8 * breath,
    )


def author_guard_idle(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats) -> Path:
    n_frames = 60  # 2.00 s seamless loop at 30 fps
    act = bpy.data.actions.new("A_John_1P_GuardIdle")
    arm.animation_data_create().action = act
    for f in range(n_frames + 1):
        phase = 2.0 * math.pi * (f / float(n_frames))
        solve_frame_pose(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats, **guard_idle_params(phase))
        key_all_bones(arm, f)
    return export_action_fbx(arm, "A_John_1P_GuardIdle", 0, n_frames)


def author_light_slash_l1(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats) -> Path:
    """VT2 right-to-left diagonal light slash (0.60 s = 18 frames @ 30fps: 0..6 windup, 6..11 active, 11..18 recovery)."""
    n_frames = 18
    dur = n_frames / float(FPS)  # 0.60 s
    base = guard_idle_params(0.0)

    # Round 2 visual polish:
    # - Windup apex stays clearly INSIDE right viewport edge so player reads the cock-back cleanly.
    # - Active slash whips diagonally RIGHT ACROSS center crosshair at eye-chest height!
    # - Follow-through stays visible on lower-left before curving smoothly back to Guard Idle.
    grip_keys = [
        (0.00, base["sword_grip_w"]),
        (0.10, cam_to_world(0.27, 0.41, -0.08)),
        (0.20, cam_to_world(0.29, 0.43,  0.02)),   # Apex windup: high right, visible on screen!
        (0.26, cam_to_world(0.12, 0.52, -0.05)),   # Early active: accelerating into crosshair
        (0.31, cam_to_world(-0.08, 0.52, -0.13)),  # Mid active: flashing straight across center!
        (0.37, cam_to_world(-0.27, 0.45, -0.20)),  # End active: crisp low-left follow-through on screen
        (0.42, cam_to_world(-0.30, 0.42, -0.22)),  # Overshoot settle
        (0.51, cam_to_world(-0.02, 0.40, -0.22)),  # Smooth curved return
        (dur,  base["sword_grip_w"]),
    ]

    # Blade pointing vector (+Z of sword): cocks back-right, whips flat-diagonal through center, follows through mid-left
    blade_up_keys = [
        (0.00, base["blade_up_w"]),
        (0.10, cam_dir_to_world(0.22, 0.22, 0.95)),
        (0.20, cam_dir_to_world(0.38, 0.08, 0.92)),    # Readable upper-right cock-back inside frame!
        (0.26, cam_dir_to_world(0.16, 0.82, 0.54)),    # Tip whips forward-in
        (0.31, cam_dir_to_world(-0.56, 0.80, 0.20)),   # Gleaming diagonal arc right across crosshair!
        (0.37, cam_dir_to_world(-0.84, 0.50, -0.18)),  # Follow-through visibly slowing on left
        (0.42, cam_dir_to_world(-0.86, 0.40, -0.26)),  # Wrist follow-through overlap
        (0.51, cam_dir_to_world(-0.28, 0.58, 0.76)),   # Lifting cleanly back to right guard
        (dur,  base["blade_up_w"]),
    ]

    # Cutting edge (+X of sword) leads cleanly into the slash plane!
    blade_edge_keys = [
        (0.00, base["blade_edge_w"]),
        (0.20, cam_dir_to_world(-0.78, 0.52, -0.35)),  # Edge aimed down-left toward cut line
        (0.29, cam_dir_to_world(-0.82, 0.25, -0.50)),  # Edge leading diagonally down-left
        (0.37, cam_dir_to_world(-0.42, -0.45, -0.78)), # Edge follows through
        (0.50, cam_dir_to_world(-0.50, 0.75, -0.40)),
        (dur,  base["blade_edge_w"]),
    ]

    r_elbow_keys = [
        (0.00, base["r_elbow_pole_w"]),
        (0.20, cam_to_world(0.52, 0.08, -0.24)),   # Elbow lifts cleanly on right windup
        (0.31, cam_to_world(0.26, 0.18, -0.44)),   # Drives across body
        (0.38, cam_to_world(-0.10, 0.24, -0.54)),  # Follow-through
        (dur,  base["r_elbow_pole_w"]),
    ]

    # Free off-hand counter-rotates cleanly out of frame during slash and returns smoothly to ready
    l_hand_keys = [
        (0.00, base["l_hand_w"]),
        (0.18, cam_to_world(-0.34, 0.30, -0.32)),  # Pulls back-low out of slash lane
        (0.34, cam_to_world(-0.44, 0.16, -0.40)),  # Counter-balance back-left out of frame
        (0.46, cam_to_world(-0.35, 0.32, -0.32)),
        (dur,  base["l_hand_w"]),
    ]

    spine_yaw_keys = [(0.00, 3.0), (0.20, -16.0), (0.31, 12.0), (0.39, 17.0), (dur, 3.0)]
    spine_pitch_keys = [(0.00, -3.0), (0.20, 2.0), (0.31, -8.0), (0.40, -6.0), (dur, -3.0)]
    clav_r_keys = [(0.00, 4.0), (0.20, 14.0), (0.32, 6.0), (dur, 4.0)]

    act = bpy.data.actions.new("A_John_1P_LightSlash_L1")
    arm.animation_data_create().action = act
    for f in range(n_frames + 1):
        t = f / float(FPS)
        p = dict(base)
        p["sword_grip_w"] = hermite_vec(grip_keys, t)
        p["blade_up_w"] = hermite_vec(blade_up_keys, t).normalized()
        p["blade_edge_w"] = hermite_vec(blade_edge_keys, t).normalized()
        p["r_elbow_pole_w"] = hermite_vec(r_elbow_keys, t)
        p["l_hand_w"] = hermite_vec(l_hand_keys, t)
        p["spine_yaw_deg"] = hermite_scalar(spine_yaw_keys, t)
        p["spine_pitch_deg"] = hermite_scalar(spine_pitch_keys, t)
        p["clavicle_r_lift_deg"] = hermite_scalar(clav_r_keys, t)
        solve_frame_pose(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats, **p)
        key_all_bones(arm, f)
    return export_action_fbx(arm, "A_John_1P_LightSlash_L1", 0, n_frames)


def author_kick(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats) -> Path:
    """Committed front kick (0.67 s = 20 frames @ 30fps: 0..4 fast launch, 4..8 active boot extension, 8..20 committed recovery)."""
    n_frames = 20
    dur = n_frames / float(FPS)  # 0.667 s
    base = guard_idle_params(0.0)

    # Round 2 visual polish:
    # Right foot bursts cleanly UP into the lower-center of the 92 deg 1P viewport (z ~ 1.44m at y = -0.94m)
    # with toes flexed UP (-55 deg around X) so the leather boot sole visibly drives into the target's chest!
    r_foot_keys = [
        (0.00, base["r_foot_w"]),
        (0.08, Vector((-0.08, -0.30, 0.72))),      # Fast chamber (knee drives high!)
        (0.14, Vector((-0.02, -0.86, 1.34))),      # Active begins: boot bursts into lower-center 1P frame!
        (0.20, Vector((-0.01, -0.95, 1.44))),      # Peak extension: boot sole square in lower-center!
        (0.28, Vector((-0.02, -0.90, 1.38))),      # Committed hold ("comes out fast but lasts")
        (0.42, Vector((-0.09, -0.40, 0.66))),      # Retracting knee cleanly with gravity
        (0.55, Vector((-0.15, -0.02, 0.12))),      # Boot planting back down
        (dur,  base["r_foot_w"]),
    ]
    r_knee_keys = [
        (0.00, base["r_knee_pole_w"]),
        (0.08, Vector((-0.07, -0.58, 1.18))),
        (0.20, Vector((-0.03, -0.60, 1.48))),      # High knee drive
        (0.28, Vector((-0.04, -0.58, 1.42))),
        (0.42, Vector((-0.10, -0.50, 0.98))),
        (dur,  base["r_knee_pole_w"]),
    ]
    # Negative X pitch pulls toes UP so the heel/sole drives forward into chest!
    r_foot_pitch_keys = [
        (0.00, 0.0),
        (0.08, -20.0),
        (0.15, -58.0),   # Sole forward / toes flexed up!
        (0.28, -54.0),
        (0.44, -12.0),
        (dur,  0.0),
    ]

    # Pelvis shifts back & left over the planted left leg for authentic front-kick balance
    pelvis_keys = [
        (0.00, base["pelvis_offset_w"]),
        (0.14, Vector((0.05, 0.09, -0.05))),
        (0.24, Vector((0.06, 0.11, -0.06))),
        (0.45, Vector((0.03, 0.05, -0.04))),
        (dur,  base["pelvis_offset_w"]),
    ]
    # Lean torso back cleanly during kick extension
    spine_pitch_keys = [(0.00, -3.0), (0.14, 15.0), (0.24, 18.0), (0.44, 6.0), (dur, -3.0)]
    spine_yaw_keys = [(0.00, 3.0), (0.18, -10.0), (0.28, -9.0), (dur, 3.0)]

    # Arms brace naturally outward-down during kick so center view stays wide open for the boot
    grip_keys = [
        (0.00, base["sword_grip_w"]),
        (0.16, cam_to_world(0.32, 0.34, -0.25)),
        (0.28, cam_to_world(0.33, 0.33, -0.26)),
        (0.48, cam_to_world(0.27, 0.38, -0.22)),
        (dur,  base["sword_grip_w"]),
    ]
    l_hand_keys = [
        (0.00, base["l_hand_w"]),
        (0.16, cam_to_world(-0.33, 0.32, -0.26)),
        (0.28, cam_to_world(-0.34, 0.31, -0.27)),
        (dur,  base["l_hand_w"]),
    ]

    act = bpy.data.actions.new("A_John_1P_Kick")
    arm.animation_data_create().action = act
    for f in range(n_frames + 1):
        t = f / float(FPS)
        p = dict(base)
        p["pelvis_offset_w"] = hermite_vec(pelvis_keys, t)
        p["spine_pitch_deg"] = hermite_scalar(spine_pitch_keys, t)
        p["spine_yaw_deg"] = hermite_scalar(spine_yaw_keys, t)
        p["r_foot_w"] = hermite_vec(r_foot_keys, t)
        p["r_knee_pole_w"] = hermite_vec(r_knee_keys, t)
        p["r_foot_pitch_deg"] = hermite_scalar(r_foot_pitch_keys, t)
        p["sword_grip_w"] = hermite_vec(grip_keys, t)
        p["l_hand_w"] = hermite_vec(l_hand_keys, t)
        solve_frame_pose(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats, **p)
        key_all_bones(arm, f)
    return export_action_fbx(arm, "A_John_1P_Kick", 0, n_frames)


def main() -> int:
    bpy.ops.wm.open_mainfile(filepath=str(JOHN_BLEND))
    arm = bpy.data.objects["John_Body_root"]
    reset_armature(arm)
    rest_cache = build_rest_cache(arm)
    r_quats, l_quats = load_finger_poses()

    poses = json.loads(POSES_JSON.read_text(encoding="utf-8"))
    w_in_hand = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    # weapon_matrix_in_hand_space has 100x scale (because John_Body_root sits under 0.01 parent scale)
    w_rot = w_in_hand.to_3x3().normalized()
    w_rot_inv = w_rot.transposed()
    w_pos_m = w_in_hand.translation * 0.01

    outs = {}
    outs["idle"] = str(author_guard_idle(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats))
    outs["l1"] = str(author_light_slash_l1(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats))
    outs["kick"] = str(author_kick(arm, rest_cache, w_rot_inv, w_pos_m, r_quats, l_quats))
    print(json.dumps({"avenue": "A", "outputs": outs}, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
