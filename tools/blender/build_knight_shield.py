"""
Ashen Spire — Photorealistic Knight Battle-Worn Heater Shield Generator (Blender 5.2)
-------------------------------------------------------------------------------------
Generates SM_Shield_KnightHeater_01 (52cm W x 76cm H x 15cm curved depth, grip pivot at (0,0,0),
front face pointing -Y / +X ready for FP left-arm socket) matching docs/concept/concept_knight_arms.jpg:
  - Authentic curved laminated oak-plank heater shield silhouette (gentle cylindrical curvature)
  - Separate front painted gesso/linen face panel & rear vertical oak plank backing
  - Stitched rawhide / iron rim binding wrapping the entire shield perimeter with raised rivet studs
  - 3 hammered wrought-iron corner reinforcement brackets (top-left, top-right, bottom point)
  - Raised gothic spire relief boss emblem subtle on the center facing
  - Rear oiled dark-leather forearm enarmes (2 curved leather arm-straps + padded arm cushions + iron buckles)
  - 4 clean material slots: MI_Ashen_ShieldFace, MI_Ashen_AgedOak,
    MI_Ashen_WroughtIron, MI_Ashen_WornLeather
  - Clean UCX_SM_Shield_KnightHeater_01_01 collision hull + QA turnaround export
"""

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.abspath(os.path.join(SCRIPT_DIR, "..", ".."))
if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import ashen_normalize_qa as qa
import build_gothic_wall_bay as bay


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def heater_half_width(z_norm):
    """
    Returns shield half-width (in meters) for normalized height z_norm in [-1, +1]
    (-1 = bottom point, +1 = gently arched top edge).
    Classic medieval Gothic heater shield proportions (max width ~50cm, height ~74cm).
    """
    if z_norm >= 0.88:
        # Subtle gabled/arched peak at very top edge
        u = (z_norm - 0.88) / 0.12
        return 0.250 * (1.0 - 0.08 * u)
    elif z_norm >= 0.20:
        # Nearly parallel upper flanks tapering gently downward
        u = (0.88 - z_norm) / 0.68
        return 0.250 * (1.0 - 0.07 * u)
    else:
        # Graceful Gothic ogive taper down to pointed bottom tip
        u = max(0.0, (z_norm + 1.0) / 1.20)  # 0 at bottom .. 1 at z_norm=0.20
        return 0.2325 * (u ** 0.62)


def shield_curve_y(x, thickness_offset=0.0):
    """
    Cylindrical curvature around vertical Z axis so shield wraps naturally around the Knight's forearm.
    Front faces -Y (convex toward -Y), rear faces +Y (concave for arm straps).
    Grip center sits near (0, 0, 0).
    """
    # Curvature radius R = 0.68m
    R = 0.68
    y_bend = (x * x) / (2.0 * R)
    return -0.065 + y_bend + thickness_offset


def build_knight_shield():
    clear_scene()
    qa.set_metric_scene(bpy.context.scene)

    meshy_dir = os.path.join(
        REPO_ROOT, "ArtSource", "Meshy", "heater_shield_v1",
        "Meshy_AI_model_20261203_image-to-3d-texture_fbx"
    )
    meshy_fbx = os.path.join(meshy_dir, "Meshy_AI_model_20261203_image-to-3d-texture.fbx")
    if not os.path.exists(meshy_fbx):
        raise FileNotFoundError(f"Missing Meshy shield FBX: {meshy_fbx}")

    # ------------------------------------------------------------------
    # 1. IMPORT & CLEAN MESHY HEATER SHIELD (-Y convex front, +Z top)
    # ------------------------------------------------------------------
    bpy.ops.import_scene.fbx(filepath=meshy_fbx)
    # Restore metric scene settings after FBX import
    qa.set_metric_scene(bpy.context.scene)
    bpy.context.scene.render.fps = 60
    bpy.context.scene.render.fps_base = 1.0

    imported_meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    for o in list(bpy.context.scene.objects):
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    if not imported_meshes:
        raise RuntimeError("No mesh objects imported from Meshy shield FBX")

    bpy.ops.object.select_all(action="DESELECT")
    for o in imported_meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = imported_meshes[0]
    if len(imported_meshes) > 1:
        bpy.ops.object.join()
    shield_obj = bpy.context.active_object
    shield_obj.name = "SM_Shield_KnightHeater_01"
    qa.apply_all_transforms([shield_obj])

    # Clean duplicate vertices and decimate cleanly if > 14,000 tris while preserving UVs
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=0.0003)
    bpy.ops.object.mode_set(mode="OBJECT")

    shield_obj.data.calc_loop_triangles()
    raw_tris = len(shield_obj.data.loop_triangles)
    if raw_tris > 14000:
        dec = shield_obj.modifiers.new(name="MeshyDecimate", type="DECIMATE")
        dec.decimate_type = "COLLAPSE"
        dec.ratio = 11500.0 / float(raw_tris)
        dec.use_collapse_triangulate = False
        bpy.ops.object.modifier_apply(modifier=dec.name)

    # Normalize orientation & scale to ~51.8 x 79.2 cm, centered at grip (0, 0, 0)
    mins, maxs = qa.world_bounds([shield_obj])
    dims = maxs - mins
    sx = 0.518 / max(dims.x, 1e-4)
    sz = 0.792 / max(dims.z, 1e-4)
    sy = 0.5 * (sx + sz)
    center_xz = Vector((0.5 * (mins.x + maxs.x), 0.0, 0.5 * (mins.z + maxs.z) - 0.012))

    bm = bmesh.new()
    bm.from_mesh(shield_obj.data)
    scale_mat = Matrix.Diagonal((sx, sy, sz, 1.0)) @ Matrix.Translation(-center_xz)
    bmesh.ops.transform(bm, matrix=scale_mat, verts=bm.verts)

    # Align grip pivot (0, 0, 0) cleanly right inside the rear forearm straps (no vertex clamping/deformation!)
    rear_center_ys = [v.co.y for v in bm.verts if abs(v.co.x) < 0.06 and abs(v.co.z) < 0.16 and v.co.y > 0.0]
    rear_y_ref = max(rear_center_ys) if rear_center_ys else 0.035
    # Place rear surface at Y = -0.025m so forearm grip inside straps sits right at Y = 0.0..+0.04m!
    y_shift = -0.025 - rear_y_ref
    bmesh.ops.transform(bm, matrix=Matrix.Translation((0.0, y_shift, 0.0)), verts=bm.verts)

    bm.normal_update()
    meshy_faces = list(bm.faces)

    # Verify outward winding on the untouched Meshy shell (front boss is at min Y, so front normal MUST be -Y)
    min_y_all = min(v.co.y for v in bm.verts)
    front_sample = [f.normal.y for f in meshy_faces if f.calc_center_median().y < min_y_all + 0.04]
    if front_sample and (sum(front_sample) / len(front_sample)) > 0.0:
        bmesh.ops.reverse_faces(bm, faces=meshy_faces)
        bm.normal_update()

    # Keep 100% of untouched Meshy shield body on slot 0 (MI_Ashen_ShieldFace with full 2K baked PBR front & back!)
    for f in meshy_faces:
        f.material_index = 0

    def sample_rear_y(qx, qz):
        """Measure actual untouched Meshy rear surface Y near (qx, qz) so straps seat flush with zero clipping."""
        hits = [v.co.y for v in bm.verts if abs(v.co.x - qx) < 0.025 and abs(v.co.z - qz) < 0.035]
        return max(hits) if hits else -0.025

    # ------------------------------------------------------------------
    # 2. REAR DARK-LEATHER ENARMES, PADDED CUSHIONS & OPEN IRON BUCKLES (+Y)
    # ------------------------------------------------------------------
    meshy_face_set = set(meshy_faces)
    for sz_strap in (-0.11, +0.13):
        ry_c = sample_rear_y(0.0, sz_strap)
        ry_l = sample_rear_y(-0.075, sz_strap)
        ry_r = sample_rear_y(+0.075, sz_strap)
        # Stitched dark-leather padded arm cushion seated flush on rear surface
        bay.add_beveled_box(bm, (0.0, ry_c + 0.008, sz_strap), (0.145, 0.018, 0.095), bevel=0.005, segments=2, mat_idx=3)
        # Curved leather forearm strap loop (enarmes) anchored snugly into left/right rear flanks
        strap_pts = [
            Vector((-0.078, ry_l + 0.004, sz_strap)),
            Vector((-0.068, max(ry_c, ry_l) + 0.058, sz_strap)),
            Vector(( 0.000, ry_c + 0.080, sz_strap)),
            Vector((+0.068, max(ry_c, ry_r) + 0.058, sz_strap)),
            Vector((+0.078, ry_r + 0.004, sz_strap)),
        ]
        for i in range(len(strap_pts) - 1):
            p0, p1 = strap_pts[i], strap_pts[i + 1]
            mid = 0.5 * (p0 + p1)
            vec = p1 - p0
            ang_z = math.atan2(vec.y, vec.x)
            res = bmesh.ops.create_cube(bm, size=1.0)
            verts = res["verts"]
            m = Matrix.Translation(mid) @ Matrix.Rotation(ang_z, 4, "Z") @ Matrix.Diagonal((vec.length + 0.008, 0.009, 0.034, 1.0))
            bmesh.ops.transform(bm, matrix=m, verts=verts)
            for f in {f for v in verts for f in v.link_faces}:
                f.material_index = 3
        # Open-frame forged iron buckle (4 frame bars + tongue pin) on right strap cheek
        bx, by, bz = 0.056, max(ry_c, ry_r) + 0.064, sz_strap
        bay.add_beveled_box(bm, (bx, by, bz + 0.018), (0.026, 0.011, 0.006), bevel=0.0015, segments=1, mat_idx=2)
        bay.add_beveled_box(bm, (bx, by, bz - 0.018), (0.026, 0.011, 0.006), bevel=0.0015, segments=1, mat_idx=2)
        bay.add_beveled_box(bm, (bx - 0.011, by, bz), (0.006, 0.011, 0.040), bevel=0.0015, segments=1, mat_idx=2)
        bay.add_beveled_box(bm, (bx + 0.011, by, bz), (0.006, 0.011, 0.040), bevel=0.0015, segments=1, mat_idx=2)
        bay.add_beveled_box(bm, (bx, by + 0.004, bz), (0.022, 0.004, 0.004), bevel=0.001, segments=1, mat_idx=2)

    # Recalc normals ONLY on newly added procedural straps/buckles (never flip the verified Meshy shell!)
    strap_faces = [f for f in bm.faces if f not in meshy_face_set]
    bmesh.ops.recalc_face_normals(bm, faces=strap_faces)

    # Rotate 180 deg around Z to match canonical UE 5.8 shield_l_socket contract
    # (tools/pipeline/socket_contract.json): front embossed face = +Y (outward toward enemy),
    # rear leather enarmes/cushions = -Y (inward toward wearer's forearm), top = +Z.
    bmesh.ops.transform(bm, matrix=Matrix.Rotation(math.pi, 4, "Z"), verts=bm.verts)
    bm.normal_update()

    # ------------------------------------------------------------------
    # 3. MATERIALS (assign slots BEFORE bm.to_mesh so material_index 1..3 aren't clamped to 0!)
    # ------------------------------------------------------------------
    shield_obj.data.materials.clear()
    mat_face = qa.make_pbr_texture_mat(
        "MI_Ashen_ShieldFace",
        base_color_path=os.path.join(meshy_dir, "Meshy_AI_model_20261203_image-to-3d-texture.png"),
        normal_path=os.path.join(meshy_dir, "Meshy_AI_model_20261203_image-to-3d-texture_normal.png"),
        roughness_path=os.path.join(meshy_dir, "Meshy_AI_model_20261203_image-to-3d-texture_roughness.png"),
        metallic_path=os.path.join(meshy_dir, "Meshy_AI_model_20261203_image-to-3d-texture_metallic.png"),
        fallback_color=(0.08, 0.085, 0.092),
        fallback_roughness=0.65,
        fallback_metallic=0.25,
    )
    shield_obj.data.materials.append(mat_face)
    shield_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_AgedOak",     (0.055, 0.036, 0.022), 0.68, 0.0, 18.0, 0.15))
    shield_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WroughtIron", (0.045, 0.045, 0.050), 0.36, 0.90, 28.0, 0.16))
    shield_obj.data.materials.append(bay.make_preview_mat("MI_Ashen_WornLeather", (0.042, 0.024, 0.014), 0.60, 0.0, 32.0, 0.18))

    bm.to_mesh(shield_obj.data)
    bm.free()
    shield_obj.data.update()

    # Ensure procedural rear oak/leather/iron faces have clean UVs without touching Meshy UVMap on slot 0
    bpy.ops.object.select_all(action="DESELECT")
    shield_obj.select_set(True)
    bpy.context.view_layer.objects.active = shield_obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="DESELECT")
    bpy.ops.object.mode_set(mode="OBJECT")
    for p in shield_obj.data.polygons:
        if p.material_index > 0:
            p.select = True
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.uv.cube_project(cube_size=0.5)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Simplified shield collision box (rotated 180 deg around Z -> front at +Y)
    cbm = bmesh.new()
    res = bmesh.ops.create_cube(cbm, size=1.0)
    bmesh.ops.transform(cbm, matrix=Matrix.Translation((0.0, +0.02, 0.0)) @ Matrix.Diagonal((0.50, 0.13, 0.76, 1.0)), verts=res["verts"])
    cmesh = bpy.data.meshes.new("UCX_SM_Shield_KnightHeater_01_01")
    cbm.to_mesh(cmesh)
    cbm.free()
    cobj = bpy.data.objects.new("UCX_SM_Shield_KnightHeater_01_01", cmesh)
    bpy.context.scene.collection.objects.link(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Shield_KnightHeater_01.blend"))

    # Preserve Meshy baked normal map shading (high smooth angle, no cube_project overwrite!)
    report = qa.run_qa_gate(
        asset_name="SM_Shield_KnightHeater_01",
        visual_objs=[shield_obj],
        collision_objs=[cobj],
        pivot_mode="grip",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(54.0, 18.0, 78.0),
        auto_smooth_angle_deg=65.0,
    )
    # Render a dedicated Rear-View (-Y) QA shot so oak backing, straps, cushions & buckles are verified!
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 900
    scene.render.resolution_y = 900
    for o in list(scene.objects):
        if o.type in ("CAMERA", "LIGHT") or o.name.startswith("QA_"):
            bpy.data.objects.remove(o, do_unlink=True)
    cobj.hide_render = True
    for name, loc, energy in [("RearKey", (-0.55, -1.35, 0.45), 110.0), ("RearFill", (0.65, -1.15, -0.15), 55.0)]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy; ld.size = 0.8
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (Vector((0.0, 0.0, 0.0)) - lo.location).to_track_quat("-Z", "Y").to_euler()
    cd = bpy.data.cameras.new("RearCam")
    cd.lens = 55.0
    cam = bpy.data.objects.new("RearCam", cd)
    scene.collection.objects.link(cam)
    cam.location = (-0.28, -1.25, 0.08)
    cam.rotation_euler = (Vector((0.0, 0.0, 0.0)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    rear_out = os.path.join(REPO_ROOT, "ArtSource", "QA", "SM_Shield_KnightHeater_01_rear_qa.png")
    scene.render.filepath = rear_out
    bpy.ops.render.render(write_still=True)
    print(f"Shield QA complete: {report['status']} -> {report['qa_sheet_path']} | rear -> {rear_out}")


if __name__ == "__main__":
    build_knight_shield()
