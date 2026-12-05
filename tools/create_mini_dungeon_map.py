"""
Creates or updates /Game/Maps/L_MiniDungeon configured for Stage 2 Vertical Slice:
- GameMode Override: AAshenDungeonGameMode (Modular Gothic Crypt + Camp/Soul/Crystal Threshold)
- PlayerStart at Camp Entrance spawn (70, 0, 98) facing +X
- Dynamic Runtime NavMeshBoundsVolume spanning all seeded dungeon routes (incl. 2-story Atrium ramp!)
- Stage 2 Lumen Atmosphere: Volumetric ExponentialHeightFog, Filmic PostProcessVolume
  (Lumen GI + Reflections, grounded exposure, warm-cool shadow contrast, subtle vignette),
  and moody low-fill SkyLight.
"""
import unreal


def ensure_nav_bounds(actor_sub):
    for a in actor_sub.get_all_level_actors():
        if isinstance(a, unreal.NavMeshBoundsVolume):
            actor_sub.destroy_actor(a)

    nav_vol = actor_sub.spawn_actor_from_class(
        unreal.NavMeshBoundsVolume,
        unreal.Vector(2800.0, 0.0, -50.0),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    if not nav_vol:
        raise RuntimeError("Failed to spawn NavMeshBoundsVolume")
    nav_vol.set_actor_label("NavMeshBounds_MiniDungeon")
    nav_vol.set_actor_scale3d(unreal.Vector(85.0, 85.0, 16.0))
    origin, extent = nav_vol.get_actor_bounds(False)
    print(f"[AshenWorld] NavMeshBoundsVolume bounds: origin={origin}, extent={extent}")
    if extent.x < 10.0:
        builder = unreal.CubeBuilder()
        builder.set_editor_property("x", 200.0)
        builder.set_editor_property("y", 200.0)
        builder.set_editor_property("z", 200.0)
        nav_vol.set_editor_property("brush_builder", builder)
    return nav_vol


def ensure_atmosphere(actor_sub):
    ppv = None
    fog = None
    sky = None
    for a in actor_sub.get_all_level_actors():
        if isinstance(a, unreal.PostProcessVolume):
            ppv = a
        elif isinstance(a, unreal.ExponentialHeightFog):
            fog = a
        elif isinstance(a, unreal.SkyLight):
            sky = a

    if not ppv:
        ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 200.0), unreal.Rotator(0.0, 0.0, 0.0))
    if ppv:
        ppv.set_actor_label("PPV_DungeonAtmosphere")
        ppv.set_editor_property("unbound", True)
        settings = ppv.get_editor_property("settings")
        settings.set_editor_property("override_auto_exposure_min_brightness", True)
        settings.set_editor_property("auto_exposure_min_brightness", 0.25)
        settings.set_editor_property("override_auto_exposure_max_brightness", True)
        settings.set_editor_property("auto_exposure_max_brightness", 3.20)
        settings.set_editor_property("override_auto_exposure_bias", True)
        settings.set_editor_property("auto_exposure_bias", 0.0)
        settings.set_editor_property("override_bloom_intensity", True)
        settings.set_editor_property("bloom_intensity", 0.34)
        settings.set_editor_property("override_vignette_intensity", True)
        settings.set_editor_property("vignette_intensity", 0.32)
        settings.set_editor_property("override_dynamic_global_illumination_method", True)
        settings.set_editor_property("dynamic_global_illumination_method", unreal.DynamicGlobalIlluminationMethod.LUMEN)
        settings.set_editor_property("override_reflection_method", True)
        settings.set_editor_property("reflection_method", unreal.ReflectionMethod.LUMEN)
        ppv.set_editor_property("settings", settings)

    if not fog:
        fog = actor_sub.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    if fog:
        fog.set_actor_label("Fog_DungeonDepth")
        fog_comp = fog.get_editor_property("component")
        if fog_comp:
            fog_comp.set_editor_property("fog_density", 0.0040)
            fog_comp.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.015, 0.020, 0.032, 1.0))
            fog_comp.set_editor_property("enable_volumetric_fog", True)
            fog_comp.set_editor_property("volumetric_fog_scattering_distribution", 0.55)
            fog_comp.set_editor_property("volumetric_fog_albedo", unreal.Color(185, 198, 220, 255))
            fog_comp.set_editor_property("volumetric_fog_extinction_scale", 0.72)
            fog_comp.set_editor_property("volumetric_fog_distance", 4800.0)

    if not sky:
        sky = actor_sub.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.0, 0.0, 400.0), unreal.Rotator(0.0, 0.0, 0.0))
    if sky:
        sky.set_actor_label("SkyLight_DungeonAmbient")
        sky_comp = sky.get_editor_property("light_component")
        if sky_comp:
            sky_comp.set_editor_property("intensity", 0.24)
            sky_comp.set_editor_property("light_color", unreal.Color(124, 152, 204, 255))

    print("[AshenWorld] Applied Stage 2 Lumen + Volumetric Fog atmosphere to L_MiniDungeon")


def main():
    map_path = "/Game/Maps/L_MiniDungeon"
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    if unreal.EditorAssetLibrary.does_asset_exist(map_path):
        if not level_sub.load_level(map_path):
            raise RuntimeError(f"Failed to load existing level {map_path}")
        ensure_atmosphere(actor_sub)
        ensure_nav_bounds(actor_sub)
        if not level_sub.save_current_level():
            raise RuntimeError(f"Failed to save updated {map_path}")
        unreal.log(f"[AshenWorld] Updated existing {map_path} with Stage 2 Lumen atmosphere & Dynamic NavMesh!")
        return

    if not level_sub.new_level(map_path):
        raise RuntimeError(f"Failed to create new level at {map_path}")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not world:
        raise RuntimeError("Could not acquire editor world after new_level()")

    ws = world.get_world_settings()
    gm_class = unreal.load_class(None, "/Script/AshenWorld.AshenDungeonGameMode")
    if not gm_class:
        raise RuntimeError("Could not load /Script/AshenWorld.AshenDungeonGameMode")
    ws.set_editor_property("default_game_mode", gm_class)

    ps = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(70.0, 0.0, 98.0), unreal.Rotator(0.0, 0.0, 0.0))
    if ps:
        ps.set_actor_label("Camp_PlayerStart")

    ensure_atmosphere(actor_sub)
    ensure_nav_bounds(actor_sub)

    if not level_sub.save_current_level():
        raise RuntimeError(f"Failed to save {map_path}")

    unreal.log(f"[AshenWorld] Successfully created & saved {map_path}!")


main()
