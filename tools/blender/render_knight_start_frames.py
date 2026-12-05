#!/usr/bin/env python3
"""
Render two clean, wide-margin 1280x720 neutral studio start frames for Rival Knight:
  1. knight_action_start.png  — Centered 3/4 front guard with generous headroom & floor runway
     for Idle, Overhead, Slashes, Thrust, and Block without cropping raised sword or lunging feet.
  2. knight_walk_start.png    — Positioned on left-rear of a wide 3/4 studio floor facing
     right-front so a 5-6 step armored combat walk stays 100% head-to-toe inside the locked frame.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector

REPO_ROOT = Path(r"e:\AshenSpire")
OUT_DIR = REPO_ROOT / "ArtSource" / "Motion" / "gemx_test"


def setup_scene():
    blend_path = REPO_ROOT / "ArtSource" / "Blends" / "SKM_Enemy_Swordsman.blend"
    bpy.ops.wm.open_mainfile(filepath=str(blend_path))

    for obj in list(bpy.data.objects):
        if obj.name.startswith("SKM_Rival_"):
            obj.hide_render = True
            obj.hide_viewport = True

    arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    mono_obj = bpy.data.objects["SKM_Enemy_Swordsman"]
    mono_obj.hide_render = False
    mono_obj.hide_viewport = False

    sys.path.insert(0, str(REPO_ROOT / "tools" / "blender"))
    import build_enemy_swordsman as bes

    start_pose = {
        "pelvis_off":   Vector((0.00, 0.00, -0.055)),
        "torso_yaw":    -10.0,
        "torso_pitch":   5.0,
        "torso_roll":    0.0,
        "head_yaw":      4.0,
        "head_pitch":   -2.0,
        "head_roll":     0.0,
        "hand_r":       Vector((0.35, 0.24, 1.08)),
        "blade_dir":    Vector((-0.08, 0.45, 0.89)).normalized(),
        "blade_edge":   Vector((-0.34, 0.80, -0.48)).normalized(),
        "elbow_r_pole": Vector((0.55, -0.06, 0.96)),
        "hand_l":       Vector((-0.30, 0.28, 0.96)),
        "shield_up":    Vector((0.12, -0.08, 0.99)).normalized(),
        "shield_fwd":   Vector((-0.36, 0.92, 0.14)).normalized(),
        "elbow_l_pole": Vector((-0.55, 0.04, 0.88)),
        "foot_r":       Vector((0.20, -0.16, 0.09)),
        "foot_l":       Vector((-0.18,  0.16, 0.09)),
    }
    if not arm_obj.animation_data:
        arm_obj.animation_data_create()
    act = bpy.data.actions.new("StartPoseTmp")
    arm_obj.animation_data.action = act
    bes.apply_enemy_pose_frame(arm_obj, 1, start_pose)
    bpy.context.scene.frame_set(1)

    tex_path = REPO_ROOT / "ArtSource" / "Textures" / "T_Ashen_EnemyKnight_ForgedSteel_D.png"
    nrm_path = REPO_ROOT / "ArtSource" / "Textures" / "T_Ashen_EnemyKnightMeshy_N.png"
    for mat in mono_obj.data.materials:
        if not mat:
            continue
        mat.use_nodes = True
        nt = mat.node_tree
        if "RivalArmor" in mat.name and tex_path.exists():
            nt.nodes.clear()
            out_n = nt.nodes.new("ShaderNodeOutputMaterial")
            bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
            nt.links.new(bsdf.outputs["BSDF"], out_n.inputs["Surface"])
            tex_n = nt.nodes.new("ShaderNodeTexImage")
            tex_n.image = bpy.data.images.load(str(tex_path), check_existing=True)
            nt.links.new(tex_n.outputs["Color"], bsdf.inputs["Base Color"])
            bsdf.inputs["Metallic"].default_value = 0.65
            bsdf.inputs["Roughness"].default_value = 0.42
            if nrm_path.exists():
                ntex = nt.nodes.new("ShaderNodeTexImage")
                ntex.image = bpy.data.images.load(str(nrm_path), check_existing=True)
                ntex.image.colorspace_settings.name = "Non-Color"
                nmap = nt.nodes.new("ShaderNodeNormalMap")
                nt.links.new(ntex.outputs["Color"], nmap.inputs["Color"])
                nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    # Attach steel-shaded Knight Longsword to right hand (leave left arm clear for GEM-X tracking)
    dg = bpy.context.evaluated_depsgraph_get()
    arm_eval = arm_obj.evaluated_get(dg)
    fbx_p = REPO_ROOT / "ArtSource" / "Exports" / "SM_Weapon_KnightLongsword_01.fbx"
    sword_objs = []
    if fbx_p.exists() and "weapon_r" in arm_eval.pose.bones:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(fbx_p))
        sword_objs = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        pb = arm_eval.pose.bones["weapon_r"]
        wmat = arm_obj.matrix_world @ pb.matrix
        smat = bpy.data.materials.new("StudioSwordSteel")
        smat.use_nodes = True
        sbsdf = smat.node_tree.nodes["Principled BSDF"]
        sbsdf.inputs["Base Color"].default_value = (0.48, 0.50, 0.54, 1.0)
        sbsdf.inputs["Metallic"].default_value = 0.85
        sbsdf.inputs["Roughness"].default_value = 0.28
        for o in sword_objs:
            max_d = max(o.dimensions) if max(o.dimensions) > 1e-4 else 1.0
            s = (1.18 / max_d) if (max_d > 5.0 or max_d < 0.2) else 1.0
            o.matrix_world = wmat
            o.scale = (s, s, s)
            o.data.materials.clear()
            o.data.materials.append(smat)
            o.parent = arm_obj
            o.matrix_parent_inverse = arm_obj.matrix_world.inverted()

    # Large neutral matte studio floor
    bpy.ops.mesh.primitive_plane_add(size=24.0, location=(0.0, 0.0, 0.0))
    floor = bpy.context.active_object
    fmat = bpy.data.materials.new("StudioFloor")
    fmat.use_nodes = True
    fbsdf = fmat.node_tree.nodes["Principled BSDF"]
    fbsdf.inputs["Base Color"].default_value = (0.36, 0.37, 0.39, 1.0)
    fbsdf.inputs["Roughness"].default_value = 0.85
    floor.data.materials.append(fmat)

    world = bpy.context.scene.world or bpy.data.worlds.new("StudioWorld")
    bpy.context.scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.40, 0.42, 0.45, 1.0)
        bg.inputs["Strength"].default_value = 0.95

    for name, loc, rot_deg, energy, size in [
        ("KeyLight",  (2.8, 3.8, 3.8), (54, 0, 145), 420.0, 2.5),
        ("FillLight", (-3.0, 3.2, 2.4), (65, 0, -135), 220.0, 3.0),
        ("RimLight",  (0.4, -3.6, 3.0), (60, 0, 12), 260.0, 2.2),
    ]:
        ldata = bpy.data.lights.new(name, type="AREA")
        ldata.energy = energy
        ldata.size = size
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = loc
        lobj.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        bpy.context.scene.collection.objects.link(lobj)

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "GPU"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = True
    scene.cycles.samples = 40
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 720
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"

    cam_data = bpy.data.cameras.new("StartCam")
    cam_data.lens = 35.0
    cam_obj = bpy.data.objects.new("StartCam", cam_data)
    bpy.context.scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj
    return arm_obj, cam_obj, scene


def aim_camera(cam_obj, pos, target):
    cam_obj.location = Vector(pos)
    direction = (Vector(target) - Vector(pos)).normalized()
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def main():
    arm_obj, cam_obj, scene = setup_scene()
    OUT_DIR.mkdir(parents=True, exist_ok=True)

    # 1. Action start frame: centered 3/4-front with generous overhead & floor step-in margin
    arm_obj.location = Vector((0.0, 0.0, 0.0))
    arm_obj.rotation_euler = (0.0, 0.0, 0.0)
    aim_camera(cam_obj, (1.15, 5.15, 1.38), (0.0, 0.15, 1.05))
    out_action = OUT_DIR / "knight_action_start.png"
    scene.render.filepath = str(out_action)
    bpy.ops.render.render(write_still=True)
    print(f"[START_FRAME] Rendered {out_action}")

    # 2. Walk runway start frame: knight at screen-right-rear facing 3/4 toward screen-left-front
    # Camera sits at +Y looking -Y, so -X is screen-right and +X is screen-left!
    arm_obj.location = Vector((-1.95, -0.75, 0.0))
    arm_obj.rotation_euler = (0.0, 0.0, math.radians(-52.0))
    aim_camera(cam_obj, (0.0, 6.20, 1.42), (0.10, 0.0, 0.98))
    out_walk = OUT_DIR / "knight_walk_start.png"
    scene.render.filepath = str(out_walk)
    bpy.ops.render.render(write_still=True)
    print(f"[START_FRAME] Rendered {out_walk}")


if __name__ == "__main__":
    main()
