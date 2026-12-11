#!/usr/bin/env python3
"""
Ashen Spire — Plane-Cut Dismemberment Stumps & Severed Gibs for Highland Troll (Blender 5.2)
--------------------------------------------------------------------------------------------
Reads `Config/Gore/HighlandTroll.json` and `ArtSource/Exports/HighlandTroll/HighlandTroll_MasterRig.blend`
(exact 1:1 cm 54-bone UE5 rig) and authors all 9 dismemberable zones:
  1. `SM_HighlandTroll_Stump_<Zone>.fbx` — Organic beveled meat stump + protruding bone stub.
  2. Rigid end-piece gibs (`Head`, `LowerArmL/R`, `CalfL/R`):
     `SM_HighlandTroll_Gib_<Zone>.fbx` — Plane-cut real Troll geometry capped with wet flesh + bone + `UCX_`.
  3. Articulated multi-segment gibs (`UpperArmL/R`, `ThighL/R`):
     `SKM_HighlandTroll_Gib_<Zone>.fbx` — Plane-cut skinned Troll geometry matching `SK_Ashen_HighlandTroll`.
  4. `ArtSource/Exports/HighlandTroll/Gore/highland_troll_gore_manifest.json`.
  5. `ArtSource/QA/HighlandTroll_Gore_Parts_QA.png`.
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
from mathutils import Matrix, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.abspath(os.path.join(_TOOLS_BLENDER, "..", ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)

from lib.ue5_fbx_export import enforce_ue5_scene_units_and_fps, export_skeletal_mesh_fbx, export_static_mesh_fbx

REPO_ROOT = Path(_REPO)
GORE_CONFIG_PATH = REPO_ROOT / "Config" / "Gore" / "HighlandTroll.json"
MASTER_RIG_BLEND = REPO_ROOT / "ArtSource" / "Exports" / "HighlandTroll" / "HighlandTroll_MasterRig.blend"
OUT_DIR = REPO_ROOT / "ArtSource" / "Exports" / "HighlandTroll" / "Gore"
QA_DIR = REPO_ROOT / "ArtSource" / "QA"


def make_gore_flesh_mat() -> bpy.types.Material:
    mat = bpy.data.materials.get("MI_Ashen_GoreFlesh")
    if mat:
        return mat
    mat = bpy.data.materials.new("MI_Ashen_GoreFlesh")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.14, 0.012, 0.010, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.22
    bsdf.inputs["Metallic"].default_value = 0.0
    return mat


def make_bone_marrow_mat() -> bpy.types.Material:
    mat = bpy.data.materials.get("MI_Ashen_GoreBone")
    if mat:
        return mat
    mat = bpy.data.materials.new("MI_Ashen_GoreBone")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.62, 0.52, 0.40, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.42
    bsdf.inputs["Metallic"].default_value = 0.0
    return mat


def get_descendant_bones(arm_data: bpy.types.Armature, root_bone: str) -> set[str]:
    result = {root_bone}
    added = True
    while added:
        added = False
        for b in arm_data.bones:
            if b.name not in result and b.parent and b.parent.name in result:
                result.add(b.name)
                added = True
    return result


def build_basis_from_normal(n: Vector) -> Matrix:
    z = n.normalized()
    ref = Vector((0.0, 0.0, 1.0)) if abs(z.z) < 0.9 else Vector((1.0, 0.0, 0.0))
    x = ref.cross(z).normalized()
    y = z.cross(x).normalized()
    return Matrix((
        (x.x, y.x, z.x),
        (x.y, y.y, z.y),
        (x.z, y.z, z.z),
    ))


def add_flesh_cap_and_bone_stub(bm: bmesh.types.BMesh, center: Vector, normal: Vector, radius_cm: float,
                                flesh_mat_idx: int, bone_mat_idx: int, stub_len_cm: float = 1.6,
                                add_skin_collar: bool = False, skin_mat_idx: int = 0):
    rot3 = build_basis_from_normal(normal)
    n_seg = 16

    def to_w(lx: float, ly: float, lz: float) -> Vector:
        return center + rot3 @ Vector((lx, ly, lz))

    if add_skin_collar:
        r_back = radius_cm * 0.92
        r_rim = radius_cm * 1.02
        r_in = radius_cm * 0.86
        ring_back, ring_rim, ring_in = [], [], []
        for i in range(n_seg):
            a = 2.0 * math.pi * i / n_seg
            wobble = 1.0 + 0.07 * math.sin(3.0 * a + 0.5) + 0.04 * math.cos(5.0 * a)
            ca, sa = math.cos(a), math.sin(a)
            ring_back.append(bm.verts.new(to_w(ca * r_back * wobble, sa * r_back * wobble, -2.6)))
            ring_rim.append(bm.verts.new(to_w(ca * r_rim * wobble, sa * r_rim * wobble, 0.10)))
            ring_in.append(bm.verts.new(to_w(ca * r_in * wobble, sa * r_in * wobble, 0.40)))
        for i in range(n_seg):
            j = (i + 1) % n_seg
            bm.faces.new((ring_back[i], ring_back[j], ring_rim[j], ring_rim[i])).material_index = skin_mat_idx
            bm.faces.new((ring_rim[i], ring_rim[j], ring_in[j], ring_in[i])).material_index = flesh_mat_idx
        c_flesh = bm.verts.new(to_w(0.0, 0.0, -0.25))
        for i in range(n_seg):
            j = (i + 1) % n_seg
            bm.faces.new((ring_in[i], ring_in[j], c_flesh)).material_index = flesh_mat_idx
    else:
        r_rim = radius_cm * 0.94
        ring = []
        for i in range(n_seg):
            a = 2.0 * math.pi * i / n_seg
            wobble = 1.0 + 0.06 * math.sin(3.0 * a)
            ring.append(bm.verts.new(to_w(math.cos(a) * r_rim * wobble, math.sin(a) * r_rim * wobble, 0.04)))
        c_flesh = bm.verts.new(to_w(0.0, 0.0, -0.30))
        for i in range(n_seg):
            j = (i + 1) % n_seg
            bm.faces.new((ring[i], ring[j], c_flesh)).material_index = flesh_mat_idx

    r_bone = max(1.4, radius_cm * 0.30)
    b_seg = 10
    b_bot, b_top = [], []
    for i in range(b_seg):
        a = 2.0 * math.pi * i / b_seg
        slant = 0.40 * math.sin(a)
        ca, sa = math.cos(a), math.sin(a)
        b_bot.append(bm.verts.new(to_w(ca * r_bone, sa * r_bone, -0.25)))
        b_top.append(bm.verts.new(to_w(ca * r_bone * 0.92, sa * r_bone * 0.92, stub_len_cm + slant)))
    c_bone = bm.verts.new(to_w(0.0, 0.0, stub_len_cm - 0.20))
    for i in range(b_seg):
        j = (i + 1) % b_seg
        bm.faces.new((b_bot[i], b_bot[j], b_top[j], b_top[i])).material_index = bone_mat_idx
        bm.faces.new((b_top[i], b_top[j], c_bone)).material_index = bone_mat_idx


def make_convex_ucx(src_obj: bpy.types.Object, name: str) -> bpy.types.Object:
    ubm = bmesh.new()
    ubm.from_mesh(src_obj.data)
    bmesh.ops.convex_hull(ubm, input=ubm.verts)
    bmesh.ops.triangulate(ubm, faces=ubm.faces)
    ume = bpy.data.meshes.new(name)
    ubm.to_mesh(ume)
    ubm.free()
    ucx = bpy.data.objects.new(name, ume)
    bpy.context.scene.collection.objects.link(ucx)
    return ucx


def blender_to_ue_vec_cm(v: Vector) -> list[float]:
    return [round(float(v.x), 3), round(float(-v.y), 3), round(float(v.z), 3)]


def build_stump_cap_fbx(zone_id: str, radius_cm: float, skin_mat, flesh_mat, bone_mat) -> Path:
    bm = bmesh.new()
    add_flesh_cap_and_bone_stub(
        bm,
        center=Vector((0.0, 0.0, 0.0)),
        normal=Vector((0.0, 0.0, 1.0)),
        radius_cm=radius_cm,
        flesh_mat_idx=1,
        bone_mat_idx=2,
        stub_len_cm=1.55,
        add_skin_collar=True,
        skin_mat_idx=0,
    )
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    me = bpy.data.meshes.new(f"SM_HighlandTroll_Stump_{zone_id}")
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new(f"SM_HighlandTroll_Stump_{zone_id}", me)
    bpy.context.scene.collection.objects.link(obj)
    obj.data.materials.append(skin_mat)
    obj.data.materials.append(flesh_mat)
    obj.data.materials.append(bone_mat)

    out_fbx = export_static_mesh_fbx(OUT_DIR / f"SM_HighlandTroll_Stump_{zone_id}.fbx", [obj])
    bpy.data.objects.remove(obj, do_unlink=True)
    return out_fbx


def build_gib_fbx(troll_src: bpy.types.Object, arm_obj: bpy.types.Object, zone: dict,
                  skin_mat, flesh_mat, bone_mat) -> tuple[Path, Vector, Vector, float]:
    zone_id = zone["zone_id"]
    hide_bone = zone["hide_bone"]
    gib_type = zone["gib_type"]
    frac = float(zone["cut_along_bone_frac"])
    radius_cm = float(zone["radius_cm"])

    b = arm_obj.data.bones[hide_bone]
    b_head = arm_obj.matrix_world @ b.head_local
    b_tail = arm_obj.matrix_world @ b.tail_local
    bone_dir = (b_tail - b_head).normalized()
    cut_co = b_head.lerp(b_tail, frac)

    subtree_bones = get_descendant_bones(arm_obj.data, hide_bone)
    parent_name = b.parent.name if b.parent else ""
    vg_names = {vg.index: vg.name for vg in troll_src.vertex_groups}

    gib_obj = troll_src.copy()
    gib_obj.data = troll_src.data.copy()
    gib_obj.name = f"{'SKM' if gib_type == 'SkeletalMesh' else 'SM'}_HighlandTroll_Gib_{zone_id}"
    bpy.context.scene.collection.objects.link(gib_obj)

    gib_obj.data.materials.clear()
    gib_obj.data.materials.append(skin_mat)
    gib_obj.data.materials.append(flesh_mat)
    gib_obj.data.materials.append(bone_mat)

    keep_v_indices = set()
    for v in gib_obj.data.vertices:
        sub_w = sum(g.weight for g in v.groups if vg_names.get(g.group, "") in subtree_bones)
        if sub_w >= 0.45:
            keep_v_indices.add(v.index)
        elif (v.co - cut_co).length < radius_cm * 1.75:
            par_w = sum(g.weight for g in v.groups if vg_names.get(g.group, "") == parent_name)
            if par_w >= 0.30 and (v.co - cut_co).dot(bone_dir) > -radius_cm * 0.45:
                keep_v_indices.add(v.index)

    bm = bmesh.new()
    bm.from_mesh(gib_obj.data)
    bm.verts.ensure_lookup_table()
    bm.faces.ensure_lookup_table()

    del_faces = [f for f in bm.faces if not all(v.index in keep_v_indices for v in f.verts)]
    bmesh.ops.delete(bm, geom=del_faces, context="FACES")

    geom_all = list(bm.verts) + list(bm.edges) + list(bm.faces)
    bmesh.ops.bisect_plane(
        bm,
        geom=geom_all,
        dist=0.05,
        plane_co=cut_co,
        plane_no=bone_dir,
        use_snap_center=False,
        clear_inner=True,
        clear_outer=False,
    )

    visited = set()
    islands = []
    for f in bm.faces:
        if f in visited:
            continue
        comp = []
        stack = [f]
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
    if len(islands) > 1:
        islands.sort(key=len, reverse=True)
        stray_faces = [f for isl in islands[1:] for f in isl]
        bmesh.ops.delete(bm, geom=stray_faces, context="FACES")
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context="VERTS")

    cut_edges = [e for e in bm.edges if e.is_boundary]
    cut_verts = list({v for e in cut_edges for v in e.verts})
    if cut_verts:
        measured_center = sum((v.co for v in cut_verts), Vector((0.0, 0.0, 0.0))) / float(len(cut_verts))
        measured_r = sum(((v.co - measured_center).length for v in cut_verts)) / float(len(cut_verts))
        cap_radius = max(4.0, min(radius_cm * 1.20, measured_r * 1.02))
    else:
        measured_center = cut_co
        cap_radius = radius_cm

    pre_vert_count = len(bm.verts)
    if cut_edges:
        fill_res = bmesh.ops.triangle_fill(bm, edges=cut_edges, use_beauty=True, use_dissolve=False)
        for g in fill_res.get("geom", []):
            if isinstance(g, bmesh.types.BMFace):
                g.material_index = 1

    add_flesh_cap_and_bone_stub(
        bm,
        center=measured_center,
        normal=-bone_dir,
        radius_cm=cap_radius * 0.72,
        flesh_mat_idx=1,
        bone_mat_idx=2,
        stub_len_cm=1.45,
        add_skin_collar=False,
    )

    bm.verts.ensure_lookup_table()
    dvert_layer = bm.verts.layers.deform.verify()
    hide_vg = gib_obj.vertex_groups.get(hide_bone)
    if hide_vg is not None:
        hide_gid = hide_vg.index
        for idx in range(pre_vert_count, len(bm.verts)):
            bm.verts[idx][dvert_layer][hide_gid] = 1.0

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(gib_obj.data)
    bm.free()

    if len(gib_obj.data.polygons) < 16:
        raise RuntimeError(f"TROLL_GORE_CUT_FAIL {zone_id}: too few polygons ({len(gib_obj.data.polygons)})")

    if gib_type == "SkeletalMesh":
        gib_obj.parent = arm_obj
        for mod in list(gib_obj.modifiers):
            if mod.type == "ARMATURE":
                mod.object = arm_obj
        out_fbx = export_skeletal_mesh_fbx(
            OUT_DIR / f"SKM_HighlandTroll_Gib_{zone_id}.fbx",
            arm_obj,
            [gib_obj],
            fps=60,
            bake_anim=False,
            bake_all_actions=False,
        )
    else:
        gib_obj.parent = None
        for mod in list(gib_obj.modifiers):
            gib_obj.modifiers.remove(mod)
        rot3 = build_basis_from_normal(bone_dir)
        inv_rot3 = rot3.transposed()
        for v in gib_obj.data.vertices:
            v.co = inv_rot3 @ (v.co - measured_center)
        gib_obj.data.update()
        ucx = make_convex_ucx(gib_obj, f"UCX_SM_HighlandTroll_Gib_{zone_id}_01")
        out_fbx = export_static_mesh_fbx(OUT_DIR / f"SM_HighlandTroll_Gib_{zone_id}.fbx", [gib_obj, ucx])
        bpy.data.objects.remove(ucx, do_unlink=True)

    bpy.data.objects.remove(gib_obj, do_unlink=True)
    return out_fbx, measured_center, bone_dir, cap_radius


def main():
    if not MASTER_RIG_BLEND.exists():
        raise RuntimeError(f"Missing master Troll rig blend: {MASTER_RIG_BLEND}")
    if not GORE_CONFIG_PATH.exists():
        raise RuntimeError(f"Missing Gore config: {GORE_CONFIG_PATH}")

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    cfg = json.loads(GORE_CONFIG_PATH.read_text(encoding="utf-8"))

    bpy.ops.wm.open_mainfile(filepath=str(MASTER_RIG_BLEND))
    enforce_ue5_scene_units_and_fps(60)

    arm_obj = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    troll_src = bpy.data.objects.get("SKM_Monster_HighlandTroll")
    if not arm_obj or not troll_src:
        raise RuntimeError(f"Missing Armature or SKM_Monster_HighlandTroll in {MASTER_RIG_BLEND}")

    skin_mat = troll_src.data.materials[0]
    flesh_mat = make_gore_flesh_mat()
    bone_mat = make_bone_marrow_mat()

    manifest = {"zones": {}}
    for zone in cfg["zones"]:
        zid = zone["zone_id"]
        gib_fbx, cut_center_bl, cut_normal_bl, cap_r = build_gib_fbx(troll_src, arm_obj, zone, skin_mat, flesh_mat, bone_mat)
        stump_fbx = build_stump_cap_fbx(zid, cap_r, skin_mat, flesh_mat, bone_mat)
        manifest["zones"][zid] = {
            "hide_bone": zone["hide_bone"],
            "parent_bone": zone["parent_bone"],
            "gib_type": zone["gib_type"],
            "stump_fbx": str(stump_fbx.relative_to(REPO_ROOT)).replace("\\", "/"),
            "gib_fbx": str(gib_fbx.relative_to(REPO_ROOT)).replace("\\", "/"),
            "cut_center_ue_cm": blender_to_ue_vec_cm(cut_center_bl),
            "cut_normal_ue": blender_to_ue_vec_cm(cut_normal_bl),
            "cap_radius_cm": round(float(cap_r), 2),
        }
        print(f"[TROLL_GORE_BUILD] {zid:10s} type={zone['gib_type']:12s} cap_r={cap_r:.2f}cm cut_ue={manifest['zones'][zid]['cut_center_ue_cm']}")

    manifest_path = OUT_DIR / "highland_troll_gore_manifest.json"
    manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    # Quick Cycles QA turntable render of severed Head, Stump_Head, LowerArmR, CalfR, UpperArmR
    bpy.ops.wm.read_factory_settings(use_empty=True)
    enforce_ue5_scene_units_and_fps(60)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 1280
    scene.render.resolution_y = 640

    world = bpy.data.worlds.new("W")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.14, 0.16, 0.19, 1.0)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.85

    show_items = [
        (OUT_DIR / "SM_HighlandTroll_Gib_Head.fbx",     Vector((-115.0, 0.0, 24.0)),  (math.radians(-60), 0.0, math.radians(25))),
        (OUT_DIR / "SM_HighlandTroll_Stump_Head.fbx",   Vector((-55.0,  0.0, 18.0)),  (math.radians(55),  0.0, 0.0)),
        (OUT_DIR / "SM_HighlandTroll_Gib_LowerArmR.fbx",Vector((-5.0,   0.0, 24.0)),  (math.radians(-65), 0.0, math.radians(20))),
        (OUT_DIR / "SM_HighlandTroll_Gib_CalfR.fbx",    Vector((52.0,   0.0, 20.0)),  (math.radians(-70), 0.0, math.radians(-20))),
        (OUT_DIR / "SKM_HighlandTroll_Gib_UpperArmR.fbx",Vector((115.0, 0.0, -135.0)), (0.0, 0.0, 0.0)),
    ]
    for fbx_p, loc, rot in show_items:
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=str(fbx_p))
        for o in [x for x in bpy.data.objects if x not in before]:
            if o.name.startswith("UCX_"):
                bpy.data.objects.remove(o, do_unlink=True)
                continue
            if o.parent is None:
                o.location = loc
                o.rotation_euler = rot

    center = Vector((0.0, 0.0, 26.0))
    for name, loc, energy in [
        ("Key", Vector((140.0, -320.0, 210.0)), 1200000.0),
        ("Fill", Vector((-200.0, -220.0, 140.0)), 480000.0),
    ]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 110.0
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (center - loc).to_track_quat("-Z", "Y").to_euler()

    cd = bpy.data.cameras.new("C")
    cd.lens = 50.0
    cd.clip_start = 1.0
    cd.clip_end = 10000.0
    cam = bpy.data.objects.new("C", cd)
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.location = Vector((0.0, -300.0, 82.0))
    cam.rotation_euler = (Vector((0.0, 0.0, 26.0)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    qa_img = QA_DIR / "HighlandTroll_Gore_Parts_QA.png"
    scene.render.filepath = str(qa_img)
    bpy.ops.render.render(write_still=True)

    print(f"TROLL_GORE_PARTS_OK zones={len(manifest['zones'])} manifest={manifest_path.name} qa={qa_img.name}")


if __name__ == "__main__":
    main()
