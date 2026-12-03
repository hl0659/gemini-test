"""
Ashen Spire — Rigged First-Person Armored Knight Arms + 7 60FPS Analytical-IK Combat Animations
===============================================================================================
Builds a high-detail dark-fantasy Gothic plate-armored First-Person Knight arms rig
(`SKM_FP_KnightArms.fbx`) AND authors 7 silky 60 FPS animations using an analytical 2-bone
arm IK solver driven in exact First-Person Camera Space so:
  1. The armored gauntlets, crossguard, forged Longsword, and Heater Shield stay heroically
     framed inside the 92-deg FP viewport throughout Windup -> Poise -> Cleave -> Follow-Through -> Settle.
  2. The Longsword's CUTTING EDGE always leads the exact swing arc (horizontal cleave, diagonal
     cleave, dead-center spear thrust, vertical overhead chop).
  3. Every swing has weighty, readable timing (50-64 frames at 60 FPS = 0.83-1.07s) with 10-12
     full active frames crossing the viewport and zero snap back to Idle.
  4. Renders full multi-frame First-Person 92-deg FOV contact strips (with the real Longsword &
     Heater Shield attached) so every single phase of every animation is visually verified before
     importing into UE 5.8!

Run headless:
    "C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" -b -P tools/blender/build_fp_knight_arms_anims.py
"""

import argparse
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Quaternion, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import ashen_normalize_qa as qa
import build_gothic_wall_bay as bay
import render_fp_motion_reel as reel


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


# ==============================================================================
# 1. MESHY GAUNTLET IMPORT + GOTHIC REREBRACE / PAULDRON GEOMETRY HELPERS
# ==============================================================================
MESHY_GAUNTLET_DIR = os.path.join(
    REPO_ROOT, "ArtSource", "Meshy", "fp_gauntlet_v1",
    "Meshy_AI_model_20261203_image-to-3d-texture_fbx"
)
MESHY_GAUNTLET_FBX = os.path.join(MESHY_GAUNTLET_DIR, "Meshy_AI_model_20261203_image-to-3d-texture.fbx")

FINGER_NAMES = ("thumb", "index", "middle", "ring", "pinky")

# Measured landmarks in Meshy Gauntlet Local Space (elbow=0, forearm=+Y, dorsal=+X, thumb=+Z)
# Raw Meshy axes: elbow cuff rim=+X (+0.95), wrist=-X (-0.25), fingertips=-X (-0.95), dorsal=+Y, thumb=+Z.
# Under R_z(-90deg): X_loc = +Y_raw (dorsal), Y_loc = -X_raw (elbow->fingers), Z_loc = +Z_raw (thumb).
RAW_ELBOW_X = 0.945
RAW_WRIST_X = -0.25
RAW_FOREARM_SPAN = RAW_ELBOW_X - RAW_WRIST_X  # 1.195 (keeps cuff rim seated right at ELBOW, never overhanging behind!)

# Finger joint polylines measured directly from Meshy fp_gauntlet_v1 raw mesh (x_raw, y_raw, z_raw): [MCP/CMC, PIP, DIP, Tip]
RAW_FINGER_CHAINS = {
    "thumb":  [(-0.30,  0.025,  0.159), (-0.42, -0.069,  0.203), (-0.54, -0.076,  0.207), (-0.67, -0.091,  0.214)],
    "index":  [(-0.56,  0.075,  0.094), (-0.68,  0.051,  0.086), (-0.80, -0.003,  0.098), (-0.93, -0.086,  0.094)],
    "middle": [(-0.56,  0.136, -0.030), (-0.68,  0.062, -0.036), (-0.80,  0.001, -0.024), (-0.95, -0.077, -0.026)],
    "ring":   [(-0.56,  0.100, -0.158), (-0.68,  0.050, -0.160), (-0.80, -0.024, -0.148), (-0.91, -0.088, -0.150)],
    "pinky":  [(-0.56,  0.056, -0.232), (-0.65,  0.015, -0.242), (-0.74, -0.040, -0.244), (-0.82, -0.085, -0.244)],
}


def raw_to_gauntlet_local(p_raw, forearm_len, radial_scale=0.33, hand_len_scale=0.30):
    """Maps a raw Meshy Right Gauntlet vertex into Gauntlet Local Space:
    (0,0,0) = elbow couter center, (0, forearm_len, 0) = wrist crease, +X = dorsal, +Z = thumb."""
    dx_from_elbow = RAW_ELBOW_X - p_raw.x  # 0 at elbow, 1.0 at wrist, 1.70 at fingertips
    if dx_from_elbow <= RAW_FOREARM_SPAN:
        y_loc = (dx_from_elbow / RAW_FOREARM_SPAN) * forearm_len
    else:
        y_loc = forearm_len + (dx_from_elbow - RAW_FOREARM_SPAN) * hand_len_scale
    x_loc = p_raw.y * radial_scale
    z_loc = p_raw.z * radial_scale
    return Vector((x_loc, y_loc, z_loc))


def add_plate_limb_segment(bm, p0, p1, r0, r1, segs=16, mat_idx=0, flutes=True):
    """Builds a sculpted tapered Gothic armor limb segment between p0 and p1."""
    axis = p1 - p0
    length = axis.length
    if length < 1e-5:
        return []
    z_dir = axis.normalized()
    up_ref = Vector((0, 0, 1)) if abs(z_dir.z) < 0.92 else Vector((1, 0, 0))
    x_dir = up_ref.cross(z_dir).normalized()
    y_dir = z_dir.cross(x_dir).normalized()

    n_rings = 7
    rings = []
    for ri in range(n_rings):
        t = ri / (n_rings - 1)
        center = p0.lerp(p1, t)
        bulge = 1.0 + 0.08 * math.sin(t * math.pi)
        r = (r0 * (1.0 - t) + r1 * t) * bulge
        if ri in (0, n_rings - 1):
            r *= 1.05
        ring = []
        for si in range(segs):
            ang = 2.0 * math.pi * si / segs
            flute = (1.0 + 0.035 * math.cos(ang * 4.0)) if (flutes and 0 < ri < n_rings - 1) else 1.0
            pt = center + (x_dir * math.cos(ang) + y_dir * math.sin(ang)) * (r * flute)
            ring.append(bm.verts.new(pt))
        rings.append(ring)

    all_verts = [v for r in rings for v in r]
    for ri in range(n_rings - 1):
        rA, rB = rings[ri], rings[ri + 1]
        for si in range(segs):
            sn = (si + 1) % segs
            try:
                f = bm.faces.new((rA[si], rA[sn], rB[sn], rB[si]))
                f.material_index = mat_idx
            except ValueError:
                pass
    try:
        bm.faces.new(list(reversed(rings[0]))).material_index = mat_idx
    except ValueError:
        pass
    try:
        bm.faces.new(rings[-1]).material_index = mat_idx
    except ValueError:
        pass
    return all_verts


def _dist_point_to_seg(p, a, b):
    ab = b - a
    ab_len2 = ab.length_squared
    if ab_len2 < 1e-10:
        return (p - a).length
    t = max(0.0, min(1.0, (p - a).dot(ab) / ab_len2))
    return (p - (a + ab * t)).length


def _import_cleaned_meshy_gauntlet_bmesh(target_tris=12000):
    """Imports Meshy fp_gauntlet_v1 FBX, cleans & decimates preserving UVs, returns a bmesh in raw coords."""
    if not os.path.exists(MESHY_GAUNTLET_FBX):
        raise FileNotFoundError(f"Missing Meshy gauntlet FBX: {MESHY_GAUNTLET_FBX}")
    before = set(bpy.context.scene.objects)
    bpy.ops.import_scene.fbx(filepath=MESHY_GAUNTLET_FBX)
    qa.set_metric_scene(bpy.context.scene)
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0

    added = [o for o in bpy.context.scene.objects if o not in before]
    meshes = [o for o in added if o.type == "MESH"]
    for o in added:
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    if not meshes:
        raise RuntimeError("No mesh imported from Meshy gauntlet FBX")

    bpy.ops.object.select_all(action="DESELECT")
    for o in meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    g_obj = bpy.context.active_object
    qa.apply_all_transforms([g_obj])

    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=0.0002)
    bpy.ops.object.mode_set(mode="OBJECT")

    g_obj.data.calc_loop_triangles()
    tris = len(g_obj.data.loop_triangles)
    if tris > target_tris:
        dec = g_obj.modifiers.new(name="MeshyDecimate", type="DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = float(target_tris) / float(tris)
        dec.use_collapse_triangulate = False
        bpy.ops.object.modifier_apply(modifier=dec.name)

    bm = bmesh.new()
    bm.from_mesh(g_obj.data)
    bpy.data.objects.remove(g_obj, do_unlink=True)
    return bm


# ==============================================================================
# 2. RIG + SKINNED ARMOR MESH BUILDER
# ==============================================================================
# Exact bind-pose anatomical joint positions in meters (Character faces +Y, +X right, +Z up)
# Shoulders sit realistically behind the eye plane (Y=-0.16, Z=0.28) so pauldrons NEVER photo-bomb the 92-deg lens!
SHOULDER_R = Vector((0.24, -0.16, 0.28))
ELBOW_R    = Vector((0.34,  0.08, 0.08))
WRIST_R    = Vector((0.22,  0.42, 0.24))
HAND_END_R = WRIST_R + (WRIST_R - ELBOW_R).normalized() * 0.10
WEAPON_R   = Vector((0.22,  0.47, 0.25))

SHOULDER_L = Vector((-0.24, -0.16, 0.28))
ELBOW_L    = Vector((-0.36,  0.06, 0.06))
WRIST_L    = Vector((-0.34,  0.34, 0.12))
HAND_END_L = WRIST_L + (WRIST_L - ELBOW_L).normalized() * 0.10
SHIELD_L   = Vector((-0.40,  0.34, 0.12))

L_UPPER_R = (ELBOW_R - SHOULDER_R).length
L_LOWER_R = (WRIST_R - ELBOW_R).length
L_UPPER_L = (ELBOW_L - SHOULDER_L).length
L_LOWER_L = (WRIST_L - ELBOW_L).length

FINGER_BONE_SUFFIXES = []
for _fn in FINGER_NAMES:
    for _ph in ("01", "02", "03"):
        FINGER_BONE_SUFFIXES.append(f"{_fn}_{_ph}")


def _gauntlet_mount_matrix(elbow_pos, wrist_pos):
    fwd = (wrist_pos - elbow_pos).normalized()
    m3 = build_basis_y_up(fwd, Vector((0.0, 0.0, 1.0)))
    m4 = m3.to_4x4()
    m4.translation = elbow_pos
    return m4


def build_armature_and_mesh():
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

    b_root  = add_bone("root",     (0.0, 0.0, 0.0),   (0.0, 0.0, 0.18))
    b_spine = add_bone("spine_fp", (0.0, -0.04, 0.24), (0.0, -0.04, 0.44), b_root)

    # Right Arm (Longsword)
    b_clav_r = add_bone("clavicle_r", (0.05, -0.04, 0.38), SHOULDER_R, b_spine)
    b_uarm_r = add_bone("upperarm_r", SHOULDER_R, ELBOW_R, b_clav_r)
    b_larm_r = add_bone("lowerarm_r", ELBOW_R, WRIST_R, b_uarm_r)
    b_hand_r = add_bone("hand_r",     WRIST_R, HAND_END_R, b_larm_r)
    # weapon_r points straight +Z (so local +Y = Blade UP, local -Z = Forward, local +X = Right!)
    b_weap_r = add_bone("weapon_r",   WEAPON_R, WEAPON_R + Vector((0.0, 0.0, 0.22)), b_hand_r, roll=0.0)

    # Left Arm (Heater Shield)
    b_clav_l = add_bone("clavicle_l", (-0.05, -0.04, 0.38), SHOULDER_L, b_spine)
    b_uarm_l = add_bone("upperarm_l", SHOULDER_L, ELBOW_L, b_clav_l)
    b_larm_l = add_bone("lowerarm_l", ELBOW_L, WRIST_L, b_uarm_l)
    b_hand_l = add_bone("hand_l",     WRIST_L, HAND_END_L, b_larm_l)
    # shield_l points straight +Z with roll=0 (clean orthonormal basis: +Y = Shield UP, -Z = Shield Front, +X = Right!)
    b_shld_l = add_bone("shield_l",   SHIELD_L, SHIELD_L + Vector((0.0, 0.0, 0.22)), b_larm_l, roll=0.0)

    # 5x3 articulated finger phalanges on both hands (parented under hand_r / hand_l)
    finger_local_segs = {"r": {}, "l": {}}
    mount_r = _gauntlet_mount_matrix(ELBOW_R, WRIST_R)
    mount_l = _gauntlet_mount_matrix(ELBOW_L, WRIST_L)

    for side_str, hand_bone, l_lower, mount_m, sgn in (
        ("r", b_hand_r, L_LOWER_R, mount_r, 1.0),
        ("l", b_hand_l, L_LOWER_L, mount_l, -1.0),
    ):
        for fname, raw_pts in RAW_FINGER_CHAINS.items():
            loc_pts = []
            for rp in raw_pts:
                pl = raw_to_gauntlet_local(Vector(rp), l_lower)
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

    # Build combined mesh: Meshy sculpted gauntlets/vambraces (L+R) + Gothic rerebraces/pauldrons
    raw_bm = _import_cleaned_meshy_gauntlet_bmesh(target_tris=12000)

    mesh = bpy.data.meshes.new("SKM_FP_KnightArms")
    mesh_obj = bpy.data.objects.new("SKM_FP_KnightArms", mesh)
    scene.collection.objects.link(mesh_obj)

    # Assign all MI_Ashen_* materials BEFORE writing bmesh so material indices 0..3 stay intact
    calibrated_d = os.path.join(REPO_ROOT, "ArtSource", "Textures", "T_Ashen_GauntletMeshy_D.png")
    mat_steel = qa.make_pbr_texture_mat(
        "MI_Ashen_FP_Gauntlet",
        base_color_path=calibrated_d if os.path.exists(calibrated_d) else os.path.join(MESHY_GAUNTLET_DIR, "Meshy_AI_model_20261203_image-to-3d-texture.png"),
        normal_path=os.path.join(MESHY_GAUNTLET_DIR, "Meshy_AI_model_20261203_image-to-3d-texture_normal.png"),
        roughness_path=os.path.join(MESHY_GAUNTLET_DIR, "Meshy_AI_model_20261203_image-to-3d-texture_roughness.png"),
        metallic_path=os.path.join(MESHY_GAUNTLET_DIR, "Meshy_AI_model_20261203_image-to-3d-texture_metallic.png"),
        fallback_color=(0.14, 0.145, 0.16),
        fallback_roughness=0.34,
        fallback_metallic=0.90,
    )
    mesh_obj.data.materials.append(mat_steel)
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.07, 0.07, 0.075), 0.38, 0.88, 28.0, 0.14))
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WornLeather", (0.06, 0.04, 0.028), 0.65, 0.0, 36.0, 0.16))
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_AgedBronze",  (0.32, 0.25, 0.14), 0.36, 0.88, 30.0, 0.10))

    # Prepare skinning weight dictionary: vertex_index -> {bone_name: weight}
    bm = bmesh.new()
    uv_dst = bm.loops.layers.uv.new("UVMap")
    vert_weights = []

    def add_gauntlet_side(side_str, l_lower, mount_m, sgn):
        side_bm = raw_bm.copy()
        side_bm.verts.ensure_lookup_table()
        uv_src = side_bm.loops.layers.uv.active
        loc_coords = []
        for v in side_bm.verts:
            pl = raw_to_gauntlet_local(v.co, l_lower)
            pl.x *= sgn
            loc_coords.append(pl)
            v.co = mount_m @ pl

        if sgn < 0.0:
            # Mirroring flips handedness: reverse faces & recalc normals so Left arm normals point outward!
            bmesh.ops.reverse_faces(side_bm, faces=side_bm.faces)
        bmesh.ops.recalc_face_normals(side_bm, faces=side_bm.faces)

        # Copy into master bm preserving UVs and recording clean smooth-blended weights in rest pose
        v_map = {}
        f_segs = finger_local_segs[side_str]

        def _chain_weights(pl_pt, fname):
            """Smoothly blend along the 3 phalanx segments of a single finger chain (max 2 adjacent bones, zero spiking)."""
            s0 = f_segs[f"{fname}_01_{side_str}"]
            s1 = f_segs[f"{fname}_02_{side_str}"]
            s2 = f_segs[f"{fname}_03_{side_str}"]
            knots = [s0[0], s0[1], s1[1], s2[1]]
            # Project onto overall chain axis from MCP to Tip to get continuous parameter u in [0, 3]
            best_u = 0.0
            best_d = 1e9
            for k in range(3):
                a, b = knots[k], knots[k + 1]
                ab = b - a
                ab2 = max(ab.length_squared, 1e-10)
                t = max(0.0, min(1.0, (pl_pt - a).dot(ab) / ab2))
                d = (pl_pt - (a + ab * t)).length
                if d < best_d:
                    best_d = d
                    best_u = k + t
            # Smoothly transition across joint creases (band +/-0.25 around u=0, 1, 2)
            out_w = {}
            b_hand = f"hand_{side_str}"
            b1 = f"{fname}_01_{side_str}"
            b2 = f"{fname}_02_{side_str}"
            b3 = f"{fname}_03_{side_str}"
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
            return {k: v for k, v in out_w.items() if v > 1e-4}

        for vi, v in enumerate(side_bm.verts):
            nv = bm.verts.new(v.co)
            v_map[v] = nv
            pl = loc_coords[vi]
            w = {}
            y = pl.y
            z = pl.z
            z_raw = z / 0.33  # exact inverse of radial_scale=0.33
            if y < 0.045:
                # Smoothly blend elbow cuff rim into upperarm so elbow never splits/detaches during deep bends!
                te = max(0.0, min(1.0, y / 0.045))
                w_lo = 0.55 + 0.45 * te
                w[f"lowerarm_{side_str}"] = w_lo
                if w_lo < 0.999:
                    w[f"upperarm_{side_str}"] = 1.0 - w_lo
            elif y < l_lower - 0.015:
                w[f"lowerarm_{side_str}"] = 1.0
            elif y < l_lower + 0.012:
                t = (y - (l_lower - 0.015)) / 0.027
                w[f"lowerarm_{side_str}"] = 1.0 - t
                w[f"hand_{side_str}"] = t
            elif (z_raw > 0.155 and y > l_lower + 0.010 and y < l_lower + 0.135):
                # Strict thumb envelope (z_raw > +0.155 & x_raw > -0.70): NEVER steals index finger vertices!
                w = _chain_weights(pl, "thumb")
            elif y > l_lower + 0.088:
                # Strict measured Z-lane partition for the 4 fingers (zero cross-finger spiking!)
                if z_raw >= 0.035:
                    fname = "index"
                elif z_raw >= -0.095:
                    fname = "middle"
                elif z_raw >= -0.205:
                    fname = "ring"
                else:
                    fname = "pinky"
                w = _chain_weights(pl, fname)
            else:
                w[f"hand_{side_str}"] = 1.0
            vert_weights.append(w)

        for f in side_bm.faces:
            try:
                nf = bm.faces.new([v_map[v] for v in f.verts])
                nf.material_index = 0
                nf.smooth = True
                if uv_src is not None:
                    for sl, dl in zip(f.loops, nf.loops):
                        dl[uv_dst].uv = sl[uv_src].uv
            except ValueError:
                pass
        side_bm.free()

    add_gauntlet_side("r", L_LOWER_R, mount_r, 1.0)
    add_gauntlet_side("l", L_LOWER_L, mount_l, -1.0)
    raw_bm.free()

    # Add continuous dark leather/maille inner sleeve + articulated Gothic elbow couter + layered Gothic pauldrons!
    # (slots 1=WroughtIron/Steel, 2=WornLeather/Gambeson, 3=AgedBronze so slot 0 Meshy gauntlet UVs stay untouched)
    def add_weighted_sleeve(p0, p1, p2, r0, r1, r2, side_str, mat_idx=2, segs=16):
        """Continuous multi-ring inner sleeve spanning upperarm -> elbow -> deep inside Meshy forearm cuff."""
        pts = [p0.lerp(p1, t) for t in (0.0, 0.35, 0.70, 0.90)] + [p1] + [p1.lerp(p2, t) for t in (0.12, 0.32, 0.65, 1.0)]
        rads = [r0, r0 * 0.96, r1 * 1.04, r1 * 1.02, r1, r1 * 0.98, r1 * 0.94, r2 * 1.02, r2]
        w_up = [1.0, 1.0, 0.92, 0.72, 0.50, 0.28, 0.08, 0.0, 0.0]
        rings = []
        for idx, (c_pt, rad) in enumerate(zip(pts, rads)):
            if idx == 0:
                tang = (pts[1] - pts[0]).normalized()
            elif idx == len(pts) - 1:
                tang = (pts[-1] - pts[-2]).normalized()
            else:
                tang = (pts[idx + 1] - pts[idx - 1]).normalized()
            up_r = Vector((0, 0, 1)) if abs(tang.z) < 0.92 else Vector((1, 0, 0))
            xd = up_r.cross(tang).normalized()
            yd = tang.cross(xd).normalized()
            ring = []
            for si in range(segs):
                ang = 2.0 * math.pi * si / segs
                v = bm.verts.new(c_pt + (xd * math.cos(ang) + yd * math.sin(ang)) * rad)
                ring.append(v)
                wu = w_up[idx]
                wd = {}
                if wu > 1e-4:
                    wd[f"upperarm_{side_str}"] = wu
                if 1.0 - wu > 1e-4:
                    wd[f"lowerarm_{side_str}"] = 1.0 - wu
                vert_weights.append(wd)
            rings.append(ring)
        for ri in range(len(rings) - 1):
            rA, rB = rings[ri], rings[ri + 1]
            for si in range(segs):
                sn = (si + 1) % segs
                try:
                    bm.faces.new((rA[si], rA[sn], rB[sn], rB[si])).material_index = mat_idx
                except ValueError:
                    pass
        for cap in (list(reversed(rings[0])), rings[-1]):
            try:
                bm.faces.new(cap).material_index = mat_idx
            except ValueError:
                pass

    def add_gothic_pauldron(sh_pos, ua_dir, side_str, sgn):
        """Sculpted 3-lame overlapping Gothic steel pauldron + bronze trim seated cleanly behind eye plane."""
        out_dir = Vector((sgn, -0.18, 0.35)).normalized()
        top_anchor = sh_pos + Vector((-sgn * 0.035, -0.015, 0.068))
        # Main rounded pauldron dome wrapping shoulder cap & overlapping collarbone/torso
        dome_verts = add_plate_limb_segment(bm, top_anchor, sh_pos + ua_dir * 0.085, 0.092, 0.098, segs=18, mat_idx=1, flutes=True)
        for v in dome_verts:
            if v.is_valid:
                vert_weights.append({f"upperarm_{side_str}": 1.0})
        # Bronze crest piping ridge on main pauldron crown
        crest_verts = add_plate_limb_segment(bm, top_anchor + out_dir * 0.012, sh_pos + ua_dir * 0.090, 0.088, 0.102, segs=18, mat_idx=3, flutes=False)
        for v in crest_verts:
            if v.is_valid:
                vert_weights.append({f"upperarm_{side_str}": 1.0})
        # 2 cascading articulated overlapping Gothic shoulder lames descending onto upper rerebrace
        for lame_i, (t0, t1, r0, r1) in enumerate(((0.065, 0.125, 0.092, 0.082), (0.110, 0.168, 0.080, 0.070))):
            lv = add_plate_limb_segment(bm, sh_pos + ua_dir * t0, sh_pos + ua_dir * t1, r0, r1, segs=16, mat_idx=1, flutes=True)
            for v in lv:
                if v.is_valid:
                    vert_weights.append({f"upperarm_{side_str}": 1.0})
            tv = add_plate_limb_segment(bm, sh_pos + ua_dir * (t1 - 0.012), sh_pos + ua_dir * (t1 + 0.004), r1 * 1.02, r1 * 1.00, segs=16, mat_idx=3, flutes=False)
            for v in tv:
                if v.is_valid:
                    vert_weights.append({f"upperarm_{side_str}": 1.0})

    for side_str, ua0, ua1, wr1, sgn in (
        ("r", SHOULDER_R, ELBOW_R, WRIST_R, +1.0),
        ("l", SHOULDER_L, ELBOW_L, WRIST_L, -1.0),
    ):
        ua_dir = (ua1 - ua0).normalized()
        la_dir = (wr1 - ua1).normalized()

        # 1) Continuous dark padded-leather/maille inner sleeve plugging elbow + deep inside gauntlet cuff (+13cm)
        add_weighted_sleeve(
            ua0 + ua_dir * 0.04,
            ua1,
            ua1 + la_dir * 0.135,
            r0=0.052, r1=0.046, r2=0.036,
            side_str=side_str, mat_idx=2, segs=16,
        )

        # 2) Layered 3-lame Gothic pauldron over shoulder cap
        add_gothic_pauldron(ua0, ua_dir, side_str, sgn)

        # 3) Fluted upper-arm rerebrace cannon connecting pauldron down into elbow couter
        v_ua = []
        v_ua.extend(add_plate_limb_segment(bm, ua0.lerp(ua1, 0.36), ua1 - ua_dir * 0.015, 0.064, 0.056, segs=16, mat_idx=1, flutes=True))
        v_ua.extend(add_plate_limb_segment(bm, ua1 - ua_dir * 0.035, ua1 - ua_dir * 0.010, 0.060, 0.062, segs=16, mat_idx=3, flutes=False))
        for v in v_ua:
            if v.is_valid:
                vert_weights.append({f"upperarm_{side_str}": 1.0})

        # 4) Sculpted Gothic elbow couter (cop + flared protective wing) bridging rerebrace -> Meshy vambrace cuff!
        couter_axis = (ua_dir + la_dir).normalized()
        v_ct = []
        v_ct.extend(add_plate_limb_segment(bm, ua1 - couter_axis * 0.042, ua1 + couter_axis * 0.048, 0.062, 0.064, segs=16, mat_idx=1, flutes=True))
        v_ct.extend(add_plate_limb_segment(bm, ua1 - couter_axis * 0.008, ua1 + couter_axis * 0.014, 0.068, 0.068, segs=16, mat_idx=3, flutes=False))
        for v in v_ct:
            if v.is_valid:
                vert_weights.append({f"upperarm_{side_str}": 0.50, f"lowerarm_{side_str}": 0.50})

    bm.verts.ensure_lookup_table()
    bm.to_mesh(mesh)
    bm.free()

    # Smooth normals on rerebraces; keep Meshy gauntlet shading smooth
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()

    all_vg_names = [
        "upperarm_r", "lowerarm_r", "hand_r",
        "upperarm_l", "lowerarm_l", "hand_l",
    ] + [f"{s}_r" for s in FINGER_BONE_SUFFIXES] + [f"{s}_l" for s in FINGER_BONE_SUFFIXES]
    for bname in all_vg_names:
        mesh_obj.vertex_groups.new(name=bname)

    for vi, wdict in enumerate(vert_weights):
        for bname, wval in wdict.items():
            if wval > 1e-5:
                mesh_obj.vertex_groups[bname].add([vi], wval, "REPLACE")

    mesh_obj.parent = arm_obj
    mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj

    return arm_obj, mesh_obj


# ==============================================================================
# 3. ANALYTICAL 2-BONE ARM IK + WORLD-SPACE BLADE & SHIELD ORIENTATION SOLVER
# ==============================================================================
def solve_2bone_ik(shoulder, target, l1, l2, pole_hint):
    """Computes exact elbow world position using law of cosines + pole hint."""
    to_tgt = target - shoulder
    dist = to_tgt.length
    max_reach = (l1 + l2) * 0.992
    min_reach = abs(l1 - l2) + 0.02
    d = max(min_reach, min(max_reach, dist))
    dir_t = to_tgt.normalized() if dist > 1e-5 else Vector((0, 1, 0))

    # Angle at shoulder between upperarm and shoulder->target line
    cos_a = max(-1.0, min(1.0, (l1 * l1 + d * d - l2 * l2) / (2.0 * l1 * d)))
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))

    # Project pole vector orthogonal to dir_t
    pole = pole_hint - shoulder
    pole_perp = pole - dir_t * pole.dot(dir_t)
    if pole_perp.length < 1e-5:
        pole_perp = Vector((0, 0, -1))
    else:
        pole_perp.normalize()

    elbow = shoulder + dir_t * (l1 * cos_a) + pole_perp * (l1 * sin_a)
    wrist_clamped = shoulder + dir_t * d
    return elbow, wrist_clamped


def build_basis_y_up(y_axis, z_hint):
    """Builds an orthonormal 3x3 rotation matrix whose +Y = y_axis and +Z aligns near z_hint."""
    y = y_axis.normalized()
    z = z_hint - y * z_hint.dot(y)
    if z.length < 1e-5:
        alt = Vector((1, 0, 0)) if abs(y.x) < 0.9 else Vector((0, 0, 1))
        z = alt - y * alt.dot(y)
    z.normalize()
    x = y.cross(z).normalized()
    z = x.cross(y).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def apply_ik_pose_frame(arm_obj, frame, state):
    """
    Solves exact world-space matrices for right sword arm & left shield arm from clean
    First-Person camera-space targets and writes exact bone rotation/location keyframes!

    state dict keys:
      hand_r     : Vector (world wrist/grip target in meters; eye is at (0, -0.10, 0.46) looking +Y)
      blade_dir  : Vector (direction from hilt toward sword tip)
      blade_edge : Vector (direction the cutting edge faces — ALWAYS leads the swing!)
      elbow_r_pole: Vector (pole hint for right elbow)
      hand_l     : Vector (world left wrist target)
      shield_up  : Vector (vertical up axis of Heater Shield)
      shield_fwd : Vector (outward front face normal of Heater Shield)
      elbow_l_pole: Vector (pole hint for left elbow)
      shoulder_r_shift: Vector (optional clavicle lunge offset)
      shoulder_l_shift: Vector (optional left shoulder shift)
    """
    bpy.context.scene.frame_set(frame)
    pbs = arm_obj.pose.bones
    bones = arm_obj.data.bones

    # Helper: assign world-space 4x4 matrix to a pose bone (handling parent hierarchy cleanly!)
    world_mats = {}

    def set_bone_world(bname, target_mat4, allow_loc=False):
        b = bones[bname]
        pb = pbs[bname]
        rest_local = b.matrix_local  # 4x4 in armature space

        if b.parent:
            p_name = b.parent.name
            p_world = world_mats.get(p_name, b.parent.matrix_local)
            p_rest = b.parent.matrix_local
            # Pose matrix relative to rest:
            # M_world = M_parent_world @ (M_parent_rest^-1 @ M_rest) @ M_basis
            rel_rest = p_rest.inverted() @ rest_local
            basis = (p_world @ rel_rest).inverted() @ target_mat4
        else:
            basis = rest_local.inverted() @ target_mat4

        loc, quat, _ = basis.decompose()
        pb.rotation_quaternion = quat
        pb.location = loc if allow_loc else Vector((0.0, 0.0, 0.0))

        # Recompute actual resulting world matrix so children chain with ZERO drift!
        actual_basis = Matrix.Translation(pb.location) @ pb.rotation_quaternion.to_matrix().to_4x4()
        if b.parent:
            p_world = world_mats.get(b.parent.name, b.parent.matrix_local)
            rel_rest = b.parent.matrix_local.inverted() @ rest_local
            world_mats[bname] = p_world @ rel_rest @ actual_basis
        else:
            world_mats[bname] = rest_local @ actual_basis

        pb.keyframe_insert(data_path="rotation_quaternion", frame=frame)
        pb.keyframe_insert(data_path="location", frame=frame)

    # Root & Spine stay stable (slight lunge/twist can come from shoulder shifts)
    set_bone_world("root", bones["root"].matrix_local, allow_loc=False)
    set_bone_world("spine_fp", bones["spine_fp"].matrix_local, allow_loc=False)

    # ---------------- RIGHT ARM (LONGSWORD) ----------------
    sh_r_shift = state.get("shoulder_r_shift", Vector((0, 0, 0)))
    sh_r = SHOULDER_R + sh_r_shift
    # Clavicle points from chest to shifted shoulder
    clav_r_head = bones["clavicle_r"].head_local
    clav_r_m = build_basis_y_up(sh_r - clav_r_head, Vector((0, 0, 1))).to_4x4()
    clav_r_m.translation = clav_r_head
    set_bone_world("clavicle_r", clav_r_m, allow_loc=False)

    tgt_r = state["hand_r"]
    pole_r = state.get("elbow_r_pole", Vector((0.46, 0.14, 0.04)))
    elb_r, wri_r = solve_2bone_ik(sh_r, tgt_r, L_UPPER_R, L_LOWER_R, pole_r)

    uarm_r_m = build_basis_y_up(elb_r - sh_r, Vector((0, 1, 0))).to_4x4()
    uarm_r_m.translation = sh_r
    set_bone_world("upperarm_r", uarm_r_m, allow_loc=True)

    larm_r_m = build_basis_y_up(wri_r - elb_r, Vector((0, 0, 1))).to_4x4()
    larm_r_m.translation = elb_r
    set_bone_world("lowerarm_r", larm_r_m, allow_loc=False)

    # Hand aligns naturally with forearm -> blade grip direction!
    blade_u = state["blade_dir"].normalized()
    edge_u = state["blade_edge"].normalized()
    # Make edge_u strictly orthogonal to blade_u
    edge_u = (edge_u - blade_u * edge_u.dot(blade_u))
    if edge_u.length < 1e-5:
        edge_u = Vector((0, 1, 0))
    else:
        edge_u.normalize()

    # Gauntlet wrist stays anatomically STRAIGHT in line with the forearm (plate hourglass cuff
    # restricts wrist droop to ~20 deg max), letting the sword sit in a natural handshake grip!
    forearm_dir = (wri_r - elb_r).normalized()
    straight_w = float(state.get("wrist_straight", 0.72))
    # Project edge_u within a realistic +/-22 deg cone of forearm_dir so the wrist never kinks downward!
    dot_fe = max(-1.0, min(1.0, forearm_dir.dot(edge_u)))
    ang_fe = math.acos(dot_fe)
    max_wrist_rad = math.radians(22.0)
    if ang_fe > 1e-4:
        target_ang = min(ang_fe * (1.0 - straight_w), max_wrist_rad)
        t_w = target_ang / ang_fe
        hand_fwd = slerp_vec(forearm_dir, edge_u, t_w)
    else:
        hand_fwd = forearm_dir
    hand_r_m = build_basis_y_up(hand_fwd, blade_u).to_4x4()
    hand_r_m.translation = wri_r
    set_bone_world("hand_r", hand_r_m, allow_loc=False)

    # weapon_r bone: local +Y = blade_u (Hilt->Tip), local -Z = edge_u (Cutting Edge Forward!)
    # Seat grip cleanly against inner leather palm (-X_hand) at y_hand = +6.0cm
    hand_dorsal_r = hand_r_m.col[0].xyz.normalized()
    weap_pos = wri_r + hand_fwd * 0.060 - hand_dorsal_r * 0.024
    weap_r_m = build_basis_y_up(blade_u, -edge_u).to_4x4()
    weap_r_m.translation = weap_pos
    set_bone_world("weapon_r", weap_r_m, allow_loc=True)

    # Helper to curl a 3-bone finger chain cleanly around weapon or shield strap
    def pose_finger_chain(side_str, fname, curl_axis_world, phalanx_angles_deg):
        hand_name = f"hand_{side_str}"
        hand_curr = world_mats[hand_name]
        hand_rest = bones[hand_name].matrix_local
        cum_rad = 0.0
        for pi in range(3):
            bname = f"{fname}_0{pi + 1}_{side_str}"
            b = bones[bname]
            p_name = b.parent.name
            p_curr = world_mats[p_name]
            p_rest = bones[p_name].matrix_local
            uncurl_m = p_curr @ p_rest.inverted() @ b.matrix_local
            cum_rad += math.radians(phalanx_angles_deg[pi])
            rot_curl = Matrix.Rotation(cum_rad, 3, curl_axis_world)
            # Also compute uncurled rotation relative to hand for clean curl axis application
            uncurl_from_hand = hand_curr @ hand_rest.inverted() @ b.matrix_local
            tgt_m3 = rot_curl @ uncurl_from_hand.to_3x3()
            tgt_m4 = tgt_m3.to_4x4()
            tgt_m4.translation = uncurl_m.translation
            set_bone_world(bname, tgt_m4, allow_loc=False)

    # Right Hand Finger Curl onto weapon_r Longsword grip:
    # Meshy fp_gauntlet_v1 already has ~35 deg natural curve in rest pose, so moderate curl closes
    # cleanly around the leather hilt without crumpling palm plates or clipping fingertips!
    curl_axis_r = hand_r_m.col[2].xyz.normalized()
    for fname, angs in (
        ("index",  (24.0, 32.0, 20.0)),
        ("middle", (26.0, 34.0, 22.0)),
        ("ring",   (28.0, 36.0, 22.0)),
        ("pinky",  (26.0, 32.0, 20.0)),
    ):
        pose_finger_chain("r", fname, curl_axis_r, angs)
    thumb_axis_r = (-0.45 * hand_r_m.col[1].xyz + 0.85 * hand_r_m.col[2].xyz - 0.25 * hand_dorsal_r).normalized()
    pose_finger_chain("r", "thumb", thumb_axis_r, (16.0, 20.0, 14.0))

    # ---------------- LEFT ARM (HEATER SHIELD) ----------------
    sh_l_shift = state.get("shoulder_l_shift", Vector((0, 0, 0)))
    sh_l = SHOULDER_L + sh_l_shift
    clav_l_head = bones["clavicle_l"].head_local
    clav_l_m = build_basis_y_up(sh_l - clav_l_head, Vector((0, 0, 1))).to_4x4()
    clav_l_m.translation = clav_l_head
    set_bone_world("clavicle_l", clav_l_m, allow_loc=False)

    tgt_l = state["hand_l"]
    pole_l = state.get("elbow_l_pole", Vector((-0.50, 0.08, 0.00)))
    elb_l, wri_l = solve_2bone_ik(sh_l, tgt_l, L_UPPER_L, L_LOWER_L, pole_l)

    uarm_l_m = build_basis_y_up(elb_l - sh_l, Vector((0, 1, 0))).to_4x4()
    uarm_l_m.translation = sh_l
    set_bone_world("upperarm_l", uarm_l_m, allow_loc=True)

    larm_l_m = build_basis_y_up(wri_l - elb_l, Vector((0, 0, 1))).to_4x4()
    larm_l_m.translation = elb_l
    set_bone_world("lowerarm_l", larm_l_m, allow_loc=False)

    # Orient hand_l tangentially along the shield back (shld_fwd x shld_up) and offset shld_pos
    # outward along +shld_fwd (~8.8cm) so fingers curl around rear enarmes with ZERO shield-face clipping!
    shld_up = state["shield_up"].normalized()
    shld_fwd = state["shield_fwd"].normalized()
    hand_l_fwd = shld_fwd.cross(shld_up).normalized()
    hand_l_m = build_basis_y_up(hand_l_fwd, shld_up).to_4x4()
    hand_l_m.translation = wri_l
    set_bone_world("hand_l", hand_l_m, allow_loc=False)

    # Left Hand Finger Curl around rear enarmes (moderate curl matching rest curvature)
    curl_axis_l = hand_l_m.col[2].xyz.normalized()
    for fname, angs in (
        ("index",  (-22.0, -28.0, -18.0)),
        ("middle", (-24.0, -30.0, -20.0)),
        ("ring",   (-24.0, -30.0, -20.0)),
        ("pinky",  (-22.0, -26.0, -18.0)),
    ):
        pose_finger_chain("l", fname, curl_axis_l, angs)
    thumb_axis_l = (0.45 * hand_l_m.col[1].xyz - 0.85 * hand_l_m.col[2].xyz - 0.25 * hand_l_m.col[0].xyz).normalized()
    pose_finger_chain("l", "thumb", thumb_axis_l, (14.0, 18.0, 12.0))

    # shield_l bone sits cleanly outside forearm & gauntlet knuckles:
    # local +Y = shield_up (Shield top), local -Z = shield_fwd (Convex front face pointing toward enemy!)
    shld_pos = elb_l.lerp(wri_l, 0.90) + shld_fwd * 0.088
    shld_l_m = build_basis_y_up(shld_up, -shld_fwd).to_4x4()
    shld_l_m.translation = shld_pos
    set_bone_world("shield_l", shld_l_m, allow_loc=True)


# ==============================================================================
# 4. SMOOTH CURVE INTERPOLATION & 7 HANDCRAFTED FIRST-PERSON COMBAT ANIMATIONS
# ==============================================================================
def ease_smooth(u):
    return u * u * (3.0 - 2.0 * u)

def ease_in_quad(u):
    return u * u

def ease_out_cubic(u):
    return 1.0 - (1.0 - u) ** 3

def ease_inout_cubic(u):
    return 4.0 * u * u * u if u < 0.5 else 1.0 - ((-2.0 * u + 2.0) ** 3) / 2.0

def ease_whip(u):
    """Fast explosive launch with weighty deceleration at end of swing."""
    return 1.0 - (1.0 - u) ** 2.4


def slerp_vec(v0, v1, t):
    """Spherical interpolation between two 3D direction vectors so blade arcs stay silky smooth!"""
    a = v0.normalized()
    b = v1.normalized()
    dot = max(-1.0, min(1.0, a.dot(b)))
    if dot > 0.9995:
        return a.lerp(b, t).normalized()
    if dot < -0.9995:
        # 180-deg fallback via +Y forward arc
        mid = Vector((0, 1, 0))
        return slerp_vec(a, mid, t * 2.0) if t < 0.5 else slerp_vec(mid, b, (t - 0.5) * 2.0)
    theta = math.acos(dot)
    sin_t = math.sin(theta)
    return (a * math.sin((1.0 - t) * theta) + b * math.sin(t * theta)) / sin_t


def eval_track(frame, keyframes):
    """
    Evaluates a list of (frame, state_dict, ease_fn_into_this_key) at integer `frame`
    using vector lerp for positions and spherical slerp for blade/shield directions!
    """
    if frame <= keyframes[0][0]:
        return keyframes[0][1]
    if frame >= keyframes[-1][0]:
        return keyframes[-1][1]

    for i in range(len(keyframes) - 1):
        f0, s0, _ = keyframes[i]
        f1, s1, ease_fn = keyframes[i + 1]
        if f0 <= frame <= f1:
            raw_u = (frame - f0) / max(1.0, float(f1 - f0))
            t = ease_fn(raw_u) if ease_fn else raw_u
            out = {}
            for k in s0:
                if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd"):
                    out[k] = slerp_vec(s0[k], s1[k], t)
                elif isinstance(s0[k], (int, float)):
                    out[k] = float(s0[k]) * (1.0 - t) + float(s1[k]) * t
                else:
                    out[k] = s0[k].lerp(s1[k], t)
            return out
    return keyframes[-1][1]


def build_all_animations(arm_obj):
    """
    Authors all 7 60FPS First-Person Knight combat animations sampled cleanly at every frame
    via our Analytical 2-Bone IK + Camera-Space Blade/Shield solver!
    Eye sits at (0.00, -0.104, 0.458) looking +Y (92 deg horizontal FOV).
    Pass 2 Design Goals:
      - Lower, forward-extended, aggressive dark-fantasy Knight Guard Stance (~82-88% arm reach,
        blade angled menacingly forward ~40 deg above horizontal instead of upright/cramped).
      - Full anatomical shoulder/torso protraction & rotation so every Slash, Thrust, Overhead,
        Block, and Parry achieves wide, extended, weighty, readable arcs away from the body.
      - Zero crosshair obstruction during Idle/Block and zero shield-blade clipping.
    """
    # Classic Right-Shoulder / Outward-Right Knight Resting Guard (Skyrim / Vermintide / Elden Ring style):
    # Forearm & straight wrist align naturally (~12 deg!) with the forward-up cutting edge while the blade
    # tilts back & outward-right toward the shoulder, keeping the entire center 80% of screen crystal clear!
    READY = {
        "hand_r":           Vector((0.30, 0.46, 0.21)),
        "blade_dir":        Vector((0.38, -0.16, 0.91)).normalized(),  # Natural outward-right & back shoulder cant!
        "blade_edge":       Vector((-0.24, 0.95, 0.20)).normalized(),  # Cutting edge forward-left aligned with straight forearm!
        "elbow_r_pole":     Vector((0.50, 0.14, 0.02)),                # Relaxed athletic elbow, straight wrist line!
        "shoulder_r_shift": Vector((0.00, 0.06, -0.01)),
        "wrist_straight":   0.92,

        "hand_l":           Vector((-0.36, 0.44, 0.04)),
        "shield_up":        Vector((0.18, 0.10, 0.98)).normalized(),
        "shield_fwd":       Vector((-0.64, 0.76, 0.08)).normalized(),
        "elbow_l_pole":     Vector((-0.56, 0.14, -0.10)),
        "shoulder_l_shift": Vector((-0.01, 0.07, -0.02)),
    }

    def pose(**kw):
        p = {k: (v.copy() if hasattr(v, "copy") else v) for k, v in READY.items()}
        for k, v in kw.items():
            if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd"):
                p[k] = Vector(v).normalized()
            elif k == "wrist_straight":
                p[k] = float(v)
            else:
                p[k] = Vector(v)
        return p

    # Braced Heater Shield Guard: pushed forward away from face, crisp sightline gap to crosshair
    # while keeping center sightline clear; sword stays coiled outward-right ready to riposte!
    BLOCK_BRACE = pose(
        hand_r=(0.33, 0.44, 0.22),
        blade_dir=(0.32, -0.12, 0.94),
        blade_edge=(-0.24, 0.96, 0.16),
        elbow_r_pole=(0.52, 0.12, 0.02),
        shoulder_r_shift=(0.02, 0.04, -0.01),
        wrist_straight=0.92,

        hand_l=(-0.25, 0.54, 0.13),
        shield_up=(0.15, -0.14, 0.98),
        shield_fwd=(-0.30, 0.94, 0.14),
        elbow_l_pole=(-0.52, 0.24, -0.04),
        shoulder_l_shift=(0.03, 0.13, 0.00),
    )

    anim_specs = {}

    # ------------------------------------------------------------------
    # 1. A_FP_Knight_Idle (120 frames = 2.00s grounded steel-weight breathing)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Idle"] = (1, 120, [
        (1,   READY, None),
        (60,  pose(
            hand_r=(0.305, 0.466, 0.222),
            blade_dir=(0.37, -0.15, 0.916),
            hand_l=(-0.365, 0.448, 0.052),
            shoulder_r_shift=(0.00, 0.065, -0.004),
            shoulder_l_shift=(-0.01, 0.075, -0.014),
        ), ease_smooth),
        (120, READY, ease_smooth),
    ])

    # ------------------------------------------------------------------
    # 2. A_FP_Knight_SlashRight (56 frames = 0.93s: R -> L wide horizontal-diagonal cleave!)
    #    Windup: 1-21 (0.35s) | Active: 22-35 (0.23s) | Recovery: 36-56 (0.35s)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_SlashRight"] = (1, 56, [
        (1,  READY, None),
        # Wide-right torso coil: crossguard & steel clearly readable cocked on right third of FP view!
        (17, pose(
            hand_r=(0.42, 0.35, 0.32),
            blade_dir=(0.76, 0.24, 0.60),
            blade_edge=(-0.62, 0.44, 0.65),
            elbow_r_pole=(0.64, 0.04, 0.08),
            shoulder_r_shift=(0.05, -0.04, 0.02),
            hand_l=(-0.38, 0.46, 0.04),
            shield_fwd=(-0.54, 0.83, 0.08),
            shoulder_l_shift=(0.01, 0.08, -0.02),
        ), ease_inout_cubic),
        # Heavy steel apex poise hang (4 frames of coiled torque — readable during Heavy charge hold!)
        (21, pose(
            hand_r=(0.44, 0.33, 0.34),
            blade_dir=(0.80, 0.18, 0.57),
            blade_edge=(-0.58, 0.46, 0.67),
            elbow_r_pole=(0.66, 0.02, 0.10),
            shoulder_r_shift=(0.06, -0.06, 0.03),
            hand_l=(-0.38, 0.46, 0.04),
            shield_fwd=(-0.54, 0.83, 0.08),
            shoulder_l_shift=(0.01, 0.08, -0.02),
        ), ease_smooth),
        # Early active: explosive wide-extended launch sweeping at chest/crosshair height!
        (25, pose(
            hand_r=(0.30, 0.56, 0.34),
            blade_dir=(0.58, 0.72, 0.38),       # Full gleaming blade entering upper-right!
            blade_edge=(-0.80, 0.56, -0.20),    # Cutting edge leading hard LEFT!
            elbow_r_pole=(0.56, 0.22, 0.08),
            shoulder_r_shift=(0.02, 0.09, 0.01),
            hand_l=(-0.42, 0.36, 0.00),
            shield_fwd=(-0.66, 0.74, 0.06),
            shoulder_l_shift=(-0.02, 0.02, -0.03),
        ), ease_in_quad),
        # Mid-cleave: FULL EXTENDED ARM + TORSO LUNGE slicing right across crosshair & enemy chest!
        (29, pose(
            hand_r=(-0.02, 0.63, 0.33),
            blade_dir=(-0.68, 0.68, 0.26),      # Wide gleaming horizontal steel bar ripping dead across crosshair!
            blade_edge=(-0.70, -0.68, -0.22),   # Edge cleaving hard LEFT-DOWN through enemy chest!
            elbow_r_pole=(0.34, 0.30, 0.08),
            shoulder_r_shift=(-0.06, 0.17, 0.01),
            hand_l=(-0.44, 0.26, -0.05),        # Shield drops cleanly out of sword's path!
            shield_fwd=(-0.74, 0.66, 0.06),
            shoulder_l_shift=(-0.05, -0.04, -0.04),
        ), None),
        # Late active wide-left follow-through (clearly visible above shield, wide crescent finish!)
        (35, pose(
            hand_r=(-0.25, 0.50, 0.26),
            blade_dir=(-0.92, 0.34, 0.20),
            blade_edge=(-0.34, -0.92, -0.18),
            elbow_r_pole=(0.14, 0.28, 0.03),
            shoulder_r_shift=(-0.09, 0.13, 0.00),
            hand_l=(-0.44, 0.24, -0.05),
            shield_fwd=(-0.76, 0.64, 0.06),
            shoulder_l_shift=(-0.05, -0.05, -0.04),
        ), ease_out_cubic),
        # Weighty steel deceleration settle on left
        (41, pose(
            hand_r=(-0.21, 0.48, 0.23),
            blade_dir=(-0.86, 0.48, 0.16),
            blade_edge=(-0.46, -0.86, -0.22),
            elbow_r_pole=(0.18, 0.26, 0.01),
            shoulder_r_shift=(-0.07, 0.10, -0.01),
            hand_l=(-0.40, 0.32, 0.00),
            shoulder_l_shift=(-0.03, 0.01, -0.03),
        ), ease_out_cubic),
        (56, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 3. A_FP_Knight_SlashLeft (56 frames = 0.93s: L -> R wide horizontal-diagonal backhand cleave!)
    #    Windup: 1-21 (0.35s) | Active: 22-35 (0.23s) | Recovery: 36-56 (0.35s)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_SlashLeft"] = (1, 56, [
        (1,  READY, None),
        # Deep cross-body left coil above dropped shield — crisp diagonal steel silhouette on left!
        (17, pose(
            hand_r=(-0.22, 0.42, 0.29),
            blade_dir=(-0.82, 0.24, 0.52),
            blade_edge=(0.54, 0.48, 0.69),
            elbow_r_pole=(0.14, 0.24, 0.02),
            shoulder_r_shift=(-0.09, 0.09, 0.01),
            hand_l=(-0.44, 0.24, -0.05),
            shield_fwd=(-0.76, 0.64, 0.06),
            shoulder_l_shift=(-0.05, -0.05, -0.04),
        ), ease_inout_cubic),
        # Heavy steel apex poise hang (4 frames)
        (21, pose(
            hand_r=(-0.24, 0.40, 0.31),
            blade_dir=(-0.85, 0.18, 0.50),
            blade_edge=(0.50, 0.52, 0.69),
            elbow_r_pole=(0.12, 0.24, 0.03),
            shoulder_r_shift=(-0.10, 0.08, 0.02),
            hand_l=(-0.44, 0.24, -0.05),
            shield_fwd=(-0.76, 0.64, 0.06),
            shoulder_l_shift=(-0.05, -0.05, -0.04),
        ), ease_smooth),
        # Early active: explosive extended cleave launching across left-center at chest height!
        (25, pose(
            hand_r=(-0.04, 0.58, 0.33),
            blade_dir=(-0.48, 0.78, 0.40),
            blade_edge=(0.86, 0.46, -0.22),
            elbow_r_pole=(0.28, 0.28, 0.06),
            shoulder_r_shift=(-0.04, 0.15, 0.01),
            hand_l=(-0.42, 0.32, -0.01),
            shoulder_l_shift=(-0.03, 0.00, -0.03),
        ), ease_in_quad),
        # Mid-cleave: FULL EXTENDED ARM sweeping L -> R dead across crosshair & enemy chest!
        (29, pose(
            hand_r=(0.22, 0.63, 0.33),
            blade_dir=(0.70, 0.66, 0.26),       # Wide gleaming horizontal steel flash ripping L -> R!
            blade_edge=(0.68, -0.70, -0.22),
            elbow_r_pole=(0.52, 0.26, 0.08),
            shoulder_r_shift=(0.04, 0.15, 0.01),
            hand_l=(-0.36, 0.42, 0.04),
            shoulder_l_shift=(0.00, 0.06, -0.02),
        ), None),
        # Late active wide-right extended follow-through (clearly readable on right third!)
        (35, pose(
            hand_r=(0.38, 0.49, 0.27),
            blade_dir=(0.90, 0.36, 0.24),
            blade_edge=(0.36, -0.90, -0.22),
            elbow_r_pole=(0.62, 0.16, 0.04),
            shoulder_r_shift=(0.07, 0.08, 0.00),
            hand_l=(-0.36, 0.45, 0.05),
            shoulder_l_shift=(0.01, 0.08, -0.02),
        ), ease_out_cubic),
        # Momentum settle rebound on far right
        (41, pose(
            hand_r=(0.36, 0.48, 0.24),
            blade_dir=(0.82, 0.54, 0.18),
            blade_edge=(0.52, -0.82, -0.24),
            elbow_r_pole=(0.58, 0.16, 0.02),
            shoulder_r_shift=(0.05, 0.06, -0.01),
            hand_l=(-0.36, 0.44, 0.04),
        ), ease_out_cubic),
        (56, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 4. A_FP_Knight_Thrust (50 frames = 0.83s — Wheel Up / Thumb 1)
    #    Windup: 1-14 (0.23s) | Active: 15-28 (0.23s) | Recovery: 29-50 (0.37s)
    #    Coils low-right with crisp crossguard silhouette -> Explodes straight through crosshair!
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Thrust"] = (1, 50, [
        (1,  READY, None),
        # Chamber back low-right: gauntlet, crossguard & full tapered blade aligned like a lance!
        (14, pose(
            hand_r=(0.29, 0.30, 0.22),
            blade_dir=(-0.22, 0.96, 0.18),
            blade_edge=(0.46, -0.06, 0.88),
            elbow_r_pole=(0.54, 0.00, -0.02),
            shoulder_r_shift=(0.04, -0.07, -0.02),
            hand_l=(-0.30, 0.48, 0.12),         # Shield guards forward-left cleanly while center stays open
            shield_fwd=(-0.40, 0.91, 0.12),
            shoulder_l_shift=(0.02, 0.10, -0.01),
        ), ease_inout_cubic),
        # Explosive mid-lunge forward drive!
        (19, pose(
            hand_r=(0.19, 0.52, 0.25),
            blade_dir=(-0.18, 0.98, 0.12),
            blade_edge=(0.76, 0.04, 0.65),
            elbow_r_pole=(0.46, 0.20, 0.00),
            shoulder_r_shift=(0.00, 0.09, 0.00),
            hand_l=(-0.33, 0.44, 0.10),
            shield_fwd=(-0.48, 0.87, 0.10),
            shoulder_l_shift=(0.00, 0.06, -0.02),
        ), ease_in_quad),
        # FULL-EXTENSION SPEAR PIERCE straight through crosshair into enemy chest!
        (24, pose(
            hand_r=(0.13, 0.66, 0.27),
            blade_dir=(-0.14, 0.985, 0.10),     # Dead-center piercing line!
            blade_edge=(0.92, 0.10, 0.38),      # Authentic corkscrew wrist twist on penetration!
            elbow_r_pole=(0.42, 0.28, 0.02),
            shoulder_r_shift=(-0.03, 0.16, 0.01),
            hand_l=(-0.36, 0.36, 0.07),         # Counter-rotating left shoulder for fencing power!
            shield_fwd=(-0.58, 0.81, 0.08),
            shoulder_l_shift=(-0.02, 0.01, -0.02),
        ), ease_out_cubic),
        # Brief penetration hold (4 frames)
        (28, pose(
            hand_r=(0.14, 0.65, 0.27),
            blade_dir=(-0.14, 0.985, 0.10),
            blade_edge=(0.90, 0.10, 0.42),
            elbow_r_pole=(0.42, 0.27, 0.02),
            shoulder_r_shift=(-0.03, 0.15, 0.01),
            hand_l=(-0.36, 0.37, 0.07),
            shield_fwd=(-0.58, 0.81, 0.08),
            shoulder_l_shift=(-0.02, 0.02, -0.02),
        ), ease_smooth),
        # Weighty extraction pull-back before settling smoothly into READY
        (36, pose(
            hand_r=(0.25, 0.42, 0.18),
            blade_dir=(-0.22, 0.90, 0.38),
            blade_edge=(-0.10, 0.38, -0.92),
            elbow_r_pole=(0.48, 0.12, -0.05),
            shoulder_r_shift=(0.01, 0.04, -0.02),
            hand_l=(-0.36, 0.42, 0.05),
        ), ease_inout_cubic),
        (50, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 5. A_FP_Knight_Overhead (64 frames = 1.07s — Wheel Down / Thumb 2)
    #    Windup: 1-27 (0.45s) | Active: 28-40 (0.22s) | Recovery: 41-64 (0.40s)
    #    High Vom Tag crown hoist -> Crushing extended downward vertical chop with visible low stop!
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Overhead"] = (1, 64, [
        (1,  READY, None),
        # Hoist high over right brow with clear gauntlet & blade silhouette
        (22, pose(
            hand_r=(0.24, 0.37, 0.47),
            blade_dir=(-0.26, -0.06, 0.96),
            blade_edge=(-0.12, 0.99, 0.06),
            elbow_r_pole=(0.54, 0.14, 0.22),
            shoulder_r_shift=(0.03, -0.04, 0.07),
            hand_l=(-0.38, 0.40, 0.02),
            shoulder_l_shift=(-0.02, 0.04, -0.03),
        ), ease_inout_cubic),
        # Heavy steel apex poise hang coiled BACK over crown (5 frames)
        (27, pose(
            hand_r=(0.22, 0.33, 0.50),
            blade_dir=(-0.22, -0.24, 0.94),
            blade_edge=(-0.10, 0.96, 0.24),
            elbow_r_pole=(0.54, 0.12, 0.26),
            shoulder_r_shift=(0.04, -0.06, 0.08),
            hand_l=(-0.38, 0.38, 0.01),
            shoulder_l_shift=(-0.02, 0.03, -0.03),
        ), ease_smooth),
        # Early plunge: extending FAR forward over top of screen!
        (31, pose(
            hand_r=(0.14, 0.56, 0.43),
            blade_dir=(-0.14, 0.56, 0.82),
            blade_edge=(-0.08, 0.82, -0.57),
            elbow_r_pole=(0.48, 0.24, 0.18),
            shoulder_r_shift=(0.00, 0.09, 0.04),
            hand_l=(-0.38, 0.36, 0.01),
        ), ease_in_quad),
        # Mid-cleave: FULL EXTENDED ARM slamming vertically through skull & crosshair!
        (35, pose(
            hand_r=(0.06, 0.64, 0.28),
            blade_dir=(-0.10, 0.94, 0.32),
            blade_edge=(-0.06, 0.32, -0.95),
            elbow_r_pole=(0.42, 0.28, 0.08),
            shoulder_r_shift=(-0.04, 0.16, 0.00),
            hand_l=(-0.38, 0.34, 0.01),
            shoulder_l_shift=(-0.02, 0.00, -0.03),
        ), None),
        # Deep crushing low follow-through stop — kept cleanly visible inside lower-center frame!
        (40, pose(
            hand_r=(0.02, 0.58, 0.19),
            blade_dir=(-0.12, 0.88, -0.46),
            blade_edge=(-0.06, -0.46, -0.89),
            elbow_r_pole=(0.38, 0.24, -0.01),
            shoulder_r_shift=(-0.06, 0.13, -0.02),
            hand_l=(-0.38, 0.34, 0.01),
            shoulder_l_shift=(-0.02, 0.00, -0.03),
        ), ease_out_cubic),
        # Heavy recoil bounce at bottom (6 frames)
        (46, pose(
            hand_r=(0.04, 0.56, 0.21),
            blade_dir=(-0.12, 0.91, -0.40),
            blade_edge=(-0.06, -0.40, -0.91),
            elbow_r_pole=(0.39, 0.24, 0.00),
            shoulder_r_shift=(-0.05, 0.11, -0.01),
            hand_l=(-0.37, 0.38, 0.03),
        ), ease_smooth),
        (64, READY, ease_inout_cubic),
    ])

    # ------------------------------------------------------------------
    # 6. A_FP_Knight_Block (60 frames = 1.00s braced Heater Shield guard loop)
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_Block"] = (1, 60, [
        (1,  BLOCK_BRACE, None),
        (30, pose(
            hand_r=(0.335, 0.446, 0.232),
            blade_dir=(0.31, -0.11, 0.944),
            blade_edge=(-0.24, 0.96, 0.16),
            elbow_r_pole=(0.52, 0.12, 0.03),
            shoulder_r_shift=(0.02, 0.045, -0.005),
            wrist_straight=0.92,

            hand_l=(-0.245, 0.548, 0.142),
            shield_up=(0.15, -0.14, 0.98),
            shield_fwd=(-0.30, 0.94, 0.14),
            elbow_l_pole=(-0.52, 0.24, -0.03),
            shoulder_l_shift=(0.03, 0.135, 0.006),
        ), ease_smooth),
        (60, BLOCK_BRACE, ease_smooth),
    ])

    # ------------------------------------------------------------------
    # 7. A_FP_Knight_ParrySnap (36 frames = 0.60s explosive Timed-Parry deflect snap!)
    #    Active Parry Window: 1-14 (0.23s) | Settle into Block: 15-36
    # ------------------------------------------------------------------
    anim_specs["A_FP_Knight_ParrySnap"] = (1, 36, [
        (1,  READY, None),
        # Explosive 8-frame forward-and-across Heater Shield deflect bash (clear of crosshair!) + sword riposte coil!
        (9,  pose(
            hand_r=(0.37, 0.40, 0.22),
            blade_dir=(0.50, -0.20, 0.84),      # Right sword coils further outward-right in coordinated torque!
            blade_edge=(-0.28, 0.94, 0.20),
            elbow_r_pole=(0.58, 0.06, 0.02),
            shoulder_r_shift=(0.05, -0.03, -0.01),
            wrist_straight=0.88,

            hand_l=(-0.18, 0.62, 0.155),        # Explosive forward-right ram deflect leaving crosshair 100% clear!
            shield_up=(0.34, -0.18, 0.92),      # Bold deflecting cant glancing enemy steel aside!
            shield_fwd=(0.18, 0.96, 0.22),
            elbow_l_pole=(-0.47, 0.30, 0.01),
            shoulder_l_shift=(0.06, 0.18, 0.005),
        ), ease_whip),
        # Crisp steel-clash deflect hold (6 frames)
        (15, pose(
            hand_r=(0.35, 0.42, 0.22),
            blade_dir=(0.40, -0.16, 0.90),
            blade_edge=(-0.26, 0.95, 0.18),
            elbow_r_pole=(0.55, 0.09, 0.02),
            shoulder_r_shift=(0.03, 0.00, -0.01),
            wrist_straight=0.90,

            hand_l=(-0.20, 0.59, 0.145),
            shield_up=(0.26, -0.16, 0.95),
            shield_fwd=(0.00, 0.98, 0.19),
            elbow_l_pole=(-0.49, 0.28, -0.01),
            shoulder_l_shift=(0.05, 0.16, 0.00),
        ), ease_smooth),
        # Smooth weighty settle into braced BLOCK_BRACE
        (36, BLOCK_BRACE, ease_inout_cubic),
    ])

    created_actions = {}
    for aname, (f_start, f_end, keyframes) in anim_specs.items():
        act = bpy.data.actions.new(name=aname)
        if not arm_obj.animation_data:
            arm_obj.animation_data_create()
        arm_obj.animation_data.action = act
        bpy.context.scene.frame_start = f_start
        bpy.context.scene.frame_end = f_end
        # Bake EVERY frame at 60 FPS analytically so curves have ZERO quaternion/Euler interpolation wobble!
        for f in range(f_start, f_end + 1):
            st = eval_track(f, keyframes)
            apply_ik_pose_frame(arm_obj, f, st)
        created_actions[aname] = (act, f_start, f_end)
        print(f"[AshenFP] Authored {aname}: {f_end - f_start + 1} frames ({(f_end - f_start + 1)/60.0:.2f}s @ 60fps)")

    return created_actions


# ==============================================================================
# 5. MULTI-FRAME FIRST-PERSON 92-DEG FOV FILMSTRIP RENDERER (SEE EVERY SWING!)
# ==============================================================================
def render_fp_filmstrips(arm_obj, created_actions):
    """
    Attaches SM_Weapon_KnightLongsword_01 and SM_Shield_KnightHeater_01 using the EXACT
    socket basis that UE 5.8 uses, places an exact 92-deg horizontal FOV First-Person Camera
    at the exact AshenCharacter.cpp offset, and renders multi-frame contact sheets of ALL
    combat animations so we can visually inspect every phase before UE5 import!
    """
    scene = bpy.context.scene
    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    os.makedirs(qa_dir, exist_ok=True)

    # Reset to rest pose to parent preview meshes cleanly onto weapon_r & shield_l
    arm_obj.animation_data.action = None
    for pb in arm_obj.pose.bones:
        pb.rotation_quaternion = Quaternion((1.0, 0.0, 0.0, 0.0))
        pb.location = Vector((0.0, 0.0, 0.0))
    bpy.context.view_layer.update()

    def attach_mesh_to_bone(fbx_path, bone_name, local_loc=(0, 0, 0), local_rot_deg=(0, 0, 0), local_scale=1.0):
        before = set(bpy.context.scene.objects)
        bpy.ops.import_scene.fbx(filepath=fbx_path)
        added = [o for o in bpy.context.scene.objects if o not in before and o.type == "MESH" and not o.name.startswith("UCX_")]
        for o in list(bpy.context.scene.objects):
            if o not in before and o.name.startswith("UCX_"):
                bpy.data.objects.remove(o, do_unlink=True)

        # weapon_r / shield_l rest bone has head->tail along +Z (bone +Y = +Z world, bone -Z = +Y world, bone +X = +X world).
        # So in rest pose, a +Z-up mesh placed at bone head with rot_z = +90 (or 0) matches our exact UE5 socket!
        b_mat = arm_obj.matrix_world @ arm_obj.pose.bones[bone_name].matrix
        b_head = arm_obj.matrix_world @ arm_obj.data.bones[bone_name].head_local
        for o in added:
            o.location = b_head + Vector(local_loc)
            o.rotation_euler = Euler(tuple(math.radians(a) for a in local_rot_deg), "XYZ")
            o.scale = Vector((local_scale, local_scale, local_scale))
            bpy.context.view_layer.update()
            c = o.constraints.new("CHILD_OF")
            c.target = arm_obj
            c.subtarget = bone_name
            c.inverse_matrix = b_mat.inverted()
        return added

    # Longsword: +Z blade up, +X crossguard -> rotate Z +90 so +X crossguard & cutting edge point along +Y (bone -Z = edge_u!)
    attach_mesh_to_bone(
        os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Weapon_KnightLongsword_01.fbx"),
        "weapon_r", local_loc=(0.0, 0.0, -0.02), local_rot_deg=(0, 0, 90), local_scale=1.0
    )
    # Heater Shield: +Z up, -Y convex front -> rotate Z +180 so convex front faces +Y (bone -Z = shield_fwd!)
    attach_mesh_to_bone(
        os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Shield_KnightHeater_01.fbx"),
        "shield_l", local_loc=(0.0, 0.0, 0.0), local_rot_deg=(0, 0, 0), local_scale=0.86
    )

    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 480
    scene.render.resolution_y = 270
    scene.render.image_settings.file_format = "PNG"
    scene.view_settings.view_transform = "AgX"

    world = bpy.data.worlds.new("__FP_QA_World")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.04, 0.045, 0.055, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    def add_light(name, loc, energy, color):
        ld = bpy.data.lights.new(name, "AREA")
        ld.energy = energy
        ld.color = color
        ld.size = 1.6
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = Vector(loc)
        lo.rotation_euler = (Vector((0, 0.45, 0.30)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()

    add_light("__FP_Key", (0.9, 1.2, 1.3), 110.0, (1.0, 0.88, 0.72))
    add_light("__FP_Rim", (-0.9, 1.1, 0.9), 70.0, (0.72, 0.84, 1.0))

    # EXACT 1:1 replica of UE 5.8 AshenCharacter.cpp FirstPersonCamera (FOV = 92 deg horizontal)!
    # In AshenCharacter.cpp: Arms at RelativeLocation=(5, 0, -22)cm, Scale=0.48 ->
    # Eye relative to Arms-local meters = (0.0, -5/48, +22/48) = (0.0, -0.104, 0.458), looking straight +Y!
    cam_d = bpy.data.cameras.new("__FP_Cam")
    cam_d.lens_unit = "FOV"
    cam_d.angle = math.radians(92.0)
    cam_d.clip_start = 0.01
    cam_o = bpy.data.objects.new("__FP_Cam", cam_d)
    scene.collection.objects.link(cam_o)
    scene.camera = cam_o
    cam_o.location = Vector((0.0, -0.104, 0.458))
    cam_o.rotation_euler = (Vector((0.0, 1.0, 0.458)) - cam_o.location).to_track_quat("-Z", "Y").to_euler()

    tmp = os.path.join(qa_dir, "__tmp_fp_strip.png")

    def render_strip(rows_spec, out_name):
        row_imgs = []
        for aname, frames in rows_spec:
            act, _, _ = created_actions[aname]
            arm_obj.animation_data.action = act
            cols = []
            for f in frames:
                scene.frame_set(f)
                bpy.context.view_layer.update()
                arr = qa.render_to_array(scene, tmp)
                # Draw subtle center crosshair (+) on each frame so we verify exact aim alignment!
                ch, cw, _ = arr.shape
                cy, cx = ch // 2, cw // 2
                arr[cy - 1 : cy + 1, cx - 10 : cx + 10, :3] = (0.95, 0.80, 0.35)
                arr[cy - 10 : cy + 10, cx - 1 : cx + 1, :3] = (0.95, 0.80, 0.35)
                # Border separator
                arr[:, :2, :3] = 0.18
                arr[:2, :, :3] = 0.18
                cols.append(arr)
            row_imgs.append(np.concatenate(cols, axis=1))
        # Stack top-to-bottom (remember save_rgba_array flips Y, so reverse rows so row 0 is at TOP!)
        comp = np.concatenate(list(reversed(row_imgs)), axis=0)
        out_path = os.path.join(qa_dir, out_name)
        qa.save_rgba_array(comp, out_path)
        print(f"[AshenFP] Saved FP Filmstrip -> {out_path}")

    # Filmstrip 1: SlashRight (Top row) & SlashLeft (Bottom row) — 6 defining frames each!
    render_strip([
        ("A_FP_Knight_SlashRight", [1, 18, 26, 30, 34, 42]),
        ("A_FP_Knight_SlashLeft",  [1, 18, 26, 30, 34, 42]),
    ], "fp_filmstrip_slashes.png")

    # Filmstrip 2: Thrust (Top), Overhead (Middle), ParrySnap & Block (Bottom) — 6 frames each!
    render_strip([
        ("A_FP_Knight_Thrust",    [1, 14, 19, 24, 31, 42]),
        ("A_FP_Knight_Overhead",  [1, 22, 31, 35, 40, 54]),
        ("A_FP_Knight_ParrySnap", [1, 5,  9,  16, 26, 36]),
    ], "fp_filmstrip_thrust_overhead_parry.png")

    if os.path.exists(tmp):
        os.remove(tmp)

    # Remove temporary preview weapon/shield objects before FBX export!
    for o in list(bpy.context.scene.objects):
        if o not in (arm_obj, bpy.data.objects.get("SKM_FP_KnightArms")):
            bpy.data.objects.remove(o, do_unlink=True)


# ==============================================================================
# 6. 1:1 CM UE 5.8 FBX EXPORT (ZERO 0.01x SCALE SHRINK!)
# ==============================================================================
def export_skeletal_and_anims(arm_obj, mesh_obj, created_actions):
    export_root = os.path.join(REPO_ROOT, "ArtSource", "Exports")
    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    os.makedirs(export_root, exist_ok=True)
    os.makedirs(qa_dir, exist_ok=True)

    req_bones = [
        "root", "spine_fp",
        "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "weapon_r",
        "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "shield_l",
    ] + [f"{s}_r" for s in FINGER_BONE_SUFFIXES] + [f"{s}_l" for s in FINGER_BONE_SUFFIXES]

    actions_list = [act for act, _, _ in created_actions.values()]
    report = qa.run_skeletal_qa_gate(
        asset_name="SKM_FP_KnightArms",
        arm_obj=arm_obj,
        mesh_objs=[mesh_obj],
        required_bones=req_bones,
        expected_height_cm=None,
        expected_z_min_cm=None,
        export_dir=export_root,
        qa_dir=qa_dir,
        render_qa_sheet=True,
        do_export=True,
        scale_to_cm=True,
        actions=actions_list,
        frame_end=120,
        pose_action=created_actions["A_FP_Knight_Idle"][0],
    )
    print(f"[AshenFP] Exported 1:1 cm Analytical-IK SkeletalMesh + 7 60FPS Actions -> {report['fbx_path']} ({report['status']})")


def main():
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    parser = argparse.ArgumentParser(description="Build Ashen Spire FP Knight Arms + 60 FPS Animations")
    parser.add_argument("--reel-out", default=os.path.join(REPO_ROOT, "ArtSource", "QA", "fp_knight_motion_reel.mp4"))
    parser.add_argument("--pass-label", default="PASS 1")
    parser.add_argument("--skip-export", action="store_true")
    parser.add_argument("--with-strips", action="store_true")
    args = parser.parse_args(argv)

    clear_scene()
    arm_obj, mesh_obj = build_armature_and_mesh()
    created_actions = build_all_animations(arm_obj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SKM_FP_KnightArms.blend"))

    # Render split-screen 60 FPS H.264 MP4 Motion Review Reel (FP 92-deg FOV + 3/4 Side View)
    reel.render_split_screen_motion_reel(
        arm_obj,
        created_actions,
        REPO_ROOT,
        out_mp4=args.reel_out,
        pass_label=args.pass_label,
    )

    if args.with_strips:
        render_fp_filmstrips(arm_obj, created_actions)

    if not args.skip_export:
        export_skeletal_and_anims(arm_obj, mesh_obj, created_actions)


if __name__ == "__main__":
    main()
