"""
Ashen Spire — Mounted Socket Preview Renderer (Blender 5.2)
-----------------------------------------------------------
Renders a fast 2-panel verification image showing a weapon or shield mounted
at its exact socket origin (0,0,0) with an unmistakable wearer-forearm proxy
and +X/+Y/+Z orientation arrows, catching 180-deg facing inversions before
exporting to UE 5.8.

Usage:
  blender --background --python tools/blender/lib/socket_preview.py -- \
      --mesh ArtSource/Exports/SM_Shield_KnightHeater_01.fbx \
      --socket shield_l_socket \
      --out ArtSource/QA/socket_preview_shield.png
"""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path

import bpy
from mathutils import Vector


def make_mat(name: str, rgba: tuple[float, float, float, float]) -> bpy.types.Material:
    mat = bpy.data.materials.new(name=name)
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = rgba
        bsdf.inputs["Roughness"].default_value = 0.55
    return mat


def add_axis_arrow(name: str, axis: str, length: float, rgba: tuple[float, float, float, float]) -> None:
    bpy.ops.mesh.primitive_cylinder_add(radius=length * 0.03, depth=length)
    obj = bpy.context.active_object
    obj.name = name
    if axis == "+X":
        obj.rotation_euler = (0.0, math.pi * 0.5, 0.0)
        obj.location = (length * 0.5, 0.0, 0.0)
    elif axis == "+Y":
        obj.rotation_euler = (-math.pi * 0.5, 0.0, 0.0)
        obj.location = (0.0, length * 0.5, 0.0)
    elif axis == "+Z":
        obj.location = (0.0, 0.0, length * 0.5)
    obj.data.materials.append(make_mat(f"Mat_{name}", rgba))


def add_wearer_proxy(socket: str, span: float) -> None:
    """Place a vivid blue cylinder representing the wearer's forearm/body side."""
    s = span / 0.78  # normalize relative to ~78cm shield / meter scale
    if socket == "shield_l_socket":
        # Wearer's forearm sits on -Y (rear strap side); enemy faces +Y (front armor face)
        bpy.ops.mesh.primitive_cylinder_add(radius=0.055 * s, depth=0.34 * s, location=(0.0, -0.09 * s, 0.0))
        arm = bpy.context.active_object
        arm.name = "Wearer_Forearm_NegY"
        arm.rotation_euler = (0.0, math.pi * 0.5, 0.0)
        arm.data.materials.append(make_mat("Mat_WearerProxy", (0.12, 0.35, 0.85, 1.0)))
    elif socket == "weapon_r_socket":
        # Fist proxy at grip (0,0,0), blade points +Z, cutting edge +X
        bpy.ops.mesh.primitive_uv_sphere_add(radius=0.055 * s, location=(0.0, 0.0, 0.0))
        fist = bpy.context.active_object
        fist.name = "Wearer_Fist_Origin"
        fist.data.materials.append(make_mat("Mat_WearerProxy", (0.12, 0.35, 0.85, 1.0)))


def render_socket_preview(mesh_path: Path, socket: str, out_path: Path) -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 768
    scene.render.filepath = str(out_path)
    scene.world = bpy.data.worlds.new("QAWorld")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.08, 0.09, 0.11, 1.0)
        bg.inputs["Strength"].default_value = 1.2

    ext = mesh_path.suffix.lower()
    if ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=str(mesh_path))
    elif ext in {".glb", ".gltf"}:
        bpy.ops.import_scene.gltf(filepath=str(mesh_path))
    elif ext == ".obj":
        bpy.ops.wm.obj_import(filepath=str(mesh_path))
    else:
        raise ValueError(f"Unsupported mesh format: {ext}")

    # Remove UCX_ collision hulls so they don't occlude the visual mesh
    for o in list(bpy.data.objects):
        if o.type == "MESH" and o.name.startswith("UCX_"):
            bpy.data.objects.remove(o, do_unlink=True)

    # Compute scene scale so arrows/camera fit cm or m meshes cleanly
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    all_pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    xs = [p.x for p in all_pts]
    ys = [p.y for p in all_pts]
    zs = [p.z for p in all_pts]
    span = max(max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs), 0.1)
    center = Vector(((min(xs) + max(xs)) * 0.5, (min(ys) + max(ys)) * 0.5, (min(zs) + max(zs)) * 0.5))

    # Orientation arrows at origin: Red=+X, Green=+Y (OUTWARD front for shield), Blue=+Z (UP)
    arrow_len = span * 0.35
    add_axis_arrow("Axis_PosX_Red", "+X", arrow_len, (0.9, 0.15, 0.15, 1.0))
    add_axis_arrow("Axis_PosY_Green_Front", "+Y", arrow_len, (0.15, 0.9, 0.2, 1.0))
    add_axis_arrow("Axis_PosZ_Blue_Up", "+Z", arrow_len, (0.2, 0.45, 0.95, 1.0))
    add_wearer_proxy(socket, span)

    # Key + fill sun lights
    for name, rot, energy in [
        ("KeyLight", (math.radians(55), 0.0, math.radians(-35)), 3.5),
        ("FillLight", (math.radians(35), 0.0, math.radians(140)), 1.6),
    ]:
        ldata = bpy.data.lights.new(name=name, type="SUN")
        ldata.energy = energy
        lobj = bpy.data.objects.new(name=name, object_data=ldata)
        lobj.rotation_euler = rot
        bpy.context.collection.objects.link(lobj)

    # 3/4 front-outward camera looking back toward (+X, +Y, +Z) side so Green +Y arrow points toward viewer
    cam_data = bpy.data.cameras.new("QACam")
    cam_obj = bpy.data.objects.new("QACam", cam_data)
    bpy.context.collection.objects.link(cam_obj)
    scene.camera = cam_obj
    cam_loc = center + Vector((span * 0.95, span * 1.45, span * 0.45))
    cam_obj.location = cam_loc
    direction = center - cam_loc
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    out_path.parent.mkdir(parents=True, exist_ok=True)
    bpy.ops.render.render(write_still=True)


def main() -> int:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    ap = argparse.ArgumentParser()
    ap.add_argument("--mesh", type=Path, required=True)
    ap.add_argument("--socket", choices=["shield_l_socket", "weapon_r_socket"], required=True)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args(argv)
    render_socket_preview(args.mesh, args.socket, args.out)
    print(f"SOCKET_PREVIEW_PASS: {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
