#!/usr/bin/env python3
"""
Ashen Spire — Canonical UE 5.9 Biped Rig & Cleaver Grip Authoring for Floor 1 Goblin (Blender 5.2)
--------------------------------------------------------------------------------------------------
Takes our Golden Cycles-baked 22k Goblin mesh (ArtSource/Exports/SM_Goblin_Floor1.fbx) and builds:
  1. Canonical UE5/Mannequin-named biped skeleton (`root` -> `pelvis` -> `spine_01..03` -> `neck_01` -> `head`,
     `clavicle/upperarm/lowerarm/hand_l/r` + 5-finger 3-bone chains, `thigh/calf/foot/ball_l/r`) aligned
     to UE5 facing (-Y forward in Blender -> +Y forward in UE5 on export, matching SK_Ashen_MetaHuman).
  2. Automatic heat weights (`limit_total=4`, normalized, fail-closed 0 unweighted verts & every gore bone weighted).
  3. Exact 1:1 cm UE5 SkeletalMesh FBX: `ArtSource/Exports/Goblin/SKM_Monster_Goblin_Floor1.fbx`.
  4. 1-frame combat hand pose FBX: `ArtSource/Exports/Goblin/A_Goblin_HandPose_Combat.fbx` (right hand clenched
     around `SM_Weapon_GoblinCleaver_01`, left hand in feral clawed ready pose) + exact `weapon_r_socket`
     transform in `hand_r` space saved to `ArtSource/QA/Goblin_Rig_QA.json`.
  5. 4-panel deformation & grip QA sheet: `ArtSource/QA/Goblin_Rig_QA.png`.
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
GOLDEN_FBX = REPO_ROOT / "ArtSource" / "Exports" / "SM_Goblin_Floor1.fbx"
TEX_DIR = REPO_ROOT / "ArtSource" / "Textures" / "Golden" / "Goblin_Floor1"
CLEAVER_FBX = REPO_ROOT / "ArtSource" / "Exports" / "Weapons" / "SM_Weapon_GoblinCleaver_01.fbx"
OUT_DIR = REPO_ROOT / "ArtSource" / "Exports" / "Goblin"
QA_DIR = REPO_ROOT / "ArtSource" / "QA"

REQUIRED_GORE_AND_CORE_BONES = [
    "pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head", "jaw",
    "upperarm_l", "lowerarm_l", "hand_l",
    "upperarm_r", "lowerarm_r", "hand_r",
    "thigh_l", "calf_l", "foot_l",
    "thigh_r", "calf_r", "foot_r",
]

# TMJ jaw hinge & mouth split plane in Blender meters (Front=-Y, Left=+X, Up=+Z)
JAW_HINGE_M = Vector((0.0, -0.025, 1.312))
JAW_REST_CLOSE_DEG = 8.0


def _smoothstep(edge0: float, edge1: float, x: float) -> float:
    if edge1 == edge0:
        return 1.0 if x >= edge1 else 0.0
    t = max(0.0, min(1.0, (x - edge0) / (edge1 - edge0)))
    return t * t * (3.0 - 2.0 * t)


def compute_jaw_weight_m(co: Vector, z_split_front: float = 1.2965) -> float:
    """Smooth mandible/lower-lip weight (0..1) keeping upper lip, upper teeth, nose, and ears 100% rigid."""
    x, y, z = co.x, co.y, co.z
    # Mouth split slopes gently up from lip seam (y=-0.150, z=z_split_front) toward TMJ hinge (y=-0.025, z=1.312)
    z_plane = z_split_front + (y + 0.150) * ((1.312 - z_split_front) / 0.125)
    # Sharp transition across the lip/teeth opening; softer transition across outer cheeks/jawline
    cheek_blend = _smoothstep(0.028, 0.050, abs(x))
    # Also widen softly behind the mouth cavity (y > -0.075)
    back_blend = _smoothstep(-0.085, -0.045, y)
    half_band = 0.0018 + 0.020 * max(cheek_blend, back_blend)
    w_z = 1.0 - _smoothstep(z_plane - half_band, z_plane + half_band, z)
    # Front-to-back falloff approaching the TMJ hinge / neck
    w_y = 1.0 - _smoothstep(-0.060, -0.016, y)
    # Bottom falloff into throat / neck so neck stays anchored to neck_01
    w_neck = _smoothstep(1.202, 1.236, z)
    # Lateral falloff inside ears
    w_x = 1.0 - _smoothstep(0.052, 0.082, abs(x))
    return float(w_z * w_y * w_neck * w_x)


def close_goblin_mouth_rest_pose(goblin_obj: bpy.types.Object) -> list[float]:
    """Close the sculpted wide-open mouth into a tight fierce scowl and return per-vertex jaw weights."""
    mesh = goblin_obj.data
    orig_coords = [v.co.copy() for v in mesh.vertices]
    jaw_weights: list[float] = []
    # Rotate around Blender -X (negative world-X angle) so front -Y moves UP (+Z) to close the jaw
    close_rad = -math.radians(JAW_REST_CLOSE_DEG)

    for i, co in enumerate(orig_coords):
        w = compute_jaw_weight_m(co, z_split_front=1.2965)
        jaw_weights.append(w)
        new_co = co.copy()
        if w > 1e-4:
            # Interpolated rigid hinge rotation around TMJ
            rot_w = Matrix.Rotation(close_rad * w, 3, "X")
            new_co = JAW_HINGE_M + rot_w @ (co - JAW_HINGE_M)
        else:
            # Subtle upper-lip relaxation (-3.5 mm down on outer flared upper lip rim) to remove boxy grimace
            if abs(co.x) < 0.042 and -0.165 < co.y < -0.125 and 1.298 < co.z < 1.324:
                wx = 1.0 - _smoothstep(0.018, 0.042, abs(co.x))
                wy = 1.0 - _smoothstep(-0.145, -0.125, co.y)
                wz = _smoothstep(1.298, 1.306, co.z) * (1.0 - _smoothstep(1.312, 1.324, co.z))
                lip_drop = 0.0040 * wx * wy * wz
                new_co.z -= lip_drop
                new_co.y += lip_drop * 0.25
        mesh.vertices[i].co = new_co

    mesh.update()
    return jaw_weights


def apply_explicit_jaw_weights(goblin_obj: bpy.types.Object, jaw_weights: list[float]):
    """Replace automatic heat weights for `jaw` with clean anatomical mandible weights (0 bleed to upper lip/nose)."""
    vg_jaw = goblin_obj.vertex_groups.get("jaw")
    if vg_jaw is None:
        vg_jaw = goblin_obj.vertex_groups.new(name="jaw")
    vg_head = goblin_obj.vertex_groups.get("head")
    if vg_head is None:
        raise RuntimeError("Missing 'head' vertex group after automatic weighting")

    jaw_idx = vg_jaw.index
    head_idx = vg_head.index

    # Clear all automatic jaw assignments first so jaw never pulls upper teeth/nose/ears
    all_verts = list(range(len(goblin_obj.data.vertices)))
    vg_jaw.remove(all_verts)

    weighted_count = 0
    for i, w_jaw in enumerate(jaw_weights):
        if w_jaw < 0.01:
            continue
        weighted_count += 1
        v = goblin_obj.data.vertices[i]
        # Preserve non-head/jaw weights (e.g. slight neck_01 blend at throat), split remaining weight between head & jaw
        existing = {g.group: g.weight for g in v.groups if g.group != jaw_idx}
        other_sum = sum(wt for gid, wt in existing.items() if gid != head_idx)
        head_pool = max(0.0, 1.0 - other_sum)
        # Ensure strong chin/lip vertices aren't overly held back by neck_01 heat bleed
        if w_jaw > 0.65 and head_pool < 0.85:
            scale_other = 0.15 / max(other_sum, 1e-5)
            for gid in list(existing.keys()):
                if gid != head_idx:
                    goblin_obj.vertex_groups[gid].add([i], existing[gid] * scale_other, "REPLACE")
            head_pool = 0.85
        vg_jaw.add([i], head_pool * w_jaw, "REPLACE")
        vg_head.add([i], head_pool * (1.0 - w_jaw), "REPLACE")

    print(f"[JAW QA] explicit jaw weights assigned to {weighted_count} vertices (0 bleed to upper lip/nose)")


def build_golden_material() -> bpy.types.Material:
    mat = bpy.data.materials.new("MI_Ashen_Goblin_Floor1")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    td = nt.nodes.new("ShaderNodeTexImage")
    td.image = bpy.data.images.load(str(TEX_DIR / "T_Ashen_Goblin_Floor1_D.png"))
    td.image.colorspace_settings.name = "sRGB"

    tarm = nt.nodes.new("ShaderNodeTexImage")
    tarm.image = bpy.data.images.load(str(TEX_DIR / "T_Ashen_Goblin_Floor1_ARM.png"))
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
    tn.image = bpy.data.images.load(str(TEX_DIR / "T_Ashen_Goblin_Floor1_N_GL_preview.png"))
    tn.image.colorspace_settings.name = "Non-Color"
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def create_ue5_goblin_armature() -> bpy.types.Object:
    """Create canonical UE5 biped skeleton in meters matching measured Goblin_Floor1 landmarks (Front=-Y, Left=+X)."""
    arm_data = bpy.data.armatures.new("SK_Ashen_Goblin")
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

    # Centerline: root -> pelvis -> spine_01..03 -> neck_01 -> head
    # Bone +Z aligned toward -Y (front) so +X rotation pitches forward cleanly
    add_bone("root",     (0.0, 0.000, 0.000), (0.0, 0.000, 0.160), None,       roll_z=(0, -1, 0), deform=False)
    add_bone("pelvis",   (0.0, 0.012, 0.745), (0.0, 0.014, 0.830), "root",     roll_z=(0, -1, 0))
    add_bone("spine_01", (0.0, 0.014, 0.830), (0.0, 0.016, 0.945), "pelvis",   roll_z=(0, -1, 0))
    add_bone("spine_02", (0.0, 0.016, 0.945), (0.0, 0.020, 1.065), "spine_01", roll_z=(0, -1, 0))
    add_bone("spine_03", (0.0, 0.020, 1.065), (0.0, 0.024, 1.180), "spine_02", roll_z=(0, -1, 0))
    add_bone("neck_01",  (0.0, 0.024, 1.180), (0.0, 0.012, 1.255), "spine_03", roll_z=(0, -1, 0))
    add_bone("head",     (0.0, 0.012, 1.255), (0.0, 0.000, 1.475), "neck_01",  roll_z=(0, -1, 0))
    # Jaw bone: +Y points forward/down to chin, +Z points UP -> -X rotation opens jaw downward cleanly
    add_bone("jaw",      tuple(JAW_HINGE_M),  (0.0, -0.142, 1.262), "head",    roll_z=(0, 0, 1))

    # Left (+X) and Right (-X) symmetric limb & finger definitions
    # Left hand measured fingertips:
    #   thumb:  (0.439, -0.136, 0.671)
    #   index:  (0.520, -0.099, 0.576)
    #   middle: (0.497, -0.055, 0.529)
    #   ring:   (0.450, -0.043, 0.530)
    #   pinky:  (0.398, -0.009, 0.562)
    for side, sx in (("l", 1.0), ("r", -1.0)):
        def M(x, y, z):
            return Vector((sx * x, y, z))

        # Legs (roll +Z toward -Y so knee bends backward on +X)
        hip   = M(0.100,  0.015, 0.720)
        knee  = M(0.124, -0.015, 0.425)
        ankle = M(0.143,  0.050, 0.095)
        ball  = M(0.172, -0.092, 0.025)
        toe   = M(0.180, -0.155, 0.020)

        add_bone(f"thigh_{side}", hip,   knee,  "pelvis",         roll_z=(0, -1, 0))
        add_bone(f"calf_{side}",  knee,  ankle, f"thigh_{side}",  roll_z=(0, -1, 0))
        add_bone(f"foot_{side}",  ankle, ball,  f"calf_{side}",   roll_z=(0, 0, 1))
        add_bone(f"ball_{side}",  ball,  toe,   f"foot_{side}",   roll_z=(0, 0, 1))

        # Arms (roll +Z slightly backward/up so elbow bends inward cleanly)
        clav  = M(0.035, 0.020, 1.132)
        shld  = M(0.165, 0.030, 1.120)
        elbow = M(0.285, 0.044, 0.942)
        wrist = M(0.405, 0.000, 0.755)
        palm  = M(0.456, -0.044, 0.650)

        add_bone(f"clavicle_{side}", clav,  shld,  "spine_03",        roll_z=(0, 0, 1))
        add_bone(f"upperarm_{side}", shld,  elbow, f"clavicle_{side}", roll_z=(0, 1, 0))
        add_bone(f"lowerarm_{side}", elbow, wrist, f"upperarm_{side}", roll_z=(0, 1, 0))
        # Hand +Z points toward the palm normal (inward-forward toward body) so fingers curl around +X consistently
        palm_inward = Vector((-sx * 0.65, -0.70, -0.30)).normalized()
        add_bone(f"hand_{side}", wrist, palm, f"lowerarm_{side}", roll_z=palm_inward)

        # 5-finger 3-bone chains interpolated straight from knuckle to exact measured sculpted tip
        # Align thumb roll_z directly toward index/middle grip pocket so +X rotation curls thumb cleanly over the handle!
        thumb_k = M(0.418, -0.042, 0.720)
        thumb_tip = M(0.439, -0.136, 0.671)
        idx_k = M(0.474, -0.072, 0.650)
        thumb_curl_dir = (idx_k - thumb_k + Vector((0.0, 0.0, -0.06))).normalized()
        finger_specs = {
            "thumb":  (thumb_k, thumb_tip, thumb_curl_dir),
            "index":  (idx_k, M(0.520, -0.099, 0.576), palm_inward),
            "middle": (M(0.464, -0.046, 0.630), M(0.497, -0.055, 0.529), palm_inward),
            "ring":   (M(0.442, -0.026, 0.628), M(0.450, -0.043, 0.530), palm_inward),
            "pinky":  (M(0.418, -0.004, 0.638), M(0.398, -0.009, 0.562), palm_inward),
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
    """Right hand: tight closed cleaver grip fist; Left hand: feral clawed ready pose."""
    # Right hand (+X curls inward because roll_z = palm_inward!)
    # Check curl direction: in Blender bone space, rotating +X moves +Y bone axis toward +Z (palm_inward)!
    # Wait: let's verify right-hand rule: X x Y = Z -> +X rotation rotates Y toward +Z! YES!
    # Wait: on right side (sx=-1), let's make sure the curl goes INWARD into the palm for both hands!
    # Since +X rotates +Y toward +Z (and +Z IS palm_inward on BOTH sides!), +X rotation ALWAYS curls inward into the palm!
    right_curls = {
        "index":  (72.0, 78.0, 52.0),
        "middle": (76.0, 82.0, 56.0),
        "ring":   (78.0, 84.0, 58.0),
        "pinky":  (74.0, 80.0, 54.0),
        "thumb":  (58.0, 48.0, 36.0),
    }
    for fname, (c1, c2, c3) in right_curls.items():
        if fname == "thumb":
            # +X rotates +Y directly toward thumb_curl_dir (index knuckle & grip pocket)
            set_pose_rot(arm_obj, "thumb_01_r", (52.0, 0.0, 0.0))
            set_pose_rot(arm_obj, "thumb_02_r", (44.0, 0.0, 0.0))
            set_pose_rot(arm_obj, "thumb_03_r", (32.0, 0.0, 0.0))
        else:
            set_pose_rot(arm_obj, f"{fname}_01_r", (c1, 0.0, 0.0))
            set_pose_rot(arm_obj, f"{fname}_02_r", (c2, 0.0, 0.0))
            set_pose_rot(arm_obj, f"{fname}_03_r", (c3, 0.0, 0.0))

    # Left hand: predatory half-curled feral claw ready pose
    left_curls = {
        "index":  (32.0, 48.0, 36.0),
        "middle": (36.0, 52.0, 40.0),
        "ring":   (40.0, 56.0, 42.0),
        "pinky":  (44.0, 58.0, 44.0),
        "thumb":  (24.0, 26.0, 22.0),
    }
    for fname, (c1, c2, c3) in left_curls.items():
        set_pose_rot(arm_obj, f"{fname}_01_l", (c1, 0.0, 0.0))
        set_pose_rot(arm_obj, f"{fname}_02_l", (c2, 0.0, 0.0))
        set_pose_rot(arm_obj, f"{fname}_03_l", (c3, 0.0, 0.0))


def compute_weapon_r_socket(arm_obj: bpy.types.Object) -> tuple[Matrix, dict]:
    """Seat the cleaver grip dead-center inside the goblin's closed right fist and compute exact UE5 socket spec."""
    bpy.context.view_layer.update()
    pb_hand = arm_obj.pose.bones["hand_r"]
    pb_idx1 = arm_obj.pose.bones["index_01_r"]
    pb_pnk1 = arm_obj.pose.bones["pinky_01_r"]
    pb_mid2 = arm_obj.pose.bones["middle_02_r"]
    pb_mid1 = arm_obj.pose.bones["middle_01_r"]

    # World-space (cm!) positions inside the clenched right fist
    m_arm = arm_obj.matrix_world
    p_idx = m_arm @ pb_idx1.head
    p_pnk = m_arm @ pb_pnk1.head
    p_mid1 = m_arm @ pb_mid1.head
    p_mid2 = m_arm @ pb_mid2.tail
    p_hand_tail = m_arm @ pb_hand.tail

    # Blade +Z axis runs across the clenched palm from pinky side -> index side!
    z_axis = (p_idx - p_pnk).normalized()
    # Grip center sits right inside the curled fingers pocket, shifted +1.8 cm along +z_axis so guard clears index knuckle
    grip_center = p_hand_tail.lerp(p_mid2, 0.44) + (m_arm.to_3x3() @ pb_hand.z_axis).normalized() * 1.4 + z_axis * 1.8

    # Cutting edge +X points forward/outward from the knuckles (perpendicular to blade Z and palm normal)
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

    # Local transform inside Blender hand_r bone space
    hand_world = m_arm @ pb_hand.matrix
    rel_bl = hand_world.inverted() @ weapon_world

    # Convert Blender bone-local matrix -> UE5 bone-local socket transform (UE5 FBX import flips Y axis!)
    # Mirror matrix S = diag(1, -1, 1): M_ue = S @ M_bl @ S
    S = Matrix.Diagonal((1.0, -1.0, 1.0, 1.0))
    rel_ue = S @ rel_bl @ S
    loc_ue = rel_ue.translation
    ux = Vector((rel_ue[0][0], rel_ue[1][0], rel_ue[2][0])).normalized()
    uy = Vector((rel_ue[0][1], rel_ue[1][1], rel_ue[2][1])).normalized()
    uz = Vector((rel_ue[0][2], rel_ue[1][2], rel_ue[2][2])).normalized()

    # Keep right-handed orthonormal basis in UE5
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
        "notes": "Floor 1 Goblin cleaver/shiv right-hand grip measured directly from A_Goblin_HandPose_Combat in tools/blender/rig_goblin_ue5.py.",
    }
    return weapon_world, spec


def stitch_2x2(paths: list[Path], out_path: Path):
    imgs = [bpy.data.images.load(str(p)) for p in paths]
    w, h = imgs[0].size
    canvas = np.zeros((h * 2, w * 2, 4), dtype=np.float32)
    coords = [(0, h), (w, h), (0, 0), (w, 0)]  # TL, TR, BL, BR in Blender bottom-up array
    for img, (ox, oy) in zip(imgs, coords):
        arr = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
        canvas[oy:oy + h, ox:ox + w, :] = arr
    out_img = bpy.data.images.new("GoblinRigQA", width=w * 2, height=h * 2, alpha=True)
    out_img.pixels[:] = canvas.ravel().tolist()
    out_img.filepath_raw = str(out_path)
    out_img.file_format = "PNG"
    out_img.save()


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)

    # 1. Import baked Golden Goblin mesh (meters) and align to UE5 facing (-Y front, +X left, Z=0 soles)
    bpy.ops.import_scene.fbx(filepath=str(GOLDEN_FBX))
    meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected 1 mesh in {GOLDEN_FBX}, found {len(meshes)}")
    goblin = meshes[0]
    goblin.name = "SKM_Monster_Goblin_Floor1"
    bpy.context.view_layer.objects.active = goblin
    goblin.rotation_euler = (0.0, 0.0, math.pi)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    mat = build_golden_material()
    goblin.data.materials.clear()
    goblin.data.materials.append(mat)

    # 1b. Close sculpted wide-open mouth into fierce clenched scowl & cache exact jaw weights
    jaw_weights = close_goblin_mouth_rest_pose(goblin)

    # 2. Build canonical UE5 biped armature (in meters)
    arm_obj = create_ue5_goblin_armature()

    # 3. Bind mesh -> armature with automatic heat weights
    bpy.ops.object.select_all(action="DESELECT")
    goblin.select_set(True)
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")

    # Apply clean anatomical jaw weights (zero bleed onto upper lip/nose/ears)
    apply_explicit_jaw_weights(goblin, jaw_weights)

    # Enforce UE5 max 4 influences per vert + normalize
    bpy.context.view_layer.objects.active = goblin
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)

    # Fail-closed weight QA
    unweighted = 0
    vg_names = {vg.index: vg.name for vg in goblin.vertex_groups}
    bone_vert_counts = {name: 0 for name in REQUIRED_GORE_AND_CORE_BONES}
    for v in goblin.data.vertices:
        total_w = sum(g.weight for g in v.groups)
        if total_w < 0.01:
            unweighted += 1
        for g in v.groups:
            if g.weight > 0.05:
                bname = vg_names.get(g.group, "")
                if bname in bone_vert_counts:
                    bone_vert_counts[bname] += 1

    zero_bones = [b for b, cnt in bone_vert_counts.items() if cnt == 0]
    print(f"[RIG QA] verts={len(goblin.data.vertices)} bones={len(arm_obj.data.bones)} unweighted={unweighted} zero_required_bones={zero_bones}")
    if unweighted > 0 or zero_bones:
        raise RuntimeError(f"RIG_QA_FAILED: unweighted={unweighted}, zero_required_bones={zero_bones}")

    # 4. Convert rig & mesh cleanly to exact UE5 1:1 cm (scale_length=0.01, coordinates in cm)
    enforce_ue5_scene_units_and_fps(60)
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    arm_obj.scale = (100.0, 100.0, 100.0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    bpy.ops.object.select_all(action="DESELECT")
    goblin.select_set(True)
    bpy.context.view_layer.objects.active = goblin
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    # Verify height is exact 150.0 cm
    zs = [v.co.z for v in goblin.data.vertices]
    height_cm = max(zs) - min(zs)
    print(f"[RIG SCALE] height_cm={height_cm:.2f} (min_z={min(zs):.2f}, max_z={max(zs):.2f})")
    if abs(height_cm - 150.0) > 1.0:
        raise RuntimeError(f"Expected 150.0 cm height, got {height_cm:.2f} cm")

    # 5. Export base neutral A-pose SkeletalMesh FBX (no baked anim)
    skm_fbx = export_skeletal_mesh_fbx(
        OUT_DIR / "SKM_Monster_Goblin_Floor1.fbx",
        arm_obj,
        [goblin],
        fps=60,
        bake_anim=False,
        bake_all_actions=False,
    )

    # 6. Author 1-frame A_Goblin_HandPose_Combat + compute exact weapon_r_socket
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    bpy.context.scene.frame_start = 0
    bpy.context.scene.frame_end = 1
    bpy.context.scene.frame_set(0)

    act = bpy.data.actions.new("A_Goblin_HandPose_Combat")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    for f_idx in (0, 1):
        bpy.context.scene.frame_set(f_idx)
        for pb in arm_obj.pose.bones:
            pb.keyframe_insert(data_path="rotation_euler", frame=f_idx)
            pb.keyframe_insert(data_path="location", frame=f_idx)

    weapon_world, socket_spec = compute_weapon_r_socket(arm_obj)

    handpose_fbx = export_skeletal_mesh_fbx(
        OUT_DIR / "A_Goblin_HandPose_Combat.fbx",
        arm_obj,
        [goblin],
        fps=60,
        bake_anim=True,
        bake_all_actions=False,
    )

    # Clear action so we can freely pose for the 4-panel deformation QA render
    arm_obj.animation_data.action = None

    # Import cleaver and parent to hand_r via exact weapon_world transform
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(CLEAVER_FBX))
    cleaver_objs = [o for o in bpy.data.objects if o not in before and o.type == "MESH" and not o.name.startswith("UCX_")]
    for o in [o for o in bpy.data.objects if o not in before and o.name.startswith("UCX_")]:
        bpy.data.objects.remove(o, do_unlink=True)
    cleaver = cleaver_objs[0]
    cleaver.parent = arm_obj
    cleaver.parent_type = "BONE"
    cleaver.parent_bone = "hand_r"
    pb_hr = arm_obj.pose.bones["hand_r"]
    # Blender bone-parenting uses bone TAIL as origin! Set matrix_world directly after parenting.
    cleaver.matrix_world = weapon_world

    # 7. Render 4-panel Deformation & Grip QA sheet (Cycles CPU/GPU)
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
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.75

    center = Vector((0.0, 0.0, 75.0))
    for name, loc, energy in [
        ("Key", Vector((120.0, -220.0, 180.0)), 650000.0),
        ("Fill", Vector((-160.0, -140.0, 100.0)), 220000.0),
        ("Rim", Vector((0.0, 220.0, 170.0)), 380000.0),
    ]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 90.0
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (center - loc).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("C")
    cd.lens = 55.0
    cd.clip_start = 1.0
    cd.clip_end = 10000.0
    cam = bpy.data.objects.new("C", cd)
    scene.collection.objects.link(cam)
    scene.camera = cam

    def snap(fname: str, cam_loc: Vector, look_at: Vector, lens: float = 55.0) -> Path:
        cd.lens = lens
        cam.location = cam_loc
        cam.rotation_euler = (look_at - cam_loc).to_track_quat("-Z", "Y").to_euler()
        p = QA_DIR / fname
        scene.render.filepath = str(p)
        bpy.ops.render.render(write_still=True)
        return p

    # Panel 1: A-pose front with combat grip + cleaver
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    bpy.context.view_layer.update()
    p1 = snap("_rig_p1.png", Vector((0.0, -260.0, 82.0)), Vector((0.0, 0.0, 75.0)))

    # Panel 2: Hunched Skaven combat crouch pose (3/4 view)
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    arm_obj.pose.bones["pelvis"].location = Vector((0.0, 0.0, -14.0))
    set_pose_rot(arm_obj, "spine_01", (14.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "spine_02", (16.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "spine_03", (14.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "neck_01",  (-18.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "head",     (-14.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "thigh_l",  (-32.0, 0.0, 8.0))
    set_pose_rot(arm_obj, "calf_l",   (52.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "foot_l",   (-20.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "thigh_r",  (-24.0, 0.0, -8.0))
    set_pose_rot(arm_obj, "calf_r",   (44.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "foot_r",   (-18.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_r", (-35.0, -20.0, -35.0))
    set_pose_rot(arm_obj, "lowerarm_r", (-55.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_l", (-40.0, 20.0, 35.0))
    set_pose_rot(arm_obj, "lowerarm_l", (-65.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    p2 = snap("_rig_p2.png", Vector((145.0, -210.0, 80.0)), Vector((0.0, 0.0, 65.0)))

    # Panel 3: Raised overhead cleaver strike pose
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    set_pose_rot(arm_obj, "spine_02", (10.0, -12.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_r", (-110.0, -15.0, -25.0))
    set_pose_rot(arm_obj, "lowerarm_r", (-45.0, 0.0, 0.0))
    set_pose_rot(arm_obj, "upperarm_l", (-35.0, 15.0, 25.0))
    set_pose_rot(arm_obj, "lowerarm_l", (-60.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    p3 = snap("_rig_p3.png", Vector((-140.0, -220.0, 105.0)), Vector((0.0, 0.0, 90.0)))

    # Panel 4: Right-hand cleaver grip closeup
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    bpy.context.view_layer.update()
    hand_pos = arm_obj.matrix_world @ arm_obj.pose.bones["hand_r"].tail
    p4 = snap("_rig_p4.png", hand_pos + Vector((-22.0, -45.0, 8.0)), hand_pos + Vector((0.0, -2.0, -4.0)), lens=75.0)

    sheet_path = QA_DIR / "Goblin_Rig_QA.png"
    stitch_2x2([p1, p2, p3, p4], sheet_path)
    for tmp in (p1, p2, p3, p4):
        try:
            tmp.unlink()
        except OSError:
            pass

    # 8. Render dedicated 2x2 Face / Jaw Articulation QA sheet (Closed Scowl Front, Closed Scowl 3/4, Growl -10°, Screech -20°)
    clear_pose(arm_obj)
    apply_combat_hand_pose(arm_obj)
    face_target = Vector((0.0, -8.0, 132.5))
    bpy.context.view_layer.update()
    j1 = snap("_jaw_1.png", Vector((0.0, -68.0, 134.0)), face_target, lens=85.0)
    j2 = snap("_jaw_2.png", Vector((36.0, -58.0, 134.0)), face_target, lens=85.0)
    set_pose_rot(arm_obj, "jaw", (-10.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    j3 = snap("_jaw_3.png", Vector((24.0, -62.0, 134.0)), face_target, lens=85.0)
    set_pose_rot(arm_obj, "jaw", (-20.0, 0.0, 0.0))
    bpy.context.view_layer.update()
    j4 = snap("_jaw_4.png", Vector((24.0, -62.0, 134.0)), face_target, lens=85.0)
    jaw_sheet_path = QA_DIR / "Goblin_Jaw_QA.png"
    stitch_2x2([j1, j2, j3, j4], jaw_sheet_path)
    for tmp in (j1, j2, j3, j4):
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
    qa_json_path = QA_DIR / "Goblin_Rig_QA.json"
    qa_json_path.write_text(json.dumps(qa_json, indent=2), encoding="utf-8")

    # Save master rig .blend for future iteration / Branch 2 gore cuts
    blend_path = OUT_DIR / "Goblin_Floor1_MasterRig.blend"
    clear_pose(arm_obj)
    bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))

    print(f"GOBLIN_RIG_OK height_cm={height_cm:.2f} bones={len(arm_obj.data.bones)} unweighted={unweighted} skm={skm_fbx.name} handpose={handpose_fbx.name}")
    print(f"GOBLIN_SOCKET_SPEC={json.dumps(socket_spec)}")


if __name__ == "__main__":
    main()
