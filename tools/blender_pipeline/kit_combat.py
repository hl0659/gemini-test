"""
Ashen Spire — First-Person Combat Gear & Articulated Enemy Generator (0 Meshy Credits)
Generates:
  - iron_longsword.glb
  - hand_torch.glb
  - iron_buckler.glb
  - hollow_sentinel.glb (articulated hierarchy: SentinelRoot -> Torso, Head, LeftArm, RightArm, Legs)
"""

import math
import bpy
import bmesh
from mathutils import Vector

from pbr_materials import (
    bake_pbr_maps,
    build_metal_material,
    build_wood_material,
    make_baked_material,
)
from mesh_utils import (
    add_box,
    add_cylinder,
    finalize_mesh_object,
)


def create_iron_longsword(tex_dir: str):
    bm = bmesh.new()

    sections = [
        (0.00, 0.035, 0.009),
        (0.45, 0.029, 0.008),
        (0.84, 0.019, 0.006),
        (1.02, 0.008, 0.003),
        (1.10, 0.001, 0.001),
    ]
    rings = []
    for z, w, t in sections:
        rings.append([
            bm.verts.new((w, 0.0, z)),
            bm.verts.new((0.0, t, z)),
            bm.verts.new((-w, 0.0, z)),
            bm.verts.new((0.0, -t, z)),
        ])
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for j in range(4):
            jn = (j + 1) % 4
            f = bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))
            f.material_index = 0
    bm.faces.new(rings[0][::-1]).material_index = 0

    add_box(bm, 0.0, 0.0, -0.012, 0.22, 0.026, 0.024, 1)
    add_box(bm, -0.125, 0.0, -0.024, 0.045, 0.030, 0.026, 1, rot_y=0.35)
    add_box(bm, 0.125, 0.0, -0.024, 0.045, 0.030, 0.026, 1, rot_y=-0.35)

    add_cylinder(bm, 0.0, 0.0, -0.125, 0.017, 0.020, 0.21, segments=12, mat_idx=2)
    for rz in (-0.075, -0.125, -0.175):
        add_cylinder(bm, 0.0, 0.0, rz, 0.021, 0.021, 0.012, segments=12, mat_idx=1)

    pommel = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.032)
    for v in pommel["verts"]:
        v.co.y *= 0.56
        v.co.z -= 0.258
    for f in bm.faces:
        if all(v in pommel["verts"] for v in f.verts):
            f.material_index = 1

    steel = build_metal_material("Mat_SwordSteel", (0.34, 0.37, 0.42), (0.68, 0.72, 0.78), metallic=0.95, rough_min=0.18, rough_max=0.35, scale=35.0)
    brass = build_metal_material("Mat_SwordBrass", (0.28, 0.20, 0.09), (0.55, 0.41, 0.19), metallic=0.88, rough_min=0.32, rough_max=0.55, scale=28.0)
    leather = build_metal_material("Mat_SwordLeather", (0.06, 0.035, 0.02), (0.14, 0.08, 0.045), metallic=0.0, rough_min=0.55, rough_max=0.82, scale=42.0)
    obj = finalize_mesh_object("IronLongsword", bm, [steel, brass, leather], bevel_width=0.0025, bevel_segments=1)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "iron_longsword", res=1024)
    obj.data.materials[0] = make_baked_material("Baked_BladeSteel", alb, rgh, nrm, metallic=0.95)
    obj.data.materials[1] = make_baked_material("Baked_BrassHilt", alb, rgh, nrm, metallic=0.88)
    obj.data.materials[2] = make_baked_material("Baked_LeatherGrip", alb, rgh, nrm, metallic=0.0)
    return obj


def create_hand_torch(tex_dir: str):
    """First-person off-hand iron-caged torch with oak handle and glowing ember head."""
    bm = bmesh.new()

    # Oak handle (mat 0)
    add_cylinder(bm, 0.0, 0.0, 0.0, 0.020, 0.024, 0.44, segments=10, mat_idx=0)
    # Iron cup & ribs (mat 1)
    add_cylinder(bm, 0.0, 0.0, 0.24, 0.028, 0.056, 0.09, segments=10, mat_idx=1)
    for i in range(4):
        ang = i * (math.pi * 0.5)
        add_box(bm, math.cos(ang) * 0.052, math.sin(ang) * 0.052, 0.34, 0.012, 0.012, 0.14, mat_idx=1, rot_z=ang)
    add_cylinder(bm, 0.0, 0.0, 0.41, 0.054, 0.054, 0.016, segments=10, mat_idx=1)

    # Wrapped coal/oil rag head (mat 2 = ember glow)
    rag = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.044)
    for v in rag["verts"]:
        v.co.z = v.co.z * 1.35 + 0.34
    for f in bm.faces:
        if all(v in rag["verts"] for v in f.verts):
            f.material_index = 2

    wood = build_wood_material("Mat_TorchOak")
    iron = build_metal_material("Mat_TorchIron", (0.04, 0.04, 0.05), (0.14, 0.14, 0.16), metallic=0.88, rough_min=0.42, rough_max=0.72)
    ember = build_metal_material("Mat_TorchRag", (0.12, 0.05, 0.02), (0.32, 0.12, 0.04), metallic=0.0, rough_min=0.75, rough_max=0.95)
    obj = finalize_mesh_object("HandTorch", bm, [wood, iron, ember], bevel_width=0.002, bevel_segments=1)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "hand_torch", res=512)
    obj.data.materials[0] = make_baked_material("Baked_TorchOak", alb, rgh, nrm, metallic=0.0)
    obj.data.materials[1] = make_baked_material("Baked_TorchIron", alb, rgh, nrm, metallic=0.86)
    obj.data.materials[2] = make_baked_material("Baked_TorchEmber", alb, rgh, nrm, metallic=0.0, emission_color=(1.0, 0.42, 0.08), emission_strength=2.8)
    return obj


def create_iron_buckler(tex_dir: str):
    """Dark riveted medieval steel & oak buckler shield."""
    bm = bmesh.new()

    # Oak backing disk (mat 0)
    add_cylinder(bm, 0.0, 0.0, 0.0, 0.23, 0.23, 0.022, segments=18, mat_idx=0, rot_x=math.radians(90))
    # Iron rim & cross straps (mat 1)
    add_cylinder(bm, 0.0, -0.002, 0.0, 0.242, 0.242, 0.028, segments=18, mat_idx=1, rot_x=math.radians(90))
    # Central steel boss dome
    boss = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=0.075)
    for v in boss["verts"]:
        v.co.y = v.co.y * 0.55 - 0.025
    for f in bm.faces:
        if all(v in boss["verts"] for v in f.verts):
            f.material_index = 1

    wood = build_wood_material("Mat_BucklerOak")
    steel = build_metal_material("Mat_BucklerSteel", (0.22, 0.24, 0.27), (0.50, 0.53, 0.58), metallic=0.92, rough_min=0.26, rough_max=0.52)
    obj = finalize_mesh_object("IronBuckler", bm, [wood, steel], bevel_width=0.003, bevel_segments=1)

    alb, rgh, nrm = bake_pbr_maps(obj, tex_dir, "iron_buckler", res=512)
    obj.data.materials[0] = make_baked_material("Baked_BucklerOak", alb, rgh, nrm, metallic=0.0)
    obj.data.materials[1] = make_baked_material("Baked_BucklerSteel", alb, rgh, nrm, metallic=0.90)
    return obj


def create_hollow_sentinel(tex_dir: str):
    """
    Articulated multi-node dark-medieval Hollow Sentinel Construct.
    Hierarchy: SentinelRoot -> Legs, Torso, Head, LeftArm, RightArm
    Named child pivots let Godot animate windups, swings, staggers, and shadow-thrall extraction.
    """
    root = bpy.data.objects.new("SentinelRoot", None)
    bpy.context.collection.objects.link(root)

    armor_mat_src = build_metal_material("Mat_SentinelIron", (0.05, 0.052, 0.06), (0.20, 0.21, 0.24), metallic=0.88, rough_min=0.32, rough_max=0.62, scale=22.0)
    brass_mat_src = build_metal_material("Mat_SentinelTrim", (0.24, 0.17, 0.08), (0.46, 0.34, 0.16), metallic=0.86, rough_min=0.35, rough_max=0.58)
    core_mat_src = build_metal_material("Mat_SentinelCore", (0.35, 0.05, 0.04), (0.95, 0.25, 0.10), metallic=0.0, rough_min=0.3, rough_max=0.6)

    def build_part(name: str, loc: tuple, build_fn, tex_prefix: str, has_core=False):
        bm = bmesh.new()
        build_fn(bm)
        mats = [armor_mat_src.copy(), brass_mat_src.copy()]
        if has_core:
            mats.append(core_mat_src.copy())
        part = finalize_mesh_object(name, bm, mats, bevel_width=0.008, bevel_segments=1)
        alb, rgh, nrm = bake_pbr_maps(part, tex_dir, tex_prefix, res=512)
        part.data.materials[0] = make_baked_material(f"Baked_{name}_Iron", alb, rgh, nrm, metallic=0.86)
        part.data.materials[1] = make_baked_material(f"Baked_{name}_Trim", alb, rgh, nrm, metallic=0.84)
        if has_core:
            part.data.materials[2] = make_baked_material(
                f"Baked_{name}_Core", alb, rgh, nrm, metallic=0.0, emission_color=(0.95, 0.24, 0.08), emission_strength=3.6
            )
        part.location = Vector(loc)
        part.parent = root
        return part

    # Legs (tapered octagonal armored greaves, thigh cuisses, knee poleyns & plated tassets)
    def make_legs(bm):
        for sx in (-0.145, 0.145):
            add_cylinder(bm, sx, 0.0, -0.22, 0.088, 0.105, 0.42, segments=8, mat_idx=0)  # Cuisses
            add_cylinder(bm, sx, -0.02, -0.44, 0.095, 0.075, 0.10, segments=8, mat_idx=1)  # Knee poleyn
            add_cylinder(bm, sx, -0.015, -0.68, 0.068, 0.082, 0.42, segments=8, mat_idx=0)  # Greave
            add_box(bm, sx, -0.06, -0.89, 0.13, 0.24, 0.08, 1)  # Sabaton
        # Layered hip tassets
        add_cylinder(bm, 0.0, 0.0, -0.03, 0.24, 0.20, 0.18, segments=8, mat_idx=1)

    # Torso (tapered V-shaped fluted gothic cuirass + gorget + glowing abyssal rib core)
    def make_torso(bm):
        add_cylinder(bm, 0.0, 0.0, 0.14, 0.18, 0.23, 0.24, segments=8, mat_idx=0)  # Lower waist plate
        add_cylinder(bm, 0.0, -0.01, 0.38, 0.23, 0.29, 0.26, segments=8, mat_idx=0)  # Broad chest cuirass
        add_cylinder(bm, 0.0, 0.0, 0.54, 0.20, 0.13, 0.10, segments=8, mat_idx=1)  # Gorget collar
        # Sculpted sternum ridge & glowing abyssal fissure
        add_box(bm, 0.0, -0.21, 0.36, 0.06, 0.08, 0.32, 1)
        add_box(bm, 0.0, -0.24, 0.37, 0.045, 0.04, 0.16, 2)

    # Head (pointed gothic sallet/greathelm with flared neckguard, nasal ridge & curved horns)
    def make_head(bm):
        add_cylinder(bm, 0.0, 0.0, 0.12, 0.135, 0.115, 0.20, segments=10, mat_idx=0)
        add_cylinder(bm, 0.0, 0.0, 0.27, 0.115, 0.025, 0.12, segments=10, mat_idx=0)  # Conical dome
        add_box(bm, 0.0, -0.11, 0.14, 0.03, 0.06, 0.16, 1)  # Nasal ridge
        add_box(bm, 0.0, -0.125, 0.16, 0.14, 0.03, 0.024, 2)  # Visor eye slit
        # Swept curved horns
        add_cylinder(bm, -0.12, 0.02, 0.22, 0.030, 0.012, 0.16, segments=8, mat_idx=1, rot_y=-0.55)
        add_cylinder(bm, 0.12, 0.02, 0.22, 0.030, 0.012, 0.16, segments=8, mat_idx=1, rot_y=0.55)

    # Left Arm (layered curved pauldron + tapered vambrace + gothic kite shield)
    def make_left_arm(bm):
        add_cylinder(bm, -0.05, 0.0, -0.02, 0.14, 0.10, 0.14, segments=8, mat_idx=1)  # Flared pauldron
        add_cylinder(bm, -0.07, 0.0, -0.21, 0.068, 0.078, 0.30, segments=8, mat_idx=0)  # Upper arm
        add_cylinder(bm, -0.07, -0.10, -0.40, 0.062, 0.054, 0.26, segments=8, mat_idx=0, rot_x=math.radians(90))
        # Tapered Gothic Kite Shield
        add_box(bm, -0.17, -0.12, -0.28, 0.035, 0.36, 0.32, 0)
        add_box(bm, -0.17, -0.12, -0.54, 0.035, 0.22, 0.26, 0)
        add_box(bm, -0.19, -0.12, -0.36, 0.025, 0.06, 0.48, 1)  # Brass cross trim

    # Right Arm (layered pauldron + tapered arm + long runed sentinel greatsword raised in guard)
    def make_right_arm(bm):
        add_cylinder(bm, 0.05, 0.0, -0.02, 0.14, 0.10, 0.14, segments=8, mat_idx=1)
        add_cylinder(bm, 0.07, 0.0, -0.21, 0.068, 0.078, 0.30, segments=8, mat_idx=0)
        add_cylinder(bm, 0.07, -0.10, -0.40, 0.062, 0.054, 0.26, segments=8, mat_idx=0, rot_x=math.radians(90))
        # Greatsword angled upward/forward from gauntlet
        add_box(bm, 0.07, -0.24, -0.40, 0.22, 0.03, 0.035, 1)  # Crossguard
        add_cylinder(bm, 0.07, -0.64, -0.22, 0.044, 0.008, 0.92, segments=4, mat_idx=0, rot_x=math.radians(64))

    build_part("Legs", (0.0, 0.0, 0.92), make_legs, "sentinel_legs")
    build_part("Torso", (0.0, 0.0, 0.94), make_torso, "sentinel_torso", has_core=True)
    build_part("Head", (0.0, 0.0, 1.53), make_head, "sentinel_head", has_core=True)
    build_part("LeftArm", (-0.31, 0.0, 1.40), make_left_arm, "sentinel_larm")
    build_part("RightArm", (0.31, 0.0, 1.40), make_right_arm, "sentinel_rarm")

    return root
