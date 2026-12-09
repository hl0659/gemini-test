"""Onboard Hayden's Hyper3D sculpted Goblin Shaman Staff into game-ready UE 5.9 FBX + 2K PBR/Emissive textures.

Reads:
  ArtSource/Meshy/hyper3d goblin test staff(textured)/base.fbx + texture_{diffuse,normal,roughness,metallic,emissive}.png

Writes:
  ArtSource/Exports/Weapons/SM_Weapon_GoblinShamanStaff_01.fbx  (148 cm, grip at (0,0,0), +Z toward totem crystal, + UCX_)
  ArtSource/Exports/Weapons/ShamanStaffTextures/T_GoblinShamanStaff_{D,N,ARM,E}.png
  ArtSource/QA/Goblin_ShamanStaff_preview.png
"""
from __future__ import annotations

import math
import os
import sys
import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from ashen_paths import repo_path

SRC_DIR = str(repo_path("ArtSource", "Meshy", "hyper3d goblin test staff(textured)"))
SRC_FBX = os.path.join(SRC_DIR, "base.fbx")
OUT_FBX = str(repo_path("ArtSource", "Exports", "Weapons", "SM_Weapon_GoblinShamanStaff_01.fbx"))
OUT_TEX_DIR = str(repo_path("ArtSource", "Exports", "Weapons", "ShamanStaffTextures"))
PREVIEW_PNG = str(repo_path("ArtSource", "QA", "Goblin_ShamanStaff_preview.png"))

TARGET_HEIGHT_M = 1.48  # ~148 cm iconic wizard staff on 145 cm hunched Goblin Shaman
GRIP_HEIGHT_FRAC = 0.42  # grip hand sits right on the wrapped leather section below the totem crest


def _load_rgba_np(path: str) -> tuple[np.ndarray, int, int]:
    im = bpy.data.images.load(path, check_existing=False)
    w, h = int(im.size[0]), int(im.size[1])
    arr = np.empty(w * h * 4, dtype=np.float32)
    im.pixels.foreach_get(arr)
    arr = arr.reshape((h, w, 4))
    bpy.data.images.remove(im)
    return arr, w, h


def _save_rgba_np(arr: np.ndarray, out_path: str, is_srgb: bool) -> None:
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    h, w, _ = arr.shape
    im = bpy.data.images.new(os.path.basename(out_path), width=w, height=h, alpha=False, float_buffer=False)
    im.colorspace_settings.name = "sRGB" if is_srgb else "Non-Color"
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(arr[:, :, :3], 0.0, 1.0)
    im.pixels.foreach_set(rgba.ravel())
    im.filepath_raw = out_path
    im.file_format = "PNG"
    im.save()
    bpy.data.images.remove(im)


def _prepare_textures() -> tuple[np.ndarray, int, int]:
    os.makedirs(OUT_TEX_DIR, exist_ok=True)
    diff, w, h = _load_rgba_np(os.path.join(SRC_DIR, "texture_diffuse.png"))
    norm, _, _ = _load_rgba_np(os.path.join(SRC_DIR, "texture_normal.png"))
    rough, _, _ = _load_rgba_np(os.path.join(SRC_DIR, "texture_roughness.png"))
    metal, _, _ = _load_rgba_np(os.path.join(SRC_DIR, "texture_metallic.png"))
    emis, ew, eh = _load_rgba_np(os.path.join(SRC_DIR, "texture_emissive.png"))

    # Hyper3D exports OpenGL tangent normals (+Y up) -> flip G channel for Unreal DirectX normals (-Y)
    norm_dx = norm.copy()
    norm_dx[:, :, 1] = 1.0 - norm_dx[:, :, 1]

    # Pack ARM: R=AO (1.0), G=Roughness, B=Metallic
    arm = np.ones((h, w, 4), dtype=np.float32)
    arm[:, :, 0] = 1.0
    arm[:, :, 1] = rough[:, :, 0]
    arm[:, :, 2] = metal[:, :, 0]

    _save_rgba_np(diff, os.path.join(OUT_TEX_DIR, "T_GoblinShamanStaff_D.png"), is_srgb=True)
    _save_rgba_np(norm_dx, os.path.join(OUT_TEX_DIR, "T_GoblinShamanStaff_N.png"), is_srgb=False)
    _save_rgba_np(arm, os.path.join(OUT_TEX_DIR, "T_GoblinShamanStaff_ARM.png"), is_srgb=False)
    _save_rgba_np(emis, os.path.join(OUT_TEX_DIR, "T_GoblinShamanStaff_E.png"), is_srgb=True)
    return emis, ew, eh


def _build_convex_ucx(src_obj: bpy.types.Object) -> bpy.types.Object:
    bm = bmesh.new()
    for v in src_obj.data.vertices:
        bm.verts.new(v.co)
    bm.verts.ensure_lookup_table()
    bmesh.ops.convex_hull(bm, input=list(bm.verts))
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new("UCX_SM_Weapon_GoblinShamanStaff_01")
    bm.to_mesh(mesh)
    bm.free()
    ucx = bpy.data.objects.new("UCX_SM_Weapon_GoblinShamanStaff_01", mesh)
    bpy.context.collection.objects.link(ucx)
    return ucx


def _render_preview(staff_obj: bpy.types.Object) -> None:
    scene = bpy.context.scene
    scene.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items.keys() else "BLENDER_EEVEE"
    scene.render.resolution_x = 1024
    scene.render.resolution_y = 1024
    scene.render.filepath = PREVIEW_PNG

    # Build real PBR + Emissive shader for Blender preview
    mat = bpy.data.materials.new("Preview_ShamanStaff")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tex_d = nt.nodes.new("ShaderNodeTexImage")
    tex_d.image = bpy.data.images.load(os.path.join(SRC_DIR, "texture_diffuse.png"))
    nt.links.new(tex_d.outputs["Color"], bsdf.inputs["Base Color"])

    tex_r = nt.nodes.new("ShaderNodeTexImage")
    tex_r.image = bpy.data.images.load(os.path.join(SRC_DIR, "texture_roughness.png"))
    tex_r.image.colorspace_settings.name = "Non-Color"
    nt.links.new(tex_r.outputs["Color"], bsdf.inputs["Roughness"])

    tex_e = nt.nodes.new("ShaderNodeTexImage")
    tex_e.image = bpy.data.images.load(os.path.join(SRC_DIR, "texture_emissive.png"))
    nt.links.new(tex_e.outputs["Color"], bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = 3.5

    staff_obj.data.materials.clear()
    staff_obj.data.materials.append(mat)

    # Duplicate rotated 90 deg beside original so preview shows BOTH front and side silhouettes
    side_copy = staff_obj.copy()
    side_copy.data = staff_obj.data
    bpy.context.collection.objects.link(side_copy)
    staff_obj.location = (-0.28, 0.0, 0.0)
    side_copy.location = (0.28, 0.0, 0.0)
    side_copy.rotation_euler = (0.0, 0.0, math.radians(90.0))

    cam_data = bpy.data.cameras.new("Cam")
    cam = bpy.data.objects.new("Cam", cam_data)
    bpy.context.collection.objects.link(cam)
    cam.location = (0.0, -2.35, 0.16)
    cam.rotation_euler = (math.radians(90.0), 0.0, 0.0)
    scene.camera = cam

    for name, loc, energy in (
        ("Key", (1.6, -2.0, 1.4), 180.0),
        ("Fill", (-1.8, -1.6, 0.6), 90.0),
        ("Rim", (0.0, 1.8, 1.2), 110.0),
    ):
        ld = bpy.data.lights.new(name, type="AREA")
        ld.energy = energy
        ld.size = 1.2
        lo = bpy.data.objects.new(name, ld)
        bpy.context.collection.objects.link(lo)
        lo.location = loc
        direction = Vector((0.0, 0.0, 0.16)) - lo.location
        lo.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()

    if scene.world and scene.world.use_nodes:
        bg = scene.world.node_tree.nodes.get("Background")
        if bg:
            bg.inputs[0].default_value = (0.08, 0.08, 0.09, 1.0)

    os.makedirs(os.path.dirname(PREVIEW_PNG), exist_ok=True)
    bpy.ops.render.render(write_still=True)


def main() -> None:
    if not os.path.exists(SRC_FBX):
        raise RuntimeError(f"Missing Hyper3D source FBX: {SRC_FBX}")

    bpy.ops.wm.read_factory_settings(use_empty=True)
    emis_arr, ew, eh = _prepare_textures()

    bpy.ops.import_scene.fbx(filepath=SRC_FBX)
    meshes = [o for o in bpy.data.objects if o.type == "MESH"]
    if len(meshes) != 1:
        raise RuntimeError(f"Expected 1 mesh in {SRC_FBX}, got {len(meshes)}")
    obj = meshes[0]

    # Bake object transform directly into vertices so origin/rotation/scale are clean identity
    bpy.context.view_layer.update()
    mw = obj.matrix_world.copy()
    obj.data.transform(mw)
    obj.matrix_world = Matrix.Identity(4)

    pts = [v.co.copy() for v in obj.data.vertices]
    zmin = min(p.z for p in pts)
    zmax = max(p.z for p in pts)
    orig_h = max(1e-4, zmax - zmin)
    scale = TARGET_HEIGHT_M / orig_h

    # Find shaft center around grip height (35%..43% of height) so the hand wraps cleanly around the shaft!
    z_g0 = zmin + orig_h * (GRIP_HEIGHT_FRAC - 0.04)
    z_g1 = zmin + orig_h * (GRIP_HEIGHT_FRAC + 0.04)
    grip_pts = [p for p in pts if z_g0 <= p.z <= z_g1]
    if not grip_pts:
        raise RuntimeError("No vertices found in shaft grip band")
    gx = sum(p.x for p in grip_pts) / len(grip_pts)
    gy = sum(p.y for p in grip_pts) / len(grip_pts)
    gz = zmin + orig_h * GRIP_HEIGHT_FRAC

    # Translate grip to (0,0,0), rotate +90 deg around Z so the crooked crystal + skull crest reads broadside-forward,
    # and scale uniformly to TARGET_HEIGHT_M.
    rot_z90 = Matrix.Rotation(math.radians(90.0), 4, "Z")
    for v in obj.data.vertices:
        v.co = (rot_z90 @ (v.co - Vector((gx, gy, gz)))) * scale
    obj.data.update()

    # Measure glowing emissive crystal centroid from UV lookup against texture_emissive.png
    uv_layer = obj.data.uv_layers.active.data if obj.data.uv_layers.active else None
    emis_pts = []
    if uv_layer is not None:
        for poly in obj.data.polygons:
            for li in poly.loop_indices:
                uv = uv_layer[li].uv
                px = int(min(ew - 1, max(0, round(uv.x * (ew - 1)))))
                py = int(min(eh - 1, max(0, round(uv.y * (eh - 1)))))
                lum = float(emis_arr[py, px, 0] + emis_arr[py, px, 1] + emis_arr[py, px, 2])
                if lum > 0.25:
                    vi = obj.data.loops[li].vertex_index
                    emis_pts.append(obj.data.vertices[vi].co.copy())
    if emis_pts:
        crystal_z_cm = (sum(p.z for p in emis_pts) / len(emis_pts)) * 100.0
    else:
        crystal_z_cm = max(v.co.z for v in obj.data.vertices) * 100.0 - 12.0

    # Assign a single clean material slot matching our UE material name
    mat = bpy.data.materials.new("MI_GoblinShamanStaff")
    obj.data.materials.clear()
    obj.data.materials.append(mat)
    obj.name = "SM_Weapon_GoblinShamanStaff_01"
    obj.data.name = "SM_Weapon_GoblinShamanStaff_01"

    ucx = _build_convex_ucx(obj)

    # Export clean FBX (mesh + UCX_)
    os.makedirs(os.path.dirname(OUT_FBX), exist_ok=True)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    ucx.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=OUT_FBX,
        use_selection=True,
        object_types={"MESH"},
        apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Y",
        axis_up="Z",
        mesh_smooth_type="FACE",
        use_mesh_modifiers=True,
        add_leaf_bones=False,
        bake_anim=False,
    )

    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    tris = sum(max(1, len(p.vertices) - 2) for p in obj.data.polygons)
    print(
        f"HYPER3D_SHAMAN_STAFF_OK tris={tris} "
        f"bbox_cm=({(max(xs)-min(xs))*100:.1f}x{(max(ys)-min(ys))*100:.1f}x{(max(zs)-min(zs))*100:.1f}) "
        f"z_cm=[{min(zs)*100:.1f}..{max(zs)*100:.1f}] crystal_z_cm={crystal_z_cm:.1f} emis_samples={len(emis_pts)}"
    )

    # Remove UCX before rendering visual preview
    bpy.data.objects.remove(ucx, do_unlink=True)
    _render_preview(obj)


if __name__ == "__main__":
    main()
