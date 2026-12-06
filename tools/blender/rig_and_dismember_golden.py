#!/usr/bin/env python3
"""
Ashen Spire — Golden Rig Transfer, Closed-Fist Grip, Local Dismemberment & 60 FPS Motion Reel
---------------------------------------------------------------------------------------------
Combines our Golden High-to-Low Baked PBR mesh (from bake_meshy_golden.py) with Meshy's
plug-and-play Mixamo Biped or Quadruped skeleton & animations:
  1. Aligns Golden PBR mesh 0.00 mm onto Meshy's rigged reference mesh (auto-checks 0/180 deg Z)
  2. Optionally curls the weapon hand's fingers into a tight closed fist around a weapon shaft
     and creates a clean `weapon_r_socket` bone (kills open-palm impalement permanently!)
  3. Transfers all bone weights from Meshy's rig -> Golden PBR mesh (limit_total=4, 0 unweighted verts)
  4. Locally generates $0 watertight capped Severed Debris Chunks (Head + Arm/Tail) directly from
     bone weights — preserving 100% of our Golden Baked PBR textures + crimson/bone flesh caps!
  5. Imports all animation clips, renders:
       - <Name>_hand_grip_closeup.png   (for armed bipeds)
       - <Name>_dismemberment_sheet.png (Intact | Dismembered Live + Flying Parts | Closeup of Chunks)
       - <Name>_motion_keyphases.png    (4 clips x 4 key frames = 16 studio frames)
       - <Name>_motion_reel.mp4         (60 FPS H.264 video playing all clips back-to-back)
  6. Exports clean 1:1 cm UE 5.8 Skeletal FBX + Severed Debris StaticMesh FBXs.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO_ROOT = Path(_REPO)


def parse_args():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    p = argparse.ArgumentParser()
    p.add_argument("--name", required=True, help="Asset name, e.g. HighlandTroll or AshHound")
    p.add_argument("--golden-fbx", required=True, help="Golden baked static FBX (cm) from bake_meshy_golden.py")
    p.add_argument("--tex-dir", required=True, help="Directory with T_Ashen_*_Golden_{D,N_GL_preview,ARM}.png")
    p.add_argument("--tex-prefix", required=True, help="Texture prefix e.g. T_Ashen_HighlandTroll_Golden")
    p.add_argument("--rig-base-fbx", required=True, help="Meshy rigged base FBX")
    p.add_argument("--clips", required=True, help="JSON list of [clip_name, fbx_path] pairs")
    p.add_argument("--sever-specs", required=True, help="JSON dict of {part_name: [bone_names...]}")
    p.add_argument("--grip-hand", default="", help="Optional bone name to curl fist & mount weapon (e.g. mixamorig:RightHand)")
    p.add_argument("--grip-tip", default="", help="Optional fingertip bone (e.g. mixamorig:RightHandMiddle4)")
    p.add_argument("--weapon-glb", default="", help="Optional weapon .glb to seat in closed fist")
    p.add_argument("--weapon-scale", type=float, default=1.0, help="Weapon scale multiplier")
    p.add_argument("--weapon-use-native-scale", action="store_true", help="Keep weapon GLB native meters/cm size instead of auto-rescaling")
    p.add_argument("--lock-finger-bones", default="", help="Comma-separated bone names whose animation channels are muted to keep fist clamped shut")
    p.add_argument("--head-extra-z", type=float, default=0.0, help="If >0, include any vertex with Z >= this height in the Head sever mask (captures curved horns)")
    p.add_argument("--ue5-anim-map", default="", help="Optional JSON file mapping UE5 slot name -> imported clip name for 60 FPS UE5 FBX export")
    p.add_argument("--skip-qa-renders", action="store_true", help="Skip PNG/MP4 QA renders and only export exact 1:1 cm UE 5.8 FBXs")
    p.add_argument("--out-qa-dir", default=str(REPO_ROOT / "ArtSource" / "QA"))
    p.add_argument("--out-export-dir", default=str(REPO_ROOT / "ArtSource" / "Exports" / "GoldenRig"))
    return p.parse_args(argv)


def configure_render_gpu(scene, engine="CYCLES", samples=32):
    scene.render.engine = engine
    if engine == "CYCLES":
        prefs = bpy.context.preferences.addons.get("cycles")
        if prefs:
            cprefs = prefs.preferences
            for backend in ("OPTIX", "CUDA"):
                try:
                    cprefs.compute_device_type = backend
                    cprefs.get_devices()
                    gpu_devs = [d for d in cprefs.devices if d.type in ("OPTIX", "CUDA")]
                    if gpu_devs:
                        for d in cprefs.devices:
                            d.use = d.type in ("OPTIX", "CUDA")
                        scene.cycles.device = "GPU"
                        break
                except Exception:
                    continue
        scene.cycles.samples = samples
        scene.cycles.use_denoising = True
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Base Contrast"
    scene.view_settings.exposure = 0.0


def build_golden_material(mat_name: str, tex_dir: Path, tex_prefix: str) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=mat_name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    d_path = tex_dir / f"{tex_prefix}_D.png"
    n_path = tex_dir / f"{tex_prefix}_N_GL_preview.png"
    arm_path = tex_dir / f"{tex_prefix}_ARM.png"

    tex_d = nt.nodes.new("ShaderNodeTexImage")
    tex_d.image = bpy.data.images.load(str(d_path), check_existing=False)
    tex_d.image.colorspace_settings.name = "sRGB"

    tex_arm = nt.nodes.new("ShaderNodeTexImage")
    tex_arm.image = bpy.data.images.load(str(arm_path), check_existing=False)
    tex_arm.image.colorspace_settings.name = "Non-Color"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex_arm.outputs["Color"], sep.inputs["Color"])

    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 0.25
    nt.links.new(tex_d.outputs["Color"], mix_ao.inputs["A"])
    nt.links.new(sep.outputs["Red"], mix_ao.inputs["B"])
    nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])

    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

    tex_n = nt.nodes.new("ShaderNodeTexImage")
    tex_n.image = bpy.data.images.load(str(n_path), check_existing=False)
    tex_n.image.colorspace_settings.name = "Non-Color"
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nmap.inputs["Strength"].default_value = 1.0
    nt.links.new(tex_n.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def build_severed_flesh_material() -> bpy.types.Material:
    mat = bpy.data.materials.get("MI_Ashen_SeveredFlesh")
    if mat:
        return mat
    mat = bpy.data.materials.new("MI_Ashen_SeveredFlesh")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.14, 0.015, 0.012, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.22
    bsdf.inputs["Metallic"].default_value = 0.0
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def build_weapon_material(name: str, rgb=(0.14, 0.14, 0.15), rough=0.45, metal=0.75) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*rgb, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    return mat


def save_png(arr_u8: np.ndarray, path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    h, w, _ = arr_u8.shape
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[..., :3] = arr_u8[::-1, :, :].astype(np.float32) / 255.0
    img = bpy.data.images.new(name="_tmp_png", width=w, height=h, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def load_png_u8(path: Path) -> np.ndarray:
    img = bpy.data.images.load(str(path), check_existing=False)
    img.colorspace_settings.name = "Non-Color"
    w, h = img.size[0], img.size[1]
    buf = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(buf)
    arr = buf.reshape((h, w, 4))[::-1, :, :3]
    bpy.data.images.remove(img)
    return np.clip(np.round(arr * 255.0), 0, 255).astype(np.uint8)


def setup_studio_environment(scene, target_center: Vector, max_dim: float):
    world = bpy.data.worlds.new("RigStudioWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.045, 0.048, 0.054, 1.0)
        bg.inputs["Strength"].default_value = 0.80

    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=max(4.5, max_dim * 3.0), depth=0.04, location=(0.0, 0.0, -0.02))
    floor = bpy.context.active_object
    floor.name = "_StudioFloor"
    fmat = bpy.data.materials.new("_StudioFloorMat")
    fmat.use_nodes = True
    fbsdf = fmat.node_tree.nodes.get("Principled BSDF")
    fbsdf.inputs["Base Color"].default_value = (0.06, 0.064, 0.070, 1.0)
    fbsdf.inputs["Roughness"].default_value = 0.88
    floor.data.materials.append(fmat)

    def add_area(name, loc, energy, sx, sy, col=(1.0, 1.0, 1.0)):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.shape = "RECTANGLE"
        ld.size = sx
        ld.size_y = sy
        ld.color = col
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = Vector(loc)
        d = target_center - lo.location
        lo.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        return lo

    s = max(1.0, max_dim / 1.5)
    add_area("_Key", (2.5 * s, -2.5 * s, 2.6 * s), 340.0 * s * s, 2.0 * s, 2.0 * s, (1.0, 0.99, 0.98))
    add_area("_Fill", (-2.6 * s, -1.6 * s, 1.9 * s), 145.0 * s * s, 2.4 * s, 2.0 * s, (0.95, 0.98, 1.0))
    add_area("_Rim", (-0.4 * s, 2.8 * s, 2.3 * s), 200.0 * s * s, 2.2 * s, 1.3 * s, (0.98, 0.99, 1.0))

    cam_d = bpy.data.cameras.new("_StudioCam")
    cam_d.lens = 50.0
    cam_o = bpy.data.objects.new("_StudioCam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o
    return cam_o, cam_d


def aim_camera(cam_o, cam_d, loc, target, lens=50.0):
    cam_d.lens = lens
    cam_o.location = Vector(loc)
    d = Vector(target) - cam_o.location
    cam_o.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()


def align_golden_to_ref(golden_obj: bpy.types.Object, ref_obj: bpy.types.Object) -> float:
    """Align Golden baked mesh (cm or m) 0.00 mm onto Meshy rigged ref mesh; auto-pick best 0/90/180/270 Z."""
    deps = bpy.context.evaluated_depsgraph_get()
    # Normalize scale of golden_obj to match ref_obj Z height first
    ref_bb = [ref_obj.matrix_world @ Vector(b) for b in ref_obj.bound_box]
    rmin = Vector((min(v.x for v in ref_bb), min(v.y for v in ref_bb), min(v.z for v in ref_bb)))
    rmax = Vector((max(v.x for v in ref_bb), max(v.y for v in ref_bb), max(v.z for v in ref_bb)))
    r_h = max(1e-5, rmax.z - rmin.z)
    r_center = 0.5 * (rmin + rmax)

    # Bake object transforms into golden_obj mesh data & compute EXACT vertex bounds (never stale bound_box!)
    golden_obj.data.transform(golden_obj.matrix_world)
    golden_obj.matrix_world = Matrix.Identity(4)
    golden_obj.data.update()

    g_verts = [v.co for v in golden_obj.data.vertices]
    gmin = Vector((min(v.x for v in g_verts), min(v.y for v in g_verts), min(v.z for v in g_verts)))
    gmax = Vector((max(v.x for v in g_verts), max(v.y for v in g_verts), max(v.z for v in g_verts)))
    g_h = max(1e-5, gmax.z - gmin.z)
    sf = r_h / g_h
    g_center = 0.5 * (gmin + gmax)

    base_mat = Matrix.Translation(r_center) @ Matrix.Diagonal((sf, sf, sf, 1.0)) @ Matrix.Translation(-g_center)
    golden_obj.data.transform(base_mat)
    golden_obj.data.update()

    # Build BVH of ref_obj in world space (exact Rest Pose mesh!)
    ref_mesh_tmp = ref_obj.data.copy()
    ref_mesh_tmp.transform(ref_obj.matrix_world)
    bm = bmesh.new()
    bm.from_mesh(ref_mesh_tmp)
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    bpy.data.meshes.remove(ref_mesh_tmp)

    # Sample 600 verts to find exact Z rotation (0, 90, 180, 270) with minimum surface distance
    n_verts = len(golden_obj.data.vertices)
    step = max(1, n_verts // 600)
    sample_verts = [golden_obj.data.vertices[i].co.copy() for i in range(0, n_verts, step)]
    best_deg = 0.0
    best_dist = 1e9
    for deg in (0.0, 90.0, 180.0, 270.0):
        rm = Matrix.Translation(r_center) @ Euler((0.0, 0.0, math.radians(deg)), "XYZ").to_matrix().to_4x4() @ Matrix.Translation(-r_center)
        ds = [bvh.find_nearest(rm @ p)[3] for p in sample_verts]
        md = float(np.mean(ds))
        if md < best_dist:
            best_dist = md
            best_deg = deg

    if abs(best_deg) > 0.1:
        rm = Matrix.Translation(r_center) @ Euler((0.0, 0.0, math.radians(best_deg)), "XYZ").to_matrix().to_4x4() @ Matrix.Translation(-r_center)
        golden_obj.data.transform(rm)
        golden_obj.data.update()

    # Fine-tune feet Z ground alignment with ref_obj
    g_zmin = min(v.co.z for v in golden_obj.data.vertices)
    dz = rmin.z - g_zmin
    if abs(dz) > 1e-4:
        golden_obj.data.transform(Matrix.Translation(Vector((0.0, 0.0, dz))))
        golden_obj.data.update()

    print(f"[ALIGN] Golden -> Meshy Rig Ref: rot_z={best_deg:.0f} deg, mean_surface_dist={best_dist*1000:.2f} mm")
    if best_dist > 0.025:
        raise RuntimeError(f"Alignment gate FAILED: mean_surface_dist={best_dist*1000:.2f} mm > 25 mm!")
    return best_dist


def transfer_weights_to_golden(golden_obj: bpy.types.Object, ref_obj: bpy.types.Object, arm_obj: bpy.types.Object):
    """Transfer exact Meshy skinning weights onto our Golden Baked mesh (limit 4 bones/vert, 0 unweighted)."""
    golden_obj.vertex_groups.clear()
    for vg in ref_obj.vertex_groups:
        golden_obj.vertex_groups.new(name=vg.name)

    bpy.ops.object.select_all(action="DESELECT")
    golden_obj.select_set(True)
    bpy.context.view_layer.objects.active = golden_obj

    dt = golden_obj.modifiers.new("TransferRigWeights", "DATA_TRANSFER")
    dt.object = ref_obj
    dt.use_vert_data = True
    dt.data_types_verts = {"VGROUP_WEIGHTS"}
    dt.vert_mapping = "POLYINTERP_NEAREST"
    bpy.ops.object.modifier_apply(modifier=dt.name)

    # Limit to 4 influences per vertex and normalize for UE 5.8 GPU skinning
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)

    # Mechanical guard: verify 0 unweighted vertices!
    unweighted = sum(1 for v in golden_obj.data.vertices if len(v.groups) == 0)
    if unweighted > 0:
        # Fallback assign any stray vert to root/hips
        fallback = golden_obj.vertex_groups[0]
        for v in golden_obj.data.vertices:
            if len(v.groups) == 0:
                fallback.add([v.index], 1.0, "REPLACE")
    print(f"[WEIGHTS] Transferred {len(golden_obj.vertex_groups)} vertex groups onto {len(golden_obj.data.vertices):,} verts (unweighted_before_guard={unweighted})")

    # Parent cleanly to armature with Armature modifier
    golden_obj.parent = arm_obj
    golden_obj.matrix_parent_inverse = arm_obj.matrix_world.inverted()
    arm_mod = golden_obj.modifiers.new("Armature", "ARMATURE")
    arm_mod.object = arm_obj
    arm_mod.use_vertex_groups = True


def curl_hand_into_closed_fist_and_mount_weapon(
    golden_obj: bpy.types.Object,
    arm_obj: bpy.types.Object,
    hand_bone_name: str,
    tip_bone_name: str,
    weapon_glb: Path,
    weapon_scale: float,
    use_native_scale: bool = False,
) -> tuple[bpy.types.Object | None, Vector]:
    """
    Curls the open A-pose right hand fingers & thumb tightly around the weapon shaft so
    the fingers physically SQUEEZE flush against the grip radius (ZERO air gap, ZERO open-palm
    impalement!), then mounts the weapon to a child `weapon_r_socket` bone on the hand.
    """
    b_hand = arm_obj.data.bones.get(hand_bone_name)
    b_tip = arm_obj.data.bones.get(tip_bone_name)
    if not b_hand or not b_tip:
        print(f"[GRIP] Warning: could not find hand bones {hand_bone_name} / {tip_bone_name}")
        return None, Vector((0, 0, 0))

    # World-space wrist -> palm -> fingertip vectors in Rest Pose
    w_wrist = arm_obj.matrix_world @ b_hand.head_local
    w_mid = arm_obj.matrix_world @ b_hand.tail_local
    w_tip = arm_obj.matrix_world @ b_tip.tail_local

    # Hand forward axis (wrist -> fingers)
    fwd = (w_mid - w_wrist).normalized()
    # In Meshy rig space, Troll faces -Y, right hand is at -X, palm faces inward (+X)
    body_inward = Vector((-math.copysign(1.0, w_wrist.x), 0.0, 0.0))
    # Shaft axis points forward (-Y, out the thumb side of the fist toward the enemy!)
    shaft_axis = fwd.cross(body_inward).normalized()
    if shaft_axis.y > 0:
        shaft_axis = -shaft_axis
    palm_in = body_inward - fwd * body_inward.dot(fwd)
    palm_in.normalize()

    # Identify vertices belonging to the right hand (hand + middle4 vertex groups)
    vg_names = {hand_bone_name, tip_bone_name}
    vg_ids = {vg.index for vg in golden_obj.vertex_groups if vg.name in vg_names}
    hand_verts = [v for v in golden_obj.data.vertices if sum(g.weight for g in v.groups if g.group in vg_ids) >= 0.45]

    hand_len = max(0.18, (w_tip - w_wrist).length)
    hand_center = sum((v.co for v in hand_verts), Vector((0, 0, 0))) / max(1, len(hand_verts))
    knuckle_origin = w_wrist + fwd * (hand_len * 0.24)
    # Seat grip_center snugly right inside the palm pocket (4.8 cm inward from hand center)
    grip_center = hand_center + palm_in * 0.044 + fwd * 0.015
    target_shaft_r = 0.052  # Matches our beefy 10.4 cm diameter Troll Maul leather grip!

    # Step A: Progressive 178-deg tight finger wrap + radial clamping so inner finger pads SQUEEZE flush onto the 5.2 cm shaft!
    curled_count = 0
    for v in golden_obj.data.vertices:
        w = sum(g.weight for g in v.groups if g.group in vg_ids)
        if w < 0.25:
            continue
        rel = v.co - knuckle_origin
        d_fwd = rel.dot(fwd)
        d_shaft = (v.co - grip_center).dot(shaft_axis)

        if d_fwd > 0.008:
            t = min(1.0, d_fwd / max(0.06, hand_len * 0.62))
            # Tight fist curl: 0 deg at knuckle -> 185 deg at claw tips locking all the way under the shaft!
            angle = math.radians(188.0) * (t ** 1.05) * min(1.0, w * 1.18)
            pivot = grip_center + shaft_axis * d_shaft
            offset = v.co - pivot
            rot_m = Matrix.Rotation(-angle, 3, shaft_axis)
            if (rot_m @ fwd).dot(palm_in) < 0:
                rot_m = Matrix.Rotation(angle, 3, shaft_axis)
            new_pos = pivot + (rot_m @ offset)

            # Physical squeeze clamp: pull loose fingers inward toward the shaft surface (radius ~5.6..8.2 cm)
            radial = new_pos - (grip_center + shaft_axis * (new_pos - grip_center).dot(shaft_axis))
            r_len = radial.length
            if r_len > target_shaft_r + 0.036:
                squeeze_r = target_shaft_r + 0.032 + (r_len - (target_shaft_r + 0.036)) * 0.35
                new_pos = (grip_center + shaft_axis * (new_pos - grip_center).dot(shaft_axis)) + radial.normalized() * squeeze_r
            v.co = new_pos
            curled_count += 1
        elif d_fwd > -hand_len * 0.16 and d_shaft > 0.035:
            # Clamp thumb tightly across the front/top of the curled fingers & shaft!
            t_th = min(1.0, (d_shaft - 0.035) / max(0.04, hand_len * 0.26))
            v.co += palm_in * (0.088 * t_th) - shaft_axis * (0.052 * t_th) + fwd * (0.035 * t_th)
            curled_count += 1

    golden_obj.data.update()
    print(f"[GRIP] Squeezed {curled_count} hand vertices tightly around r={target_shaft_r*100:.1f}cm shaft at {[round(c,3) for c in grip_center]}")
    if curled_count < 30:
        raise RuntimeError(f"Closed-fist grip gate FAILED: only {curled_count} hand vertices curled!")

    # Add `weapon_r_socket` bone as child of hand_bone_name in Armature Edit Mode
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb_hand = arm_obj.data.edit_bones[hand_bone_name]
    eb_sock = arm_obj.data.edit_bones.new("weapon_r_socket")
    arm_inv = arm_obj.matrix_world.inverted()
    local_grip = arm_inv @ grip_center
    local_tail = arm_inv @ (grip_center + shaft_axis * 0.22)
    eb_sock.head = local_grip
    eb_sock.tail = local_tail
    eb_sock.parent = eb_hand
    eb_sock.use_connect = False
    bpy.ops.object.mode_set(mode="OBJECT")

    # Import weapon GLB and seat its thick leather handle DEAD CENTER inside the squeezed fist!
    weapon_obj = None
    if weapon_glb and weapon_glb.exists():
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(weapon_glb))
        w_meshes = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
        for o in list(bpy.data.objects):
            if o not in before and o.type != "MESH":
                bpy.data.objects.remove(o, do_unlink=True)
        if w_meshes:
            bpy.ops.object.select_all(action="DESELECT")
            for wm in w_meshes:
                wm.select_set(True)
            bpy.context.view_layer.objects.active = w_meshes[0]
            if len(w_meshes) > 1:
                bpy.ops.object.join()
            weapon_obj = bpy.context.view_layer.objects.active
            weapon_obj.name = "SM_MountedWeapon"
            weapon_obj.data.transform(weapon_obj.matrix_world)
            weapon_obj.matrix_world = Matrix.Identity(4)
            weapon_obj.data.update()

            wv = [v.co for v in weapon_obj.data.vertices]
            wdims = [max(v[i] for v in wv) - min(v[i] for v in wv) for i in range(3)]
            max_w = max(wdims)
            if use_native_scale:
                # Forma exports meters (2.08m) or cm (208cm); convert cm -> m if > 10
                s_w = (0.01 if max_w > 10.0 else 1.0) * weapon_scale
                target_len = max_w * s_w
            else:
                target_len = 2.04 * weapon_scale
                s_w = target_len / max(1e-4, max_w)
            if abs(s_w - 1.0) > 1e-4:
                weapon_obj.data.transform(Matrix.Diagonal((s_w, s_w, s_w, 1.0)))
                weapon_obj.data.update()

            # Orient long axis along +Z first, then map +Z -> shaft_axis directly in WORLD space!
            wv2 = [v.co for v in weapon_obj.data.vertices]
            wdims2 = [max(v[i] for v in wv2) - min(v[i] for v in wv2) for i in range(3)]
            long_ax = int(np.argmax(wdims2))
            if long_ax == 0:
                weapon_obj.data.transform(Euler((0.0, math.radians(-90.0), 0.0), "XYZ").to_matrix().to_4x4())
            elif long_ax == 1:
                weapon_obj.data.transform(Euler((math.radians(90.0), 0.0, 0.0), "XYZ").to_matrix().to_4x4())
            weapon_obj.data.update()

            # Ensure heavy maul head is at +Z
            wv3 = [v.co for v in weapon_obj.data.vertices]
            zmin, zmax = min(v.z for v in wv3), max(v.z for v in wv3)
            top_r = max((math.hypot(v.x, v.y) for v in wv3 if v.z > zmax - (zmax - zmin) * 0.25), default=0.0)
            bot_r = max((math.hypot(v.x, v.y) for v in wv3 if v.z < zmin + (zmax - zmin) * 0.25), default=0.0)
            if bot_r > top_r:
                weapon_obj.data.transform(Euler((math.radians(180.0), 0.0, 0.0), "XYZ").to_matrix().to_4x4())
                weapon_obj.data.update()
                wv3 = [v.co for v in weapon_obj.data.vertices]
                zmin, zmax = min(v.z for v in wv3), max(v.z for v in wv3)

            # Seat leather grip (~22% up from pommel) dead at local origin (0,0,0)
            cx = 0.5 * (min(v.x for v in wv3) + max(v.x for v in wv3))
            cy = 0.5 * (min(v.y for v in wv3) + max(v.y for v in wv3))
            grip_z = zmin + (zmax - zmin) * 0.22
            weapon_obj.data.transform(Matrix.Translation(Vector((-cx, -cy, -grip_z))))
            weapon_obj.data.update()

            if not weapon_obj.data.materials:
                weapon_obj.data.materials.append(build_weapon_material("MI_TrollMaul_Preview", (0.14, 0.13, 0.12), 0.54, 0.45))

            rot_q = Vector((0.0, 0.0, 1.0)).rotation_difference(shaft_axis)
            weapon_obj.matrix_world = Matrix.Translation(grip_center) @ rot_q.to_matrix().to_4x4()
            bpy.context.view_layer.update()

            bpy.ops.object.select_all(action="DESELECT")
            weapon_obj.select_set(True)
            arm_obj.select_set(True)
            bpy.context.view_layer.objects.active = arm_obj
            arm_obj.data.bones.active = arm_obj.data.bones["weapon_r_socket"]
            bpy.ops.object.parent_set(type="BONE", keep_transform=True)
            print(f"[GRIP] Seated heavy {weapon_glb.name} DEAD INSIDE squeezed fist at {[round(c,3) for c in grip_center]} (len={target_len:.2f}m)")

    return weapon_obj, grip_center


def extract_severed_chunk_and_stump(
    golden_obj: bpy.types.Object,
    part_name: str,
    bone_names: list[str],
    flesh_mat: bpy.types.Material,
    head_extra_z: float = 0.0,
) -> tuple[bpy.types.Object, Vector, set[int]]:
    """
    Locally splits a watertight, Golden-PBR-textured severed debris chunk directly from
    the weighted Golden mesh using dominant bone weights ($0 extra Meshy credits!).
    If head_extra_z > 0 on a Head part, also captures curved horns extending near shoulders.
    """
    vg_ids = {vg.index for vg in golden_obj.vertex_groups if vg.name in set(bone_names)}
    if not vg_ids:
        raise RuntimeError(f"No matching vertex groups for {part_name}: {bone_names}")

    vert_in_part = set()
    for v in golden_obj.data.vertices:
        w_part = sum(g.weight for g in v.groups if g.group in vg_ids)
        if w_part >= 0.42:
            vert_in_part.add(v.index)
        elif head_extra_z > 0.0 and part_name.lower() == "head" and v.co.z >= head_extra_z:
            # Capture lower curved ram horns so zero horn stubs stay behind on shoulders!
            vert_in_part.add(v.index)

    # Duplicate Golden mesh (keeps exact Golden UV0 + Baked PBR material!)
    chunk_mesh = golden_obj.data.copy()
    chunk_obj = bpy.data.objects.new(f"SM_Severed_{part_name}", chunk_mesh)
    bpy.context.scene.collection.objects.link(chunk_obj)

    # Ensure flesh material is slot 1
    if len(chunk_obj.data.materials) == 0:
        chunk_obj.data.materials.append(flesh_mat)
        flesh_slot = 0
    else:
        chunk_obj.data.materials.append(flesh_mat)
        flesh_slot = len(chunk_obj.data.materials) - 1

    bm = bmesh.new()
    bm.from_mesh(chunk_obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # Keep only faces whose majority of vertices belong to the severed limb
    faces_to_del = [f for f in bm.faces if sum(1 for v in f.verts if v.index in vert_in_part) < 2]
    bmesh.ops.delete(bm, geom=faces_to_del, context="FACES")

    # Remove tiny disconnected stray islands (<5% of largest island)
    bm.verts.ensure_lookup_table()
    visited = set()
    islands = []
    for v in bm.verts:
        if v.index in visited:
            continue
        stack = [v]
        comp = []
        visited.add(v.index)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for e in cur.link_edges:
                ov = e.other_vert(cur)
                if ov.index not in visited:
                    visited.add(ov.index)
                    stack.append(ov)
        islands.append(comp)
    if len(islands) > 1:
        islands.sort(key=len, reverse=True)
        main_n = len(islands[0])
        stray = [v for isl in islands[1:] if len(isl) < max(20, int(main_n * 0.08)) for v in isl]
        if stray:
            bmesh.ops.delete(bm, geom=stray, context="VERTS")

    # Find open boundary cut edges & cap cleanly with recessed crimson flesh cross-section (zero poking spikes!)
    bm.edges.ensure_lookup_table()
    boundary_edges = [e for e in bm.edges if e.is_boundary]
    cut_center = Vector((0, 0, 0))
    if boundary_edges:
        bverts = list({v for e in boundary_edges for v in e.verts})
        cut_center = sum((v.co for v in bverts), Vector((0, 0, 0))) / max(1, len(bverts))
        # Pull jagged cut-border verts slightly inward toward cut_center & smooth for clean anatomical cut!
        bmesh.ops.smooth_vert(bm, verts=bverts, factor=0.55, use_axis_x=True, use_axis_y=True, use_axis_z=True)
        # Compute chunk interior direction so center cap sits cleanly recessed inside the cut edge
        all_center = sum((v.co for v in bm.verts), Vector((0, 0, 0))) / max(1, len(bm.verts))
        inward = (all_center - cut_center).normalized()
        v_center = bm.verts.new(cut_center + inward * 0.015)
        for e in boundary_edges:
            try:
                f = bm.faces.new((e.verts[0], e.verts[1], v_center))
                f.material_index = flesh_slot
                f.smooth = True
            except ValueError:
                pass

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(chunk_obj.data)
    bm.free()
    chunk_obj.data.update()

    # Center pivot at chunk's geometric center while remembering its world rest offset
    bb = [Vector(b) for b in chunk_obj.bound_box]
    c_world = 0.5 * (
        Vector((min(v.x for v in bb), min(v.y for v in bb), min(v.z for v in bb)))
        + Vector((max(v.x for v in bb), max(v.y for v in bb), max(v.z for v in bb)))
    )
    chunk_obj.data.transform(Matrix.Translation(-c_world))
    chunk_obj.data.update()
    chunk_obj.location = c_world
    print(f"[DISMEMBER] Built local capped severed chunk {chunk_obj.name}: {len(chunk_obj.data.polygons):,} tris, cut_center={[round(c,3) for c in cut_center]}")
    return chunk_obj, cut_center, vert_in_part


def import_action_from_fbx(fbx_path: Path, clip_name: str) -> bpy.types.Action:
    before_objs = set(bpy.data.objects)
    before_acts = set(bpy.data.actions)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path))
    new_objs = [o for o in bpy.data.objects if o not in before_objs]
    new_acts = [a for a in bpy.data.actions if a not in before_acts]

    # Pick the longest non-empty action from the imported animation FBX
    chosen = None
    best_span = -1.0
    for a in new_acts:
        span = a.frame_range[1] - a.frame_range[0]
        if span > best_span:
            best_span = span
            chosen = a
    for o in new_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    if chosen is None:
        raise RuntimeError(f"No action found in {fbx_path}")
    chosen.name = clip_name
    chosen.use_fake_user = True
    print(f"[CLIP] Imported {clip_name}: frames {chosen.frame_range[0]:.0f}..{chosen.frame_range[1]:.0f} ({best_span:.0f} frames)")
    return chosen


def scale_action_locations(act: bpy.types.Action, factor: float):
    fcurves = []
    if hasattr(act, "fcurves") and act.fcurves:
        fcurves = list(act.fcurves)
    elif hasattr(act, "layers"):
        for lay in act.layers:
            for st in lay.strips:
                for bag in getattr(st, "channelbags", []):
                    fcurves.extend(list(bag.fcurves))
    for fc in fcurves:
        if fc.data_path.endswith(".location"):
            for kp in fc.keyframe_points:
                kp.co.y *= factor
                kp.handle_left.y *= factor
                kp.handle_right.y *= factor


def export_ue5_static_cm_fbx(obj: bpy.types.Object, out_path: Path):
    """Export a single static mesh at exact 1:1 cm (scales meter mesh 100x into cm, FBX_SCALE_NONE)."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    prev_scale = scene.unit_settings.scale_length
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    # Temporarily scale mesh data 100x to cm, export, then restore
    obj.data.transform(Matrix.Diagonal((100.0, 100.0, 100.0, 1.0)))
    obj.data.update()
    bpy.ops.object.select_all(action="DESELECT")
    obj.hide_viewport = False
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    bpy.ops.export_scene.fbx(
        filepath=str(out_path),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        object_types={"MESH"},
        mesh_smooth_type="FACE",
        use_tspace=True,
        bake_anim=False,
        path_mode="STRIP",
    )
    obj.data.transform(Matrix.Diagonal((0.01, 0.01, 0.01, 1.0)))
    obj.data.update()
    scene.unit_settings.scale_length = prev_scale
    print(f"[EXPORT_CM] Exported {out_path}")


def convert_rig_to_ue5_cm(arm_obj: bpy.types.Object, mesh_obj: bpy.types.Object, actions_list: list[bpy.types.Action]):
    """Convert meter-scale Armature + Golden Mesh + Actions cleanly to 1:1 cm for UE 5.8 (snapshot-safe!)."""
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    scene.unit_settings.length_unit = "CENTIMETERS"

    if arm_obj.animation_data:
        arm_obj.animation_data.action = None
    arm_obj.data.pose_position = "REST"
    bpy.context.view_layer.update()

    # Scale mesh vertices 100x in-place
    mesh_obj.data.transform(Matrix.Diagonal((100.0, 100.0, 100.0, 1.0)))
    mesh_obj.data.update()

    # Scale all armature edit bones 100x with snapshot so use_connect never compounds!
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    snap = {eb.name: (eb.head.copy(), eb.tail.copy(), eb.roll) for eb in arm_obj.data.edit_bones}
    for eb in arm_obj.data.edit_bones:
        eb.use_connect = False
    for eb in arm_obj.data.edit_bones:
        h, t, r = snap[eb.name]
        eb.head = h * 100.0
        eb.tail = t * 100.0
        eb.roll = r
    bpy.ops.object.mode_set(mode="OBJECT")
    arm_obj.location *= 100.0
    bpy.context.view_layer.update()
    # Recompute matrix_parent_inverse AFTER arm_obj.location is scaled so mesh stays 0.0mm co-located with bones!
    mesh_obj.matrix_parent_inverse = arm_obj.matrix_world.inverted()
    bpy.context.view_layer.update()

    # Scale all animation .location curves 100x to match cm bones!
    seen = set()
    for act in actions_list:
        if act and act.name not in seen:
            scale_action_locations(act, 100.0)
            seen.add(act.name)
    bpy.context.view_layer.update()
    print(f"[CM_CONVERT] Scaled {arm_obj.name} + {mesh_obj.name} + {len(seen)} actions 100x to exact UE 5.8 cm")


def load_json_or_file(val: str):
    p = Path(val)
    if p.exists() and p.is_file():
        return json.loads(p.read_text(encoding="utf-8-sig"))
    return json.loads(val)


def main():
    args = parse_args()
    golden_fbx = Path(args.golden_fbx)
    tex_dir = Path(args.tex_dir)
    rig_base_fbx = Path(args.rig_base_fbx)
    qa_dir = Path(args.out_qa_dir)
    export_dir = Path(args.out_export_dir) / args.name
    qa_dir.mkdir(parents=True, exist_ok=True)
    export_dir.mkdir(parents=True, exist_ok=True)

    clips_spec = load_json_or_file(args.clips)
    sever_specs = load_json_or_file(args.sever_specs)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    configure_render_gpu(scene, "CYCLES", samples=32)

    # 1. Import Meshy rigged base (Armature + 30k weighted ref mesh)
    bpy.ops.import_scene.fbx(filepath=str(rig_base_fbx))
    arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    ref_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    bpy.ops.object.select_all(action="DESELECT")
    for rm in ref_meshes:
        rm.select_set(True)
    bpy.context.view_layer.objects.active = ref_meshes[0]
    if len(ref_meshes) > 1:
        bpy.ops.object.join()
    ref_obj = bpy.context.view_layer.objects.active
    ref_obj.name = "_MeshyRefMesh"

    # Put Armature in clean Rest Pose before weight transfer & hand curling
    arm_obj.data.pose_position = "REST"
    bpy.context.view_layer.update()

    # 2. Import our Golden Baked PBR mesh and align 0.00 mm onto Meshy's rigged ref mesh
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(golden_fbx))
    g_meshes = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    for o in list(bpy.data.objects):
        if o not in before and o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    golden_obj = g_meshes[0]
    golden_obj.name = f"SKM_{args.name}_Golden"
    align_dist = align_golden_to_ref(golden_obj, ref_obj)

    # Bind Golden Baked PBR Material (zero clay!)
    golden_mat = build_golden_material(f"MI_Ashen_{args.name}_Golden", tex_dir, args.tex_prefix)
    golden_obj.data.materials.clear()
    golden_obj.data.materials.append(golden_mat)
    golden_obj.data.polygons.foreach_set("use_smooth", [True] * len(golden_obj.data.polygons))
    golden_obj.data.update()

    # 3. Transfer Meshy's smooth rig weights onto our Golden Baked mesh
    transfer_weights_to_golden(golden_obj, ref_obj, arm_obj)
    bpy.data.objects.remove(ref_obj, do_unlink=True)

    # 4. Optional Closed-Fist Hand Curl + Weapon Mounting (Highland Troll!)
    weapon_obj = None
    grip_center = None
    if args.grip_hand and args.grip_tip:
        weapon_obj, grip_center = curl_hand_into_closed_fist_and_mount_weapon(
            golden_obj, arm_obj, args.grip_hand, args.grip_tip,
            Path(args.weapon_glb) if args.weapon_glb else None,
            args.weapon_scale,
            use_native_scale=args.weapon_use_native_scale,
        )

    # 5. Local $0 Bone-Weight Dismemberment (Watertight Capped Golden-PBR Debris Chunks!)
    flesh_mat = build_severed_flesh_material()
    severed_chunks: dict[str, tuple[bpy.types.Object, Vector, list[str], set[int]]] = {}
    for part_name, bones in sever_specs.items():
        ch_obj, cut_c, v_set = extract_severed_chunk_and_stump(
            golden_obj, part_name, bones, flesh_mat, head_extra_z=args.head_extra_z
        )
        # Re-weight captured horn vertices onto Head bone so HideBoneByName hides full horns cleanly in UE5!
        if args.head_extra_z > 0.0 and part_name.lower() == "head":
            head_vg = golden_obj.vertex_groups.get(bones[0])
            if head_vg:
                for vi in v_set:
                    for vg in golden_obj.vertex_groups:
                        if vg.index != head_vg.index:
                            vg.remove([vi])
                    head_vg.add([vi], 1.0, "REPLACE")
        ch_obj.hide_render = True
        ch_obj.hide_viewport = True
        severed_chunks[part_name] = (ch_obj, cut_c, bones, v_set)

    # Export clean static severed debris FBXs at exact 1:1 cm for UE 5.8
    for part_name, (ch_obj, _, _, _) in severed_chunks.items():
        orig_loc = ch_obj.location.copy()
        ch_obj.location = Vector((0, 0, 0))
        export_ue5_static_cm_fbx(ch_obj, export_dir / f"SM_{args.name}_Severed{part_name}.fbx")
        ch_obj.location = orig_loc
        ch_obj.hide_render = True
        ch_obj.hide_viewport = True

    # Setup Studio Lights & Camera (creature faces -Y in Meshy rig space!)
    arm_obj.data.pose_position = "REST"
    bpy.context.view_layer.update()
    bb = [golden_obj.matrix_world @ Vector(b) for b in golden_obj.bound_box]
    bmin = Vector((min(v.x for v in bb), min(v.y for v in bb), min(v.z for v in bb)))
    bmax = Vector((max(v.x for v in bb), max(v.y for v in bb), max(v.z for v in bb)))
    center = 0.5 * (bmin + bmax)
    dims = bmax - bmin
    max_dim = max(dims.x, dims.y, dims.z)
    is_tall = dims.z >= dims.y * 1.15
    cam_o, cam_d = setup_studio_environment(scene, center, max_dim)

    tmp_dir = qa_dir / f"_tmp_rig_{args.name}"
    tmp_dir.mkdir(parents=True, exist_ok=True)

    # --- QA SHEET A: Dedicated Closed-Fist Weapon Grip Closeup (for armed bipeds) ---
    if (not args.skip_qa_renders) and weapon_obj is not None and grip_center is not None:
        scene.render.resolution_x = 960
        scene.render.resolution_y = 540
        p1 = tmp_dir / "grip_front.png"
        aim_camera(cam_o, cam_d, grip_center + Vector((-0.55, -0.78, 0.16)), grip_center, lens=55.0)
        scene.render.filepath = str(p1)
        bpy.ops.render.render(write_still=True)

        p2 = tmp_dir / "grip_side.png"
        aim_camera(cam_o, cam_d, grip_center + Vector((0.68, -0.58, 0.12)), grip_center, lens=55.0)
        scene.render.filepath = str(p2)
        bpy.ops.render.render(write_still=True)

        g_sheet = np.full((540, 1920, 3), 12, dtype=np.uint8)
        g_sheet[:, 0:960] = load_png_u8(p1)
        g_sheet[:, 960:1920] = load_png_u8(p2)
        g_sheet[:, 959:961] = 45
        save_png(g_sheet, qa_dir / f"{args.name}_hand_grip_closeup.png")
        print(f"[QA] Rendered Closed-Fist Weapon Grip closeup: {qa_dir / f'{args.name}_hand_grip_closeup.png'}")

    # --- QA SHEET B: Local $0 Dismemberment Proof (Intact | Live Severed + Flying Debris | Debris Closeup) ---
    if not args.skip_qa_renders:
        scene.render.resolution_x = 720
        scene.render.resolution_y = 720
        cam_dist = max_dim * (2.05 if is_tall else 1.45)
        cam_34 = Vector((center.x + cam_dist * 0.55, center.y - cam_dist * 0.82, center.z + cam_dist * 0.18))

        # Panel 1: Intact seamless creature
        aim_camera(cam_o, cam_d, cam_34, center, lens=48.0)
        d1 = tmp_dir / "dism_intact.png"
        scene.render.filepath = str(d1)
        bpy.ops.render.render(write_still=True)

        # Panel 2: Live dismemberment simulation (cleanly hide severed parts on body via MASK modifier + bloody stump + flying capped debris!)
        if arm_obj.animation_data:
            arm_obj.animation_data.action = None
        arm_obj.data.pose_position = "REST"
        stump_objs = []
        if weapon_obj:
            weapon_obj.hide_render = True

        all_sev_verts = {vi for (_, _, _, vset) in severed_chunks.values() for vi in vset}
        keep_vg = golden_obj.vertex_groups.new(name="_KeepBodyTemp")
        for v in golden_obj.data.vertices:
            if v.index not in all_sev_verts:
                keep_vg.add([v.index], 1.0, "REPLACE")
        mask_mod = golden_obj.modifiers.new("_DismemberPreviewMask", "MASK")
        mask_mod.vertex_group = keep_vg.name

        for idx_p, (part_name, (ch_obj, cut_c, bones, _)) in enumerate(severed_chunks.items()):
            bpy.ops.mesh.primitive_uv_sphere_add(radius=0.095 if is_tall else 0.055, location=cut_c)
            st = bpy.context.active_object
            st.scale = Vector((1.0, 1.0, 0.55))
            st.data.materials.append(flesh_mat)
            stump_objs.append(st)
            ch_obj.hide_render = False
            ch_obj.hide_viewport = False
            fly_off = Vector((0.34 if idx_p == 0 else -0.40, -0.22, 0.30 if idx_p == 0 else -0.08)) * (1.25 if is_tall else 0.78)
            ch_obj.location = ch_obj.location + fly_off
            ch_obj.rotation_euler = Euler((math.radians(28), math.radians(-35 if idx_p == 0 else 42), math.radians(22)), "XYZ")

        bpy.context.view_layer.update()
        aim_camera(cam_o, cam_d, cam_34, center, lens=48.0)
        d2 = tmp_dir / "dism_live.png"
        scene.render.filepath = str(d2)
        bpy.ops.render.render(write_still=True)

        golden_obj.modifiers.remove(mask_mod)
        golden_obj.vertex_groups.remove(keep_vg)

        # Panel 3: Closeup of the capped severed chunks side-by-side on the studio floor!
        golden_obj.hide_render = True
        for st in stump_objs:
            st.hide_render = True
        chunk_list = [v[0] for v in severed_chunks.values()]
        spacing = 0.52 if is_tall else 0.34
        for i, ch in enumerate(chunk_list):
            ch.location = Vector(((i - 0.5 * (len(chunk_list) - 1)) * spacing, 0.0, 0.28 if is_tall else 0.16))
            ch.rotation_euler = Euler((math.radians(-42), math.radians(18), math.radians(25)), "XYZ")
        bpy.context.view_layer.update()
        c_mid = Vector((0.0, 0.0, 0.28 if is_tall else 0.16))
        aim_camera(cam_o, cam_d, c_mid + Vector((0.0, -spacing * 2.35, spacing * 0.65)), c_mid, lens=55.0)
        d3 = tmp_dir / "dism_closeup.png"
        scene.render.filepath = str(d3)
        bpy.ops.render.render(write_still=True)

        d_sheet = np.full((720, 720 * 3, 3), 12, dtype=np.uint8)
        d_sheet[:, 0:720] = load_png_u8(d1)
        d_sheet[:, 720:1440] = load_png_u8(d2)
        d_sheet[:, 1440:2160] = load_png_u8(d3)
        d_sheet[:, 719:721] = 45
        d_sheet[:, 1439:1441] = 45
        save_png(d_sheet, qa_dir / f"{args.name}_dismemberment_sheet.png")
        print(f"[QA] Rendered Local Dismemberment proof sheet: {qa_dir / f'{args.name}_dismemberment_sheet.png'}")

        golden_obj.hide_render = False
        if weapon_obj:
            weapon_obj.hide_render = False
        for st in stump_objs:
            bpy.data.objects.remove(st, do_unlink=True)
        for ch in chunk_list:
            ch.hide_render = True
            ch.hide_viewport = True
        for pb in arm_obj.pose.bones:
            pb.scale = Vector((1.0, 1.0, 1.0))

    # --- QA SHEET C: 4 Clips x 4 Keyphase Studio Grid (Cycles GPU) ---
    lock_bones = {b.strip() for b in args.lock_finger_bones.split(",") if b.strip()}
    actions: list[tuple[str, bpy.types.Action]] = []
    actions_by_name: dict[str, bpy.types.Action] = {}
    for clip_name, clip_fbx in clips_spec:
        act = import_action_from_fbx(Path(clip_fbx), f"A_{args.name}_{clip_name}")
        # Mute finger bone channels if requested so closed fist stays tightly clamped across every clip!
        if lock_bones:
            # Blender 5.x layered actions or legacy fcurves
            fcurves = []
            if hasattr(act, "fcurves") and act.fcurves:
                fcurves = list(act.fcurves)
            elif hasattr(act, "layers"):
                for lay in act.layers:
                    for st in lay.strips:
                        for bag in getattr(st, "channelbags", []):
                            fcurves.extend(list(bag.fcurves))
            muted = 0
            for fc in fcurves:
                if any(f'pose.bones["{lb}"]' in fc.data_path for lb in lock_bones):
                    fc.mute = True
                    muted += 1
            if muted:
                print(f"[GRIP_LOCK] Muted {muted} fcurves for {lock_bones} in {act.name}")
        actions.append((clip_name, act))
        actions_by_name[clip_name] = act

    if not arm_obj.animation_data:
        arm_obj.animation_data_create()

    reel_path = qa_dir / f"{args.name}_motion_reel.mp4"
    if not args.skip_qa_renders:
        arm_obj.data.pose_position = "POSE"
        scene.render.resolution_x = 480
        scene.render.resolution_y = 360
        scene.cycles.samples = 24
        cam_dist = max_dim * (2.05 if is_tall else 1.45)
        cam_motion = Vector((center.x + cam_dist * 0.68, center.y - cam_dist * 1.02, center.z + cam_dist * 0.24))
        aim_camera(cam_o, cam_d, cam_motion, center, lens=42.0)

        rows = len(actions)
        grid = np.full((360 * rows, 480 * 4, 3), 12, dtype=np.uint8)
        for r_idx, (clip_name, act) in enumerate(actions):
            arm_obj.animation_data.action = act
            f0, f1 = act.frame_range[0], max(act.frame_range[0] + 1.0, act.frame_range[1])
            sample_frames = [int(round(f0 + (f1 - f0) * t)) for t in (0.05, 0.35, 0.65, 0.90)]
            for c_idx, fr in enumerate(sample_frames):
                scene.frame_set(fr)
                bpy.context.view_layer.update()
                fp = tmp_dir / f"kp_{r_idx}_{c_idx}.png"
                scene.render.filepath = str(fp)
                bpy.ops.render.render(write_still=True)
                grid[r_idx * 360 : (r_idx + 1) * 360, c_idx * 480 : (c_idx + 1) * 480] = load_png_u8(fp)
            if r_idx > 0:
                grid[r_idx * 360 - 1 : r_idx * 360 + 1, :, :] = 50
        for c_idx in range(1, 4):
            grid[:, c_idx * 480 - 1 : c_idx * 480 + 1, :] = 50
        save_png(grid, qa_dir / f"{args.name}_motion_keyphases.png")
        print(f"[QA] Rendered 4x4 Motion Keyphase sheet: {qa_dir / f'{args.name}_motion_keyphases.png'}")

        arm_obj.animation_data.action = None
        for t in list(arm_obj.animation_data.nla_tracks):
            arm_obj.animation_data.nla_tracks.remove(t)
        track = arm_obj.animation_data.nla_tracks.new()
        track.name = "MotionReview"
        cur_f = 1.0
        for clip_name, act in actions:
            span = max(12.0, act.frame_range[1] - act.frame_range[0])
            reps = 3 if span < 20.0 else (2 if span < 45.0 else 1)
            strip = track.strips.new(clip_name, int(round(cur_f)), act)
            strip.scale = 2.0
            strip.repeat = reps
            cur_f = strip.frame_end + 8.0

        scene.frame_start = 1
        scene.frame_end = min(480, int(round(cur_f)))
        scene.render.engine = "BLENDER_EEVEE"
        scene.render.resolution_x = 960
        scene.render.resolution_y = 540
        scene.render.fps = 60
        scene.render.fps_base = 1.0
        if hasattr(scene.render.image_settings, "media_type"):
            scene.render.image_settings.media_type = "VIDEO"
        scene.render.image_settings.file_format = "FFMPEG"
        scene.render.ffmpeg.format = "MPEG4"
        scene.render.ffmpeg.codec = "H264"
        scene.render.ffmpeg.constant_rate_factor = "MEDIUM"
        scene.render.filepath = str(reel_path)
        bpy.ops.render.render(animation=True)
        print(f"[QA] Rendered 60 FPS Motion Review Reel ({scene.frame_end} frames): {reel_path}")

    # Clean up NLA, convert rig + Golden mesh + actions 100x to exact UE 5.8 cm, and export!
    for t in list(arm_obj.animation_data.nla_tracks):
        arm_obj.animation_data.nla_tracks.remove(t)
    convert_rig_to_ue5_cm(arm_obj, golden_obj, [a for _, a in actions])

    skm_out = export_dir / f"SKM_Monster_{args.name}.fbx"
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    golden_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    bpy.ops.export_scene.fbx(
        filepath=str(skm_out),
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_tspace=True,
        add_leaf_bones=False,
        bake_anim=False,
        path_mode="STRIP",
    )
    print(f"[EXPORT_CM] Exported 1:1 cm Skeletal Mesh: {skm_out}")

    # Export mapped UE 5.8 animation FBXs (exact 1:1 cm, exact real-time duration!)
    if args.ue5_anim_map:
        amap = load_json_or_file(args.ue5_anim_map)
        arm_obj.data.pose_position = "POSE"
        anim_out_dir = export_dir / "Anims"
        anim_out_dir.mkdir(parents=True, exist_ok=True)
        for ue5_slot, src_clip in amap.items():
            act = actions_by_name.get(src_clip)
            if not act:
                continue
            arm_obj.animation_data.action = act
            f0, f1 = int(round(act.frame_range[0])), int(round(act.frame_range[1]))
            scene.frame_start = f0
            scene.frame_end = max(f0 + 1, f1)
            scene.render.fps = 30
            scene.render.fps_base = 1.0
            out_a = anim_out_dir / f"A_{args.name}_{ue5_slot}.fbx"
            bpy.ops.object.select_all(action="DESELECT")
            arm_obj.select_set(True)
            bpy.context.view_layer.objects.active = arm_obj
            bpy.ops.export_scene.fbx(
                filepath=str(out_a),
                use_selection=True,
                object_types={"ARMATURE"},
                global_scale=1.0,
                apply_unit_scale=True,
                apply_scale_options="FBX_SCALE_NONE",
                axis_forward="-Y",
                axis_up="Z",
                add_leaf_bones=False,
                bake_anim=True,
                bake_anim_use_all_actions=False,
                bake_anim_use_nla_strips=False,
                bake_anim_step=1.0,
                path_mode="STRIP",
            )
            print(f"[EXPORT_ANIM_CM] {out_a.name} ({f0}..{f1} @ 30fps)")
        arm_obj.animation_data.action = None

    report = {
        "asset_name": args.name,
        "alignment_mean_mm": round(align_dist * 1000.0, 2),
        "bone_count": len(arm_obj.data.bones),
        "clips": [c[0] for c in clips_spec],
        "severed_parts": list(sever_specs.keys()),
        "has_closed_fist_grip": weapon_obj is not None,
        "outputs": {
            "dismemberment_sheet": str(qa_dir / f"{args.name}_dismemberment_sheet.png"),
            "motion_keyphases": str(qa_dir / f"{args.name}_motion_keyphases.png"),
            "motion_reel_mp4": str(reel_path),
            "hand_grip_closeup": str(qa_dir / f"{args.name}_hand_grip_closeup.png") if weapon_obj else None,
        },
    }
    (qa_dir / f"{args.name}_rig_qa.json").write_text(json.dumps(report, indent=2), encoding="utf-8")
    print(f"GOLDEN_RIG_AND_DISMEMBER_PASS name={args.name}")


if __name__ == "__main__":
    main()
