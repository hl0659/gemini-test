"""
Ashen Spire - Creature arena builder (/Game/Maps/L_CreatureArena)
==================================================================
A clean, empty 40 m x 40 m floor for creature review stations (goblin pack, 1v1 duel): only the subject is in it.
- Floor: warm mid-grey (not white grey-box) with a darker 2 m grid and a centre cross, so speed, sliding and spacing read.
- Boundary: 60 cm low walls (a soft edge the camera can see over), slightly darker than the floor.
- Light: neutral 6500K studio look (Floor1_Neutral_6500K: no fog, vignette 0, bloom 0.1, AO 0.4, film slope 0.88), a soft
  high key + an opposite fill, fixed exposure so every run reads the same. No sky, no exterior mood.
- Nav: one NavMeshBoundsVolume; the navmesh is generated at runtime (RuntimeGeneration=Dynamic, like L_DungeonGym and
  L_MiniDungeon). No tiles are baked into the map (Review Build #2: the baked L_CombatTestRoom tiles were dropped on load).
- GameMode: AAshenTestRoomGameMode (the allow-listed StartLiveGoblinPack / StartLive1v1Duel spawners; enemies spawn at
  X 620..1100, Y -400..400, floor top Z = 0). Player start at X -700 facing +X, ~13-18 m from the spawns.
Shared helpers: tools/lib/ue5_gym_common.py. Material parent: /Game/Art/Materials/M_LookDev_StudioBase (test room master).

Run headless (editor closed on this checkout):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_build_creature_arena.py -RenderOffScreen -Unattended
  -NoSplash -NoSound -stdout     (prints CREATURE_ARENA_BUILD_PASS on success)
"""

import os
import sys
import unreal

_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
sys.path.insert(0, os.path.join(_REPO, "tools", "lib"))
import ue5_gym_common as gym  # noqa: E402

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
MAP_PATH = "/Game/Maps/L_CreatureArena"
MASTER = "/Game/Art/Materials/M_LookDev_StudioBase"
MAT_DIR = "/Game/Art/Materials/CreatureArena"
HALF = 2000.0        # half arena width (cm)
WALL_H = 60.0
GRID_STEP = 200.0


def _mi(name: str, rgb, roughness: float):
    master = EAL.load_asset(MASTER)
    if not master:
        raise RuntimeError(f"Missing {MASTER} (run tools/ue5_build_combat_test_room.py once)")
    EAL.make_directory(MAT_DIR)
    pkg = f"{MAT_DIR}/{name}"
    mi = EAL.load_asset(pkg) if EAL.does_asset_exist(pkg) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, master)
    MEL.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    MEL.set_material_instance_scalar_parameter_value(mi, "Roughness", float(roughness))
    MEL.set_material_instance_scalar_parameter_value(mi, "Metallic", 0.0)
    MEL.update_material_instance(mi)
    if not EAL.save_loaded_asset(mi, only_if_is_dirty=False):
        raise RuntimeError(f"Failed to save {pkg}")
    return mi


def _directional(actor_sub, label, pitch, yaw, lux, shadows):
    a = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1200), unreal.Rotator(0.0, pitch, yaw))
    a.set_actor_label(label)
    lc = a.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(float(lux))
    lc.set_use_temperature(True)
    lc.set_temperature(6500.0)
    lc.set_cast_shadows(shadows)
    lc.set_editor_property("light_source_angle", 8.0)   # soft studio shadow edge
    return a


def main() -> None:
    world, level_sub, actor_sub = gym.open_or_create_clean_level(MAP_PATH, "L_CreatureArena")
    world.get_world_settings().set_editor_property("default_game_mode", unreal.AshenTestRoomGameMode)
    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    if not cube:
        raise RuntimeError("Missing /Engine/BasicShapes/Cube")
    floor = _mi("MI_Arena_Floor", (0.20, 0.19, 0.17), 0.82)
    grid = _mi("MI_Arena_Grid", (0.11, 0.105, 0.095), 0.85)
    wall = _mi("MI_Arena_Wall", (0.13, 0.125, 0.115), 0.9)
    rot0 = unreal.Rotator(0.0, 0.0, 0.0)
    span = (HALF * 2.0 + 200.0) / 100.0

    # Floor slab (top at Z=0) and low boundary walls just inside its edge.
    gym.spawn_sm(actor_sub, cube, unreal.Vector(0, 0, -25), rot0, unreal.Vector(span, span, 0.5), "Arena_Floor", floor)
    for label, x, y, sx, sy in (("Arena_Wall_North", HALF + 25, 0, 0.5, span), ("Arena_Wall_South", -HALF - 25, 0, 0.5, span),
                                ("Arena_Wall_East", 0, HALF + 25, span, 0.5), ("Arena_Wall_West", 0, -HALF - 25, span, 0.5)):
        gym.spawn_sm(actor_sub, cube, unreal.Vector(x, y, WALL_H / 2), rot0, unreal.Vector(sx, sy, WALL_H / 100.0), label, wall)

    # 2 m grid of flush, collision-free strips (no nav or physics effect), thicker centre cross.
    n = int(HALF // GRID_STEP)
    for i in range(-n, n + 1):
        w = 0.08 if i == 0 else 0.03
        c = i * GRID_STEP
        gym.spawn_sm(actor_sub, cube, unreal.Vector(c, 0, 0.3), rot0, unreal.Vector(w, HALF * 2 / 100.0, 0.005),
                     f"Arena_GridX_{i + n:02d}", grid, no_collision=True)
        gym.spawn_sm(actor_sub, cube, unreal.Vector(0, c, 0.3), rot0, unreal.Vector(HALF * 2 / 100.0, w, 0.005),
                     f"Arena_GridY_{i + n:02d}", grid, no_collision=True)

    # Neutral studio light: soft high key from the player's back-left, weaker opposite fill, no sky or fog.
    _directional(actor_sub, "Arena_Key_6500K", -55.0, 35.0, 6.0, True)
    _directional(actor_sub, "Arena_Fill_6500K", -35.0, -145.0, 2.0, False)
    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 150), rot0)
    ppv.set_actor_label("Arena_PostProcess")
    ppv.set_editor_property("unbound", True)
    pp = ppv.get_editor_property("settings")
    for k, v in (("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM), ("auto_exposure_min_brightness", 1.0),
                 ("auto_exposure_max_brightness", 1.0), ("auto_exposure_bias", -1.0), ("vignette_intensity", 0.0),
                 ("bloom_intensity", 0.1), ("ambient_occlusion_intensity", 0.4), ("film_slope", 0.88), ("film_toe", 0.5),
                 ("white_temp", 6500.0)):
        pp.set_editor_property(f"override_{k}", True)
        pp.set_editor_property(k, v)
    ppv.set_editor_property("settings", pp)

    gym.spawn_navmesh_bounds(actor_sub, unreal.Vector(0, 0, 150), unreal.Vector(HALF / 100.0 + 0.5, HALF / 100.0 + 0.5, 3.0),
                             label="NavMeshBounds_CreatureArena")
    start = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-700, 0, 100), rot0)
    start.set_actor_label("Arena_PlayerStart")

    # Fail closed: exactly one of each singleton, no stray actors.
    counts = {}
    for a in actor_sub.get_all_level_actors():
        counts[a.get_class().get_name()] = counts.get(a.get_class().get_name(), 0) + 1
    for cls in ("NavMeshBoundsVolume", "PlayerStart", "PostProcessVolume"):
        if counts.get(cls, 0) != 1:
            raise RuntimeError(f"{MAP_PATH}: expected 1 {cls}, found {counts.get(cls, 0)}")
    for a in actor_sub.get_all_level_actors():
        if a.get_class().get_name() == "RecastNavMesh" and a.get_actor_bounds(False)[1].x > 1.0:
            raise RuntimeError(f"{MAP_PATH}: {a.get_actor_label()} has baked tiles; nav must be generated at runtime")
    if not level_sub.save_current_level():
        raise RuntimeError(f"Failed to save {MAP_PATH}")
    print(f"[CREATURE_ARENA] CREATURE_ARENA_BUILD_PASS - saved {MAP_PATH} ({sum(counts.values())} actors)")


main()
