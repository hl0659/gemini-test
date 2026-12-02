"""
Ashen Spire — BMesh Geometry, Chisel Perturbation, Collision & GLB Export Utilities
"""

import math
import os
import random
import bpy
import bmesh
from mathutils import Vector


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def add_box(bm, cx, cy, cz, sx, sy, sz, mat_idx=0, rot_y=0.0, rot_z=0.0, jitter=0.0, rng=None):
    """Creates an oriented box in bmesh with optional organic stone-chisel vertex jitter."""
    res = bmesh.ops.create_cube(bm, size=1.0)
    verts = res["verts"]
    cy_cos, cy_sin = math.cos(rot_y), math.sin(rot_y)
    cz_cos, cz_sin = math.cos(rot_z), math.sin(rot_z)

    for v in verts:
        lx = v.co.x * sx
        ly = v.co.y * sy
        lz = v.co.z * sz
        if jitter > 0.0 and rng is not None:
            lx += rng.uniform(-jitter, jitter)
            ly += rng.uniform(-jitter, jitter)
            lz += rng.uniform(-jitter * 0.6, jitter * 0.6)

        # Rotate Y then Z
        rx = lx * cy_cos - lz * cy_sin
        rz = lx * cy_sin + lz * cy_cos
        fx = rx * cz_cos - ly * cz_sin
        fy = rx * cz_sin + ly * cz_cos
        v.co = Vector((fx + cx, fy + cy, rz + cz))

    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx
    return verts


def add_cylinder(bm, cx, cy, cz, r1, r2, depth, segments=12, mat_idx=0, rot_x=0.0, rot_y=0.0):
    res = bmesh.ops.create_cone(
        bm, cap_ends=True, cap_tris=False, segments=segments, radius1=r1, radius2=r2, depth=depth
    )
    verts = res["verts"]
    cx_cos, cx_sin = math.cos(rot_x), math.sin(rot_x)
    cy_cos, cy_sin = math.cos(rot_y), math.sin(rot_y)

    for v in verts:
        x, y, z = v.co.x, v.co.y, v.co.z
        # Rotate X
        y1 = y * cx_cos - z * cx_sin
        z1 = y * cx_sin + z * cx_cos
        # Rotate Y
        x2 = x * cy_cos + z1 * cy_sin
        z2 = -x * cy_sin + z1 * cy_cos
        v.co = Vector((x2 + cx, y1 + cy, z2 + cz))

    for f in bm.faces:
        if all(v in verts for v in f.verts):
            f.material_index = mat_idx
    return verts


def finalize_mesh_object(name: str, bm: bmesh.types.BMesh, materials: list, bevel_width=0.014, bevel_segments=2, uv_margin=0.012):
    mesh = bpy.data.meshes.new(f"{name}Mesh")
    bm.to_mesh(mesh)
    bm.free()

    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    for m in materials:
        obj.data.materials.append(m)

    bpy.context.view_layer.objects.active = obj
    if bevel_width > 0.0:
        bev = obj.modifiers.new(name="Bevel", type="BEVEL")
        bev.width = bevel_width
        bev.segments = bevel_segments
        bev.limit_method = "ANGLE"
        bev.angle_limit = math.radians(32.0)
        bpy.ops.object.modifier_apply(modifier=bev.name)

    for poly in obj.data.polygons:
        poly.use_smooth = True

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=uv_margin)
    bpy.ops.object.mode_set(mode="OBJECT")
    return obj


def attach_box_collision(parent_obj, boxes: list[tuple[float, float, float, float, float, float]]):
    """Attaches simplified Godot -colonly collision hull hidden from Cycles renders."""
    bm = bmesh.new()
    for cx, cy, cz, sx, sy, sz in boxes:
        add_box(bm, cx, cy, cz, sx, sy, sz)
    col_mesh = bpy.data.meshes.new(f"{parent_obj.name}Col")
    bm.to_mesh(col_mesh)
    bm.free()

    col_obj = bpy.data.objects.new(f"{parent_obj.name}-colonly", col_mesh)
    bpy.context.collection.objects.link(col_obj)
    col_obj.parent = parent_obj
    col_obj.hide_render = True
    col_obj.display_type = "WIRE"
    return col_obj


def export_glb(root_obj, out_path: str):
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")

    def select_tree(o):
        o.select_set(True)
        for c in o.children:
            select_tree(c)

    select_tree(root_obj)
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_materials="EXPORT",
        export_apply=True,
    )
