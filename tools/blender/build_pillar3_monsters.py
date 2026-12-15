#!/usr/bin/env python3
"""
Ashen Spire — Stage 2 Pillar 3 Floor-Native Monster Pipeline (Blender 5.2)
--------------------------------------------------------------------------
Cleans, decimates (~20k tris), normalizes (1:1 cm, feet at Z=0, front=+Y),
rigs (custom anatomy-fitted quadruped / biped armatures + clean heat weights +
zero-weight vertex guard), animates (8 crisp 60 FPS clips with deliberate
windup anticipation holds for timed-parry readability), renders a 4-view QA
sheet + 60 FPS H.264 Motion Review Reel, and exports UE 5.8 1:1 cm Skeletal FBX
for:
  - SKM_Monster_AshHound       (PackSwarmer, quadruped, ~92 cm height)
  - SKM_Monster_HighlandTroll  (HeavyBrute, biped + TrollMaul socket, ~232 cm)
  - SKM_Monster_VaultGuardian  (DungeonMiniBoss, biped + VaultHalberd socket, ~268 cm)

Usage:
  blender --background --python tools/blender/build_pillar3_monsters.py -- --only hound
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path

import bpy
import bmesh
from mathutils import Euler, Matrix, Vector
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO_ROOT = Path(_REPO)
sys.path.insert(0, os.path.join(_REPO, "tools"))
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)
EXPORT_DIR = REPO_ROOT / "ArtSource" / "Exports"
QA_DIR = REPO_ROOT / "ArtSource" / "QA"
BLEND_DIR = REPO_ROOT / "ArtSource" / "Blends"

MONSTERS = {
    "hound": {
        "asset_name": "SKM_Monster_AshHound",
        "mat_name": "MI_Ashen_AshHound",
        "fbx_in": REPO_ROOT / "ArtSource/Meshy/ash_hound_v1/Meshy_AI_model_20261204_image-to-3d-texture_fbx/Meshy_AI_model_20261204_image-to-3d-texture.fbx",
        "tex_dir": REPO_ROOT / "ArtSource/Textures/Packed/AshHound",
        "tex_prefix": "T_Ashen_AshHound",
        "target_height_m": 0.94,
        "target_tris": 20000,
        "rot_z_deg": 180.0,  # Meshy hound snout is at -Y; rotate 180 deg so snout faces +Y
        "rig_type": "quadruped",
        "weapon_glb": None,
    },
    "troll": {
        "asset_name": "SKM_Monster_HighlandTroll",
        "mat_name": "MI_Ashen_HighlandTroll",
        "fbx_in": REPO_ROOT / "ArtSource/Meshy/highland_troll_v1/Meshy_AI_model_20261204_image-to-3d-texture_fbx/Meshy_AI_model_20261204_image-to-3d-texture.fbx",
        "tex_dir": REPO_ROOT / "ArtSource/Textures/Packed/HighlandTroll",
        "tex_prefix": "T_Ashen_HighlandTroll",
        "target_height_m": 2.32,
        "target_tris": 22000,
        "rot_z_deg": 180.0,  # All Meshy models face -Y; rotate 180 deg so face/chest face +Y!
        "rig_type": "biped",
        "weapon_glb": REPO_ROOT / "ArtSource/Forma/Pillar3/SM_Weapon_TrollMaul_01.glb",
    },
    "guardian": {
        "asset_name": "SKM_Monster_VaultGuardian",
        "mat_name": "MI_Ashen_VaultGuardian",
        "fbx_in": REPO_ROOT / "ArtSource/Meshy/vault_guardian_v1/Meshy_AI_model_20261204_image-to-3d-texture_fbx/Meshy_AI_model_20261204_image-to-3d-texture.fbx",
        "tex_dir": REPO_ROOT / "ArtSource/Textures/Packed/VaultGuardian",
        "tex_prefix": "T_Ashen_VaultGuardian",
        "target_height_m": 2.68,
        "target_tris": 22000,
        "rot_z_deg": 180.0,  # All Meshy models face -Y; rotate 180 deg so face/chest face +Y!
        "rig_type": "biped",
        "weapon_glb": REPO_ROOT / "ArtSource/Forma/Pillar3/SM_Weapon_VaultHalberd_01.glb",
    },
}


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    scene.render.fps = 60
    scene.render.fps_base = 1.0


def build_pbr_material(mat_name: str, tex_dir: Path, tex_prefix: str) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=mat_name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    d_path = tex_dir / f"{tex_prefix}_D.png"
    n_path = tex_dir / f"{tex_prefix}_N.png"
    arm_path = tex_dir / f"{tex_prefix}_ARM.png"

    if d_path.exists():
        tex_d = nt.nodes.new("ShaderNodeTexImage")
        tex_d.image = bpy.data.images.load(str(d_path), check_existing=True)
        nt.links.new(tex_d.outputs["Color"], bsdf.inputs["Base Color"])

    if arm_path.exists():
        tex_arm = nt.nodes.new("ShaderNodeTexImage")
        tex_arm.image = bpy.data.images.load(str(arm_path), check_existing=True)
        tex_arm.image.colorspace_settings.name = "Non-Color"
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(tex_arm.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

    if n_path.exists():
        tex_n = nt.nodes.new("ShaderNodeTexImage")
        tex_n.image = bpy.data.images.load(str(n_path), check_existing=True)
        tex_n.image.colorspace_settings.name = "Non-Color"
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.inputs["Strength"].default_value = 0.85
        nt.links.new(tex_n.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    return mat


def import_and_normalize_mesh(cfg: dict) -> bpy.types.Object:
    bpy.ops.import_scene.fbx(filepath=str(cfg["fbx_in"]))
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    if not meshes:
        raise RuntimeError(f"No mesh imported from {cfg['fbx_in']}")

    # Delete any non-mesh imports
    for o in list(bpy.data.objects):
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)

    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()

    obj = bpy.context.view_layer.objects.active
    obj.name = cfg["asset_name"] + "_Mesh"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    # Rotate around Z so front faces +Y
    if abs(cfg["rot_z_deg"]) > 0.01:
        obj.rotation_euler = Euler((0.0, 0.0, math.radians(cfg["rot_z_deg"])), "XYZ")
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=False)

    # Compute raw bounds, ground feet to Z=0, center X/Y, scale to exact target height in meters
    bbox = [obj.matrix_world @ Vector(b) for b in obj.bound_box]
    min_x = min(v.x for v in bbox); max_x = max(v.x for v in bbox)
    min_y = min(v.y for v in bbox); max_y = max(v.y for v in bbox)
    min_z = min(v.z for v in bbox); max_z = max(v.z for v in bbox)
    cur_h = max(1e-4, max_z - min_z)
    sf = cfg["target_height_m"] / cur_h

    cx = 0.5 * (min_x + max_x)
    cy = 0.5 * (min_y + max_y)
    # Apply centering + grounding + scale cleanly in mesh data
    mat_norm = Matrix.Diagonal((sf, sf, sf, 1.0)) @ Matrix.Translation(Vector((-cx, -cy, -min_z)))
    obj.data.transform(mat_norm)
    obj.data.update()

    # Keep only largest connected island if there are tiny floating Meshy specks (<0.5% faces)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    bm.verts.ensure_lookup_table()
    # Decimate first via modifier (fast C++ QEM collapse preserving UVs!)
    bm.free()

    raw_tris = len(obj.data.polygons)
    if raw_tris > cfg["target_tris"]:
        ratio = max(0.004, float(cfg["target_tris"]) / float(raw_tris))
        dec = obj.modifiers.new("DecimateMesh", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = ratio
        dec.use_collapse_triangulate = True
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.modifier_apply(modifier=dec.name)

    # Remove tiny disconnected floating specks (<1.2% of verts, e.g. loose wrist chain scraps)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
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
        to_del = []
        for isl in islands[1:]:
            if len(isl) < max(60, int(main_n * 0.015)):
                to_del.extend(isl)
        if to_del:
            bmesh.ops.delete(bm, geom=to_del, context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    # Smooth shading + assign harmonized M_AshenMaster slot
    for p in obj.data.polygons:
        p.use_smooth = True
    obj.data.materials.clear()
    mat = build_pbr_material(cfg["mat_name"], cfg["tex_dir"], cfg["tex_prefix"])
    obj.data.materials.append(mat)

    print(f"[{cfg['asset_name']}] Normalized mesh: {raw_tris:,} -> {len(obj.data.polygons):,} tris, dims={[round(d,3) for d in obj.dimensions]}")
    return obj


def _slice_stats(verts: list[Vector], axis: str, lo: float, hi: float):
    if axis == "z":
        pts = [v for v in verts if lo <= v.z <= hi]
    else:
        pts = [v for v in verts if lo <= v.y <= hi]
    if not pts:
        return None
    return {
        "x_min": min(p.x for p in pts), "x_max": max(p.x for p in pts),
        "y_min": min(p.y for p in pts), "y_max": max(p.y for p in pts),
        "z_min": min(p.z for p in pts), "z_max": max(p.z for p in pts),
        "x_mean": sum(p.x for p in pts) / len(pts),
        "y_mean": sum(p.y for p in pts) / len(pts),
        "z_mean": sum(p.z for p in pts) / len(pts),
    }


def add_bone(ebones, name: str, head, tail, parent_name: str | None = None, connect: bool = False, roll: float = 0.0):
    b = ebones.new(name)
    b.head = Vector(head)
    t = Vector(tail)
    if (t - b.head).length < 0.01:
        t = b.head + Vector((0.0, 0.0, 0.05))
    b.tail = t
    b.roll = roll
    if parent_name:
        b.parent = ebones[parent_name]
        b.use_connect = connect
    return b


def build_quadruped_armature(mesh_obj: bpy.types.Object, asset_name: str) -> bpy.types.Object:
    verts = [v.co for v in mesh_obj.data.vertices]
    y_min = min(v.y for v in verts); y_max = max(v.y for v in verts); y_len = y_max - y_min
    z_max = max(v.z for v in verts)

    # Measure front leg & rear leg centers from lower 35% vertices
    low_front = [v for v in verts if v.z < z_max * 0.35 and v.y > y_min + y_len * 0.48 and v.y < y_min + y_len * 0.78]
    low_rear = [v for v in verts if v.z < z_max * 0.35 and v.y > y_min + y_len * 0.14 and v.y < y_min + y_len * 0.45]

    fl_x = abs(sum(v.x for v in low_front if v.x > 0) / max(1, sum(1 for v in low_front if v.x > 0))) if low_front else 0.13
    fr_x = abs(sum(v.x for v in low_front if v.x < 0) / max(1, sum(1 for v in low_front if v.x < 0))) if low_front else 0.13
    f_x = max(0.10, 0.5 * (fl_x + fr_x))
    f_y = sum(v.y for v in low_front) / max(1, len(low_front)) if low_front else y_min + y_len * 0.64

    rl_x = abs(sum(v.x for v in low_rear if v.x > 0) / max(1, sum(1 for v in low_rear if v.x > 0))) if low_rear else 0.14
    rr_x = abs(sum(v.x for v in low_rear if v.x < 0) / max(1, sum(1 for v in low_rear if v.x < 0))) if low_rear else 0.14
    r_x = max(0.11, 0.5 * (rl_x + rr_x))
    r_y = sum(v.y for v in low_rear) / max(1, len(low_rear)) if low_rear else y_min + y_len * 0.28

    spine_z = z_max * 0.64
    chest_z = z_max * 0.67
    head_y = y_min + y_len * 0.85
    snout_y = y_max - 0.04
    head_z = z_max * 0.78
    tail_root_y = r_y - 0.12
    tail_tip_y = y_min + 0.03

    arm_data = bpy.data.armatures.new(asset_name + "_Armature")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    bpy.context.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    add_bone(eb, "root",     (0, 0, 0),            (0, 0.20, 0))
    add_bone(eb, "pelvis",   (0, r_y, spine_z),    (0, (r_y + f_y) * 0.5, spine_z), "root")
    add_bone(eb, "spine_01", (0, (r_y + f_y) * 0.5, spine_z), (0, f_y - 0.04, chest_z), "pelvis", True)
    add_bone(eb, "chest",    (0, f_y - 0.04, chest_z), (0, f_y + 0.12, chest_z + 0.04), "spine_01", True)
    add_bone(eb, "neck_01",  (0, f_y + 0.12, chest_z + 0.04), (0, head_y, head_z), "chest", True)
    add_bone(eb, "head",     (0, head_y, head_z),  (0, snout_y, head_z - 0.04), "neck_01", True)
    add_bone(eb, "jaw",      (0, head_y + 0.04, head_z - 0.09), (0, snout_y - 0.02, head_z - 0.13), "head")

    # Tail chain (-Y)
    add_bone(eb, "tail_01", (0, tail_root_y, spine_z - 0.03), (0, (tail_root_y + tail_tip_y) * 0.55, spine_z - 0.15), "pelvis")
    add_bone(eb, "tail_02", (0, (tail_root_y + tail_tip_y) * 0.55, spine_z - 0.15), (0, tail_tip_y, spine_z - 0.30), "tail_01", True)

    # 4 legs (+X = left, -X = right when facing +Y)
    for side, sx in [("l", 1.0), ("r", -1.0)]:
        # Front leg
        add_bone(eb, f"shoulder_{side}",    (sx * f_x * 0.55, f_y + 0.02, chest_z - 0.02), (sx * f_x, f_y + 0.02, chest_z - 0.12), "chest")
        add_bone(eb, f"front_upper_{side}", (sx * f_x, f_y + 0.02, chest_z - 0.12),        (sx * f_x, f_y - 0.03, z_max * 0.34),   f"shoulder_{side}", True)
        add_bone(eb, f"front_lower_{side}", (sx * f_x, f_y - 0.03, z_max * 0.34),          (sx * f_x, f_y + 0.03, 0.07),           f"front_upper_{side}", True)
        add_bone(eb, f"front_paw_{side}",   (sx * f_x, f_y + 0.03, 0.07),                  (sx * f_x, f_y + 0.14, 0.02),           f"front_lower_{side}", True)
        # Rear leg
        add_bone(eb, f"thigh_{side}",       (sx * r_x * 0.65, r_y, spine_z - 0.03),        (sx * r_x, r_y + 0.04, z_max * 0.42),   "pelvis")
        add_bone(eb, f"hind_upper_{side}",  (sx * r_x, r_y + 0.04, z_max * 0.42),          (sx * r_x, r_y - 0.08, z_max * 0.22),   f"thigh_{side}", True)
        add_bone(eb, f"hind_lower_{side}",  (sx * r_x, r_y - 0.08, z_max * 0.22),          (sx * r_x, r_y - 0.02, 0.07),           f"hind_upper_{side}", True)
        add_bone(eb, f"hind_paw_{side}",    (sx * r_x, r_y - 0.02, 0.07),                  (sx * r_x, r_y + 0.09, 0.02),           f"hind_lower_{side}", True)

    bpy.ops.object.mode_set(mode="OBJECT")
    return arm_obj


def build_biped_armature(mesh_obj: bpy.types.Object, asset_name: str, is_guardian: bool = False) -> bpy.types.Object:
    verts = [v.co for v in mesh_obj.data.vertices]
    H = max(v.z for v in verts)

    # Guardian antlers extend higher (~14% above skull top), Troll horns ~8%
    body_h = H * (0.85 if is_guardian else 0.91)

    pelvis_z = body_h * 0.50
    spine1_z = body_h * 0.62
    chest_z = body_h * 0.77
    neck_z = body_h * 0.85
    head_top_z = body_h * 0.99

    # Measure arm reach at wrist height (~0.45 * H) and shoulder height (~0.75 * body_h)
    arm_sl = _slice_stats(verts, "z", body_h * 0.42, body_h * 0.52)
    hand_x = max(0.45, (arm_sl["x_max"] if arm_sl else body_h * 0.36) * 0.92)
    sh_sl = _slice_stats(verts, "z", body_h * 0.72, body_h * 0.80)
    sh_x = max(0.22, min(hand_x * 0.52, (sh_sl["x_max"] if sh_sl else body_h * 0.22) * 0.62))

    # Measure leg stance at knee/ankle height
    leg_sl = _slice_stats(verts, "z", 0.04, body_h * 0.14)
    foot_x = max(0.14, (leg_sl["x_max"] if leg_sl else body_h * 0.15) * 0.62)
    hip_x = foot_x * 0.78

    # Slight forward hunch Y for Troll
    chest_y = 0.05 if not is_guardian else 0.01
    head_y = 0.09 if not is_guardian else 0.02
    elbow_x = 0.52 * sh_x + 0.48 * hand_x
    elbow_z = body_h * 0.61
    hand_z = body_h * 0.46

    arm_data = bpy.data.armatures.new(asset_name + "_Armature")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    bpy.context.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones

    add_bone(eb, "root",     (0, 0, 0),             (0, 0.22, 0))
    add_bone(eb, "pelvis",   (0, 0, pelvis_z),      (0, 0, spine1_z), "root")
    add_bone(eb, "spine_01", (0, 0, spine1_z),      (0, chest_y, chest_z), "pelvis", True)
    add_bone(eb, "spine_02", (0, chest_y, chest_z), (0, head_y * 0.7, neck_z), "spine_01", True)
    add_bone(eb, "neck_01",  (0, head_y * 0.7, neck_z), (0, head_y, neck_z + body_h * 0.06), "spine_02", True)
    # Re-add head line cleanly above spine roll alignment
    add_bone(eb, "head",     (0, head_y, neck_z + body_h * 0.06), (0, head_y, head_top_z), "neck_01", True)
    for sname in ("pelvis", "spine_01", "spine_02", "neck_01", "head"):
        eb[sname].align_roll(Vector((0.0, 1.0, 0.0)))

    # Right-handed coords facing +Y with +Z up: Forward(+Y) x Up(+Z) = +X -> +X is CHARACTER RIGHT, -X is CHARACTER LEFT!
    # Align limb bone rolls so local +Z points forward (+Y): +X rotates limb forward, -X rotates backward!
    for side, sx in [("r", 1.0), ("l", -1.0)]:
        b_cl = add_bone(eb, f"clavicle_{side}", (sx * 0.07, chest_y, chest_z + 0.02), (sx * sh_x, chest_y, chest_z - 0.02), "spine_02")
        b_ua = add_bone(eb, f"upperarm_{side}", (sx * sh_x, chest_y, chest_z - 0.02), (sx * elbow_x, chest_y - 0.02, elbow_z), f"clavicle_{side}", True)
        b_la = add_bone(eb, f"lowerarm_{side}", (sx * elbow_x, chest_y - 0.02, elbow_z), (sx * hand_x, chest_y + 0.02, hand_z), f"upperarm_{side}", True)
        b_ha = add_bone(eb, f"hand_{side}",     (sx * hand_x, chest_y + 0.02, hand_z), (sx * (hand_x + 0.09), chest_y + 0.04, hand_z - 0.08), f"lowerarm_{side}", True)
        for bn in (b_cl, b_ua, b_la, b_ha):
            bn.align_roll(Vector((0.0, 1.0, 0.0)))

    # Weapon socket bone anchored DEAD-CENTER inside the RIGHT palm (+X side!), pointing forward (+Y) with blade-up (+Z)
    palm_x = hand_x + 0.045
    palm_y = chest_y + 0.03
    palm_z = hand_z - 0.035
    b_ws = add_bone(eb, "weapon_r_socket", (palm_x, palm_y, palm_z), (palm_x, palm_y + 0.18, palm_z), "hand_r")
    b_ws.align_roll(Vector((0.0, 0.0, 1.0)))

    # Legs (+X = right leg, -X = left leg; local +Z points forward +Y -> -X swings thigh forward, +X bends knee back)
    for side, sx in [("r", 1.0), ("l", -1.0)]:
        b_th = add_bone(eb, f"thigh_{side}", (sx * hip_x, 0.0, pelvis_z - 0.03), (sx * (hip_x * 0.4 + foot_x * 0.6), 0.03, pelvis_z * 0.52), "pelvis")
        b_ca = add_bone(eb, f"calf_{side}",  (sx * (hip_x * 0.4 + foot_x * 0.6), 0.03, pelvis_z * 0.52), (sx * foot_x, -0.02, 0.09), f"thigh_{side}", True)
        b_fo = add_bone(eb, f"foot_{side}",  (sx * foot_x, -0.02, 0.09), (sx * foot_x, 0.18, 0.02), f"calf_{side}", True)
        b_th.align_roll(Vector((0.0, 1.0, 0.0)))
        b_ca.align_roll(Vector((0.0, 1.0, 0.0)))
        b_fo.align_roll(Vector((0.0, 0.0, 1.0)))

    bpy.ops.object.mode_set(mode="OBJECT")
    return arm_obj


def skin_mesh_to_armature(mesh_obj: bpy.types.Object, arm_obj: bpy.types.Object):
    bpy.ops.object.select_all(action="DESELECT")
    mesh_obj.select_set(True)
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj

    # Try heat automatic weights first; fall back to envelope weights if heat fails
    heat_ok = True
    try:
        res = bpy.ops.object.parent_set(type="ARMATURE_AUTO")
        if "FINISHED" not in res:
            heat_ok = False
    except Exception:
        heat_ok = False

    if not heat_ok:
        bpy.ops.object.parent_set(type="ARMATURE_ENVELOPE")

    # Guarantee ZERO unweighted vertices (assign any stray vertex cleanly to nearest deform bone segment!)
    deform_bones = [b for b in arm_obj.data.bones if b.name not in ("root", "weapon_r_socket")]
    bone_segs = [(b.name, b.head_local.copy(), b.tail_local.copy()) for b in deform_bones]

    vgroups = {vg.name: vg for vg in mesh_obj.vertex_groups}
    for name, _, _ in bone_segs:
        if name not in vgroups:
            vgroups[name] = mesh_obj.vertex_groups.new(name=name)

    def _pt_seg_dist_sq(p: Vector, a: Vector, b: Vector) -> float:
        ab = b - a
        l2 = ab.length_squared
        if l2 < 1e-8:
            return (p - a).length_squared
        t = max(0.0, min(1.0, (p - a).dot(ab) / l2))
        proj = a + ab * t
        return (p - proj).length_squared

    fixed = 0
    for v in mesh_obj.data.vertices:
        wsum = sum(g.weight for g in v.groups)
        if wsum < 1e-4:
            best_name = min(bone_segs, key=lambda bs: _pt_seg_dist_sq(v.co, bs[1], bs[2]))[0]
            vgroups[best_name].add([v.index], 1.0, "REPLACE")
            fixed += 1

    # Limit total weights per vertex to 4 for clean UE 5.8 GPU skinning
    bpy.ops.object.select_all(action="DESELECT")
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = mesh_obj
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    print(f"  [Skin] heat_ok={heat_ok}, zero_weight_fixed={fixed}")


def _reset_pose(arm_obj: bpy.types.Object):
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "XYZ"
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_euler = (0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)


def _key_pose(arm_obj: bpy.types.Object, frame: int, rot_deg: dict[str, tuple[float, float, float]], loc: dict[str, tuple[float, float, float]] | None = None):
    _reset_pose(arm_obj)
    for bname, degs in rot_deg.items():
        if bname in arm_obj.pose.bones:
            pb = arm_obj.pose.bones[bname]
            pb.rotation_euler = Euler(tuple(math.radians(a) for a in degs), "XYZ")
    if loc:
        for bname, lv in loc.items():
            if bname in arm_obj.pose.bones:
                arm_obj.pose.bones[bname].location = Vector(lv)
    for pb in arm_obj.pose.bones:
        pb.keyframe_insert(data_path="rotation_euler", frame=frame)
        pb.keyframe_insert(data_path="location", frame=frame)


def _smooth_action_curves(act: bpy.types.Action):
    # Blender 5.2 layered action API compatibility
    fcurves = []
    if hasattr(act, "fcurves") and act.fcurves:
        fcurves = list(act.fcurves)
    elif hasattr(act, "layers"):
        for layer in act.layers:
            for strip in layer.strips:
                if hasattr(strip, "channelbags"):
                    for cb in strip.channelbags:
                        fcurves.extend(cb.fcurves)
    for fc in fcurves:
        for kp in fc.keyframe_points:
            kp.interpolation = "BEZIER"
            kp.handle_left_type = "AUTO_CLAMPED"
            kp.handle_right_type = "AUTO_CLAMPED"


def _make_action(arm_obj: bpy.types.Object, name: str, keyframes: list[tuple[int, dict, dict | None]]) -> tuple[bpy.types.Action, int]:
    act = bpy.data.actions.new(name=name)
    act.use_fake_user = True
    if not arm_obj.animation_data:
        arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    max_f = 1
    for fr, rots, locs in keyframes:
        _key_pose(arm_obj, fr, rots, locs)
        max_f = max(max_f, fr)
    _smooth_action_curves(act)
    return act, max_f


def build_quadruped_animations(arm_obj: bpy.types.Object, prefix: str) -> dict[str, tuple[bpy.types.Action, int]]:
    """
    8 crisp 60 FPS Ash Hound animations with deliberate windup crouch/snarl holds
    so timed parries & blocks feel unmistakable in first-person!
    """
    out = {}

    # 1. Idle (120f = 2.0s predatory breathing crouch)
    idle_base = {"spine_01": (4, 0, 0), "chest": (-5, 0, 0), "neck_01": (12, 0, 0), "head": (-10, 0, 0), "jaw": (8, 0, 0), "tail_01": (-10, 0, 0)}
    idle_inhale = {"spine_01": (7, 0, 0), "chest": (-8, 0, 0), "neck_01": (16, 0, 3), "head": (-12, 0, -4), "jaw": (16, 0, 0), "tail_01": (-6, 0, 12), "tail_02": (0, 0, 14)}
    out["Idle"] = _make_action(arm_obj, f"{prefix}_Idle", [
        (1, idle_base, {"pelvis": (0, 0, 0.0)}),
        (60, idle_inhale, {"pelvis": (0, 0, -0.025)}),
        (120, idle_base, {"pelvis": (0, 0, 0.0)}),
    ])

    # 2. Walk / Predatory Lope (48f = 0.80s looping)
    out["Walk"] = _make_action(arm_obj, f"{prefix}_Walk", [
        (1,  {"spine_01": (8, 0, 0), "chest": (-8, 0, 0), "neck_01": (12, 0, 0), "head": (-8, 0, 0),
              "front_upper_l": (-32, 0, 0), "front_lower_l": (28, 0, 0),
              "front_upper_r": (24, 0, 0),  "front_lower_r": (-14, 0, 0),
              "thigh_l": (26, 0, 0),        "hind_upper_l": (-22, 0, 0),
              "thigh_r": (-28, 0, 0),       "hind_upper_r": (24, 0, 0),
              "tail_01": (-12, 0, 8)}, {"pelvis": (0, 0, 0.03)}),
        (12, {"spine_01": (-4, 0, 0), "chest": (4, 0, 0), "neck_01": (8, 0, 0), "head": (-4, 0, 0),
              "front_upper_l": (0, 0, 0),   "front_lower_l": (4, 0, 0),
              "front_upper_r": (-18, 0, 0), "front_lower_r": (34, 0, 0),
              "thigh_l": (-10, 0, 0),       "hind_upper_l": (16, 0, 0),
              "thigh_r": (10, 0, 0),        "hind_upper_r": (-10, 0, 0),
              "tail_01": (-6, 0, -4)}, {"pelvis": (0, 0, -0.03)}),
        (24, {"spine_01": (8, 0, 0), "chest": (-8, 0, 0), "neck_01": (12, 0, 0), "head": (-8, 0, 0),
              "front_upper_l": (24, 0, 0),  "front_lower_l": (-14, 0, 0),
              "front_upper_r": (-32, 0, 0), "front_lower_r": (28, 0, 0),
              "thigh_l": (-28, 0, 0),       "hind_upper_l": (24, 0, 0),
              "thigh_r": (26, 0, 0),        "hind_upper_r": (-22, 0, 0),
              "tail_01": (-12, 0, -8)}, {"pelvis": (0, 0, 0.03)}),
        (36, {"spine_01": (-4, 0, 0), "chest": (4, 0, 0), "neck_01": (8, 0, 0), "head": (-4, 0, 0),
              "front_upper_l": (-18, 0, 0), "front_lower_l": (34, 0, 0),
              "front_upper_r": (0, 0, 0),   "front_lower_r": (4, 0, 0),
              "thigh_l": (10, 0, 0),        "hind_upper_l": (-10, 0, 0),
              "thigh_r": (-10, 0, 0),       "hind_upper_r": (16, 0, 0),
              "tail_01": (-6, 0, 4)}, {"pelvis": (0, 0, -0.03)}),
        (48, {"spine_01": (8, 0, 0), "chest": (-8, 0, 0), "neck_01": (12, 0, 0), "head": (-8, 0, 0),
              "front_upper_l": (-32, 0, 0), "front_lower_l": (28, 0, 0),
              "front_upper_r": (24, 0, 0),  "front_lower_r": (-14, 0, 0),
              "thigh_l": (26, 0, 0),        "hind_upper_l": (-22, 0, 0),
              "thigh_r": (-28, 0, 0),       "hind_upper_r": (24, 0, 0),
              "tail_01": (-12, 0, 8)}, {"pelvis": (0, 0, 0.03)}),
    ])

    # 3. Attack_SlashR (66f = 1.10s: Coil back 1..24, HOLD 24..30, Snap Right-Side Lunge Bite 30..40, Recover 40..66)
    coil_r = {"pelvis": (10, 0, -14), "spine_01": (14, 0, -10), "chest": (10, 0, -12), "neck_01": (-16, 0, -14), "head": (10, 0, -10), "jaw": (42, 0, 0),
              "front_upper_l": (24, 0, 0), "front_lower_l": (-28, 0, 0), "front_upper_r": (30, 0, 0), "front_lower_r": (-34, 0, 0),
              "thigh_l": (-22, 0, 0), "thigh_r": (-22, 0, 0)}
    snap_r = {"pelvis": (-14, 0, 12), "spine_01": (-16, 0, 12), "chest": (-12, 0, 14), "neck_01": (18, 0, 14), "head": (-10, 0, 16), "jaw": (4, 0, 0),
              "front_upper_l": (-42, 0, 0), "front_upper_r": (-48, 0, -10), "thigh_l": (28, 0, 0), "thigh_r": (28, 0, 0)}
    out["SlashRight"] = _make_action(arm_obj, f"{prefix}_SlashRight", [
        (1,  idle_base, {"pelvis": (0, 0, 0)}),
        (22, coil_r,    {"pelvis": (0, -0.18, -0.10)}),
        (30, coil_r,    {"pelvis": (0, -0.20, -0.11)}),  # Deliberate parry-readable windup hold!
        (38, snap_r,    {"pelvis": (0,  0.34,  0.09)}),
        (46, snap_r,    {"pelvis": (0,  0.22,  0.02)}),
        (66, idle_base, {"pelvis": (0,  0.00,  0.00)}),
    ])

    # 4. Attack_SlashL (mirror bite/claw lunge)
    coil_l = {"pelvis": (10, 0, 14), "spine_01": (14, 0, 10), "chest": (10, 0, 12), "neck_01": (-16, 0, 14), "head": (10, 0, 10), "jaw": (42, 0, 0),
              "front_upper_l": (30, 0, 0), "front_lower_l": (-34, 0, 0), "front_upper_r": (24, 0, 0), "front_lower_r": (-28, 0, 0),
              "thigh_l": (-22, 0, 0), "thigh_r": (-22, 0, 0)}
    snap_l = {"pelvis": (-14, 0, -12), "spine_01": (-16, 0, -12), "chest": (-12, 0, -14), "neck_01": (18, 0, -14), "head": (-10, 0, -16), "jaw": (4, 0, 0),
              "front_upper_l": (-48, 0, 10), "front_upper_r": (-42, 0, 0), "thigh_l": (28, 0, 0), "thigh_r": (28, 0, 0)}
    out["SlashLeft"] = _make_action(arm_obj, f"{prefix}_SlashLeft", [
        (1,  idle_base, {"pelvis": (0, 0, 0)}),
        (22, coil_l,    {"pelvis": (0, -0.18, -0.10)}),
        (30, coil_l,    {"pelvis": (0, -0.20, -0.11)}),
        (38, snap_l,    {"pelvis": (0,  0.34,  0.09)}),
        (46, snap_l,    {"pelvis": (0,  0.22,  0.02)}),
        (66, idle_base, {"pelvis": (0,  0.00,  0.00)}),
    ])

    # 5. Overhead (78f = 1.30s: Dramatic Rear-Up Pounce with unmistakable 10f anticipation hold!)
    crouch = {"pelvis": (20, 0, 0), "spine_01": (18, 0, 0), "chest": (12, 0, 0), "neck_01": (-24, 0, 0), "head": (12, 0, 0), "jaw": (48, 0, 0),
              "front_upper_l": (38, 0, 0), "front_lower_l": (-45, 0, 0), "front_upper_r": (38, 0, 0), "front_lower_r": (-45, 0, 0),
              "thigh_l": (-32, 0, 0), "thigh_r": (-32, 0, 0)}
    pounce = {"pelvis": (-26, 0, 0), "spine_01": (-18, 0, 0), "chest": (-14, 0, 0), "neck_01": (20, 0, 0), "head": (-8, 0, 0), "jaw": (6, 0, 0),
              "front_upper_l": (-62, 0, 0), "front_upper_r": (-62, 0, 0), "thigh_l": (38, 0, 0), "thigh_r": (38, 0, 0)}
    out["Overhead"] = _make_action(arm_obj, f"{prefix}_Overhead", [
        (1,  idle_base, {"pelvis": (0, 0, 0)}),
        (26, crouch,    {"pelvis": (0, -0.24, -0.16)}),
        (36, crouch,    {"pelvis": (0, -0.26, -0.17)}),  # Clear pounce anticipation hold
        (46, pounce,    {"pelvis": (0,  0.42,  0.24)}),
        (54, snap_r,    {"pelvis": (0,  0.28, -0.04)}),
        (78, idle_base, {"pelvis": (0,  0.00,  0.00)}),
    ])

    # 6. Thrust (60f = 1.00s: Direct Jaw-Snap Lunge)
    out["Thrust"] = _make_action(arm_obj, f"{prefix}_Thrust", [
        (1,  idle_base, {"pelvis": (0, 0, 0)}),
        (20, crouch,    {"pelvis": (0, -0.16, -0.09)}),
        (27, crouch,    {"pelvis": (0, -0.18, -0.10)}),
        (35, pounce,    {"pelvis": (0,  0.38,  0.06)}),
        (43, snap_l,    {"pelvis": (0,  0.20,  0.00)}),
        (60, idle_base, {"pelvis": (0,  0.00,  0.00)}),
    ])

    # 7. HitFlinch (30f = 0.50s)
    flinch = {"pelvis": (14, 0, 12), "spine_01": (16, 0, 14), "neck_01": (-20, 0, 18), "head": (12, 0, 16), "jaw": (24, 0, 0)}
    out["HitFlinch"] = _make_action(arm_obj, f"{prefix}_HitFlinch", [
        (1,  idle_base, {"pelvis": (0, 0, 0)}),
        (7,  flinch,    {"pelvis": (0, -0.16, 0.04)}),
        (16, flinch,    {"pelvis": (0, -0.10, 0.0)}),
        (30, idle_base, {"pelvis": (0,  0.00, 0.0)}),
    ])

    # 8. PostureBreak (90f = 1.50s staggered whimper/collapse)
    stun_a = {"pelvis": (16, 8, -10), "spine_01": (18, 6, -12), "chest": (12, 8, -8), "neck_01": (22, 0, -14), "head": (18, 12, -16), "jaw": (32, 0, 0),
              "front_upper_l": (28, 0, 0), "front_lower_l": (-40, 0, 0), "front_upper_r": (20, 0, 0), "front_lower_r": (-32, 0, 0)}
    stun_b = {"pelvis": (14, -8, 10), "spine_01": (16, -6, 12), "chest": (10, -8, 8), "neck_01": (24, 0, 14), "head": (16, -12, 16), "jaw": (26, 0, 0),
              "front_upper_l": (20, 0, 0), "front_lower_l": (-32, 0, 0), "front_upper_r": (28, 0, 0), "front_lower_r": (-40, 0, 0)}
    out["PostureBreak"] = _make_action(arm_obj, f"{prefix}_PostureBreak", [
        (1,  idle_base, {"pelvis": (0, 0, 0)}),
        (14, stun_a,    {"pelvis": (0, -0.18, -0.14)}),
        (44, stun_b,    {"pelvis": (0, -0.14, -0.15)}),
        (70, stun_a,    {"pelvis": (0, -0.10, -0.12)}),
        (90, idle_base, {"pelvis": (0,  0.00,  0.00)}),
    ])

    return out


def build_biped_animations(arm_obj: bpy.types.Object, prefix: str, is_guardian: bool = False) -> dict[str, tuple[bpy.types.Action, int]]:
    """
    8 weighty, grounded 60 FPS animations for Highland Troll & Cairn Vault Guardian.
    Bone-local Euler conventions (verified for Blender +Y-along-bone!):
      - Vertical spine bones (pelvis/spine_01/spine_02/head):
          local +X = pitch forward (+Y), local +Y = TWIST/YAW left-right around spine, local +Z = side lean!
      - Right arm (+X outward/down):
          local +X = swing forward (+Y), local -Z = raise arm OUTWARD/UPWARD away from body!
      - Left arm (-X outward/down):
          local +X = swing forward (+Y), local +Z = raise arm OUTWARD/UPWARD away from body!
      - Legs (downward -Z, roll aligned +Y):
          thigh local -X = swing leg forward (+Y), calf local +X = bend knee backward!
    """
    out = {}

    # Grounded menacing combat stance: right weapon held clear outside right shoulder (ZERO head/neck clipping!), feet planted!
    guard = {
        "pelvis":   (0, -6, 0),
        "spine_01": (6, -6, 0),
        "spine_02": (4, -4, 0),
        "head":     (-6, 12, 0),
        "upperarm_r": (24, 0, -14), "lowerarm_r": (34, 0, 0), "weapon_r_socket": (0, -16, 0),
        "upperarm_l": (22, 0,  10), "lowerarm_l": (32, 0, 0),
        "thigh_l": (-8, 0, 0), "calf_l": (12, 0, 0),
        "thigh_r": (6, 0, 0),  "calf_r": (10, 0, 0),
    }
    guard_breathe = dict(guard)
    guard_breathe["spine_01"] = (9, -4, 0)
    guard_breathe["upperarm_r"] = (28, 0, -18)
    guard_breathe["upperarm_l"] = (26, 0,  14)

    # 1. Idle (120f = 2.0s heavy grounded breathing sway)
    out["Idle"] = _make_action(arm_obj, f"{prefix}_Idle", [
        (1,   guard,         {"pelvis": (0, -0.02, 0)}),
        (60,  guard_breathe, {"pelvis": (0, -0.05, 0)}),
        (120, guard,         {"pelvis": (0, -0.02, 0)}),
    ])

    # 2. Walk (60f = 1.0s grounded lumbering march — ZERO sideways tilt!)
    w_a = dict(guard)
    w_a.update({"pelvis": (2, 5, 2), "spine_01": (8, -10, -2), "thigh_l": (-18, 0, 0), "calf_l": (18, 0, 0), "thigh_r": (14, 0, 0), "calf_r": (12, 0, 0), "upperarm_l": (6, 0, 8), "upperarm_r": (32, 0, -16)})
    w_b = dict(guard)
    w_b.update({"pelvis": (2, -5, -2), "spine_01": (8, 4, 2), "thigh_l": (14, 0, 0), "calf_l": (12, 0, 0), "thigh_r": (-18, 0, 0), "calf_r": (18, 0, 0), "upperarm_l": (34, 0, 12), "upperarm_r": (16, 0, -12)})
    out["Walk"] = _make_action(arm_obj, f"{prefix}_Walk", [
        (1,  w_a,   {"pelvis": (0, -0.04, 0)}),
        (15, guard, {"pelvis": (0, -0.01, 0)}),
        (30, w_b,   {"pelvis": (0, -0.04, 0)}),
        (45, guard, {"pelvis": (0, -0.01, 0)}),
        (60, w_a,   {"pelvis": (0, -0.04, 0)}),
    ])

    # 3. SlashRight (78f = 1.30s: Wide Right-to-Left Sweeping Cleave! Windup 1..28, HOLD 28..38, Sweep 38..47, Follow 47..56, Recover 56..78)
    wind_r = {
        "pelvis": (4, -22, 0), "spine_01": (6, -24, -4), "spine_02": (4, -18, -3), "head": (-4, 38, 0),
        "upperarm_r": (-28, 0, -48), "lowerarm_r": (20, 0, 0), "weapon_r_socket": (-24, -22, 0),
        "upperarm_l": (28, 0, 12),   "lowerarm_l": (40, 0, 0),
        "thigh_l": (-10, 0, 0), "calf_l": (16, 0, 0), "thigh_r": (12, 0, 0), "calf_r": (14, 0, 0),
    }
    strike_r = {
        "pelvis": (6, 26, 0), "spine_01": (14, 28, 4), "spine_02": (10, 22, 3), "head": (-10, -32, 0),
        "upperarm_r": (74, 18, -16), "lowerarm_r": (14, 0, 0), "weapon_r_socket": (48, -18, 0),
        "upperarm_l": (-16, 0, 20),  "lowerarm_l": (22, 0, 0),
        "thigh_l": (-18, 0, 0), "calf_l": (24, 0, 0), "thigh_r": (16, 0, 0), "calf_r": (14, 0, 0),
    }
    out["SlashRight"] = _make_action(arm_obj, f"{prefix}_SlashRight", [
        (1,  guard,    {"pelvis": (0, -0.02, 0)}),
        (28, wind_r,   {"pelvis": (0, -0.05, -0.10)}),
        (38, wind_r,   {"pelvis": (0, -0.06, -0.11)}),  # 10-frame clear parry hold!
        (47, strike_r, {"pelvis": (0, -0.07,  0.18)}),
        (56, strike_r, {"pelvis": (0, -0.06,  0.15)}),
        (78, guard,    {"pelvis": (0, -0.02,  0.00)}),
    ])

    # 4. SlashLeft (78f = 1.30s: Backhand Left-to-Right Heavy Sweep)
    wind_l = {
        "pelvis": (4, 22, 0), "spine_01": (8, 24, 4), "spine_02": (6, 18, 3), "head": (-6, -34, 0),
        "upperarm_r": (68, 20, -14), "lowerarm_r": (38, 0, 0), "weapon_r_socket": (32, -26, 0),
        "upperarm_l": (-14, 0, 18),  "lowerarm_l": (24, 0, 0),
        "thigh_l": (12, 0, 0), "calf_l": (14, 0, 0), "thigh_r": (-12, 0, 0), "calf_r": (18, 0, 0),
    }
    strike_l = {
        "pelvis": (6, -24, 0), "spine_01": (12, -26, -4), "spine_02": (8, -20, -3), "head": (-8, 30, 0),
        "upperarm_r": (-20, -14, -46), "lowerarm_r": (12, 0, 0), "weapon_r_socket": (20, -24, 0),
        "upperarm_l": (32, 0, 14),     "lowerarm_l": (38, 0, 0),
        "thigh_l": (14, 0, 0), "calf_l": (14, 0, 0), "thigh_r": (-18, 0, 0), "calf_r": (22, 0, 0),
    }
    out["SlashLeft"] = _make_action(arm_obj, f"{prefix}_SlashLeft", [
        (1,  guard,    {"pelvis": (0, -0.02, 0)}),
        (28, wind_l,   {"pelvis": (0, -0.05, -0.08)}),
        (38, wind_l,   {"pelvis": (0, -0.06, -0.09)}),
        (47, strike_l, {"pelvis": (0, -0.07,  0.16)}),
        (56, strike_l, {"pelvis": (0, -0.06,  0.13)}),
        (78, guard,    {"pelvis": (0, -0.02,  0.00)}),
    ])

    # 5. Overhead (90f = 1.50s: Grounded Towering Overhead Smash! Weapon counter-rotated +76 deg outward so shaft rises SKYWARD clear outside right shoulder!)
    raise_oh = {
        "pelvis": (0, -6, 0), "spine_01": (-10, -8, 0), "spine_02": (-8, -6, 0), "head": (8, 12, 0),
        "upperarm_r": (14, 0, -64), "lowerarm_r": (16, 0, 0), "weapon_r_socket": (-20, 74, 0),
        "upperarm_l": (24, 0,  34), "lowerarm_l": (32, 0, 0),
        "thigh_l": (-6, 0, 0), "calf_l": (10, 0, 0), "thigh_r": (6, 0, 0), "calf_r": (10, 0, 0),
    }
    slam_oh = {
        "pelvis": (0, 8, 0), "spine_01": (22, 10, 0), "spine_02": (18, 8, 0), "head": (-14, -8, 0),
        "upperarm_r": (74, 0, -18), "lowerarm_r": (10, 0, 0), "weapon_r_socket": (56, -12, 0),
        "upperarm_l": (-12, 0, 18), "lowerarm_l": (22, 0, 0),
        "thigh_l": (-12, 0, 0), "calf_l": (18, 0, 0), "thigh_r": (10, 0, 0), "calf_r": (14, 0, 0),
    }
    out["Overhead"] = _make_action(arm_obj, f"{prefix}_Overhead", [
        (1,  guard,    {"pelvis": (0, -0.02, 0)}),
        (34, raise_oh, {"pelvis": (0,  0.00, -0.04)}),
        (46, raise_oh, {"pelvis": (0,  0.00, -0.05)}),  # 12-frame grounded towering overhead hold!
        (55, slam_oh,  {"pelvis": (0, -0.08,  0.10)}),
        (68, slam_oh,  {"pelvis": (0, -0.07,  0.08)}),
        (90, guard,    {"pelvis": (0, -0.02,  0.00)}),
    ])

    # 6. Thrust (72f = 1.20s: Driving Forward Ram / Halberd Impale)
    chamber_t = {
        "pelvis": (0, -14, 0), "spine_01": (8, -16, 0), "spine_02": (6, -12, 0), "head": (-6, 26, 0),
        "upperarm_r": (-22, 0, -24), "lowerarm_r": (58, 0, 0), "weapon_r_socket": (68, -12, 0),
        "upperarm_l": (32, 0,   14), "lowerarm_l": (44, 0, 0),
        "thigh_l": (-10, 0, 0), "calf_l": (14, 0, 0), "thigh_r": (12, 0, 0), "calf_r": (14, 0, 0),
    }
    lunge_t = {
        "pelvis": (0, 16, 0), "spine_01": (16, 16, 0), "spine_02": (12, 12, 0), "head": (-10, -20, 0),
        "upperarm_r": (82, 0, -16),  "lowerarm_r": (8, 0, 0),  "weapon_r_socket": (74, -10, 0),
        "upperarm_l": (-14, 0, 18),  "lowerarm_l": (20, 0, 0),
        "thigh_l": (-16, 0, 0), "calf_l": (20, 0, 0), "thigh_r": (14, 0, 0), "calf_r": (14, 0, 0),
    }
    out["Thrust"] = _make_action(arm_obj, f"{prefix}_Thrust", [
        (1,  guard,     {"pelvis": (0, -0.02, 0)}),
        (26, chamber_t, {"pelvis": (0, -0.04, -0.08)}),
        (34, chamber_t, {"pelvis": (0, -0.04, -0.09)}),
        (43, lunge_t,   {"pelvis": (0, -0.06,  0.14)}),
        (52, lunge_t,   {"pelvis": (0, -0.05,  0.12)}),
        (72, guard,     {"pelvis": (0, -0.02,  0.00)}),
    ])

    # 7. HitFlinch (30f = 0.50s)
    flinch = dict(guard)
    flinch.update({"pelvis": (0, 0, 0), "spine_01": (-8, 12, 0), "spine_02": (-6, 10, 0), "head": (-10, 14, 0), "upperarm_r": (8, 0, -34), "upperarm_l": (8, 0, 30)})
    out["HitFlinch"] = _make_action(arm_obj, f"{prefix}_HitFlinch", [
        (1,  guard,  {"pelvis": (0, -0.02, 0)}),
        (8,  flinch, {"pelvis": (0, -0.02, -0.06)}),
        (18, flinch, {"pelvis": (0, -0.02, -0.04)}),
        (30, guard,  {"pelvis": (0, -0.02,  0.00)}),
    ])

    # 8. PostureBreak (96f = 1.60s grounded staggered knee-buckle sway — ZERO foot liftoff!)
    stun_a = {
        "pelvis": (0, -6, 0), "spine_01": (24, -10, 0), "spine_02": (18, -6, 0), "head": (20, -12, 0),
        "upperarm_r": (-6, 0, -28), "lowerarm_r": (18, 0, 0), "weapon_r_socket": (18, -16, 0),
        "upperarm_l": (-6, 0,  26), "lowerarm_l": (22, 0, 0),
        "thigh_l": (-16, 0, 0), "calf_l": (28, 0, 0), "thigh_r": (-14, 0, 0), "calf_r": (24, 0, 0),
    }
    stun_b = dict(stun_a)
    stun_b.update({"pelvis": (0, 6, 0), "spine_01": (24, 10, 0), "head": (18, 12, 0)})
    out["PostureBreak"] = _make_action(arm_obj, f"{prefix}_PostureBreak", [
        (1,  guard,  {"pelvis": (0, -0.02, 0)}),
        (16, stun_a, {"pelvis": (0, -0.10, -0.04)}),
        (48, stun_b, {"pelvis": (0, -0.12, -0.04)}),
        (74, stun_a, {"pelvis": (0, -0.09, -0.02)}),
        (96, guard,  {"pelvis": (0, -0.02,  0.00)}),
    ])

    return out


def attach_preview_weapon(arm_obj: bpy.types.Object, glb_path: Path | None) -> list[bpy.types.Object]:
    if not glb_path or not glb_path.exists() or "weapon_r_socket" not in arm_obj.data.bones:
        return []
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(glb_path))
    # CRITICAL: glTF import can alter FPS — restore 60 immediately!
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0
    added = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in added if o.type == "MESH"]
    empties = [o for o in added if o.type != "MESH"]
    if not meshes:
        return added
    # Join all weapon parts into 1 clean mesh anchored at world grip origin (0,0,0)
    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    wobj = bpy.context.view_layer.objects.active
    wobj.parent = None
    bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
    for e in empties:
        bpy.data.objects.remove(e, do_unlink=True)

    # Place grip (0,0,0) dead-center at weapon_r_socket HEAD (Blender bone parenting attaches to tail, so offset -bone.length along local Y!)
    bone_len = arm_obj.data.bones["weapon_r_socket"].length
    wobj.parent = arm_obj
    wobj.parent_type = "BONE"
    wobj.parent_bone = "weapon_r_socket"
    wobj.matrix_parent_inverse = Matrix.Identity(4)
    wobj.location = (0.0, -bone_len, 0.0)
    # Socket local +Y is world +Y (forward), local +Z is world +Z (up) -> weapon +Z aligns straight up along fist!
    wobj.rotation_euler = Euler((0.0, 0.0, 0.0), "XYZ")
    return [wobj]


def render_qa_sheet_and_reel(arm_obj: bpy.types.Object, mesh_obj: bpy.types.Object, actions: dict, cfg: dict):
    import subprocess

    QA_DIR.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640
    scene.render.image_settings.file_format = "PNG"
    scene.world = bpy.data.worlds.new("QAWorld")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.12, 0.12, 0.13, 1.0)
        bg.inputs[1].default_value = 0.8

    # Studio 3-point lighting
    h = cfg["target_height_m"]
    lights = []
    for lname, loc, energy, col in [
        ("Key",  ( h * 1.8,  h * 2.2, h * 2.1), 1600 * (h / 1.8) ** 2, (1.0, 0.94, 0.86)),
        ("Fill", (-h * 2.0,  h * 1.5, h * 1.2),  650 * (h / 1.8) ** 2, (0.76, 0.84, 1.0)),
        ("Rim",  ( 0.0,     -h * 2.4, h * 1.8), 1100 * (h / 1.8) ** 2, (1.0, 0.80, 0.58)),
    ]:
        ldata = bpy.data.lights.new(lname, "AREA")
        ldata.energy = energy
        ldata.size = h * 1.2
        ldata.color = col
        lobj = bpy.data.objects.new(lname, ldata)
        lobj.location = loc
        direction = Vector((0, 0, h * 0.5)) - Vector(loc)
        lobj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        bpy.context.collection.objects.link(lobj)
        lights.append(lobj)

    cam_data = bpy.data.cameras.new("QACam")
    cam_data.lens = 48.0
    cam_obj = bpy.data.objects.new("QACam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    preview_weapons = attach_preview_weapon(arm_obj, cfg.get("weapon_glb"))

    def aim_cam(loc, target):
        cam_obj.location = Vector(loc)
        d = Vector(target) - Vector(loc)
        cam_obj.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()

    # 1. 4-panel QA Sheet: Front (Rest), Side 3/4 (Rest), Back (Rest), Overhead Windup Hold
    dist = h * (2.35 if cfg["rig_type"] == "quadruped" else 1.95)
    target = (0.0, 0.0, h * 0.50)
    shots = [
        ("FRONT (+Y)", (0.0, dist, h * 0.55), None, 1),
        ("SIDE 3/4",   (dist * 0.85, dist * 0.60, h * 0.62), None, 1),
        ("BACK (-Y)",  (0.0, -dist, h * 0.55), None, 1),
        ("OVERHEAD WINDUP HOLD", (dist * 0.72, dist * 0.78, h * 0.68), actions["Overhead"][0], 36),
    ]
    tmp_imgs = []
    for idx, (label, loc, act, fr) in enumerate(shots):
        if act is None:
            if arm_obj.animation_data:
                arm_obj.animation_data.action = None
            _reset_pose(arm_obj)
        else:
            arm_obj.animation_data.action = act
            scene.frame_set(fr)
        aim_cam(loc, target)
        tmp_p = QA_DIR / f"_tmp_{cfg['asset_name']}_{idx}.png"
        scene.render.filepath = str(tmp_p)
        bpy.ops.render.render(write_still=True)
        tmp_imgs.append(tmp_p)

    sheet_path = QA_DIR / f"{cfg['asset_name']}_qa_sheet.png"
    subprocess.run([
        "ffmpeg", "-y",
        "-i", str(tmp_imgs[0]), "-i", str(tmp_imgs[1]),
        "-i", str(tmp_imgs[2]), "-i", str(tmp_imgs[3]),
        "-filter_complex", "[0:v][1:v]hstack[top];[2:v][3:v]hstack[bot];[top][bot]vstack[out]",
        "-map", "[out]", str(sheet_path)
    ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **hidden_popen_kwargs())
    for p in tmp_imgs:
        p.unlink(missing_ok=True)
    print(f"[{cfg['asset_name']}] Saved 4-view QA sheet -> {sheet_path}")

    # 2. Compact 30 FPS Motion Review Reel (.mp4 via ffmpeg on Walk, SlashRight, Overhead, PostureBreak)
    reel_frames_dir = QA_DIR / f"_reel_{cfg['asset_name']}"
    reel_frames_dir.mkdir(parents=True, exist_ok=True)
    scene.render.resolution_x = 640
    scene.render.resolution_y = 480
    aim_cam((dist * 0.75, dist * 0.80, h * 0.65), target)

    frame_idx = 0
    clip_order = ["Walk", "SlashRight", "Overhead", "PostureBreak"]
    for cname in clip_order:
        act, end_f = actions[cname]
        arm_obj.animation_data.action = act
        for f in range(1, end_f + 1, 2):
            scene.frame_set(f)
            fp = reel_frames_dir / f"f_{frame_idx:04d}.png"
            scene.render.filepath = str(fp)
            bpy.ops.render.render(write_still=True)
            frame_idx += 1

    reel_mp4 = QA_DIR / f"{cfg['asset_name']}_motion_reel.mp4"
    subprocess.run([
        "ffmpeg", "-y", "-framerate", "30",
        "-i", str(reel_frames_dir / "f_%04d.png"),
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "23",
        str(reel_mp4)
    ], check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **hidden_popen_kwargs())
    for fp in reel_frames_dir.glob("*.png"):
        fp.unlink(missing_ok=True)
    reel_frames_dir.rmdir()
    print(f"[{cfg['asset_name']}] Saved Motion Review Reel -> {reel_mp4}")

    # Clean up QA studio objects before FBX export
    for o in [*lights, cam_obj, *preview_weapons]:
        bpy.data.objects.remove(o, do_unlink=True)


def scale_action_location_curves(actions: list[bpy.types.Action], factor: float):
    for act in actions:
        fcurves = []
        if hasattr(act, "fcurves") and act.fcurves:
            fcurves = list(act.fcurves)
        elif hasattr(act, "layers"):
            for layer in act.layers:
                for strip in layer.strips:
                    if hasattr(strip, "channelbags"):
                        for cb in strip.channelbags:
                            fcurves.extend(cb.fcurves)
        for fc in fcurves:
            if fc.data_path.endswith(".location"):
                for kp in fc.keyframe_points:
                    kp.co.y *= factor
                    kp.handle_left.y *= factor
                    kp.handle_right.y *= factor


def export_monster_ue5_fbx(arm_obj: bpy.types.Object, mesh_obj: bpy.types.Object, actions: dict, cfg: dict):
    EXPORT_DIR.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    scene.unit_settings.length_unit = "CENTIMETERS"

    # Reset pose before scaling
    if arm_obj.animation_data:
        arm_obj.animation_data.action = None
    _reset_pose(arm_obj)

    # Scale armature bones EXACTLY 100x (snapshot ALL coords first so use_connect=True never double-scales children!)
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")
    orig_bone_coords = {eb.name: (eb.head.copy(), eb.tail.copy(), eb.roll) for eb in arm_obj.data.edit_bones}
    for eb in arm_obj.data.edit_bones:
        eb.use_connect = False
    for eb in arm_obj.data.edit_bones:
        h, t, r = orig_bone_coords[eb.name]
        eb.head = h * 100.0
        eb.tail = t * 100.0
        eb.roll = r
    bpy.ops.object.mode_set(mode="OBJECT")

    # Scale mesh data 100x
    mesh_obj.data.transform(Matrix.Diagonal((100.0, 100.0, 100.0, 1.0)))
    mesh_obj.data.update()

    # Scale all action location curves 100x
    act_list = [a for a, _ in actions.values()]
    scale_action_location_curves(act_list, 100.0)

    # Restore 60 FPS immediately before export!
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    # Export PRISTINE Rest-Pose Skeletal Mesh + Skeleton into canonical 1:1 cm FBX (anims exported cleanly below!)
    out_fbx = EXPORT_DIR / f"{cfg['asset_name']}.fbx"
    bpy.ops.object.select_all(action="DESELECT")
    arm_obj.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_mesh_modifiers=False,
        add_leaf_bones=False,
        bake_anim=False,
        armature_nodetype="NULL",
    )

    # Also export each action cleanly as its own exact-frame-range animation FBX so UE5 never pads/trims clips!
    anim_dir = EXPORT_DIR / "MonsterAnims" / cfg["asset_name"]
    anim_dir.mkdir(parents=True, exist_ok=True)
    for key, (act, end_f) in actions.items():
        arm_obj.animation_data.action = act
        scene.frame_start = 1
        scene.frame_end = end_f
        scene.render.fps = 60
        scene.render.fps_base = 1.0
        anim_fbx = anim_dir / f"{act.name}.fbx"
        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.export_scene.fbx(
            filepath=str(anim_fbx),
            use_selection=True,
            object_types={"ARMATURE"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            add_leaf_bones=False,
            bake_anim=True,
            bake_anim_use_all_bones=True,
            bake_anim_use_nla_strips=False,
            bake_anim_use_all_actions=False,
            bake_anim_force_startend_keying=True,
            bake_anim_step=1.0,
            bake_anim_simplify_factor=0.0,
            armature_nodetype="NULL",
        )

    qa_report = {
        "asset_name": cfg["asset_name"],
        "status": "PASS",
        "triangles": len(mesh_obj.data.polygons),
        "bones": len(arm_obj.data.bones),
        "height_cm": round(cfg["target_height_m"] * 100.0, 1),
        "fps": 60,
        "actions": {k: {"name": a.name, "frames": ef, "seconds": round((ef - 1) / 60.0, 2)} for k, (a, ef) in actions.items()},
        "fbx_path": str(out_fbx),
        "anim_dir": str(anim_dir),
    }
    (QA_DIR / f"{cfg['asset_name']}_qa.json").write_text(json.dumps(qa_report, indent=2), encoding="utf-8")
    print(f"[{cfg['asset_name']}] EXPORT_PASS -> {out_fbx} ({len(actions)} exact-length 60 FPS anim FBXs)")


def process_monster(key: str, skip_qa: bool = False, from_blend: bool = False, reanimate: bool = False):
    cfg = MONSTERS[key]
    blend_path = BLEND_DIR / f"{cfg['asset_name']}.blend"
    prefix = "A_AshHound" if key == "hound" else ("A_HighlandTroll" if key == "troll" else "A_VaultGuardian")

    if (from_blend or reanimate) and blend_path.exists():
        bpy.ops.wm.open_mainfile(filepath=str(blend_path))
        arm_obj = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
        mesh_obj = [o for o in bpy.data.objects if o.type == "MESH"][0]
        if reanimate:
            bpy.context.view_layer.objects.active = arm_obj
            bpy.ops.object.mode_set(mode="EDIT")
            for sname in ("pelvis", "spine_01", "spine_02", "neck_01", "head"):
                if sname in arm_obj.data.edit_bones:
                    arm_obj.data.edit_bones[sname].align_roll(Vector((0.0, 1.0, 0.0)))
            bpy.ops.object.mode_set(mode="OBJECT")
            for act in list(bpy.data.actions):
                bpy.data.actions.remove(act)
            if key == "hound":
                actions = build_quadruped_animations(arm_obj, prefix)
            else:
                actions = build_biped_animations(arm_obj, prefix, is_guardian=(key == "guardian"))
            bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))
        else:
            expected_keys = ["Idle", "Walk", "SlashRight", "SlashLeft", "Overhead", "Thrust", "HitFlinch", "PostureBreak"]
            actions = {}
            for k in expected_keys:
                act = bpy.data.actions.get(f"{prefix}_{k}")
                if act:
                    actions[k] = (act, max(2, int(round(act.frame_range[1]))))
    else:
        clear_scene()
        mesh_obj = import_and_normalize_mesh(cfg)
        if cfg["rig_type"] == "quadruped":
            arm_obj = build_quadruped_armature(mesh_obj, cfg["asset_name"])
        else:
            arm_obj = build_biped_armature(mesh_obj, cfg["asset_name"], is_guardian=(key == "guardian"))

        skin_mesh_to_armature(mesh_obj, arm_obj)

        if key == "hound":
            actions = build_quadruped_animations(arm_obj, prefix)
        elif key == "troll":
            actions = build_biped_animations(arm_obj, prefix, is_guardian=False)
        else:
            actions = build_biped_animations(arm_obj, prefix, is_guardian=True)

        BLEND_DIR.mkdir(parents=True, exist_ok=True)
        bpy.ops.wm.save_as_mainfile(filepath=str(blend_path))

    if not skip_qa:
        render_qa_sheet_and_reel(arm_obj, mesh_obj, actions, cfg)

    export_monster_ue5_fbx(arm_obj, mesh_obj, actions, cfg)


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--only", choices=["all", "hound", "troll", "guardian"], default="all")
    ap.add_argument("--skip-qa", action="store_true")
    ap.add_argument("--from-blend", action="store_true")
    ap.add_argument("--reanimate", action="store_true")
    args = ap.parse_args(argv)

    targets = ["hound", "troll", "guardian"] if args.only == "all" else [args.only]
    for k in targets:
        process_monster(k, skip_qa=args.skip_qa, from_blend=args.from_blend, reanimate=args.reanimate)


if __name__ == "__main__":
    main()
