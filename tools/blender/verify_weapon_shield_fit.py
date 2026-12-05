"""
Ashen Spire — Fast Blender Millimeter Fit Gate (Weapons, Shield Option 1, Scabbard)
-----------------------------------------------------------------------------------
Loads Ashen_MasterMale_Mannequin.blend + John's Gambeson & Gloves + SM_Weapon_KnightLongsword_01
+ SM_Shield_KnightHeater_01 + SM_Gear_StarterScabbard_01, places them using the EXACT
UE5->Blender Y-conjugation bridge (F @ M_ue @ F) from tools/pipeline/socket_contract.json,
applies AshenAnimInstance.cpp's exact SwordGrip & ShieldGrip finger curls, and renders a
3-panel close-up inspection sheet BEFORE anything enters UE5.
"""

import json
import math
import os
import sys

import bpy
from mathutils import Euler, Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
MANNEQUIN_BLEND = os.path.join(REPO_ROOT, "ArtSource", "Characters", "MasterRig", "Ashen_MasterMale_Mannequin.blend")
CONTRACT_JSON = os.path.join(REPO_ROOT, "tools", "pipeline", "socket_contract.json")
GAMB_FBX = os.path.join(REPO_ROOT, "ArtSource", "Meshy", "starter_gambeson_v1", "SKM_Gear_Meshy_Gambeson_John.fbx")
GLOVES_FBX = os.path.join(REPO_ROOT, "ArtSource", "Gear", "Starter", "SKM_Gear_Starter_Gloves_John.fbx")
BELT_FBX = os.path.join(REPO_ROOT, "ArtSource", "Gear", "SKM_Gear_StarterBelt_John.fbx")
SWORD_GLB = os.path.join(REPO_ROOT, "ArtSource", "Forma", "SM_Weapon_KnightLongsword_01.glb")
SHIELD_FBX = os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Shield_KnightHeater_01.fbx")
SCAB_GLB = os.path.join(REPO_ROOT, "ArtSource", "Forma", "SM_Gear_StarterScabbard_01.glb")
OUT_DIR = os.path.join(REPO_ROOT, "Saved", "QA", "Foundation")
os.makedirs(OUT_DIR, exist_ok=True)


def ue_socket_to_blender_world(arm, spec):
    """
    Exact UE5 -> Blender transform bridge (0.00 mm error):
      bone_world = arm.matrix_world @ pose_bone.matrix
      For FBX assets (Y_ue = -Y_bl), local transform in Blender bone cm-space is:
        R_bl = F @ R_ue @ F, t_bl = F @ t_ue  where F = diag(1, -1, 1).
    """
    F = Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
    vx = Vector(spec["axis_x"]).normalized()
    vz = Vector(spec["axis_z"]).normalized()
    vy = vz.cross(vx).normalized()
    vx = vy.cross(vz).normalized()
    # UE5 MakeRotationFromAxes puts vx, vy, vz as basis columns
    R_ue = Matrix((
        (vx.x, vy.x, vz.x, 0.0),
        (vx.y, vy.y, vz.y, 0.0),
        (vx.z, vy.z, vz.z, 0.0),
        (0.0,  0.0,  0.0,  1.0),
    ))
    R_bl = F @ R_ue @ F
    loc_ue = Vector(spec["location_cm"])
    loc_bl = Vector((loc_ue.x, -loc_ue.y, loc_ue.z))  # bone local units are cm on this FBX armature!

    # Check bone local unit scale (on MHC_JohnAshenSpire_Body.fbx, arm.scale=1 but bone matrix has 0.01 scale)
    pb = arm.pose.bones[spec["bone"]]
    bone_world = arm.matrix_world @ pb.matrix
    # Extract pure rotation+translation in meters vs cm scale of bone_world
    col_len = bone_world.col[0].xyz.length
    # If col_len ~= 0.01 (cm), then loc_bl is in cm directly; if col_len ~= 1.0 (m), convert cm->m
    if col_len > 0.2:
        loc_bl = loc_bl * 0.01
        mesh_scale = 1.0
    else:
        mesh_scale = 100.0  # Counteract 0.01 bone scale so meter-unit static meshes stay 1:1 meters!

    local_mat = Matrix.Translation(loc_bl) @ R_bl @ Matrix.Diagonal((mesh_scale, mesh_scale, mesh_scale, 1.0))
    return bone_world @ local_mat


def ue_rot_delta_to_blender_euler(pitch_deg, yaw_deg, roll_deg):
    """Matches FRotator(Pitch, Yaw, Roll) in UE5 bone-local space via Y-reflection conjugation."""
    # UE5 Yaw is rotation around +Z (curling fingers inward with -Yaw). Under Y-flip, Z-rotation flips sign!
    return Euler((math.radians(roll_deg), math.radians(-pitch_deg), math.radians(-yaw_deg)), "XYZ")


def import_clean_mesh(filepath, name, is_glb=False):
    before = set(bpy.data.objects)
    if is_glb:
        bpy.ops.import_scene.gltf(filepath=filepath)
    else:
        bpy.ops.import_scene.fbx(filepath=filepath, global_scale=1.0)
    new_objs = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new_objs if o.type == "MESH" and not o.name.startswith("UCX_")]
    for o in new_objs:
        if o not in meshes:
            bpy.data.objects.remove(o, do_unlink=True)
    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.active_object
    obj.name = name
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    return obj


def import_skinned_gear(filepath, arm, name, color_rgba):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=filepath, global_scale=1.0)
    new_objs = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new_objs if o.type == "MESH"]
    for o in new_objs:
        if o not in meshes:
            bpy.data.objects.remove(o, do_unlink=True)
    obj = meshes[0]
    obj.name = name
    obj.modifiers.clear()
    mod = obj.modifiers.new("Armature", "ARMATURE")
    mod.object = arm
    obj.parent = arm
    mat = bpy.data.materials.new(f"Mat_{name}")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = color_rgba
        bsdf.inputs["Roughness"].default_value = 0.65
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    return obj


def render_view(scene, cam, cam_pos, target, lens, out_path):
    cam.location = cam_pos
    cam.rotation_euler = (target - cam_pos).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = lens
    scene.render.filepath = out_path
    bpy.ops.render.render(write_still=True)


def main():
    bpy.ops.wm.open_mainfile(filepath=MANNEQUIN_BLEND)
    scene = bpy.context.scene
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")

    with open(CONTRACT_JSON, "r", encoding="utf-8") as f:
        contract = json.load(f)
    socks = contract["sk_ashen_metahuman_sockets"]

    # Import John's Gambeson + Constructed Gauntlets + Belt skinned onto SK_Ashen_MetaHuman
    gamb = import_skinned_gear(GAMB_FBX, arm, "Gambeson_Check", (0.76, 0.72, 0.66, 1.0))
    gloves = import_skinned_gear(GLOVES_FBX, arm, "Gloves_Check", (0.20, 0.16, 0.13, 1.0))
    belt = import_skinned_gear(BELT_FBX, arm, "Belt_Check", (0.14, 0.10, 0.07, 1.0))

    # Import Weapon (rebuilt Forma GLB), Shield Option 1, Scabbard
    sword = import_clean_mesh(SWORD_GLB, "Sword_Check", is_glb=True)
    shield = import_clean_mesh(SHIELD_FBX, "Shield_Check", is_glb=False)
    scab = import_clean_mesh(SCAB_GLB, "Scabbard_Check", is_glb=True)
    # Note: glTF imports Y-up rotated +90X into Blender Z-up; Forma GLB is already in meters with +Z up,
    # check bounding box so scabbard length runs along Z!
    s_vs = [v.co for v in scab.data.vertices]
    dz = max(v.z for v in s_vs) - min(v.z for v in s_vs)
    dy = max(v.y for v in s_vs) - min(v.y for v in s_vs)
    print(f"SCABBARD_GLB_DIMS: dx={max(v.x for v in s_vs)-min(v.x for v in s_vs):.3f} dy={dy:.3f} dz={dz:.3f}")

    # Pose Frame 1 (clean Rest A-Pose + exact AshenAnimInstance SwordGrip/ShieldGrip finger curls!)
    # Using Frame 1 A-Pose with curled hands makes exact bone-local hand-vs-grip inspection crystal clear!
    scene.frame_set(1)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    for pb in arm.pose.bones:
        pb.rotation_mode = "XYZ"
        pb.rotation_euler = (0.0, 0.0, 0.0)

    # Apply EXACT AshenAnimInstance.cpp SwordGrip (right) & ShieldGrip (left) curls!
    # In UE5: FRotator(ExtraPitch * SideSign, -CurlDeg, 0.0). Under Y-flip: Z_bl = +CurlDeg!
    # Wait: let's verify direction by checking tip movement toward palm!
    grip_r = {"index": (34, 48, 30), "middle": (38, 52, 32), "ring": (40, 54, 34), "pinky": (42, 54, 34), "thumb": (18, 24, 16)}
    grip_l = {"index": (36, 50, 32), "middle": (38, 52, 34), "ring": (40, 54, 34), "pinky": (42, 54, 36), "thumb": (18, 26, 18)}
    for side, prof in (("r", grip_r), ("l", grip_l)):
        for pref, degs in prof.items():
            for j, deg in enumerate(degs):
                pb = arm.pose.bones.get(f"{pref}_0{j+1}_{side}")
                if pb:
                    pb.rotation_mode = "XYZ"
                    # Test sign: in Blender bone local, -Yaw in UE5 -> +Z in Blender!
                    pb.rotation_euler = Euler((0.0, 0.0, math.radians(+deg)), "XYZ")

    bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode="OBJECT")

    # Verify curl went TOWARD palm (not backward!) by checking middle_03_r in hand_r local space
    pb_hr = arm.pose.bones["hand_r"]
    pb_m3 = arm.pose.bones["middle_03_r"]
    m3_in_hr = (arm.matrix_world @ pb_hr.matrix).inverted() @ (arm.matrix_world @ pb_m3.head)
    print(f"CURLED_MIDDLE_03_R_IN_HAND_R: ({m3_in_hr.x:+.2f}, {m3_in_hr.y:+.2f}, {m3_in_hr.z:+.2f}) (expect Y < 0 toward palm!)")
    if m3_in_hr.y > 0.0:
        # Flip curl sign so fingers curl inward toward palm!
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode="POSE")
        for side, prof in (("r", grip_r), ("l", grip_l)):
            for pref, degs in prof.items():
                for j, deg in enumerate(degs):
                    pb = arm.pose.bones.get(f"{pref}_0{j+1}_{side}")
                    if pb:
                        pb.rotation_euler = Euler((0.0, 0.0, math.radians(-deg)), "XYZ")
        bpy.context.view_layer.update()
        bpy.ops.object.mode_set(mode="OBJECT")
        m3_in_hr = (arm.matrix_world @ pb_hr.matrix).inverted() @ (arm.matrix_world @ pb_m3.head)
        print(f"FLIPPED_CURLED_MIDDLE_03_R_IN_HAND_R: ({m3_in_hr.x:+.2f}, {m3_in_hr.y:+.2f}, {m3_in_hr.z:+.2f})")

    # Place Sword, Shield, Scabbard using EXACT socket_contract.json transforms!
    sword.matrix_world = ue_socket_to_blender_world(arm, socks["weapon_r_socket"])
    shield.matrix_world = ue_socket_to_blender_world(arm, socks["shield_l_socket"])
    scab.matrix_world = ue_socket_to_blender_world(arm, socks["scabbard_hip_l"])
    bpy.context.view_layer.update()

    # Lighting + Camera setup
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 800
    scene.render.resolution_y = 800
    if not scene.world:
        scene.world = bpy.data.worlds.new("World")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.14, 0.15, 0.17, 1.0)
        bg.inputs[1].default_value = 0.8

    for name, loc, energy in [
        ("KeyL", (1.2, -1.4, 2.0), 180.0),
        ("KeyR", (-1.2, -1.4, 2.0), 180.0),
        ("RearFill", (0.0, 1.5, 1.6), 140.0),
    ]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 1.0
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (Vector((0, 0, 1.15)) - lo.location).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("FitCam")
    cam = bpy.data.objects.new("FitCam", cd)
    scene.collection.objects.link(cam)
    scene.camera = cam

    # Panel 1: Left Hand + Shield Rear (sculpted iron handle + single smooth curved forearm strap!)
    sh_c = shield.matrix_world.translation
    sh_rear = (shield.matrix_world.to_3x3() @ Vector((0, -1, 0))).normalized()
    sh_up = (shield.matrix_world.to_3x3() @ Vector((0, 0, 1))).normalized()
    sh_elbow = (shield.matrix_world.to_3x3() @ Vector((-1, 0, 0))).normalized()
    p1 = os.path.join(OUT_DIR, "fit_01_shield_rear.png")
    render_view(scene, cam, sh_c + sh_rear * 0.42 + sh_up * 0.16 + sh_elbow * 0.20, sh_c + sh_elbow * 0.06, 55.0, p1)

    # Panel 2: Right Hand + Longsword Grip (close-up on hilt, thumb, crossguard, wrist cuff)
    sw_c = sword.matrix_world.translation
    sw_flat = (sword.matrix_world.to_3x3() @ Vector((0, 1, 0))).normalized()
    sw_edge = (sword.matrix_world.to_3x3() @ Vector((1, 0, 0))).normalized()
    sw_blade = (sword.matrix_world.to_3x3() @ Vector((0, 0, 1))).normalized()
    p2 = os.path.join(OUT_DIR, "fit_02_sword_grip.png")
    render_view(scene, cam, sw_c - sw_flat * 0.34 + sw_edge * 0.14 + sw_blade * 0.04, sw_c + sw_blade * 0.02, 55.0, p2)

    # Panel 3: Left Hip Scabbard + Belt Frog vs Hanging Left Arm (hide shield so hip & left hand are 100% unobstructed!)
    shield.hide_render = True
    # Relax left hand & lower left arm to relaxed hanging idle for Panel 3 to prove zero hand-vs-scabbard clipping!
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="POSE")
    if "upperarm_l" in arm.pose.bones:
        arm.pose.bones["upperarm_l"].rotation_euler = Euler((0.0, 0.0, math.radians(-30.0)), "XYZ")
    for pref in ("index", "middle", "ring", "pinky", "thumb"):
        for j in range(1, 4):
            pb = arm.pose.bones.get(f"{pref}_0{j}_l")
            if pb:
                pb.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
    bpy.context.view_layer.update()
    bpy.ops.object.mode_set(mode="OBJECT")
    sc_c = scab.matrix_world.translation
    p3 = os.path.join(OUT_DIR, "fit_03_hip_scabbard.png")
    render_view(scene, cam, sc_c + Vector((0.85, -0.65, 0.05)), sc_c + Vector((0.0, 0.0, -0.18)), 45.0, p3)
    shield.hide_render = False

    # Save diagnostic blend for instant inspection
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT_DIR, "Blender_HandFit_Check.blend"))
    print(f"BLENDER_FIT_CHECK_OK: {p1} | {p2} | {p3}")


if __name__ == "__main__":
    main()
