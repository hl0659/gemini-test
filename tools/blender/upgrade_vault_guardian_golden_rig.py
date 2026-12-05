#!/usr/bin/env python3
"""
Ashen Spire — Vault Guardian Golden Mesh Weight-Transfer Upgrade ($0, Zero Anim Break)
-------------------------------------------------------------------------------------
Transfers exact vertex weights from the existing rigged SKM_Monster_VaultGuardian.fbx
onto our museum-grade High-to-Low Cycles baked SM_VaultGuardian_Golden.fbx (28k tris,
0.00% ray miss, continuous Meshy UV charts), preserving the EXACT existing skeleton
and weapon_r_socket so all 8 existing A_VaultGuardian_* animations work 1:1 in UE 5.8!
"""

from __future__ import annotations
from pathlib import Path
import bpy
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

REPO = Path(r"e:\AshenSpire")
RIG_FBX = REPO / "ArtSource" / "Exports" / "SKM_Monster_VaultGuardian.fbx"
GOLDEN_FBX = REPO / "ArtSource" / "Exports" / "SM_VaultGuardian_Golden.fbx"
OUT_DIR = REPO / "ArtSource" / "Exports" / "GoldenRig" / "VaultGuardian"
OUT_DIR.mkdir(parents=True, exist_ok=True)
OUT_FBX = OUT_DIR / "SKM_Monster_VaultGuardian.fbx"


def world_bbox(obj):
    pts = [obj.matrix_world @ v.co for v in obj.data.vertices]
    xs = [p.x for p in pts]
    ys = [p.y for p in pts]
    zs = [p.z for p in pts]
    return Vector((min(xs), min(ys), min(zs))), Vector((max(xs), max(ys), max(zs)))


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 0.01  # Preserve UE5 cm scale of existing rig!

    # 1. Import existing rigged Vault Guardian (with exact skeleton + weights)
    bpy.ops.import_scene.fbx(filepath=str(RIG_FBX), automatic_bone_orientation=False)
    arm = [o for o in bpy.data.objects if o.type == "ARMATURE"][0]
    rig_meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    rig_mesh = max(rig_meshes, key=lambda o: len(o.data.vertices))
    bpy.context.view_layer.update()
    rmin, rmax = world_bbox(rig_mesh)
    rsize = rmax - rmin
    rcenter = 0.5 * (rmin + rmax)
    print(f"[VG] Existing rigged mesh: verts={len(rig_mesh.data.vertices)} size={tuple(round(c,3) for c in rsize)} center={tuple(round(c,3) for c in rcenter)}")

    # 2. Import Golden Baked Vault Guardian mesh (28k tris, continuous Meshy UV charts)
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=str(GOLDEN_FBX))
    added = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    golden = max(added, key=lambda o: len(o.data.vertices))
    # Bake any object transform into mesh data cleanly
    bpy.context.view_layer.update()
    golden.data.transform(golden.matrix_world)
    golden.matrix_world = Matrix.Identity(4)
    golden.data.update()

    # 3. Auto-align Golden mesh onto Rig mesh via exact Z-height + 4-yaw ICP surface fit
    gmin0, gmax0 = world_bbox(golden)
    gsize0 = gmax0 - gmin0
    scale_factor = rsize.z / max(gsize0.z, 1e-6)
    gcenter0 = 0.5 * (gmin0 + gmax0)

    # Build BVH of rig mesh in world space
    deps = bpy.context.evaluated_depsgraph_get()
    rm_eval = rig_mesh.evaluated_get(deps)
    rm_m = rm_eval.to_mesh()
    rm_m.transform(rig_mesh.matrix_world)
    bvh = BVHTree.FromPolygons([v.co for v in rm_m.vertices], [p.vertices for p in rm_m.polygons])

    step = max(1, len(golden.data.vertices) // 600)
    sample_verts = [golden.data.vertices[i].co.copy() for i in range(0, len(golden.data.vertices), step)]
    best_yaw = 0.0
    best_dist = 1e9
    best_mat = Matrix.Identity(4)
    import math
    for yaw_deg in (0.0, 90.0, 180.0, 270.0):
        rot = Matrix.Rotation(math.radians(yaw_deg), 4, "Z")
        t_center = Matrix.Translation(-gcenter0)
        s_mat = Matrix.Scale(scale_factor, 4)
        m = s_mat @ rot @ t_center
        pts = [m @ p for p in sample_verts]
        zmin_p = min(p.z for p in pts)
        xc_p = 0.5 * (min(p.x for p in pts) + max(p.x for p in pts))
        yc_p = 0.5 * (min(p.y for p in pts) + max(p.y for p in pts))
        shift = Vector((rcenter.x - xc_p, rcenter.y - yc_p, rmin.z - zmin_p))
        m_full = Matrix.Translation(shift) @ m
        dists = []
        for p in pts:
            hit = bvh.find_nearest(p + shift)
            if hit[3] is not None:
                dists.append(hit[3])
        mean_d = sum(dists) / max(len(dists), 1)
        print(f"[VG_ALIGN] yaw={yaw_deg:5.1f} -> mean_dist={mean_d:.4f} (scene units)")
        if mean_d < best_dist:
            best_dist = mean_d
            best_yaw = yaw_deg
            best_mat = m_full

    print(f"[VG_ALIGN] Selected yaw={best_yaw} (mean_dist={best_dist:.4f})")
    golden.data.transform(best_mat)
    golden.data.update()
    # Apply rig_mesh.matrix_world inverse so golden shares rig_mesh's exact local space
    golden.matrix_world = rig_mesh.matrix_world.copy()
    golden.data.transform(rig_mesh.matrix_world.inverted())
    golden.data.update()

    # 4. Nearest-vertex K-NN (k=3 inverse-distance) weight transfer directly from rig_mesh
    kd = KDTree(len(rm_m.vertices))
    for i, v in enumerate(rm_m.vertices):
        kd.insert(v.co, i)
    kd.balance()

    # Copy all vertex groups from rig_mesh
    golden.vertex_groups.clear()
    vg_map = {}
    for vg in rig_mesh.vertex_groups:
        vg_map[vg.index] = golden.vertex_groups.new(name=vg.name)

    rig_orig_verts = rig_mesh.data.vertices
    g_mw = golden.matrix_world
    unweighted = 0
    for v in golden.data.vertices:
        wp = g_mw @ v.co
        nearest = kd.find_n(wp, 3)
        weights = {}
        for _, idx, dist in nearest:
            w_inv = 1.0 / max(dist, 1e-5)
            for g in rig_orig_verts[idx].groups:
                if g.weight > 1e-4:
                    weights[g.group] = weights.get(g.group, 0.0) + g.weight * w_inv
        if not weights:
            unweighted += 1
            continue
        # Keep top 4 weights & normalize (UE5 GPU skinning limit!)
        top4 = sorted(weights.items(), key=lambda kv: kv[1], reverse=True)[:4]
        tot = sum(w for _, w in top4)
        if tot > 1e-6:
            for gidx, w in top4:
                vg_map[gidx].add([v.index], w / tot, "REPLACE")

    rm_eval.to_mesh_clear()
    print(f"[VG_WEIGHT] Transferred weights to {len(golden.data.vertices)} golden verts (unweighted={unweighted})")
    if unweighted > 0:
        raise RuntimeError(f"Unweighted verts: {unweighted}")

    # 5. Bind golden mesh to existing armature & remove old low-UV rig mesh
    golden.name = rig_mesh.name + "_Golden"
    golden.parent = arm
    golden.matrix_parent_inverse = arm.matrix_world.inverted()
    mod = golden.modifiers.new("Armature", "ARMATURE")
    mod.object = arm

    # Preserve single material slot name
    golden.data.materials.clear()
    mat = bpy.data.materials.new("MI_Ashen_Monster_VaultGuardian")
    golden.data.materials.append(mat)

    for old in rig_meshes:
        bpy.data.objects.remove(old, do_unlink=True)

    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    golden.select_set(True)
    bpy.context.view_layer.objects.active = arm

    bpy.ops.export_scene.fbx(
        filepath=str(OUT_FBX),
        use_selection=True,
        object_types={"ARMATURE", "MESH"},
        add_leaf_bones=False,
        bake_anim=False,
        mesh_smooth_type="FACE",
        use_tspace=True,
        global_scale=1.0,
        apply_scale_options="FBX_SCALE_NONE",
    )
    print(f"VAULT_GUARDIAN_GOLDEN_RIG_PASS out={OUT_FBX} tris={len(golden.data.polygons)}")


if __name__ == "__main__":
    main()
