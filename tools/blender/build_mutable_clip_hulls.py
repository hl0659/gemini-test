"""
Ashen Spire — Build Watertight Closed Clip Hulls for UE 5.9 Mutable ClipWithMesh
--------------------------------------------------------------------------------
Generates guaranteed-closed, zero-hole, watertight manifold meshes in exact
1:1 cm space matching 6'4" John (MHC_JohnAshenSpire_Body.fbx):
  - SM_ClipHull_Chest.fbx      (torso below collar + upperarm/elbow/forearm -> zero arm/chest poke-through!)
  - SM_ClipHull_Pants.fbx      (pelvis + thighs + calves -> zero leg poke-through!)
  - SM_ClipHull_Boots.fbx      (feet + toes + ankles + lower calf -> clips BaseSkin toes AND LowerLegs trouser tuck!)
  - SM_ClipHull_Gloves.fbx     (hands + fingers + wrists -> zero hand/wrist poke-through!)
  - SM_ClipHull_1PBodyMask.fbx      (head + neck + clavicle + torso + pelvis + legs + feet -> clips everything off Arms1P except arms/sleeves/hands!)
  - SM_ClipHull_1PUpperBodyMask.fbx (head + neck + collar + throat V-notch + clavicles + shoulders + arms/sleeves/hands -> clips upper body & arms off Body1P!)
"""
import os
import sys
import bpy
import bmesh
from mathutils import Vector
from mathutils.bvhtree import BVHTree
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

BODY_FBX     = os.path.join(_REPO, "ArtSource", "Characters", "JohnAshenSpire", "MHC_JohnAshenSpire_Body.fbx")
GAMBESON_FBX = os.path.join(_REPO, "ArtSource", "Meshy", "starter_gambeson_v1", "SKM_Gear_Meshy_Gambeson_John.fbx")
GLOVES_FBX   = os.path.join(_REPO, "ArtSource", "Gear", "Starter", "SKM_Gear_Starter_Gloves_John.fbx")
TROUSERS_FBX = os.path.join(_REPO, "ArtSource", "Gear", "Starter", "SKM_Gear_Starter_Trousers_John.fbx")
BOOTS_FBX    = os.path.join(_REPO, "ArtSource", "Gear", "Starter", "SKM_Gear_Starter_Boots_John.fbx")
BELT_FBX     = os.path.join(_REPO, "ArtSource", "Gear", "SKM_Gear_StarterBelt_John.fbx")
OUT_DIR      = os.path.join(_REPO, "ArtSource", "Mutable", "ClipHulls")
os.makedirs(OUT_DIR, exist_ok=True)


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def bone_world_pos(arm_obj, bone_name):
    b = arm_obj.data.bones.get(bone_name)
    if not b:
        return None
    return arm_obj.matrix_world @ b.head_local


def build_watertight_hull_from_verts(name, points_cm, voxel_cm=1.6, inflate_cm=2.0):
    """Build a single 100% closed watertight manifold in cm space around points_cm using Voxel Remesh."""
    # Create point-cloud metamesh via small icospheres at sampled points, then voxel-remesh!
    # Wait: even cleaner and faster — build a mesh of spheres (1 per ~4th vert) or copy source faces!
    pass


def build_1p_body_mask_hull(name, arm_obj, arm_inv):
    """
    Build a clean, ultra-lightweight, 100% watertight solid stepped prism in John's 1:1 cm space that
    encloses Head + Neck + Collar + Torso + Skirt + Pelvis + Legs + Feet (including bulky chest armor)
    while leaving A-pose upper-arm sleeves below deltoid, forearms, wrists, and hands 100% outside.
    """
    ua_l_m = bone_world_pos(arm_obj, "upperarm_l")
    ua_r_m = bone_world_pos(arm_obj, "upperarm_r")
    if ua_l_m is None or ua_r_m is None:
        raise RuntimeError("SM_ClipHull_1PBodyMask: missing required upperarm_l/upperarm_r bone on John armature")
    ua_l_cm = arm_inv @ ua_l_m
    ua_r_cm = arm_inv @ ua_r_m
    shoulder_x_cm = 0.5 * (abs(ua_l_cm.x) + abs(ua_r_cm.x))
    shoulder_z_cm = 0.5 * (ua_l_cm.z + ua_r_cm.z)

    # Cut cleanly ~7.5 cm lateral of the shoulder joint (upper deltoid) so even coarse Gambeson triangles straddling
    # the cut plane stay outside |x| >= 25 cm (zero floating shoulder-cap hooks), while leaving elbows (|x| ~ 42 cm),
    # forearms, wrists, gauntlets, and hands 100% untouched.
    x_upper = shoulder_x_cm + 7.5   # ~31.2 cm half-width across deltoid/head/collar
    x_lower = 31.5                  # ~31.5 cm half-width for chest/skirt/pelvis/legs
    y_half  = 34.0                  # +/-34 cm front/back swallows any bulky gambeson/breastplate/collar/feet
    z_bot   = -15.0                 # below soles
    z_armpit = shoulder_z_cm - 18.0 # ~130 cm, cleanly below armpit seam
    z_sh_lo  = shoulder_z_cm - 10.0 # ~138 cm, smooth bevel up to shoulder cut width
    z_top    = 215.0                # well above 6'4" head + any raised collar/hood

    rings = [
        (z_bot,    x_lower, y_half),
        (z_armpit, x_lower, y_half),
        (z_sh_lo,  x_upper, y_half),
        (z_top,    x_upper, y_half),
    ]

    bm = bmesh.new()
    ring_verts = []
    for z, hx, hy in rings:
        v0 = bm.verts.new(Vector((-hx, -hy, z)))
        v1 = bm.verts.new(Vector((+hx, -hy, z)))
        v2 = bm.verts.new(Vector((+hx, +hy, z)))
        v3 = bm.verts.new(Vector((-hx, +hy, z)))
        ring_verts.append((v0, v1, v2, v3))

    # Bottom cap (outward normal -Z)
    bm.faces.new((ring_verts[0][0], ring_verts[0][3], ring_verts[0][2], ring_verts[0][1]))
    # Side walls
    for r in range(len(ring_verts) - 1):
        a = ring_verts[r]
        b = ring_verts[r + 1]
        for i in range(4):
            j = (i + 1) % 4
            bm.faces.new((a[i], a[j], b[j], b[i]))
    # Top cap (outward normal +Z)
    bm.faces.new((ring_verts[-1][0], ring_verts[-1][1], ring_verts[-1][2], ring_verts[-1][3]))

    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))

    open_edges = sum(1 for e in bm.edges if len(e.link_faces) != 2)
    tri_count = len(bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    print(
        f"CLIP_HULL {name}: tris={tri_count} non_manifold_edges={open_edges} "
        f"x_upper=+/-{x_upper:.1f} x_lower=+/-{x_lower:.1f} y=+/-{y_half:.1f} z=[{z_bot:.1f}, {z_top:.1f}]cm",
        flush=True,
    )
    return obj


def build_1p_upper_body_mask_hull(name, arm_obj, arm_inv):
    """
    Build a 100% watertight solid inverted-U arch in John's 1:1 cm space for Mutable's local-1P
    "Body1P" component. Clips:
      - Head + neck + raised Gambeson collar + BaseSkin throat V-notch + clavicles + shoulders (Z >= Z_cut)
      - Both full arm/sleeve/hand chains in A-pose (tapered lateral slabs down to Z = 76 cm)
    While keeping 100% of the solid front/lower chest, waist belt, gambeson skirt, trousers, legs,
    boots, and feet cleanly outside the hull (zero HideBoneByName shoulder spikes, zero hollow collar).
    """
    neck_m = bone_world_pos(arm_obj, "neck_01")
    ua_l_m = bone_world_pos(arm_obj, "upperarm_l")
    ua_r_m = bone_world_pos(arm_obj, "upperarm_r")
    if neck_m is None or ua_l_m is None or ua_r_m is None:
        raise RuntimeError("SM_ClipHull_1PUpperBodyMask: missing required neck_01/upperarm_l/upperarm_r bones on John armature")

    neck_cm = arm_inv @ neck_m
    # BaseSkin throat V-notch in SM_ClipHull_Chest starts at neck_z - 11.5 cm (~149.0 cm), and coarse
    # Meshy Gambeson collar triangles in UE's imported SKM span up to ~14 cm vertically. Cut at
    # neck_z - 22.5 cm (~138.0 cm) so 100% of exposed throat skin AND 100% of raised collar vertices
    # (Z > 153.5 cm) are culled cleanly on both BaseBody and Meshy Gambeson in UE 5.9 Mutable.
    z_cut = neck_cm.z - 22.5   # ~138.0 cm
    z_arm_bot = 76.0           # well below A-pose fingertips (~94 cm) and above knees/calves
    z_top = 215.0              # well above 6'4" head + any raised collar/hood
    x_outer = 95.0             # encloses outstretched A-pose hands (~64 cm) + bulky gauntlets/sleeves
    y_half = 45.0              # +/-45 cm front/back encloses any raised collar, hood, or bulky breastplate

    # 16-vertex symmetric 2D (X, Z) inverted-U polygon (inner arch follows A-pose torso-to-arm seam cleanly):
    # - Z in [76, 106]: |X| < 31.0 cm keeps Gambeson skirt (<=27.0), Belt (<=25.3), Trousers (<=22.2) intact
    #   while clipping all A-pose hands/fingers (|X| >= 51.8 cm).
    # - Z in [112..148]: tapers inward (26.5 -> 23.5 -> 21.5 -> 19.5 cm) to strip Gambeson linen sleeves &
    #   bare upperarms cleanly right at the armhole seam without leaving shoulder stubs.
    profile_xz = [
        (-x_outer, z_arm_bot),
        (-31.0,    z_arm_bot),
        (-31.0,    106.0),
        (-26.5,    112.0),
        (-23.5,    122.0),
        (-21.5,    131.0),
        (-19.5,    z_cut),
        (+19.5,    z_cut),
        (+21.5,    131.0),
        (+23.5,    122.0),
        (+26.5,    112.0),
        (+31.0,    106.0),
        (+31.0,    z_arm_bot),
        (+x_outer, z_arm_bot),
        (+x_outer, z_top),
        (-x_outer, z_top),
    ]

    bm = bmesh.new()
    front_verts = [bm.verts.new(Vector((x, -y_half, z))) for (x, z) in profile_xz]
    back_verts  = [bm.verts.new(Vector((x, +y_half, z))) for (x, z) in profile_xz]

    bm.faces.new(front_verts)
    bm.faces.new(list(reversed(back_verts)))
    n = len(profile_xz)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((front_verts[i], front_verts[j], back_verts[j], back_verts[i]))

    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))

    open_edges = sum(1 for e in bm.edges if len(e.link_faces) != 2)
    tri_count = len(bm.faces)
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    print(
        f"CLIP_HULL {name}: tris={tri_count} non_manifold_edges={open_edges} "
        f"z_cut={z_cut:.1f} x_outer=+/-{x_outer:.1f} y=+/-{y_half:.1f} z_arm_bot={z_arm_bot:.1f}cm",
        flush=True,
    )
    return obj


def build_hull_from_source_faces(name, src_mesh_obj, arm_inv, keep_vert_fn, inflate_cm=1.8, voxel_cm=1.6):
    """
    Copies all faces of src_mesh_obj where any vertex passes keep_vert_fn(world_pos_m, v_weights),
    transforms into John's exact 1:1 cm local space, solidifies + voxel-remeshes into a
    100% closed watertight manifold with zero boundary edges!
    """
    bm = bmesh.new()
    bm.from_mesh(src_mesh_obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    vg_names = {vg.index: vg.name for vg in src_mesh_obj.vertex_groups}
    world_mat = src_mesh_obj.matrix_world

    # Identify vertices belonging to this garment region
    keep_v = set()
    for v in bm.verts:
        wp = world_mat @ v.co
        # Collect dominant bone weights
        wdict = {}
        for g in src_mesh_obj.data.vertices[v.index].groups:
            if g.weight > 0.08:
                bn = vg_names.get(g.group, "")
                if bn:
                    wdict[bn] = g.weight
        if keep_vert_fn(wp, wdict):
            keep_v.add(v.index)

    # Keep faces that have at least one vertex in keep_v
    del_faces = [f for f in bm.faces if not any(v.index in keep_v for v in f.verts)]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context='FACES')
    # Delete stray loose verts/edges
    loose_v = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose_v:
        bmesh.ops.delete(bm, geom=loose_v, context='VERTS')

    # Transform verts into exact 1:1 cm space (matching arm_inv * world_mat!)
    to_cm = arm_inv @ world_mat
    bmesh.ops.transform(bm, matrix=to_cm, verts=bm.verts)

    # Slightly inflate along normals so covered skin is strictly inside
    bm.normal_update()
    for v in bm.verts:
        v.co += v.normal * inflate_cm

    # Build object
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(obj)
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)

    # Add Solidify modifier (thick inward shell) so every opening has volume before Voxel Remesh closes it 100%!
    sol = obj.modifiers.new("Solidify", 'SOLIDIFY')
    sol.thickness = 6.5  # 6.5 cm inward shell -> completely fills limb/torso interior!
    sol.offset = -1.0    # Push inward (outer surface stays at +inflate_cm)
    bpy.ops.object.modifier_apply(modifier=sol.name)

    # Voxel Remesh guarantees a 100% closed, watertight, manifold surface (zero open boundary edges!)
    rem = obj.modifiers.new("Remesh", 'REMESH')
    rem.mode = 'VOXEL'
    rem.voxel_size = voxel_cm
    rem.use_smooth_shade = False
    bpy.ops.object.modifier_apply(modifier=rem.name)

    # Decimate slightly so clip hull is lightweight (<4k tris) while staying 100% watertight
    dec = obj.modifiers.new("Decimate", 'DECIMATE')
    dec.ratio = 0.35
    bpy.ops.object.modifier_apply(modifier=dec.name)

    # Verify zero open boundary edges!
    chk = bmesh.new()
    chk.from_mesh(obj.data)
    open_edges = sum(1 for e in chk.edges if len(e.link_faces) != 2)
    tri_count = sum(len(f.verts) - 2 for f in chk.faces)
    z_vals = [v.co.z for v in chk.verts]
    z_min, z_max = (min(z_vals), max(z_vals)) if z_vals else (0.0, 0.0)
    chk.free()

    print(f"CLIP_HULL {name}: tris={tri_count} non_manifold_edges={open_edges} z=[{z_min:.1f}, {z_max:.1f}]cm", flush=True)
    return obj


def export_hull_fbx(obj, out_path):
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.context.scene.unit_settings.system = 'METRIC'
    bpy.context.scene.unit_settings.scale_length = 1.0
    bpy.ops.export_scene.fbx(
        filepath=out_path,
        use_selection=True,
        global_scale=0.01,
        apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_NONE',
        object_types={'MESH'},
        mesh_smooth_type='FACE',
        use_mesh_modifiers=True,
        axis_forward='-Z',
        axis_up='Y',
    )
    print(f"EXPORTED {out_path}", flush=True)


def main():
    clear_scene()
    bpy.ops.import_scene.fbx(filepath=BODY_FBX)

    arm_obj = next((o for o in bpy.data.objects if o.type == 'ARMATURE'), None)
    mesh_obj = next((o for o in bpy.data.objects if o.type == 'MESH'), None)
    if not arm_obj or not mesh_obj:
        raise RuntimeError("Could not find John armature/body mesh in MHC_JohnAshenSpire_Body.fbx")

    arm_inv = arm_obj.matrix_world.inverted()
    neck_p = bone_world_pos(arm_obj, "neck_01") or Vector((0, 0, 1.56))
    pelvis_p = bone_world_pos(arm_obj, "pelvis") or Vector((0, 0, 1.01))
    calf_l = bone_world_pos(arm_obj, "calf_l") or Vector((0.1, 0, 0.48))
    foot_l = bone_world_pos(arm_obj, "foot_l") or Vector((0.1, 0, 0.09))

    print(f"JOHN_BONES_M: neck_z={neck_p.z:.3f} pelvis_z={pelvis_p.z:.3f} calf_z={calf_l.z:.3f} foot_z={foot_l.z:.3f}", flush=True)

    # 1. Chest Hull (full-sleeve Gambeson: torso + shoulders/traps up to raised collar Z=1.545m + arms!)
    def is_chest(wp, w):
        # Exclude head/neck/hands/fingers so neck column and bare hands remain intact
        if any(k.startswith(("head", "neck_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "metacarpal")) for k in w):
            return False
        if any(k.startswith(("upperarm_", "lowerarm_", "clavicle_")) for k in w):
            # Preserve the central throat V-notch (|x| < 0.065, front -Y) so neck/collarbone look natural!
            if wp.z > (neck_p.z - 0.11) and abs(wp.x) < 0.068 and wp.y < 0.0:
                return False
            return True
        if wp.z >= (pelvis_p.z - 0.03) and wp.z <= (neck_p.z + 0.005):
            if wp.z > (neck_p.z - 0.115) and abs(wp.x) < 0.058 and wp.y < 0.0:
                return False
            return True
        return False

    # 1b. Sleeveless Tunic Hull (ROG Scout Tunic: torso ONLY — preserves John's muscular bare arms!)
    def is_chest_sleeveless(wp, w):
        if any(k.startswith(("head", "neck_", "upperarm_", "lowerarm_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "metacarpal")) for k in w):
            return False
        if wp.z >= (pelvis_p.z - 0.03) and wp.z <= (neck_p.z - 0.035):
            if wp.z > (neck_p.z - 0.065) and abs(wp.x) < 0.048 and wp.y < 0.0:
                return False
            return True
        return False

    # 2. Pants Hull (pelvis + thighs + calves down to ankle)
    def is_pants(wp, w):
        if any(k.startswith(("foot_", "ball_", "toe")) for k in w):
            return False
        if wp.z <= (pelvis_p.z + 0.06) and wp.z >= (foot_l.z + 0.02):
            return True
        return False

    # 3. Boots Hull (feet + toes + ankles + lower shin strictly INSIDE leather boot shaft <= 27.5 cm -> ZERO calf gap!)
    def is_boots(wp, w):
        if wp.z <= 0.275:
            return True
        return False

    # 4. Gloves Hull (covers hands, fingers, AND inner 7.5cm wrist cuff strictly INSIDE the 10.5cm leather gauntlet!
    #    Clips BOTH BaseSkin AND ChestSleeves -> 100% eliminates sleeve-through-glove clipping for ANY Chest x Gloves combo!)
    el_l_p = bone_world_pos(arm_obj, "lowerarm_l") or Vector((0.42, 0, 1.27))
    el_r_p = bone_world_pos(arm_obj, "lowerarm_r") or Vector((-0.42, 0, 1.27))
    hand_l_p = bone_world_pos(arm_obj, "hand_l") or Vector((0.57, -0.17, 1.09))
    hand_r_p = bone_world_pos(arm_obj, "hand_r") or Vector((-0.57, -0.17, 1.09))
    dir_l = (hand_l_p - el_l_p).normalized()
    dir_r = (hand_r_p - el_r_p).normalized()
    len_l = (hand_l_p - el_l_p).length
    len_r = (hand_r_p - el_r_p).length
    def is_gloves(wp, w):
        if any(k.startswith(("thumb_", "index_", "middle_", "ring_", "pinky_", "metacarpal", "hand_")) for k in w):
            return True
        if any(k.startswith("lowerarm_") for k in w):
            if wp.x > 0:
                t = (wp - el_l_p).dot(dir_l)
                if t >= (len_l - 0.075):
                    return True
            else:
                t = (wp - el_r_p).dot(dir_r)
                if t >= (len_r - 0.075):
                    return True
        return False

    specs = [
        ("SM_ClipHull_Chest",           is_chest,            2.2, 1.8),
        ("SM_ClipHull_ChestSleeveless", is_chest_sleeveless, 2.0, 1.8),
        ("SM_ClipHull_Pants",           is_pants,            1.8, 1.8),
        ("SM_ClipHull_Boots",           is_boots,            2.6, 1.6),
        ("SM_ClipHull_Gloves",          is_gloves,           0.9, 1.0),
    ]

    only_arg = None
    if "--only" in sys.argv:
        idx = sys.argv.index("--only")
        if idx + 1 < len(sys.argv):
            only_arg = sys.argv[idx + 1]

    built_objs = {}
    for name, fn, infl, vox in specs:
        if only_arg and name != only_arg:
            continue
        hull = build_hull_from_source_faces(name, mesh_obj, arm_inv, fn, inflate_cm=infl, voxel_cm=vox)
        export_hull_fbx(hull, os.path.join(OUT_DIR, f"{name}.fbx"))
        built_objs[name] = hull

    if not only_arg or only_arg == "SM_ClipHull_1PBodyMask":
        hull = build_1p_body_mask_hull("SM_ClipHull_1PBodyMask", arm_obj, arm_inv)
        export_hull_fbx(hull, os.path.join(OUT_DIR, "SM_ClipHull_1PBodyMask.fbx"))
        built_objs["SM_ClipHull_1PBodyMask"] = hull

    if not only_arg or only_arg == "SM_ClipHull_1PUpperBodyMask":
        hull = build_1p_upper_body_mask_hull("SM_ClipHull_1PUpperBodyMask", arm_obj, arm_inv)
        export_hull_fbx(hull, os.path.join(OUT_DIR, "SM_ClipHull_1PUpperBodyMask.fbx"))
        built_objs["SM_ClipHull_1PUpperBodyMask"] = hull

    if only_arg and only_arg not in built_objs:
        valid = [s[0] for s in specs] + ["SM_ClipHull_1PBodyMask", "SM_ClipHull_1PUpperBodyMask"]
        raise RuntimeError(f"--only '{only_arg}' matched no clip hull spec (valid: {valid})")

    # Strict geometric verification for SM_ClipHull_1PBodyMask against BaseBody + Gambeson + Gloves
    if "SM_ClipHull_1PBodyMask" in built_objs:
        hull_obj = built_objs["SM_ClipHull_1PBodyMask"]
        chk_bm = bmesh.new()
        chk_bm.from_mesh(hull_obj.data)
        open_e = sum(1 for e in chk_bm.edges if len(e.link_faces) != 2)
        bvh = BVHTree.FromBMesh(chk_bm)
        chk_bm.free()
        if open_e != 0:
            raise RuntimeError(f"SM_ClipHull_1PBodyMask is NOT watertight: non_manifold_edges={open_e}")

        def is_inside_hull(pt_cm):
            # Odd-parity raycast along +X with slight irrational offset to avoid exact edge hits
            ray_dir = Vector((1.0, 0.00137, 0.00291)).normalized()
            hits = 0
            origin = pt_cm.copy()
            for _ in range(16):
                loc, _norm, _idx, _dist = bvh.ray_cast(origin, ray_dir)
                if loc is None:
                    break
                hits += 1
                origin = loc + ray_dir * 0.05
            return (hits % 2) == 1

        def audit_mesh(label, mobj, m_to_cm):
            vg_names = {vg.index: vg.name for vg in mobj.vertex_groups}
            torso_total = torso_clipped = 0
            forearm_hand_total = forearm_hand_kept = 0
            for v in mobj.data.vertices:
                w = {vg_names.get(g.group, ""): g.weight for g in v.groups if g.weight > 0.15}
                dom = max(w.items(), key=lambda kv: kv[1])[0] if w else ""
                p_cm = m_to_cm @ v.co
                inside = is_inside_hull(p_cm)
                if dom.startswith(("lowerarm_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "metacarpal")):
                    forearm_hand_total += 1
                    if not inside:
                        forearm_hand_kept += 1
                elif dom.startswith(("head", "neck_", "spine_", "pelvis", "thigh_", "calf_", "foot_", "ball_", "toe")):
                    torso_total += 1
                    if inside:
                        torso_clipped += 1
            t_str = f"{torso_clipped}/{torso_total} ({100.0 * torso_clipped / torso_total:.1f}%)" if torso_total else "N/A (0/0)"
            f_str = f"{forearm_hand_kept}/{forearm_hand_total} ({100.0 * forearm_hand_kept / forearm_hand_total:.1f}%)" if forearm_hand_total else "N/A (0/0)"
            print(
                f"AUDIT_1P_BODY_MASK {label}: torso_clipped={t_str} forearm_hand_kept={f_str}",
                flush=True,
            )
            if torso_total > 0 and torso_clipped < torso_total:
                missed = []
                for v in mobj.data.vertices:
                    w = {vg_names.get(g.group, ""): g.weight for g in v.groups if g.weight > 0.15}
                    dom = max(w.items(), key=lambda kv: kv[1])[0] if w else ""
                    if dom.startswith(("head", "neck_", "spine_", "pelvis", "thigh_", "calf_", "foot_", "ball_", "toe")):
                        p_cm = m_to_cm @ v.co
                        if not is_inside_hull(p_cm):
                            missed.append((dom, p_cm))
                if missed:
                    xs = [p.x for _, p in missed]
                    ys = [p.y for _, p in missed]
                    zs = [p.z for _, p in missed]
                    bones = sorted({b for b, _ in missed})
                    print(
                        f"  MISSED_TORSO {label}: n={len(missed)} bones={bones} "
                        f"x=[{min(xs):.1f},{max(xs):.1f}] y=[{min(ys):.1f},{max(ys):.1f}] z=[{min(zs):.1f},{max(zs):.1f}]cm",
                        flush=True,
                    )
            if torso_total > 0 and (100.0 * torso_clipped / torso_total) < 99.5:
                raise RuntimeError(f"SM_ClipHull_1PBodyMask failed torso clip audit on {label}: {t_str} < 99.5%")
            if forearm_hand_total > 0 and (100.0 * forearm_hand_kept / forearm_hand_total) < 99.5:
                raise RuntimeError(f"SM_ClipHull_1PBodyMask clipped forearm/hand verts on {label}: {f_str} < 99.5%")

        audit_mesh("BaseBody", mesh_obj, arm_inv @ mesh_obj.matrix_world)

        for lbl, fbx_p in (("Gambeson", GAMBESON_FBX), ("Gloves", GLOVES_FBX)):
            if not os.path.exists(fbx_p):
                raise FileNotFoundError(f"SM_ClipHull_1PBodyMask audit requires {lbl} FBX at {fbx_p} (fail-closed)")
            before = set(bpy.data.objects)
            bpy.ops.import_scene.fbx(filepath=fbx_p)
            added = [o for o in bpy.data.objects if o not in before]
            m_added = [o for o in added if o.type == 'MESH']
            for mo in m_added:
                audit_mesh(f"{lbl}:{mo.name}", mo, arm_inv @ mo.matrix_world)

    # Strict Mutable triangle-culling audit for SM_ClipHull_1PUpperBodyMask against BaseBody + Gambeson + Trousers + Boots + Belt
    if "SM_ClipHull_1PUpperBodyMask" in built_objs:
        hull_obj = built_objs["SM_ClipHull_1PUpperBodyMask"]
        chk_bm = bmesh.new()
        chk_bm.from_mesh(hull_obj.data)
        open_e = sum(1 for e in chk_bm.edges if len(e.link_faces) != 2)
        bvh_u = BVHTree.FromBMesh(chk_bm)
        chk_bm.free()
        if open_e != 0:
            raise RuntimeError(f"SM_ClipHull_1PUpperBodyMask is NOT watertight: non_manifold_edges={open_e}")

        def is_inside_upper(pt_cm):
            ray_dir = Vector((1.0, 0.00137, 0.00291)).normalized()
            hits = 0
            origin = pt_cm.copy()
            for _ in range(16):
                loc, _norm, _idx, _dist = bvh_u.ray_cast(origin, ray_dir)
                if loc is None:
                    break
                hits += 1
                origin = loc + ray_dir * 0.05
            return (hits % 2) == 1

        def audit_upper_mesh(label, mobj, m_to_cm, expect_kept_all=False):
            vg_names = {vg.index: vg.name for vg in mobj.vertex_groups}
            n_verts = len(mobj.data.vertices)
            pos_cm = [m_to_cm @ v.co for v in mobj.data.vertices]
            inside_v = [is_inside_upper(p) for p in pos_cm]

            # Exact Mutable ClipWithMesh rule: a face is culled iff ALL its vertices lie inside the hull.
            all_face_verts = set()
            kept_vert_indices = set()
            total_faces = len(mobj.data.polygons)
            kept_faces = 0
            for poly in mobj.data.polygons:
                all_face_verts.update(poly.vertices)
                if not all(inside_v[vi] for vi in poly.vertices):
                    kept_faces += 1
                    kept_vert_indices.update(poly.vertices)

            kept_zs = [pos_cm[vi].z for vi in kept_vert_indices]
            kept_xs = [abs(pos_cm[vi].x) for vi in kept_vert_indices]
            max_kept_z = max(kept_zs) if kept_zs else 0.0
            min_kept_z = min(kept_zs) if kept_zs else 0.0
            max_kept_abs_x = max(kept_xs) if kept_xs else 0.0

            # Classify vertex-level clip accuracy on unambiguous face-referenced regions
            arm_total = arm_clipped = 0
            collar_total = collar_clipped = 0
            lower_total = lower_kept = 0
            for vi in all_face_verts:
                v = mobj.data.vertices[vi]
                w = {vg_names.get(g.group, ""): g.weight for g in v.groups if g.weight > 0.15}
                dom = max(w.items(), key=lambda kv: kv[1])[0] if w else ""
                p = pos_cm[vi]
                kept = vi in kept_vert_indices
                if dom.startswith(("lowerarm_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "metacarpal", "wrist_")):
                    arm_total += 1
                    if not kept:
                        arm_clipped += 1
                elif dom.startswith(("head", "neck_")) or p.z >= 153.5:
                    collar_total += 1
                    if not kept:
                        collar_clipped += 1
                elif p.z <= 105.0 and abs(p.x) <= 28.0:
                    lower_total += 1
                    if kept:
                        lower_kept += 1

            a_str = f"{arm_clipped}/{arm_total} ({100.0 * arm_clipped / arm_total:.1f}%)" if arm_total else "N/A"
            c_str = f"{collar_clipped}/{collar_total} ({100.0 * collar_clipped / collar_total:.1f}%)" if collar_total else "N/A"
            l_str = f"{lower_kept}/{lower_total} ({100.0 * lower_kept / lower_total:.1f}%)" if lower_total else "N/A"
            print(
                f"AUDIT_1P_UPPER_MASK {label}: kept_faces={kept_faces}/{total_faces} "
                f"kept_z=[{min_kept_z:.1f},{max_kept_z:.1f}] max_|x|={max_kept_abs_x:.1f}cm "
                f"arm_clipped={a_str} collar_clipped={c_str} lower_kept={l_str}",
                flush=True,
            )
            if arm_total > 0 and arm_clipped < arm_total:
                raise RuntimeError(f"SM_ClipHull_1PUpperBodyMask leaked forearm/hand verts on {label}: {a_str}")
            if collar_total > 0 and collar_clipped < collar_total:
                raise RuntimeError(f"SM_ClipHull_1PUpperBodyMask leaked head/neck/collar verts on {label}: {c_str}")
            if lower_total > 0 and (100.0 * lower_kept / lower_total) < 99.9:
                raise RuntimeError(f"SM_ClipHull_1PUpperBodyMask clipped lower body/gear on {label}: {l_str}")
            if expect_kept_all and kept_faces != total_faces:
                raise RuntimeError(f"SM_ClipHull_1PUpperBodyMask unexpectedly clipped {total_faces - kept_faces} faces on {label}")

        audit_upper_mesh("BaseBody", mesh_obj, arm_inv @ mesh_obj.matrix_world)

        for lbl, fbx_p, keep_all in (
            ("Gambeson", GAMBESON_FBX, False),
            ("Trousers", TROUSERS_FBX, True),
            ("Boots",    BOOTS_FBX,    True),
            ("Belt",     BELT_FBX,     True),
        ):
            if not os.path.exists(fbx_p):
                raise FileNotFoundError(f"SM_ClipHull_1PUpperBodyMask audit requires {lbl} FBX at {fbx_p} (fail-closed)")
            before = set(bpy.data.objects)
            bpy.ops.import_scene.fbx(filepath=fbx_p)
            added = [o for o in bpy.data.objects if o not in before]
            m_added = [o for o in added if o.type == 'MESH']
            for mo in m_added:
                audit_upper_mesh(f"{lbl}:{mo.name}", mo, arm_inv @ mo.matrix_world, expect_kept_all=keep_all)

    print("MUTABLE_CLIP_HULLS_DONE", flush=True)


if __name__ == "__main__":
    main()
