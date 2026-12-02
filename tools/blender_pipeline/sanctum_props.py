"""
Ashen Spire — Fallen Vanguard's Sanctum Hero Mesh Suite (Blender 5.2, 0 Meshy Credits)
Generates monumental cathedral architecture & storytelling props with clean UVs and -colonly hulls.
Surfaces use Godot's 2K photo-scanned triplanar PBR & custom cloth/rune shaders for razor-sharp detail.
"""

import math
import os
import random
import sys
import bpy
import bmesh
from mathutils import Vector


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def ensure_dir(path: str):
    os.makedirs(path, exist_ok=True)


def add_box(bm, cx, cy, cz, sx, sy, sz, mat_idx=0, rot_x=0.0, rot_y=0.0, rot_z=0.0):
    res = bmesh.ops.create_cube(bm, size=1.0)
    verts = res["verts"]
    cx_c, cx_s = math.cos(rot_x), math.sin(rot_x)
    cy_c, cy_s = math.cos(rot_y), math.sin(rot_y)
    cz_c, cz_s = math.cos(rot_z), math.sin(rot_z)
    for v in verts:
        x, y, z = v.co.x * sx, v.co.y * sy, v.co.z * sz
        y, z = y * cx_c - z * cx_s, y * cx_s + z * cx_c
        x, z = x * cy_c - z * cy_s, x * cy_s + z * cy_c
        x, y = x * cz_c - y * cz_s, x * cz_s + y * cz_c
        v.co = Vector((x + cx, y + cy, z + cz))
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def add_cyl(bm, cx, cy, cz, r1, r2, depth, segments=16, mat_idx=0, rot_x=0.0, rot_y=0.0):
    res = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segments, radius1=r1, radius2=r2, depth=depth)
    verts = res["verts"]
    cx_c, cx_s = math.cos(rot_x), math.sin(rot_x)
    cy_c, cy_s = math.cos(rot_y), math.sin(rot_y)
    for v in verts:
        x, y, z = v.co.x, v.co.y, v.co.z
        y, z = y * cx_c - z * cx_s, y * cx_s + z * cx_c
        x, z = x * cy_c + z * cy_s, -x * cy_s + z * cy_c
        v.co = Vector((x + cx, y + cy, z + cz))
    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx


def finalize_and_export(name: str, bm: bmesh.types.BMesh, out_path: str, mat_names=None, bevel_w=0.015, col_boxes=None, displace_strength=0.0):
    mesh = bpy.data.meshes.new(f"{name}Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for mn in (mat_names or ["Mat_Default"]):
        mat = bpy.data.materials.get(mn) or bpy.data.materials.new(mn)
        obj.data.materials.append(mat)

    bpy.context.view_layer.objects.active = obj
    if bevel_w > 0.0:
        bev = obj.modifiers.new("Bevel", "BEVEL")
        bev.width = bevel_w
        bev.segments = 2
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(32.0)
        bpy.ops.object.modifier_apply(modifier=bev.name)

    if displace_strength > 0.0:
        sub = obj.modifiers.new("Sub", "SUBSURF")
        sub.subdivision_type = "SIMPLE"
        sub.levels = 2
        bpy.ops.object.modifier_apply(modifier=sub.name)
        tex = bpy.data.textures.new(f"{name}_disp", type="CLOUDS")
        tex.noise_scale = 0.55
        tex.noise_depth = 3
        disp = obj.modifiers.new("Disp", "DISPLACE")
        disp.texture = tex
        disp.texture_coords = "OBJECT"
        disp.strength = displace_strength
        bpy.ops.object.modifier_apply(modifier=disp.name)

    for p in obj.data.polygons:
        p.use_smooth = True

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.01)
    bpy.ops.object.mode_set(mode="OBJECT")

    children = []
    if col_boxes:
        cbm = bmesh.new()
        for cx, cy, cz, sx, sy, sz in col_boxes:
            add_box(cbm, cx, cy, cz, sx, sy, sz)
        cm = bpy.data.meshes.new(f"{name}Col")
        cbm.to_mesh(cm)
        cbm.free()
        cobj = bpy.data.objects.new(f"{name}-colonly", cm)
        bpy.context.collection.objects.link(cobj)
        cobj.parent = obj
        children.append(cobj)

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    for c in children:
        c.select_set(True)
    ensure_dir(os.path.dirname(out_path))
    bpy.ops.export_scene.gltf(filepath=out_path, export_format="GLB", use_selection=True, export_materials="EXPORT", export_apply=True)
    return obj


def build_cathedral_pillar_12m(out_dir: str):
    """Monumental 12.2m soaring gothic pier with mid-gallery corbel ring and clustered shafts."""
    bm = bmesh.new()
    add_box(bm, 0.0, 0.0, 0.35, 1.75, 1.75, 0.70)
    add_cyl(bm, 0.0, 0.0, 0.90, 0.92, 0.72, 0.44, segments=16)
    add_cyl(bm, 0.0, 0.0, 6.20, 0.56, 0.52, 10.40, segments=16)
    # 4 engaged colonnettes + diagonal ribs
    for i in range(4):
        ang = i * (math.pi * 0.5)
        add_cyl(bm, math.cos(ang) * 0.52, math.sin(ang) * 0.52, 6.20, 0.16, 0.14, 10.30, segments=10)
    # Mid-height gallery band at Z = 6.2m
    add_cyl(bm, 0.0, 0.0, 6.20, 0.78, 0.78, 0.28, segments=16)
    # Upper soaring capital
    add_cyl(bm, 0.0, 0.0, 11.55, 0.55, 0.94, 0.60, segments=16)
    add_box(bm, 0.0, 0.0, 12.00, 1.95, 1.95, 0.40)
    finalize_and_export(
        "CathedralPillar12m", bm, os.path.join(out_dir, "cathedral_pillar_12m.glb"),
        mat_names=["Stone"], bevel_w=0.018,
        col_boxes=[(0.0, 0.0, 6.1, 1.35, 1.35, 12.2)], displace_strength=0.016,
    )


def build_soaring_arch_7m(out_dir: str):
    """4m wide x 7m tall soaring pointed gothic nave arch bay."""
    bm = bmesh.new()
    add_box(bm, -1.62, 0.0, 2.3, 0.78, 0.96, 4.6)
    add_box(bm, 1.62, 0.0, 2.3, 0.78, 0.96, 4.6)
    for side in (-1.0, 1.0):
        for s in range(12):
            t = s / 11.0
            ang = t * (math.pi * 0.49)
            cx = side * (1.50 * math.cos(ang))
            cz = 4.20 + 2.15 * math.sin(ang)
            add_box(bm, cx, 0.0, cz, 0.42, 0.92, 0.44, rot_y=side * (ang - math.pi * 0.5))
    add_box(bm, -1.40, 0.0, 6.20, 1.20, 0.84, 1.60)
    add_box(bm, 1.40, 0.0, 6.20, 1.20, 0.84, 1.60)
    add_box(bm, 0.0, 0.0, 6.80, 4.02, 1.00, 0.56)
    finalize_and_export(
        "SoaringArch7m", bm, os.path.join(out_dir, "soaring_arch_7m.glb"),
        mat_names=["Stone"], bevel_w=0.016,
        col_boxes=[(-1.62, 0.0, 3.5, 0.85, 0.96, 7.0), (1.62, 0.0, 3.5, 0.85, 0.96, 7.0), (0.0, 0.0, 6.65, 4.0, 0.96, 0.85)],
        displace_strength=0.018,
    )


def build_rose_window_10m(out_dir: str):
    """Colossal 8m x 10m shattered gothic rose & lancet window tracery for the North Apse."""
    bm = bmesh.new()
    # Outer massive pointed frame
    add_box(bm, -3.75, 0.0, 4.5, 0.90, 1.10, 9.0)
    add_box(bm, 3.75, 0.0, 4.5, 0.90, 1.10, 9.0)
    for side in (-1.0, 1.0):
        for s in range(14):
            t = s / 13.0
            ang = t * (math.pi * 0.48)
            cx = side * (3.65 * math.cos(ang))
            cz = 5.6 + 4.1 * math.sin(ang)
            add_box(bm, cx, 0.0, cz, 0.65, 1.05, 0.70, rot_y=side * (ang - math.pi * 0.5))

    # Vertical stone lancet mullions (left intact + 1 broken)
    for mx, h in [(-1.8, 6.2), (0.0, 4.1), (1.8, 6.2)]:
        add_box(bm, mx, 0.0, h * 0.5, 0.28, 0.52, h)

    # Central rose tracery with intact outer ring & broken inner spokes connected to rim
    ring_z = 6.3
    for i in range(16):
        ang = i * (2.0 * math.pi / 16.0)
        rx = math.cos(ang) * 2.05
        rz = ring_z + math.sin(ang) * 2.05
        add_box(bm, rx, 0.0, rz, 0.24, 0.48, 0.86, rot_y=-ang)
        if i % 2 == 0 and i not in (4, 12):
            add_box(bm, math.cos(ang) * 1.05, 0.0, ring_z + math.sin(ang) * 1.05, 0.16, 0.36, 1.9, rot_y=ang + math.pi * 0.5)
    add_cyl(bm, 0.0, 0.0, ring_z, 0.48, 0.48, 0.52, segments=12, rot_x=math.radians(90))

    finalize_and_export(
        "RoseWindow10m", bm, os.path.join(out_dir, "rose_window_10m.glb"),
        mat_names=["Stone"], bevel_w=0.015, displace_strength=0.015,
    )


def build_abyssal_altar(out_dir: str):
    """Hero centerpiece: cracked gothic sacrificial altar + fractured floating Abyssal Monolith with rune veins."""
    bm = bmesh.new()
    # Stepped altar base (mat 0 = carved stone)
    add_box(bm, 0.0, 0.0, 0.16, 3.2, 2.2, 0.32, 0)
    add_box(bm, 0.0, 0.0, 0.44, 2.5, 1.6, 0.28, 0)
    # Pedestal & cracked sacrificial slab
    add_box(bm, 0.0, 0.0, 0.95, 1.6, 0.95, 0.78, 0)
    add_box(bm, -0.55, 0.0, 1.42, 1.15, 1.18, 0.22, 0, rot_y=0.03)
    add_box(bm, 0.58, 0.0, 1.40, 1.12, 1.16, 0.22, 0, rot_y=-0.04)

    # Shattered jagged Obelisk rising behind the altar
    add_box(bm, 0.0, 0.78, 1.85, 0.85, 0.65, 2.40, 0)
    # Floating fractured apex shard
    add_cyl(bm, 0.0, 0.78, 3.72, 0.44, 0.06, 1.15, segments=6, mat_idx=0)
    # Flanking broken shard spires
    add_cyl(bm, -0.78, 0.68, 2.15, 0.26, 0.04, 1.35, segments=5, mat_idx=0, rot_y=-0.16)
    add_cyl(bm, 0.78, 0.68, 2.05, 0.24, 0.04, 1.20, segments=5, mat_idx=0, rot_y=0.18)

    # Emissive Abyssal Arcane Sigil Fissures (angled diamond & fractured runic veins)
    add_box(bm, 0.0, 0.44, 1.95, 0.06, 0.06, 1.65, 1)
    add_box(bm, -0.14, 0.43, 2.22, 0.36, 0.06, 0.05, 1, rot_y=0.65)
    add_box(bm, 0.14, 0.43, 2.22, 0.36, 0.06, 0.05, 1, rot_y=-0.65)
    add_box(bm, -0.14, 0.43, 1.72, 0.32, 0.06, 0.05, 1, rot_y=-0.65)
    add_box(bm, 0.14, 0.43, 1.72, 0.32, 0.06, 0.05, 1, rot_y=0.65)
    add_box(bm, 0.0, -0.52, 0.96, 0.08, 0.06, 0.55, 1)
    add_box(bm, 0.0, 0.0, 1.52, 0.07, 1.02, 0.04, 1)

    finalize_and_export(
        "AbyssalAltar", bm, os.path.join(out_dir, "abyssal_altar.glb"),
        mat_names=["AltarStone", "AbyssalRunes"], bevel_w=0.014,
        col_boxes=[(0.0, 0.1, 1.1, 2.5, 1.6, 2.2)], displace_strength=0.012,
    )


def build_tattered_banner(out_dir: str):
    """Hanging medieval vanguard guild banner with cloth waves and notched/frayed bottom."""
    bm = bmesh.new()
    # Crossbar & iron rings (mat 1 = wood/iron)
    add_cyl(bm, 0.0, 0.0, 3.85, 0.04, 0.04, 1.35, segments=10, mat_idx=1, rot_y=math.radians(90))
    # Subdivided cloth strip hanging down with gentle wind wave (mat 0 = cloth)
    cols, rows = 8, 18
    width, height = 1.05, 3.65
    grid = []
    for r in range(rows + 1):
        v_frac = r / rows
        z = 3.82 - v_frac * height
        row_verts = []
        for c in range(cols + 1):
            u_frac = c / cols
            x = (u_frac - 0.5) * width
            # Subtle cloth fold & wind ripple increasing downward
            y = math.sin(u_frac * math.pi * 3.0) * 0.045 * (0.2 + v_frac) + math.sin(v_frac * 5.0) * 0.055 * v_frac
            # Swallowtail / ragged notch near bottom
            z_notch = z + abs(u_frac - 0.5) * 0.45 * max(0.0, (v_frac - 0.80) * 5.0)
            row_verts.append(bm.verts.new((x, y, z_notch)))
        grid.append(row_verts)
    for r in range(rows):
        for c in range(cols):
            f = bm.faces.new((grid[r][c], grid[r][c + 1], grid[r + 1][c + 1], grid[r + 1][c]))
            f.material_index = 0

    finalize_and_export(
        "TatteredBanner", bm, os.path.join(out_dir, "tattered_banner.glb"),
        mat_names=["BannerCloth", "BannerBar"], bevel_w=0.0,
    )


def build_timber_pew(out_dir: str):
    """2.8m weathered oak cathedral pew bench."""
    bm = bmesh.new()
    add_box(bm, 0.0, 0.0, 0.48, 2.8, 0.46, 0.07)  # Seat
    add_box(bm, 0.0, 0.20, 0.86, 2.8, 0.06, 0.56, rot_x=0.12)  # Backrest
    add_box(bm, 0.0, 0.24, 1.15, 2.86, 0.11, 0.07)  # Top rail
    for sx in (-1.34, 0.0, 1.34):
        add_box(bm, sx, 0.04, 0.46, 0.10, 0.48, 0.92)
    finalize_and_export(
        "TimberPew", bm, os.path.join(out_dir, "timber_pew.glb"),
        mat_names=["AgedOak"], bevel_w=0.008,
        col_boxes=[(0.0, 0.04, 0.52, 2.8, 0.52, 1.05)],
    )


def build_gnarled_roots(out_dir: str):
    """Organic twisted fen roots hanging down from skylight crevices."""
    bm = bmesh.new()
    rng = random.Random(909)
    for b in range(4):
        ox = (b - 1.5) * 0.42
        oy = rng.uniform(-0.3, 0.3)
        rings = []
        steps = 14
        for i in range(steps + 1):
            t = i / steps
            z = -t * rng.uniform(3.4, 5.2)
            cx = ox + math.sin(t * 6.0 + b) * 0.28 * (0.4 + t)
            cy = oy + math.cos(t * 5.0 + b * 1.7) * 0.28 * (0.4 + t)
            rad = 0.13 * (1.0 - t * 0.86)
            ring = []
            for k in range(7):
                a = k * (2.0 * math.pi / 7.0)
                ring.append(bm.verts.new((cx + math.cos(a) * rad, cy + math.sin(a) * rad, z)))
            rings.append(ring)
        for i in range(steps):
            r0, r1 = rings[i], rings[i + 1]
            for k in range(7):
                kn = (k + 1) % 7
                bm.faces.new((r0[k], r0[kn], r1[kn], r1[k]))
        bm.faces.new(rings[-1])

    finalize_and_export(
        "GnarledRoots", bm, os.path.join(out_dir, "gnarled_roots.glb"),
        mat_names=["RootBark"], bevel_w=0.0,
    )


def main():
    repo_root = sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else os.getcwd()
    out_dir = os.path.join(repo_root, "assets", "kits")
    clear_scene()

    build_cathedral_pillar_12m(out_dir)
    build_soaring_arch_7m(out_dir)
    build_rose_window_10m(out_dir)
    build_abyssal_altar(out_dir)
    build_tattered_banner(out_dir)
    build_timber_pew(out_dir)
    build_gnarled_roots(out_dir)
    print("SANCTUM_HERO_PROPS_SUCCESS")


if __name__ == "__main__":
    main()
