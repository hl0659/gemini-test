"""
Ashen Spire — Modular First-Person Sleeve & Gauntlet Sets (Stage 2 Pillar 2, Pass 3)
====================================================================================
Builds 3 high-craft modular First-Person arm meshes sharing the EXACT canonical
`SKM_FP_KnightArms_Skeleton`:
  1. SKM_FP_Arms_VillageCloth   — Bare hands + subtle wrist twine + rolled oatmeal-linen forearm cuff
  2. SKM_FP_Arms_RecruitLeather — Supple dark-leather gloves + fitted riveted leather vambrace + gambeson
  3. SKM_FP_Arms_MageWraps      — Wrapped linen hands w/ bare fingertips + flush spiral forearm bandages + etched bronze wrist bracer + flared caster sleeve

Uses the EXACT strict Z-lane finger skinning & 1:1 anatomical hand scale from
`build_fp_knight_arms_anims.py` so every finger curls identically around the Longsword
hilt & Heater Shield straps with ZERO splayed fingers, ZERO floating torus rings, and
smooth organic shading. Renders a 2-row QA sheet (Top: 92-deg FP READY view; Bottom:
close-up 3/4 forearm & hand view) -> `ArtSource/QA/fp_modular_sleeves_qa.png`.
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import ashen_normalize_qa as qa
import build_fp_knight_arms_anims as fp
import build_gothic_wall_bay as bay


def build_canonical_fp_armature():
    scene = bpy.context.scene
    qa.set_metric_scene(scene)
    scene.render.fps = 60

    arm_data = bpy.data.armatures.new("SK_FP_KnightArms")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    eb = arm_data.edit_bones

    def add_bone(name, head, tail, parent=None, roll=0.0):
        b = eb.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        b.roll = roll
        if parent:
            b.parent = parent
        return b

    b_root = add_bone("root", (0.0, 0.0, 0.0), (0.0, 0.0, 0.18))
    b_spine = add_bone("spine_fp", (0.0, -0.04, 0.24), (0.0, -0.04, 0.44), b_root)

    b_clav_r = add_bone("clavicle_r", (0.05, -0.04, 0.38), fp.SHOULDER_R, b_spine)
    b_uarm_r = add_bone("upperarm_r", fp.SHOULDER_R, fp.ELBOW_R, b_clav_r)
    b_larm_r = add_bone("lowerarm_r", fp.ELBOW_R, fp.WRIST_R, b_uarm_r)
    b_hand_r = add_bone("hand_r", fp.WRIST_R, fp.HAND_END_R, b_larm_r)
    add_bone("weapon_r", fp.WEAPON_R, fp.WEAPON_R + Vector((0.0, 0.0, 0.22)), b_hand_r, roll=0.0)

    b_clav_l = add_bone("clavicle_l", (-0.05, -0.04, 0.38), fp.SHOULDER_L, b_spine)
    b_uarm_l = add_bone("upperarm_l", fp.SHOULDER_L, fp.ELBOW_L, b_clav_l)
    b_larm_l = add_bone("lowerarm_l", fp.ELBOW_L, fp.WRIST_L, b_uarm_l)
    b_hand_l = add_bone("hand_l", fp.WRIST_L, fp.HAND_END_L, b_larm_l)
    add_bone("shield_l", fp.SHIELD_L, fp.SHIELD_L + Vector((0.0, 0.0, 0.22)), b_larm_l, roll=0.0)

    finger_local_segs = {"r": {}, "l": {}}
    mount_r = fp._gauntlet_mount_matrix(fp.ELBOW_R, fp.WRIST_R)
    mount_l = fp._gauntlet_mount_matrix(fp.ELBOW_L, fp.WRIST_L)

    for side_str, hand_bone, l_lower, mount_m, sgn in (
        ("r", b_hand_r, fp.L_LOWER_R, mount_r, 1.0),
        ("l", b_hand_l, fp.L_LOWER_L, mount_l, -1.0),
    ):
        for fname, raw_pts in fp.RAW_FINGER_CHAINS.items():
            loc_pts = []
            for rp in raw_pts:
                pl = fp.raw_to_gauntlet_local(Vector(rp), l_lower)
                pl.x *= sgn
                loc_pts.append(pl)
            parent_b = hand_bone
            for pi in range(3):
                bname = f"{fname}_0{pi + 1}_{side_str}"
                w0 = mount_m @ loc_pts[pi]
                w1 = mount_m @ loc_pts[pi + 1]
                parent_b = add_bone(bname, w0, w1, parent_b)
                finger_local_segs[side_str][bname] = (loc_pts[pi].copy(), loc_pts[pi + 1].copy())

    bpy.ops.object.mode_set(mode="OBJECT")
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "QUATERNION"

    return arm_obj, finger_local_segs


def _orthonormal_frame(tangent, hint=Vector((0.0, 0.0, 1.0))):
    t = tangent.normalized()
    h = hint if abs(t.dot(hint)) < 0.92 else Vector((1.0, 0.0, 0.0))
    x = h.cross(t).normalized()
    y = t.cross(x).normalized()
    return x, y, t


def _add_lofted_tube(
    bm, uv_layer, vert_weights, centers, radii_x, radii_y, weights_per_ring,
    segs=22, mat_idx=0, cap_start=True, cap_end=True,
    crease_amp=0.0, crease_freq=5.0, spiral_twist=0.0, uv_v_scale=4.0,
):
    rings = []
    n_rings = len(centers)
    cum_len = 0.0
    prev_x = None

    for ri in range(n_rings):
        c = centers[ri]
        if ri > 0:
            cum_len += (c - centers[ri - 1]).length
        if ri == 0:
            tang = (centers[1] - centers[0]).normalized()
        elif ri == n_rings - 1:
            tang = (centers[-1] - centers[-2]).normalized()
        else:
            tang = (centers[ri + 1] - centers[ri - 1]).normalized()

        if prev_x is None:
            xd, yd, _ = _orthonormal_frame(tang)
        else:
            xd = prev_x - tang * prev_x.dot(tang)
            if xd.length < 1e-5:
                xd, yd, _ = _orthonormal_frame(tang)
            else:
                xd.normalize()
                yd = tang.cross(xd).normalized()
        prev_x = xd

        rx, ry = radii_x[ri], radii_y[ri]
        w_dict = weights_per_ring[ri]
        v_coord = cum_len * uv_v_scale
        ring = []
        for si in range(segs):
            u = float(si) / float(segs)
            ang = 2.0 * math.pi * u
            ridge = 1.0
            if crease_amp > 0.0:
                ridge += crease_amp * math.sin(ang * crease_freq + cum_len * spiral_twist)
            p = c + (xd * (math.cos(ang) * rx * ridge) + yd * (math.sin(ang) * ry * ridge))
            v = bm.verts.new(p)
            ring.append((v, u, v_coord))
            vert_weights.append(dict(w_dict))
        rings.append(ring)

    for ri in range(n_rings - 1):
        rA, rB = rings[ri], rings[ri + 1]
        for si in range(segs):
            sn = (si + 1) % segs
            u0 = rA[si][1]
            u1 = 1.0 if sn == 0 else rA[sn][1]
            try:
                f = bm.faces.new((rA[si][0], rA[sn][0], rB[sn][0], rB[si][0]))
                f.material_index = mat_idx
                f.smooth = True
                uvs = [(u0, rA[si][2]), (u1, rA[sn][2]), (u1, rB[sn][2]), (u0, rB[si][2])]
                for loop, uv in zip(f.loops, uvs):
                    loop[uv_layer].uv = uv
            except ValueError:
                pass

    if cap_start:
        c0 = bm.verts.new(centers[0])
        vert_weights.append(dict(weights_per_ring[0]))
        r0 = rings[0]
        for si in range(segs):
            sn = (si + 1) % segs
            try:
                f = bm.faces.new((r0[sn][0], r0[si][0], c0))
                f.material_index = mat_idx
                f.smooth = True
                for loop in f.loops:
                    loop[uv_layer].uv = (0.5, 0.5)
            except ValueError:
                pass

    if cap_end:
        c1 = bm.verts.new(centers[-1])
        vert_weights.append(dict(weights_per_ring[-1]))
        r1 = rings[-1]
        for si in range(segs):
            sn = (si + 1) % segs
            try:
                f = bm.faces.new((r1[si][0], r1[sn][0], c1))
                f.material_index = mat_idx
                f.smooth = True
                for loop in f.loops:
                    loop[uv_layer].uv = (0.5, 0.5)
            except ValueError:
                pass


def _add_flush_strap(bm, uv_layer, vert_weights, p0, p1, r0, r1, w_dict, mat_idx, segs=22):
    """Subtle, flush-fitted leather/bronze strap band (+2.5mm proud, never a floating torus)."""
    t_vec = p1 - p0
    pts = [p0, p0 + t_vec * 0.18, p0 + t_vec * 0.82, p1]
    r_inner0, r_inner1 = r0 - 0.0022, r1 - 0.0022
    rx = [r_inner0, r0, r1, r_inner1]
    ry = [v * 0.94 for v in rx]
    _add_lofted_tube(
        bm, uv_layer, vert_weights, pts, rx, ry,
        [w_dict] * 4, segs=segs, mat_idx=mat_idx,
        cap_start=False, cap_end=False, uv_v_scale=6.0,
    )


def _add_sculpted_hand_exact_skin(
    bm_dst, uv_dst, vert_weights, raw_hand_bm,
    side_str, l_lower, mount_m, sgn, finger_local_segs,
    hand_mat_idx, fingertip_mat_idx=None, smooth_iters=2, y_cutoff_from_wrist=-0.022,
):
    """
    Uses the EXACT 1:1 anatomical hand scale & strict Z-lane finger partition from
    `build_fp_knight_arms_anims.py` (lines 350-425) so finger wrap onto the Longsword hilt
    is 100% identical to SKM_FP_KnightArms with smooth organic shading and zero splayed fingers!
    """
    if fingertip_mat_idx is None:
        fingertip_mat_idx = hand_mat_idx

    side_bm = raw_hand_bm.copy()
    side_bm.verts.ensure_lookup_table()
    uv_src = side_bm.loops.layers.uv.active

    # Trim flared steel gauntlet bell cleanly past the wrist crease
    y_min = l_lower + 0.004
    for v in side_bm.verts:
        pl = fp.raw_to_gauntlet_local(v.co, l_lower)
        pl.x *= sgn
        v.co = pl

    drop_faces = [f for f in side_bm.faces if all(v.co.y < y_min for v in f.verts)]
    if drop_faces:
        bmesh.ops.delete(side_bm, geom=drop_faces, context="FACES")
    loose_v = [v for v in side_bm.verts if not v.link_faces]
    if loose_v:
        bmesh.ops.delete(side_bm, geom=loose_v, context="VERTS")

    # Gentle smoothing ONLY (2 iterations) to soften plate bevels without losing hand anatomy
    for _ in range(smooth_iters):
        bmesh.ops.smooth_vert(side_bm, verts=list(side_bm.verts), factor=0.28, use_axis_x=True, use_axis_y=True, use_axis_z=True)

    # 1) Seal wrist rim smoothly onto exact forearm wrist radius (ZERO outward-flaring steel skirt!)
    for v in side_bm.verts:
        dy = v.co.y - l_lower
        if dy < 0.042:
            t_seal = max(0.0, min(1.0, (0.042 - dy) / 0.042))
            t_seal = t_seal * t_seal * (3.0 - 2.0 * t_seal)
            # Target organic wrist ellipse centered at (0, z=0) with rx=0.032, rz=0.035
            ang = math.atan2(v.co.z, v.co.x)
            tgt_x = math.cos(ang) * 0.032
            tgt_z = math.sin(ang) * 0.035
            v.co.x = v.co.x * (1.0 - 0.85 * t_seal) + tgt_x * (0.85 * t_seal)
            v.co.z = v.co.z * (1.0 - 0.85 * t_seal) + tgt_z * (0.85 * t_seal)

    # 2) Progressively wrap the 4 fingers around the cylindrical sword hilt (-0.024*sgn, l_lower+0.088)
    #    so proximal/middle/distal phalanges curl back toward the palm (-Y) instead of splaying sideways!
    mcp_y = l_lower + 0.088
    for v in side_bm.verts:
        z_raw = v.co.z / 0.33
        if v.co.y > mcp_y and z_raw < 0.155:
            u_f = max(0.0, min(1.0, (v.co.y - mcp_y) / 0.115))
            # Progressive curl up to ~86 deg around the hilt center so tips tuck snugly onto the grip!
            curl_ang = math.radians(86.0 * (u_f ** 1.25))
            lx = (v.co.x * sgn) - (-0.014)
            ly = v.co.y - mcp_y
            c, s = math.cos(curl_ang), math.sin(curl_ang)
            nx = lx * c - ly * s
            ny = lx * s + ly * c
            v.co.x = (nx - 0.014) * sgn
            v.co.y = mcp_y + ny

    side_bm.verts.ensure_lookup_table()
    loc_coords = [v.co.copy() for v in side_bm.verts]

    for v in side_bm.verts:
        v.co = mount_m @ v.co

    if sgn < 0.0:
        bmesh.ops.reverse_faces(side_bm, faces=side_bm.faces)
    bmesh.ops.recalc_face_normals(side_bm, faces=side_bm.faces)

    f_segs = finger_local_segs[side_str]

    def _chain_weights(pl_pt, fname):
        b_hand = f"hand_{side_str}"
        b1, b2, b3 = f"{fname}_01_{side_str}", f"{fname}_02_{side_str}", f"{fname}_03_{side_str}"
        s0, s1, s2 = f_segs[b1], f_segs[b2], f_segs[b3]
        knots = [s0[0], s0[1], s1[1], s2[1]]
        best_u, best_d = 0.0, 1e9
        for k in range(3):
            a, b = knots[k], knots[k + 1]
            ab = b - a
            ab2 = max(ab.length_squared, 1e-10)
            t = max(0.0, min(1.0, (pl_pt - a).dot(ab) / ab2))
            d = (pl_pt - (a + ab * t)).length
            if d < best_d:
                best_d, best_u = d, k + t
        out_w = {}
        if best_u < 0.25:
            t = max(0.0, min(1.0, best_u / 0.25))
            out_w[b_hand] = 1.0 - t
            out_w[b1] = t
        elif best_u < 0.80:
            out_w[b1] = 1.0
        elif best_u < 1.20:
            t = (best_u - 0.80) / 0.40
            out_w[b1] = 1.0 - t
            out_w[b2] = t
        elif best_u < 1.80:
            out_w[b2] = 1.0
        elif best_u < 2.20:
            t = (best_u - 1.80) / 0.40
            out_w[b2] = 1.0 - t
            out_w[b3] = t
        else:
            out_w[b3] = 1.0
        return {k: v for k, v in out_w.items() if v > 1e-4}, (best_u >= 1.85)

    v_map = {}
    v_is_tip = {}
    for vi, v in enumerate(side_bm.verts):
        nv = bm_dst.verts.new(v.co)
        v_map[v.index] = nv
        pl = loc_coords[vi]
        y = pl.y
        z_raw = pl.z / 0.33  # exact inverse of radial_scale=0.33 (identical to SKM_FP_KnightArms!)
        is_tip = False
        w = {}
        if y < l_lower - 0.015:
            w[f"lowerarm_{side_str}"] = 1.0
        elif y < l_lower + 0.012:
            t = (y - (l_lower - 0.015)) / 0.027
            w[f"lowerarm_{side_str}"] = 1.0 - t
            w[f"hand_{side_str}"] = t
        elif z_raw > 0.155 and y > l_lower + 0.010 and y < l_lower + 0.135:
            w, is_tip = _chain_weights(pl, "thumb")
        elif y > l_lower + 0.088:
            if z_raw >= 0.035:
                fname = "index"
            elif z_raw >= -0.095:
                fname = "middle"
            elif z_raw >= -0.205:
                fname = "ring"
            else:
                fname = "pinky"
            w, is_tip = _chain_weights(pl, fname)
        else:
            w[f"hand_{side_str}"] = 1.0
        vert_weights.append(w)
        v_is_tip[v.index] = is_tip

    for f in side_bm.faces:
        try:
            nf = bm_dst.faces.new([v_map[v.index] for v in f.verts])
            all_tip = all(v_is_tip[v.index] for v in f.verts)
            nf.material_index = fingertip_mat_idx if all_tip else hand_mat_idx
            nf.smooth = True
            if uv_src:
                for sl, dl in zip(f.loops, nf.loops):
                    dl[uv_dst].uv = sl[uv_src].uv
        except ValueError:
            pass

    side_bm.free()


def build_sleeve_variant(variant_id, cached_raw_bm):
    fp.clear_scene()
    arm_obj, finger_local_segs = build_canonical_fp_armature()

    names = {
        "village_cloth": "SKM_FP_Arms_VillageCloth",
        "recruit_leather": "SKM_FP_Arms_RecruitLeather",
        "mage_wraps": "SKM_FP_Arms_MageWraps",
    }
    asset_name = names[variant_id]
    mesh = bpy.data.meshes.new(asset_name)
    mesh_obj = bpy.data.objects.new(asset_name, mesh)
    bpy.context.scene.collection.objects.link(mesh_obj)

    mat_skin = bay.make_preview_mat("MI_Ashen_Skin_Hands", (0.34, 0.22, 0.16), 0.62, 0.0, 24.0, 0.04)
    mat_linen = bay.make_preview_mat("MI_Ashen_VillageLinen", (0.36, 0.31, 0.24), 0.88, 0.0, 40.0, 0.14)
    mat_leather = bay.make_preview_mat("MI_Ashen_WornLeather", (0.085, 0.050, 0.030), 0.56, 0.0, 34.0, 0.16)
    mat_gambeson = bay.make_preview_mat("MI_Ashen_GambesonCloth", (0.11, 0.095, 0.085), 0.84, 0.0, 38.0, 0.18)
    mat_bronze = bay.make_preview_mat("MI_Ashen_AgedBronze", (0.40, 0.29, 0.13), 0.32, 0.88, 28.0, 0.08)
    mat_mage_cloth = bay.make_preview_mat("MI_Ashen_MageCloth", (0.045, 0.055, 0.105), 0.84, 0.0, 36.0, 0.14)
    mat_mage_wraps = bay.make_preview_mat("MI_Ashen_MageWraps", (0.27, 0.25, 0.21), 0.88, 0.0, 44.0, 0.18)

    if variant_id == "village_cloth":
        for m in (mat_skin, mat_linen, mat_leather):
            mesh_obj.data.materials.append(m)
    elif variant_id == "recruit_leather":
        for m in (mat_gambeson, mat_leather, mat_bronze, mat_skin):
            mesh_obj.data.materials.append(m)
    elif variant_id == "mage_wraps":
        for m in (mat_mage_cloth, mat_mage_wraps, mat_bronze, mat_skin):
            mesh_obj.data.materials.append(m)

    bm = bmesh.new()
    uv_layer = bm.loops.layers.uv.new("UVMap")
    vert_weights = []

    mount_r = fp._gauntlet_mount_matrix(fp.ELBOW_R, fp.WRIST_R)
    mount_l = fp._gauntlet_mount_matrix(fp.ELBOW_L, fp.WRIST_L)

    for side_str, sh_p, el_p, wr_p, l_lower, mount_m, sgn in (
        ("r", fp.SHOULDER_R, fp.ELBOW_R, fp.WRIST_R, fp.L_LOWER_R, mount_r, 1.0),
        ("l", fp.SHOULDER_L, fp.ELBOW_L, fp.WRIST_L, fp.L_LOWER_L, mount_l, -1.0),
    ):
        ua_dir = (el_p - sh_p).normalized()
        la_dir = (wr_p - el_p).normalized()
        u_bone, l_bone = f"upperarm_{side_str}", f"lowerarm_{side_str}"

        if variant_id == "village_cloth":
            # 1) Homespun rolled oatmeal-linen shirt sleeve reaching 78% down forearm so the
            #    soft rolled linen cuff sits squarely inside the 92-deg FP view!
            sleeve_pts = [
                sh_p + ua_dir * 0.01,
                sh_p.lerp(el_p, 0.48),
                el_p,
                el_p.lerp(wr_p, 0.35),
                el_p.lerp(wr_p, 0.68),
                el_p.lerp(wr_p, 0.77),  # Rolled linen cuff bulge
                el_p.lerp(wr_p, 0.82),  # Soft folded lip
                el_p.lerp(wr_p, 0.79),  # Tucked fold
            ]
            sleeve_rx = [0.072, 0.064, 0.056, 0.052, 0.048, 0.054, 0.051, 0.039]
            sleeve_ry = [v * 0.96 for v in sleeve_rx]
            sleeve_w = [
                {u_bone: 1.0}, {u_bone: 1.0}, {u_bone: 0.55, l_bone: 0.45},
                {l_bone: 1.0}, {l_bone: 1.0}, {l_bone: 1.0}, {l_bone: 1.0}, {l_bone: 1.0},
            ]
            _add_lofted_tube(
                bm, uv_layer, vert_weights, sleeve_pts, sleeve_rx, sleeve_ry, sleeve_w,
                segs=22, mat_idx=1, crease_amp=0.048, crease_freq=7.0, spiral_twist=16.0,
            )

            # 2) Bare forearm emerging cleanly from rolled cuff into bare hand (tapered flush inside palm)
            arm_pts = [el_p.lerp(wr_p, 0.72), el_p.lerp(wr_p, 0.86), wr_p - la_dir * 0.008, wr_p + la_dir * 0.024]
            arm_rx = [0.041, 0.037, 0.032, 0.029]
            arm_ry = [0.038, 0.035, 0.034, 0.031]
            arm_w = [{l_bone: 1.0}, {l_bone: 1.0}, {l_bone: 0.85, f"hand_{side_str}": 0.15}, {l_bone: 0.45, f"hand_{side_str}": 0.55}]
            _add_lofted_tube(bm, uv_layer, vert_weights, arm_pts, arm_rx, arm_ry, arm_w, segs=20, mat_idx=0, uv_v_scale=5.0)

            # 3) Multi-turn braided dark-leather wrist twine (3 snug coils covering wrist crease with unmistakable frontier detail)
            for off_a, off_b, rad in ((-0.022, -0.012, 0.0418), (-0.010, +0.002, 0.0426), (+0.004, +0.015, 0.0418)):
                _add_flush_strap(bm, uv_layer, vert_weights, wr_p + la_dir * off_a, wr_p + la_dir * off_b, rad, rad * 0.99, {l_bone: 0.78, f"hand_{side_str}": 0.22}, mat_idx=2)

            # 4) Exact-skinned anatomical bare hand
            _add_sculpted_hand_exact_skin(
                bm, uv_layer, vert_weights, cached_raw_bm,
                side_str, l_lower, mount_m, sgn, finger_local_segs,
                hand_mat_idx=0, fingertip_mat_idx=0, smooth_iters=3,
            )

        elif variant_id == "recruit_leather":
            # 1) Dark quilted gambeson sleeve
            gamb_pts = [sh_p + ua_dir * 0.01, sh_p.lerp(el_p, 0.48), el_p, el_p.lerp(wr_p, 0.42), el_p.lerp(wr_p, 0.78), wr_p + la_dir * 0.010]
            gamb_rx = [0.072, 0.064, 0.055, 0.049, 0.041, 0.036]
            gamb_ry = [v * 0.94 for v in gamb_rx]
            gamb_w = [{u_bone: 1.0}, {u_bone: 1.0}, {u_bone: 0.50, l_bone: 0.50}, {l_bone: 1.0}, {l_bone: 1.0}, {l_bone: 0.60, f"hand_{side_str}": 0.40}]
            _add_lofted_tube(bm, uv_layer, vert_weights, gamb_pts, gamb_rx, gamb_ry, gamb_w, segs=22, mat_idx=0, crease_amp=0.035, crease_freq=8.0)

            # 2) Sleek fitted dark-leather vambrace spanning 45% -> 98% of forearm with gentle cuff lip
            vamb_pts = [el_p.lerp(wr_p, 0.45), el_p.lerp(wr_p, 0.68), el_p.lerp(wr_p, 0.88), wr_p - la_dir * 0.006, wr_p + la_dir * 0.012]
            vamb_rx = [0.053, 0.048, 0.042, 0.040, 0.041]
            vamb_ry = [v * 0.94 for v in vamb_rx]
            vamb_w = [{l_bone: 1.0}] * 4 + [{l_bone: 0.65, f"hand_{side_str}": 0.35}]
            _add_lofted_tube(bm, uv_layer, vert_weights, vamb_pts, vamb_rx, vamb_ry, vamb_w, segs=22, mat_idx=1, uv_v_scale=5.0)

            # 3) Three flush-fitted riveted leather straps + raised rectangular aged-bronze buckle clasps on the FP-visible dorsal side!
            dorsal_axis = mount_m.to_3x3() @ Vector((sgn, 0.0, 0.25)).normalized()
            for frac, rad in ((0.60, 0.0515), (0.78, 0.0460), (0.93, 0.0428)):
                p_c = el_p.lerp(wr_p, frac)
                _add_flush_strap(bm, uv_layer, vert_weights, p_c - la_dir * 0.010, p_c + la_dir * 0.010, rad, rad * 0.99, {l_bone: 1.0}, mat_idx=1)
                # Raised dorsal brass buckle clasp sitting visibly on top of each strap in 92-deg FP view!
                b_center = p_c + dorsal_axis * (rad + 0.002)
                _add_lofted_tube(
                    bm, uv_layer, vert_weights,
                    [b_center - la_dir * 0.011, b_center + la_dir * 0.011],
                    [0.011, 0.011], [0.005, 0.005],
                    [{l_bone: 1.0}, {l_bone: 1.0}],
                    segs=8, mat_idx=2, cap_start=True, cap_end=True,
                )

            # 4) Sculpted bronze-riveted dorsal knuckle guard strip on back of leather glove
            k_a = mount_m @ Vector((0.024 * sgn, l_lower + 0.072,  0.032))
            k_b = mount_m @ Vector((0.028 * sgn, l_lower + 0.075,  0.000))
            k_c = mount_m @ Vector((0.023 * sgn, l_lower + 0.071, -0.034))
            _add_lofted_tube(
                bm, uv_layer, vert_weights,
                [k_a, k_b, k_c], [0.0075, 0.0085, 0.0072], [0.0055, 0.0065, 0.0052],
                [{f"hand_{side_str}": 1.0}] * 3, segs=10, mat_idx=2, cap_start=True, cap_end=True,
            )

            # 4) Exact-skinned dark-leather combat gloves
            _add_sculpted_hand_exact_skin(
                bm, uv_layer, vert_weights, cached_raw_bm,
                side_str, l_lower, mount_m, sgn, finger_local_segs,
                hand_mat_idx=1, fingertip_mat_idx=1, smooth_iters=2,
            )

        elif variant_id == "mage_wraps":
            # 1) Deep indigo-charcoal caster sleeve ending cleanly at 68% forearm with integrated bronze hem (ZERO clipping!)
            robe_pts = [sh_p + ua_dir * 0.01, sh_p.lerp(el_p, 0.48), el_p, el_p.lerp(wr_p, 0.40), el_p.lerp(wr_p, 0.62), el_p.lerp(wr_p, 0.68)]
            robe_rx = [0.074, 0.066, 0.058, 0.057, 0.060, 0.063]
            robe_ry = [v * 0.96 for v in robe_rx]
            robe_w = [{u_bone: 1.0}, {u_bone: 1.0}, {u_bone: 0.55, l_bone: 0.45}, {l_bone: 1.0}, {l_bone: 1.0}, {l_bone: 1.0}]
            _add_lofted_tube(bm, uv_layer, vert_weights, robe_pts, robe_rx, robe_ry, robe_w, segs=22, mat_idx=0, cap_end=False, crease_amp=0.045, crease_freq=6.0, spiral_twist=10.0)

            # Contiguous bronze embroidered cuff border continuing directly from the sleeve end (zero overlap!)
            cuff_pts = [el_p.lerp(wr_p, 0.68), el_p.lerp(wr_p, 0.71), el_p.lerp(wr_p, 0.725)]
            cuff_rx = [0.063, 0.066, 0.065]
            cuff_ry = [v * 0.96 for v in cuff_rx]
            _add_lofted_tube(bm, uv_layer, vert_weights, cuff_pts, cuff_rx, cuff_ry, [{l_bone: 1.0}] * 3, segs=22, mat_idx=2, cap_start=False, cap_end=True)

            # 2) Distinct high-relief overlapping spiral linen forearm bandages from cuff to wrist
            wrap_pts, wrap_rx, wrap_ry, wrap_w = [], [], [], []
            for wi in range(25):
                t = float(wi) / 24.0
                frac = 0.62 + t * 0.42
                p = el_p.lerp(wr_p, min(frac, 1.0)) + la_dir * (max(0.0, frac - 1.0) * 0.24)
                base_r = 0.041 * (1.0 - t) + 0.033 * t
                # Sharp overlapping bandage fold steps (clearly readable spiral cloth strips!)
                band_bump = 0.0052 * (0.5 + 0.5 * math.sin(t * math.pi * 12.0))
                wrap_pts.append(p)
                wrap_rx.append(base_r + band_bump)
                wrap_ry.append((base_r + band_bump) * 0.94)
                wrap_w.append({l_bone: 1.0} if wi < 21 else {l_bone: 0.55, f"hand_{side_str}": 0.45})
            _add_lofted_tube(bm, uv_layer, vert_weights, wrap_pts, wrap_rx, wrap_ry, wrap_w, segs=24, mat_idx=1, crease_amp=0.045, crease_freq=2.0, spiral_twist=68.0, uv_v_scale=10.0)

            # 3) Cleanly proud etched aged-bronze arcane wrist bracer + raised dorsal sigil medallion (radius 0.046 > 0.039 wrap)
            _add_flush_strap(bm, uv_layer, vert_weights, wr_p - la_dir * 0.058, wr_p - la_dir * 0.022, 0.0460, 0.0445, {l_bone: 1.0}, mat_idx=2)
            dorsal_m = mount_m.to_3x3() @ Vector((sgn, 0.0, 0.20)).normalized()
            sigil_c = wr_p - la_dir * 0.040 + dorsal_m * 0.046
            _add_lofted_tube(
                bm, uv_layer, vert_weights,
                [sigil_c - la_dir * 0.015, sigil_c, sigil_c + la_dir * 0.015],
                [0.010, 0.015, 0.010], [0.005, 0.007, 0.005],
                [{l_bone: 1.0}] * 3, segs=10, mat_idx=2, cap_start=True, cap_end=True,
            )

            # 4) Exact-skinned wrapped palm + bare fingertips
            _add_sculpted_hand_exact_skin(
                bm, uv_layer, vert_weights, cached_raw_bm,
                side_str, l_lower, mount_m, sgn, finger_local_segs,
                hand_mat_idx=1, fingertip_mat_idx=3, smooth_iters=2,
            )

    bm.verts.ensure_lookup_table()
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()

    all_vg_names = [
        "upperarm_r", "lowerarm_r", "hand_r",
        "upperarm_l", "lowerarm_l", "hand_l",
    ] + [f"{s}_r" for s in fp.FINGER_BONE_SUFFIXES] + [f"{s}_l" for s in fp.FINGER_BONE_SUFFIXES]
    for bname in all_vg_names:
        mesh_obj.vertex_groups.new(name=bname)

    for vi, wdict in enumerate(vert_weights):
        for bname, wval in wdict.items():
            if wval > 1e-5:
                mesh_obj.vertex_groups[bname].add([vi], wval, "REPLACE")

    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj

    return asset_name, arm_obj, mesh_obj


def render_variant_previews(arm_obj, out_fp_png, out_34_png):
    """Renders BOTH a 92-deg FP READY view and a close-up 3/4 forearms+hands view."""
    scene = bpy.context.scene
    ready_state = {
        "hand_r":           Vector((0.30, 0.46, 0.21)),
        "blade_dir":        Vector((0.38, -0.16, 0.91)).normalized(),
        "blade_edge":       Vector((-0.24, 0.95, 0.20)).normalized(),
        "elbow_r_pole":     Vector((0.50, 0.14, 0.02)),
        "shoulder_r_shift": Vector((0.00, 0.06, -0.01)),
        "wrist_straight":   0.92,
        "hand_l":           Vector((-0.36, 0.44, 0.04)),
        "shield_up":        Vector((0.18, 0.10, 0.98)).normalized(),
        "shield_fwd":       Vector((-0.64, 0.76, 0.08)).normalized(),
        "elbow_l_pole":     Vector((-0.56, 0.14, -0.10)),
        "shoulder_l_shift": Vector((-0.01, 0.07, -0.02)),
    }
    act = bpy.data.actions.new("_PreviewReady")
    arm_obj.animation_data_create()
    arm_obj.animation_data.action = act
    fp.apply_ik_pose_frame(arm_obj, 1, ready_state)
    scene.frame_set(1)
    bpy.context.view_layer.update()

    import render_fp_motion_reel as reel
    props = reel._attach_preview_weapons(arm_obj, REPO_ROOT)
    scene.render.fps = 60
    scene.render.fps_base = 1.0

    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 640
    scene.render.resolution_y = 360
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"

    world = bpy.data.worlds.new("SleevePreviewWorld")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.045, 0.048, 0.058, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    key_d = bpy.data.lights.new("Key", type="AREA")
    key_d.energy = 150.0
    key_d.color = (1.0, 0.90, 0.76)
    key_d.size = 1.1
    key_o = bpy.data.objects.new("Key", key_d)
    scene.collection.objects.link(key_o)
    key_o.location = (0.55, 0.75, 1.25)
    key_o.rotation_euler = (math.radians(35), math.radians(20), math.radians(25))

    rim_d = bpy.data.lights.new("Rim", type="AREA")
    rim_d.energy = 95.0
    rim_d.color = (0.74, 0.84, 1.0)
    rim_d.size = 0.9
    rim_o = bpy.data.objects.new("Rim", rim_d)
    scene.collection.objects.link(rim_o)
    rim_o.location = (-0.7, 1.1, 0.9)
    rim_o.rotation_euler = (math.radians(-45), math.radians(-20), math.radians(-145))

    # Camera 1: 92-deg FP Camera
    cam_d = bpy.data.cameras.new("FPCam")
    cam_d.lens_unit = "FOV"
    cam_d.angle = math.radians(92.0)
    cam_d.clip_start = 0.01
    cam_o = bpy.data.objects.new("FPCam", cam_d)
    scene.collection.objects.link(cam_o)
    cam_o.location = (0.0, -0.104, 0.458)
    cam_o.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    scene.camera = cam_o
    scene.render.filepath = out_fp_png
    bpy.ops.render.render(write_still=True)

    # Camera 2: 3/4 Forearm & Hand Hero Inspection Angle
    cam2_d = bpy.data.cameras.new("Cam34")
    cam2_d.lens = 45.0
    cam2_d.clip_start = 0.01
    cam2_o = bpy.data.objects.new("Cam34", cam2_d)
    scene.collection.objects.link(cam2_o)
    cam2_loc = Vector((0.68, 0.12, 0.56))
    cam2_tgt = Vector((0.20, 0.34, 0.20))
    cam2_o.location = cam2_loc
    cam2_o.rotation_euler = (cam2_tgt - cam2_loc).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam2_o
    scene.render.filepath = out_34_png
    bpy.ops.render.render(write_still=True)

    for p in props:
        if p and p.name in bpy.data.objects:
            bpy.data.objects.remove(p, do_unlink=True)
    for o in (key_o, rim_o, cam_o, cam2_o):
        if o and o.name in bpy.data.objects:
            bpy.data.objects.remove(o, do_unlink=True)
    arm_obj.animation_data_clear()
    bpy.data.actions.remove(act)
    for pb in arm_obj.pose.bones:
        pb.location = (0.0, 0.0, 0.0)
        pb.rotation_quaternion = (1.0, 0.0, 0.0, 0.0)
        pb.scale = (1.0, 1.0, 1.0)
    bpy.context.view_layer.update()


def stitch_2row_sheet(top_paths, bot_paths, out_path):
    import numpy as np

    def load_row(paths):
        row = []
        for p in paths:
            img = bpy.data.images.load(p, check_existing=False)
            w, h = img.size
            arr = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
            row.append(arr)
            bpy.data.images.remove(img)
        return row

    top_row = load_row(top_paths)
    bot_row = load_row(bot_paths)
    h, w, _ = top_row[0].shape
    pad = 8
    total_w = w * len(top_row) + pad * (len(top_row) + 1)
    total_h = h * 2 + pad * 3
    canvas = np.zeros((total_h, total_w, 4), dtype=np.float32)
    canvas[:, :, 0:3] = 0.08
    canvas[:, :, 3] = 1.0
    # Blender images have y=0 at bottom, so top_row goes at higher y
    for idx, arr in enumerate(bot_row):
        x0 = pad + idx * (w + pad)
        canvas[pad:pad + h, x0:x0 + w, :] = arr
    for idx, arr in enumerate(top_row):
        x0 = pad + idx * (w + pad)
        y0 = pad * 2 + h
        canvas[y0:y0 + h, x0:x0 + w, :] = arr

    out_img = bpy.data.images.new("FP_Sleeves_Sheet2Row", width=total_w, height=total_h, alpha=False)
    out_img.pixels.foreach_set(canvas.ravel())
    out_img.filepath_raw = out_path
    out_img.file_format = "PNG"
    out_img.save()
    bpy.data.images.remove(out_img)
    print(f"[AshenSleeves] Stitched 2-row QA sheet -> {out_path}")


def main():
    export_root = os.path.join(REPO_ROOT, "ArtSource", "Exports")
    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    os.makedirs(export_root, exist_ok=True)
    os.makedirs(qa_dir, exist_ok=True)

    req_bones = [
        "root", "spine_fp",
        "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "weapon_r",
        "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "shield_l",
    ] + [f"{s}_r" for s in fp.FINGER_BONE_SUFFIXES] + [f"{s}_l" for s in fp.FINGER_BONE_SUFFIXES]

    fp.clear_scene()
    cached_raw_bm = fp._import_cleaned_meshy_gauntlet_bmesh(target_tris=9000)

    top_panels, bot_panels = [], []
    for variant_id in ("village_cloth", "recruit_leather", "mage_wraps"):
        asset_name, arm_obj, mesh_obj = build_sleeve_variant(variant_id, cached_raw_bm)
        fp_png = os.path.join(qa_dir, f"_preview_fp_{variant_id}.png")
        s34_png = os.path.join(qa_dir, f"_preview_34_{variant_id}.png")
        render_variant_previews(arm_obj, fp_png, s34_png)
        top_panels.append(fp_png)
        bot_panels.append(s34_png)

        report = qa.run_skeletal_qa_gate(
            asset_name=asset_name,
            arm_obj=arm_obj,
            mesh_objs=[mesh_obj],
            required_bones=req_bones,
            expected_height_cm=None,
            expected_z_min_cm=None,
            export_dir=export_root,
            qa_dir=qa_dir,
            render_qa_sheet=False,
            do_export=True,
            scale_to_cm=True,
            actions=[],
            frame_end=1,
            pose_action=None,
        )
        print(f"[AshenSleeves] Exported {asset_name} -> {report['fbx_path']} ({report['status']}, tris={report['triangles']})")

    cached_raw_bm.free()
    sheet_path = os.path.join(qa_dir, "fp_modular_sleeves_qa.png")
    stitch_2row_sheet(top_panels, bot_panels, sheet_path)
    print("MODULAR_FP_SLEEVES_DONE")


if __name__ == "__main__":
    main()
