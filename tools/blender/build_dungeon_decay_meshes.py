"""
Ashen Spire — Organic Visceral Dungeon Decay Meshes (Blender 5.2 Sculpted/Displaced)
====================================================================================
Builds 3 rugged, organic, non-CAD architectural decay assets (cm scale, Nanite-ready):
  1. SM_Dungeon_RockOutcrop_01.fbx  — Jagged fractured wet cave bedrock corner/seam buttress (~155x155x415 cm)
  2. SM_Dungeon_RubbleDrift_01.fbx  — Wall-base mud/earth drift studded with 24 jagged fallen masonry chunks (~350x105x58 cm)
  3. SM_Dungeon_RuinButtress_01.fbx — Ancient sagging stacked-megalith rough stone pier + rusted iron shackle ring (~105x82x405 cm)

Zero ruler-straight CAD boxes! Every rock/megalith is sculpted with multi-octave Voronoi +
strata fracture displacement so edges feel genuinely chiseled, broken, and centuries old.
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector, Matrix, Euler, noise
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

OUT_DIR = os.path.join(_REPO, "ArtSource", "Exports", "KitV1")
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
    print(f"[DECAY_MESH] Exported {path} verts={len(obj.data.vertices)} tris={len(obj.data.polygons)}")


def add_box_uvs(bm, scale_cm=160.0):
    uv_layer = bm.loops.layers.uv.verify()
    for f in bm.faces:
        n = f.normal
        ax, ay, az = abs(n.x), abs(n.y), abs(n.z)
        for loop in f.loops:
            co = loop.vert.co
            if az >= ax and az >= ay:
                loop[uv_layer].uv = (co.x / scale_cm, co.y / scale_cm)
            elif ax >= ay:
                loop[uv_layer].uv = (co.y / scale_cm, co.z / scale_cm)
            else:
                loop[uv_layer].uv = (co.x / scale_cm, co.z / scale_cm)


def rock_fracture_offset(p: Vector, seed_off: Vector, amp_macro: float, amp_strata: float, amp_detail: float) -> float:
    """Combines angular Voronoi fracture ridges + horizontal sedimentary cliff ledges + fine rock crags."""
    q = p + seed_off
    # Angular Voronoi cliff facets (F2 - F1 ridged look)
    dists, _ = noise.voronoi(q * 0.014, distance_metric="DISTANCE")
    ridge = (dists[1] - dists[0]) if len(dists) >= 2 else 0.5
    # Broad crag shape
    n1 = noise.noise(q * 0.0085)
    # Horizontal rock strata shelves (higher Z frequency)
    n_strata = noise.noise(Vector((q.x * 0.009, q.y * 0.009, q.z * 0.036)))
    # Sharp chipped edge breakup
    n_det = noise.noise(q * 0.042)
    return n1 * amp_macro + (ridge - 0.35) * amp_macro * 0.9 + n_strata * amp_strata + n_det * amp_detail


def build_rock_outcrop():
    """1. Jagged Wet Cavern Bedrock Corner/Seam Outcrop (~155 x 155 x 415 cm, Z = -12..415)."""
    reset_scene()
    mesh = bpy.data.meshes.new("SM_Dungeon_RockOutcrop_01")
    obj = bpy.data.objects.new("SM_Dungeon_RockOutcrop_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    # Sculpted jagged tapered rock column made from subdivided icosphere/cylinder massing
    bmesh.ops.create_grid(bm, x_segments=1, y_segments=1, size=1.0)
    bm.clear()

    # Build a dense 36x48 cylindrical rock shaft (flared broader at base, craggy jagged ledges up to Z=412)
    n_ring = 36
    n_z = 48
    seed_off = Vector((17.3, -42.1, 8.9))
    rings = []
    for iz in range(n_z + 1):
        t = iz / n_z
        z = -12.0 + t * 424.0
        # Wider craggy foot at floor, slight inward waist mid-height, overhanging rock brow near ceiling
        base_r = 76.0 * (1.22 - 0.34 * math.sin(t * math.pi) + 0.14 * (t ** 2))
        ring = []
        for ir in range(n_ring):
            ang = (ir / n_ring) * math.tau
            # Slight angular square-ish rock massing so it locks naturally into 90-deg dungeon corners
            sq_mod = 1.0 + 0.14 * math.cos(4.0 * ang)
            raw_x = math.cos(ang) * base_r * sq_mod
            raw_y = math.sin(ang) * base_r * sq_mod
            disp = rock_fracture_offset(Vector((raw_x, raw_y, z)), seed_off, 26.0, 12.0, 4.5)
            r = max(26.0, base_r * sq_mod + disp)
            ring.append(bm.verts.new((math.cos(ang) * r, math.sin(ang) * r, z)))
        rings.append(ring)

    for iz in range(n_z):
        for ir in range(n_ring):
            ir2 = (ir + 1) % n_ring
            bm.faces.new((rings[iz][ir], rings[iz][ir2], rings[iz + 1][ir2], rings[iz + 1][ir]))

    # Cap top & bottom
    bm.faces.new(list(reversed(rings[0])))
    bm.faces.new(rings[-1])

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uvs(bm, scale_cm=190.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mat = bpy.data.materials.new("MI_Dungeon_WetBedrock")
    mesh.materials.append(mat)
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx(obj, "SM_Dungeon_RockOutcrop_01")


def create_fractured_stone_chunk(bm, center: Vector, size: Vector, rot_euler: tuple, seed_off: Vector, mat_idx: int):
    """Adds one angular, fractured fallen masonry stone chunk into bm."""
    res = bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.0)
    verts = res["verts"]
    rot_m = Euler(rot_euler, "XYZ").to_matrix()
    for v in verts:
        p = Vector((v.co.x * size.x, v.co.y * size.y, v.co.z * size.z))
        # Flatten slightly along stone cleavage planes + Voronoi fracture chips
        dists, _ = noise.voronoi((p + seed_off) * 0.045, distance_metric="DISTANCE")
        chip = (dists[1] - dists[0] - 0.35) * 0.38 if len(dists) >= 2 else 0.0
        n = noise.noise((p + seed_off) * 0.065) * 0.24
        scale_f = max(0.55, 1.0 + chip + n)
        p_rot = rot_m @ (p * scale_f)
        v.co = p_rot + center
    # Tag faces with mat_idx
    vset = set(verts)
    for f in bm.faces:
        if all(v in vset for v in f.verts):
            f.material_index = mat_idx


def build_rubble_drift():
    """
    2. Wall-Base Mud/Earth Drift + 24 Fallen Broken Stone Chunks (~350 W x 105 D x 58 H cm)
       Hugs X = -8..105 cm, Y = -175..+175 cm, Z = -6..58 cm -> destroys spotless 90-deg wall-floor lines!
       Material slots: [0] MI_Dungeon_WetMud (earth mound), [1] MI_Dungeon_WetBedrock (fallen broken stones)
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_Dungeon_RubbleDrift_01")
    obj = bpy.data.objects.new("SM_Dungeon_RubbleDrift_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()

    # Sloped organic mud/rubble earth mound banked against the wall (X = -8..102, Y = -176..+176)
    NX, NY = 18, 36
    grid = [[None] * (NY + 1) for _ in range(NX + 1)]
    seed_m = Vector((51.2, 13.7, -9.4))
    for ix in range(NX + 1):
        tx = ix / NX  # 0 at wall (X=-6), 1 at outer floor fade (X=102)
        x = -6.0 + tx * 108.0
        for iy in range(NY + 1):
            ty = iy / NY
            y = -176.0 + ty * 352.0
            # Taper smoothly down to Z = -4 at outer X edge & Y ends so it merges invisibly into flagstones!
            edge_y = math.sin(ty * math.pi) ** 0.55
            slope_x = max(0.0, 1.0 - tx) ** 1.45
            n = (noise.noise(Vector((x * 0.018, y * 0.014, 0.0)) + seed_m) + 0.5)
            h = (44.0 * slope_x * edge_y * (0.55 + 0.65 * n)) - 4.0
            if ix == NX or iy == 0 or iy == NY:
                h = -4.0
            grid[ix][iy] = bm.verts.new((x, y, h))

    for ix in range(NX):
        for iy in range(NY):
            f = bm.faces.new((grid[ix][iy], grid[ix + 1][iy], grid[ix + 1][iy + 1], grid[ix][iy + 1]))
            f.material_index = 0

    # Scatter 24 angular broken stone slabs & rubble chunks nestled naturally into the mound & spilling onto floor
    rng = random.Random(4201)
    for i in range(24):
        y = rng.uniform(-155.0, 155.0)
        # Cluster heavier chunks near wall base (X=8..55), smaller broken shards spilling out to X=95
        if i < 14:
            x = rng.uniform(10.0, 52.0)
            sx = rng.uniform(12.0, 26.0)
            sy = rng.uniform(14.0, 30.0)
            sz = rng.uniform(9.0, 20.0)
            z = max(2.0, 26.0 * (1.0 - x / 105.0)) + sz * 0.25
        else:
            x = rng.uniform(48.0, 98.0)
            sx = rng.uniform(6.5, 14.5)
            sy = rng.uniform(7.5, 16.0)
            sz = rng.uniform(4.5, 9.5)
            z = sz * 0.38
        rot = (rng.uniform(-0.45, 0.45), rng.uniform(-0.45, 0.45), rng.uniform(0.0, math.tau))
        soff = Vector((rng.uniform(-50, 50), rng.uniform(-50, 50), rng.uniform(-50, 50)))
        create_fractured_stone_chunk(bm, Vector((x, y, z)), Vector((sx, sy, sz)), rot, soff, mat_idx=1)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uvs(bm, scale_cm=150.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetMud"))
    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetBedrock"))
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx(obj, "SM_Dungeon_RubbleDrift_01")


def build_ruin_buttress():
    """
    3. Ancient Crumbling Stacked-Megalith Stone Buttress + Rusted Iron Shackle Ring (~105 x 82 x 405 cm)
       9 massive irregular, chipped, slightly tilted megalith blocks stacked from Z=-6..406 cm
       so wall-to-wall seams read as ancient sagging dungeon stonework instead of milled pillars!
       Slots: [0] MI_Dungeon_WetBedrock (chipped megalith blocks), [1] MI_Ashen_WroughtIron (iron ring & bracket)
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_Dungeon_RuinButtress_01")
    obj = bpy.data.objects.new("SM_Dungeon_RuinButtress_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    rng = random.Random(7731)

    z_cur = -6.0
    for idx in range(9):
        h = rng.uniform(40.0, 52.0)
        # Broader heavy footing blocks at base, slightly narrower eroded blocks near middle, heavy lintel top
        w_scale = 1.24 if idx < 2 else (1.06 if idx >= 7 else rng.uniform(0.88, 1.02))
        sx = 44.0 * w_scale * rng.uniform(0.92, 1.08)
        sy = 46.0 * w_scale * rng.uniform(0.92, 1.08)
        sz = h * 0.54
        # Subdivided box sculpted with Voronoi edge chipping & organic stone wear (NO razor CAD edges!)
        res = bmesh.ops.create_cube(bm, size=2.0)
        b_verts = res["verts"]
        b_edges = list({e for v in b_verts for e in v.link_edges})
        sub = bmesh.ops.subdivide_edges(bm, edges=b_edges, cuts=5, use_grid_fill=True)
        all_v = set(b_verts)
        for elem in sub["geom"]:
            if isinstance(elem, bmesh.types.BMVert):
                all_v.add(elem)

        all_v = {v for v in all_v if v.is_valid}
        rot_m = Euler((rng.uniform(-0.04, 0.04), rng.uniform(-0.04, 0.04), rng.uniform(-0.07, 0.07)), "XYZ").to_matrix()
        off_xy = Vector((rng.uniform(-3.0, 4.0), rng.uniform(-3.5, 3.5), z_cur + h * 0.5))
        soff = Vector((idx * 23.7, -idx * 14.3, idx * 9.1))

        for v in all_v:
            # Soft rounded chamfer on cube corners + Voronoi edge chips
            p = Vector((v.co.x * sx, v.co.y * sy, v.co.z * sz))
            corner_dist = max(abs(v.co.x), abs(v.co.y), abs(v.co.z))
            edge_wear = 1.0 - 0.14 * (abs(v.co.x) * abs(v.co.y) + abs(v.co.y) * abs(v.co.z) + abs(v.co.x) * abs(v.co.z)) / 3.0
            disp = rock_fracture_offset(p, soff, 5.2, 2.5, 1.4)
            p_sc = p * edge_wear + p.normalized() * disp
            v.co = (rot_m @ p_sc) + off_xy

        for f in bm.faces:
            if all(v in all_v for v in f.verts):
                f.material_index = 0
        z_cur += h - 3.5

    # Bolted forged iron mounting plate + hanging iron shackle ring at Z = 165 cm (gritty dungeon detail!)
    res_p = bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation((42.0, 0.0, 165.0)) @ Matrix.Diagonal((5.0, 16.0, 16.0, 1.0)))
    pv = set(res_p["verts"])
    for f in bm.faces:
        if all(v in pv for v in f.verts):
            f.material_index = 1

    # Hanging iron ring (torus built from 16 ring segments x 8 tube segments)
    ring_r, tube_r = 9.5, 1.8
    ring_center = Vector((47.5, 0.0, 156.0))
    n_maj, n_min = 16, 8
    t_rings = []
    for i in range(n_maj):
        a = (i / n_maj) * math.tau
        cy = math.cos(a) * ring_r
        cz = math.sin(a) * ring_r
        rad_dir = Vector((0.0, math.cos(a), math.sin(a)))
        x_dir = Vector((1.0, 0.0, 0.0))
        sub_r = []
        for j in range(n_min):
            b = (j / n_min) * math.tau
            pt = ring_center + Vector((0.0, cy, cz)) + rad_dir * (math.cos(b) * tube_r) + x_dir * (math.sin(b) * tube_r)
            sub_r.append(bm.verts.new(pt))
        t_rings.append(sub_r)
    for i in range(n_maj):
        i2 = (i + 1) % n_maj
        for j in range(n_min):
            j2 = (j + 1) % n_min
            f = bm.faces.new((t_rings[i][j], t_rings[i2][j], t_rings[i2][j2], t_rings[i][j2]))
            f.material_index = 1

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uvs(bm, scale_cm=160.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetBedrock"))
    mesh.materials.append(bpy.data.materials.new("MI_Ashen_WroughtIron"))
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx(obj, "SM_Dungeon_RuinButtress_01")


def build_floor_rubble_scatter():
    """
    4. Open-Floor Loose Fallen Masonry & Broken Stone Scatter Cluster (~190 x 165 x 18 cm)
       Low-profile scattered angular rubble chunks & pebbles meant for the OPEN DUNGEON FLOOR
       (not wall-hugging skirts!) so fallen debris breaks up the open walkway naturally.
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_Dungeon_FloorRubble_01")
    obj = bpy.data.objects.new("SM_Dungeon_FloorRubble_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    rng = random.Random(5519)
    # 16 scattered broken stone blocks & smaller fractured shards across a loose 180x150cm footprint
    for i in range(16):
        rad = rng.uniform(0.0, 88.0) ** 0.85 * 2.2
        ang = rng.uniform(0.0, math.tau)
        x = math.cos(ang) * rad
        y = math.sin(ang) * rad
        if i < 4:
            # Medium fallen broken masonry chunks (ankle-height ~10-16cm)
            sx, sy, sz = rng.uniform(11.0, 20.0), rng.uniform(9.0, 17.0), rng.uniform(6.0, 11.0)
        elif i < 10:
            # Smaller broken shards
            sx, sy, sz = rng.uniform(6.0, 12.0), rng.uniform(5.0, 11.0), rng.uniform(3.5, 6.5)
        else:
            # Flat fractured flagstone splinters & gravel chunks
            sx, sy, sz = rng.uniform(4.0, 8.5), rng.uniform(4.0, 8.5), rng.uniform(2.0, 4.0)
        z = sz * 0.35 - 1.2  # Embed bottom cleanly into uneven floor displacement
        rot = (rng.uniform(-0.35, 0.35), rng.uniform(-0.35, 0.35), rng.uniform(0.0, math.tau))
        soff = Vector((rng.uniform(-40, 40), rng.uniform(-40, 40), rng.uniform(-40, 40)))
        create_fractured_stone_chunk(bm, Vector((x, y, z)), Vector((sx, sy, sz)), rot, soff, mat_idx=0)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uvs(bm, scale_cm=140.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetBedrock"))
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx(obj, "SM_Dungeon_FloorRubble_01")


def build_broken_slab_cluster():
    """
    5. Heaved / Shattered Tilted Dungeon Floor Slabs (~145 x 125 x 14 cm)
       3 chipped, fractured, tilted stone flagstones jutting slightly out of the muddy floor
       plus small broken stone splinters -> instantly kills "neat flat tile floor" feel!
    """
    reset_scene()
    mesh = bpy.data.meshes.new("SM_Dungeon_BrokenSlab_01")
    obj = bpy.data.objects.new("SM_Dungeon_BrokenSlab_01", mesh)
    bpy.context.collection.objects.link(obj)

    bm = bmesh.new()
    rng = random.Random(8842)
    slab_specs = [
        (Vector((-26.0, -14.0, 1.5)), Vector((38.0, 28.0, 6.5)), (0.09, -0.11, 0.22)),
        (Vector(( 32.0,  18.0, 1.2)), Vector((32.0, 24.0, 6.0)), (-0.12, 0.08, -0.35)),
        (Vector((-8.0,   38.0, 0.8)), Vector((24.0, 18.0, 5.5)), (0.07, 0.13, 0.78)),
    ]
    for idx, (ctr, sz, rot) in enumerate(slab_specs):
        soff = Vector((idx * 31.1, -idx * 19.7, idx * 12.3))
        create_fractured_stone_chunk(bm, ctr, sz, rot, soff, mat_idx=0)

    # 8 small chipped splinters scattered around the cracked slabs
    for i in range(8):
        x = rng.uniform(-62.0, 62.0)
        y = rng.uniform(-52.0, 52.0)
        sx, sy, sz = rng.uniform(4.5, 9.5), rng.uniform(4.0, 8.5), rng.uniform(2.2, 4.5)
        create_fractured_stone_chunk(bm, Vector((x, y, sz * 0.3 - 0.8)), Vector((sx, sy, sz)),
                                     (rng.uniform(-0.3, 0.3), rng.uniform(-0.3, 0.3), rng.uniform(0, math.tau)),
                                     Vector((i * 11.3, i * 7.7, -i * 5.2)), mat_idx=0)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    add_box_uvs(bm, scale_cm=150.0)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.materials.append(bpy.data.materials.new("MI_Dungeon_WetBedrock"))
    for p in mesh.polygons:
        p.use_smooth = True

    export_fbx(obj, "SM_Dungeon_BrokenSlab_01")


if __name__ == "__main__":
    build_rock_outcrop()
    build_rubble_drift()
    build_ruin_buttress()
    build_floor_rubble_scatter()
    build_broken_slab_cluster()
    print("DUNGEON_DECAY_MESHES_PASS")
