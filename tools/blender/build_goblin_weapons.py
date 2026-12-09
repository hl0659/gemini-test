#!/usr/bin/env python3
"""
Ashen Spire — Scavenged Floor 1 Goblin Weapons (Blender 5.2)
------------------------------------------------------------
Builds grounded dark-fantasy iron goblin blades adhering to
tools/pipeline/socket_contract.json (`weapon_r_socket`):
  - Origin (0,0,0) = primary grip center inside right palm
  - Blade tip along +Z, pommel along -Z
  - Primary striking edge along +X, blade flat along +/-Y
  - Beveled forged tang/bolster, subtle battle chips, wrapped leather grip,
    triangulated with weighted/beveled normals and convex UCX collision hulls.

Outputs:
  - ArtSource/Exports/Weapons/SM_Weapon_GoblinCleaver_01.fbx (~54 cm crude butcher cleaver)
  - ArtSource/Exports/Weapons/SM_Weapon_GoblinShiv_01.fbx    (~46 cm wicked curved scavenged dagger)
  - ArtSource/QA/Goblin_Weapons_preview.png
"""
from __future__ import annotations

import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.abspath(os.path.join(_TOOLS_BLENDER, "..", ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)

from lib.ue5_fbx_export import export_static_mesh_fbx

REPO_ROOT = Path(_REPO)
OUT_DIR = REPO_ROOT / "ArtSource" / "Exports" / "Weapons"
QA_DIR = REPO_ROOT / "ArtSource" / "QA"


def make_forged_iron_mat(name: str, base_rgb=(0.11, 0.105, 0.10), rough=0.48, metal=0.88) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*base_rgb, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    return mat


def make_leather_mat(name: str, base_rgb=(0.09, 0.065, 0.048), rough=0.76) -> bpy.types.Material:
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*base_rgb, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = 0.0
    return mat


def finalize_mesh(bm: bmesh.types.BMesh, name: str, mats: list[bpy.types.Material]) -> tuple[bpy.types.Object, bpy.types.Object]:
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    for m in mats:
        obj.data.materials.append(m)

    # Smooth shade with sharp edges by angle (38 deg) so bevels & flats look forged
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.02)
    bpy.ops.object.mode_set(mode="OBJECT")
    for p in obj.data.polygons:
        p.use_smooth = False

    # Convex UCX hull (triangulated)
    ubm = bmesh.new()
    ubm.from_mesh(obj.data)
    bmesh.ops.convex_hull(ubm, input=ubm.verts)
    bmesh.ops.triangulate(ubm, faces=ubm.faces)
    ume = bpy.data.meshes.new(f"UCX_{name}_01")
    ubm.to_mesh(ume)
    ubm.free()
    ucx = bpy.data.objects.new(f"UCX_{name}_01", ume)
    bpy.context.scene.collection.objects.link(ucx)
    return obj, ucx


def add_wrapped_grip(bm: bmesh.types.BMesh, z_bot: float, z_top: float, rx_mid: float, ry_mid: float):
    """Organic tapered oval wood/leather grip with overlapping diagonal rawhide wraps and iron rivets."""
    n_seg = 16
    n_rings = 10
    prev = None
    for k in range(n_rings + 1):
        t = k / n_rings
        z = z_bot + t * (z_top - z_bot)
        swell = 1.0 + 0.10 * math.sin(t * math.pi) + 0.08 * (1.0 - t) ** 2
        rx = rx_mid * swell
        ry = ry_mid * swell
        ring = []
        for i in range(n_seg):
            a = 2.0 * math.pi * i / n_seg
            ring.append(bm.verts.new((rx * math.cos(a), ry * math.sin(a), z)))
        if prev:
            for i in range(n_seg):
                j = (i + 1) % n_seg
                f = bm.faces.new((prev[i], prev[j], ring[j], ring[i]))
                f.material_index = 1
        else:
            bm.faces.new(list(reversed(ring))).material_index = 2
        prev = ring
    bm.faces.new(prev).material_index = 0

    # Overlapping rawhide leather wrap strips
    steps = 7
    for k in range(steps):
        t = (k + 0.5) / steps
        z0 = z_bot + 0.012 + t * (z_top - z_bot - 0.024)
        tilt = math.radians(10.0 if k % 2 == 0 else -10.0)
        mat = Matrix.Translation((0.0, 0.0, z0)) @ Matrix.Rotation(tilt, 4, "Y")
        ret = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=False, segments=16,
            radius1=rx_mid * 1.12, radius2=rx_mid * 1.06, depth=0.013, matrix=mat,
        )
        for v in ret["verts"]:
            v.co.y *= (ry_mid / rx_mid) * 1.05
        for f in set(f for v in ret["verts"] for f in v.link_faces):
            f.material_index = 1


def add_forged_bolster_and_pommel(bm: bmesh.types.BMesh, z_guard: float, guard_w: float, z_pom: float):
    """Beveled forged iron collar guard + tapered iron pommel knob with ring."""
    # Curved crude cross-guard with beveled edges
    n_x = 9
    rings = []
    for k in range(n_x):
        u = -1.0 + 2.0 * k / (n_x - 1)
        x = u * guard_w * 0.5 + 0.004
        # Slight upward hook toward +X edge
        z_off = 0.006 * (u * u) + (0.004 if u > 0 else 0.0)
        hy = 0.012 * (1.0 - 0.42 * abs(u))
        hz = 0.0075 * (1.0 - 0.35 * abs(u))
        rings.append([
            bm.verts.new((x, -hy, z_guard + z_off - hz)),
            bm.verts.new((x,  hy, z_guard + z_off - hz)),
            bm.verts.new((x,  hy, z_guard + z_off + hz)),
            bm.verts.new((x, -hy, z_guard + z_off + hz)),
        ])
    for k in range(len(rings) - 1):
        r0, r1 = rings[k], rings[k + 1]
        for i in range(4):
            j = (i + 1) % 4
            f = bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
            f.material_index = 0
    bm.faces.new(list(reversed(rings[0]))).material_index = 0
    bm.faces.new(rings[-1]).material_index = 0

    # Tapered forged pommel cap
    ret = bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=10,
        radius1=0.014, radius2=0.020, depth=0.022,
        matrix=Matrix.Translation((0.0, 0.0, z_pom)),
    )
    for v in ret["verts"]:
        v.co.y *= 0.78
    for f in set(f for v in ret["verts"] for f in v.link_faces):
        f.material_index = 0


def build_blade_loft(bm: bmesh.types.BMesh, stations: list[tuple[float, float, float, float, float]]):
    """Build a crisp hollow-ground forged iron blade loft with spine bevel + sharp +X edge."""
    # Each station: (z, spine_x, edge_x, spine_half_y, bevel_half_y)
    # 7-vertex cross-section: flat back spine -> upper bevel -> hollow -> edge shoulder -> razor edge -> mirror
    rings = []
    for z, sx, ex, sy, by in stations:
        w = ex - sx
        x_sp_b = sx + w * 0.14
        x_bev = sx + w * 0.72
        rings.append([
            bm.verts.new((sx,     -sy * 0.78, z)),
            bm.verts.new((x_sp_b, -sy,        z)),
            bm.verts.new((x_bev,  -by,        z)),
            bm.verts.new((ex,      0.0,       z)),
            bm.verts.new((x_bev,   by,        z)),
            bm.verts.new((x_sp_b,  sy,        z)),
            bm.verts.new((sx,      sy * 0.78, z)),
        ])
    n = 7
    for k in range(len(rings) - 1):
        r0, r1 = rings[k], rings[k + 1]
        for i in range(n):
            j = (i + 1) % n
            f = bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
            f.material_index = 0
    bm.faces.new(list(reversed(rings[0]))).material_index = 0
    bm.faces.new(rings[-1]).material_index = 0


def build_cleaver(mats) -> tuple[bpy.types.Object, bpy.types.Object]:
    """~54 cm grounded dark-fantasy Goblin Cleaver (Moria/Orc butcher falchion silhouette)."""
    bm = bmesh.new()
    add_wrapped_grip(bm, -0.095, 0.078, 0.0155, 0.0120)
    add_forged_bolster_and_pommel(bm, 0.082, 0.088, -0.106)

    # Smooth sweeping falchion/cleaver belly with subtle authentic battle chips (not cartoon zigzags)
    stations = [
        (0.086, -0.017,  0.025, 0.0046, 0.0032),
        (0.115, -0.018,  0.032, 0.0046, 0.0032),
        (0.155, -0.019,  0.042, 0.0045, 0.0030),
        (0.195, -0.020,  0.050, 0.0044, 0.0029),
        (0.212, -0.020,  0.043, 0.0044, 0.0028),  # crisp 7mm battle nick
        (0.228, -0.020,  0.055, 0.0043, 0.0028),
        (0.275, -0.019,  0.064, 0.0042, 0.0026),
        (0.320, -0.017,  0.070, 0.0040, 0.0024),
        (0.335, -0.016,  0.062, 0.0039, 0.0023),  # crisp 8mm battle nick
        (0.350, -0.015,  0.072, 0.0037, 0.0022),
        (0.388, -0.008,  0.066, 0.0032, 0.0018),
        (0.415,  0.004,  0.050, 0.0024, 0.0013),
        (0.432,  0.022,  0.034, 0.0014, 0.0007),  # clipped cleaver beak
    ]
    build_blade_loft(bm, stations)
    return finalize_mesh(bm, "SM_Weapon_GoblinCleaver_01", mats)


def build_shiv(mats) -> tuple[bpy.types.Object, bpy.types.Object]:
    """~46 cm wicked recurve scavenged Goblin Dagger / Short-Blade."""
    bm = bmesh.new()
    add_wrapped_grip(bm, -0.090, 0.074, 0.0140, 0.0110)
    add_forged_bolster_and_pommel(bm, 0.078, 0.074, -0.100)

    stations = [
        (0.082, -0.014,  0.022, 0.0040, 0.0028),
        (0.115, -0.013,  0.027, 0.0038, 0.0026),
        (0.155, -0.012,  0.031, 0.0036, 0.0024),
        (0.195, -0.010,  0.033, 0.0034, 0.0022),
        (0.212, -0.010,  0.027, 0.0033, 0.0021),  # gut-hook notch
        (0.228, -0.009,  0.033, 0.0032, 0.0020),
        (0.270, -0.005,  0.028, 0.0028, 0.0017),
        (0.315,  0.002,  0.020, 0.0022, 0.0013),
        (0.358,  0.011,  0.014, 0.0011, 0.0006),  # wicked curved stinger point
    ]
    build_blade_loft(bm, stations)
    return finalize_mesh(bm, "SM_Weapon_GoblinShiv_01", mats)


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)

    mats = [
        make_forged_iron_mat("MI_Ashen_GoblinRustyIron", (0.12, 0.11, 0.10), rough=0.46, metal=0.88),
        make_leather_mat("MI_Ashen_GoblinGripLeather", (0.09, 0.065, 0.048), rough=0.78),
        make_leather_mat("MI_Ashen_GoblinWood", (0.13, 0.095, 0.07), rough=0.82),
    ]

    cleaver, cleaver_ucx = build_cleaver(mats)
    shiv, shiv_ucx = build_shiv(mats)

    # Convert meters -> exact UE5 1:1 cm vertex coordinates for export_static_mesh_fbx (scale_length=0.01)
    for o in (cleaver, cleaver_ucx, shiv, shiv_ucx):
        for v in o.data.vertices:
            v.co *= 100.0
        o.data.update()

    cleaver_fbx = export_static_mesh_fbx(OUT_DIR / "SM_Weapon_GoblinCleaver_01.fbx", [cleaver, cleaver_ucx])
    shiv_fbx = export_static_mesh_fbx(OUT_DIR / "SM_Weapon_GoblinShiv_01.fbx", [shiv, shiv_ucx])

    # Render full-length side-by-side preview
    cleaver_ucx.hide_render = True
    shiv_ucx.hide_render = True
    cleaver.location = (-13.0, 0.0, 0.0)
    shiv.location = (13.0, 0.0, 0.0)

    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 960
    scene.render.resolution_y = 720
    world = bpy.data.worlds.new("W")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.14, 0.16, 0.19, 1.0)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.7

    center = Vector((0.0, 0.0, 16.0))
    for name, loc, energy in [
        ("Key", Vector((45.0, -90.0, 60.0)), 220000.0),
        ("Fill", Vector((-60.0, -50.0, 25.0)), 75000.0),
        ("Rim", Vector((0.0, 85.0, 60.0)), 140000.0),
    ]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 40.0
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (center - loc).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("C")
    cd.lens = 50.0
    cd.clip_start = 1.0
    cd.clip_end = 10000.0
    cam = bpy.data.objects.new("C", cd)
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = Vector((0.0, -115.0, 16.0))
    cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.render.filepath = str(QA_DIR / "Goblin_Weapons_preview.png")
    bpy.ops.render.render(write_still=True)

    c_dims = cleaver.dimensions
    s_dims = shiv.dimensions
    print(f"GOBLIN_WEAPONS_OK cleaver={cleaver_fbx.name} ({c_dims.x:.1f}x{c_dims.y:.1f}x{c_dims.z:.1f}cm) shiv={shiv_fbx.name} ({s_dims.x:.1f}x{s_dims.y:.1f}x{s_dims.z:.1f}cm)")


if __name__ == "__main__":
    main()
