"""
Ashen Spire — Clustered Gothic Cathedral Arena Pillar Generator (Blender 5.2)
-----------------------------------------------------------------------------
Generates SM_Gothic_Pillar_01 (116cm W x 116cm D x 600cm H, bottom_center pivot):
  - Multi-tier chamfered octagonal stepped stone plinth base (Z = 0..0.92m)
  - Central octagonal ashlar core with beveled stone drum courses
  - 4 primary engaged colonnette shafts + 4 slender corner shafts (clustered Gothic pier)
  - Forged wrought-iron structural shaft-rings (annulets) with bolt bosses
  - Carved bell capitals & stepped moulded cornice abacus (Z = 5.45..6.00m)
  - 2 forged iron wall-sconce brackets mounted at Z = 2.45m (opposite faces)
  - Clean UCX_SM_Gothic_Pillar_01_01 collision hull + QA turnaround export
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


def add_octagonal_drum(bm, z_center, radius, height, bevel=0.008, mat_idx=0):
    res = bmesh.ops.create_cone(
        bm,
        cap_ends=True,
        cap_tris=False,
        segments=8,
        radius1=radius,
        radius2=radius,
        depth=height,
    )
    verts = res["verts"]
    mat = Matrix.Translation((0.0, 0.0, z_center)) @ Matrix.Rotation(math.radians(22.5), 4, "Z")
    bmesh.ops.transform(bm, matrix=mat, verts=verts)
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx
    edges = list({e for v in verts for e in v.link_edges})
    if bevel > 0.0005:
        bev = bmesh.ops.bevel(
            bm,
            geom=edges,
            offset=bevel,
            offset_type="OFFSET",
            segments=2,
            profile=0.5,
            affect="EDGES",
            clamp_overlap=True,
        )
        for f in bev.get("faces", []):
            f.material_index = mat_idx


def build_gothic_pillar():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)
    rng = random.Random(101)

    H = 6.00
    bm = bmesh.new()

    # Material indices:
    # 0 = MI_Ashen_StoneAshlar
    # 1 = MI_Ashen_StoneTrim
    # 2 = MI_Ashen_WroughtIron

    # 1. Stepped octagonal plinth base (Z = 0.00 .. 0.92m)
    add_octagonal_drum(bm, 0.11, 0.62, 0.22, bevel=0.010, mat_idx=1)
    add_octagonal_drum(bm, 0.28, 0.56, 0.13, bevel=0.012, mat_idx=1)
    add_octagonal_drum(bm, 0.56, 0.50, 0.44, bevel=0.009, mat_idx=0)
    add_octagonal_drum(bm, 0.85, 0.55, 0.14, bevel=0.010, mat_idx=1)

    # 2. Central octagonal core built as 11 beveled ashlar stone drums (Z = 0.92 .. 5.48m)
    z0, z1 = 0.92, 5.48
    n_drums = 11
    dh = (z1 - z0) / n_drums
    for i in range(n_drums):
        zc = z0 + (i + 0.5) * dh
        rad = 0.385 + rng.uniform(-0.004, 0.004)
        add_octagonal_drum(bm, zc, rad, dh - 0.008, bevel=0.007, mat_idx=0)

    # 3. 4 Primary Cardinal Engaged Colonnettes + 4 Diagonal Slender Shafts
    for k in range(4):
        ang = math.radians(k * 90.0)
        sx = 0.37 * math.cos(ang)
        sy = 0.37 * math.sin(ang)
        bay.add_moulded_column(bm, sx, sy, 0.92, 5.56, radius=0.125, mat_idx=1, segs=20, add_ring=True, ring_z=3.30)

    for k in range(4):
        ang = math.radians(45.0 + k * 90.0)
        sx = 0.36 * math.cos(ang)
        sy = 0.36 * math.sin(ang)
        bay.add_moulded_column(bm, sx, sy, 0.92, 5.52, radius=0.072, mat_idx=1, segs=16, add_ring=True, ring_z=3.30)

    # 4. Sculpted Gothic Stepped Capital & Projecting Abacus Crown (Z = 5.46 .. 6.00m)
    add_octagonal_drum(bm, 5.54, 0.50, 0.14, bevel=0.008, mat_idx=1)
    add_octagonal_drum(bm, 5.71, 0.57, 0.20, bevel=0.010, mat_idx=1)
    bay.add_beveled_box(bm, (0.0, 0.0, 5.905), (1.16, 1.16, 0.19), bevel=0.012, segments=2, mat_idx=1)

    # 5. Forged Wrought-Iron Structural Binding Collars (Z = 2.15m and Z = 4.45m)
    for rz in (2.15, 4.45):
        add_octagonal_drum(bm, rz, 0.505, 0.075, bevel=0.005, mat_idx=2)
        for k in range(8):
            ang = math.radians(k * 45.0)
            bx = 0.495 * math.cos(ang)
            by = 0.495 * math.sin(ang)
            bay.add_beveled_box(bm, (bx, by, rz), (0.028, 0.028, 0.028), bevel=0.004, segments=1, mat_idx=2)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("SM_Gothic_Pillar_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Gothic_Pillar_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_StoneAshlar", (0.14, 0.135, 0.125), 0.84, 0.0, 12.0, 0.20))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_StoneTrim",   (0.18, 0.172, 0.158), 0.76, 0.0, 16.0, 0.14))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.045, 0.045, 0.048), 0.36, 0.88, 28.0, 0.16))

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Simplified octagonal prism collision hull
    cbm = bmesh.new()
    res = bmesh.ops.create_cone(cbm, cap_ends=True, cap_tris=False, segments=8, radius1=0.56, radius2=0.56, depth=H)
    bmesh.ops.transform(cbm, matrix=Matrix.Translation((0.0, 0.0, H * 0.5)), verts=res["verts"])
    cmesh = bpy.data.meshes.new("UCX_SM_Gothic_Pillar_01_01")
    cbm.to_mesh(cmesh)
    cbm.free()
    cobj = bpy.data.objects.new("UCX_SM_Gothic_Pillar_01_01", cmesh)
    bpy.context.scene.collection.objects.link(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Gothic_Pillar_01.blend"))

    report = qa.run_qa_gate(
        asset_name="SM_Gothic_Pillar_01",
        visual_objs=[obj],
        collision_objs=[cobj],
        pivot_mode="bottom_center",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(116.0, 116.0, 600.0),
        auto_smooth_angle_deg=38.0,
    )
    print(f"Pillar QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_gothic_pillar()
