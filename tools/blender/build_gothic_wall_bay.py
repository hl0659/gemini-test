"""
Ashen Spire — Hero Gothic Cathedral Interior Wall Bay Generator (Blender 5.2)
-----------------------------------------------------------------------------
Generates SM_Gothic_WallBay_01 (400cm W x 76cm D x 600cm H, bottom_corner pivot)
matching docs/concept/concept_gothic_bay.jpg (v2 photorealistic dark fantasy):
  - Multi-tier stepped plinth with chamfered water-table profile
  - Real Nanite-grade beveled ashlar masonry courses (no flat box planes)
  - Clustered Gothic side buttress piers with moulded bases, shaft rings & capitals
  - Deep recessed pointed Gothic arch alcove with 3-order concentric archivolts
  - Clustered jamb colonnettes + slender central mullion shaft
  - Twin pointed lancet sub-arches + carved quatrefoil rose tracery medallion
  - Horizontal forged wrought-iron tie-rod with scrolled pier anchors
  - Twin wrought-iron Gothic wall sconce brackets with caged candle cups
  - Clean UCX_SM_Gothic_WallBay_01_* collision hulls + QA turnaround export

Run via:
  blender --background --python tools/blender/build_gothic_wall_bay.py
"""

import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import ashen_normalize_qa as qa


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def make_preview_mat(name, base_color, roughness, metallic=0.0, noise_scale=14.0, bump_strength=0.18):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nodes = nt.nodes
    links = nt.links
    bsdf = nodes.get("Principled BSDF")

    tex_coord = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = noise_scale
    noise.inputs["Detail"].default_value = 8.0
    noise.inputs["Roughness"].default_value = 0.65
    links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])

    # Subtle color variation
    mix = nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["Factor"].default_value = 0.25
    mix.inputs["A"].default_value = (*base_color, 1.0)
    darker = tuple(max(0.01, c * 0.68) for c in base_color)
    mix.inputs["B"].default_value = (*darker, 1.0)
    links.new(noise.outputs["Fac"], mix.inputs["Factor"])
    links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])

    # Roughness variation
    rmap = nodes.new("ShaderNodeMapRange")
    rmap.inputs["To Min"].default_value = max(0.08, roughness - 0.12)
    rmap.inputs["To Max"].default_value = min(0.98, roughness + 0.12)
    links.new(noise.outputs["Fac"], rmap.inputs["Value"])
    links.new(rmap.outputs["Result"], bsdf.inputs["Roughness"])

    bsdf.inputs["Metallic"].default_value = metallic

    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = bump_strength
    bump.inputs["Distance"].default_value = 0.015
    links.new(noise.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def add_beveled_box(bm, center, size, bevel=0.008, segments=2, mat_idx=0):
    """Creates a cleanly beveled rectangular block inside bmesh."""
    sx, sy, sz = size
    cx, cy, cz = center
    res = bmesh.ops.create_cube(bm, size=1.0)
    verts = res["verts"]
    mat_scale = Matrix.Diagonal((sx, sy, sz, 1.0))
    mat_trans = Matrix.Translation((cx, cy, cz))
    bmesh.ops.transform(bm, matrix=mat_trans @ mat_scale, verts=verts)

    edges = list({e for v in verts for e in v.link_edges})
    faces = list({f for v in verts for f in v.link_faces})
    for f in faces:
        f.material_index = mat_idx

    if bevel > 0.0005:
        b = min(bevel, sx * 0.35, sy * 0.35, sz * 0.35)
        bev = bmesh.ops.bevel(
            bm,
            geom=edges,
            offset=b,
            offset_type="OFFSET",
            segments=segments,
            profile=0.5,
            affect="EDGES",
            clamp_overlap=True,
        )
        for f in bev.get("faces", []):
            f.material_index = mat_idx


def add_cylinder(bm, center, radius_bottom, radius_top, height, segs=20, mat_idx=0, rot_euler=(0, 0, 0)):
    res = bmesh.ops.create_cone(
        bm,
        cap_ends=True,
        cap_tris=False,
        segments=segs,
        radius1=radius_bottom,
        radius2=radius_top,
        depth=height,
    )
    verts = res["verts"]
    mat = Matrix.Translation(center) @ Matrix.Rotation(rot_euler[2], 4, "Z") @ Matrix.Rotation(rot_euler[1], 4, "Y") @ Matrix.Rotation(rot_euler[0], 4, "X")
    bmesh.ops.transform(bm, matrix=mat, verts=verts)
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx


def add_moulded_column(bm, x, y, z0, z1, radius, mat_idx=1, segs=20, add_ring=True, ring_z=None):
    """Creates a Gothic engaged colonnette with moulded attic base, shaft, optional annulet ring, and carved stepped capital."""
    h_base = min(0.24, (z1 - z0) * 0.12)
    h_cap = min(0.26, (z1 - z0) * 0.13)

    # Attic base profile (plinth + lower torus + scotia + upper torus)
    add_beveled_box(bm, (x, y, z0 + h_base * 0.18), (radius * 2.55, radius * 2.55, h_base * 0.36), bevel=0.006, segments=1, mat_idx=mat_idx)
    add_cylinder(bm, (x, y, z0 + h_base * 0.50), radius * 1.38, radius * 1.24, h_base * 0.28, segs=segs, mat_idx=mat_idx)
    add_cylinder(bm, (x, y, z0 + h_base * 0.72), radius * 1.18, radius * 1.10, h_base * 0.18, segs=segs, mat_idx=mat_idx)
    add_cylinder(bm, (x, y, z0 + h_base * 0.90), radius * 1.20, radius * 1.02, h_base * 0.20, segs=segs, mat_idx=mat_idx)

    # Main shaft
    sz0 = z0 + h_base
    sz1 = z1 - h_cap
    add_cylinder(bm, (x, y, 0.5 * (sz0 + sz1)), radius, radius * 0.97, sz1 - sz0, segs=segs, mat_idx=mat_idx)

    # Optional Gothic shaft ring (annulet)
    if add_ring and ring_z is not None and sz0 + 0.2 < ring_z < sz1 - 0.2:
        add_cylinder(bm, (x, y, ring_z), radius * 1.24, radius * 1.24, 0.055, segs=segs, mat_idx=mat_idx)
        add_cylinder(bm, (x, y, ring_z + 0.04), radius * 1.16, radius * 1.0, 0.025, segs=segs, mat_idx=mat_idx)
        add_cylinder(bm, (x, y, ring_z - 0.04), radius * 1.0, radius * 1.16, 0.025, segs=segs, mat_idx=mat_idx)

    # Carved bell capital + stepped moulded abacus
    cz = sz1
    add_cylinder(bm, (x, y, cz + h_cap * 0.12), radius * 1.14, radius * 1.14, h_cap * 0.14, segs=segs, mat_idx=mat_idx)  # astragal ring
    add_cylinder(bm, (x, y, cz + h_cap * 0.45), radius * 1.04, radius * 1.48, h_cap * 0.54, segs=segs, mat_idx=mat_idx)  # bell
    add_beveled_box(bm, (x, y, cz + h_cap * 0.80), (radius * 2.85, radius * 2.85, h_cap * 0.16), bevel=0.005, segments=1, mat_idx=mat_idx)
    add_beveled_box(bm, (x, y, cz + h_cap * 0.93), (radius * 3.15, radius * 3.15, h_cap * 0.15), bevel=0.006, segments=1, mat_idx=mat_idx)


def sweep_profile_along_curve(bm, points_3d, profile_2d, mat_idx=1, closed_loop=False):
    """
    Sweeps a 2D cross-section [(u_radial, v_depth), ...] along a 3D polyline in the X-Z plane
    (where points lie in X-Z at constant Y, and profile u points outward in X-Z normal, v points along Y).
    """
    n_pts = len(points_3d)
    n_prof = len(profile_2d)
    rings = []

    for i, p in enumerate(points_3d):
        if closed_loop:
            p_prev = points_3d[(i - 1) % n_pts]
            p_next = points_3d[(i + 1) % n_pts]
            tang = (p_next - p_prev).normalized()
        else:
            if i == 0:
                tang = (points_3d[1] - points_3d[0]).normalized()
            elif i == n_pts - 1:
                tang = (points_3d[-1] - points_3d[-2]).normalized()
            else:
                t1 = (points_3d[i] - points_3d[i - 1]).normalized()
                t2 = (points_3d[i + 1] - points_3d[i]).normalized()
                tang = (t1 + t2).normalized()

        # Curve lies in X-Z plane; tangent = (tx, 0, tz)
        # In-plane normal pointing outward/upward = (-tz, 0, tx)
        normal_xz = Vector((-tang.z, 0.0, tang.x)).normalized()
        y_axis = Vector((0.0, 1.0, 0.0))

        ring = []
        for u, v in profile_2d:
            pos = p + normal_xz * u + y_axis * v
            ring.append(bm.verts.new(pos))
        rings.append(ring)

    seg_count = n_pts if closed_loop else n_pts - 1
    for i in range(seg_count):
        r0 = rings[i]
        r1 = rings[(i + 1) % n_pts]
        for j in range(n_prof):
            jn = (j + 1) % n_prof
            try:
                f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
                f.material_index = mat_idx
            except ValueError:
                pass

    if not closed_loop:
        try:
            f0 = bm.faces.new(list(reversed(rings[0])))
            f0.material_index = mat_idx
        except ValueError:
            pass
        try:
            f1 = bm.faces.new(rings[-1])
            f1.material_index = mat_idx
        except ValueError:
            pass


def pointed_arch_half_points(x_center, half_span, z_spring, arc_radius, y_pos, steps=18, side="left"):
    """
    Returns ordered 3D points along one half of a pointed Gothic arch from spring-line up to apex.
    For left half: circle center is at x_center + (arc_radius - half_span).
    """
    dx_center = arc_radius - half_span
    theta_apex = math.acos(min(0.9999, dx_center / arc_radius))
    pts = []
    for k in range(steps + 1):
        t = k / steps
        if side == "left":
            # from angle pi (left spring) down to pi - theta_apex (apex)
            ang = math.pi - t * theta_apex
            cx = x_center + dx_center
        else:
            # from angle 0 (right spring) up to theta_apex (apex)
            ang = t * theta_apex
            cx = x_center - dx_center
        x = cx + arc_radius * math.cos(ang)
        z = z_spring + arc_radius * math.sin(ang)
        pts.append(Vector((x, y_pos, z)))
    return pts


def add_pointed_arch_moulding(bm, x_center, half_span, z_spring, arc_radius, y_pos, profile_2d, steps=20, mat_idx=1):
    left_pts = pointed_arch_half_points(x_center, half_span, z_spring, arc_radius, y_pos, steps=steps, side="left")
    right_pts = pointed_arch_half_points(x_center, half_span, z_spring, arc_radius, y_pos, steps=steps, side="right")
    # Sweep each half cleanly to preserve crisp Gothic apex point
    sweep_profile_along_curve(bm, left_pts, profile_2d, mat_idx=mat_idx, closed_loop=False)
    # Mirror profile u for right half so outward normal matches
    mirrored_prof = [(-u, v) for (u, v) in reversed(profile_2d)]
    sweep_profile_along_curve(bm, right_pts, mirrored_prof, mat_idx=mat_idx, closed_loop=False)


def add_circle_tracery_ring(bm, x_center, z_center, radius, y_pos, profile_2d, segs=36, mat_idx=1):
    pts = []
    for i in range(segs):
        ang = (2.0 * math.pi * i) / segs
        pts.append(Vector((x_center + radius * math.cos(ang), y_pos, z_center + radius * math.sin(ang))))
    sweep_profile_along_curve(bm, pts, profile_2d, mat_idx=mat_idx, closed_loop=True)


def add_quatrefoil_tracery(bm, x_center, z_center, outer_r, y_pos, mat_idx=1):
    """Builds a sculpted Gothic quatrefoil rose medallion with outer ring and 4 recessed trefoil lobes."""
    # Outer moulded ring
    ring_prof = [
        (-0.045, -0.09),
        (0.045, -0.09),
        (0.055, -0.03),
        (0.040, 0.04),
        (0.015, 0.07),
        (-0.015, 0.07),
        (-0.040, 0.04),
        (-0.055, -0.03),
    ]
    add_circle_tracery_ring(bm, x_center, z_center, outer_r, y_pos, ring_prof, segs=40, mat_idx=mat_idx)

    # 4 Foils (top, bottom, left, right)
    lobe_prof = [
        (-0.028, -0.06),
        (0.028, -0.06),
        (0.032, 0.01),
        (0.014, 0.045),
        (-0.014, 0.045),
        (-0.032, 0.01),
    ]
    lobe_offset = outer_r * 0.44
    lobe_r = outer_r * 0.38
    for ang_deg in (0, 90, 180, 270):
        ang = math.radians(ang_deg)
        lx = x_center + lobe_offset * math.cos(ang)
        lz = z_center + lobe_offset * math.sin(ang)
        add_circle_tracery_ring(bm, lx, lz, lobe_r, y_pos + 0.015, lobe_prof, segs=24, mat_idx=mat_idx)

    # 4 Gothic cusp tips pointing inward between lobes
    for ang_deg in (45, 135, 225, 315):
        ang = math.radians(ang_deg)
        cx = x_center + (outer_r * 0.62) * math.cos(ang)
        cz = z_center + (outer_r * 0.62) * math.sin(ang)
        add_beveled_box(bm, (cx, y_pos + 0.01, cz), (0.07, 0.09, 0.07), bevel=0.012, segments=1, mat_idx=mat_idx)


def add_wall_sconce(bm, x, y_front, z, mat_idx=2):
    """Builds a realistic forged wrought-iron Gothic wall sconce with diamond backplate, scrolled arm, and caged candle cup."""
    # Chamfered diamond/lance backplate
    add_beveled_box(bm, (x, y_front - 0.015, z), (0.09, 0.022, 0.44), bevel=0.006, segments=1, mat_idx=mat_idx)
    add_beveled_box(bm, (x, y_front - 0.022, z + 0.16), (0.045, 0.024, 0.045), bevel=0.005, segments=1, mat_idx=mat_idx)
    add_beveled_box(bm, (x, y_front - 0.022, z - 0.16), (0.045, 0.024, 0.045), bevel=0.005, segments=1, mat_idx=mat_idx)

    # Curved bracket strut from lower plate out to candle cup
    arm_pts = [
        Vector((x, y_front - 0.02, z - 0.14)),
        Vector((x, y_front - 0.09, z - 0.08)),
        Vector((x, y_front - 0.17, z - 0.01)),
        Vector((x, y_front - 0.23, z + 0.04)),
    ]
    for i in range(len(arm_pts) - 1):
        p0, p1 = arm_pts[i], arm_pts[i + 1]
        mid = 0.5 * (p0 + p1)
        seg_vec = p1 - p0
        length = seg_vec.length
        pitch = math.atan2(seg_vec.z, -seg_vec.y)
        res = bmesh.ops.create_cube(bm, size=1.0)
        verts = res["verts"]
        m = Matrix.Translation(mid) @ Matrix.Rotation(-pitch, 4, "X") @ Matrix.Diagonal((0.024, length + 0.015, 0.024, 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=verts)
        for f in {f for v in verts for f in v.link_faces}:
            f.material_index = mat_idx

    # Upper horizontal brace
    add_beveled_box(bm, (x, y_front - 0.125, z + 0.04), (0.022, 0.22, 0.022), bevel=0.004, segments=1, mat_idx=mat_idx)

    # Drip pan & Gothic 6-prong torch/candle cage
    cup_y = y_front - 0.23
    cup_z = z + 0.055
    add_cylinder(bm, (x, cup_y, cup_z), 0.055, 0.092, 0.032, segs=12, mat_idx=mat_idx)
    add_cylinder(bm, (x, cup_y, cup_z + 0.075), 0.068, 0.088, 0.018, segs=12, mat_idx=mat_idx)  # mid ring
    add_cylinder(bm, (x, cup_y, cup_z + 0.155), 0.082, 0.096, 0.020, segs=12, mat_idx=mat_idx)  # crown ring
    for k in range(6):
        ang = (2.0 * math.pi * k) / 6.0
        px = x + 0.078 * math.cos(ang)
        py = cup_y + 0.078 * math.sin(ang)
        add_beveled_box(bm, (px, py, cup_z + 0.10), (0.014, 0.014, 0.19), bevel=0.003, segments=1, mat_idx=mat_idx)


def build_gothic_wall_bay():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)

    rng = random.Random(42)

    # Dimensions (meters): 4.0m W x 6.0m H x ~0.76m D
    W = 4.00
    H = 6.00
    X_MID = W * 0.50

    # Y coordinates (front faces -Y; rear of wall at Y = +0.34, front pier faces reach Y = -0.38)
    Y_BACK = 0.34
    Y_ALCOVE_WALL = 0.16
    Y_FRONT_WALL = -0.14
    Y_PIER_FRONT = -0.34

    bm = bmesh.new()

    # Material indices:
    # 0 = MI_Ashen_StoneAshlar (weathered limestone/granite ashlar courses)
    # 1 = MI_Ashen_StoneTrim (carved architectural mouldings, shafts, tracery, plinth)
    # 2 = MI_Ashen_WroughtIron (tie-rod, clamps, Gothic wall sconces)

    # ------------------------------------------------------------------
    # 1. SOLID STRUCTURAL BACKING CORE (prevents any light leak under Lumen)
    # ------------------------------------------------------------------
    add_beveled_box(bm, (X_MID, 0.25, H * 0.5), (W - 0.02, 0.18, H - 0.02), bevel=0.005, segments=1, mat_idx=0)

    # ------------------------------------------------------------------
    # 2. STEPPED MOULDED PLINTH BASE (Z = 0.00 .. 0.88m)
    # ------------------------------------------------------------------
    # Main wall plinth
    add_beveled_box(bm, (X_MID, -0.02, 0.11), (W, 0.72, 0.22), bevel=0.009, segments=2, mat_idx=1)
    add_beveled_box(bm, (X_MID, 0.00, 0.27), (W - 0.02, 0.66, 0.12), bevel=0.012, segments=2, mat_idx=1)
    # Dado stone blocks along plinth (Z = 0.33 .. 0.76m)
    dado_cols = 6
    dado_w = (W - 0.88) / dado_cols
    for i in range(dado_cols):
        bx = 0.44 + (i + 0.5) * dado_w
        jitter_y = rng.uniform(-0.005, 0.005)
        add_beveled_box(bm, (bx, -0.02 + jitter_y, 0.545), (dado_w - 0.010, 0.58, 0.42), bevel=0.008, segments=2, mat_idx=0)
    # Projecting alcove sill / bench ledge (Z = 0.76 .. 0.88m)
    add_beveled_box(bm, (X_MID, -0.04, 0.82), (W - 0.02, 0.68, 0.12), bevel=0.010, segments=2, mat_idx=1)

    # Pier stepped base plinth wrap (left & right corners)
    for px in (0.34, W - 0.34):
        add_beveled_box(bm, (px, -0.07, 0.12), (0.70, 0.84, 0.24), bevel=0.010, segments=2, mat_idx=1)
        add_beveled_box(bm, (px, -0.06, 0.30), (0.64, 0.78, 0.14), bevel=0.012, segments=2, mat_idx=1)
        add_beveled_box(bm, (px, -0.05, 0.58), (0.58, 0.72, 0.44), bevel=0.009, segments=2, mat_idx=1)
        add_beveled_box(bm, (px, -0.06, 0.84), (0.66, 0.80, 0.12), bevel=0.010, segments=2, mat_idx=1)

    # ------------------------------------------------------------------
    # 3. NANITE BEVELED ASHLAR COURSES — ALCOVE BACK WALL & UPPER SPANDREL
    # ------------------------------------------------------------------
    # Inner alcove ashlar masonry (Z = 0.88 .. 5.55m, X = 0.72 .. 3.28m)
    course_h = 0.26
    z_curr = 0.88
    row = 0
    while z_curr < 5.45:
        h_stone = min(course_h, 5.48 - z_curr)
        x_start = 0.68
        x_end = W - 0.68
        # Running bond stagger
        stagger = 0.22 if (row % 2 == 1) else 0.0
        x_cursor = x_start
        first = True
        while x_cursor < x_end - 0.04:
            bw = 0.46 if not first else (0.46 - stagger)
            if bw < 0.20:
                bw = 0.32
            bw = min(bw, x_end - x_cursor)
            bx = x_cursor + bw * 0.5
            jitter_y = rng.uniform(-0.007, 0.007)
            add_beveled_box(
                bm,
                (bx, Y_ALCOVE_WALL + 0.02 + jitter_y, z_curr + h_stone * 0.5),
                (bw - 0.009, 0.14, h_stone - 0.009),
                bevel=0.007,
                segments=1,
                mat_idx=0,
            )
            x_cursor += bw
            first = False
        z_curr += h_stone
        row += 1

    # Upper front spandrel ashlar wall OUTSIDE the main pointed arch (Z = 3.56 .. 5.82m)
    # Match inner edge smoothly to the outer archivolt so zero stair-step gaps appear!
    arch_span_outer = 1.32
    arch_radius_outer = 1.94
    arch_spring_z = 3.55
    dx_outer = arch_radius_outer - arch_span_outer

    z_curr = 3.56
    row = 0
    while z_curr < 5.78:
        h_stone = min(0.22, 5.78 - z_curr)
        # Evaluate arch width at the TOP of the course (narrowest point) so stone tucks cleanly behind hood-mould
        z_eval = z_curr + h_stone * 0.85
        zm = z_curr + h_stone * 0.5
        dz = z_eval - arch_spring_z
        if dz < arch_radius_outer:
            rad_x = math.sqrt(max(0.0, arch_radius_outer * arch_radius_outer - dz * dz))
            arch_half_w_at_z = max(0.0, rad_x - dx_outer)
        else:
            arch_half_w_at_z = 0.0

        # Above arch apex (~5.45m), span continuously across the full width
        if arch_half_w_at_z <= 0.06:
            sx0, sx1 = 0.56, W - 0.56
            n_stones = max(1, int(round((sx1 - sx0) / 0.42)))
            sw = (sx1 - sx0) / n_stones
            for k in range(n_stones):
                bx = sx0 + (k + 0.5) * sw
                jy = rng.uniform(-0.005, 0.005)
                add_beveled_box(
                    bm,
                    (bx, Y_FRONT_WALL + 0.14 + jy, zm),
                    (sw - 0.008, 0.36, h_stone - 0.008),
                    bevel=0.006,
                    segments=1,
                    mat_idx=0,
                )
        else:
            for side in (-1, 1):
                if side == -1:
                    sx0 = 0.56
                    # Tuck 3cm behind the outer hood-mould so no dark stairstep gap can show
                    sx1 = X_MID - arch_half_w_at_z + 0.03
                else:
                    sx0 = X_MID + arch_half_w_at_z - 0.03
                    sx1 = W - 0.56
                if sx1 - sx0 > 0.05:
                    n_stones = max(1, int(round((sx1 - sx0) / 0.40)))
                    sw = (sx1 - sx0) / n_stones
                    for k in range(n_stones):
                        bx = sx0 + (k + 0.5) * sw
                        jy = rng.uniform(-0.005, 0.005)
                        add_beveled_box(
                            bm,
                            (bx, Y_FRONT_WALL + 0.14 + jy, zm),
                            (sw - 0.008, 0.36, h_stone - 0.008),
                            bevel=0.006,
                            segments=1,
                            mat_idx=0,
                        )
        z_curr += h_stone
        row += 1

    # Top frieze & projecting cornice cap (Z = 5.78 .. 6.00m)
    add_beveled_box(bm, (X_MID, 0.04, 5.83), (W - 0.10, 0.56, 0.11), bevel=0.008, segments=2, mat_idx=1)
    add_beveled_box(bm, (X_MID, 0.00, 5.94), (W, 0.68, 0.12), bevel=0.010, segments=2, mat_idx=1)

    # ------------------------------------------------------------------
    # 4. CLUSTERED GOTHIC SIDE BUTTRESS PIERS (Left & Right)
    # ------------------------------------------------------------------
    for side in (-1, 1):
        px = 0.28 if side == -1 else W - 0.28
        # Solid ashlar pier core (beveled stacked courses)
        n_pier_courses = 12
        pier_z0 = 0.88
        pier_z1 = 5.78
        ph = (pier_z1 - pier_z0) / n_pier_courses
        for i in range(n_pier_courses):
            cz = pier_z0 + (i + 0.5) * ph
            jy = rng.uniform(-0.004, 0.004)
            add_beveled_box(bm, (px, -0.02 + jy, cz), (0.54, 0.68, ph - 0.008), bevel=0.009, segments=2, mat_idx=0)

        # Engaged main cylindrical buttress shaft on pier front-outer corner
        shaft_x = 0.34 if side == -1 else W - 0.34
        add_moulded_column(bm, shaft_x, Y_PIER_FRONT + 0.04, 0.88, 5.82, radius=0.145, mat_idx=1, segs=22, add_ring=True, ring_z=3.70)

        # Pier crowning capital & cornice block (Z = 5.80 .. 6.00m)
        add_beveled_box(bm, (px, -0.06, 5.92), (0.64, 0.78, 0.16), bevel=0.010, segments=2, mat_idx=1)

    # ------------------------------------------------------------------
    # 5. CLUSTERED JAMB COLONNETTES + CENTRAL MULLION SHAFT (Z = 0.88 .. 3.56m)
    # ------------------------------------------------------------------
    # 3 recessed jamb shafts on left and right sides of the alcove
    jamb_specs = [
        (0.68, -0.18, 0.078),
        (0.84, -0.09, 0.068),
        (0.98, 0.01, 0.060),
    ]
    for dx_l, y_s, rad in jamb_specs:
        # Left jamb
        add_moulded_column(bm, dx_l, y_s, 0.88, 3.58, radius=rad, mat_idx=1, segs=18, add_ring=False)
        # Right jamb (mirrored)
        add_moulded_column(bm, W - dx_l, y_s, 0.88, 3.58, radius=rad, mat_idx=1, segs=18, add_ring=False)

    # Central slender mullion colonnette dividing the alcove into twin lancets
    add_moulded_column(bm, X_MID, 0.01, 0.88, 3.60, radius=0.056, mat_idx=1, segs=18, add_ring=False)

    # ------------------------------------------------------------------
    # 6. MULTI-ORDER CONCENTRIC POINTED GOTHIC ARCHIVOLTS (3 stepped orders!)
    # ------------------------------------------------------------------
    # Order 1 (Outer Hood Moulding — bold projecting drip-mould)
    hood_prof = [
        (-0.04, -0.08),
        (0.085, -0.08),
        (0.095, -0.02),
        (0.072, 0.055),
        (0.025, 0.075),
        (-0.035, 0.055),
        (-0.045, 0.00),
    ]
    add_pointed_arch_moulding(bm, X_MID, half_span=1.34, z_spring=3.55, arc_radius=1.96, y_pos=-0.20, profile_2d=hood_prof, steps=22, mat_idx=1)

    # Order 2 (Middle Roll-and-Hollow Archivolt)
    mid_prof = [
        (-0.055, -0.10),
        (0.065, -0.10),
        (0.075, -0.01),
        (0.055, 0.075),
        (0.00, 0.095),
        (-0.048, 0.070),
        (-0.060, 0.00),
    ]
    add_pointed_arch_moulding(bm, X_MID, half_span=1.18, z_spring=3.55, arc_radius=1.78, y_pos=-0.10, profile_2d=mid_prof, steps=20, mat_idx=1)

    # Order 3 (Inner Chamfered Arch Rib framing the tracery)
    inner_prof = [
        (-0.045, -0.08),
        (0.055, -0.08),
        (0.060, 0.02),
        (0.030, 0.075),
        (-0.030, 0.075),
        (-0.052, 0.02),
    ]
    add_pointed_arch_moulding(bm, X_MID, half_span=1.02, z_spring=3.55, arc_radius=1.60, y_pos=0.00, profile_2d=inner_prof, steps=20, mat_idx=1)

    # ------------------------------------------------------------------
    # 7. TWIN LANCET SUB-ARCHES + QUATREFOIL ROSE TRACERY MEDALLION
    # ------------------------------------------------------------------
    lancet_prof = [
        (-0.032, -0.06),
        (0.032, -0.06),
        (0.038, 0.01),
        (0.018, 0.052),
        (-0.018, 0.052),
        (-0.038, 0.01),
    ]
    # Left & Right lancet sub-arches (spanning X = 1.00..2.00 and X = 2.00..3.00)
    add_pointed_arch_moulding(bm, X_MID - 0.50, half_span=0.50, z_spring=3.58, arc_radius=0.84, y_pos=0.01, profile_2d=lancet_prof, steps=16, mat_idx=1)
    add_pointed_arch_moulding(bm, X_MID + 0.50, half_span=0.50, z_spring=3.58, arc_radius=0.84, y_pos=0.01, profile_2d=lancet_prof, steps=16, mat_idx=1)

    # Sculpted Quatrefoil Rose Medallion in upper spandrel (Z = 4.62m)
    add_quatrefoil_tracery(bm, X_MID, z_center=4.60, outer_r=0.40, y_pos=0.01, mat_idx=1)

    # ------------------------------------------------------------------
    # 8. FORGED WROUGHT-IRON TIE-ROD & TWIN GOTHIC WALL SCONCES
    # ------------------------------------------------------------------
    # Heavy horizontal iron tie-rod flush within exact 400cm modular bay width (Z = 3.70m)
    tie_z = 3.70
    tie_y = -0.35
    add_beveled_box(bm, (X_MID, tie_y, tie_z), (W - 0.04, 0.052, 0.065), bevel=0.006, segments=1, mat_idx=2)
    # Iron collar bands clamping around both piers + forged front anchor brackets (stay within X in [0, 4.0m])
    for side in (-1, 1):
        cx = 0.31 if side == -1 else W - 0.31
        add_beveled_box(bm, (cx, -0.14, tie_z), (0.58, 0.50, 0.086), bevel=0.006, segments=1, mat_idx=2)
        for rx_off in (-0.16, 0.0, 0.16):
            add_beveled_box(bm, (cx + rx_off, tie_y - 0.032, tie_z), (0.024, 0.022, 0.024), bevel=0.004, segments=1, mat_idx=2)
        end_x = 0.04 if side == -1 else W - 0.04
        add_beveled_box(bm, (end_x, tie_y - 0.015, tie_z - 0.04), (0.055, 0.042, 0.16), bevel=0.007, segments=1, mat_idx=2)

    # Twin wrought-iron Gothic sconces on left & right piers at Z = 2.55m
    add_wall_sconce(bm, 0.34, Y_PIER_FRONT - 0.10, 2.55, mat_idx=2)
    add_wall_sconce(bm, W - 0.34, Y_PIER_FRONT - 0.10, 2.55, mat_idx=2)

    # ------------------------------------------------------------------
    # FINALIZE VISUAL MESH
    # ------------------------------------------------------------------
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new("SM_Gothic_WallBay_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Gothic_WallBay_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    # Assign canonical Ashen Spire material slots (photorealistic preview values)
    mat_ashlar = make_preview_mat("MI_Ashen_StoneAshlar", base_color=(0.14, 0.135, 0.125), roughness=0.84, metallic=0.0, noise_scale=12.0, bump_strength=0.22)
    mat_trim = make_preview_mat("MI_Ashen_StoneTrim", base_color=(0.18, 0.172, 0.158), roughness=0.76, metallic=0.0, noise_scale=16.0, bump_strength=0.14)
    mat_iron = make_preview_mat("MI_Ashen_WroughtIron", base_color=(0.045, 0.045, 0.048), roughness=0.38, metallic=0.88, noise_scale=28.0, bump_strength=0.16)

    obj.data.materials.append(mat_ashlar)
    obj.data.materials.append(mat_trim)
    obj.data.materials.append(mat_iron)

    # Generate clean consistent world-scale cube-projected UVs (1 UV unit = 1m for seamless tiling)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")

    # ------------------------------------------------------------------
    # SIMPLIFIED CONVEX COLLISION HULLS (UCX_SM_Gothic_WallBay_01_01..03)
    # ------------------------------------------------------------------
    colls = []
    coll_specs = [
        ("UCX_SM_Gothic_WallBay_01_01", (X_MID, 0.14, H * 0.5), (W, 0.42, H)),
        ("UCX_SM_Gothic_WallBay_01_02", (0.34, -0.06, H * 0.5), (0.68, 0.80, H)),
        ("UCX_SM_Gothic_WallBay_01_03", (W - 0.34, -0.06, H * 0.5), (0.68, 0.80, H)),
    ]
    for cname, cpos, csize in coll_specs:
        cbm = bmesh.new()
        res = bmesh.ops.create_cube(cbm, size=1.0)
        bmesh.ops.transform(cbm, matrix=Matrix.Translation(cpos) @ Matrix.Diagonal((*csize, 1.0)), verts=res["verts"])
        cmesh = bpy.data.meshes.new(cname)
        cbm.to_mesh(cmesh)
        cbm.free()
        cobj = bpy.data.objects.new(cname, cmesh)
        bpy.context.scene.collection.objects.link(cobj)
        colls.append(cobj)

    # Save .blend source
    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Gothic_WallBay_01.blend"))

    # Run Normalization & Turnaround QA Gate
    report = qa.run_qa_gate(
        asset_name="SM_Gothic_WallBay_01",
        visual_objs=[obj],
        collision_objs=colls,
        pivot_mode="bottom_corner",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(400.0, 90.0, 600.0),
        auto_smooth_angle_deg=38.0,
    )
    print(f"WallBay QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_gothic_wall_bay()
