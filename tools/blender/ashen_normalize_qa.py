"""
Ashen Spire — Blender 5.2 Normalization & Turnaround QA Gate
------------------------------------------------------------
Validates scale (1:1 cm in UE5), pivot placement, UVs, weighted normals,
material slot naming, UCX collision hulls, exports UE5-ready FBX, and
renders a 2x2 studio turnaround QA sheet (Hero 3/4, Front w/ 180cm scale
figure, Rear/Side 3/4, and Clay Silhouette Check).

Can be imported by procedural asset builders or run standalone via:
    blender --background --python tools/blender/ashen_normalize_qa.py -- \
        --input path/to/asset.blend --name SM_MyAsset --pivot bottom_center \
        --out-dir ArtSource/Exports --qa-dir ArtSource/QA
"""

import argparse
import json
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector


def set_metric_scene(scene):
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    scene.unit_settings.length_unit = "CENTIMETERS"


def world_bounds(objs):
    mins = Vector((1e9, 1e9, 1e9))
    maxs = Vector((-1e9, -1e9, -1e9))
    for obj in objs:
        if obj.type != "MESH":
            continue
        for corner in obj.bound_box:
            wc = obj.matrix_world @ Vector(corner)
            mins.x = min(mins.x, wc.x)
            mins.y = min(mins.y, wc.y)
            mins.z = min(mins.z, wc.z)
            maxs.x = max(maxs.x, wc.x)
            maxs.y = max(maxs.y, wc.y)
            maxs.z = max(maxs.z, wc.z)
    return mins, maxs


def apply_all_transforms(objs):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objs:
        obj.select_set(True)
    if objs:
        bpy.context.view_layer.objects.active = objs[0]
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)


def normalize_pivot(visual_objs, collision_objs, pivot_mode="bottom_center"):
    all_objs = list(visual_objs) + list(collision_objs)
    apply_all_transforms(all_objs)
    mins, maxs = world_bounds(visual_objs)

    if pivot_mode == "bottom_center":
        offset = Vector((-0.5 * (mins.x + maxs.x), -0.5 * (mins.y + maxs.y), -mins.z))
    elif pivot_mode == "bottom_corner":
        # Bottom-Left-Center-Depth for modular wall snapping (X in [0, W], Y centered, Z >= 0)
        offset = Vector((-mins.x, -0.5 * (mins.y + maxs.y), -mins.z))
    elif pivot_mode == "bottom_front_corner":
        offset = Vector((-mins.x, -mins.y, -mins.z))
    elif pivot_mode == "grip":
        offset = Vector((0.0, 0.0, 0.0))
    else:
        raise ValueError(f"Unsupported pivot_mode: {pivot_mode}")

    if offset.length > 1e-6:
        mat = Matrix.Translation(offset)
        for obj in all_objs:
            if obj.type == "MESH":
                obj.data.transform(mat)
                obj.data.update()


def enforce_mesh_quality(obj, auto_smooth_angle_deg=38.0, ensure_uv=True):
    mesh = obj.data
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(mesh)
    bm.free()

    # Ensure UV layer exists
    if ensure_uv and len(mesh.uv_layers) == 0:
        bpy.ops.object.select_all(action="DESELECT")
        obj.select_set(True)
        bpy.context.view_layer.objects.active = obj
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_all(action="SELECT")
        bpy.ops.uv.cube_project(cube_size=1.0)
        bpy.ops.object.mode_set(mode="OBJECT")

    # Smooth shading with sharp edges by angle (Blender 4.2/5.2 compatible)
    angle_rad = math.radians(auto_smooth_angle_deg)
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.edges.ensure_lookup_table()
    for edge in bm.edges:
        if len(edge.link_faces) == 2:
            ang = edge.calc_face_angle(0.0)
            edge.smooth = ang <= angle_rad
        else:
            edge.smooth = False
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()

    # Apply Weighted Normal modifier for clean beveled speculars
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    wn = obj.modifiers.new(name="AshenWeightedNormal", type="WEIGHTED_NORMAL")
    wn.keep_sharp = True
    bpy.ops.object.modifier_apply(modifier=wn.name)


def build_human_scale_ref(location):
    """Creates a clean 180cm stylized human silhouette stand-in for Front QA scale check."""
    parts = []
    def add_cyl(name, r, h, z_center, x_off=0.0):
        bpy.ops.mesh.primitive_cylinder_add(vertices=16, radius=r, depth=h, location=(location.x + x_off, location.y, location.z + z_center))
        o = bpy.context.active_object
        o.name = name
        parts.append(o)

    def add_sph(name, r, z_center):
        bpy.ops.mesh.primitive_uv_sphere_add(segments=16, ring_count=10, radius=r, location=(location.x, location.y, location.z + z_center))
        o = bpy.context.active_object
        o.name = name
        parts.append(o)

    # Legs (0..0.88m)
    add_cyl("QA_Ref_LegL", 0.068, 0.86, 0.43, -0.10)
    add_cyl("QA_Ref_LegR", 0.068, 0.86, 0.43, +0.10)
    # Torso (0.86..1.48m)
    add_cyl("QA_Ref_Torso", 0.17, 0.62, 1.17, 0.0)
    # Arms
    add_cyl("QA_Ref_ArmL", 0.048, 0.60, 1.12, -0.23)
    add_cyl("QA_Ref_ArmR", 0.048, 0.60, 1.12, +0.23)
    # Neck + Head (up to 1.80m exact)
    add_cyl("QA_Ref_Neck", 0.055, 0.10, 1.52, 0.0)
    add_sph("QA_Ref_Head", 0.115, 1.685)

    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    ref = bpy.context.active_object
    ref.name = "__QA_ScaleRef_180cm"

    mat = bpy.data.materials.new("__QA_RefMat")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.38, 0.40, 0.43, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.65
    ref.data.materials.append(mat)
    return ref


def setup_qa_studio(scene, mins, maxs):
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 960
    scene.render.resolution_y = 540
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"

    # Tone mapping
    scene.view_settings.view_transform = "AgX"
    try:
        scene.view_settings.look = "AgX - Medium High Contrast"
    except Exception:
        pass
    scene.view_settings.exposure = 0.2

    # Dark neutral studio world
    world = bpy.data.worlds.new("__QA_World")
    scene.world = world
    world.use_nodes = True
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.045, 0.048, 0.055, 1.0)
        bg.inputs["Strength"].default_value = 0.85

    center = 0.5 * (mins + maxs)
    size = maxs - mins
    radius = max(size.length * 0.5, 0.5)

    qa_objs = []

    # Ground plane
    bpy.ops.mesh.primitive_plane_add(size=max(radius * 12.0, 12.0), location=(center.x, center.y, mins.z - 0.001))
    floor = bpy.context.active_object
    floor.name = "__QA_Floor"
    fmat = bpy.data.materials.new("__QA_FloorMat")
    fmat.use_nodes = True
    bsdf = fmat.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (0.06, 0.062, 0.068, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.82
    floor.data.materials.append(fmat)
    qa_objs.append(floor)

    def add_area_light(name, loc, target, energy, color, light_size):
        ldata = bpy.data.lights.new(name=name, type="AREA")
        ldata.energy = energy
        ldata.color = color
        ldata.size = light_size
        lobj = bpy.data.objects.new(name=name, object_data=ldata)
        scene.collection.objects.link(lobj)
        lobj.location = loc
        direction = target - loc
        lobj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        qa_objs.append(lobj)
        return lobj

    dist = radius * 2.6
    # Key light (warm-neutral 3/4 front-left)
    add_area_light(
        "__QA_Key",
        center + Vector((-dist * 0.85, -dist * 1.0, dist * 0.95)),
        center,
        energy=180.0 * (dist ** 2) * 0.14,
        color=(1.0, 0.96, 0.90),
        light_size=radius * 1.1,
    )
    # Cool fill light (front-right)
    add_area_light(
        "__QA_Fill",
        center + Vector((dist * 1.1, -dist * 0.75, dist * 0.5)),
        center,
        energy=75.0 * (dist ** 2) * 0.14,
        color=(0.76, 0.85, 1.0),
        light_size=radius * 1.6,
    )
    # Crisp rim light (back-top)
    add_area_light(
        "__QA_Rim",
        center + Vector((dist * 0.35, dist * 1.15, dist * 1.0)),
        center,
        energy=140.0 * (dist ** 2) * 0.14,
        color=(0.92, 0.95, 1.0),
        light_size=radius * 0.9,
    )

    # Camera
    cam_data = bpy.data.cameras.new("__QA_Cam")
    cam_data.lens = 50.0
    cam_data.clip_start = 0.05
    cam_data.clip_end = 500.0
    cam_obj = bpy.data.objects.new("__QA_Cam", cam_data)
    scene.collection.objects.link(cam_obj)
    scene.camera = cam_obj
    qa_objs.append(cam_obj)

    return cam_obj, qa_objs


def aim_camera(cam_obj, cam_pos, target, ortho=False, ortho_scale=None):
    cam_obj.location = cam_pos
    direction = target - cam_pos
    cam_obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
    if ortho:
        cam_obj.data.type = "ORTHO"
        if ortho_scale is not None:
            cam_obj.data.ortho_scale = ortho_scale
    else:
        cam_obj.data.type = "PERSP"
        cam_obj.data.lens = 50.0


def render_to_array(scene, tmp_path):
    scene.render.filepath = tmp_path
    bpy.ops.render.render(write_still=True)
    img = bpy.data.images.load(tmp_path)
    w, h = img.size[0], img.size[1]
    arr = np.array(img.pixels[:], dtype=np.float32).reshape((h, w, 4))
    bpy.data.images.remove(img)
    return arr


def save_rgba_array(arr, out_path):
    h, w, _ = arr.shape
    img = bpy.data.images.new("__QA_Composite", width=w, height=h, alpha=True)
    img.pixels.foreach_set(arr.ravel())
    img.filepath_raw = out_path
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def run_qa_gate(
    asset_name,
    visual_objs,
    collision_objs,
    pivot_mode="bottom_center",
    export_dir="ArtSource/Exports",
    qa_dir="ArtSource/QA",
    expected_dims_cm=None,
    auto_smooth_angle_deg=38.0,
):
    scene = bpy.context.scene
    set_metric_scene(scene)

    os.makedirs(export_dir, exist_ok=True)
    os.makedirs(qa_dir, exist_ok=True)

    # 1. Normalize pivots & mesh quality
    normalize_pivot(visual_objs, collision_objs, pivot_mode=pivot_mode)
    for obj in visual_objs:
        enforce_mesh_quality(obj, auto_smooth_angle_deg=auto_smooth_angle_deg, ensure_uv=True)

    # 2. Collect metrics & validate gates
    mins, maxs = world_bounds(visual_objs)
    dims_cm = (maxs - mins) * 100.0
    total_tris = 0
    total_verts = 0
    uv_layers = set()
    mat_names = []
    issues = []

    for obj in visual_objs:
        mesh = obj.data
        mesh.calc_loop_triangles()
        total_tris += len(mesh.loop_triangles)
        total_verts += len(mesh.vertices)
        for uv in mesh.uv_layers:
            uv_layers.add(uv.name)
        for m in mesh.materials:
            if m is None:
                issues.append(f"{obj.name}: has an empty material slot")
            else:
                mat_names.append(m.name)
                if not (m.name.startswith("MI_") or m.name.startswith("M_")):
                    issues.append(f"{obj.name}: material '{m.name}' does not start with MI_ or M_")
        if len(mesh.uv_layers) == 0:
            issues.append(f"{obj.name}: missing UV channel")

    if len(collision_objs) == 0:
        issues.append("No UCX_<AssetName>_* collision hulls found")
    else:
        for cobj in collision_objs:
            if not cobj.name.startswith(f"UCX_{asset_name}_"):
                issues.append(f"Collision hull '{cobj.name}' should match prefix 'UCX_{asset_name}_'")

    if pivot_mode in ("bottom_center", "bottom_corner", "bottom_front_corner"):
        if abs(mins.z * 100.0) > 0.25:
            issues.append(f"Pivot Z_min is {mins.z*100.0:.2f}cm (expected 0.0cm)")

    if expected_dims_cm is not None:
        ew, ed, eh = expected_dims_cm
        if abs(dims_cm.x - ew) > max(ew * 0.12, 8.0):
            issues.append(f"Width {dims_cm.x:.1f}cm deviates from target {ew:.1f}cm")
        if abs(dims_cm.y - ed) > max(ed * 0.25, 10.0):
            issues.append(f"Depth {dims_cm.y:.1f}cm deviates from target {ed:.1f}cm")
        if abs(dims_cm.z - eh) > max(eh * 0.12, 8.0):
            issues.append(f"Height {dims_cm.z:.1f}cm deviates from target {eh:.1f}cm")

    # 3. Export clean UE5-ready FBX (visual + UCX collision)
    fbx_path = os.path.abspath(os.path.join(export_dir, f"{asset_name}.fbx"))
    bpy.ops.object.select_all(action="DESELECT")
    for obj in list(visual_objs) + list(collision_objs):
        obj.hide_viewport = False
        obj.hide_render = False
        obj.select_set(True)
    bpy.context.view_layer.objects.active = visual_objs[0]

    bpy.ops.export_scene.fbx(
        filepath=fbx_path,
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_mesh_modifiers=True,
        add_leaf_bones=False,
        bake_anim=False,
    )

    # 4. Hide collision hulls & render 2x2 Turnaround QA Sheet
    for cobj in collision_objs:
        cobj.hide_render = True
        cobj.hide_viewport = True

    cam_obj, qa_objs = setup_qa_studio(scene, mins, maxs)
    center = 0.5 * (mins + maxs)
    size = maxs - mins
    # Frame using both height (vertical FOV is tighter at 16:9) and horizontal span
    cam_dist = max(size.z * 2.15, size.x * 1.45, size.y * 1.80, 1.2)

    tmp_panel = os.path.abspath(os.path.join(qa_dir, f"__tmp_{asset_name}.png"))

    # Panel 1 (Top-Left): Shaded Hero 3/4
    aim_camera(
        cam_obj,
        center + Vector((-cam_dist * 0.72, -cam_dist * 0.92, cam_dist * 0.34)),
        center + Vector((0.0, 0.0, -size.z * 0.03)),
        ortho=False,
    )
    p_hero = render_to_array(scene, tmp_panel)

    # Panel 2 (Top-Right): Shaded Front Ortho + 180cm human scale ref
    ref_x = maxs.x + max(0.55, size.x * 0.14)
    scale_ref = build_human_scale_ref(Vector((ref_x, center.y, mins.z)))
    qa_objs.append(scale_ref)
    front_center = Vector((0.5 * (mins.x + ref_x + 0.25), center.y, max(center.z, 0.95)))
    front_span_x = (ref_x + 0.45) - mins.x
    front_span_z = max(size.z, 1.90)
    ortho_scale = max(front_span_x * 1.15, front_span_z * (16.0 / 9.0) * 1.15)
    aim_camera(
        cam_obj,
        Vector((front_center.x, mins.y - max(size.x, size.y, size.z, 1.0) * 2.5, front_center.z)),
        front_center,
        ortho=True,
        ortho_scale=ortho_scale,
    )
    p_front = render_to_array(scene, tmp_panel)
    scale_ref.hide_render = True

    # Panel 3 (Bottom-Left): Side / Opposite 3/4 Perspective
    aim_camera(
        cam_obj,
        center + Vector((cam_dist * 0.92, -cam_dist * 0.62, cam_dist * 0.28)),
        center + Vector((0.0, 0.0, -size.z * 0.03)),
        ortho=False,
    )
    p_side = render_to_array(scene, tmp_panel)

    # Panel 4 (Bottom-Right): Clay Silhouette Check (Hero 3/4)
    clay_mat = bpy.data.materials.new("__QA_ClayMat")
    clay_mat.use_nodes = True
    cbsdf = clay_mat.node_tree.nodes.get("Principled BSDF")
    cbsdf.inputs["Base Color"].default_value = (0.48, 0.47, 0.45, 1.0)
    cbsdf.inputs["Roughness"].default_value = 0.52
    cbsdf.inputs["Metallic"].default_value = 0.0

    saved_mats = {}
    for obj in visual_objs:
        saved_mats[obj.name] = list(obj.data.materials)
        obj.data.materials.clear()
        obj.data.materials.append(clay_mat)

    aim_camera(
        cam_obj,
        center + Vector((-cam_dist * 0.72, -cam_dist * 0.92, cam_dist * 0.34)),
        center + Vector((0.0, 0.0, -size.z * 0.03)),
        ortho=False,
    )
    p_clay = render_to_array(scene, tmp_panel)

    # Restore original materials
    for obj in visual_objs:
        obj.data.materials.clear()
        for m in saved_mats[obj.name]:
            obj.data.materials.append(m)

    # Composite 2x2 (Blender pixel origin is bottom-left: bottom row first, top row second)
    bottom_row = np.concatenate([p_side, p_clay], axis=1)
    top_row = np.concatenate([p_hero, p_front], axis=1)
    composite = np.concatenate([bottom_row, top_row], axis=0)
    # Subtle 2px divider lines
    h, w, _ = composite.shape
    composite[h // 2 - 1 : h // 2 + 1, :, :3] = 0.14
    composite[:, w // 2 - 1 : w // 2 + 1, :3] = 0.14

    qa_sheet_path = os.path.abspath(os.path.join(qa_dir, f"{asset_name}_qa_sheet.png"))
    save_rgba_array(composite, qa_sheet_path)
    if os.path.exists(tmp_panel):
        os.remove(tmp_panel)

    # Clean temporary QA studio objects
    for obj in qa_objs:
        bpy.data.objects.remove(obj, do_unlink=True)

    report = {
        "asset_name": asset_name,
        "status": "PASS" if len(issues) == 0 else "FAIL",
        "issues": issues,
        "pivot_mode": pivot_mode,
        "dimensions_cm": {
            "width_x": round(float(dims_cm.x), 2),
            "depth_y": round(float(dims_cm.y), 2),
            "height_z": round(float(dims_cm.z), 2),
        },
        "bounds_min_cm": [round(float(mins.x * 100), 2), round(float(mins.y * 100), 2), round(float(mins.z * 100), 2)],
        "bounds_max_cm": [round(float(maxs.x * 100), 2), round(float(maxs.y * 100), 2), round(float(maxs.z * 100), 2)],
        "triangles": total_tris,
        "vertices": total_verts,
        "uv_channels": sorted(list(uv_layers)),
        "material_slots": sorted(list(set(mat_names))),
        "collision_hulls": len(collision_objs),
        "fbx_path": fbx_path,
        "qa_sheet_path": qa_sheet_path,
    }

    report_path = os.path.abspath(os.path.join(qa_dir, f"{asset_name}_qa.json"))
    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    print(f"[AshenQA] {asset_name}: {report['status']} | {total_tris} tris | {dims_cm.x:.1f}x{dims_cm.y:.1f}x{dims_cm.z:.1f} cm | UCX={len(collision_objs)}")
    if issues:
        for iss in issues:
            print(f"  [ISSUE] {iss}")
    return report


def _cli_main():
    argv = sys.argv
    if "--" in argv:
        argv = argv[argv.index("--") + 1 :]
    else:
        argv = []

    parser = argparse.ArgumentParser(description="Ashen Spire Blender Normalization & QA Gate")
    parser.add_argument("--input", required=True, help="Input .blend file")
    parser.add_argument("--name", required=True, help="Canonical UE5 asset name (e.g. SM_Prop_GothicPew_01)")
    parser.add_argument("--pivot", default="bottom_center", choices=["bottom_center", "bottom_corner", "bottom_front_corner", "grip"])
    parser.add_argument("--out-dir", default="ArtSource/Exports")
    parser.add_argument("--qa-dir", default="ArtSource/QA")
    args = parser.parse_args(argv)

    bpy.ops.wm.open_mainfile(filepath=args.input)
    visual = [o for o in bpy.context.scene.objects if o.type == "MESH" and not o.name.startswith("UCX_")]
    colls = [o for o in bpy.context.scene.objects if o.type == "MESH" and o.name.startswith("UCX_")]
    run_qa_gate(args.name, visual, colls, pivot_mode=args.pivot, export_dir=args.out_dir, qa_dir=args.qa_dir)


if __name__ == "__main__":
    _cli_main()
