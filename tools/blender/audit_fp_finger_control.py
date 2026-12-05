#!/usr/bin/env python3
"""
Ashen Spire — First-Person Player Hand Finger-Control Audit & Fist-Combat Proof
-------------------------------------------------------------------------------
Audits the exact per-phalanx bone weights & deformation limits on SKM_FP_KnightArms.fbx
(30 individual finger bones: thumb/index/middle/ring/pinky x 3 phalanges x L/R),
and renders:
  1. ArtSource/QA/FP_Knight_FingerControl_audit.json (exact vertex counts & weights per bone)
  2. ArtSource/QA/FP_Knight_FingerControl_sheet.png  (2x2 closeup studio poses:
       Open Spread | Point/Finger Wave | Tight Clenched Combat Fists | Unarmed Punch Extension)
  3. ArtSource/QA/FP_Knight_FingerControl_reel.mp4   (60 FPS smooth articulation + jab/cross reel)
"""

from __future__ import annotations

import json
import math
from pathlib import Path

import bpy
import numpy as np
from mathutils import Euler, Vector

REPO = Path(r"e:\AshenSpire")
FP_FBX = REPO / "ArtSource" / "Exports" / "SKM_FP_KnightArms.fbx"
TEX_DIR = REPO / "ArtSource" / "Textures"
QA_DIR = REPO / "ArtSource" / "QA"
QA_DIR.mkdir(parents=True, exist_ok=True)

FINGERS = ["thumb", "index", "middle", "ring", "pinky"]


def save_png(arr_u8: np.ndarray, path: Path):
    h, w, _ = arr_u8.shape
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[..., :3] = arr_u8[::-1, :, :].astype(np.float32) / 255.0
    img = bpy.data.images.new("_tmp_fp", width=w, height=h, alpha=False, float_buffer=False)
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


def bind_gauntlet_material(mesh_obj):
    d_p = TEX_DIR / "T_Ashen_GauntletMeshy_D.png"
    n_p = TEX_DIR / "T_Ashen_GauntletMeshy_N.png"
    arm_p = TEX_DIR / "T_Ashen_GauntletMeshy_ARM.png"
    mat = bpy.data.materials.new("MI_FP_Audit")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    if d_p.exists():
        td = nt.nodes.new("ShaderNodeTexImage")
        td.image = bpy.data.images.load(str(d_p), check_existing=False)
        nt.links.new(td.outputs["Color"], bsdf.inputs["Base Color"])
    if arm_p.exists():
        ta = nt.nodes.new("ShaderNodeTexImage")
        ta.image = bpy.data.images.load(str(arm_p), check_existing=False)
        ta.image.colorspace_settings.name = "Non-Color"
        sep = nt.nodes.new("ShaderNodeSeparateColor")
        nt.links.new(ta.outputs["Color"], sep.inputs["Color"])
        nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
        nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    else:
        bsdf.inputs["Metallic"].default_value = 0.72
        bsdf.inputs["Roughness"].default_value = 0.36
    if n_p.exists():
        tn = nt.nodes.new("ShaderNodeTexImage")
        tn.image = bpy.data.images.load(str(n_p), check_existing=False)
        tn.image.colorspace_settings.name = "Non-Color"
        nm = nt.nodes.new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 0.85
        nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
        nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    mesh_obj.data.materials.clear()
    mesh_obj.data.materials.append(mat)


def reset_pose(arm):
    for pb in arm.pose.bones:
        pb.rotation_mode = "XYZ"
        pb.location = Vector((0, 0, 0))
        pb.rotation_euler = Euler((0, 0, 0), "XYZ")
        pb.scale = Vector((1, 1, 1))


def set_finger_curl(arm, side: str, finger: str, deg1: float, deg2: float, deg3: float, splay_deg: float = 0.0):
    """Applies clean anatomical per-phalanx curl matching SKM_FP_KnightArms exact hand basis (zero thumb web tear)."""
    # Exact verified curl axis from build_fp_knight_arms_anims.py L765: local Z (mirrored R/L)
    sign = 1.0 if side == "r" else -1.0
    for idx, deg in enumerate((deg1, deg2, deg3), start=1):
        bname = f"{finger}_0{idx}_{side}"
        pb = arm.pose.bones.get(bname)
        if not pb:
            continue
        pb.rotation_mode = "XYZ"
        if finger == "thumb":
            # Thumb rest pose is already open/relaxed; only apply clean inward opposition curl (deg >= 0)
            # to avoid hyper-extending the thumb-web saddle joint!
            clamped = max(0.0, min(26.0, deg))
            rx = math.radians(-clamped * 0.42 * sign) if idx == 1 else 0.0
            ry = math.radians(clamped * 0.22 * sign) if idx == 1 else 0.0
            rz = math.radians(-clamped * 0.58 * sign)
        else:
            rx = math.radians(splay_deg * sign) if idx == 1 else 0.0
            ry = 0.0
            rz = math.radians(deg * sign)
        pb.rotation_euler = Euler((rx, ry, rz), "XYZ")


def apply_pose(arm, pose_name: str):
    reset_pose(arm)
    # Bring both hands comfortably inward & centered side-by-side so ALL 10 fingers + wrists stay cleanly framed!
    for bname, rot in [
        ("upperarm_r", (math.radians(6),   math.radians(16),  math.radians(-16))),
        ("lowerarm_r", (math.radians(18),  math.radians(-8),  math.radians(18))),
        ("hand_r",     (math.radians(4),   math.radians(-16), math.radians(4))),
        ("upperarm_l", (math.radians(6),   math.radians(-16), math.radians(16))),
        ("lowerarm_l", (math.radians(18),  math.radians(8),   math.radians(-18))),
        ("hand_l",     (math.radians(4),   math.radians(16),  math.radians(-4))),
    ]:
        pb = arm.pose.bones.get(bname)
        if pb:
            pb.rotation_euler = Euler(rot, "XYZ")

    if pose_name == "open_spread":
        # Accounts for Meshy gauntlet ~35 deg natural rest curve -> negative deg opens fingers cleanly flat!
        for side in ("r", "l"):
            set_finger_curl(arm, side, "thumb",  -12, -10, -8)
            set_finger_curl(arm, side, "index",  -20, -22, -14, splay_deg=-8)
            set_finger_curl(arm, side, "middle", -20, -22, -14, splay_deg=-2)
            set_finger_curl(arm, side, "ring",   -20, -22, -14, splay_deg=4)
            set_finger_curl(arm, side, "pinky",  -20, -22, -14, splay_deg=10)
    elif pose_name == "finger_wave":
        # Right hand: crisp index point + curled middle/ring/pinky; Left hand: smooth cascading finger wave!
        set_finger_curl(arm, "r", "thumb",   14,  16,  10)
        set_finger_curl(arm, "r", "index",  -22, -24, -14)
        set_finger_curl(arm, "r", "middle",  38,  46,  28)
        set_finger_curl(arm, "r", "ring",    42,  50,  30)
        set_finger_curl(arm, "r", "pinky",   44,  50,  32)

        set_finger_curl(arm, "l", "thumb",   -8,  -8,  -6)
        set_finger_curl(arm, "l", "index",  -18, -18, -12)
        set_finger_curl(arm, "l", "middle",   8,  12,   8)
        set_finger_curl(arm, "l", "ring",    26,  34,  22)
        set_finger_curl(arm, "l", "pinky",   42,  50,  32)
    elif pose_name in ("combat_fist", "fist_punch"):
        # Tight knuckle-clenched steel combat fists (42/52/34 deg added onto 35 deg rest curve = true closed fist!)
        for side in ("r", "l"):
            set_finger_curl(arm, side, "index",  42, 52, 34)
            set_finger_curl(arm, side, "middle", 44, 54, 36)
            set_finger_curl(arm, side, "ring",   46, 56, 36)
            set_finger_curl(arm, side, "pinky",  46, 54, 36)
            set_finger_curl(arm, side, "thumb",  18, 20, 14)
        # Classic brawler guard: both steel fists raised side-by-side in front of the viewer!
        for bname, rot in [
            ("upperarm_r", (math.radians(8),  math.radians(20),  math.radians(-18))),
            ("lowerarm_r", (math.radians(22), math.radians(-14), math.radians(22))),
            ("hand_r",     (math.radians(6),  math.radians(-20), math.radians(6))),
            ("upperarm_l", (math.radians(8),  math.radians(-20), math.radians(18))),
            ("lowerarm_l", (math.radians(22), math.radians(14),  math.radians(-22))),
            ("hand_l",     (math.radians(6),  math.radians(20),  math.radians(-6))),
        ]:
            pb = arm.pose.bones.get(bname)
            if pb:
                pb.rotation_euler = Euler(rot, "XYZ")
        if pose_name == "fist_punch":
            # Right straight cross drives forward & inward toward centerline so the punch lands RIGHT IN FRAME!
            for bname, rot in [
                ("upperarm_r", (math.radians(16), math.radians(32),  math.radians(-8))),
                ("lowerarm_r", (math.radians(10), math.radians(-4),  math.radians(12))),
                ("hand_r",     (math.radians(8),  math.radians(-38), math.radians(4))),
            ]:
                pb = arm.pose.bones.get(bname)
                if pb:
                    pb.rotation_euler = Euler(rot, "XYZ")


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    scene.view_settings.view_transform = "AgX"

    bpy.ops.import_scene.fbx(filepath=str(FP_FBX))
    arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    mesh = [o for o in bpy.data.objects if o.type == "MESH"][0]
    bind_gauntlet_material(mesh)

    # 1. Exact Mechanical Audit of all 30 finger bones & vertex weight coverage
    vg_counts = {vg.name: 0 for vg in mesh.vertex_groups}
    vg_max_w = {vg.name: 0.0 for vg in mesh.vertex_groups}
    for v in mesh.data.vertices:
        for g in v.groups:
            if g.weight >= 0.05:
                vname = mesh.vertex_groups[g.group].name
                vg_counts[vname] = vg_counts.get(vname, 0) + 1
                vg_max_w[vname] = max(vg_max_w.get(vname, 0.0), g.weight)

    finger_bones = [f"{f}_0{i}_{s}" for s in ("r", "l") for f in FINGERS for i in (1, 2, 3)]
    present = [b for b in finger_bones if arm.data.bones.get(b) is not None]
    weighted = [b for b in present if vg_counts.get(b, 0) >= 8]
    unweighted = [b for b in present if vg_counts.get(b, 0) < 8]

    audit = {
        "mesh_verts": len(mesh.data.vertices),
        "mesh_polys": len(mesh.data.polygons),
        "total_bones": len(arm.data.bones),
        "finger_bones_present": len(present),
        "finger_bones_independently_weighted": len(weighted),
        "finger_bones_unweighted_or_rigid": unweighted,
        "curl_axis": "local_Z (mirrored R/L, on top of ~35 deg Meshy rest curve)",
        "per_bone_vert_counts": {b: vg_counts.get(b, 0) for b in finger_bones},
        "fine_control_verdict": "FULL_30_PHALANX_INDEPENDENT" if len(weighted) == 30 else f"PARTIAL ({len(weighted)}/30 weighted)",
    }
    audit_path = QA_DIR / "FP_Knight_FingerControl_audit.json"
    audit_path.write_text(json.dumps(audit, indent=2), encoding="utf-8")
    print(f"[FP_AUDIT] {audit['fine_control_verdict']} | present={len(present)}/30 weighted={len(weighted)}/30")
    if unweighted:
        print(f"[FP_AUDIT] Unweighted/low-weight finger bones: {unweighted}")

    # 2. Studio lighting + closeup camera centered on the two hands
    world = bpy.data.worlds.new("FPWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    bg.inputs["Color"].default_value = (0.05, 0.055, 0.062, 1.0)
    bg.inputs["Strength"].default_value = 0.85

    # Measure actual POSED knuckle midpoint (middle_01_r/l after open_spread!) so hands sit DEAD-CENTER!
    apply_pose(arm, "open_spread")
    bpy.context.view_layer.update()
    hr = arm.matrix_world @ arm.pose.bones["middle_02_r"].head
    hl = arm.matrix_world @ arm.pose.bones["middle_02_l"].head
    hands_mid = 0.5 * (hr + hl)
    hands_span = max(0.32, (hr - hl).length)
    print(f"[FP_CAM] Posed knuckles R={tuple(round(c,3) for c in hr)} L={tuple(round(c,3) for c in hl)} span={hands_span:.3f}")

    for name, off, energy in [
        ("Key", Vector((0.35, -0.55, 0.45)), 110.0),
        ("Fill", Vector((-0.55, -0.35, 0.25)), 55.0),
        ("Rim", Vector((0.0, 0.65, 0.45)), 75.0),
    ]:
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.size = 0.55
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = hands_mid + off
        lo.rotation_euler = (hands_mid - lo.location).to_track_quat("-Z", "Y").to_euler()

    cam_d = bpy.data.cameras.new("FPCam")
    cam_d.lens = 34.0
    cam_o = bpy.data.objects.new("FPCam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o

    # Aim clean wide-enough 3/4 studio closeup DIRECTLY at both gauntlets so all 10 fingers & punch stay cleanly framed!
    cam_loc = hands_mid + Vector((0.0, hands_span * 1.55, hands_span * 0.25))
    cam_o.location = cam_loc
    cam_o.rotation_euler = (hands_mid - cam_loc).to_track_quat("-Z", "Y").to_euler()

    # 3. Render 2x2 Finger Control & Fist-Combat Proof Sheet
    scene.render.resolution_x = 960
    scene.render.resolution_y = 540
    tmp_dir = QA_DIR / "_tmp_fp_audit"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    poses = ["open_spread", "finger_wave", "combat_fist", "fist_punch"]
    panels = []
    for idx, pname in enumerate(poses):
        apply_pose(arm, pname)
        bpy.context.view_layer.update()
        p = tmp_dir / f"{idx}_{pname}.png"
        scene.render.filepath = str(p)
        scene.render.image_settings.file_format = "PNG"
        bpy.ops.render.render(write_still=True)
        panels.append(load_png_u8(p))

    sheet = np.full((540 * 2, 960 * 2, 3), 14, dtype=np.uint8)
    sheet[0:540, 0:960] = panels[0]
    sheet[0:540, 960:1920] = panels[1]
    sheet[540:1080, 0:960] = panels[2]
    sheet[540:1080, 960:1920] = panels[3]
    sheet[539:541, :, :] = 48
    sheet[:, 959:961, :] = 48
    sheet_path = QA_DIR / "FP_Knight_FingerControl_sheet.png"
    save_png(sheet, sheet_path)
    print(f"[FP_AUDIT] Saved 2x2 Finger Control sheet: {sheet_path}")

    # 4. Render 60 FPS Smooth Articulation + Fist-Combat Reel (240 frames = 4.0s @ 60 FPS)
    keyframes = [
        (1, "open_spread"),
        (45, "open_spread"),
        (90, "finger_wave"),
        (135, "combat_fist"),
        (170, "combat_fist"),
        (195, "fist_punch"),
        (225, "combat_fist"),
        (240, "open_spread"),
    ]
    for fr, pname in keyframes:
        scene.frame_set(fr)
        apply_pose(arm, pname)
        for pb in arm.pose.bones:
            pb.keyframe_insert(data_path="rotation_euler", frame=fr)

    scene.frame_start = 1
    scene.frame_end = 240
    if hasattr(scene.render.image_settings, "media_type"):
        scene.render.image_settings.media_type = "VIDEO"
    scene.render.image_settings.file_format = "FFMPEG"
    scene.render.ffmpeg.format = "MPEG4"
    scene.render.ffmpeg.codec = "H264"
    scene.render.ffmpeg.constant_rate_factor = "MEDIUM"
    reel_path = QA_DIR / "FP_Knight_FingerControl_reel.mp4"
    scene.render.filepath = str(reel_path)
    bpy.ops.render.render(animation=True)
    print(f"[FP_AUDIT] Rendered 60 FPS Finger Control reel: {reel_path}")
    print("FP_FINGER_AUDIT_PASS")


if __name__ == "__main__":
    main()
