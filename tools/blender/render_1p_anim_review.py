"""Shared Blender 1P animation render & visual-review harness (Milestone A1.5).

Renders any MetaHuman FBX animation on John (with his real starter gear and
arming sword) through the exact UE 5.9 1P camera (92 deg HFOV), an external 3/4
companion camera, and a 60 deg look-down check. Outputs 30 fps H.264 MP4s,
phase-labeled contact sheets with a center sightline reticle, and metrics JSON.

Usage:
  blender --background --python tools/blender/render_1p_anim_review.py -- \
    --fbx <clip.fbx> --clip <idle|l1|kick> --label "Avenue A - Guard Idle" --out-dir <dir>
"""
from __future__ import annotations

import argparse
import json
import math
import os
import shutil
import subprocess
import sys
from pathlib import Path

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Euler, Matrix, Quaternion, Vector

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)

REPO_ROOT = Path(__file__).resolve().parents[2]
JOHN_BLEND = REPO_ROOT / "ArtSource" / "Characters" / "JohnAshenSpire" / "BlenderExport" / "John_Preview.blend"
ARMING_SWORD_GLB = REPO_ROOT / "ArtSource" / "Forma" / "SM_Weapon_ArmingSword_01.glb"
POSES_JSON = REPO_ROOT / "tools" / "blender" / "grip_reference_poses.json"

GEAR_FBXS = [
    REPO_ROOT / "ArtSource" / "Meshy" / "starter_gambeson_v1" / "SKM_Gear_Meshy_Gambeson_John.fbx",
    REPO_ROOT / "ArtSource" / "Gear" / "Starter" / "SKM_Gear_Starter_Gloves_John.fbx",
    REPO_ROOT / "ArtSource" / "Gear" / "Starter" / "SKM_Gear_Starter_Trousers_John.fbx",
    REPO_ROOT / "ArtSource" / "Gear" / "Starter" / "SKM_Gear_Starter_Boots_John.fbx",
]

# UE 5.9 AshenCharacter.h constants converted to Blender world meters:
# UE mesh offset (-7, 0, -96) cm, camera base (+10, 0, +82) cm -> (+17 cm fwd = -0.17 m Y, +178 cm up = +1.78 m Z).
UE_1P_CAM_POS_M = Vector((0.0, -0.17, 1.78))
UE_1P_HFOV_DEG = 92.0
UE_LOOKDOWN_EYE_OFFSET_M = Vector((0.0, -0.10, 0.08))

# Phase windows (start, end seconds) from Source/AshenCombat/Private/WeaponDataAsset.cpp
# (L1 uses ComboNodes[0]; Kick uses KickProfile 0.18 / 0.12 / 0.45 = 0.75 s synced from 0.767 s clip)
CLIP_PHASES = {
    "idle": [(0.0, 2.0, "GUARD IDLE")],
    "l1": [(0.0, 0.21, "WINDUP"), (0.21, 0.37, "ACTIVE"), (0.37, 0.61, "RECOVERY")],
    "kick": [(0.0, 0.18, "WINDUP"), (0.18, 0.30, "ACTIVE"), (0.30, 0.77, "RECOVERY")],
}


def kick_cam_pitch_dip_deg(u: float, peak_deg: float = 7.5) -> float:
    """Matches AAshenCharacter::CalcCamera local-1P kick camera pitch dip."""
    def smoothstep(a: float, b: float, x: float) -> float:
        t = max(0.0, min(1.0, (x - a) / max(1e-5, b - a)))
        return t * t * (3.0 - 2.0 * t)
    if u < 0.06 or u > 0.87:
        return 0.0
    if u < 0.24:
        return peak_deg * smoothstep(0.06, 0.24, u)
    if u <= 0.54:
        return peak_deg
    return peak_deg * (1.0 - smoothstep(0.54, 0.87, u))


def parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser(description="Render 1P + 3/4 MP4s and contact sheets for a MetaHuman FBX clip")
    ap.add_argument("--fbx", required=True, type=Path, help="Input animation FBX on SK_Ashen_MetaHuman")
    ap.add_argument("--clip", required=True, choices=["idle", "l1", "kick"], help="Clip role for phase labels/checks")
    ap.add_argument("--label", required=True, help="Title banner burned onto contact sheets")
    ap.add_argument("--out-dir", required=True, type=Path, help="Output directory (wiped before render)")
    ap.add_argument("--res-x", type=int, default=960)
    ap.add_argument("--res-y", type=int, default=540)
    ap.add_argument("--fps", type=int, default=30)
    return ap.parse_args(argv)


def phase_label_for_time(clip: str, t_sec: float) -> str:
    for s, e, name in CLIP_PHASES[clip]:
        if t_sec <= e + 1e-4:
            return name
    return CLIP_PHASES[clip][-1][2]


def setup_scene(res_x: int, res_y: int, fps: int):
    if not JOHN_BLEND.exists():
        raise FileNotFoundError(f"Missing John base scene: {JOHN_BLEND}")
    if not ARMING_SWORD_GLB.exists():
        raise FileNotFoundError(f"Missing arming sword GLB: {ARMING_SWORD_GLB}")
    if not POSES_JSON.exists():
        raise FileNotFoundError(f"Missing grip poses JSON: {POSES_JSON}")

    bpy.ops.wm.open_mainfile(filepath=str(JOHN_BLEND))
    scn = bpy.context.scene
    scn.render.fps = fps
    scn.render.fps_base = 1.0
    scn.render.resolution_x = res_x
    scn.render.resolution_y = res_y
    scn.render.resolution_percentage = 100
    scn.render.image_settings.file_format = "PNG"
    scn.render.image_settings.color_mode = "RGB"

    # Prefer EEVEE Next for fast, shaded GPU rendering
    for engine in ("BLENDER_EEVEE_NEXT", "BLENDER_EEVEE", "BLENDER_WORKBENCH"):
        try:
            scn.render.engine = engine
            break
        except Exception:
            continue
    if hasattr(scn, "eevee"):
        if hasattr(scn.eevee, "taa_render_samples"):
            scn.eevee.taa_render_samples = 16
        if hasattr(scn.eevee, "use_shadows"):
            scn.eevee.use_shadows = True

    scn.view_settings.view_transform = "AgX" if "AgX" in [i.identifier for i in scn.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
    scn.view_settings.exposure = 0.25

    arm = bpy.data.objects.get("John_Body_root")
    if arm is None:
        raise RuntimeError("John_Body_root armature not found in John_Preview.blend")

    # Hide head mesh in 1P (matches UE FullBodyHeadMeshComp hidden for local 1P viewer)
    head_mesh = bpy.data.objects.get("John_Head_MHC_JohnAshenSpire_Head.001")
    if head_mesh:
        head_mesh.hide_render = True
        head_mesh.hide_viewport = True

    # Attach starter gear FBXs skinned to John_Body_root
    gear_meshes = []
    for gpath in GEAR_FBXS:
        if not gpath.exists():
            continue
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(gpath))
        added = [o for o in bpy.data.objects if o not in before]
        for o in added:
            if o.type == "MESH":
                # Keep gear in world meter space (do not inherit John_Body_MHC's 0.01 parent scale)
                # and deform it cleanly via John_Body_root's Armature modifier.
                o.parent = None
                o.matrix_world = Matrix.Identity(4)
                arm_mods = [m for m in o.modifiers if m.type == "ARMATURE"]
                if arm_mods:
                    arm_mods[0].object = arm
                else:
                    m = o.modifiers.new("Armature", "ARMATURE")
                    m.object = arm
                gear_meshes.append(o)
        for o in added:
            if o.type != "MESH":
                bpy.data.objects.remove(o, do_unlink=True)

    # Give body & gear clean readable review materials so silhouettes, cuffs, and blade read clearly
    def set_review_mat(obj, name, color, metallic=0.0, roughness=0.6):
        mat = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        mat.use_nodes = True
        bsdf = mat.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = (*color, 1.0)
            bsdf.inputs["Metallic"].default_value = metallic
            bsdf.inputs["Roughness"].default_value = roughness
        obj.data.materials.clear()
        obj.data.materials.append(mat)

    body_mesh = bpy.data.objects.get("John_Body_MHC_JohnAshenSpire_Body.001")
    if body_mesh:
        set_review_mat(body_mesh, "M_Review_Skin", (0.56, 0.39, 0.30), 0.0, 0.55)
    for gm in gear_meshes:
        n = gm.name.lower()
        if "gambeson" in n:
            set_review_mat(gm, "M_Review_Gambeson", (0.28, 0.20, 0.15), 0.0, 0.78)
        elif "glove" in n:
            set_review_mat(gm, "M_Review_Gloves", (0.16, 0.11, 0.08), 0.08, 0.45)
        elif "boot" in n:
            set_review_mat(gm, "M_Review_Boots", (0.15, 0.11, 0.08), 0.05, 0.50)
        else:
            set_review_mat(gm, "M_Review_Trousers", (0.18, 0.17, 0.16), 0.0, 0.82)

    # Import arming sword GLB and group its meshes under one root empty driven by hand_r
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=str(ARMING_SWORD_GLB))
    sword_added = [o for o in bpy.data.objects if o not in before]
    sword_root = bpy.data.objects.new("ArmingSword_Root", None)
    scn.collection.objects.link(sword_root)
    top_roots = [o for o in sword_added if o.parent not in sword_added]
    for o in top_roots:
        o.parent = sword_root
    for o in sword_added:
        if o.type == "MESH":
            nm = o.name.lower()
            if "grip" in nm:
                set_review_mat(o, "M_Review_LeatherGrip", (0.14, 0.08, 0.05), 0.0, 0.65)
            else:
                set_review_mat(o, "M_Review_Steel", (0.72, 0.75, 0.80), 0.88, 0.25)

    poses = json.loads(POSES_JSON.read_text(encoding="utf-8"))
    w_in_hand = Matrix(poses["step6_four_fingers_pressed"]["weapon_matrix_in_hand_space"])

    # Dungeon floor + backdrop wall so motion & depth read clearly
    bpy.ops.mesh.primitive_plane_add(size=10.0, location=(0.0, -2.0, 0.0))
    floor = bpy.context.active_object
    floor.name = "Review_Floor"
    set_review_mat(floor, "M_Review_Floor", (0.14, 0.12, 0.10), 0.0, 0.85)

    bpy.ops.mesh.primitive_plane_add(size=10.0, location=(0.0, -5.5, 2.5), rotation=(math.radians(90.0), 0.0, 0.0))
    wall = bpy.context.active_object
    wall.name = "Review_BackWall"
    set_review_mat(wall, "M_Review_Wall", (0.09, 0.09, 0.11), 0.0, 0.90)

    # Reference distance post 1.6m ahead (approximate enemy chest distance) so arcs read against space
    bpy.ops.mesh.primitive_cylinder_add(radius=0.18, depth=1.80, location=(0.0, -1.65, 0.90))
    dummy = bpy.context.active_object
    dummy.name = "Review_TargetDummy"
    set_review_mat(dummy, "M_Review_Dummy", (0.28, 0.16, 0.14), 0.05, 0.75)

    # Dark neutral dungeon world + warm torch key + cool rim + soft fill
    if scn.world is None:
        scn.world = bpy.data.worlds.new("ReviewWorld")
    scn.world.use_nodes = True
    bg = scn.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.04, 0.045, 0.055, 1.0)
        bg.inputs["Strength"].default_value = 0.6

    def add_light(name, ltype, loc, rot_deg, energy, color, size=1.0):
        ld = bpy.data.lights.new(name, type=ltype)
        ld.energy = energy
        ld.color = color
        if ltype == "AREA":
            ld.size = size
        lo = bpy.data.objects.new(name, ld)
        lo.location = loc
        lo.rotation_euler = tuple(math.radians(a) for a in rot_deg)
        scn.collection.objects.link(lo)

    add_light("Key_TorchWarm", "AREA", (-1.1, -1.3, 2.2), (55, 0, -40), 180.0, (1.0, 0.84, 0.65), size=1.2)
    add_light("Rim_Cool", "AREA", (1.3, -0.3, 2.1), (65, 0, 125), 110.0, (0.68, 0.80, 1.0), size=1.0)
    add_light("Fill_Front", "AREA", (0.2, -1.8, 1.4), (80, 0, 10), 45.0, (0.85, 0.86, 0.92), size=1.6)

    return arm, sword_root, w_in_hand, head_mesh


def apply_fbx_animation(arm: bpy.types.Object, fbx_path: Path) -> tuple[int, int]:
    if not fbx_path.exists():
        raise FileNotFoundError(f"Animation FBX not found: {fbx_path}")

    before_objs = set(bpy.data.objects)
    before_acts = set(bpy.data.actions)
    bpy.ops.import_scene.fbx(filepath=str(fbx_path))
    added_objs = [o for o in bpy.data.objects if o not in before_objs]
    added_acts = [a for a in bpy.data.actions if a not in before_acts]

    src_arm = next((o for o in added_objs if o.type == "ARMATURE"), None)
    act = None
    if src_arm and src_arm.animation_data and src_arm.animation_data.action:
        act = src_arm.animation_data.action
    elif added_acts:
        act = added_acts[0]
    if act is None:
        raise RuntimeError(f"No animation action found in FBX: {fbx_path}")

    f_start = int(round(act.frame_range[0]))
    f_end = int(round(act.frame_range[1]))
    if f_end <= f_start:
        raise RuntimeError(f"FBX action has invalid frame range [{f_start}, {f_end}]: {fbx_path}")

    # Transfer exact armature-space bone transforms in parent->child topological order.
    # Blender's FBX importer builds animation-only armature rest bones from frame 0, so copying
    # raw pose rotation_quaternion loses the frame-0 offset; matching world matrices preserves
    # the exact UE SK_Ashen_MetaHuman bone transforms down to sub-millimeter precision.
    dst_act = bpy.data.actions.new(f"Review_{fbx_path.stem}")
    arm.animation_data_create().action = dst_act
    scn = bpy.context.scene

    for pb in arm.pose.bones:
        pb.rotation_mode = "QUATERNION"

    src_bones = src_arm.pose.bones if src_arm else {}

    def bone_depth(b):
        d = 0
        p = b.parent
        while p is not None:
            d += 1
            p = p.parent
        return d

    common_names = sorted(
        [pb.name for pb in arm.pose.bones if pb.name in src_bones],
        key=lambda n: bone_depth(arm.data.bones[n]),
    )
    if not common_names:
        raise RuntimeError(f"FBX armature has 0 matching bones with John_Body_root: {fbx_path}")

    arm_w_inv = arm.matrix_world.inverted()

    for frame in range(f_start, f_end + 1):
        scn.frame_set(frame)
        bpy.context.view_layer.update()
        # Snapshot exact source world matrices at this frame
        src_world = {bname: src_arm.matrix_world @ src_bones[bname].matrix for bname in common_names}
        for bname in common_names:
            dpb = arm.pose.bones[bname]
            target_arm_m = arm_w_inv @ src_world[bname]
            # Preserve exact rotation for all bones; preserve translation only on root/pelvis so bone lengths stay exact
            if bname in ("root", "pelvis"):
                dpb.matrix = target_arm_m
            else:
                cur_loc = dpb.matrix.translation.copy()
                rot_m = target_arm_m.to_3x3().normalized().to_4x4()
                rot_m.translation = cur_loc
                dpb.matrix = rot_m
            bpy.context.view_layer.update()
        for bname in common_names:
            dpb = arm.pose.bones[bname]
            dpb.keyframe_insert("rotation_quaternion", frame=frame)
            if bname in ("root", "pelvis"):
                dpb.keyframe_insert("location", frame=frame)

    for o in added_objs:
        bpy.data.objects.remove(o, do_unlink=True)

    return f_start, f_end


def make_camera(name: str, hfov_deg: float) -> bpy.types.Object:
    cd = bpy.data.cameras.new(name)
    cd.lens_unit = "FOV"
    cd.angle = math.radians(hfov_deg)
    cd.clip_start = 0.03
    cd.clip_end = 50.0
    co = bpy.data.objects.new(name, cd)
    bpy.context.scene.collection.objects.link(co)
    return co


def aim_camera(cam: bpy.types.Object, loc: Vector, target: Vector):
    cam.location = loc
    direction = (target - loc).normalized()
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()


def update_sword_pose(arm: bpy.types.Object, sword_root: bpy.types.Object, w_in_hand: Matrix):
    hand_pb = arm.pose.bones["hand_r"]
    sword_root.matrix_world = arm.matrix_world @ hand_pb.matrix @ w_in_hand


def encode_mp4(frame_pattern: Path, out_mp4: Path, fps: int):
    ffmpeg = shutil.which("ffmpeg")
    if not ffmpeg:
        raise RuntimeError("ffmpeg not found on PATH")
    cmd = [
        ffmpeg, "-y", "-loglevel", "error",
        "-framerate", str(fps),
        "-i", str(frame_pattern),
        "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", "-movflags", "+faststart",
        str(out_mp4),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, **hidden_popen_kwargs())
    if res.returncode != 0 or not out_mp4.exists() or out_mp4.stat().st_size == 0:
        raise RuntimeError(f"ffmpeg failed ({res.returncode}): {res.stderr}")


def build_contact_sheet(
    frame_paths: list[tuple[int, float, str, Path]],
    title: str,
    out_png: Path,
    draw_crosshair: bool = True,
):
    py_exe = shutil.which("python") or shutil.which("python3")
    if not py_exe:
        raise RuntimeError("System python (with Pillow) not found on PATH for contact sheet generation")
    spec = {
        "title": title,
        "out_png": str(out_png),
        "draw_crosshair": draw_crosshair,
        "frames": [[fnum, t_sec, phase, str(p)] for (fnum, t_sec, phase, p) in frame_paths],
    }
    helper = (
        "import json, math, sys; from PIL import Image, ImageDraw, ImageFont\n"
        "cfg = json.loads(sys.stdin.read())\n"
        "frames = cfg['frames']; cols = 4; rows = max(1, math.ceil(len(frames) / cols))\n"
        "tw, th, hh = 480, 270, 34\n"
        "sheet = Image.new('RGB', (cols * tw, hh + rows * th), (18, 18, 22))\n"
        "draw = ImageDraw.Draw(sheet)\n"
        "try:\n"
        "    font = ImageFont.truetype('arial.ttf', 16); small = ImageFont.truetype('arial.ttf', 14)\n"
        "except Exception:\n"
        "    font = small = ImageFont.load_default()\n"
        "draw.text((12, 8), cfg['title'], fill=(242, 214, 145), font=font)\n"
        "for idx, (fnum, t_sec, phase, p) in enumerate(frames):\n"
        "    im = Image.open(p).convert('RGB').resize((tw, th), Image.Resampling.LANCZOS)\n"
        "    r, c = divmod(idx, cols); x0, y0 = c * tw, hh + r * th\n"
        "    sheet.paste(im, (x0, y0))\n"
        "    if cfg['draw_crosshair']:\n"
        "        cx, cy = x0 + tw // 2, y0 + th // 2\n"
        "        draw.line((cx - 10, cy, cx - 3, cy), fill=(110, 235, 130), width=1)\n"
        "        draw.line((cx + 3, cy, cx + 10, cy), fill=(110, 235, 130), width=1)\n"
        "        draw.line((cx, cy - 10, cx, cy - 3), fill=(110, 235, 130), width=1)\n"
        "        draw.line((cx, cy + 3, cx, cy + 10), fill=(110, 235, 130), width=1)\n"
        "    badge = f'f{fnum:02d}  {t_sec:.2f}s  [{phase}]'\n"
        "    draw.rectangle((x0 + 4, y0 + 4, x0 + 225, y0 + 24), fill=(10, 10, 14))\n"
        "    draw.text((x0 + 8, y0 + 6), badge, fill=(240, 235, 220), font=small)\n"
        "sheet.save(cfg['out_png'])\n"
    )
    res = subprocess.run([py_exe, "-c", helper], input=json.dumps(spec), capture_output=True, text=True, **hidden_popen_kwargs())
    if res.returncode != 0 or not out_png.exists():
        raise RuntimeError(f"Contact sheet generation failed ({res.returncode}): {res.stderr}")


def is_in_view(scn, cam, world_pt: Vector) -> tuple[bool, float, float]:
    co = world_to_camera_view(scn, cam, world_pt)
    in_frustum = co.z > 0.03 and 0.0 <= co.x <= 1.0 and 0.0 <= co.y <= 1.0
    return in_frustum, float(co.x), float(co.y)


def main() -> int:
    args = parse_args()
    out_dir: Path = args.out_dir.resolve()
    if out_dir.exists():
        shutil.rmtree(out_dir)
    (out_dir / "frames_1p").mkdir(parents=True, exist_ok=True)
    (out_dir / "frames_3q").mkdir(parents=True, exist_ok=True)

    arm, sword_root, w_in_hand, head_mesh = setup_scene(args.res_x, args.res_y, args.fps)
    f_start, f_end = apply_fbx_animation(arm, args.fbx.resolve())
    scn = bpy.context.scene
    scn.frame_start = f_start
    scn.frame_end = f_end

    # Exact UE 1P forward camera: facing -Y from (0, -0.17, 1.78) m
    cam_1p = make_camera("Cam_1P", UE_1P_HFOV_DEG)
    aim_camera(cam_1p, UE_1P_CAM_POS_M, UE_1P_CAM_POS_M + Vector((0.0, -2.0, 0.0)))

    # External 3/4 companion camera (full head-to-toe framing so boots & legs read during Kick)
    cam_3q = make_camera("Cam_3Q", 48.0)
    aim_camera(cam_3q, Vector((-2.25, -2.45, 1.32)), Vector((0.0, -0.15, 0.98)))

    # Look-down 60 deg camera (positioned dynamically from head bone)
    cam_ld = make_camera("Cam_LookDown60", UE_1P_HFOV_DEG)

    total_frames = f_end - f_start + 1
    frames_1p_info = []
    frames_3q_info = []

    tip_on_screen = 0
    hand_r_on_screen = 0
    hand_l_on_screen = 0
    kick_active_frames = 0
    kick_boot_visible = 0
    pelvis_yaw_f0 = 0.0

    # Render 1P sequence + collect per-frame screen metrics
    scn.camera = cam_1p
    if head_mesh:
        head_mesh.hide_render = True
    for idx, frame in enumerate(range(f_start, f_end + 1)):
        scn.frame_set(frame)
        bpy.context.view_layer.update()
        update_sword_pose(arm, sword_root, w_in_hand)
        bpy.context.view_layer.update()

        t_sec = idx / float(args.fps)
        phase = phase_label_for_time(args.clip, t_sec)

        # Match AAshenCharacter::CalcCamera local-1P pitch dip during Kick
        if args.clip == "kick":
            u = idx / float(max(1, total_frames - 1))
            dip_rad = math.radians(kick_cam_pitch_dip_deg(u))
            fwd_dir = Vector((0.0, -math.cos(dip_rad), -math.sin(dip_rad)))
            aim_camera(cam_1p, UE_1P_CAM_POS_M, UE_1P_CAM_POS_M + fwd_dir * 2.0)

        # Arming sword tip is +0.76 m along local +Z of SM_Weapon_ArmingSword_01
        tip_w = sword_root.matrix_world @ Vector((0.0, 0.0, 0.76))
        hr_w = arm.matrix_world @ arm.pose.bones["hand_r"].head
        hl_w = arm.matrix_world @ arm.pose.bones["hand_l"].head
        bl_w = arm.matrix_world @ arm.pose.bones["ball_l"].head

        if is_in_view(scn, cam_1p, tip_w)[0]:
            tip_on_screen += 1
        if is_in_view(scn, cam_1p, hr_w)[0]:
            hand_r_on_screen += 1
        if is_in_view(scn, cam_1p, hl_w)[0]:
            hand_l_on_screen += 1

        if args.clip == "kick" and phase == "ACTIVE":
            kick_active_frames += 1
            vis, sx, sy = is_in_view(scn, cam_1p, bl_w)
            if vis and 0.25 <= sx <= 0.75 and 0.0 <= sy <= 0.55:
                kick_boot_visible += 1

        if idx == 0:
            # Measure pelvis forward direction vs camera forward (-Y)
            pelvis_pb = arm.pose.bones["pelvis"]
            # In John_Preview rest pose, pelvis local Y points roughly forward (+Y in rest tail, check thighs vector)
            tl = arm.matrix_world @ arm.pose.bones["thigh_l"].head
            tr = arm.matrix_world @ arm.pose.bones["thigh_r"].head
            hip_right = (tr - tl)
            hip_right.z = 0.0
            if hip_right.length > 1e-4:
                hip_right.normalize()
                # Ideal hip_right points along -X ((-1, 0, 0) in Blender)
                pelvis_yaw_f0 = math.degrees(math.atan2(hip_right.y, -hip_right.x))

        p1 = out_dir / "frames_1p" / f"frame_{idx:04d}.png"
        scn.render.filepath = str(p1)
        bpy.ops.render.render(write_still=True)
        if not p1.exists():
            raise RuntimeError(f"Missing 1P render frame: {p1}")
        frames_1p_info.append((idx, t_sec, phase, p1))

    # Render Look-Down 60 deg still at frame 0 (and peak active frame for kick)
    ld_frame = f_start if args.clip != "kick" else min(f_end, f_start + int(round(0.21 * args.fps)))
    scn.frame_set(ld_frame)
    bpy.context.view_layer.update()
    update_sword_pose(arm, sword_root, w_in_hand)
    head_w = arm.matrix_world @ arm.pose.bones["head"].head
    ld_pos = head_w + UE_LOOKDOWN_EYE_OFFSET_M
    ld_dir = Vector((0.0, -math.cos(math.radians(60.0)), -math.sin(math.radians(60.0))))
    aim_camera(cam_ld, ld_pos, ld_pos + ld_dir)
    scn.camera = cam_ld
    lookdown_png = out_dir / "lookdown60.png"
    scn.render.filepath = str(lookdown_png)
    bpy.ops.render.render(write_still=True)
    if not lookdown_png.exists():
        raise RuntimeError(f"Missing lookdown60 still: {lookdown_png}")

    # Render External 3/4 view (show head mesh so full-body silhouette reads clearly!)
    scn.camera = cam_3q
    if head_mesh:
        head_mesh.hide_render = False
    for idx, frame in enumerate(range(f_start, f_end + 1)):
        scn.frame_set(frame)
        bpy.context.view_layer.update()
        update_sword_pose(arm, sword_root, w_in_hand)
        bpy.context.view_layer.update()
        t_sec = idx / float(args.fps)
        phase = phase_label_for_time(args.clip, t_sec)
        p3 = out_dir / "frames_3q" / f"frame_{idx:04d}.png"
        scn.render.filepath = str(p3)
        bpy.ops.render.render(write_still=True)
        if not p3.exists():
            raise RuntimeError(f"Missing 3Q render frame: {p3}")
        frames_3q_info.append((idx, t_sec, phase, p3))

    # Encode 30 fps MP4s
    mp4_1p = out_dir / "1p_view.mp4"
    mp4_3q = out_dir / "ext_3q_view.mp4"
    encode_mp4(out_dir / "frames_1p" / "frame_%04d.png", mp4_1p, args.fps)
    encode_mp4(out_dir / "frames_3q" / "frame_%04d.png", mp4_3q, args.fps)

    # Sample up to 8 evenly spaced frames (always including start, key phase mids, end) for contact sheets
    def pick_samples(infos):
        if len(infos) <= 8:
            return infos
        idxs = sorted({int(round(i * (len(infos) - 1) / 7.0)) for i in range(8)})
        return [infos[i] for i in idxs]

    sheet_1p = out_dir / "1p_contact_sheet.png"
    sheet_3q = out_dir / "ext_3q_contact_sheet.png"
    build_contact_sheet(pick_samples(frames_1p_info), f"{args.label} — 1P Camera (92 deg HFOV)", sheet_1p, draw_crosshair=True)
    build_contact_sheet(pick_samples(frames_3q_info), f"{args.label} — External 3/4 Check", sheet_3q, draw_crosshair=False)

    metrics = {
        "fbx": str(args.fbx),
        "clip": args.clip,
        "label": args.label,
        "fps": args.fps,
        "frames_rendered": total_frames,
        "duration_sec": round((total_frames - 1) / float(args.fps), 3),
        "pelvis_yaw_deg_f0": round(pelvis_yaw_f0, 2),
        "sword_tip_on_screen_pct": round(100.0 * tip_on_screen / total_frames, 1),
        "hand_r_on_screen_pct": round(100.0 * hand_r_on_screen / total_frames, 1),
        "hand_l_on_screen_pct": round(100.0 * hand_l_on_screen / total_frames, 1),
        "kick_boot_lower_center_active_pct": round(100.0 * kick_boot_visible / kick_active_frames, 1) if kick_active_frames else None,
        "outputs": {
            "mp4_1p": str(mp4_1p),
            "mp4_3q": str(mp4_3q),
            "sheet_1p": str(sheet_1p),
            "sheet_3q": str(sheet_3q),
            "lookdown60": str(lookdown_png),
        },
    }
    (out_dir / "metrics.json").write_text(json.dumps(metrics, indent=2), encoding="utf-8")
    print(json.dumps(metrics, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
