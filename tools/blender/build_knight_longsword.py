"""
Ashen Spire — Photorealistic Knight Hand-and-a-Half Longsword Generator (Blender 5.2)
-------------------------------------------------------------------------------------
Generates SM_Weapon_KnightLongsword_01 (Oakeshott Type XVIIIb historical proportions,
~118cm total length, grip pivot at (0,0,0), blade along +Z, cutting edge along +-X)
matching docs/concept/concept_knight_arms.jpg:
  - Slender tapered high-carbon forged steel blade (90cm) with crisp hexagonal/diamond
    cross-section, deep central fuller along lower 55%, and razor-clean cutting bevels
  - Forged blackened-steel cruciform crossguard (22cm span) with subtle Gothic flared
    chamfered quillon terminals and central écusson langet block
  - Oval tapered cord-over-wood & worn leather grip (18.5cm) with raised central riser ring
    and tarnished-bronze ferrule collars top & bottom
  - Faceted 8-sided tarnished-bronze scent-stopper pommel with riveted tang peen-block
  - 4 clean material slots: MI_Ashen_ForgedSteel, MI_Ashen_WroughtIron,
    MI_Ashen_WornLeather, MI_Ashen_AgedBronze
  - Clean UCX_SM_Weapon_KnightLongsword_01_01 collision hull + QA turnaround export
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


def add_lofted_rings(bm, rings_pts, mat_idx=0, cap_start=True, cap_end=True):
    b_rings = [[bm.verts.new(p) for p in ring] for ring in rings_pts]
    n_seg = len(rings_pts[0])
    for i in range(len(b_rings) - 1):
        r0, r1 = b_rings[i], b_rings[i + 1]
        for k in range(n_seg):
            kn = (k + 1) % n_seg
            try:
                bm.faces.new((r0[k], r0[kn], r1[kn], r1[k])).material_index = mat_idx
            except ValueError:
                pass
    if cap_start:
        try:
            bm.faces.new(list(reversed(b_rings[0]))).material_index = mat_idx
        except ValueError:
            pass
    if cap_end:
        try:
            bm.faces.new(b_rings[-1]).material_index = mat_idx
        except ValueError:
            pass
    return b_rings


def build_knight_longsword():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)

    bm = bmesh.new()

    # Coordinate convention (grip center at Z = 0, blade pointing +Z, wide flat facing +-Y, edges +-X):
    #   Pommel tip:  Z = -0.175 m
    #   Grip:        Z = -0.115 .. +0.075 m  (19.0 cm hand-and-a-half grip; primary hand rests around Z = 0)
    #   Crossguard:  Z = +0.075 .. +0.100 m  (22.4 cm span along X)
    #   Blade:       Z = +0.095 .. +1.005 m  (91.0 cm Oakeshott Type XVIIIb slender tapered blade!)
    #   Total length: 118.0 cm

    # Material indices:
    # 0 = MI_Ashen_ForgedSteel  (blade)
    # 1 = MI_Ashen_WroughtIron  (blackened-steel crossguard)
    # 2 = MI_Ashen_WornLeather  (ribbed leather grip)
    # 3 = MI_Ashen_AgedBronze   (ferrule collars, grip riser, faceted scent-stopper pommel)

    # ------------------------------------------------------------------
    # 1. FORGED STEEL BLADE WITH CENTRAL FULLER & CRISP DIAMOND TAPER
    # ------------------------------------------------------------------
    # 10-vertex symmetric cross-section along blade so fuller transitions smoothly into diamond ridge!
    # Profile order around perimeter (counter-clockwise looking from +Z):
    #   (+edge_x, 0), (+shoulder_x, +t_sh), (+fuller_x, +t_ridge), (0, +t_center), (-fuller_x, +t_ridge), (-shoulder_x, +t_sh),
    #   (-edge_x, 0), (-shoulder_x, -t_sh), (-fuller_x, -t_ridge), (0, -t_center), (+fuller_x, -t_ridge), (+shoulder_x, -t_sh)
    blade_z0 = 0.095
    blade_len = 0.910
    blade_rings = []
    n_steps = 28
    for i in range(n_steps + 1):
        t = i / n_steps  # 0 at guard .. 1 at acute point
        z = blade_z0 + t * blade_len

        # Historical Oakeshott XVIIIb taper: 4.8cm wide at guard -> slender lethal needle tip
        if t < 0.78:
            u = t / 0.78
            half_w = 0.0245 * (1.0 - 0.42 * (u ** 1.15))
        else:
            u = (t - 0.78) / 0.22
            base_w = 0.0245 * 0.58
            half_w = max(0.0008, base_w * (1.0 - u ** 1.35))

        # Distal thickness taper: 5.5mm at ricasso -> 1.8mm near tip
        half_t = 0.0034 * (1.0 - 0.65 * t)

        # Central fuller along lower 52% of blade (smoothly fades into crisp central ridge!)
        if t < 0.52:
            f_fade = 1.0 - max(0.0, (t - 0.42) / 0.10)
            fuller_depth = 0.0014 * f_fade
        else:
            fuller_depth = 0.0

        sx = half_w * 0.52
        fx = half_w * 0.22
        t_sh = half_t * 0.68
        t_ridge = half_t * (1.0 + 0.06 * (1.0 if fuller_depth > 0 else 0.0))
        t_center = max(0.0005, half_t - fuller_depth)

        if i == n_steps:
            # Collapse smoothly to crisp tip
            ring = [
                Vector((0.0006, 0.0, z)),
                Vector((0.0003, 0.0003, z)),
                Vector((0.0001, 0.0004, z)),
                Vector((0.0, 0.0004, z)),
                Vector((-0.0001, 0.0004, z)),
                Vector((-0.0003, 0.0003, z)),
                Vector((-0.0006, 0.0, z)),
                Vector((-0.0003, -0.0003, z)),
                Vector((-0.0001, -0.0004, z)),
                Vector((0.0, -0.0004, z)),
                Vector((0.0001, -0.0004, z)),
                Vector((0.0003, -0.0003, z)),
            ]
        else:
            ring = [
                Vector((+half_w, 0.0, z)),
                Vector((+sx, +t_sh, z)),
                Vector((+fx, +t_ridge, z)),
                Vector((0.0, +t_center, z)),
                Vector((-fx, +t_ridge, z)),
                Vector((-sx, +t_sh, z)),
                Vector((-half_w, 0.0, z)),
                Vector((-sx, -t_sh, z)),
                Vector((-fx, -t_ridge, z)),
                Vector((0.0, -t_center, z)),
                Vector((+fx, -t_ridge, z)),
                Vector((+sx, -t_sh, z)),
            ]
        blade_rings.append(ring)

    add_lofted_rings(bm, blade_rings, mat_idx=0, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # 2. FORGED BLACKENED-STEEL GOTHIC CRUCIFORM CROSSGUARD (22.4 cm span)
    # ------------------------------------------------------------------
    # Swept along X from -0.112 to +0.112 with slight graceful forward curve toward blade & flared faceted quillon tips
    guard_rings = []
    gx_samples = [-0.114, -0.106, -0.092, -0.060, -0.026, 0.0, 0.026, 0.060, 0.092, 0.106, 0.114]
    for gx in gx_samples:
        ax = abs(gx)
        u = ax / 0.114
        # Slight upward/forward arch toward blade (+Z) near ends, central shield/écusson dip
        z_mid = 0.086 + 0.011 * (u ** 1.8) - (0.004 if ax < 0.028 else 0.0)
        # Height (Z) & thickness (Y): thick at center, tapers along arms, flares into faceted Gothic terminals
        if ax < 0.028:
            hz = 0.0135
            hy = 0.0125
        elif ax < 0.094:
            hz = 0.0072 + 0.0025 * (1.0 - u)
            hy = 0.0080 + 0.0020 * (1.0 - u)
        elif ax < 0.110:
            hz = 0.0115
            hy = 0.0110
        else:
            hz = 0.0045
            hy = 0.0045

        # 8-sided chamfered octagonal bar cross-section (in Y-Z plane at X=gx)
        c = 0.68
        ring = [
            Vector((gx, +hy, z_mid - hz * c)),
            Vector((gx, +hy * c, z_mid - hz)),
            Vector((gx, -hy * c, z_mid - hz)),
            Vector((gx, -hy, z_mid - hz * c)),
            Vector((gx, -hy, z_mid + hz * c)),
            Vector((gx, -hy * c, z_mid + hz)),
            Vector((gx, +hy * c, z_mid + hz)),
            Vector((gx, +hy, z_mid + hz * c)),
        ]
        guard_rings.append(ring)

    add_lofted_rings(bm, guard_rings, mat_idx=1, cap_start=True, cap_end=True)

    # Central raised diamond écusson rain-guard over blade ricasso
    bay.add_beveled_box(bm, (0.0, 0.0, 0.094), (0.044, 0.025, 0.024), bevel=0.004, segments=1, mat_idx=1)

    # ------------------------------------------------------------------
    # 3. OVAL RIBBED LEATHER-OVER-CORD GRIP + BRONZE FERRULES & CENTRAL RISER
    # ------------------------------------------------------------------
    # Grip spans Z = -0.112 .. +0.074 (18.6cm), slightly waisted & oval (wider in X than Y for edge alignment!)
    segs = 20
    grip_rings = []
    n_gsteps = 26
    for i in range(n_gsteps + 1):
        t = i / n_gsteps
        z = -0.112 + t * 0.186
        # Slight swell in upper half, taper toward pommel
        base_rx = 0.0155 * (0.82 + 0.24 * math.sin(math.pi * (0.15 + 0.72 * t)))
        base_ry = 0.0122 * (0.84 + 0.20 * math.sin(math.pi * (0.15 + 0.72 * t)))
        # Subtle leather cord ribbing
        rib = 1.0 + 0.028 * math.sin(t * 28.0 * math.pi)
        ring = []
        for k in range(segs):
            ang = (2.0 * math.pi * k) / segs
            ring.append(Vector((base_rx * rib * math.cos(ang), base_ry * rib * math.sin(ang), z)))
        grip_rings.append(ring)
    add_lofted_rings(bm, grip_rings, mat_idx=2, cap_start=True, cap_end=True)

    # Aged-bronze top ferrule, central twin riser rings, and lower ferrule collar
    collar_specs = [
        (+0.068, 0.0172, 0.0138, 0.011),  # top ferrule under crossguard
        (-0.012, 0.0182, 0.0148, 0.008),  # upper central riser ring
        (-0.022, 0.0178, 0.0144, 0.008),  # lower central riser ring
        (-0.108, 0.0150, 0.0122, 0.010),  # bottom ferrule above pommel
    ]
    for cz, rx, ry, ch in collar_specs:
        c_rings = []
        for dz, s in ((-ch * 0.5, 0.94), (-ch * 0.25, 1.03), (ch * 0.25, 1.03), (ch * 0.5, 0.94)):
            ring = []
            for k in range(segs):
                ang = (2.0 * math.pi * k) / segs
                ring.append(Vector((rx * s * math.cos(ang), ry * s * math.sin(ang), cz + dz)))
            c_rings.append(ring)
        add_lofted_rings(bm, c_rings, mat_idx=3, cap_start=True, cap_end=True)

    # ------------------------------------------------------------------
    # 4. FACETED 8-SIDED AGED-BRONZE SCENT-STOPPER POMMEL (Z = -0.113 .. -0.175m)
    # ------------------------------------------------------------------
    pommel_profile = [
        (-0.112, 0.0130, 0.0110),
        (-0.120, 0.0145, 0.0125),
        (-0.146, 0.0225, 0.0195),
        (-0.160, 0.0215, 0.0185),
        (-0.169, 0.0125, 0.0110),
        (-0.175, 0.0065, 0.0060),  # riveted peen block tip
    ]
    p_segs = 8
    p_rings = []
    for pz, prx, pry in pommel_profile:
        ring = []
        for k in range(p_segs):
            ang = math.radians(22.5 + k * 45.0)
            ring.append(Vector((prx * math.cos(ang), pry * math.sin(ang), pz)))
        p_rings.append(ring)
    add_lofted_rings(bm, p_rings, mat_idx=3, cap_start=True, cap_end=True)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("SM_Weapon_KnightLongsword_01")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new("SM_Weapon_KnightLongsword_01", mesh)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_ForgedSteel", (0.48, 0.49, 0.52), 0.24, 0.96, 36.0, 0.08))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.06, 0.06, 0.065), 0.38, 0.90, 28.0, 0.14))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WornLeather", (0.055, 0.038, 0.026), 0.62, 0.0, 42.0, 0.16))
    obj.data.materials.append(bay.make_preview_mat("MI_Ashen_AgedBronze",  (0.32, 0.26, 0.14), 0.36, 0.88, 30.0, 0.10))

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=0.35)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Simplified collision box along blade/hilt
    cbm = bmesh.new()
    res = bmesh.ops.create_cube(cbm, size=1.0)
    bmesh.ops.transform(cbm, matrix=Matrix.Translation((0.0, 0.0, 0.415)) @ Matrix.Diagonal((0.06, 0.03, 1.18, 1.0)), verts=res["verts"])
    cmesh = bpy.data.meshes.new("UCX_SM_Weapon_KnightLongsword_01_01")
    cbm.to_mesh(cmesh)
    cbm.free()
    cobj = bpy.data.objects.new("UCX_SM_Weapon_KnightLongsword_01_01", cmesh)
    bpy.context.scene.collection.objects.link(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Weapon_KnightLongsword_01.blend"))

    # Use pivot_mode="grip" so origin stays strictly at hand grip center (0,0,0)!
    report = qa.run_qa_gate(
        asset_name="SM_Weapon_KnightLongsword_01",
        visual_objs=[obj],
        collision_objs=[cobj],
        pivot_mode="grip",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(22.8, 3.0, 118.0),
        auto_smooth_angle_deg=36.0,
    )
    print(f"Longsword QA complete: {report['status']} -> {report['qa_sheet_path']}")


if __name__ == "__main__":
    build_knight_longsword()
