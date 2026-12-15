#!/usr/bin/env python3
"""
Ashen Spire — Reusable Meshy High-to-Low Cycles Bake & Gate 1 Studio QA (Blender 5.2)
-------------------------------------------------------------------------------------
Transfers full 2M+ high-poly sculpted detail & textures onto a clean game-ready
low-poly mesh (e.g. Meshy Smart Low-Poly ~10k tris) without destroying silhouette,
color, or micro-surface detail:

  1. Co-normalizes High-Poly & Low-Poly with the exact same transform (Z=0, +Y front, target height)
  2. Bakes 2048x2048 maps via GPU Cycles (Selected-to-Active):
       - BaseColor (pure unlit EMIT transfer of High-Poly Meshy albedo)
       - Tangent-Space Normal (High-Poly geometry + High-Poly normal -> DirectX -Y for UE5, +Y copy for Blender)
       - Raytraced Ambient Occlusion (Cycles AO shader with metric crevice radius -> ARM.R)
       - Roughness (High-Poly roughness + subtle crevice roughness lift -> ARM.G)
       - Metallic (High-Poly metallic -> ARM.B)
  3. Runs a mechanical PBR Health Gate (fails flat AO, flat Normal, crushed Albedo, or chalk Roughness)
  4. Renders Blender Gate 1 visual verification sheets BEFORE UE5 ever opens:
       - <Name>_pbr_maps.png       (2x2: BaseColor | Baked AO | Baked Normal | Roughness)
       - <Name>_studio_blender.png (2x2: 3/4 Front-Right | Side | 3/4 Back-Left | Head/Spine Closeup)
  5. Exports clean 1:1 cm FBX for UE 5.8 Look-Dev Studio verification.

Usage:
  blender --background --python tools/blender/bake_meshy_golden.py -- \
    --high "ArtSource/Meshy/ash_hound_v1/.../model.fbx" \
    --low  "Meshy_AI_Spinefang_Wolf_20261204_generate_low_poly.fbx" \
    --name "AshHound_Golden" \
    --height-m 0.94 \
    --rot-z 180
"""

from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path

try:
    import bpy
    from mathutils import Euler, Matrix, Vector
except ImportError:
    bpy = None
    Euler = Matrix = Vector = None
import numpy as np
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO_ROOT = Path(_REPO)


def parse_args():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []
    p = argparse.ArgumentParser()
    p.add_argument("--high", required=True, help="High-poly textured Meshy FBX")
    p.add_argument("--low", default="auto", help="Low-poly UV'd FBX, or 'auto' to derive exact 0mm co-located low-poly from --high")
    p.add_argument("--auto-low-tris", type=int, default=18000, help="Target triangle count when --low auto")
    p.add_argument("--name", default="AshHound_Golden", help="Output asset base name")
    p.add_argument("--height-m", type=float, default=0.94, help="Target height in meters")
    p.add_argument("--rot-z", type=float, default=180.0, help="Z rotation in degrees so asset faces +Y")
    p.add_argument("--size", type=int, default=2048, help="Bake resolution (default 2048)")
    p.add_argument("--cage-extrusion", type=float, default=0.012, help="Bake cage extrusion in meters")
    p.add_argument("--max-ray-dist", type=float, default=0.035, help="Bake max ray distance in meters")
    p.add_argument("--ao-dist", type=float, default=0.16, help="Cycles AO metric crevice radius in meters")
    p.add_argument("--ao-samples", type=int, default=32, help="Cycles AO samples per ray")
    p.add_argument("--out-tex-dir", default=None)
    p.add_argument("--out-fbx", default=None)
    p.add_argument("--out-qa-dir", default=None)
    p.add_argument("--notch-b", action="store_true",
                   help="Run Notch B 60/30/10 post-bake pass (requires --material-class)")
    p.add_argument("--material-class", default=None,
                   help="Layer 1 material class from Config/LookDev/Floor1_ArtDirection_Presets.json (required when --notch-b is set)")
    args = p.parse_args(argv)
    if args.notch_b and not args.material_class:
        p.error("--notch-b requires --material-class (e.g. creature_tissue, woven_cloth, worn_leather, forged_steel)")
    return args


def configure_cycles_gpu(scene):
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons.get("cycles")
    device_used = "CPU"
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
                    device_used = f"{backend} ({gpu_devs[0].name})"
                    break
            except Exception:
                continue
    if device_used == "CPU":
        scene.cycles.device = "CPU"
    scene.cycles.use_denoising = False
    scene.render.bake.use_selected_to_active = True
    scene.render.bake.use_clear = True
    scene.render.bake.margin = 16
    scene.render.bake.margin_type = "EXTEND"
    print(f"[BAKE] Cycles device: {device_used}")


def import_single_mesh(filepath: Path, prefix: str) -> tuple[bpy.types.Object, list[bpy.types.Image]]:
    before_objs = set(bpy.data.objects)
    before_imgs = set(bpy.data.images)
    bpy.ops.import_scene.fbx(filepath=str(filepath))
    new_objs = [o for o in bpy.data.objects if o not in before_objs]
    new_imgs = [img for img in bpy.data.images if img not in before_imgs]

    meshes = [o for o in new_objs if o.type == "MESH"]
    for o in new_objs:
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    if not meshes:
        raise RuntimeError(f"No meshes in {filepath}")

    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = prefix
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return obj, new_imgs


def find_high_poly_textures(high_obj: bpy.types.Object, high_fbx: Path, new_imgs: list[bpy.types.Image]) -> dict[str, Path | bpy.types.Image | None]:
    """Locate original Meshy PBR maps either on disk next to FBX or inside imported material nodes."""
    found: dict[str, Path | bpy.types.Image | None] = {
        "albedo": None,
        "normal": None,
        "roughness": None,
        "metallic": None,
    }
    fbx_dir = high_fbx.parent
    pngs = sorted(fbx_dir.glob("*.png")) + sorted(fbx_dir.glob("*.jpg"))
    for p in pngs:
        ln = p.name.lower()
        if "_normal" in ln and found["normal"] is None:
            found["normal"] = p
        elif "_roughness" in ln and found["roughness"] is None:
            found["roughness"] = p
        elif "_metallic" in ln and found["metallic"] is None:
            found["metallic"] = p
        elif not any(k in ln for k in ("_normal", "_roughness", "_metallic", "_ao")) and found["albedo"] is None:
            found["albedo"] = p

    # Fallback to material shader nodes if sidecar PNGs weren't found
    if high_obj.data.materials and high_obj.data.materials[0] and high_obj.data.materials[0].use_nodes:
        nt = high_obj.data.materials[0].node_tree
        for n in nt.nodes:
            if n.type == "TEX_IMAGE" and n.image:
                iname = n.image.name.lower()
                if "rough" in iname and found["roughness"] is None:
                    found["roughness"] = n.image
                elif "metal" in iname and found["metallic"] is None:
                    found["metallic"] = n.image
                elif found["albedo"] is None:
                    found["albedo"] = n.image

    print("[BAKE] Source maps resolved:")
    for k, v in found.items():
        print(f"  {k:10s}: {v}")
    return found


def load_blender_image(src: Path | bpy.types.Image | None, colorspace: str) -> bpy.types.Image | None:
    if src is None:
        return None
    if isinstance(src, Path):
        img = bpy.data.images.load(str(src), check_existing=False)
    else:
        img = src
    img.colorspace_settings.name = colorspace
    return img


def make_bake_target_image(name: str, size: int, is_data: bool) -> bpy.types.Image:
    if name in bpy.data.images:
        bpy.data.images.remove(bpy.data.images[name])
    img = bpy.data.images.new(name=name, width=size, height=size, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "Non-Color" if is_data else "sRGB"
    return img


def attach_target_node(low_obj: bpy.types.Object, img: bpy.types.Image):
    mat = low_obj.data.materials[0]
    nt = mat.node_tree
    target_node = nt.nodes.get("BAKE_TARGET")
    if target_node is None:
        target_node = nt.nodes.new("ShaderNodeTexImage")
        target_node.name = "BAKE_TARGET"
    target_node.image = img
    for n in nt.nodes:
        n.select = False
    target_node.select = True
    nt.nodes.active = target_node


def set_high_emit_texture(high_obj: bpy.types.Object, img: bpy.types.Image | None, fallback_val: tuple[float, float, float]):
    mat = high_obj.data.materials[0]
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    emit = nt.nodes.new("ShaderNodeEmission")
    emit.inputs["Strength"].default_value = 1.0
    if img is not None:
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = img
        nt.links.new(tex.outputs["Color"], emit.inputs["Color"])
    else:
        emit.inputs["Color"].default_value = (*fallback_val, 1.0)
    nt.links.new(emit.outputs["Emission"], out.inputs["Surface"])


def set_high_emit_ao(high_obj: bpy.types.Object, ao_dist: float, ao_samples: int):
    mat = high_obj.data.materials[0]
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    emit = nt.nodes.new("ShaderNodeEmission")
    emit.inputs["Strength"].default_value = 1.0
    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = ao_samples
    ao.only_local = True
    ao.inputs["Distance"].default_value = ao_dist
    nt.links.new(ao.outputs["AO"], emit.inputs["Color"])
    nt.links.new(emit.outputs["Emission"], out.inputs["Surface"])


def set_high_normal_bsdf(high_obj: bpy.types.Object, normal_img: bpy.types.Image | None):
    mat = high_obj.data.materials[0]
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    if normal_img is not None:
        tex = nt.nodes.new("ShaderNodeTexImage")
        tex.image = normal_img
        nmap = nt.nodes.new("ShaderNodeNormalMap")
        nmap.inputs["Strength"].default_value = 1.0
        nt.links.new(tex.outputs["Color"], nmap.inputs["Color"])
        nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])


def run_bake(high_obj: bpy.types.Object, low_obj: bpy.types.Object, bake_type: str, samples: int, cage_extrusion: float, max_ray_dist: float, normal_g: str = "POS_Y"):
    scene = bpy.context.scene
    scene.cycles.samples = samples
    scene.render.bake.use_selected_to_active = True
    scene.render.bake.cage_extrusion = cage_extrusion
    scene.render.bake.max_ray_distance = max_ray_dist
    if bake_type == "NORMAL":
        scene.render.bake.normal_space = "TANGENT"
        scene.render.bake.normal_r = "POS_X"
        scene.render.bake.normal_g = normal_g
        scene.render.bake.normal_b = "POS_Z"

    bpy.ops.object.select_all(action="DESELECT")
    high_obj.hide_render = False
    high_obj.hide_viewport = False
    low_obj.hide_render = False
    low_obj.hide_viewport = False
    high_obj.select_set(True)
    low_obj.select_set(True)
    bpy.context.view_layer.objects.active = low_obj
    bpy.ops.object.bake(type=bake_type)


def image_to_numpy_u8(img: bpy.types.Image) -> np.ndarray:
    w, h = img.size[0], img.size[1]
    buf = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(buf)
    arr = buf.reshape((h, w, 4))[::-1, :, :3]  # Flip Y for standard PNG top-down
    return np.clip(np.round(arr * 255.0), 0, 255).astype(np.uint8)


def save_blender_img_direct(img: bpy.types.Image, path: Path):
    path.parent.mkdir(parents=True, exist_ok=True)
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()


def save_png(arr_u8: np.ndarray, path: Path):
    """Write exact raw 8-bit RGB/gray bytes to PNG via Non-Color buffer (zero gamma shift)."""
    path.parent.mkdir(parents=True, exist_ok=True)
    if arr_u8.ndim == 2:
        arr_rgb = np.stack([arr_u8, arr_u8, arr_u8], axis=-1)
    else:
        arr_rgb = arr_u8[..., :3]
    h, w, _ = arr_rgb.shape
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[..., :3] = arr_rgb[::-1, :, :].astype(np.float32) / 255.0
    img = bpy.data.images.new(name="_tmp_save_png", width=w, height=h, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "Non-Color"
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = str(path)
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def load_png_u8(path: Path) -> np.ndarray:
    """Read exact raw 8-bit PNG bytes via Non-Color buffer (zero gamma shift)."""
    img = bpy.data.images.load(str(path), check_existing=False)
    img.colorspace_settings.name = "Non-Color"
    arr = image_to_numpy_u8(img)
    bpy.data.images.remove(img)
    return arr


def resize_nn_or_box(arr_u8: np.ndarray, out_h: int, out_w: int) -> np.ndarray:
    if arr_u8.ndim == 2:
        arr_u8 = np.stack([arr_u8, arr_u8, arr_u8], axis=-1)
    h, w, c = arr_u8.shape
    if h == out_h and w == out_w:
        return arr_u8
    ys = np.linspace(0, h - 1, out_h).astype(np.int32)
    xs = np.linspace(0, w - 1, out_w).astype(np.int32)
    return arr_u8[np.ix_(ys, xs)]


def setup_preview_material(low_obj: bpy.types.Object, mat_name: str, d_path: Path, n_gl_path: Path, arm_path: Path):
    mat = bpy.data.materials.new(name=mat_name)
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    # BaseColor * AO crevice subtle grounding (matches UE5 M_AshenCharacter CreviceDarken=0.22)
    tex_d = nt.nodes.new("ShaderNodeTexImage")
    tex_d.image = bpy.data.images.load(str(d_path), check_existing=False)
    tex_d.image.colorspace_settings.name = "sRGB"

    tex_arm = nt.nodes.new("ShaderNodeTexImage")
    tex_arm.image = bpy.data.images.load(str(arm_path), check_existing=False)
    tex_arm.image.colorspace_settings.name = "Non-Color"
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex_arm.outputs["Color"], sep.inputs["Color"])

    # Mix BaseColor with BaseColor*AO at factor 0.25 for realistic crevice darkening
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs["Factor"].default_value = 0.28
    nt.links.new(tex_d.outputs["Color"], mix_ao.inputs["A"])
    nt.links.new(sep.outputs["Red"], mix_ao.inputs["B"])
    nt.links.new(mix_ao.outputs["Result"], bsdf.inputs["Base Color"])

    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

    tex_n = nt.nodes.new("ShaderNodeTexImage")
    tex_n.image = bpy.data.images.load(str(n_gl_path), check_existing=False)
    tex_n.image.colorspace_settings.name = "Non-Color"
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nmap.inputs["Strength"].default_value = 1.0
    nt.links.new(tex_n.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    low_obj.data.materials.clear()
    low_obj.data.materials.append(mat)


def render_studio_sheet(low_obj: bpy.types.Object, out_path: Path, title_prefix: str):
    """Render a neutral 4-view dark-grey studio turntable (matching Meshy viewer lighting) via Cycles GPU."""
    scene = bpy.context.scene
    scene.render.resolution_x = 960
    scene.render.resolution_y = 540
    scene.render.resolution_percentage = 100
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.view_settings.view_transform = "AgX"
    scene.view_settings.look = "AgX - Base Contrast"
    scene.view_settings.exposure = 0.0

    # Neutral dark-grey studio world (matches Meshy's clean backdrop)
    world = bpy.data.worlds.new("StudioWorld")
    scene.world = world
    world.use_nodes = True
    wnt = world.node_tree
    bg = wnt.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.045, 0.047, 0.052, 1.0)
        bg.inputs["Strength"].default_value = 0.75

    # Matte neutral studio floor disk
    bpy.ops.mesh.primitive_cylinder_add(vertices=64, radius=4.0, depth=0.04, location=(0.0, 0.0, -0.02))
    floor = bpy.context.active_object
    fmat = bpy.data.materials.new("StudioFloor")
    fmat.use_nodes = True
    fbsdf = fmat.node_tree.nodes.get("Principled BSDF")
    fbsdf.inputs["Base Color"].default_value = (0.06, 0.062, 0.068, 1.0)
    fbsdf.inputs["Roughness"].default_value = 0.88
    floor.data.materials.append(fmat)

    # Neutral white 3-point studio lighting (zero color cast!)
    def add_area(name, loc, rot_deg, energy, size_x, size_y, color=(1.0, 1.0, 1.0)):
        ldata = bpy.data.lights.new(name=name, type="AREA")
        ldata.energy = energy
        ldata.shape = "RECTANGLE"
        ldata.size = size_x
        ldata.size_y = size_y
        ldata.color = color
        lobj = bpy.data.objects.new(name, ldata)
        scene.collection.objects.link(lobj)
        lobj.location = loc
        lobj.rotation_euler = Euler([math.radians(a) for a in rot_deg], "XYZ")
        return lobj

    add_area("KeyLight", (2.4, 2.2, 2.5), (52, 0, 132), 260.0, 1.8, 1.8, (1.0, 0.99, 0.98))
    add_area("FillLight", (-2.6, 1.4, 1.8), (62, 0, -118), 110.0, 2.4, 2.0, (0.96, 0.98, 1.0))
    add_area("RimLight", (-0.6, -2.5, 2.2), (58, 0, -14), 160.0, 2.0, 1.2, (0.98, 0.99, 1.0))

    cam_data = bpy.data.cameras.new("StudioCam")
    cam_data.lens = 50.0
    cam_obj = bpy.data.objects.new("StudioCam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj

    bbox = [low_obj.matrix_world @ Vector(b) for b in low_obj.bound_box]
    bmin = Vector((min(v.x for v in bbox), min(v.y for v in bbox), min(v.z for v in bbox)))
    bmax = Vector((max(v.x for v in bbox), max(v.y for v in bbox), max(v.z for v in bbox)))
    center = 0.5 * (bmin + bmax)
    max_dim = max(bmax.x - bmin.x, bmax.y - bmin.y, bmax.z - bmin.z)

    def aim_cam(loc, target, lens=50.0):
        cam_data.lens = lens
        cam_obj.location = Vector(loc)
        direction = Vector(target) - cam_obj.location
        cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    # 4 views: 3/4 Front-Right (matches Meshy viewer angle!), Side, 3/4 Back-Left, Head/Detail Closeup
    dims = bmax - bmin
    is_tall_biped = dims.z >= dims.y * 1.15
    if is_tall_biped:
        head_target = Vector((center.x, center.y + dims.y * 0.10, bmin.z + dims.z * 0.80))
        views = [
            (
                "3/4 Front-Right (Matches Meshy View)",
                (center.x + max_dim * 0.65, center.y + max_dim * 1.25, center.z + max_dim * 0.10),
                center,
                52.0,
            ),
            (
                "Front Head-On (Matches Meshy A-Pose)",
                (center.x, center.y + max_dim * 1.40, center.z + max_dim * 0.04),
                center,
                52.0,
            ),
            (
                "3/4 Back-Left",
                (center.x - max_dim * 0.85, center.y - max_dim * 1.15, center.z + max_dim * 0.16),
                center,
                52.0,
            ),
            (
                "Head, Horns & Upper Chest Closeup",
                (head_target.x + max_dim * 0.18, head_target.y + max_dim * 0.56, head_target.z + max_dim * 0.04),
                head_target,
                65.0,
            ),
        ]
    else:
        head_target = Vector((0.0, bmax.y * 0.58, bmax.z * 0.72))
        views = [
            (
                "3/4 Front-Right (Matches Meshy View)",
                (center.x + max_dim * 1.15, center.y + max_dim * 0.78, center.z + max_dim * 0.28),
                center,
                52.0,
            ),
            (
                "Right Side Profile",
                (center.x + max_dim * 1.38, center.y, center.z + max_dim * 0.08),
                center,
                52.0,
            ),
            (
                "3/4 Back-Left",
                (center.x - max_dim * 1.12, center.y - max_dim * 0.85, center.z + max_dim * 0.34),
                center,
                52.0,
            ),
            (
                "Head, Mane & Dorsal Spines Closeup",
                (head_target.x + max_dim * 0.58, head_target.y + max_dim * 0.42, head_target.z + max_dim * 0.14),
                head_target,
                65.0,
            ),
        ]

    tmp_dir = out_path.parent / "_tmp_studio"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    panels = []
    for i, (label, loc, tgt, lens) in enumerate(views):
        aim_cam(loc, tgt, lens)
        p_file = tmp_dir / f"v_{i}.png"
        scene.render.filepath = str(p_file)
        scene.render.image_settings.file_format = "PNG"
        bpy.ops.render.render(write_still=True)
        panels.append(load_png_u8(p_file))

    sheet = np.full((540 * 2, 960 * 2, 3), 12, dtype=np.uint8)
    sheet[0:540, 0:960] = panels[0]
    sheet[0:540, 960:1920] = panels[1]
    sheet[540:1080, 0:960] = panels[2]
    sheet[540:1080, 960:1920] = panels[3]
    # Crisp 2px neutral divider lines between the 4 studio angles
    sheet[539:541, :, :] = 40
    sheet[:, 959:961, :] = 40
    save_png(sheet, out_path)
    print(f"[QA] Rendered Blender studio sheet: {out_path}")


def save_pbr_map_sheet(d_u8: np.ndarray, ao_u8: np.ndarray, n_u8: np.ndarray, r_u8: np.ndarray, out_path: Path):
    sz = 768
    sheet = np.full((sz * 2, sz * 2, 3), 12, dtype=np.uint8)
    sheet[0:sz, 0:sz] = resize_nn_or_box(d_u8, sz, sz)
    sheet[0:sz, sz:sz * 2] = resize_nn_or_box(ao_u8, sz, sz)
    sheet[sz:sz * 2, 0:sz] = resize_nn_or_box(n_u8, sz, sz)
    sheet[sz:sz * 2, sz:sz * 2] = resize_nn_or_box(r_u8, sz, sz)
    sheet[sz - 1 : sz + 1, :, :] = 45
    sheet[:, sz - 1 : sz + 1, :] = 45
    save_png(sheet, out_path)
    print(f"[QA] Saved 4-channel PBR map sheet: {out_path}")


def export_ue5_static_fbx(low_obj: bpy.types.Object, out_fbx: Path):
    """Export 1:1 cm FBX (Z=0, +Y front, smooth normals, clean UV0) for UE 5.8 Look-Dev Studio."""
    out_fbx.parent.mkdir(parents=True, exist_ok=True)
    # Keep only low_obj for clean export
    for o in list(bpy.data.objects):
        if o != low_obj:
            bpy.data.objects.remove(o, do_unlink=True)

    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01
    # Scale mesh data 100x to exact cm
    low_obj.data.transform(Matrix.Diagonal((100.0, 100.0, 100.0, 1.0)))
    low_obj.data.update()
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    bpy.ops.object.select_all(action="DESELECT")
    low_obj.select_set(True)
    bpy.context.view_layer.objects.active = low_obj
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_tspace=True,
        bake_anim=False,
        path_mode="STRIP",
    )
    print(f"[EXPORT] Exported 1:1 cm FBX: {out_fbx}")


def build_colocated_low_poly(high_obj: bpy.types.Object, name: str, target_tris: int) -> bpy.types.Object:
    """Derive a clean, 0.0mm co-located game low-poly directly from the 2M+ High-Poly sculpt."""
    low_mesh = high_obj.data.copy()
    low_obj = bpy.data.objects.new(name, low_mesh)
    bpy.context.scene.collection.objects.link(low_obj)

    bpy.ops.object.select_all(action="DESELECT")
    low_obj.select_set(True)
    bpy.context.view_layer.objects.active = low_obj

    raw_tris = len(low_obj.data.polygons)
    if raw_tris > target_tris:
        ratio = max(0.002, float(target_tris) / float(raw_tris))
        dec = low_obj.modifiers.new("DecimateLow", "DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = ratio
        dec.delimit = {"UV"}
        dec.use_collapse_triangulate = True
        bpy.ops.object.modifier_apply(modifier=dec.name)

    # Remove tiny disconnected floating specks (<1% verts)
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(low_obj.data)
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
        to_del = [v for isl in islands[1:] if len(isl) < max(60, int(main_n * 0.01)) for v in isl]
        if to_del:
            bmesh.ops.delete(bm, geom=to_del, context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(low_obj.data)
    bm.free()
    low_obj.data.update()

    # Keep Meshy's continuous non-overlapping UV charts (preserved by delimit={'UV'}) for maximum texel density!
    # Only fall back to Smart UV if the source mesh has no UV layer at all.
    if not low_obj.data.uv_layers:
        low_obj.data.uv_layers.new(name="UVMap")
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.005, correct_aspect=True, scale_to_bounds=True)
        bpy.ops.object.mode_set(mode="OBJECT")
        uv_note = "fresh Smart UV (source had no UVs)"
    else:
        uv_note = f"preserved continuous UV charts ({low_obj.data.uv_layers[0].name})"

    print(f"[AUTO-LOW] Built co-located low-poly: {raw_tris:,} -> {len(low_obj.data.polygons):,} tris ({uv_note})")
    return low_obj


def main():
    args = parse_args()
    high_path = Path(args.high)
    if not high_path.is_absolute():
        high_path = REPO_ROOT / high_path
    use_auto_low = (args.low.lower() == "auto")
    low_path = None
    if not use_auto_low:
        low_path = Path(args.low)
        if not low_path.is_absolute():
            low_path = REPO_ROOT / low_path

    tex_dir = Path(args.out_tex_dir) if args.out_tex_dir else (REPO_ROOT / "ArtSource" / "Textures" / "Golden" / args.name)
    qa_dir = Path(args.out_qa_dir) if args.out_qa_dir else (REPO_ROOT / "ArtSource" / "QA")
    out_fbx = Path(args.out_fbx) if args.out_fbx else (REPO_ROOT / "ArtSource" / "Exports" / f"SM_{args.name}.fbx")

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    configure_cycles_gpu(scene)

    high_obj, high_imgs = import_single_mesh(high_path, f"{args.name}_HIGH")

    # Normalize High-Poly first (Z=0, +Y front, target height)
    rot_mat = Euler((0.0, 0.0, math.radians(args.rot_z)), "XYZ").to_matrix().to_4x4()
    high_obj.data.transform(rot_mat)
    h_verts = [high_obj.matrix_world @ Vector(b) for b in high_obj.bound_box]
    min_x = min(v.x for v in h_verts); max_x = max(v.x for v in h_verts)
    min_y = min(v.y for v in h_verts); max_y = max(v.y for v in h_verts)
    min_z = min(v.z for v in h_verts); max_z = max(v.z for v in h_verts)
    cur_h = max(1e-5, max_z - min_z)
    sf = args.height_m / cur_h
    cx = 0.5 * (min_x + max_x)
    cy = 0.5 * (min_y + max_y)
    norm_mat = Matrix.Diagonal((sf, sf, sf, 1.0)) @ Matrix.Translation(Vector((-cx, -cy, -min_z)))
    high_obj.data.transform(norm_mat)
    high_obj.data.update()

    if use_auto_low:
        low_obj = build_colocated_low_poly(high_obj, f"SM_{args.name}", args.auto_low_tris)
    else:
        low_obj, _ = import_single_mesh(low_path, f"SM_{args.name}")
        low_obj.data.transform(rot_mat)
        low_obj.data.transform(norm_mat)
        low_obj.data.update()

    # Smooth shading on both meshes for clean tangent-space normal projection
    high_obj.data.polygons.foreach_set("use_smooth", [True] * len(high_obj.data.polygons))
    low_obj.data.polygons.foreach_set("use_smooth", [True] * len(low_obj.data.polygons))
    high_obj.data.update()
    low_obj.data.update()

    print(
        f"[ALIGN] High={len(high_obj.data.polygons):,} tris dims={[round(d,3) for d in high_obj.dimensions]} | "
        f"Low={len(low_obj.data.polygons):,} tris dims={[round(d,3) for d in low_obj.dimensions]}"
    )

    src_maps = find_high_poly_textures(high_obj, high_path, high_imgs)
    img_albedo = load_blender_image(src_maps["albedo"], "sRGB")
    img_normal = load_blender_image(src_maps["normal"], "Non-Color")
    img_rough = load_blender_image(src_maps["roughness"], "Non-Color")
    img_metal = load_blender_image(src_maps["metallic"], "Non-Color")

    # Ensure High & Low each have a single dedicated node material for baking
    hmat = bpy.data.materials.new("HighBakeMat")
    hmat.use_nodes = True
    high_obj.data.materials.clear()
    high_obj.data.materials.append(hmat)

    lmat = bpy.data.materials.new(f"MI_Ashen_{args.name}")
    lmat.use_nodes = True
    low_obj.data.materials.clear()
    low_obj.data.materials.append(lmat)

    sz = args.size

    # Bake a 1-sample binary Hit Mask (pure white EMIT on High-Poly) to measure exact ray miss %
    print("[BAKE 0/5] Measuring High->Low Ray Hit Coverage...")
    t_mask = make_bake_target_image("Bake_HitMask", sz, is_data=True)
    attach_target_node(low_obj, t_mask)
    set_high_emit_texture(high_obj, None, (1.0, 1.0, 1.0))
    # Clear to 0.5 sentinel on unused UV gutter? Instead, bake with margin=0 on a copy:
    # Even simpler: check rough_raw==0 inside valid UV coverage (where AO or Normal != neutral background)
    run_bake(high_obj, low_obj, "EMIT", samples=1, cage_extrusion=args.cage_extrusion, max_ray_dist=args.max_ray_dist)
    hit_u8 = image_to_numpy_u8(t_mask)[..., 0]

    # 1. Bake Untainted Albedo (pure unlit EMIT from High-Poly texture)
    d_path = tex_dir / f"T_Ashen_{args.name}_D.png"
    n_dx_path = tex_dir / f"T_Ashen_{args.name}_N.png"
    n_gl_path = tex_dir / f"T_Ashen_{args.name}_N_GL_preview.png"
    arm_path = tex_dir / f"T_Ashen_{args.name}_ARM.png"

    print("[BAKE 1/5] Baking BaseColor (EMIT)...")
    t_albedo = make_bake_target_image("Bake_Albedo", sz, is_data=False)
    attach_target_node(low_obj, t_albedo)
    set_high_emit_texture(high_obj, img_albedo, (0.5, 0.5, 0.5))
    run_bake(high_obj, low_obj, "EMIT", samples=4, cage_extrusion=args.cage_extrusion, max_ray_dist=args.max_ray_dist)
    save_blender_img_direct(t_albedo, d_path)
    d_u8 = load_png_u8(d_path)

    # 2. Bake High-to-Low Tangent Normal (DirectX -Y for UE 5.8)
    print("[BAKE 2/5] Baking Tangent-Space Normal (DirectX -Y)...")
    t_norm = make_bake_target_image("Bake_Normal_DX", sz, is_data=True)
    attach_target_node(low_obj, t_norm)
    set_high_normal_bsdf(high_obj, img_normal)
    run_bake(
        high_obj, low_obj, "NORMAL", samples=4,
        cage_extrusion=args.cage_extrusion, max_ray_dist=args.max_ray_dist, normal_g="NEG_Y",
    )
    save_blender_img_direct(t_norm, n_dx_path)
    n_dx_u8 = load_png_u8(n_dx_path)
    # Create OpenGL +Y copy strictly for Blender preview verification
    n_gl_u8 = n_dx_u8.copy()
    n_gl_u8[..., 1] = 255 - n_gl_u8[..., 1]
    save_png(n_gl_u8, n_gl_path)

    # 3. Bake True Raytraced Cycles AO (metric crevice radius on 2.3M High-Poly)
    print(f"[BAKE 3/5] Baking Cycles Ambient Occlusion (dist={args.ao_dist}m, samples={args.ao_samples})...")
    t_ao = make_bake_target_image("Bake_AO", sz, is_data=True)
    attach_target_node(low_obj, t_ao)
    set_high_emit_ao(high_obj, args.ao_dist, args.ao_samples)
    run_bake(high_obj, low_obj, "EMIT", samples=16, cage_extrusion=args.cage_extrusion, max_ray_dist=args.max_ray_dist)
    ao_u8 = image_to_numpy_u8(t_ao)[..., 0]

    # 4. Bake Roughness (EMIT from High-Poly roughness)
    print("[BAKE 4/5] Baking Roughness...")
    t_rough = make_bake_target_image("Bake_Roughness", sz, is_data=True)
    attach_target_node(low_obj, t_rough)
    set_high_emit_texture(high_obj, img_rough, (0.65, 0.65, 0.65))
    run_bake(high_obj, low_obj, "EMIT", samples=4, cage_extrusion=args.cage_extrusion, max_ray_dist=args.max_ray_dist)
    r_raw = image_to_numpy_u8(t_rough)[..., 0].astype(np.float32) / 255.0

    # Subtle physically-grounded crevice roughness modulation (deep crevices slightly rougher, exposed bone/tips slightly crisper)
    ao_f = ao_u8.astype(np.float32) / 255.0
    r_mod = np.clip(r_raw + (1.0 - ao_f) * 0.14 - np.clip(ao_f - 0.85, 0.0, 0.15) * 0.35, 0.20, 0.94)
    r_u8 = np.clip(np.round(r_mod * 255.0), 0, 255).astype(np.uint8)

    # 5. Bake Metallic (EMIT from High-Poly metallic)
    print("[BAKE 5/5] Baking Metallic...")
    t_metal = make_bake_target_image("Bake_Metallic", sz, is_data=True)
    attach_target_node(low_obj, t_metal)
    set_high_emit_texture(high_obj, img_metal, (0.0, 0.0, 0.0))
    run_bake(high_obj, low_obj, "EMIT", samples=4, cage_extrusion=args.cage_extrusion, max_ray_dist=args.max_ray_dist)
    m_u8 = image_to_numpy_u8(t_metal)[..., 0]

    # Pack UE5 ARM (R=AO, G=Roughness, B=Metallic)
    arm_u8 = np.stack([ao_u8, r_u8, m_u8], axis=-1)

    # Compute valid UV ray-hit coverage BEFORE optional Notch B post-bake pass
    valid = hit_u8 > 128
    valid_pct = float(valid.mean() * 100.0)
    n_non_bg = (np.abs(n_dx_u8[..., 0].astype(np.int32) - 128) + np.abs(n_dx_u8[..., 1].astype(np.int32) - 128) + np.abs(n_dx_u8[..., 2].astype(np.int32) - 255)) > 3
    uv_covered = valid | n_non_bg
    ray_miss_pct = float(((~valid) & uv_covered).sum() / max(1, uv_covered.sum()) * 100.0)

    # Load Layer 1 anchors (shared with tools/pipeline/pack_pbr.py)
    pipeline_dir = str(REPO_ROOT / "tools" / "pipeline")
    if pipeline_dir not in sys.path:
        sys.path.insert(0, pipeline_dir)
    import pack_pbr as _pack_pbr

    notch_b_stats = None
    mat_class = args.material_class
    layer1_anchors = _pack_pbr.load_layer1_anchors()
    if args.notch_b:
        if not mat_class:
            raise ValueError("--notch-b requires --material-class (fail loud; no silent fallback)")
        if mat_class not in layer1_anchors:
            raise ValueError(
                f"Unknown --material-class '{mat_class}'. Valid Layer 1 classes: {sorted(layer1_anchors.keys())}"
            )
        preset_key = mat_class if mat_class in _pack_pbr.PRESETS else "raw"
        nb_cfg = _pack_pbr.resolve_preset_config(preset_key, material_class=mat_class)
        print(f"[NOTCH-B] Running post-bake pass (preset={preset_key}, material_class={nb_cfg.get('material_class')})...")
        d_f, n_f, ao_f2, r_f2, m_f2, notch_b_stats = _pack_pbr.apply_notch_b_maps(
            d_u8.astype(np.float32) / 255.0,
            n_dx_u8.astype(np.float32) / 255.0,
            ao_u8.astype(np.float32) / 255.0,
            r_u8.astype(np.float32) / 255.0,
            m_u8.astype(np.float32) / 255.0,
            nb_cfg,
            valid_mask=valid,
            has_metal_input=True,
            style="notch_b",
        )
        d_u8 = np.clip(np.round(d_f * 255.0), 0, 255).astype(np.uint8)
        n_dx_u8 = np.clip(np.round(n_f * 255.0), 0, 255).astype(np.uint8)
        ao_u8 = np.clip(np.round(ao_f2 * 255.0), 0, 255).astype(np.uint8)
        r_u8 = np.clip(np.round(r_f2 * 255.0), 0, 255).astype(np.uint8)
        m_u8 = np.clip(np.round(m_f2 * 255.0), 0, 255).astype(np.uint8)
        arm_u8 = np.stack([ao_u8, r_u8, m_u8], axis=-1)

        save_png(d_u8, d_path)
        save_png(n_dx_u8, n_dx_path)
        n_gl_u8 = n_dx_u8.copy()
        n_gl_u8[..., 1] = 255 - n_gl_u8[..., 1]
        save_png(n_gl_u8, n_gl_path)

    save_png(arm_u8, arm_path)

    # Mechanical PBR Health Gate (computed strictly over valid baked texels!)
    ao_v = ao_u8[valid] if valid.any() else ao_u8.ravel()
    r_v = r_u8[valid] if valid.any() else r_u8.ravel()
    m_v = m_u8[valid] if valid.any() else m_u8.ravel()
    d_v = d_u8[valid] if valid.any() else d_u8.reshape(-1, 3)
    n_v = n_dx_u8[valid] if valid.any() else n_dx_u8.reshape(-1, 3)

    ao_mean = float(ao_v.mean())
    ao_std = float(ao_v.std())
    ao_p05 = float(np.percentile(ao_v, 5))
    n_xy_std = float(np.sqrt(n_v[..., 0].astype(np.float32).var() + n_v[..., 1].astype(np.float32).var()))
    r_mean = float(r_v.mean() / 255.0)
    r_std = float(r_v.std() / 255.0)
    d_mean = float(d_v.mean() / 255.0)
    m_max = int(m_v.max())

    if mat_class and mat_class in layer1_anchors:
        anchor = layer1_anchors[mat_class]
        r_band_min = float(anchor["roughness_min"])
        r_band_max = float(anchor["roughness_max"])
        is_non_metal = float(anchor.get("metallic_max", 1.0)) <= 0.01
    else:
        r_band_min, r_band_max = 0.25, 0.85
        is_non_metal = False

    checks = {
        "ray_miss_under_1pct": ray_miss_pct < 1.0 and valid_pct > 25.0,
        "ao_not_flat": ao_std >= 12.0 and ao_p05 < 180.0,
        "normal_has_highpoly_detail": n_xy_std >= 18.0,
        "normal_not_noisy": n_xy_std <= 42.0,
        "roughness_in_class_band": r_band_min <= r_mean <= r_band_max and r_std >= 0.03,
        "albedo_not_crushed": d_mean >= 0.12,
    }
    if is_non_metal:
        checks["non_metal_no_stray_metallic"] = (m_max <= 16)
    all_pass = all(checks.values())

    report = {
        "asset_name": args.name,
        "notch_b_enabled": bool(args.notch_b),
        "material_class": mat_class,
        "roughness_band": [r_band_min, r_band_max],
        "high_tris": len(high_obj.data.polygons),
        "low_tris": len(low_obj.data.polygons),
        "low_verts": len(low_obj.data.vertices),
        "dims_m": [round(d, 4) for d in low_obj.dimensions],
        "pbr_stats": {
            "uv_valid_pct": round(valid_pct, 2),
            "ray_miss_pct": round(ray_miss_pct, 3),
            "albedo_mean": round(d_mean, 4),
            "ao_mean": round(ao_mean, 2),
            "ao_std": round(ao_std, 2),
            "ao_p05": round(ao_p05, 2),
            "normal_xy_std": round(n_xy_std, 2),
            "roughness_mean": round(r_mean, 4),
            "roughness_std": round(r_std, 4),
            "metallic_max": m_max,
        },
        "notch_b_stats": notch_b_stats,
        "checks": checks,
        "gate_pass": all_pass,
        "outputs": {
            "albedo": str(d_path),
            "normal_dx": str(n_dx_path),
            "arm": str(arm_path),
            "fbx": str(out_fbx),
        },
    }
    qa_json = qa_dir / f"{args.name}_bake_qa.json"
    qa_dir.mkdir(parents=True, exist_ok=True)
    qa_json.write_text(json.dumps(report, indent=2), encoding="utf-8")

    print(f"[PBR GATE] PASS={all_pass} | HitUV={valid_pct:.1f}% RayMiss={ray_miss_pct:.2f}% | AO mean={ao_mean:.1f} std={ao_std:.1f} p05={ao_p05:.1f} | N_xy_std={n_xy_std:.1f} | Rough mean={r_mean:.3f} std={r_std:.3f} | Albedo mean={d_mean:.3f}")
    if not all_pass:
        print(f"[PBR GATE] FAILED CHECKS: {[k for k, v in checks.items() if not v]}")

    # Save 2x2 PBR channel sheet
    save_pbr_map_sheet(d_u8, ao_u8, n_dx_u8, r_u8, qa_dir / f"{args.name}_pbr_maps.png")

    # Hide High-Poly completely and render Low-Poly in Neutral Studio (Gate 1!)
    high_obj.hide_render = True
    high_obj.hide_viewport = True
    setup_preview_material(low_obj, f"MI_Ashen_{args.name}", d_path, n_gl_path, arm_path)
    render_studio_sheet(low_obj, qa_dir / f"{args.name}_studio_blender.png", f"{args.name} ({len(low_obj.data.polygons):,} tris)")

    # Export clean 1:1 cm FBX for UE 5.8
    export_ue5_static_fbx(low_obj, out_fbx)
    print(f"GOLDEN_BAKE_DONE gate_pass={all_pass}")


if __name__ == "__main__":
    main()
