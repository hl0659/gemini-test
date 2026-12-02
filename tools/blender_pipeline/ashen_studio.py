"""
Ashen Spire — Blender 5.2 PBR Asset Studio Orchestrator
Builds the full v1 modular dungeon kit, combat gear, and articulated Hollow Sentinel,
renders a studio showcase sheet for visual critique, and exports clean .glb assets to assets/kits/.
"""

import math
import os
import sys
from mathutils import Vector
import bpy

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

from pbr_materials import build_fen_stone_material, ensure_dir
from mesh_utils import clear_scene, export_glb
from kit_architecture import (
    create_floor_flagstone_4m,
    create_iron_brazier,
    create_oak_barricade,
    create_stone_arch_wall,
    create_stone_pillar,
    create_stone_wall_4m,
)
from kit_combat import (
    create_hand_torch,
    create_hollow_sentinel,
    create_iron_buckler,
    create_iron_longsword,
)


def render_tileset_showcase(assets: dict, preview_path: str):
    """Arranges the modular tileset into a cohesive gothic bay and renders a high-detail studio preview."""
    ensure_dir(os.path.dirname(preview_path))
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 28
    scene.render.resolution_x = 1440
    scene.render.resolution_y = 810
    scene.render.filepath = preview_path

    # Save original transforms
    saved = {k: (o.location.copy(), o.rotation_euler.copy(), o.scale.copy()) for k, o in assets.items()}

    # Arrange modular bay showcase
    assets["floor"].location = Vector((0.0, 0.0, 0.0))
    assets["wall"].location = Vector((-4.0, 2.0, 0.0))
    assets["arch"].location = Vector((0.0, 2.0, 0.0))
    assets["pillar"].location = Vector((2.6, -1.2, 0.0))
    assets["brazier"].location = Vector((-1.9, -0.9, 0.0))
    assets["crate"].location = Vector((1.7, 0.6, 0.0))
    assets["crate"].rotation_euler = (0.0, 0.0, math.radians(-22))

    assets["sentinel"].location = Vector((0.1, -0.8, 0.0))
    assets["sentinel"].rotation_euler = (0.0, 0.0, math.radians(16))

    assets["sword"].location = Vector((-1.0, -2.1, 0.85))
    assets["sword"].rotation_euler = (math.radians(-14), math.radians(15), math.radians(24))
    assets["torch"].location = Vector((-2.4, -2.1, 0.65))
    assets["torch"].rotation_euler = (math.radians(18), math.radians(-10), 0.0)
    assets["buckler"].location = Vector((1.4, -1.9, 0.48))
    assets["buckler"].rotation_euler = (math.radians(-24), 0.0, math.radians(-25))

    # Extended wet stone studio floor
    bpy.ops.mesh.primitive_plane_add(size=36.0, location=(0.0, 0.0, -0.04))
    bg_floor = bpy.context.active_object
    bg_floor.data.materials.append(build_fen_stone_material("Mat_PreviewGround", wet_puddles=True, moss_height=0.05))

    # Lighting: brazier warm firelight + soft cool moonlight fill + rim
    bpy.ops.object.light_add(type="POINT", location=(-1.9, -0.9, 1.55))
    fire = bpy.context.active_object
    fire.data.energy = 380.0
    fire.data.color = (1.0, 0.50, 0.16)
    fire.data.shadow_soft_size = 0.25

    bpy.ops.object.light_add(type="AREA", location=(4.2, -5.0, 5.2))
    moon = bpy.context.active_object
    moon.data.energy = 420.0
    moon.data.color = (0.56, 0.72, 1.0)
    moon.data.size = 4.5
    moon_dir = Vector((-0.3, 0.0, 1.6)) - moon.location
    moon.rotation_euler = moon_dir.to_track_quat("-Z", "Y").to_euler()

    bpy.ops.object.light_add(type="AREA", location=(-1.0, 5.0, 4.6))
    rim = bpy.context.active_object
    rim.data.energy = 260.0
    rim.data.color = (0.58, 0.68, 0.96)
    rim_dir = Vector((0.0, 0.0, 1.8)) - rim.location
    rim.rotation_euler = rim_dir.to_track_quat("-Z", "Y").to_euler()

    world = bpy.data.worlds.new("ShowcaseWorld")
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.02, 0.024, 0.036, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    bpy.ops.object.camera_add(location=(2.8, -8.4, 2.7))
    cam = bpy.context.active_object
    cam.data.lens = 34.0
    direction = Vector((-0.5, 0.3, 1.65)) - cam.location
    cam.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam

    bpy.ops.render.render(write_still=True)

    # Restore origin transforms before exporting individual GLBs
    for k, o in assets.items():
        loc, rot, scl = saved[k]
        o.location = loc
        o.rotation_euler = rot
        o.scale = scl


def main():
    args = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    repo_root = args[0] if len(args) > 0 else os.getcwd()
    preview_path = args[1] if len(args) > 1 else os.path.join(repo_root, "assets", "kits", "preview_tileset.png")
    only_keys = set(args[2:]) if len(args) > 2 else None

    kits_dir = os.path.join(repo_root, "assets", "kits")
    tex_dir = os.path.join(kits_dir, "_baked_textures")

    clear_scene()

    builders = {
        "floor": (create_floor_flagstone_4m, "floor_flagstone_4m.glb"),
        "wall": (create_stone_wall_4m, "stone_wall_4m.glb"),
        "arch": (create_stone_arch_wall, "stone_arch_wall.glb"),
        "pillar": (create_stone_pillar, "stone_pillar.glb"),
        "brazier": (create_iron_brazier, "iron_brazier.glb"),
        "crate": (create_oak_barricade, "oak_barricade.glb"),
        "sword": (create_iron_longsword, "iron_longsword.glb"),
        "torch": (create_hand_torch, "hand_torch.glb"),
        "buckler": (create_iron_buckler, "iron_buckler.glb"),
        "sentinel": (create_hollow_sentinel, "hollow_sentinel.glb"),
    }

    selected_keys = [k for k in builders if only_keys is None or k in only_keys]
    assets = {k: builders[k][0](tex_dir) for k in selected_keys}

    if only_keys is None:
        render_tileset_showcase(assets, preview_path)
    else:
        # Quick focused studio preview for iterated assets
        ensure_dir(os.path.dirname(preview_path))
        scene = bpy.context.scene
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        scene.cycles.samples = 24
        scene.render.resolution_x = 1080
        scene.render.resolution_y = 720
        scene.render.filepath = preview_path
        if "brazier" in assets:
            assets["brazier"].location = Vector((-1.4, 0.0, 0.0))
        if "sentinel" in assets:
            assets["sentinel"].location = Vector((0.4, 0.0, 0.0))
            assets["sentinel"].rotation_euler = (0.0, 0.0, math.radians(18))
        bpy.ops.mesh.primitive_plane_add(size=16.0, location=(0.0, 0.0, -0.02))
        bpy.context.active_object.data.materials.append(build_fen_stone_material("Mat_IterFloor", wet_puddles=True))
        bpy.ops.object.light_add(type="POINT", location=(-1.4, -0.4, 1.5))
        bpy.context.active_object.data.energy = 260.0
        bpy.context.active_object.data.color = (1.0, 0.52, 0.18)
        bpy.ops.object.light_add(type="AREA", location=(2.8, -3.5, 3.2))
        moon = bpy.context.active_object
        moon.data.energy = 320.0
        moon.data.color = (0.62, 0.76, 1.0)
        moon.rotation_euler = (Vector((0.0, 0.0, 1.0)) - moon.location).to_track_quat("-Z", "Y").to_euler()
        bpy.ops.object.camera_add(location=(0.5, -4.6, 1.55))
        cam = bpy.context.active_object
        cam.rotation_euler = (Vector((-0.3, 0.0, 1.05)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.camera = cam
        bpy.ops.render.render(write_still=True)
        for o in assets.values():
            o.location = Vector((0.0, 0.0, 0.0))
            o.rotation_euler = (0.0, 0.0, 0.0)

    for k in selected_keys:
        export_glb(assets[k], os.path.join(kits_dir, builders[k][1]))

    print("ASHEN_STUDIO_TILESET_SUCCESS")


if __name__ == "__main__":
    main()
