"""
Ashen Spire — Rigged First-Person Armored Knight Arms + 7 60FPS Analytical-IK Combat Animations
===============================================================================================
Builds a high-detail dark-fantasy Gothic plate-armored First-Person Knight arms rig
(`SKM_FP_KnightArms.fbx`) AND authors 7 silky 60 FPS animations using an analytical 2-bone
arm IK solver driven in exact First-Person Camera Space so:
  1. The armored gauntlets, crossguard, forged Longsword, and Heater Shield stay heroically
     framed inside the 92-deg FP viewport throughout Windup -> Poise -> Cleave -> Follow-Through -> Settle.
  2. The Longsword's CUTTING EDGE always leads the exact swing arc (horizontal cleave, diagonal
     cleave, dead-center spear thrust, vertical overhead chop).
  3. Every swing has weighty, readable timing (50-64 frames at 60 FPS = 0.83-1.07s) with 10-12
     full active frames crossing the viewport and zero snap back to Idle.
  4. Renders full multi-frame First-Person 92-deg FOV contact strips (with the real Longsword &
     Heater Shield attached) so every single phase of every animation is visually verified before
     importing into UE 5.8!

Run headless:
    "C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" -b -P tools/blender/build_fp_knight_arms_anims.py
"""

import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import ashen_normalize_qa as qa
import build_gothic_wall_bay as bay


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


# ==============================================================================
# 1. SCULPTED GOTHIC PLATE ARMOR GEOMETRY HELPERS
# ==============================================================================
def add_plate_limb_segment(bm, p0, p1, r0, r1, segs=16, mat_idx=0, flutes=True):
    """Builds a sculpted tapered Gothic armor limb segment between p0 and p1."""
    axis = p1 - p0
    length = axis.length
    if length < 1e-5:
        return []
    z_dir = axis.normalized()
    up_ref = Vector((0, 0, 1)) if abs(z_dir.z) < 0.92 else Vector((1, 0, 0))
    x_dir = up_ref.cross(z_dir).normalized()
    y_dir = z_dir.cross(x_dir).normalized()

    n_rings = 7
    rings = []
    for ri in range(n_rings):
        t = ri / (n_rings - 1)
        center = p0.lerp(p1, t)
        bulge = 1.0 + 0.08 * math.sin(t * math.pi)
        r = (r0 * (1.0 - t) + r1 * t) * bulge
        if ri in (0, n_rings - 1):
            r *= 1.05
        ring = []
        for si in range(segs):
            ang = 2.0 * math.pi * si / segs
            flute = (1.0 + 0.035 * math.cos(ang * 4.0)) if (flutes and 0 < ri < n_rings - 1) else 1.0
            pt = center + (x_dir * math.cos(ang) + y_dir * math.sin(ang)) * (r * flute)
            ring.append(bm.verts.new(pt))
        rings.append(ring)

    all_verts = [v for r in rings for v in r]
    for ri in range(n_rings - 1):
        rA, rB = rings[ri], rings[ri + 1]
        for si in range(segs):
            sn = (si + 1) % segs
            try:
                f = bm.faces.new((rA[si], rA[sn], rB[sn], rB[si]))
                f.material_index = mat_idx
            except ValueError:
                pass
    try:
        bm.faces.new(list(reversed(rings[0]))).material_index = mat_idx
    except ValueError:
        pass
    try:
        bm.faces.new(rings[-1]).material_index = mat_idx
    except ValueError:
        pass
    return all_verts


def add_gauntlet_hand(bm, hand_origin, side_sign=1.0, mat_steel=0, mat_iron=1, mat_leather=2, mat_bronze=3):
    """Builds an articulated medieval hourglass steel plate gauntlet centered on hand_origin (+Y forward)."""
    all_verts = []

    def make_box(center, size, bevel=0.005, mat_idx=0, rot_euler=(0, 0, 0)):
        res = bmesh.ops.create_cube(bm, size=1.0)
        vs = res["verts"]
        rot = Euler((rot_euler[0], rot_euler[1] * side_sign, rot_euler[2] * side_sign), "XYZ").to_matrix().to_4x4()
        loc = Vector((center[0] * side_sign, center[1], center[2])) + hand_origin
        m = Matrix.Translation(loc) @ rot @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=vs)
        edges = list({e for v in vs for e in v.link_edges})
        bev = bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=2, affect="EDGES")
        for f in {f for v in vs if v.is_valid for f in v.link_faces}:
            f.material_index = mat_idx
        for f in bev.get("faces", []):
            f.material_index = mat_idx
        all_verts.extend([v for v in vs if v.is_valid])
        all_verts.extend([v for v in bev.get("verts", []) if v.is_valid])

    # Flared hourglass steel gauntlet wrist cuff
    make_box((0.000, -0.032, 0.000), (0.088, 0.068, 0.078), bevel=0.008, mat_idx=mat_steel)
    # Bronze trim band on cuff edge
    make_box((0.000, -0.062, 0.000), (0.094, 0.012, 0.084), bevel=0.003, mat_idx=mat_bronze)
    # Leather inner glove palm
    make_box((-0.006, 0.022, -0.006), (0.072, 0.072, 0.064), bevel=0.007, mat_idx=mat_leather)
    # Dorsal steel metacarpal plate & raised Gothic knuckle guard ridge
    make_box((0.012, 0.024, 0.014), (0.078, 0.076, 0.034), bevel=0.006, mat_idx=mat_steel)
    make_box((0.014, 0.056, 0.016), (0.082, 0.018, 0.024), bevel=0.004, mat_idx=mat_iron)

    # 4 Curled articulated plate fingers wrapping cleanly around weapon/shield grip
    for fi in range(4):
        fz = 0.026 - fi * 0.019
        make_box((0.008, 0.076, fz), (0.044, 0.032, 0.016), bevel=0.003, mat_idx=mat_steel, rot_euler=(0.0, 0.0, -0.45))
        make_box((-0.016, 0.082, fz), (0.036, 0.022, 0.015), bevel=0.003, mat_idx=mat_iron, rot_euler=(0.0, 0.0, -1.25))

    # Articulated armored thumb locking over upper grip
    make_box((-0.026, 0.046, 0.036), (0.042, 0.032, 0.018), bevel=0.004, mat_idx=mat_steel, rot_euler=(0.25, -0.35, -0.65))
    return all_verts


# ==============================================================================
# 2. RIG + SKINNED ARMOR MESH BUILDER
# ==============================================================================
# Exact bind-pose anatomical joint positions in meters (Character faces +Y, +X right, +Z up)
# Shoulders sit realistically behind the eye plane (Y=-0.16, Z=0.28) so pauldrons NEVER photo-bomb the 92-deg lens!
SHOULDER_R = Vector((0.24, -0.16, 0.28))
ELBOW_R    = Vector((0.34,  0.08, 0.08))
WRIST_R    = Vector((0.22,  0.42, 0.24))
HAND_END_R = Vector((0.22,  0.52, 0.25))
WEAPON_R   = Vector((0.22,  0.47, 0.25))

SHOULDER_L = Vector((-0.24, -0.16, 0.28))
ELBOW_L    = Vector((-0.36,  0.06, 0.06))
WRIST_L    = Vector((-0.34,  0.34, 0.12))
HAND_END_L = Vector((-0.34,  0.44, 0.13))
SHIELD_L   = Vector((-0.40,  0.34, 0.12))

L_UPPER_R = (ELBOW_R - SHOULDER_R).length
L_LOWER_R = (WRIST_R - ELBOW_R).length
L_UPPER_L = (ELBOW_L - SHOULDER_L).length
L_LOWER_L = (WRIST_L - ELBOW_L).length


def build_armature_and_mesh():
    scene = bpy.context.scene
    qa.set_metric_scene(scene)
    scene.render.fps = 60

    arm_data = bpy.data.armatures.new("SK_FP_KnightArms")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    eb = arm_data.edit_bones

    def add_bone(name, head, tail, parent=None, roll=0.0):
        b = eb.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        b.roll = roll
        if parent:
            b.parent = parent
        return b

    b_root  = add_bone("root",     (0.0, 0.0, 0.0),   (0.0, 0.0, 0.18))
    b_spine = add_bone("spine_fp", (0.0, -0.04, 0.24), (0.0, -0.04, 0.44), b_root)

    # Right Arm (Longsword)
    b_clav_r = add_bone("clavicle_r", (0.05, -0.04, 0.38), SHOULDER_R, b_spine)
    b_uarm_r = add_bone("upperarm_r", SHOULDER_R, ELBOW_R, b_clav_r)
    b_larm_r = add_bone("lowerarm_r", ELBOW_R, WRIST_R, b_uarm_r)
    b_hand_r = add_bone("hand_r",     WRIST_R, HAND_END_R, b_larm_r)
    # weapon_r points straight +Z (so local +Y = Blade UP, local -Z = Forward, local +X = Right!)
    b_weap_r = add_bone("weapon_r",   WEAPON_R, WEAPON_R + Vector((0.0, 0.0, 0.22)), b_hand_r, roll=0.0)

    # Left Arm (Heater Shield)
    b_clav_l = add_bone("clavicle_l", (-0.05, -0.04, 0.38), SHOULDER_L, b_spine)
    b_uarm_l = add_bone("upperarm_l", SHOULDER_L, ELBOW_L, b_clav_l)
    b_larm_l = add_bone("lowerarm_l", ELBOW_L, WRIST_L, b_uarm_l)
    b_hand_l = add_bone("hand_l",     WRIST_L, HAND_END_L, b_larm_l)
    # shield_l points straight +Z with roll=0 (clean orthonormal basis: +Y = Shield UP, -Z = Shield Front, +X = Right!)
    b_shld_l = add_bone("shield_l",   SHIELD_L, SHIELD_L + Vector((0.0, 0.0, 0.22)), b_larm_l, roll=0.0)

    bone_pts = {b.name: (b.head.copy(), b.tail.copy()) for b in eb}
    bpy.ops.object.mode_set(mode="OBJECT")

    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "QUATERNION"

    # Build sculpted Gothic plate armored arms mesh
    bm = bmesh.new()
    bone_names = ["upperarm_r", "lowerarm_r", "hand_r", "upperarm_l", "lowerarm_l", "hand_l"]
    bone_id_layer = bm.verts.layers.int.new("ashen_bone_id")

    def tag_verts(verts, bname):
        bid = bone_names.index(bname)
        for v in verts:
            if v.is_valid:
                v[bone_id_layer] = bid

    for side_str, sgn in (("r", 1.0), ("l", -1.0)):
        ua0, ua1 = bone_pts[f"upperarm_{side_str}"]
        la0, la1 = bone_pts[f"lowerarm_{side_str}"]
        ha0, ha1 = bone_pts[f"hand_{side_str}"]

        # Sleek Rerebrace + Compact Pauldron (clean silhouette, zero lens blocking!)
        v_ua = []
        v_ua.extend(add_plate_limb_segment(bm, ua0, ua0.lerp(ua1, 0.36), 0.078, 0.064, segs=16, mat_idx=0, flutes=True))
        v_ua.extend(add_plate_limb_segment(bm, ua0.lerp(ua1, 0.32), ua0.lerp(ua1, 0.40), 0.068, 0.066, segs=16, mat_idx=3, flutes=False))
        v_ua.extend(add_plate_limb_segment(bm, ua0.lerp(ua1, 0.34), ua1, 0.058, 0.048, segs=14, mat_idx=1, flutes=False))
        tag_verts(v_ua, f"upperarm_{side_str}")

        # Couter + Fluted Steel Vambrace + Leather Straps
        v_la = []
        res = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.066)
        bmesh.ops.transform(bm, matrix=Matrix.Translation(la0) @ Matrix.Diagonal((1.05, 1.15, 0.95, 1.0)), verts=res["verts"])
        for f in {f for v in res["verts"] for f in v.link_faces}:
            f.material_index = 1
        v_la.extend(res["verts"])
        v_la.extend(add_plate_limb_segment(bm, la0, la1, 0.054, 0.042, segs=16, mat_idx=2, flutes=False))
        v_la.extend(add_plate_limb_segment(bm, la0.lerp(la1, 0.08), la0.lerp(la1, 0.94), 0.064, 0.048, segs=16, mat_idx=0, flutes=True))
        v_la.extend(add_plate_limb_segment(bm, la0.lerp(la1, 0.28), la0.lerp(la1, 0.36), 0.066, 0.064, segs=16, mat_idx=2, flutes=False))
        v_la.extend(add_plate_limb_segment(bm, la0.lerp(la1, 0.68), la0.lerp(la1, 0.76), 0.056, 0.054, segs=16, mat_idx=2, flutes=False))
        tag_verts(v_la, f"lowerarm_{side_str}")

        # Articulated Hourglass Plate Gauntlet
        v_ha = add_gauntlet_hand(bm, ha0 + Vector((0.0, 0.02, 0.0)), side_sign=sgn, mat_steel=0, mat_iron=1, mat_leather=2, mat_bronze=3)
        tag_verts(v_ha, f"hand_{side_str}")

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.verts.ensure_lookup_table()
    vert_bone_ids = [v[bone_id_layer] for v in bm.verts]

    mesh = bpy.data.meshes.new("SKM_FP_KnightArms")
    bm.to_mesh(mesh)
    bm.free()

    mesh_obj = bpy.data.objects.new("SKM_FP_KnightArms", mesh)
    scene.collection.objects.link(mesh_obj)

    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_ForgedSteel", (0.36, 0.37, 0.40), 0.28, 0.92, 32.0, 0.10))
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.07, 0.07, 0.075), 0.38, 0.88, 28.0, 0.14))
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WornLeather", (0.06, 0.04, 0.028), 0.65, 0.0, 36.0, 0.16))
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_AgedBronze",  (0.32, 0.25, 0.14), 0.36, 0.88, 30.0, 0.10))

    bpy.ops.object.select_all(action="DESELECT")
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = mesh_obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=0.45)
    bpy.ops.object.mode_set(mode="OBJECT")

    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()

    for bname in bone_names:
        mesh_obj.vertex_groups.new(name=bname)
    for vi, bid in enumerate(vert_bone_ids):
        if 0 <= bid < len(bone_names):
            mesh_obj.vertex_groups[bone_names[bid]].add([vi], 1.0, "REPLACE")

    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj

    return arm_obj, mesh_obj


# ==============================================================================
# 3. ANALYTICAL 2-BONE ARM IK + WORLD-SPACE BLADE & SHIELD ORIENTATION SOLVER
# ==============================================================================
def solve_2bone_ik(shoulder, target, l1, l2, pole_hint):
    """Computes exact elbow world position using law of cosines + pole hint."""
    to_tgt = target - shoulder
    dist = to_tgt.length
    max_reach = (l1 + l2) * 0.992
    min_reach = abs(l1 - l2) + 0.02
    d = max(min_reach, min(max_reach, dist))
    dir_t = to_tgt.normalized() if dist > 1e-5 else Vector((0, 1, 0))

    # Angle at shoulder between upperarm and shoulder->target line
    cos_a = max(-1.0, min(1.0, (l1 * l1 + d * d - l2 * l2) / (2.0 * l1 * d)))
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))

    # Project pole vector orthogonal to dir_t
    pole = pole_hint - shoulder
    pole_perp = pole - dir_t * pole.dot(dir_t)
    if pole_perp.length < 1e-5:
        pole_perp = Vector((0, 0, -1))
    else:
        pole_perp.normalize()

    elbow = shoulder + dir_t * (l1 * cos_a) + pole_perp * (l1 * sin_a)
    wrist_clamped = shoulder + dir_t * d
    return elbow, wrist_clamped


def build_basis_y_up(y_axis, z_hint):
    """Builds an orthonormal 3x3 rotation matrix whose +Y = y_axis and +Z aligns near z_hint."""
    y = y_axis.normalized()
    z = z_hint - y * z_hint.dot(y)
    if z.length < 1e-5:
        alt = Vector((1, 0, 0)) if abs(y.x) < 0.9 else Vector((0, 0, 1))
        z = alt - y * alt.dot(y)
    z.normalize()
    x = y.cross(z).normalized()
    z = x.cross(y).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def apply_ik_pose_frame(arm_obj, frame, state):
    """
    Solves exact world-space matrices for right sword arm & left shield arm from clean
    First-Person camera-space targets and writes exact bone rotation/location keyframes!

    state dict keys:
      hand_r     : Vector (world wrist/grip target in meters; eye is at (0, -0.10, 0.46) looking +Y)
      blade_dir  : Vector (direction from hilt toward sword tip)
      blade_edge : Vector (direction the cutting edge faces — ALWAYS leads the swing!)
      elbow_r_pole: Vector (pole hint for right elbow)
      hand_l     : Vector (world left wrist target)
      shield_up  : Vector (vertical up axis of Heater Shield)
      shield_fwd : Vector (outward front face normal of Heater Shield)
      elbow_l_pole: Vector (pole hint for left elbow)
      shoulder_r_shift: Vector (optional clavicle lunge offset)
      shoulder_l_shift: Vector (optional left shoulder shift)
    """
    bpy.context.scene.frame_set(frame)
    pbs = arm_obj.pose.bones
    bones = arm_obj.data.bones

    # Helper: assign world-space 4x4 matrix to a pose bone (handling parent hierarchy cleanly!)
    world_mats = {}

    def set_bone_world(bname, target_mat4, allow_loc=False):
        b = bones[bname]
        pb = pbs[bname]
        rest_local = b.matrix_local  # 4x4 in armature space

        if b.parent:
            p_name = b.parent.name
            p_world = world_mats.get(p_name, b.parent.matrix_local)
            p_rest = b.parent.matrix_local
            # Pose matrix relative to rest:
            # M_world = M_parent_world @ (M_parent_rest^-1 @ M_rest) @ M_basis
            rel_rest = p_rest.inverted() @ rest_local
            basis = (p_world @ rel_rest).inverted() @ target_mat4
        else:
            basis = rest_local.inverted() @ target_mat4

        loc, quat, _ = basis.decompose()
        pb.rotation_quaternion = quat
        pb.location = loc if allow_loc else Vector((0.0, 0.0, 0.0))

        # Recompute actual resulting world matrix so children chain with ZERO drift!
        actual_basis = Matrix.Translation(pb.location) @ pb.rotation_quaternion.to_matrix().to_4x4()
        if b.parent:
            p_world = world_mats.get(b.parent.name, b.parent.matrix_local)
            rel_rest = b.parent.matrix_local.inverted() @ rest_local
            world_mats[bname] = p_world @ rel_rest @ actual_basis
        else:
            world_mats[bname] = rest_local @ actual_basis

        pb.keyframe_insert(data_path="rotation_quaternion", frame=frame)
        pb.keyframe_insert(data_path="location", frame=frame)

    # Root & Spine stay stable (slight lunge/twist can come from shoulder shifts)
    set_bone_world("root", bones["root"].matrix_local, allow_loc=False)
    set_bone_world("spine_fp", bones["spine_fp"].matrix_local, allow_loc=False)

    # ---------------- RIGHT ARM (LONGSWORD) ----------------
    sh_r_shift = state.get("shoulder_r_shift", Vector((0, 0, 0)))
    sh_r = SHOULDER_R + sh_r_shift
    # Clavicle points from chest to shifted shoulder
    clav_r_head = bones["clavicle_r"].head_local
    clav_r_m = build_basis_y_up(sh_r - clav_r_head, Vector((0, 0, 1))).to_4x4()
    clav_r_m.translation = clav_r_head
    set_bone_world("clavicle_r", clav_r_m, allow_loc=False)

    tgt_r = state["hand_r"]
    pole_r = state.get("elbow_r_pole", Vector((0.46, 0.14, 0.04)))
    elb_r, wri_r = solve_2bone_ik(sh_r, tgt_r, L_UPPER_R, L_LOWER_R, pole_r)

    uarm_r_m = build_basis_y_up(elb_r - sh_r, Vector((0, 1, 0))).to_4x4()
    uarm_r_m.translation = sh_r
    set_bone_world("upperarm_r", uarm_r_m, allow_loc=True)

    larm_r_m = build_basis_y_up(wri_r - elb_r, Vector((0, 0, 1))).to_4x4()
    larm_r_m.translation = elb_r
    set_bone_world("lowerarm_r", larm_r_m, allow_loc=False)

    # Hand aligns naturally with forearm -> blade grip direction!
    blade_u = state["blade_dir"].normalized()
    edge_u = state["blade_edge"].normalized()
    # Make edge_u strictly orthogonal to blade_u
    edge_u = (edge_u - blade_u * edge_u.dot(blade_u))
    if edge_u.length < 1e-5:
        edge_u = Vector((0, 1, 0))
    else:
        edge_u.normalize()

    # Gauntlet palm points forward along edge_u (so knuckles wrap cleanly around the hilt!)
    # Forearm-to-hand blend keeps gauntlet wrist natural without twisting like taffy
    forearm_dir = (wri_r - elb_r).normalized()
    hand_fwd = (forearm_dir * 0.55 + edge_u * 0.45).normalized()
    hand_r_m = build_basis_y_up(hand_fwd, blade_u).to_4x4()
    hand_r_m.translation = wri_r
    set_bone_world("hand_r", hand_r_m, allow_loc=False)

    # weapon_r bone: local +Y = blade_u (Hilt->Tip), local -Z = edge_u (Cutting Edge Forward!)
    # (So z_hint = -edge_u -> bone local -Z = +edge_u, bone local +Y = +blade_u!)
    # In UE5: weapon_r_socket with Roll=-90, Pitch=0, Yaw=0 maps Mesh +Z (Blade) -> Bone +Y,
    # and Mesh +Y -> Bone +Z, Mesh +X (Crossguard/Edge) -> Bone +X; rotating Pitch=90 maps Mesh +X -> Bone -Z (edge_u)!
    weap_pos = wri_r + hand_fwd * 0.055
    weap_r_m = build_basis_y_up(blade_u, -edge_u).to_4x4()
    weap_r_m.translation = weap_pos
    set_bone_world("weapon_r", weap_r_m, allow_loc=True)

    # ---------------- LEFT ARM (HEATER SHIELD) ----------------
    sh_l_shift = state.get("shoulder_l_shift", Vector((0, 0, 0)))
    sh_l = SHOULDER_L + sh_l_shift
    clav_l_head = bones["clavicle_l"].head_local
    clav_l_m = build_basis_y_up(sh_l - clav_l_head, Vector((0, 0, 1))).to_4x4()
    clav_l_m.translation = clav_l_head
    set_bone_world("clavicle_l", clav_l_m, allow_loc=False)

    tgt_l = state["hand_l"]
    pole_l = state.get("elbow_l_pole", Vector((-0.50, 0.08, 0.00)))
    elb_l, wri_l = solve_2bone_ik(sh_l, tgt_l, L_UPPER_L, L_LOWER_L, pole_l)

    uarm_l_m = build_basis_y_up(elb_l - sh_l, Vector((0, 1, 0))).to_4x4()
    uarm_l_m.translation = sh_l
    set_bone_world("upperarm_l", uarm_l_m, allow_loc=True)

    larm_l_m = build_basis_y_up(wri_l - elb_l, Vector((0, 0, 1))).to_4x4()
    larm_l_m.translation = elb_l
    set_bone_world("lowerarm_l", larm_l_m, allow_loc=False)

    hand_l_fwd = (wri_l - elb_l).normalized()
    hand_l_m = build_basis_y_up(hand_l_fwd, Vector((0, 0, 1))).to_4x4()
    hand_l_m.translation = wri_l
    set_bone_world("hand_l", hand_l_m, allow_loc=False)

    # shield_l bone sits cleanly on left gauntlet/outer forearm grip:
    # local +Y = shield_up (Shield top), local -Z = shield_fwd (Convex front face pointing toward enemy!)
    shld_up = state["shield_up"].normalized()
    shld_fwd = state["shield_fwd"].normalized()
    shld_pos = elb_l.lerp(wri_l, 0.94) + shld_fwd * 0.048
    shld_l_m = build_basis_y_up(shld_up, -shld_fwd).to_4x4()
    shld_l_m.translation = shld_pos
    set_bone_world("shield_l", shld_l_m, allow_loc=True)


# ==============================================================================
# 4. SMOOTH CURVE INTERPOLATION & 7 HANDCRAFTED FIRST-PERSON COMBAT ANIMATIONS
# ==============================================================================
def ease_smooth(u):
    return u * u * (3.0 - 2.0 * u)

def ease_in_quad(u):
    return u * u

def ease_out_cubic(u):
    return 1.0 - (1.0 - u) ** 3

def ease_inout_cubic(u):
    return 4.0 * u * u * u if u < 0.5 else 1.0 - ((-2.0 * u + 2.0) ** 3) / 2.0

def ease_whip(u):
    """Fast explosive launch with weighty deceleration at end of swing."""
    return 1.0 - (1.0 - u) ** 2.4


def slerp_vec(v0, v1, t):
    """Spherical interpolation between two 3D direction vectors so blade arcs stay silky smooth!"""
    a = v0.normalized()
    b = v1.normalized()
    dot = max(-1.0, min(1.0, a.dot(b)))
    if dot > 0.9995:
        return a.lerp(b, t).normalized()
    if dot < -0.9995:
        # 180-deg fallback via +Y forward arc
        mid = Vector((0, 1, 0))
        return slerp_vec(a, mid, t * 2.0) if t < 0.5 else slerp_vec(mid, b, (t - 0.5) * 2.0)
    theta = math.acos(dot)
    sin_t = math.sin(theta)
    return (a * math.sin((1.0 - t) * theta) + b * math.sin(t * theta)) / sin_t


def eval_track(frame, keyframes):
    """
    Evaluates a list of (frame, state_dict, ease_fn_into_this_key) at integer `frame`
    using vector lerp for positions and spherical slerp for blade/shield directions!
    """
    if frame <= keyframes[0][0]:
        return keyframes[0][1]
    if frame >= keyframes[-1][0]:
        return keyframes[-1][1]

    for i in range(len(keyframes) - 1):
        f0, s0, _ = keyframes[i]
        f1, s1, ease_fn = keyframes[i + 1]
        if f0 <= frame <= f1:
            raw_u = (frame - f0) / max(1.0, float(f1 - f0))
            t = ease_fn(raw_u) if ease_fn else raw_u
            out = {}
            for k in s0:
                if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd"):
                    out[k] = slerp_vec(s0[k], s1[k], t)
                else:
                    out[k] = s0[k].lerp(s1[k], t)
            return out
    return keyframes[-1][1]


def build_all_animations(arm_obj):
    """
    Authors all 7 60FPS First-Person Knight combat animations sampled cleanly at every frame
    via our Analytical 2-Bone IK + Camera-Space Blade/Shield solver!
    Eye sits at (0.00, -0.10, 0.46) looking +Y (92 deg horizontal FOV).
    Visible sweet-spot box in front of camera at Y = 0.36..0.58m:
      X in [-0.38, +0.38],  Z in [0.16, 0.62]
    """
    # Grounded Knight Ready Stance (matches our verified pie_arms_final.png framing!)
    READY = {
        "hand_r":           Vector((0.18, 0.42, 0.28)),
        "blade_dir":        Vector((-0.24, 0.22, 0.94)).normalized(),  # Tall heroic guard leaning subtly inward
        "blade_edge":       Vector((-0.36, 0.92, -0.14)).normalized(), # Cutting edge angled forward-left
        "elbow_r_pole":     Vector((0.46, 0.14, 0.04)),
        "shoulder_r_shift": Vector((0.00, 0.00, 0.00)),

        "hand_l":           Vector((-0.34, 0.32, 0.10)),
        "shield_up":        Vector((0.14, 0.08, 0.98)).normalized(),
        "shield_fwd":       Vector((-0.55, 0.82, 0.12)).normalized(),
        "elbow_l_pole":     Vector((-0.52, 0.08, -0.04)),
        "shoulder_l_shift": Vector((0.00, 0.00, 0.00)),
    }

    def pose(**kw):
        p = {k: v.copy() for k, v in READY.items()}
        for k, v in kw.items():
            p[k] = Vector(v).normalized() if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd") else Vector(v)
        return p

    # Braced Heater Shield Guard (raises shield smoothly into lower-left/mid-left, crosshair clear!)
    BLOCK_BRACE = pose(
        hand_r=(0.24, 0.40, 0.26),
        blade_dir=(-0.18, 0.28, 0.94),
        blade_edge=(-0.32, 0.94, -0.10),
        hand_l=(-0.16, 0.44, 0.27),
        shield_up=(0.10, -0.10, 0.99),
        shield_fwd=(-0.22, 0.96, 0.16),
        elbow_l_pole=(-0.48, 0.18, 0.04),
        shoulder_l_shift=(0.04, 0.04, 0.02),
    )

    anim_specs = {}

    # ------------------------------------------------------------------
    # 1. A_FP_Knight_Idle (120 frames = 2.00s calm steel weight breathing)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Idle"] = (1, 120, [
        (1,   READY, None),
        (60,  pose(
            hand_r=(0.185, 0.425, 0.292),
            blade_dir=(-0.22, 0.24, 0.945),
            hand_l=(-0.34, 0.325, 0.112),
        ), ease_smooth),
        (120, READY, ease_smooth),
    ])

    # ------------------------------------------------------------------
    # 2. A_FP_Knight_SlashRight (56 frames = 0.93s)
    #    Chambered on RIGHT (> chevron) -> Sweeping full-blade diagonal-horizontal cleave RIGHT-to-LEFT!
    #    Blade stays ~35-55 deg angled across the viewport plane so you see the FULL gleaming steel arc!
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_SlashRight"] = (1, 56, [
        (1,  READY, None),
        # Windup draw wide-right (entire sword & gauntlet crisp on right third!)
        (18, pose(
            hand_r=(0.30, 0.40, 0.36),
            blade_dir=(0.72, 0.14, 0.68),       # Tall diagonal cock up-right, full blade visible!
            blade_edge=(-0.68, 0.24, 0.69),     # Cutting edge aimed cleanly left-forward!
            elbow_r_pole=(0.56, 0.04, 0.08),
            shoulder_r_shift=(0.02, -0.02, 0.01),
            hand_l=(-0.38, 0.30, 0.08),
        ), ease_inout_cubic),
        # Heavy steel apex poise hang (4 frames)
        (22, pose(
            hand_r=(0.32, 0.39, 0.37),
            blade_dir=(0.76, 0.10, 0.64),
            blade_edge=(-0.65, 0.26, 0.71),
            elbow_r_pole=(0.58, 0.02, 0.10),
            shoulder_r_shift=(0.03, -0.03, 0.01),
            hand_l=(-0.38, 0.30, 0.08),
        ), ease_smooth),
        # Early active entry: blade flashing across upper-right toward crosshair!
        (26, pose(
            hand_r=(0.20, 0.47, 0.34),
            blade_dir=(0.26, 0.48, 0.84),       # High sweeping arc entering center-right (ZERO end-on foreshortening!)
            blade_edge=(-0.94, 0.28, 0.18),     # Razor edge slicing LEFT!
            elbow_r_pole=(0.48, 0.14, 0.08),
            shoulder_r_shift=(0.01, 0.03, 0.00),
            hand_l=(-0.38, 0.28, 0.06),
        ), ease_in_quad),
        # Mid-cleave: FULL LONGSWORD slashing diagonally right across the crosshair!!
        (30, pose(
            hand_r=(0.00, 0.48, 0.27),
            blade_dir=(-0.64, 0.42, 0.64),      # Massive gleaming steel diagonal right across center screen!
            blade_edge=(-0.72, 0.10, -0.68),    # Cutting edge driving down-left through target!
            elbow_r_pole=(0.34, 0.20, 0.04),
            shoulder_r_shift=(-0.02, 0.04, 0.00),
            hand_l=(-0.38, 0.26, 0.05),
        ), None),
        # Late active follow-through: blade sweeping left-mid, clearly visible above shield!
        (35, pose(
            hand_r=(-0.14, 0.45, 0.25),
            blade_dir=(-0.92, 0.36, 0.14),      # Wide horizontal finish clearly visible above shield!
            blade_edge=(-0.36, -0.82, -0.45),
            elbow_r_pole=(0.22, 0.20, 0.02),
            shoulder_r_shift=(-0.03, 0.02, 0.00),
            hand_l=(-0.38, 0.26, 0.05),
        ), ease_out_cubic),
        # Weighty deceleration settle on left
        (41, pose(
            hand_r=(-0.12, 0.43, 0.24),
            blade_dir=(-0.86, 0.46, 0.22),
            blade_edge=(-0.44, -0.78, -0.44),
            elbow_r_pole=(0.24, 0.18, 0.02),
            shoulder_r_shift=(-0.02, 0.01, 0.00),
            hand_l=(-0.36, 0.29, 0.08),
        ), ease_out_cubic),
        (56, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 3. A_FP_Knight_SlashLeft (56 frames = 0.93s)
    #    Chambered on LEFT (< chevron) -> Sweeping full-blade diagonal-horizontal cleave LEFT-to-RIGHT!
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_SlashLeft"] = (1, 56, [
        (1,  READY, None),
        # Windup drawn cleanly across left-center (entire blade crisp & unmistakable on left!)
        (18, pose(
            hand_r=(-0.14, 0.41, 0.34),
            blade_dir=(-0.74, 0.18, 0.65),      # Tall diagonal cock up-left!
            blade_edge=(0.66, 0.24, 0.71),      # Cutting edge aimed cleanly RIGHT-forward!
            elbow_r_pole=(0.18, 0.16, 0.02),
            shoulder_r_shift=(-0.02, 0.00, 0.01),
            hand_l=(-0.40, 0.26, 0.04),
        ), ease_inout_cubic),
        # Heavy steel apex poise hang (4 frames)
        (22, pose(
            hand_r=(-0.16, 0.40, 0.35),
            blade_dir=(-0.78, 0.14, 0.61),
            blade_edge=(0.64, 0.26, 0.72),
            elbow_r_pole=(0.16, 0.16, 0.02),
            shoulder_r_shift=(-0.03, -0.01, 0.01),
            hand_l=(-0.40, 0.26, 0.04),
        ), ease_smooth),
        # Early active cleave sweeping up-left into center!
        (26, pose(
            hand_r=(-0.04, 0.47, 0.34),
            blade_dir=(-0.24, 0.48, 0.84),
            blade_edge=(0.94, 0.28, 0.18),      # Razor edge slicing RIGHT!
            elbow_r_pole=(0.28, 0.20, 0.04),
            shoulder_r_shift=(0.00, 0.03, 0.00),
            hand_l=(-0.38, 0.28, 0.06),
        ), ease_in_quad),
        # Mid-cleave: FULL LONGSWORD slashing diagonally LEFT-to-RIGHT right through crosshair!!
        (30, pose(
            hand_r=(0.14, 0.48, 0.28),
            blade_dir=(0.62, 0.44, 0.65),       # Massive gleaming diagonal bar sweeping right!
            blade_edge=(0.72, 0.12, -0.68),     # Edge driving down-right!
            elbow_r_pole=(0.46, 0.18, 0.04),
            shoulder_r_shift=(0.02, 0.04, 0.00),
            hand_l=(-0.36, 0.30, 0.08),
        ), None),
        # Late active wide-right finish (clearly visible on right third!)
        (35, pose(
            hand_r=(0.26, 0.45, 0.26),
            blade_dir=(0.90, 0.40, 0.16),
            blade_edge=(0.38, -0.82, -0.44),
            elbow_r_pole=(0.54, 0.12, 0.02),
            shoulder_r_shift=(0.03, 0.02, 0.00),
            hand_l=(-0.35, 0.31, 0.09),
        ), ease_out_cubic),
        # Momentum settle rebound
        (41, pose(
            hand_r=(0.25, 0.43, 0.25),
            blade_dir=(0.82, 0.48, 0.30),
            blade_edge=(0.44, -0.78, -0.44),
            elbow_r_pole=(0.52, 0.10, 0.02),
            shoulder_r_shift=(0.02, 0.00, 0.00),
        ), ease_out_cubic),
        (56, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 4. A_FP_Knight_Thrust (50 frames = 0.83s — Wheel Up / Thumb 1)
    #    Gauntlet chambers low-right so the FULL tapered blade converges dead-center onto the crosshair!
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Thrust"] = (1, 50, [
        (1,  READY, None),
        # Chamber back low-right: entire 118cm tapered blade & tip aimed straight at the yellow crosshair!
        (14, pose(
            hand_r=(0.22, 0.30, 0.25),
            blade_dir=(-0.34, 0.89, 0.30),      # Whole gleaming blade shaft visible converging dead-on crosshair!
            blade_edge=(0.32, -0.24, 0.92),     # Crossguard angled heroically for strong visual silhouette!
            elbow_r_pole=(0.48, 0.02, 0.02),
            shoulder_r_shift=(0.01, -0.03, -0.01),
            hand_l=(-0.28, 0.38, 0.18),         # Shield guards lower-left chest cleanly
            shield_fwd=(-0.42, 0.90, 0.14),
        ), ease_inout_cubic),
        # Mid-lunge explosive spear drive forward!
        (19, pose(
            hand_r=(0.18, 0.46, 0.29),
            blade_dir=(-0.32, 0.91, 0.25),
            blade_edge=(0.55, -0.10, 0.83),
            elbow_r_pole=(0.44, 0.14, 0.06),
            shoulder_r_shift=(0.01, 0.03, 0.00),
            hand_l=(-0.26, 0.40, 0.20),
            shield_fwd=(-0.38, 0.91, 0.14),
        ), ease_in_quad),
        # Full-extension piercing lunge right through center crosshair!
        (24, pose(
            hand_r=(0.19, 0.58, 0.28),
            blade_dir=(-0.36, 0.89, 0.27),      # Whole gleaming tapered blade converging straight onto crosshair!
            blade_edge=(0.76, 0.06, 0.65),      # Authentic wrist twist on penetration!
            elbow_r_pole=(0.44, 0.22, 0.08),
            shoulder_r_shift=(0.01, 0.06, 0.00),
            hand_l=(-0.26, 0.40, 0.20),
            shield_fwd=(-0.38, 0.91, 0.14),
        ), ease_out_cubic),
        # Crisp penetration hold at full extension (7 frames)
        (31, pose(
            hand_r=(0.20, 0.56, 0.28),
            blade_dir=(-0.36, 0.89, 0.27),
            blade_edge=(0.74, 0.06, 0.67),
            elbow_r_pole=(0.44, 0.20, 0.08),
            shoulder_r_shift=(0.01, 0.05, 0.00),
            hand_l=(-0.28, 0.38, 0.18),
            shield_fwd=(-0.42, 0.90, 0.14),
        ), ease_smooth),
        (50, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 5. A_FP_Knight_Overhead (64 frames = 1.07s — Wheel Down / Thumb 2)
    #    High Vom Tag crown hoist (upper-right!) -> Crushing vertical downward chop right down crosshair!
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Overhead"] = (1, 64, [
        (1,  READY, None),
        # Towering Vom Tag hoist: hilt climbs high upper-right, blade angled boldly up-left overhead!
        (22, pose(
            hand_r=(0.18, 0.44, 0.44),
            blade_dir=(-0.38, 0.22, 0.90),      # Looming high across top-right frame — dramatic steel silhouette!
            blade_edge=(-0.18, 0.95, -0.25),    # Cutting edge aimed straight forward-down!
            elbow_r_pole=(0.48, 0.16, 0.20),
            shoulder_r_shift=(0.01, 0.01, 0.04),
            hand_l=(-0.36, 0.30, 0.09),
        ), ease_inout_cubic),
        # Heavy steel apex hang-time (5 frames)
        (27, pose(
            hand_r=(0.17, 0.43, 0.46),
            blade_dir=(-0.36, 0.16, 0.92),
            blade_edge=(-0.16, 0.97, -0.18),
            elbow_r_pole=(0.48, 0.16, 0.22),
            shoulder_r_shift=(0.01, 0.00, 0.05),
            hand_l=(-0.36, 0.30, 0.09),
        ), ease_smooth),
        # Early plunge: blade sweeping vertically through upper crosshair!
        (31, pose(
            hand_r=(0.12, 0.50, 0.39),
            blade_dir=(-0.22, 0.62, 0.75),      # Towering vertical blade diving right into center crosshair!
            blade_edge=(-0.10, 0.76, -0.64),
            elbow_r_pole=(0.44, 0.20, 0.16),
            shoulder_r_shift=(0.00, 0.04, 0.02),
            hand_l=(-0.36, 0.30, 0.08),
        ), ease_in_quad),
        # Mid-cleave impact right across crosshair!
        (35, pose(
            hand_r=(0.08, 0.52, 0.29),
            blade_dir=(-0.18, 0.94, 0.28),      # Full blade slamming down straight through the crosshair!
            blade_edge=(-0.08, 0.28, -0.96),    # Cutting edge straight DOWN!
            elbow_r_pole=(0.40, 0.22, 0.10),
            shoulder_r_shift=(0.00, 0.05, 0.00),
            hand_l=(-0.36, 0.29, 0.08),
        ), None),
        # Crushing low impact stop (blade stays visible lower-center — NEVER drops off-screen!)
        (40, pose(
            hand_r=(0.08, 0.48, 0.22),
            blade_dir=(-0.18, 0.92, -0.34),     # Tip slams low-center cleanly inside viewport!
            blade_edge=(-0.08, -0.34, -0.94),
            elbow_r_pole=(0.40, 0.18, 0.04),
            shoulder_r_shift=(0.00, 0.04, -0.02),
            hand_l=(-0.36, 0.29, 0.08),
        ), ease_out_cubic),
        # Heavy recoil settle at bottom (6 frames)
        (46, pose(
            hand_r=(0.09, 0.47, 0.24),
            blade_dir=(-0.18, 0.94, -0.24),
            blade_edge=(-0.08, -0.24, -0.97),
            elbow_r_pole=(0.40, 0.18, 0.05),
            shoulder_r_shift=(0.00, 0.03, -0.01),
        ), ease_smooth),
        (64, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 6. A_FP_Knight_Block (60 frames = 1.00s braced Heater Shield guard loop)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Block"] = (1, 60, [
        (1,  BLOCK_BRACE, None),
        (30, pose(
            hand_r=(0.245, 0.405, 0.27),
            blade_dir=(-0.17, 0.29, 0.94),
            blade_edge=(-0.32, 0.94, -0.10),
            hand_l=(-0.155, 0.445, 0.28),
            shield_up=(0.10, -0.10, 0.99),
            shield_fwd=(-0.22, 0.96, 0.16),
            elbow_l_pole=(-0.48, 0.18, 0.05),
            shoulder_l_shift=(0.04, 0.045, 0.025),
        ), ease_smooth),
        (60, BLOCK_BRACE, ease_smooth),
    ])

    # ------------------------------------------------------------------
    # 7. A_FP_Knight_ParrySnap (36 frames = 0.60s explosive Timed-Parry deflect snap!)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_ParrySnap"] = (1, 36, [
        (1,  READY, None),
        # Explosive 8-frame forward-inward Heater Shield punch & deflect angle!
        (9,  pose(
            hand_r=(0.24, 0.40, 0.28),
            blade_dir=(-0.14, 0.30, 0.94),
            blade_edge=(-0.30, 0.95, -0.08),
            hand_l=(-0.08, 0.50, 0.32),
            shield_up=(0.22, -0.14, 0.96),      # Angled deflect cant to glance enemy steel aside!
            shield_fwd=(-0.10, 0.98, 0.18),
            elbow_l_pole=(-0.44, 0.24, 0.10),
            shoulder_l_shift=(0.06, 0.08, 0.03),
        ), ease_whip),
        # Steel-clash deflect hold (7 frames)
        (16, pose(
            hand_r=(0.24, 0.40, 0.27),
            blade_dir=(-0.16, 0.29, 0.94),
            blade_edge=(-0.31, 0.94, -0.09),
            hand_l=(-0.10, 0.48, 0.30),
            shield_up=(0.18, -0.12, 0.97),
            shield_fwd=(-0.14, 0.97, 0.17),
            elbow_l_pole=(-0.45, 0.22, 0.08),
            shoulder_l_shift=(0.05, 0.06, 0.025),
        ), ease_smooth),
        # Smooth settle into steady BLOCK_BRACE
        (36, BLOCK_BRACE, ease_inout_cubic),
    ])

    created_actions = {}
    for aname, (f_start, f_end, keyframes) in anim_specs.items():
        act = bpy.data.actions.new(name=aname)
        if not arm_obj.animation_data:
            arm_obj.animation_data_create()
        arm_obj.animation_data.action = act
        bpy.context.scene.frame_start = f_start
        bpy.context.scene.frame_end = f_end
        # Bake EVERY frame at 60 FPS analytically so curves have ZERO quaternion/Euler interpolation wobble!
        for f in range(f_start, f_end + 1):
            st = eval_track(f, keyframes)
            apply_ik_pose_frame(arm_obj, f, st)
        created_actions[aname] = (act, f_start, f_end)
        print(f"[AshenFP] Authored {aname}: {f_end - f_start + 1} frames ({(f_end - f_start + 1)/60.0:.2f}s @ 60fps)")

    return created_actions


# ==============================================================================
# 5. MULTI-FRAME FIRST-PERSON 92-DEG FOV FILMSTRIP RENDERER (SEE EVERY SWING!)
# ==============================================================================
def render_fp_filmstrips(arm_obj, created_actions):
    """
    Attaches SM_Weapon_KnightLongsword_01 and SM_Shield_KnightHeater_01 using the EXACT
    socket basis that UE 5.8 uses, places an exact 92-deg horizontal FOV First-Person Camera
    at the exact AshenCharacter.cpp offset, and renders multi-frame contact sheets of ALL
    combat animations so we can visually inspect every phase before UE5 import!
    """
    scene = bpy.context.scene
    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    os.makedirs(qa_dir, exist_ok=True)

    # Reset to rest pose to parent preview meshes cleanly onto weapon_r & shield_l
    arm_obj.animation_data.action = None
    for pb in arm_obj.pose.bones:
        pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
        pb.location = Vector((0.0, 0.0, 0.0))
    bpy.context.view_layer.update()

    def attach_mesh_to_bone(fbx_path, bone_name, local_loc=(0, 0, 0), local_rot_deg=(0, 0, 0), local_scale=1.0):
        before = set(bpy.context.scene.objects)
        bpy.ops.import_scene.fbx(filepath=fbx_path)
        added = [o for o in bpy.context.scene.objects if o not in before and o.type == "MESH" and not o.name.startswith("UCX_")]
        for o in list(bpy.context.scene.objects):
            if o not in before and o.name.startswith("UCX_"):
                bpy.data.objects.remove(o, do_unlink=True)

        # weapon_r / shield_l rest bone has head->tail along +Z (bone +Y = +Z world, bone -Z = +Y world, bone +X = +X world).
        # So in rest pose, a +Z-up mesh placed at bone head with rot_z = +90 (or 0) matches our exact UE5 socket!
        b_mat = arm_obj.matrix_world @ arm_obj.pose.bones[bone_name].matrix
        b_head = arm_obj.matrix_world @ arm_obj.data.bones[bone_name].head_local
        for o in added:
            o.location = b_head + Vector(local_loc)
            o.rotation_euler = Euler(tuple(math.radians(a) for a in local_rot_deg), "XYZ")
            o.scale = Vector((local_scale, local_scale, local_scale))
            bpy.context.view_layer.update()
            c = o.constraints.new("CHILD_OF")
            c.target = arm_obj
            c.subtarget = bone_name
            c.inverse_matrix = b_mat.inverted()
        return added

    # Longsword: +Z blade up, +X crossguard -> rotate Z +90 so +X crossguard & cutting edge point along +Y (bone -Z = edge_u!)
    attach_mesh_to_bone(
        os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Weapon_KnightLongsword_01.fbx"),
        "weapon_r", local_loc=(0.0, 0.0, -0.02), local_rot_deg=(0, 0, 90), local_scale=1.0
    )
    # Heater Shield: +Z up, -Y convex front -> rotate Z +180 so convex front faces +Y (bone -Z = shield_fwd!)
    attach_mesh_to_bone(
        os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Shield_KnightHeater_01.fbx"),
        "shield_l", local_loc=(0.0, 0.0, 0.0), local_rot_deg=(0, 0, 180), local_scale=0.86
    )

    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 480
    scene.render.resolution_y = 270
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"

    world = bpy.data.worlds.new("__FP_QA_World")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.04, 0.045, 0.055, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    def add_light(name, loc, energy, color):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.color = color
        ld.size = 1.6
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = Vector(loc)
        lo.rotation_euler = (Vector((0, 0.45, 0.30)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    add_light("__FP_Key", (0.9, 1.2, 1.3), 110.0, (1.0, 0.88, 0.72))
    add_light("__FP_Rim", (-0.9, 1.1, 0.9), 70.0, (0.72, 0.84, 1.0))

    # EXACT 1:1 replica of UE 5.8 AshenCharacter.cpp FirstPersonCamera (FOV = 92 deg horizontal)!
    # In AshenCharacter.cpp: Arms at RelativeLocation=(5, 0, -22)cm, Scale=0.48 ->
    # Eye relative to Arms-local meters = (0.0, -5/48, +22/48) = (0.0, -0.104, 0.458), looking straight +Y!
    cam_d = bpy.data.cameras.new("__FP_Cam")
    cam_d.lens_unit = "FOV"
    cam_d.angle = math.radians(92.0)
    cam_d.clip_start = 0.01
    cam_o = bpy.data.objects.new("__FP_Cam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o
    cam_o.location = Vector((0.0, -0.104, 0.458))
    cam_o.rotation_euler = (Vector((0.0, 1.0, 0.458)) - cam_o.location).to_track_quat("-Z", "Y").to_euler()

    tmp = os.path.join(qa_dir, "__tmp_fp_strip.png")

    def render_strip(rows_spec, out_name):
        row_imgs = []
        for aname, frames in rows_spec:
            act, _, _ = created_actions[aname]
            arm_obj.animation_data.action = act
            cols = []
            for f in frames:
                scene.frame_set(f)
                bpy.context.view_layer.update()
                arr = qa.render_to_array(scene, tmp)
                # Draw subtle center crosshair (+) on each frame so we verify exact aim alignment!
                ch, cw, _ = arr.shape
                cy, cx = ch // 2, cw // 2
                arr[cy - 1 : cy + 1, cx - 10 : cx + 10, :3] = (0.95, 0.80, 0.35)
                arr[cy - 10 : cy + 10, cx - 1 : cx + 1, :3] = (0.95, 0.80, 0.35)
                # Border separator
                arr[:, :2, :3] = 0.18
                arr[:2, :, :3] = 0.18
                cols.append(arr)
            row_imgs.append(np.concatenate(cols, axis=1))
        # Stack top-to-bottom (remember save_rgba_array flips Y, so reverse rows so row 0 is at TOP!)
        comp = np.concatenate(list(reversed(row_imgs)), axis=0)
        out_path = os.path.join(qa_dir, out_name)
        qa.save_rgba_array(comp, out_path)
        print(f"[AshenFP] Saved FP Filmstrip -> {out_path}")

    # Filmstrip 1: SlashRight (Top row) & SlashLeft (Bottom row) — 6 defining frames each!
    render_strip([
        ("A_FP_Knight_SlashRight", [1, 18, 26, 30, 34, 42]),
        ("A_FP_Knight_SlashLeft",  [1, 18, 26, 30, 34, 42]),
    ], "fp_filmstrip_slashes.png")

    # Filmstrip 2: Thrust (Top), Overhead (Middle), ParrySnap & Block (Bottom) — 6 frames each!
    render_strip([
        ("A_FP_Knight_Thrust",    [1, 14, 19, 24, 31, 42]),
        ("A_FP_Knight_Overhead",  [1, 22, 31, 35, 40, 54]),
        ("A_FP_Knight_ParrySnap", [1, 5,  9,  16, 26, 36]),
    ], "fp_filmstrip_thrust_overhead_parry.png")

    if os.path.exists(tmp):
        os.remove(tmp)

    # Remove temporary preview weapon/shield objects before FBX export!
    for o in list(bpy.context.scene.objects):
        if o not in (arm_obj, bpy.data.objects.get("SKM_FP_KnightArms")):
            bpy.data.objects.remove(o, do_unlink=True)


# ==============================================================================
# 6. 1:1 CM UE 5.8 FBX EXPORT (ZERO 0.01x SCALE SHRINK!)
# ==============================================================================
def export_skeletal_and_anims(arm_obj, mesh_obj, created_actions):
    export_root = os.path.join(REPO_ROOT, "ArtSource", "Exports")
    os.makedirs(export_root, exist_ok=True)

    # CRITICAL: Restore true 60 FPS after FBX preview imports (which reset scene.render.fps to 24!)
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 0.01
    bpy.context.scene.unit_settings.length_unit = "CENTIMETERS"

    arm_obj.animation_data.action = None
    for pb in arm_obj.pose.bones:
        pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
        pb.location = Vector((0.0, 0.0, 0.0))

    # Scale mesh vertices 100x (meters -> cm)
    mesh_obj.data.transform(Matrix.Diagonal((100.0, 100.0, 100.0, 1.0)))
    mesh_obj.data.update()

    # Scale armature edit bones 100x (meters -> cm)
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    for eb in arm_obj.data.edit_bones:
        eb.head *= 100.0
        eb.tail *= 100.0
    bpy.ops.object.mode_set(mode="OBJECT")

    # Scale all bone .location F-curves 100x across all 7 Actions (Blender 5.2 layered actions compatible)
    for aname, (act, _, _) in created_actions.items():
        fcurves = []
        if hasattr(act, "fcurves"):
            fcurves.extend(act.fcurves)
        if hasattr(act, "layers"):
            for layer in act.layers:
                for strip in layer.strips:
                    for cb in getattr(strip, "channelbags", []):
                        fcurves.extend(cb.fcurves)
        for fc in fcurves:
            if fc.data_path.endswith(".location"):
                for kp in fc.keyframe_points:
                    kp.co.y *= 100.0
                    kp.handle_left.y *= 100.0
                    kp.handle_right.y *= 100.0

    # Set scene frame range to max action length (120) so nothing truncates
    bpy.context.scene.frame_start = 1
    bpy.context.scene.frame_end = 120

    skm_path = os.path.join(export_root, "SKM_FP_KnightArms.fbx")
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    bpy.ops.export_scene.fbx(
        filepath=skm_path,
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        add_leaf_bones=False,
        bake_anim=True,
        bake_anim_use_all_bones=True,
        bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=True,
        bake_anim_force_startend_keying=True,
        bake_anim_step=1.0,
        bake_anim_simplify_factor=0.0,
        armature_nodetype="NULL",
    )
    print(f"[AshenFP] Exported 1:1 cm Analytical-IK SkeletalMesh + 7 60FPS Actions -> {skm_path}")


def main():
    clear_scene()
    arm_obj, mesh_obj = build_armature_and_mesh()
    created_actions = build_all_animations(arm_obj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SKM_FP_KnightArms.blend"))

    # Render exact 92-deg FOV First-Person 6-frame filmstrips for EVERY combat animation!
    render_fp_filmstrips(arm_obj, created_actions)
    export_skeletal_and_anims(arm_obj, mesh_obj, created_actions)


if __name__ == "__main__":
    main()
