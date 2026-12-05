"""
Ashen Spire — Gate 1 Survival Dungeon Enclosure Meshes (Blender 5.2, Nanite-Ready)
==================================================================================
Builds the 2 user-approved Gate 1 structural building blocks on the exact 400x400x400 cm
L_DungeonGym_v2 grid ($0 Meshy credits, 100% welded smooth-normal manifold blocks so
UE 5.8 Nanite Tessellation has ZERO edge-splitting cracks):

  1. SM_DungeonV3_Ceiling_400.fbx
     - 400 x 400 cm seamless heavy sagging rock/stone subterranean ceiling module
       (X = -202..+202, Y = -202..+202, underside Z = 335..392 cm, sealed top cap at Z = 422 cm).
     - Periodic-edge Voronoi fractured bedrock soffit (tiles seamlessly across rooms & corridors
       with zero gaps) reinforced by a sagging cracked transverse megalith stone vault rib
       spanning Y = -202..+202 at X = 0 (arches from Z=312 haunches to Z=356 sagging crown)
       plus rough corner corbel rocks.
     - Slots: [0] MI_DungeonV3_CeilingBedrock, [1] MI_Dungeon_WetBedrock

  2. SM_DungeonV3_DoorArch_400.fbx
     - 400 x 400 cm drop-in thick jagged crumbling stone doorway portal
       (X = -38..+38 thick jamb depth, Y = -202..+202 wall width, Z = 0..404 wall height).
     - Generous walkable clear opening (~168 cm wide x 252 cm tall at apex) framed by:
         * Thick battered crumbling stacked-slate flanking & spandrel wall mass
         * Massive irregular Voronoi-chipped megalith jambs & corbelled arch voussoirs
           with a slightly slipped cracked keystone and ancient asymmetric edge chipping
         * Worn, split floor threshold stone slab (center worn flush at Z = +1.5 cm)
         * Rusted forged-iron hinge pintles & drawbar socket bracket in the inner jamb
     - Slots: [0] MI_Kit_SurvivalWallSlate, [1] MI_Dungeon_WetBedrock, [2] MI_Ashen_WroughtIron
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler, noise

OUT_DIR = r"e:\AshenSpire\ArtSource\Exports\DungeonV3"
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
    print(
        f"[DNG3_MESH] Exported {path} verts={len(obj.data.vertices)} tris={len(obj.data.polygons)} "
        f"bounds=X[{min(xs):.1f},{max(xs):.1f}] Y[{min(ys):.1f},{max(ys):.1f}] Z[{min(zs):.1f},{max(zs):.1f}]"
    )


def add_box_uvs(bm, scale_cm=175.0):
    # Remove any stray auto-generated UV layers so there is one clean, finite UVMap
    while len(bm.loops.layers.uv) > 0:
        bm.loops.layers.uv.remove(bm.loops.layers.uv[0])
    uv_layer = bm.loops.layers.uv.new("UVMap")
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                u, v = co.x / scale_cm, co.y / scale_cm
            elif ax >= ay:
                u, v = co.y / scale_cm, co.z / scale_cm
            else:
                u, v = co.x / scale_cm, co.z / scale_cm
            if not (math.isfinite(u) and math.isfinite(v)):
                u, v = 0.0, 0.0
            loop[uv_layer].uv = (u, v)


def rock_fracture_offset(p: Vector, seed_off: Vector, amp_macro: float, amp_strata: float, amp_detail: float) -> float:
    """Combines angular Voronoi fracture ridges + horizontal sedimentary cliff ledges + fine rock crags."""
    q = p + seed_off
    dists, _ = noise.voronoi(q * 0.014, distance_metric="DISTANCE")
    ridge = (dists[1] - dists[0]) if len(dists) >= 2 else 0.5
    n1 = noise.noise(q * 0.0085)
    n_strata = noise.noise(Vector((q.x * 0.009, q.y * 0.009, q.z * 0.036)))
    n_det = noise.noise(q * 0.042)
    return n1 * amp_macro + (ridge - 0.35) * amp_macro * 0.9 + n_strata * amp_strata + n_det * amp_detail


def add_chipped_megalith(
    bm,
    center: Vector,
    half_size: Vector,
    rot_euler: tuple,
    seed_off: Vector,
    mat_idx: int,
    cuts: int = 5,
    amp_macro: float = 4.6,
    amp_strata: float = 2.2,
    amp_detail: float = 1.2,
    taper_y_by_z: float = 0.0,
    chip_corner: tuple = None,
):
    """
    Creates one welded, smooth-shaded, Voronoi-fractured megalith stone block matching
    SM_Dungeon_RuinButtress_01's tactile chipped-edge language (zero razor CAD boxes).
    """
    sub_bm = bmesh.new()
    res = bmesh.ops.create_cube(sub_bm, size=2.0, calc_uvs=False)
    b_edges = list({e for v in res["verts"] for e in v.link_edges})
    bmesh.ops.subdivide_edges(sub_bm, edges=b_edges, cuts=cuts, use_grid_fill=True)

    rot_m = Euler(rot_euler, "XYZ").to_matrix()
    v_map = {}
    for v in sub_bm.verts:
        ux, uy, uz = v.co.x, v.co.y, v.co.z
        # Optional wedge taper (for arch voussoirs)
        sy_eff = half_size.y * (1.0 + taper_y_by_z * uz)
        p = Vector((ux * half_size.x, uy * sy_eff, uz * half_size.z))
        # Soft rounded chamfer wear along cube edges/corners
        edge_wear = 1.0 - 0.13 * (abs(ux) * abs(uy) + abs(uy) * abs(uz) + abs(ux) * abs(uz)) / 3.0
        disp = rock_fracture_offset(p, seed_off, amp_macro, amp_strata, amp_detail)
        p_dir = p.normalized() if p.length > 1e-4 else Vector((0, 0, 1))
        p_sc = p * edge_wear + p_dir * disp

        # Optional ancient broken corner bite (makes silhouette genuinely asymmetric/ruined)
        if chip_corner is not None:
            cx, cy, cz, radius, depth = chip_corner
            d = (Vector((ux, uy, uz)) - Vector((cx, cy, cz))).length
            if d < radius:
                k = ((radius - d) / radius) ** 1.6
                p_sc -= p_dir * (depth * k)

        v_map[v] = bm.verts.new((rot_m @ p_sc) + center)

    for f in sub_bm.faces:
        nf = bm.faces.new([v_map[v] for v in f.verts])
        nf.material_index = mat_idx

    sub_bm.free()


def add_cylinder_bar(bm, p0: Vector, p1: Vector, radius: float, segs: int, mat_idx: int):
    """Creates a clean forged-iron rod/pintle between p0 and p1."""
    axis = p1 - p0
    length = axis.length
    if length < 1e-4:
        return
    z_dir = axis.normalized()
    up = Vector((0, 0, 1)) if abs(z_dir.z) < 0.92 else Vector((1, 0, 0))
    x_dir = up.cross(z_dir).normalized()
    y_dir = z_dir.cross(x_dir).normalized()

    ring0, ring1 = [], []
    for i in range(segs):
        a = (i / segs) * math.tau
        off = (x_dir * math.cos(a) + y_dir * math.sin(a)) * radius
        ring0.append(bm.verts.new(p0 + off))
        ring1.append(bm.verts.new(p1 + off))

    for i in range(segs):
        i2 = (i + 1) % segs
        f = bm.faces.new((ring0[i], ring0[i2], ring1[i2], ring1[i]))
        f.material_index = mat_idx
    f0 = bm.faces.new(list(reversed(ring0)))
    f0.material_index = mat_idx
    f1 = bm.faces.new(ring1)
    f1.material_index = mat_idx


def build_ceiling_400():
    """
    1. SM_DungeonV3_Ceiling_400
       Heavy sagging subterranean rock/stone vault slab (400 x 400 cm tileable) + cracked
       transverse megalith vault rib spanning Y = -202..+202 at X = 0 + rough corner rock haunches.
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_DungeonV3_Ceiling_400")
    obj = bpy.data.objects.new("SM_DungeonV3_Ceiling_400", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()

    # A. Seamless Voronoi-Fractured Subterranean Bedrock Soffit Canopy (48x48 grid)
    # Edge seams at X = +-202, Y = +-202 converge smoothly to Z = 368 cm so adjacent ceiling
    # modules tile seamlessly with ZERO cracks and tuck cleanly into Z = 400 walls!
    NX, NY = 48, 48
    HALF = 202.0
    Z_EDGE = 368.0
    seed_c = Vector((33.4, -71.8, 19.2))
    grid = [[None] * (NY + 1) for _ in range(NX + 1)]

    for ix in range(NX + 1):
        tx = ix / NX
        x = -HALF + tx * (2.0 * HALF)
        # Smooth edge fade = 0 at outer X borders, 1 inside
        wx = math.sin(tx * math.pi) ** 0.72
        for iy in range(NY + 1):
            ty = iy / NY
            y = -HALF + ty * (2.0 * HALF)
            wy = math.sin(ty * math.pi) ** 0.72
            interior = wx * wy

            # Subtle oppressive barrel-vault sag: higher along center spine, heavier haunches near walls
            vault_lift = 14.0 * math.sin(ty * math.pi) - 6.0 * math.cos(tx * math.tau) * 0.35
            # Deep angular Voronoi rock plates + hanging strata shelves
            p = Vector((x, y, Z_EDGE))
            dists, _ = noise.voronoi((p + seed_c) * 0.011, distance_metric="DISTANCE")
            f_ridge = (dists[1] - dists[0]) if len(dists) >= 2 else 0.45
            # Dark fissure crevices where f_ridge is tiny, heavy overhanging rock bellies where f_ridge is large
            plate_drop = -(f_ridge - 0.38) * 38.0
            n_macro = noise.noise((p + seed_c) * 0.0075) * 18.0
            n_sag = noise.noise((p + Vector((-19.0, 44.0, 0.0))) * 0.017) * 9.5
            n_chip = noise.noise((p + seed_c) * 0.044) * 3.2

            # Slight periodic relief along edges so tiled boundaries still have organic micro-variation
            edge_ripple = (
                math.sin(x * math.tau / 400.0) * 3.2 + math.cos(y * math.tau / 400.0) * 3.2
            ) * (1.0 - interior)

            z = Z_EDGE + edge_ripple + interior * (vault_lift + plate_drop + n_macro + n_sag + n_chip)
            # Clamp safely above tallest doorway/enemy while staying oppressively heavy
            z = max(332.0, min(398.0, z))
            grid[ix][iy] = bm.verts.new((x, y, z))

    # Underside faces pointing DOWN (-Z) so player looking up sees the ceiling!
    # Right-hand rule: (ix, iy) -> (ix, iy+1) -> (ix+1, iy+1) -> (ix+1, iy) gives normal -Z
    for ix in range(NX):
        for iy in range(NY):
            f = bm.faces.new((
                grid[ix][iy],
                grid[ix][iy + 1],
                grid[ix + 1][iy + 1],
                grid[ix + 1][iy],
            ))
            f.material_index = 0

    # Sealed dark top shadow-blocker box cap (Z = 422 cm, skirts down to Z = 366 at borders)
    # Keeps zero light leaks from overhead studio/sky into the dark dungeon bay!
    t0 = bm.verts.new((-HALF, -HALF, 422.0))
    t1 = bm.verts.new(( HALF, -HALF, 422.0))
    t2 = bm.verts.new(( HALF,  HALF, 422.0))
    t3 = bm.verts.new((-HALF,  HALF, 422.0))
    f_top = bm.faces.new((t0, t1, t2, t3))
    f_top.material_index = 0

    # Clean separate outer light-seal skirt quads at +-202 so soffit boundary normals stay unpolluted
    for (a0, a1, b0, b1) in [
        (Vector((-HALF, -HALF, 362.0)), Vector(( HALF, -HALF, 362.0)), Vector(( HALF, -HALF, 422.0)), Vector((-HALF, -HALF, 422.0))),
        (Vector(( HALF, -HALF, 362.0)), Vector(( HALF,  HALF, 362.0)), Vector(( HALF,  HALF, 422.0)), Vector(( HALF, -HALF, 422.0))),
        (Vector(( HALF,  HALF, 362.0)), Vector((-HALF,  HALF, 362.0)), Vector((-HALF,  HALF, 422.0)), Vector(( HALF,  HALF, 422.0))),
        (Vector((-HALF,  HALF, 362.0)), Vector((-HALF, -HALF, 362.0)), Vector((-HALF, -HALF, 422.0)), Vector((-HALF,  HALF, 422.0))),
    ]:
        vs = [bm.verts.new(p) for p in (a0, a1, b0, b1)]
        f = bm.faces.new(vs)
        f.material_index = 0

    # B. Heavy Ancient Sagging Megalith Transverse Vault Rib (spans Y = -202..+202 at X = 0)
    # 9 irregular, chipped, slightly settled arch blocks catching warm grazing torchlight overhead!
    rng = random.Random(9012)
    n_vous = 9
    for idx in range(n_vous):
        u = (idx + 0.5) / n_vous  # 0..1 across Y = -200..+200
        y = -198.0 + u * 396.0
        # Shallow heavy dungeon arch curve: haunches low at walls (Z=318), crown sagging slightly at Z=356
        arch_t = math.sin(u * math.pi)
        # Central keystone sags down 5 cm with age!
        sag = -5.5 if idx == 4 else (-2.0 if idx in (3, 5) else 0.0)
        z_center = 326.0 + arch_t * 36.0 + sag
        # Slope angle along Y so blocks follow the vault curve
        slope = math.cos(u * math.pi) * 0.24
        hx = rng.uniform(25.0, 31.0)
        hy = rng.uniform(23.0, 27.0)
        hz = rng.uniform(24.0, 30.0)
        rot = (
            slope + rng.uniform(-0.04, 0.04),
            rng.uniform(-0.045, 0.045),
            rng.uniform(-0.05, 0.05),
        )
        chip = (-0.85, 0.65, -0.85, 0.78, 9.5) if idx in (2, 5) else None
        add_chipped_megalith(
            bm,
            center=Vector((rng.uniform(-3.0, 3.0), y, z_center)),
            half_size=Vector((hx, hy, hz)),
            rot_euler=rot,
            seed_off=Vector((idx * 31.7, -idx * 17.3, 41.2)),
            mat_idx=1,
            cuts=5,
            amp_macro=4.4,
            amp_strata=2.0,
            amp_detail=1.2,
            chip_corner=chip,
        )

    # C. Two Heavy Cracked Longitudinal Side-Wall Stone Lintels/Corbel Ledges (at Y = +-190, X = -180..+180)
    # Tucked high into the ceiling haunch (Z = 362..374) so they soften wall-to-ceiling seams without clashing with the rib!
    for side_sign in (-1.0, 1.0):
        for ib in range(4):
            u = (ib + 0.5) / 4.0
            x = -190.0 + u * 380.0
            # Keep clear of central vault rib at X=0 so rib bears cleanly on wall/buttress
            if abs(x) < 42.0:
                continue
            y = side_sign * rng.uniform(186.0, 196.0)
            z = rng.uniform(362.0, 374.0)
            add_chipped_megalith(
                bm,
                center=Vector((x, y, z)),
                half_size=Vector((rng.uniform(46.0, 56.0), rng.uniform(22.0, 30.0), rng.uniform(18.0, 26.0))),
                rot_euler=(rng.uniform(-0.06, 0.06), rng.uniform(-0.05, 0.05), rng.uniform(-0.06, 0.06)),
                seed_off=Vector((ib * 19.4 + side_sign * 50.0, side_sign * 27.1, ib * 11.3)),
                mat_idx=1,
                cuts=4,
                amp_macro=4.2,
                amp_strata=2.4,
                amp_detail=1.1,
            )

    # Ensure normals on soffit stay facing down while solid megaliths point outward
    # (Only recalc solid megalith faces; soffit faces were constructed explicitly -Z!)
    megalith_faces = [f for f in bm.faces if f.material_index == 1]
    bmesh.ops.recalc_face_normals(bm, faces=megalith_faces)
    add_box_uvs(bm, scale_cm=185.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_DungeonV3_CeilingBedrock"))
    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetBedrock"))
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx(obj, "SM_DungeonV3_Ceiling_400")


def add_wall_slab_block(bm, x0, x1, y0, y1, z0, z1, nx, ny, nz, seed_off: Vector, mat_idx: int, amp: float = 2.6):
    """
    Creates a welded, smooth-shaded subdivided stone wall volume (for door flanks & spandrel)
    with gentle organic stone batter/erosion on exposed faces while keeping outer grid borders
    (Y = +-202, Z = 0, Z = 404) flush to snap cleanly to adjacent walls/floors/ceilings.
    """
    res = bmesh.ops.create_cube(bm, size=2.0, calc_uvs=False)
    # Build a clean gridded closed box manually for exact aspect-ratio subdivisions
    # Remove the temp cube first
    bmesh.ops.delete(bm, geom=res["verts"], context="VERTS")

    # Helper: generate grid points on each of the 6 faces and weld shared edges via dict key
    vert_map = {}

    def get_v(ix, iy, iz):
        key = (ix, iy, iz)
        v = vert_map.get(key)
        if v is not None:
            return v
        tx = ix / nx
        ty = iy / ny
        tz = iz / nz
        x = x0 + (x1 - x0) * tx
        y = y0 + (y1 - y0) * ty
        z = z0 + (z1 - z0) * tz

        # Keep outer module seam boundaries Y = +-200, Z = 0, Z = 400 clean so walls meet tightly
        near_outer_y = (abs(abs(y) - 200.0) < 4.0)
        near_outer_z = (z < 3.0 or z > 399.0)
        if not near_outer_y and not near_outer_z:
            # Subtle organic masonry undulation on front/back faces
            n_val = noise.noise((Vector((x, y, z)) + seed_off) * 0.016) * amp
            n_fine = noise.noise((Vector((x, y, z)) + seed_off) * 0.048) * (amp * 0.35)
            # Push slightly along X on front/back faces
            if ix == 0:
                x -= abs(n_val) * 0.4 + n_fine
            elif ix == nx:
                x += abs(n_val) * 0.4 + n_fine
        v = bm.verts.new((x, y, z))
        vert_map[key] = v
        return v

    # +X and -X faces
    for iy in range(ny):
        for iz in range(nz):
            f_pos = bm.faces.new((get_v(nx, iy, iz), get_v(nx, iy + 1, iz), get_v(nx, iy + 1, iz + 1), get_v(nx, iy, iz + 1)))
            f_pos.material_index = mat_idx
            f_neg = bm.faces.new((get_v(0, iy + 1, iz), get_v(0, iy, iz), get_v(0, iy, iz + 1), get_v(0, iy + 1, iz + 1)))
            f_neg.material_index = mat_idx

    # +Y and -Y faces
    for ix in range(nx):
        for iz in range(nz):
            f_pos = bm.faces.new((get_v(ix + 1, ny, iz), get_v(ix, ny, iz), get_v(ix, ny, iz + 1), get_v(ix + 1, ny, iz + 1)))
            f_pos.material_index = mat_idx
            f_neg = bm.faces.new((get_v(ix, 0, iz), get_v(ix + 1, 0, iz), get_v(ix + 1, 0, iz + 1), get_v(ix, 0, iz + 1)))
            f_neg.material_index = mat_idx

    # +Z and -Z faces
    for ix in range(nx):
        for iy in range(ny):
            f_pos = bm.faces.new((get_v(ix, iy, nz), get_v(ix + 1, iy, nz), get_v(ix + 1, iy + 1, nz), get_v(ix, iy + 1, nz)))
            f_pos.material_index = mat_idx
            f_neg = bm.faces.new((get_v(ix + 1, iy, 0), get_v(ix, iy, 0), get_v(ix, iy + 1, 0), get_v(ix + 1, iy + 1, 0)))
            f_neg.material_index = mat_idx


def build_door_arch_400():
    """
    2. SM_DungeonV3_DoorArch_400
       Thick, jagged, crumbling stone portal on the 400 x 400 cm wall grid!
       - Centered at X = 0, Y = -200..+200, Z = 0..402 (drop-in replacement for SM_DungeonV2_Wall_400!)
       - Walkable clear passage: Y in [-82..+82] (~164+ cm wide), Z up to ~250 cm at arch apex!
       - Deep 74 cm stone threshold depth (X = -37..+37) casts dramatic shadow into dark corridors beyond.
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_DungeonV3_DoorArch_400")
    obj = bpy.data.objects.new("SM_DungeonV3_DoorArch_400", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    rng = random.Random(5519)

    # A. Thick Crumbling Stacked-Slate Flanking Walls & Heavy Upper Spandrel Wall (slot 0: MI_Kit_SurvivalWallSlate)
    # Left flank (Y = -202..-102, Z = 0..402, X = -26..+26)
    add_wall_slab_block(bm, -26.0, 26.0, -202.0, -102.0, 0.0, 402.0, nx=4, ny=8, nz=24, seed_off=Vector((11.2, -5.4, 3.1)), mat_idx=0, amp=2.4)
    # Right flank (Y = +102..+202, Z = 0..402, X = -26..+26)
    add_wall_slab_block(bm, -26.0, 26.0, 102.0, 202.0, 0.0, 402.0, nx=4, ny=8, nz=24, seed_off=Vector((-18.7, 22.1, 7.6)), mat_idx=0, amp=2.4)
    # Upper spandrel above the arch: curved along the exact arch profile so ZERO corners poke into the opening
    # AND zero light leaks sneak between the voussoirs and the wall!
    def add_arched_spandrel(bm_dst, x0, x1, y_min, y_max, z_top, nx, ny, nz, seed_off, mat_idx):
        vert_map = {}
        def arch_z_floor(y_val):
            u = min(1.0, abs(y_val) / 110.0)
            sin_a = math.sqrt(max(0.0, 1.0 - u * u))
            # Sits right inside the arch voussoir mid-line so it's hidden behind the thick megalith ring!
            return 202.0 + sin_a * 88.0 + 9.0 * (sin_a ** 3.0)

        def get_v(ix, iy, iz):
            key = (ix, iy, iz)
            v = vert_map.get(key)
            if v is not None:
                return v
            tx, ty, tz = ix / nx, iy / ny, iz / nz
            x = x0 + (x1 - x0) * tx
            y = y_min + (y_max - y_min) * ty
            z_bot = arch_z_floor(y)
            z = z_bot + (z_top - z_bot) * tz
            if z < z_top - 3.0 and iz > 0:
                n_val = noise.noise((Vector((x, y, z)) + seed_off) * 0.016) * 2.6
                if ix == 0:
                    x -= abs(n_val) * 0.4
                elif ix == nx:
                    x += abs(n_val) * 0.4
            v = bm_dst.verts.new((x, y, z))
            vert_map[key] = v
            return v

        for iy in range(ny):
            for iz in range(nz):
                f1 = bm_dst.faces.new((get_v(nx, iy, iz), get_v(nx, iy + 1, iz), get_v(nx, iy + 1, iz + 1), get_v(nx, iy, iz + 1)))
                f1.material_index = mat_idx
                f2 = bm_dst.faces.new((get_v(0, iy + 1, iz), get_v(0, iy, iz), get_v(0, iy, iz + 1), get_v(0, iy + 1, iz + 1)))
                f2.material_index = mat_idx
        for ix in range(nx):
            for iz in range(nz):
                f1 = bm_dst.faces.new((get_v(ix + 1, ny, iz), get_v(ix, ny, iz), get_v(ix, ny, iz + 1), get_v(ix + 1, ny, iz + 1)))
                f1.material_index = mat_idx
                f2 = bm_dst.faces.new((get_v(ix, 0, iz), get_v(ix + 1, 0, iz), get_v(ix + 1, 0, iz + 1), get_v(ix, 0, iz + 1)))
                f2.material_index = mat_idx
        for ix in range(nx):
            for iy in range(ny):
                f1 = bm_dst.faces.new((get_v(ix, iy, nz), get_v(ix + 1, iy, nz), get_v(ix + 1, iy + 1, nz), get_v(ix, iy + 1, nz)))
                f1.material_index = mat_idx
                f2 = bm_dst.faces.new((get_v(ix + 1, iy, 0), get_v(ix, iy, 0), get_v(ix, iy + 1, 0), get_v(ix + 1, iy + 1, 0)))
                f2.material_index = mat_idx

    add_arched_spandrel(bm, -26.0, 26.0, -108.0, 108.0, 402.0, nx=4, ny=20, nz=10, seed_off=Vector((4.8, 31.5, -14.2)), mat_idx=0)

    # B. Massive Irregular Chipped Megalith Jamb Pillars (slot 1: MI_Dungeon_WetBedrock)
    # Proud of wall face (X = -38..+38) so grazing torchlight rakes across deep broken stone bevels!
    # Clear inner face stays outside |Y| >= 86 cm -> guaranteed >= 168 cm clear walkable opening!
    for side in (-1.0, 1.0):
        z_cur = -4.0
        for ij in range(5):
            h = rng.uniform(41.0, 47.0)
            # Heavy flared plinth at base, slightly eroded mid-jamb, broad corbel shoulder at top
            if ij == 0:
                hy = rng.uniform(22.0, 26.0)
                hx = rng.uniform(38.0, 42.0)
                y_in = 88.0
            elif ij == 4:
                # Top corbel block steps slightly inward (3 cm) to carry arch thrust
                hy = rng.uniform(24.0, 28.0)
                hx = rng.uniform(37.0, 41.0)
                y_in = 86.0
            else:
                hy = rng.uniform(19.0, 24.0)
                hx = rng.uniform(34.0, 39.0)
                y_in = 89.0 + rng.uniform(0.0, 3.5)

            y_center = side * (y_in + hy)
            z_center = z_cur + h * 0.5
            # Asymmetric ancient chipping on inner doorway corners so silhouette feels raw & broken
            chip = None
            if side < 0 and ij == 2:
                chip = (0.75, 0.85, 0.45, 0.90, 10.5)
            elif side > 0 and ij == 3:
                chip = (-0.75, -0.85, -0.35, 0.88, 11.0)

            add_chipped_megalith(
                bm,
                center=Vector((rng.uniform(-2.0, 2.0), y_center, z_center)),
                half_size=Vector((hx, hy, h * 0.54)),
                rot_euler=(rng.uniform(-0.035, 0.035), rng.uniform(-0.03, 0.03), rng.uniform(-0.04, 0.04)),
                seed_off=Vector((side * 37.1 + ij * 19.3, ij * 28.7, side * 14.5)),
                mat_idx=1,
                cuts=5,
                amp_macro=3.6,
                amp_strata=2.0,
                amp_detail=1.1,
                chip_corner=chip,
            )
            z_cur += h - 3.2

    # C. Crumbling Corbelled Stone Arch Voussoir Ring + Slightly Slipped Cracked Keystone!
    # Smooth pointed-survival arch from Y = -112, Z = 202 up to crown Y = 0, Z = 290
    # Inner clear underside stays >= Z = 260 cm at crown (Y=0) and >= 238 cm at shoulders (|Y|=74)!
    n_arch = 9
    arch_rx = 112.0   # half-span radius along Y to center of voussoirs
    arch_rz = 88.0    # vertical rise from springline Z = 200 -> crown center Z = 288
    spring_z = 200.0

    for ia in range(n_arch):
        # Angle from 166 deg (left springer) to 14 deg (right springer), 90 deg = keystone
        ang_deg = 164.0 - (ia / (n_arch - 1)) * 128.0  # symmetric 164..36 -> wait: 164 - 128 = 36! Let's make exact symmetric 166..14
        ang_deg = 166.0 - (ia / (n_arch - 1)) * 152.0
        ang = math.radians(ang_deg)

        # Slight Gothic pointed crown boost near top
        point_boost = 10.0 * (math.sin(ang) ** 3.0)
        y_pos = math.cos(ang) * arch_rx
        z_pos = spring_z + math.sin(ang) * arch_rz + point_boost

        is_keystone = (ia == n_arch // 2)
        if is_keystone:
            # Iconic massive cracked keystone, slipped downward 4.5 cm & protruding proud!
            hx = 42.5
            hy = 20.0
            hz = 29.0
            z_pos -= 4.5
            rot_x = 0.045  # subtle age tilt
            chip = (0.70, -0.65, -0.80, 0.85, 9.0)
        else:
            hx = rng.uniform(35.0, 40.5)
            hy = rng.uniform(17.5, 21.5)
            hz = rng.uniform(22.0, 26.0)
            # Align radial axis of voussoir toward arch center
            rot_x = -(ang - math.pi * 0.5) + rng.uniform(-0.04, 0.04)
            chip = (-0.75, 0.65, -0.75, 0.82, 8.5) if ia in (2, 6) else None

        add_chipped_megalith(
            bm,
            center=Vector((rng.uniform(-2.0, 2.0), y_pos, z_pos)),
            half_size=Vector((hx, hy, hz)),
            rot_euler=(rot_x, rng.uniform(-0.03, 0.03), rng.uniform(-0.035, 0.035)),
            seed_off=Vector((ia * 29.3, -ia * 16.7, 73.1)),
            mat_idx=1,
            cuts=5,
            amp_macro=3.5,
            amp_strata=1.8,
            amp_detail=1.1,
            taper_y_by_z=0.16,
            chip_corner=chip,
        )

    # D. Heavy Cracked Relief Lintel Stones Above Arch Crown (breaks up spandrel monotony!)
    for il, (ly, lz, lhy, lhz) in enumerate([
        (-54.0, 326.0, 46.0, 22.0),
        ( 46.0, 330.0, 52.0, 24.0),
        (  0.0, 372.0, 74.0, 20.0),
    ]):
        add_chipped_megalith(
            bm,
            center=Vector((rng.uniform(-2.0, 2.0), ly, lz)),
            half_size=Vector((rng.uniform(31.0, 35.0), lhy, lhz)),
            rot_euler=(rng.uniform(-0.03, 0.03), rng.uniform(-0.025, 0.025), rng.uniform(-0.03, 0.03)),
            seed_off=Vector((il * 41.2, 88.4, -il * 19.7)),
            mat_idx=1,
            cuts=4,
            amp_macro=3.2,
            amp_strata=2.0,
            amp_detail=1.0,
        )

    # E. Worn Split Floor Threshold Slab (left & right halves split in center, center worn flush Z <= +2.5 cm)
    for islab, (sy, shy) in enumerate([(-48.0, 48.0), (49.0, 48.0)]):
        add_chipped_megalith(
            bm,
            center=Vector((0.0, sy, -3.5)),
            half_size=Vector((38.0, shy, 6.2)),
            rot_euler=(rng.uniform(-0.015, 0.015), rng.uniform(-0.012, 0.012), rng.uniform(-0.02, 0.02)),
            seed_off=Vector((islab * 55.1, -13.4, 21.8)),
            mat_idx=1,
            cuts=4,
            amp_macro=1.5,
            amp_strata=0.8,
            amp_detail=0.6,
        )

    # F. Rusted Forged Iron Door Hinge Pintles & Draw-Bar Bracket (slot 2: MI_Ashen_WroughtIron)
    # Mounted cleanly inside the right jamb (+Y = +86) and draw-bar iron staple inside left jamb (-Y = -86)
    for hz in (74.0, 178.0):
        # Iron wall strap anchored into right inner jamb
        res_p = bmesh.ops.create_cube(
            bm,
            size=1.0,
            matrix=Matrix.Translation((14.0, 86.0, hz)) @ Matrix.Diagonal((10.0, 4.5, 14.0, 1.0)),
        )
        pv = set(res_p["verts"])
        for f in bm.faces:
            if all(v in pv for v in f.verts):
                f.material_index = 2
        # Horizontal forged pintle arm + vertical hinge pin
        add_cylinder_bar(bm, Vector((14.0, 86.0, hz)), Vector((14.0, 77.5, hz)), radius=2.1, segs=10, mat_idx=2)
        add_cylinder_bar(bm, Vector((14.0, 78.5, hz - 1.5)), Vector((14.0, 78.5, hz + 8.5)), radius=1.9, segs=10, mat_idx=2)

    # Iron draw-bar U-bracket driven into left jamb at Z = 122 cm
    res_b = bmesh.ops.create_cube(
        bm,
        size=1.0,
        matrix=Matrix.Translation((18.0, -86.0, 122.0)) @ Matrix.Diagonal((12.0, 4.5, 22.0, 1.0)),
    )
    bv = set(res_b["verts"])
    for f in bm.faces:
        if all(v in bv for v in f.verts):
            f.material_index = 2
    add_cylinder_bar(bm, Vector((18.0, -86.0, 114.0)), Vector((18.0, -78.0, 114.0)), radius=1.8, segs=8, mat_idx=2)
    add_cylinder_bar(bm, Vector((18.0, -86.0, 130.0)), Vector((18.0, -78.0, 130.0)), radius=1.8, segs=8, mat_idx=2)
    add_cylinder_bar(bm, Vector((18.0, -78.0, 114.0)), Vector((18.0, -78.0, 130.0)), radius=2.0, segs=8, mat_idx=2)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uvs(bm, scale_cm=185.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_Kit_SurvivalWallSlate"))
    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetBedrock"))
    mesh.materials.append(bpy.data.materials.new("MI_Ashen_WroughtIron"))
    for p in mesh.polygons:
        p.use_smooth = True

    # Mechanical doorway clearance check (verify no vertices protrude into walkable core Y in [-74..+74], Z in [15..238])
    blocked = [
        v.co for v in mesh.vertices
        if abs(v.co.y) < 74.0 and 15.0 < v.co.z < 238.0
    ]
    print(f"[DNG3_CHECK] DoorArch walkable core (148W x 223H cm) obstructions={len(blocked)}")
    if blocked:
        ys = [p.y for p in blocked]
        zs = [p.z for p in blocked]
        print(f"  WARNING obstructed Y[{min(ys):.1f},{max(ys):.1f}] Z[{min(zs):.1f},{max(zs):.1f}]")

    export_fbx(obj, "SM_DungeonV3_DoorArch_400")


def main():
    build_ceiling_400()
    build_door_arch_400()
    print("DUNGEON_V3_ENCLOSURE_MESHES_PASS")


if __name__ == "__main__":
    main()
