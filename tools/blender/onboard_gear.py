"""
Ashen Spire — Canonical Modular Armor Onboarding Pipeline (Blender 5.2)
-----------------------------------------------------------------------
ONE repeatable, data-driven Blender script driven by Config/Equipment/GearCatalog.json
against ArtSource/Characters/MasterRig/Ashen_MasterMale_Mannequin.blend.

Usage:
  blender --background --python tools/blender/onboard_gear.py
  blender --background --python tools/blender/onboard_gear.py -- --item Starter_Gloves

Supported canonical builders (parameterized by GearCatalog.json):
  - meshy_upper      : Fits Meshy/Tripo sculpted upper-body garments to Master Mannequin,
                       enforces Seam_Collar (>= 1.545m), cleanly trims distal sleeve faces
                       inside the Layer 2 gauntlet cuff so ZERO sleeve triangles poke out.
  - native_gauntlets : Builds constructed medieval leather combat gauntlets on native
                       MetaHuman 30-finger topology (smooth nail-free fingertips + dorsal
                       knuckle guard + double-walled beveled flared leather gauntlet cuff +
                       stitched wrist cinch strap + wrought-iron buckle).
  - native_trousers  : Builds tailored medieval wool trousers on native MetaHuman leg
                       topology with authentic thigh/hip ease, soft seat drop, and Layer 1
                       lower-calf taper below Z=0.39m for clean boot tucking.
  - native_belt      : Builds contoured oiled-leather sword belt + wrought-iron buckle +
                       left-hip scabbard hanger hugging the active Chest silhouette.
  - rigid_boots      : Fits rigged or raw sculpted boots to Master Mannequin with flat Z=0
                       soles and strict 6-bone "No Rubber Steel" rigid heel/sole skinning.
"""

import json
import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)
import onboard_climber_variety as climber_builders
CATALOG_JSON = os.path.join(REPO_ROOT, "Config", "Equipment", "GearCatalog.json")
MANNEQUIN_BLEND = os.path.join(REPO_ROOT, "ArtSource", "Characters", "MasterRig", "Ashen_MasterMale_Mannequin.blend")
QA_DIR = os.path.join(REPO_ROOT, "Saved", "QA", "Foundation")
os.makedirs(QA_DIR, exist_ok=True)


def bpos(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local


def make_bvh(mesh_obj):
    bm = bmesh.new()
    bm.from_mesh(mesh_obj.data)
    bm.transform(mesh_obj.matrix_world)
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    return bvh


def smooth_clearance_push(mesh_obj, ref_bvh, min_clear_m, filter_fn=None, smooth_iters=2):
    """Push ONLY vertices inside or closer than min_clear_m to ref_bvh along outward surface normal."""
    mesh = mesh_obj.data
    mw = mesh_obj.matrix_world
    mwi = mw.inverted()
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.normal_update()

    deltas = {}
    for v in bm.verts:
        wp = mw @ v.co
        if filter_fn and not filter_fn(wp):
            continue
        loc, nrm, _, _ = ref_bvh.find_nearest(wp)
        if loc is None:
            continue
        signed = (wp - loc).dot(nrm)
        if signed < min_clear_m:
            deltas[v.index] = nrm * (min_clear_m - signed)

    if deltas and smooth_iters > 0:
        bm.verts.ensure_lookup_table()
        for _ in range(smooth_iters):
            nxt = {}
            for v in bm.verts:
                d_self = deltas.get(v.index, Vector((0, 0, 0)))
                nbrs = [e.other_vert(v) for e in v.link_edges]
                if not nbrs:
                    if v.index in deltas:
                        nxt[v.index] = d_self
                    continue
                acc = d_self * 0.55
                w_nbr = 0.45 / len(nbrs)
                for nb in nbrs:
                    acc += deltas.get(nb.index, Vector((0, 0, 0))) * w_nbr
                if acc.length > 1e-6:
                    nxt[v.index] = acc
            deltas = nxt

    for idx, d in deltas.items():
        bm.verts[idx].co = mwi @ ((mw @ bm.verts[idx].co) + d)

    bm.normal_update()
    for v in bm.verts:
        wp = mw @ v.co
        if filter_fn and not filter_fn(wp):
            continue
        loc, nrm, _, _ = ref_bvh.find_nearest(wp)
        if loc is None:
            continue
        signed = (wp - loc).dot(nrm)
        if signed < min_clear_m:
            v.co = mwi @ (wp + nrm * (min_clear_m - signed))

    bm.normal_update()
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()


def transfer_weights_from_body(dst_obj, src_obj, john_arm, exclude_prefixes=(), smooth_iters=3):
    """Nearest-surface weight transfer from src_obj onto dst_obj, clamped to max 4 bones & normalized."""
    dst_obj.vertex_groups.clear()
    bpy.ops.object.select_all(action="DESELECT")
    src_obj.select_set(True)
    dst_obj.select_set(True)
    bpy.context.view_layer.objects.active = dst_obj

    mod = dst_obj.modifiers.new("WeightTransfer", "DATA_TRANSFER")
    mod.object = src_obj
    mod.use_vert_data = True
    mod.data_types_verts = {"VGROUP_WEIGHTS"}
    mod.vert_mapping = "POLYINTERP_NEAREST"
    bpy.ops.object.datalayout_transfer(modifier=mod.name)
    bpy.ops.object.modifier_apply(modifier=mod.name)

    valid_bones = set(b.name for b in john_arm.data.bones)
    for vg in list(dst_obj.vertex_groups):
        if vg.name not in valid_bones or (exclude_prefixes and vg.name.startswith(exclude_prefixes)):
            dst_obj.vertex_groups.remove(vg)

    bpy.ops.object.select_all(action="DESELECT")
    dst_obj.select_set(True)
    bpy.context.view_layer.objects.active = dst_obj
    bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
    if smooth_iters > 0:
        bpy.ops.object.vertex_group_smooth(group_select_mode="ALL", factor=0.45, repeat=smooth_iters)
    bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
    bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    bpy.ops.object.mode_set(mode="OBJECT")


def bind_and_export_skm(mesh_obj, john_arm, out_fbx):
    """Binds mesh_obj to john_arm and exports 1:1 cm FBX matching SK_Ashen_MetaHuman."""
    os.makedirs(os.path.dirname(out_fbx), exist_ok=True)
    mesh_obj.modifiers.clear()
    mod = mesh_obj.modifiers.new("Armature", "ARMATURE")
    mod.object = john_arm
    mesh_obj.parent = john_arm
    mesh_obj.matrix_parent_inverse = john_arm.matrix_world.inverted()

    # CRITICAL UE5 FBX RULE: Armature MUST be named "Armature" during FBX export so UE5 strips
    # the container node and matches SK_Ashen_MetaHuman's exact "root" bone hierarchy!
    prev_arm_name = john_arm.name
    john_arm.name = "Armature"
    bpy.ops.object.select_all(action="DESELECT")
    john_arm.select_set(True)
    mesh_obj.select_set(True)
    bpy.context.view_layer.objects.active = john_arm

    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0
    bpy.ops.export_scene.fbx(
        filepath=out_fbx,
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        add_leaf_bones=False,
        use_armature_deform_only=False,
        bake_anim=False,
        mesh_smooth_type="FACE",
        use_mesh_modifiers=False,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Z",
        axis_up="Y",
    )
    john_arm.name = prev_arm_name
    print(f"ONBOARD_SKM_OK: {os.path.basename(out_fbx)} verts={len(mesh_obj.data.vertices)} mats={len(mesh_obj.data.materials)} vgs={len(mesh_obj.vertex_groups)}")


def make_ortho_frame(axis_dir):
    """Returns orthonormal basis (u, v, axis_dir) around axis_dir."""
    a = axis_dir.normalized()
    ref = Vector((0.0, 0.0, 1.0)) if abs(a.z) < 0.85 else Vector((1.0, 0.0, 0.0))
    u = ref.cross(a).normalized()
    v = a.cross(u).normalized()
    return u, v, a


# ==============================================================================
# BUILDER 1: meshy_upper (Sculpted Upper-Body Armor / Gambeson -> Master Rig)
# ==============================================================================
def build_meshy_upper(item, john_arm, john_body, body_bvh):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    params = item.get("params", {})
    sleeve_trim_m = float(params.get("sleeve_trim_from_wrist_m", 0.058))
    collar_raise_m = float(params.get("collar_raise_m", 0.038))

    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=raw_fbx, global_scale=1.0)
    gamb = next(o for o in bpy.data.objects if o not in before and o.type == "MESH")
    for o in list(bpy.data.objects):
        if o not in before and o != gamb:
            bpy.data.objects.remove(o, do_unlink=True)
    gamb.name = item["ue_asset_name"]

    bpy.ops.object.select_all(action="DESELECT")
    gamb.select_set(True)
    bpy.context.view_layer.objects.active = gamb
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    j_sh_l, j_el_l, j_wr_l = bpos(john_arm, "upperarm_l"), bpos(john_arm, "lowerarm_l"), bpos(john_arm, "hand_l")
    j_sh_r, j_el_r, j_wr_r = bpos(john_arm, "upperarm_r"), bpos(john_arm, "lowerarm_r"), bpos(john_arm, "hand_r")
    j_neck = bpos(john_arm, "neck_01")

    raw_vs = [v.co.copy() for v in gamb.data.vertices]
    z_max = max(v.z for v in raw_vs)

    sx, sy, sz = 1.18, 1.18, 1.09
    tz = (j_neck.z + collar_raise_m) - z_max * sz
    ty = -0.020
    for v in gamb.data.vertices:
        v.co = Vector((v.co.x * sx, v.co.y * sy + ty, v.co.z * sz + tz))
    gamb.data.update()

    # Pose T-pose sleeves onto John's exact A-pose shoulder -> elbow -> wrist axes
    vs = [v.co for v in gamb.data.vertices]
    def slice_center(x_tgt, tol=0.03):
        pts = [v for v in vs if abs(v.x - x_tgt) < tol and v.z > 0.95]
        return sum(pts, Vector((0, 0, 0))) / max(1, len(pts))

    x_tip_l = max(v.x for v in vs)
    x_tip_r = min(v.x for v in vs)
    g_sh_l = Vector((j_sh_l.x, slice_center(j_sh_l.x).y, j_sh_l.z - 0.015))
    g_el_l = slice_center((j_sh_l.x + x_tip_l) * 0.5)
    g_wr_l = slice_center(x_tip_l - 0.025)
    g_sh_r = Vector((j_sh_r.x, slice_center(j_sh_r.x).y, j_sh_r.z - 0.015))
    g_el_r = slice_center((j_sh_r.x + x_tip_r) * 0.5)
    g_wr_r = slice_center(x_tip_r + 0.025)

    arm_data = bpy.data.armatures.new("TempUpperRig")
    temp_arm = bpy.data.objects.new("TempUpperRig", arm_data)
    bpy.context.scene.collection.objects.link(temp_arm)
    bpy.context.view_layer.objects.active = temp_arm
    bpy.ops.object.mode_set(mode="EDIT")
    eb = arm_data.edit_bones
    b_lo = eb.new("t_lo"); b_lo.head = (0, ty, 0.85); b_lo.tail = (0, ty, 1.25)
    b_hi = eb.new("t_hi"); b_hi.head = (0, ty, 1.25); b_hi.tail = (0, ty, 1.63); b_hi.parent = b_lo

    def add_arm(suf, sh, el, wr):
        b_cl = eb.new(f"cl_{suf}"); b_cl.head = (0, ty, 1.48); b_cl.tail = sh; b_cl.parent = b_hi
        b_up = eb.new(f"up_{suf}"); b_up.head = sh; b_up.tail = el; b_up.parent = b_cl; b_up.use_connect = True
        b_fa = eb.new(f"fa_{suf}"); b_fa.head = el; b_fa.tail = wr; b_fa.parent = b_up; b_fa.use_connect = True
    add_arm("l", g_sh_l, g_el_l, g_wr_l)
    add_arm("r", g_sh_r, g_el_r, g_wr_r)
    bpy.ops.object.mode_set(mode="OBJECT")

    bpy.ops.object.select_all(action="DESELECT")
    gamb.select_set(True)
    temp_arm.select_set(True)
    bpy.context.view_layer.objects.active = temp_arm
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")

    bpy.ops.object.mode_set(mode="POSE")
    for suf, g_sh, g_el, g_wr, j_sh, j_el, j_wr in (
        ("l", g_sh_l, g_el_l, g_wr_l, j_sh_l, j_el_l, j_wr_l),
        ("r", g_sh_r, g_el_r, g_wr_r, j_sh_r, j_el_r, j_wr_r),
    ):
        pb_up = temp_arm.pose.bones[f"up_{suf}"]
        q_up = (g_el - g_sh).normalized().rotation_difference((j_el - j_sh).normalized())
        pb_up.rotation_mode = "QUATERNION"
        m_up = temp_arm.data.bones[f"up_{suf}"].matrix_local.to_3x3()
        pb_up.rotation_quaternion = (m_up.inverted() @ q_up.to_matrix() @ m_up).to_quaternion()
        bpy.context.view_layer.update()

        pb_fa = temp_arm.pose.bones[f"fa_{suf}"]
        fa_head = temp_arm.matrix_world @ pb_fa.head
        fa_tail = temp_arm.matrix_world @ pb_fa.tail
        q_fa = (fa_tail - fa_head).normalized().rotation_difference((j_wr - fa_head).normalized())
        m_fa = (temp_arm.matrix_world @ pb_fa.matrix).to_3x3()
        pb_fa.rotation_mode = "QUATERNION"
        pb_fa.rotation_quaternion = (m_fa.inverted() @ q_fa.to_matrix() @ m_fa).to_quaternion()
        cur_len = (fa_tail - fa_head).length
        tgt_len = max(0.18, (j_wr - fa_head).length - 0.015)
        pb_fa.scale = (1.0, tgt_len / max(cur_len, 1e-4), 1.0)
        bpy.context.view_layer.update()

    bpy.ops.object.mode_set(mode="OBJECT")
    bpy.ops.object.select_all(action="DESELECT")
    gamb.select_set(True)
    bpy.context.view_layer.objects.active = gamb
    for m in list(gamb.modifiers):
        if m.type == "ARMATURE":
            bpy.ops.object.modifier_apply(modifier=m.name)
    gamb.parent = None
    bpy.data.objects.remove(temp_arm, do_unlink=True)

    # Collar seam contract (Z >= 1.545m) + CLEAN distal sleeve face deletion inside Layer 2 gauntlet cuff!
    bm = bmesh.new()
    bm.from_mesh(gamb.data)
    for v in bm.verts:
        p = v.co
        if p.z > 1.44 and abs(p.x) < 0.25:
            trap_w = math.exp(-((abs(p.x) - 0.115) / 0.070) ** 2)
            z_w = min(1.0, max(0.0, (p.z - 1.44) / 0.08))
            p.z += 0.028 * z_w * (0.45 + 0.90 * trap_w)
            r_neck = Vector((p.x, p.y - j_neck.y, 0.0))
            if r_neck.length > 0.045:
                p.x += r_neck.normalized().x * 0.0075 * z_w
                p.y += r_neck.normalized().y * 0.0075 * z_w

    # 1. Cleanly DELETE distal pleated sleeve faces beyond (alen - sleeve_trim_m) so ZERO white
    #    sleeve triangles can EVER poke out through the Layer 2 leather gauntlet cuff!
    del_faces = set()
    for el, wr in ((j_el_l, j_wr_l), (j_el_r, j_wr_r)):
        axis = (wr - el)
        alen = axis.length
        adir = axis / max(alen, 1e-5)
        trim_t = alen - sleeve_trim_m
        for f in bm.faces:
            c = f.calc_center_median()
            rel = c - el
            t = rel.dot(adir)
            r = (rel - adir * t).length
            if t > trim_t and r < 0.14:
                del_faces.add(f)
    if del_faces:
        bmesh.ops.delete(bm, geom=list(del_faces), context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")

    # 2. Smoothly taper the remaining sleeve from 16.5cm proximal down to Layer 1 (+2.0mm) by 8.8cm proximal
    #    (BEFORE the 9.5cm Layer 2 leather gauntlet bell rim!) so ZERO sleeve fabric ever clips the cuff edge!
    for el, wr in ((j_el_l, j_wr_l), (j_el_r, j_wr_r)):
        axis = (wr - el)
        alen = axis.length
        adir = axis / max(alen, 1e-5)
        taper_start = alen - 0.165
        taper_full = alen - 0.088
        trim_t = alen - sleeve_trim_m
        for v in bm.verts:
            rel = v.co - el
            t = rel.dot(adir)
            rad_vec = rel - adir * t
            r = rad_vec.length
            if t > taper_start and r < 0.14:
                if t > trim_t:
                    v.co = el + adir * trim_t + rad_vec
                    t = trim_t
                u = min(1.0, max(0.0, (t - taper_start) / max(taper_full - taper_start, 1e-4)))
                u_smooth = u * u * (3.0 - 2.0 * u)
                probe_pt = el + adir * t + (rad_vec.normalized() * 0.09 if r > 1e-5 else Vector((0, 0, 0.09)))
                loc, _, _, _ = body_bvh.find_nearest(probe_pt)
                if loc is not None:
                    body_r = (loc - (el + adir * t)).length
                    target_r = body_r + 0.0020
                    if r > target_r:
                        new_r = r * (1.0 - u_smooth) + target_r * u_smooth
                        v.co = el + adir * t + rad_vec.normalized() * new_r

    bm.normal_update()
    bm.to_mesh(gamb.data)
    bm.free()
    gamb.data.update()

    def not_tapered_wrist(wp):
        for el, wr in ((j_el_l, j_wr_l), (j_el_r, j_wr_r)):
            if (wp - wr).length < 0.110:
                return False
        return True
    smooth_clearance_push(gamb, body_bvh, 0.0100, filter_fn=not_tapered_wrist, smooth_iters=3)

    transfer_weights_from_body(
        gamb, john_body, john_arm,
        exclude_prefixes=("head", "thumb_", "index_", "middle_", "ring_", "pinky_", "metacarpal", "foot_", "ball_", "toe"),
        smooth_iters=3,
    )
    bind_and_export_skm(gamb, john_arm, out_fbx)
    return gamb


# ==============================================================================
# BUILDER 2: native_gauntlets (Constructed Medieval Leather Combat Gauntlets!)
# ==============================================================================
def build_native_gauntlets(item, john_arm, john_body, body_bvh):
    """
    Constructed Medieval Leather Combat Gauntlets (2 Materials: WornLeather + WroughtIron):
      - Native MetaHuman hand/30-finger base (+3.4mm leather thickness, smooth nail-free fingertips,
        subtle stitched dorsal knuckle-guard reinforcement pad) -> 100% native MetaHuman finger weights!
      - Separate double-walled beveled conical-oval LEATHER GAUNTLET CUFF (11.5 cm long, 5.5 mm thick
        rolled outer/inner wall, flaring cleanly +21 mm over the trimmed Layer 1 Gambeson forearm).
      - Separate beveled LEATHER WRIST CINCH STRAP (2.2 cm wide) + FORGED WROUGHT-IRON BUCKLE on
        the outer dorsal-lateral wrist -> unmistakably reads as real constructed medieval armor!
    """
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    params = item.get("params", {})
    cuff_len = float(params.get("cuff_length_m", 0.115))
    cuff_flare = float(params.get("cuff_flare_m", 0.021))
    palm_thick = float(params.get("palm_thick_m", 0.0034))

    gloves_data = john_body.data.copy()
    gloves_data.name = f"{item['ue_asset_name']}_Mesh"
    gloves = bpy.data.objects.new(item["ue_asset_name"], gloves_data)
    bpy.context.scene.collection.objects.link(gloves)
    gloves.matrix_world = john_body.matrix_world.copy()

    j_el_l, j_wr_l = bpos(john_arm, "lowerarm_l"), bpos(john_arm, "hand_l")
    j_el_r, j_wr_r = bpos(john_arm, "lowerarm_r"), bpos(john_arm, "hand_r")
    alen_l = (j_wr_l - j_el_l).length
    adir_l = (j_wr_l - j_el_l) / max(alen_l, 1e-5)
    alen_r = (j_wr_r - j_el_r).length
    adir_r = (j_wr_r - j_el_r) / max(alen_r, 1e-5)

    mw = gloves.matrix_world
    mwi = mw.inverted()
    bm = bmesh.new()
    bm.from_mesh(gloves.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # 1. Keep ONLY the hand + fingers + 3.2cm wrist base (the flared gauntlet bell is constructed separately!)
    hand_base_offset = 0.032
    keep_verts = set()
    for v in bm.verts:
        wp = mw @ v.co
        if wp.x > 0.0:
            t = (wp - j_el_l).dot(adir_l)
            r = ((wp - j_el_l) - adir_l * t).length
            if t >= (alen_l - hand_base_offset) and r < 0.14:
                keep_verts.add(v.index)
        else:
            t = (wp - j_el_r).dot(adir_r)
            r = ((wp - j_el_r) - adir_r * t).length
            if t >= (alen_r - hand_base_offset) and r < 0.14:
                keep_verts.add(v.index)

    del_faces = [f for f in bm.faces if not all(v.index in keep_verts for v in f.verts)]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")

    # Apply leather thickness (+3.4mm) + subtle raised dorsal knuckle guard pad (+2.4mm over metacarpal knuckles)
    bm.normal_update()
    knuckle_centers = []
    for side in ("l", "r"):
        pts = []
        for pref in ("index", "middle", "ring", "pinky"):
            b = john_arm.data.bones.get(f"{pref}_01_{side}")
            if b:
                pts.append(john_arm.matrix_world @ b.head_local)
        if pts:
            knuckle_centers.append((side, sum(pts, Vector((0, 0, 0))) / len(pts)))

    for v in bm.verts:
        wp = mw @ v.co
        n_w = (mw.to_3x3() @ v.normal).normalized()
        extra = 0.0
        # Dorsal knuckle-guard stitched leather pad (+2.4mm on back of hand facing +Z/+Y outer!)
        for side, kc in knuckle_centers:
            if (wp.x > 0.0) == (side == "l"):
                d_kn = (wp - kc).length
                if d_kn < 0.048 and n_w.z > 0.25:
                    pad_w = math.exp(-((d_kn / 0.026) ** 2)) * min(1.0, (n_w.z - 0.25) / 0.45)
                    extra += 0.0024 * pad_w
        v.co = mwi @ (wp + n_w * (palm_thick + extra))

    # Smooth out MetaHuman fingernails into clean rounded leather glove fingertips!
    tip_verts = []
    for side in ("l", "r"):
        for pref in ("index", "middle", "ring", "pinky", "thumb"):
            b3 = john_arm.data.bones.get(f"{pref}_03_{side}")
            if b3:
                tip_p = john_arm.matrix_world @ b3.head_local
                for v in bm.verts:
                    if ((mw @ v.co) - tip_p).length < 0.028:
                        tip_verts.append(v)
    if tip_verts:
        uniq_tips = list(set(tip_verts))
        for _ in range(6):
            bmesh.ops.smooth_vert(bm, verts=uniq_tips, factor=0.58, use_axis_x=True, use_axis_y=True, use_axis_z=True)

    for f in bm.faces:
        f.material_index = 0
        f.smooth = True

    # 2. Construct DOUBLE-WALLED BEVELED LEATHER GAUNTLET CUFF + WRIST CINCH STRAP + WROUGHT-IRON BUCKLE
    #    on BOTH wrists cleanly sampled against John's actual forearm cross-section!
    for side, el, wr, alen, adir in (
        ("l", j_el_l, j_wr_l, alen_l, adir_l),
        ("r", j_el_r, j_wr_r, alen_r, adir_r),
    ):
        u_ax, v_ax, _ = make_ortho_frame(adir)
        n_seg = 32

        def sample_forearm_radii(t_val, extra_clear):
            rad_list = []
            center = el + adir * t_val
            for i in range(n_seg):
                ang = 2.0 * math.pi * i / n_seg
                rdir = u_ax * math.cos(ang) + v_ax * math.sin(ang)
                origin = center + rdir * 0.22
                loc, _, _, _ = body_bvh.ray_cast(origin, -rdir, 0.22)
                r_hit = (loc - center).dot(rdir) if loc is not None else 0.038
                rad_list.append(max(0.028, r_hit) + extra_clear)
            # Smooth radially so cuff forms a crisp stiffened leather oval (never bumpy!)
            for _ in range(6):
                rad_list = [
                    0.25 * rad_list[(i - 1) % n_seg] + 0.50 * rad_list[i] + 0.25 * rad_list[(i + 1) % n_seg]
                    for i in range(n_seg)
                ]
            return rad_list

        # Longitudinal cuff profile: (t_from_wrist, clearance_over_skin, is_inner_wall)
        # Starts snug at wrist (alen - 0.005) -> flares smoothly to proximal bell (alen - cuff_len) ->
        # rolls over a 5.5mm beveled leather lip -> returns 3.5cm INSIDE the bell for real solid depth!
        t_start = alen - 0.004
        t_end = alen - cuff_len
        prof_stations = [
            (t_start + 0.004, 0.0045),          # Distal tuck smoothly over glove wrist base
            (t_start,         0.0065),          # Snug wrist cuff seam
            (t_start - 0.022, 0.0095),          # Wrist cinch zone
            (t_start - 0.050, 0.0155),          # Mid-gauntlet flare
            (t_start - 0.085, cuff_flare * 0.92),
            (t_end + 0.006,   cuff_flare + 0.0020),  # Slight reinforced outer rim ridge
            (t_end,           cuff_flare + 0.0005),  # Beveled outer edge
            (t_end - 0.002,   cuff_flare - 0.0040),  # Rolled top lip
            (t_end + 0.003,   cuff_flare - 0.0060),  # Inner wall corner
            (t_end + 0.038,   0.0110),               # Deep dark interior return wall!
        ]

        cuff_rings = []
        for t_val, clr in prof_stations:
            rads = sample_forearm_radii(t_val, clr)
            center = el + adir * t_val
            ring = []
            for i in range(n_seg):
                ang = 2.0 * math.pi * i / n_seg
                rdir = u_ax * math.cos(ang) + v_ax * math.sin(ang)
                wp = center + rdir * rads[i]
                ring.append(bm.verts.new(mwi @ wp))
            cuff_rings.append(ring)

        for r_idx in range(len(cuff_rings) - 1):
            r0, r1 = cuff_rings[r_idx], cuff_rings[r_idx + 1]
            for i in range(n_seg):
                inext = (i + 1) % n_seg
                f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
                f.material_index = 0
                f.smooth = True

        # 3. Separate BEVELED LEATHER WRIST CINCH STRAP at t_strap = alen - 0.026 (width 2.0cm, +4.2mm proud!)
        t_strap = alen - 0.026
        strap_rads = sample_forearm_radii(t_strap, 0.0108)
        strap_prof = [
            (-0.010, 0.0000),
            (-0.009, 0.0038),
            (+0.009, 0.0038),
            (+0.010, 0.0000),
        ]
        strap_rings = []
        for dt, dr in strap_prof:
            center = el + adir * (t_strap + dt)
            ring = []
            for i in range(n_seg):
                ang = 2.0 * math.pi * i / n_seg
                rdir = u_ax * math.cos(ang) + v_ax * math.sin(ang)
                wp = center + rdir * (strap_rads[i] + dr)
                ring.append(bm.verts.new(mwi @ wp))
            strap_rings.append(ring)

        for k in range(len(strap_rings)):
            r0, r1 = strap_rings[k], strap_rings[(k + 1) % len(strap_rings)]
            for i in range(n_seg):
                inext = (i + 1) % n_seg
                f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
                f.material_index = 0
                f.smooth = True

        # 4. FORGED WROUGHT-IRON WRIST BUCKLE (material_index = 1) on outer-dorsal side of wrist strap!
        # Find the segment pointing most strongly toward +Z (dorsal back of forearm in A-pose)
        best_i = max(range(n_seg), key=lambda i: (u_ax * math.cos(2.0 * math.pi * i / n_seg) + v_ax * math.sin(2.0 * math.pi * i / n_seg)).z)
        ang_b = 2.0 * math.pi * best_i / n_seg
        out_n = (u_ax * math.cos(ang_b) + v_ax * math.sin(ang_b)).normalized()
        tan_b = adir.cross(out_n).normalized()
        b_center = el + adir * t_strap + out_n * (strap_rads[best_i] + 0.0046)
        b_rot = Matrix((
            (adir.x, tan_b.x, out_n.x, 0.0),
            (adir.y, tan_b.y, out_n.y, 0.0),
            (adir.z, tan_b.z, out_n.z, 0.0),
            (0.0, 0.0, 0.0, 1.0),
        ))

        def add_buckle_bar(local_off, local_size):
            res = bmesh.ops.create_cube(bm, size=1.0)
            m = mwi @ Matrix.Translation(b_center) @ b_rot @ Matrix.Translation(local_off) @ Matrix.Diagonal((local_size[0], local_size[1], local_size[2], 1.0))
            bmesh.ops.transform(bm, matrix=m, verts=res["verts"])
            for f in {f for v in res["verts"] for f in v.link_faces}:
                f.material_index = 1
                f.smooth = False

        # Rectangular forged iron buckle frame (2.4cm x 2.0cm x 4.5mm) + center prong
        add_buckle_bar((+0.011, 0.0, 0.0), (0.004, 0.022, 0.0045))
        add_buckle_bar((-0.011, 0.0, 0.0), (0.004, 0.022, 0.0045))
        add_buckle_bar((0.0, +0.0095, 0.0), (0.024, 0.004, 0.0045))
        add_buckle_bar((0.0, -0.0095, 0.0), (0.024, 0.004, 0.0045))
        add_buckle_bar((0.0, 0.0, 0.0012), (0.003, 0.016, 0.003))

    # Assign BOTH material slots BEFORE bm.to_mesh() so material_index=1 (wrought-iron buckle) is preserved!
    gloves.data.materials.clear()
    for mname, rgba, rough, met in (
        ("MI_Ashen_WornLeather", (0.075, 0.048, 0.032, 1.0), 0.62, 0.0),
        ("MI_Ashen_WroughtIron", (0.10, 0.105, 0.115, 1.0), 0.36, 0.90),
    ):
        mt = bpy.data.materials.new(mname)
        mt.use_nodes = True
        bsdf = mt.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = rgba
            bsdf.inputs["Roughness"].default_value = rough
            bsdf.inputs["Metallic"].default_value = met
        gloves.data.materials.append(mt)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(gloves.data)
    bm.free()
    gloves.data.update()

    # Clean continuous Smart UV projection (3.5x fine supple leather grain scale!)
    bpy.ops.object.select_all(action="DESELECT")
    gloves.select_set(True)
    bpy.context.view_layer.objects.active = gloves
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(55.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")
    uv_layer = gloves.data.uv_layers.active
    if uv_layer:
        for loop in uv_layer.data:
            loop.uv *= 3.5

    # Bake world transform and transfer exact native MetaHuman hand/wrist/forearm weights
    mw_g = gloves.matrix_world.copy()
    gloves.matrix_world = Matrix.Identity(4)
    for v in gloves.data.vertices:
        v.co = mw_g @ v.co
    gloves.data.update()

    transfer_weights_from_body(gloves, john_body, john_arm, smooth_iters=1)
    bind_and_export_skm(gloves, john_arm, out_fbx)
    return gloves


# ==============================================================================
# BUILDER 3: native_trousers (Tailored Medieval Wool Trousers — ZERO ROG!)
# ==============================================================================
def build_native_trousers(item, john_arm, john_body, body_bvh):
    """
    Tailored Medieval Wool Trousers derived natively from John_MasterBody:
      - Authentic medieval woven-wool thigh & hip ease (+12mm) + soft seat/crotch drop (-18mm)
        so they look like real medieval trousers (NEVER spandex/leggings!).
      - Layer 1 lower-calf taper below Z=0.39m (+2.5mm) so Layer 2 Boots slide cleanly over them!
      - 100% native MetaHuman pelvis/thigh/calf weights (zero knee collapse, zero hip gaps!).
    """
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    params = item.get("params", {})
    top_z = float(params.get("top_z_m", 1.07))
    bot_z = float(params.get("bottom_z_m", 0.21))
    calf_taper_z = float(params.get("calf_taper_z_m", 0.39))
    thigh_ease = float(params.get("thigh_ease_m", 0.012))

    pants_data = john_body.data.copy()
    pants_data.name = f"{item['ue_asset_name']}_Mesh"
    pants = bpy.data.objects.new(item["ue_asset_name"], pants_data)
    bpy.context.scene.collection.objects.link(pants)
    pants.matrix_world = john_body.matrix_world.copy()

    mw = pants.matrix_world
    mwi = mw.inverted()
    bm = bmesh.new()
    bm.from_mesh(pants.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    # Strictly keep ONLY pelvis/legs (|X| < 0.34m) — NEVER capture A-pose hanging hands at |X| > 0.45m!
    keep_verts = {v.index for v in bm.verts if bot_z <= (mw @ v.co).z <= top_z and abs((mw @ v.co).x) < 0.34}
    del_faces = [f for f in bm.faces if not all(v.index in keep_verts for v in f.verts)]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")

    j_pel = bpos(john_arm, "pelvis")
    j_cf_l, j_ft_l = bpos(john_arm, "calf_l"), bpos(john_arm, "foot_l")
    j_cf_r, j_ft_r = bpos(john_arm, "calf_r"), bpos(john_arm, "foot_r")

    bm.normal_update()
    for v in bm.verts:
        wp = mw @ v.co
        n_w = (mw.to_3x3() @ v.normal).normalized()
        z = wp.z

        if z < calf_taper_z:
            # Smoothly taper from relaxed knee/calf ease down to strict Layer 1 (+2.5mm) inside boots!
            u = min(1.0, max(0.0, (calf_taper_z - z) / max(calf_taper_z - bot_z, 1e-4)))
            u_s = u * u * (3.0 - 2.0 * u)
            thick = 0.0085 * (1.0 - u_s) + 0.0025 * u_s
            wp_new = wp + n_w * thick
        else:
            # Relaxed tailored wool trouser ease: +12mm across hips/thighs tapering gently to +8.5mm at knees
            u_th = min(1.0, max(0.0, (z - calf_taper_z) / max(top_z - calf_taper_z, 1e-4)))
            thick = 0.0085 + (thigh_ease - 0.0085) * math.sin(min(1.0, u_th * 1.15) * math.pi * 0.5)
            # Soft vertical woven drape fullness (prevents skin-tight spandex look around thighs & seat!)
            wp_new = wp + n_w * thick
            # Relax anatomical crotch/seat line downward gently (-18mm) so wool trousers hang naturally
            if 0.74 <= z <= 0.94 and abs(wp.x) < 0.11:
                crotch_w = math.exp(-((abs(wp.x) / 0.055) ** 2)) * math.exp(-(((z - 0.83) / 0.065) ** 2))
                wp_new.z -= 0.018 * crotch_w
                # Slightly bridge inner thigh groove so it reads as draped wool cloth, not body paint
                wp_new.y += 0.004 * crotch_w
        v.co = mwi @ wp_new

    # Gentle Laplacian fabric smoothing on upper thighs/hips/seat to turn anatomical muscle valleys into draped wool
    cloth_verts = [v for v in bm.verts if 0.42 <= (mw @ v.co).z <= (top_z - 0.02)]
    if cloth_verts:
        for _ in range(4):
            bmesh.ops.smooth_vert(bm, verts=cloth_verts, factor=0.45, use_axis_x=True, use_axis_y=True, use_axis_z=True)

    bm.normal_update()
    for f in bm.faces:
        f.material_index = 0
        f.smooth = True
    bm.to_mesh(pants.data)
    bm.free()
    pants.data.update()

    # Bake world transform
    mw_p = pants.matrix_world.copy()
    pants.matrix_world = Matrix.Identity(4)
    for v in pants.data.vertices:
        v.co = mw_p @ v.co
    pants.data.update()

    # Enforce strict body clearance above boots while keeping calves strictly Layer 1 tucked inside boots!
    smooth_clearance_push(pants, body_bvh, 0.0065, filter_fn=lambda wp: wp.z > calf_taper_z, smooth_iters=2)
    smooth_clearance_push(pants, body_bvh, 0.0022, filter_fn=lambda wp: wp.z <= calf_taper_z, smooth_iters=1)

    # Clean single material + continuous wool-weave UVs (4x fine woven wool texture scale)
    pants.data.materials.clear()
    mt = bpy.data.materials.new("MI_Ashen_WoolTrousers")
    mt.use_nodes = True
    bsdf = mt.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (0.14, 0.145, 0.13, 1.0)
        bsdf.inputs["Roughness"].default_value = 0.88
    pants.data.materials.append(mt)

    bpy.ops.object.select_all(action="DESELECT")
    pants.select_set(True)
    bpy.context.view_layer.objects.active = pants
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(60.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")
    uv_layer = pants.data.uv_layers.active
    if uv_layer:
        for loop in uv_layer.data:
            loop.uv *= 4.0

    transfer_weights_from_body(
        pants, john_body, john_arm,
        exclude_prefixes=("head", "neck_", "clavicle_", "upperarm_", "lowerarm_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "ball_", "toe"),
        smooth_iters=2,
    )
    bind_and_export_skm(pants, john_arm, out_fbx)
    return pants


# ==============================================================================
# BUILDER 4: rigid_boots (Universal Flat Z=0 Sole + 6-Bone "No Rubber Steel")
# ==============================================================================
def build_rigid_boots(item, john_arm, john_body, body_bvh):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])

    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=raw_fbx, global_scale=1.0)
    new_objs = [o for o in bpy.data.objects if o not in before]
    src_arm = next((o for o in new_objs if o.type == "ARMATURE"), None)
    boots = next(o for o in new_objs if o.type == "MESH")
    boots.name = item["ue_asset_name"]

    mw_orig = boots.matrix_world.copy()
    boots.modifiers.clear()
    boots.parent = None
    boots.matrix_world = mw_orig
    bpy.ops.object.select_all(action="DESELECT")
    boots.select_set(True)
    bpy.context.view_layer.objects.active = boots
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)

    for side in ("l", "r"):
        sign = 1.0 if side == "l" else -1.0
        j_ft = bpos(john_arm, f"foot_{side}")
        j_bl = bpos(john_arm, f"ball_{side}")
        side_vs = [v for v in boots.data.vertices if (v.co.x * sign) >= -0.002]
        if not side_vs:
            continue
        z_min = min(v.co.z for v in side_vs)
        if src_arm and f"foot_{side}" in src_arm.data.bones and f"ball_{side}" in src_arm.data.bones:
            r_ft = src_arm.matrix_world @ src_arm.data.bones[f"foot_{side}"].head_local
            r_bl = src_arm.matrix_world @ src_arm.data.bones[f"ball_{side}"].head_local
            foot_scale_y = min(1.26, max(1.12, (abs(j_bl.y - j_ft.y) / max(abs(r_bl.y - r_ft.y), 1e-4)) * 1.12))
            foot_scale_x, foot_scale_z = 1.11, 1.12
            for v in side_vs:
                nx = j_ft.x + (v.co.x - r_ft.x) * foot_scale_x
                ny = j_ft.y + (v.co.y - r_ft.y) * foot_scale_y - 0.008
                nz = (v.co.z - z_min) * foot_scale_z
                if nz > 0.16:
                    u_top = min(1.0, (nz - 0.16) / 0.12)
                    cf = bpos(john_arm, f"calf_{side}")
                    rad = Vector((nx - cf.x, ny - cf.y, 0.0))
                    if rad.length > 1e-4:
                        nx += rad.normalized().x * 0.007 * u_top
                        ny += rad.normalized().y * 0.007 * u_top
                v.co = Vector((nx, ny, nz))
        else:
            # Generic unrigged Meshy/sculpted boot pair onboarding: align bounding box to John's foot_l/r + flat Z=0!
            xs = [v.co.x for v in side_vs]
            ys = [v.co.y for v in side_vs]
            zs = [v.co.z for v in side_vs]
            cx = 0.5 * (min(xs) + max(xs))
            cy = 0.5 * (min(ys) + max(ys))
            h_src = max(zs) - z_min
            len_src = max(ys) - min(ys)
            target_h = 0.365
            target_len = 0.305
            sz = target_h / max(h_src, 1e-4)
            sy = target_len / max(len_src, 1e-4)
            sx = 0.5 * (sy + sz)
            for v in side_vs:
                nx = j_ft.x + (v.co.x - cx) * sx
                ny = (0.5 * (j_ft.y + j_bl.y) - 0.015) + (v.co.y - cy) * sy
                nz = (v.co.z - z_min) * sz
                v.co = Vector((nx, ny, nz))

    boots.data.update()
    if src_arm:
        bpy.data.objects.remove(src_arm, do_unlink=True)

    smooth_clearance_push(boots, body_bvh, 0.0100, filter_fn=lambda wp: wp.z > 0.015, smooth_iters=2)

    # Strict 6-bone "No Rubber Steel" rigid heel/sole/ankle skinning
    boots.vertex_groups.clear()
    vg_map = {bn: boots.vertex_groups.new(name=bn) for bn in ("calf_l", "foot_l", "ball_l", "calf_r", "foot_r", "ball_r")}
    for side in ("l", "r"):
        sign = 1.0 if side == "l" else -1.0
        j_bl = bpos(john_arm, f"ball_{side}")
        for v in boots.data.vertices:
            if (v.co.x * sign) < -0.002:
                continue
            p = v.co
            if p.z < 0.105 and p.y < j_bl.y + 0.015:
                u_ball = min(1.0, max(0.0, (j_bl.y + 0.015 - p.y) / 0.045))
                u_ball = u_ball * u_ball * (3.0 - 2.0 * u_ball)
                vg_map[f"ball_{side}"].add([v.index], u_ball, "REPLACE")
                if 1.0 - u_ball > 1e-4:
                    vg_map[f"foot_{side}"].add([v.index], 1.0 - u_ball, "REPLACE")
            elif p.z > 0.120:
                u_calf = min(1.0, max(0.0, (p.z - 0.120) / 0.110))
                u_calf = u_calf * u_calf * (3.0 - 2.0 * u_calf)
                vg_map[f"calf_{side}"].add([v.index], u_calf, "REPLACE")
                if 1.0 - u_calf > 1e-4:
                    vg_map[f"foot_{side}"].add([v.index], 1.0 - u_calf, "REPLACE")
            else:
                vg_map[f"foot_{side}"].add([v.index], 1.0, "REPLACE")

    bind_and_export_skm(boots, john_arm, out_fbx)
    return boots


# ==============================================================================
# BUILDER 5: native_belt (Contoured Oiled-Leather Sword Belt + Forged Buckle)
# ==============================================================================
def build_native_belt(item, john_arm, ref_chest_obj):
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    params = item.get("params", {})
    belt_z = float(params.get("belt_z_m", 1.025))
    belt_half_h = 0.025
    belt_thick = 0.007
    n_seg = 48

    gamb_bvh = make_bvh(ref_chest_obj)
    pel = bpos(john_arm, "pelvis")
    cx, cy = 0.0, pel.y - 0.015

    radii = []
    for i in range(n_seg):
        ang = 2.0 * math.pi * i / n_seg
        dx, dy = math.cos(ang), math.sin(ang)
        loc, _, _, _ = gamb_bvh.ray_cast(Vector((cx + dx * 0.45, cy + dy * 0.45, belt_z)), Vector((-dx, -dy, 0.0)), 0.40)
        hit_r = Vector((loc.x - cx, loc.y - cy, 0.0)).length if loc is not None else 0.195
        radii.append(hit_r + 0.0035)

    for _ in range(5):
        radii = [0.25 * radii[(i - 1) % n_seg] + 0.50 * radii[i] + 0.25 * radii[(i + 1) % n_seg] for i in range(n_seg)]
    for i in range(n_seg):
        ang = 2.0 * math.pi * i / n_seg
        dx, dy = math.cos(ang), math.sin(ang)
        loc, _, _, _ = gamb_bvh.ray_cast(Vector((cx + dx * 0.45, cy + dy * 0.45, belt_z)), Vector((-dx, -dy, 0.0)), 0.40)
        if loc is not None:
            r_g = Vector((loc.x - cx, loc.y - cy, 0.0)).length + 0.0025
            if radii[i] < r_g:
                radii[i] = r_g

    bm = bmesh.new()
    ch = 0.0022
    prof = [
        (0.0,              -belt_half_h),
        (belt_thick - ch,  -belt_half_h),
        (belt_thick,       -belt_half_h + ch),
        (belt_thick,       +belt_half_h - ch),
        (belt_thick - ch,  +belt_half_h),
        (0.0,              +belt_half_h),
    ]
    rings = []
    for i in range(n_seg):
        ang = 2.0 * math.pi * i / n_seg
        dx, dy = math.cos(ang), math.sin(ang)
        r0 = radii[i]
        rings.append([bm.verts.new(Vector((cx + dx * (r0 + dr), cy + dy * (r0 + dr), belt_z + dz))) for dr, dz in prof])

    np = len(prof)
    for i in range(n_seg):
        r0, r1 = rings[i], rings[(i + 1) % n_seg]
        for k in range(np):
            kn = (k + 1) % np
            f = bm.faces.new((r0[k], r1[k], r1[kn], r0[kn]))
            f.material_index = 0
            f.smooth = True

    front_idx = int(round(0.75 * n_seg)) % n_seg
    fy = cy - (radii[front_idx] + belt_thick + 0.003)

    def add_box(center, size, mat_idx):
        res = bmesh.ops.create_cube(bm, size=1.0)
        m = Matrix.Translation(center) @ Matrix.Diagonal((size[0], size[1], size[2], 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=res["verts"])
        for f in {f for v in res["verts"] for f in v.link_faces}:
            f.material_index = mat_idx

    add_box((cx, fy, belt_z + 0.026), (0.064, 0.011, 0.009), 1)
    add_box((cx, fy, belt_z - 0.026), (0.064, 0.011, 0.009), 1)
    add_box((cx - 0.028, fy, belt_z), (0.009, 0.011, 0.060), 1)
    add_box((cx + 0.028, fy, belt_z), (0.009, 0.011, 0.060), 1)
    add_box((cx - 0.004, fy - 0.003, belt_z), (0.030, 0.006, 0.006), 1)
    add_box((cx + 0.052, fy + 0.003, belt_z), (0.016, 0.014, 0.056), 0)
    r_left = radii[0] + belt_thick + 0.002
    add_box((cx + r_left, cy + 0.015, belt_z), (0.012, 0.036, 0.058), 1)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(item["ue_asset_name"])
    bm.to_mesh(mesh)
    bm.free()
    belt_obj = bpy.data.objects.new(item["ue_asset_name"], mesh)
    bpy.context.scene.collection.objects.link(belt_obj)

    for mname, rgba, rough, met in (
        ("MI_Ashen_WornLeather", (0.055, 0.035, 0.022, 1.0), 0.62, 0.0),
        ("MI_Ashen_WroughtIron", (0.09, 0.095, 0.105, 1.0), 0.36, 0.90),
    ):
        mt = bpy.data.materials.new(mname)
        mt.use_nodes = True
        bsdf = mt.node_tree.nodes.get("Principled BSDF")
        if bsdf:
            bsdf.inputs["Base Color"].default_value = rgba
            bsdf.inputs["Roughness"].default_value = rough
            bsdf.inputs["Metallic"].default_value = met
        belt_obj.data.materials.append(mt)

    bpy.ops.object.select_all(action="DESELECT")
    belt_obj.select_set(True)
    bpy.context.view_layer.objects.active = belt_obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.cube_project(cube_size=0.35)
    bpy.ops.object.mode_set(mode="OBJECT")

    transfer_weights_from_body(
        belt_obj, ref_chest_obj, john_arm,
        exclude_prefixes=("head", "neck_", "clavicle_", "upperarm_", "lowerarm_", "hand_", "thumb_", "index_", "middle_", "ring_", "pinky_", "calf_", "foot_", "ball_", "toe"),
        smooth_iters=4,
    )
    bind_and_export_skm(belt_obj, john_arm, out_fbx)
    return belt_obj


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only_item = None
    if "--item" in argv:
        only_item = argv[argv.index("--item") + 1]

    with open(CATALOG_JSON, "r", encoding="utf-8") as f:
        catalog = json.load(f)

    bpy.ops.wm.open_mainfile(filepath=MANNEQUIN_BLEND)
    john_arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    john_body = bpy.data.objects["John_MasterBody"]
    bpy.context.scene.frame_set(1)
    bpy.context.view_layer.update()
    body_bvh = make_bvh(john_body)

    built_by_row = {}
    items = catalog.get("items", [])
    # Always build chest items before belts that contour around them
    order = sorted(items, key=lambda it: 1 if it.get("blender_builder") == "native_belt" else 0)
    for item in order:
        row = item["row_name"]
        if only_item and row != only_item:
            # Still build chest ref if belt was specifically requested
            if not (only_item == "Starter_Belt" and row == "Meshy_Gambeson"):
                continue
        btype = item.get("blender_builder", "")
        if btype == "meshy_upper":
            built_by_row[row] = build_meshy_upper(item, john_arm, john_body, body_bvh)
        elif btype == "native_gauntlets":
            built_by_row[row] = build_native_gauntlets(item, john_arm, john_body, body_bvh)
        elif btype == "native_trousers":
            built_by_row[row] = build_native_trousers(item, john_arm, john_body, body_bvh)
        elif btype == "rigid_boots":
            built_by_row[row] = build_rigid_boots(item, john_arm, john_body, body_bvh)
        elif btype == "native_belt":
            ref_row = item.get("params", {}).get("attach_to_chest_row", "Meshy_Gambeson")
            ref_obj = built_by_row.get(ref_row, john_body)
            built_by_row[row] = build_native_belt(item, john_arm, ref_obj)
        elif btype == "gothic_plate_chest":
            built_by_row[row] = climber_builders.build_gothic_plate_chest(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "gothic_plate_gauntlets":
            built_by_row[row] = climber_builders.build_gothic_plate_gauntlets(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "gothic_plate_legs":
            built_by_row[row] = climber_builders.build_gothic_plate_legs(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "gothic_plate_boots":
            built_by_row[row] = climber_builders.build_gothic_plate_boots(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "gothic_plate_helm":
            built_by_row[row] = climber_builders.build_gothic_plate_helm(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "kettle_helm":
            built_by_row[row] = climber_builders.build_kettle_helm(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "frontier_hood":
            built_by_row[row] = climber_builders.build_frontier_hood(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "pyro_mask_hood":
            built_by_row[row] = climber_builders.build_pyro_mask_hood(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm)
        elif btype == "reuse_fbx":
            print(f"ONBOARD_REUSE: {row} (reuses {item['output_fbx']})")
        else:
            print(f"ONBOARD_SKIP: {row} (unknown builder '{btype}')")

    print(f"ONBOARD_GEAR_COMPLETE: built={list(built_by_row.keys())}")


if __name__ == "__main__":
    main()
