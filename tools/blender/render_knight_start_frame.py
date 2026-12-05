#!/usr/bin/env python3
"""
Ashen Spire — Clean Neutral Studio Start-Frame Renderer for AI Video -> GEM-X
=============================================================================
Renders a crisp, full-body 1280x720 16:9 studio start frame of our Rival Knight
with generous overhead/step margin, neutral studio grey floor + soft shadows,
and locked camera so first-frame AI video generation -> NVIDIA GEM-X extracts
clean 77-joint 3D human motion without occlusion or drift.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

import bpy
from mathutils import Euler, Vector

REPO_ROOT = Path(r"e:\AshenSpire")
OUT_PNG = REPO_ROOT / "ArtSource" / "Motion" / "gemx_test" / "knight_start.png"


def main():
    blend_path = REPO_ROOT / "ArtSource" / "Blends" / "SKM_Enemy_Swordsman.blend"
    bpy.ops.wm.open_mainfile(filepath=str(blend_path))

    # Keep only Armature + fixed monolithic SKM_Enemy_Swordsman (hide modular duplicates)
    for obj in list(bpy.data.objects):
        if obj.name.startswith("SKM_Rival_"):
            obj.hide_render = True
            obj.hide_viewport = True

    arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    mono_obj = bpy.data.objects["SKM_Enemy_Swordsman"]
    mono_obj.hide_render = False
    mono_obj.hide_viewport = False

    # Pose knight in a natural relaxed athletic standing guard (slight 3/4 turn toward camera)
    sys.path.insert(0, str(REPO_ROOT / "tools" / "blender"))
    import build_enemy_swordsman as bes

    start_pose = {
        "pelvis_off":   Vector((0.00, 0.00, -0.055)),
        "torso_yaw":    -12.0,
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

    # Bind clean forged-steel texture onto MI_Ashen_RivalArmor for crisp studio look
    tex_path = REPO_ROOT / "ArtSource" / "Textures" / "T_Ashen_EnemyKnight_ForgedSteel_D.png"
    nrm_path = REPO_ROOT / "ArtSource" / "Textures" / "T_Ashen_EnemyKnightMeshy_N.png"
    for mat in mono_obj.data.materials:
        if not mat:
            continue
        mat.use_nodes = True
        nt = mat.node_tree
        bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if not bsdf:
            continue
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

    # Import real Knight Longsword snapped to weapon_r bone (leave left arm unobstructed so GEM-X tracks left shoulder/elbow/wrist cleanly!)
    dg = bpy.context.evaluated_depsgraph_get()
    arm_eval = arm_obj.evaluated_get(dg)
    fbx_p = REPO_ROOT / "ArtSource" / "Exports" / "SM_Weapon_KnightLongsword_01.fbx"
    if fbx_p.exists() and "weapon_r" in arm_eval.pose.bones:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(fbx_p))
        new_objs = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        pb = arm_eval.pose.bones["weapon_r"]
        wmat = arm_obj.matrix_world @ pb.matrix
        for o in new_objs:
            # Blender FBX import already scales cm -> meters; normalize max dim to ~1.18m if needed
            max_d = max(o.dimensions) if max(o.dimensions) > 1e-4 else 1.0
            s = (1.18 / max_d) if (max_d > 5.0 or max_d < 0.2) else 1.0
            o.matrix_world = wmat
            o.scale = (s, s, s)

    # Neutral matte studio floor & cyclorama backdrop
    bpy.ops.mesh.primitive_plane_add(size=14.0, location=(0.0, 0.0, 0.0))
    floor = bpy.context.active_object
    fmat = bpy.data.materials.new("StudioFloor")
    fmat.use_nodes = True
    fbsdf = fmat.node_tree.nodes["Principled BSDF"]
    fbsdf.inputs["Base Color"].default_value = (0.34, 0.35, 0.37, 1.0)
    fbsdf.inputs["Roughness"].default_value = 0.85
    floor.data.materials.append(fmat)

    # Clean soft 3-point studio lighting + bright neutral world
    world = bpy.context.scene.world or bpy.data.worlds.new("StudioWorld")
    bpy.context.scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.38, 0.40, 0.43, 1.0)
        bg.inputs["Strength"].default_value = 0.9

    for name, loc, rot_deg, energy, size in [
        ("KeyLight",  (2.4, 3.2, 3.4), (54, 0, 145), 320.0, 2.2),
        ("FillLight", (-2.6, 2.8, 2.2), (65, 0, -135), 160.0, 2.6),
        ("RimLight",  (0.4, -3.2, 2.8), (60, 0, 12), 200.0, 1.8),
    ]:
        ldata = bpy.data.lights.new(name, type="AREA")
        ldata.energy = energy
        ldata.size = size
        lobj = bpy.data.objects.new(name, ldata)
        lobj.location = loc
        lobj.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        bpy.context.scene.collection.objects.link(lobj)

    # Locked static 3/4-front studio camera with generous headroom & step margin (16:9 1280x720)
    cam_data = bpy.data.cameras.new("StartCam")
    cam_data.lens = 40.0
    cam_obj = bpy.data.objects.new("StartCam", cam_data)
    bpy.context.scene.collection.objects.link(cam_obj)
    cam_pos = Vector((0.85, 4.15, 1.32))
    target = Vector((0.0, 0.0, 1.02))
    direction = (target - cam_pos).normalized()
    cam_obj.location = cam_pos
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    bpy.context.scene.camera = cam_obj

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "GPU"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = True
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 720
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"

    OUT_PNG.parent.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(OUT_PNG)
    bpy.ops.render.render(write_still=True)
    print(f"[START_FRAME] Rendered {OUT_PNG}")


if __name__ == "__main__":
    main()
