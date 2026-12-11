#!/usr/bin/env python3
"""
Ashen Spire — Canonical UE 5.9 54-Bone Biped Rig & Maul Grip Authoring for Highland Troll (Blender 5.2)
-------------------------------------------------------------------------------------------------------
Takes our Golden Cycles-baked 28k Highland Troll mesh (`ArtSource/Exports/SM_HighlandTroll_Golden.fbx`,
232.3 cm tall, 0.0% bake miss, 2K Golden PBR maps) and builds:
  1. Canonical 54-bone UE5 biped skeleton (`root` -> `pelvis` -> `spine_01..03` -> `neck_01` -> `head` -> `jaw`,
     `clavicle/upperarm/lowerarm/hand_l/r` + 5-finger 3-bone chains, `thigh/calf/foot/ball_l/r`) aligned
     to UE5 facing (-Y forward in Blender -> +Y forward in UE5 on export, matching SK_Ashen_MetaHuman & Goblin).
  2. Automatic heat weights (`limit_total=4`, normalized, explicit anatomical `jaw` mandible weights,
     fail-closed 0 unweighted verts & every required gore bone weighted).
  3. Exact 1:1 cm UE5 SkeletalMesh FBX: `ArtSource/Exports/HighlandTroll/SKM_Monster_HighlandTroll.fbx`.
  4. 1-frame combat hand pose FBX: `ArtSource/Exports/HighlandTroll/A_HighlandTroll_HandPose_Combat.fbx`
     (right hand clenched around the 9.6 cm haft of `SM_Weapon_TrollMaul_01`, left hand in heavy brute claw fist)
     + exact `weapon_r_socket` transform in `hand_r` space saved to `ArtSource/QA/HighlandTroll_Rig_QA.json`.
  5. Master rig archive `ArtSource/Exports/HighlandTroll/HighlandTroll_MasterRig.blend` for plane-cut gore.
  6. 4-panel deformation & maul-grip QA sheet: `ArtSource/QA/HighlandTroll_Rig_QA.png`.
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.abspath(os.path.join(_TOOLS_BLENDER, "..", ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)

from lib.ue5_fbx_export import enforce_ue5_scene_units_and_fps, export_skeletal_mesh_fbx

REPO_ROOT = Path(_REPO)
GOLDEN_FBX = REPO_ROOT / "ArtSource" / "Exports" / "SM_HighlandTroll_Golden.fbx"
TEX_DIR = REPO_ROOT / "ArtSource" / "Textures" / "Golden" / "HighlandTroll_Golden"
MAUL_FBX = REPO_ROOT / "ArtSource" / "Exports" / "Weapons" / "SM_Weapon_TrollMaul_01.fbx"
OUT_DIR = REPO_ROOT / "ArtSource" / "Exports" / "HighlandTroll"
QA_DIR = REPO_ROOT / "ArtSource" / "QA"

REQUIRED_GORE_AND_CORE_BONES = [
    "pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head", "jaw",
    "upperarm_l", "lowerarm_l", "hand_l",
    "upperarm_r", "lowerarm_r", "hand_r",
    "thigh_l", "calf_l", "foot_l",
    "thigh_r", "calf_r", "foot_r",
]

# Highland Troll TMJ jaw hinge in Blender meters (Front=-Y, Left=+X, Up=+Z)
JAW_HINGE_M = Vector((0.0, -0.140, 1.965))


def _smoothstep(edge0: float, edge1: float, x: float) -> float:
    if edge1 == edge0:
        return 1.0 if x >= edge1 else 0.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def compute_troll_jaw_weight_m(co: Vector, z_split_front: float = 1.955) -> float:
    """Clean mandible/underbite-tusk weight (0..1) keeping upper lip, nose, brow, and horns 100% rigid."""
    x, y, z = co.x, co.y, co.z
    # Mouth seam runs from front lower-lip/tusks (y=-0.41, z=1.955) up slightly toward TMJ (y=-0.14, z=1.965)
    z_plane = z_split_front + (y + 0.410) * ((1.965 - z_split_front) / 0.270)
    cheek_blend = _smoothstep(0.065, 0.115, abs(x))
    back_blend = _smoothstep(-0.240, -0.160, y)
    half_band = 0.008 + 0.032 * max(cheek_blend, back_blend)
    w_z = 1.0 - _smoothstep(z_plane - half_band, z_plane + half_band, z)
    w_y = 1.0 - _smoothstep(-0.210, -0.115, y)
    w_neck = _smoothstep(1.800, 1.855, z)
    w_x = 1.0 - _smoothstep(0.105, 0.155, abs(x))
    return float(w_z * w_y * w_neck * w_x)


def apply_explicit_jaw_weights(troll_obj: bpy.types.Object):
    """Replace automatic heat weights for `jaw` with clean anatomical mandible weights (0 bleed to horns/nose)."""
    vg_jaw = troll_obj.vertex_groups.get("jaw")
    if vg_jaw is None:
        vg_jaw = troll_obj.vertex_groups.new(name="jaw")
    vg_head = troll_obj.vertex_groups.get("head")
    if vg_head is None:
        raise RuntimeError("Missing 'head' vertex group after automatic weighting")

    jaw_idx = vg_jaw.index
    head_idx = vg_head.index
    all_verts = list(range(len(troll_obj.data.vertices)))
    vg_jaw.remove(all_verts)

    weighted_count = 0
    for i, v in enumerate(troll_obj.data.vertices):
        w_jaw = compute_troll_jaw_weight_m(v.co)
        if w_jaw < 0.01:
            continue
        weighted_count += 1
        existing = {g.group: g.weight for g in v.groups if g.group != jaw_idx}
        other_sum = sum(wt for gid, wt in existing.items() if gid != head_idx)
        head_pool = max(0.0, 1.0 - other_sum)
        if w_jaw > 0.65 and head_pool < 0.85:
            scale_other = 0.15 / max(other_sum, 1e-5)
            for gid in list(existing.keys()):
                if gid != head_idx:
                    troll_obj.vertex_groups[gid].add([i], existing[gid] * scale_other, "REPLACE")
            head_pool = 0.85
        vg_jaw.add([i], head_pool * w_jaw, "REPLACE")
        vg_head.add([i], head_pool * (1.0 - w_jaw), "REPLACE")

    print(f"[TROLL JAW QA] explicit jaw weights assigned to {weighted_count} vertices")
    if weighted_count < 20:
        raise RuntimeError(f"TROLL_JAW_WEIGHT_FAIL: only {weighted_count} jaw verts weighted")


def build_golden_material() -> bpy.types.Material:
    mat = bpy.data.materials.new("MI_Ashen_HighlandTroll")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    td = nt.nodes.new("ShaderNodeTexImage")
    td.image = bpy.data.images.load(str(TEX_DIR / "T_Ashen_HighlandTroll_Golden_D.png"))
    td.image.colorspace_settings.name = "sRGB"

    tarm = nt.nodes.new("ShaderNodeTexImage")
    tarm.image = bpy.data.images.load(str(TEX_DIR / "T_Ashen_HighlandTroll_Golden_ARM.png"))
    tarm.image.colorspace_settings.name = "Non-Color"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tarm.outputs["Color"], sep.inputs["Color"])

    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 0.25
    nt.links.new(td.outputs["Color"], mix_ao.inputs["A"])
    nt.links.new(sep.outputs["Red"], mix_ao.inputs["B"])
    nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

    tn = nt.nodes.new("ShaderNodeTexImage")
    tn.image = bpy.data.images.load(str(TEX_DIR / "T_Ashen_HighlandTroll_Golden_N_GL_preview.png"))
    tn.image.colorspace_settings.name = "Non-Color"
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def create_ue5_troll_armature() -> bpy.types.Object:
    """Create canonical 54-bone UE5 biped skeleton in meters matching measured HighlandTroll_Golden landmarks (Front=-Y, Left=+X)."""
    arm_data = bpy.data.armatures.new("SK_Ashen_HighlandTroll")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    bpy.context.scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    def add_bone(name: str, head, tail, parent_name: str | None = None, roll_z=None, deform=True):
        b = eb.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        b.use_deform = deform
        if parent_name:
            b.parent = eb[parent_name]
            b.use_connect = False
        if roll_z is not None:
            b.align_roll(Vector(roll_z))
        return b

    # Centerline: root -> pelvis -> spine_01..03 -> neck_01 -> head -> jaw
    # Measured troll height = 2.323 m; pelvis ~1.08 m, chest ~1.64 m, head ~1.88..2.26 m
    add_bone("root",     (0.0,  0.000, 0.000), (0.0,  0.000, 0.240), None,       roll_z=(0, -1, 0), deform=False)
    add_bone("pelvis",   (0.0,  0.040, 1.075), (0.0,  0.042, 1.210), "root",     roll_z=(0, -1, 0))
    add_bone("spine_01", (0.0,  0.042, 1.210), (0.0,  0.040, 1.390), "pelvis",   roll_z=(0, -1, 0))
    add_bone("spine_02", (0.0,  0.040, 1.390), (0.0,  0.032, 1.585), "spine_01", roll_z=(0, -1, 0))
    add_bone("spine_03", (0.0,  0.032, 1.585), (0.0,  0.000, 1.780), "spine_02", roll_z=(0, -1, 0))
    add_bone("neck_01",  (0.0,  0.000, 1.780), (0.0, -0.065, 1.905), "spine_03", roll_z=(0, -1, 0))
    add_bone("head",     (0.0, -0.065, 1.905), (0.0, -0.090, 2.255), "neck_01",  roll_z=(0, -1, 0))
    # Jaw bone: +Y points forward/down to underbite chin, +Z points UP -> -X rotation opens jaw downward
    add_bone("jaw",      tuple(JAW_HINGE_M),   (0.0, -0.390, 1.880), "head",     roll_z=(0, 0, 1))

    # Left (+X) and Right (-X) symmetric massive brute limbs & 5-finger chains
    for side, sx in (("l", 1.0), ("r", -1.0)):
        def M(x, y, z):
            return Vector((sx * x, y, z))

        # Massive wide-stance troll legs
        hip   = M(0.245,  0.045, 1.020)
        knee  = M(0.355,  0.060, 0.565)
        ankle = M(0.368,  0.125, 0.175)
        ball  = M(0.415, -0.095, 0.048)
        toe   = M(0.435, -0.220, 0.040)

        add_bone(f"thigh_{side}", hip,   knee,  "pelvis",         roll_z=(0, -1, 0))
        add_bone(f"calf_{side}",  knee,  ankle, f"thigh_{side}",  roll_z=(0, -1, 0))
        add_bone(f"foot_{side}",  ankle, ball,  f"calf_{side}",   roll_z=(0, 0, 1))
        add_bone(f"ball_{side}",  ball,  toe,   f"foot_{side}",   roll_z=(0, 0, 1))

        # Hulking broad shoulders + long heavy forearms reaching down to Z~0.66 m
        clav  = M(0.095,  0.030, 1.695)
        shld  = M(0.425,  0.055, 1.655)
        elbow = M(0.715,  0.070, 1.380)
        wrist = M(0.920, -0.045, 1.060)
        palm  = M(0.960, -0.120, 0.915)

        add_bone(f"clavicle_{side}", clav,  shld,  "spine_03",        roll_z=(0, 0, 1))
        add_bone(f"upperarm_{side}", shld,  elbow, f"clavicle_{side}", roll_z=(0, 1, 0))
        add_bone(f"lowerarm_{side}", elbow, wrist, f"upperarm_{side}", roll_z=(0, 1, 0))

        # Hand +Z points toward the palm normal (inward toward body, slightly forward) so +X curls fingers inward
        palm_inward = Vector((-sx * 0.84, -0.44, -0.31)).normalized()
        add_bone(f"hand_{side}", wrist, palm, f"lowerarm_{side}", roll_z=palm_inward)

        # 5-finger 3-bone chains matching measured SM_HighlandTroll_Golden hand landmarks
        thumb_k   = M(0.860, -0.175, 0.965)
        thumb_tip = M(0.805, -0.280, 0.860)
        idx_k     = M(0.965, -0.220, 0.895)
        thumb_curl_dir = (idx_k - thumb_k + Vector((0.0, 0.0, -0.09))).normalized()
        finger_specs = {
            "thumb":  (thumb_k,                 thumb_tip,                thumb_curl_dir),
            "index":  (idx_k,                   M(0.935, -0.268, 0.702),  palm_inward),
            "middle": (M(0.975, -0.148, 0.885), M(0.955, -0.184, 0.662),  palm_inward),
            "ring":   (M(0.965, -0.075, 0.888), M(0.922, -0.100, 0.665),  palm_inward),
            "pinky":  (M(0.938, -0.008, 0.898), M(0.885,  0.000, 0.712),  palm_inward),
        }
        for fname, (knuckle, tip, curl_normal) in finger_specs.items():
            p0 = knuckle
            p1 = knuckle.lerp(tip, 0.42)
            p2 = knuckle.lerp(tip, 0.74)
            p3 = tip
            add_bone(f"{fname}_01_{side}", p0, p1, f"hand_{side}",       roll_z=curl_normal)
            add_bone(f"{fname}_02_{side}", p1, p2, f"{fname}_01_{side}", roll_z=curl_normal)
            add_bone(f"{fname}_03_{side}", p2, p3, f"{fname}_02_{side}", roll_z=curl_normal)

    bpy.ops.object.mode_set(mode="OBJECT")
    return arm_obj


def set_pose_rot(arm_obj: bpy.types.Object, bone_name: str, deg_xyz: tuple[float, float, float]):
    pb = arm_obj.pose.bones.get(bone_name)
    if pb:
        pb.rotation_mode = "XYZ"
        pb.rotation_euler = Euler(tuple(math.radians(a) for a in deg_xyz), "XYZ")


def clear_pose(arm_obj: bpy.types.Object):
    for pb in arm_obj.pose.bones:
        pb.location = Vector((0.0, 0.0, 0.0))
        pb.rotation_mode = "XYZ"
        pb.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
        pb.scale = Vector((1.0, 1.0, 1.0))


def apply_combat_hand_pose(arm_obj: bpy.types.Object):
    """Right hand: massive closed fist squeezing the 9.6 cm Troll Maul haft; Left hand: brutal clawed fist."""
    # Right hand curled solidly around 9.6 cm diameter haft (slightly looser than 3 cm sword grip so fingers don't self-clip!)
    right_curls = {
        "index":  (54.0, 62.0, 44.0),
        "middle": (58.0, 66.0, 46.0),
        "ring":   (60.0, 68.0, 48.0),
        "pinky":  (56.0, 64.0, 44.0),
        "thumb":  (44.0, 38.0, 28.0),
    }
    for fname, (c1, c2, c3) in right_curls.items():
        set_pose_rot(arm_obj, f"{fname}_01_r", (c1, 0.0, 0.0))
        set_pose_rot(arm_obj, f"{fname}_02_r", (c2, 0.0, 0.0))
        set_pose_rot(arm_obj, f"{fname}_03_r", (c3, 0.0, 0.0))

    # Left hand: intimidating half-clenched brute claw fist
    left_curls = {
        "index":  (38.0, 52.0, 38.0),
        "middle": (42.0, 56.0, 42.0),
        "ring":   (46.0, 60.0, 44.0),
        "pinky":  (48.0, 62.0, 46.0),
        "thumb":  (28.0, 30.0, 24.0),
    }
    for fname, (c1, c2, c3) in left_curls.items():
        set_pose_rot(arm_obj, f"{fname}_01_l", (c1, 0.0, 0.0))
        set_pose_rot(arm_obj, f"{fname}_02_l", (c2, 0.0, 0.0))
        set_pose_rot(arm_obj, f"{fname}_03_l", (c3, 0.0, 0.0))


def compute_weapon_r_socket(arm_obj: bpy.types.Object) -> tuple[Matrix, dict]:
    """Seat the 9.6 cm Troll Maul haft dead-center inside the clenched right fist and compute exact UE5 socket spec."""
    bpy.context.view_layer.update()
    pb_hand = arm_obj.pose.bones["hand_r"]
    pb_idx1 = arm_obj.pose.bones["index_01_r"]
    pb_pnk1 = arm_obj.pose.bones["pinky_01_r"]
    pb_mid2 = arm_obj.pose.bones["middle_02_r"]
    pb_hand_tail = arm_obj.matrix_world @ pb_hand.tail

    m_arm = arm_obj.matrix_world
    p_idx = m_arm @ pb_idx1.head
    p_pnk = m_arm @ pb_pnk1.head
    p_mid2 = m_arm @ pb_mid2.tail

    # Maul +Z shaft runs across the clenched palm from pinky side -> index side
    z_axis = (p_idx - p_pnk).normalized()
    # Grip pocket centered inside the massive curled palm (+4.2 cm along palm normal for the 4.8 cm radius haft!)
    palm_norm = (m_arm.to_3x3() @ pb_hand.z_axis).normalized()
    grip_center = pb_hand_tail.lerp(p_mid2, 0.42) + palm_norm * 4.2 + z_axis * 1.5

    # Primary strike spike face (+X) faces forward out of the knuckles
    hand_fwd = (m_arm.to_3x3() @ pb_hand.y_axis).normalized()
    x_axis = (hand_fwd - z_axis * hand_fwd.dot(z_axis)).normalized()
    y_axis = z_axis.cross(x_axis).normalized()
    x_axis = y_axis.cross(z_axis).normalized()

    weapon_world = Matrix((
        (x_axis.x, y_axis.x, z_axis.x, grip_center.x),
        (x_axis.y, y_axis.y, z_axis.y, grip_center.y),
        (x_axis.z, y_axis.z, z_axis.z, grip_center.z),
        (0.0,      0.0,      0.0,      1.0),
    ))

    hand_world = m_arm @ pb_hand.matrix
    rel_bl = hand_world.inverted() @ weapon_world

    # Mirror Y for UE5 FBX bone-local convention: M_ue = S @ M_bl @ S
    S = Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
    rel_ue = S @ rel_bl @ S
    loc_ue = rel_ue.translation
    ux = Vector((rel_ue[0][0], rel_ue[1][0], rel_ue[2][0])).normalized()
    uy = Vector((rel_ue[0][1], rel_ue[1][1], rel_ue[2][1])).normalized()
    uz = Vector((rel_ue[0][2], rel_ue[1][2], rel_ue[2][2])).normalized()
    uy = uz.cross(ux).normalized()
    ux = uy.cross(uz).normalized()

    spec = {
        "archetype": "1H_Primary",
        "bone": "hand_r",
        "location_cm": [round(float(loc_ue.x), 3), round(float(loc_ue.y), 3), round(float(loc_ue.z), 3)],
        "axis_x": [round(float(ux.x), 4), round(float(ux.y), 4), round(float(ux.z), 4)],
        "axis_y": [round(float(uy.x), 4), round(float(uy.y), 4), round(float(uy.z), 4)],
        "axis_z": [round(float(uz.x), 4), round(float(uz.y), 4), round(float(uz.z), 4)],
        "scale": [1.0, 1.0, 1.0],
        "notes": "Floor 1 Highland Troll stone maul right-hand grip measured from A_HighlandTroll_HandPose_Combat in tools/blender/rig_highland_troll_ue5.py.",
    }
    return weapon_world, spec


def stitch_2x2(paths: list[Path], out_path: Path):
    imgs = [bpy.data.images.load(str(p)) for p in paths]
    w, h = imgs[0].size
    canvas = np.zeros((h * 2, w * 2, 4), dtype=np.float32)
    coords = [(0, h), (w, h), (0, 0), (w, 0)]
    for img, (ox, oy) in zip(imgs, coords):
        arr = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
        canvas[oy:oy + h, ox:ox + w, :] = arr
    out_img = bpy.data.images.new("TrollRigQA", width=w * 2, height=h * 2, alpha=True)
    out_img.pixels[:] = canvas.ravel().tolist()
    out_img.filepath_raw = str(out_path)
    out_img.file_format = "PNG"
    out_img.save()


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)

    # 1. Import baked Golden Highland Troll mesh (meters) and align to UE5 facing (-Y front, +X left, Z=0 soles)
    bpy.ops.import_scene.fbx(filepath=str(GOLDEN_FBX))
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected 1 mesh in {GOLDEN_FBX}, found {len(meshes)}")
    troll = meshes[0]
    troll.name = "SKM_Monster_HighlandTroll"
    bpy.context.view_layer.objects.active = troll
    troll.rotation_euler = (0.0, 0.0, math.pi)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Seat lowest sole cleanly at Z = 0.0 m
    min_z_m = min(v.co.z for v in troll.data.vertices)
    if abs(min_z_m) > 1e-4:
        for v in troll.data.vertices:
            v.co.z -= min_z_m
        troll.data.update()

    mat = build_golden_material()
    troll.data.materials.clear()
    troll.data.materials.append(mat)

    # 2. Build canonical 54-bone UE5 biped armature (in meters)
    arm_obj = create_ue5_troll_armature()

    # 3. Bind mesh -> armature with automatic heat weights
    bpy.ops.object.select_all(action="DESELECT")
    troll.select_set(True)
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")

    # Apply explicit jaw mandible weights
    apply_explicit_jaw_weights(troll)

    # Enforce UE5 max 4 influences per vert + normalize
    bpy.context.view_layer.objects.active = troll
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)

    # Fail-closed weight QA
    unweighted = 0
    vg_names = {vg.index: vg.name for vg in troll.vertex_groups}
    bone_vert_counts = {name: 0 for name in REQUIRED_GORE_AND_CORE_BONES}
    for v in troll.data.vertices:
        total_w = sum(g.weight for g in v.groups)
        if total_w < 0.01:
            unweighted += 1
        for g in v.groups:
            if g.weight > 0.05:
                bname = vg_names.get(g.group, "")
                if bname in bone_vert_counts:
                    bone_vert_counts[bname] += 1

    zero_bones = [b for b, cnt in bone_vert_counts.items() if cnt == 0]
    print(f"[TROLL RIG QA] verts={len(troll.data.vertices)} bones={len(arm_obj.data.bones)} unweighted={unweighted} zero_required_bones={zero_bones}")
    if unweighted > 0 or zero_bones:
        raise RuntimeError(f"TROLL_RIG_QA_FAILED: unweighted={unweighted}, zero_required_bones={zero_bones}")

    # 4. Convert rig & mesh cleanly to exact UE5 1:1 cm
    enforce_ue5_scene_units_and_fps(60)
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    arm_obj.scale = (100.0, 100.0, 100.0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bpy.ops.object.select_all(action="DESELECT")
    troll.select_set(True)
    bpy.context.view_layer.objects.active = troll
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    zs = [v.co.z for v in troll.data.vertices]
    height_cm = max(zs) - min(zs)
    print(f"[TROLL RIG SCALE] height_cm={height_cm:.2f} (min_z={min(zs):.2f}, max_z={max(zs):.2f})")
    if not (220.0 <= height_cm <= 245.0):
        raise RuntimeError(f"Expected ~232 cm Troll height, got {height_cm:.2f} cm")

    # 5. Export base neutral A-pose SkeletalMesh FBX (no baked anim)
    skm_fbx = export_skeletal_mesh_fbx(
        OUT_DIR / "SKM_Monster_HighlandTroll.fbx",
        arm_obj,
        [troll],
        fps=60,
        bake_anim=False,
        bake_all_actions=False,
    )

    # 6. Author 1-frame A_HighlandTroll_HandPose_Combat + compute exact weapon_r_socket
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    bpy.context.scene.frame_start = 0
    bpy.context.scene.frame_end = 1
    bpy.context.scene.frame_set(0)

    act = bpy.data.actions.new("A_HighlandTroll_HandPose_Combat")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    for f_idx in (0, 1):
        bpy.context.scene.frame_set(f_idx)
        for pb in arm_obj.pose.bones:
            pb.keyframe_insert(data_path="rotation_euler", frame=f_idx)
            pb.keyframe_insert(data_path="location", frame=f_idx)

    weapon_world, socket_spec = compute_weapon_r_socket(arm_obj)

    handpose_fbx = export_skeletal_mesh_fbx(
        OUT_DIR / "A_HighlandTroll_HandPose_Combat.fbx",
        arm_obj,
        [troll],
        fps=60,
        bake_anim=True,
        bake_all_actions=False,
    )
    arm_obj.animation_data.action = None

    # Save master rig .blend cleanly BEFORE importing maul preview mesh so gore cuts see only Troll + Armature!
    blend_path = OUT_DIR / "HighlandTroll_MasterRig.blend"
    clear_pose(arm_obj)
    bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))

    # Import Troll Maul and attach via exact weapon_world transform for visual QA
    if MAUL_FBX.exists():
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(MAUL_FBX))
        maul_objs = [o for o in bpy.data.objects if o not in before and o.type == "MESH" and not o.name.startswith("UCX_")]
        for o in [o for o in bpy.data.objects if o not in before and o.name.startswith("UCX_")]:
            bpy.data.objects.remove(o, do_unlink=True)
        maul = maul_objs[0]
        maul.parent = arm_obj
        maul.parent_type = "BONE"
        maul.parent_bone = "hand_r"
        clear_pose(arm_obj)
        apply_combat_hand_pose(arm_obj)
        bpy.context.view_layer.update()
        maul.matrix_world = weapon_world

    # 7. Render 4-panel Deformation, Roar & Maul-Grip QA sheet (Cycles)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640

    world = bpy.data.worlds.new("W")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.14, 0.16, 0.19, 1.0)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.80

    center = Vector((0.0, 0.0, 120.0))
    for name, loc, energy in [
        ("Key", Vector((200.0, -340.0, 280.0)), 1400000.0),
        ("Fill", Vector((-240.0, -220.0, 160.0)), 520000.0),
        ("Rim", Vector((0.0, 320.0, 260.0)), 780000.0),
    ]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 130.0
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (center - loc).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("C")
    cd.lens = 52.0
    cd.clip_start = 1.0
    cd.clip_end = 15000.0
    cam = bpy.data.objects.new("C", cd)
    scene.collection.objects.link(cam)
    scene.camera = cam

    def snap(fname: str, cam_loc: Vector, look_at: Vector, lens: float = 52.0) -> Path:
        cd.lens = lens
        cam.location = cam_loc
        cam.rotation_euler = (look_at - cam_loc).to_track_quat("-Z", "Y").to_euler()
        p = QA_DIR / fname
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        return p

    # Panel 1: Neutral A-pose front with Troll Maul
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    bpy.context.view_layer.update()
    p1 = snap("_troll_p1.png", Vector((0.0, -430.0, 130.0)), Vector((0.0, 0.0, 120.0)))

    # Panel 2: Heavy hunched brute roar stance (jaw open -22 deg!)
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    arm_obj.pose.bones["pelvis"].location = Vector((0.0, 0.0, -14.0))
    set_pose_rot(arm_obj, "spine_01", (10.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "spine_02", (12.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "neck_01",  (-12.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "jaw",      (-14.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "thigh_l",  (-24.0, 0.0, 6.0))
    set_pose_rot(arm_obj, "calf_l",   (38.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "foot_l",   (-14.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "thigh_r",  (-18.0, 0.0, -6.0))
    set_pose_rot(arm_obj, "calf_r",   (32.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "foot_r",   (-12.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_r", (-28.0, -18.0, -28.0))
    set_pose_rot(arm_obj, "lowerarm_r", (-48.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_l", (-34.0, 18.0, 28.0))
    set_pose_rot(arm_obj, "lowerarm_l", (-54.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    p2 = snap("_troll_p2.png", Vector((220.0, -340.0, 145.0)), Vector((0.0, 0.0, 125.0)))

    # Panel 3: Overhead Maul Ground-Slam apex windup pose
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    set_pose_rot(arm_obj, "spine_02", (-8.0, -14.0, 0.0))
    set_pose_rot(arm_obj, "jaw",      (-16.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_r", (-112.0, -18.0, -24.0))
    set_pose_rot(arm_obj, "lowerarm_r", (-42.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_l", (-45.0, 15.0, 20.0))
    set_pose_rot(arm_obj, "lowerarm_l", (-55.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    p3 = snap("_troll_p3.png", Vector((-220.0, -370.0, 175.0)), Vector((0.0, 0.0, 150.0)))

    # Panel 4: Right-hand Troll Maul grip closeup
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    bpy.context.view_layer.update()
    hand_pos = arm_obj.matrix_world @ arm_obj.pose.bones["hand_r"].tail
    p4 = snap("_troll_p4.png", hand_pos + Vector((-42.0, -96.0, 14.0)), hand_pos + Vector((0.0, -4.0, -6.0)), lens=68.0)

    sheet_path = QA_DIR / "HighlandTroll_Rig_QA.png"
    stitch_2x2([p1, p2, p3, p4], sheet_path)
    for tmp in (p1, p2, p3, p4):
        try:
            tmp.unlink()
        except OSError:
            pass

    qa_json = {
        "height_cm": round(height_cm, 2),
        "bone_count": len(arm_obj.data.bones),
        "unweighted_verts": unweighted,
        "bone_vert_counts": bone_vert_counts,
        "skm_fbx": str(skm_fbx.relative_to(REPO_ROOT)).replace("\\", "/"),
        "handpose_fbx": str(handpose_fbx.relative_to(REPO_ROOT)).replace("\\", "/"),
        "weapon_r_socket": socket_spec,
    }
    qa_json_path = QA_DIR / "HighlandTroll_Rig_QA.json"
    qa_json_path.write_text(json.dumps(qa_json, indent=2), encoding="utf-8")

    print(f"TROLL_RIG_OK height_cm={height_cm:.2f} bones={len(arm_obj.data.bones)} unweighted={unweighted} skm={skm_fbx.name} handpose={handpose_fbx.name}")
    print(f"TROLL_SOCKET_SPEC={json.dumps(socket_spec)}")


if __name__ == "__main__":
    main()
