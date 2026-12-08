#!/usr/bin/env python3
"""Ashen Spire — SOMA (77-joint) -> John MetaHuman Retargeter & Fast 1P/3P Preview Renderer.

Retargets any NVIDIA GEM-X `*_soma.npz` clip onto `John_Body_root` (`SK_Ashen_MetaHuman`) in
`John_Preview.blend`, preserving Hayden's approved arming-sword finger grip + forearm twist,
exporting a UE 5.9 slot-safe FBX, and optionally rendering fast 30 fps 1P (torso-clipped like
UE Split-Rig `Arms1P`) + 3/4 external preview MP4s in the same Blender session.

Usage:
  blender --background --python-exit-code 1 --python tools/blender/retarget_soma_to_john.py -- \
    --npz ArtSource/Motion/hayden_gemx/take_01_soma.npz \
    --out-dir ArtSource/Motion/hayden_gemx/takes/take_01 \
    --name Take_01 --render-preview
"""
from __future__ import annotations

import argparse
import json
import math
import shutil
import subprocess
import sys
import time
from pathlib import Path

import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

_TOOLS_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(_TOOLS_DIR))
sys.path.insert(0, str(_TOOLS_DIR / "blender"))

from ashen_paths import REPO_ROOT  # noqa: E402
import author_1p_avenue_a as A  # noqa: E402

ARMING_SWORD_GLB = REPO_ROOT / "ArtSource" / "Forma" / "SM_Weapon_ArmingSword_01.glb"
GEAR_FBXS = [
    REPO_ROOT / "ArtSource" / "Meshy" / "starter_gambeson_v1" / "SKM_Gear_Meshy_Gambeson_John.fbx",
    REPO_ROOT / "ArtSource" / "Gear" / "Starter" / "SKM_Gear_Starter_Gloves_John.fbx",
    REPO_ROOT / "ArtSource" / "Gear" / "Starter" / "SKM_Gear_Starter_Trousers_John.fbx",
    REPO_ROOT / "ArtSource" / "Gear" / "Starter" / "SKM_Gear_Starter_Boots_John.fbx",
]

# UE 5.9 1P camera in Blender world meters (John faces -Y, +Z up, -X right)
UE_1P_CAM_POS_M = Vector((0.0, -0.17, 1.78))
UE_1P_HFOV_DEG = 88.0

# MetaHuman bone -> (soma_joint, soma_child_primary, target_child_primary, optional_secondary_pair)
BONE_SPECS = [
    ("pelvis",     "Hips",          "Spine1",          "spine_01",    None),
    ("spine_01",   "Spine1",        "Spine2",          "spine_02",    None),
    ("spine_02",   "Spine1_2",      "Spine2",          "spine_03",    None),
    ("spine_03",   "Spine2",        "Chest",           "spine_04",    None),
    ("spine_04",   "Spine2_C",      "Chest",           "spine_05",    None),
    ("spine_05",   "Chest",         "Neck1",           "neck_01",     None),
    ("neck_01",    "Neck1",         "Neck2",           "neck_02",     None),
    ("neck_02",    "Neck2",         "Head",            "head",        None),
    ("head",       "Head",          "HeadEnd",         None,          None),
    ("clavicle_l", "LeftShoulder",  "LeftArm",         "upperarm_l",  None),
    ("upperarm_l", "LeftArm",       "LeftForeArm",     "lowerarm_l",  None),
    ("lowerarm_l", "LeftForeArm",   "LeftHand",        "hand_l",      None),
    ("hand_l",     "LeftHand",      "LeftHandMiddle1", "middle_01_l", ("LeftHandIndex1", "LeftHandPinky1", "index_01_l", "pinky_01_l")),
    ("clavicle_r", "RightShoulder", "RightArm",        "upperarm_r",  None),
    ("upperarm_r", "RightArm",      "RightForeArm",    "lowerarm_r",  None),
    ("lowerarm_r", "RightForeArm",  "RightHand",       "hand_r",      None),
    ("hand_r",     "RightHand",     "RightHandMiddle1","middle_01_r", ("RightHandIndex1", "RightHandPinky1", "index_01_r", "pinky_01_r")),
    ("thigh_l",    "LeftLeg",       "LeftShin",        "calf_l",      None),
    ("calf_l",     "LeftShin",      "LeftFoot",        "foot_l",      None),
    ("foot_l",     "LeftFoot",      "LeftToeBase",     "ball_l",      None),
    ("ball_l",     "LeftToeBase",   None,              None,          None),
    ("thigh_r",    "RightLeg",      "RightShin",       "calf_r",      None),
    ("calf_r",     "RightShin",     "RightFoot",       "foot_r",      None),
    ("foot_r",     "RightFoot",     "RightToeBase",    "ball_r",      None),
    ("ball_r",     "RightToeBase",  None,              None,          None),
]

SMOOTH_SIGMAS = {
    "pelvis": 1.0,
    "spine_01": 1.2,
    "spine_02": 1.2,
    "spine_03": 1.2,
    "spine_04": 1.2,
    "spine_05": 1.2,
    "neck_01": 1.5,
    "neck_02": 1.5,
    "head": 1.8,
    "clavicle_l": 1.0,
    "clavicle_r": 0.8,
}


def mat3_to_quat(R: np.ndarray) -> Quaternion:
    return Matrix((
        (float(R[0, 0]), float(R[0, 1]), float(R[0, 2])),
        (float(R[1, 0]), float(R[1, 1]), float(R[1, 2])),
        (float(R[2, 0]), float(R[2, 1]), float(R[2, 2])),
    )).to_quaternion().normalized()


def basis_from_two_vecs(primary: Vector, secondary: Vector) -> Matrix:
    x = primary.normalized()
    y = secondary - x * secondary.dot(x)
    if y.length < 1e-5:
        y = Vector((0.0, 0.0, 1.0)) - x * x.z
    y.normalize()
    z = x.cross(y).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def gaussian_smooth_quats(quats: list[Quaternion], sigma: float) -> list[Quaternion]:
    if sigma <= 0.1 or len(quats) < 3:
        return quats
    arr = np.array([[q.w, q.x, q.y, q.z] for q in quats], dtype=np.float64)
    for t in range(1, len(arr)):
        if np.dot(arr[t - 1], arr[t]) < 0.0:
            arr[t] = -arr[t]
    radius = max(1, int(math.ceil(3.0 * sigma)))
    x = np.arange(-radius, radius + 1, dtype=np.float64)
    k = np.exp(-0.5 * (x / sigma) ** 2)
    k /= k.sum()
    pad = np.pad(arr, [(radius, radius), (0, 0)], mode="edge")
    out = np.zeros_like(arr)
    for i, w in enumerate(k):
        out += w * pad[i:i + len(arr)]
    out /= np.maximum(np.linalg.norm(out, axis=-1, keepdims=True), 1e-12)
    return [Quaternion((float(r[0]), float(r[1]), float(r[2]), float(r[3]))).normalized() for r in out]


def make_z_rot4(rad: float) -> np.ndarray:
    c, s = math.cos(rad), math.sin(rad)
    return np.array([
        [c, -s, 0.0, 0.0],
        [s,  c, 0.0, 0.0],
        [0.0, 0.0, 1.0, 0.0],
        [0.0, 0.0, 0.0, 1.0],
    ], dtype=np.float64)


def get_soma_rot(W_frame: np.ndarray, names: list[str], s_name: str) -> Matrix:
    if s_name == "Spine1_2":
        q1 = mat3_to_quat(W_frame[names.index("Spine1"), :3, :3])
        q2 = mat3_to_quat(W_frame[names.index("Spine2"), :3, :3])
        return q1.slerp(q2, 0.5).to_matrix()
    if s_name == "Spine2_C":
        q1 = mat3_to_quat(W_frame[names.index("Spine2"), :3, :3])
        q2 = mat3_to_quat(W_frame[names.index("Chest"), :3, :3])
        return q1.slerp(q2, 0.5).to_matrix()
    R = W_frame[names.index(s_name), :3, :3]
    return Matrix((
        (float(R[0, 0]), float(R[0, 1]), float(R[0, 2])),
        (float(R[1, 0]), float(R[1, 1]), float(R[1, 2])),
        (float(R[2, 0]), float(R[2, 1]), float(R[2, 2])),
    ))


def compute_alignments(arm, soma_names: list[str], bind_180: np.ndarray):
    arm_rot = arm.matrix_world.to_3x3().normalized()
    rest_world_rot = {}
    q_align = {}
    soma_bind_inv = {}

    for t_name, s_name, s_child, t_child, sec_pair in BONE_SPECS:
        bone = arm.data.bones[t_name]
        rest_world_rot[t_name] = arm_rot @ bone.matrix_local.to_3x3()
        m_sb = get_soma_rot(bind_180, soma_names, s_name)
        soma_bind_inv[t_name] = m_sb.transposed()

        s_pos_name = "Spine1" if s_name == "Spine1_2" else ("Spine2" if s_name == "Spine2_C" else s_name)
        qa = Matrix.Identity(3)
        if s_child is not None and t_child is not None:
            v_soma = Vector(bind_180[soma_names.index(s_child), :3, 3] - bind_180[soma_names.index(s_pos_name), :3, 3])
            v_targ = (arm.matrix_world @ arm.data.bones[t_child].head_local) - (arm.matrix_world @ bone.head_local)
            if v_soma.length > 1e-4 and v_targ.length > 1e-4:
                if sec_pair is not None:
                    s_a, s_b, t_a, t_b = sec_pair
                    sec_s = Vector(bind_180[soma_names.index(s_a), :3, 3] - bind_180[soma_names.index(s_b), :3, 3])
                    sec_t = (arm.matrix_world @ arm.data.bones[t_a].head_local) - (arm.matrix_world @ arm.data.bones[t_b].head_local)
                    f_s = basis_from_two_vecs(v_soma, sec_s)
                    f_t = basis_from_two_vecs(v_targ, sec_t)
                    qa = f_s @ f_t.transposed()
                else:
                    dq = v_targ.normalized().rotation_difference(v_soma.normalized())
                    if math.degrees(dq.angle) < 60.0:
                        qa = dq.to_matrix()
        q_align[t_name] = qa
    return rest_world_rot, q_align, soma_bind_inv


def make_mat(name: str, rgba: tuple[float, float, float, float], rough: float = 0.65, metallic: float = 0.0):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = rgba
    mat.roughness = rough
    mat.metallic = metallic
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = rough
        bsdf.inputs["Metallic"].default_value = metallic
    return mat


def setup_preview_meshes(arm: bpy.types.Object) -> tuple[list[bpy.types.Object], list[bpy.types.Object]]:
    """Attach John's starter gear and arming sword to `arm`; returns (all_gear_meshes, torso_clip_targets)."""
    # Hide static detached head objects in John_Preview.blend
    for obj in list(bpy.data.objects):
        if "Head" in obj.name:
            obj.hide_render = True
            obj.hide_viewport = True

    body_meshes = [o for o in bpy.data.objects if o.type == "MESH" and "John_Body" in o.name]
    skin_mat = make_mat("JohnSkin", (0.58, 0.44, 0.36, 1.0), rough=0.65)
    for bm in body_meshes:
        bm.data.materials.clear()
        bm.data.materials.append(skin_mat)

    gear_colors = {
        "Gambeson": ((0.56, 0.43, 0.30, 1.0), 0.78, 0.0),
        "Gloves":   ((0.20, 0.14, 0.10, 1.0), 0.55, 0.05),
        "Trousers": ((0.22, 0.21, 0.20, 1.0), 0.80, 0.0),
        "Boots":    ((0.18, 0.12, 0.08, 1.0), 0.50, 0.05),
    }
    imported_gear = []
    for fbx_path in GEAR_FBXS:
        if not fbx_path.exists():
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(fbx_path))
        added = [o for o in bpy.data.objects if o not in before]
        for o in added:
            if o.type == "MESH":
                # Keep gear in world meter space (do not inherit John_Body_root's 0.01 scale)
                o.parent = None
                o.matrix_world = Matrix.Identity(4)
                mod = next((m for m in o.modifiers if m.type == "ARMATURE"), None)
                if mod is None:
                    mod = o.modifiers.new("Armature", "ARMATURE")
                mod.object = arm
                for key, (col, rough, met) in gear_colors.items():
                    if key.lower() in fbx_path.name.lower():
                        o.data.materials.clear()
                        o.data.materials.append(make_mat(f"Mat_{key}", col, rough, met))
                        break
                imported_gear.append(o)
        for o in added:
            if o.type != "MESH":
                bpy.data.objects.remove(o, do_unlink=True)

    # Attach real Arming Sword to hand_r via approved weapon_matrix_in_hand_space
    if ARMING_SWORD_GLB.exists():
        poses = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
        w_mat = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=str(ARMING_SWORD_GLB))
        sword_objs = [o for o in bpy.data.objects if o not in before]
        sword_root = bpy.data.objects.new("ArmingSwordRoot", None)
        bpy.context.scene.collection.objects.link(sword_root)
        for o in sword_objs:
            if o.parent is None:
                o.parent = sword_root
        sword_root.parent = arm
        sword_root.parent_type = "BONE"
        sword_root.parent_bone = "hand_r"
        # Convert hand_r bone-head-to-tail offset
        hb = arm.data.bones["hand_r"]
        tail_offset = Matrix.Translation(Vector((0.0, -(hb.tail_local - hb.head_local).length, 0.0)))
        sword_root.matrix_parent_inverse = tail_offset
        sword_root.matrix_basis = w_mat
        steel = make_mat("SwordSteel", (0.76, 0.78, 0.82, 1.0), rough=0.28, metallic=0.88)
        grip_m = make_mat("SwordGrip", (0.16, 0.11, 0.08, 1.0), rough=0.72, metallic=0.05)
        for o in sword_objs:
            if o.type == "MESH":
                o.data.materials.clear()
                o.data.materials.append(grip_m if "grip" in o.name.lower() else steel)

    # Build simple floor, backdrop, target pillar, and crisp 3-point studio lighting
    bpy.ops.mesh.primitive_plane_add(size=10.0, location=(0.0, -1.0, 0.0))
    floor = bpy.context.active_object
    floor.data.materials.append(make_mat("StudioFloor", (0.12, 0.13, 0.15, 1.0), rough=0.85))

    bpy.ops.mesh.primitive_cylinder_add(radius=0.14, depth=1.50, location=(0.0, -1.75, 0.75))
    pillar = bpy.context.active_object
    pillar.data.materials.append(make_mat("TargetDummy", (0.62, 0.50, 0.44, 1.0), rough=0.7))

    for lname, loc, rot, energy in (
        ("KeyLight",  (1.5, -2.5, 2.8), (math.radians(52), 0.0, math.radians(28)), 220.0),
        ("FillLight", (-2.0, -1.6, 2.1), (math.radians(60), 0.0, math.radians(-45)), 110.0),
        ("RimLight",  (0.0, 2.2, 2.5),  (math.radians(-50), 0.0, 0.0), 130.0),
    ):
        ld = bpy.data.lights.new(lname, type="AREA")
        ld.energy = energy
        ld.size = 1.6
        lo = bpy.data.objects.new(lname, ld)
        lo.location = loc
        lo.rotation_euler = rot
        bpy.context.scene.collection.objects.link(lo)

    scn = bpy.context.scene
    if scn.world is None:
        scn.world = bpy.data.worlds.new("StudioWorld")
    scn.world.use_nodes = True
    bg = scn.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.06, 0.07, 0.09, 1.0)
        bg.inputs[1].default_value = 0.75

    # Tag torso-clip targets (Body + Gambeson) with a clean Arms1P vertex mask (keeps arms |X|>0.27m and legs Z<0.85m!)
    clip_targets = list(body_meshes) + [g for g in imported_gear if "gambeson" in g.name.lower()]
    for obj in clip_targets:
        vg = obj.vertex_groups.new(name="Arms1P_Keep")
        keep_ids = []
        for v in obj.data.vertices:
            pw = obj.matrix_world @ v.co
            # Keep arms (|x| > 0.285m) and lower body/legs (z < 0.88m); clip torso/chest/neck/collar for 1P view!
            if abs(pw.x) > 0.285 or pw.z < 0.88:
                keep_ids.append(v.index)
        if keep_ids:
            vg.add(keep_ids, 1.0, "REPLACE")
        mask = obj.modifiers.new("Arms1P_ClipMask", "MASK")
        mask.vertex_group = "Arms1P_Keep"
        mask.show_viewport = False
        mask.show_render = False

    return imported_gear, clip_targets


def set_arms1p_clip(clip_targets: list[bpy.types.Object], enabled: bool):
    for obj in clip_targets:
        m = obj.modifiers.get("Arms1P_ClipMask")
        if m is not None:
            m.show_viewport = enabled
            m.show_render = enabled


def encode_mp4(frame_dir: Path, out_mp4: Path, fps: int):
    cmd = [
        "ffmpeg", "-y", "-framerate", str(fps),
        "-i", str(frame_dir / "frame_%04d.png"),
        "-c:v", "libx264", "-preset", "ultrafast", "-crf", "20",
        "-pix_fmt", "yuv420p", "-movflags", "+faststart",
        str(out_mp4),
    ]
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    if proc.returncode != 0:
        raise RuntimeError(f"ffmpeg failed encoding {out_mp4}: {proc.stderr.decode(errors='ignore')[-400:]}")


def render_previews(
    arm: bpy.types.Object,
    clip_targets: list[bpy.types.Object],
    out_dir: Path,
    n_frames: int,
    fps: int,
    res_x: int,
    res_y: int,
    cam1p_offset: tuple[float, float, float],
):
    scn = bpy.context.scene
    # Use Workbench or EEVEE fast settings (Workbench is blazing fast ~30ms/frame in headless!)
    scn.render.engine = "BLENDER_WORKBENCH"
    scn.display.shading.light = "STUDIO"
    scn.display.shading.studio_light = "studio.sl"
    scn.display.shading.color_type = "MATERIAL"
    scn.display.shading.show_shadows = True
    scn.render.resolution_x = res_x
    scn.render.resolution_y = res_y
    scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = "PNG"
    scn.render.image_settings.compression = 15

    # Camera 1P (with optional Split-Rig camera framing offset applied inversely to camera!)
    cam1_data = bpy.data.cameras.new("Cam1P")
    cam1_data.lens_unit = "FOV"
    cam1_data.angle = math.radians(UE_1P_HFOV_DEG)
    cam1_data.clip_start = 0.03
    cam1_obj = bpy.data.objects.new("Cam1P", cam1_data)
    ox, oy, oz = cam1p_offset
    # Shifting Arms1P by (ox, oy, oz) relative to camera == shifting camera by (-ox, -oy, -oz)
    cam1_obj.location = UE_1P_CAM_POS_M - Vector((ox, oy, oz))
    cam1_obj.rotation_euler = Euler((math.radians(88.0), 0.0, math.radians(180.0)), "XYZ")
    scn.collection.objects.link(cam1_obj)

    # Camera 3/4 external
    cam3_data = bpy.data.cameras.new("Cam3P")
    cam3_data.lens = 38.0
    cam3_obj = bpy.data.objects.new("Cam3P", cam3_data)
    cam3_obj.location = Vector((-1.75, -2.25, 1.50))
    direction = (Vector((0.0, -0.15, 1.05)) - cam3_obj.location).normalized()
    cam3_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scn.collection.objects.link(cam3_obj)

    f1_dir = out_dir / "_frames_1p"
    f3_dir = out_dir / "_frames_3p"
    for d in (f1_dir, f3_dir):
        if d.exists():
            shutil.rmtree(d)
        d.mkdir(parents=True, exist_ok=True)

    # Pass 1: 1P with Arms1P torso clip enabled (no collar in lens!)
    set_arms1p_clip(clip_targets, True)
    scn.camera = cam1_obj
    for f in range(n_frames):
        scn.frame_set(f)
        scn.render.filepath = str(f1_dir / f"frame_{f:04d}.png")
        bpy.ops.render.render(write_still=True)

    # Pass 2: 3/4 external with full body visible
    set_arms1p_clip(clip_targets, False)
    scn.camera = cam3_obj
    for f in range(n_frames):
        scn.frame_set(f)
        scn.render.filepath = str(f3_dir / f"frame_{f:04d}.png")
        bpy.ops.render.render(write_still=True)

    mp4_1p = out_dir / "preview_1p.mp4"
    mp4_3p = out_dir / "preview_3p.mp4"
    mp4_split = out_dir / "preview_1p_3p.mp4"
    encode_mp4(f1_dir, mp4_1p, fps)
    encode_mp4(f3_dir, mp4_3p, fps)

    # Combine side-by-side with crisp labels + 1P center reticle
    cx, cy = res_x // 2, res_y // 2
    filt = (
        f"[0:v]drawbox=x={cx-10}:y={cy-1}:w=20:h=2:color=lime@0.85:t=fill,"
        f"drawbox=x={cx-1}:y={cy-10}:w=2:h=20:color=lime@0.85:t=fill,"
        f"drawbox=x=8:y=8:w=155:h=28:color=black@0.65:t=fill,"
        f"drawtext=text='1P (Split-Rig)':x=16:y=14:fontsize=18:fontcolor=white[v0];"
        f"[1:v]drawbox=x=8:y=8:w=145:h=28:color=black@0.65:t=fill,"
        f"drawtext=text='3P (External)':x=16:y=14:fontsize=18:fontcolor=white[v1];"
        f"[v0][v1]hstack=inputs=2[out]"
    )
    proc = subprocess.run(
        [
            "ffmpeg", "-y", "-i", str(mp4_1p), "-i", str(mp4_3p),
            "-filter_complex", filt, "-map", "[out]",
            "-c:v", "libx264", "-preset", "ultrafast", "-crf", "20",
            "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(mp4_split),
        ],
        stdout=subprocess.PIPE, stderr=subprocess.PIPE,
    )
    if proc.returncode != 0:
        # Fallback without drawtext if fontconfig isn't configured
        proc2 = subprocess.run(
            [
                "ffmpeg", "-y", "-i", str(mp4_1p), "-i", str(mp4_3p),
                "-filter_complex",
                f"[0:v]drawbox=x={cx-10}:y={cy-1}:w=20:h=2:color=lime@0.85:t=fill,"
                f"drawbox=x={cx-1}:y={cy-10}:w=2:h=20:color=lime@0.85:t=fill[v0];[v0][1:v]hstack=inputs=2[out]",
                "-map", "[out]", "-c:v", "libx264", "-preset", "ultrafast", "-crf", "20",
                "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(mp4_split),
            ],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE,
        )
        if proc2.returncode != 0:
            raise RuntimeError(f"ffmpeg hstack failed: {proc2.stderr.decode(errors='ignore')[-400:]}")

    shutil.rmtree(f1_dir, ignore_errors=True)
    shutil.rmtree(f3_dir, ignore_errors=True)
    return mp4_1p, mp4_3p, mp4_split


def parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Retarget GEM-X SOMA .npz onto John MetaHuman + fast 1P/3P preview")
    ap.add_argument("--npz", required=True, type=Path)
    ap.add_argument("--out-dir", required=True, type=Path)
    ap.add_argument("--name", default="GemX_Take")
    ap.add_argument("--start-s", type=float, default=0.0)
    ap.add_argument("--end-s", type=float, default=None)
    ap.add_argument("--render-preview", action="store_true")
    ap.add_argument("--res-x", type=int, default=576)
    ap.add_argument("--res-y", type=int, default=384)
    ap.add_argument("--arms1p-offset", type=str, default="0.0,-0.16,0.12",
                    help="Camera-space Split-Rig offset X,Y,Z meters (Y negative = forward, Z positive = up)")
    ap.add_argument("--no-stick", action="store_true", help="Ignore stick_dir_ashen even if present in .npz")
    return ap.parse_args(argv)


def main() -> int:
    t0 = time.time()
    args = parse_args()
    if not args.npz.exists():
        raise FileNotFoundError(f"Missing SOMA npz: {args.npz}")

    d = np.load(str(args.npz), allow_pickle=True)
    soma_names = [str(x) for x in d["joint_names"].tolist()]
    src_fps = float(d["fps"])
    bind_raw = d["bind_world"].astype(np.float64)
    world_raw = d["world_mats"].astype(np.float64)

    f0 = max(0, int(round(args.start_s * src_fps)))
    f1 = world_raw.shape[0] - 1 if args.end_s is None else min(world_raw.shape[0] - 1, int(round(args.end_s * src_fps)))
    if f1 <= f0:
        raise RuntimeError(f"Empty slice [{f0}..{f1}] for {args.npz}")

    # Rotate SOMA bind 180 deg around Z so SOMA bind faces -Y (matching John_Body_root)
    Rz180 = make_z_rot4(math.pi)
    bind_180 = np.einsum("ab,jbc->jac", Rz180, bind_raw)

    # Estimate facing heading from initial ~0.5 s using 70% hips (RightLeg-LeftLeg) + 30% shoulders
    # so starting in a raised sword guard does not skew the character's forward yaw!
    cal_end = min(world_raw.shape[0], f0 + max(5, int(round(0.5 * src_fps))))
    sh_lr = (world_raw[f0:cal_end, soma_names.index("RightArm"), :3, 3]
             - world_raw[f0:cal_end, soma_names.index("LeftArm"), :3, 3]).mean(axis=0)
    hip_lr = (world_raw[f0:cal_end, soma_names.index("RightLeg"), :3, 3]
              - world_raw[f0:cal_end, soma_names.index("LeftLeg"), :3, 3]).mean(axis=0)
    sh_lr[2] = 0.0
    hip_lr[2] = 0.0
    sh_n = float(np.linalg.norm(sh_lr))
    hip_n = float(np.linalg.norm(hip_lr))
    if hip_n > 1e-4 and sh_n > 1e-4:
        lr = 0.70 * (hip_lr / hip_n) + 0.30 * (sh_lr / sh_n)
    elif sh_n > 1e-4:
        lr = sh_lr / sh_n
    else:
        raise RuntimeError("Degenerate hip/shoulder vectors during heading calibration")
    right_axis = lr / max(1e-6, float(np.linalg.norm(lr)))
    fwd_axis = np.cross(np.array([0.0, 0.0, 1.0]), right_axis)
    cur_yaw = math.atan2(float(fwd_axis[1]), float(fwd_axis[0]))
    yaw_corr = (-math.pi * 0.5) - cur_yaw
    Rz_heading = make_z_rot4(yaw_corr)
    world_aligned = np.einsum("ab,tjbc->tjac", Rz_heading, world_raw[f0:f1 + 1])

    # Optional tracked physical stick direction (from colored tip marker in webcam_studio)
    stick_dirs_w = None
    stick_confs = None
    if (not args.no_stick) and ("stick_dir_ashen" in d) and ("stick_conf" in d):
        s_raw = d["stick_dir_ashen"][f0:f1 + 1].astype(np.float64)
        c_raw = d["stick_conf"][f0:f1 + 1].astype(np.float64)
        if len(s_raw) == world_aligned.shape[0] and np.any(c_raw > 0.2):
            Rz3 = Rz_heading[:3, :3]
            stick_dirs_w = (Rz3 @ s_raw.T).T
            stick_dirs_w /= np.maximum(np.linalg.norm(stick_dirs_w, axis=-1, keepdims=True), 1e-8)
            stick_confs = c_raw

    hips_idx = soma_names.index("Hips")
    xy0 = world_aligned[0, hips_idx, :2, 3].copy()
    world_aligned[:, :, 0, 3] -= xy0[0]
    world_aligned[:, :, 1, 3] -= xy0[1]

    bpy.ops.wm.open_mainfile(filepath=str(A.JOHN_BLEND))
    arm = bpy.data.objects["John_Body_root"]
    A.reset_armature(arm)
    r_quats, l_quats = A.load_finger_poses()

    rest_world_rot, q_align, soma_bind_inv = compute_alignments(arm, soma_names, bind_180)
    soma_hips_z = float(bind_180[hips_idx, 2, 3])
    john_pelvis_rest = (arm.matrix_world @ arm.data.bones["pelvis"].head_local).copy()
    john_foot_rest_z = min(
        (arm.matrix_world @ arm.data.bones["foot_l"].head_local).z,
        (arm.matrix_world @ arm.data.bones["foot_r"].head_local).z,
    )
    john_ball_rest_z = min(
        (arm.matrix_world @ arm.data.bones["ball_l"].head_local).z,
        (arm.matrix_world @ arm.data.bones["ball_r"].head_local).z,
    )
    height_scale = john_pelvis_rest.z / max(0.5, soma_hips_z)

    N = world_aligned.shape[0]
    bone_quats: dict[str, list[Quaternion]] = {}
    for t_name, s_name, *_ in BONE_SPECS:
        inv_b = soma_bind_inv[t_name]
        rf = q_align[t_name] @ rest_world_rot[t_name]
        qs = []
        for t in range(N):
            M_s = get_soma_rot(world_aligned[t], soma_names, s_name)
            qs.append(((M_s @ inv_b) @ rf).to_quaternion().normalized())
        sig = SMOOTH_SIGMAS.get(t_name, 0.0)
        if sig > 0.0:
            qs = gaussian_smooth_quats(qs, sig)
        bone_quats[t_name] = qs

    # Preload Hayden's approved weapon_matrix_in_hand_space so stick aim drives the real blade +Z axis
    poses_data = json.loads(A.POSES_JSON.read_text(encoding="utf-8"))
    w_in_hand = Matrix(poses_data["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])
    w_rot = w_in_hand.to_3x3().normalized()
    w_rot_inv = w_rot.transposed()

    # Precompute approximate blade tip world velocity for automatic edge-leads-cut alignment during fast slashes
    tip_vel_w = None
    if stick_dirs_w is not None:
        rh_idx = soma_names.index("RightHand")
        tip_pts = world_aligned[:, rh_idx, :3, 3] * height_scale + 0.80 * stick_dirs_w
        tip_vel_w = np.gradient(tip_pts, 1.0 / max(1.0, src_fps), axis=0)

    act = bpy.data.actions.new(args.name)
    arm.animation_data_create().action = act
    prev_q = {}
    pelvis_bone = arm.data.bones["pelvis"]
    arm_inv = arm.matrix_world.inverted()
    pelvis_rest_inv = pelvis_bone.matrix_local.inverted()
    stick_frames_used = 0

    for t in range(N):
        hp = world_aligned[t, hips_idx, :3, 3] * height_scale
        target_pelvis_w = Vector((float(hp[0]), float(hp[1]), float(hp[2])))
        delta_arm = arm_inv.to_3x3() @ (target_pelvis_w - john_pelvis_rest)
        pelvis_pb = arm.pose.bones["pelvis"]
        pelvis_pb.location = pelvis_rest_inv.to_3x3() @ delta_arm

        for t_name, *_ in BONE_SPECS:
            rot_m = bone_quats[t_name][t].to_matrix()
            if t_name == "hand_r" and stick_dirs_w is not None and stick_confs is not None and stick_confs[t] > 0.2:
                conf = float(min(1.0, stick_confs[t]))
                # Sword world frame from GEM-X hand_r: col[2] = blade_up (+Z), col[0] = cutting edge (+X)
                r_sw = rot_m @ w_rot
                cur_up = Vector(r_sw.col[2]).normalized()
                cur_edge = Vector(r_sw.col[0]).normalized()
                tgt_up = Vector((float(stick_dirs_w[t, 0]), float(stick_dirs_w[t, 1]), float(stick_dirs_w[t, 2]))).normalized()

                # Shortest swing rotation from GEM-X blade_up -> tracked physical stick direction (clamped <= 75 deg)
                dq = cur_up.rotation_difference(tgt_up)
                ang = min(dq.angle, math.radians(75.0)) * conf
                q_swing = Quaternion(dq.axis, ang) if dq.angle > 1e-5 else Quaternion((1.0, 0.0, 0.0, 0.0))
                new_up = (q_swing @ cur_up).normalized()
                new_edge = (q_swing @ cur_edge).normalized()

                # During fast cuts (>2.2 m/s), gently align the sharp edge (+X) into the blade tip travel velocity
                if tip_vel_w is not None:
                    tv = Vector((float(tip_vel_w[t, 0]), float(tip_vel_w[t, 1]), float(tip_vel_w[t, 2])))
                    tv_perp = tv - new_up * tv.dot(new_up)
                    spd = tv_perp.length
                    if spd > 2.2:
                        edge_vel = tv_perp / spd
                        # Keep same hemisphere as current edge so blade never flips 180 deg mid-swing
                        if edge_vel.dot(new_edge) < 0.0:
                            edge_vel = -edge_vel
                        w_edge = min(0.70, (spd - 2.2) / 3.5) * conf
                        new_edge = (new_edge * (1.0 - w_edge) + edge_vel * w_edge).normalized()

                # Re-orthonormalize sword matrix (X=edge, Z=blade_up, Y=Z x X) -> hand_r world rotation
                x_ax = (new_edge - new_up * new_edge.dot(new_up))
                if x_ax.length > 1e-5:
                    x_ax.normalize()
                    y_ax = new_up.cross(x_ax).normalized()
                    r_sw_new = Matrix((
                        (x_ax.x, y_ax.x, new_up.x),
                        (x_ax.y, y_ax.y, new_up.y),
                        (x_ax.z, y_ax.z, new_up.z),
                    ))
                    rot_m = r_sw_new @ w_rot_inv
                    stick_frames_used += 1
            A.set_bone_world_rot(arm, t_name, rot_m)

        bpy.context.view_layer.update()
        min_z = min(
            (arm.matrix_world @ arm.pose.bones["ball_l"].head).z,
            (arm.matrix_world @ arm.pose.bones["ball_r"].head).z,
            (arm.matrix_world @ arm.pose.bones["foot_l"].head).z - (john_foot_rest_z - john_ball_rest_z),
            (arm.matrix_world @ arm.pose.bones["foot_r"].head).z - (john_foot_rest_z - john_ball_rest_z),
        )
        dz_ground = john_ball_rest_z - min_z
        pelvis_pb.location += pelvis_rest_inv.to_3x3() @ (arm_inv.to_3x3() @ Vector((0.0, 0.0, dz_ground)))

        A.distribute_forearm_twist(arm, "r")
        A.distribute_forearm_twist(arm, "l")
        A.apply_finger_poses(arm, r_quats, l_quats)
        bpy.context.view_layer.update()
        A.key_all_bones(arm, t, prev_q)

    args.out_dir.mkdir(parents=True, exist_ok=True)
    A.OUT_DIR = args.out_dir
    out_fbx = A.export_action_fbx(arm, args.name, 0, N - 1)

    result = {
        "name": args.name,
        "fbx": str(out_fbx),
        "frames": N,
        "fps": int(round(src_fps)),
        "duration_s": round((N - 1) / max(1.0, src_fps), 3),
        "yaw_corr_deg": round(math.degrees(yaw_corr), 1),
        "stick_tracked_pct": round(100.0 * stick_frames_used / max(1, N), 1),
    }

    if args.render_preview:
        off_parts = [float(x.strip()) for x in args.arms1p_offset.split(",")]
        if len(off_parts) != 3:
            raise ValueError(f"--arms1p-offset needs 3 floats, got {args.arms1p_offset!r}")
        _, clip_targets = setup_preview_meshes(arm)
        mp4_1p, mp4_3p, mp4_split = render_previews(
            arm, clip_targets, args.out_dir, N, int(round(src_fps)),
            args.res_x, args.res_y, (off_parts[0], off_parts[1], off_parts[2]),
        )
        result["mp4_1p"] = str(mp4_1p)
        result["mp4_3p"] = str(mp4_3p)
        result["mp4_split"] = str(mp4_split)

    result["elapsed_s"] = round(time.time() - t0, 2)
    (args.out_dir / "retarget_result.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    print(f"[RETARGET_JOHN] {json.dumps(result)}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
