"""
Ashen Spire — Hero Antique Gothic Cathedral Oak Pew Generator (Blender 5.2)
---------------------------------------------------------------------------
Generates SM_Prop_GothicPew_01 (260cm W x 64cm D x 116cm H, bottom_center pivot)
matching docs/concept/concept_gothic_pew.jpg (v2 photorealistic dark fantasy):
  - Refined 15th-century cathedral oak carpentry (authentic proportions, NOT cartoon boxes)
  - Sculpted S-curve bench-end standards with stepped moulded plinth bases
  - Recessed twin-lancet Gothic blind-tracery carved into outer bench-end panels
  - Multi-lobed carved oak poppyhead finials crowning both bench ends
  - Slanted 8-bay backrest with chamfered muntins, rounded top crest rail, and
    8 individual carved pointed-arch Gothic blind-tracery panels with inner cusps
  - Solid beveled oak seat plank with subtle organic wear-dip + front apron rail
  - Graceful central Gothic arched under-seat support leg
  - Hammered blackened wrought-iron corner straps with raised square rivets
  - Clean UCX_SM_Prop_GothicPew_01_* collision hulls + QA turnaround export

Run via:
  blender --background --python tools/blender/build_gothic_pew.py
"""

import math
import os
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


def make_oak_preview_mat(name="MI_Ashen_AgedOak"):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nodes = nt.nodes
    links = nt.links
    bsdf = nodes.get("Principled BSDF")

    tex_coord = nodes.new("ShaderNodeTexCoord")
    mapping = nodes.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (1.5, 10.0, 10.0)  # directional wood grain
    links.new(tex_coord.outputs["Object"], mapping.inputs["Vector"])

    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 9.0
    noise.inputs["Detail"].default_value = 10.0
    noise.inputs["Roughness"].default_value = 0.68
    noise.inputs["Distortion"].default_value = 1.4
    links.new(mapping.outputs["Vector"], noise.inputs["Vector"])

    mix = nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.inputs["A"].default_value = (0.105, 0.068, 0.042, 1.0)
    mix.inputs["B"].default_value = (0.048, 0.030, 0.018, 1.0)
    links.new(noise.outputs["Fac"], mix.inputs["Factor"])
    links.new(mix.outputs["Result"], bsdf.inputs["Base Color"])

    rmap = nodes.new("ShaderNodeMapRange")
    rmap.inputs["To Min"].default_value = 0.46
    rmap.inputs["To Max"].default_value = 0.72
    links.new(noise.outputs["Fac"], rmap.inputs["Value"])
    links.new(rmap.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.14
    bump.inputs["Distance"].default_value = 0.006
    links.new(noise.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_iron_preview_mat(name="MI_Ashen_WroughtIron"):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    nodes = nt.nodes
    links = nt.links
    bsdf = nodes.get("Principled BSDF")

    tex_coord = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 32.0
    noise.inputs["Detail"].default_value = 8.0
    links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])

    bsdf.inputs["Base Color"].default_value = (0.042, 0.042, 0.046, 1.0)
    bsdf.inputs["Metallic"].default_value = 0.88
    rmap = nodes.new("ShaderNodeMapRange")
    rmap.inputs["To Min"].default_value = 0.30
    rmap.inputs["To Max"].default_value = 0.52
    links.new(noise.outputs["Fac"], rmap.inputs["Value"])
    links.new(rmap.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.15
    bump.inputs["Distance"].default_value = 0.004
    links.new(noise.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def add_beveled_box(bm, center, size, bevel=0.005, segments=2, mat_idx=0, rot_x=0.0, rot_y=0.0, rot_z=0.0):
    sx, sy, sz = size
    res = bmesh.ops.create_cube(bm, size=1.0)
    verts = res["verts"]
    mat_scale = Matrix.Diagonal((sx, sy, sz, 1.0))
    mat_rot = Matrix.Rotation(rot_z, 4, "Z") @ Matrix.Rotation(rot_y, 4, "Y") @ Matrix.Rotation(rot_x, 4, "X")
    mat_trans = Matrix.Translation(center)
    bmesh.ops.transform(bm, matrix=mat_trans @ mat_rot @ mat_scale, verts=verts)

    edges = list({e for v in verts for e in v.link_edges})
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx

    if bevel > 0.0004:
        b = min(bevel, sx * 0.32, sy * 0.32, sz * 0.32)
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


def add_extruded_polygon_x(bm, x_center, thickness, poly_yz, bevel=0.005, mat_idx=0):
    """
    Extrudes a 2D closed polygon defined in (y, z) along the X axis centered at x_center.
    Used for sculpted S-curve bench-end standards and central arched support leg!
    """
    half_t = thickness * 0.5
    v_left = [bm.verts.new((x_center - half_t, y, z)) for (y, z) in poly_yz]
    v_right = [bm.verts.new((x_center + half_t, y, z)) for (y, z) in poly_yz]

    n = len(poly_yz)
    side_edges = []
    new_faces = []
    # Caps
    f_l = bm.faces.new(list(reversed(v_left)))
    f_r = bm.faces.new(v_right)
    new_faces.extend([f_l, f_r])
    # Perimeter quads
    for i in range(n):
        inext = (i + 1) % n
        f = bm.faces.new((v_left[i], v_left[inext], v_right[inext], v_right[i]))
        new_faces.append(f)

    for f in new_faces:
        f.material_index = mat_idx

    # Bevel only perimeter rim edges (edges belonging to cap faces)
    rim_edges = list(f_l.edges) + list(f_r.edges)
    if bevel > 0.0005:
        bev = bmesh.ops.bevel(
            bm,
            geom=rim_edges,
            offset=bevel,
            offset_type="OFFSET",
            segments=2,
            profile=0.5,
            affect="EDGES",
            clamp_overlap=True,
        )
        for f in bev.get("faces", []):
            f.material_index = mat_idx


def add_swept_rib(bm, pts_3d, width_u, depth_v, normal_axis="Y", mat_idx=0):
    """Sweeps a crisp chamfered Gothic tracery rib along a 3D polyline."""
    n = len(pts_3d)
    # 6-sided chamfered rib profile
    hu = width_u * 0.5
    hv = depth_v * 0.5
    prof = [
        (-hu, -hv),
        (hu, -hv),
        (hu, hv * 0.25),
        (hu * 0.45, hv),
        (-hu * 0.45, hv),
        (-hu, hv * 0.25),
    ]
    rings = []
    for i, p in enumerate(pts_3d):
        if i == 0:
            tang = (pts_3d[1] - pts_3d[0]).normalized()
        elif i == n - 1:
            tang = (pts_3d[-1] - pts_3d[-2]).normalized()
        else:
            tang = ((pts_3d[i] - pts_3d[i - 1]).normalized() + (pts_3d[i + 1] - pts_3d[i]).normalized()).normalized()

        if normal_axis == "Y":
            # Panel lies in X-Z plane, rib projects toward -Y (front of pew)
            depth_dir = Vector((0.0, -1.0, 0.0))
            u_dir = tang.cross(depth_dir).normalized()
        elif normal_axis == "X_NEG":
            # Left bench-end outer panel (lies in Y-Z plane, projects toward -X)
            depth_dir = Vector((-1.0, 0.0, 0.0))
            u_dir = tang.cross(depth_dir).normalized()
        else:
            # Right bench-end outer panel (lies in Y-Z plane, projects toward +X)
            depth_dir = Vector((1.0, 0.0, 0.0))
            u_dir = tang.cross(depth_dir).normalized()

        ring = [bm.verts.new(p + u_dir * u + depth_dir * v) for (u, v) in prof]
        rings.append(ring)

    np_len = len(prof)
    for i in range(n - 1):
        r0, r1 = rings[i], rings[i + 1]
        for j in range(np_len):
            jn = (j + 1) % np_len
            try:
                f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
                f.material_index = mat_idx
            except ValueError:
                pass
    try:
        bm.faces.new(list(reversed(rings[0]))).material_index = mat_idx
        bm.faces.new(rings[-1]).material_index = mat_idx
    except ValueError:
        pass


def add_gothic_blind_tracery_bay_front(bm, x_center, bay_w, z_bot, z_top, y_base, rake_rad, mat_idx=0):
    """
    Builds one recessed Gothic blind-tracery panel on the slanted backrest:
      - outer pointed lancet arch rib
      - inner cusped trefoil arch ribs (2 side foils + upper pointed apex)
    """
    def to_slanted(x, z, y_off=0.0):
        # Backrest tilts backward around z_bot by rake_rad
        dz = z - z_bot
        y = y_base + dz * math.sin(rake_rad) + y_off
        return Vector((x, y, z))

    half_w = bay_w * 0.5 - 0.014
    z_spring = z_top - bay_w * 0.62
    r_arch = bay_w * 0.88
    dx_c = r_arch - half_w
    th_apex = math.acos(min(0.999, dx_c / r_arch))

    # Left outer jamb + arch half
    pts_l = [to_slanted(x_center - half_w, z_bot + 0.01, -0.008)]
    steps = 10
    for k in range(steps + 1):
        ang = math.pi - (k / steps) * th_apex
        x = (x_center + dx_c) + r_arch * math.cos(ang)
        z = z_spring + r_arch * math.sin(ang)
        pts_l.append(to_slanted(x, z, -0.008))
    add_swept_rib(bm, pts_l, width_u=0.018, depth_v=0.018, normal_axis="Y", mat_idx=mat_idx)

    # Right outer jamb + arch half
    pts_r = [to_slanted(x_center + half_w, z_bot + 0.01, -0.008)]
    for k in range(steps + 1):
        ang = (k / steps) * th_apex
        x = (x_center - dx_c) + r_arch * math.cos(ang)
        z = z_spring + r_arch * math.sin(ang)
        pts_r.append(to_slanted(x, z, -0.008))
    add_swept_rib(bm, pts_r, width_u=0.018, depth_v=0.018, normal_axis="Y", mat_idx=mat_idx)

    # Inner trefoil cusp tracery (left lobe + right lobe + pointed apex cusp)
    cusp_z = z_spring + (z_top - z_spring) * 0.30
    cusp_in = half_w * 0.54
    apex_z = z_spring + r_arch * math.sin(th_apex) - 0.022

    inner_l = [
        to_slanted(x_center - half_w + 0.010, z_spring - 0.02, -0.005),
        to_slanted(x_center - half_w + 0.016, z_spring + 0.035, -0.005),
        to_slanted(x_center - cusp_in, cusp_z, -0.005),
        to_slanted(x_center - cusp_in * 0.72, cusp_z + 0.045, -0.005),
        to_slanted(x_center, apex_z, -0.005),
    ]
    inner_r = [
        to_slanted(x_center + half_w - 0.010, z_spring - 0.02, -0.005),
        to_slanted(x_center + half_w - 0.016, z_spring + 0.035, -0.005),
        to_slanted(x_center + cusp_in, cusp_z, -0.005),
        to_slanted(x_center + cusp_in * 0.72, cusp_z + 0.045, -0.005),
        to_slanted(x_center, apex_z, -0.005),
    ]
    add_swept_rib(bm, inner_l, width_u=0.013, depth_v=0.014, normal_axis="Y", mat_idx=mat_idx)
    add_swept_rib(bm, inner_r, width_u=0.013, depth_v=0.014, normal_axis="Y", mat_idx=mat_idx)


def add_gothic_blind_tracery_side(bm, x_face, y_center, bay_w, z_bot, z_top, side_sign, mat_idx=0):
    """Builds a carved Gothic lancet blind-tracery rib on the outer face of a bench-end standard."""
    axis_tag = "X_NEG" if side_sign < 0 else "X_POS"
    x_proj = x_face + side_sign * 0.006

    half_w = bay_w * 0.5 - 0.012
    z_spring = z_top - bay_w * 0.65
    r_arch = bay_w * 0.90
    dy_c = r_arch - half_w
    th_apex = math.acos(min(0.999, dy_c / r_arch))

    pts_f = [Vector((x_proj, y_center - half_w, z_bot + 0.01))]
    steps = 10
    for k in range(steps + 1):
        ang = math.pi - (k / steps) * th_apex
        y = (y_center + dy_c) + r_arch * math.cos(ang)
        z = z_spring + r_arch * math.sin(ang)
        pts_f.append(Vector((x_proj, y, z)))
    add_swept_rib(bm, pts_f, width_u=0.016, depth_v=0.016, normal_axis=axis_tag, mat_idx=mat_idx)

    pts_b = [Vector((x_proj, y_center + half_w, z_bot + 0.01))]
    for k in range(steps + 1):
        ang = (k / steps) * th_apex
        y = (y_center - dy_c) + r_arch * math.cos(ang)
        z = z_spring + r_arch * math.sin(ang)
        pts_b.append(Vector((x_proj, y, z)))
    add_swept_rib(bm, pts_b, width_u=0.016, depth_v=0.016, normal_axis=axis_tag, mat_idx=mat_idx)

    # Inner cusp pair
    cusp_z = z_spring + (z_top - z_spring) * 0.30
    cusp_in = half_w * 0.52
    apex_z = z_spring + r_arch * math.sin(th_apex) - 0.018
    for s in (-1, 1):
        pts_c = [
            Vector((x_proj, y_center + s * (half_w - 0.008), z_spring - 0.015)),
            Vector((x_proj, y_center + s * cusp_in, cusp_z)),
            Vector((x_proj, y_center, apex_z)),
        ]
        add_swept_rib(bm, pts_c, width_u=0.012, depth_v=0.012, normal_axis=axis_tag, mat_idx=mat_idx)


def add_poppyhead_finial(bm, x, y, z_base, mat_idx=0):
    """
    Sculpts a realistic 15th-century Gothic carved oak poppyhead finial
    (stepped moulded collar + central carved fleur-de-lis bud + 4 foliate scroll lobes).
    """
    # Moulded neck collar (lathed rings)
    collar_profile = [
        (0.000, 0.040),
        (0.014, 0.044),
        (0.026, 0.032),
        (0.040, 0.038),
        (0.052, 0.028),
    ]
    segs = 18
    rings = []
    for dz, r in collar_profile:
        ring = []
        for k in range(segs):
            ang = (2.0 * math.pi * k) / segs
            ring.append(bm.verts.new((x + r * 0.82 * math.cos(ang), y + r * 1.08 * math.sin(ang), z_base + dz)))
        rings.append(ring)
    for i in range(len(rings) - 1):
        for k in range(segs):
            kn = (k + 1) % segs
            bm.faces.new((rings[i][k], rings[i][kn], rings[i + 1][kn], rings[i + 1][k])).material_index = mat_idx

    # Carved central sculpted bud (organic tapered acorn/fleur-de-lis silhouette)
    bud_profile = [
        (0.050, 0.028),
        (0.075, 0.046),
        (0.110, 0.054),
        (0.145, 0.044),
        (0.175, 0.026),
        (0.198, 0.010),
    ]
    bud_rings = []
    for dz, r in bud_profile:
        ring = []
        for k in range(segs):
            ang = (2.0 * math.pi * k) / segs
            # Subtle 4-fold carved petal ribbing
            rib = 1.0 + 0.14 * math.cos(4.0 * ang)
            rx = r * 0.84 * rib
            ry = r * 1.12 * rib
            ring.append(bm.verts.new((x + rx * math.cos(ang), y + ry * math.sin(ang), z_base + dz)))
        bud_rings.append(ring)
    for i in range(len(bud_rings) - 1):
        for k in range(segs):
            kn = (k + 1) % segs
            bm.faces.new((bud_rings[i][k], bud_rings[i][kn], bud_rings[i + 1][kn], bud_rings[i + 1][k])).material_index = mat_idx
    # Cap apex
    apex_v = bm.verts.new((x, y, z_base + 0.208))
    for k in range(segs):
        kn = (k + 1) % segs
        bm.faces.new((bud_rings[-1][k], bud_rings[-1][kn], apex_v)).material_index = mat_idx

    # 2 prominent flanking foliate scroll ears (front & back in Y, classic cathedral poppyhead)
    for sy in (-1, 1):
        for dz_lobe, ry_off, r_lobe in ((0.095, 0.048, 0.028), (0.140, 0.036, 0.022)):
            res = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=r_lobe)
            verts = res["verts"]
            m = Matrix.Translation((x, y + sy * ry_off, z_base + dz_lobe)) @ Matrix.Diagonal((0.85, 1.05, 1.35, 1.0))
            bmesh.ops.transform(bm, matrix=m, verts=verts)
            for f in {f for v in verts for f in v.link_faces}:
                f.material_index = mat_idx


def add_iron_strap_with_rivets(bm, center, size, rivet_offsets, mat_idx=1, rot_x=0.0):
    add_beveled_box(bm, center, size, bevel=0.0025, segments=1, mat_idx=mat_idx, rot_x=rot_x)
    for roff in rivet_offsets:
        rpos = Vector(center) + Vector(roff)
        add_beveled_box(bm, rpos, (0.011, 0.011, 0.011), bevel=0.002, segments=1, mat_idx=mat_idx)


def build_gothic_pew():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)

    bm = bmesh.new()

    # Dimensions (meters): 2.60m W x 0.62m D x ~1.16m H (to poppyhead tip)
    W = 2.60
    HALF_W = W * 0.50
    END_T = 0.068  # refined 6.8cm oak end-standard thickness (authentic 15th c. carpentry)
    END_X = HALF_W - END_T * 0.5

    # Y coordinates (front of pew faces -Y; rear of bench is +Y)
    Y_FRONT = -0.28
    Y_BACK = 0.28
    SEAT_Z = 0.455
    RAKE_RAD = math.radians(7.5)

    # Material indices:
    # 0 = MI_Ashen_AgedOak
    # 1 = MI_Ashen_WroughtIron

    # ------------------------------------------------------------------
    # 1. SCULPTED BENCH-END STANDARDS (Left & Right) WITH STEPPED PLINTHS
    # ------------------------------------------------------------------
    # S-curve silhouette profile in (y, z) from front-bottom around armrest up to tall rear finial post
    standard_poly = [
        (Y_FRONT + 0.02, 0.07),
        (Y_BACK - 0.01, 0.07),
        (Y_BACK - 0.01, 0.94),
        (Y_BACK - 0.055, 0.97),
        (Y_BACK - 0.135, 0.97),
        (Y_BACK - 0.165, 0.92),
        (Y_BACK - 0.175, 0.74),
        (Y_BACK - 0.200, 0.68),
        (Y_BACK - 0.250, 0.645),
        (Y_FRONT + 0.07, 0.635),
        (Y_FRONT + 0.035, 0.615),
        (Y_FRONT + 0.015, 0.565),
        (Y_FRONT + 0.02, 0.47),
    ]

    for side in (-1, 1):
        ex = side * END_X
        # Stepped moulded plinth foot (Z = 0.00 .. 0.078m)
        add_beveled_box(bm, (ex, 0.0, 0.022), (END_T + 0.068, 0.62, 0.044), bevel=0.005, segments=2, mat_idx=0)
        add_beveled_box(bm, (ex, 0.0, 0.058), (END_T + 0.038, 0.58, 0.032), bevel=0.006, segments=2, mat_idx=0)

        # Sculpted S-curve oak standard
        add_extruded_polygon_x(bm, ex, END_T, standard_poly, bevel=0.006, mat_idx=0)

        # Carved outer face decorative stiles & twin Gothic blind-tracery lancets
        x_outer = ex + side * (END_T * 0.5)
        # Perimeter moulding strips framing the side recess
        add_beveled_box(bm, (x_outer + side * 0.005, Y_FRONT + 0.055, 0.35), (0.016, 0.045, 0.52), bevel=0.004, segments=1, mat_idx=0)
        add_beveled_box(bm, (x_outer + side * 0.005, Y_BACK - 0.045, 0.35), (0.016, 0.045, 0.52), bevel=0.004, segments=1, mat_idx=0)
        add_beveled_box(bm, (x_outer + side * 0.005, 0.005, 0.35), (0.014, 0.032, 0.50), bevel=0.003, segments=1, mat_idx=0)
        add_beveled_box(bm, (x_outer + side * 0.005, 0.005, 0.105), (0.016, 0.46, 0.035), bevel=0.004, segments=1, mat_idx=0)
        add_beveled_box(bm, (x_outer + side * 0.005, 0.005, 0.595), (0.016, 0.46, 0.035), bevel=0.004, segments=1, mat_idx=0)

        # Twin Gothic blind-tracery lancets on outer face
        add_gothic_blind_tracery_side(bm, x_outer, y_center=-0.105, bay_w=0.19, z_bot=0.12, z_top=0.575, side_sign=side, mat_idx=0)
        add_gothic_blind_tracery_side(bm, x_outer, y_center=+0.115, bay_w=0.19, z_bot=0.12, z_top=0.575, side_sign=side, mat_idx=0)

        # Carved Poppyhead Finial crowning the tall rear post
        add_poppyhead_finial(bm, ex, Y_BACK - 0.095, 0.968, mat_idx=0)

    # ------------------------------------------------------------------
    # 2. SOLID BEVELED OAK SEAT PLANK + SUBTLE WEAR DIP + FRONT APRON
    # ------------------------------------------------------------------
    inner_span = W - 2.0 * END_T + 0.01
    seat_depth = 0.405
    seat_y_center = -0.055
    seat_thick = 0.042

    # Build seat as 16 segmented X strips so we get a subtle, realistic 6mm organic center wear-dip!
    n_seat_segs = 16
    seg_w = inner_span / n_seat_segs
    for i in range(n_seat_segs):
        t = (i + 0.5) / n_seat_segs  # 0..1
        dip = -0.006 * math.sin(math.pi * t)
        sx = -inner_span * 0.5 + (i + 0.5) * seg_w
        add_beveled_box(
            bm,
            (sx, seat_y_center, SEAT_Z + dip),
            (seg_w + 0.002, seat_depth, seat_thick),
            bevel=0.006,
            segments=2,
            mat_idx=0,
        )

    # Rounded front bullnose lip along seat front edge
    add_beveled_box(bm, (0.0, seat_y_center - seat_depth * 0.5 + 0.008, SEAT_Z - 0.004), (inner_span, 0.030, 0.036), bevel=0.010, segments=2, mat_idx=0)

    # Under-seat structural front & rear apron rails
    add_beveled_box(bm, (0.0, seat_y_center - seat_depth * 0.5 + 0.036, SEAT_Z - 0.056), (inner_span, 0.032, 0.072), bevel=0.004, segments=1, mat_idx=0)
    add_beveled_box(bm, (0.0, Y_BACK - 0.145, SEAT_Z - 0.056), (inner_span, 0.036, 0.072), bevel=0.004, segments=1, mat_idx=0)

    # ------------------------------------------------------------------
    # 3. CENTRAL ARCHED GOTHIC UNDER-SEAT SUPPORT LEG (matches Plate 2 v2!)
    # ------------------------------------------------------------------
    arch_leg_poly = [
        (-0.22, 0.00),
        (-0.15, 0.00),
        (-0.13, 0.12),
        (-0.09, 0.21),
        (-0.04, 0.26),
        (0.00, 0.275),
        (0.04, 0.26),
        (0.09, 0.21),
        (0.13, 0.12),
        (0.15, 0.00),
        (0.22, 0.00),
        (0.21, 0.16),
        (0.18, 0.36),
        (0.18, SEAT_Z - 0.02),
        (-0.18, SEAT_Z - 0.02),
        (-0.18, 0.36),
        (-0.21, 0.16),
    ]
    # Shift poly Y to center under seat
    arch_leg_poly_shifted = [(y + seat_y_center + 0.01, z) for (y, z) in arch_leg_poly]
    add_extruded_polygon_x(bm, 0.0, 0.056, arch_leg_poly_shifted, bevel=0.005, mat_idx=0)

    # ------------------------------------------------------------------
    # 4. SLANTED 8-BAY GOTHIC BLIND-TRACERY BACKREST
    # ------------------------------------------------------------------
    back_z0 = SEAT_Z + 0.015
    back_z1 = 0.905
    back_h = back_z1 - back_z0
    back_y_bot = Y_BACK - 0.155

    # Solid recessed oak backrest panel
    back_mid_z = 0.5 * (back_z0 + back_z1)
    back_mid_y = back_y_bot + (back_mid_z - back_z0) * math.sin(RAKE_RAD)
    add_beveled_box(
        bm,
        (0.0, back_mid_y + 0.016, back_mid_z),
        (inner_span, 0.028, back_h),
        bevel=0.004,
        segments=1,
        mat_idx=0,
        rot_x=-RAKE_RAD,
    )

    # Bottom backrest rail & upper frieze rail
    add_beveled_box(bm, (0.0, back_y_bot + 0.002, back_z0 + 0.028), (inner_span, 0.044, 0.056), bevel=0.005, segments=2, mat_idx=0, rot_x=-RAKE_RAD)
    top_rail_y = back_y_bot + (back_z1 - back_z0) * math.sin(RAKE_RAD)
    add_beveled_box(bm, (0.0, top_rail_y - 0.002, back_z1 - 0.030), (inner_span, 0.048, 0.060), bevel=0.005, segments=2, mat_idx=0, rot_x=-RAKE_RAD)

    # Stout rounded top crest rail (hand-worn cap)
    add_beveled_box(bm, (0.0, top_rail_y + 0.006, back_z1 + 0.022), (inner_span + 0.01, 0.068, 0.046), bevel=0.014, segments=3, mat_idx=0, rot_x=-RAKE_RAD)

    # 8 Blind-Tracery Gothic Bays + 9 chamfered vertical divider muntins
    num_bays = 8
    muntin_w = 0.036
    usable_w = inner_span - muntin_w
    bay_pitch = usable_w / num_bays
    bay_inner_w = bay_pitch - muntin_w

    for i in range(num_bays + 1):
        mx = -usable_w * 0.5 + i * bay_pitch
        add_beveled_box(
            bm,
            (mx, back_mid_y - 0.002, back_mid_z),
            (muntin_w, 0.036, back_h - 0.09),
            bevel=0.005,
            segments=2,
            mat_idx=0,
            rot_x=-RAKE_RAD,
        )

    for i in range(num_bays):
        bx = -usable_w * 0.5 + (i + 0.5) * bay_pitch
        add_gothic_blind_tracery_bay_front(
            bm,
            x_center=bx,
            bay_w=bay_inner_w,
            z_bot=back_z0 + 0.052,
            z_top=back_z1 - 0.058,
            y_base=back_y_bot,
            rake_rad=RAKE_RAD,
            mat_idx=0,
        )

    # ------------------------------------------------------------------
    # 5. HAMMERED WROUGHT-IRON CORNER STRAPS & SQUARE RIVETS
    # ------------------------------------------------------------------
    for side in (-1, 1):
        # Upper backrest corner strap (inner face of bench-end onto top rail)
        sx_in = side * (END_X - END_T * 0.5 - 0.065)
        add_iron_strap_with_rivets(
            bm,
            center=(sx_in, top_rail_y - 0.026, back_z1 - 0.030),
            size=(0.13, 0.008, 0.030),
            rivet_offsets=[(-0.04, -0.005, 0.0), (0.04, -0.005, 0.0)],
            mat_idx=1,
            rot_x=-RAKE_RAD,
        )
        # Lower front seat apron iron strap
        add_iron_strap_with_rivets(
            bm,
            center=(sx_in, seat_y_center - seat_depth * 0.5 + 0.018, SEAT_Z - 0.054),
            size=(0.13, 0.009, 0.032),
            rivet_offsets=[(-0.04, -0.005, 0.0), (0.04, -0.005, 0.0)],
            mat_idx=1,
        )
        # Outer bench-end vertical forged bracket near front armrest drop
        x_out = side * (END_X + END_T * 0.5 + 0.005)
        add_iron_strap_with_rivets(
            bm,
            center=(x_out, Y_FRONT + 0.06, SEAT_Z - 0.054),
            size=(0.010, 0.085, 0.030),
            rivet_offsets=[(side * 0.005, -0.022, 0.0), (side * 0.005, 0.022, 0.0)],
            mat_idx=1,
        )

    # ------------------------------------------------------------------
    # FINALIZE VISUAL MESH
    # ------------------------------------------------------------------
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    mesh = bpy.data.meshes.new("SM_Prop_GothicPew_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Prop_GothicPew_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(make_oak_preview_mat("MI_Ashen_AgedOak"))
    obj.data.materials.append(make_iron_preview_mat("MI_Ashen_WroughtIron"))

    # Consistent world-scale cube-projected UVs (1 UV unit = 1m)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")

    # ------------------------------------------------------------------
    # SIMPLIFIED CONVEX COLLISION HULLS (UCX_SM_Prop_GothicPew_01_01..04)
    # ------------------------------------------------------------------
    colls = []
    coll_specs = [
        ("UCX_SM_Prop_GothicPew_01_01", (0.0, seat_y_center, SEAT_Z * 0.52), (W - 0.04, 0.44, SEAT_Z + 0.02)),
        ("UCX_SM_Prop_GothicPew_01_02", (0.0, back_mid_y + 0.02, 0.70), (W - 0.04, 0.14, 0.52)),
        ("UCX_SM_Prop_GothicPew_01_03", (-END_X, 0.0, 0.54), (0.12, 0.62, 1.08)),
        ("UCX_SM_Prop_GothicPew_01_04", (+END_X, 0.0, 0.54), (0.12, 0.62, 1.08)),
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
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Prop_GothicPew_01.blend"))

    # Run Normalization & Turnaround QA Gate
    report = qa.run_qa_gate(
        asset_name="SM_Prop_GothicPew_01",
        visual_objs=[obj],
        collision_objs=colls,
        pivot_mode="bottom_center",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(260.0, 62.0, 116.0),
        auto_smooth_angle_deg=38.0,
    )
    print(f"GothicPew QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_gothic_pew()
