"""
Ashen Spire — Gate 2 Non-Stone Visual Baseline Props (Blender 5.2, 1:1 UE5 cm)
==============================================================================
Builds the 2 user-approved Gate 2 survival-dungeon props ($0 Meshy credits):

  1. SM_DungeonV4_IronTorchSconce_01.fbx
     - Brutal hammered blacksmith forged-iron wall torch bracket + 22-deg angled charred
       wooden pitch torch + 4-prong riveted iron fire-cage + recessed burning tar/coal core.
     - Mounted at wall plane X = 0 facing +X; flame sits cleanly at local (+27.5, 0.0, +25.0).
     - Slots:
         [0] MI_DungeonV4_ForgedIron
         [1] MI_DungeonV4_CharredWood
         [2] MI_DungeonV4_BurningPitch

  2. SM_DungeonV4_WoodenCrate_01.fbx
     - Heavy ~74 x 66 x 64 cm damp, rough-sawn survival dungeon supply crate grounded at Z = 0.
     - Individual recessed horizontal side planks with physical gaps, slight organic warp &
       chipped bevels, vertical corner posts, diagonal cross-braces, 1 slightly pried top lid
       board, 8 hammered iron L-corner straps & 32 raised forged square nail heads.
     - EVERY plank & post has exact local lengthwise UV mapping (U along wood grain!).
     - Slots:
         [0] MI_DungeonV4_DampWood
         [1] MI_DungeonV4_ForgedIron
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler, noise

OUT_DIR = r"e:\AshenSpire\ArtSource\Exports\DungeonV4"
os.makedirs(OUT_DIR, exist_ok=True)


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01  # 1 Blender unit = 1 UE5 cm


def export_fbx(obj, name):
    path = os.path.join(OUT_DIR, f"{name}.fbx")
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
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
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    assert all(math.isfinite(c) for c in xs + ys + zs), f"Non-finite vertex in {name}!"
    print(
        f"[DNG4_MESH] Exported {path} verts={len(obj.data.vertices)} tris={len(obj.data.polygons)} "
        f"bounds=X[{min(xs):.1f},{max(xs):.1f}] Y[{min(ys):.1f},{max(ys):.1f}] Z[{min(zs):.1f},{max(zs):.1f}]"
    )


def add_uv_box_part(
    bm,
    uv_layer,
    size_xyz: tuple,
    xform: Matrix,
    mat_idx: int,
    grain_axis: str = "X",
    uv_scale_cm: float = 85.0,
    uv_offset: tuple = (0.0, 0.0),
    bevel_w: float = 0.35,
    subdiv_cuts: int = 2,
    wobble_amp: float = 0.0,
    seed_off: Vector = Vector((0, 0, 0)),
):
    """
    Creates an isolated beveled, optionally organically weathered box/plank/iron-strap in local
    space with UVs mapped strictly along its local grain_axis ('X', 'Y', or 'Z'), transforms it
    into world space, and merges cleanly into bm!
    """
    sx, sy, sz = size_xyz
    sub = bmesh.new()
    res = bmesh.ops.create_cube(sub, size=1.0, calc_uvs=False)
    for v in sub.verts:
        v.co.x *= sx
        v.co.y *= sy
        v.co.z *= sz

    if bevel_w > 0.0:
        max_b = min(sx, sy, sz) * 0.24
        bw = min(bevel_w, max_b)
        if bw > 0.02:
            bmesh.ops.bevel(
                sub,
                geom=list(sub.edges),
                offset=bw,
                segments=1,
                affect="EDGES",
                clamp_overlap=True,
            )

    if subdiv_cuts > 0 and wobble_amp > 0.0:
        bmesh.ops.subdivide_edges(sub, edges=list(sub.edges), cuts=subdiv_cuts, use_grid_fill=True)

    # Save clean local coordinates BEFORE wobble for crisp distortion-free plank UVs
    local_cos = {v: v.co.copy() for v in sub.verts}

    if wobble_amp > 0.0:
        for v in sub.verts:
            p = v.co
            n1 = noise.noise((p + seed_off) * 0.09) * wobble_amp
            n2 = noise.noise((p + seed_off) * 0.24) * (wobble_amp * 0.4)
            # Subtle hammered/splintered surface organic displacement along outward direction
            d = p.normalized() if p.length > 1e-4 else Vector((0, 0, 1))
            v.co = p + d * (n1 + n2)

    sub.normal_update()
    v_map = {v: bm.verts.new(xform @ v.co) for v in sub.verts}

    for f in sub.faces:
        nf = bm.faces.new([v_map[v] for v in f.verts])
        nf.material_index = mat_idx
        n_loc = f.normal
        ax, ay, az = abs(n_loc.x), abs(n_loc.y), abs(n_loc.z)
        for loop, orig_v in zip(nf.loops, f.verts):
            c = local_cos[orig_v]
            # Always align U along grain_axis so wood grain runs strictly lengthwise on EVERY plank!
            if grain_axis == "X":
                u = c.x / uv_scale_cm
                v_coord = (c.y if az >= ay else c.z) / uv_scale_cm
            elif grain_axis == "Y":
                u = c.y / uv_scale_cm
                v_coord = (c.x if az >= ax else c.z) / uv_scale_cm
            else:  # "Z"
                u = c.z / uv_scale_cm
                v_coord = (c.x if ay >= ax else c.y) / uv_scale_cm
            loop[uv_layer].uv = (u + uv_offset[0], v_coord + uv_offset[1])

    sub.free()


def add_swept_tube(
    bm,
    uv_layer,
    points: list,
    radii: list,
    segs: int,
    mat_idx: int,
    uv_scale_cm: float = 45.0,
    square_profile: bool = False,
    wobble_amp: float = 0.0,
    seed_off: Vector = Vector((0, 0, 0)),
    cap_ends: bool = True,
):
    """Sweeps a forged iron bar or tapered wooden shaft smoothly along a 3D polyline."""
    assert len(points) == len(radii) and len(points) >= 2
    rings = []
    arc_len = 0.0
    arc_lens = [0.0]
    for i in range(1, len(points)):
        arc_len += (points[i] - points[i - 1]).length
        arc_lens.append(arc_len)

    prev_x = None
    for i, (pt, rad) in enumerate(zip(points, radii)):
        if i == 0:
            tan = (points[1] - points[0]).normalized()
        elif i == len(points) - 1:
            tan = (points[-1] - points[-2]).normalized()
        else:
            tan = (points[i + 1] - points[i - 1]).normalized()

        if prev_x is None:
            ref = Vector((0, 1, 0)) if abs(tan.y) < 0.9 else Vector((1, 0, 0))
            x_dir = ref.cross(tan).normalized()
        else:
            x_dir = (prev_x - tan * prev_x.dot(tan))
            if x_dir.length < 1e-4:
                ref = Vector((0, 1, 0)) if abs(tan.y) < 0.9 else Vector((1, 0, 0))
                x_dir = ref.cross(tan).normalized()
            else:
                x_dir.normalize()
        y_dir = tan.cross(x_dir).normalized()
        prev_x = x_dir

        ring = []
        for j in range(segs):
            a = (j / segs) * math.tau + (math.pi * 0.25 if square_profile else 0.0)
            r_eff = rad
            if wobble_amp > 0.0:
                p_est = pt + (x_dir * math.cos(a) + y_dir * math.sin(a)) * rad
                r_eff += noise.noise((p_est + seed_off) * 0.25) * wobble_amp
            v_pos = pt + (x_dir * math.cos(a) + y_dir * math.sin(a)) * max(0.2, r_eff)
            ring.append(bm.verts.new(v_pos))
        rings.append(ring)

    for i in range(len(rings) - 1):
        u0 = arc_lens[i] / uv_scale_cm
        u1 = arc_lens[i + 1] / uv_scale_cm
        for j in range(segs):
            j2 = (j + 1) % segs
            f = bm.faces.new((rings[i][j], rings[i][j2], rings[i + 1][j2], rings[i + 1][j]))
            f.material_index = mat_idx
            v0 = j / segs
            v1 = (j + 1) / segs
            uvs = [(u0, v0), (u0, v1), (u1, v1), (u1, v0)]
            for loop, uv in zip(f.loops, uvs):
                loop[uv_layer].uv = uv

    if cap_ends:
        for cap_verts in (list(reversed(rings[0])), rings[-1]):
            f = bm.faces.new(cap_verts)
            f.material_index = mat_idx
            for loop in f.loops:
                loop[uv_layer].uv = (loop.vert.co.x / uv_scale_cm, loop.vert.co.y / uv_scale_cm)


def add_torus_ring(bm, uv_layer, center: Vector, axis_z: Vector, maj_r: float, min_r: float, n_maj: int, n_min: int, mat_idx: int, wobble: float = 0.14):
    """Creates a hand-forged iron retaining collar/ring oriented perpendicular to axis_z."""
    z_dir = axis_z.normalized()
    ref = Vector((0, 1, 0)) if abs(z_dir.y) < 0.9 else Vector((1, 0, 0))
    x_dir = ref.cross(z_dir).normalized()
    y_dir = z_dir.cross(x_dir).normalized()

    rings = []
    for i in range(n_maj):
        a = (i / n_maj) * math.tau
        rad_dir = x_dir * math.cos(a) + y_dir * math.sin(a)
        ring_pt = center + rad_dir * maj_r
        sub_r = []
        for j in range(n_min):
            b = (j / n_min) * math.tau
            off = (rad_dir * math.cos(b) + z_dir * math.sin(b)) * min_r
            p = ring_pt + off
            if wobble > 0.0:
                p += rad_dir * (noise.noise(p * 0.35) * wobble)
            sub_r.append(bm.verts.new(p))
        rings.append(sub_r)

    for i in range(n_maj):
        i2 = (i + 1) % n_maj
        for j in range(n_min):
            j2 = (j + 1) % n_min
            f = bm.faces.new((rings[i][j], rings[i2][j], rings[i2][j2], rings[i][j2]))
            f.material_index = mat_idx
            uvs = [(i / n_maj, j / n_min), ((i + 1) / n_maj, j / n_min), ((i + 1) / n_maj, (j + 1) / n_min), (i / n_maj, (j + 1) / n_min)]
            for loop, uv in zip(f.loops, uvs):
                loop[uv_layer].uv = uv


def build_iron_torch_sconce():
    """
    1. SM_DungeonV4_IronTorchSconce_01
       Hammered dark wrought-iron wall torch bracket + 22-deg angled charred wooden torch +
       4-prong forged iron fire-cage + glowing recessed pitch/coal head!
       Mounted at wall plane X = 0 facing +X; flame sits at (+27.5, 0.0, +25.5).
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_DungeonV4_IronTorchSconce_01")
    obj = bpy.data.objects.new("SM_DungeonV4_IronTorchSconce_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")

    # A. Heavy Hammered Iron Wall Mount Backplate (X = -2.5..+2.2, Y = -5..+5, Z = -28..+14)
    # Main forged iron strap + pointed lance finials top & bottom + 2 massive square wall spikes
    add_uv_box_part(
        bm, uv_layer, (3.6, 8.8, 32.0),
        Matrix.Translation((0.2, 0.0, -7.0)),
        mat_idx=0, grain_axis="Z", uv_scale_cm=45.0, bevel_w=0.55, subdiv_cuts=2, wobble_amp=0.22,
        seed_off=Vector((3.1, 7.4, -2.2)),
    )
    # Tapered forged lance tips top & bottom
    for z_tip, rot_y in [(12.0, 0.0), (-26.0, 0.0)]:
        add_uv_box_part(
            bm, uv_layer, (3.0, 5.8, 7.0),
            Matrix.Translation((0.0, 0.0, z_tip)) @ Euler((math.pi * 0.25, 0.0, 0.0), "XYZ").to_matrix().to_4x4(),
            mat_idx=0, grain_axis="Z", uv_scale_cm=40.0, bevel_w=0.4, subdiv_cuts=1, wobble_amp=0.15,
            seed_off=Vector((z_tip, 4.1, 1.3)),
        )
    # 2 Heavy hand-forged square iron mounting spikes / rivets driven into stonework
    for z_riv in (6.5, -19.5):
        add_uv_box_part(
            bm, uv_layer, (3.2, 2.8, 2.8),
            Matrix.Translation((2.4, 0.0, z_riv)) @ Euler((0.08, -0.05, 0.06), "XYZ").to_matrix().to_4x4(),
            mat_idx=0, grain_axis="Z", uv_scale_cm=30.0, bevel_w=0.45, subdiv_cuts=1, wobble_amp=0.14,
            seed_off=Vector((z_riv, 11.2, 3.3)),
        )

    # B. Forged Iron Swept Support Arm & Scroll Brace (anchors to backplate, cradles torch shaft!)
    # Torch centerline runs at 22 deg outward from vertical:
    tilt = math.radians(22.0)
    torch_dir = Vector((math.sin(tilt), 0.0, math.cos(tilt)))
    torch_base = Vector((8.5, 0.0, -24.0))

    def torch_pt(dist):
        return torch_base + torch_dir * dist

    # Lower retaining collar at dist = 16 cm -> (14.5, 0, -9.2)
    # Upper retaining collar at dist = 36 cm -> (22.0, 0, +9.4)
    p_col_lo = torch_pt(16.0)
    p_col_hi = torch_pt(36.0)

    # Heavy curved forged-iron lower bracket bar from wall (1.5, 0, -18) out to lower collar
    add_swept_tube(
        bm, uv_layer,
        [
            Vector((1.2, 0.0, -20.5)),
            Vector((6.0, 0.0, -17.0)),
            Vector((10.5, 0.0, -13.0)),
            p_col_lo - Vector((2.2, 0.0, 0.0)),
        ],
        [1.45, 1.35, 1.25, 1.20],
        segs=8, mat_idx=0, square_profile=True, wobble_amp=0.12, seed_off=Vector((5.1, 2.2, 9.4)),
    )
    # Upper heavy forged-iron cantilever arm from wall (1.5, 0, +4.5) out to upper collar
    add_swept_tube(
        bm, uv_layer,
        [
            Vector((1.2, 0.0, 4.5)),
            Vector((7.5, 0.0, 5.2)),
            Vector((14.0, 0.0, 7.0)),
            p_col_hi - Vector((3.2, 0.0, 0.4)),
        ],
        [1.55, 1.40, 1.32, 1.25],
        segs=8, mat_idx=0, square_profile=True, wobble_amp=0.12, seed_off=Vector((12.4, -3.7, 1.8)),
    )
    # Forged iron diagonal strut tying lower wall plate up to upper cantilever arm (rock-solid medieval blacksmith silhouette!)
    add_swept_tube(
        bm, uv_layer,
        [
            Vector((1.5, 0.0, -11.5)),
            Vector((7.0, 0.0, -5.5)),
            Vector((12.2, 0.0, 1.5)),
            Vector((14.2, 0.0, 6.6)),
        ],
        [1.10, 1.05, 1.00, 1.05],
        segs=8, mat_idx=0, square_profile=True, wobble_amp=0.10, seed_off=Vector((-4.3, 8.9, 2.1)),
    )

    # Heavy forged iron retaining collar rings around torch shaft
    add_torus_ring(bm, uv_layer, p_col_lo, torch_dir, maj_r=3.1, min_r=1.05, n_maj=16, n_min=8, mat_idx=0, wobble=0.12)
    add_torus_ring(bm, uv_layer, p_col_hi, torch_dir, maj_r=4.2, min_r=1.15, n_maj=16, n_min=8, mat_idx=0, wobble=0.14)

    # C. Tapered Charred Pitch-Soaked Wooden Torch Shaft (slot 1: MI_DungeonV4_CharredWood)
    # Runs from dist = 0 (pointed rough wooden butt) up to dist = 48.5 cm (thick flared wrapped torch head)
    shaft_dists = [0.0, 4.0, 14.0, 26.0, 36.0, 43.0, 48.5]
    shaft_rads =  [1.3, 2.1,  2.5,  2.9,  3.4,  4.4,  4.6]
    add_swept_tube(
        bm, uv_layer,
        [torch_pt(d) for d in shaft_dists],
        shaft_rads,
        segs=10, mat_idx=1, uv_scale_cm=50.0, wobble_amp=0.22, seed_off=Vector((21.7, -9.3, 4.8)),
    )

    # D. Brutal Forged Iron Fire-Basket Cage + Binding Bands cradling the Burning Pitch Head!
    # Two hammered iron bands clamping the flared torch head + 4 curved upward forged iron prongs
    p_head_base = torch_pt(41.5)
    p_head_mid = torch_pt(47.5)
    p_head_rim = torch_pt(54.0)
    add_torus_ring(bm, uv_layer, p_head_base, torch_dir, maj_r=4.5, min_r=0.85, n_maj=16, n_min=6, mat_idx=0, wobble=0.10)
    add_torus_ring(bm, uv_layer, p_head_rim,  torch_dir, maj_r=6.4, min_r=0.95, n_maj=18, n_min=6, mat_idx=0, wobble=0.16)

    # 4 Forged iron cage ribs curving upward from lower band to flared upper fire-basket rim + sharp forged tips!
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
            torch_pt(54.5) + rad_v * 6.5,
            torch_pt(57.8) + rad_v * 7.2,  # Slight outward flared iron prong tip!
        ]
        add_swept_tube(
            bm, uv_layer, pts, [0.95, 0.90, 0.88, 0.82, 0.45],
            segs=6, mat_idx=0, square_profile=True, wobble_amp=0.10, seed_off=Vector((ip * 14.3, 5.1, -7.2)),
        )

    # E. Recessed Irregular Smoldering Pitch/Coal Core tucked INSIDE the Iron Cage (slot 2: MI_DungeonV4_BurningPitch)
    # Sits at dist = 50.5 cm -> (~27.4, 0.0, +22.8) — dark iron basket bars wrap cleanly around it!
    core_center = torch_pt(50.2)
    sub_c = bmesh.new()
    bmesh.ops.create_icosphere(sub_c, subdivisions=2, radius=1.0, calc_uvs=False)
    for v in sub_c.verts:
        p = Vector((v.co.x * 4.1, v.co.y * 4.1, v.co.z * 4.6))
        n = noise.noise((p + Vector((9.1, -3.4, 15.2))) * 0.35) * 0.95
        v.co = core_center + p + p.normalized() * n
    vc_map = {v: bm.verts.new(v.co) for v in sub_c.verts}
    for f in sub_c.faces:
        nf = bm.faces.new([vc_map[v] for v in f.verts])
        nf.material_index = 2
        for loop in nf.loops:
            loop[uv_layer].uv = (loop.vert.co.x / 20.0, loop.vert.co.z / 20.0)
    sub_c.free()

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_ForgedIron"))
    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_CharredWood"))
    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_BurningPitch"))
    for p in mesh.polygons:
        p.use_smooth = True

    flame_est = torch_pt(55.0)
    print(f"[DNG4_SCONCE] Flame anchor local=({flame_est.x:.1f}, {flame_est.y:.1f}, {flame_est.z:.1f})")
    export_fbx(obj, "SM_DungeonV4_IronTorchSconce_01")


def build_wooden_crate():
    """
    2. SM_DungeonV4_WoodenCrate_01
       Damp, rough-sawn, iron-banded survival dungeon supply crate (~74 x 66 x 64 cm, Z = 0..64).
       Every plank, post, rail & diagonal brace has exact lengthwise wood-grain UVs + hammered
       iron corner L-straps & 32 raised forged square nail heads!
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_DungeonV4_WoodenCrate_01")
    obj = bpy.data.objects.new("SM_DungeonV4_WoodenCrate_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    rng = random.Random(8421)

    W = 74.0   # X span: -37..+37
    D = 66.0   # Y span: -33..+33
    H = 64.0   # Z span: 0..64
    hw, hd = W * 0.5, D * 0.5

    # Dark inner shadow liner box (inset 4.5 cm inside outer faces so air gaps between planks read pitch-dark!)
    add_uv_box_part(
        bm, uv_layer, (W - 9.0, D - 9.0, H - 7.0),
        Matrix.Translation((0.0, 0.0, H * 0.5)),
        mat_idx=0, grain_axis="X", uv_scale_cm=90.0, bevel_w=0.0, subdiv_cuts=0, wobble_amp=0.0,
    )

    # A. 4 Heavy Vertical Rough-Hewn Corner Posts (grain strictly vertical 'Z')
    post_t = 7.4
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            px = sx * (hw - post_t * 0.5)
            py = sy * (hd - post_t * 0.5)
            add_uv_box_part(
                bm, uv_layer, (post_t, post_t, H - 2.4),
                Matrix.Translation((px, py, (H - 2.4) * 0.5 + 0.2)) @ Euler((rng.uniform(-0.012, 0.012), rng.uniform(-0.012, 0.012), rng.uniform(-0.015, 0.015)), "XYZ").to_matrix().to_4x4(),
                mat_idx=0, grain_axis="Z", uv_scale_cm=88.0,
                uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
                bevel_w=0.55, subdiv_cuts=2, wobble_amp=0.28,
                seed_off=Vector((sx * 19.3, sy * 27.1, 4.2)),
            )

    # B. Recessed Individual Horizontal Side Planks on all 4 sides (4 planks per side w/ real gaps!)
    plank_h = 12.2
    plank_t = 2.4
    # Front/Back (+Y/-Y faces, planks span X)
    for side_y in (-1.0, 1.0):
        for ip in range(4):
            pz = 8.8 + ip * 15.2 + rng.uniform(-0.4, 0.4)
            py = side_y * (hd - 3.6 + rng.uniform(-0.35, 0.35))
            rot = Euler((rng.uniform(-0.018, 0.018), rng.uniform(-0.014, 0.014), rng.uniform(-0.01, 0.01)), "XYZ").to_matrix().to_4x4()
            add_uv_box_part(
                bm, uv_layer, (W - 7.5, plank_t, plank_h + rng.uniform(-0.6, 0.5)),
                Matrix.Translation((0.0, py, pz)) @ rot,
                mat_idx=0, grain_axis="X", uv_scale_cm=85.0,
                uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
                bevel_w=0.38, subdiv_cuts=2, wobble_amp=0.24,
                seed_off=Vector((side_y * 31.2, ip * 17.8, 6.4)),
            )
    # Left/Right (+X/-X faces, planks span Y)
    for side_x in (-1.0, 1.0):
        for ip in range(4):
            pz = 8.8 + ip * 15.2 + rng.uniform(-0.4, 0.4)
            px = side_x * (hw - 3.6 + rng.uniform(-0.35, 0.35))
            rot = Euler((rng.uniform(-0.014, 0.014), rng.uniform(-0.018, 0.018), rng.uniform(-0.01, 0.01)), "XYZ").to_matrix().to_4x4()
            add_uv_box_part(
                bm, uv_layer, (plank_t, D - 7.5, plank_h + rng.uniform(-0.6, 0.5)),
                Matrix.Translation((px, 0.0, pz)) @ rot,
                mat_idx=0, grain_axis="Y", uv_scale_cm=85.0,
                uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
                bevel_w=0.38, subdiv_cuts=2, wobble_amp=0.24,
                seed_off=Vector((ip * 23.1, side_x * 41.7, -9.2)),
            )

    # C. Proud Outer Horizontal Top & Bottom Frame Rails + Diagonal Cross-Braces (exact lengthwise grain!)
    rail_h = 7.2
    rail_t = 2.6
    for side_y in (-1.0, 1.0):
        for rz in (rail_h * 0.5 + 0.2, H - rail_h * 0.5 - 2.2):
            add_uv_box_part(
                bm, uv_layer, (W + 0.6, rail_t, rail_h),
                Matrix.Translation((0.0, side_y * (hd - rail_t * 0.45), rz)),
                mat_idx=0, grain_axis="X", uv_scale_cm=85.0,
                uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
                bevel_w=0.45, subdiv_cuts=2, wobble_amp=0.22,
                seed_off=Vector((rz, side_y * 15.2, 8.8)),
            )
        # Diagonal brace across +Y / -Y face (lengthwise grain along diagonal X!)
        diag_len = math.hypot(W - 14.0, H - 16.0)
        diag_ang = math.atan2(H - 16.0, W - 14.0) * side_y
        add_uv_box_part(
            bm, uv_layer, (diag_len, 2.3, 6.4),
            Matrix.Translation((0.0, side_y * (hd - 1.5), H * 0.5 - 0.8)) @ Euler((0.0, diag_ang, 0.0), "XYZ").to_matrix().to_4x4(),
            mat_idx=0, grain_axis="X", uv_scale_cm=85.0,
            uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
            bevel_w=0.40, subdiv_cuts=2, wobble_amp=0.22,
            seed_off=Vector((side_y * 71.0, 14.0, 22.0)),
        )

    for side_x in (-1.0, 1.0):
        for rz in (rail_h * 0.5 + 0.2, H - rail_h * 0.5 - 2.2):
            add_uv_box_part(
                bm, uv_layer, (rail_t, D + 0.6, rail_h),
                Matrix.Translation((side_x * (hw - rail_t * 0.45), 0.0, rz)),
                mat_idx=0, grain_axis="Y", uv_scale_cm=85.0,
                uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
                bevel_w=0.45, subdiv_cuts=2, wobble_amp=0.22,
                seed_off=Vector((side_x * 29.4, rz, -5.5)),
            )
        # Diagonal brace across +X / -X face (lengthwise grain along diagonal Y!)
        diag_len = math.hypot(D - 14.0, H - 16.0)
        diag_ang = math.atan2(H - 16.0, D - 14.0) * (-side_x)
        add_uv_box_part(
            bm, uv_layer, (2.3, diag_len, 6.4),
            Matrix.Translation((side_x * (hw - 1.5), 0.0, H * 0.5 - 0.8)) @ Euler((diag_ang, 0.0, 0.0), "XYZ").to_matrix().to_4x4(),
            mat_idx=0, grain_axis="Y", uv_scale_cm=85.0,
            uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
            bevel_w=0.40, subdiv_cuts=2, wobble_amp=0.22,
            seed_off=Vector((18.0, side_x * 63.0, -19.0)),
        )

    # D. 5 Rough-Sawn Top Lid Planks (1 outer plank slightly pried askew for organic storytelling!)
    n_lid = 5
    lid_w = (D - 2.0) / n_lid
    for il in range(n_lid):
        ly = -hd + 1.0 + (il + 0.5) * lid_w
        is_pried = (il == n_lid - 1)
        lz = H - 1.2 + (0.8 if is_pried else rng.uniform(-0.25, 0.25))
        lrot = Euler((0.035, -0.028, 0.045), "XYZ") if is_pried else Euler((rng.uniform(-0.01, 0.01), rng.uniform(-0.01, 0.01), rng.uniform(-0.01, 0.01)), "XYZ")
        add_uv_box_part(
            bm, uv_layer, (W + 1.4, lid_w - 1.0, 2.5),
            Matrix.Translation((1.2 if is_pried else 0.0, ly, lz)) @ lrot.to_matrix().to_4x4(),
            mat_idx=0, grain_axis="X", uv_scale_cm=85.0,
            uv_offset=(rng.uniform(0, 1), rng.uniform(0, 1)),
            bevel_w=0.38, subdiv_cuts=2, wobble_amp=0.24,
            seed_off=Vector((il * 19.7, 55.2, 31.4)),
        )

    # E. 8 Hammered Forged-Iron Corner L-Straps + 32 Raised Square Nail Heads (slot 1: MI_DungeonV4_ForgedIron)
    strap_len = 13.5
    strap_h = 4.2
    strap_t = 0.85
    for sx in (-1.0, 1.0):
        for sy in (-1.0, 1.0):
            for sz_pos in (4.2, H - 5.6):
                # X-arm of L-bracket on +-Y face
                cx_arm = sx * (hw + 0.35 - strap_len * 0.5)
                cy_face = sy * (hd + strap_t * 0.45)
                add_uv_box_part(
                    bm, uv_layer, (strap_len, strap_t, strap_h),
                    Matrix.Translation((cx_arm, cy_face, sz_pos)),
                    mat_idx=1, grain_axis="X", uv_scale_cm=45.0, bevel_w=0.18, subdiv_cuts=1, wobble_amp=0.08,
                    seed_off=Vector((sx * 11.0, sy * 22.0, sz_pos)),
                )
                # Y-arm of L-bracket on +-X face
                cx_face = sx * (hw + strap_t * 0.45)
                cy_arm = sy * (hd + 0.35 - strap_len * 0.5)
                add_uv_box_part(
                    bm, uv_layer, (strap_t, strap_len, strap_h),
                    Matrix.Translation((cx_face, cy_arm, sz_pos)),
                    mat_idx=1, grain_axis="Y", uv_scale_cm=45.0, bevel_w=0.18, subdiv_cuts=1, wobble_amp=0.08,
                    seed_off=Vector((sy * 33.0, sx * 14.0, sz_pos)),
                )
                # 4 Raised hand-forged square bolt/nail heads per corner strap (32 total!)
                for off_d in (3.2, 9.6):
                    add_uv_box_part(
                        bm, uv_layer, (1.5, 1.1, 1.5),
                        Matrix.Translation((sx * (hw - off_d), sy * (hd + strap_t + 0.2), sz_pos)),
                        mat_idx=1, grain_axis="X", uv_scale_cm=25.0, bevel_w=0.22, subdiv_cuts=0, wobble_amp=0.0,
                    )
                    add_uv_box_part(
                        bm, uv_layer, (1.1, 1.5, 1.5),
                        Matrix.Translation((sx * (hw + strap_t + 0.2), sy * (hd - off_d), sz_pos)),
                        mat_idx=1, grain_axis="Y", uv_scale_cm=25.0, bevel_w=0.22, subdiv_cuts=0, wobble_amp=0.0,
                    )

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_DampWood"))
    mesh.materials.append(bpy.data.materials.new("MI_DungeonV4_ForgedIron"))
    for p in mesh.polygons:
        p.use_smooth = False  # Crisp faceted rough-sawn planks & hammered bevels!

    export_fbx(obj, "SM_DungeonV4_WoodenCrate_01")


def main():
    build_iron_torch_sconce()
    build_wooden_crate()
    print("DUNGEON_V4_GATE2_PROPS_PASS")


if __name__ == "__main__":
    main()
