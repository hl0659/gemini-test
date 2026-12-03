"""
Ashen Spire — Photorealistic Knight Battle-Worn Heater Shield Generator (Blender 5.2)
-------------------------------------------------------------------------------------
Generates SM_Shield_KnightHeater_01 (52cm W x 76cm H x 15cm curved depth, grip pivot at (0,0,0),
front face pointing -Y / +X ready for FP left-arm socket) matching docs/concept/concept_knight_arms.jpg:
  - Authentic curved laminated oak-plank heater shield silhouette (gentle cylindrical curvature)
  - Separate front painted gesso/linen face panel & rear vertical oak plank backing
  - Stitched rawhide / iron rim binding wrapping the entire shield perimeter with raised rivet studs
  - 3 hammered wrought-iron corner reinforcement brackets (top-left, top-right, bottom point)
  - Raised gothic spire relief boss emblem subtle on the center facing
  - Rear oiled dark-leather forearm enarmes (2 curved leather arm-straps + padded arm cushions + iron buckles)
  - 4 clean material slots: MI_Ashen_ShieldFace, MI_Ashen_AgedOak,
    MI_Ashen_WroughtIron, MI_Ashen_WornLeather
  - Clean UCX_SM_Shield_KnightHeater_01_01 collision hull + QA turnaround export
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
import build_gothic_wall_bay as bay


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def heater_half_width(z_norm):
    """
    Returns shield half-width (in meters) for normalized height z_norm in [-1, +1]
    (-1 = bottom point, +1 = gently arched top edge).
    Classic medieval Gothic heater shield proportions (max width ~50cm, height ~74cm).
    """
    if z_norm >= 0.88:
        # Subtle gabled/arched peak at very top edge
        u = (z_norm - 0.88) / 0.12
        return 0.250 * (1.0 - 0.08 * u)
    elif z_norm >= 0.20:
        # Nearly parallel upper flanks tapering gently downward
        u = (0.88 - z_norm) / 0.68
        return 0.250 * (1.0 - 0.07 * u)
    else:
        # Graceful Gothic ogive taper down to pointed bottom tip
        u = max(0.0, (z_norm + 1.0) / 1.20)  # 0 at bottom .. 1 at z_norm=0.20
        return 0.2325 * (u ** 0.62)


def shield_curve_y(x, thickness_offset=0.0):
    """
    Cylindrical curvature around vertical Z axis so shield wraps naturally around the Knight's forearm.
    Front faces -Y (convex toward -Y), rear faces +Y (concave for arm straps).
    Grip center sits near (0, 0, 0).
    """
    # Curvature radius R = 0.68m
    R = 0.68
    y_bend = (x * x) / (2.0 * R)
    return -0.065 + y_bend + thickness_offset


def build_knight_shield():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)

    bm = bmesh.new()

    # Material indices:
    # 0 = MI_Ashen_ShieldFace  (weathered charcoal-ash painted gesso/linen front)
    # 1 = MI_Ashen_AgedOak     (rear exposed oak plank backing)
    # 2 = MI_Ashen_WroughtIron (hammered iron corner plates, rivets, buckles)
    # 3 = MI_Ashen_WornLeather (rawhide rim binding & rear arm straps/pads)

    H_HALF = 0.370  # 74cm tall shield body
    THICK = 0.022   # 2.2cm laminated wood core

    # ------------------------------------------------------------------
    # 1. CURVED HEATER SHIELD BODY (front gesso face + rear oak face + bevel rim)
    # ------------------------------------------------------------------
    rows = 24
    cols = 14
    front_grid = []
    back_grid = []

    for r in range(rows + 1):
        z_norm = -1.0 + 2.0 * (r / rows)
        hw = heater_half_width(z_norm)
        # Subtle Gothic peak at top center (+2.2cm crown at X=0, z_norm=+1)
        f_row = []
        b_row = []
        for c in range(cols + 1):
            x_norm = -1.0 + 2.0 * (c / cols)
            x = x_norm * hw
            top_arch = 0.024 * (1.0 - abs(x_norm)) * max(0.0, (z_norm - 0.72) / 0.28)
            z = z_norm * H_HALF + top_arch
            yf = shield_curve_y(x, 0.0)
            yb = shield_curve_y(x, THICK)
            f_row.append(bm.verts.new((x, yf, z)))
            b_row.append(bm.verts.new((x, yb, z)))
        front_grid.append(f_row)
        back_grid.append(b_row)

    # Front & Back quads
    for r in range(rows):
        for c in range(cols):
            # Front faces -Y
            try:
                f1 = bm.faces.new((front_grid[r][c], front_grid[r][c + 1], front_grid[r + 1][c + 1], front_grid[r + 1][c]))
                f1.material_index = 0
            except ValueError:
                pass
            # Back faces +Y
            try:
                f2 = bm.faces.new((back_grid[r][c + 1], back_grid[r][c], back_grid[r + 1][c], back_grid[r + 1][c + 1]))
                f2.material_index = 1
            except ValueError:
                pass

    # Stitch outer perimeter edges between front & back
    for r in range(rows):
        bm.faces.new((front_grid[r][0], front_grid[r + 1][0], back_grid[r + 1][0], back_grid[r][0])).material_index = 3
        bm.faces.new((back_grid[r][cols], back_grid[r + 1][cols], front_grid[r + 1][cols], front_grid[r][cols])).material_index = 3
    for c in range(cols):
        bm.faces.new((front_grid[rows][c], front_grid[rows][c + 1], back_grid[rows][c + 1], back_grid[rows][c])).material_index = 3
        bm.faces.new((back_grid[0][c], back_grid[0][c + 1], front_grid[0][c + 1], front_grid[0][c])).material_index = 3

    # ------------------------------------------------------------------
    # 2. STITCHED RAWHIDE / METAL RIM BINDING + PERIMETER RIVETS
    # ------------------------------------------------------------------
    # Collect ordered closed perimeter polyline around the shield edge
    perim_pts = []
    # Top edge left -> right
    for c in range(cols + 1):
        perim_pts.append(front_grid[rows][c].co.copy())
    # Right edge top -> bottom
    for r in range(rows - 1, -1, -1):
        perim_pts.append(front_grid[r][cols].co.copy())
    # Left edge bottom -> top
    for r in range(1, rows):
        perim_pts.append(front_grid[r][0].co.copy())

    # Sweep thick beveled rim lip wrapping front & back of edge
    n_p = len(perim_pts)
    rim_rings = []
    rim_prof = [
        (-0.016, -0.008),
        ( 0.010, -0.008),
        ( 0.014,  0.004),
        ( 0.014,  THICK + 0.005),
        ( 0.006,  THICK + 0.008),
        (-0.014,  THICK + 0.006),
        (-0.014,  THICK - 0.002),
        (-0.016,  0.001),
    ]
    center_xz = Vector((0.0, 0.0, 0.04))
    for i in range(n_p):
        p = perim_pts[i]
        out_dir = Vector((p.x - center_xz.x, 0.0, p.z - center_xz.z)).normalized()
        y_dir = Vector((0.0, 1.0, 0.0))
        ring = [bm.verts.new(p + out_dir * u + y_dir * v) for (u, v) in rim_prof]
        rim_rings.append(ring)

    np_prof = len(rim_prof)
    for i in range(n_p):
        r0 = rim_rings[i]
        r1 = rim_rings[(i + 1) % n_p]
        for j in range(np_prof):
            jn = (j + 1) % np_prof
            try:
                bm.faces.new((r0[j], r1[j], r1[jn], r0[jn])).material_index = 3
            except ValueError:
                pass

    # Rivet studs spaced cleanly around the rim binding
    for i in range(0, n_p, 3):
        p = perim_pts[i]
        out_dir = Vector((p.x, 0.0, p.z - 0.04)).normalized()
        rp = p - out_dir * 0.006 + Vector((0.0, -0.009, 0.0))
        bay.add_beveled_box(bm, rp, (0.008, 0.006, 0.008), bevel=0.002, segments=1, mat_idx=2)

    # ------------------------------------------------------------------
    # 3. 3 HAMMERED WROUGHT-IRON CORNER REINFORCEMENT PLATES (Top-L, Top-R, Bottom Tip)
    # ------------------------------------------------------------------
    # Top-left & Top-right corner iron caps
    for side in (-1, 1):
        cx = side * 0.215
        cz = 0.335
        cy = shield_curve_y(cx, -0.005)
        yaw_c = -side * 0.30
        bay.add_beveled_box(bm, (cx, cy, cz), (0.088, 0.012, 0.088), bevel=0.003, segments=1, mat_idx=2)
        bay.add_beveled_box(bm, (cx + side * 0.015, cy - 0.005, cz + 0.018), (0.010, 0.007, 0.010), bevel=0.002, segments=1, mat_idx=2)
        bay.add_beveled_box(bm, (cx - side * 0.018, cy - 0.005, cz - 0.015), (0.010, 0.007, 0.010), bevel=0.002, segments=1, mat_idx=2)

    # Bottom tip iron shoe cap
    bay.add_beveled_box(bm, (0.0, shield_curve_y(0.0, -0.004), -0.335), (0.075, 0.016, 0.092), bevel=0.004, segments=1, mat_idx=2)

    # ------------------------------------------------------------------
    # 4. REAR LEATHER ARM-STRAPS (ENARMES), PADDED CUSHIONS & IRON BUCKLES
    # ------------------------------------------------------------------
    # Placed on concave rear face (+Y) straddling grip center (0, 0, 0)
    for sz in (-0.11, +0.13):
        # Padded dark leather forearm cushion bolted to rear oak face
        bay.add_beveled_box(bm, (0.0, shield_curve_y(0.0, THICK + 0.010), sz), (0.14, 0.020, 0.095), bevel=0.006, segments=2, mat_idx=3)
        # Arched leather arm-strap loop projecting toward +Y (around forearm)
        strap_pts = [
            Vector((-0.075, shield_curve_y(-0.075, THICK + 0.008), sz)),
            Vector((-0.068, shield_curve_y(0.0, THICK + 0.068), sz)),
            Vector(( 0.000, shield_curve_y(0.0, THICK + 0.092), sz)),
            Vector((+0.068, shield_curve_y(0.0, THICK + 0.068), sz)),
            Vector((+0.075, shield_curve_y(+0.075, THICK + 0.008), sz)),
        ]
        for i in range(len(strap_pts) - 1):
            p0, p1 = strap_pts[i], strap_pts[i + 1]
            mid = 0.5 * (p0 + p1)
            vec = p1 - p0
            ang_z = math.atan2(vec.y, vec.x)
            res = bmesh.ops.create_cube(bm, size=1.0)
            verts = res["verts"]
            m = Matrix.Translation(mid) @ Matrix.Rotation(ang_z, 4, "Z") @ Matrix.Diagonal((vec.length + 0.008, 0.010, 0.036, 1.0))
            bmesh.ops.transform(bm, matrix=m, verts=verts)
            for f in {f for v in verts for f in v.link_faces}:
                f.material_index = 3
        # Forged iron strap buckle on right side of strap
        bay.add_beveled_box(bm, (0.055, shield_curve_y(0.0, THICK + 0.078), sz), (0.026, 0.014, 0.044), bevel=0.003, segments=1, mat_idx=2)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("SM_Shield_KnightHeater_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Shield_KnightHeater_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_ShieldFace",  (0.08, 0.085, 0.092), 0.72, 0.0, 16.0, 0.16))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_AgedOak",     (0.11, 0.072, 0.045), 0.62, 0.0, 18.0, 0.15))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.05, 0.05, 0.055), 0.36, 0.90, 28.0, 0.16))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WornLeather", (0.14, 0.11, 0.082), 0.68, 0.0, 26.0, 0.14))

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=0.65)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Simplified shield collision box
    cbm = bmesh.new()
    res = bmesh.ops.create_cube(cbm, size=1.0)
    bmesh.ops.transform(cbm, matrix=Matrix.Translation((0.0, -0.02, 0.0)) @ Matrix.Diagonal((0.50, 0.12, 0.74, 1.0)), verts=res["verts"])
    cmesh = bpy.data.meshes.new("UCX_SM_Shield_KnightHeater_01_01")
    cbm.to_mesh(cmesh)
    cbm.free()
    cobj = bpy.data.objects.new("UCX_SM_Shield_KnightHeater_01_01", cmesh)
    bpy.context.scene.collection.objects.link(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Shield_KnightHeater_01.blend"))

    report = qa.run_qa_gate(
        asset_name="SM_Shield_KnightHeater_01",
        visual_objs=[obj],
        collision_objs=[cobj],
        pivot_mode="grip",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(54.0, 18.0, 78.0),
        auto_smooth_angle_deg=38.0,
    )
    print(f"Shield QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_knight_shield()
