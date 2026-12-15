"""
Ashen Spire — Climber Visual Variety Modular Builders (Blender 5.2)
-------------------------------------------------------------------
Canonical modular armor & headwear builders imported by tools/blender/onboard_gear.py
and driven 100% by Config/Equipment/GearCatalog.json against Ashen_MasterMale_Mannequin.blend
and MHC_JohnAshenSpire_Head.fbx.
"""

from __future__ import annotations

import math
import os

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
HEAD_FBX = os.path.join(REPO_ROOT, "ArtSource", "Characters", "JohnAshenSpire", "BlenderExport", "MHC_JohnAshenSpire_Head.fbx")
GAMBESON_FBX = os.path.join(REPO_ROOT, "ArtSource", "Meshy", "starter_gambeson_v1", "SKM_Gear_Meshy_Gambeson_John.fbx")
GAUNTLET_CLIPHULL_FBX = os.path.join(REPO_ROOT, "ArtSource", "Mutable", "ClipHulls", "SM_ClipHull_Gauntlets.fbx")
HEADWEAR_TEX_DIR = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", "Headwear")


def _bpos(arm, name):
    return arm.matrix_world @ arm.data.bones[name].head_local


def _make_bvh(mesh_obj):
    bm = bmesh.new()
    bm.from_mesh(mesh_obj.data)
    bm.transform(mesh_obj.matrix_world)
    bvh = BVHTree.FromBMesh(bm)
    bm.free()
    return bvh


def _load_head_bvh_and_bounds():
    """Import MHC_JohnAshenSpire_Head.fbx temporarily to get exact millimeter head BVH + bounds, then remove mesh."""
    if not os.path.exists(HEAD_FBX):
        raise FileNotFoundError(f"Missing John head FBX for exact headwear fitting: {HEAD_FBX}")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=HEAD_FBX, global_scale=1.0)
    added = [o for o in bpy.data.objects if o not in before]
    head_mesh = next((o for o in added if o.type == "MESH"), None)
    if head_mesh is None:
        raise RuntimeError(f"No mesh found inside {HEAD_FBX}")
    bvh = _make_bvh(head_mesh)
    vs = [head_mesh.matrix_world @ v.co for v in head_mesh.data.vertices]
    head_vs = [v for v in vs if v.z >= 1.62]
    bmin = Vector((min(v.x for v in head_vs), min(v.y for v in head_vs), min(v.z for v in head_vs)))
    bmax = Vector((max(v.x for v in head_vs), max(v.y for v in head_vs), max(v.z for v in head_vs)))
    for o in added:
        bpy.data.objects.remove(o, do_unlink=True)
    return bvh, bmin, bmax


def _load_gambeson_ref(john_body):
    """
    Imports SKM_Gear_Meshy_Gambeson_John.fbx (keeping world transforms & vertex weights)
    so headwear mantles & gauntlets clear the ACTUAL padded Gambeson shoulders/sleeves
    and inherit matching shoulder skinning (clavicle + upperarm + spine_05) for zero crouch clipping.
    Returns (combined_bvh, gamb_bvh, gamb_mesh_obj, added_objs_to_cleanup).
    """
    if not os.path.exists(GAMBESON_FBX):
        return _make_bvh(john_body), None, None, []
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=GAMBESON_FBX, global_scale=1.0)
    added = [o for o in bpy.data.objects if o not in before]
    g_obj = next((o for o in added if o.type == "MESH"), None)
    if g_obj is None:
        for o in added:
            bpy.data.objects.remove(o, do_unlink=True)
        return _make_bvh(john_body), None, None, []

    bm_g = bmesh.new()
    bm_g.from_mesh(g_obj.data)
    bm_g.transform(g_obj.matrix_world)
    gamb_bvh = BVHTree.FromBMesh(bm_g)

    # Combined BVH = John body + Meshy Gambeson
    bm_c = bmesh.new()
    bm_c.from_mesh(john_body.data)
    bm_c.transform(john_body.matrix_world)
    bm_c.from_mesh(g_obj.data)
    # Transform only the newly added gambeson verts into world space
    n_body = len(john_body.data.vertices)
    bm_c.verts.ensure_lookup_table()
    gmw = g_obj.matrix_world
    for idx in range(n_body, len(bm_c.verts)):
        bm_c.verts[idx].co = gmw @ bm_c.verts[idx].co
    comb_bvh = BVHTree.FromBMesh(bm_c)
    bm_g.free()
    bm_c.free()
    return comb_bvh, gamb_bvh, g_obj, added


def _sample_mesh_weights_at_poly(src_obj, poly_idx, world_pt, bone_remap_fn=None):
    """Barycentric vertex-weight interpolation on src_obj's triangle/polygon at world_pt."""
    poly = src_obj.data.polygons[poly_idx]
    mw = src_obj.matrix_world
    v_ids = list(poly.vertices)
    pts = [mw @ src_obj.data.vertices[vi].co for vi in v_ids]
    # Inverse-distance weights across polygon corners (fast, robust for quads & tris)
    inv_d = [1.0 / max((world_pt - p).length, 1e-5) for p in pts]
    s_inv = sum(inv_d)
    bary = [w / s_inv for w in inv_d]
    vg_names = [g.name for g in src_obj.vertex_groups]
    accum = {}
    for vi, bw in zip(v_ids, bary):
        v = src_obj.data.vertices[vi]
        for grp in v.groups:
            if grp.weight <= 1e-5 or grp.group >= len(vg_names):
                continue
            bn = vg_names[grp.group]
            if bone_remap_fn is not None:
                bn = bone_remap_fn(bn)
                if not bn:
                    continue
            accum[bn] = accum.get(bn, 0.0) + grp.weight * bw
    tot = sum(accum.values())
    if tot > 1e-6:
        for k in accum:
            accum[k] /= tot
    return accum


def _smooth_weights_topology(mesh_obj, weights_per_vert, allowed_chain_fn=None, iters=3):
    """Smooths per-vertex bone-weight dicts along mesh edges without crossing forbidden boundaries."""
    adj = [set() for _ in range(len(mesh_obj.data.vertices))]
    for e in mesh_obj.data.edges:
        a, b = e.vertices[0], e.vertices[1]
        adj[a].add(b)
        adj[b].add(a)
    cur = weights_per_vert
    for _ in range(iters):
        nxt = []
        for i, wd in enumerate(cur):
            if not adj[i]:
                nxt.append(dict(wd))
                continue
            ci = allowed_chain_fn(i) if allowed_chain_fn else None
            acc = {}
            for k, val in wd.items():
                acc[k] = acc.get(k, 0.0) + val * 0.55
            n_used = 0
            n_acc = {}
            for nb in adj[i]:
                if allowed_chain_fn and allowed_chain_fn(nb) != ci:
                    continue
                n_used += 1
                for k, val in cur[nb].items():
                    n_acc[k] = n_acc.get(k, 0.0) + val
            if n_used > 0:
                inv_n = 0.45 / float(n_used)
                for k, val in n_acc.items():
                    acc[k] = acc.get(k, 0.0) + val * inv_n
            else:
                acc = dict(wd)
            tot = sum(acc.values())
            if tot > 1e-6:
                acc = {k: v / tot for k, v in acc.items() if v / tot > 0.005}
                tot2 = sum(acc.values())
                acc = {k: v / tot2 for k, v in acc.items()}
            nxt.append(acc)
        cur = nxt
    return cur


def _export_gauntlet_clip_hull(john_arm, out_path):
    """
    Exports watertight SM_ClipHull_Gauntlets.fbx (in UE5 cm-compatible scale matching
    SM_ClipHull_Gloves.fbx) covering both hands + fingers + lower 16.5cm of forearm so
    UE5 Mutable ClipWithMesh deletes 100% of hidden Meshy_Gambeson forearm sleeves inside
    the steel vambrace with zero white-cloth poke-through in 1P Arms1P or 3P Body!
    """
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    bm = bmesh.new()
    for side in ("l", "r"):
        el = _bpos(john_arm, f"lowerarm_{side}")
        wr = _bpos(john_arm, f"hand_{side}")
        fdir = (wr - el).normalized()
        flen = (wr - el).length
        # Clip entire forearm sleeve inside the 22cm steel vambrace (~1.5cm inside top cuff rim -> 0 white cloth poke-through!)
        p_cuff = wr - fdir * min(0.228, flen * 0.88)
        p_tip = wr + fdir * 0.24

        # Build closed capsule along p_cuff -> p_tip with radius 13.8cm (encloses puffy gambeson sleeve + fingers!)
        up_ref = Vector((0.0, 0.0, 1.0))
        u_ax = fdir.cross(up_ref)
        if u_ax.length < 1e-4:
            u_ax = fdir.cross(Vector((0.0, 1.0, 0.0)))
        u_ax.normalize()
        v_ax = fdir.cross(u_ax).normalized()

        n_ring = 20
        stations = [
            (p_cuff - fdir * 0.008, 0.020),
            (p_cuff,                0.136),
            (wr - fdir * 0.11,      0.138),
            (wr,                    0.135),
            (wr + fdir * 0.12,      0.130),
            (p_tip,                 0.110),
            (p_tip + fdir * 0.015,  0.020),
        ]
        rings = []
        for ctr, rad in stations:
            ring = []
            for k in range(n_ring):
                ang = 2.0 * math.pi * k / n_ring
                pt = ctr + (u_ax * math.cos(ang) + v_ax * math.sin(ang)) * rad
                ring.append(bm.verts.new(pt))
            rings.append(ring)
        for r in range(len(rings) - 1):
            r0, r1 = rings[r], rings[r + 1]
            for k in range(n_ring):
                kn = (k + 1) % n_ring
                bm.faces.new((r0[k], r0[kn], r1[kn], r1[k]))
        # Cap ends watertight
        c0 = bm.verts.new(p_cuff - fdir * 0.012)
        c1 = bm.verts.new(p_tip + fdir * 0.020)
        for k in range(n_ring):
            kn = (k + 1) % n_ring
            bm.faces.new((c0, rings[0][kn], rings[0][k]))
            bm.faces.new((c1, rings[-1][k], rings[-1][kn]))

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new("SM_ClipHull_Gauntlets")
    bm.to_mesh(me)
    bm.free()
    hull_obj = bpy.data.objects.new("SM_ClipHull_Gauntlets", me)
    bpy.context.scene.collection.objects.link(hull_obj)
    bpy.ops.object.select_all(action="DESELECT")
    hull_obj.select_set(True)
    bpy.context.view_layer.objects.active = hull_obj
    # Match build_mutable_clip_hulls.py exact UE5 StaticMesh coordinate convention (-Z forward, Y up, FBX_SCALE_NONE)!
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0
    bpy.ops.export_scene.fbx(
        filepath=out_path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        object_types={"MESH"},
        axis_forward="-Z",
        axis_up="Y",
        mesh_smooth_type="FACE",
        bake_anim=False,
        path_mode="STRIP",
    )
    bpy.data.objects.remove(hull_obj, do_unlink=True)
    print(f"ONBOARD_CLIPHULL_OK: {os.path.basename(out_path)}")


def _import_single_fbx(fbx_path, name):
    if not os.path.exists(fbx_path):
        raise FileNotFoundError(f"Missing source FBX: {fbx_path}")
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=fbx_path, global_scale=1.0)
    added = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in added if o.type == "MESH"]
    for o in added:
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    if not meshes:
        raise RuntimeError(f"No mesh found inside {fbx_path}")
    bpy.ops.object.select_all(action="DESELECT")
    for m in meshes:
        m.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    if obj.data.shape_keys:
        obj.shape_key_clear()
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    return obj


def _make_preview_mat(name, rgba=(0.35, 0.37, 0.41, 1.0), rough=0.40, metal=0.82, tex_d=None, tex_n=None, tex_arm=None):
    mt = bpy.data.materials.new(name)
    mt.use_nodes = True
    nt = mt.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = rough
        bsdf.inputs["Metallic"].default_value = metal
        if tex_d and os.path.exists(tex_d):
            td = nt.nodes.new("ShaderNodeTexImage")
            td.image = bpy.data.images.load(tex_d, check_existing=True)
            td.image.colorspace_settings.name = "sRGB"
            nt.links.new(td.outputs["Color"], bsdf.inputs["Base Color"])
        if tex_arm and os.path.exists(tex_arm):
            ta = nt.nodes.new("ShaderNodeTexImage")
            ta.image = bpy.data.images.load(tex_arm, check_existing=True)
            ta.image.colorspace_settings.name = "Non-Color"
            sep = nt.nodes.new("ShaderNodeSeparateColor")
            nt.links.new(ta.outputs["Color"], sep.inputs["Color"])
            nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
            nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
        if tex_n and os.path.exists(tex_n):
            tn = nt.nodes.new("ShaderNodeTexImage")
            tn.image = bpy.data.images.load(tex_n, check_existing=True)
            tn.image.colorspace_settings.name = "Non-Color"
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nm.inputs["Strength"].default_value = 0.9
            nt.links.new(tn.outputs["Color"], nm.inputs["Color"])
            nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return mt


def _ensure_plate_material(mesh_obj, kind="plate"):
    mesh_obj.data.materials.clear()
    if kind == "gauntlets":
        tdir = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", "GothicGauntlets")
        mt = _make_preview_mat(
            "MI_Ashen_GothicGauntlets",
            rgba=(0.35, 0.37, 0.41, 1.0), rough=0.38, metal=0.85,
            tex_d=os.path.join(tdir, "T_Ashen_GothicGauntlets_D.png"),
            tex_n=os.path.join(tdir, "T_Ashen_GothicGauntlets_N_GL_preview.png"),
            tex_arm=os.path.join(tdir, "T_Ashen_GothicGauntlets_ARM.png"),
        )
    else:
        tdir = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", "GothicPlate")
        mt = _make_preview_mat(
            "MI_Ashen_GothicPlate",
            rgba=(0.35, 0.37, 0.41, 1.0), rough=0.40, metal=0.85,
            tex_d=os.path.join(tdir, "T_Ashen_GothicPlate_D.png"),
            tex_n=os.path.join(tdir, "T_Ashen_GothicPlate_N_GL_preview.png"),
            tex_arm=os.path.join(tdir, "T_Ashen_GothicPlate_ARM.png"),
        )
    mesh_obj.data.materials.append(mt)


def _set_weights(mesh_obj, bone_names, weight_fn):
    """Assign exact normalized 1-4 bone weights via weight_fn(world_pos) -> dict[bone_name, weight]."""
    mesh_obj.vertex_groups.clear()
    vgs = {bn: mesh_obj.vertex_groups.new(name=bn) for bn in bone_names}
    mw = mesh_obj.matrix_world
    for v in mesh_obj.data.vertices:
        wp = mw @ v.co
        wdict = weight_fn(wp)
        items = [(k, float(val)) for k, val in wdict.items() if val > 1e-4 and k in vgs]
        items.sort(key=lambda kv: kv[1], reverse=True)
        items = items[:4]
        tot = sum(val for _, val in items)
        if tot <= 1e-6:
            vgs[bone_names[0]].add([v.index], 1.0, "REPLACE")
        else:
            for k, val in items:
                vgs[k].add([v.index], val / tot, "REPLACE")


def _smoothstep(a, b, x):
    t = min(1.0, max(0.0, (x - a) / max(b - a, 1e-6)))
    return t * t * (3.0 - 2.0 * t)


def _delete_tiny_islands(bm, min_verts=40):
    bm.verts.ensure_lookup_table()
    visited = set()
    islands = []
    for v in bm.verts:
        if v.index in visited:
            continue
        stack = [v]
        comp = []
        visited.add(v.index)
        while stack:
            cur = stack.pop()
            comp.append(cur)
            for e in cur.link_edges:
                ov = e.other_vert(cur)
                if ov.index not in visited:
                    visited.add(ov.index)
                    stack.append(ov)
        islands.append(comp)
    if len(islands) > 1:
        to_del = [v for isl in islands if len(isl) < min_verts for v in isl]
        if to_del:
            bmesh.ops.delete(bm, geom=to_del, context="VERTS")


# ==============================================================================
# BUILDER A: gothic_plate_chest (Fluted Gothic Cuirass + Pauldrons + Arms + Faulds)
# ==============================================================================
def build_gothic_plate_chest(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    params = item.get("params", {})
    sleeve_trim_m = float(params.get("sleeve_trim_from_wrist_m", 0.088))

    obj = _import_single_fbx(raw_fbx, item["ue_asset_name"])

    j_pel = _bpos(john_arm, "pelvis")
    j_sh_l, j_el_l, j_wr_l = _bpos(john_arm, "upperarm_l"), _bpos(john_arm, "lowerarm_l"), _bpos(john_arm, "hand_l")
    j_sh_r, j_el_r, j_wr_r = _bpos(john_arm, "upperarm_r"), _bpos(john_arm, "lowerarm_r"), _bpos(john_arm, "hand_r")

    # 1. Cut cleanly to upper body + pauldrons + upperarm rerebraces + elbows (z >= 0.72, below helm z <= 1.605,
    #    exclude source hands/lower wrists which are replaced by Gothic_Plate_Gauntlets!)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    del_faces = []
    for f in bm.faces:
        c = f.calc_center_median()
        if c.z < 0.72:
            del_faces.append(f)
        elif c.z > 1.600 and abs(c.x) < 0.155:
            del_faces.append(f)
        elif abs(c.x) > 0.445 and c.z < 1.24:
            # Remove source hands & distal wrist bells (replaced cleanly by fp_gauntlet_v1!)
            del_faces.append(f)
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    _delete_tiny_islands(bm, min_verts=50)
    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    # 2. Directly map source A-pose torso + arms onto John's EXACT A-pose shoulder -> elbow -> wrist axes!
    #    (NO TempArmature ARMATURE_AUTO bleed between shoulders and torso!)
    #    First scale torso cleanly to John's 193cm athletic frame (source shoulder X ~ 0.215, Z ~ 1.48; John shoulder X = 0.237, Z = 1.516)
    sx, sy, sz = 1.10, 1.12, 1.022
    ty = j_pel.y + 0.008
    tz = 0.004
    for v in obj.data.vertices:
        v.co = Vector((v.co.x * sx, v.co.y * sy + ty, v.co.z * sz + tz))
    obj.data.update()

    # Measure source arm centerline in scaled space (strictly above z=1.10 so skirt/tassets never contaminate!)
    vs = [v.co.copy() for v in obj.data.vertices]
    def arm_slice(sign, x_min, x_max, z_min):
        pts = [p for p in vs if (x_min <= p.x * sign <= x_max) and p.z >= z_min]
        return sum(pts, Vector((0, 0, 0))) / max(1, len(pts))

    arm_maps = {}
    for side, j_sh, j_el, j_wr in (("l", j_sh_l, j_el_l, j_wr_l), ("r", j_sh_r, j_el_r, j_wr_r)):
        sign = 1.0 if side == "l" else -1.0
        s_sh = arm_slice(sign, 0.20, 0.27, 1.38)
        s_el = arm_slice(sign, 0.34, 0.42, 1.12)
        s_wr = arm_slice(sign, 0.42, 0.50, 1.02)
        s_u_dir = (s_el - s_sh).normalized()
        s_u_len = max(0.18, (s_el - s_sh).length)
        j_u_dir = (j_el - j_sh).normalized()
        j_u_len = (j_el - j_sh).length
        q_u = s_u_dir.rotation_difference(j_u_dir)

        s_f_dir = (s_wr - s_el).normalized()
        s_f_len = max(0.10, (s_wr - s_el).length)
        j_f_dir = (j_wr - j_el).normalized()
        j_f_len = (j_wr - j_el).length
        q_f = s_f_dir.rotation_difference(j_f_dir)
        arm_maps[side] = (s_sh, s_el, s_u_dir, s_u_len, q_u, j_sh, j_el, j_u_dir, j_u_len, s_f_dir, s_f_len, q_f, j_f_dir, j_f_len)

    # Smoothly map arm vertices (|x| > 0.195 and z > 1.02) onto John's exact upperarm -> elbow -> forearm!
    for v in obj.data.vertices:
        p = v.co
        ax = abs(p.x)
        if ax > 0.195 and p.z > 1.00:
            side = "l" if p.x >= 0.0 else "r"
            s_sh, s_el, s_u_dir, s_u_len, q_u, j_sh, j_el, j_u_dir, j_u_len, s_f_dir, s_f_len, q_f, j_f_dir, j_f_len = arm_maps[side]
            # Smooth blend from torso (0 at |x|=0.195) to 100% arm-mapped by |x|=0.245
            w_arm = _smoothstep(0.195, 0.245, ax)
            rel_sh = p - s_sh
            t_u = rel_sh.dot(s_u_dir)
            if t_u <= s_u_len:
                # Upperarm + pauldron zone: align cleanly to j_sh -> j_el
                perp = rel_sh - s_u_dir * t_u
                t_mapped = t_u * (j_u_len / s_u_len)
                # Slightly lift pauldron shoulder center (+1.2cm Z) so deltoids are 100% covered!
                p_mapped = j_sh + j_u_dir * t_mapped + (q_u @ perp) + Vector((0.0, 0.0, 0.012 * (1.0 - max(0.0, t_u / s_u_len))))
            else:
                # Elbow + proximal forearm zone: align cleanly to j_el -> j_wr
                rel_el = p - s_el
                t_f = rel_el.dot(s_f_dir)
                perp_f = rel_el - s_f_dir * t_f
                p_mapped = j_el + j_f_dir * (t_f * 0.95) + (q_f @ perp_f)
            v.co = p * (1.0 - w_arm) + p_mapped * w_arm
    obj.data.update()

    # 3. Trim distal forearm cleanly inside Gothic_Plate_Gauntlets vambrace + taper distal edge to Layer 1!
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    del_faces = set()
    for el, wr in ((j_el_l, j_wr_l), (j_el_r, j_wr_r)):
        axis = wr - el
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

    for el, wr in ((j_el_l, j_wr_l), (j_el_r, j_wr_r)):
        axis = wr - el
        alen = axis.length
        adir = axis / max(alen, 1e-5)
        taper_start = alen - 0.175
        taper_full = alen - 0.105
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
                u = _smoothstep(taper_start, taper_full, t)
                probe = el + adir * t + (rad_vec.normalized() * 0.09 if r > 1e-5 else Vector((0, 0, 0.09)))
                loc, _, _, _ = body_bvh.find_nearest(probe)
                if loc is not None:
                    body_r = (loc - (el + adir * t)).length
                    target_r = body_r + 0.0025
                    if r > target_r:
                        new_r = r * (1.0 - u) + target_r * u
                        v.co = el + adir * t + rad_vec.normalized() * new_r

    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    # 4. Enforce ART_DIRECTION.md §4 clearance layers: +11mm torso/arms, +17mm pauldrons
    def not_tapered_wrist(wp):
        return (wp - j_wr_l).length >= 0.125 and (wp - j_wr_r).length >= 0.125

    smooth_clearance_push(obj, body_bvh, 0.0110, filter_fn=not_tapered_wrist, smooth_iters=3)
    smooth_clearance_push(obj, body_bvh, 0.0175, filter_fn=lambda wp: wp.z >= 1.38 and abs(wp.x) >= 0.16 and not_tapered_wrist(wp), smooth_iters=2)

    # 5. NO RUBBER STEEL: rigid anatomical plate weights!
    bones = [
        "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01",
        "clavicle_l", "upperarm_l", "lowerarm_l",
        "clavicle_r", "upperarm_r", "lowerarm_r",
        "thigh_l", "thigh_r",
    ]

    def plate_chest_weights(wp):
        ax = abs(wp.x)
        side = "l" if wp.x >= 0.0 else "r"
        sh = j_sh_l if side == "l" else j_sh_r
        el = j_el_l if side == "l" else j_el_r
        wr = j_wr_l if side == "l" else j_wr_r

        u_dir = (el - sh).normalized()
        u_len = (el - sh).length
        t_up = (wp - sh).dot(u_dir)
        r_up = ((wp - sh) - u_dir * max(0.0, min(u_len, t_up))).length

        f_dir = (wr - el).normalized()
        f_len = (wr - el).length
        t_fa = (wp - el).dot(f_dir)
        r_fa = ((wp - el) - f_dir * max(0.0, min(f_len, t_fa))).length

        if t_fa > -0.025 and r_fa < 0.14 and ax > 0.30:
            u_el = _smoothstep(-0.025, 0.025, t_fa)
            return {f"lowerarm_{side}": u_el, f"upperarm_{side}": 1.0 - u_el}

        if ax > 0.205 and wp.z > 1.08 and (t_up > -0.08 and r_up < 0.17):
            if wp.z > 1.44 and ax < 0.275:
                u_p = _smoothstep(0.205, 0.260, ax)
                return {f"upperarm_{side}": 0.35 + 0.50 * u_p, f"clavicle_{side}": 0.45 - 0.30 * u_p, "spine_05": 0.20 * (1.0 - u_p)}
            return {f"upperarm_{side}": 1.0}

        if wp.z >= 1.525 and ax < 0.145:
            u_n = _smoothstep(1.525, 1.595, wp.z) * 0.25
            return {"spine_05": 1.0 - u_n, "neck_01": u_n}

        if wp.z >= 1.155:
            u_hi = _smoothstep(1.22, 1.38, wp.z)
            return {"spine_04": 1.0 - u_hi, "spine_05": u_hi}

        if wp.z >= 1.035:
            u_w = _smoothstep(1.035, 1.155, wp.z)
            return {"spine_02": 1.0 - u_w, "spine_03": u_w}

        if wp.z < 0.94 and ax > 0.08:
            u_t = _smoothstep(0.94, 0.78, wp.z) * 0.35
            return {"pelvis": 1.0 - u_t, f"thigh_{side}": u_t}
        u_p = _smoothstep(0.96, 1.035, wp.z)
        return {"pelvis": 1.0 - u_p, "spine_01": u_p}

    _set_weights(obj, bones, plate_chest_weights)
    _ensure_plate_material(obj, "plate")
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj


# ==============================================================================
# BUILDER B: gothic_plate_gauntlets (Paid Meshy fp_gauntlet_v1 -> L+R 30-Finger Rig)
# ==============================================================================
def build_gothic_plate_gauntlets(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])

    g_left = _import_single_fbx(raw_fbx, f"{item['ue_asset_name']}_L")

    # 1. Remove detached floating elbow cop on +X end
    bm = bmesh.new()
    bm.from_mesh(g_left.data)
    xs_all = [v.co.x for v in bm.verts]
    x_min, x_max = min(xs_all), max(xs_all)
    x_elbow_cut = x_min + (x_max - x_min) * 0.815
    del_faces = [f for f in bm.faces if f.calc_center_median().x > x_elbow_cut]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    _delete_tiny_islands(bm, min_verts=60)
    bm.normal_update()
    bm.to_mesh(g_left.data)
    bm.free()
    g_left.data.update()

    # 2. Exact hand-frame alignment using John's actual thumb & middle-finger bones!
    #    In fp_gauntlet_v1: -X = wrist->middle finger, +Z = thumb side, +Y = dorsal back of hand
    g_vs = [v.co.copy() for v in g_left.data.vertices]
    gx_min = min(v.x for v in g_vs)
    gx_max = max(v.x for v in g_vs)
    gx_wrist = gx_min + (gx_max - gx_min) * 0.485
    wrist_pts = [v for v in g_vs if abs(v.x - gx_wrist) < 0.018]
    g_wrist_ctr = sum(wrist_pts, Vector((0, 0, 0))) / max(1, len(wrist_pts))
    g_hand_len = gx_wrist - gx_min

    j_el_l = _bpos(john_arm, "lowerarm_l")
    j_wr_l = _bpos(john_arm, "hand_l")
    j_idx1 = _bpos(john_arm, "index_01_l")
    j_mid3 = _bpos(john_arm, "middle_03_l")
    j_pnk1 = _bpos(john_arm, "pinky_01_l")
    j_thm2 = _bpos(john_arm, "thumb_02_l")

    # Axis F: wrist -> middle fingertip
    f_ax = (j_mid3 - j_wr_l).normalized()
    # Axis T: aligned directly toward John's thumb/index side (exact thumb match!)
    t_raw = (0.65 * (j_thm2 - j_wr_l).normalized() + 0.35 * (j_idx1 - j_pnk1).normalized())
    t_ax = (t_raw - f_ax * t_raw.dot(f_ax)).normalized()
    # Axis D: dorsal back of LEFT hand = cross(t_ax, f_ax) -> verify pointing outward (+X/+Z)
    d_ax = t_ax.cross(f_ax).normalized()
    if d_ax.x < 0.0:
        d_ax = -d_ax
        t_ax = f_ax.cross(d_ax).normalized()

    j_hand_len = (j_mid3 - j_wr_l).length + 0.038
    scale_f = j_hand_len / max(g_hand_len, 1e-4)
    fa_dir = (j_wr_l - j_el_l).normalized()
    fa_len = (j_wr_l - j_el_l).length

    # Subtle radial hand fullness (1.14x width/thickness) so leather palm + steel plates completely enclose John's thumb & knuckles!
    wrist_anchor = j_wr_l - f_ax * 0.008 + t_ax * 0.006
    for v in g_left.data.vertices:
        rel = v.co - g_wrist_ctr
        s_dist = -rel.x * scale_f
        s_dors = rel.y * scale_f * 1.14
        s_thmb = rel.z * scale_f * 1.14

        if s_dist >= 0.0:
            wp = wrist_anchor + f_ax * s_dist + d_ax * s_dors + t_ax * s_thmb
        else:
            u_fa = _smoothstep(0.0, 0.045, -s_dist)
            axis_blend = (f_ax * (1.0 - u_fa) + fa_dir * u_fa).normalized()
            t_b = (t_ax - axis_blend * t_ax.dot(axis_blend)).normalized()
            d_b = t_b.cross(axis_blend).normalized()
            if d_b.dot(d_ax) < 0.0:
                d_b = -d_b
            flare = 1.0 + 0.17 * _smoothstep(0.02, 0.16, -s_dist)
            wp = wrist_anchor + axis_blend * s_dist + d_b * (s_dors * flare) + t_b * (s_thmb * flare)
        v.co = wp
    g_left.data.update()

    # Enforce strict clearance over bare hand (+5.5mm fingers/palm) AND over forearm/gambeson cuff (+14mm)!
    def is_forearm_l(wp):
        return (wp - j_el_l).dot(fa_dir) < (fa_len - 0.015)

    smooth_clearance_push(g_left, body_bvh, 0.0055, filter_fn=lambda wp: not is_forearm_l(wp), smooth_iters=2)
    smooth_clearance_push(g_left, body_bvh, 0.0145, filter_fn=is_forearm_l, smooth_iters=2)

    # Also ensure upper cuff rim clears Meshy_Gambeson sleeve cleanly (outer owns the seam!)
    _, gamb_bvh, _, gamb_tmp = _load_gambeson_ref(john_body)
    if gamb_bvh is not None:
        smooth_clearance_push(g_left, gamb_bvh, 0.0050, filter_fn=lambda wp: (wp - j_el_l).dot(fa_dir) < (fa_len - 0.085), smooth_iters=2)
    for o in gamb_tmp:
        bpy.data.objects.remove(o, do_unlink=True)

    # 3. Mirror cleanly across X = 0 for exact matched RIGHT gauntlet
    g_right_data = g_left.data.copy()
    g_right = bpy.data.objects.new(f"{item['ue_asset_name']}_R", g_right_data)
    bpy.context.scene.collection.objects.link(g_right)
    bm_r = bmesh.new()
    bm_r.from_mesh(g_right.data)
    for v in bm_r.verts:
        v.co.x = -v.co.x
    bmesh.ops.reverse_faces(bm_r, faces=bm_r.faces)
    bm_r.normal_update()
    bm_r.to_mesh(g_right.data)
    bm_r.free()
    g_right.data.update()

    bpy.ops.object.select_all(action="DESELECT")
    g_left.select_set(True)
    g_right.select_set(True)
    bpy.context.view_layer.objects.active = g_left
    bpy.ops.object.join()
    gaunt = bpy.context.view_layer.objects.active
    gaunt.name = item["ue_asset_name"]

    # 4. ZERO-SPIKE articulated finger weights + rigid forearm cuff!
    # CRITICAL: MetaHuman FBX bone tail_local points SIDEWAYS (not down the finger!).
    # Build TRUE anatomical phalanx segments from head(01)->head(02), head(02)->head(03),
    # head(03)->head(03)+2.8cm*normalize(head(03)-head(02)) AND combine with john_body
    # nearest-surface weight transfer + strict single-finger-chain isolation + topology smoothing!
    finger_prefixes = ("thumb", "index", "middle", "ring", "pinky")
    all_bones = []
    phalanx_chains = {"l": {}, "r": {}}
    for side in ("l", "r"):
        all_bones.extend([f"lowerarm_{side}", f"lowerarm_twist_01_{side}", f"lowerarm_twist_02_{side}", f"hand_{side}"])
        for fp in finger_prefixes:
            b1 = f"{fp}_01_{side}"
            b2 = f"{fp}_02_{side}"
            b3 = f"{fp}_03_{side}"
            if b1 in john_arm.data.bones and b2 in john_arm.data.bones and b3 in john_arm.data.bones:
                all_bones.extend([b1, b2, b3])
                p1 = _bpos(john_arm, b1)
                p2 = _bpos(john_arm, b2)
                p3 = _bpos(john_arm, b3)
                d_tip = (p3 - p2).normalized()
                p4 = p3 + d_tip * 0.028
                phalanx_chains[side][fp] = ((b1, p1, p2), (b2, p2, p3), (b3, p3, p4))

    j_el_r = _bpos(john_arm, "lowerarm_r")
    j_wr_r = _bpos(john_arm, "hand_r")
    fa_dir_r = (j_wr_r - j_el_r).normalized()
    fa_len_r = (j_wr_r - j_el_r).length

    def pt_seg_dist_u(p, a, b):
        ab = b - a
        l2 = ab.length_squared
        if l2 < 1e-8:
            return (p - a).length, 0.0
        u = max(0.0, min(1.0, (p - a).dot(ab) / l2))
        return (p - (a + ab * u)).length, u

    def remap_body_hand_bone(bn):
        for side in ("l", "r"):
            suf = f"_{side}"
            if not bn.endswith(suf):
                continue
            if bn == f"hand{suf}" or "metacarpal" in bn:
                return f"hand{suf}"
            for fp in finger_prefixes:
                if bn.startswith(f"{fp}_01"):
                    return f"{fp}_01{suf}"
                if bn.startswith(f"{fp}_02"):
                    return f"{fp}_02{suf}"
                if bn.startswith(f"{fp}_03"):
                    return f"{fp}_03{suf}"
        return None

    mw = gaunt.matrix_world
    n_verts = len(gaunt.data.vertices)
    raw_weights = [None] * n_verts
    vert_chains = [None] * n_verts

    for v in gaunt.data.vertices:
        wp = mw @ v.co
        side = "l" if wp.x >= 0.0 else "r"
        el = j_el_l if side == "l" else j_el_r
        wr = j_wr_l if side == "l" else j_wr_r
        fdir = fa_dir if side == "l" else fa_dir_r
        flen = fa_len if side == "l" else fa_len_r

        t_fa = (wp - el).dot(fdir)
        # Rigid forearm vambrace (zero rubber steel!)
        if t_fa < flen - 0.008:
            u_tw = _smoothstep(flen - 0.16, flen - 0.025, t_fa)
            raw_weights[v.index] = {f"lowerarm_twist_02_{side}": 0.25 + 0.60 * u_tw, f"lowerarm_{side}": 0.75 - 0.60 * u_tw}
            vert_chains[v.index] = f"arm_{side}"
            continue

        # Smooth wrist hinge transition
        if t_fa < flen + 0.010:
            u_h = _smoothstep(flen - 0.008, flen + 0.010, t_fa)
            raw_weights[v.index] = {f"hand_{side}": u_h, f"lowerarm_twist_02_{side}": 1.0 - u_h}
            vert_chains[v.index] = f"hand_{side}"
            continue

        # Distal hand & fingers: transfer from john_body canonical bones, then isolate to ONE finger chain!
        loc, _, poly_idx, _ = body_bvh.find_nearest(wp)
        body_w = _sample_mesh_weights_at_poly(john_body, poly_idx, wp, remap_body_hand_bone) if (loc is not None and poly_idx is not None) else {}

        # Sum weights per finger chain from body transfer
        chain_scores = {fp: 0.0 for fp in finger_prefixes}
        for bn, val in body_w.items():
            for fp in finger_prefixes:
                if bn.startswith(f"{fp}_"):
                    chain_scores[fp] += val
        hand_w = body_w.get(f"hand_{side}", 0.0)

        # Pick single dominant finger chain (fallback to true anatomical phalanx distance if body_w is mostly hand)
        best_fp = max(finger_prefixes, key=lambda fp: chain_scores[fp])
        if chain_scores[best_fp] < 0.08:
            # Check true phalanx distance so fingertips/knuckles slightly off body_bvh still pick right finger
            best_d = 999.0
            best_seg_info = None
            for fp, segs in phalanx_chains[side].items():
                for bn, a, b in segs:
                    d, u = pt_seg_dist_u(wp, a, b)
                    if d < best_d:
                        best_d = d
                        best_fp = fp
                        best_seg_info = (bn, u)
            if best_d > 0.026:
                raw_weights[v.index] = {f"hand_{side}": 1.0}
                vert_chains[v.index] = f"hand_{side}"
                continue
            bn_hit, _ = best_seg_info
            # Blend smoothly at knuckle if near base of 01
            if "_01_" in bn_hit and (wp - wr).length < 0.085:
                raw_weights[v.index] = {bn_hit: 0.55, f"hand_{side}": 0.45}
            else:
                raw_weights[v.index] = {bn_hit: 1.0}
            vert_chains[v.index] = f"{best_fp}_{side}"
            continue

        # Strictly zero out ALL other finger chains (prevents cross-finger spikes 100%!)
        keep = {}
        if hand_w > 0.01:
            keep[f"hand_{side}"] = hand_w
        for idx in ("01", "02", "03"):
            bn = f"{best_fp}_{idx}_{side}"
            if bn in body_w and body_w[bn] > 0.01:
                keep[bn] = body_w[bn]
        tot = sum(keep.values())
        if tot <= 1e-5:
            keep = {f"hand_{side}": 1.0}
            vert_chains[v.index] = f"hand_{side}"
        else:
            keep = {k: val / tot for k, val in keep.items()}
            # If predominantly hand (>0.82), mark as hand chain so knuckles blend cleanly
            vert_chains[v.index] = f"hand_{side}" if keep.get(f"hand_{side}", 0.0) > 0.82 else f"{best_fp}_{side}"
        raw_weights[v.index] = keep

    # 3 topological smoothing passes strictly within the same finger chain (zero cross-finger bleed!)
    smooth_w = _smooth_weights_topology(gaunt, raw_weights, allowed_chain_fn=lambda vi: vert_chains[vi], iters=3)

    gaunt.vertex_groups.clear()
    vg_map = {bn: gaunt.vertex_groups.new(name=bn) for bn in all_bones}
    for vi, wd in enumerate(smooth_w):
        for bn, val in wd.items():
            if val > 0.005 and bn in vg_map:
                vg_map[bn].add([vi], val, "REPLACE")

    _ensure_plate_material(gaunt, "gauntlets")
    bind_and_export_skm(gaunt, john_arm, out_fbx)
    # Also export matching watertight 16.5cm forearm + hand ClipHull for zero 1P Arms1P sleeve clipping!
    _export_gauntlet_clip_hull(john_arm, GAUNTLET_CLIPHULL_FBX)
    return gaunt


# ==============================================================================
# BUILDER C: gothic_plate_legs (Fluted Cuisses + Knee Poleyns + Pelvis Maille)
# ==============================================================================
def build_gothic_plate_legs(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    obj = _import_single_fbx(raw_fbx, item["ue_asset_name"])

    j_pel = _bpos(john_arm, "pelvis")
    j_cf_l = _bpos(john_arm, "calf_l")
    j_th_l = _bpos(john_arm, "thigh_l")

    # Extend cleanly down to z=0.30 so shin overlaps generously inside Gothic_Plate_Boots (ZERO shin gap!)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    del_faces = [f for f in bm.faces if not (0.29 <= f.calc_center_median().z <= 1.06 and abs(f.calc_center_median().x) < 0.33)]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    _delete_tiny_islands(bm, min_verts=40)
    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    sx, sy, sz = 1.05, 1.08, 1.015
    ty = j_pel.y - 0.006
    for v in obj.data.vertices:
        wp = Vector((v.co.x * sx, v.co.y * sy + ty, v.co.z * sz))
        if wp.z < 0.405:
            u = _smoothstep(0.405, 0.32, wp.z)
            side = 1.0 if wp.x >= 0.0 else -1.0
            cf = _bpos(john_arm, "calf_l" if side > 0 else "calf_r")
            rad = Vector((wp.x - cf.x, wp.y - cf.y, 0.0))
            if rad.length > 1e-4:
                probe = Vector((cf.x, cf.y, wp.z)) + rad.normalized() * 0.14
                loc, _, _, _ = body_bvh.find_nearest(probe)
                if loc is not None:
                    br = Vector((loc.x - cf.x, loc.y - cf.y, 0.0)).length + 0.0025
                    if rad.length > br:
                        nr = rad.length * (1.0 - u) + br * u
                        wp.x = cf.x + rad.normalized().x * nr
                        wp.y = cf.y + rad.normalized().y * nr
        v.co = wp
    obj.data.update()

    smooth_clearance_push(obj, body_bvh, 0.0090, filter_fn=lambda wp: wp.z > 0.405, smooth_iters=2)
    smooth_clearance_push(obj, body_bvh, 0.0025, filter_fn=lambda wp: wp.z <= 0.405, smooth_iters=1)

    bones = ["pelvis", "thigh_l", "calf_l", "thigh_r", "calf_r"]
    knee_z = j_cf_l.z
    hip_z = j_th_l.z

    def plate_legs_weights(wp):
        side = "l" if wp.x >= 0.0 else "r"
        if wp.z > hip_z - 0.02:
            u = _smoothstep(hip_z - 0.02, hip_z + 0.045, wp.z)
            return {"pelvis": u, f"thigh_{side}": 1.0 - u}
        if wp.z < knee_z + 0.045:
            u = _smoothstep(knee_z + 0.045, knee_z - 0.035, wp.z)
            return {f"calf_{side}": u, f"thigh_{side}": 1.0 - u}
        return {f"thigh_{side}": 1.0}

    _set_weights(obj, bones, plate_legs_weights)
    _ensure_plate_material(obj, "plate")
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj


# ==============================================================================
# BUILDER D: gothic_plate_boots (Fluted Greaves + Sabatons, Flat Z=0, 6-Bone Rigid)
# ==============================================================================
def build_gothic_plate_boots(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    obj = _import_single_fbx(raw_fbx, item["ue_asset_name"])

    # Keep greaves all the way up to z=0.515 (meets knee poleyn cleanly with ZERO shin gap!)
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    del_faces = [f for f in bm.faces if f.calc_center_median().z > 0.515]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    _delete_tiny_islands(bm, min_verts=40)
    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    for side in ("l", "r"):
        sign = 1.0 if side == "l" else -1.0
        j_ft = _bpos(john_arm, f"foot_{side}")
        j_bl = _bpos(john_arm, f"ball_{side}")
        j_cf = _bpos(john_arm, f"calf_{side}")
        side_vs = [v for v in obj.data.vertices if (v.co.x * sign) >= -0.002]
        if not side_vs:
            continue
        z_min = min(v.co.z for v in side_vs)
        xs = [v.co.x for v in side_vs]
        ys = [v.co.y for v in side_vs]
        cx = 0.5 * (min(xs) + max(xs))
        cy = 0.5 * (min(ys) + max(ys))
        src_len_y = max(ys) - min(ys)
        sy = max(1.04, min(1.24, 0.310 / max(src_len_y, 1e-4)))
        sx = 1.10
        sz = 1.02
        for v in side_vs:
            nz = (v.co.z - z_min) * sz
            u_calf = _smoothstep(0.10, 0.46, nz)
            tx = j_ft.x * (1.0 - u_calf) + j_cf.x * u_calf
            ty = (0.5 * (j_ft.y + j_bl.y) - 0.008) * (1.0 - u_calf) + j_cf.y * u_calf
            nx = tx + (v.co.x - cx) * sx
            ny = ty + (v.co.y - cy) * sy
            v.co = Vector((nx, ny, nz))
    obj.data.update()

    smooth_clearance_push(obj, body_bvh, 0.0110, filter_fn=lambda wp: wp.z > 0.015, smooth_iters=2)

    bones = ["calf_l", "foot_l", "ball_l", "calf_r", "foot_r", "ball_r"]

    def plate_boots_weights(wp):
        side = "l" if wp.x >= 0.0 else "r"
        j_bl = _bpos(john_arm, f"ball_{side}")
        if wp.z < 0.105 and wp.y < j_bl.y + 0.015:
            u = _smoothstep(j_bl.y + 0.015, j_bl.y - 0.030, wp.y)
            return {f"ball_{side}": u, f"foot_{side}": 1.0 - u}
        if wp.z > 0.120:
            u = _smoothstep(0.120, 0.220, wp.z)
            return {f"calf_{side}": u, f"foot_{side}": 1.0 - u}
        return {f"foot_{side}": 1.0}

    _set_weights(obj, bones, plate_boots_weights)
    _ensure_plate_material(obj, "plate")
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj


# ==============================================================================
# BUILDER E: gothic_plate_helm (Fluted Gothic Visor Armet Helm)
# ==============================================================================
def build_gothic_plate_helm(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    raw_fbx = os.path.join(REPO_ROOT, item["source_fbx"])
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    head_bvh, hb_min, hb_max = _load_head_bvh_and_bounds()

    obj = _import_single_fbx(raw_fbx, item["ue_asset_name"])
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    del_faces = [f for f in bm.faces if not (f.calc_center_median().z >= 1.545 and abs(f.calc_center_median().x) < 0.165)]
    if del_faces:
        bmesh.ops.delete(bm, geom=del_faces, context="FACES")
    loose = [v for v in bm.verts if len(v.link_faces) == 0]
    if loose:
        bmesh.ops.delete(bm, geom=loose, context="VERTS")
    _delete_tiny_islands(bm, min_verts=40)
    bm.normal_update()
    bm.to_mesh(obj.data)
    bm.free()
    obj.data.update()

    vs = [v.co for v in obj.data.vertices]
    smin = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
    smax = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
    sctr = 0.5 * (smin + smax)
    hctr = 0.5 * (hb_min + hb_max)
    sx = max(1.06, ((hb_max.x - hb_min.x) + 0.036) / max(smax.x - smin.x, 1e-4))
    sy = max(1.06, ((hb_max.y - hb_min.y) + 0.042) / max(smax.y - smin.y, 1e-4))
    sz = max(1.04, ((hb_max.z - hb_min.z) + 0.055) / max(smax.z - smin.z, 1e-4))
    s_uni = min(1.16, max(sx, sy, sz))
    for v in obj.data.vertices:
        v.co = Vector((
            (v.co.x - sctr.x) * s_uni,
            (hctr.y - 0.008) + (v.co.y - sctr.y) * s_uni,
            (hctr.z - 0.012) + (v.co.z - sctr.z) * s_uni,
        ))
    obj.data.update()

    smooth_clearance_push(obj, head_bvh, 0.010, smooth_iters=2)

    def helm_weights(wp):
        if wp.z < 1.625:
            u = _smoothstep(1.565, 1.625, wp.z)
            return {"head": u, "neck_01": 1.0 - u}
        return {"head": 1.0}

    _set_weights(obj, ["head", "neck_01"], helm_weights)
    _ensure_plate_material(obj, "plate")
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj


# ==============================================================================
# BUILDER F: kettle_helm ($0 Crafted 14th-c. Weathered Riveted Kettle Helm)
# ==============================================================================
def build_kettle_helm(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    """
    Authentic 14th-15th century Weathered Forged Kettle Helm (Chapel-de-fer):
      - Raised brow line (+2cm) & -6 deg backward pitch so John's eyes & brow read clearly beneath the brim
      - Historically proportioned ~5.2cm sloped brim with wired rolled rim
      - Prominent forged medial keel comb, 4 riveted cross-reinforcement iron bands, crown finial plate,
        subtle hand-hammered steel dimples, padded leather arming cap & chinstrap
    """
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    head_bvh, hb_min, hb_max = _load_head_bvh_and_bounds()

    hx = 0.0
    hy = 0.5 * (hb_min.y + hb_max.y) + 0.008
    # Raised +2.6cm higher on forehead so brim clears eyebrows & eyes completely!
    brow_z = hb_max.z - 0.060
    rx_base = 0.5 * (hb_max.x - hb_min.x) + 0.014
    ry_base = 0.5 * (hb_max.y - hb_min.y) + 0.006
    dome_h = (hb_max.z - brow_z) + 0.036

    bm = bmesh.new()
    n_seg = 44

    def hammer_dimple(ang, z_rel):
        """Subtle deterministic hand-forged anvil facet micro-relief (+/- 0.9mm)."""
        return 0.0009 * (
            0.55 * math.sin(9.0 * ang + 28.0 * z_rel)
            + 0.30 * math.cos(15.0 * ang - 42.0 * z_rel)
            + 0.15 * math.sin(23.0 * ang + 65.0 * z_rel)
        )

    def ring_pts(z_off, scale_x, scale_y, comb_boost=0.0, front_dip=0.0, back_dip=0.0, dimple_amp=1.0):
        pts = []
        for i in range(n_seg):
            ang = 2.0 * math.pi * i / n_seg
            ca, sa = math.cos(ang), math.sin(ang)
            dm = hammer_dimple(ang, z_off) * dimple_amp
            x = hx + ca * (rx_base * scale_x + dm)
            y = hy + sa * (ry_base * scale_y + dm)
            # Prominent forged medial keel ridge front-to-back across crown
            comb = comb_boost * math.exp(-((ca / 0.12) ** 2))
            dip = front_dip * max(0.0, -sa) + back_dip * max(0.0, sa)
            z = brow_z + z_off + comb + dip + dm * 0.45
            pts.append(Vector((x, y, z)))
        return pts

    outer_prof = []
    n_dome = 10
    for k in range(n_dome):
        u = k / (n_dome - 1)
        phi = 0.07 + u * (math.pi * 0.5 - 0.07)
        rad = math.sin(phi)
        h = math.cos(phi) * dome_h
        rad_s = rad * (1.0 + 0.035 * math.sin(u * math.pi))
        outer_prof.append((h, rad_s, rad_s, 0.014 * (1.0 - 0.62 * u), +0.004 * u, -0.010 * u, 1.0))

    # Crisp 5.2cm medieval Chapel-de-fer sloped brim (front slightly upturned above brow, nape lowered)
    outer_prof.extend([
        (-0.006, 1.08, 1.07, 0.0, +0.007, -0.014, 0.85),
        (-0.019, 1.22, 1.19, 0.0, +0.008, -0.020, 0.75),
        (-0.032, 1.35, 1.31, 0.0, +0.008, -0.026, 0.65),
        (-0.035, 1.38, 1.34, 0.0, +0.009, -0.028, 0.30),  # rolled wired rim top
        (-0.040, 1.37, 1.33, 0.0, +0.008, -0.028, 0.20),  # rolled wired rim bottom
        (-0.037, 1.31, 1.27, 0.0, +0.007, -0.025, 0.20),  # inner lip
        (-0.023, 1.19, 1.16, 0.0, +0.006, -0.018, 0.20),
        (-0.009, 1.04, 1.03, 0.0, +0.004, -0.012, 0.20),
        (+0.036, 0.94, 0.94, 0.0,  0.000, -0.005, 0.00),
    ])

    rings = [[bm.verts.new(p) for p in ring_pts(zo, sx, sy, cb, fd, bd, da)] for zo, sx, sy, cb, fd, bd, da in outer_prof]

    apex = bm.verts.new(Vector((hx, hy, brow_z + dome_h + 0.015)))
    for i in range(n_seg):
        inext = (i + 1) % n_seg
        f = bm.faces.new((apex, rings[0][inext], rings[0][i]))
        f.material_index = 0
        f.smooth = True

    for r in range(len(rings) - 1):
        r0, r1 = rings[r], rings[r + 1]
        for i in range(n_seg):
            inext = (i + 1) % n_seg
            f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
            f.material_index = 0
            f.smooth = True

    # Riveted forged reinforcing brow band
    band_prof = [(+0.024, 0.99, 0.99), (+0.022, 1.038, 1.038), (+0.001, 1.055, 1.055), (-0.002, 1.01, 1.01)]
    b_rings = [[bm.verts.new(p) for p in ring_pts(zo, sx, sy, 0.0, +0.004, -0.010, 0.3)] for zo, sx, sy in band_prof]
    for k in range(len(b_rings) - 1):
        r0, r1 = b_rings[k], b_rings[k + 1]
        for i in range(n_seg):
            inext = (i + 1) % n_seg
            f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
            f.material_index = 2
            f.smooth = True

    # 4 Forged cross-reinforcement iron bands arched from brow band to octagonal crown finial + rivets
    for b_ang in (0.0, math.pi * 0.5, math.pi, math.pi * 1.5):
        ca, sa = math.cos(b_ang), math.sin(b_ang)
        tan_xy = Vector((-sa, ca, 0.0))
        strap_r = []
        for k in range(n_dome):
            u = k / (n_dome - 1)
            phi = 0.08 + u * (math.pi * 0.5 - 0.08)
            rad = math.sin(phi) * (1.0 + 0.035 * math.sin(u * math.pi))
            h = math.cos(phi) * dome_h
            comb = 0.014 * (1.0 - 0.62 * u) * math.exp(-((ca / 0.12) ** 2))
            dip = 0.004 * u * max(0.0, -sa) - 0.010 * u * max(0.0, sa)
            cx = hx + ca * rx_base * rad
            cy = hy + sa * ry_base * rad
            cz = brow_z + h + comb + dip
            out_n = Vector((ca * math.sin(phi), sa * math.sin(phi), math.cos(phi))).normalized()
            ctr = Vector((cx, cy, cz)) + out_n * 0.0022
            hw = 0.0085
            ht = 0.0024
            strap_r.append([
                bm.verts.new(ctr - tan_xy * hw - out_n * ht),
                bm.verts.new(ctr + tan_xy * hw - out_n * ht),
                bm.verts.new(ctr + tan_xy * hw + out_n * ht),
                bm.verts.new(ctr - tan_xy * hw + out_n * ht),
            ])
            if k in (2, 5, 8):
                rv = bmesh.ops.create_uvsphere(bm, u_segments=7, v_segments=5, radius=0.0034)
                bmesh.ops.transform(bm, matrix=Matrix.Translation(ctr + out_n * 0.0028), verts=rv["verts"])
                for f in {f for v in rv["verts"] for f in v.link_faces}:
                    f.material_index = 2
                    f.smooth = True
        for k in range(len(strap_r) - 1):
            r0, r1 = strap_r[k], strap_r[k + 1]
            for j in range(4):
                jn = (j + 1) % 4
                f = bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))
                f.material_index = 2
                f.smooth = False

    # Forged octagonal crown finial plate + dome stud at apex
    fin = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=8, radius1=0.022, radius2=0.016, depth=0.006)
    bmesh.ops.transform(bm, matrix=Matrix.Translation(Vector((hx, hy, brow_z + dome_h + 0.016))), verts=fin["verts"])
    for f in {f for v in fin["verts"] for f in v.link_faces}:
        f.material_index = 2
        f.smooth = False

    # 16 hemispherical iron brow rivets
    for k in range(16):
        ang = 2.0 * math.pi * k / 16.0
        ca, sa = math.cos(ang), math.sin(ang)
        dip = 0.004 * max(0.0, -sa) - 0.010 * max(0.0, sa)
        r_pos = Vector((hx + ca * rx_base * 1.046, hy + sa * ry_base * 1.046, brow_z + 0.012 + dip))
        res = bmesh.ops.create_uvsphere(bm, u_segments=8, v_segments=6, radius=0.0040)
        bmesh.ops.transform(bm, matrix=Matrix.Translation(r_pos), verts=res["verts"])
        for f in {f for v in res["verts"] for f in v.link_faces}:
            f.material_index = 2
            f.smooth = True

    # Padded leather interior arming cap (tucked cleanly inside steel dome — zero poke-through!)
    cap_prof = [(+0.016, 0.85, 0.85), (-0.004, 0.88, 0.88), (-0.022, 0.88, 0.89), (-0.022, 0.83, 0.84)]
    c_rings = [[bm.verts.new(p) for p in ring_pts(zo, sx, sy, 0.0, +0.008, -0.022, 0.0)] for zo, sx, sy in cap_prof]
    for k in range(len(c_rings) - 1):
        r0, r1 = c_rings[k], c_rings[k + 1]
        for i in range(n_seg):
            inext = (i + 1) % n_seg
            f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
            f.material_index = 1
            f.smooth = True

    # Tilt shell & rivets -6.0 deg backward (front brow lifts cleanly above eyes, nape lowers slightly!)
    # Note: in Blender -Y forward, +Z up: rotating +6.0 deg around +X pitches front (-Y) UP (+Z) and back (+Y) DOWN (-Z)!
    pivot = Vector((hx, hy, hb_max.z - 0.095))
    pitch_m = Matrix.Translation(pivot) @ Matrix.Rotation(math.radians(+6.0), 4, "X") @ Matrix.Translation(-pivot)
    bmesh.ops.transform(bm, matrix=pitch_m, verts=bm.verts)

    # Contoured leather chinstrap + iron side buckle (built AFTER helm pitch so chinstrap stays on exact jawline!)
    strap_pts = []
    n_st = 20
    chin_y = hb_min.y + 0.048
    chin_z = hb_min.z + 0.030
    jaw_x = rx_base * 0.91
    for k in range(n_st):
        u = k / (n_st - 1)
        ang = math.pi * (1.0 - u)
        sx_p = math.cos(ang) * jaw_x
        sz_p = chin_z + (brow_z - 0.008 - chin_z) * (abs(math.cos(ang)) ** 1.35)
        sy_p = chin_y + (hy - chin_y) * (abs(math.cos(ang)) ** 1.2)
        strap_pts.append(Vector((sx_p, sy_p, sz_p)))

    strap_rings = []
    for k, pt in enumerate(strap_pts):
        tan = (strap_pts[min(k + 1, n_st - 1)] - strap_pts[max(k - 1, 0)]).normalized()
        out_n = Vector((pt.x - hx, pt.y - hy, min(0.0, pt.z - (brow_z - 0.06)))).normalized()
        side_v = tan.cross(out_n).normalized()
        hw, ht = 0.008, 0.0022
        ring = [
            bm.verts.new(pt - side_v * hw - out_n * ht),
            bm.verts.new(pt + side_v * hw - out_n * ht),
            bm.verts.new(pt + side_v * hw + out_n * ht),
            bm.verts.new(pt - side_v * hw + out_n * ht),
        ]
        strap_rings.append(ring)
    for k in range(len(strap_rings) - 1):
        r0, r1 = strap_rings[k], strap_rings[k + 1]
        for j in range(4):
            jn = (j + 1) % 4
            f = bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))
            f.material_index = 1
            f.smooth = True

    b_pt = strap_pts[5]
    res_b = bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.transform(bm, matrix=Matrix.Translation(b_pt + Vector((0.004, 0.0, 0.0))) @ Matrix.Diagonal((0.005, 0.018, 0.015, 1.0)), verts=res_b["verts"])
    for f in {f for v in res_b["verts"] for f in v.link_faces}:
        f.material_index = 2
        f.smooth = False

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(item["ue_asset_name"])
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(item["ue_asset_name"], me)
    bpy.context.scene.collection.objects.link(obj)

    # Weathered Notch B forged steel (#484E56), dark oiled leather, blackened wrought iron
    obj.data.materials.append(_make_preview_mat("MI_Ashen_KettleHelm_Steel", (0.12, 0.13, 0.145, 1.0), 0.46, 0.78))
    obj.data.materials.append(_make_preview_mat("MI_Ashen_WornLeather", (0.06, 0.04, 0.026, 1.0), 0.68, 0.0))
    obj.data.materials.append(_make_preview_mat("MI_Ashen_WroughtIron", (0.075, 0.08, 0.09, 1.0), 0.48, 0.80))

    smooth_clearance_push(obj, head_bvh, 0.0045, smooth_iters=2)

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(55.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")
    if obj.data.uv_layers.active:
        for lp in obj.data.uv_layers.active.data:
            lp.uv *= 2.5

    _set_weights(obj, ["head"], lambda wp: {"head": 1.0})
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj


# ==============================================================================
# SHARED HOOD GEOMETRY BUILDER (Natural Draped Medieval Hood + Gambeson-Safe Mantle)
# ==============================================================================
def _build_medieval_hood_bmesh(bm, john_arm, comb_bvh, head_bvh, hb_min, hb_max, mat_idx=0, deep_brow=False):
    """
    Constructs a natural, soft-draped Gothic medieval Hood & Shoulder Capelet (ZERO Play-Doh donut ring!):
      - Pointed overhanging medieval brow arch with crisp thin folded cloth edge (4.5mm, NOT a thick torus tube!)
      - Relaxed asymmetric vertical cloth drapery hugging temples/cheeks and sweeping down into an open draped
        V-collar/cowl fold resting over the Gambeson collar (NO hovering circular ring under the chin!)
      - Draped shoulder capelet ray-cast directly against COMBINED body + Meshy_Gambeson BVH with +18mm
        outer-cloak clearance + sculpted radial cloth pleats so ZERO gambeson triangles clip through shoulders!
    """
    hx = 0.0
    hy = 0.5 * (hb_min.y + hb_max.y) + 0.008
    hz = 0.5 * (hb_min.z + hb_max.z) + 0.006
    rx = 0.5 * (hb_max.x - hb_min.x) + (0.017 if deep_brow else 0.014)
    rz = 0.5 * (hb_max.z - hb_min.z) + 0.014

    n_u = 48
    brow_fwd = hb_min.y - (0.042 if deep_brow else 0.028)
    chin_y = hb_min.y + 0.012
    chin_z = hb_min.z - 0.008

    # Crisp thin folded cloth hem (stations 0..2 = 4.5mm cloth edge return!) -> overhanging brow -> draped crown -> tail
    stations = [
        (0.00, 0.96, +0.022, -0.003, 0.000),  # inner dark lining return (thin 4.5mm edge, NOT a torus!)
        (0.02, 0.99, +0.004, -0.001, 0.001),  # crisp inner fold crease
        (0.05, 1.00,  0.000,  0.001, 0.002),  # sharp outer cloth brow edge
        (0.14, 1.05, +0.036,  0.008, 0.005),  # soft brow drape wave
        (0.28, 1.08, +0.084,  0.012, 0.008),  # relaxed crown folds
        (0.45, 1.05, +0.136,  0.006, 0.009),  # mid-skull natural sag
        (0.64, 0.94, +0.184, -0.018, 0.007),  # rear hood taper
        (0.82, 0.66, +0.224, -0.058, 0.005),  # drooping medieval tail
        (0.94, 0.34, +0.250, -0.098, 0.003),  # tail tip base
        (1.00, 0.13, +0.264, -0.122, 0.001),  # soft folded tip
    ]

    j_neck = _bpos(john_arm, "neck_01")
    hood_rings = []
    for s_val, sc, y_off, z_dr, fold_a in stations:
        ring = []
        for i in range(n_u):
            ang = 2.0 * math.pi * i / n_u
            ca, sa = math.cos(ang), math.sin(ang)

            # Gothic pointed medieval arch at top brow (ang ~ 0) + subtle asymmetry so it looks hand-draped
            arch_peak = (0.026 if deep_brow else 0.022) * (max(0.0, ca) ** 2.4) * (1.0 - 0.55 * s_val)
            brow_overhang = -(0.016 if deep_brow else 0.012) * (max(0.0, ca) ** 2.0) * (1.0 - 0.70 * s_val)

            # Narrower temple/cheek hug with soft gravity drapery ripples along sides (not a circular hoop!)
            cheek_in = -0.010 * (abs(sa) ** 1.5) * (0.5 + 0.5 * ca) * (1.0 - 0.60 * s_val)
            asym_fold = fold_a * (0.65 * math.sin(3.0 * ang + 0.45) + 0.35 * math.cos(5.0 * ang - 0.30))

            # Smooth open-front U-arch transition: below the cheekbones (ca < -0.15), the cloth sweeps
            # smoothly down & back into the shoulder mantle collar (ZERO hovering chin strap or corner kink!)
            # Note: _smoothstep requires lo < hi, so pass -ca in [0.15, 1.0] (0 at top brow, 1 at bottom throat!)
            u_low = _smoothstep(0.15, 1.0, -ca)
            x_base = hx + sa * (rx * sc + cheek_in) + asym_fold
            z_base = hz + ca * (rz * sc * 0.88) + arch_peak + z_dr
            y_rim = brow_fwd * (0.5 + 0.5 * ca) + (chin_y + 0.016) * (0.5 - 0.5 * ca) + 0.026 * (sa * sa) + brow_overhang
            y_base = y_rim * (1.0 - s_val * 0.42) + (hy + 0.016) * (s_val * 0.42) + y_off

            # Blend lower throat arc cleanly downward into the mantle collar below chin/clavicle level
            u_blend = (u_low ** 1.45) * (1.0 - 0.50 * s_val)
            z_throat = j_neck.z - 0.028 - 0.014 * s_val
            y_throat = (j_neck.y - 0.055) + 0.085 * s_val
            x = x_base * (1.0 + 0.16 * u_blend)
            z = z_base * (1.0 - u_blend) + z_throat * u_blend
            y = y_base * (1.0 - u_blend) + y_throat * u_blend

            ring.append(bm.verts.new(Vector((x, y, z))))
        hood_rings.append(ring)

    for r in range(len(hood_rings) - 1):
        r0, r1 = hood_rings[r], hood_rings[r + 1]
        for i in range(n_u):
            inext = (i + 1) % n_u
            f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
            f.material_index = mat_idx
            f.smooth = True

    tip_c = sum((v.co for v in hood_rings[-1]), Vector((0, 0, 0))) / n_u
    tip_v = bm.verts.new(tip_c + Vector((0, 0.008, -0.006)))
    for i in range(n_u):
        inext = (i + 1) % n_u
        f = bm.faces.new((hood_rings[-1][i], hood_rings[-1][inext], tip_v))
        f.material_index = mat_idx
        f.smooth = True

    # Draped Shoulder Capelet Mantle ray-cast directly against COMBINED body + Meshy_Gambeson BVH!
    # ART_DIRECTION.md §4 outer-cloak layer (+28-32mm outside Gambeson shoulders so ZERO poke-through in deep combat crouch!)
    n_m = 56
    mantle_stations = [
        (chin_z + 0.008,   0.020, 0.002),  # tucked cleanly inside hood throat
        (j_neck.z + 0.012, 0.026, 0.005),  # soft bunched neck cowl fold
        (j_neck.z - 0.030, 0.030, 0.009),  # over Gambeson raised collar
        (j_neck.z - 0.080, 0.034, 0.012),  # over clavicles & padded Gambeson deltoids
        (j_neck.z - 0.135, 0.034, 0.014),  # mid-shoulder capelet drapery
        (j_neck.z - 0.185, 0.034, 0.015),  # draped capelet lower hem
        (j_neck.z - 0.191, 0.026, 0.011),  # crisp 5mm folded hem return
    ]
    cx_m, cy_m = 0.0, j_neck.y - 0.012
    m_rings = []
    for st_idx, (z_m, clr, fold_a) in enumerate(mantle_stations):
        rads = []
        for i in range(n_m):
            ang = 2.0 * math.pi * i / n_m
            dx, dy = math.cos(ang), math.sin(ang)
            origin = Vector((cx_m + dx * 0.56, cy_m + dy * 0.56, z_m))
            loc, _, _, _ = comb_bvh.ray_cast(origin, Vector((-dx, -dy, 0.0)), 0.55)
            r_hit = Vector((loc.x - cx_m, loc.y - cy_m, 0.0)).length if loc is not None else 0.115
            # Allow full width over padded Gambeson shoulders (~36cm half-width) + extra deltoid clearance on outer sides!
            r_hit = min(0.365, max(0.088, r_hit))
            deltoid_extra = 0.034 * (abs(dx) ** 1.6) * _smoothstep(0.0, 0.14, j_neck.z - z_m)
            rads.append(r_hit + clr + deltoid_extra)
        # Smooth radially while preserving maximum envelope over deltoids (take max with smoothed so never shrinks into shoulder!)
        sm = list(rads)
        for _ in range(4):
            sm = [0.25 * sm[(i - 1) % n_m] + 0.50 * sm[i] + 0.25 * sm[(i + 1) % n_m] for i in range(n_m)]
        rads = [max(r0, r1) for r0, r1 in zip(rads, sm)]

        ring = []
        u_hem = _smoothstep(j_neck.z + 0.015, j_neck.z - 0.185, z_m)
        for i in range(n_m):
            ang = 2.0 * math.pi * i / n_m
            dx, dy = math.cos(ang), math.sin(ang)
            # Pointed medieval front & back capelet drop + subtle organic cloth pleats
            v_drop = -0.052 * (abs(dy) ** 1.8) * u_hem - 0.010 * math.sin(6.0 * ang + 0.4) * u_hem
            fold = fold_a * (0.65 * math.sin(7.0 * ang + 0.2) + 0.35 * math.cos(11.0 * ang - 0.5))
            r_use = rads[i] + max(0.0, fold) * 0.85 + min(0.0, fold) * 0.25
            ring.append(bm.verts.new(Vector((cx_m + dx * r_use, cy_m + dy * r_use, z_m + v_drop))))
        m_rings.append(ring)

    for r in range(len(m_rings) - 1):
        r0, r1 = m_rings[r], m_rings[r + 1]
        for i in range(n_m):
            inext = (i + 1) % n_m
            f = bm.faces.new((r0[i], r0[inext], r1[inext], r1[i]))
            f.material_index = mat_idx
            f.smooth = True


def _assign_hood_weights_with_gambeson(obj, john_arm, gamb_bvh, gamb_obj, rigid_vert_indices=None):
    """
    Assigns natural hood & shoulder-mantle weights:
      - Rigid faceplate verts (if any): 100% head
      - Upper hood (z >= head.z - 0.03): 100% head
      - Neck transition: smooth head -> neck_02 -> neck_01
      - Shoulder capelet (z < neck_01.z + 0.01): transfers spine_05 + clavicle_l/r + upperarm_l/r
        directly from SKM_Gear_Meshy_Gambeson_John so the mantle lifts WITH the Gambeson shoulders
        in deep combat crouch (ZERO shoulder clipping in any pose!), then topology-smoothed 5 passes!
    """
    rigid_set = rigid_vert_indices or set()
    j_neck = _bpos(john_arm, "neck_01")
    j_head = _bpos(john_arm, "head")
    bones = ["head", "neck_02", "neck_01", "spine_05", "spine_04", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r"]
    allowed_gamb = {"spine_05", "spine_04", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r", "neck_01"}

    def remap_gamb(bn):
        if bn in allowed_gamb:
            return bn
        if bn.startswith("upperarm_twist_01_l"):
            return "upperarm_l"
        if bn.startswith("upperarm_twist_01_r"):
            return "upperarm_r"
        if bn.startswith("spine_"):
            return "spine_05"
        return None

    mw = obj.matrix_world
    raw_w = []
    for v in obj.data.vertices:
        if v.index in rigid_set:
            raw_w.append({"head": 1.0})
            continue
        wp = mw @ v.co
        if wp.z >= j_head.z - 0.030:
            raw_w.append({"head": 1.0})
            continue
        if wp.z >= j_neck.z + 0.015:
            u = _smoothstep(j_neck.z + 0.015, j_head.z - 0.030, wp.z)
            raw_w.append({"head": u, "neck_02": (1.0 - u) * 0.65, "neck_01": (1.0 - u) * 0.35})
            continue

        # Lower cowl & shoulder mantle: sample Gambeson shoulder skinning directly!
        g_w = {}
        if gamb_bvh is not None and gamb_obj is not None:
            loc, _, poly_idx, _ = gamb_bvh.find_nearest(wp)
            if loc is not None and poly_idx is not None:
                g_w = _sample_mesh_weights_at_poly(gamb_obj, poly_idx, wp, remap_gamb)
        if not g_w:
            side = "l" if wp.x >= 0.0 else "r"
            c_w = _smoothstep(0.08, 0.22, abs(wp.x)) * 0.65
            ua_w = _smoothstep(0.17, 0.27, abs(wp.x)) * 0.30
            g_w = {f"clavicle_{side}": c_w, f"upperarm_{side}": ua_w, "spine_05": max(0.05, 1.0 - c_w - ua_w)}

        # Blend smoothly from neck_01 at top of collar into full Gambeson shoulder weights below!
        u_neck = _smoothstep(j_neck.z - 0.045, j_neck.z + 0.015, wp.z)
        merged = {"neck_01": u_neck}
        for k, val in g_w.items():
            merged[k] = merged.get(k, 0.0) + val * (1.0 - u_neck)
        tot = sum(merged.values())
        raw_w.append({k: val / tot for k, val in merged.items() if val > 1e-4})

    # Smooth cloth weights 5 passes (keeping rigid faceplate verts strictly locked!)
    smooth_w = _smooth_weights_topology(
        obj, raw_w,
        allowed_chain_fn=lambda vi: "rigid" if vi in rigid_set else "cloth",
        iters=5,
    )

    obj.vertex_groups.clear()
    vgs = {bn: obj.vertex_groups.new(name=bn) for bn in bones}
    for vi, wd in enumerate(smooth_w):
        for bn, val in wd.items():
            if val > 0.005 and bn in vgs:
                vgs[bn].add([vi], val, "REPLACE")


# ==============================================================================
# BUILDER G: frontier_hood ($0 Weathered Medieval Adventurer Hood & Cowl)
# ==============================================================================
def build_frontier_hood(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    head_bvh, hb_min, hb_max = _load_head_bvh_and_bounds()
    comb_bvh, gamb_bvh, gamb_obj, gamb_tmp = _load_gambeson_ref(john_body)

    bm = bmesh.new()
    _build_medieval_hood_bmesh(bm, john_arm, comb_bvh, head_bvh, hb_min, hb_max, mat_idx=0, deep_brow=False)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    me = bpy.data.meshes.new(item["ue_asset_name"])
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(item["ue_asset_name"], me)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(_make_preview_mat(
        "MI_Ashen_FrontierHood_Cloth",
        (0.055, 0.048, 0.040, 1.0), 0.92, 0.0,
        tex_d=os.path.join(HEADWEAR_TEX_DIR, "T_Ashen_FrontierHood_D.png"),
        tex_n=os.path.join(HEADWEAR_TEX_DIR, "T_Ashen_FrontierHood_N.png"),
        tex_arm=os.path.join(HEADWEAR_TEX_DIR, "T_Ashen_FrontierHood_ARM.png"),
    ))

    # Enforce strict head clearance AND +36mm outer-cloak clearance over combined body + Gambeson shoulders!
    smooth_clearance_push(obj, head_bvh, 0.009, filter_fn=lambda wp: wp.z > 1.62, smooth_iters=3)
    smooth_clearance_push(obj, comb_bvh, 0.036, filter_fn=lambda wp: wp.z <= 1.59, smooth_iters=3)

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(58.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")
    if obj.data.uv_layers.active:
        for lp in obj.data.uv_layers.active.data:
            lp.uv *= 3.5

    _assign_hood_weights_with_gambeson(obj, john_arm, gamb_bvh, gamb_obj)
    for o in gamb_tmp:
        bpy.data.objects.remove(o, do_unlink=True)
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj


# ==============================================================================
# BUILDER H: pyro_mask_hood ($0 Cinder-Acolyte Hooded Blackened-Iron Ritual Mask)
# ==============================================================================
def build_pyro_mask_hood(item, john_arm, john_body, body_bvh, smooth_clearance_push, bind_and_export_skm):
    """
    Grounded dark-fantasy Cinder-Acolyte Hooded Blackened-Iron Ritual Mask:
      - Mat 0 (MI_Ashen_PyroHood_Cloth): Dark charred soot-crimson/oxblood-umber draped hood & capelet
      - Mat 1 (MI_Ashen_WroughtIron):    Contoured hammered blackened-iron faceplate nested cleanly inside cowl
      - Mat 2 (MI_Ashen_AgedBronze):     Thin aged-bronze brow/nose filigree + forged corner rivets
      - Mat 3 (MI_Ashen_Ember_Warm):     Narrow recessed gothic ember-glint eye slits
    """
    out_fbx = os.path.join(REPO_ROOT, item["output_fbx"])
    head_bvh, hb_min, hb_max = _load_head_bvh_and_bounds()
    comb_bvh, gamb_bvh, gamb_obj, gamb_tmp = _load_gambeson_ref(john_body)

    bm = bmesh.new()
    _build_medieval_hood_bmesh(bm, john_arm, comb_bvh, head_bvh, hb_min, hb_max, mat_idx=0, deep_brow=True)

    # Contoured full-wrap blackened-iron faceplate nested cleanly inside the pointed Gothic cowl
    f_cx = 0.0
    f_cy = hb_min.y - 0.010
    f_cz = 0.5 * (hb_min.z + hb_max.z) - 0.008
    half_w = 0.104
    half_h = 0.120
    nx_g, nz_g = 21, 21

    mask_grid = []
    for iz in range(nz_g):
        vz = -1.0 + 2.0 * iz / (nz_g - 1)
        row = []
        for ix in range(nx_g):
            vx = -1.0 + 2.0 * ix / (nx_g - 1)
            taper = 0.68 + 0.32 * _smoothstep(-1.0, 0.25, vz) - 0.14 * max(0.0, vz - 0.55)
            x = f_cx + vx * half_w * taper
            z = f_cz + vz * half_h * (1.0 - 0.12 * vx * vx)
            wrap_y = 0.095 * (vx * vx) + 0.024 * (vz * vz)
            ridge_y = -0.015 * max(0.0, 1.0 - abs(vx) * 2.6) * (1.0 - 0.30 * abs(vz))
            brow_ridge = -0.008 * math.exp(-(((vz - 0.26) / 0.14) ** 2))
            y = f_cy + wrap_y + ridge_y + brow_ridge
            row.append(bm.verts.new(Vector((x, y, z))))
        mask_grid.append(row)

    for iz in range(nz_g - 1):
        for ix in range(nx_g - 1):
            is_eye = (iz == 12) and (ix in (5, 6, 7, 12, 13, 14))
            f = bm.faces.new((mask_grid[iz][ix], mask_grid[iz][ix + 1], mask_grid[iz + 1][ix + 1], mask_grid[iz + 1][ix]))
            if is_eye:
                for v in f.verts:
                    v.co.y += 0.006
                f.material_index = 3
                f.smooth = False
            else:
                f.material_index = 1
                f.smooth = True

    def add_bronze_strip(p0, p1, half_thick=0.0032, depth=0.0038):
        mid = 0.5 * (p0 + p1)
        d = p1 - p0
        ln = d.length
        if ln < 1e-4:
            return
        res = bmesh.ops.create_cube(bm, size=1.0)
        q = Vector((0, 0, 1)).rotation_difference(d.normalized())
        m = Matrix.Translation(mid) @ q.to_matrix().to_4x4() @ Matrix.Diagonal((half_thick * 2.0, depth, ln, 1.0))
        bmesh.ops.transform(bm, matrix=m, verts=res["verts"])
        for f in {f for v in res["verts"] for f in v.link_faces}:
            f.material_index = 2
            f.smooth = False

    mid_col = nx_g // 2
    for iz in range(3, nz_g - 3):
        add_bronze_strip(mask_grid[iz][mid_col].co + Vector((0, -0.0025, 0)), mask_grid[iz + 1][mid_col].co + Vector((0, -0.0025, 0)))

    brow_row = 14
    for ix in range(3, nx_g - 4):
        add_bronze_strip(mask_grid[brow_row][ix].co + Vector((0, -0.0025, 0)), mask_grid[brow_row][ix + 1].co + Vector((0, -0.0025, 0)), half_thick=0.0028, depth=0.0035)

    for iz, ix in ((3, 4), (3, nx_g - 5), (10, 2), (10, nx_g - 3), (16, 4), (16, nx_g - 5)):
        rp = mask_grid[iz][ix].co + Vector((0, -0.0025, 0))
        res = bmesh.ops.create_uvsphere(bm, u_segments=8, v_segments=6, radius=0.0032)
        bmesh.ops.transform(bm, matrix=Matrix.Translation(rp), verts=res["verts"])
        for f in {f for v in res["verts"] for f in v.link_faces}:
            f.material_index = 2
            f.smooth = True

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(item["ue_asset_name"])
    bm.to_mesh(me)
    bm.free()
    obj = bpy.data.objects.new(item["ue_asset_name"], me)
    bpy.context.scene.collection.objects.link(obj)

    obj.data.materials.append(_make_preview_mat(
        "MI_Ashen_PyroHood_Cloth",
        (0.055, 0.022, 0.020, 1.0), 0.93, 0.0,
        tex_d=os.path.join(HEADWEAR_TEX_DIR, "T_Ashen_PyroHood_D.png"),
        tex_n=os.path.join(HEADWEAR_TEX_DIR, "T_Ashen_PyroHood_N.png"),
        tex_arm=os.path.join(HEADWEAR_TEX_DIR, "T_Ashen_PyroHood_ARM.png"),
    ))
    obj.data.materials.append(_make_preview_mat("MI_Ashen_WroughtIron", (0.07, 0.075, 0.085, 1.0), 0.46, 0.80))
    obj.data.materials.append(_make_preview_mat("MI_Ashen_AgedBronze", (0.24, 0.17, 0.09, 1.0), 0.42, 0.82))
    obj.data.materials.append(_make_preview_mat("MI_Ashen_Ember_Warm", (0.95, 0.35, 0.06, 1.0), 0.25, 0.0))

    # Enforce strict head clearance AND +36mm outer-cloak clearance over combined body + Gambeson shoulders!
    smooth_clearance_push(obj, head_bvh, 0.010, filter_fn=lambda wp: wp.z > 1.62, smooth_iters=2)
    smooth_clearance_push(obj, comb_bvh, 0.036, filter_fn=lambda wp: wp.z <= 1.59, smooth_iters=3)

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(58.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")
    if obj.data.uv_layers.active:
        for lp in obj.data.uv_layers.active.data:
            lp.uv *= 3.5

    mask_verts = set()
    for poly in obj.data.polygons:
        if poly.material_index in (1, 2, 3):
            mask_verts.update(poly.vertices)

    _assign_hood_weights_with_gambeson(obj, john_arm, gamb_bvh, gamb_obj, rigid_vert_indices=mask_verts)
    for o in gamb_tmp:
        bpy.data.objects.remove(o, do_unlink=True)
    bind_and_export_skm(obj, john_arm, out_fbx)
    return obj
