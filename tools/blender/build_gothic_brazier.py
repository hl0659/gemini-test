"""
Ashen Spire — Hero Gothic Standing Iron Brazier Generator (Blender 5.2)
-----------------------------------------------------------------------
Generates SM_Gothic_Brazier_01 (116cm W x 116cm D x 146cm H, bottom_center pivot):
  - Stepped chamfered octagonal dark-stone plinth base (Z = 0..0.34m)
  - 4 forged curving wrought-iron legs with riveted foot pads and cross-ring brace
  - Deep hammered octagonal iron fire-bowl with flared Gothic rim & 8 decorative iron spikes
  - Riveted iron apron band with square studs
  - Sculpted charred coal/ember mound inside bowl (dedicated MI_Ashen_EmberGlow slot!)
  - Clean UCX_SM_Gothic_Brazier_01_01 collision hull + QA turnaround export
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


def make_ember_preview_mat(name="MI_Ashen_EmberGlow"):
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    nt = mat.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.04, 0.02, 0.015, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.85
    if "Emission Color" in bsdf.inputs:
        bsdf.inputs["Emission Color"].default_value = (1.0, 0.28, 0.03, 1.0)
        bsdf.inputs["Emission Strength"].default_value = 4.5
    return mat


def add_lathed_profile(bm, profile_rz, segs=16, mat_idx=1, cap_bottom=True, cap_top=False):
    rings = []
    for r, z in profile_rz:
        ring = []
        for k in range(segs):
            ang = (2.0 * math.pi * k) / segs
            ring.append(bm.verts.new((r * math.cos(ang), r * math.sin(ang), z)))
        rings.append(ring)

    for i in range(len(rings) - 1):
        for k in range(segs):
            kn = (k + 1) % segs
            bm.faces.new((rings[i][k], rings[i][kn], rings[i + 1][kn], rings[i + 1][k])).material_index = mat_idx

    if cap_bottom:
        bm.faces.new(list(reversed(rings[0]))).material_index = mat_idx
    if cap_top:
        bm.faces.new(rings[-1]).material_index = mat_idx


def add_strut(bm, p0, p1, thickness_x, thickness_y, mat_idx=1):
    mid = 0.5 * (p0 + p1)
    vec = p1 - p0
    length = vec.length
    quat = vec.normalized().to_track_quat("Z", "Y")
    res = bmesh.ops.create_cube(bm, size=1.0)
    verts = res["verts"]
    m = Matrix.Translation(mid) @ quat.to_matrix().to_4x4() @ Matrix.Diagonal((thickness_x, thickness_y, length + 0.015, 1.0))
    bmesh.ops.transform(bm, matrix=m, verts=verts)
    edges = list({e for v in verts for e in v.link_edges})
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = mat_idx
    bev = bmesh.ops.bevel(bm, geom=edges, offset=0.004, segments=1, affect="EDGES", clamp_overlap=True)
    for f in bev.get("faces", []):
        f.material_index = mat_idx


def build_gothic_brazier():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)
    rng = random.Random(77)

    bm = bmesh.new()

    # Material indices:
    # 0 = MI_Ashen_StoneTrim (stepped octagonal stone plinth)
    # 1 = MI_Ashen_WroughtIron (forged tripod/quad legs, riveted bowl, rim spikes)
    # 2 = MI_Ashen_EmberGlow (charred glowing coal/ember bed)

    # 1. Stepped chamfered octagonal stone plinth (Z = 0.00 .. 0.34m)
    def add_oct_step(zc, rad, h):
        res = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=8, radius1=rad, radius2=rad * 0.98, depth=h)
        verts = res["verts"]
        bmesh.ops.transform(bm, matrix=Matrix.Translation((0, 0, zc)) @ Matrix.Rotation(math.radians(22.5), 4, "Z"), verts=verts)
        for f in {f for v in verts for f in v.link_faces}:
            f.material_index = 0
        edges = list({e for v in verts for e in v.link_edges})
        bev = bmesh.ops.bevel(bm, geom=edges, offset=0.008, segments=2, affect="EDGES", clamp_overlap=True)
        for f in bev.get("faces", []):
            f.material_index = 0

    add_oct_step(0.08, 0.58, 0.16)
    add_oct_step(0.21, 0.50, 0.11)
    add_oct_step(0.30, 0.44, 0.08)

    # 2. Central forged iron pedestal post + 4 curved Gothic buttress legs (Z = 0.34 .. 1.06m)
    add_lathed_profile(
        bm,
        [
            (0.11, 0.34),
            (0.12, 0.40),
            (0.075, 0.46),
            (0.065, 0.72),
            (0.095, 0.78),
            (0.070, 0.84),
            (0.11, 1.02),
        ],
        segs=12,
        mat_idx=1,
        cap_bottom=True,
        cap_top=True,
    )

    # 4 splayed sculpted iron legs anchored onto stone plinth & cupping the bowl
    for k in range(4):
        ang = math.radians(45.0 + k * 90.0)
        ca, sa = math.cos(ang), math.sin(ang)
        leg_pts = [
            Vector((0.36 * ca, 0.36 * sa, 0.34)),
            Vector((0.30 * ca, 0.30 * sa, 0.54)),
            Vector((0.23 * ca, 0.23 * sa, 0.76)),
            Vector((0.32 * ca, 0.32 * sa, 0.98)),
            Vector((0.46 * ca, 0.46 * sa, 1.18)),
            Vector((0.50 * ca, 0.50 * sa, 1.36)),
        ]
        # Bolted foot pad
        bay.add_beveled_box(bm, (0.37 * ca, 0.37 * sa, 0.355), (0.11, 0.11, 0.03), bevel=0.005, segments=1, mat_idx=1)
        for i in range(len(leg_pts) - 1):
            add_strut(bm, leg_pts[i], leg_pts[i + 1], 0.044, 0.044, mat_idx=1)
        # Decorative gothic finial spike atop each leg post
        bay.add_cylinder(bm, (0.50 * ca, 0.50 * sa, 1.41), 0.026, 0.004, 0.11, segs=8, mat_idx=1)

    # Structural forged iron cross-rings binding legs at Z = 0.68m and Z = 1.02m
    for rz, rr in ((0.68, 0.265), (1.02, 0.365)):
        add_lathed_profile(
            bm,
            [
                (rr - 0.018, rz - 0.024),
                (rr + 0.018, rz - 0.024),
                (rr + 0.022, rz + 0.024),
                (rr - 0.018, rz + 0.024),
            ],
            segs=16,
            mat_idx=1,
            cap_bottom=False,
            cap_top=False,
        )

    # 3. Deep Hammered Octagonal Iron Fire-Bowl (Z = 0.96 .. 1.34m)
    bowl_profile = [
        (0.10, 0.95),
        (0.24, 0.98),
        (0.38, 1.08),
        (0.46, 1.24),
        (0.51, 1.33),
        (0.47, 1.35),
        (0.42, 1.33),
        (0.35, 1.18),
        (0.20, 1.06),
        (0.08, 1.04),
    ]
    add_lathed_profile(bm, bowl_profile, segs=16, mat_idx=1, cap_bottom=True, cap_top=True)

    # Heavy riveted upper rim collar + 8 Gothic cage ribs & rivets around fire-bowl
    for k in range(8):
        ang = math.radians(k * 45.0)
        ca, sa = math.cos(ang), math.sin(ang)
        # Rivet stud on bowl rim
        bay.add_beveled_box(bm, (0.495 * ca, 0.495 * sa, 1.29), (0.024, 0.024, 0.024), bevel=0.004, segments=1, mat_idx=1)
        # Forged vertical retaining iron rib cradling fire coals
        if k % 2 == 0:
            add_strut(
                bm,
                Vector((0.36 * ca, 0.36 * sa, 1.04)),
                Vector((0.50 * ca, 0.50 * sa, 1.37)),
                0.026,
                0.026,
                mat_idx=1,
            )

    # 4. Sculpted Charred Coal / Glowing Ember Bed inside the bowl (Z = 1.15 .. 1.38m)
    # Sized cleanly inside inner bowl radius so zero embers poke through outer iron wall
    res = bmesh.ops.create_icosphere(bm, subdivisions=3, radius=0.31)
    verts = res["verts"]
    for v in verts:
        n_jit = rng.uniform(0.92, 1.06)
        v.co.x *= 1.05 * n_jit
        v.co.y *= 1.05 * n_jit
        v.co.z = v.co.z * 0.34 * n_jit + 1.27
        if v.co.z < 1.16:
            v.co.z = 1.16
    for f in {f for v in verts for f in v.link_faces}:
        f.material_index = 2

    # Additional jagged charred wood/coal chunks on top
    for _ in range(14):
        ang = rng.uniform(0.0, 2.0 * math.pi)
        rad = rng.uniform(0.04, 0.28)
        cx, cy = rad * math.cos(ang), rad * math.sin(ang)
        cz = 1.32 + rng.uniform(-0.02, 0.05) * (1.0 - rad / 0.35)
        sx = rng.uniform(0.05, 0.11)
        sy = rng.uniform(0.04, 0.09)
        sz = rng.uniform(0.035, 0.075)
        bay.add_beveled_box(bm, (cx, cy, cz), (sx, sy, sz), bevel=0.008, segments=1, mat_idx=2)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("SM_Gothic_Brazier_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Gothic_Brazier_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_StoneTrim",   (0.18, 0.172, 0.158), 0.78, 0.0, 16.0, 0.14))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.042, 0.042, 0.046), 0.36, 0.88, 28.0, 0.16))
    obj.data.materials.append(make_ember_preview_mat("MI_Ashen_EmberGlow"))

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=1.0)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Simplified cylindrical/octagonal collision hull
    cbm = bmesh.new()
    res = bmesh.ops.create_cone(cbm, cap_ends=True, cap_tris=False, segments=8, radius1=0.56, radius2=0.52, depth=1.42)
    bmesh.ops.transform(cbm, matrix=Matrix.Translation((0.0, 0.0, 0.71)), verts=res["verts"])
    cmesh = bpy.data.meshes.new("UCX_SM_Gothic_Brazier_01_01")
    cbm.to_mesh(cmesh)
    cbm.free()
    cobj = bpy.data.objects.new("UCX_SM_Gothic_Brazier_01_01", cmesh)
    bpy.context.scene.collection.objects.link(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Gothic_Brazier_01.blend"))

    report = qa.run_qa_gate(
        asset_name="SM_Gothic_Brazier_01",
        visual_objs=[obj],
        collision_objs=[cobj],
        pivot_mode="bottom_center",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(116.0, 116.0, 146.0),
        auto_smooth_angle_deg=38.0,
    )
    print(f"Brazier QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_gothic_brazier()
