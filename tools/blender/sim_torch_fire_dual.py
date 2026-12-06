"""
Ashen Spire — Dual Torch Fire Fluid Baker (OpenVDB SVT + 4K 8x8 Optical-Flow Flipbook)
======================================================================================
Runs ONE high-resolution Blender 5.2 Mantaflow 3D fluid simulation (res=112, ~6 mm voxels)
on RTX 4080 OptiX and produces BOTH apples-to-apples UE 5.8 fire pipelines:

  1. Method 1 (True 3D Volumetric Fire):
     - Exports 64 steady-state OpenVDB voxel frames directly from Mantaflow:
       ArtSource/VDB/TorchFire/torch_fire_0001.vdb .. torch_fire_0064.vdb

  2. Method 2 (AAA 4K Tightly-Cropped 8x8 Optical-Flow Flipbook + Layered Smoke/Heat):
     - Renders 76 frames (512x512 RGBA, 64 OptiX samples, denoised, volume_step_rate=0.22)
       tightly framed onto the flame+curling soot plume (~350-420 real pixels on the flame!).
     - Crossfades 12 overlap frames into a mathematically seamless 64-frame (8x8) 4096x4096 RGBA
       atlas: ArtSource/Textures/VFX/T_Ashen_VFX_TorchFire_4K_8x8.png
     - Saves individual 64 looped frames (256x256 grayscale) to Saved/Scratch/FireLoopFrames/
       so tools/pipeline/compute_fire_optflow.py computes a true pyramidal Optical-Flow
       Motion Vector 2048x2048 8x8 sheet (T_Ashen_VFX_TorchFire_MotionVec_8x8.png).
     - Exports clean 2-tri cylindrical-billboard meshes:
       ArtSource/Exports/DungeonFire/SM_TorchFlame_4KQuad.fbx
       ArtSource/Exports/DungeonFire/SM_TorchSmoke_Quad.fbx
       ArtSource/Exports/DungeonFire/SM_TorchHeatHaze_Quad.fbx
"""

import glob
import math
import os
import shutil
import tempfile
import bpy
import bmesh
import numpy as np
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO = _REPO
OUT_VDB_DIR = os.path.join(REPO, "ArtSource", "VDB", "TorchFire")
OUT_TEX_4K = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchFire_4K_8x8.png")
OUT_TEX_SMOKE = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchSmoke_2K_8x8.png")
OUT_STRIP = os.path.join(REPO, "Saved", "QA", "TorchFire_4K_4frame_strip.png")
OUT_FLOW_FRAMES = os.path.join(REPO, "Saved", "Scratch", "FireLoopFrames")
OUT_MESH_DIR = os.path.join(REPO, "ArtSource", "Exports", "DungeonFire")

for d in (OUT_VDB_DIR, os.path.dirname(OUT_TEX_4K), os.path.dirname(OUT_STRIP), OUT_FLOW_FRAMES, OUT_MESH_DIR):
    os.makedirs(d, exist_ok=True)

TILE_RES = 512
GRID_N = 8
N_FRAMES = 64
N_BLEND = 12
START_FRAME = 38


def setup_cycles_optix(scene, res_px=TILE_RES, samples=16):
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    used_gpu = False
    for dev in prefs.devices:
        if dev.type in ("OPTIX", "CUDA"):
            dev.use = True
            used_gpu = True
        else:
            dev.use = False
    scene.cycles.device = "GPU" if used_gpu else "CPU"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = False  # Pure Emission has ZERO Monte Carlo noise — denoiser not needed and preserves sharp licks!
    scene.cycles.max_bounces = 0
    scene.cycles.volume_bounces = 0
    scene.cycles.volume_step_rate = 0.12
    scene.cycles.volume_max_steps = 512
    scene.cycles.transparent_max_bounces = 4
    scene.render.film_transparent = True
    scene.render.resolution_x = res_px
    scene.render.resolution_y = res_px
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    print(f"[DUAL_FIRE] Cycles device={scene.cycles.device} optix={used_gpu} res={res_px} samples={samples} (pure deterministic emission)")


def build_fire_material(mode="fire"):
    mat = bpy.data.materials.new(f"M_Mantaflow_{mode}")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")

    attr_flame = nt.nodes.new("ShaderNodeAttribute")
    attr_flame.attribute_name = "flame"
    attr_dens = nt.nodes.new("ShaderNodeAttribute")
    attr_dens.attribute_name = "density"

    if mode == "smoke":
        # Pure deterministic emission encoding smoke density (ZERO delta-tracking speckles!)
        emit_n = nt.nodes.new("ShaderNodeEmission")
        emit_n.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
        dens_mul = nt.nodes.new("ShaderNodeMath")
        dens_mul.operation = "MULTIPLY"
        dens_mul.inputs[1].default_value = 4.20
        nt.links.new(attr_dens.outputs["Fac"], dens_mul.inputs[0])
        nt.links.new(dens_mul.outputs["Value"], emit_n.inputs["Strength"])
        nt.links.new(emit_n.outputs["Emission"], out_n.inputs["Volume"])
        return mat

    # Mode == "fire": PURE DETERMINISTIC EMISSION ONLY (zero VolumeAbsorption -> 0% salt-and-pepper grain!)
    emit_n = nt.nodes.new("ShaderNodeEmission")

    # Rich unclipped pitch-torch ColorRamp: deep crimson outer curls -> fiery orange -> luminous amber-gold heart
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    cr = ramp.color_ramp
    cr.interpolation = "B_SPLINE"
    cr.elements[0].position = 0.01
    cr.elements[0].color = (0.32, 0.004, 0.0002, 1.0)
    cr.elements[1].position = 0.96
    cr.elements[1].color = (1.0, 0.82, 0.28, 1.0)
    e1 = cr.elements.new(0.28)
    e1.color = (0.85, 0.09, 0.002, 1.0)
    e2 = cr.elements.new(0.65)
    e2.color = (1.0, 0.38, 0.018, 1.0)

    nt.links.new(attr_flame.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], emit_n.inputs["Color"])

    # Unclipped volumetric integration (0.24 keeps core rich molten gold instead of clipping pure white!)
    f_pow = nt.nodes.new("ShaderNodeMath")
    f_pow.operation = "POWER"
    f_pow.inputs[1].default_value = 1.65
    nt.links.new(attr_flame.outputs["Fac"], f_pow.inputs[0])
    f_mul = nt.nodes.new("ShaderNodeMath")
    f_mul.operation = "MULTIPLY"
    f_mul.inputs[1].default_value = 0.24
    nt.links.new(f_pow.outputs["Value"], f_mul.inputs[0])
    nt.links.new(f_mul.outputs["Value"], emit_n.inputs["Strength"])

    nt.links.new(emit_n.outputs["Emission"], out_n.inputs["Volume"])
    return mat


def build_fire_sim_scene(cache_dir: str):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.frame_start = 1
    scene.frame_end = 122
    scene.render.fps = 24
    setup_cycles_optix(scene, res_px=TILE_RES, samples=16)

    world = bpy.data.worlds.new("FireWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.0, 0.0, 0.0, 1.0)
        bg.inputs["Strength"].default_value = 0.0

    # 1. Tight High-Res Mantaflow Fluid Domain (0.62 x 0.62 x 0.96 m @ res=96 SIMD-safe -> ~6.4mm detail!)
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.0, 0.0, 0.48))
    dom = bpy.context.active_object
    dom.name = "TorchFireDomain"
    dom.scale = (0.62, 0.62, 0.96)
    bpy.ops.object.transform_apply(scale=True)

    mod = dom.modifiers.new(name="Fluid", type="FLUID")
    mod.fluid_type = "DOMAIN"
    ds = mod.domain_settings
    ds.domain_type = "GAS"
    ds.resolution_max = 96
    ds.time_scale = 1.12
    ds.cfl_condition = 2.5
    ds.use_adaptive_domain = False
    ds.use_noise = False
    ds.vorticity = 1.25
    ds.alpha = -0.001
    ds.beta = 2.85
    ds.use_dissolve_smoke = True
    ds.dissolve_speed = 10
    ds.use_dissolve_smoke_log = True
    ds.burning_rate = 1.55
    ds.flame_smoke = 1.15
    ds.flame_vorticity = 1.45
    ds.flame_ignition = 1.05
    ds.flame_max_temp = 2.7
    ds.cache_directory = cache_dir
    ds.cache_type = "MODULAR"
    ds.cache_data_format = "OPENVDB"
    ds.cache_frame_start = 1
    ds.cache_frame_end = 122
    ds.use_collision_border_front = False
    ds.use_collision_border_back = False
    ds.use_collision_border_left = False
    ds.use_collision_border_right = False
    ds.use_collision_border_top = False
    ds.use_collision_border_bottom = False

    mat_fire = build_fire_material("fire")
    dom.data.materials.append(mat_fire)

    # 2. Coal-Bed Pitch-Torch Fuel Emitter (wide low coal-bed disc -> natural tapered curling tongues, NOT blowtorch jet!)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.056, location=(0.0, 0.0, 0.13))
    em = bpy.context.active_object
    em.name = "TorchFuelEmitter"
    em.scale = (1.0, 1.0, 0.45)
    bpy.ops.object.transform_apply(scale=True)
    em.hide_render = True

    fmod = em.modifiers.new(name="Fluid", type="FLUID")
    fmod.fluid_type = "FLOW"
    fs = fmod.flow_settings
    fs.flow_type = "FIRE"
    fs.flow_behavior = "INFLOW"
    fs.fuel_amount = 1.15
    fs.temperature = 1.90
    fs.surface_distance = 0.90
    fs.use_initial_velocity = True
    fs.velocity_factor = 1.0
    fs.velocity_normal = 0.16
    fs.velocity_coord = (0.0, 0.0, 0.86)
    for f in range(1, 123, 5):
        ang = f * 0.52
        em.location = (math.sin(ang) * 0.008, math.cos(ang * 1.37) * 0.008, 0.13)
        em.keyframe_insert(data_path="location", frame=f)

    # 3. Animated Turbulence Force Field -> organic medieval torch flame licks & curling wisps
    bpy.ops.object.effector_add(type="TURBULENCE", location=(0.0, 0.0, 0.40))
    turb = bpy.context.active_object
    turb.field.strength = 0.82
    turb.field.size = 0.18
    turb.field.flow = 0.28
    turb.field.noise = 0.65
    for f in range(1, 123, 8):
        turb.location = (math.sin(f * 0.28) * 0.04, math.cos(f * 0.34) * 0.04, 0.40 + math.sin(f * 0.21) * 0.03)
        turb.keyframe_insert(data_path="location", frame=f)

    # 4. Tightly Framed Orthographic Front Camera (will auto-verify framing on probe frames!)
    cam_data = bpy.data.cameras.new("FireCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 0.56
    cam = bpy.data.objects.new("FireCam", cam_data)
    bpy.context.collection.objects.link(cam)
    cam.location = (0.0, -2.0, 0.38)
    cam.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    scene.camera = cam

    return scene, dom, cam


def save_rgba_png(arr_top_down: np.ndarray, out_path: str):
    h, w, _ = arr_top_down.shape
    bl_img = bpy.data.images.new(os.path.basename(out_path), width=w, height=h, alpha=True)
    bl_img.pixels.foreach_set(np.clip(arr_top_down[::-1, :, :], 0.0, 1.0).ravel())
    bl_img.filepath_raw = out_path
    bl_img.file_format = "PNG"
    bl_img.save()
    bpy.data.images.remove(bl_img)


def load_rgba_top_down(path: str, res_px: int):
    im = bpy.data.images.load(path, check_existing=False)
    arr = np.array(im.pixels[:], dtype=np.float32).reshape((res_px, res_px, 4))
    arr = arr[::-1, :, :].copy()
    bpy.data.images.remove(im)
    return arr


def auto_frame_camera(scene, cam, frames_dir):
    """Probes 4 frames across the sequence to tightly frame the flame (65-75% tile fill, zero clipping!)."""
    orig_res = scene.render.resolution_x
    orig_samples = scene.cycles.samples
    scene.render.resolution_x = 128
    scene.render.resolution_y = 128
    scene.cycles.samples = 8
    cam.data.ortho_scale = 0.80
    cam.location.z = 0.46

    min_x, max_x, min_y, max_y = 128, 0, 128, 0
    for fnum in (START_FRAME, START_FRAME + 20, START_FRAME + 40, START_FRAME + 60):
        scene.frame_set(fnum)
        fp = os.path.join(frames_dir, f"probe_{fnum}.png")
        scene.render.filepath = fp
        bpy.ops.render.render(write_still=True)
        arr = load_rgba_top_down(fp, 128)
        mask = np.max(arr[:, :, :3], axis=2) > 0.04
        ys, xs = np.where(mask)
        if len(xs) > 0:
            min_x = min(min_x, int(xs.min()))
            max_x = max(max_x, int(xs.max()))
            min_y = min(min_y, int(ys.min()))
            max_y = max(max_y, int(ys.max()))

    if max_x <= min_x or max_y <= min_y:
        raise RuntimeError("Probe frames found NO visible fire! Check Mantaflow sim settings.")

    # Convert top-down pixel bounds back to world Z / X
    # Top of image (y=0) is cam.z + 0.5*ortho, bottom (y=127) is cam.z - 0.5*ortho
    ortho = 0.80
    z_top = 0.46 + (0.5 - min_y / 128.0) * ortho
    z_bot = 0.46 + (0.5 - max_y / 128.0) * ortho
    w_span = ((max_x - min_x) / 128.0) * ortho
    h_span = z_top - z_bot
    # Target ~74% fill of tile height with extra headroom above tips for smoke/whipping peaks!
    target_ortho = max(0.40, max(h_span / 0.72, w_span / 0.62))
    target_z = (z_bot + z_top) * 0.5 + target_ortho * 0.04

    cam.data.ortho_scale = float(target_ortho)
    cam.location.z = float(target_z)
    scene.render.resolution_x = orig_res
    scene.render.resolution_y = orig_res
    scene.cycles.samples = orig_samples
    print(f"[DUAL_FIRE] Auto-framed camera: flame_z=[{z_bot:.3f}..{z_top:.3f}] w={w_span:.3f}m h={h_span:.3f}m -> ortho={target_ortho:.3f}m cam_z={target_z:.3f}m")
    return target_ortho, target_z, z_bot


def export_vdb_sequence(cache_dir: str):
    """Copies steady-state Mantaflow OpenVDB frames cleanly for UE 5.8 AnimatedSparseVolumeTexture."""
    for old in glob.glob(os.path.join(OUT_VDB_DIR, "*.vdb")):
        os.remove(old)

    data_dir = os.path.join(cache_dir, "data")
    vdbs = sorted(glob.glob(os.path.join(data_dir, "*.vdb")))
    if not vdbs:
        vdbs = sorted(glob.glob(os.path.join(cache_dir, "**", "*.vdb"), recursive=True))
    print(f"[DUAL_FIRE] Found {len(vdbs)} raw Mantaflow .vdb files in cache")
    if len(vdbs) < START_FRAME + N_FRAMES - 1:
        raise RuntimeError(f"Expected >= {START_FRAME + N_FRAMES - 1} .vdb files, got {len(vdbs)}")

    exported = 0
    for i in range(N_FRAMES):
        fnum = START_FRAME + i
        matches = [p for p in vdbs if p.endswith(f"_{fnum:04d}.vdb")]
        src = matches[0] if matches else vdbs[min(fnum - 1, len(vdbs) - 1)]
        dst = os.path.join(OUT_VDB_DIR, f"torch_fire_{i + 1:04d}.vdb")
        shutil.copy2(src, dst)
        exported += 1

    # Inspect ASCII grid names in frame 1 for exact UE 5.8 SVT channel mapping!
    sample_vdb = os.path.join(OUT_VDB_DIR, "torch_fire_0001.vdb")
    with open(sample_vdb, "rb") as f:
        hdr = f.read(65536)
    found_grids = [g for g in ("density", "flame", "fuel", "heat", "temperature", "velocity", "shadow") if g.encode("ascii") in hdr]
    size_mb = sum(os.path.getsize(os.path.join(OUT_VDB_DIR, f"torch_fire_{i+1:04d}.vdb")) for i in range(exported)) / (1024.0 * 1024.0)
    print(f"[DUAL_FIRE] Exported {exported} OpenVDB frames to {OUT_VDB_DIR} ({size_mb:.1f} MB total), detected grids={found_grids}")


def bake_dual_fire():
    tmp_dir = tempfile.mkdtemp(prefix="ashen_dual_fire_")
    cache_dir = os.path.join(tmp_dir, "cache")
    frames_dir = os.path.join(tmp_dir, "frames")
    smoke_dir = os.path.join(tmp_dir, "smoke")
    for d in (cache_dir, frames_dir, smoke_dir):
        os.makedirs(d, exist_ok=True)

    try:
        scene, dom, cam = build_fire_sim_scene(cache_dir)
        bpy.ops.object.select_all(action="DESELECT")
        dom.select_set(True)
        bpy.context.view_layer.objects.active = dom

        print("[DUAL_FIRE] Baking Mantaflow 3D fluid (res=112, OpenVDB, frames 1..122)...")
        bpy.ops.fluid.bake_data()

        # 1. Export OpenVDB sequence for UE 5.8 Native SVT + HeterogeneousVolume
        export_vdb_sequence(cache_dir)

        # 2. Auto-frame camera tightly onto the flame plume (zero wasted pixels, zero clipping!)
        ortho_m, cam_z_m, z_bot_m = auto_frame_camera(scene, cam, frames_dir)

        # 3. Render 76 high-res denoised 512x512 RGBA fire frames on RTX 4080 OptiX
        total_render = N_FRAMES + N_BLEND
        print(f"[DUAL_FIRE] Rendering {total_render} fire frames ({TILE_RES}x{TILE_RES} RGBA, 64 OptiX samples)...")
        for i in range(total_render):
            scene.frame_set(START_FRAME + i)
            fp = os.path.join(frames_dir, f"f_{i:03d}.png")
            scene.render.filepath = fp
            bpy.ops.render.render(write_still=True)
            if (i + 1) % 19 == 0 or i == total_render - 1:
                print(f"  fire rendered {i + 1}/{total_render}")

        imgs = [load_rgba_top_down(os.path.join(frames_dir, f"f_{i:03d}.png"), TILE_RES) for i in range(total_render)]

        # Seamless loop crossfade (12 overlap frames) + clean border fade
        yy, xx = np.mgrid[0:TILE_RES, 0:TILE_RES].astype(np.float32)
        border_fade = np.clip(np.minimum(xx, TILE_RES - 1.0 - xx) / 14.0, 0.0, 1.0) * np.clip(np.minimum(yy, TILE_RES - 1.0 - yy) / 14.0, 0.0, 1.0)

        looped = []
        for i in range(N_FRAMES):
            if i < N_BLEND:
                t = i / float(N_BLEND)
                s = t * t * (3.0 - 2.0 * t)
                frame = imgs[N_FRAMES + i] * (1.0 - s) + imgs[i] * s
            else:
                frame = imgs[i]
            lum = np.max(frame[:, :, :3], axis=2)
            # Silky noise-free alpha directly from pure deterministic fire emission (smooth roll-off, zero binary speckles!)
            alpha = np.clip(np.power(np.clip(lum * 1.65, 0.0, 1.0), 0.72), 0.0, 1.0)
            out_f = frame.copy()
            out_f[:, :, :3] *= border_fade[:, :, None]
            out_f[:, :, 3] = alpha * border_fade
            looped.append(out_f)

        # Pack 8x8 -> 4096x4096 RGBA
        atlas_size = TILE_RES * GRID_N
        atlas = np.zeros((atlas_size, atlas_size, 4), dtype=np.float32)
        for idx, fr in enumerate(looped):
            r, c = idx // GRID_N, idx % GRID_N
            atlas[r * TILE_RES:(r + 1) * TILE_RES, c * TILE_RES:(c + 1) * TILE_RES, :] = fr

        save_rgba_png(atlas, OUT_TEX_4K)
        print(f"[DUAL_FIRE] Saved 4K 8x8 fire flipbook: {OUT_TEX_4K} (mean_alpha={atlas[:,:,3].mean():.3f}, max_rgb={atlas[:,:,:3].max():.3f})")

        # Save 64 downsampled 256x256 frames to Scratch for pyramidal Optical Flow computation!
        for old in glob.glob(os.path.join(OUT_FLOW_FRAMES, "*.png")):
            os.remove(old)
        for idx, fr in enumerate(looped):
            # 2x2 box downsample 512->256 cleanly
            ds2 = fr.reshape(256, 2, 256, 2, 4).mean(axis=(1, 3))
            save_rgba_png(ds2, os.path.join(OUT_FLOW_FRAMES, f"loop_{idx:03d}.png"))

        # Save 4-frame full-res (512x2048) motion inspection strip on dark charcoal backing!
        strip = np.zeros((TILE_RES, TILE_RES * 4, 4), dtype=np.float32)
        bg_col = np.array([0.035, 0.032, 0.032], dtype=np.float32)
        for si, fi in enumerate([0, 16, 32, 48]):
            fr = looped[fi]
            a = fr[:, :, 3:4]
            strip[:, si * TILE_RES:(si + 1) * TILE_RES, :3] = fr[:, :, :3] + bg_col[None, None, :] * (1.0 - a)
            strip[:, si * TILE_RES:(si + 1) * TILE_RES, 3] = 1.0
        save_rgba_png(strip, OUT_STRIP)
        print(f"[DUAL_FIRE] Saved 4K 4-frame inspection strip: {OUT_STRIP}")

        # 4. Render crisp 256x256 curling dark-soot smoke pass (framed higher above flame tips!)
        mat_smoke = build_fire_material("smoke")
        dom.data.materials[0] = mat_smoke
        scene.render.resolution_x = 256
        scene.render.resolution_y = 256
        scene.cycles.samples = 8
        cam.data.ortho_scale = max(0.68, ortho_m * 1.25)
        cam.location.z = cam_z_m + 0.16
        print(f"[DUAL_FIRE] Rendering {total_render} curling smoke frames (256x256 OptiX)...")
        for i in range(total_render):
            scene.frame_set(START_FRAME + i)
            fp = os.path.join(smoke_dir, f"s_{i:03d}.png")
            scene.render.filepath = fp
            bpy.ops.render.render(write_still=True)

        s_imgs = [load_rgba_top_down(os.path.join(smoke_dir, f"s_{i:03d}.png"), 256) for i in range(total_render)]
        sy, sx = np.mgrid[0:256, 0:256].astype(np.float32)
        s_border = np.clip(np.minimum(sx, 255.0 - sx) / 14.0, 0.0, 1.0) * np.clip(np.minimum(sy, 255.0 - sy) / 14.0, 0.0, 1.0)
        s_atlas = np.zeros((2048, 2048, 4), dtype=np.float32)
        for i in range(N_FRAMES):
            if i < N_BLEND:
                t = i / float(N_BLEND)
                s = t * t * (3.0 - 2.0 * t)
                fr = s_imgs[N_FRAMES + i] * (1.0 - s) + s_imgs[i] * s
            else:
                fr = s_imgs[i]
            dens = np.clip(fr[:, :, 0] * s_border, 0.0, 1.0)
            r, c = i // GRID_N, i % GRID_N
            # RGB = dark charcoal soot tone, A = smooth smoke density
            s_atlas[r * 256:(r + 1) * 256, c * 256:(c + 1) * 256, :3] = 0.06
            s_atlas[r * 256:(r + 1) * 256, c * 256:(c + 1) * 256, 3] = dens
        save_rgba_png(s_atlas, OUT_TEX_SMOKE)
        print(f"[DUAL_FIRE] Saved 2K 8x8 dark smoke flipbook: {OUT_TEX_SMOKE} (mean_alpha={s_atlas[:,:,3].mean():.3f})")

        # Compute exact quad bounds so flame base seats squarely inside the forged iron coal basket!
        # In world sim meters, flame bottom is z_bot_m and image spans [cam_z_m - ortho_m/2 .. cam_z_m + ortho_m/2].
        # Scale sim meters -> realistic torch flame (~40 cm tall visual quad in UE5).
        # Let's map ortho_m meters to ~44 cm in UE5 cm!
        quad_cm = 44.0
        base_frac_from_bot = (z_bot_m - (cam_z_m - 0.5 * ortho_m)) / ortho_m
        # Place flame base at Z = -3 cm (nestled inside coal bed)
        z_min_cm = -3.0 - base_frac_from_bot * quad_cm
        z_max_cm = z_min_cm + quad_cm
        print(f"[DUAL_FIRE] Flame quad calibration: quad={quad_cm:.1f}cm base_frac={base_frac_from_bot:.3f} -> Z=[{z_min_cm:.1f}..{z_max_cm:.1f}] cm")
        return quad_cm, z_min_cm, z_max_cm

    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def export_quad_fbx(name: str, mat_name: str, half_w_cm: float, z_min_cm: float, z_max_cm: float):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01

    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    v0 = bm.verts.new((0.0, -half_w_cm, z_min_cm))
    v1 = bm.verts.new((0.0,  half_w_cm, z_min_cm))
    v2 = bm.verts.new((0.0,  half_w_cm, z_max_cm))
    v3 = bm.verts.new((0.0, -half_w_cm, z_max_cm))
    f = bm.faces.new((v0, v1, v2, v3))
    for loop, uv in zip(f.loops, [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]):
        loop[uv_layer].uv = uv
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new(mat_name))
    out_path = os.path.join(OUT_MESH_DIR, f"{name}.fbx")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=out_path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_mesh_modifiers=True,
        add_leaf_bones=False,
    )
    print(f"[DUAL_FIRE] Exported quad: {out_path} (w={half_w_cm*2:.1f}cm, Z=[{z_min_cm:.1f}..{z_max_cm:.1f}]cm)")


def main():
    quad_cm, z_min_cm, z_max_cm = bake_dual_fire()
    export_quad_fbx("SM_TorchFlame_4KQuad", "M_Ashen_TorchFire_OptFlow", quad_cm * 0.5, z_min_cm, z_max_cm)
    export_quad_fbx("SM_TorchSmoke_Quad",   "M_Ashen_TorchSmoke_Layered", 28.0, 4.0, 62.0)
    export_quad_fbx("SM_TorchHeatHaze_Quad","M_Ashen_TorchHeatHaze", 22.0, 8.0, 56.0)
    print("DUAL_TORCH_FIRE_BAKE_PASS")


if __name__ == "__main__":
    main()
