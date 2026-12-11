#!/usr/bin/env python3
"""
Ashen Spire — Highland Troll Iron-Bound Monolith Maul (Blender 5.2)
--------------------------------------------------------------------
Replaces the untextured Forma placeholder SM_Weapon_TrollMaul_01 with a grounded,
dark-fantasy brutal cave-troll stone war-maul with real 2K Cycles-baked PBR maps
(Albedo, DirectX -Y Normal, ARM) and a clean convex UCX collision hull:
  - Follows tools/pipeline/socket_contract.json (`weapon_r_socket`):
      * Origin (0, 0, 0) = right-hand grip center
      * Haft along -Z (-34 cm) .. +Z (+142 cm), thick 9.6 cm grip diameter (rx=4.8 cm)
        so a 232 cm Highland Troll's clenched 5-finger fist truly wraps the haft
      * Massive rough-hewn dark highland basalt monolith head centered at Z = +116 cm
        (54 cm wide along +X/-X, 34 cm thick, 38 cm tall) bound by hammered blackened iron
        straps, iron rivets, and forged impact spikes along +X/-X
  - Outputs:
      * ArtSource/Exports/Weapons/SM_Weapon_TrollMaul_01.fbx (with UCX_SM_Weapon_TrollMaul_01_01)
      * ArtSource/Exports/Weapons/TrollMaulTextures/T_TrollMaul_{D,N,ARM}.png (2K PBR)
      * ArtSource/QA/TrollMaul_preview.png
"""
from __future__ import annotations

import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_REPO = os.path.abspath(os.path.join(_TOOLS_BLENDER, "..", ".."))
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)

from lib.ue5_fbx_export import export_static_mesh_fbx

REPO_ROOT = Path(_REPO)
OUT_DIR = REPO_ROOT / "ArtSource" / "Exports" / "Weapons"
TEX_DIR = OUT_DIR / "TrollMaulTextures"
QA_DIR = REPO_ROOT / "ArtSource" / "QA"


def _noise_hash(x: float, y: float, z: float, seed: float = 0.0) -> float:
    return math.sin(x * 13.7 + y * 29.3 + z * 41.1 + seed) * math.cos(x * 19.1 - y * 17.7 + z * 23.9 - seed * 0.7)


def make_procedural_wood_mat() -> bpy.types.Material:
    mat = bpy.data.materials.new("MI_TrollMaul_Wood")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    mp.inputs["Scale"].default_value = (14.0, 14.0, 2.2)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])

    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value = 4.5
    n1.inputs["Detail"].default_value = 10.0
    n1.inputs["Roughness"].default_value = 0.68
    nt.links.new(mp.outputs["Vector"], n1.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.28
    ramp.color_ramp.elements[0].color = (0.048, 0.032, 0.020, 1.0)
    ramp.color_ramp.elements[1].position = 0.76
    ramp.color_ramp.elements[1].color = (0.145, 0.098, 0.062, 1.0)
    nt.links.new(n1.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

    r_map = nt.nodes.new("ShaderNodeMapRange")
    r_map.inputs["From Min"].default_value = 0.0
    r_map.inputs["From Max"].default_value = 1.0
    r_map.inputs["To Min"].default_value = 0.68
    r_map.inputs["To Max"].default_value = 0.90
    nt.links.new(n1.outputs["Fac"], r_map.inputs["Value"])
    nt.links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.0

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.45
    bump.inputs["Distance"].default_value = 0.008
    nt.links.new(n1.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_procedural_leather_mat() -> bpy.types.Material:
    mat = bpy.data.materials.new("MI_TrollMaul_Leather")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value = 26.0
    n1.inputs["Detail"].default_value = 8.0
    n1.inputs["Roughness"].default_value = 0.65
    nt.links.new(tc.outputs["Object"], n1.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.25
    ramp.color_ramp.elements[0].color = (0.045, 0.028, 0.018, 1.0)
    ramp.color_ramp.elements[1].position = 0.80
    ramp.color_ramp.elements[1].color = (0.115, 0.072, 0.044, 1.0)
    nt.links.new(n1.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.72
    bsdf.inputs["Metallic"].default_value = 0.0

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.30
    bump.inputs["Distance"].default_value = 0.005
    nt.links.new(n1.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_procedural_stone_mat() -> bpy.types.Material:
    mat = bpy.data.materials.new("MI_TrollMaul_Stone")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value = 11.0
    n1.inputs["Detail"].default_value = 12.0
    n1.inputs["Roughness"].default_value = 0.74
    nt.links.new(tc.outputs["Object"], n1.inputs["Vector"])

    vor = nt.nodes.new("ShaderNodeTexVoronoi")
    vor.feature = "DISTANCE_TO_EDGE"
    vor.inputs["Scale"].default_value = 9.0
    nt.links.new(tc.outputs["Object"], vor.inputs["Vector"])

    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "FLOAT"
    mix.inputs["Factor"].default_value = 0.35
    nt.links.new(n1.outputs["Fac"], mix.inputs["A"])
    nt.links.new(vor.outputs["Distance"], mix.inputs["B"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.15
    ramp.color_ramp.elements[0].color = (0.032, 0.035, 0.038, 1.0)
    e_mid = ramp.color_ramp.elements.new(0.55)
    e_mid.color = (0.078, 0.082, 0.088, 1.0)
    ramp.color_ramp.elements[2].position = 0.88
    ramp.color_ramp.elements[2].color = (0.140, 0.142, 0.140, 1.0)
    nt.links.new(mix.outputs["Result"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

    r_map = nt.nodes.new("ShaderNodeMapRange")
    r_map.inputs["From Min"].default_value = 0.0
    r_map.inputs["From Max"].default_value = 1.0
    r_map.inputs["To Min"].default_value = 0.72
    r_map.inputs["To Max"].default_value = 0.94
    nt.links.new(n1.outputs["Fac"], r_map.inputs["Value"])
    nt.links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.0

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.72
    bump.inputs["Distance"].default_value = 0.015
    nt.links.new(mix.outputs["Result"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def make_procedural_iron_mat() -> bpy.types.Material:
    mat = bpy.data.materials.new("MI_TrollMaul_Iron")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value = 20.0
    n1.inputs["Detail"].default_value = 10.0
    n1.inputs["Roughness"].default_value = 0.65
    nt.links.new(tc.outputs["Object"], n1.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.25
    ramp.color_ramp.elements[0].color = (0.042, 0.040, 0.042, 1.0)
    ramp.color_ramp.elements[1].position = 0.78
    ramp.color_ramp.elements[1].color = (0.145, 0.132, 0.120, 1.0)
    nt.links.new(n1.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Base Color"])

    r_map = nt.nodes.new("ShaderNodeMapRange")
    r_map.inputs["From Min"].default_value = 0.0
    r_map.inputs["From Max"].default_value = 1.0
    r_map.inputs["To Min"].default_value = 0.36
    r_map.inputs["To Max"].default_value = 0.62
    nt.links.new(n1.outputs["Fac"], r_map.inputs["Value"])
    nt.links.new(r_map.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.86

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.35
    bump.inputs["Distance"].default_value = 0.006
    nt.links.new(n1.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def add_gnarled_haft(bm: bmesh.types.BMesh):
    """Heavy oak tree-trunk haft from Z=-0.34 m to +1.42 m (grip at Z=0 has r=0.048 m -> 9.6 cm thick)."""
    stations = [
        (-0.34, 0.046, 0.044, 0.2),
        (-0.20, 0.050, 0.048, 0.7),
        ( 0.00, 0.048, 0.046, 1.2),
        ( 0.24, 0.050, 0.048, 1.8),
        ( 0.56, 0.055, 0.053, 2.5),
        ( 0.88, 0.062, 0.060, 3.1),
        ( 1.16, 0.068, 0.066, 3.7),
        ( 1.42, 0.058, 0.056, 4.3),
    ]
    n_seg = 18
    rings = []
    for z, rx, ry, seed in stations:
        ring = []
        for i in range(n_seg):
            a = 2.0 * math.pi * i / n_seg
            gnarl = 1.0 + 0.065 * math.sin(3.0 * a + seed) + 0.035 * math.cos(5.0 * a - seed)
            ring.append(bm.verts.new((rx * gnarl * math.cos(a), ry * gnarl * math.sin(a), z)))
        rings.append(ring)
    for k in range(len(rings) - 1):
        r0, r1 = rings[k], rings[k + 1]
        for i in range(n_seg):
            j = (i + 1) % n_seg
            f = bm.faces.new((r0[i], r0[j], r1[j], r1[i]))
            f.material_index = 0
    bm.faces.new(list(reversed(rings[0]))).material_index = 0
    bm.faces.new(rings[-1]).material_index = 0

    # Overlapping thick rawhide leather wraps across grip zone (Z = -0.18 .. +0.34 m)
    n_wraps = 14
    for k in range(n_wraps):
        t = (k + 0.5) / n_wraps
        z0 = -0.18 + t * 0.52
        tilt = math.radians(7.0 if k % 2 == 0 else -7.0)
        mat = Matrix.Translation((0.0, 0.0, z0)) @ Matrix.Rotation(tilt, 4, "Y")
        ret = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=False, segments=18,
            radius1=0.0535, radius2=0.0515, depth=0.034, matrix=mat,
        )
        for v in ret["verts"]:
            v.co.y *= 0.96
        for f in set(f for v in ret["verts"] for f in v.link_faces):
            f.material_index = 1


def add_monolith_stone_head(bm: bmesh.types.BMesh):
    """Chiseled, scarred highland basalt monolith boulder centered at Z=+1.16 m (54 cm wide along X)."""
    ret = bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
    verts = ret["verts"]
    for v in verts:
        p = v.co.copy()
        # Elongate into an octagonal/hewn hammer-block: 54 cm wide (X), 34 cm thick (Y), 38 cm tall (Z)
        # Flatten the +/-X strike faces slightly for unmistakable war-maul silhouette
        ax, ay, az = abs(p.x), abs(p.y), abs(p.z)
        x = math.copysign(min(1.0, ax ** 0.78), p.x) * 0.270
        y = math.copysign(min(1.0, ay ** 0.85), p.y) * 0.168
        z = math.copysign(min(1.0, az ** 0.85), p.z) * 0.192
        # Faceted craggy chiseling & battle chips
        crag = 0.014 * _noise_hash(p.x * 2.1, p.y * 2.3, p.z * 2.5, 1.3) + 0.007 * _noise_hash(p.x * 5.2, p.y * 4.8, p.z * 5.6, 3.1)
        scale_c = 1.0 + crag * 2.4
        v.co = Vector((x * scale_c, y * scale_c, z * scale_c + 1.16))
    for f in set(f for v in verts for f in v.link_faces):
        f.material_index = 2


def add_iron_bindings_and_spikes(bm: bmesh.types.BMesh):
    """Heavy hammered iron bands, collar sleeves, weighted pommel, and brutal strike spikes."""
    def mark_iron(verts):
        for f in set(f for v in verts for f in v.link_faces):
            f.material_index = 3

    # 3 heavy forged iron bands strapping the boulder head
    for bx, bw, by, bz in [
        (-0.145, 0.056, 0.358, 0.402),
        ( 0.000, 0.062, 0.376, 0.420),
        ( 0.145, 0.056, 0.358, 0.402),
    ]:
        ret = bmesh.ops.create_cube(bm, size=1.0, matrix=Matrix.Translation((bx, 0.0, 1.16)) @ Matrix.Diagonal((bw, by, bz, 1.0)))
        bev = bmesh.ops.bevel(bm, geom=list(set(e for v in ret["verts"] for e in v.link_edges)), offset=0.008, segments=2, affect="EDGES")
        mark_iron([v for v in bev["verts"] if v.is_valid])

    # Heavy rivets on the iron bands
    for bx in (-0.145, 0.0, 0.145):
        for sy in (-1.0, 1.0):
            for sz in (-0.12, 0.0, 0.12):
                ret = bmesh.ops.create_icosphere(
                    bm, subdivisions=1, radius=0.014,
                    matrix=Matrix.Translation((bx, sy * 0.186, 1.16 + sz)),
                )
                mark_iron(ret["verts"])

    # Forged top & bottom neck collars + pommel spike cap
    for zc, r1, r2, dp in [
        (0.92, 0.072, 0.088, 0.11),
        (1.42, 0.084, 0.068, 0.09),
        (1.52, 0.056, 0.012, 0.13),  # top finial spike
        (-0.36, 0.066, 0.058, 0.09), # heavy counterweight pommel
        (-0.43, 0.054, 0.014, 0.08),
    ]:
        ret = bmesh.ops.create_cone(
            bm, cap_ends=True, cap_tris=False, segments=12,
            radius1=r1, radius2=r2, depth=dp,
            matrix=Matrix.Translation((0.0, 0.0, zc)),
        )
        mark_iron(ret["verts"])

    # Brutal strike spikes on +X and -X faces
    for sx in (-1.0, 1.0):
        rot_y = Matrix.Rotation(sx * math.pi * 0.5, 4, "Y")
        # Central large spike + 2 flanking studs
        for dy, dz, r_base, length in [
            (0.0,   0.00, 0.048, 0.115),
            (0.0,   0.09, 0.024, 0.055),
            (0.0,  -0.09, 0.024, 0.055),
            (0.07,  0.00, 0.022, 0.050),
            (-0.07, 0.00, 0.022, 0.050),
        ]:
            pos = Vector((sx * (0.268 + length * 0.42), dy, 1.16 + dz))
            ret = bmesh.ops.create_cone(
                bm, cap_ends=True, cap_tris=False, segments=8,
                radius1=r_base, radius2=0.006, depth=length,
                matrix=Matrix.Translation(pos) @ rot_y,
            )
            mark_iron(ret["verts"])


def bake_maul_pbr_maps(obj: bpy.types.Object, tex_dir: Path, res: int = 2048):
    """Bake procedural wood/leather/stone/iron materials onto a single 2K PBR texture set (D, DX-Normal, ARM)."""
    tex_dir.mkdir(parents=True, exist_ok=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "CUDA"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = True
    scene.cycles.device = "GPU"
    scene.cycles.samples = 16
    scene.cycles.use_denoising = False

    def create_bake_img(name: str, is_data: bool) -> bpy.types.Image:
        img = bpy.data.images.new(name, width=res, height=res, alpha=False, float_buffer=False)
        img.colorspace_settings.name = "Non-Color" if is_data else "sRGB"
        return img

    def set_target_img_on_all_mats(img: bpy.types.Image):
        for mat in obj.data.materials:
            nt = mat.node_tree
            node = nt.nodes.get("__BAKE_TARGET__")
            if node is None:
                node = nt.nodes.new("ShaderNodeTexImage")
                node.name = "__BAKE_TARGET__"
            node.image = img
            for n in nt.nodes:
                n.select = False
            node.select = True
            nt.nodes.active = node

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    # 1. Albedo (DIFFUSE color only)
    img_d = create_bake_img("T_TrollMaul_D", is_data=False)
    set_target_img_on_all_mats(img_d)
    scene.render.bake.use_pass_direct = False
    scene.render.bake.use_pass_indirect = False
    scene.render.bake.use_pass_color = True
    scene.render.bake.margin = 12
    bpy.ops.object.bake(type="DIFFUSE")
    img_d.filepath_raw = str(tex_dir / "T_TrollMaul_D.png")
    img_d.file_format = "PNG"
    img_d.save()

    # 2. Normal (DirectX -Y)
    img_n = create_bake_img("T_TrollMaul_N", is_data=True)
    set_target_img_on_all_mats(img_n)
    scene.render.bake.normal_space = "TANGENT"
    scene.render.bake.normal_r = "POS_X"
    scene.render.bake.normal_g = "NEG_Y"  # DirectX UE5 convention
    scene.render.bake.normal_b = "POS_Z"
    bpy.ops.object.bake(type="NORMAL")
    img_n.filepath_raw = str(tex_dir / "T_TrollMaul_N.png")
    img_n.file_format = "PNG"
    img_n.save()

    # 3. Roughness, AO, Metallic -> packed ARM (R=AO, G=Roughness, B=Metallic)
    img_ao = create_bake_img("_tmp_ao", is_data=True)
    set_target_img_on_all_mats(img_ao)
    bpy.ops.object.bake(type="AO")

    img_r = create_bake_img("_tmp_rough", is_data=True)
    set_target_img_on_all_mats(img_r)
    bpy.ops.object.bake(type="ROUGHNESS")

    # Bake Metallic via temporary Emit swap
    saved_links = []
    for mat in obj.data.materials:
        nt = mat.node_tree
        out = [n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"][0]
        bsdf = [n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"][0]
        mval = float(bsdf.inputs["Metallic"].default_value)
        emit = nt.nodes.new("ShaderNodeEmission")
        emit.inputs["Color"].default_value = (mval, mval, mval, 1.0)
        saved_links.append((mat, out, bsdf, emit))
        nt.links.new(emit.outputs["Emission"], out.inputs["Surface"])

    img_m = create_bake_img("_tmp_metal", is_data=True)
    set_target_img_on_all_mats(img_m)
    bpy.ops.object.bake(type="EMIT")

    for mat, out, bsdf, emit in saved_links:
        nt = mat.node_tree
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        nt.nodes.remove(emit)

    arr_ao = np.array(img_ao.pixels[:], dtype=np.float32).reshape((res, res, 4))[:, :, 0]
    arr_r = np.array(img_r.pixels[:], dtype=np.float32).reshape((res, res, 4))[:, :, 0]
    arr_m = np.array(img_m.pixels[:], dtype=np.float32).reshape((res, res, 4))[:, :, 0]
    arm = np.ones((res, res, 4), dtype=np.float32)
    arm[:, :, 0] = np.clip(arr_ao, 0.0, 1.0)
    arm[:, :, 1] = np.clip(arr_r, 0.0, 1.0)
    arm[:, :, 2] = np.clip(arr_m, 0.0, 1.0)

    img_arm = create_bake_img("T_TrollMaul_ARM", is_data=True)
    img_arm.pixels[:] = arm.ravel().tolist()
    img_arm.filepath_raw = str(tex_dir / "T_TrollMaul_ARM.png")
    img_arm.file_format = "PNG"
    img_arm.save()

    # Collapse obj to a single clean material slot MI_Ashen_TrollMaul using baked textures
    mat_baked = bpy.data.materials.new("MI_Ashen_TrollMaul")
    mat_baked.use_nodes = True
    nt = mat_baked.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    td = nt.nodes.new("ShaderNodeTexImage")
    td.image = img_d
    nt.links.new(td.outputs["Color"], bsdf.inputs["Base Color"])

    tarm = nt.nodes.new("ShaderNodeTexImage")
    tarm.image = img_arm
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tarm.outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])

    obj.data.materials.clear()
    obj.data.materials.append(mat_baked)
    for p in obj.data.polygons:
        p.material_index = 0
    print(f"[TROLL_MAUL_BAKE] Baked 2K PBR maps to {tex_dir}")


def render_preview(obj: bpy.types.Object, out_path: Path):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 32
    scene.render.resolution_x = 960
    scene.render.resolution_y = 960
    scene.render.filepath = str(out_path)
    world = bpy.data.worlds.new("MaulPreviewWorld")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.08, 0.085, 0.095, 1.0)
    scene.world = world

    for lname, loc, energy in [
        ("Key", (1.8, -2.2, 2.2), 180.0),
        ("Fill", (-1.8, -1.6, 1.0), 75.0),
        ("Rim", (0.2, 2.0, 2.0), 110.0),
    ]:
        ldata = bpy.data.lights.new(lname, type="AREA")
        ldata.energy = energy
        ldata.size = 1.4
        lobj = bpy.data.objects.new(lname, ldata)
        lobj.location = loc
        direction = Vector((0.0, 0.0, 0.65)) - Vector(loc)
        lobj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(lobj)

    cam_d = bpy.data.cameras.new("PreviewCam")
    cam_d.lens = 48.0
    cam = bpy.data.objects.new("PreviewCam", cam_d)
    cam.location = (0.95, -2.35, 0.78)
    cam.rotation_euler = (Vector((0.0, 0.0, 0.62)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    bpy.ops.render.render(write_still=True)


def main():
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    TEX_DIR.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)

    mats = [
        make_procedural_wood_mat(),
        make_procedural_leather_mat(),
        make_procedural_stone_mat(),
        make_procedural_iron_mat(),
    ]

    bm = bmesh.new()
    add_gnarled_haft(bm)
    add_monolith_stone_head(bm)
    add_iron_bindings_and_spikes(bm)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bmesh.ops.triangulate(bm, faces=bm.faces)

    me = bpy.data.meshes.new("SM_Weapon_TrollMaul_01")
    bm.to_mesh(me)
    bm.free()

    obj = bpy.data.objects.new("SM_Weapon_TrollMaul_01", me)
    bpy.context.scene.collection.objects.link(obj)
    for m in mats:
        obj.data.materials.append(m)
    for p in obj.data.polygons:
        p.use_smooth = True

    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(62.0), island_margin=0.015)
    bpy.ops.object.mode_set(mode="OBJECT")

    bake_maul_pbr_maps(obj, TEX_DIR, res=2048)
    render_preview(obj, QA_DIR / "TrollMaul_preview.png")

    # Build clean convex UCX collision hull
    ubm = bmesh.new()
    ubm.from_mesh(obj.data)
    bmesh.ops.convex_hull(ubm, input=ubm.verts)
    bmesh.ops.triangulate(ubm, faces=ubm.faces)
    ume = bpy.data.meshes.new("UCX_SM_Weapon_TrollMaul_01_01")
    ubm.to_mesh(ume)
    ubm.free()
    ucx = bpy.data.objects.new("UCX_SM_Weapon_TrollMaul_01_01", ume)
    bpy.context.scene.collection.objects.link(ucx)

    # Convert to exact UE5 1:1 cm (scale_length=0.01, 1 BU = 1 cm) BEFORE exporting FBX!
    from lib.ue5_fbx_export import enforce_ue5_scene_units_and_fps
    enforce_ue5_scene_units_and_fps(60)
    for o in (obj, ucx):
        bpy.ops.object.select_all(action="DESELECT")
        o.select_set(True)
        bpy.context.view_layer.objects.active = o
        o.scale = (100.0, 100.0, 100.0)
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)

    # Measure & fail-closed scale gate (~205 cm tall maul)
    xs = [v.co.x for v in obj.data.vertices]
    ys = [v.co.y for v in obj.data.vertices]
    zs = [v.co.z for v in obj.data.vertices]
    dx, dy, dz = max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)
    print(f"[TROLL_MAUL] tris={len(obj.data.polygons)} dims_cm=({dx:.1f}, {dy:.1f}, {dz:.1f})")
    if not (180.0 <= dz <= 230.0):
        raise RuntimeError(f"TROLL_MAUL_SCALE_FAIL: expected ~205 cm length, got {dz:.1f} cm")
    out_fbx = OUT_DIR / "SM_Weapon_TrollMaul_01.fbx"
    export_static_mesh_fbx(str(out_fbx), [obj, ucx])
    print(f"TROLL_MAUL_OK fbx={out_fbx}")


if __name__ == "__main__":
    main()
