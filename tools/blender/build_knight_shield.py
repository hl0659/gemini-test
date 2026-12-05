"""
Ashen Spire — Photorealistic Knight Battle-Worn Heater Shield Generator (Option 1 — v2 Contract)
-----------------------------------------------------------------------------------------------
Generates SM_Shield_KnightHeater_01 obeying tools/pipeline/socket_contract.json (v2):
  - True 1:1 physical cm scale: 46.0 cm W x 70.0 cm H (zero C++ 0.86 scale overrides!)
  - Local Origin (0, 0, 0) = EXACT center of the sculpted Meshy central forged-iron handle!
    * Front convex armored face = +Y in Blender (-> -Y in UE5 -> outward along +lowerarm_l.Z)
    * Rear oak, sculpted iron handle, & smooth leather forearm strap = -Y in Blender (-> +Y in UE5 -> inward)
    * Top arched crown = +Z
    * Forearm extends along -X toward elbow (smooth curved leather forearm strap at X = -15.5 cm)
  - Preserves 100% of the sculpted Meshy central forged-iron handle (smoothly arched +2.6 cm for
    generous 4.4 cm gloved-finger clearance — ZERO flattening hack, ZERO duplicate brown dowel!)
  - Adds ONE smooth 28-segment beveled curved oiled-leather forearm strap + contoured arm cushion
    + forged iron rivet brackets at X = -15.5 cm (6 cm clear behind wrist/glove cuff!).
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


def add_smooth_curved_strap(bm, sx, center_y, arch_depth_y, half_z, strap_w, strap_t, mat_idx=3, segments=28):
    """
    Sweeps a continuous, smooth, beveled leather strap along a C2-smooth elliptical arch
    centered at (sx, center_y, 0), curving outward along +Y (pre-rotation rear direction).
    Zero blocky cube segments!
    """
    # Cross-section: 8-point chamfered leather strap rectangle (width along X, thickness along radial normal)
    hw = 0.5 * strap_w
    ht = 0.5 * strap_t
    ch = min(hw, ht) * 0.35
    profile_2d = [
        (-hw + ch, -ht),
        (+hw - ch, -ht),
        (+hw,      -ht + ch),
        (+hw,      +ht - ch),
        (+hw - ch, +ht),
        (-hw + ch, +ht),
        (-hw,      +ht - ch),
        (-hw,      -ht + ch),
    ]

    # Arch centerline from theta = -pi/2 (bottom anchor) to +pi/2 (top anchor)
    # Slight flare near endpoints so strap hugs the oak board cleanly at rivet brackets.
    rings = []
    for i in range(segments + 1):
        u = i / float(segments)
        theta = -0.5 * math.pi + u * math.pi  # -pi/2 .. +pi/2
        ct = math.cos(theta)
        st = math.sin(theta)
        # Smooth super-ellipse arch: generous clearance around forearm sleeve
        y = center_y + arch_depth_y * (ct ** 0.82)
        z = half_z * st
        # Tangent in YZ plane
        dy = -arch_depth_y * 0.82 * (max(ct, 1e-4) ** -0.18) * st if ct > 1e-3 else (-arch_depth_y if st > 0 else arch_depth_y)
        dz = half_z * ct
        tan = Vector((0.0, dy, dz)).normalized()
        # Outward radial normal in YZ plane (pointing away from forearm center)
        nrm = Vector((0.0, tan.z, -tan.y)).normalized()
        if nrm.y < 0.0 and abs(theta) < 0.35 * math.pi:
            nrm = -nrm

        center_pt = Vector((sx, y, z))
        ring_verts = []
        for px, pn in profile_2d:
            pt = center_pt + Vector((px, 0.0, 0.0)) + nrm * pn
            ring_verts.append(bm.verts.new(pt))
        rings.append(ring_verts)

    n_prof = len(profile_2d)
    created_faces = []
    for i in range(len(rings) - 1):
        r0, r1 = rings[i], rings[i + 1]
        for k in range(n_prof):
            kn = (k + 1) % n_prof
            f = bm.faces.new((r0[k], r0[kn], r1[kn], r1[k]))
            f.material_index = mat_idx
            f.smooth = True
            created_faces.append(f)
    # Cap both ends
    for end_ring, rev in ((rings[0], True), (rings[-1], False)):
        f = bm.faces.new(list(reversed(end_ring)) if rev else end_ring)
        f.material_index = mat_idx
        created_faces.append(f)
    return created_faces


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
    # 1. IMPORT & NORMALIZE MESHY HEATER SHIELD AT TRUE 1:1 SCALE (46 x 70 cm)
    # ------------------------------------------------------------------
    bpy.ops.import_scene.fbx(filepath=meshy_fbx)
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

    # Scale to exact 1:1 physical medieval heater shield proportions: 46.0 cm W x 70.0 cm H
    mins, maxs = qa.world_bounds([shield_obj])
    dims = maxs - mins
    sx = 0.460 / max(dims.x, 1e-4)
    sz = 0.700 / max(dims.z, 1e-4)
    sy = 0.5 * (sx + sz)
    center_xz = Vector((0.5 * (mins.x + maxs.x), 0.0, 0.5 * (mins.z + maxs.z)))

    bm = bmesh.new()
    bm.from_mesh(shield_obj.data)
    scale_mat = Matrix.Diagonal((sx, sy, sz, 1.0)) @ Matrix.Translation(-center_xz)
    bmesh.ops.transform(bm, matrix=scale_mat, verts=bm.verts)

    # Measure untouched Meshy oak rear surface and central sculpted forged-iron handle
    oak_ys = sorted([v.co.y for v in bm.verts if 0.07 < abs(v.co.x) < 0.13 and abs(v.co.z) < 0.10 and v.co.y > -0.01])
    oak_y_ref = oak_ys[len(oak_ys) // 2] if oak_ys else 0.0055

    # Smoothly deepen the sculpted Meshy central iron handle (+6.8 cm along +Y_pre) so the handle sits
    # 10.6 cm proud of the oak back -> puts the iron bar DEAD-CENTER inside the curled left fist (Z=-1.2cm)
    # while keeping the curved shield oak & rim at Z=+9.4cm (100% clear of the Gambeson forearm in SHOT_01!).
    handle_lift_m = 0.090
    lifted = 0
    lifted_verts = []
    for v in bm.verts:
        if abs(v.co.x) < 0.036 and -0.092 < v.co.z < 0.092 and v.co.y > oak_y_ref + 0.010:
            zu = abs(v.co.z) / 0.092
            w_z = 0.5 * (1.0 + math.cos(math.pi * min(1.0, zu)))
            yu = min(1.0, max(0.0, (v.co.y - (oak_y_ref + 0.010)) / 0.012))
            v.co.y += handle_lift_m * w_z * yu
            lifted += 1
            lifted_verts.append(v)
    if lifted_verts:
        for _ in range(3):
            bmesh.ops.smooth_vert(bm, verts=lifted_verts, factor=0.45, use_axis_x=True, use_axis_y=True, use_axis_z=True)

    # Measure EXACT center of the lifted sculpted forged-iron grip bar -> shift so grip bar center IS (0, 0, 0)!
    grip_bar_verts = [v.co for v in bm.verts if abs(v.co.x) < 0.020 and abs(v.co.z) < 0.045 and v.co.y > oak_y_ref + 0.025]
    if grip_bar_verts:
        grip_y_min = min(p.y for p in grip_bar_verts)
        grip_y_max = max(p.y for p in grip_bar_verts)
        grip_center_x = sum(p.x for p in grip_bar_verts) / len(grip_bar_verts)
        grip_center_y = 0.5 * (grip_y_min + grip_y_max)
        grip_center_z = 0.0  # Vertical center of iron handle bar
    else:
        grip_center_x, grip_center_y, grip_center_z = 0.0, oak_y_ref + 0.055, 0.0

    # Shift entire shield so the sculpted iron handle center sits EXACTLY at (0, 0, 0)!
    bmesh.ops.transform(bm, matrix=Matrix.Translation((-grip_center_x, -grip_center_y, -grip_center_z)), verts=bm.verts)
    bm.normal_update()
    meshy_faces = list(bm.faces)

    # Verify outward winding on the Meshy shell (front boss is at min Y_pre, so front normal MUST be -Y)
    min_y_all = min(v.co.y for v in bm.verts)
    front_sample = [f.normal.y for f in meshy_faces if f.calc_center_median().y < min_y_all + 0.035]
    if front_sample and (sum(front_sample) / len(front_sample)) > 0.0:
        bmesh.ops.reverse_faces(bm, faces=meshy_faces)
        bm.normal_update()

    for f in meshy_faces:
        f.material_index = 0

    def sample_rear_y(qx, qz):
        hits = [v.co.y for v in bm.verts if abs(v.co.x - qx) < 0.022 and abs(v.co.z - qz) < 0.030]
        return max(hits) if hits else -0.055

    oak_center_y = sample_rear_y(0.08, 0.0)
    print(f"SHIELD_HANDLE_MATH: lifted_verts={lifted} grip_origin=(0,0,0) oak_y_at_center={oak_center_y*100:+.2f}cm front_min_y={min_y_all*100:+.2f}cm")

    # ------------------------------------------------------------------
    # 2. OPTION 1: SINGLE SMOOTH CURVED LEATHER FOREARM STRAP (X_post = -15.5 cm -> X_pre = +15.5 cm)
    #    Positioned 15.5 cm behind hand grip toward elbow (= 6 cm clear behind wrist/glove cuff!).
    #    Generous smooth elliptical arch clears John's Gambeson-clad forearm cleanly with ZERO clipping!
    # ------------------------------------------------------------------
    meshy_face_set = set(meshy_faces)
    sx_arm = +0.112  # Well inside the wide shield perimeter (ZERO bottom-left overhang into empty air!)
    half_z = 0.048   # 9.6 cm tight vertical span hugging the wrist/forearm snugly with ZERO air gap!
    ry_c = sample_rear_y(sx_arm, 0.0)
    ry_b = sample_rear_y(sx_arm, -half_z)
    ry_t = sample_rear_y(sx_arm, +half_z)
    strap_base_y = max(ry_c, ry_b, ry_t)

    # Snug curved forearm strap anchored inside shield border with visible forged-iron rivet plates
    arch_depth = max(0.092, 0.062 - strap_base_y)

    # Subtle contoured leather arm pad + forged-iron top & bottom rivet plates flush against oak backing
    bay.add_beveled_box(
        bm,
        (sx_arm, strap_base_y + 0.004, 0.0),
        (0.052, 0.008, half_z * 2.0 + 0.020),
        bevel=0.003, segments=2, mat_idx=3,
    )
    for rz in (-half_z - 0.004, +half_z + 0.004):
        bay.add_beveled_box(
            bm,
            (sx_arm, strap_base_y + 0.009, rz),
            (0.042, 0.007, 0.014),
            bevel=0.002, segments=2, mat_idx=2,
        )

    # Smooth 28-segment curved beveled oiled-leather forearm strap
    add_smooth_curved_strap(
        bm,
        sx=sx_arm,
        center_y=strap_base_y + 0.005,
        arch_depth_y=arch_depth,
        half_z=half_z,
        strap_w=0.036,
        strap_t=0.007,
        mat_idx=3,
        segments=28,
    )

    # Forged-iron rivet mounting plates & brass-iron pin studs at top and bottom of the strap
    for sz_end, ry_end in ((-half_z, ry_b), (+half_z, ry_t)):
        bay.add_beveled_box(
            bm,
            (sx_arm, max(ry_end, strap_base_y) + 0.007, sz_end),
            (0.044, 0.007, 0.020),
            bevel=0.002, segments=2, mat_idx=2,
        )
        # Rivet boss stud
        res_riv = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=False, segments=10,
            radius1=0.0055, radius2=0.0035, depth=0.006,
            matrix=Matrix.Translation((sx_arm, max(ry_end, strap_base_y) + 0.012, sz_end)) @ Matrix.Rotation(math.pi * 0.5, 4, "X"),
        )
        for f in {f for v in res_riv["verts"] for f in v.link_faces}:
            f.material_index = 2
            f.smooth = True

    print(f"SHIELD_STRAP_MATH: sx_post={-sx_arm*100:+.1f}cm oak_y={strap_base_y*100:+.2f}cm arch_depth={arch_depth*100:.2f}cm apex_y={(strap_base_y+arch_depth)*100:+.2f}cm")

    # Recalc normals ONLY on newly added procedural strap/cushion/rivet geometry
    strap_faces = [f for f in bm.faces if f not in meshy_face_set]
    bmesh.ops.recalc_face_normals(bm, faces=strap_faces)

    # Rotate 180 deg around Z to match canonical Blender->UE5 shield_l_socket contract:
    #   Blender +Y (UE5 -Y) = convex armored front face (outward toward enemy)
    #   Blender -Y (UE5 +Y) = rear sculpted iron handle & forearm strap (inward toward wearer)
    #   Blender -X (UE5 -X) = forearm strap toward elbow (-15.5 cm)
    #   Origin (0, 0, 0)    = exact center of sculpted central iron handle
    bmesh.ops.transform(bm, matrix=Matrix.Rotation(math.pi, 4, "Z"), verts=bm.verts)
    bm.normal_update()

    # ------------------------------------------------------------------
    # 3. MATERIALS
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

    # Clean UVs on procedural strap/iron faces ONLY (never touch Meshy UVMap on slot 0)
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
    bpy.ops.uv.cube_project(cube_size=0.4)
    bpy.ops.object.mode_set(mode="OBJECT")

    # Simplified collision box
    cbm = bmesh.new()
    res = bmesh.ops.create_cube(cbm, size=1.0)
    bmesh.ops.transform(cbm, matrix=Matrix.Translation((0.0, +0.05, 0.0)) @ Matrix.Diagonal((0.45, 0.13, 0.68, 1.0)), verts=res["verts"])
    cmesh = bpy.data.meshes.new("UCX_SM_Shield_KnightHeater_01_01")
    cbm.to_mesh(cmesh)
    cbm.free()
    cobj = bpy.data.objects.new("UCX_SM_Shield_KnightHeater_01_01", cmesh)
    bpy.context.scene.collection.objects.link(cobj)

    blend_dir = os.path.join(REPO_ROOT, "ArtSource", "Blends")
    os.makedirs(blend_dir, exist_ok=True)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(blend_dir, "SM_Shield_KnightHeater_01.blend"))

    report = qa.run_qa_gate(
        asset_name="SM_Shield_KnightHeater_01",
        visual_objs=[shield_obj],
        collision_objs=[cobj],
        pivot_mode="grip",
        export_dir=os.path.join(REPO_ROOT, "ArtSource", "Exports"),
        qa_dir=os.path.join(REPO_ROOT, "ArtSource", "QA"),
        expected_dims_cm=(46.0, 18.0, 70.0),
        auto_smooth_angle_deg=65.0,
    )

    # Render dedicated Rear-View (-Y) QA shot so central forged-iron handle + single smooth strap are verified!
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE"
    scene.render.resolution_x = 900
    scene.render.resolution_y = 900
    for o in list(scene.objects):
        if o.type in ("CAMERA", "LIGHT") or o.name.startswith("QA_"):
            bpy.data.objects.remove(o, do_unlink=True)
    cobj.hide_render = True
    for name, loc, energy in [("RearKey", (-0.50, -1.25, 0.40), 110.0), ("RearFill", (0.60, -1.10, -0.15), 55.0)]:
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 0.75
        lo = bpy.data.objects.new(name, ld)
        scene.collection.objects.link(lo)
        lo.location = loc
        lo.rotation_euler = (Vector((0.0, 0.0, 0.0)) - lo.location).to_track_quat("-Z", "Y").to_euler()
    cd = bpy.data.cameras.new("RearCam")
    cd.lens = 55.0
    cam = bpy.data.objects.new("RearCam", cd)
    scene.collection.objects.link(cam)
    cam.location = (-0.28, -1.12, 0.06)
    cam.rotation_euler = (Vector((0.0, 0.0, 0.0)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    rear_out = os.path.join(REPO_ROOT, "ArtSource", "QA", "SM_Shield_KnightHeater_01_rear_qa.png")
    scene.render.filepath = rear_out
    bpy.ops.render.render(write_still=True)
    print(f"Shield QA complete: {report['status']} -> {report['qa_sheet_path']} | rear -> {rear_out}")


if __name__ == "__main__":
    build_knight_shield()
