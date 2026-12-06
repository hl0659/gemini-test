"""
Ashen Spire — Controlled UE 5.8 Look-Dev Studio (/Game/Maps/L_LookDevStudio)
=============================================================================
Creates a clean, standardized, neutral-lit PBR evaluation studio in UE 5.8:
  - Plain dark-neutral studio backdrop & matte floor (zero texture noise, zero moss)
  - PBR Calibration Trio (18% Mid-Grey matte, Satin 0.45 dielectric, Chrome 0.06 metal)
  - 180 cm Human Scale reference pillar
  - Locked Manual Exposure (EV100 = 0.0) + Neutral 6500K 3-Point RectLight Studio Rig
  - Untainted PBR Material Instance (AlbedoGain=1.0, Tint=(1,1,1), RoughnessBias=0.0)
  - 6-Angle Live DX12 Lumen Capture:
      1. 3/4 Front-Right (Matches Meshy Viewer Angle)
      2. Front Head-On
      3. Side Profile + 180 cm Scale Reference
      4. 3/4 Back-Left
      5. Head / Detail Closeup
      6. Warm Torchlight Check (Same Untainted Material!)

Environment variables (passed by tools/run_lookdev_studio.ps1):
  ASHEN_STUDIO_NAME     (default: AshHound_Golden)
  ASHEN_STUDIO_FBX      (default: <repo>/ArtSource/Exports/SM_AshHound_Golden.fbx)
  ASHEN_STUDIO_TEX_DIR  (default: <repo>/ArtSource/Textures/Golden/AshHound_Golden)
"""

import math
import os
import unreal
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))  # repo root, resolved from this file

EAL = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

ASSET_NAME = os.environ.get("ASHEN_STUDIO_NAME", "AshHound_Golden")
FBX_PATH = os.environ.get("ASHEN_STUDIO_FBX", os.path.join(_REPO, "ArtSource", "Exports", f"SM_{ASSET_NAME}.fbx"))
TEX_DIR = os.environ.get("ASHEN_STUDIO_TEX_DIR", os.path.join(_REPO, "ArtSource", "Textures", "Golden", ASSET_NAME))
OUT_DIR = os.path.join(_REPO, "Saved", "QA", f"Studio_{ASSET_NAME}")
os.makedirs(OUT_DIR, exist_ok=True)


def ensure_studio_simple_master():
    """Minimal neutral matte/chrome master material for Studio backdrop, floor, and PBR spheres."""
    mat_path = "/Game/Art/Materials/M_LookDev_StudioBase"
    if EAL.does_asset_exist(mat_path):
        mat = EAL.load_asset(mat_path)
        return mat

    mat = AT.create_asset("M_LookDev_StudioBase", "/Game/Art/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_nanite", False)

    bc = MAT.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -260, -120)
    bc.set_editor_property("parameter_name", "BaseColor")
    bc.set_editor_property("default_value", unreal.LinearColor(0.06, 0.062, 0.068, 1.0))

    rough = MAT.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -260, 80)
    rough.set_editor_property("parameter_name", "Roughness")
    rough.set_editor_property("default_value", 0.85)

    metal = MAT.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -260, 200)
    metal.set_editor_property("parameter_name", "Metallic")
    metal.set_editor_property("default_value", 0.0)

    MAT.connect_material_property(bc, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MAT.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MAT.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    MAT.recompile_material(mat)
    EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[STUDIO] Built {mat_path}")
    return mat


def ensure_studio_mi(master, name, rgb, roughness, metallic):
    mi_path = f"/Game/Art/Materials/{name}"
    if EAL.does_asset_exist(mi_path):
        mi = EAL.load_asset(mi_path)
    else:
        mi = AT.create_asset(name, "/Game/Art/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MAT.set_material_instance_parent(mi, master)
    MAT.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    MAT.set_material_instance_scalar_parameter_value(mi, "Roughness", float(roughness))
    MAT.set_material_instance_scalar_parameter_value(mi, "Metallic", float(metallic))
    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi


def import_pbr_texture(src_path, asset_name, kind="D"):
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing texture: {src_path}")
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = "/Game/Art/Textures/Golden"
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    AT.import_asset_tasks([task])

    tex = EAL.load_asset(f"/Game/Art/Textures/Golden/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed importing texture {asset_name}")
    if kind == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)
    elif kind == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    EAL.save_loaded_asset(tex, only_if_is_dirty=False)
    print(f"[STUDIO_TEX] Imported /Game/Art/Textures/Golden/{asset_name} ({kind})")
    return tex


def import_golden_mesh(fbx_path, asset_name):
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing FBX: {fbx_path}")
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_textures = False
    opts.import_materials = False
    opts.import_as_skeletal = False
    opts.automated_import_should_detect_type = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH

    sm_data = opts.static_mesh_import_data
    sm_data.combine_meshes = True
    sm_data.auto_generate_collision = False
    sm_data.build_nanite = False
    sm_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS
    sm_data.normal_generation_method = unreal.FBXNormalGenerationMethod.MIKK_T_SPACE

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = "/Game/Art/Meshes/LookDev"
    task.destination_name = f"SM_{asset_name}"
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    task.options = opts
    AT.import_asset_tasks([task])

    sm = EAL.load_asset(f"/Game/Art/Meshes/LookDev/SM_{asset_name}")
    if not sm:
        raise RuntimeError(f"Failed importing /Game/Art/Meshes/LookDev/SM_{asset_name}")
    EAL.save_loaded_asset(sm, only_if_is_dirty=False)
    print(f"[STUDIO_MESH] Imported /Game/Art/Meshes/LookDev/SM_{asset_name}")
    return sm


def build_untainted_character_mi(asset_name, tex_d, tex_n, tex_arm):
    master = EAL.load_asset("/Game/Art/Materials/M_AshenCharacter")
    if not master:
        raise RuntimeError("Missing /Game/Art/Materials/M_AshenCharacter")

    mi_name = f"MI_Ashen_{asset_name}"
    mi_path = f"/Game/Art/Materials/{mi_name}"
    if EAL.does_asset_exist(mi_path):
        mi = EAL.load_asset(mi_path)
    else:
        mi = AT.create_asset(mi_name, "/Game/Art/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MAT.set_material_instance_parent(mi, master)
    MAT.clear_all_material_instance_parameters(mi)

    MAT.set_material_instance_texture_parameter_value(mi, "AlbedoMap", tex_d)
    MAT.set_material_instance_texture_parameter_value(mi, "NormalMap", tex_n)
    MAT.set_material_instance_texture_parameter_value(mi, "ARMMap", tex_arm)

    # 100% UNTAINTED PBR: ZERO dark-crush, ZERO warm clay tint, ZERO chalk roughness hack!
    MAT.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    MAT.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "Desaturation", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", 0.24)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMax", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "AOStrength", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", 1.0)

    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[STUDIO_MI] Built untainted {mi_path} (Gain=1.0 Tint=(1,1,1) RoughBias=0.0)")
    return mi


def spawn_primitive(actor_sub, mesh_path, loc, scale, mat, label, rot=None):
    mesh = EAL.load_asset(mesh_path)
    a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot or unreal.Rotator(0, 0, 0))
    a.set_actor_label(label)
    smc = a.static_mesh_component
    smc.set_mobility(unreal.ComponentMobility.MOVABLE)
    smc.set_static_mesh(mesh)
    smc.set_relative_scale3d(scale)
    if mat:
        smc.set_material(0, mat)
    return a


def add_rect_light(actor_sub, label, loc, target, intensity_cd, width, height, color_rgb):
    rot = unreal.MathLibrary.find_look_at_rotation(loc, target)
    a = actor_sub.spawn_actor_from_class(unreal.RectLight, loc, rot)
    a.set_actor_label(label)
    lc = a.rect_light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_intensity(float(intensity_cd))
    lc.set_source_width(float(width))
    lc.set_source_height(float(height))
    lc.set_attenuation_radius(1600.0)
    lc.set_light_color(unreal.LinearColor(color_rgb[0], color_rgb[1], color_rgb[2], 1.0))
    lc.set_cast_shadows(True)
    return a


def build_controlled_studio_level(sm_asset, mi_asset):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    map_path = "/Game/Maps/L_LookDevStudio"
    if EAL.does_asset_exist(map_path):
        if not level_sub.load_level(map_path):
            raise RuntimeError(f"Refusing to proceed: failed to load {map_path}")
        for existing in list(actor_sub.get_all_level_actors()):
            if existing and existing.get_class().get_name() not in ("WorldSettings", "Brush"):
                actor_sub.destroy_actor(existing)
    else:
        if not level_sub.new_level(map_path):
            raise RuntimeError(f"Refusing to proceed: failed to create {map_path}")
    cur_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not cur_world or cur_world.get_name() != "L_LookDevStudio":
        raise RuntimeError(f"SAFETY ABORT: active world is '{cur_world.get_name() if cur_world else None}', expected 'L_LookDevStudio'!")

    studio_master = ensure_studio_simple_master()
    mi_floor = ensure_studio_mi(studio_master, "MI_LookDev_Floor", (0.055, 0.058, 0.064), 0.86, 0.0)
    mi_wall = ensure_studio_mi(studio_master, "MI_LookDev_Backdrop", (0.042, 0.045, 0.050), 0.94, 0.0)
    mi_grey18 = ensure_studio_mi(studio_master, "MI_LookDev_CalibGrey18", (0.18, 0.18, 0.18), 0.85, 0.0)
    mi_satin = ensure_studio_mi(studio_master, "MI_LookDev_CalibSatin", (0.45, 0.45, 0.45), 0.45, 0.0)
    mi_chrome = ensure_studio_mi(studio_master, "MI_LookDev_CalibChrome", (0.92, 0.92, 0.92), 0.06, 1.0)
    mi_scale = ensure_studio_mi(studio_master, "MI_LookDev_ScaleBar", (0.24, 0.25, 0.27), 0.72, 0.0)

    # Neutral dark-grey enclosed studio box (16m x 16m x 8m — zero sky leak!)
    cube = "/Engine/BasicShapes/Cube"
    sphere = "/Engine/BasicShapes/Sphere"
    spawn_primitive(actor_sub, cube, unreal.Vector(0, 0, -50), unreal.Vector(16.0, 16.0, 1.0), mi_floor, "Studio_Floor")
    spawn_primitive(actor_sub, cube, unreal.Vector(0, 0, 800), unreal.Vector(16.0, 16.0, 1.0), mi_wall, "Studio_Ceiling")
    spawn_primitive(actor_sub, cube, unreal.Vector(-800, 0, 375), unreal.Vector(1.0, 16.0, 8.5), mi_wall, "Studio_Wall_NegX")
    spawn_primitive(actor_sub, cube, unreal.Vector(800, 0, 375), unreal.Vector(1.0, 16.0, 8.5), mi_wall, "Studio_Wall_PosX")
    spawn_primitive(actor_sub, cube, unreal.Vector(0, -800, 375), unreal.Vector(16.0, 1.0, 8.5), mi_wall, "Studio_Wall_NegY")
    spawn_primitive(actor_sub, cube, unreal.Vector(0, 800, 375), unreal.Vector(16.0, 1.0, 8.5), mi_wall, "Studio_Wall_PosY")

    # PBR Calibration Trio + 180cm Human Scale Reference Bar (placed cleanly behind/side of turntable)
    spawn_primitive(actor_sub, sphere, unreal.Vector(-180, -135, 22), unreal.Vector(0.36, 0.36, 0.36), mi_grey18, "Calib_Grey18")
    spawn_primitive(actor_sub, sphere, unreal.Vector(-180, -90, 22), unreal.Vector(0.36, 0.36, 0.36), mi_satin, "Calib_Satin")
    spawn_primitive(actor_sub, sphere, unreal.Vector(-180, -45, 22), unreal.Vector(0.36, 0.36, 0.36), mi_chrome, "Calib_Chrome")
    spawn_primitive(actor_sub, cube, unreal.Vector(-185, 20, 90), unreal.Vector(0.18, 0.18, 1.80), mi_scale, "ScaleRef_180cm")

    # Hero asset on center turntable (0, 0, 0), rotated Yaw=180 so snout faces +Y in UE5
    hero = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 180.0))
    hero.set_actor_label(f"Hero_{ASSET_NAME}")
    hsmc = hero.static_mesh_component
    hsmc.set_mobility(unreal.ComponentMobility.MOVABLE)
    hsmc.set_static_mesh(sm_asset)
    hsmc.set_material(0, mi_asset)

    # Compute exact imported bounds in UE5 cm so cameras always frame cleanly!
    origin, extent = hero.get_actor_bounds(False)
    print(f"[STUDIO_HERO] Bounds origin=({origin.x:.1f},{origin.y:.1f},{origin.z:.1f}) extent=({extent.x:.1f},{extent.y:.1f},{extent.z:.1f})")

    # Locked Neutral Exposure PostProcessVolume (min==max==1.0 -> exact 1.0x linear exposure, zero auto-exposure drift!)
    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    ppv.set_actor_label("Studio_PostProcess_Neutral1x")
    ppv.set_editor_property("unbound", True)
    s = ppv.settings
    s.set_editor_property("override_auto_exposure_method", True)
    s.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    s.set_editor_property("override_auto_exposure_min_brightness", True)
    s.set_editor_property("auto_exposure_min_brightness", 1.0)
    s.set_editor_property("override_auto_exposure_max_brightness", True)
    s.set_editor_property("auto_exposure_max_brightness", 1.0)
    s.set_editor_property("override_auto_exposure_bias", True)
    s.set_editor_property("auto_exposure_bias", 0.0)
    s.set_editor_property("override_bloom_intensity", True)
    s.set_editor_property("bloom_intensity", 0.12)
    s.set_editor_property("override_vignette_intensity", True)
    s.set_editor_property("vignette_intensity", 0.0)
    ppv.settings = s

    # Neutral White 3-Point Studio Lighting (6500K, calibrated for locked 1.0x exposure)
    center = unreal.Vector(origin.x, origin.y, origin.z)
    studio_lights = [
        add_rect_light(actor_sub, "Studio_KeyLight", unreal.Vector(220, 200, 230), center, 32.0, 160.0, 160.0, (1.0, 0.99, 0.98)),
        add_rect_light(actor_sub, "Studio_FillLight", unreal.Vector(-250, 140, 170), center, 13.0, 220.0, 180.0, (0.96, 0.98, 1.0)),
        add_rect_light(actor_sub, "Studio_RimLight", unreal.Vector(-70, -260, 210), center, 22.0, 180.0, 120.0, (0.98, 0.99, 1.0)),
        add_rect_light(actor_sub, "Studio_TopSoft", unreal.Vector(0, 0, 340), center, 9.0, 260.0, 260.0, (0.98, 0.99, 1.0)),
    ]

    # PlayerStart so user can also click Play / orbit directly in L_LookDevStudio
    ps = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(220, 160, 110), unreal.MathLibrary.find_look_at_rotation(unreal.Vector(220, 160, 110), center))
    ps.set_actor_label("Studio_ViewStart")

    level_sub.save_current_level()
    print(f"[STUDIO] Saved controlled studio level: {map_path}")
    return hero, origin, extent, studio_lights


def capture_studio_views(hero, origin, extent, studio_lights):
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()

    rt = unreal.RenderingLibrary.create_render_target2d(
        world, 1280, 720, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap_actor = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(200, 150, 120), unreal.Rotator(0, 0, 0))
    cap_comp = cap_actor.capture_component2d
    cap_comp.set_editor_property("texture_target", rt)
    cap_comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cap_comp.set_editor_property("capture_every_frame", False)
    cap_comp.set_editor_property("capture_on_movement", False)
    cap_comp.set_editor_property("always_persist_rendering_state", True)

    # Match locked 1.0x neutral exposure inside SceneCapture2D post-process settings
    pps = cap_comp.post_process_settings
    pps.set_editor_property("override_auto_exposure_method", True)
    pps.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    pps.set_editor_property("override_auto_exposure_min_brightness", True)
    pps.set_editor_property("auto_exposure_min_brightness", 1.0)
    pps.set_editor_property("override_auto_exposure_max_brightness", True)
    pps.set_editor_property("auto_exposure_max_brightness", 1.0)
    pps.set_editor_property("override_auto_exposure_bias", True)
    pps.set_editor_property("auto_exposure_bias", 0.0)
    pps.set_editor_property("override_bloom_intensity", True)
    pps.set_editor_property("bloom_intensity", 0.12)
    cap_comp.post_process_settings = pps

    c = unreal.Vector(origin.x, origin.y, origin.z)
    # Detect upright tall biped vs horizontal quadruped (all Meshy heroes face +Y after Yaw=180)
    is_tall_biped = extent.z >= extent.y * 1.15
    max_d = max(extent.x, extent.y, extent.z) * 2.0

    def shot(filename, loc, tgt, fov=45.0):
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
        rot = unreal.MathLibrary.find_look_at_rotation(loc, tgt)
        cap_actor.set_actor_location_and_rotation(loc, rot, False, True)
        cap_comp.set_editor_property("fov_angle", float(fov))
        for _ in range(8):
            cap_comp.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, filename)
        print(f"[STUDIO_SHOT] {filename} cam=({loc.x:.0f},{loc.y:.0f},{loc.z:.0f}) -> tgt=({tgt.x:.0f},{tgt.y:.0f},{tgt.z:.0f})")

    if is_tall_biped:
        # Upright biped/brute facing +Y, arms along X, height along Z (~2.05 * max_d fits head-to-toe in 16:9)
        head_tgt = unreal.Vector(c.x, c.y + extent.y * 0.15, c.z + extent.z * 0.72)
        cam_34 = unreal.Vector(c.x + max_d * 0.92, c.y + max_d * 1.92, c.z + max_d * 0.10)
        shot("01_34_front_right.png", cam_34, c, fov=46.0)
        shot("02_front_headon.png",   unreal.Vector(c.x, c.y + max_d * 2.15, c.z + max_d * 0.04), c, fov=46.0)
        shot("03_side_scale.png",     unreal.Vector(c.x + max_d * 0.38, c.y + max_d * 2.25, c.z + max_d * 0.04), unreal.Vector(c.x - 45.0, c.y, c.z), fov=50.0)
        shot("04_34_back_left.png",   unreal.Vector(c.x - max_d * 0.95, c.y - max_d * 1.90, c.z + max_d * 0.16), c, fov=46.0)
        shot("05_closeup_head.png",   unreal.Vector(head_tgt.x + max_d * 0.22, head_tgt.y + max_d * 0.78, head_tgt.z + max_d * 0.02), head_tgt, fov=36.0)
    else:
        # Horizontal quadruped facing +Y (snout at +Y, tail at -Y)
        head_tgt = unreal.Vector(c.x, c.y + extent.y * 0.54, c.z + extent.z * 0.30)
        cam_34 = unreal.Vector(c.x + max_d * 1.05, c.y + max_d * 0.72, c.z + max_d * 0.24)
        shot("01_34_front_right.png", cam_34, c, fov=46.0)
        shot("02_front_headon.png",   unreal.Vector(c.x + max_d * 0.20, c.y + max_d * 1.25, c.z + max_d * 0.14), c, fov=46.0)
        shot("03_side_scale.png",     unreal.Vector(c.x + max_d * 1.48, c.y - 10.0,         c.z + max_d * 0.18), unreal.Vector(c.x - 20.0, c.y, c.z + 24.0), fov=52.0)
        shot("04_34_back_left.png",   unreal.Vector(c.x - max_d * 1.05, c.y - max_d * 0.78, c.z + max_d * 0.30), c, fov=46.0)
        shot("05_closeup_head.png",   unreal.Vector(head_tgt.x + max_d * 0.48, head_tgt.y + max_d * 0.36, head_tgt.z + max_d * 0.08), head_tgt, fov=36.0)

    # Shot 6: Realistic Warm Dungeon Torchlight Check (Same Untainted Material!)
    for sl in studio_lights:
        sl.set_actor_hidden_in_game(True)
        sl.rect_light_component.set_visibility(False)
    torch_key = actor_sub.spawn_actor_from_class(unreal.PointLight, unreal.Vector(c.x + max_d * 0.85, c.y + max_d * 0.75, c.z + max_d * 0.55), unreal.Rotator(0, 0, 0))
    torch_key.point_light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    torch_key.point_light_component.set_intensity_units(unreal.LightUnits.CANDELAS)
    torch_key.point_light_component.set_intensity(68.0 if is_tall_biped else 56.0)
    torch_key.point_light_component.set_attenuation_radius(950.0)
    torch_key.point_light_component.set_light_color(unreal.LinearColor(1.0, 0.76, 0.50, 1.0))

    torch_fill = actor_sub.spawn_actor_from_class(unreal.PointLight, unreal.Vector(c.x - max_d * 0.90, c.y - max_d * 0.65, c.z + max_d * 0.60), unreal.Rotator(0, 0, 0))
    torch_fill.point_light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    torch_fill.point_light_component.set_intensity_units(unreal.LightUnits.CANDELAS)
    torch_fill.point_light_component.set_intensity(20.0 if is_tall_biped else 16.0)
    torch_fill.point_light_component.set_attenuation_radius(950.0)
    torch_fill.point_light_component.set_light_color(unreal.LinearColor(0.70, 0.80, 0.96, 1.0))

    shot("06_torchlight_check.png", cam_34, c, fov=46.0)

    # Restore neutral studio lighting cleanly before exiting
    actor_sub.destroy_actor(torch_key)
    actor_sub.destroy_actor(torch_fill)
    actor_sub.destroy_actor(cap_actor)
    for sl in studio_lights:
        sl.set_actor_hidden_in_game(False)
        sl.rect_light_component.set_visibility(True)

    print("LOOKDEV_STUDIO_CAPTURE_PASS")


def main():
    td = import_pbr_texture(os.path.join(TEX_DIR, f"T_Ashen_{ASSET_NAME}_D.png"), f"T_Ashen_{ASSET_NAME}_D", "D")
    tn = import_pbr_texture(os.path.join(TEX_DIR, f"T_Ashen_{ASSET_NAME}_N.png"), f"T_Ashen_{ASSET_NAME}_N", "N")
    ta = import_pbr_texture(os.path.join(TEX_DIR, f"T_Ashen_{ASSET_NAME}_ARM.png"), f"T_Ashen_{ASSET_NAME}_ARM", "ARM")
    mi = build_untainted_character_mi(ASSET_NAME, td, tn, ta)
    sm = import_golden_mesh(FBX_PATH, ASSET_NAME)
    hero, origin, extent, studio_lights = build_controlled_studio_level(sm, mi)
    capture_studio_views(hero, origin, extent, studio_lights)


main()
