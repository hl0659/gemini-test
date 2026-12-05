"""
Ashen Spire — Gate 2 Critical Polish Assets (Blender 5.2, 1:1 UE5 cm, $0 Meshy)
===============================================================================
Exports to ArtSource/Exports/DungeonV5/:
  1. SM_DungeonV5_IronTorchSconce_01.fbx
     - Hammered forged-iron wall torch bracket + 22-deg charred wood shaft + 4-prong iron cage
       + 9 jagged charred coal/pitch chunks (MI_DungeonV5_CharredCoals — dark charcoal crust w/
       subtle ember fissures, ZERO glowing neon orb!).
  2. SM_DungeonV5_TorchFlameMesh.fbx
     - Multi-shell volumetric real-time torch flame geometry (inner dense core shell + outer
       wavy licking teardrop shell + 3 crossed interior fins, Z = -3..+30 cm, clean V=0..1 base-to-tip
       & seamless wrapping UVs) driven by M_Ashen_RealTorchFire turbulent FBM shader.
  3. SM_DungeonV5_WoodenCrate_01.fbx (with embedded UCX_SM_DungeonV5_WoodenCrate_01_01 hull)
     - Real Chaos-physics-ready damp iron-bound wooden crate (exact signed-off Gate 2 crate +
       clean simple convex collision hull!).
  4. SM_DungeonV5_CrateDebris_01..04.fbx (each with embedded UCX_* convex hull)
     - 4 sculpted splintered oak plank & torn iron-corner debris chunks for melee destruction!
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler, noise

# Reuse helper primitives from build_dungeon_props_v4
import sys
sys.path.insert(0, r"e:\AshenSpire\tools\blender")
import build_dungeon_props_v4 as v4

OUT_DIR = r"e:\AshenSpire\ArtSource\Exports\DungeonV5"
os.makedirs(OUT_DIR, exist_ok=True)


def export_fbx_objects(objs, name):
    path = os.path.join(OUT_DIR, f"{name}.fbx")
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(
        filepath=path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_mesh_modifiers=True,
        add_leaf_bones=False,
    )
    main = objs[0]
    xs = [v.co.x for v in main.data.vertices]
    ys = [v.co.y for v in main.data.vertices]
    zs = [v.co.z for v in main.data.vertices]
    assert all(math.isfinite(c) for c in xs + ys + zs), f"Non-finite vertex in {name}!"
    print(
        f"[DNG5_MESH] Exported {path} objs={len(objs)} verts={len(main.data.vertices)} "
        f"tris={len(main.data.polygons)} bounds=X[{min(xs):.1f},{max(xs):.1f}] "
        f"Y[{min(ys):.1f},{max(ys):.1f}] Z[{min(zs):.1f},{max(zs):.1f}]"
    )


def make_ucx_box(name: str, min_v: Vector, max_v: Vector):
    """Creates a clean convex UCX collision box mesh matching exact visual bounds."""
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bm = bmesh.new()
    center = (min_v + max_v) * 0.5
    size = max_v - min_v
    bmesh.ops.create_cube(
        bm,
        size=1.0,
        matrix=Matrix.Translation(center) @ Matrix.Diagonal((size.x, size.y, size.z, 1.0)),
        calc_uvs=False,
    )
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()
    return obj


def build_iron_torch_sconce_v5():
    """
    Upgraded forged-iron wall torch sconce: replaces smooth glowing egg with a jagged,
    irregular cluster of 9 charred pitch-soaked coal/wood lumps nested inside the 4-prong iron cage!
    """
    v4.reset_scene()
    mesh = bpy.data.meshes.new("SM_DungeonV5_IronTorchSconce_01")
    obj = bpy.data.objects.new("SM_DungeonV5_IronTorchSconce_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # A. Hammered Iron Wall Backplate + Lance Finials + 2 Forged Spikes
    v4.add_uv_box_part(
        bm, uv_layer, (3.6, 8.8, 32.0),
        Matrix.Translation((0.2, 0.0, -7.0)),
        mat_idx=0, grain_axis="Z", uv_scale_cm=45.0, bevel_w=0.55, subdiv_cuts=2, wobble_amp=0.22,
        seed_off=Vector((3.1, 7.4, -2.2)),
    )
    for z_tip in (12.0, -26.0):
        v4.add_uv_box_part(
            bm, uv_layer, (3.0, 5.8, 7.0),
            Matrix.Translation((0.0, 0.0, z_tip)) @ Euler((math.pi * 0.25, 0.0, 0.0), "XYZ").to_matrix().to_4x4(),
            mat_idx=0, grain_axis="Z", uv_scale_cm=40.0, bevel_w=0.4, subdiv_cuts=1, wobble_amp=0.15,
            seed_off=Vector((z_tip, 4.1, 1.3)),
        )
    for z_riv in (6.5, -19.5):
        v4.add_uv_box_part(
            bm, uv_layer, (3.2, 2.8, 2.8),
            Matrix.Translation((2.4, 0.0, z_riv)) @ Euler((0.08, -0.05, 0.06), "XYZ").to_matrix().to_4x4(),
            mat_idx=0, grain_axis="Z", uv_scale_cm=30.0, bevel_w=0.45, subdiv_cuts=1, wobble_amp=0.14,
            seed_off=Vector((z_riv, 11.2, 3.3)),
        )

    # B. Forged Swept Support Arms & Retaining Collars (22 deg outward tilt)
    tilt = math.radians(22.0)
    torch_dir = Vector((math.sin(tilt), 0.0, math.cos(tilt)))
    torch_base = Vector((8.5, 0.0, -24.0))

    def torch_pt(dist):
        return torch_base + torch_dir * dist

    p_col_lo = torch_pt(16.0)
    p_col_hi = torch_pt(36.0)

    v4.add_swept_tube(
        bm, uv_layer,
        [Vector((1.2, 0.0, -20.5)), Vector((6.0, 0.0, -17.0)), Vector((10.5, 0.0, -13.0)), p_col_lo - Vector((2.2, 0.0, 0.0))],
        [1.45, 1.35, 1.25, 1.20], segs=8, mat_idx=0, square_profile=True, wobble_amp=0.12, seed_off=Vector((5.1, 2.2, 9.4)),
    )
    v4.add_swept_tube(
        bm, uv_layer,
        [Vector((1.2, 0.0, 4.5)), Vector((7.5, 0.0, 5.2)), Vector((14.0, 0.0, 7.0)), p_col_hi - Vector((3.2, 0.0, 0.4))],
        [1.55, 1.40, 1.32, 1.25], segs=8, mat_idx=0, square_profile=True, wobble_amp=0.12, seed_off=Vector((12.4, -3.7, 1.8)),
    )
    v4.add_swept_tube(
        bm, uv_layer,
        [Vector((1.5, 0.0, -11.5)), Vector((7.0, 0.0, -5.5)), Vector((12.2, 0.0, 1.5)), Vector((14.2, 0.0, 6.6))],
        [1.10, 1.05, 1.00, 1.05], segs=8, mat_idx=0, square_profile=True, wobble_amp=0.10, seed_off=Vector((-4.3, 8.9, 2.1)),
    )
    v4.add_torus_ring(bm, uv_layer, p_col_lo, torch_dir, maj_r=3.1, min_r=1.05, n_maj=16, n_min=8, mat_idx=0, wobble=0.12)
    v4.add_torus_ring(bm, uv_layer, p_col_hi, torch_dir, maj_r=4.2, min_r=1.15, n_maj=16, n_min=8, mat_idx=0, wobble=0.14)

    # C. Tapered Charred Wooden Torch Shaft (slot 1: MI_DungeonV4_CharredWood)
    shaft_dists = [0.0, 4.0, 14.0, 26.0, 36.0, 43.0, 47.5]
    shaft_rads =  [1.3, 2.1,  2.5,  2.9,  3.4,  4.3,  4.4]
    v4.add_swept_tube(
        bm, uv_layer, [torch_pt(d) for d in shaft_dists], shaft_rads,
        segs=10, mat_idx=1, uv_scale_cm=50.0, wobble_amp=0.22, seed_off=Vector((21.7, -9.3, 4.8)),
    )

    # D. 4-Prong Forged Iron Fire-Basket Cage + Binding Bands
    v4.add_torus_ring(bm, uv_layer, torch_pt(41.5), torch_dir, maj_r=4.5, min_r=0.85, n_maj=16, n_min=6, mat_idx=0, wobble=0.10)
    v4.add_torus_ring(bm, uv_layer, torch_pt(53.5), torch_dir, maj_r=6.5, min_r=0.92, n_maj=18, n_min=6, mat_idx=0, wobble=0.16)

    t_ref = Vector((0, 1, 0))
    t_x = t_ref.cross(torch_dir).normalized()
    t_y = torch_dir.cross(t_x).normalized()
    for ip in range(4):
        ang = (ip / 4.0) * math.tau + math.pi * 0.25
        rad_v = t_x * math.cos(ang) + t_y * math.sin(ang)
        pts = [
            torch_pt(38.0) + rad_v * 3.8,
            torch_pt(43.5) + rad_v * 5.2,
            torch_pt(49.5) + rad_v * 6.5,
            torch_pt(54.2) + rad_v * 6.6,
            torch_pt(57.5) + rad_v * 7.3,
        ]
        v4.add_swept_tube(
            bm, uv_layer, pts, [0.95, 0.90, 0.88, 0.82, 0.45],
            segs=6, mat_idx=0, square_profile=True, wobble_amp=0.10, seed_off=Vector((ip * 14.3, 5.1, -7.2)),
        )

    # E. Jagged Cluster of 9 Charred Pitch-Soaked Coal/Wood Chunks tucked inside the iron cage
    # (slot 2: MI_DungeonV5_CharredCoals — dark cracked charcoal w/ deep red-orange fissures, NOT a neon ball!)
    rng = random.Random(6123)
    coal_base = torch_pt(48.8)
    for ic in range(9):
        sub_c = bmesh.new()
        bmesh.ops.create_icosphere(sub_c, subdivisions=2, radius=1.0, calc_uvs=False)
        if ic == 0:
            off_local = Vector((0.0, 0.0, 0.8))
            sz = Vector((3.2, 3.2, 3.6))
        else:
            ang = ((ic - 1) / 8.0) * math.tau + rng.uniform(-0.2, 0.2)
            r_dist = rng.uniform(2.0, 3.8)
            h_off = rng.uniform(-1.2, 3.2)
            off_local = t_x * (math.cos(ang) * r_dist) + t_y * (math.sin(ang) * r_dist) + torch_dir * h_off
            sz = Vector((rng.uniform(1.6, 2.6), rng.uniform(1.5, 2.4), rng.uniform(1.8, 3.0)))
        rot_m = Euler((rng.uniform(0, 3), rng.uniform(0, 3), rng.uniform(0, 3)), "XYZ").to_matrix()
        soff = Vector((ic * 17.3, -ic * 9.1, 4.7))
        for v in sub_c.verts:
            p = Vector((v.co.x * sz.x, v.co.y * sz.y, v.co.z * sz.z))
            dists, _ = noise.voronoi((p + soff) * 0.42, distance_metric="DISTANCE")
            facet = (dists[1] - dists[0] - 0.35) * 0.45 if len(dists) >= 2 else 0.0
            v.co = coal_base + off_local + rot_m @ (p * max(0.55, 1.0 + facet))
        vc_map = {v: bm.verts.new(v.co) for v in sub_c.verts}
        for f in sub_c.faces:
            nf = bm.faces.new([vc_map[v] for v in f.verts])
            nf.material_index = 2
            for loop in nf.loops:
                c = loop.vert.co - coal_base
                loop[uv_layer].uv = ((c.x + c.y) / 14.0, (c.z + c.y * 0.5) / 14.0)
        sub_c.free()

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_ForgedIron"))
    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_CharredWood"))
    mesh.materials.append(bpy.data.materials.new("MI_DungeonV5_CharredCoals"))
    for p in mesh.polygons:
        p.use_smooth = True

    anchor = torch_pt(50.5)
    print(f"[DNG5_SCONCE] Flame mesh base anchor local=({anchor.x:.2f}, {anchor.y:.2f}, {anchor.z:.2f})")
    export_fbx_objects([obj], "SM_DungeonV5_IronTorchSconce_01")


def build_volumetric_torch_flame_mesh():
    """
    2. SM_DungeonV5_TorchFlameMesh (Iteration 2 — Ragged Asymmetric Licking Fire Tongues!)
       Replaces symmetric candle-cone with:
         - Compact irregular inner hot flame core (Z = -1.5..+14.5 cm, VertexColor.R = 1.0)
         - 7 staggered, organically twisted, asymmetric jagged flame-tongue ribbons wrapping
           around & rising from the coal bed at staggered heights (17..31 cm, VertexColor.R = 0.0)
         - Subtle wispy upper soot-smoke crown extensions (V = 0.78..1.0)
       Clean V = 0 (coal base) -> V = 1 (ragged tongue tips), U = 0..1 across each tongue!
    """
    v4.reset_scene()
    mesh = bpy.data.meshes.new("SM_DungeonV5_TorchFlameMesh")
    obj = bpy.data.objects.new("SM_DungeonV5_TorchFlameMesh", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    col_layer = bm.loops.layers.color.new("Color")

    def add_core_shell(z_min, z_max, r_base, r_peak, n_ring, n_z, core_weight):
        rings = []
        for iz in range(n_z + 1):
            t = iz / n_z
            z = z_min + t * (z_max - z_min)
            if t < 0.28:
                r = r_base + (r_peak - r_base) * math.sin((t / 0.28) * math.pi * 0.5)
            else:
                k = (t - 0.28) / 0.72
                r = r_peak * ((1.0 - k) ** 1.35) + 0.35 * k
            ring = []
            for ir in range(n_ring + 1):
                u_f = ir / n_ring
                ang = u_f * math.tau
                rip = 1.0 + 0.22 * math.sin(3.0 * ang + t * 5.2) * (0.2 + 0.8 * t) + 0.14 * math.cos(5.0 * ang - t * 7.0) * t
                rr = max(0.25, r * rip)
                lean_x = math.sin(t * 2.8) * 1.4 * t
                lean_y = math.cos(t * 2.4) * 1.1 * t
                v_vert = bm.verts.new((math.cos(ang) * rr + lean_x, math.sin(ang) * rr + lean_y, z))
                ring.append((v_vert, u_f * 1.5, t))
            rings.append(ring)

        for iz in range(n_z):
            for ir in range(n_ring):
                v00, u00, t00 = rings[iz][ir]
                v10, u10, t10 = rings[iz][ir + 1]
                v11, u11, t11 = rings[iz + 1][ir + 1]
                v01, u01, t01 = rings[iz + 1][ir]
                f = bm.faces.new((v00, v10, v11, v01))
                f.material_index = 0
                for loop, (uu, vv) in zip(f.loops, [(u00, t00), (u10, t10), (u11, t11), (u01, t01)]):
                    loop[uv_layer].uv = (uu, vv)
                    # Color.R = core_weight (1.0 hot inner heart), Color.G = horizontal center mask (1.0 on closed core)
                    loop[col_layer] = (core_weight, 1.0, 0.0, 1.0)

    def add_flame_tongue_ribbon(base_ang, r_offset, height, half_width, twist_rad, lean_amp, u_seed, core_w):
        """Creates one organically curving, jagged, asymmetric licking fire tongue ribbon."""
        n_w = 6
        n_z = 16
        rad_dir = Vector((math.cos(base_ang), math.sin(base_ang), 0.0))
        tan_dir = Vector((-math.sin(base_ang), math.cos(base_ang), 0.0))

        grid = []
        for iz in range(n_z + 1):
            t = iz / n_z
            z = -1.2 + t * height
            # Swell slightly near coal bed then whip narrow & ragged toward licking tip
            w_env = math.sin(min(1.0, t * 2.4) * math.pi * 0.5) * ((1.0 - t) ** 0.72)
            w_cur = half_width * max(0.14, w_env)
            # Curving whip sway + spiral twist as flame rises!
            ang_t = base_ang + twist_rad * (t ** 1.2)
            r_dir_t = Vector((math.cos(ang_t), math.sin(ang_t), 0.0))
            t_dir_t = Vector((-math.sin(ang_t), math.cos(ang_t), 0.0))
            # Pull inward toward center above coal rim then whip outward asymmetrically at tips
            r_cur = r_offset * (1.0 - 0.58 * math.sin(t * math.pi * 0.75)) + math.sin(t * 4.5 + u_seed * 6.0) * lean_amp * t
            center_pt = r_dir_t * r_cur + Vector((0.0, 0.0, z))

            row = []
            for iw in range(n_w + 1):
                s = (iw / n_w) * 2.0 - 1.0  # -1..+1 across ribbon width
                # Slight convex cup curvature so ribbon reads volumetric from side angles!
                cup = (1.0 - s * s) * 1.4
                pt = center_pt + t_dir_t * (s * w_cur) + r_dir_t * cup
                v_vert = bm.verts.new(pt)
                # Horizontal edge feather baked into VertexColor.G: 1.0 along ribbon spine, 0.0 at left/right borders!
                edge_mask = max(0.0, 1.0 - abs(s)) ** 0.65
                row.append((v_vert, u_seed + (iw / n_w) * 0.75, t, edge_mask))
            grid.append(row)

        for iz in range(n_z):
            for iw in range(n_w):
                v00, u00, t00, e00 = grid[iz][iw]
                v10, u10, t10, e10 = grid[iz][iw + 1]
                v11, u11, t11, e11 = grid[iz + 1][iw + 1]
                v01, u01, t01, e01 = grid[iz + 1][iw]
                f = bm.faces.new((v00, v10, v11, v01))
                f.material_index = 0
                for loop, (uu, vv, ee) in zip(f.loops, [(u00, t00, e00), (u10, t10, e10), (u11, t11, e11), (u01, t01, e01)]):
                    loop[uv_layer].uv = (uu, vv)
                    loop[col_layer] = (core_w, ee, 1.0, 1.0)

    # 1. Compact jagged hot heart right above the charred coals (Z = -1.5..+14.5 cm)
    add_core_shell(z_min=-1.5, z_max=14.5, r_base=2.8, r_peak=3.8, n_ring=14, n_z=10, core_weight=1.0)

    # 2. 7 Staggered Asymmetric Curling Flame Tongues (heights 18..31 cm -> genuinely wild, ragged fire!)
    tongue_specs = [
        # (angle_deg, r_off, height, half_w, twist, lean, u_seed, core_w)
        (  0.0, 3.6, 29.5, 5.4,  0.55, 2.2, 0.05, 0.15),
        ( 52.0, 3.8, 22.0, 4.8, -0.48, 1.8, 0.22, 0.05),
        (108.0, 3.4, 26.5, 5.2,  0.62, 2.4, 0.39, 0.12),
        (162.0, 4.0, 19.5, 4.5, -0.52, 1.9, 0.57, 0.00),
        (214.0, 3.5, 31.0, 5.6,  0.45, 2.5, 0.71, 0.18),
        (268.0, 3.9, 23.5, 4.9, -0.60, 2.0, 0.84, 0.05),
        (316.0, 3.2, 18.0, 4.4,  0.40, 1.6, 0.93, 0.08),
    ]
    for ang_d, r_off, h, hw, tw, ln, us, cw in tongue_specs:
        add_flame_tongue_ribbon(math.radians(ang_d), r_off, h, hw, tw, ln, us, cw)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("M_Ashen_RealTorchFire"))
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx_objects([obj], "SM_DungeonV5_TorchFlameMesh")


def build_physics_wooden_crate_v5():
    """
    3. SM_DungeonV5_WoodenCrate_01 with embedded UCX_SM_DungeonV5_WoodenCrate_01_01 hull!
       Calls v4.build_wooden_crate logic directly into our scene, then attaches a crisp convex
       UCX box matching the exact crate footprint so Chaos physics simulates stacking & impacts!
    """
    v4.reset_scene()
    # Temporarily redirect v4.OUT_DIR to build clean crate object in-scene
    # Actually let's call v4.build_wooden_crate() to construct the exact active object in scene!
    orig_export = v4.export_fbx
    captured = {}

    def capture_only(obj, name):
        captured["obj"] = obj

    v4.export_fbx = capture_only
    try:
        v4.build_wooden_crate()
    finally:
        v4.export_fbx = orig_export

    crate_obj = captured["obj"]
    crate_obj.name = "SM_DungeonV5_WoodenCrate_01"
    crate_obj.data.name = "SM_DungeonV5_WoodenCrate_01"

    # Embedded clean convex UCX collision hull (exact crate bounds: X[-37.5, 37.5], Y[-33.5, 33.5], Z[0, 64.5])
    ucx = make_ucx_box(
        "UCX_SM_DungeonV5_WoodenCrate_01_01",
        Vector((-37.5, -33.5, 0.0)),
        Vector(( 37.5,  33.5, 64.5)),
    )
    export_fbx_objects([crate_obj, ucx], "SM_DungeonV5_WoodenCrate_01")


def add_splintered_plank(bm, uv_layer, length, width, thickness, xform: Matrix, mat_idx: int, seed: int):
    """Builds one splintered, jagged-ended broken wooden plank with lengthwise UVs."""
    rng = random.Random(seed)
    sub = bmesh.new()
    bmesh.ops.create_cube(sub, size=1.0, calc_uvs=False)
    for v in sub.verts:
        v.co.x *= length
        v.co.y *= width
        v.co.z *= thickness
    bmesh.ops.bevel(sub, geom=list(sub.edges), offset=0.25, segments=1, affect="EDGES", clamp_overlap=True)
    bmesh.ops.subdivide_edges(sub, edges=list(sub.edges), cuts=3, use_grid_fill=True)

    local_cos = {v: v.co.copy() for v in sub.verts}
    soff = Vector((seed * 7.1, -seed * 3.9, 5.2))
    for v in sub.verts:
        p = v.co
        # Splintered jagged tear at both X ends!
        end_mask = max(0.0, (abs(p.x) / (length * 0.5)) - 0.55) / 0.45
        if end_mask > 0.0:
            jag = (noise.noise((p + soff) * 0.32) - 0.15) * 9.5 * end_mask
            p.x += math.copysign(jag, p.x)
            p.y *= (1.0 - 0.25 * end_mask * max(0.0, noise.noise((p + soff) * 0.45)))
        p += Vector((0.0, noise.noise((p + soff) * 0.14) * 0.35, noise.noise((p + soff) * 0.16) * 0.30))

    sub.normal_update()
    v_map = {v: bm.verts.new(xform @ v.co) for v in sub.verts}
    uv_off = (rng.uniform(0, 1), rng.uniform(0, 1))
    for f in sub.faces:
        nf = bm.faces.new([v_map[v] for v in f.verts])
        nf.material_index = mat_idx
        n_loc = f.normal
        ay, az = abs(n_loc.y), abs(n_loc.z)
        for loop, ov in zip(nf.loops, f.verts):
            c = local_cos[ov]
            loop[uv_layer].uv = (c.x / 85.0 + uv_off[0], (c.y if az >= ay else c.z) / 85.0 + uv_off[1])
    sub.free()


def build_crate_debris_chunks():
    """
    4. Four sculpted splintered crate debris chunks (SM_DungeonV5_CrateDebris_01..04)
       each centered at origin (for clean physics COM) with an embedded UCX_* convex hull!
    """
    specs = [
        ("SM_DungeonV5_CrateDebris_01", "plank_pair"),
        ("SM_DungeonV5_CrateDebris_02", "long_brace"),
        ("SM_DungeonV5_CrateDebris_03", "iron_corner"),
        ("SM_DungeonV5_CrateDebris_04", "split_lid"),
    ]
    for idx, (name, kind) in enumerate(specs):
        v4.reset_scene()
        mesh = bpy.data.meshes.new(name)
        obj = bpy.data.objects.new(name, mesh)
        bpy.context.collection.objects.link(obj)
        bm = bmesh.new()
        uv_layer = bm.loops.layers.uv.new("UVMap")

        if kind == "plank_pair":
            # Two jagged broken planks still pinned to a short shattered corner post stub
            add_splintered_plank(bm, uv_layer, 46.0, 11.5, 2.4, Matrix.Translation((0.0, -6.5, 0.0)) @ Euler((0.04, 0.02, 0.05), "XYZ").to_matrix().to_4x4(), 0, 101)
            add_splintered_plank(bm, uv_layer, 38.0, 10.8, 2.4, Matrix.Translation((-3.0, 6.2, 0.3)) @ Euler((-0.05, 0.03, -0.07), "XYZ").to_matrix().to_4x4(), 0, 102)
            v4.add_uv_box_part(bm, uv_layer, (7.0, 22.0, 5.8), Matrix.Translation((-12.0, 0.0, -3.2)), 0, "Y", 85.0, (0.2, 0.3), 0.4, 2, 0.35, Vector((4, 8, 2)))
        elif kind == "long_brace":
            # Single long splintered diagonal brace plank
            add_splintered_plank(bm, uv_layer, 54.0, 7.2, 2.5, Matrix.Identity(4), 0, 201)
        elif kind == "iron_corner":
            # Sheared heavy corner timber block with hammered iron L-strap & square forged nails still bolted on!
            v4.add_uv_box_part(bm, uv_layer, (14.5, 13.5, 16.0), Matrix.Identity(4), 0, "Z", 85.0, (0.1, 0.6), 0.5, 2, 0.55, Vector((13, -7, 4)))
            v4.add_uv_box_part(bm, uv_layer, (13.0, 0.9, 4.2), Matrix.Translation((1.2, 7.1, 0.0)), 1, "X", 45.0, (0, 0), 0.18, 1, 0.1, Vector((1, 2, 3)))
            v4.add_uv_box_part(bm, uv_layer, (0.9, 13.0, 4.2), Matrix.Translation((7.6, 0.8, 0.0)), 1, "Y", 45.0, (0, 0), 0.18, 1, 0.1, Vector((4, 5, 6)))
            v4.add_uv_box_part(bm, uv_layer, (1.6, 1.2, 1.6), Matrix.Translation((4.0, 7.7, 0.0)), 1, "X", 25.0, (0, 0), 0.2, 0, 0.0)
            v4.add_uv_box_part(bm, uv_layer, (1.2, 1.6, 1.6), Matrix.Translation((8.2, 3.8, 0.0)), 1, "Y", 25.0, (0, 0), 0.2, 0, 0.0)
        else:  # split_lid
            # Wide splintered lid board fragment
            add_splintered_plank(bm, uv_layer, 42.0, 14.0, 2.5, Matrix.Translation((0.0, 0.0, 0.0)), 0, 401)
            add_splintered_plank(bm, uv_layer, 30.0, 8.5, 2.3, Matrix.Translation((4.0, 10.5, 0.4)) @ Euler((0.03, 0.0, 0.12), "XYZ").to_matrix().to_4x4(), 0, 402)

        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.to_mesh(mesh)
        bm.free()

        mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_DampWood"))
        if kind == "iron_corner":
            mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_ForgedIron"))
        for p in mesh.polygons:
            p.use_smooth = False

        xs = [v.co.x for v in mesh.vertices]
        ys = [v.co.y for v in mesh.vertices]
        zs = [v.co.z for v in mesh.vertices]
        # Minimum 3.2 cm thickness on UCX so thin planks never tunnel through flagstones in Chaos!
        min_v = Vector((min(xs), min(ys), min(min(zs), -1.6)))
        max_v = Vector((max(xs), max(ys), max(max(zs),  1.6)))
        ucx = make_ucx_box(f"UCX_{name}_01", min_v, max_v)
        export_fbx_objects([obj, ucx], name)


def main():
    build_iron_torch_sconce_v5()
    build_volumetric_torch_flame_mesh()
    build_physics_wooden_crate_v5()
    build_crate_debris_chunks()
    print("DUNGEON_V5_ALL_ASSETS_PASS")


if __name__ == "__main__":
    main()
