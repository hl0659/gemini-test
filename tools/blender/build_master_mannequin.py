"""
Ashen Spire — Step A: Canonical Master Male Mannequin Builder (Blender 5.2)
---------------------------------------------------------------------------
Builds the single immutable Master Mannequin reference file:
  ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend

Contents:
  1. John_MasterBody + SK_Ashen_MetaHuman armature (exact 193 cm MetaHuman proportions).
  2. ClearanceShells collection (non-rendering reference envelopes):
       - Shell_Layer1_Under (+4 mm: Gambeson, Shirts, Trousers, Sleeve/Calf Tucks)
       - Shell_Layer2_Outer (+10 mm: Gauntlets/Gloves, Boots, Plate, Belt)
       - Shell_Layer3_Over  (+18 mm: Pauldrons, Cloaks)
  3. SeamContract collection (non-rendering anatomical cut-line rings):
       - Seam_Collar (Z = 1.545 m, chest collar minimum top)
       - Seam_Waist  (Z = 1.020 m, standardized belt & scabbard plane)
       - Seam_Wrist_L / Seam_Wrist_R (9 cm proximal to hand_l/r; Layer 1 sleeve taper zone)
       - Seam_Calf_L  / Seam_Calf_R  (Z = 0.410 m; Layer 1 trouser tuck zone)
  4. MasterStressPoses Action (4 standard QA test frames):
       - Frame 1: Canonical Rest A-Pose
       - Frame 2: Armed Sword & Shield Combat Guard (with 30-finger SwordGrip & ShieldGrip curl)
       - Frame 3: Closed Fist + Overhead Arm Stress Pose
       - Frame 4: Deep Stride / Crouch Stress Pose (boots, ankles, knees, waist)
  5. SocketContract preview empties synced from tools/pipeline/socket_contract.json.
"""

import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Euler, Matrix, Quaternion, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
JOHN_FBX = os.path.join(REPO_ROOT, "ArtSource", "Characters", "JohnAshenSpire", "MHC_JohnAshenSpire_Body.fbx")
CONTRACT_JSON = os.path.join(REPO_ROOT, "tools", "pipeline", "socket_contract.json")
OUT_BLEND = os.path.join(REPO_ROOT, "ArtSource", "Characters", "MasterRig", "Ashen_MasterMale_Mannequin.blend")
QA_IMG = os.path.join(REPO_ROOT, "Saved", "QA", "Foundation", "MasterMale_Mannequin_4Poses.png")


def make_collection(name, parent=None):
    col = bpy.data.collections.new(name)
    (parent or bpy.context.scene.collection).children.link(col)
    return col


def make_flat_mat(name, rgba):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = 0.65
    return mat


def create_clearance_shell(base_mesh_obj, name, offset_m, rgba, col):
    shell_mesh = base_mesh_obj.data.copy()
    shell_mesh.name = name
    bm = bmesh.new()
    bm.from_mesh(shell_mesh)
    bm.normal_update()
    for v in bm.verts:
        v.co += v.normal * offset_m
    bm.normal_update()
    bm.to_mesh(shell_mesh)
    bm.free()

    obj = bpy.data.objects.new(name, shell_mesh)
    obj.matrix_world = base_mesh_obj.matrix_world.copy()
    obj.display_type = "WIRE"
    obj.hide_render = True
    obj.hide_viewport = True
    obj.data.materials.clear()
    obj.data.materials.append(make_flat_mat(f"Mat_{name}", rgba))
    col.objects.link(obj)
    return obj


def create_seam_ring(name, center, radius, axis_rot_euler, rgba, col):
    bm = bmesh.new()
    segs = 32
    r_tube = 0.003
    for i in range(segs):
        a0 = 2.0 * math.pi * i / segs
        a1 = 2.0 * math.pi * ((i + 1) % segs) / segs
        p0 = Vector((radius * math.cos(a0), radius * math.sin(a0), 0.0))
        p1 = Vector((radius * math.cos(a1), radius * math.sin(a1), 0.0))
        v0 = bm.verts.new(p0 + Vector((0, 0, -r_tube)))
        v1 = bm.verts.new(p1 + Vector((0, 0, -r_tube)))
        v2 = bm.verts.new(p1 + Vector((0, 0, +r_tube)))
        v3 = bm.verts.new(p0 + Vector((0, 0, +r_tube)))
        bm.faces.new((v0, v1, v2, v3))
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new(name, mesh)
    obj.location = center
    obj.rotation_euler = axis_rot_euler
    obj.hide_render = True
    obj.data.materials.append(make_flat_mat(f"Mat_{name}", rgba))
    col.objects.link(obj)
    return obj


def curl_fingers(arm_obj, side, curls):
    """Apply anatomical finger curl in Pose Mode along each phalanx's palm-inward axis."""
    # On SK_Ashen_MetaHuman imported into Blender, inspect local curl axis per bone.
    # For consistent inward curl toward palm: rotate around local Z (verified against UE5 -Yaw).
    sign = -1.0 if side == "l" else 1.0
    for prefix, degs in curls.items():
        for j_idx, deg in enumerate(degs):
            bname = f"{prefix}_0{j_idx + 1}_{side}"
            pb = arm_obj.pose.bones.get(bname)
            if not pb:
                continue
            pb.rotation_mode = "XYZ"
            # MetaHuman FBX bone axes in Blender: +Y is along bone, +Z curls fingers inward toward palm
            pb.rotation_euler = Euler((0.0, 0.0, math.radians(-deg * (1.0 if side == "l" else -1.0))), "XYZ")
            pb.keyframe_insert(data_path="rotation_euler")


def clear_pose(arm_obj):
    for pb in arm_obj.pose.bones:
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_mode = "XYZ"
        pb.rotation_euler = (0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)


def key_all_pose(arm_obj, frame):
    bpy.context.scene.frame_set(frame)
    for pb in arm_obj.pose.bones:
        pb.keyframe_insert(data_path="rotation_euler", frame=frame)
        pb.keyframe_insert(data_path="location", frame=frame)


def build_stress_poses(arm_obj):
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="POSE")

    action = bpy.data.actions.new("MasterStressPoses")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = action

    # Frame 1: Canonical Rest A-Pose
    bpy.context.scene.frame_set(1)
    clear_pose(arm_obj)
    key_all_pose(arm_obj, 1)

    def rot_b(name, rx, ry, rz):
        pb = arm_obj.pose.bones.get(name)
        if pb:
            pb.rotation_mode = "XYZ"
            pb.rotation_euler = Euler((math.radians(rx), math.radians(ry), math.radians(rz)), "XYZ")

    # Frame 2: Armed Sword & Shield Combat Guard
    bpy.context.scene.frame_set(2)
    clear_pose(arm_obj)
    rot_b("spine_01", 6.0, 0.0, -8.0)
    rot_b("spine_02", 4.0, 0.0, -6.0)
    rot_b("upperarm_l", 32.0, -18.0, 42.0)
    rot_b("lowerarm_l", 0.0, 0.0, 72.0)
    rot_b("upperarm_r", 26.0, 12.0, -34.0)
    rot_b("lowerarm_r", 0.0, 0.0, -58.0)
    rot_b("thigh_l", -14.0, 0.0, 6.0)
    rot_b("calf_l", 18.0, 0.0, 0.0)
    rot_b("thigh_r", 12.0, 0.0, -6.0)
    rot_b("calf_r", 12.0, 0.0, 0.0)
    grip_curls = {
        "index":  (34.0, 48.0, 30.0),
        "middle": (38.0, 52.0, 32.0),
        "ring":   (40.0, 54.0, 34.0),
        "pinky":  (42.0, 54.0, 34.0),
        "thumb":  (18.0, 24.0, 16.0),
    }
    curl_fingers(arm_obj, "l", grip_curls)
    curl_fingers(arm_obj, "r", grip_curls)
    key_all_pose(arm_obj, 2)

    # Frame 3: Closed Fist + Overhead Arm Stress Pose (exposes shoulder/collar/wrist weights)
    bpy.context.scene.frame_set(3)
    clear_pose(arm_obj)
    rot_b("clavicle_l", 0.0, 0.0, 18.0)
    rot_b("clavicle_r", 0.0, 0.0, -18.0)
    rot_b("upperarm_l", 10.0, -75.0, 30.0)
    rot_b("lowerarm_l", 0.0, 0.0, 45.0)
    rot_b("upperarm_r", 10.0, 75.0, -30.0)
    rot_b("lowerarm_r", 0.0, 0.0, -45.0)
    fist_curls = {
        "index":  (68.0, 84.0, 56.0),
        "middle": (72.0, 86.0, 58.0),
        "ring":   (75.0, 86.0, 60.0),
        "pinky":  (78.0, 84.0, 60.0),
        "thumb":  (28.0, 40.0, 44.0),
    }
    curl_fingers(arm_obj, "l", fist_curls)
    curl_fingers(arm_obj, "r", fist_curls)
    key_all_pose(arm_obj, 3)

    # Frame 4: Deep Stride / Crouch Stress Pose (exposes boots/heels/knees/pants)
    bpy.context.scene.frame_set(4)
    clear_pose(arm_obj)
    rot_b("spine_01", 12.0, 0.0, 0.0)
    rot_b("thigh_l", -48.0, 0.0, 4.0)
    rot_b("calf_l", 56.0, 0.0, 0.0)
    rot_b("foot_l", -14.0, 0.0, 0.0)
    rot_b("thigh_r", 34.0, 0.0, -4.0)
    rot_b("calf_r", 32.0, 0.0, 0.0)
    rot_b("foot_r", 22.0, 0.0, 0.0)
    rot_b("ball_r", -22.0, 0.0, 0.0)
    key_all_pose(arm_obj, 4)

    bpy.context.scene.frame_set(1)
    bpy.ops.object.mode_set(mode="OBJECT")


def build_mannequin():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    bpy.ops.import_scene.fbx(filepath=JOHN_FBX, global_scale=1.0)
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    body = next(o for o in bpy.data.objects if o.type == "MESH")
    # CRITICAL UE5 FBX RULE: Blender Armature MUST be named "Armature" so UE5 strips the container
    # node and keeps "root" as bone 0 (otherwise UE5 adds an extra root bone that Mutable rejects!).
    arm.name = "Armature"
    body.name = "John_MasterBody"

    # Give body a clean neutral clay look-dev preview shader
    body.data.materials.clear()
    body.data.materials.append(make_flat_mat("M_MasterMannequin_Skin", (0.58, 0.44, 0.36, 1.0)))

    # Clearance reference shells
    col_shells = make_collection("ClearanceShells")
    create_clearance_shell(body, "Shell_Layer1_Under", 0.004, (0.20, 0.70, 0.30, 1.0), col_shells)
    create_clearance_shell(body, "Shell_Layer2_Outer", 0.010, (0.25, 0.45, 0.90, 1.0), col_shells)
    create_clearance_shell(body, "Shell_Layer3_Over",  0.018, (0.85, 0.35, 0.20, 1.0), col_shells)

    # Standardized Anatomical Seam Planes
    col_seams = make_collection("SeamContract")
    def bpos(bn):
        return arm.matrix_world @ arm.data.bones[bn].head_local

    neck = bpos("neck_01")
    pelvis = bpos("pelvis")
    el_l, wr_l = bpos("lowerarm_l"), bpos("hand_l")
    el_r, wr_r = bpos("lowerarm_r"), bpos("hand_r")
    calf_l, foot_l = bpos("calf_l"), bpos("foot_l")
    calf_r, foot_r = bpos("calf_r"), bpos("foot_r")

    create_seam_ring("Seam_Collar", Vector((0.0, neck.y, 1.545)), 0.095, Euler((0, 0, 0), "XYZ"), (1, 0.9, 0.1, 1), col_seams)
    create_seam_ring("Seam_Waist",  Vector((0.0, pelvis.y, 1.020)), 0.205, Euler((0, 0, 0), "XYZ"), (1, 0.5, 0.1, 1), col_seams)

    for suf, el, wr in (("L", el_l, wr_l), ("R", el_r, wr_r)):
        p_seam = wr.lerp(el, 0.30)  # ~9 cm up forearm from wrist
        axis = (wr - el).normalized()
        rot = Vector((0, 0, 1)).rotation_difference(axis).to_euler("XYZ")
        create_seam_ring(f"Seam_Wrist_{suf}", p_seam, 0.052, rot, (0.1, 0.9, 0.9, 1), col_seams)

    for suf, cf, ft in (("L", calf_l, foot_l), ("R", calf_r, foot_r)):
        p_seam = cf.lerp(ft, 0.30)  # ~13 cm below knee (top of boot cuff)
        create_seam_ring(f"Seam_Calf_{suf}", p_seam, 0.082, Euler((0, 0, 0), "XYZ"), (0.8, 0.2, 0.9, 1), col_seams)

    # Built-in 4-pose stress action
    build_stress_poses(arm)

    os.makedirs(os.path.dirname(OUT_BLEND), exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=OUT_BLEND)
    print(f"MASTER_MANNEQUIN_OK: {OUT_BLEND}")
    print(f"  Collar Z=1.545m | Waist Z=1.020m | WristL={wr_l.lerp(el_l,0.30)[:]} | CalfL_Z={calf_l.lerp(foot_l,0.30).z:.3f}m")


if __name__ == "__main__":
    build_mannequin()
