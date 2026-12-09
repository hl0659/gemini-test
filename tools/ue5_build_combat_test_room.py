"""Build the well-lit Combat Test Room (/Game/Maps/L_CombatTestRoom).

Creates a bright, neutral 6500K fixed-exposure (EV100=0.0) 24m x 24m training hall with:
  - WorldSettings DefaultGameMode = AAshenTestRoomGameMode (no Gauntlet auto-duelist; [G] resets room)
  - Station A (left-center):  AAshenTrainingDummy (PassiveStrike — killable, 3s auto-respawn, 5s auto-heal)
  - Station B (right-center): AAshenTrainingDummy (ParrySparring — rooted in place, swings ONLY inside 240cm ring)
  - Station C (far-right):    4 Chaos-destructible crates (AAshenDestructibleProp)
  - Station D (north-left):   1v1 Live Duel trigger pad (gold; [X] on pad or [V] spawns live Frontliner)
  - Station E (north-right):  1v3 RPG Party trigger pad (crimson; [X] on pad or [N] spawns Frontliner + Skirmisher + Fireball Mage)
  - NavMeshBoundsVolume:      Full 24m x 24m hall coverage so Detour Crowd runs on real baked NavMesh!
  - Visual floor guides:      1m/2m/3m distance strips + 240cm engagement ring around Station B (NoCollision)
  - Left reference alcove:    180cm human-scale pillar + smooth wall-clip test wall

Run headless:
  UnrealEditor-Cmd.exe AshenSpire.uproject -Run=PythonScript -NullRHI -NoSound -Unattended -NoSplash ^
    -Script="tools/ue5_build_combat_test_room.py"
"""
from __future__ import annotations

import math
import unreal

EAL = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

MAP_PATH = "/Game/Maps/L_CombatTestRoom"
MAT_BASE_PATH = "/Game/Art/Materials/M_LookDev_StudioBase"
MAT_DIR = "/Game/Art/Materials/TestRoom"


def _ensure_studio_master():
    if EAL.does_asset_exist(MAT_BASE_PATH):
        return EAL.load_asset(MAT_BASE_PATH)
    mat = AT.create_asset("M_LookDev_StudioBase", "/Game/Art/Materials", unreal.Material, unreal.MaterialFactoryNew())
    bc = MAT.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -260, -120)
    bc.set_editor_property("parameter_name", "BaseColor")
    bc.set_editor_property("default_value", unreal.LinearColor(0.2, 0.2, 0.2, 1.0))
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
    return mat


def _ensure_mi(master, name: str, rgb: tuple[float, float, float], roughness: float, metallic: float = 0.0):
    EAL.make_directory(MAT_DIR)
    pkg = f"{MAT_DIR}/{name}"
    if EAL.does_asset_exist(pkg):
        mi = EAL.load_asset(pkg)
    else:
        mi = AT.create_asset(name, MAT_DIR, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MAT.set_material_instance_parent(mi, master)
    MAT.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    MAT.set_material_instance_scalar_parameter_value(mi, "Roughness", float(roughness))
    MAT.set_material_instance_scalar_parameter_value(mi, "Metallic", float(metallic))
    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    return mi


def _spawn_box(actor_sub, cube_mesh, mat, label: str, loc, scale, rot=(0.0, 0.0, 0.0), collision: bool = True):
    act = actor_sub.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(*loc),
        unreal.Rotator(roll=rot[0], pitch=rot[1], yaw=rot[2]),
    )
    act.set_actor_label(label)
    smc = act.static_mesh_component
    smc.set_static_mesh(cube_mesh)
    smc.set_material(0, mat)
    smc.set_world_scale3d(unreal.Vector(*scale))
    if not collision:
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return act


def _spawn_ring_outline(actor_sub, cube_mesh, mat, prefix: str, center_xy, radius_cm: float, segments: int = 36):
    cx, cy = center_xy
    chord = 2.0 * radius_cm * math.sin(math.pi / segments)
    for i in range(segments):
        ang = (2.0 * math.pi * i) / segments
        px = cx + radius_cm * math.cos(ang)
        py = cy + radius_cm * math.sin(ang)
        yaw_deg = math.degrees(ang) + 90.0
        _spawn_box(
            actor_sub, cube_mesh, mat,
            f"{prefix}_{i:02d}",
            (px, py, 0.6),
            (chord / 100.0, 0.06, 0.012),
            rot=(0.0, 0.0, yaw_deg),
            collision=False,
        )


def main() -> None:
    lvl_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    ed_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)

    if EAL.does_asset_exist(MAP_PATH):
        if not lvl_sub.load_level(MAP_PATH):
            raise RuntimeError(f"Failed loading existing level {MAP_PATH}")
        # Strictly preserve only true level built-ins by exact class name (never isinstance Brush, which skips PostProcessVolume & NavMeshBoundsVolume!)
        keep_exact_class_names = {
            "WorldSettings",
            "DefaultPhysicsVolume",
            "Brush",
            "WorldDataLayers",
            "WorldPartitionMiniMap",
        }
        for act in list(actor_sub.get_all_level_actors()):
            if act is None:
                continue
            if act.get_class().get_name() in keep_exact_class_names:
                continue
            actor_sub.destroy_actor(act)
    else:
        if not lvl_sub.new_level(MAP_PATH):
            raise RuntimeError(f"Failed creating new level {MAP_PATH}")

    world = ed_sub.get_editor_world()
    if world is None:
        raise RuntimeError("No editor world after new_level")

    # Configure WorldSettings -> AAshenTestRoomGameMode
    ws = world.get_world_settings()
    ws.set_editor_property("default_game_mode", unreal.AshenTestRoomGameMode)

    cube = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
    cyl = unreal.load_asset("/Engine/BasicShapes/Cylinder.Cylinder")
    if not cube or not cyl:
        raise RuntimeError("Missing /Engine/BasicShapes Cube or Cylinder")

    master = _ensure_studio_master()
    mi_floor   = _ensure_mi(master, "MI_TestRoom_Floor",     (0.22, 0.23, 0.25), 0.82, 0.0)
    mi_wall    = _ensure_mi(master, "MI_TestRoom_Wall",      (0.44, 0.43, 0.41), 0.85, 0.0)
    mi_ceiling = _ensure_mi(master, "MI_TestRoom_Ceiling",   (0.68, 0.68, 0.70), 0.90, 0.0)
    mi_trim    = _ensure_mi(master, "MI_TestRoom_Trim",      (0.32, 0.34, 0.38), 0.65, 0.05)
    mi_grid    = _ensure_mi(master, "MI_TestRoom_GridLine",  (0.84, 0.82, 0.76), 0.75, 0.0)
    mi_pad_a   = _ensure_mi(master, "MI_TestRoom_PadStrike", (0.20, 0.40, 0.62), 0.70, 0.0)
    mi_pad_b   = _ensure_mi(master, "MI_TestRoom_PadSpar",   (0.74, 0.24, 0.16), 0.70, 0.0)
    mi_pad_d   = _ensure_mi(master, "MI_TestRoom_PadDuel",   (0.80, 0.60, 0.16), 0.65, 0.15)
    mi_pad_e   = _ensure_mi(master, "MI_TestRoom_PadParty",  (0.64, 0.14, 0.34), 0.65, 0.15)
    mi_pillar  = _ensure_mi(master, "MI_TestRoom_ScaleRef",  (0.76, 0.62, 0.24), 0.55, 0.1)

    # 1. Enclosed 24m x 24m x 7m bright training hall (floor top exactly at Z=0)
    _spawn_box(actor_sub, cube, mi_floor,   "Room_Floor",      (0.0, 0.0, -25.0),    (24.0, 24.0, 0.5), collision=True)
    ceil_act = _spawn_box(actor_sub, cube, mi_ceiling, "Room_Ceiling", (0.0, 0.0, 725.0), (24.0, 24.0, 0.5), collision=True)
    # Allow KeyDirectionalLight to pass cleanly through ceiling while keeping bright bounce roof visible
    ceil_act.static_mesh_component.set_editor_property("cast_shadow", False)
    _spawn_box(actor_sub, cube, mi_wall,    "Room_Wall_North", (1225.0, 0.0, 350.0), (0.5, 25.0, 7.5),  collision=True)
    _spawn_box(actor_sub, cube, mi_wall,    "Room_Wall_South", (-1225.0, 0.0, 350.0),(0.5, 25.0, 7.5),  collision=True)
    _spawn_box(actor_sub, cube, mi_wall,    "Room_Wall_East",  (0.0, 1225.0, 350.0), (25.0, 0.5, 7.5),  collision=True)
    _spawn_box(actor_sub, cube, mi_wall,    "Room_Wall_West",  (0.0, -1225.0, 350.0),(25.0, 0.5, 7.5),  collision=True)

    # Corner columns & wainscot trim for strong spatial depth cues
    for sx in (-1120.0, 1120.0):
        for sy in (-1120.0, 1120.0):
            _spawn_box(actor_sub, cube, mi_trim, f"Column_{int(sx)}_{int(sy)}", (sx, sy, 350.0), (1.2, 1.2, 7.0), collision=True)

    # 2. Clean 1m / 2m / 3m floor distance strips (NoCollision -> zero wall-guard interference)
    for dist_m in (1, 2, 3, 4):
        x = -dist_m * 100.0
        _spawn_box(actor_sub, cube, mi_grid, f"FloorGrid_{dist_m}m", (x, 0.0, 0.4), (0.04, 8.0, 0.008), collision=False)
    # Station center lane dividers
    _spawn_box(actor_sub, cube, mi_grid, "FloorLane_Center", (-200.0, 0.0, 0.4), (7.0, 0.04, 0.008), collision=False)

    # Station A pad (Strike Dummy at (0, -220)) & Station B pad + 240cm spar ring (at (0, +220))
    station_a_xy = (0.0, -220.0)
    station_b_xy = (0.0, 220.0)
    station_d_xy = (420.0, -460.0)
    station_e_xy = (420.0,  460.0)
    _spawn_box(actor_sub, cyl, mi_pad_a, "Pad_StationA_Strike", (station_a_xy[0], station_a_xy[1], 0.3), (1.4, 1.4, 0.006), collision=False)
    _spawn_box(actor_sub, cyl, mi_pad_b, "Pad_StationB_Spar",   (station_b_xy[0], station_b_xy[1], 0.3), (1.4, 1.4, 0.006), collision=False)
    _spawn_ring_outline(actor_sub, cube, mi_pad_b, "SparRing240", station_b_xy, 240.0, segments=36)

    # Station D (1v1 Live Duel trigger pad) & Station E (1v3 RPG Party trigger pad) in north arena wing
    _spawn_box(actor_sub, cyl, mi_pad_d, "Pad_StationD_Live1v1Duel",  (station_d_xy[0], station_d_xy[1], 0.3), (2.2, 2.2, 0.006), collision=False)
    _spawn_ring_outline(actor_sub, cube, mi_pad_d, "DuelPadRing190",  station_d_xy, 190.0, segments=28)
    _spawn_box(actor_sub, cyl, mi_pad_e, "Pad_StationE_Live1v3Party", (station_e_xy[0], station_e_xy[1], 0.3), (2.2, 2.2, 0.006), collision=False)
    _spawn_ring_outline(actor_sub, cube, mi_pad_e, "PartyPadRing190", station_e_xy, 190.0, segments=28)
    # North live-combat arena center line & spawn marker ring around (820, 0)
    _spawn_ring_outline(actor_sub, cube, mi_grid, "LiveArenaRing340", (820.0, 0.0), 340.0, segments=36)

    # 180cm scale reference pillar + close wall-clip check wall on player's far-left (out of dummy line of sight)
    _spawn_box(actor_sub, cube, mi_pillar, "RefPillar_180cm", (-420.0, -760.0, 90.0), (0.35, 0.35, 1.80), collision=True)
    _spawn_box(actor_sub, cube, mi_wall,   "WallClipTestWall", (-420.0, -860.0, 150.0), (3.0, 0.35, 3.0), collision=True)

    # 3. Neutral 6500K bright fixed-exposure studio/training-hall lighting
    # Match L_LookDevStudio's locked 1.0x linear exposure (AEM_HISTOGRAM min==max==1.0) so physical
    # camera defaults (EV100~10) never crush the enclosed hall into a dark basement.
    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0.0, 0.0, 150.0), unreal.Rotator(0.0, 0.0, 0.0))
    ppv.set_actor_label("TestRoom_PostProcess")
    ppv.set_editor_property("unbound", True)
    pp = ppv.get_editor_property("settings")
    pp.set_editor_property("override_auto_exposure_method", True)
    pp.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    pp.set_editor_property("override_auto_exposure_min_brightness", True)
    pp.set_editor_property("auto_exposure_min_brightness", 1.0)
    pp.set_editor_property("override_auto_exposure_max_brightness", True)
    pp.set_editor_property("auto_exposure_max_brightness", 1.0)
    pp.set_editor_property("override_auto_exposure_bias", True)
    pp.set_editor_property("auto_exposure_bias", -0.45)
    pp.set_editor_property("override_vignette_intensity", True)
    pp.set_editor_property("vignette_intensity", 0.0)
    pp.set_editor_property("override_bloom_intensity", True)
    pp.set_editor_property("bloom_intensity", 0.35)
    ppv.set_editor_property("settings", pp)

    # 8 overhead 6500K softbox RectLights (including 2 over the north live-arena wing)
    overhead_coords = [
        (-520.0, -320.0), (-520.0, 320.0),
        (-160.0, -320.0), (-160.0, 320.0),
        (200.0,  -320.0), (200.0,  320.0),
        (740.0,  -340.0), (740.0,  340.0),
    ]
    for idx, (lx, ly) in enumerate(overhead_coords):
        rl = actor_sub.spawn_actor_from_class(unreal.RectLight, unreal.Vector(lx, ly, 600.0), unreal.Rotator(0.0, -90.0, 0.0))
        rl.set_actor_label(f"OverheadSoftbox_{idx + 1}")
        lc = rl.rect_light_component
        lc.set_mobility(unreal.ComponentMobility.MOVABLE)
        lc.set_intensity_units(unreal.LightUnits.CANDELAS)
        lc.set_intensity(85.0)
        lc.set_attenuation_radius(2800.0)
        lc.set_source_width(380.0)
        lc.set_source_height(380.0)
        lc.set_editor_property("use_temperature", True)
        lc.set_editor_property("temperature", 6500.0)
        lc.set_editor_property("cast_shadows", idx in (2, 3))

    # 2 angled front-fill softboxes behind player so dark gambesons, faces, and 1P gauntlets/swords never crush to black
    front_fills = [
        ("FrontFill_StationA", unreal.Vector(-680.0, -260.0, 260.0), unreal.Vector(0.0, -220.0, 120.0)),
        ("FrontFill_StationB", unreal.Vector(-680.0,  260.0, 260.0), unreal.Vector(0.0,  220.0, 120.0)),
    ]
    for label, pos, aim in front_fills:
        rot = unreal.MathLibrary.find_look_at_rotation(pos, aim)
        fl = actor_sub.spawn_actor_from_class(unreal.RectLight, pos, rot)
        fl.set_actor_label(label)
        flc = fl.rect_light_component
        flc.set_mobility(unreal.ComponentMobility.MOVABLE)
        flc.set_intensity_units(unreal.LightUnits.CANDELAS)
        flc.set_intensity(42.0)
        flc.set_attenuation_radius(2200.0)
        flc.set_source_width(320.0)
        flc.set_source_height(240.0)
        flc.set_editor_property("use_temperature", True)
        flc.set_editor_property("temperature", 6300.0)
        flc.set_editor_property("cast_shadows", False)

    # Angled key DirectionalLight (ceiling has cast_shadow=False) for crisp blade bevels & grounded shadows
    dl = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, 0.0, 620.0), unreal.Rotator(0.0, -48.0, -32.0))
    dl.set_actor_label("KeyDirectionalLight")
    dlc = dl.light_component
    dlc.set_mobility(unreal.ComponentMobility.MOVABLE)
    dlc.set_editor_property("intensity", 3.2)
    dlc.set_editor_property("use_temperature", True)
    dlc.set_editor_property("temperature", 6200.0)
    dlc.set_editor_property("cast_shadows", True)

    # Neutral fill SkyLight so shadow undersides remain readable
    sl = actor_sub.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.0, 0.0, 500.0), unreal.Rotator(0.0, 0.0, 0.0))
    sl.set_actor_label("NeutralFillSkyLight")
    slc = sl.light_component
    slc.set_editor_property("real_time_capture", False)
    slc.set_editor_property("intensity", 1.2)

    # 4. PlayerStart facing +X straight between Station A (left) and Station B (right)
    ps = actor_sub.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-420.0, 0.0, 96.0), unreal.Rotator(0.0, 0.0, 0.0))
    ps.set_actor_label("TestRoom_PlayerStart")

    # 5. Station A: Passive Strike Dummy (killable, 3s auto-respawn, 5s auto-heal, never chases or swings)
    dummy_a = actor_sub.spawn_actor_from_class(
        unreal.AshenTrainingDummy,
        unreal.Vector(station_a_xy[0], station_a_xy[1], 96.0),
        unreal.Rotator(0.0, 0.0, 180.0),
    )
    dummy_a.set_actor_label("StationA_StrikeDummy")
    dummy_a.set_editor_property("dummy_mode", unreal.AshenDummyMode.PASSIVE_STRIKE)
    dummy_a.set_editor_property("enemy_display_name", "STRIKE DUMMY (KILLABLE)")
    dummy_a.set_editor_property("auto_respawn_seconds", 3.0)
    dummy_a.set_editor_property("auto_heal_idle_seconds", 5.0)

    # 6. Station B: Stationary Proximity-Gated Parry/Block Sparring Dummy (swings ONLY when player is inside 240cm ring!)
    dummy_b = actor_sub.spawn_actor_from_class(
        unreal.AshenTrainingDummy,
        unreal.Vector(station_b_xy[0], station_b_xy[1], 96.0),
        unreal.Rotator(0.0, 0.0, 180.0),
    )
    dummy_b.set_actor_label("StationB_ParrySparringDummy")
    dummy_b.set_editor_property("dummy_mode", unreal.AshenDummyMode.PARRY_SPARRING)
    dummy_b.set_editor_property("enemy_display_name", "PARRY / BLOCK DUMMY (STEP IN RED RING)")
    dummy_b.set_editor_property("spar_engage_radius_cm", 240.0)
    dummy_b.set_editor_property("spar_disengage_radius_cm", 270.0)
    dummy_b.set_editor_property("spar_swing_interval_seconds", 1.0)

    # 7. Station C: 4 Destructible Chaos Crates on far-right (all grounded at Z=52) for cleave/shatter testing
    for ci, (cx, cy, cz) in enumerate([
        (240.0, 560.0, 52.0),
        (345.0, 560.0, 52.0),
        (240.0, 665.0, 52.0),
        (345.0, 665.0, 52.0),
    ]):
        crate = actor_sub.spawn_actor_from_class(
            unreal.AshenDestructibleProp,
            unreal.Vector(cx, cy, cz),
            unreal.Rotator(0.0, 0.0, 15.0 * ci),
        )
        crate.set_actor_label(f"StationC_ChaosCrate_{ci + 1}")

    # 7b. Floor 1 Monster Color-Validation Wall along bright West wall (Y = -980, facing +Y toward center hall):
    # Plain ASkeletalMeshActor display models with NoCollision & bCanEverAffectNavigation=false so they NEVER
    # interfere with TActorIterator<AAshenEnemyCharacter>, Fireball detonation, or NavMesh arena paths.
    display_specs = [
        ("ColorWall_GoblinSwarmer",   "/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1",
         None, None, (-240.0, -980.0, 0.0), 0.0),
        ("ColorWall_GoblinShaman",    "/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1",
         "/Game/Art/Characters/Monsters/Goblin_Floor1/MI_Ashen_Goblin_Shaman",
         "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinShamanStaff_01", (-60.0, -980.0, 0.0), 0.0),
        ("ColorWall_AshHound",        "/Game/Art/Characters/Monsters/SKM_Monster_AshHound/SKM_Monster_AshHound",
         None, None, (150.0, -980.0, 0.0), 0.0),
        ("ColorWall_HighlandTroll",   "/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll",
         None, None, (410.0, -980.0, 0.0), 0.0),
    ]
    # Neutral matte backing strip & dedicated 6500K front-fill RectLight on the Monster Color Wall
    _spawn_box(actor_sub, cube, mi_trim, "ColorWall_PlinthStrip", (85.0, -980.0, 0.5), (9.2, 2.2, 0.01), collision=False)
    cw_light_pos = unreal.Vector(85.0, -640.0, 220.0)
    cw_light_rot = unreal.MathLibrary.find_look_at_rotation(cw_light_pos, unreal.Vector(85.0, -980.0, 110.0))
    cw_light = actor_sub.spawn_actor_from_class(unreal.RectLight, cw_light_pos, cw_light_rot)
    cw_light.set_actor_label("ColorWall_FrontFillLight")
    cw_lc = cw_light.rect_light_component
    cw_lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    cw_lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    cw_lc.set_intensity(55.0)
    cw_lc.set_attenuation_radius(1400.0)
    cw_lc.set_source_width(680.0)
    cw_lc.set_source_height(220.0)
    cw_lc.set_editor_property("use_temperature", True)
    cw_lc.set_editor_property("temperature", 6500.0)
    cw_lc.set_editor_property("cast_shadows", False)

    for label, skm_path, mat_override_path, weapon_sm_path, loc, yaw_deg in display_specs:
        skm = EAL.load_asset(skm_path)
        if not isinstance(skm, unreal.SkeletalMesh):
            raise RuntimeError(f"ColorWall missing required SkeletalMesh: {skm_path}")
        disp = actor_sub.spawn_actor_from_class(
            unreal.SkeletalMeshActor,
            unreal.Vector(*loc),
            unreal.Rotator(0.0, 0.0, yaw_deg),
        )
        disp.set_actor_label(label)
        smc = disp.skeletal_mesh_component
        smc.set_skeletal_mesh_asset(skm)
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        smc.set_editor_property("can_ever_affect_navigation", False)
        smc.set_editor_property("receives_decals", False)
        if mat_override_path:
            mi_ov = EAL.load_asset(mat_override_path)
            if not mi_ov:
                raise RuntimeError(f"ColorWall missing required MaterialOverride: {mat_override_path}")
            for mi_idx in range(smc.get_num_materials()):
                smc.set_material(mi_idx, mi_ov)
        if weapon_sm_path:
            w_sm = EAL.load_asset(weapon_sm_path)
            if not w_sm:
                raise RuntimeError(f"ColorWall missing required weapon StaticMesh: {weapon_sm_path}")
            w_act = actor_sub.spawn_actor_from_class(
                unreal.StaticMeshActor,
                unreal.Vector(loc[0] + 54.0, loc[1] + 22.0, 62.5),
                unreal.Rotator(0.0, 0.0, yaw_deg),
            )
            w_act.set_actor_label(f"{label}_StaffDisplay")
            w_act.static_mesh_component.set_static_mesh(w_sm)
            w_act.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            w_act.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)

    # 8. Fail-closed full-room BSP NavMeshBoundsVolume + real NavMesh build + ProjectPointToNavigation verification
    verify_pts = [
        unreal.Vector(0.0, 0.0, 50.0),
        unreal.Vector(420.0, -460.0, 50.0),
        unreal.Vector(420.0,  460.0, 50.0),
        unreal.Vector(820.0, 0.0, 50.0),
    ]
    nav_ok = unreal.AshenEnemyAIBuilder.build_and_verify_nav_mesh(
        world,
        unreal.Vector(0.0, 0.0, 120.0),
        unreal.Vector(2350.0, 2350.0, 500.0),
        verify_pts,
    )
    if not nav_ok:
        raise RuntimeError("BuildAndVerifyNavMesh failed — L_CombatTestRoom lacks walkable NavMesh")

    # Fail-closed singleton volume invariant (catches any duplicate PostProcessVolume or NavMeshBoundsVolume pileup)
    all_actors = list(actor_sub.get_all_level_actors())
    ppv_count = sum(1 for a in all_actors if a and a.get_class().get_name() == "PostProcessVolume")
    nav_count = sum(1 for a in all_actors if a and a.get_class().get_name() == "NavMeshBoundsVolume")
    if ppv_count != 1 or nav_count != 1:
        raise RuntimeError(f"Duplicate/missing volumes in {MAP_PATH}: PostProcessVolume={ppv_count} (expected 1), NavMeshBoundsVolume={nav_count} (expected 1)")

    if not lvl_sub.save_current_level():
        raise RuntimeError(f"Failed saving {MAP_PATH}")

    print(f"TEST_ROOM_BUILT_OK map={MAP_PATH} ppv={ppv_count} nav_vol={nav_count} nav_verified={len(verify_pts)}")


if __name__ == "__main__":
    main()
