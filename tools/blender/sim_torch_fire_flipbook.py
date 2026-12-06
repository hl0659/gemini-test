"""
Ashen Spire — Real 3D Mantaflow Fluid-Simulated Torch Fire 8x8 Looping Flipbook
===============================================================================
Runs in Blender 5.2 headless on RTX 4080 Cycles OptiX:
  1. Simulates a genuine 3D turbulent pitch-torch fire + dark soot smoke via Mantaflow
     (resolution=64 + high-res noise_scale=2 + vorticity=2.4 + turbulence force field).
  2. Renders 80 steady-state frames (256x256 RGBA transparent volume) on RTX 4080 OptiX.
  3. Crossfades a 16-frame overlap to produce a mathematically seamless 64-frame (8x8)
     looping 2048x2048 RGBA flipbook:
       - ArtSource/Textures/VFX/T_Ashen_VFX_TorchFire_8x8.png
       - Saved/QA/TorchFireFlipbook_4frame_strip.png (4-frame motion inspection strip)
  4. Exports a clean 2-triangle cylindrical-billboard quad mesh:
       - ArtSource/Exports/DungeonV6/SM_DungeonV6_TorchFlameQuad.fbx
"""

import math
import os
import shutil
import tempfile
import bpy
import bmesh
from mathutils import Vector
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

OUT_TEX = os.path.join(_REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchFire_8x8.png")
OUT_STRIP = os.path.join(_REPO, "Saved", "QA", "TorchFireFlipbook_4frame_strip.png")
OUT_QUAD_DIR = os.path.join(_REPO, "ArtSource", "Exports", "DungeonV6")
os.makedirs(os.path.dirname(OUT_TEX), exist_ok=True)
os.makedirs(os.path.dirname(OUT_STRIP), exist_ok=True)
os.makedirs(OUT_QUAD_DIR, exist_ok=True)


def setup_cycles_optix(scene):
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
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    try:
        scene.cycles.denoiser = "OPTIX"
    except Exception:
        pass
    scene.cycles.max_bounces = 0
    scene.cycles.volume_bounces = 0
    scene.cycles.volume_step_rate = 0.35
    scene.cycles.volume_max_steps = 160
    scene.cycles.transparent_max_bounces = 4
    scene.render.film_transparent = True
    scene.render.resolution_x = 256
    scene.render.resolution_y = 256
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.image_settings.color_mode = "RGBA"
    scene.render.image_settings.color_depth = "8"
    scene.view_settings.view_transform = "Standard"
    scene.view_settings.look = "None"
    scene.view_settings.exposure = 0.0
    print(f"[FIRE_SIM] Cycles device={scene.cycles.device} optix_gpu={used_gpu}")


def build_fire_sim_scene(cache_dir: str):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.frame_start = 1
    scene.frame_end = 120
    scene.render.fps = 30
    setup_cycles_optix(scene)

    # Dark empty world (pure black background so alpha captures ONLY fire & soot!)
    world = bpy.data.worlds.new("FireWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.0, 0.0, 0.0, 1.0)
        bg.inputs["Strength"].default_value = 0.0

    # 1. Mantaflow Fluid Domain (generous 0.84 x 0.84 x 1.20 m so compact torch flame sits cleanly with full margin!)
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=(0.0, 0.0, 0.60))
    dom = bpy.context.active_object
    dom.name = "TorchFireDomain"
    dom.scale = (0.84, 0.84, 1.20)
    bpy.ops.object.transform_apply(scale=True)

    mod = dom.modifiers.new(name="Fluid", type="FLUID")
    mod.fluid_type = "DOMAIN"
    ds = mod.domain_settings
    ds.domain_type = "GAS"
    ds.resolution_max = 96
    ds.time_scale = 1.15
    ds.cfl_condition = 4.0
    ds.use_adaptive_domain = False
    ds.use_noise = False
    ds.vorticity = 0.85
    ds.alpha = -0.001
    ds.beta = 2.45
    ds.use_dissolve_smoke = True
    ds.dissolve_speed = 11
    ds.use_dissolve_smoke_log = True
    ds.burning_rate = 1.48
    ds.flame_smoke = 0.45
    ds.flame_vorticity = 1.05
    ds.flame_ignition = 1.15
    ds.flame_max_temp = 2.5
    ds.cache_directory = cache_dir
    ds.cache_type = "MODULAR"
    ds.cache_data_format = "OPENVDB"
    ds.cache_frame_start = 1
    ds.cache_frame_end = 120
    ds.use_collision_border_front = False
    ds.use_collision_border_back = False
    ds.use_collision_border_left = False
    ds.use_collision_border_right = False
    ds.use_collision_border_top = False
    ds.use_collision_border_bottom = False

    # NOISE-FREE Cycles Volume Shader: Pure Emission (flame) + Pure Volume Absorption (dark soot smoke)
    # Zero Monte Carlo volume scattering -> silky smooth, razor-sharp real 3D fluid fire!
    mat = bpy.data.materials.new("M_MantaflowTorchFire")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    add_sh = nt.nodes.new("ShaderNodeAddShader")
    emit_n = nt.nodes.new("ShaderNodeEmission")
    abs_n = nt.nodes.new("ShaderNodeVolumeAbsorption")
    abs_n.inputs["Color"].default_value = (0.04, 0.032, 0.028, 1.0)

    attr_flame = nt.nodes.new("ShaderNodeAttribute")
    attr_flame.attribute_name = "flame"

    attr_dens = nt.nodes.new("ShaderNodeAttribute")
    attr_dens.attribute_name = "density"

    dens_mul = nt.nodes.new("ShaderNodeMath")
    dens_mul.operation = "MULTIPLY"
    dens_mul.inputs[1].default_value = 1.45
    nt.links.new(attr_dens.outputs["Fac"], dens_mul.inputs[0])
    nt.links.new(dens_mul.outputs["Value"], abs_n.inputs["Density"])

    # Art-directed pitch-torch ColorRamp: deep crimson wisps -> rich molten orange curls -> glowing golden heart!
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    cr = ramp.color_ramp
    cr.interpolation = "B_SPLINE"
    cr.elements[0].position = 0.03
    cr.elements[0].color = (0.36, 0.005, 0.0003, 1.0)
    cr.elements[1].position = 0.95
    cr.elements[1].color = (1.0, 0.85, 0.34, 1.0)
    e1 = cr.elements.new(0.32)
    e1.color = (0.86, 0.10, 0.003, 1.0)
    e2 = cr.elements.new(0.68)
    e2.color = (1.0, 0.42, 0.025, 1.0)

    # Pure Mantaflow Attribute("flame") -> unclipped silky ColorRamp (ZERO TexCoord empty-voxel bug!)
    nt.links.new(attr_flame.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], emit_n.inputs["Color"])

    # Unclipped volumetric emission integration (0.48 -> silky layered crimson/orange/gold detail!)
    f_pow = nt.nodes.new("ShaderNodeMath")
    f_pow.operation = "POWER"
    f_pow.inputs[1].default_value = 1.80
    nt.links.new(attr_flame.outputs["Fac"], f_pow.inputs[0])
    f_mul = nt.nodes.new("ShaderNodeMath")
    f_mul.operation = "MULTIPLY"
    f_mul.inputs[1].default_value = 0.48
    nt.links.new(f_pow.outputs["Value"], f_mul.inputs[0])
    nt.links.new(f_mul.outputs["Value"], emit_n.inputs["Strength"])

    nt.links.new(emit_n.outputs["Emission"], add_sh.inputs[0])
    nt.links.new(abs_n.outputs["Volume"], add_sh.inputs[1])
    nt.links.new(add_sh.outputs["Shader"], out_n.inputs["Volume"])
    dom.data.materials.append(mat)

    # 2. Compact Pitch-Torch Fuel Emitter (r = 0.052 m at Z = 0.14 m -> steady centered roaring torch flame!)
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=0.052, location=(0.0, 0.0, 0.14))
    em = bpy.context.active_object
    em.name = "TorchFuelEmitter"
    em.scale = (1.0, 1.0, 0.72)
    bpy.ops.object.transform_apply(scale=True)
    em.hide_render = True

    fmod = em.modifiers.new(name="Fluid", type="FLUID")
    fmod.fluid_type = "FLOW"
    fs = fmod.flow_settings
    fs.flow_type = "FIRE"
    fs.flow_behavior = "INFLOW"
    fs.fuel_amount = 1.15
    fs.temperature = 1.80
    fs.surface_distance = 0.95
    fs.use_initial_velocity = True
    fs.velocity_factor = 1.0
    fs.velocity_normal = 0.16
    fs.velocity_coord = (0.0, 0.0, 1.05)
    for f in range(1, 121, 6):
        ang = f * 0.48
        em.location = (math.sin(ang) * 0.008, math.cos(ang * 1.3) * 0.008, 0.14)
        em.keyframe_insert(data_path="location", frame=f)

    # 3. Gentle Turbulence Force Field -> organic curling torch licks while staying centered!
    bpy.ops.object.effector_add(type="TURBULENCE", location=(0.0, 0.0, 0.40))
    turb = bpy.context.active_object
    turb.field.strength = 0.48
    turb.field.size = 0.24
    turb.field.flow = 0.25
    turb.field.noise = 0.55
    for f in range(1, 121, 10):
        turb.location = (math.sin(f * 0.25) * 0.04, math.cos(f * 0.31) * 0.04, 0.40 + math.sin(f * 0.18) * 0.03)
        turb.keyframe_insert(data_path="location", frame=f)

    # 4. Orthographic Front Camera with generous dark headroom above tapered flame tips!
    cam_data = bpy.data.cameras.new("FireCam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 0.80
    cam = bpy.data.objects.new("FireCam", cam_data)
    bpy.context.collection.objects.link(cam)
    cam.location = (0.0, -2.0, 0.44)
    cam.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    scene.camera = cam

    return scene, dom


def bake_and_render_flipbook():
    tmp_dir = tempfile.mkdtemp(prefix="ashen_fire_sim_")
    cache_dir = os.path.join(tmp_dir, "cache")
    frames_dir = os.path.join(tmp_dir, "frames")
    os.makedirs(cache_dir, exist_ok=True)
    os.makedirs(frames_dir, exist_ok=True)

    try:
        scene, dom = build_fire_sim_scene(cache_dir)
        bpy.ops.object.select_all(action="DESELECT")
        dom.select_set(True)
        bpy.context.view_layer.objects.active = dom

        print("[FIRE_SIM] Baking Mantaflow 3D fluid (res=96, zero wavelet speckles, frames 1..120)...")
        bpy.ops.fluid.bake_data()

        # Render 80 steady-state frames (35..114) -> 64 looping frames + 16 crossfade overlap frames!
        start_f = 35
        n_frames = 64
        n_blend = 16
        total_render = n_frames + n_blend
        print(f"[FIRE_SIM] Rendering {total_render} frames (256x256 RGBA OptiX)...")
        import numpy as np
        for i in range(total_render):
            fnum = start_f + i
            scene.frame_set(fnum)
            out_fp = os.path.join(frames_dir, f"f_{i:03d}.png")
            scene.render.filepath = out_fp
            bpy.ops.render.render(write_still=True)
            if i == 0:
                chk_im = bpy.data.images.load(out_fp, check_existing=False)
                chk_arr = np.array(chk_im.pixels[:], dtype=np.float32).reshape((256, 256, 4))
                max_v = float(chk_arr[:, :, :3].max())
                mean_v = float(chk_arr[:, :, :3].mean())
                bpy.data.images.remove(chk_im)
                print(f"[FIRE_SIM] Frame 0 sanity: max_rgb={max_v:.3f} mean_rgb={mean_v:.4f}")
                if max_v < 0.25:
                    raise RuntimeError(f"Frame 0 fire emission too dim (max_rgb={max_v:.3f}) — aborting before full render!")
            if (i + 1) % 20 == 0 or i == total_render - 1:
                print(f"  rendered {i + 1}/{total_render}")

        imgs = []
        for i in range(total_render):
            fp = os.path.join(frames_dir, f"f_{i:03d}.png")
            im = bpy.data.images.load(fp, check_existing=False)
            arr = np.array(im.pixels[:], dtype=np.float32).reshape((256, 256, 4))
            # Flip vertically from Blender bottom-up to top-down for clean atlas packing
            arr = arr[::-1, :, :].copy()
            bpy.data.images.remove(im)
            imgs.append(arr)

        # Seamless loop crossfade: blend extra frames [64..79] smoothly into [0..15]
        looped = []
        for i in range(n_frames):
            if i < n_blend:
                t = i / float(n_blend)
                # Smoothstep blend: at i=0 uses 100% frame 64 (continuity with frame 63!), by i=16 uses 100% frame 16!
                s = t * t * (3.0 - 2.0 * t)
                frame = imgs[n_frames + i] * (1.0 - s) + imgs[i] * s
            else:
                frame = imgs[i]
            # Derive clean alpha from max(rendered_alpha, luminance_fire) so glowing fire is ALWAYS opaque
            # even where smoke density is low, while empty black pixels stay 0.0 transparent!
            lum = np.max(frame[:, :, :3], axis=2)
            # Soft boost on flame emission alpha so fiery licks read crisp and saturated!
            alpha = np.clip(np.maximum(frame[:, :, 3] * 0.72, np.power(np.clip(lum * 1.45, 0.0, 1.0), 0.78)), 0.0, 1.0)
            # Fade outer 10px border cleanly to 0 so SubUV neighbor tiles NEVER bleed!
            yy, xx = np.mgrid[0:256, 0:256].astype(np.float32)
            edge_x = np.clip(np.minimum(xx, 255.0 - xx) / 12.0, 0.0, 1.0)
            edge_y = np.clip(np.minimum(yy, 255.0 - yy) / 12.0, 0.0, 1.0)
            border_fade = edge_x * edge_y
            out_f = frame.copy()
            out_f[:, :, :3] *= border_fade[:, :, None]
            out_f[:, :, 3] = alpha * border_fade
            looped.append(out_f)

        # Pack 8x8 -> 2048x2048 RGBA
        atlas = np.zeros((2048, 2048, 4), dtype=np.float32)
        for idx, fr in enumerate(looped):
            r = idx // 8
            c = idx % 8
            atlas[r * 256:(r + 1) * 256, c * 256:(c + 1) * 256, :] = fr

        def save_rgba(arr_top_down: np.ndarray, out_path: str):
            h, w, _ = arr_top_down.shape
            bl_img = bpy.data.images.new(os.path.basename(out_path), width=w, height=h, alpha=True)
            # Convert back to bottom-up flat array for Blender image writer
            bl_img.pixels.foreach_set(np.clip(arr_top_down[::-1, :, :], 0.0, 1.0).ravel())
            bl_img.filepath_raw = out_path
            bl_img.file_format = "PNG"
            bl_img.save()
            bpy.data.images.remove(bl_img)

        save_rgba(atlas, OUT_TEX)
        print(f"[FIRE_SIM] Saved seamless 8x8 flipbook: {OUT_TEX} (mean_alpha={atlas[:,:,3].mean():.3f}, max_rgb={atlas[:,:,:3].max():.3f})")

        # Save 4-frame motion inspection strip (frames 0, 16, 32, 48 on dark stone-grey backing so alpha & smoke read!)
        strip = np.zeros((256, 1024, 4), dtype=np.float32)
        bg_col = np.array([0.04, 0.035, 0.035], dtype=np.float32)
        for si, fi in enumerate([0, 16, 32, 48]):
            fr = looped[fi]
            a = fr[:, :, 3:4]
            comp = fr[:, :, :3] + bg_col[None, None, :] * (1.0 - a)
            strip[:, si * 256:(si + 1) * 256, :3] = comp
            strip[:, si * 256:(si + 1) * 256, 3] = 1.0
        save_rgba(strip, OUT_STRIP)
        print(f"[FIRE_SIM] Saved 4-frame motion inspection strip: {OUT_STRIP}")

    finally:
        shutil.rmtree(tmp_dir, ignore_errors=True)


def export_billboard_flame_quad():
    """Exports a clean 2-triangle vertical billboard quad centered at coal bed (X=0, Y=-18..+18, Z=-5..+39 cm)."""
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01

    mesh = bpy.data.meshes.new("SM_DungeonV6_TorchFlameQuad")
    obj = bpy.data.objects.new("SM_DungeonV6_TorchFlameQuad", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    # Local quad on X=0, Y in [-20..+20], Z in [-6..+36] (40x42 cm centered cleanly above coal bed)
    # VertexColor encodes normalized quad offset (R = (y/20)*0.5 + 0.5, G = (z - z_mid)/21*0.5 + 0.5)
    # Wait: even simpler! In HLSL WPO, LocalPosition (Parameters.LocalPosition) gives exact (0, Y, Z)!
    # Flame base sits ~24% from bottom of tile -> Z in [-18..+38] seats the hot base
    # snugly inside the charred coal basket (Z = -4..0) with curling flame tips rising to Z = +26 cm!
    v0 = bm.verts.new((0.0, -25.0, -18.0))
    v1 = bm.verts.new((0.0,  25.0, -18.0))
    v2 = bm.verts.new((0.0,  25.0,  38.0))
    v3 = bm.verts.new((0.0, -25.0,  38.0))
    f = bm.faces.new((v0, v1, v2, v3))
    # UE5 UV: V=0 at TOP (Z=+36), V=1 at BOTTOM (Z=-6)
    for loop, uv in zip(f.loops, [(0.0, 1.0), (1.0, 1.0), (1.0, 0.0), (0.0, 0.0)]):
        loop[uv_layer].uv = uv
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("M_Ashen_TorchFire_Flipbook"))
    path = os.path.join(OUT_QUAD_DIR, "SM_DungeonV6_TorchFlameQuad.fbx")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=path,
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
    print(f"[FIRE_SIM] Exported clean 2-tri billboard quad: {path}")


def main():
    bake_and_render_flipbook()
    export_billboard_flame_quad()
    print("TORCH_FIRE_FLIPBOOK_PASS")


if __name__ == "__main__":
    main()
