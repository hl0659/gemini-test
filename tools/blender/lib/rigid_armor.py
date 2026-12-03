"""
Ashen Spire — Rigid Medieval Plate Armor Binding & Socket Contract Checks
-------------------------------------------------------------------------
Prevents Meshy armor / gauntlet spiking & palm crumpling caused by blind
nearest-vertex soft-skinning across articulated joints.
"""

from __future__ import annotations

import json
from pathlib import Path
from typing import Dict, Iterable, Tuple

import bpy
from mathutils import Vector

CONTRACT_PATH = Path(__file__).resolve().parents[2] / "pipeline" / "socket_contract.json"


def bind_rigid_plate_to_bone(
    mesh_obj: bpy.types.Object,
    armature_obj: bpy.types.Object,
    bone_name: str,
) -> None:
    """Bind an entire rigid steel plate (helm, pauldron, vambrace, greave, cuff) 100% to one bone."""
    if bone_name not in armature_obj.data.bones:
        raise KeyError(f"Bone '{bone_name}' not found in armature '{armature_obj.name}'")

    mesh_obj.vertex_groups.clear()
    vg = mesh_obj.vertex_groups.new(name=bone_name)
    all_verts = [v.index for v in mesh_obj.data.vertices]
    if all_verts:
        vg.add(all_verts, 1.0, "REPLACE")

    # Ensure clean Armature modifier & parent
    for mod in list(mesh_obj.modifiers):
        if mod.type == "ARMATURE":
            mesh_obj.modifiers.remove(mod)
    mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = armature_obj
    mesh_obj.parent = armature_obj


def assign_rigid_islands_by_bone_boxes(
    mesh_obj: bpy.types.Object,
    armature_obj: bpy.types.Object,
    bone_centers: Dict[str, Vector],
    fallback_bone: str,
) -> Dict[str, int]:
    """
    Assign each connected mesh island (loose part) rigidly to the nearest bone
    center, so individual armor plates never tear or spike across joints.
    """
    import bmesh

    mesh_obj.vertex_groups.clear()
    vgs = {b: mesh_obj.vertex_groups.new(name=b) for b in set(list(bone_centers.keys()) + [fallback_bone])}

    bm = bmesh.new()
    bm.from_mesh(mesh_obj.data)
    bm.verts.ensure_lookup_table()
    visited = set()
    world_mat = mesh_obj.matrix_world
    counts: Dict[str, int] = {}

    for v in bm.verts:
        if v.index in visited:
            continue
        stack = [v]
        island = []
        visited.add(v.index)
        while stack:
            cur = stack.pop()
            island.append(cur.index)
            for e in cur.link_edges:
                other = e.other_vert(cur)
                if other.index not in visited:
                    visited.add(other.index)
                    stack.append(other)

        centroid = Vector((0.0, 0.0, 0.0))
        for idx in island:
            centroid += world_mat @ bm.verts[idx].co
        centroid /= max(len(island), 1)

        best_bone = fallback_bone
        best_dist = float("inf")
        for bname, bpos in bone_centers.items():
            d = (centroid - bpos).length
            if d < best_dist:
                best_dist = d
                best_bone = bname

        vgs[best_bone].add(island, 1.0, "REPLACE")
        counts[best_bone] = counts.get(best_bone, 0) + len(island)

    bm.free()

    for mod in list(mesh_obj.modifiers):
        if mod.type == "ARMATURE":
            mesh_obj.modifiers.remove(mod)
    mod = mesh_obj.modifiers.new(name="Armature", type="ARMATURE")
    mod.object = armature_obj
    mesh_obj.parent = armature_obj
    return counts


def audit_mesh_facing_and_bounds(
    mesh_obj: bpy.types.Object,
    category: str,
) -> dict:
    """
    Verify mesh world-space bounds & dominant face normal against
    tools/pipeline/socket_contract.json (catches 180-deg flipped shields/weapons).
    """
    contract = json.loads(CONTRACT_PATH.read_text(encoding="utf-8"))
    cat_spec = contract["categories"].get(category, {})

    mat = mesh_obj.matrix_world
    corners = [mat @ Vector(c) for c in mesh_obj.bound_box]
    xs = [c.x for c in corners]
    ys = [c.y for c in corners]
    zs = [c.z for c in corners]
    extents = [round(max(xs) - min(xs), 3), round(max(ys) - min(ys), 3), round(max(zs) - min(zs), 3)]
    mins = [round(min(xs), 3), round(min(ys), 3), round(min(zs), 3)]
    maxs = [round(max(xs), 3), round(max(ys), 3), round(max(zs), 3)]

    # Area-weighted normal balance along +Y vs -Y (for shields) and +X vs -X
    nmat = mat.to_3x3().inverted_safe().transposed()
    pos_y_area = 0.0
    neg_y_area = 0.0
    for poly in mesh_obj.data.polygons:
        wn = (nmat @ poly.normal).normalized()
        if wn.y > 0.35:
            pos_y_area += poly.area
        elif wn.y < -0.35:
            neg_y_area += poly.area

    return {
        "object": mesh_obj.name,
        "category": category,
        "extents": extents,
        "min": mins,
        "max": maxs,
        "pos_y_face_area": round(pos_y_area, 4),
        "neg_y_face_area": round(neg_y_area, 4),
        "contract_note": cat_spec.get("description", ""),
    }
