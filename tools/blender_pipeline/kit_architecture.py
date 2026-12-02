"""
Ashen Spire — Modular 4m-Grid Gothic Architecture & Props Generator (0 Meshy Credits)
Generates:
  - floor_flagstone_4m.glb
  - stone_wall_4m.glb
  - stone_arch_wall.glb (flush cornice/pilaster alignment)
  - stone_pillar.glb
  - iron_brazier.glb
  - oak_barricade.glb
"""

import math
import random
import bpy
import bmesh

from pbr_materials import (
    bake_pbr_maps,
    build_ember_material,
    build_fen_stone_material,
    build_metal_material,
    build_wood_material,
    make_baked_material,
)
from mesh_utils import (
    add_box,
    add_cylinder,
    attach_box_collision,
    finalize_mesh_object,
)


def create_floor_flagstone_4m(tex_dir: str):
    rng = random.Random(101)
    bm = bmesh.new()

    # Sunken damp mortar base slab
    add_box(bm, 0.0, 0.0, -0.18, 4.0, 4.0, 0.28, mat_idx=0)

    # Individual irregular flagstones forming a 4m x 4m bay
    rows = 5
    cols = 5
    step = 4.0 / cols
    for r in range(rows):
        offset_x = 0.16 if (r % 2 == 1) else -0.10
        for c in range(cols):
            cx = -2.0 + (c + 0.5) * step + offset_x * 0.45
            cy = -2.0 + (r + 0.5) * step
            sx = min(step * 0.91, 3.92 - abs(cx) * 0.02) * rng.uniform(0.92, 0.98)
            sy = step * 0.90 * rng.uniform(0.92, 0.98)
            # Clamp inside 4m tile edges cleanly
            if cx - sx * 0.5 < -1.99:
                sx = (cx + 1.99) * 1.9
            if cx + sx * 0.5 > 1.99:
                sx = (1.99 - cx) * 1.9
            cz = rng.uniform(-0.028, -0.012)
            add_box(bm, cx, cy, cz, max(0.32, sx), sy, 0.08, mat_idx=0, jitter=0.008, rng=rng)

    mat_wet_stone = build_fen_stone_material("Mat_FlagstoneWet", wet_puddles=True, moss_height=0.08)
    obj = finalize_mesh_object("FloorFlagstone4m", bm, [mat_wet_stone], bevel_width=0.014, bevel_segments=2)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "floor_flagstone_4m", res=1024)
    obj.data.materials[0] = make_baked_material("Baked_Flagstone", alb, rgh, nrm, metallic=0.0)
    attach_box_collision(obj, [(0.0, 0.0, -0.16, 4.0, 4.0, 0.32)])
    return obj


def create_stone_wall_4m(tex_dir: str):
    rng = random.Random(202)
    bm = bmesh.new()

    # Battered plinth
    add_box(bm, 0.0, 0.0, 0.25, 4.0, 0.94, 0.50, mat_idx=0)

    # 6 staggered ashlar masonry courses (Z = 0.50 .. 3.24)
    course_h = 0.44
    for row in range(6):
        z = 0.72 + row * course_h
        cols = 4 if row % 2 == 0 else 5
        w = 4.0 / cols
        for c in range(cols):
            cx = -2.0 + (c + 0.5) * w
            depth = 0.78 + rng.uniform(-0.035, 0.045)
            add_box(bm, cx, 0.0, z, w * 0.96, depth, course_h * 0.94, mat_idx=0, jitter=0.010, rng=rng)

    # Central engaged stone pilaster buttress + end pilasters
    for px in (-1.82, 0.0, 1.82):
        add_box(bm, px, 0.0, 1.88, 0.36, 0.92, 2.75, mat_idx=0)

    # Flush corbelled cornice & parapet battlements (Z = 3.24 .. 4.00)
    add_box(bm, 0.0, 0.0, 3.32, 4.0, 0.94, 0.22, mat_idx=0)
    add_box(bm, 0.0, 0.0, 3.58, 4.0, 0.84, 0.34, mat_idx=0)
    for bx in (-1.5, -0.5, 0.5, 1.5):
        add_box(bm, bx, 0.0, 3.88, 0.86, 0.86, 0.26, mat_idx=0, jitter=0.008, rng=rng)

    # Wrought-iron prison ring & chain bracket on center pilaster (mat 1)
    add_box(bm, 0.0, -0.49, 1.65, 0.14, 0.06, 0.18, mat_idx=1)
    add_cylinder(bm, 0.0, -0.56, 1.54, 0.09, 0.09, 0.035, segments=12, mat_idx=1, rot_x=math.radians(90))

    mat_stone = build_fen_stone_material("Mat_WallStone", moss_height=1.35)
    mat_iron = build_metal_material("Mat_WallIron", (0.04, 0.04, 0.045), (0.14, 0.14, 0.16), metallic=0.88, rough_min=0.45, rough_max=0.75)
    obj = finalize_mesh_object("StoneWall4m", bm, [mat_stone, mat_iron], bevel_width=0.015, bevel_segments=2)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "stone_wall_4m", res=1024)
    obj.data.materials[0] = make_baked_material("Baked_WallStone", alb, rgh, nrm, metallic=0.0)
    obj.data.materials[1] = make_baked_material("Baked_WallIron", alb, rgh, nrm, metallic=0.85)
    attach_box_collision(obj, [(0.0, 0.0, 2.0, 4.0, 0.90, 4.0)])
    return obj


def create_stone_arch_wall(tex_dir: str):
    """4m x 4m Gothic Archway flush with StoneWall4m cornice & plinth heights."""
    rng = random.Random(303)
    bm = bmesh.new()

    # Plinths & Capitals flush with wall cornice at Z=3.24
    add_box(bm, -1.52, 0.0, 0.25, 0.96, 0.94, 0.50, mat_idx=0)
    add_box(bm, 1.52, 0.0, 0.25, 0.96, 0.94, 0.50, mat_idx=0)
    add_box(bm, -1.52, 0.0, 3.10, 0.96, 0.92, 0.28, mat_idx=0)
    add_box(bm, 1.52, 0.0, 3.10, 0.96, 0.92, 0.28, mat_idx=0)

    # Staggered pier masonry (Z = 0.50 .. 2.96)
    for row in range(6):
        z = 0.70 + row * 0.41
        depth = 0.80 if row % 2 == 0 else 0.75
        for side in (-1.0, 1.0):
            add_box(bm, side * 1.52, 0.0, z, 0.82, depth, 0.38, mat_idx=0, jitter=0.009, rng=rng)

    # Flush Upper Cornice & Parapet (Z = 3.24 .. 4.00)
    add_box(bm, 0.0, 0.0, 3.32, 4.0, 0.94, 0.22, mat_idx=0)
    add_box(bm, 0.0, 0.0, 3.58, 4.0, 0.84, 0.34, mat_idx=0)
    for bx in (-1.5, -0.5, 0.5, 1.5):
        add_box(bm, bx, 0.0, 3.88, 0.86, 0.86, 0.26, mat_idx=0, jitter=0.008, rng=rng)

    # Gothic Arch Voussoirs + Keystone cleanly nested up to Z=3.24
    for i in range(-4, 5):
        ang = i * 0.225
        vx = math.sin(ang) * 1.12
        vz = 2.30 + math.cos(ang) * 0.86
        is_key = i == 0
        depth_offset = 0.90 if is_key else (0.81 - (abs(i) % 2) * 0.03)
        add_box(
            bm, vx, 0.0, vz,
            0.30 if is_key else 0.22, depth_offset, 0.46 if is_key else 0.35,
            mat_idx=0, rot_y=-ang, jitter=0.005, rng=rng,
        )

    # Wrought-iron sconce on left pier (mat 1)
    add_box(bm, -1.52, -0.45, 2.05, 0.08, 0.14, 0.42, mat_idx=1)
    add_box(bm, -1.52, -0.60, 2.18, 0.05, 0.32, 0.05, mat_idx=1)
    add_cylinder(bm, -1.52, -0.74, 2.28, 0.05, 0.08, 0.14, segments=8, mat_idx=1)

    mat_stone = build_fen_stone_material("Mat_ArchStone", moss_height=1.35)
    mat_iron = build_metal_material("Mat_ArchIron", (0.04, 0.04, 0.045), (0.14, 0.14, 0.16), metallic=0.88, rough_min=0.45, rough_max=0.75)
    obj = finalize_mesh_object("StoneArchWall", bm, [mat_stone, mat_iron], bevel_width=0.015, bevel_segments=2)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "stone_arch_wall", res=1024)
    obj.data.materials[0] = make_baked_material("Baked_ArchStone", alb, rgh, nrm, metallic=0.0)
    obj.data.materials[1] = make_baked_material("Baked_ArchIron", alb, rgh, nrm, metallic=0.85)
    attach_box_collision(obj, [(-1.52, 0.0, 2.0, 0.92, 0.90, 4.0), (1.52, 0.0, 2.0, 0.92, 0.90, 4.0), (0.0, 0.0, 3.62, 4.0, 0.90, 0.76)])
    return obj


def create_stone_pillar(tex_dir: str):
    """4m tall octagonal gothic column with stepped plinth, iron collar bands, and flared capital."""
    bm = bmesh.new()

    # Stepped plinth
    add_box(bm, 0.0, 0.0, 0.18, 1.15, 1.15, 0.36, mat_idx=0)
    add_box(bm, 0.0, 0.0, 0.44, 0.92, 0.92, 0.20, mat_idx=0)

    # Segmented octagonal shaft
    for seg in range(5):
        z = 0.80 + seg * 0.54
        add_cylinder(bm, 0.0, 0.0, z, 0.38, 0.36, 0.50, segments=8, mat_idx=0)

    # Iron binding collar mid-shaft (mat 1)
    add_cylinder(bm, 0.0, 0.0, 1.88, 0.41, 0.41, 0.10, segments=8, mat_idx=1)

    # Flared gothic capital
    add_cylinder(bm, 0.0, 0.0, 3.45, 0.37, 0.56, 0.34, segments=8, mat_idx=0)
    add_box(bm, 0.0, 0.0, 3.80, 1.18, 1.18, 0.38, mat_idx=0)

    mat_stone = build_fen_stone_material("Mat_PillarStone", moss_height=1.10)
    mat_iron = build_metal_material("Mat_PillarIron", (0.04, 0.04, 0.045), (0.15, 0.15, 0.17), metallic=0.88)
    obj = finalize_mesh_object("StonePillar", bm, [mat_stone, mat_iron], bevel_width=0.015, bevel_segments=2)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "stone_pillar", res=1024)
    obj.data.materials[0] = make_baked_material("Baked_PillarStone", alb, rgh, nrm, metallic=0.0)
    obj.data.materials[1] = make_baked_material("Baked_PillarIron", alb, rgh, nrm, metallic=0.85)
    attach_box_collision(obj, [(0.0, 0.0, 2.0, 0.90, 0.90, 4.0)])
    return obj


def create_iron_brazier(tex_dir: str):
    """Wrought-iron tripod fire brazier with glowing ember core."""
    bm = bmesh.new()

    # 3 splayed iron legs (mat 0)
    for i in range(3):
        ang = i * (2.0 * math.pi / 3.0)
        lx = math.cos(ang) * 0.28
        ly = math.sin(ang) * 0.28
        add_box(bm, lx, ly, 0.45, 0.06, 0.06, 0.92, mat_idx=0, rot_z=ang, rot_y=0.14)
        add_box(bm, lx * 1.28, ly * 1.28, 0.04, 0.12, 0.10, 0.08, mat_idx=0, rot_z=ang)

    # Binding iron rings & fire basket ribs
    add_cylinder(bm, 0.0, 0.0, 0.45, 0.24, 0.24, 0.06, segments=12, mat_idx=0)
    add_cylinder(bm, 0.0, 0.0, 0.88, 0.34, 0.44, 0.16, segments=12, mat_idx=0)
    for i in range(8):
        ang = i * (2.0 * math.pi / 8.0)
        rx = math.cos(ang) * 0.41
        ry = math.sin(ang) * 0.41
        add_box(bm, rx, ry, 1.06, 0.04, 0.04, 0.28, mat_idx=0, rot_z=ang)
    # Open hollow top rim ring (8 perimeter iron bars so fire/embers rise freely)
    for i in range(8):
        ang = (i + 0.5) * (2.0 * math.pi / 8.0)
        rx = math.cos(ang) * 0.42
        ry = math.sin(ang) * 0.42
        add_box(bm, rx, ry, 1.18, 0.055, 0.36, 0.055, mat_idx=0, rot_z=ang)

    # Ember coal heap nestled cleanly inside basket (mat 1 = glowing embers)
    embers = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.26)
    for v in embers["verts"]:
        v.co.z = v.co.z * 0.42 + 1.02
    for f in bm.faces:
        if all(v in embers["verts"] for v in f.verts):
            f.material_index = 1

    mat_iron = build_metal_material("Mat_BrazierIron", (0.03, 0.03, 0.035), (0.12, 0.12, 0.13), metallic=0.88, rough_min=0.42, rough_max=0.72)
    mat_ember = build_ember_material("Mat_BrazierEmbers")
    obj = finalize_mesh_object("IronBrazier", bm, [mat_iron, mat_ember], bevel_width=0.006, bevel_segments=1)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "iron_brazier", res=512)
    obj.data.materials[0] = make_baked_material("Baked_BrazierIron", alb, rgh, nrm, metallic=0.86)
    obj.data.materials[1] = make_baked_material(
        "Baked_BrazierEmbers", alb, rgh, nrm, metallic=0.0, emission_color=(0.85, 0.20, 0.02), emission_strength=1.45
    )
    attach_box_collision(obj, [(0.0, 0.0, 0.62, 0.85, 0.85, 1.24)])
    return obj


def create_oak_barricade(tex_dir: str):
    """Iron-strapped oak supply crate & spiked barricade cluster."""
    bm = bmesh.new()

    # Main heavy crate planks (mat 0 = aged oak)
    for iz in (0.15, 0.45, 0.75):
        add_box(bm, 0.0, 0.46, iz, 0.94, 0.06, 0.26, mat_idx=0)
        add_box(bm, 0.0, -0.46, iz, 0.94, 0.06, 0.26, mat_idx=0)
        add_box(bm, 0.46, 0.0, iz, 0.06, 0.94, 0.26, mat_idx=0)
        add_box(bm, -0.46, 0.0, iz, 0.06, 0.94, 0.26, mat_idx=0)
    add_box(bm, 0.0, 0.0, 0.88, 0.92, 0.92, 0.06, mat_idx=0)
    add_box(bm, 0.0, 0.0, 0.04, 0.92, 0.92, 0.06, mat_idx=0)

    # Corner wooden posts + diagonal brace
    for sx in (-0.45, 0.45):
        for sy in (-0.45, 0.45):
            add_box(bm, sx, sy, 0.47, 0.11, 0.11, 0.96, mat_idx=0)
    add_box(bm, 0.0, -0.49, 0.46, 1.05, 0.05, 0.10, mat_idx=0, rot_y=0.68)

    # Iron corner straps (mat 1)
    for sz in (0.14, 0.80):
        add_box(bm, 0.0, 0.0, sz, 1.01, 1.01, 0.05, mat_idx=1)

    mat_wood = build_wood_material("Mat_CrateOak")
    mat_iron = build_metal_material("Mat_CrateIron", (0.04, 0.04, 0.045), (0.14, 0.14, 0.16), metallic=0.85)
    obj = finalize_mesh_object("OakBarricade", bm, [mat_wood, mat_iron], bevel_width=0.008, bevel_segments=1)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "oak_barricade", res=512)
    obj.data.materials[0] = make_baked_material("Baked_CrateOak", alb, rgh, nrm, metallic=0.0)
    obj.data.materials[1] = make_baked_material("Baked_CrateIron", alb, rgh, nrm, metallic=0.85)
    attach_box_collision(obj, [(0.0, 0.0, 0.48, 1.0, 1.0, 0.96)])
    return obj
