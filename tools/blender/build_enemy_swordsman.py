"""
Ashen Spire — Rigged Gothic Plate-Armored Humanoid Swordsman + 10 60FPS Animations
==================================================================================
Builds a grounded photorealistic 184cm dark-fantasy Gothic Knight Swordsman
(`SKM_Enemy_Swordsman.fbx`) with:
  - Fluted Gothic cuirass, layered pauldrons, armet visor helm with bronze crest,
    tassets/faulds, chainmail skirt, fluted vambraces, hourglass gauntlets,
    poleyn knee guards, greaves & sabatons.
  - Clean UE5-ready 1:1 cm Humanoid Skeleton (weapon_r & shield_l sockets matching
    SM_Weapon_KnightLongsword_01 and SM_Shield_KnightHeater_01!).
  - 10 60 FPS analytical-IK combat animations with clear, readable parryable tells:
      A_Enemy_IdleGuard, A_Enemy_WalkCombat, A_Enemy_SlashRight, A_Enemy_SlashLeft,
      A_Enemy_Overhead, A_Enemy_Thrust, A_Enemy_Block,
      A_Enemy_HitFlinchLeft, A_Enemy_HitFlinchRight, A_Enemy_PostureBreak.
  - Severable dismemberment StaticMesh chunks (`SM_Enemy_SeveredHelm_01.fbx`,
    `SM_Enemy_SeveredArmR_01.fbx`) for lethal Physics Asset constraint-break kills.
  - Renders BOTH a 2x2 Turnaround QA Sheet (with 180cm human scale ref) AND a
    60 FPS H.264 `.mp4` Motion Review Reel (Front Duelist View + 3/4 Side View)!

Run headless:
    "C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" -b -P tools/blender/build_enemy_swordsman.py
"""

import argparse
import math
import os
import subprocess
import sys
import tempfile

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


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


# ==============================================================================
# 1. CANONICAL SHARED HUMANOID SKELETON (A-POSE, 184 CM, +Y FWD, +X RIGHT, +Z UP)
# ==============================================================================
PELVIS      = Vector((0.00, 0.00, 0.96))
SPINE_01    = Vector((0.00, 0.00, 1.12))
SPINE_02    = Vector((0.00, 0.00, 1.32))
NECK_01     = Vector((0.00, 0.00, 1.49))
HEAD_BASE   = Vector((0.00, 0.00, 1.565))
HEAD_TOP    = Vector((0.00, 0.00, 1.84))  # 184.0cm Rival Climber Gothic Knight!

SHOULDER_R  = Vector(( 0.200, -0.020, 1.410))
ELBOW_R     = Vector(( 0.345, -0.020, 1.190))
WRIST_R     = Vector(( 0.475,  0.060, 0.980))
HAND_END_R  = Vector(( 0.540,  0.090, 0.870))
WEAPON_R    = Vector(( 0.505,  0.080, 0.930))

SHOULDER_L  = Vector((-0.200, -0.020, 1.410))
ELBOW_L     = Vector((-0.345, -0.020, 1.190))
WRIST_L     = Vector((-0.475,  0.060, 0.980))
HAND_END_L  = Vector((-0.540,  0.090, 0.870))
SHIELD_L    = Vector((-0.475,  0.060, 0.980))

HIP_R       = Vector(( 0.135,  0.010, 0.920))
KNEE_R      = Vector(( 0.140,  0.020, 0.490))
ANKLE_R     = Vector(( 0.170, -0.010, 0.090))
FOOT_R_TIP  = Vector(( 0.170,  0.140, 0.030))

HIP_L       = Vector((-0.135,  0.010, 0.920))
KNEE_L      = Vector((-0.140,  0.020, 0.490))
ANKLE_L     = Vector((-0.170, -0.010, 0.090))
FOOT_L_TIP  = Vector((-0.170,  0.140, 0.030))

L_UARM  = (ELBOW_R - SHOULDER_R).length
L_LARM  = (WRIST_R - ELBOW_R).length
L_THIGH = (KNEE_R - HIP_R).length
L_CALF  = (ANKLE_R - KNEE_R).length

CORE_HUMANOID_BONES = [
    "root", "pelvis", "spine_01", "spine_02", "neck_01", "head",
    "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r", "weapon_r",
    "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l", "shield_l",
    "thigh_r", "calf_r", "foot_r",
    "thigh_l", "calf_l", "foot_l",
]

STANDARD_MORPHS = ["Morph_Muscle", "Morph_Heavy", "Morph_Slim", "Morph_FrameAlt"]

MESHY_ENEMY_DIR = os.path.join(
    REPO_ROOT, "ArtSource", "Meshy", "enemy_knight_v1",
    "Meshy_AI_model_20261203_image-to-3d-texture_fbx"
)
MESHY_ENEMY_FBX = os.path.join(MESHY_ENEMY_DIR, "Meshy_AI_model_20261203_image-to-3d-texture.fbx")
MESHY_ENEMY_CACHE_BLEND = os.path.join(REPO_ROOT, "ArtSource", "Blends", "_enemy_knight_meshy_clean.blend")


# ==============================================================================
# 2. MESHY NORMALIZATION, MODULAR SPLITTING, SEALED CAPS & SHAPE KEYS
# ==============================================================================
def add_tapered_plate(bm, p0, p1, rx0, ry0, rx1, ry1, segs=14, n_rings=6, mat_idx=1, flutes=False, bulge_amt=0.04):
    p0, p1 = Vector(p0), Vector(p1)
    axis = p1 - p0
    if axis.length < 1e-5:
        return []
    z_dir = axis.normalized()
    up_ref = Vector((0, 0, 1)) if abs(z_dir.z) < 0.92 else Vector((0, 1, 0))
    x_dir = up_ref.cross(z_dir).normalized()
    y_dir = z_dir.cross(x_dir).normalized()

    rings = []
    for ri in range(n_rings):
        t = ri / float(n_rings - 1)
        c = p0.lerp(p1, t)
        bulge = 1.0 + bulge_amt * math.sin(t * math.pi)
        rx = (rx0 * (1.0 - t) + rx1 * t) * bulge
        ry = (ry0 * (1.0 - t) + ry1 * t) * bulge
        ring = []
        for si in range(segs):
            ang = 2.0 * math.pi * si / segs
            pt = c + x_dir * (math.cos(ang) * rx) + y_dir * (math.sin(ang) * ry)
            ring.append(bm.verts.new(pt))
        rings.append(ring)

    verts = [v for r in rings for v in r]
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
    return verts


def assign_ashen_preview_materials(mesh_obj):
    mesh_obj.data.materials.clear()
    calibrated_d = os.path.join(REPO_ROOT, "ArtSource", "Textures", "T_Ashen_EnemyKnightMeshy_D.png")
    mat_armor = qa.make_pbr_texture_mat(
        "MI_Ashen_RivalArmor",
        base_color_path=calibrated_d if os.path.exists(calibrated_d) else os.path.join(MESHY_ENEMY_DIR, "Meshy_AI_model_20261203_image-to-3d-texture.png"),
        normal_path=os.path.join(MESHY_ENEMY_DIR, "Meshy_AI_model_20261203_image-to-3d-texture_normal.png"),
        roughness_path=os.path.join(MESHY_ENEMY_DIR, "Meshy_AI_model_20261203_image-to-3d-texture_roughness.png"),
        metallic_path=os.path.join(MESHY_ENEMY_DIR, "Meshy_AI_model_20261203_image-to-3d-texture_metallic.png"),
        fallback_color=(0.14, 0.145, 0.16),
        fallback_roughness=0.35,
        fallback_metallic=0.88,
    )
    mesh_obj.data.materials.append(mat_armor)
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WornLeather", (0.06, 0.038, 0.025), 0.72, 0.0, 34.0, 0.16))
    mesh_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.08, 0.082, 0.090), 0.42, 0.84, 28.0, 0.15))


def _load_normalized_meshy_knight_bmesh():
    """Loads the 184.0cm (+Y fwd, Z=0) decimated Meshy enemy_knight_v1 bmesh (building cache if missing)."""
    if not os.path.exists(MESHY_ENEMY_CACHE_BLEND):
        if not os.path.exists(MESHY_ENEMY_FBX):
            raise FileNotFoundError(f"Missing Meshy enemy knight FBX: {MESHY_ENEMY_FBX}")
        tmp_scene = bpy.data.scenes.new("__TmpMeshyLoad")
        bpy.context.window.scene = tmp_scene
        bpy.ops.import_scene.fbx(filepath=MESHY_ENEMY_FBX)
        qa.set_metric_scene(tmp_scene)
        meshes = [o for o in tmp_scene.objects if o.type == "MESH"]
        for o in list(tmp_scene.objects):
            if o.type != "MESH":
                bpy.data.objects.remove(o, do_unlink=True)
        bpy.ops.object.select_all(action="DESELECT")
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        if len(meshes) > 1:
            bpy.ops.object.join()
        obj = bpy.context.active_object
        qa.apply_all_transforms([obj])
        obj.data.calc_loop_triangles()
        tris = len(obj.data.loop_triangles)
        if tris > 60000:
            dec = obj.modifiers.new(name="Decimate", type="DECIMATE")
            dec.decimate_type = "COLLAPSE"
            dec.ratio = 60000.0 / float(tris)
            dec.use_collapse_triangulate = False
            bpy.ops.object.modifier_apply(modifier=dec.name)
        bm = bmesh.new()
        bm.from_mesh(obj.data)
        bmesh.ops.transform(bm, matrix=Matrix.Rotation(math.pi, 4, "Z"), verts=bm.verts)
        xs = [v.co.x for v in bm.verts]
        ys = [v.co.y for v in bm.verts]
        zs = [v.co.z for v in bm.verts]
        cx = 0.5 * (min(xs) + max(xs))
        cy = 0.5 * (min(ys) + max(ys))
        zmin, zmax = min(zs), max(zs)
        sc = 1.840 / (zmax - zmin)
        bmesh.ops.transform(bm, matrix=Matrix.Diagonal((sc, sc, sc, 1.0)) @ Matrix.Translation((-cx, -cy, -zmin)), verts=bm.verts)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        return bm

    # Append object cleanly from cached normalized blend
    with bpy.data.libraries.load(MESHY_ENEMY_CACHE_BLEND, link=False) as (data_from, data_to):
        data_to.objects = ["EnemyKnight_Normalized"]
    loaded_obj = data_to.objects[0]
    bm = bmesh.new()
    bm.from_mesh(loaded_obj.data)
    bpy.data.objects.remove(loaded_obj, do_unlink=True)
    return bm


def _cap_open_boundary_loops(bm, mat_idx=1, inset_offset=0.0):
    """Finds open boundary loops in bm and seals each with a recessed dark interior cap."""
    bm.edges.ensure_lookup_table()
    boundary_edges = [e for e in bm.edges if len(e.link_faces) == 1]
    if not boundary_edges:
        return []
    adj = {}
    for e in boundary_edges:
        v0, v1 = e.verts[0], e.verts[1]
        adj.setdefault(v0, []).append(e)
        adj.setdefault(v1, []).append(e)

    visited = set()
    cap_verts = []
    for start_e in boundary_edges:
        if start_e in visited:
            continue
        loop_edges = []
        loop_verts = []
        cur_e = start_e
        cur_v = start_e.verts[0]
        while cur_e is not None and cur_e not in visited:
            visited.add(cur_e)
            loop_edges.append(cur_e)
            loop_verts.append(cur_v)
            nxt_v = cur_e.other_vert(cur_v)
            nxt_e = None
            for cand in adj.get(nxt_v, []):
                if cand not in visited:
                    nxt_e = cand
                    break
            cur_v = nxt_v
            cur_e = nxt_e

        if len(loop_verts) >= 3:
            center = sum((v.co for v in loop_verts), Vector((0, 0, 0))) / float(len(loop_verts))
            # Only cap compact neck/wrist/elbow cuts (< 13cm radius); NEVER fan-cap wide concave armpit/skirt hems!
            max_rad = max((v.co - center).length for v in loop_verts)
            if max_rad > 0.13:
                continue
            # Offset cap center slightly along average edge normal/inward if requested
            if inset_offset != 0.0:
                center.z += inset_offset
            cv = bm.verts.new(center)
            cap_verts.append(cv)
            for le in loop_edges:
                lf = le.link_faces[0]
                v_a, v_b = le.verts[0], le.verts[1]
                # Match opposite winding of boundary face lf so cap normal faces outward
                lf_verts = list(lf.verts)
                ia = lf_verts.index(v_a)
                if lf_verts[(ia + 1) % len(lf_verts)] == v_b:
                    tri = (v_b, v_a, cv)
                else:
                    tri = (v_a, v_b, cv)
                try:
                    f = bm.faces.new(tri)
                    f.material_index = mat_idx
                except ValueError:
                    pass
    return cap_verts


def _keep_largest_islands(bm, max_islands=1, min_face_frac=0.08):
    """Prunes tiny detached stray fragments (e.g. clipped tasset/skirt bits) from a split armor slot."""
    bm.faces.ensure_lookup_table()
    if not bm.faces:
        return
    visited = set()
    islands = []
    for f in bm.faces:
        if f in visited:
            continue
        stack = [f]
        comp = []
        visited.add(f)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for e in cur.edges:
                for nf in e.link_faces:
                    if nf not in visited:
                        visited.add(nf)
                        stack.append(nf)
        islands.append(comp)
    islands.sort(key=len, reverse=True)
    largest = len(islands[0])
    keep = set()
    for idx, comp in enumerate(islands):
        if idx < max_islands or (len(comp) >= largest * min_face_frac and idx < max_islands + 1):
            keep.update(comp)
    kill_faces = [f for f in bm.faces if f not in keep]
    if kill_faces:
        bmesh.ops.delete(bm, geom=kill_faces, context="FACES")
    orphan_verts = [v for v in bm.verts if not v.link_faces]
    if orphan_verts:
        bmesh.ops.delete(bm, geom=orphan_verts, context="VERTS")


def _extract_face_subset_bmesh(src_bm, face_mask_fn, cap_mat_idx=1, do_cap=False, max_islands=1):
    """Extracts faces matching face_mask_fn into a standalone bmesh preserving UVs, prunes stray shards, and optionally seals tight neck/limb cuffs."""
    dst = bmesh.new()
    uv_src = src_bm.loops.layers.uv.active
    uv_dst = dst.loops.layers.uv.new("UVMap")
    vmap = {}
    for f in src_bm.faces:
        if not face_mask_fn(f):
            continue
        new_vs = []
        for v in f.verts:
            nv = vmap.get(v)
            if nv is None:
                nv = dst.verts.new(v.co)
                vmap[v] = nv
            new_vs.append(nv)
        try:
            nf = dst.faces.new(new_vs)
            nf.material_index = 0
            nf.smooth = True
            if uv_src is not None:
                for sl, dl in zip(f.loops, nf.loops):
                    dl[uv_dst].uv = sl[uv_src].uv
        except ValueError:
            pass
    _keep_largest_islands(dst, max_islands=max_islands)
    if do_cap:
        _cap_open_boundary_loops(dst, mat_idx=cap_mat_idx)
    bmesh.ops.recalc_face_normals(dst, faces=dst.faces)
    return dst


def _merge_bmesh_into(master_bm, src_bm, tag_layer, tag_id):
    uv_src = src_bm.loops.layers.uv.active
    uv_dst = master_bm.loops.layers.uv.active or master_bm.loops.layers.uv.new("UVMap")
    vmap = {}
    for v in src_bm.verts:
        nv = master_bm.verts.new(v.co)
        nv[tag_layer] = tag_id
        vmap[v] = nv
    for f in src_bm.faces:
        try:
            nf = master_bm.faces.new([vmap[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = True
            if uv_src is not None:
                for sl, dl in zip(f.loops, nf.loops):
                    dl[uv_dst].uv = sl[uv_src].uv
        except ValueError:
            pass


def _smoothstep(a, b, x):
    t = max(0.0, min(1.0, (x - a) / max(1e-5, b - a)))
    return t * t * (3.0 - 2.0 * t)


def _eval_morph_delta(co, morph_name):
    """Continuous 3D displacement field so BaseBody + all modular armor slots deform identically at seams."""
    x, y, z = co.x, co.y, co.z
    r_xy = math.hypot(x, y)
    if r_xy < 1e-4:
        return Vector((0.0, 0.0, 0.0))
    # Keep soles grounded (z <= 0.02) and weapon/shield grips cleanly aligned
    ground_mask = _smoothstep(0.01, 0.10, z)
    helm_damp = 1.0 - 0.85 * _smoothstep(1.53, 1.62, z)

    if morph_name == "Morph_Muscle":
        chest = math.exp(-((z - 1.36) / 0.18) ** 2)
        thigh = math.exp(-((z - 0.70) / 0.22) ** 2)
        arm = _smoothstep(0.18, 0.36, abs(x)) * (1.0 - _smoothstep(0.44, 0.56, abs(x)))
        amp = (0.065 * chest + 0.045 * thigh + 0.055 * arm) * ground_mask * helm_damp
        return Vector((x * amp, y * amp * 0.85, 0.0))

    if morph_name == "Morph_Heavy":
        belly = math.exp(-((z - 1.08) / 0.28) ** 2)
        limb = _smoothstep(0.12, 0.30, z) * (1.0 - _smoothstep(1.48, 1.60, z))
        amp_x = (0.115 * belly + 0.055 * limb) * ground_mask * helm_damp
        amp_y = (0.135 * belly + 0.060 * limb) * ground_mask * helm_damp
        return Vector((x * amp_x, y * amp_y, 0.0))

    if morph_name == "Morph_Slim":
        body = _smoothstep(0.08, 0.22, z) * (1.0 - _smoothstep(1.50, 1.62, z))
        amp = -0.075 * body * ground_mask * helm_damp
        return Vector((x * amp, y * amp * 0.90, 0.0))

    if morph_name == "Morph_FrameAlt":
        # Female-ready proportion shift: narrower shoulders/waist, slightly fuller hips, clean seam lock
        sh_taper = math.exp(-((z - 1.40) / 0.14) ** 2)
        waist_taper = math.exp(-((z - 1.13) / 0.12) ** 2)
        hip_curve = math.exp(-((z - 0.88) / 0.13) ** 2) * (1.0 - _smoothstep(0.22, 0.36, abs(x)))
        dx = x * ((-0.085 * sh_taper - 0.105 * waist_taper + 0.070 * hip_curve) * ground_mask * helm_damp)
        dy = y * ((-0.055 * sh_taper - 0.075 * waist_taper + 0.055 * hip_curve) * ground_mask * helm_damp)
        return Vector((dx, dy, 0.0))

    return Vector((0.0, 0.0, 0.0))


def apply_standardized_morphs(mesh_obj):
    mesh_obj.shape_key_add(name="Basis", from_mix=False)
    for mname in STANDARD_MORPHS:
        sk = mesh_obj.shape_key_add(name=mname, from_mix=False)
        sk.value = 0.0
        for i, v in enumerate(mesh_obj.data.vertices):
            sk.data[i].co = v.co + _eval_morph_delta(v.co, mname)


def _compute_rival_vertex_weights(co, tag_id):
    """
    Computes normalized vertex weights for a vertex at `co` with region `tag_id`:
      0=Helm, 1=Cuirass, 2=Arms_UpperR, 3=Arms_LowerR, 4=Arms_L, 5=Greaves
    Strictly isolates right-arm weights across ELBOW_R (zero bleed between upperarm_r & lowerarm_r!).
    """
    x, y, z = co.x, co.y, co.z
    if tag_id == 0:  # Helm
        return {"head": 1.0}

    if tag_id == 2:  # Proximal Right Arm (strictly upperarm_r, ZERO lowerarm_r)
        return {"upperarm_r": 1.0}

    if tag_id == 3:  # Distal Right Arm (strictly lowerarm_r / hand_r, ZERO upperarm_r)
        fwd_r = (WRIST_R - ELBOW_R).normalized()
        d_el = (co - ELBOW_R).dot(fwd_r)
        t = _smoothstep(L_LARM - 0.025, L_LARM + 0.015, d_el)
        if t <= 0.001:
            return {"lowerarm_r": 1.0}
        if t >= 0.999:
            return {"hand_r": 1.0}
        return {"lowerarm_r": 1.0 - t, "hand_r": t}

    if tag_id == 4:  # Left Arm
        u_dir = (ELBOW_L - SHOULDER_L).normalized()
        l_dir = (WRIST_L - ELBOW_L).normalized()
        d_sh = (co - SHOULDER_L).dot(u_dir)
        d_el = (co - ELBOW_L).dot(l_dir)
        if d_sh < L_UARM - 0.03:
            return {"upperarm_l": 1.0}
        if d_el < 0.03:
            t = _smoothstep(L_UARM - 0.03, L_UARM + 0.03, d_sh)
            return {"upperarm_l": 1.0 - t, "lowerarm_l": t} if 0.001 < t < 0.999 else ({"upperarm_l": 1.0} if t <= 0.001 else {"lowerarm_l": 1.0})
        t_h = _smoothstep(L_LARM - 0.025, L_LARM + 0.015, d_el)
        if t_h <= 0.001:
            return {"lowerarm_l": 1.0}
        if t_h >= 0.999:
            return {"hand_l": 1.0}
        return {"lowerarm_l": 1.0 - t_h, "hand_l": t_h}

    if tag_id == 1:  # Cuirass / Torso
        if z < 1.01:
            return {"pelvis": 1.0}
        if z < 1.09:
            t = _smoothstep(1.01, 1.09, z)
            return {"pelvis": 1.0 - t, "spine_01": t}
        if z < 1.20:
            return {"spine_01": 1.0}
        if z < 1.28:
            t = _smoothstep(1.20, 1.28, z)
            return {"spine_01": 1.0 - t, "spine_02": t}
        if z < 1.44:
            return {"spine_02": 1.0}
        if z < 1.50:
            t = _smoothstep(1.44, 1.50, z)
            return {"spine_02": 1.0 - t, "neck_01": t}
        return {"neck_01": 1.0}

    # tag_id == 5: Greaves / Legs
    side = "r" if x >= 0.0 else "l"
    if z > 0.54:
        return {f"thigh_{side}": 1.0}
    if z > 0.44:
        t = _smoothstep(0.54, 0.44, z)
        return {f"thigh_{side}": 1.0 - t, f"calf_{side}": t}
    if z > 0.12:
        return {f"calf_{side}": 1.0}
    if z > 0.06:
        t = _smoothstep(0.12, 0.06, z)
        return {f"calf_{side}": 1.0 - t, f"foot_{side}": t}
    return {f"foot_{side}": 1.0}


def _create_skinned_slot_object(name, src_bm, tag_layer, arm_obj, scene):
    mesh = bpy.data.meshes.new(name)
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    assign_ashen_preview_materials(obj)

    src_bm.verts.ensure_lookup_table()
    src_bm.to_mesh(mesh)
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()

    # Add vertex groups for ALL core humanoid bones for clean LeaderPose sharing
    for bname in CORE_HUMANOID_BONES:
        obj.vertex_groups.new(name=bname)
    for vi, v in enumerate(src_bm.verts):
        wdict = _compute_rival_vertex_weights(v.co, v[tag_layer])
        for bn, wv in wdict.items():
            if wv > 1e-5:
                obj.vertex_groups[bn].add([vi], wv, "REPLACE")

    apply_standardized_morphs(obj)

    obj.parent = arm_obj
    mod = obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = arm_obj
    return obj


def _build_basebody_bmesh():
    """Builds the dark padded gambeson/chainmail under-suit with sealed elbow stump cap at ELBOW_R."""
    bm = bmesh.new()
    tag_layer = bm.verts.layers.int.new("ashen_tag")
    uv_layer = bm.loops.layers.uv.new("UVMap")

    def add_seg(p0, p1, rx0, ry0, rx1, ry1, tag_id, mat_idx=2):
        # Slightly recessed (0.76x) dark-iron maille/undersuit so it seals joints & dismemberment stumps
        # without ever protruding through the outer Meshy plate armor!
        vs = add_tapered_plate(bm, p0, p1, rx0 * 0.76, ry0 * 0.76, rx1 * 0.76, ry1 * 0.76, segs=14, n_rings=5, mat_idx=2, flutes=False, bulge_amt=0.02)
        for v in vs:
            if v.is_valid:
                v[tag_layer] = tag_id

    # Torso & Neck (tag 1 = Cuirass/Torso weights)
    add_seg((0, 0, 0.84), (0, 0, 1.06), 0.145, 0.105, 0.135, 0.098, tag_id=1, mat_idx=1)
    add_seg((0, 0, 1.05), (0, 0, 1.29), 0.135, 0.098, 0.158, 0.112, tag_id=1, mat_idx=1)
    add_seg((0, 0, 1.26), (0, 0, 1.48), 0.158, 0.112, 0.165, 0.105, tag_id=1, mat_idx=2)
    add_seg(NECK_01, HEAD_BASE + Vector((0, 0, 0.02)), 0.068, 0.068, 0.062, 0.064, tag_id=1, mat_idx=2)
    # Head base interior core (tag 0 = head)
    add_seg(HEAD_BASE, HEAD_TOP - Vector((0, 0, 0.04)), 0.088, 0.098, 0.072, 0.082, tag_id=0, mat_idx=1)

    # Right Arm split cleanly at ELBOW_R (tag 2 = upperarm_r only, tag 3 = lowerarm_r/hand_r only)
    add_seg(SHOULDER_R, ELBOW_R, 0.062, 0.062, 0.046, 0.046, tag_id=2, mat_idx=2)
    add_seg(ELBOW_R, WRIST_R, 0.044, 0.044, 0.034, 0.034, tag_id=3, mat_idx=1)
    add_seg(WRIST_R, HAND_END_R, 0.036, 0.028, 0.026, 0.020, tag_id=3, mat_idx=1)

    # Left Arm (tag 4)
    add_seg(SHOULDER_L, ELBOW_L, 0.062, 0.062, 0.046, 0.046, tag_id=4, mat_idx=2)
    add_seg(ELBOW_L, WRIST_L, 0.044, 0.044, 0.034, 0.034, tag_id=4, mat_idx=1)
    add_seg(WRIST_L, HAND_END_L, 0.036, 0.028, 0.026, 0.020, tag_id=4, mat_idx=1)

    # Legs (tag 5, grounded flat at Z=0.005 so BaseBody matches 184cm footprint without poking below Z=0)
    for hip, knee, ankle, ftip in ((HIP_R, KNEE_R, ANKLE_R, FOOT_R_TIP), (HIP_L, KNEE_L, ANKLE_L, FOOT_L_TIP)):
        add_seg(hip, knee, 0.076, 0.078, 0.056, 0.058, tag_id=5, mat_idx=2)
        add_seg(knee, ankle, 0.056, 0.058, 0.042, 0.044, tag_id=5, mat_idx=1)
        add_seg((ankle.x, ankle.y - 0.02, 0.035), (ftip.x, ftip.y - 0.02, 0.028), 0.042, 0.032, 0.034, 0.022, tag_id=5, mat_idx=1)

    # Box UVs for BaseBody
    for f in bm.faces:
        for l in f.loops:
            p = l.vert.co
            l[uv_layer].uv = (p.x * 1.5 + p.y * 0.5, p.z * 1.5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    return bm, tag_layer


def build_enemy_armature_and_mesh():
    scene = bpy.context.scene
    qa.set_metric_scene(scene)
    scene.render.fps = 60

    arm_data = bpy.data.armatures.new("SK_Humanoid")
    arm_obj = bpy.data.objects.new("Armature", arm_data)
    scene.collection.objects.link(arm_obj)
    bpy.context.view_layer.objects.active = arm_obj
    bpy.ops.object.mode_set(mode="EDIT")

    eb = arm_data.edit_bones

    def add_bone(name, head, tail, parent=None, roll=0.0, align_z=None):
        b = eb.new(name)
        b.head = Vector(head)
        b.tail = Vector(tail)
        b.roll = roll
        if align_z is not None:
            b.align_roll(Vector(align_z))
        if parent:
            b.parent = parent
        return b

    b_root    = add_bone("root",       (0, 0, 0),    (0, 0, 0.18))
    b_pelvis  = add_bone("pelvis",     PELVIS,       SPINE_01,   b_root)
    b_spine1  = add_bone("spine_01",   SPINE_01,     SPINE_02,   b_pelvis)
    b_spine2  = add_bone("spine_02",   SPINE_02,     NECK_01,    b_spine1)
    b_neck    = add_bone("neck_01",    NECK_01,      HEAD_BASE,  b_spine2)
    b_head    = add_bone("head",       HEAD_BASE,    HEAD_TOP,   b_neck)

    # Right Arm + Weapon (align_z=(0,1,0) aligns hand_r +Z thumb with A-pose forward thumb!)
    b_clav_r  = add_bone("clavicle_r", (0.04, -0.02, 1.41), SHOULDER_R, b_spine2)
    b_uarm_r  = add_bone("upperarm_r", SHOULDER_R,   ELBOW_R,    b_clav_r)
    b_larm_r  = add_bone("lowerarm_r", ELBOW_R,      WRIST_R,    b_uarm_r)
    b_hand_r  = add_bone("hand_r",     WRIST_R,      HAND_END_R, b_larm_r, align_z=(0.0, 1.0, 0.0))
    b_weap_r  = add_bone("weapon_r",   WEAPON_R,     WEAPON_R + Vector((0, 0, 0.22)), b_hand_r, roll=0.0)

    # Left Arm + Shield
    b_clav_l  = add_bone("clavicle_l", (-0.04, -0.02, 1.41), SHOULDER_L, b_spine2)
    b_uarm_l  = add_bone("upperarm_l", SHOULDER_L,   ELBOW_L,    b_clav_l)
    b_larm_l  = add_bone("lowerarm_l", ELBOW_L,      WRIST_L,    b_uarm_l)
    b_hand_l  = add_bone("hand_l",     WRIST_L,      HAND_END_L, b_larm_l, align_z=(0.0, 1.0, 0.0))
    b_shld_l  = add_bone("shield_l",   SHIELD_L,     SHIELD_L + Vector((0, 0, 0.22)), b_larm_l, roll=0.0)

    # Legs
    b_thigh_r = add_bone("thigh_r",    HIP_R,        KNEE_R,     b_pelvis)
    b_calf_r  = add_bone("calf_r",     KNEE_R,       ANKLE_R,    b_thigh_r)
    b_foot_r  = add_bone("foot_r",     ANKLE_R,      FOOT_R_TIP, b_calf_r)

    b_thigh_l = add_bone("thigh_l",    HIP_L,        KNEE_L,     b_pelvis)
    b_calf_l  = add_bone("calf_l",     KNEE_L,       ANKLE_L,    b_thigh_l)
    b_foot_l  = add_bone("foot_l",     ANKLE_L,      FOOT_L_TIP, b_calf_l)

    bpy.ops.object.mode_set(mode="OBJECT")
    for pb in arm_obj.pose.bones:
        pb.rotation_mode = "QUATERNION"

    # Load 184cm normalized Meshy knight & split cleanly at Gothic plate armor seams
    src_bm = _load_normalized_meshy_knight_bmesh()
    forearm_r_dir = (WRIST_R - ELBOW_R).normalized()

    def is_helm(c):
        return c.z >= 1.555 and abs(c.x) < 0.145

    def is_arms(c):
        if c.z >= 1.28:
            x_seam = 0.195 - 0.192 * (c.z - 1.28)
            return abs(c.x) > x_seam
        if c.z >= 0.72:
            return abs(c.x) > 0.215
        return False

    def is_cuirass(c):
        return (not is_helm(c)) and (not is_arms(c)) and (c.z >= 0.75)

    def is_greaves(c):
        return (not is_helm(c)) and (not is_arms(c)) and (c.z < 0.75)

    bm_helm = _extract_face_subset_bmesh(src_bm, lambda f: is_helm(f.calc_center_median()), cap_mat_idx=2, do_cap=True, max_islands=1)
    bm_cuirass = _extract_face_subset_bmesh(src_bm, lambda f: is_cuirass(f.calc_center_median()), cap_mat_idx=2, do_cap=False, max_islands=1)
    bm_greaves = _extract_face_subset_bmesh(src_bm, lambda f: is_greaves(f.calc_center_median()), cap_mat_idx=2, do_cap=False, max_islands=2)

    bm_arm_ru = _extract_face_subset_bmesh(
        src_bm, lambda f: is_arms(f.calc_center_median()) and f.calc_center_median().x > 0 and (f.calc_center_median() - ELBOW_R).dot(forearm_r_dir) <= 0.0,
        cap_mat_idx=2, do_cap=True, max_islands=1,
    )
    bm_arm_rl = _extract_face_subset_bmesh(
        src_bm, lambda f: is_arms(f.calc_center_median()) and f.calc_center_median().x > 0 and (f.calc_center_median() - ELBOW_R).dot(forearm_r_dir) > 0.0,
        cap_mat_idx=2, do_cap=True, max_islands=1,
    )
    bm_arm_l = _extract_face_subset_bmesh(
        src_bm, lambda f: is_arms(f.calc_center_median()) and f.calc_center_median().x <= 0,
        cap_mat_idx=2, do_cap=False, max_islands=1,
    )
    src_bm.free()

    # Build SKM_Rival_Arms (combining Right Upper, Right Lower, Left Arm with ZERO cross-elbow vertices!)
    bm_arms = bmesh.new()
    arms_tag = bm_arms.verts.layers.int.new("ashen_tag")
    _merge_bmesh_into(bm_arms, bm_arm_ru, arms_tag, 2)
    _merge_bmesh_into(bm_arms, bm_arm_rl, arms_tag, 3)
    _merge_bmesh_into(bm_arms, bm_arm_l,  arms_tag, 4)

    # Tag Helm, Cuirass, Greaves
    def tag_all(bm, tid):
        tl = bm.verts.layers.int.new("ashen_tag")
        for v in bm.verts:
            v[tl] = tid
        return tl

    tl_helm = tag_all(bm_helm, 0)
    tl_cuir = tag_all(bm_cuirass, 1)
    tl_grev = tag_all(bm_greaves, 5)

    bm_base, tl_base = _build_basebody_bmesh()

    # Build combined SKM_Enemy_Swordsman (BaseBody + all 4 armor slots sharing exact SK_Humanoid skeleton)
    bm_comb = bmesh.new()
    tl_comb = bm_comb.verts.layers.int.new("ashen_tag")
    for sbm, tid in (
        (bm_helm, 0),
        (bm_cuirass, 1),
        (bm_arm_ru, 2),
        (bm_arm_rl, 3),
        (bm_arm_l, 4),
        (bm_greaves, 5),
    ):
        _merge_bmesh_into(bm_comb, sbm, tl_comb, tid)
    # Also merge BaseBody torso/neck/arm-stump interior into combined mesh
    bm_base.verts.ensure_lookup_table()
    uv_bsrc = bm_base.loops.layers.uv.active
    uv_cdst = bm_comb.loops.layers.uv.active or bm_comb.loops.layers.uv.new("UVMap")
    bvmap = {}
    for v in bm_base.verts:
        nv = bm_comb.verts.new(v.co)
        nv[tl_comb] = v[tl_base]
        bvmap[v] = nv
    for f in bm_base.faces:
        try:
            nf = bm_comb.faces.new([bvmap[v] for v in f.verts])
            nf.material_index = f.material_index
            nf.smooth = True
            if uv_bsrc is not None:
                for sl, dl in zip(f.loops, nf.loops):
                    dl[uv_cdst].uv = sl[uv_bsrc].uv
        except ValueError:
            pass

    obj_base     = _create_skinned_slot_object("SKM_Rival_BaseBody",  bm_base,    tl_base, arm_obj, scene)
    obj_helm     = _create_skinned_slot_object("SKM_Rival_Helm",      bm_helm,    tl_helm, arm_obj, scene)
    obj_cuirass  = _create_skinned_slot_object("SKM_Rival_Cuirass",   bm_cuirass, tl_cuir, arm_obj, scene)
    obj_arms     = _create_skinned_slot_object("SKM_Rival_Arms",      bm_arms,    arms_tag, arm_obj, scene)
    obj_greaves  = _create_skinned_slot_object("SKM_Rival_Greaves",   bm_greaves, tl_grev, arm_obj, scene)
    obj_combined = _create_skinned_slot_object("SKM_Enemy_Swordsman", bm_comb,    tl_comb, arm_obj, scene)

    # Save clean reference without stray custom props
    for b in (bm_base, bm_helm, bm_cuirass, bm_arms, bm_greaves, bm_comb, bm_arm_ru, bm_arm_rl, bm_arm_l):
        b.free()

    modular_objs = {
        "SKM_Rival_BaseBody": obj_base,
        "SKM_Rival_Helm": obj_helm,
        "SKM_Rival_Cuirass": obj_cuirass,
        "SKM_Rival_Arms": obj_arms,
        "SKM_Rival_Greaves": obj_greaves,
    }
    return arm_obj, obj_combined, modular_objs


def export_severed_dismemberment_meshes(export_root, qa_dir):
    """
    Extracts & exports two sealed, UCX-equipped, QA-gated StaticMeshes directly from
    the normalized Meshy Rival Climber armor:
      1. SM_Enemy_SeveredHelm_01.fbx  (HEAD_BASE at (0,0,0), sealed neck underside cap)
      2. SM_Enemy_SeveredArmR_01.fbx  (ELBOW_R at (0,0,0), forearm along +Y matching lowerarm_r bone space, sealed elbow cap)
    """
    scene = bpy.context.scene
    keep = set(scene.objects)
    src_bm = _load_normalized_meshy_knight_bmesh()
    forearm_r_dir = (WRIST_R - ELBOW_R).normalized()

    def build_chunk_and_qa(name, bm_chunk, xform_mat, ucx_center, ucx_size):
        bmesh.ops.transform(bm_chunk, matrix=xform_mat, verts=bm_chunk.verts)
        bmesh.ops.recalc_face_normals(bm_chunk, faces=bm_chunk.faces)

        m = bpy.data.meshes.new(name)
        o = bpy.data.objects.new(name, m)
        scene.collection.objects.link(o)
        assign_ashen_preview_materials(o)
        bm_chunk.to_mesh(m)
        bm_chunk.free()

        # Simplified UCX convex collision box
        cbm = bmesh.new()
        res = bmesh.ops.create_cube(cbm, size=1.0)
        bmesh.ops.transform(
            cbm,
            matrix=Matrix.Translation(Vector(ucx_center)) @ Matrix.Diagonal((ucx_size[0], ucx_size[1], ucx_size[2], 1.0)),
            verts=res["verts"],
        )
        cm = bpy.data.meshes.new(f"UCX_{name}_01")
        cbm.to_mesh(cm)
        cbm.free()
        co = bpy.data.objects.new(f"UCX_{name}_01", cm)
        scene.collection.objects.link(co)

        report = qa.run_qa_gate(
            asset_name=name,
            visual_objs=[o],
            collision_objs=[co],
            pivot_mode="grip",
            export_dir=export_root,
            qa_dir=qa_dir,
            expected_dims_cm=None,
            auto_smooth_angle_deg=65.0,
        )
        print(f"[AshenEnemy] Severed chunk QA {name}: {report['status']} -> {report['fbx_path']}")
        bpy.data.objects.remove(o, do_unlink=True)
        bpy.data.objects.remove(co, do_unlink=True)

    # 1. SM_Enemy_SeveredHelm_01 (HEAD_BASE at (0,0,0))
    bm_helm = _extract_face_subset_bmesh(
        src_bm,
        lambda f: f.calc_center_median().z >= 1.555 and abs(f.calc_center_median().x) < 0.145,
        cap_mat_idx=1,
        do_cap=True,
        max_islands=1,
    )
    build_chunk_and_qa(
        "SM_Enemy_SeveredHelm_01",
        bm_helm,
        Matrix.Translation(-HEAD_BASE),
        ucx_center=(0.0, 0.01, 0.14),
        ucx_size=(0.22, 0.26, 0.27),
    )

    # 2. SM_Enemy_SeveredArmR_01 (ELBOW_R at (0,0,0), forearm along +Y matching lowerarm_r bone space)
    def is_arm_rl(f):
        c = f.calc_center_median()
        in_arm = (c.z >= 1.28 and c.x > (0.195 - 0.192 * (c.z - 1.28))) or (0.72 <= c.z < 1.28 and c.x > 0.215)
        return in_arm and (c - ELBOW_R).dot(forearm_r_dir) > 0.0

    bm_arm_rl = _extract_face_subset_bmesh(src_bm, is_arm_rl, cap_mat_idx=1, do_cap=True, max_islands=1)
    larm_rest_m4 = build_basis_y_up(WRIST_R - ELBOW_R, Vector((0.0, 0.0, 1.0))).to_4x4()
    larm_rest_m4.translation = ELBOW_R
    build_chunk_and_qa(
        "SM_Enemy_SeveredArmR_01",
        bm_arm_rl,
        larm_rest_m4.inverted(),
        ucx_center=(0.0, 0.5 * L_LARM + 0.05, 0.0),
        ucx_size=(0.13, L_LARM + 0.18, 0.13),
    )

    src_bm.free()
    for o in list(scene.objects):
        if o not in keep:
            bpy.data.objects.remove(o, do_unlink=True)
    # Restore 60 FPS after QA studio renders
    scene.render.fps = 60
    scene.render.fps_base = 1.0


# ==============================================================================
# 3. FULL-BODY ANALYTICAL 2-BONE ARM & LEG IK SOLVER
# ==============================================================================
def solve_2bone_ik(root_p, target_p, l1, l2, pole_hint):
    to_t = target_p - root_p
    dist = to_t.length
    d = max(abs(l1 - l2) + 0.02, min((l1 + l2) * 0.992, dist))
    dir_t = to_t.normalized() if dist > 1e-5 else Vector((0, 1, 0))
    cos_a = max(-1.0, min(1.0, (l1 * l1 + d * d - l2 * l2) / (2.0 * l1 * d)))
    sin_a = math.sqrt(max(0.0, 1.0 - cos_a * cos_a))
    pole = pole_hint - root_p
    pole_perp = pole - dir_t * pole.dot(dir_t)
    pole_perp = pole_perp.normalized() if pole_perp.length > 1e-5 else Vector((0, 1, 0))
    mid = root_p + dir_t * (l1 * cos_a) + pole_perp * (l1 * sin_a)
    end = root_p + dir_t * d
    return mid, end


def build_basis_y_up(y_axis, z_hint):
    y = y_axis.normalized()
    z = z_hint - y * z_hint.dot(y)
    if z.length < 1e-5:
        alt = Vector((1, 0, 0)) if abs(y.x) < 0.9 else Vector((0, 0, 1))
        z = alt - y * alt.dot(y)
    z.normalize()
    x = y.cross(z).normalized()
    z = x.cross(y).normalized()
    return Matrix(((x.x, y.x, z.x), (x.y, y.y, z.y), (x.z, y.z, z.z)))


def slerp_vec(v0, v1, t):
    a, b = v0.normalized(), v1.normalized()
    dot = max(-1.0, min(1.0, a.dot(b)))
    if dot > 0.9995:
        return a.lerp(b, t).normalized()
    if dot < -0.9995:
        mid = Vector((0, 1, 0))
        return slerp_vec(a, mid, t * 2.0) if t < 0.5 else slerp_vec(mid, b, (t - 0.5) * 2.0)
    theta = math.acos(dot)
    return (a * math.sin((1.0 - t) * theta) + b * math.sin(t * theta)) / math.sin(theta)


def ease_smooth(u):       return u * u * (3.0 - 2.0 * u)
def ease_in_quad(u):      return u * u
def ease_out_cubic(u):    return 1.0 - (1.0 - u) ** 3
def ease_inout_cubic(u):  return 4.0 * u * u * u if u < 0.5 else 1.0 - ((-2.0 * u + 2.0) ** 3) / 2.0


def eval_track(frame, keyframes):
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


def apply_enemy_pose_frame(arm_obj, frame, st):
    bpy.context.scene.frame_set(frame)
    pbs = arm_obj.pose.bones
    bones = arm_obj.data.bones
    world_mats = {}

    def set_bone_world(bname, target_mat4, allow_loc=False):
        b = bones[bname]
        pb = pbs[bname]
        rest_local = b.matrix_local
        if b.parent:
            p_world = world_mats.get(b.parent.name, b.parent.matrix_local)
            rel_rest = b.parent.matrix_local.inverted() @ rest_local
            basis = (p_world @ rel_rest).inverted() @ target_mat4
        else:
            basis = rest_local.inverted() @ target_mat4
        loc, quat, _ = basis.decompose()
        pb.rotation_quaternion = quat
        pb.location = loc if allow_loc else Vector((0, 0, 0))
        actual_basis = Matrix.Translation(pb.location) @ pb.rotation_quaternion.to_matrix().to_4x4()
        if b.parent:
            p_world = world_mats.get(b.parent.name, b.parent.matrix_local)
            rel_rest = b.parent.matrix_local.inverted() @ rest_local
            world_mats[bname] = p_world @ rel_rest @ actual_basis
        else:
            world_mats[bname] = rest_local @ actual_basis
        pb.keyframe_insert(data_path="rotation_quaternion", frame=frame)
        pb.keyframe_insert(data_path="location", frame=frame)

    set_bone_world("root", bones["root"].matrix_local, allow_loc=False)

    # --- Torso & Head kinematics ---
    pelvis_pos = PELVIS + st["pelvis_off"]
    torso_yaw = math.radians(st["torso_yaw"])
    torso_pitch = math.radians(st["torso_pitch"])
    torso_roll = math.radians(st["torso_roll"])

    pelv_rot = Euler((torso_pitch * 0.25, torso_roll * 0.25, torso_yaw * 0.30), "XYZ").to_matrix()
    sp1_rot  = Euler((torso_pitch * 0.65, torso_roll * 0.60, torso_yaw * 0.65), "XYZ").to_matrix()
    sp2_rot  = Euler((torso_pitch,        torso_roll,        torso_yaw),        "XYZ").to_matrix()

    def build_chain_mat(origin, rot3, seg_vec):
        up = (rot3 @ seg_vec).normalized()
        fwd = (rot3 @ Vector((0, 1, 0))).normalized()
        m = build_basis_y_up(up, -fwd).to_4x4()
        m.translation = origin
        return m, origin + rot3 @ seg_vec

    pelv_m, sp1_pos = build_chain_mat(pelvis_pos, pelv_rot, SPINE_01 - PELVIS)
    set_bone_world("pelvis", pelv_m, allow_loc=True)

    sp1_m, sp2_pos = build_chain_mat(sp1_pos, sp1_rot, SPINE_02 - SPINE_01)
    set_bone_world("spine_01", sp1_m, allow_loc=False)

    sp2_m, neck_pos = build_chain_mat(sp2_pos, sp2_rot, NECK_01 - SPINE_02)
    set_bone_world("spine_02", sp2_m, allow_loc=False)

    # Head tracks forward toward the player even while torso twists into a wide swing!
    head_rot = Euler((
        math.radians(st["head_pitch"]),
        math.radians(st["head_roll"]),
        math.radians(st["head_yaw"]),
    ), "XYZ").to_matrix()
    neck_m, head_pos = build_chain_mat(neck_pos, sp2_rot.lerp(head_rot, 0.5), HEAD_BASE - NECK_01)
    set_bone_world("neck_01", neck_m, allow_loc=False)
    head_m, _ = build_chain_mat(head_pos, head_rot, HEAD_TOP - HEAD_BASE)
    set_bone_world("head", head_m, allow_loc=False)

    # --- Shoulders follow twisted spine_02 cleanly ---
    sh_r = sp2_pos + sp2_rot @ (SHOULDER_R - SPINE_02)
    sh_l = sp2_pos + sp2_rot @ (SHOULDER_L - SPINE_02)

    clav_r_o = sp2_pos + sp2_rot @ (Vector((0.04, -0.02, 1.41)) - SPINE_02)
    clav_r_m = build_basis_y_up(sh_r - clav_r_o, Vector((0, 0, 1))).to_4x4()
    clav_r_m.translation = clav_r_o
    set_bone_world("clavicle_r", clav_r_m, allow_loc=False)

    clav_l_o = sp2_pos + sp2_rot @ (Vector((-0.04, -0.02, 1.41)) - SPINE_02)
    clav_l_m = build_basis_y_up(sh_l - clav_l_o, Vector((0, 0, 1))).to_4x4()
    clav_l_m.translation = clav_l_o
    set_bone_world("clavicle_l", clav_l_m, allow_loc=False)

    # --- Right Arm (Longsword) ---
    elb_r, wri_r = solve_2bone_ik(sh_r, st["hand_r"], L_UARM, L_LARM, st["elbow_r_pole"])
    uarm_r_m = build_basis_y_up(elb_r - sh_r, Vector((0, 1, 0))).to_4x4()
    uarm_r_m.translation = sh_r
    set_bone_world("upperarm_r", uarm_r_m, allow_loc=True)

    larm_r_m = build_basis_y_up(wri_r - elb_r, Vector((0, 0, 1))).to_4x4()
    larm_r_m.translation = elb_r
    set_bone_world("lowerarm_r", larm_r_m, allow_loc=False)

    blade_u = st["blade_dir"].normalized()
    edge_u = st["blade_edge"].normalized()
    edge_u = (edge_u - blade_u * edge_u.dot(blade_u))
    edge_u = edge_u.normalized() if edge_u.length > 1e-5 else Vector((0, 1, 0))

    forearm_r = (wri_r - elb_r).normalized()
    dot_fe = max(-1.0, min(1.0, forearm_r.dot(edge_u)))
    ang_fe = math.acos(dot_fe)
    hand_fwd = slerp_vec(forearm_r, edge_u, min(ang_fe * 0.4, math.radians(22.0)) / ang_fe) if ang_fe > 1e-4 else forearm_r
    hand_r_m = build_basis_y_up(hand_fwd, blade_u).to_4x4()
    hand_r_m.translation = wri_r
    set_bone_world("hand_r", hand_r_m, allow_loc=False)

    weap_r_m = build_basis_y_up(blade_u, -edge_u).to_4x4()
    weap_r_m.translation = wri_r + hand_fwd * 0.055
    set_bone_world("weapon_r", weap_r_m, allow_loc=True)

    # --- Left Arm (Heater Shield) ---
    elb_l, wri_l = solve_2bone_ik(sh_l, st["hand_l"], L_UARM, L_LARM, st["elbow_l_pole"])
    uarm_l_m = build_basis_y_up(elb_l - sh_l, Vector((0, 1, 0))).to_4x4()
    uarm_l_m.translation = sh_l
    set_bone_world("upperarm_l", uarm_l_m, allow_loc=True)

    larm_l_m = build_basis_y_up(wri_l - elb_l, Vector((0, 0, 1))).to_4x4()
    larm_l_m.translation = elb_l
    set_bone_world("lowerarm_l", larm_l_m, allow_loc=False)

    shld_up = st["shield_up"].normalized()
    shld_fwd = st["shield_fwd"].normalized()
    hand_l_fwd = shld_fwd.cross(shld_up).normalized()
    hand_l_m = build_basis_y_up(hand_l_fwd, shld_up).to_4x4()
    hand_l_m.translation = wri_l
    set_bone_world("hand_l", hand_l_m, allow_loc=False)

    shld_l_m = build_basis_y_up(shld_up, -shld_fwd).to_4x4()
    shld_l_m.translation = elb_l.lerp(wri_l, 0.90) + shld_fwd * 0.082
    set_bone_world("shield_l", shld_l_m, allow_loc=True)

    # --- Legs (Grounded 2-Bone IK) ---
    for side_str, hip_base, f_key, pole_x in (("r", HIP_R, "foot_r", 0.14), ("l", HIP_L, "foot_l", -0.14)):
        hip_w = pelvis_pos + pelv_rot @ (hip_base - PELVIS)
        foot_w = st[f_key]
        knee_pole = Vector((hip_w.x * 1.15, max(hip_w.y, foot_w.y) + 0.45, 0.50))
        knee_w, ankle_w = solve_2bone_ik(hip_w, foot_w, L_THIGH, L_CALF, knee_pole)

        th_m = build_basis_y_up(knee_w - hip_w, Vector((0, -1, 0))).to_4x4()
        th_m.translation = hip_w
        set_bone_world(f"thigh_{side_str}", th_m, allow_loc=True)

        ca_m = build_basis_y_up(ankle_w - knee_w, Vector((0, -1, 0))).to_4x4()
        ca_m.translation = knee_w
        set_bone_world(f"calf_{side_str}", ca_m, allow_loc=False)

        foot_fwd = Vector((pole_x * 0.25, 1.0, -0.22)).normalized()
        fo_m = build_basis_y_up(foot_fwd, Vector((0, 0, 1))).to_4x4()
        fo_m.translation = ankle_w
        set_bone_world(f"foot_{side_str}", fo_m, allow_loc=False)


# ==============================================================================
# 4. 10 HANDCRAFTED 60FPS ENEMY COMBAT ANIMATIONS (CLEAR PARRYABLE TELLS!)
# ==============================================================================
def build_enemy_animations(arm_obj):
    # Athletic, Imposing Gothic Duelist Combat Stance (left foot slightly forward, shield forward-left, sword poised!)
    GUARD = {
        "pelvis_off":   Vector((0.00, 0.00, -0.04)),
        "torso_yaw":    -12.0,
        "torso_pitch":   6.0,
        "torso_roll":    0.0,
        "head_yaw":      0.0,
        "head_pitch":   -4.0,
        "head_roll":     0.0,

        "hand_r":       Vector((0.32, 0.26, 1.18)),
        "blade_dir":    Vector((-0.18, 0.62, 0.76)).normalized(),
        "blade_edge":   Vector((-0.30, 0.78, -0.55)).normalized(),
        "elbow_r_pole": Vector((0.52, -0.04, 1.02)),

        "hand_l":       Vector((-0.22, 0.38, 1.24)),
        "shield_up":    Vector((0.12, -0.08, 0.99)).normalized(),
        "shield_fwd":   Vector((-0.34, 0.93, 0.10)).normalized(),
        "elbow_l_pole": Vector((-0.48, 0.14, 1.06)),

        "foot_r":       Vector(( 0.18, -0.14, 0.09)),
        "foot_l":       Vector((-0.16,  0.14, 0.09)),
    }

    def pose(**kw):
        p = {k: (v.copy() if hasattr(v, "copy") else v) for k, v in GUARD.items()}
        for k, v in kw.items():
            if k in ("blade_dir", "blade_edge", "shield_up", "shield_fwd"):
                p[k] = Vector(v).normalized()
            elif isinstance(v, (int, float)):
                p[k] = float(v)
            else:
                p[k] = Vector(v)
        return p

    BLOCK_STANCE = pose(
        pelvis_off=(0.0, -0.04, -0.08),
        torso_yaw=14.0,
        torso_pitch=10.0,
        hand_l=(-0.05, 0.44, 1.32),
        shield_up=(0.08, -0.14, 0.99),
        shield_fwd=(-0.06, 0.99, 0.14),
        elbow_l_pole=(-0.40, 0.24, 1.12),
        hand_r=(0.36, 0.18, 1.22),
        blade_dir=(0.24, 0.20, 0.95),
        blade_edge=(-0.30, 0.94, -0.14),
    )

    specs = {}

    # 1. IdleGuard (90f = 1.50s)
    specs["A_Enemy_IdleGuard"] = (1, 90, [
        (1,  GUARD, None),
        (45, pose(
            pelvis_off=(0.0, 0.01, -0.02),
            hand_r=(0.33, 0.27, 1.20),
            hand_l=(-0.22, 0.39, 1.26),
        ), ease_smooth),
        (90, GUARD, ease_smooth),
    ])

    # 2. WalkCombat (48f = 0.80s looping combat stride)
    specs["A_Enemy_WalkCombat"] = (1, 48, [
        (1,  pose(pelvis_off=(0.00, 0.00, -0.04), torso_yaw=-10.0, foot_l=(-0.15,  0.22, 0.09), foot_r=(0.16, -0.18, 0.09)), None),
        (12, pose(pelvis_off=(0.01, 0.02, -0.01), torso_yaw=-14.0, foot_l=(-0.15,  0.02, 0.09), foot_r=(0.16,  0.02, 0.19),
                  hand_r=(0.34, 0.24, 1.20), hand_l=(-0.23, 0.36, 1.26)), ease_smooth),
        (24, pose(pelvis_off=(0.00, 0.00, -0.04), torso_yaw=-8.0,  foot_l=(-0.15, -0.18, 0.09), foot_r=(0.16,  0.22, 0.09)), ease_smooth),
        (36, pose(pelvis_off=(-0.01, 0.02, -0.01), torso_yaw=-6.0, foot_l=(-0.15,  0.02, 0.19), foot_r=(0.16,  0.02, 0.09),
                  hand_r=(0.31, 0.28, 1.18), hand_l=(-0.21, 0.40, 1.24)), ease_smooth),
        (48, pose(pelvis_off=(0.00, 0.00, -0.04), torso_yaw=-10.0, foot_l=(-0.15,  0.22, 0.09), foot_r=(0.16, -0.18, 0.09)), ease_smooth),
    ])

    # 3. SlashRight (60f = 1.00s: 28f telegraphed wide-right windup -> 12f wide R->L cleave -> 20f recovery)
    specs["A_Enemy_SlashRight"] = (1, 60, [
        (1,  GUARD, None),
        # Unmistakable wide-right parryable telegraph!
        (22, pose(
            pelvis_off=(0.04, -0.08, -0.06), torso_yaw=-44.0, torso_pitch=4.0,
            hand_r=(0.56, -0.10, 1.38),
            blade_dir=(0.82, -0.34, 0.46),
            blade_edge=(-0.44, 0.62, 0.65),
            elbow_r_pole=(0.62, -0.26, 1.26),
            hand_l=(-0.18, 0.42, 1.24),
            foot_r=(0.22, -0.22, 0.09), foot_l=(-0.16, 0.16, 0.09),
        ), ease_inout_cubic),
        # Apex parryable hang (6 frames!)
        (28, pose(
            pelvis_off=(0.05, -0.10, -0.06), torso_yaw=-48.0, torso_pitch=3.0,
            hand_r=(0.58, -0.14, 1.40),
            blade_dir=(0.86, -0.36, 0.36),
            blade_edge=(-0.38, 0.66, 0.65),
            elbow_r_pole=(0.64, -0.28, 1.28),
            hand_l=(-0.18, 0.42, 1.24),
            foot_r=(0.22, -0.22, 0.09), foot_l=(-0.16, 0.16, 0.09),
        ), ease_smooth),
        # Mid-cleave explosive horizontal sweep across front!
        (34, pose(
            pelvis_off=(-0.02, 0.14, -0.08), torso_yaw=22.0, torso_pitch=12.0,
            hand_r=(0.04, 0.56, 1.26),
            blade_dir=(-0.45, 0.88, 0.14),
            blade_edge=(-0.88, -0.45, -0.14),
            elbow_r_pole=(0.40, 0.24, 1.18),
            hand_l=(-0.38, 0.14, 1.16),
            foot_r=(0.20, -0.06, 0.09), foot_l=(-0.16, 0.26, 0.09),
        ), ease_in_quad),
        # Wide left follow-through
        (40, pose(
            pelvis_off=(-0.04, 0.16, -0.09), torso_yaw=42.0, torso_pitch=14.0,
            hand_r=(-0.30, 0.38, 1.14),
            blade_dir=(-0.92, 0.32, -0.22),
            blade_edge=(-0.32, -0.94, -0.10),
            elbow_r_pole=(0.06, 0.22, 1.08),
            hand_l=(-0.44, 0.04, 1.12),
            foot_r=(0.20, -0.04, 0.09), foot_l=(-0.16, 0.28, 0.09),
        ), ease_out_cubic),
        (60, GUARD, ease_inout_cubic),
    ])

    # 4. SlashLeft (60f = 1.00s: 28f telegraphed cross-body left windup -> 12f wide L->R cleave -> 20f recovery)
    specs["A_Enemy_SlashLeft"] = (1, 60, [
        (1,  GUARD, None),
        (22, pose(
            pelvis_off=(-0.04, -0.04, -0.06), torso_yaw=36.0, torso_pitch=6.0,
            hand_r=(-0.22, 0.30, 1.32),
            blade_dir=(-0.82, 0.10, 0.56),
            blade_edge=(0.54, 0.42, 0.73),
            elbow_r_pole=(0.14, 0.14, 1.16),
            hand_l=(-0.44, 0.02, 1.10),
            foot_r=(0.18, -0.16, 0.09), foot_l=(-0.16, 0.18, 0.09),
        ), ease_inout_cubic),
        (28, pose(
            pelvis_off=(-0.05, -0.06, -0.06), torso_yaw=40.0, torso_pitch=6.0,
            hand_r=(-0.25, 0.28, 1.34),
            blade_dir=(-0.86, 0.04, 0.50),
            blade_edge=(0.48, 0.46, 0.74),
            elbow_r_pole=(0.12, 0.14, 1.16),
            hand_l=(-0.44, 0.00, 1.08),
        ), ease_smooth),
        (34, pose(
            pelvis_off=(0.02, 0.14, -0.08), torso_yaw=-18.0, torso_pitch=12.0,
            hand_r=(0.24, 0.56, 1.26),
            blade_dir=(0.48, 0.86, 0.14),
            blade_edge=(0.86, -0.48, -0.14),
            elbow_r_pole=(0.52, 0.18, 1.18),
            hand_l=(-0.26, 0.34, 1.22),
            foot_r=(0.22, 0.12, 0.09), foot_l=(-0.16, 0.20, 0.09),
        ), ease_in_quad),
        (40, pose(
            pelvis_off=(0.04, 0.14, -0.09), torso_yaw=-38.0, torso_pitch=12.0,
            hand_r=(0.54, 0.26, 1.14),
            blade_dir=(0.94, 0.24, -0.24),
            blade_edge=(0.24, -0.94, -0.22),
            elbow_r_pole=(0.64, -0.02, 1.08),
            hand_l=(-0.20, 0.40, 1.24),
        ), ease_out_cubic),
        (60, GUARD, ease_inout_cubic),
    ])

    # 5. Overhead (72f = 1.20s: 36f towering Vom Tag crown hoist -> 14f crushing vertical chop -> 22f recovery)
    specs["A_Enemy_Overhead"] = (1, 72, [
        (1,  GUARD, None),
        (28, pose(
            pelvis_off=(0.00, -0.08, 0.00), torso_yaw=-10.0, torso_pitch=-8.0,
            hand_r=(0.18, 0.12, 1.72),
            blade_dir=(-0.14, -0.45, 0.88),
            blade_edge=(-0.08, 0.88, 0.46),
            elbow_r_pole=(0.46, 0.14, 1.56),
            hand_l=(-0.28, 0.30, 1.18),
            foot_r=(0.20, -0.20, 0.09), foot_l=(-0.16, 0.16, 0.09),
        ), ease_inout_cubic),
        # Towering dramatic poise hang (8 frames — unmistakable parry/dodge tell!)
        (36, pose(
            pelvis_off=(0.00, -0.10, 0.02), torso_yaw=-12.0, torso_pitch=-10.0,
            hand_r=(0.16, 0.08, 1.76),
            blade_dir=(-0.12, -0.58, 0.81),
            blade_edge=(-0.06, 0.81, 0.58),
            elbow_r_pole=(0.46, 0.12, 1.60),
            hand_l=(-0.28, 0.28, 1.16),
        ), ease_smooth),
        # Mid vertical plunge
        (43, pose(
            pelvis_off=(0.00, 0.14, -0.08), torso_yaw=8.0, torso_pitch=14.0,
            hand_r=(0.10, 0.58, 1.36),
            blade_dir=(-0.08, 0.92, 0.38),
            blade_edge=(-0.04, 0.38, -0.92),
            elbow_r_pole=(0.42, 0.28, 1.30),
            hand_l=(-0.34, 0.20, 1.14),
            foot_r=(0.18, -0.04, 0.09), foot_l=(-0.16, 0.28, 0.09),
        ), ease_in_quad),
        # Crushing low slam follow-through
        (50, pose(
            pelvis_off=(0.00, 0.18, -0.12), torso_yaw=14.0, torso_pitch=22.0,
            hand_r=(0.04, 0.50, 0.96),
            blade_dir=(-0.10, 0.72, -0.68),
            blade_edge=(-0.04, -0.68, -0.73),
            elbow_r_pole=(0.36, 0.24, 1.06),
            hand_l=(-0.36, 0.18, 1.10),
        ), ease_out_cubic),
        (72, GUARD, ease_inout_cubic),
    ])

    # 6. Thrust (54f = 0.90s: 24f low-right lance coil -> 12f explosive piercing lunge -> 18f recovery)
    specs["A_Enemy_Thrust"] = (1, 54, [
        (1,  GUARD, None),
        (20, pose(
            pelvis_off=(0.02, -0.10, -0.06), torso_yaw=-28.0, torso_pitch=8.0,
            hand_r=(0.34, 0.00, 1.10),
            blade_dir=(-0.12, 0.98, 0.14),
            blade_edge=(0.70, 0.04, 0.71),
            elbow_r_pole=(0.46, -0.26, 1.04),
            hand_l=(-0.16, 0.44, 1.26),
            foot_r=(0.20, -0.22, 0.09), foot_l=(-0.16, 0.16, 0.09),
        ), ease_inout_cubic),
        (24, pose(
            pelvis_off=(0.02, -0.12, -0.06), torso_yaw=-30.0, torso_pitch=8.0,
            hand_r=(0.34, -0.02, 1.10),
            blade_dir=(-0.12, 0.98, 0.14),
            blade_edge=(0.72, 0.04, 0.69),
            elbow_r_pole=(0.46, -0.28, 1.04),
            hand_l=(-0.16, 0.44, 1.26),
        ), ease_smooth),
        # Explosive full-extension spear lunge!
        (33, pose(
            pelvis_off=(0.00, 0.22, -0.10), torso_yaw=16.0, torso_pitch=16.0,
            hand_r=(0.10, 0.66, 1.22),
            blade_dir=(-0.06, 0.995, 0.08),
            blade_edge=(0.94, 0.06, 0.34),
            elbow_r_pole=(0.38, 0.28, 1.18),
            hand_l=(-0.38, 0.16, 1.18),
            foot_r=(0.18, 0.02, 0.09), foot_l=(-0.16, 0.32, 0.09),
        ), ease_out_cubic),
        (37, pose(
            pelvis_off=(0.00, 0.20, -0.10), torso_yaw=14.0, torso_pitch=15.0,
            hand_r=(0.11, 0.64, 1.22),
            blade_dir=(-0.06, 0.995, 0.08),
            blade_edge=(0.94, 0.06, 0.34),
            elbow_r_pole=(0.38, 0.26, 1.18),
            hand_l=(-0.36, 0.18, 1.18),
        ), ease_smooth),
        (54, GUARD, ease_inout_cubic),
    ])

    # 7. Block (48f = 0.80s braced Heater Shield wall)
    specs["A_Enemy_Block"] = (1, 48, [
        (1,  BLOCK_STANCE, None),
        (24, pose(
            pelvis_off=(0.0, -0.04, -0.065), torso_yaw=14.0, torso_pitch=10.0,
            hand_l=(-0.05, 0.445, 1.335), shield_up=(0.08, -0.14, 0.99), shield_fwd=(-0.06, 0.99, 0.14),
            elbow_l_pole=(-0.40, 0.24, 1.13),
            hand_r=(0.36, 0.185, 1.235), blade_dir=(0.24, 0.20, 0.95), blade_edge=(-0.30, 0.94, -0.14),
        ), ease_smooth),
        (48, BLOCK_STANCE, ease_smooth),
    ])

    # 8. HitFlinchLeft (28f = 0.47s — struck from player's left, torso & head snap right/back!)
    specs["A_Enemy_HitFlinchLeft"] = (1, 28, [
        (1,  GUARD, None),
        (7,  pose(
            pelvis_off=(0.05, -0.12, -0.06), torso_yaw=-26.0, torso_pitch=-16.0, torso_roll=-12.0,
            head_yaw=-24.0, head_pitch=-18.0, head_roll=-10.0,
            hand_r=(0.46, 0.14, 1.24), blade_dir=(0.55, 0.25, 0.80),
            hand_l=(-0.36, 0.22, 1.20), shield_fwd=(-0.60, 0.78, 0.16),
        ), ease_out_cubic),
        (14, pose(
            pelvis_off=(0.03, -0.09, -0.06), torso_yaw=-20.0, torso_pitch=-10.0, torso_roll=-8.0,
            head_yaw=-16.0, head_pitch=-10.0,
            hand_r=(0.42, 0.18, 1.22), blade_dir=(0.38, 0.38, 0.84),
            hand_l=(-0.32, 0.28, 1.22),
        ), ease_smooth),
        (28, GUARD, ease_inout_cubic),
    ])

    # 9. HitFlinchRight (28f = 0.47s — struck from player's right, torso & head snap left/back!)
    specs["A_Enemy_HitFlinchRight"] = (1, 28, [
        (1,  GUARD, None),
        (7,  pose(
            pelvis_off=(-0.05, -0.12, -0.06), torso_yaw=22.0, torso_pitch=-16.0, torso_roll=12.0,
            head_yaw=22.0, head_pitch=-18.0, head_roll=10.0,
            hand_r=(0.24, 0.18, 1.28), blade_dir=(0.15, 0.30, 0.94),
            hand_l=(-0.44, 0.14, 1.18), shield_fwd=(-0.78, 0.60, 0.16),
        ), ease_out_cubic),
        (14, pose(
            pelvis_off=(-0.03, -0.09, -0.06), torso_yaw=14.0, torso_pitch=-10.0, torso_roll=8.0,
            head_yaw=14.0, head_pitch=-10.0,
            hand_r=(0.28, 0.22, 1.24),
            hand_l=(-0.38, 0.24, 1.20),
        ), ease_smooth),
        (28, GUARD, ease_inout_cubic),
    ])

    # 10. PostureBreak (120f = 2.00s — guard violently blown wide open for lethal Riposte!)
    specs["A_Enemy_PostureBreak"] = (1, 120, [
        (1,  GUARD, None),
        (12, pose(
            pelvis_off=(0.00, -0.18, -0.14), torso_yaw=-18.0, torso_pitch=-14.0, torso_roll=-8.0,
            head_pitch=-22.0,
            hand_l=(-0.56, 0.04, 1.26), shield_fwd=(-0.92, 0.36, 0.14),
            hand_r=(0.54, 0.02, 1.16), blade_dir=(0.76, -0.22, 0.61),
            foot_r=(0.24, -0.24, 0.09), foot_l=(-0.22, 0.16, 0.09),
        ), ease_out_cubic),
        # Hunched, knees buckled, chest completely exposed for 1.3 seconds!
        (40, pose(
            pelvis_off=(0.00, -0.14, -0.22), torso_yaw=4.0, torso_pitch=24.0, torso_roll=4.0,
            head_pitch=26.0,
            hand_l=(-0.50, 0.10, 0.94), shield_fwd=(-0.86, 0.48, -0.16),
            hand_r=(0.48, 0.10, 0.88), blade_dir=(0.44, 0.50, -0.74),
            foot_r=(0.24, -0.22, 0.09), foot_l=(-0.22, 0.18, 0.09),
        ), ease_inout_cubic),
        (88, pose(
            pelvis_off=(0.00, -0.12, -0.20), torso_yaw=-2.0, torso_pitch=20.0, torso_roll=-3.0,
            head_pitch=22.0,
            hand_l=(-0.48, 0.14, 0.98), shield_fwd=(-0.82, 0.54, -0.12),
            hand_r=(0.46, 0.14, 0.92), blade_dir=(0.38, 0.54, -0.75),
            foot_r=(0.24, -0.22, 0.09), foot_l=(-0.22, 0.18, 0.09),
        ), ease_smooth),
        (120, GUARD, ease_inout_cubic),
    ])

    created = {}
    for aname, (f0, f1, kfs) in specs.items():
        act = bpy.data.actions.new(name=aname)
        if not arm_obj.animation_data:
            arm_obj.animation_data_create()
        arm_obj.animation_data.action = act
        bpy.context.scene.frame_start = f0
        bpy.context.scene.frame_end = f1
        for f in range(f0, f1 + 1):
            apply_enemy_pose_frame(arm_obj, f, eval_track(f, kfs))
        created[aname] = (act, f0, f1)
        print(f"[AshenEnemy] Authored {aname}: {f1 - f0 + 1}f ({(f1 - f0 + 1)/60.0:.2f}s @ 60fps)")
    return created


# ==============================================================================
# 5. TURNAROUND QA SHEET + SPLIT-SCREEN 60FPS MP4 MOTION REVIEW REEL
# ==============================================================================
def _attach_enemy_weapons(arm_obj):
    arm_obj.animation_data.action = None
    for pb in arm_obj.pose.bones:
        pb.rotation_quaternion = Quaternion((1, 0, 0, 0))
        pb.location = Vector((0, 0, 0))
    bpy.context.view_layer.update()

    spawned = []
    def attach(fbx_path, bname, local_loc, local_rot_deg, local_scale):
        before = set(bpy.context.scene.objects)
        bpy.ops.import_scene.fbx(filepath=fbx_path)
        added = [o for o in bpy.context.scene.objects if o not in before and o.type == "MESH" and not o.name.startswith("UCX_")]
        for o in list(bpy.context.scene.objects):
            if o not in before and o.name.startswith("UCX_"):
                bpy.data.objects.remove(o, do_unlink=True)
        b_mat = arm_obj.matrix_world @ arm_obj.pose.bones[bname].matrix
        b_head = arm_obj.matrix_world @ arm_obj.data.bones[bname].head_local
        for o in added:
            o.location = b_head + Vector(local_loc)
            o.rotation_euler = Euler(tuple(math.radians(a) for a in local_rot_deg), "XYZ")
            o.scale = Vector((local_scale, local_scale, local_scale))
            bpy.context.view_layer.update()
            c = o.constraints.new("CHILD_OF")
            c.target = arm_obj
            c.subtarget = bname
            c.inverse_matrix = b_mat.inverted()
            spawned.append(o)

    attach(os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Weapon_KnightLongsword_01.fbx"), "weapon_r", (0, 0, -0.02), (0, 0, 90), 1.0)
    attach(os.path.join(REPO_ROOT, "ArtSource", "Exports", "SM_Shield_KnightHeater_01.fbx"),  "shield_l", (0, 0, 0),     (0, 0, 0), 0.88)
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0
    return spawned


def render_enemy_qa_and_reel(arm_obj, mesh_obj, created_actions, out_mp4):
    scene = bpy.context.scene
    qa_dir = os.path.dirname(os.path.abspath(out_mp4))
    os.makedirs(qa_dir, exist_ok=True)
    keep = set(scene.objects)
    orig_world = scene.world

    _attach_enemy_weapons(arm_obj)

    # --- 1. Render 2x2 Turnaround QA Sheet in IdleGuard pose (with 180cm scale ref!) ---
    arm_obj.animation_data.action = created_actions["A_Enemy_IdleGuard"][0]
    scene.frame_set(1)
    bpy.context.view_layer.update()

    mins = Vector((-0.55, -0.45, 0.0))
    maxs = Vector(( 0.55,  0.65, 1.88))
    cam_obj, qa_objs = qa.setup_qa_studio(scene, mins, maxs)
    scene.render.resolution_x = 640
    scene.render.resolution_y = 360
    if hasattr(scene.eevee, "taa_render_samples"):
        scene.eevee.taa_render_samples = 8
    tmp_png = os.path.join(qa_dir, "__tmp_enemy_qa.png")

    center = Vector((0.0, 0.08, 0.96))
    qa.aim_camera(cam_obj, Vector((-1.55, 2.35, 1.48)), center)
    p_hero = qa.render_to_array(scene, tmp_png)

    scale_ref = qa.build_human_scale_ref(Vector((0.88, 0.0, 0.0)))
    qa_objs.append(scale_ref)
    qa.aim_camera(cam_obj, Vector((0.35, 3.20, 1.02)), Vector((0.35, 0.0, 0.95)), ortho=True, ortho_scale=3.8)
    p_front = qa.render_to_array(scene, tmp_png)
    scale_ref.hide_render = True

    qa.aim_camera(cam_obj, Vector((2.15, 1.65, 1.38)), center)
    p_side = qa.render_to_array(scene, tmp_png)

    qa.aim_camera(cam_obj, Vector((-1.40, -2.20, 1.45)), center)
    p_back = qa.render_to_array(scene, tmp_png)

    comp = np.concatenate([np.concatenate([p_side, p_back], axis=1), np.concatenate([p_hero, p_front], axis=1)], axis=0)
    qa_sheet = os.path.join(qa_dir, "SKM_Enemy_Swordsman_qa_sheet.png")
    qa.save_rgba_array(comp, qa_sheet)
    if os.path.exists(tmp_png):
        os.remove(tmp_png)
    print(f"[AshenEnemy] Saved 2x2 Turnaround QA Sheet -> {qa_sheet}")

    # --- 2. Render Split-Screen 60 FPS MP4 Motion Review Reel (Front Duelist View + 3/4 Side View) ---
    reel_seq = [
        ("A_Enemy_IdleGuard",      "IDLE GUARD",       45),
        ("A_Enemy_WalkCombat",     "WALK COMBAT",      48),
        ("A_Enemy_SlashRight",     "SLASH R->L",       60),
        ("A_Enemy_SlashLeft",      "SLASH L->R",       60),
        ("A_Enemy_Overhead",       "OVERHEAD CHOP",    72),
        ("A_Enemy_Thrust",         "THRUST LUNGE",     54),
        ("A_Enemy_Block",          "SHIELD BLOCK",     36),
        ("A_Enemy_HitFlinchLeft",  "FLINCH LEFT",      28),
        ("A_Enemy_HitFlinchRight", "FLINCH RIGHT",     28),
        ("A_Enemy_PostureBreak",   "POSTURE BREAK",    90),
    ]

    combined = bpy.data.actions.new("__Reel_EnemyCombined")
    bone_names = [pb.name for pb in arm_obj.pose.bones]
    sampled = []
    segs = []
    cursor = 1
    for aname, label, n_f in reel_seq:
        act, a0, a1 = created_actions[aname]
        arm_obj.animation_data.action = act
        cnt = min(n_f, a1 - a0 + 1)
        s0 = cursor
        for i in range(cnt):
            scene.frame_set(a0 + i)
            bpy.context.view_layer.update()
            fp = {bn: (arm_obj.pose.bones[bn].location.copy(), arm_obj.pose.bones[bn].rotation_quaternion.copy()) for bn in bone_names}
            sampled.append((cursor, fp))
            cursor += 1
        segs.append((label, s0, cursor - 1, cnt))

    arm_obj.animation_data.action = combined
    for gf, fp in sampled:
        for bn, (loc, q) in fp.items():
            pb = arm_obj.pose.bones[bn]
            pb.location = loc
            pb.rotation_quaternion = q
            pb.keyframe_insert(data_path="location", frame=gf)
            pb.keyframe_insert(data_path="rotation_quaternion", frame=gf)

    total_frames = cursor - 1
    scene.frame_start = 1
    scene.frame_end = total_frames
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    scene.render.resolution_x = 640
    scene.render.resolution_y = 360
    if hasattr(scene.eevee, "taa_render_samples"):
        scene.eevee.taa_render_samples = 4

    img_s = scene.render.image_settings
    if hasattr(img_s, "media_type"):
        img_s.media_type = "VIDEO"
    else:
        img_s.file_format = "FFMPEG"
    scene.render.ffmpeg.format = "MPEG4"
    scene.render.ffmpeg.codec = "H264"
    scene.render.ffmpeg.constant_rate_factor = "MEDIUM"
    scene.render.ffmpeg.ffmpeg_preset = "REALTIME"

    tmp_front = os.path.join(qa_dir, "__tmp_enemy_front.mp4")
    tmp_side  = os.path.join(qa_dir, "__tmp_enemy_side.mp4")

    # Left camera: Player's exact 168cm eye-height dueling perspective (~2.3m in front of enemy!)
    cam_obj.data.type = "PERSP"
    cam_obj.data.lens_unit = "FOV"
    cam_obj.data.angle = math.radians(74.0)
    qa.aim_camera(cam_obj, Vector((0.0, 2.35, 1.62)), Vector((0.0, 0.0, 1.15)))
    cam_obj.data.lens_unit = "FOV"
    cam_obj.data.angle = math.radians(74.0)
    scene.render.filepath = tmp_front
    print(f"[AshenEnemy] Rendering Player-Eye Duelist pass ({total_frames}f @ 60fps)...")
    bpy.ops.render.render(animation=True)

    # Right camera: 3/4 Side View
    qa.aim_camera(cam_obj, Vector((2.35, 1.75, 1.48)), Vector((0.0, 0.15, 1.02)))
    cam_obj.data.lens_unit = "FOV"
    cam_obj.data.angle = math.radians(52.0)
    scene.render.filepath = tmp_side
    print(f"[AshenEnemy] Rendering 3/4 Side pass ({total_frames}f @ 60fps)...")
    bpy.ops.render.render(animation=True)

    # Compose split-screen H.264 MP4 with clip HUD via ffmpeg
    font = "C\\:/Windows/Fonts/consolab.ttf" if os.path.exists("C:/Windows/Fonts/consolab.ttf") else "C\\:/Windows/Fonts/arial.ttf"
    filters = [
        "[0:v][1:v]hstack=inputs=2[base]",
        "[base]drawbox=x=639:y=0:w=2:h=360:color=0x303640@1.0:t=fill,"
        "drawbox=x=0:y=0:w=1280:h=26:color=0x0B0E14@0.78:t=fill,"
        "drawbox=x=0:y=334:w=1280:h=26:color=0x0B0E14@0.78:t=fill,"
        f"drawtext=fontfile='{font}':text='PLAYER DUEL VIEW (168CM EYE)':x=12:y=6:fontsize=14:fontcolor=0xDCE4F0,"
        f"drawtext=fontfile='{font}':text='3/4 SIDE VIEW (GOTHIC SWORDSMAN)':x=652:y=6:fontsize=14:fontcolor=0xDCE4F0[v1]",
    ]
    cur = "v1"
    idx = 2
    for label, s0, s1, cnt in segs:
        txt = f"{label} ({cnt}f / {cnt/60.0:.2f}s @ 60fps)".replace(":", "\\:")
        filters.append(f"[{cur}]drawtext=fontfile='{font}':text='{txt}':x=12:y=340:fontsize=15:fontcolor=0xFFFFFF:enable='between(n,{s0-1},{s1-1})'[v{idx}]")
        cur = f"v{idx}"
        idx += 1
    filters.append(f"[{cur}]drawtext=fontfile='{font}':text='FRAME %{{eif\\:n+1\\:d}} / {total_frames} | 60 FPS':x=1040:y=340:fontsize=14:fontcolor=0xB8C4D4[vout]")

    with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False, encoding="utf-8") as tf:
        tf.write(";\n".join(filters))
        fscript = tf.name
    try:
        res = subprocess.run([
            "ffmpeg", "-y", "-i", tmp_front, "-i", tmp_side,
            "-filter_complex_script", fscript, "-map", "[vout]",
            "-r", "60", "-c:v", "libx264", "-preset", "fast", "-crf", "19",
            "-pix_fmt", "yuv420p", "-movflags", "+faststart", out_mp4
        ], capture_output=True, text=True)
        if res.returncode != 0:
            raise RuntimeError(res.stderr)
    finally:
        if os.path.exists(fscript):
            os.remove(fscript)
    for p in (tmp_front, tmp_side):
        if os.path.exists(p):
            os.remove(p)

    # Cleanup all temporary scene objects & actions
    arm_obj.animation_data.action = None
    bpy.data.actions.remove(combined, do_unlink=True)
    for o in list(scene.objects):
        if o not in keep:
            bpy.data.objects.remove(o, do_unlink=True)
    for act in list(bpy.data.actions):
        if act.name.startswith("__Reel_"):
            bpy.data.actions.remove(act, do_unlink=True)
    scene.world = orig_world
    if hasattr(img_s, "media_type"):
        img_s.media_type = "IMAGE"
    img_s.file_format = "PNG"
    scene.render.fps = 60
    scene.render.fps_base = 1.0
    print(f"[AshenEnemy] Saved 60 FPS Motion Review Reel -> {out_mp4}")


# ==============================================================================
# 6. 1:1 CM UE 5.8 FBX EXPORT (MODULAR SLOTS + COMBINED + SEVERED CHUNKS @ 60FPS)
# ==============================================================================
def export_enemy_skeletal_and_anims(arm_obj, mesh_obj, modular_objs, created_actions):
    export_root = os.path.join(REPO_ROOT, "ArtSource", "Exports")
    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    os.makedirs(export_root, exist_ok=True)
    os.makedirs(qa_dir, exist_ok=True)

    # First export severable static mesh chunks while still in clean meters
    export_severed_dismemberment_meshes(export_root, qa_dir)

    actions_list = [act for act, _, _ in created_actions.values()]

    # Hide all skeletal meshes first so each QA sheet captures only the target slot
    all_skms = [("SKM_Enemy_Swordsman", mesh_obj)] + list(modular_objs.items())
    for _, o in all_skms:
        o.hide_viewport = True
        o.hide_render = True

    # Run Skeletal QA Gate on combined SKM_Enemy_Swordsman first (scales armature + actions 100x once)
    mesh_obj.hide_viewport = False
    mesh_obj.hide_render = False
    qa.run_skeletal_qa_gate(
        asset_name="SKM_Enemy_Swordsman",
        arm_obj=arm_obj,
        mesh_objs=[mesh_obj],
        required_bones=CORE_HUMANOID_BONES,
        expected_height_cm=184.0,
        expected_z_min_cm=0.0,
        required_morphs=STANDARD_MORPHS,
        isolated_bone_pairs=[("upperarm_r", "lowerarm_r")],
        export_dir=export_root,
        qa_dir=qa_dir,
        render_qa_sheet=False,  # Already rendered detailed posed QA sheet above
        do_export=True,
        scale_to_cm=True,
        scale_armature=True,
        actions=actions_list,
        frame_end=120,
    )
    mesh_obj.hide_viewport = True
    mesh_obj.hide_render = True

    # Export each modular slot sharing the exact scaled SK_Humanoid skeleton (render QA sheets on each!)
    # Note: arm_obj is now in cm (100x), while modular_objs are still in meters until run_skeletal_qa_gate runs.
    # Temporarily unscale arm_obj for QA check/render or check metrics on mesh_obj directly:
    # Actually, let's check/render modular QA sheets BEFORE scaling arm_obj! No: arm_obj is already scaled 100x above!
    # So run modular QA gates BEFORE scaling arm_obj, then scale arm_obj + actions + all meshes!
    # Wait: since we called scale_armature=True above, let's reorder: validate & render modular slots FIRST with do_export=False,
    # OR let's just scale modular_objs cleanly right here? Wait — run_skeletal_qa_gate checks world_bounds in meters!
    # Let's reorder cleanly below!
    print("[AshenEnemy] Modular export helper note: see ordered export sequence.")


def export_all_enemy_and_modular(arm_obj, mesh_obj, modular_objs, created_actions):
    export_root = os.path.join(REPO_ROOT, "ArtSource", "Exports")
    qa_dir = os.path.join(REPO_ROOT, "ArtSource", "QA")
    os.makedirs(export_root, exist_ok=True)
    os.makedirs(qa_dir, exist_ok=True)

    # 1. Severed dismemberment StaticMeshes (while in meters)
    export_severed_dismemberment_meshes(export_root, qa_dir)

    actions_list = [act for act, _, _ in created_actions.values()]
    slot_specs = [
        ("SKM_Rival_BaseBody",  modular_objs["SKM_Rival_BaseBody"],  182.0, None, [("upperarm_r", "lowerarm_r")], False),
        ("SKM_Rival_Helm",      modular_objs["SKM_Rival_Helm"],      None,  None, None, True),
        ("SKM_Rival_Cuirass",   modular_objs["SKM_Rival_Cuirass"],   None,  None, None, True),
        ("SKM_Rival_Arms",      modular_objs["SKM_Rival_Arms"],      None,  None, [("upperarm_r", "lowerarm_r")], True),
        ("SKM_Rival_Greaves",   modular_objs["SKM_Rival_Greaves"],   None,  0.0,  None, True),
        ("SKM_Enemy_Swordsman", mesh_obj,                            184.0, 0.0,  [("upperarm_r", "lowerarm_r")], False),
    ]

    for _, o, _, _, _, _ in slot_specs:
        o.hide_viewport = True
        o.hide_render = True

    # 2. Validate & render QA sheets in meters (do_export=False) while arm_obj is still in meters
    for sname, sobj, exp_h, exp_z, iso_pairs, do_sheet in slot_specs:
        sobj.hide_viewport = False
        sobj.hide_render = False
        rep = qa.run_skeletal_qa_gate(
            asset_name=sname,
            arm_obj=arm_obj,
            mesh_objs=[sobj],
            required_bones=CORE_HUMANOID_BONES,
            expected_height_cm=exp_h,
            expected_z_min_cm=exp_z,
            height_tol_cm=4.0,
            required_morphs=STANDARD_MORPHS,
            isolated_bone_pairs=iso_pairs,
            export_dir=export_root,
            qa_dir=qa_dir,
            render_qa_sheet=do_sheet,
            do_export=False,
            scale_to_cm=False,
            scale_armature=False,
            actions=actions_list,
            frame_end=120,
        )
        sobj.hide_viewport = True
        sobj.hide_render = True
        if rep["status"] != "PASS":
            raise RuntimeError(f"Skeletal QA failed for {sname}: {rep['issues']}")

    # 3. Now export each slot in 1:1 cm (scale arm_obj + actions ONCE on the first slot, then scale_armature=False on the rest!)
    for idx, (sname, sobj, exp_h, exp_z, iso_pairs, _) in enumerate(slot_specs):
        sobj.hide_viewport = False
        sobj.hide_render = False
        # Re-update fbx_path in *_qa.json while keeping validated meter metrics, OR export directly after scaling
        scene = bpy.context.scene
        if idx == 0:
            scene.unit_settings.system = "METRIC"
            scene.unit_settings.scale_length = 0.01
            scene.unit_settings.length_unit = "CENTIMETERS"
            bpy.ops.object.select_all(action="DESELECT")
            arm_obj.select_set(True)
            bpy.context.view_layer.objects.active = arm_obj
            bpy.ops.object.mode_set(mode="EDIT")
            for eb in arm_obj.data.edit_bones:
                eb.head *= 100.0
                eb.tail *= 100.0
            bpy.ops.object.mode_set(mode="OBJECT")
            qa.scale_action_location_curves(actions_list, 100.0)

        # Scale this slot mesh + shape keys 100x
        scale_mat = Matrix.Diagonal((100.0, 100.0, 100.0, 1.0))
        sobj.data.transform(scale_mat)
        if sobj.data.shape_keys:
            for kb in sobj.data.shape_keys.key_blocks:
                kb.value = 0.0
                for d in kb.data:
                    d.co = scale_mat @ d.co
        sobj.data.update()

        scene.render.fps = 60
        scene.render.fps_base = 1.0
        scene.frame_start = 1
        scene.frame_end = 120
        out_fbx = os.path.abspath(os.path.join(export_root, f"{sname}.fbx"))
        bpy.ops.object.select_all(action="DESELECT")
        arm_obj.select_set(True)
        sobj.select_set(True)
        bpy.context.view_layer.objects.active = arm_obj
        bpy.ops.export_scene.fbx(
            filepath=out_fbx,
            use_selection=True,
            object_types={"ARMATURE", "MESH"},
            global_scale=1.0,
            apply_unit_scale=True,
            apply_scale_options="FBX_SCALE_NONE",
            axis_forward="-Y",
            axis_up="Z",
            mesh_smooth_type="FACE",
            use_mesh_modifiers=False,
            add_leaf_bones=False,
            bake_anim=True,
            bake_anim_use_all_bones=True,
            bake_anim_use_nla_strips=False,
            bake_anim_use_all_actions=True,
            bake_anim_force_startend_keying=True,
            bake_anim_step=1.0,
            bake_anim_simplify_factor=0.0,
            armature_nodetype="NULL",
        )
        # Record fbx_path in the QA json
        qa_json = os.path.join(qa_dir, f"{sname}_qa.json")
        if os.path.exists(qa_json):
            import json as _json
            with open(qa_json, "r", encoding="utf-8") as jf:
                jdata = _json.load(jf)
            jdata["fbx_path"] = out_fbx
            with open(qa_json, "w", encoding="utf-8") as jf:
                _json.dump(jdata, jf, indent=2)
        print(f"[AshenEnemy] Exported 1:1 cm {sname} + 10 60FPS Actions + Morphs -> {out_fbx}")
        sobj.hide_viewport = True
        sobj.hide_render = True


def main():
    argv = sys.argv
    argv = argv[argv.index("--") + 1 :] if "--" in argv else []
    parser = argparse.ArgumentParser()
    parser.add_argument("--reel-out", default=os.path.join(REPO_ROOT, "ArtSource", "QA", "enemy_swordsman_motion_reel.mp4"))
    parser.add_argument("--skip-export", action="store_true")
    parser.add_argument("--skip-reel", action="store_true")
    args = parser.parse_args(argv)

    clear_scene()
    arm_obj, mesh_obj, modular_objs = build_enemy_armature_and_mesh()
    created_actions = build_enemy_animations(arm_obj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SKM_Enemy_Swordsman.blend"))

    # Hide modular slots during combined motion reel & turnaround render
    for o in modular_objs.values():
        o.hide_viewport = True
        o.hide_render = True
    if not args.skip_reel:
        render_enemy_qa_and_reel(arm_obj, mesh_obj, created_actions, args.reel_out)

    if not args.skip_export:
        export_all_enemy_and_modular(arm_obj, mesh_obj, modular_objs, created_actions)


if __name__ == "__main__":
    main()
