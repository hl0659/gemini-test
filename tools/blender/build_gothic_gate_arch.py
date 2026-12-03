"""
Ashen Spire — Modular Arena Portcullis Gatehouse Bay Generator (Blender 5.2)
----------------------------------------------------------------------------
Generates SM_Gothic_GateArch_01 (400cm W x 90cm D x 600cm H, bottom_corner pivot)
designed to snap seamlessly alongside SM_Gothic_WallBay_01 on the 400cm grid:
  - Matching stepped side pier plinths, clustered side buttress piers & top cornice
  - Monumental open pointed Gothic archway (220cm wide x 455cm high clear opening)
  - 3-order concentric pointed stone archivolts & beveled spandrel ashlar courses
  - Heavy forged wrought-iron Arena Portcullis (partially raised to 285cm headroom
    OR closed gladiator gate—built closed at Z=0.10..4.45m with spiked bottom teeth
    and riveted lattice grid so arena bounds stay physically enclosed!)
  - Heavy oak gate-lintel crossbeam + twin Gothic wrought-iron sconces on outer piers
  - Clean UCX_SM_Gothic_GateArch_01_* collision hulls + QA turnaround export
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
import build_gothic_wall_bay as bay


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def build_gothic_gate_arch():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)
    rng = random.Random(202)

    W = 4.00
    H = 6.00
    X_MID = W * 0.50
    Y_FRONT_WALL = -0.14
    Y_PIER_FRONT = -0.34

    bm = bmesh.new()

    # Material indices:
    # 0 = MI_Ashen_StoneAshlar
    # 1 = MI_Ashen_StoneTrim
    # 2 = MI_Ashen_WroughtIron

    # 1. Stepped Side Pier Plinths (left & right only — center is open archway down to Z=0!)
    for px in (0.34, W - 0.34):
        bay.add_beveled_box(bm, (px, -0.07, 0.12), (0.70, 0.84, 0.24), bevel=0.010, segments=2, mat_idx=1)
        bay.add_beveled_box(bm, (px, -0.06, 0.30), (0.64, 0.78, 0.14), bevel=0.012, segments=2, mat_idx=1)
        bay.add_beveled_box(bm, (px, -0.05, 0.58), (0.58, 0.72, 0.44), bevel=0.009, segments=2, mat_idx=1)
        bay.add_beveled_box(bm, (px, -0.06, 0.84), (0.66, 0.80, 0.12), bevel=0.010, segments=2, mat_idx=1)

    # 2. Clustered Side Buttress Piers (matching SM_Gothic_WallBay_01 seamlessly)
    for side in (-1, 1):
        px = 0.28 if side == -1 else W - 0.28
        n_courses = 12
        ph = (5.78 - 0.88) / n_courses
        for i in range(n_courses):
            cz = 0.88 + (i + 0.5) * ph
            jy = rng.uniform(-0.004, 0.004)
            bay.add_beveled_box(bm, (px, -0.02 + jy, cz), (0.56, 0.70, ph - 0.008), bevel=0.009, segments=2, mat_idx=0)

        shaft_x = 0.34 if side == -1 else W - 0.34
        bay.add_moulded_column(bm, shaft_x, Y_PIER_FRONT + 0.04, 0.88, 5.82, radius=0.145, mat_idx=1, segs=22, add_ring=True, ring_z=3.70)
        bay.add_beveled_box(bm, (px, -0.06, 5.92), (0.64, 0.78, 0.16), bevel=0.010, segments=2, mat_idx=1)

    # 3. Inner Gate Jamb Wall Blocks + Clustered Jamb Colonnettes (Z = 0.00 .. 3.45m)
    for side in (-1, 1):
        jx = 0.72 if side == -1 else W - 0.72
        # Solid ashlar gate jamb reveal backing (full depth so gate passage feels thick and monumental)
        n_jc = 12
        jh = 3.45 / n_jc
        for i in range(n_jc):
            cz = (i + 0.5) * jh
            bay.add_beveled_box(bm, (jx, 0.06, cz), (0.38, 0.64, jh - 0.008), bevel=0.007, segments=1, mat_idx=0)

        # Engaged jamb shafts on front & back of gate passage
        sx_outer = 0.68 if side == -1 else W - 0.68
        sx_inner = 0.86 if side == -1 else W - 0.86
        bay.add_moulded_column(bm, sx_outer, -0.20, 0.0, 3.45, radius=0.082, mat_idx=1, segs=18, add_ring=False)
        bay.add_moulded_column(bm, sx_inner, -0.08, 0.0, 3.45, radius=0.068, mat_idx=1, segs=18, add_ring=False)

    # 4. Upper Spandrel Ashlar Wall & Top Cornice (Z = 3.45 .. 6.00m)
    arch_span_outer = 1.32
    arch_radius_outer = 1.94
    arch_spring_z = 3.45
    dx_outer = arch_radius_outer - arch_span_outer

    z_curr = 3.46
    while z_curr < 5.78:
        h_stone = min(0.22, 5.78 - z_curr)
        z_eval = z_curr + h_stone * 0.85
        zm = z_curr + h_stone * 0.5
        dz = z_eval - arch_spring_z
        if dz < arch_radius_outer:
            rad_x = math.sqrt(max(0.0, arch_radius_outer * arch_radius_outer - dz * dz))
            arch_half_w = max(0.0, rad_x - dx_outer)
        else:
            arch_half_w = 0.0

        if arch_half_w <= 0.06:
            sx0, sx1 = 0.56, W - 0.56
            n_st = max(1, int(round((sx1 - sx0) / 0.42)))
            sw = (sx1 - sx0) / n_st
            for k in range(n_st):
                bx = sx0 + (k + 0.5) * sw
                bay.add_beveled_box(bm, (bx, 0.08, zm), (sw - 0.008, 0.58, h_stone - 0.008), bevel=0.006, segments=1, mat_idx=0)
        else:
            for side in (-1, 1):
                sx0, sx1 = (0.56, X_MID - arch_half_w + 0.03) if side == -1 else (X_MID + arch_half_w - 0.03, W - 0.56)
                if sx1 - sx0 > 0.05:
                    n_st = max(1, int(round((sx1 - sx0) / 0.40)))
                    sw = (sx1 - sx0) / n_st
                    for k in range(n_st):
                        bx = sx0 + (k + 0.5) * sw
                        bay.add_beveled_box(bm, (bx, 0.08, zm), (sw - 0.008, 0.58, h_stone - 0.008), bevel=0.006, segments=1, mat_idx=0)
        z_curr += h_stone

    # Matching top frieze & cornice cap
    bay.add_beveled_box(bm, (X_MID, 0.04, 5.83), (W - 0.10, 0.60, 0.11), bevel=0.008, segments=2, mat_idx=1)
    bay.add_beveled_box(bm, (X_MID, 0.00, 5.94), (W, 0.70, 0.12), bevel=0.010, segments=2, mat_idx=1)

    # 5. Deep 3-Order Pointed Gate Archivolts (front + soffit depth)
    hood_prof = [(-0.04, -0.09), (0.09, -0.09), (0.10, -0.01), (0.07, 0.06), (0.02, 0.08), (-0.04, 0.05)]
    bay.add_pointed_arch_moulding(bm, X_MID, 1.34, 3.45, 1.96, -0.22, hood_prof, steps=22, mat_idx=1)

    mid_prof = [(-0.06, -0.14), (0.07, -0.14), (0.08, 0.16), (0.00, 0.22), (-0.06, 0.16)]
    bay.add_pointed_arch_moulding(bm, X_MID, 1.18, 3.45, 1.78, -0.06, mid_prof, steps=20, mat_idx=1)

    inner_prof = [(-0.05, -0.22), (0.06, -0.22), (0.06, 0.26), (-0.05, 0.26)]
    bay.add_pointed_arch_moulding(bm, X_MID, 1.04, 3.45, 1.62, 0.12, inner_prof, steps=20, mat_idx=1)

    # 6. HEAVY FORGED WROUGHT-IRON PORTCULLIS GRATE (seated in gate channel Y = 0.08)
    port_y = 0.08
    # 7 heavy vertical square iron bars with forged spear-spikes at bottom (Z = 0.12 .. arch curve)
    arch_r_in = 1.56
    arch_span_in = 1.02
    dx_in = arch_r_in - arch_span_in
    for k in range(7):
        bx = 1.08 + k * ((W - 2.16) / 6.0)
        dist_mid = abs(bx - X_MID)
        # Height where vertical bar meets inner pointed arch curve
        x_rel = dist_mid + dx_in
        z_top = 3.45 + math.sqrt(max(0.0, arch_r_in * arch_r_in - x_rel * x_rel)) + 0.04
        z_bot = 0.16
        bay.add_beveled_box(bm, (bx, port_y, 0.5 * (z_bot + z_top)), (0.046, 0.046, z_top - z_bot), bevel=0.005, segments=1, mat_idx=2)
        # Forged pyramid spike at bottom of portcullis bar
        bay.add_cylinder(bm, (bx, port_y, 0.08), 0.004, 0.032, 0.16, segs=4, mat_idx=2)

    # 7 heavy horizontal cross-bars with square forged rivet collars at every intersection
    for hz in (0.32, 0.92, 1.52, 2.12, 2.72, 3.32, 3.92):
        dz = max(0.0, hz - 3.45)
        if dz < arch_r_in:
            half_w = math.sqrt(max(0.0, arch_r_in * arch_r_in - dz * dz)) - dx_in
        else:
            half_w = 0.0
        span = min(2.12, max(0.4, half_w * 2.0 + 0.12))
        bay.add_beveled_box(bm, (X_MID, port_y, hz), (span, 0.058, 0.052), bevel=0.005, segments=1, mat_idx=2)
        for k in range(7):
            bx = 1.08 + k * ((W - 2.16) / 6.0)
            if abs(bx - X_MID) <= span * 0.5:
                bay.add_beveled_box(bm, (bx, port_y, hz), (0.072, 0.074, 0.072), bevel=0.005, segments=1, mat_idx=2)

    # Twin wrought-iron sconces on outer piers (matching WallBay height Z = 2.55m)
    bay.add_wall_sconce(bm, 0.34, Y_PIER_FRONT - 0.10, 2.55, mat_idx=2)
    bay.add_wall_sconce(bm, W - 0.34, Y_PIER_FRONT - 0.10, 2.55, mat_idx=2)

    # Solid dark stone recessed back-drop panel behind portcullis (gives ominous shadowed corridor depth!)
    bay.add_beveled_box(bm, (X_MID, 0.36, 3.00), (W - 0.04, 0.14, 5.96), bevel=0.004, segments=1, mat_idx=0)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("SM_Gothic_GateArch_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Gothic_GateArch_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_StoneAshlar", (0.14, 0.135, 0.125), 0.84, 0.0, 12.0, 0.22))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_StoneTrim",   (0.18, 0.172, 0.158), 0.76, 0.0, 16.0, 0.14))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.042, 0.042, 0.046), 0.36, 0.88, 28.0, 0.16))

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Collision hulls (solid closed gate barrier + piers)
    colls = []
    for cname, cpos, csize in [
        ("UCX_SM_Gothic_GateArch_01_01", (X_MID, 0.16, H * 0.5), (W, 0.44, H)),
        ("UCX_SM_Gothic_GateArch_01_02", (0.34, -0.06, H * 0.5), (0.68, 0.80, H)),
        ("UCX_SM_Gothic_GateArch_01_03", (W - 0.34, -0.06, H * 0.5), (0.68, 0.80, H)),
    ]:
        cbm = bmesh.new()
        res = bmesh.ops.create_cube(cbm, size=1.0)
        bmesh.ops.transform(cbm, matrix=Matrix.Translation(cpos) @ Matrix.Diagonal((*csize, 1.0)), verts=res["verts"])
        cmesh = bpy.data.meshes.new(cname)
        cbm.to_mesh(cmesh)
        cbm.free()
        cobj = bpy.data.objects.new(cname, cmesh)
        bpy.context.scene.collection.objects.link(cobj)
        colls.append(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Gothic_GateArch_01.blend"))

    report = qa.run_qa_gate(
        asset_name="SM_Gothic_GateArch_01",
        visual_objs=[obj],
        collision_objs=colls,
        pivot_mode="bottom_corner",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(400.0, 108.0, 600.0),
        auto_smooth_angle_deg=38.0,
    )
    print(f"GateArch QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_gothic_gate_arch()
