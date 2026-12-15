#!/usr/bin/env python3
"""
Ashen Spire — Climber Visual Variety Blender Mannequin QA & 1P Clip-Hull Audit
------------------------------------------------------------------------------
Imports all newly onboarded Mutable gear pieces onto Ashen_MasterMale_Mannequin.blend
(with MHC_JohnAshenSpire_Head.fbx), runs mechanical 1P clip-hull leak checks on
Gothic_Plate_Chest / Gauntlets / Legs / Boots, and renders a 6-panel Cycles QA contact
sheet (blender_mannequin_gear_qa.png) showing neutral + stress poses and close-ups.

Usage:
  blender --background --python tools/blender/qa_climber_variety_mannequin.py -- --out-dir <dir>
"""

from __future__ import annotations

import argparse
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[1]
sys.path.insert(0, str(SCRIPT_DIR))
import bake_meshy_golden as bmg

MANNEQUIN_BLEND = REPO_ROOT / "ArtSource" / "Characters" / "MasterRig" / "Ashen_MasterMale_Mannequin.blend"
HEAD_FBX = REPO_ROOT / "ArtSource" / "Characters" / "JohnAshenSpire" / "BlenderExport" / "MHC_JohnAshenSpire_Head.fbx"
HULL_DIR = REPO_ROOT / "ArtSource" / "Mutable" / "ClipHulls"


def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--out-dir", default=str(REPO_ROOT / "Saved" / "QA" / "ClimberVariety"))
    return p.parse_args(argv)


def import_gear_skm(fbx_rel: str, name: str, john_arm):
    path = REPO_ROOT / fbx_rel
    if not path.exists():
        raise FileNotFoundError(f"Missing onboarded gear FBX: {path}")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(path), global_scale=1.0)
    added = [o for o in bpy.data.objects if o not in before]
    mesh = next(o for o in added if o.type == "MESH")
    orig_mw = mesh.matrix_world.copy()
    mesh.parent = None
    mesh.matrix_world = orig_mw
    for o in added:
        if o != mesh:
            bpy.data.objects.remove(o, do_unlink=True)
    mesh.name = name
    mesh.parent = john_arm
    mesh.matrix_parent_inverse = john_arm.matrix_world.inverted()
    mesh.matrix_world = orig_mw
    mesh.modifiers.clear()
    mod = mesh.modifiers.new("Armature", "ARMATURE")
    mod.object = john_arm
    return mesh


def make_mat(name, rgba, rough, metal, tex_d=None, tex_n=None, tex_arm=None):
    mt = bpy.data.materials.new(name)
    mt.use_nodes = True
    nt = mt.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if tex_d and Path(tex_d).exists():
        td = nt.nodes.new("ShaderNodeTexImage")
        td.image = bpy.data.images.load(str(tex_d), check_existing=True)
        td.image.colorspace_settings.name = "sRGB"
        nt.links.new(td.outputs["Color"], bsdf.inputs["Base Color"])
    if tex_arm and Path(tex_arm).exists():
        ta = nt.nodes.new("ShaderNodeTexImage")
        ta.image = bpy.data.images.load(str(tex_arm), check_existing=True)
        ta.image.colorspace_settings.name = "Non-Color"
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(ta.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    if tex_n and Path(tex_n).exists():
        tn = nt.nodes.new("ShaderNodeTexImage")
        tn.image = bpy.data.images.load(str(tex_n), check_existing=True)
        tn.image.colorspace_settings.name = "Non-Color"
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 0.9
        nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return mt


def load_clip_hull_bvh(fbx_path: Path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path))
    added = [o for o in bpy.data.objects if o not in before]
    m = next(o for o in added if o.type == "MESH")
    bm = bmesh.new()
    bm.from_mesh(m.data)
    bm.transform(m.matrix_world)  # ClipHulls import cleanly in Blender meters (exact 1:1 with John world space!)
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    for o in added:
        bpy.data.objects.remove(o, do_unlink=True)
    return bvh


def is_inside_bvh(bvh, pt_m):
    ray_dir = Vector((1.0, 0.00137, 0.00291)).normalized()
    hits = 0
    origin = pt_m.copy()
    for _ in range(16):
        loc, _, _, _ = bvh.ray_cast(origin, ray_dir)
        if loc is None:
            break
        hits += 1
        origin = loc + ray_dir * 0.0005
    return (hits % 2) == 1


def audit_1p_masks(gear_map):
    """Audit Gothic_Plate_Chest/Gauntlets/Legs/Boots against SM_ClipHull_1PBodyMask & SM_ClipHull_1PUpperBodyMask."""
    bvh_a1p = load_clip_hull_bvh(HULL_DIR / "SM_ClipHull_1PBodyMask.fbx")
    bvh_b1p = load_clip_hull_bvh(HULL_DIR / "SM_ClipHull_1PUpperBodyMask.fbx")

    # 1. Arms1P mask on Gothic_Plate_Chest & Gothic_Plate_Gauntlets
    for key in ("Gothic_Plate_Chest", "Gothic_Plate_Gauntlets"):
        obj = gear_map[key]
        vg_names = {vg.index: vg.name for vg in obj.vertex_groups}
        torso_tot = torso_clip = 0
        fa_tot = fa_kept = 0
        for v in obj.data.vertices:
            w = {vg_names.get(g.group, ""): g.weight for g in v.groups if g.weight > 0.15}
            dom = max(w.items(), key=lambda kv: kv[1])[0] if w else ""
            wp = obj.matrix_world @ v.co
            ins = is_inside_bvh(bvh_a1p, wp)
            if dom.startswith(("lowerarm_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_")):
                fa_tot += 1
                if not ins:
                    fa_kept += 1
            elif dom.startswith(("head", "neck_", "spine_", "pelvis", "thigh_")):
                torso_tot += 1
                if ins:
                    torso_clip += 1
        print(f"[AUDIT Arms1P] {key}: torso_clipped={torso_clip}/{torso_tot} forearm_hand_kept={fa_kept}/{fa_tot}", flush=True)

    # 2. Body1P mask on Gothic_Plate_Chest, Legs, Boots
    for key in ("Gothic_Plate_Chest", "Gothic_Plate_Legs", "Gothic_Plate_Boots"):
        obj = gear_map[key]
        vg_names = {vg.index: vg.name for vg in obj.vertex_groups}
        pos = [obj.matrix_world @ v.co for v in obj.data.vertices]
        ins_v = [is_inside_bvh(bvh_b1p, p) for p in pos]
        kept_v = set()
        for poly in obj.data.polygons:
            if not all(ins_v[vi] for vi in poly.vertices):
                kept_v.update(poly.vertices)
        arm_tot = arm_clip = col_tot = col_clip = lo_tot = lo_kept = 0
        for vi, v in enumerate(obj.data.vertices):
            w = {vg_names.get(g.group, ""): g.weight for g in v.groups if g.weight > 0.15}
            dom = max(w.items(), key=lambda kv: kv[1])[0] if w else ""
            p = pos[vi]
            kept = vi in kept_v
            if dom.startswith(("lowerarm_", "hand_")):
                arm_tot += 1
                if not kept:
                    arm_clip += 1
            elif dom.startswith(("head", "neck_")) or p.z >= 1.54:
                col_tot += 1
                if not kept:
                    col_clip += 1
            elif p.z <= 1.05 and abs(p.x) <= 0.28:
                lo_tot += 1
                if kept:
                    lo_kept += 1
        print(f"[AUDIT Body1P] {key}: arm_clipped={arm_clip}/{arm_tot} collar_clipped={col_clip}/{col_tot} lower_kept={lo_kept}/{lo_tot}", flush=True)


def setup_scene_lighting(scene):
    bmg.configure_cycles_gpu(scene)
    scene.cycles.samples = 40
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 800
    scene.render.resolution_y = 600
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Base Contrast"
    scene.view_settings.exposure = 0.2

    world = bpy.data.worlds.new("QAW")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.06, 0.065, 0.075, 1.0)
    bg.inputs["Strength"].default_value = 0.9

    def add_area(name, loc, target, energy, sx, sy, col=(1, 1, 1)):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy; ld.shape = "RECTANGLE"; ld.size = sx; ld.size_y = sy; ld.color = col
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = Vector(loc)
        lo.rotation_euler = (Vector(target) - lo.location).to_track_quat("-Z", "Y").to_euler()
        return lo

    # Neutral 6500K 3-point studio lighting facing -Y (John's front!)
    add_area("QA_Key", (1.6, -2.4, 2.3), (0.0, 0.0, 1.15), 240.0, 1.6, 1.6, (1.0, 0.99, 0.97))
    add_area("QA_Fill", (-2.0, -1.8, 1.7), (0.0, 0.0, 1.10), 115.0, 2.2, 2.0, (0.94, 0.97, 1.0))
    add_area("QA_Rim", (-0.5, 2.4, 2.2), (0.0, 0.0, 1.25), 180.0, 1.8, 1.2, (0.96, 0.98, 1.0))

    # Matte floor
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=4.0, depth=0.04, location=(0.0, 0.0, -0.02))
    fl = bpy.context.active_object
    fl.data.materials.append(make_mat("QA_Floor", (0.08, 0.085, 0.09, 1.0), 0.90, 0.0))

    cd = bpy.data.cameras.new("QACam")
    co = bpy.data.objects.new("QACam", cd)
    scene.collection.objects.link(co)
    scene.camera = co
    return co, cd


def aim(cam, cam_data, pos, tgt, lens=55.0):
    cam_data.lens = lens
    cam.location = Vector(pos)
    cam.rotation_euler = (Vector(tgt) - cam.location).to_track_quat("-Z", "Y").to_euler()


def main():
    args = parse_args()
    out_dir = Path(args.out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)
    tmp_dir = out_dir / "_tmp_panels"
    tmp_dir.mkdir(parents=True, exist_ok=True)

    bpy.ops.wm.open_mainfile(filepath=str(MANNEQUIN_BLEND))
    scene = bpy.context.scene
    john_arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    john_body = bpy.data.objects["John_MasterBody"]
    scene.frame_set(1)
    bpy.context.view_layer.update()

    # Hide mannequin helper shells/seams
    for o in bpy.data.objects:
        if o.name.startswith(("Shell_", "Seam_")):
            o.hide_render = True
            o.hide_viewport = True

    # Import John's real MetaHuman head & bind cleanly to head/neck bones so open-faced headwear is audited honestly!
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(HEAD_FBX), global_scale=1.0)
    head_added = [o for o in bpy.data.objects if o not in before]
    john_head = next(o for o in head_added if o.type == "MESH")
    head_mw = john_head.matrix_world.copy()
    john_head.parent = None
    john_head.matrix_world = head_mw
    for o in head_added:
        if o != john_head:
            bpy.data.objects.remove(o, do_unlink=True)
    john_head.name = "John_Head_QA"
    john_head.parent = john_arm
    john_head.matrix_parent_inverse = john_arm.matrix_world.inverted()
    john_head.matrix_world = head_mw
    john_head.modifiers.clear()
    hmod = john_head.modifiers.new("Armature", "ARMATURE")
    hmod.object = john_arm
    john_head.data.materials.clear()
    john_head.data.materials.append(make_mat("QA_Skin", (0.42, 0.28, 0.22, 1.0), 0.58, 0.0))
    john_body.data.materials.clear()
    john_body.data.materials.append(make_mat("QA_BodySkin", (0.42, 0.28, 0.22, 1.0), 0.58, 0.0))

    # Import all gear pieces
    gear_specs = {
        "Gothic_Plate_Chest":     "ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Chest_John.fbx",
        "Gothic_Plate_Legs":      "ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Legs_John.fbx",
        "Gothic_Plate_Boots":     "ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Boots_John.fbx",
        "Gothic_Plate_Gauntlets": "ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Gauntlets_John.fbx",
        "Gothic_Plate_Helm":      "ArtSource/Gear/GothicPlate/SKM_Gear_GothicPlate_Helm_John.fbx",
        "Kettle_Helm":            "ArtSource/Gear/Headwear/SKM_Gear_KettleHelm_John.fbx",
        "Frontier_Hood":          "ArtSource/Gear/Headwear/SKM_Gear_FrontierHood_John.fbx",
        "Pyro_Mask_Hood":         "ArtSource/Gear/Headwear/SKM_Gear_PyroMaskHood_John.fbx",
        "Meshy_Gambeson":         "ArtSource/Meshy/starter_gambeson_v1/SKM_Gear_Meshy_Gambeson_John.fbx",
        "Starter_Trousers":       "ArtSource/Gear/Starter/SKM_Gear_Starter_Trousers_John.fbx",
        "Starter_Boots":          "ArtSource/Gear/Starter/SKM_Gear_Starter_Boots_John.fbx",
        "Starter_Gloves":         "ArtSource/Gear/Starter/SKM_Gear_Starter_Gloves_John.fbx",
        "Starter_Belt":           "ArtSource/Gear/SKM_Gear_StarterBelt_John.fbx",
    }
    gear = {k: import_gear_skm(rel, k, john_arm) for k, rel in gear_specs.items()}

    # Bind calibrated 2K Notch B textures for true shaded look-dev QA!
    p_dir = REPO_ROOT / "ArtSource" / "Textures" / "Golden" / "GothicPlate"
    g_dir = REPO_ROOT / "ArtSource" / "Textures" / "Golden" / "GothicGauntlets"
    mat_plate = make_mat(
        "QA_GothicPlate", (0.35, 0.37, 0.41, 1.0), 0.40, 0.85,
        p_dir / "T_Ashen_GothicPlate_D.png",
        p_dir / "T_Ashen_GothicPlate_N_GL_preview.png",
        p_dir / "T_Ashen_GothicPlate_ARM.png",
    )
    mat_gaunt = make_mat(
        "QA_GothicGauntlets", (0.35, 0.37, 0.41, 1.0), 0.39, 0.85,
        g_dir / "T_Ashen_GothicGauntlets_D.png",
        g_dir / "T_Ashen_GothicGauntlets_N_GL_preview.png",
        g_dir / "T_Ashen_GothicGauntlets_ARM.png",
    )
    for k in ("Gothic_Plate_Chest", "Gothic_Plate_Legs", "Gothic_Plate_Boots", "Gothic_Plate_Helm"):
        gear[k].data.materials.clear()
        gear[k].data.materials.append(mat_plate)
    gear["Gothic_Plate_Gauntlets"].data.materials.clear()
    gear["Gothic_Plate_Gauntlets"].data.materials.append(mat_gaunt)

    # Bind calibrated 1K Notch B woven wool textures onto Frontier_Hood & Pyro_Mask_Hood slot 0
    hw_dir = REPO_ROOT / "ArtSource" / "Textures" / "Golden" / "Headwear"
    mat_fhood = make_mat(
        "QA_FrontierHood", (0.055, 0.048, 0.040, 1.0), 0.92, 0.0,
        hw_dir / "T_Ashen_FrontierHood_D.png",
        hw_dir / "T_Ashen_FrontierHood_N.png",
        hw_dir / "T_Ashen_FrontierHood_ARM.png",
    )
    mat_phood = make_mat(
        "QA_PyroHood", (0.055, 0.022, 0.020, 1.0), 0.93, 0.0,
        hw_dir / "T_Ashen_PyroHood_D.png",
        hw_dir / "T_Ashen_PyroHood_N.png",
        hw_dir / "T_Ashen_PyroHood_ARM.png",
    )
    if gear["Frontier_Hood"].data.materials:
        gear["Frontier_Hood"].data.materials[0] = mat_fhood
    if gear["Pyro_Mask_Hood"].data.materials:
        gear["Pyro_Mask_Hood"].data.materials[0] = mat_phood

    # Clean matte gambeson material for sellsword / hood panels
    gamb_raw = REPO_ROOT / "ArtSource" / "Meshy" / "starter_gambeson_v1" / "extracted" / "Meshy_AI_model_20261205_image-to-3d-texture_fbx" / "Meshy_AI_model_20261205_image-to-3d-texture.png"
    gear["Meshy_Gambeson"].data.materials.clear()
    gear["Meshy_Gambeson"].data.materials.append(make_mat("QA_Gambeson", (0.28, 0.25, 0.21, 1.0), 0.86, 0.0, gamb_raw if gamb_raw.exists() else None))

    # Run 1P clip-hull leak audit in neutral pose!
    audit_1p_masks(gear)

    cam, cam_data = setup_scene_lighting(scene)

    def show_only(visible_keys, show_head=True, show_body=True):
        john_head.hide_render = not show_head
        john_body.hide_render = not show_body
        for k, o in gear.items():
            o.hide_render = (k not in visible_keys)

    def apply_curled_grip_fingers(arm_obj, enable=True):
        """Curl left & right gauntlet fingers into a real 55-deg combat sword grip to audit ZERO finger spikes!"""
        from mathutils import Euler
        for side in ("l", "r"):
            for fp in ("index", "middle", "ring", "pinky"):
                for idx, deg in (("01", 48.0), ("02", 58.0), ("03", 40.0)):
                    pb = arm_obj.pose.bones.get(f"{fp}_{idx}_{side}")
                    if pb:
                        pb.rotation_mode = "XYZ"
                        pb.rotation_euler = Euler((0.0, 0.0, math.radians(deg if enable else 0.0)), "XYZ")
            for idx, deg in (("02", 26.0), ("03", 32.0)):
                pb = arm_obj.pose.bones.get(f"thumb_{idx}_{side}")
                if pb:
                    pb.rotation_mode = "XYZ"
                    pb.rotation_euler = Euler((0.0, 0.0, math.radians(deg if enable else 0.0)), "XYZ")
        bpy.context.view_layer.update()

    def render_panel(idx, pos, tgt, lens, frame=1, visible_keys=(), show_head=True, show_body=True, curl_fingers=False):
        scene.frame_set(frame)
        apply_curled_grip_fingers(john_arm, enable=curl_fingers)
        show_only(visible_keys, show_head=show_head, show_body=show_body)
        aim(cam, cam_data, pos, tgt, lens)
        p = tmp_dir / f"p_{idx}.png"
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        return bmg.load_png_u8(p)

    # Check which stress pose frames exist on MasterStressPoses (frame 1=neutral, 20=guard/raise, 40=overhead/crouch)
    stress_frame = 20
    if john_arm.animation_data and john_arm.animation_data.action:
        fr_end = int(john_arm.animation_data.action.frame_range[1])
        stress_frame = max(10, min(30, fr_end // 2))
    print(f"[QA] Using neutral frame=1, stress_frame={stress_frame}", flush=True)

    plate_set = ("Gothic_Plate_Chest", "Gothic_Plate_Legs", "Gothic_Plate_Boots", "Gothic_Plate_Gauntlets", "Gothic_Plate_Helm")
    skirm_set = ("Meshy_Gambeson", "Starter_Trousers", "Starter_Boots", "Starter_Gloves", "Starter_Belt", "Kettle_Helm")
    hood_set  = ("Meshy_Gambeson", "Starter_Trousers", "Starter_Boots", "Starter_Gloves", "Starter_Belt", "Frontier_Hood")
    pyro_set  = ("Meshy_Gambeson", "Starter_Trousers", "Starter_Boots", "Starter_Gloves", "Starter_Belt", "Pyro_Mask_Hood")

    # 6 panels (3 cols x 2 rows = 2400x1200):
    # P0: Neutral Plate | P1: Stress Pose + Curled Grip Plate | P2: CURLED Gauntlet Hand Close-Up (proving 0 finger spikes!)
    # P3: Kettle Helm (eyes visible!) | P4: Draped Frontier Hood over Gambeson | P5: Draped Dark Soot-Crimson Pyro Mask Hood
    p0 = render_panel(0, (0.95, -2.65, 1.20), (0.0, 0.0, 0.98), 52.0, frame=1, visible_keys=plate_set, show_head=False, show_body=True, curl_fingers=False)
    p1 = render_panel(1, (1.05, -2.55, 1.35), (0.0, 0.0, 1.12), 52.0, frame=stress_frame, visible_keys=plate_set, show_head=False, show_body=True, curl_fingers=True)
    # Aim close-up directly at posed left hand world location on neutral+curled grip!
    scene.frame_set(1)
    apply_curled_grip_fingers(john_arm, enable=True)
    hand_w = john_arm.matrix_world @ john_arm.pose.bones["hand_l"].head
    p2 = render_panel(2, (hand_w.x + 0.34, hand_w.y - 0.56, hand_w.z + 0.14), (hand_w.x + 0.01, hand_w.y - 0.03, hand_w.z - 0.04), 72.0, frame=1, visible_keys=plate_set, show_head=False, show_body=True, curl_fingers=True)
    p3 = render_panel(3, (0.38, -0.86, 1.82), (0.0, -0.02, 1.74), 72.0, frame=1, visible_keys=skirm_set, show_head=True, show_body=True, curl_fingers=False)
    p4 = render_panel(4, (0.46, -0.96, 1.78), (0.0, -0.02, 1.68), 68.0, frame=stress_frame, visible_keys=hood_set, show_head=True, show_body=True, curl_fingers=False)
    p5 = render_panel(5, (0.46, -0.96, 1.78), (0.0, -0.02, 1.68), 68.0, frame=stress_frame, visible_keys=pyro_set, show_head=False, show_body=True, curl_fingers=False)

    top = np.concatenate([p0, p1, p2], axis=1)
    bot = np.concatenate([p3, p4, p5], axis=1)
    sheet = np.concatenate([top, bot], axis=0)
    out_sheet = out_dir / "blender_mannequin_gear_qa.png"
    bmg.save_png(sheet, out_sheet)
    print(f"BLENDER_MANNEQUIN_QA_OK sheet={out_sheet}", flush=True)


if __name__ == "__main__":
    main()
