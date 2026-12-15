"""
Ashen Spire — Shared UE 5.8 Look-Dev & Survival Dungeon Gym Library
===================================================================
Eliminates 400+ lines of duplicated boilerplate across vN gym scripts.
Any new asset/VFX/enemy look-dev gym should import this library and stay <= 120 lines!
"""

import math
import os
import shutil
import subprocess
import tempfile
import time
import unreal
import sys

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # tools/
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)

EAL = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()


def run_qa_health_gate(out_json: str, stills_dir: str = None, frames_dir: str = None, pattern: str = "f_*.png"):
    """Fail-closed check that expected PNG captures were actually written (visual quality is judged by human eyes in PIE)."""
    import glob
    target_dir = frames_dir or stills_dir
    if not target_dir or not os.path.isdir(target_dir):
        raise RuntimeError(f"Capture directory missing: {target_dir}")
    glob_pat = os.path.join(target_dir, pattern if frames_dir else "*.png")
    pngs = glob.glob(glob_pat)
    if not pngs:
        raise RuntimeError(f"No PNG captures found matching {glob_pat}")


def import_texture_2d(src_path: str, dest_dir: str, asset_name: str, srgb: bool = True, compression=None, address=None):
    """Imports (replacing) a PNG as a Texture2D; optional compression settings and X/Y address mode (e.g. TA_CLAMP)."""
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing texture file: {src_path}")
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = False
    AT.import_asset_tasks([task])

    tex_path = f"{dest_dir}/{asset_name}"
    tex = EAL.load_asset(tex_path)
    if not tex:
        raise RuntimeError(f"Failed to import texture: {tex_path}")
    tex.set_editor_property("srgb", bool(srgb))
    if compression is not None:
        tex.set_editor_property("compression_settings", compression)
    if address is not None:
        tex.set_editor_property("address_x", address)
        tex.set_editor_property("address_y", address)
    EAL.save_loaded_asset(tex, only_if_is_dirty=False)
    print(f"[GYM_TEX] Imported {tex_path} (srgb={srgb})")
    return tex


def import_static_mesh(src_path: str, dest_dir: str, asset_name: str, mi_map: dict, enable_nanite: bool = False, simple_physics: bool = False):
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing mesh file: {src_path}")
    final_path = f"{dest_dir}/{asset_name}"
    if EAL.does_asset_exist(final_path):
        EAL.delete_asset(final_path)

    im = unreal.InterchangeManager.get_interchange_manager_scripted()
    src = im.create_source_data(src_path)
    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    mesh_pipe = pipeline.mesh_pipeline
    mat_pipe = pipeline.material_pipeline
    enum_cls = type(mesh_pipe.get_editor_property("combine_static_meshes_behavior"))
    mesh_pipe.set_editor_property("combine_static_meshes_behavior", enum_cls.ALL)
    mesh_pipe.import_static_meshes = True
    mesh_pipe.build_nanite = bool(enable_nanite)
    try:
        mesh_pipe.set_editor_property("import_collision", True)
        mesh_pipe.set_editor_property("import_collision_according_to_mesh_name", True)
        mesh_pipe.set_editor_property("one_convex_hull_per_ucx", True)
    except Exception:
        pass
    try:
        pipeline.common_meshes_properties.recompute_normals = False
        pipeline.common_meshes_properties.recompute_tangents = True
    except Exception:
        pass
    mat_pipe.import_materials = False

    params = unreal.ImportAssetParameters()
    params.is_automated = True
    params.replace_existing = True
    params.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    imported = im.import_asset(dest_dir, src, params)
    sms = [a for a in imported if isinstance(a, unreal.StaticMesh)]
    if len(sms) != 1:
        raise RuntimeError(f"Expected 1 StaticMesh for {asset_name}, got {len(sms)}")
    mesh = sms[0]
    cur_pkg = mesh.get_path_name().split(".")[0]
    if cur_pkg != final_path:
        EAL.rename_asset(cur_pkg, final_path)
        mesh = EAL.load_asset(final_path)

    bindings = []
    for idx, sm_mat in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(sm_mat.material_slot_name)
        bound = next((mi for k, mi in mi_map.items() if k in slot and mi is not None), None)
        if bound:
            mesh.set_material(idx, bound)
            bindings.append(f"[{idx}] {slot}->{bound.get_name()}")
        else:
            bindings.append(f"[{idx}] {slot}->UNMATCHED")

    try:
        bs = mesh.get_editor_property("body_setup")
        if simple_physics:
            if bs:
                bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AND_COMPLEX)
            sm_lib = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
            if sm_lib.get_simple_collision_count(mesh) == 0:
                sm_lib.add_simple_collisions(mesh, unreal.ScriptCollisionShapeType.BOX)
    except Exception as exc:
        print(f"[GYM_WARN] Collision note on {asset_name}: {exc}")

    EAL.save_loaded_asset(mesh, only_if_is_dirty=False)
    print(f"[GYM_MESH] {final_path} mats={bindings}")
    return mesh


def load_survival_kit_meshes() -> dict:
    """Loads all signed-off Floor 1 Survival Dungeon modular kit & Gate 2 prop meshes (read-only)."""
    v2 = "/Game/Art/Meshes/DungeonDecayV2"
    v3 = "/Game/Art/Meshes/DungeonV3"
    v5 = "/Game/Art/Meshes/DungeonV5"
    meshes = {
        "floor":        EAL.load_asset(f"{v2}/SM_DungeonV2_Floor_400"),
        "wall":         EAL.load_asset(f"{v2}/SM_DungeonV2_Wall_400"),
        "outcrop":      EAL.load_asset(f"{v2}/SM_DungeonV2_RockOutcrop_01"),
        "rubble":       EAL.load_asset(f"{v2}/SM_DungeonV2_RubbleDrift_01"),
        "buttress":     EAL.load_asset(f"{v2}/SM_DungeonV2_RuinButtress_01"),
        "floor_rubble": EAL.load_asset(f"{v2}/SM_DungeonV2_FloorRubble_01"),
        "broken_slab":  EAL.load_asset(f"{v2}/SM_DungeonV2_BrokenSlab_01"),
        "ceiling":      EAL.load_asset(f"{v3}/SM_DungeonV3_Ceiling_400"),
        "door":         EAL.load_asset(f"{v3}/SM_DungeonV3_DoorArch_400"),
        "sconce":       EAL.load_asset(f"{v5}/SM_DungeonV5_IronTorchSconce_01"),
        "crate":        EAL.load_asset(f"{v5}/SM_DungeonV5_WoodenCrate_01"),
        "debris":       [EAL.load_asset(f"{v5}/SM_DungeonV5_CrateDebris_0{i}") for i in range(1, 5)],
    }
    for k, v in meshes.items():
        if v is None or (isinstance(v, list) and any(x is None for x in v)):
            raise RuntimeError(f"Missing required Survival Kit mesh '{k}'")
    return meshes


def open_or_create_clean_level(map_path: str, expected_name: str):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if EAL.does_asset_exist(map_path):
        if not level_sub.load_level(map_path):
            raise RuntimeError(f"Failed to load {map_path}")
        for a in list(actor_sub.get_all_level_actors()):
            if a and a.get_class().get_name() not in ("WorldSettings", "Brush"):
                actor_sub.destroy_actor(a)
    else:
        if not level_sub.new_level(map_path):
            raise RuntimeError(f"Failed to create {map_path}")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_name() != expected_name:
        raise RuntimeError(f"SAFETY ABORT: active world is '{world.get_name() if world else None}', expected '{expected_name}'!")
    ws = world.get_world_settings()
    if ws:
        ws.set_editor_property("default_game_mode", unreal.GameModeBase)
    return world, level_sub, actor_sub


def spawn_sm(actor_sub, mesh, loc, rot, scale, label, mat_override=None, no_collision=False):
    a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    a.set_actor_label(label)
    smc = a.static_mesh_component
    smc.set_mobility(unreal.ComponentMobility.STATIC)
    smc.set_static_mesh(mesh)
    smc.set_world_scale3d(scale)
    if mat_override:
        smc.set_material(0, mat_override)
    if no_collision:
        smc.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return a


def add_rect_light(actor_sub, label, loc, target, intensity_cd, width, height, color_rgb, radius=1800.0, cast_shadows=True, vol_scatter=0.0):
    rot = unreal.MathLibrary.find_look_at_rotation(loc, target)
    a = actor_sub.spawn_actor_from_class(unreal.RectLight, loc, rot)
    a.set_actor_label(label)
    lc = a.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_intensity(float(intensity_cd))
    lc.set_source_width(float(width))
    lc.set_source_height(float(height))
    lc.set_attenuation_radius(float(radius))
    lc.set_light_color(unreal.LinearColor(color_rgb[0], color_rgb[1], color_rgb[2], 1.0))
    lc.set_cast_shadows(cast_shadows)
    lc.set_volumetric_scattering_intensity(float(vol_scatter))
    return a


def add_point_light(actor_sub, label, loc, intensity_cd, radius, color_rgb, source_r=10.0, cast_shadows=True, temperature=None, vol_scatter=1.0):
    a = actor_sub.spawn_actor_from_class(unreal.PointLight, loc, unreal.Rotator(0, 0, 0))
    a.set_actor_label(label)
    lc = a.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_intensity(float(intensity_cd))
    lc.set_attenuation_radius(float(radius))
    lc.set_source_radius(float(source_r))
    lc.set_soft_source_radius(float(source_r * 1.4))
    lc.set_light_color(unreal.LinearColor(color_rgb[0], color_rgb[1], color_rgb[2], 1.0))
    if temperature is not None:
        lc.set_use_temperature(True)
        lc.set_temperature(float(temperature))
    lc.set_cast_shadows(cast_shadows)
    lc.set_volumetric_scattering_intensity(float(vol_scatter))
    return a


def spawn_torch(actor_sub, sconce_mesh, flame_mesh, loc, yaw_deg, label, lit=True, intensity_cd=13.5, radius=680.0, temp_k=2040.0, vol_scatter=1.35, source_r=16.0, flame_scale=1.0, smoke_mesh=None, haze_mesh=None):
    a = actor_sub.spawn_actor_from_class(unreal.AshenTorchActor, loc, unreal.Rotator(0.0, 0.0, float(yaw_deg)))
    a.set_actor_label(label)
    if a.sconce_mesh and sconce_mesh:
        a.sconce_mesh.set_static_mesh(sconce_mesh)
    if a.flame_mesh and flame_mesh:
        a.flame_mesh.set_static_mesh(flame_mesh)
    if smoke_mesh and getattr(a, "smoke_mesh", None):
        a.smoke_mesh.set_static_mesh(smoke_mesh)
    if haze_mesh and getattr(a, "heat_haze_mesh", None):
        a.heat_haze_mesh.set_static_mesh(haze_mesh)
    a.set_editor_property("lit", bool(lit))
    a.set_editor_property("base_intensity_cd", float(intensity_cd))
    a.set_editor_property("light_radius_cm", float(radius))
    a.set_editor_property("base_temperature_k", float(temp_k))
    a.set_editor_property("volumetric_scatter", float(vol_scatter))
    a.set_editor_property("light_source_radius_cm", float(source_r))
    a.set_editor_property("flame_scale", float(flame_scale))
    a.apply_torch_settings()
    return a


def spawn_destructible_crate(actor_sub, crate_mesh, loc, yaw_deg, scale_f, label):
    a = actor_sub.spawn_actor_from_class(unreal.AshenDestructibleProp, loc, unreal.Rotator(0.0, 0.0, float(yaw_deg)))
    a.set_actor_label(label)
    a.set_actor_scale3d(unreal.Vector(scale_f, scale_f, scale_f))
    if a.prop_mesh and crate_mesh:
        a.prop_mesh.set_static_mesh(crate_mesh)
    a.set_editor_property("max_health", 42.0)
    a.set_editor_property("mass_kg", 28.0 * (scale_f ** 2))
    a.set_editor_property("debris_spawn_count", 7)
    return a


def apply_oppressive_pp(settings_obj):
    props = {
        "override_auto_exposure_method": True,
        "auto_exposure_method": unreal.AutoExposureMethod.AEM_HISTOGRAM,
        "override_auto_exposure_min_brightness": True,
        "auto_exposure_min_brightness": 1.0,
        "override_auto_exposure_max_brightness": True,
        "auto_exposure_max_brightness": 1.0,
        "override_auto_exposure_bias": True,
        "auto_exposure_bias": 0.10,
        "override_film_slope": True,
        "film_slope": 0.90,
        "override_film_toe": True,
        "film_toe": 0.56,
        "override_ambient_occlusion_intensity": True,
        "ambient_occlusion_intensity": 0.78,
        "override_ambient_occlusion_radius": True,
        "ambient_occlusion_radius": 140.0,
        "override_bloom_intensity": True,
        "bloom_intensity": 0.30,
        "override_vignette_intensity": True,
        "vignette_intensity": 0.36,
    }
    for k, v in props.items():
        settings_obj.set_editor_property(k, v)
    return settings_obj


def build_survival_chamber_and_corridor(actor_sub, meshes: dict, origin_y: float, prefix: str, corr_bays: int = 4, interactive_crates: bool = True):
    """Spawns the signed-off Gate 1/2 Survival Dungeon chamber + jagged portal + 16m corridor + crates."""
    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    mi_backdrop = EAL.load_asset("/Game/Art/Materials/MI_LookDev_Backdrop")

    # Outer light blocker shell
    sx = 2800.0 if corr_bays >= 4 else 2000.0
    cx = -400.0 if corr_bays >= 4 else 0.0
    for lbl, loc, sc in [
        (f"{prefix}_OuterFloor", unreal.Vector(cx, origin_y + 400.0, -80.0), unreal.Vector(sx / 100.0, 12.0, 1.0)),
        (f"{prefix}_OuterCeil",  unreal.Vector(cx, origin_y + 400.0, 525.0), unreal.Vector(sx / 100.0, 12.0, 1.0)),
        (f"{prefix}_OuterNegX",  unreal.Vector(cx - sx * 0.5, origin_y + 400.0, 230.0), unreal.Vector(1.0, 12.0, 6.0)),
        (f"{prefix}_OuterNegY",  unreal.Vector(cx, origin_y - 200.0, 230.0), unreal.Vector(sx / 100.0, 1.0, 6.0)),
        (f"{prefix}_OuterPosY",  unreal.Vector(cx, origin_y + 1000.0, 230.0), unreal.Vector(sx / 100.0, 1.0, 6.0)),
    ]:
        a = spawn_sm(actor_sub, cube, loc, unreal.Rotator(0, 0, 0), sc, lbl, mi_backdrop, no_collision=True)
        if prefix == "Dungeon" and not lbl.endswith("OuterFloor"):
            a.tags = [unreal.Name("LookDevRoof")]

    # 2x2 Chamber floor & sagging ceiling
    for ix in range(2):
        for iy in range(2):
            px, py = 200.0 + ix * 400.0, origin_y + 200.0 + iy * 400.0
            spawn_sm(actor_sub, meshes["floor"], unreal.Vector(px, py, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), f"{prefix}_Floor_{ix}_{iy}")
            ca = spawn_sm(actor_sub, meshes["ceiling"], unreal.Vector(px, py, 0.0), unreal.Rotator(0, 0, 0.0 if (ix + iy) % 2 == 0 else 180.0), unreal.Vector(1, 1, 1), f"{prefix}_Ceiling_{ix}_{iy}")
            if prefix == "Dungeon":
                ca.tags = [unreal.Name("LookDevRoof")]

    # Walls + Doorway Arch
    spawn_sm(actor_sub, meshes["door"], unreal.Vector(0.0, origin_y + 200.0, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), f"{prefix}_DoorArch_Main")
    spawn_sm(actor_sub, meshes["wall"], unreal.Vector(0.0, origin_y + 600.0, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), f"{prefix}_WallWest_North")
    for ix in range(2):
        spawn_sm(actor_sub, meshes["wall"], unreal.Vector(200.0 + ix * 400.0, origin_y, 0.0), unreal.Rotator(0, 0, 90), unreal.Vector(1, 1, 1), f"{prefix}_WallSouth_{ix}")
        spawn_sm(actor_sub, meshes["wall"], unreal.Vector(200.0 + ix * 400.0, origin_y + 800.0, 0.0), unreal.Rotator(0, 0, -90), unreal.Vector(1, 1, 1), f"{prefix}_WallNorth_{ix}")
    spawn_sm(actor_sub, meshes["wall"], unreal.Vector(800.0, origin_y + 200.0, 0.0), unreal.Rotator(0, 0, 180), unreal.Vector(1, 1, 1), f"{prefix}_WallEast_South")

    # Corridor bays
    for ic in range(corr_bays):
        px, py = -200.0 - ic * 400.0, origin_y + 200.0
        spawn_sm(actor_sub, meshes["floor"], unreal.Vector(px, py, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), f"{prefix}_CorrFloor_{ic}")
        spawn_sm(actor_sub, meshes["ceiling"], unreal.Vector(px, py, 0.0), unreal.Rotator(0, 0, 180.0 if (ic % 2 == 1) else 0.0), unreal.Vector(1, 1, 1), f"{prefix}_CorrCeil_{ic}")
        spawn_sm(actor_sub, meshes["wall"], unreal.Vector(px, origin_y, 0.0), unreal.Rotator(0, 0, 90), unreal.Vector(1, 1, 1), f"{prefix}_CorrWallS_{ic}")
        spawn_sm(actor_sub, meshes["wall"], unreal.Vector(px, origin_y + 400.0, 0.0), unreal.Rotator(0, 0, -90), unreal.Vector(1, 1, 1), f"{prefix}_CorrWallN_{ic}")
    end_x = -corr_bays * 400.0
    spawn_sm(actor_sub, meshes["wall"], unreal.Vector(end_x, origin_y + 200.0, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), f"{prefix}_CorrEndWall")

    # Stone outcrops, buttresses & floor rubble
    for key, loc, yaw, sc, lbl in [
        ("outcrop",      unreal.Vector(14, origin_y + 14, 0),       22,  (1.05, 1.0, 1.0),  "RockSW"),
        ("outcrop",      unreal.Vector(14, origin_y + 786, 0),      118, (1.15, 1.05, 1.0), "RockNW"),
        ("outcrop",      unreal.Vector(786, origin_y + 14, 0),      205, (1.0, 1.05, 1.0),  "RockSE"),
        ("buttress",     unreal.Vector(6, origin_y + 400, 0),       0,   (1.0, 1.0, 1.0),   "ButtressDoorSeam"),
        ("buttress",     unreal.Vector(400, origin_y + 6, 0),       90,  (1.0, 1.0, 1.0),   "ButtressSouth"),
        ("buttress",     unreal.Vector(400, origin_y + 794, 0),     -90, (1.0, 1.0, 1.0),   "ButtressNorth"),
        ("rubble",       unreal.Vector(0, origin_y + 635, 0),       5,   (0.84, 0.76, 0.84),"CollapseWest"),
        ("rubble",       unreal.Vector(545, origin_y, 0),           86,  (0.76, 0.72, 0.74),"CollapseSouth"),
        ("floor_rubble", unreal.Vector(285, origin_y + 515, 0),     28,  (1.0, 0.95, 0.92), "FloorRubble_1"),
        ("floor_rubble", unreal.Vector(465, origin_y + 150, 0),     142, (0.88, 0.84, 0.82),"FloorRubble_2"),
        ("broken_slab",  unreal.Vector(355, origin_y + 605, 0),     16,  (0.95, 0.95, 0.82),"BrokenSlab_1"),
        ("outcrop",      unreal.Vector(end_x + 16, origin_y + 18, 0),  35,  (1.15, 1.05, 1.0), "CorrRockEndS"),
        ("outcrop",      unreal.Vector(end_x + 16, origin_y + 382, 0), 125, (1.08, 1.12, 1.0), "CorrRockEndN"),
        ("rubble",       unreal.Vector(end_x + 10, origin_y + 115, 0), 6,   (0.82, 0.72, 0.80),"CorrEndCollapse"),
        ("floor_rubble", unreal.Vector(-340, origin_y + 290, 0),    64,  (0.82, 0.80, 0.76),"CorrFloorRubble_1"),
    ]:
        spawn_sm(actor_sub, meshes[key], loc, unreal.Rotator(0, 0, yaw), unreal.Vector(*sc), f"{prefix}_{lbl}")

    for ic in range(1, corr_bays):
        bx = -ic * 400.0
        if ic % 2 == 1:
            spawn_sm(actor_sub, meshes["buttress"], unreal.Vector(bx, origin_y + 8.0, 0.0), unreal.Rotator(0, 0, 90), unreal.Vector(0.96, 0.96, 1.0), f"{prefix}_CorrButtressS_{ic}")
        else:
            spawn_sm(actor_sub, meshes["buttress"], unreal.Vector(bx, origin_y + 392.0, 0.0), unreal.Rotator(0, 0, -90), unreal.Vector(0.96, 0.96, 1.0), f"{prefix}_CorrButtressN_{ic}")

    # Destructible physics crates (or static preview in neutral studio)
    crate_list = [
        (unreal.Vector(165, origin_y + 448, 2),   18, 1.00, "CrateChamber_Main"),
        (unreal.Vector(148, origin_y + 538, 2),  -14, 0.92, "CrateChamber_Back"),
        (unreal.Vector(152, origin_y + 532, 63),  32, 0.80, "CrateChamber_Top"),
        (unreal.Vector(245, origin_y + 115, 2),  -28, 0.94, "CrateChamber_Right"),
    ]
    if corr_bays >= 4:
        spawn_sm(actor_sub, meshes["broken_slab"], unreal.Vector(-760, origin_y + 145, 0), unreal.Rotator(0, 0, 118), unreal.Vector(0.88, 0.88, 0.76), f"{prefix}_CorrBrokenSlab_Mid")
        spawn_sm(actor_sub, meshes["floor_rubble"], unreal.Vector(-1080, origin_y + 280, 0), unreal.Rotator(0, 0, 22), unreal.Vector(0.90, 0.86, 0.82), f"{prefix}_CorrFloorRubble_Far")
        crate_list += [
            (unreal.Vector(-660, origin_y + 328, 2),   14, 0.96, "CorrCrate_MidDark"),
            (unreal.Vector(-1355, origin_y + 102, 2), -22, 1.00, "CorrCrate_FarBase"),
            (unreal.Vector(-1365, origin_y + 108, 67.5), 18, 0.80, "CorrCrate_FarTop"),
        ]
    for loc, yaw, sc, lbl in crate_list:
        if interactive_crates:
            spawn_destructible_crate(actor_sub, meshes["crate"], loc, yaw, sc, f"{prefix}_{lbl}")
        else:
            spawn_sm(actor_sub, meshes["crate"], loc, unreal.Rotator(0, 0, yaw), unreal.Vector(sc, sc, sc), f"{prefix}_{lbl}")


def spawn_gym_walkway_and_env(actor_sub, meshes: dict, bay_b_y: float, version_tag: str):
    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    mi_backdrop = EAL.load_asset("/Game/Art/Materials/MI_LookDev_Backdrop")
    for iy in range(8):
        spawn_sm(actor_sub, meshes["floor"], unreal.Vector(1000.0, 200.0 + iy * 400.0, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1, 1, 1), f"Walkway_Floor_{iy}")
    for b_lbl, bloc, bscale in [
        ("Walkway_OuterWall", unreal.Vector(1320.0, 1600.0, 240.0), unreal.Vector(0.6, 36.0, 5.6)),
        ("Walkway_Ceil",      unreal.Vector(1060.0, 1600.0, 430.0), unreal.Vector(6.0, 36.0, 0.6)),
        ("Walkway_Baffle_1",  unreal.Vector(960.0, 1300.0, 220.0),  unreal.Vector(3.4, 0.4, 4.8)),
        ("Walkway_Baffle_2",  unreal.Vector(1140.0, 1850.0, 220.0), unreal.Vector(3.4, 0.4, 4.8)),
    ]:
        wa = spawn_sm(actor_sub, cube, bloc, unreal.Rotator(0, 0, 0), bscale, b_lbl, mi_backdrop, no_collision=True)
        if b_lbl in ("Walkway_OuterWall", "Walkway_Ceil"):
            wa.tags = [unreal.Name("LookDevRoof")]

    for lbl, txt, loc in [
        ("Sign_ToNeutral", "TO NEUTRAL 6500K STUDIO ->",        unreal.Vector(845.0, bay_b_y + 620.0, 205.0)),
        ("Sign_ToDungeon", f"<- TO DARK DUNGEON {version_tag}", unreal.Vector(845.0, 600.0, 205.0)),
    ]:
        ta = actor_sub.spawn_actor_from_class(unreal.TextRenderActor, loc, unreal.Rotator(0, 0, 180))
        ta.set_actor_label(lbl)
        ta.text_render.set_text(txt)
        ta.text_render.set_world_size(24.0)
        ta.text_render.set_text_render_color(unreal.Color(195, 212, 228, 255))

    fog = actor_sub.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, bay_b_y, 120.0), unreal.Rotator(0, 0, 0))
    fog.set_actor_label(f"DungeonGym{version_tag}_VolumetricFog")
    fc = fog.component
    fc.set_editor_property("fog_density", 0.019)
    fc.set_editor_property("start_distance", 90.0)
    fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.008, 0.015, 0.026, 1.0))
    fc.set_editor_property("enable_volumetric_fog", True)
    fc.set_editor_property("volumetric_fog_scattering_distribution", 0.66)
    fc.set_editor_property("volumetric_fog_extinction_scale", 1.80)
    fc.set_editor_property("volumetric_fog_albedo", unreal.Color(192, 208, 228, 255))

    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    ppv.set_actor_label(f"DungeonGym{version_tag}_PostProcess_Dark")
    ppv.set_editor_property("unbound", True)
    ppv.settings = apply_oppressive_pp(ppv.settings)
    return ppv, fog


def spawn_lookdev_rig_and_sky(actor_sub, bay_b_y: float):
    """Spawns dormant Mood A Highland sky actors + live PIE AAshenLookDevRig ([F6]/[L] slider panel)."""
    sun = actor_sub.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0.0, bay_b_y, 800.0), unreal.Rotator(0.0, -48.0, -148.0))
    sun.set_actor_label("Floor1_MoodA_HighlandSun")
    dlc = sun.light_component
    dlc.set_mobility(unreal.ComponentMobility.MOVABLE)
    dlc.set_intensity(0.0)
    dlc.set_light_color(unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    dlc.set_use_temperature(True)
    dlc.set_temperature(5900.0)
    dlc.set_visibility(False, True)
    try:
        dlc.set_editor_property("atmosphere_sun_light", True)
    except Exception:
        pass
    sun.set_actor_hidden_in_game(True)
    sun.set_is_temporarily_hidden_in_editor(True)

    sky = actor_sub.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0.0, bay_b_y, 760.0), unreal.Rotator(0.0, 0.0, 0.0))
    sky.set_actor_label("Floor1_MoodA_HighlandSkyLight")
    slc = sky.light_component
    slc.set_mobility(unreal.ComponentMobility.MOVABLE)
    slc.set_intensity(0.0)
    slc.set_real_time_capture(False)
    slc.set_visibility(False, True)
    sky.set_actor_hidden_in_game(True)
    sky.set_is_temporarily_hidden_in_editor(True)

    atmo = actor_sub.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0.0, bay_b_y, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    atmo.set_actor_label("Floor1_MoodA_SkyAtmosphere")
    atmo.set_actor_hidden_in_game(True)
    atmo.set_is_temporarily_hidden_in_editor(True)
    try:
        atmo.get_editor_property("component").set_visibility(False, True)
    except Exception:
        pass

    rig = actor_sub.spawn_actor_from_class(unreal.AshenLookDevRig, unreal.Vector(200.0, bay_b_y + 200.0, 120.0), unreal.Rotator(0.0, 0.0, 0.0))
    rig.set_actor_label("Ashen_Floor1_LookDevRig")
    print("[GYM_LOOKDEV] Spawned Ashen_Floor1_LookDevRig + dormant Mood A Highland Sun/Sky/Atmosphere")
    return rig, sun, sky, atmo


def spawn_playable_knight(actor_sub, loc, look_target, label="PlayerKnight_FP"):
    rot = unreal.MathLibrary.find_look_at_rotation(loc + unreal.Vector(0, 0, 72), look_target)
    rot.pitch = 0.0
    rot.roll = 0.0
    fp_char = None
    try:
        fp_char = actor_sub.spawn_actor_from_class(unreal.AshenCharacter, loc, rot)
        fp_char.set_actor_label(label)
        fp_char.set_editor_property("auto_possess_player", unreal.AutoReceiveInput.PLAYER0)
    except Exception as exc:
        print(f"[GYM_WARN] Could not spawn AAshenCharacter: {exc}")
    ps = actor_sub.spawn_actor_from_class(unreal.PlayerStart, loc + unreal.Vector(0, 0, 72), rot)
    ps.set_actor_label(f"PlayerStart_{label}")
    return fp_char


def spawn_navmesh_bounds(actor_sub, center_loc, scale_vec, label="NavMeshBounds_DungeonGym"):
    """Spawns a runtime-ready NavMeshBoundsVolume spanning the combat chamber & corridor."""
    nav_vol = actor_sub.spawn_actor_from_class(unreal.NavMeshBoundsVolume, center_loc, unreal.Rotator(0.0, 0.0, 0.0))
    if not nav_vol:
        raise RuntimeError("Failed to spawn NavMeshBoundsVolume")
    nav_vol.set_actor_label(label)
    nav_vol.set_actor_scale3d(scale_vec)
    origin, extent = nav_vol.get_actor_bounds(False)
    if extent.x < 10.0:
        builder = unreal.CubeBuilder()
        builder.set_editor_property("x", 200.0)
        builder.set_editor_property("y", 200.0)
        builder.set_editor_property("z", 200.0)
        nav_vol.set_editor_property("brush_builder", builder)
    print(f"[GYM_NAV] Spawned {label} at {center_loc} scale={scale_vec}")
    return nav_vol


def spawn_neutral_knight_preview(actor_sub, loc, face_yaw_deg: float = 0.0, label="Neutral_RivalKnight_Ref"):
    """Spawns a peaceful non-AI Rival Knight SkeletalMeshActor (canonical UE5 Manny) + socketed sword/shield for Bay A 6500K PBR reference."""
    skm = EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    anim = EAL.load_asset("/Game/Art/Animations/Manny_SwordShield/A_Manny_Idle_04")
    sword_sm = EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01")
    shield_sm = EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")
    if not skm:
        raise RuntimeError("Missing SKM_Manny_Simple")

    # UE5 Manny faces +Y at yaw=0, so -90 deg faces +X
    rot = unreal.Rotator(0.0, 0.0, float(face_yaw_deg) - 90.0)
    a = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, loc, rot)
    a.set_actor_label(label)
    smc = a.skeletal_mesh_component
    smc.set_skeletal_mesh_asset(skm)
    if anim:
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(smc, anim, 0.5)

    # Attach sword and heater shield preview actors snapped to exact sockets
    attached = []
    for sm, sock, sub_lbl, sc_f in [
        (sword_sm, "weapon_r_socket", f"{label}_Sword", 1.0),
        (shield_sm, "shield_l_socket", f"{label}_Shield", 0.86),
    ]:
        if sm and smc.does_socket_exist(sock):
            xf = smc.get_socket_transform(sock, unreal.RelativeTransformSpace.RTS_WORLD)
            wa = spawn_sm(actor_sub, sm, xf.translation, xf.rotation.rotator(), unreal.Vector(sc_f, sc_f, sc_f), sub_lbl, no_collision=True)
            wa.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            attached.append(wa)
    print(f"[GYM_CHAR] Spawned Neutral Studio Reference {label} at {loc}")
    return a, attached


def spawn_live_rival_knight(actor_sub, loc, yaw_deg: float = 0.0, label="Dungeon_RivalKnight"):
    """Spawns a real playable AAshenEnemyCharacter (Rival Swordsman) with modular armor, sword, shield & LOS aggro."""
    enemy = actor_sub.spawn_actor_from_class(unreal.AshenEnemyCharacter, loc, unreal.Rotator(0.0, 0.0, float(yaw_deg)))
    if not enemy:
        raise RuntimeError("Failed to spawn AAshenEnemyCharacter")
    enemy.set_actor_label(label)
    enemy.apply_enemy_role(unreal.AshenEnemyRole.RIVAL_SWORDSMAN, 0, True)
    print(f"[GYM_CHAR] Spawned Live Playable {label} (RivalSwordsman) at {loc} yaw={yaw_deg}")
    return enemy


def capture_shots(world, out_dir: str, shots: list, fp_char=None, fov: float = 68.0, pass_token: str = "GYM_CAPTURE_PASS", pp_volume=None, run_health: bool = True):
    os.makedirs(out_dir, exist_ok=True)
    if fp_char:
        try:
            fp_char.set_actor_hidden_in_game(True)
            fp_char.set_is_temporarily_hidden_in_editor(True)
        except Exception:
            pass

    unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    try:
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
    except Exception:
        pass

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1280, 720, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 168), unreal.Rotator(0, 0, 0))
    cap.set_actor_label("_Temp_GymCapture")
    cc = cap.capture_component2d
    cc.set_editor_property("texture_target", rt)
    cc.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cc.set_editor_property("capture_every_frame", False)
    cc.set_editor_property("capture_on_movement", False)
    cc.set_editor_property("always_persist_rendering_state", True)
    cc.set_editor_property("fov_angle", float(fov))
    if pp_volume is not None:
        cc.post_process_settings = pp_volume.settings
    else:
        cc.post_process_settings = apply_oppressive_pp(cc.post_process_settings)

    for fname, loc, target in shots:
        try:
            unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
        except Exception:
            pass
        rot = unreal.MathLibrary.find_look_at_rotation(loc, target)
        cap.set_actor_location_and_rotation(loc, rot, False, True)
        for _ in range(10):
            cc.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, out_dir, fname)
        print(f"[GYM_CAPTURE] Wrote {os.path.join(out_dir, fname)}")

    actor_sub.destroy_actor(cap)
    if run_health:
        run_qa_health_gate(os.path.join(out_dir, "stills_qa_health.json"), stills_dir=out_dir)
    print(pass_token)


def _spawn_capture_cam(actor_sub, world, label, loc, width, height, fov):
    rt = unreal.RenderingLibrary.create_render_target2d(world, int(width), int(height), unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, loc, unreal.Rotator(0, 0, 0))
    cap.set_actor_label(label)
    cc = cap.capture_component2d
    cc.set_editor_property("texture_target", rt)
    cc.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cc.set_editor_property("capture_every_frame", False)
    cc.set_editor_property("capture_on_movement", False)
    cc.set_editor_property("always_persist_rendering_state", True)
    cc.set_editor_property("fov_angle", float(fov))
    cc.post_process_settings = apply_oppressive_pp(cc.post_process_settings)
    return cap, cc, rt


def _lerp_vec(a, b, s):
    return unreal.Vector(a.x + (b.x - a.x) * s, a.y + (b.y - a.y) * s, a.z + (b.z - a.z) * s)


def capture_video_clip(world, out_mp4: str, cam_start, cam_end, target, num_frames: int = 72, fps: int = 24, width: int = 960, height: int = 540, fov: float = 64.0, fp_char=None):
    """Captures a real animated UE 5.8 DX12 Lumen .mp4 video clip stepping shaders, flickering lights, Niagara, and skeletal anims."""
    os.makedirs(os.path.dirname(out_mp4), exist_ok=True)
    if fp_char:
        try:
            fp_char.set_actor_hidden_in_game(True)
            fp_char.set_is_temporarily_hidden_in_editor(True)
        except Exception:
            pass

    unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    try:
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
    except Exception:
        pass

    tmp_frames = tempfile.mkdtemp(prefix="ashen_ue5_vid_")
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cap, cc, rt = _spawn_capture_cam(actor_sub, world, "_Temp_GymVideoCapture", cam_start, width, height, fov)

    dt = 1.0 / float(fps)
    try:
        rot0 = unreal.MathLibrary.find_look_at_rotation(cam_start, target)
        cap.set_actor_location_and_rotation(cam_start, rot0, False, True)
        for _ in range(10):
            unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, dt)
            cc.capture_scene()

        t0 = time.perf_counter()
        for i in range(num_frames):
            u = i / float(max(1, num_frames - 1))
            s = u * u * (3.0 - 2.0 * u)
            pos = _lerp_vec(cam_start, cam_end, s)
            rot = unreal.MathLibrary.find_look_at_rotation(pos, target)
            cap.set_actor_location_and_rotation(pos, rot, False, True)
            unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, dt)
            cc.capture_scene()
            cc.capture_scene()
            unreal.RenderingLibrary.export_render_target(world, rt, tmp_frames, f"f_{i:04d}.png")
        elapsed = time.perf_counter() - t0

        health_json = os.path.splitext(out_mp4)[0] + "_qa_health.json"
        run_qa_health_gate(health_json, frames_dir=tmp_frames, pattern="f_*.png")

        cmd = [
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-framerate", str(fps),
            "-i", os.path.join(tmp_frames, "f_%04d.png"),
            "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "18",
            out_mp4,
        ]
        res = subprocess.run(cmd, capture_output=True, text=True, **hidden_popen_kwargs())
        if res.returncode != 0:
            raise RuntimeError(f"ffmpeg failed ({res.returncode}): {res.stderr}")
        print(f"[GYM_VIDEO] Wrote {out_mp4} ({num_frames} frames @ {fps}fps in {elapsed:.1f}s)")
    finally:
        actor_sub.destroy_actor(cap)
        shutil.rmtree(tmp_frames, ignore_errors=True)


def capture_splitscreen_video_clip(
    world,
    out_mp4: str,
    cam_a_start, cam_a_end, target_a,
    cam_b_start, cam_b_end, target_b,
    num_frames: int = 72,
    fps: int = 24,
    panel_w: int = 640,
    panel_h: int = 360,
    fov_a: float = 64.0,
    fov_b: float = 64.0,
    fp_char=None,
):
    """Captures TWO synchronized UE 5.8 DX12 Lumen camera views side-by-side in one .mp4 (e.g., Front/FP + Side Orbit)."""
    os.makedirs(os.path.dirname(out_mp4), exist_ok=True)
    if fp_char:
        try:
            fp_char.set_actor_hidden_in_game(True)
            fp_char.set_is_temporarily_hidden_in_editor(True)
        except Exception:
            pass

    unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    try:
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
    except Exception:
        pass

    tmp_dir = tempfile.mkdtemp(prefix="ashen_ue5_split_")
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cap_a, cc_a, rt_a = _spawn_capture_cam(actor_sub, world, "_Temp_SplitCamA", cam_a_start, panel_w, panel_h, fov_a)
    cap_b, cc_b, rt_b = _spawn_capture_cam(actor_sub, world, "_Temp_SplitCamB", cam_b_start, panel_w, panel_h, fov_b)

    dt = 1.0 / float(fps)
    try:
        cap_a.set_actor_location_and_rotation(cam_a_start, unreal.MathLibrary.find_look_at_rotation(cam_a_start, target_a), False, True)
        cap_b.set_actor_location_and_rotation(cam_b_start, unreal.MathLibrary.find_look_at_rotation(cam_b_start, target_b), False, True)
        for _ in range(10):
            unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, dt)
            cc_a.capture_scene()
            cc_b.capture_scene()

        t0 = time.perf_counter()
        for i in range(num_frames):
            u = i / float(max(1, num_frames - 1))
            s = u * u * (3.0 - 2.0 * u)
            pa = _lerp_vec(cam_a_start, cam_a_end, s)
            pb = _lerp_vec(cam_b_start, cam_b_end, s)
            cap_a.set_actor_location_and_rotation(pa, unreal.MathLibrary.find_look_at_rotation(pa, target_a), False, True)
            cap_b.set_actor_location_and_rotation(pb, unreal.MathLibrary.find_look_at_rotation(pb, target_b), False, True)
            unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, dt)
            cc_a.capture_scene(); cc_a.capture_scene()
            cc_b.capture_scene(); cc_b.capture_scene()
            unreal.RenderingLibrary.export_render_target(world, rt_a, tmp_dir, f"a_{i:04d}.png")
            unreal.RenderingLibrary.export_render_target(world, rt_b, tmp_dir, f"b_{i:04d}.png")
        elapsed = time.perf_counter() - t0

        health_json = os.path.splitext(out_mp4)[0] + "_qa_health.json"
        run_qa_health_gate(health_json, frames_dir=tmp_dir, pattern="a_*.png")

        cmd = [
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-framerate", str(fps), "-i", os.path.join(tmp_dir, "a_%04d.png"),
            "-framerate", str(fps), "-i", os.path.join(tmp_dir, "b_%04d.png"),
            "-filter_complex", "[0:v]pad=iw+2:ih:0:0:color=black[l];[l][1:v]hstack=inputs=2[v]",
            "-map", "[v]",
            "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "18",
            out_mp4,
        ]
        res = subprocess.run(cmd, capture_output=True, text=True, **hidden_popen_kwargs())
        if res.returncode != 0:
            raise RuntimeError(f"ffmpeg splitscreen failed ({res.returncode}): {res.stderr}")
        print(f"[GYM_SPLIT_VIDEO] Wrote {out_mp4} ({panel_w*2+2}x{panel_h}, {num_frames} frames @ {fps}fps in {elapsed:.1f}s)")
    finally:
        actor_sub.destroy_actor(cap_a)
        actor_sub.destroy_actor(cap_b)
        shutil.rmtree(tmp_dir, ignore_errors=True)
