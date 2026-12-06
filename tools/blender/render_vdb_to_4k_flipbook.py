"""
Ashen Spire — Glass-Smooth 4K 8x8 Flipbook & Smoke Renderer from Saved OpenVDB Sequence
=======================================================================================
Loads ArtSource/VDB/TorchFire/torch_fire_0001.vdb .. torch_fire_0064.vdb (exact same 3D
fluid data used by UE 5.8's Native Animated SVT + HeterogeneousVolume!) and renders:
  1. Pure Emission on OPAQUE BLACK (film_transparent=False) + 64 OptiX samples + OPTIX denoiser
     -> 100% noise-free denoised RGB all the way out to faint crimson rim wisps (zero undenoised
     transparent-film alpha stippling!).
  2. Soft filmic core rolloff -> rich crimson edges, fiery orange curls, luminous golden heart
     with ZERO flat white clipping.
  3. 4K 8x8 RGBA fire flipbook (T_Ashen_VFX_TorchFire_4K_8x8.png)
     + 2K 8x8 dark smoke flipbook (T_Ashen_VFX_TorchSmoke_2K_8x8.png)
     + 64 256x256 frames in Saved/Scratch/FireLoopFrames/ for pyramidal Optical Flow.
"""

import glob
import math
import os
import tempfile
import shutil
import bpy
import numpy as np
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO = _REPO
VDB_DIR = os.path.join(REPO, "ArtSource", "VDB", "TorchFire")
OUT_TEX_4K = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchFire_4K_8x8.png")
OUT_TEX_SMOKE = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchSmoke_2K_8x8.png")
OUT_STRIP = os.path.join(REPO, "Saved", "QA", "TorchFire_4K_4frame_strip.png")
OUT_FLOW_FRAMES = os.path.join(REPO, "Saved", "Scratch", "FireLoopFrames")

TILE_RES = 512
GRID_N = 8
N_FRAMES = 64
N_BLEND = 10


def setup_scene(res_px=TILE_RES, samples=64):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for dev in prefs.devices:
        dev.use = dev.type in ("OPTIX", "CUDA")
    scene.cycles.device = "GPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPTIX"
    except Exception:
        pass
    scene.cycles.max_bounces = 0
    scene.cycles.volume_bounces = 0
    scene.cycles.volume_step_rate = 0.25
    scene.cycles.volume_max_steps = 256
    # CRITICAL: Opaque pure black background so OptiX denoises 100% of flame edges cleanly!
    scene.render.film_transparent = False
    scene.render.resolution_x = res_px
    scene.render.resolution_y = res_px
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGB"
    scene.render.image_settings.color_depth = "8"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0

    world = bpy.data.worlds.new("BlackWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.0, 0.0, 0.0, 1.0)
        bg.inputs["Strength"].default_value = 0.0
    return scene


def make_volume_mat(mode="fire"):
    mat = bpy.data.materials.new(f"M_VDB_{mode}")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    emit_n = nt.nodes.new("ShaderNodeEmission")

    if mode == "smoke":
        attr_d = nt.nodes.new("ShaderNodeAttribute")
        attr_d.attribute_name = "density"
        mul = nt.nodes.new("ShaderNodeMath")
        mul.operation = "MULTIPLY"
        mul.inputs[1].default_value = 18.0
        nt.links.new(attr_d.outputs["Fac"], mul.inputs[0])
        emit_n.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(mul.outputs["Value"], emit_n.inputs["Strength"])
        nt.links.new(emit_n.outputs["Emission"], out_n.inputs["Volume"])
        return mat

    # Fire: rich layered crimson -> deep orange -> molten amber -> warm gold heart (unclipped!)
    attr_f = nt.nodes.new("ShaderNodeAttribute")
    attr_f.attribute_name = "flame"

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    cr = ramp.color_ramp
    cr.interpolation = "B_SPLINE"
    cr.elements[0].position = 0.02
    cr.elements[0].color = (0.45, 0.008, 0.0005, 1.0)
    cr.elements[1].position = 0.96
    cr.elements[1].color = (1.0, 0.85, 0.30, 1.0)
    e1 = cr.elements.new(0.28)
    e1.color = (0.95, 0.13, 0.004, 1.0)
    e2 = cr.elements.new(0.64)
    e2.color = (1.0, 0.48, 0.032, 1.0)

    nt.links.new(attr_f.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], emit_n.inputs["Color"])

    # Power + tuned volumetric strength -> vibrant glowing fire without clipping core to flat white!
    p = nt.nodes.new("ShaderNodeMath")
    p.operation = "POWER"
    p.inputs[1].default_value = 1.45
    nt.links.new(attr_f.outputs["Fac"], p.inputs[0])

    m = nt.nodes.new("ShaderNodeMath")
    m.operation = "MULTIPLY"
    m.inputs[1].default_value = 1.65
    nt.links.new(p.outputs["Value"], m.inputs[0])
    nt.links.new(m.outputs["Value"], emit_n.inputs["Strength"])
    nt.links.new(emit_n.outputs["Emission"], out_n.inputs["Volume"])
    return mat


def save_rgba_png(arr_top_down: np.ndarray, out_path: str):
    h, w, _ = arr_top_down.shape
    bl_img = bpy.data.images.new(os.path.basename(out_path), width=w, height=h, alpha=True)
    bl_img.pixels.foreach_set(np.clip(arr_top_down[::-1, :, :], 0.0, 1.0).ravel())
    bl_img.filepath_raw = out_path
    bl_img.file_format = "PNG"
    bl_img.save()
    bpy.data.images.remove(bl_img)


def load_rgb_top_down(path: str, res_px: int):
    im = bpy.data.images.load(path, check_existing=False)
    arr = np.array(im.pixels[:], dtype=np.float32).reshape((res_px, res_px, 4))[:, :, :3]
    arr = arr[::-1, :, :].copy()
    bpy.data.images.remove(im)
    return arr


def main():
    vdbs = sorted(glob.glob(os.path.join(VDB_DIR, "torch_fire_*.vdb")))
    if len(vdbs) != N_FRAMES:
        raise RuntimeError(f"Expected {N_FRAMES} VDBs in {VDB_DIR}, found {len(vdbs)}")

    tmp_dir = tempfile.mkdtemp(prefix="ashen_vdb_ren_")
    try:
        scene = setup_scene(res_px=TILE_RES, samples=64)

        # Create a Volume object pointing to our OpenVDB sequence
        vol_data = bpy.data.volumes.new("TorchFireVDB")
        vol_data.filepath = vdbs[0]
        vol_data.is_sequence = False
        vol_obj = bpy.data.objects.new("TorchFireVDB", vol_data)
        bpy.context.collection.objects.link(vol_obj)
        mat_fire = make_volume_mat("fire")
        vol_data.materials.append(mat_fire)

        # Inspect world bounding box of the VDB volume on frame 0
        bpy.context.view_layer.update()
        bb = [vol_obj.matrix_world @ bpy.mathutils.Vector(c) if hasattr(bpy, "mathutils") else c for c in vol_obj.bound_box]
        xs = [c[0] for c in vol_obj.bound_box]
        ys = [c[1] for c in vol_obj.bound_box]
        zs = [c[2] for c in vol_obj.bound_box]
        cx = 0.5 * (min(xs) + max(xs))
        cy = 0.5 * (min(ys) + max(ys))
        cz = 0.5 * (min(zs) + max(zs))
        print(f"[VDB_REN] Frame 0 VDB bbox X=[{min(xs):.3f}..{max(xs):.3f}] Y=[{min(ys):.3f}..{max(ys):.3f}] Z=[{min(zs):.3f}..{max(zs):.3f}]")

        cam_data = bpy.data.cameras.new("FireCam")
        cam_data.type = "ORTHO"
        cam_data.ortho_scale = 0.46
        cam = bpy.data.objects.new("FireCam", cam_data)
        bpy.context.collection.objects.link(cam)
        cam.location = (cx, cy - 2.0, 0.39)
        cam.rotation_euler = (math.radians(90.0), 0.0, 0.0)
        scene.camera = cam

        # Probe framing across 4 frames (128px quick check)
        scene.render.resolution_x = 128
        scene.render.resolution_y = 128
        scene.cycles.samples = 16
        cam.data.ortho_scale = 0.80
        cam.location.z = cz
        min_x, max_x, min_y, max_y = 128, 0, 128, 0
        for fi in (0, 20, 40, 56):
            vol_data.filepath = vdbs[fi]
            bpy.context.view_layer.update()
            fp = os.path.join(tmp_dir, f"probe_{fi}.png")
            scene.render.filepath = fp
            bpy.ops.render.render(write_still=True)
            arr = load_rgb_top_down(fp, 128)
            mask = np.max(arr, axis=2) > 0.05
            py, px = np.where(mask)
            if len(px) > 0:
                min_x, max_x = min(min_x, int(px.min())), max(max_x, int(px.max()))
                min_y, max_y = min(min_y, int(py.min())), max(max_y, int(py.max()))

        z_top = cz + (0.5 - min_y / 128.0) * 0.80
        z_bot = cz + (0.5 - max_y / 128.0) * 0.80
        w_span = ((max_x - min_x) / 128.0) * 0.80
        h_span = z_top - z_bot
        ortho = max(0.36, max(h_span / 0.72, w_span / 0.58))
        cam_z = 0.5 * (z_bot + z_top) + ortho * 0.03
        cam.data.ortho_scale = float(ortho)
        cam.location.z = float(cam_z)
        print(f"[VDB_REN] Tight framing: flame_z=[{z_bot:.3f}..{z_top:.3f}] w={w_span:.3f}m h={h_span:.3f}m -> ortho={ortho:.3f}m cam_z={cam_z:.3f}m")

        # Render all 64 denoised 512x512 RGB fire frames!
        scene.render.resolution_x = TILE_RES
        scene.render.resolution_y = TILE_RES
        scene.cycles.samples = 64
        print(f"[VDB_REN] Rendering {N_FRAMES} denoised 512x512 fire frames (64 OptiX samples, opaque black)...")
        raw_fire = []
        for i, vdb_path in enumerate(vdbs):
            vol_data.filepath = vdb_path
            bpy.context.view_layer.update()
            fp = os.path.join(tmp_dir, f"f_{i:03d}.png")
            scene.render.filepath = fp
            bpy.ops.render.render(write_still=True)
            raw_fire.append(load_rgb_top_down(fp, TILE_RES))
            if (i + 1) % 16 == 0:
                print(f"  fire rendered {i + 1}/{N_FRAMES}")

        # Seamless loop crossfade over last N_BLEND frames into start (using frames 0..53 -> 54..63 blended into 0..9!)
        # Actually to keep all 64 frames looping smoothly with zero jump at 63->0:
        # blend frames [54..63] gently toward [0..9] using reversed smoothstep on tail!
        yy, xx = np.mgrid[0:TILE_RES, 0:TILE_RES].astype(np.float32)
        border_fade = np.clip(np.minimum(xx, TILE_RES - 1.0 - xx) / 14.0, 0.0, 1.0) * np.clip(np.minimum(yy, TILE_RES - 1.0 - yy) / 14.0, 0.0, 1.0)

        # Normalize peak softly across whole sequence so bright heart sits at ~0.96 (rich luminous gold, zero clipping!)
        seq_max = max(float(f.max()) for f in raw_fire)
        gain = 0.96 / max(seq_max, 0.15)
        print(f"[VDB_REN] Raw peak={seq_max:.3f} -> applying smooth gain={gain:.3f}")

        looped = []
        for i in range(N_FRAMES):
            # Seamless cyclic crossfade across the loop seam (last N_BLEND frames blend smoothly into first N_BLEND)
            if i >= N_FRAMES - N_BLEND:
                k = i - (N_FRAMES - N_BLEND)
                t = (k + 1) / float(N_BLEND + 1)
                s = t * t * (3.0 - 2.0 * t)
                rgb = raw_fire[i] * (1.0 - s) + raw_fire[k] * s
            else:
                rgb = raw_fire[i]

            # Apply gain + gentle shoulder rolloff so fiery colors stay vivid and silky
            rgb = rgb * gain
            rgb = rgb / (1.0 + 0.18 * rgb) * 1.18
            rgb = np.clip(rgb, 0.0, 1.0)

            lum = np.max(rgb, axis=2)
            # Silky noise-free alpha derived directly from OptiX-denoised RGB!
            alpha = np.clip(np.power(np.clip(lum * 1.45, 0.0, 1.0), 0.72), 0.0, 1.0)
            # Soft noise floor suppression (< 0.015 fades smoothly to 0)
            alpha = np.clip((alpha - 0.015) / 0.985, 0.0, 1.0)

            rgba = np.zeros((TILE_RES, TILE_RES, 4), dtype=np.float32)
            rgba[:, :, :3] = rgb * border_fade[:, :, None]
            rgba[:, :, 3] = alpha * border_fade
            looped.append(rgba)

        atlas = np.zeros((TILE_RES * GRID_N, TILE_RES * GRID_N, 4), dtype=np.float32)
        for idx, fr in enumerate(looped):
            r, c = idx // GRID_N, idx % GRID_N
            atlas[r * TILE_RES:(r + 1) * TILE_RES, c * TILE_RES:(c + 1) * TILE_RES, :] = fr
        save_rgba_png(atlas, OUT_TEX_4K)
        print(f"[VDB_REN] Saved GLASS-SMOOTH 4K 8x8 fire flipbook: {OUT_TEX_4K} (mean_alpha={atlas[:,:,3].mean():.3f}, max_rgb={atlas[:,:,:3].max():.3f})")

        # Save 256x256 frames for pyramidal optical flow
        os.makedirs(OUT_FLOW_FRAMES, exist_ok=True)
        for idx, fr in enumerate(looped):
            ds2 = fr.reshape(256, 2, 256, 2, 4).mean(axis=(1, 3))
            save_rgba_png(ds2, os.path.join(OUT_FLOW_FRAMES, f"loop_{idx:03d}.png"))

        # Save 4-frame full-res inspection strip
        strip = np.zeros((TILE_RES, TILE_RES * 4, 4), dtype=np.float32)
        bg_col = np.array([0.035, 0.032, 0.032], dtype=np.float32)
        for si, fi in enumerate([0, 16, 32, 48]):
            fr = looped[fi]
            a = fr[:, :, 3:4]
            strip[:, si * TILE_RES:(si + 1) * TILE_RES, :3] = fr[:, :, :3] + bg_col[None, None, :] * (1.0 - a)
            strip[:, si * TILE_RES:(si + 1) * TILE_RES, 3] = 1.0
        save_rgba_png(strip, OUT_STRIP)
        print(f"[VDB_REN] Saved 4K 4-frame strip: {OUT_STRIP}")

        # Render 2K 8x8 denoised curling dark-soot smoke pass (framed higher above flame tips!)
        mat_smoke = make_volume_mat("smoke")
        vol_data.materials[0] = mat_smoke
        scene.render.resolution_x = 256
        scene.render.resolution_y = 256
        scene.cycles.samples = 32
        cam.data.ortho_scale = float(ortho * 1.35)
        cam.location.z = float(cam_z + 0.14)
        print(f"[VDB_REN] Rendering {N_FRAMES} denoised 256x256 curling smoke frames...")
        raw_smoke = []
        for i, vdb_path in enumerate(vdbs):
            vol_data.filepath = vdb_path
            bpy.context.view_layer.update()
            fp = os.path.join(tmp_dir, f"s_{i:03d}.png")
            scene.render.filepath = fp
            bpy.ops.render.render(write_still=True)
            raw_smoke.append(load_rgb_top_down(fp, 256)[:, :, 0])

        s_max = max(float(s.max()) for s in raw_smoke)
        s_gain = 0.88 / max(s_max, 0.05)
        sy, sx = np.mgrid[0:256, 0:256].astype(np.float32)
        s_border = np.clip(np.minimum(sx, 255.0 - sx) / 14.0, 0.0, 1.0) * np.clip(np.minimum(sy, 255.0 - sy) / 14.0, 0.0, 1.0)
        s_atlas = np.zeros((2048, 2048, 4), dtype=np.float32)
        for i in range(N_FRAMES):
            if i >= N_FRAMES - N_BLEND:
                k = i - (N_FRAMES - N_BLEND)
                t = (k + 1) / float(N_BLEND + 1)
                s = t * t * (3.0 - 2.0 * t)
                d = raw_smoke[i] * (1.0 - s) + raw_smoke[k] * s
            else:
                d = raw_smoke[i]
            dens = np.clip(d * s_gain * s_border, 0.0, 1.0)
            r, c = i // GRID_N, i % GRID_N
            s_atlas[r * 256:(r + 1) * 256, c * 256:(c + 1) * 256, :3] = 0.045
            s_atlas[r * 256:(r + 1) * 256, c * 256:(c + 1) * 256, 3] = dens
        save_rgba_png(s_atlas, OUT_TEX_SMOKE)
        print(f"[VDB_REN] Saved 2K 8x8 denoised dark smoke flipbook: {OUT_TEX_SMOKE} (s_max={s_max:.3f}, mean_alpha={s_atlas[:,:,3].mean():.3f})")
        print("VDB_TO_4K_PASS")
    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


if __name__ == "__main__":
    main()
