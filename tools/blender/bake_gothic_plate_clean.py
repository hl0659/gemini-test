#!/usr/bin/env python3
"""
Ashen Spire — Clean Notch B PBR Pipeline for GothicPlate (SKM_Enemy_Swordsman) & GothicGauntlets
------------------------------------------------------------------------------------------------
Exports clean, hole-free GothicPlate low-poly (from paid Meshy enemy_knight_v1 via
SKM_Enemy_Swordsman.blend preserving native continuous 2K Meshy UVs), bakes GPU Cycles
self-AO directly onto the native 2K UV layout, converts Meshy normal to DirectX -Y, and
calibrates GothicPlate into Ashen Spire Notch B forged-steel / aged-bronze / worn-leather bands.
(GothicGauntlets is already baked & Notch B calibrated in ArtSource/Textures/Golden/GothicGauntlets.)
"""

from __future__ import annotations

import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector

SCRIPT_DIR = Path(__file__).resolve().parent
REPO_ROOT = SCRIPT_DIR.parents[1]
sys.path.insert(0, str(SCRIPT_DIR))
import bake_meshy_golden as bmg


def _calibrate_notch_b(d_u8, n_gl_u8, ao_u8, r_u8, m_u8, target_steel_luma=0.35, max_n_xy_std=34.0):
    """Calibrate 2K PBR channels into Ashen Spire Notch B forged-steel + aged-bronze + worn-leather."""
    d_f = d_u8.astype(np.float32) / 255.0
    ao_f = ao_u8.astype(np.float32) / 255.0
    r_f = r_u8.astype(np.float32) / 255.0
    m_f = m_u8.astype(np.float32) / 255.0

    valid = (d_u8.max(axis=-1) > 4)
    is_metal = np.clip((m_f - 0.35) / 0.30, 0.0, 1.0)
    warmth = np.clip((d_f[..., 0] - d_f[..., 2] - 0.025) / 0.10, 0.0, 1.0)
    is_steel = is_metal * (1.0 - warmth * 0.85)

    steel_sel = valid & (is_steel > 0.5)
    luma = 0.2126 * d_f[..., 0] + 0.7152 * d_f[..., 1] + 0.0722 * d_f[..., 2]
    cur_steel_luma = float(luma[steel_sel].mean()) if steel_sel.any() else 0.24
    steel_gain = float(np.clip(target_steel_luma / max(cur_steel_luma, 0.08), 1.05, 1.75))

    steel_rgb = np.stack([
        d_f[..., 0] * steel_gain * 0.94,
        d_f[..., 1] * steel_gain * 0.99,
        d_f[..., 2] * steel_gain * 1.07,
    ], axis=-1)
    bronze_rgb = np.stack([
        d_f[..., 0] * 1.32,
        d_f[..., 1] * 1.22,
        d_f[..., 2] * 1.02,
    ], axis=-1)
    leather_rgb = np.clip(d_f * 1.25 + 0.025, 0.0, 0.55)

    w_steel = is_steel[..., None]
    w_bronze = (is_metal * warmth * 0.85)[..., None]
    w_leather = np.clip(1.0 - w_steel - w_bronze, 0.0, 1.0)
    d_cal = np.clip(steel_rgb * w_steel + bronze_rgb * w_bronze + leather_rgb * w_leather, 0.10, 0.68)
    d_out = np.clip(np.round(d_cal * 255.0), 0, 255).astype(np.uint8)

    ao_p95 = float(np.percentile(ao_f[valid], 95)) if valid.any() else 0.95
    ao_clean = np.clip(ao_f / max(ao_p95, 0.45), 0.28, 1.0)
    ao_out = np.clip(np.round(ao_clean * 255.0), 0, 255).astype(np.uint8)

    r_steel = np.clip(r_f * 0.92 + (1.0 - ao_clean) * 0.12, 0.28, 0.52)
    r_leather = np.clip(r_f * 1.05 + 0.14 + (1.0 - ao_clean) * 0.08, 0.56, 0.82)
    r_cal = r_steel * is_metal + r_leather * (1.0 - is_metal)
    r_out = np.clip(np.round(r_cal * 255.0), 0, 255).astype(np.uint8)

    m_cal = np.where(m_f > 0.40, np.clip(0.72 + (m_f - 0.40) * 0.42, 0.72, 0.90), np.clip(m_f * 0.20, 0.0, 0.08))
    m_out = np.clip(np.round(m_cal * 255.0), 0, 255).astype(np.uint8)

    # Convert Meshy OpenGL (+Y) normal -> UE5 DirectX (-Y) normal + add gentle detail lift while keeping std <= max_n_xy_std
    n_f = n_gl_u8.astype(np.float32)
    nx = (n_f[..., 0] - 127.5) / 127.5
    ny = -((n_f[..., 1] - 127.5) / 127.5)  # flip Y for DirectX UE5!
    cur_std = float(0.5 * (n_f[..., 0][valid].std() + n_f[..., 1][valid].std())) if valid.any() else 12.0
    if cur_std > max_n_xy_std:
        sc = max_n_xy_std / cur_std
        nx *= sc; ny *= sc
    elif cur_std < 14.0 and cur_std > 1.0:
        # Gently boost subtle Meshy micro-normal detail (~2x) so forged steel hammer & flute micro-edges catch light cleanly
        sc = min(2.2, 18.0 / cur_std)
        nx = np.clip(nx * sc, -0.85, 0.85)
        ny = np.clip(ny * sc, -0.85, 0.85)
    nz_new = np.sqrt(np.clip(1.0 - np.clip(nx * nx + ny * ny, 0.0, 0.90), 0.10, 1.0))
    n_dx_out = np.stack([
        np.clip(np.round(nx * 127.5 + 127.5), 0, 255),
        np.clip(np.round(ny * 127.5 + 127.5), 0, 255),
        np.clip(np.round(nz_new * 127.5 + 127.5), 128, 255),
    ], axis=-1).astype(np.uint8)
    n_gl_out = n_dx_out.copy()
    n_gl_out[..., 1] = 255 - n_gl_out[..., 1]

    arm_out = np.stack([ao_out, r_out, m_out], axis=-1)
    new_n_std = float(0.5 * (n_dx_out[..., 0][valid].std() + n_dx_out[..., 1][valid].std())) if valid.any() else 0.0
    steel_rgb_mean = d_out[steel_sel].mean(axis=0) if steel_sel.any() else d_out[valid].mean(axis=0)
    steel_r_mean = float(r_out[steel_sel].mean() / 255.0) if steel_sel.any() else float(r_out[valid].mean() / 255.0)
    stats = {
        "steel_srgb": [round(float(x), 1) for x in steel_rgb_mean],
        "steel_hex": "#{:02X}{:02X}{:02X}".format(*[int(round(x)) for x in steel_rgb_mean]),
        "steel_rough_mean": round(steel_r_mean, 3),
        "ao_mean": round(float(ao_out[valid].mean()), 1),
        "normal_xy_std": round(new_n_std, 1),
    }
    return d_out, n_dx_out, n_gl_out, arm_out, stats


def main():
    blend_path = (REPO_ROOT / "ArtSource" / "Blends" / "SKM_Enemy_Swordsman.blend").resolve()
    src_tex_dir = (REPO_ROOT / "ArtSource" / "Meshy" / "enemy_knight_v1" / "Meshy_AI_model_20261203_image-to-3d-texture_fbx").resolve()
    tex_dir = (REPO_ROOT / "ArtSource" / "Textures" / "Golden" / "GothicPlate").resolve()
    qa_dir = (REPO_ROOT / "ArtSource" / "QA").resolve()
    out_fbx = (REPO_ROOT / "ArtSource" / "Meshy" / "enemy_knight_v1" / "SM_GothicPlate_BakedLow.fbx").resolve()
    tex_dir.mkdir(parents=True, exist_ok=True)
    qa_dir.mkdir(parents=True, exist_ok=True)
    out_fbx.parent.mkdir(parents=True, exist_ok=True)

    bpy.ops.wm.open_mainfile(filepath=str(blend_path))
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    bmg.configure_cycles_gpu(scene)

    # Keep ONLY the 4 clean sculpted armor shells (exclude SKM_Rival_BaseBody mannequin & merged duplicate)
    part_names = ("SKM_Rival_Cuirass", "SKM_Rival_Arms", "SKM_Rival_Greaves", "SKM_Rival_Helm")
    parts = [bpy.data.objects[n] for n in part_names if n in bpy.data.objects]
    if not parts:
        raise RuntimeError(f"Missing armor parts in {blend_path}")

    for o in list(bpy.data.objects):
        if o not in parts:
            bpy.data.objects.remove(o, do_unlink=True)

    # Clear armature modifiers/parents and apply world transforms cleanly
    for p in parts:
        p.modifiers.clear()
        p.parent = None
        p.vertex_groups.clear()
        p.hide_viewport = False
        p.hide_render = False
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = "SM_GothicPlate"

    # Check facing: in SKM_Enemy_Swordsman.blend, front faces +Y -> rotate 180 deg Z so front faces -Y (matching John!)
    vs = [v.co for v in obj.data.vertices]
    zmin, zmax = min(v.z for v in vs), max(v.z for v in vs)
    foot_ys = [v.y for v in vs if v.z < zmin + 0.08 * (zmax - zmin)]
    # Toes extend toward facing direction; if max(foot_ys) > abs(min(foot_ys)), front is +Y -> rotate 180 Z
    if max(foot_ys) > abs(min(foot_ys)):
        obj.data.transform(Euler((0.0, 0.0, math.pi), "XYZ").to_matrix().to_4x4())
        print("[ORIENT] Rotated SKM_Enemy_Swordsman +180 Z so front faces -Y (matching John)")

    # Normalize to Z=0, centered X/Y, height = 1.92 m
    vs = [v.co for v in obj.data.vertices]
    min_x, max_x = min(v.x for v in vs), max(v.x for v in vs)
    min_y, max_y = min(v.y for v in vs), max(v.y for v in vs)
    min_z, max_z = min(v.z for v in vs), max(v.z for v in vs)
    sf = 1.92 / max(1e-5, max_z - min_z)
    cx, cy = 0.5 * (min_x + max_x), 0.5 * (min_y + max_y)
    obj.data.transform(Matrix.Diagonal((sf, sf, sf, 1.0)) @ Matrix.Translation(Vector((-cx, -cy, -min_z))))
    obj.data.polygons.foreach_set("use_smooth", [True] * len(obj.data.polygons))
    obj.data.update()
    print(f"[CLEAN-MESH] SM_GothicPlate: verts={len(obj.data.vertices):,} polys={len(obj.data.polygons):,} dims={[round(d,3) for d in obj.dimensions]}", flush=True)

    # Bake true GPU Cycles self-AO directly onto the native continuous 2K Meshy UV map!
    sz = 2048
    t_ao = bmg.make_bake_target_image("Bake_SelfAO", sz, is_data=True)
    ao_mat = bpy.data.materials.new("SelfAOBakeMat")
    ao_mat.use_nodes = True
    nt = ao_mat.node_tree
    nt.nodes.clear()
    out_n = nt.nodes.new("ShaderNodeOutputMaterial")
    emit_n = nt.nodes.new("ShaderNodeEmission")
    emit_n.inputs["Strength"].default_value = 1.0
    ao_n = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao_n.samples = 32
    ao_n.only_local = True
    ao_n.inputs["Distance"].default_value = 0.16
    nt.links.new(ao_n.outputs["AO"], emit_n.inputs["Color"])
    nt.links.new(emit_n.outputs["Emission"], out_n.inputs["Surface"])

    tgt = nt.nodes.new("ShaderNodeTexImage")
    tgt.image = t_ao
    for n in nt.nodes:
        n.select = False
    tgt.select = True
    nt.nodes.active = tgt

    obj.data.materials.clear()
    obj.data.materials.append(ao_mat)

    scene.cycles.samples = 16
    scene.render.bake.use_selected_to_active = False
    scene.render.bake.use_clear = True
    scene.render.bake.margin = 16
    scene.render.bake.margin_type = "EXTEND"
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.bake(type="EMIT")
    ao_u8 = bmg.image_to_numpy_u8(t_ao)[..., 0]

    # Load native 2K Meshy PBR source maps & calibrate cleanly to Notch B!
    d_raw = bmg.load_png_u8(src_tex_dir / "Meshy_AI_model_20261203_image-to-3d-texture.png")
    n_raw = bmg.load_png_u8(src_tex_dir / "Meshy_AI_model_20261203_image-to-3d-texture_normal.png")
    r_raw = bmg.load_png_u8(src_tex_dir / "Meshy_AI_model_20261203_image-to-3d-texture_roughness.png")[..., 0]
    m_raw = bmg.load_png_u8(src_tex_dir / "Meshy_AI_model_20261203_image-to-3d-texture_metallic.png")[..., 0]

    d_out, n_dx_out, n_gl_out, arm_out, stats = _calibrate_notch_b(d_raw, n_raw, ao_u8, r_raw, m_raw)

    d_path = tex_dir / "T_Ashen_GothicPlate_D.png"
    n_dx_path = tex_dir / "T_Ashen_GothicPlate_N.png"
    n_gl_path = tex_dir / "T_Ashen_GothicPlate_N_GL_preview.png"
    arm_path = tex_dir / "T_Ashen_GothicPlate_ARM.png"

    bmg.save_png(d_out, d_path)
    bmg.save_png(n_dx_out, n_dx_path)
    bmg.save_png(n_gl_out, n_gl_path)
    bmg.save_png(arm_out, arm_path)
    bmg.save_pbr_map_sheet(d_out, arm_out[..., 0], n_dx_out, arm_out[..., 1], qa_dir / "GothicPlate_pbr_maps.png")
    print(f"[NOTCH-B CAL] GothicPlate: {stats}", flush=True)

    # Bind preview material & export clean -Y facing FBX in 1:1 meters for onboard_gear.py
    bmg.setup_preview_material(obj, "MI_Ashen_GothicPlate", d_path, n_gl_path, arm_path)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(
        filepath=str(out_fbx),
        use_selection=True,
        global_scale=1.0,
        apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_NONE",
        axis_forward="-Z",
        axis_up="Y",
        mesh_smooth_type="FACE",
        use_tspace=True,
        bake_anim=False,
        path_mode="STRIP",
    )
    print(f"[EXPORT] Saved clean hole-free FBX: {out_fbx}", flush=True)

    # Rotate +180 Z only for studio turntable camera (which shoots from +Y)
    obj.rotation_euler = (0.0, 0.0, math.pi)
    bpy.context.view_layer.update()
    bmg.render_studio_sheet(obj, qa_dir / "GothicPlate_studio_blender.png", "GothicPlate")
    print(f"GOTHIC_PLATE_SWORDSMAN_BAKE_OK {stats}", flush=True)


if __name__ == "__main__":
    main()
