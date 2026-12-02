"""
Ashen Spire — Blender 5.2 High-Poly Sculpt -> Low-Poly Game Asset Studio (0 Meshy Credits)
Replaces boxy primitives & Voronoi cells with:
  - Subdivided 3D rock/chisel displacement (organic chipped silhouettes)
  - High-Poly to Low-Poly Tangent Normal baking + Stratified Sedimentary Stone PBR shaders
  - Grand vaulted gothic ruin hall kit: floor, wall, archway, vaulted ceiling bay, pillar, dais stairs, brazier
"""

import math
import os
import random
import sys
import bpy
import bmesh
from mathutils import Vector


def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def ensure_dir(path: str):
    os.makedirs(path, exist_ok=True)


def _get_or_create_texture(name: str, tex_type: str, noise_scale=0.5, noise_depth=4, nabla=0.03):
    tex = bpy.data.textures.new(name=name, type=tex_type)
    if hasattr(tex, "noise_scale"):
        tex.noise_scale = noise_scale
    if hasattr(tex, "noise_depth"):
        tex.noise_depth = noise_depth
    if hasattr(tex, "nabla"):
        tex.nabla = nabla
    return tex


def build_stratified_stone_material(name="Mat_StratifiedSlate", wet_floor=False, moss_height=1.6):
    """
    Stratified dark medieval slate/limestone shader (NO Voronoi honeycomb).
    Uses stretched multi-octave FBM/Multifractal noise for natural sedimentary rock layers,
    chisel pitting, AO cavity grime, damp moss drips, and realistic matte-to-damp roughness.
    """
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = 0.0
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")

    # Stretched Z coordinates for horizontal sedimentary rock strata
    strata_map = nt.nodes.new("ShaderNodeMapping")
    strata_map.inputs["Scale"].default_value = (1.1, 1.1, 4.2)
    nt.links.new(tc.outputs["Object"], strata_map.inputs["Vector"])

    strata_noise = nt.nodes.new("ShaderNodeTexNoise")
    strata_noise.noise_type = "FBM"
    strata_noise.inputs["Scale"].default_value = 3.2
    strata_noise.inputs["Detail"].default_value = 10.0
    strata_noise.inputs["Roughness"].default_value = 0.65
    strata_noise.inputs["Distortion"].default_value = 0.45
    nt.links.new(strata_map.outputs["Vector"], strata_noise.inputs["Vector"])

    # Medium weathering blotches (warm umber / iron grime vs cold slate)
    weather = nt.nodes.new("ShaderNodeTexNoise")
    weather.inputs["Scale"].default_value = 2.4
    weather.inputs["Detail"].default_value = 8.0
    weather.inputs["Roughness"].default_value = 0.65
    nt.links.new(tc.outputs["Object"], weather.inputs["Vector"])

    # Fine mineral grain
    grain = nt.nodes.new("ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 28.0
    grain.inputs["Detail"].default_value = 9.0
    grain.inputs["Roughness"].default_value = 0.78
    nt.links.new(tc.outputs["Object"], grain.inputs["Vector"])

    # Base slate strata ramp
    strata_ramp = nt.nodes.new("ShaderNodeValToRGB")
    strata_ramp.color_ramp.elements[0].position = 0.25
    strata_ramp.color_ramp.elements[0].color = (0.045, 0.048, 0.054, 1.0)
    strata_ramp.color_ramp.elements[1].position = 0.76
    strata_ramp.color_ramp.elements[1].color = (0.145, 0.148, 0.155, 1.0)
    nt.links.new(strata_noise.outputs["Fac"], strata_ramp.inputs["Fac"])

    # Subtle warm weathered mineral tint
    warm_ramp = nt.nodes.new("ShaderNodeValToRGB")
    warm_ramp.color_ramp.elements[0].position = 0.35
    warm_ramp.color_ramp.elements[0].color = (0.065, 0.058, 0.052, 1.0)
    warm_ramp.color_ramp.elements[1].position = 0.72
    warm_ramp.color_ramp.elements[1].color = (0.125, 0.118, 0.105, 1.0)
    nt.links.new(weather.outputs["Fac"], warm_ramp.inputs["Fac"])

    stone_blend = nt.nodes.new("ShaderNodeMix")
    stone_blend.data_type = "RGBA"
    stone_blend.inputs["Factor"].default_value = 0.38
    nt.links.new(strata_ramp.outputs["Color"], stone_blend.inputs["A"])
    nt.links.new(warm_ramp.outputs["Color"], stone_blend.inputs["B"])

    # Moss creep near floor + damp patches
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Object"], sep.inputs["Vector"])

    moss_h = nt.nodes.new("ShaderNodeMapRange")
    moss_h.inputs["From Min"].default_value = 0.0
    moss_h.inputs["From Max"].default_value = moss_height
    moss_h.inputs["To Min"].default_value = 0.65
    moss_h.inputs["To Max"].default_value = 0.0
    moss_h.clamp = True
    nt.links.new(sep.outputs["Z"], moss_h.inputs["Value"])

    moss_mask = nt.nodes.new("ShaderNodeMath")
    moss_mask.operation = "MULTIPLY"
    nt.links.new(moss_h.outputs["Result"], moss_mask.inputs[0])
    nt.links.new(weather.outputs["Fac"], moss_mask.inputs[1])

    moss_mix = nt.nodes.new("ShaderNodeMix")
    moss_mix.data_type = "RGBA"
    moss_mix.inputs["B"].default_value = (0.038, 0.062, 0.032, 1.0)
    nt.links.new(moss_mask.outputs["Value"], moss_mix.inputs["Factor"])
    nt.links.new(stone_blend.outputs["Result"], moss_mix.inputs["A"])

    # Ambient Occlusion cavity grime
    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 8
    ao.inputs["Distance"].default_value = 0.55

    ao_ramp = nt.nodes.new("ShaderNodeValToRGB")
    ao_ramp.color_ramp.elements[0].position = 0.20
    ao_ramp.color_ramp.elements[0].color = (0.18, 0.18, 0.20, 1.0)
    ao_ramp.color_ramp.elements[1].position = 0.90
    ao_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ao_ramp.inputs["Fac"])

    ao_mult = nt.nodes.new("ShaderNodeMix")
    ao_mult.data_type = "RGBA"
    ao_mult.blend_type = "MULTIPLY"
    ao_mult.inputs["Factor"].default_value = 1.0
    nt.links.new(moss_mix.outputs["Result"], ao_mult.inputs["A"])
    nt.links.new(ao_ramp.outputs["Color"], ao_mult.inputs["B"])

    if wet_floor:
        damp_ramp = nt.nodes.new("ShaderNodeValToRGB")
        damp_ramp.color_ramp.elements[0].position = 0.34
        damp_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        damp_ramp.color_ramp.elements[1].position = 0.56
        damp_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(weather.outputs["Fac"], damp_ramp.inputs["Fac"])

        wet_darken = nt.nodes.new("ShaderNodeMix")
        wet_darken.data_type = "RGBA"
        wet_darken.inputs["A"].default_value = (0.025, 0.027, 0.030, 1.0)
        nt.links.new(damp_ramp.outputs["Color"], wet_darken.inputs["Factor"])
        nt.links.new(ao_mult.outputs["Result"], wet_darken.inputs["B"])
        nt.links.new(wet_darken.outputs["Result"], bsdf.inputs["Base Color"])

        rough_r = nt.nodes.new("ShaderNodeMapRange")
        rough_r.inputs["To Min"].default_value = 0.28  # Subtle damp sheen (not mirror-plastic)
        rough_r.inputs["To Max"].default_value = 0.92
        nt.links.new(damp_ramp.outputs["Color"], rough_r.inputs["Value"])
        nt.links.new(rough_r.outputs["Result"], bsdf.inputs["Roughness"])
    else:
        nt.links.new(ao_mult.outputs["Result"], bsdf.inputs["Base Color"])
        rough_r = nt.nodes.new("ShaderNodeMapRange")
        rough_r.inputs["To Min"].default_value = 0.65
        rough_r.inputs["To Max"].default_value = 0.95
        nt.links.new(grain.outputs["Fac"], rough_r.inputs["Value"])
        nt.links.new(rough_r.outputs["Result"], bsdf.inputs["Roughness"])

    b1 = nt.nodes.new("ShaderNodeBump")
    b1.inputs["Strength"].default_value = 0.45
    b1.inputs["Distance"].default_value = 0.02
    nt.links.new(grain.outputs["Fac"], b1.inputs["Height"])

    b2 = nt.nodes.new("ShaderNodeBump")
    b2.inputs["Strength"].default_value = 0.55
    b2.inputs["Distance"].default_value = 0.04
    nt.links.new(strata_noise.outputs["Fac"], b2.inputs["Height"])
    nt.links.new(b1.outputs["Normal"], b2.inputs["Normal"])
    nt.links.new(b2.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def build_iron_material(name="Mat_ForgedIron"):
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = 0.88
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tc = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 26.0
    noise.inputs["Detail"].default_value = 8.0
    nt.links.new(tc.outputs["Object"], noise.inputs["Vector"])

    col = nt.nodes.new("ShaderNodeMix")
    col.data_type = "RGBA"
    col.inputs["A"].default_value = (0.035, 0.035, 0.040, 1.0)
    col.inputs["B"].default_value = (0.14, 0.135, 0.145, 1.0)
    nt.links.new(noise.outputs["Fac"], col.inputs["Factor"])
    nt.links.new(col.outputs["Result"], bsdf.inputs["Base Color"])

    rough = nt.nodes.new("ShaderNodeMapRange")
    rough.inputs["To Min"].default_value = 0.40
    rough.inputs["To Max"].default_value = 0.72
    nt.links.new(noise.outputs["Fac"], rough.inputs["Value"])
    nt.links.new(rough.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.25
    bump.inputs["Distance"].default_value = 0.01
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def sculpt_and_bake(
    name: str,
    bm: bmesh.types.BMesh,
    material: bpy.types.Material,
    tex_dir: str,
    prefix: str,
    subdiv_levels=3,
    macro_strength=0.045,
    chisel_strength=0.020,
    decimate_ratio=0.22,
    tex_res=1024,
    metallic=0.0,
    collision_boxes=None,
):
    """
    Turns a blockout bmesh into a High-Poly 3D displaced rock sculpt, decimates to a clean
    organic low-poly game mesh, bakes High->Low Tangent Normals + Albedo(AO) + Roughness,
    and attaches optional -colonly collision hulls.
    """
    ensure_dir(tex_dir)

    # 1. Create High-Poly Sculpt
    hp_mesh = bpy.data.meshes.new(f"{name}_HP_Mesh")
    bm.to_mesh(hp_mesh)
    bm.free()

    hp_obj = bpy.data.objects.new(f"{name}_HP", hp_mesh)
    bpy.context.collection.objects.link(hp_obj)
    hp_obj.data.materials.append(material)

    bpy.context.view_layer.objects.active = hp_obj
    if subdiv_levels > 0:
        sub = hp_obj.modifiers.new(name="Subsurf", type="SUBSURF")
        sub.subdivision_type = "SIMPLE"
        sub.levels = subdiv_levels
        sub.render_levels = subdiv_levels
        bpy.ops.object.modifier_apply(modifier=sub.name)

    if macro_strength > 0.0:
        tex_macro = _get_or_create_texture(f"{prefix}_macro", "CLOUDS", noise_scale=0.65, noise_depth=4)
        disp1 = hp_obj.modifiers.new(name="MacroRock", type="DISPLACE")
        disp1.texture = tex_macro
        disp1.texture_coords = "OBJECT"
        disp1.strength = macro_strength
        disp1.mid_level = 0.5
        bpy.ops.object.modifier_apply(modifier=disp1.name)

    if chisel_strength > 0.0:
        tex_chisel = _get_or_create_texture(f"{prefix}_chisel", "DISTORTED_NOISE", noise_scale=0.22, noise_depth=3)
        disp2 = hp_obj.modifiers.new(name="ChiselRelief", type="DISPLACE")
        disp2.texture = tex_chisel
        disp2.texture_coords = "OBJECT"
        disp2.strength = chisel_strength
        disp2.mid_level = 0.5
        bpy.ops.object.modifier_apply(modifier=disp2.name)

    for poly in hp_obj.data.polygons:
        poly.use_smooth = True

    # 2. Duplicate -> Decimate to Organic Game Low-Poly
    lp_obj = hp_obj.copy()
    lp_obj.data = hp_obj.data.copy()
    lp_obj.name = name
    bpy.context.collection.objects.link(lp_obj)

    bpy.context.view_layer.objects.active = lp_obj
    dec = lp_obj.modifiers.new(name="Decimate", type="DECIMATE")
    dec.ratio = decimate_ratio
    bpy.ops.object.modifier_apply(modifier=dec.name)

    # Smart UV unwrap Low-Poly
    bpy.ops.object.select_all(action="DESELECT")
    lp_obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66.0), island_margin=0.012)
    bpy.ops.object.mode_set(mode="OBJECT")

    # 3. Cycles Bake: High->Low Normals, plus Albedo(AO) & Roughness on Low-Poly
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 6
    scene.cycles.use_denoising = False
    scene.render.bake.margin = 8
    scene.render.bake.normal_space = "TANGENT"

    def save_img(img, suffix):
        out_path = os.path.join(tex_dir, f"{prefix}_{suffix}.png")
        img.filepath_raw = out_path
        img.file_format = "PNG"
        img.save()
        return out_path

    # High -> Low Tangent Normal Bake
    nrm_img = bpy.data.images.new(f"{prefix}_normal", width=tex_res, height=tex_res, alpha=False)
    nrm_img.colorspace_settings.name = "Non-Color"
    nrm_node = material.node_tree.nodes.new("ShaderNodeTexImage")
    nrm_node.image = nrm_img
    material.node_tree.nodes.active = nrm_node

    bpy.ops.object.select_all(action="DESELECT")
    hp_obj.select_set(True)
    lp_obj.select_set(True)
    bpy.context.view_layer.objects.active = lp_obj
    scene.render.bake.use_selected_to_active = True
    scene.render.bake.cage_extrusion = 0.14
    scene.render.bake.max_ray_distance = 0.22
    bpy.ops.object.bake(type="NORMAL")
    nrm_path = save_img(nrm_img, "normal")
    material.node_tree.nodes.remove(nrm_node)

    # Delete High-Poly sculpt BEFORE baking AO/Albedo & Roughness so it never self-occludes Low-Poly AO rays!
    bpy.data.objects.remove(hp_obj, do_unlink=True)

    # Low-Poly Albedo (AO baked) & Roughness
    scene.render.bake.use_selected_to_active = False
    bpy.ops.object.select_all(action="DESELECT")
    lp_obj.select_set(True)
    bpy.context.view_layer.objects.active = lp_obj

    def bake_lp(bake_type, suffix, colorspace, color_only=False):
        img = bpy.data.images.new(f"{prefix}_{suffix}", width=tex_res, height=tex_res, alpha=False)
        img.colorspace_settings.name = colorspace
        node = material.node_tree.nodes.new("ShaderNodeTexImage")
        node.image = img
        material.node_tree.nodes.active = node
        scene.render.bake.use_pass_direct = not color_only
        scene.render.bake.use_pass_indirect = not color_only
        scene.render.bake.use_pass_color = True
        bpy.ops.object.bake(type=bake_type)
        p = save_img(img, suffix)
        material.node_tree.nodes.remove(node)
        return p

    # Zero metallic temporarily for albedo bake
    saved_m = []
    for n in material.node_tree.nodes:
        if n.type == "BSDF_PRINCIPLED":
            saved_m.append((n.inputs["Metallic"], n.inputs["Metallic"].default_value))
            n.inputs["Metallic"].default_value = 0.0
    alb_path = bake_lp("DIFFUSE", "albedo", "sRGB", color_only=True)
    for inp, v in saved_m:
        inp.default_value = v
    rgh_path = bake_lp("ROUGHNESS", "roughness", "Non-Color")

    # Apply final clean baked PBR material
    baked_mat = bpy.data.materials.new(name=f"Baked_{prefix}")
    nt = baked_mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = metallic
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    for path, cs, target_in in [(alb_path, "sRGB", bsdf.inputs["Base Color"]), (rgh_path, "Non-Color", bsdf.inputs["Roughness"])]:
        tn = nt.nodes.new("ShaderNodeTexImage")
        im = bpy.data.images.load(path, check_existing=True)
        im.colorspace_settings.name = cs
        tn.image = im
        nt.links.new(tn.outputs["Color"], target_in)

    tn_n = nt.nodes.new("ShaderNodeTexImage")
    im_n = bpy.data.images.load(nrm_path, check_existing=True)
    im_n.colorspace_settings.name = "Non-Color"
    tn_n.image = im_n
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(tn_n.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    lp_obj.data.materials.clear()
    lp_obj.data.materials.append(baked_mat)

    if collision_boxes:
        col_bm = bmesh.new()
        for cx, cy, cz, sx, sy, sz in collision_boxes:
            res = bmesh.ops.create_cube(col_bm, size=1.0)
            for v in res["verts"]:
                v.co = Vector((v.co.x * sx + cx, v.co.y * sy + cy, v.co.z * sz + cz))
        col_mesh = bpy.data.meshes.new(f"{name}_ColMesh")
        col_bm.to_mesh(col_mesh)
        col_bm.free()
        col_obj = bpy.data.objects.new(f"{name}-colonly", col_mesh)
        bpy.context.collection.objects.link(col_obj)
        col_obj.parent = lp_obj
        col_obj.hide_render = True
        col_obj.display_type = "WIRE"

    return lp_obj


def add_box(bm, cx, cy, cz, sx, sy, sz, rot_y=0.0, rot_z=0.0):
    res = bmesh.ops.create_cube(bm, size=1.0)
    ca_y, sa_y = math.cos(rot_y), math.sin(rot_y)
    ca_z, sa_z = math.cos(rot_z), math.sin(rot_z)
    for v in res["verts"]:
        lx, ly, lz = v.co.x * sx, v.co.y * sy, v.co.z * sz
        rx = lx * ca_y - lz * sa_y
        rz = lx * sa_y + lz * ca_y
        fx = rx * ca_z - ly * sa_z
        fy = rx * sa_z + ly * ca_z
        v.co = Vector((fx + cx, fy + cy, rz + cz))


def add_cyl(bm, cx, cy, cz, r1, r2, depth, segments=16, rot_x=0.0):
    res = bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segments, radius1=r1, radius2=r2, depth=depth)
    ca, sa = math.cos(rot_x), math.sin(rot_x)
    for v in res["verts"]:
        y1 = v.co.y * ca - v.co.z * sa
        z1 = v.co.y * sa + v.co.z * ca
        v.co = Vector((v.co.x + cx, y1 + cy, z1 + cz))


def create_sculpted_floor_4m(tex_dir: str):
    """4m x 4m uneven weathered flagstone floor with sculpted organic stone slabs."""
    rng = random.Random(11)
    bm = bmesh.new()
    add_box(bm, 0.0, 0.0, -0.22, 4.0, 4.0, 0.36)

    # Organic overlapping stone slabs (4x4 irregular layout)
    for r in range(4):
        for c in range(4):
            cx = -1.5 + c * 1.0 + rng.uniform(-0.08, 0.08)
            cy = -1.5 + r * 1.0 + rng.uniform(-0.08, 0.08)
            sx = rng.uniform(0.86, 0.98)
            sy = rng.uniform(0.86, 0.98)
            cz = rng.uniform(-0.025, 0.005)
            add_box(bm, cx, cy, cz, sx, sy, 0.11, rot_z=rng.uniform(-0.04, 0.04))

    mat = build_stratified_stone_material("Mat_SculptFloor", wet_floor=True, moss_height=0.04)
    return sculpt_and_bake(
        "SculptFloor4m", bm, mat, tex_dir, "sculpt_floor_4m",
        subdiv_levels=3, macro_strength=0.032, chisel_strength=0.015, decimate_ratio=0.22,
        collision_boxes=[(0.0, 0.0, -0.18, 4.0, 4.0, 0.36)],
    )


def create_sculpted_wall_4m(tex_dir: str):
    """4m x 5m tall chiseled rock/ashlar bastion wall with battered base and sculpted buttress."""
    rng = random.Random(22)
    bm = bmesh.new()
    # Solid inner wall core so zero gaps leak light
    add_box(bm, 0.0, 0.0, 2.5, 4.0, 0.72, 5.0)
    # Battered sloped-feeling lower plinth
    add_box(bm, 0.0, 0.0, 0.32, 4.02, 1.06, 0.64)
    add_box(bm, 0.0, 0.0, 0.72, 4.02, 0.92, 0.24)
    # Rough staggered ashlar stone relief
    for row in range(7):
        z = 1.12 + row * 0.48
        cols = 4 if row % 2 == 0 else 3
        w = 4.0 / cols
        for c in range(cols):
            cx = -2.0 + (c + 0.5) * w
            add_box(bm, cx, rng.uniform(-0.03, 0.03), z, w * 0.97, 0.84 + rng.uniform(-0.04, 0.05), 0.44)
    # Engaged side buttresses & upper cornice
    add_box(bm, -1.78, 0.0, 2.6, 0.46, 0.98, 4.8)
    add_box(bm, 1.78, 0.0, 2.6, 0.46, 0.98, 4.8)
    add_box(bm, 0.0, 0.0, 4.72, 4.02, 1.02, 0.56)

    mat = build_stratified_stone_material("Mat_SculptWall", wet_floor=False, moss_height=1.5)
    return sculpt_and_bake(
        "SculptWall4m", bm, mat, tex_dir, "sculpt_wall_4m",
        subdiv_levels=3, macro_strength=0.055, chisel_strength=0.025, decimate_ratio=0.18,
        collision_boxes=[(0.0, 0.0, 2.5, 4.0, 0.95, 5.0)],
    )


def create_sculpted_arch_4m(tex_dir: str):
    """4m x 5m tall continuous curved gothic archway (carved ring arch, NOT spaced cubes)."""
    bm = bmesh.new()
    # Left & Right heavy piers
    add_box(bm, -1.52, 0.0, 0.35, 1.04, 1.08, 0.70)
    add_box(bm, 1.52, 0.0, 0.35, 1.04, 1.08, 0.70)
    add_box(bm, -1.52, 0.0, 1.95, 0.94, 0.94, 2.50)
    add_box(bm, 1.52, 0.0, 1.95, 0.94, 0.94, 2.50)

    # Continuous curved stone arch ring (20 overlapping smooth segments forming a pointed gothic arch)
    for side in (-1.0, 1.0):
        for s in range(11):
            t = s / 10.0
            ang = t * (math.pi * 0.48)
            # Pointed arch center offset inward
            cx = side * (1.42 * math.cos(ang))
            cz = 2.65 + 1.55 * math.sin(ang)
            add_box(bm, cx, 0.0, cz, 0.38, 0.92, 0.42, rot_y=side * (ang - math.pi * 0.5))

    # Spandrel fill & upper cornice locking solidly to 5.0m height
    add_box(bm, -1.35, 0.0, 4.15, 1.30, 0.84, 1.50)
    add_box(bm, 1.35, 0.0, 4.15, 1.30, 0.84, 1.50)
    add_box(bm, 0.0, 0.0, 4.65, 4.02, 1.00, 0.70)

    mat = build_stratified_stone_material("Mat_SculptArch", wet_floor=False, moss_height=1.5)
    return sculpt_and_bake(
        "SculptArch4m", bm, mat, tex_dir, "sculpt_arch_4m",
        subdiv_levels=3, macro_strength=0.048, chisel_strength=0.022, decimate_ratio=0.18,
        collision_boxes=[(-1.52, 0.0, 2.5, 0.98, 0.95, 5.0), (1.52, 0.0, 2.5, 0.98, 0.95, 5.0), (0.0, 0.0, 4.55, 4.0, 0.95, 0.90)],
    )


def create_sculpted_vault_ceiling_4m(tex_dir: str):
    """4m x 4m smooth lofted groin-vault ceiling bay (zero stair-stepped blocks)."""
    bm = bmesh.new()
    # Upper stone ceiling slab at Z = 5.65m
    add_box(bm, 0.0, 0.0, 5.75, 4.04, 4.04, 0.36)

    # Smooth continuous arched rib beams along perimeter & diagonals (lofted ring extrusion)
    def add_arched_rib(p0: Vector, p1: Vector, apex_lift=0.45, width=0.28, height=0.28, steps=12):
        tangent = (p1 - p0).normalized()
        side = Vector((-tangent.y, tangent.x, 0.0))
        rings = []
        for i in range(steps + 1):
            t = i / steps
            pos = p0.lerp(p1, t)
            arch_z = 5.10 + math.sin(t * math.pi) * apex_lift
            c = Vector((pos.x, pos.y, arch_z))
            hw, hh = width * 0.5, height * 0.5
            rings.append([
                bm.verts.new(c - side * hw - Vector((0, 0, hh))),
                bm.verts.new(c + side * hw - Vector((0, 0, hh))),
                bm.verts.new(c + side * hw + Vector((0, 0, hh))),
                bm.verts.new(c - side * hw + Vector((0, 0, hh))),
            ])
        for i in range(steps):
            r0, r1 = rings[i], rings[i + 1]
            for j in range(4):
                jn = (j + 1) % 4
                bm.faces.new((r0[j], r0[jn], r1[jn], r1[j]))
        bm.faces.new(rings[0][::-1])
        bm.faces.new(rings[-1])

    add_arched_rib(Vector((-2.0, -2.0, 0.0)), Vector((2.0, 2.0, 0.0)), apex_lift=0.48, width=0.26, height=0.30)
    add_arched_rib(Vector((-2.0, 2.0, 0.0)), Vector((2.0, -2.0, 0.0)), apex_lift=0.48, width=0.26, height=0.30)
    # Transverse perimeter ribs
    add_arched_rib(Vector((-2.0, -1.9, 0.0)), Vector((2.0, -1.9, 0.0)), apex_lift=0.36, width=0.24, height=0.26)
    add_arched_rib(Vector((-1.9, -2.0, 0.0)), Vector((-1.9, 2.0, 0.0)), apex_lift=0.36, width=0.24, height=0.26)

    # Central boss stone
    add_cyl(bm, 0.0, 0.0, 5.52, 0.34, 0.24, 0.26, segments=14)

    mat = build_stratified_stone_material("Mat_SculptVault", wet_floor=False, moss_height=0.0)
    return sculpt_and_bake(
        "SculptVault4m", bm, mat, tex_dir, "sculpt_vault_4m",
        subdiv_levels=2, macro_strength=0.022, chisel_strength=0.010, decimate_ratio=0.30,
    )


def create_sculpted_pillar(tex_dir: str):
    """5m tall smooth sculpted gothic cluster column."""
    bm = bmesh.new()
    add_cyl(bm, 0.0, 0.0, 0.22, 0.68, 0.58, 0.44, segments=16)
    add_cyl(bm, 0.0, 0.0, 0.54, 0.54, 0.44, 0.22, segments=16)
    add_cyl(bm, 0.0, 0.0, 2.50, 0.38, 0.34, 3.80, segments=16)
    # Engaged colonnettes around main shaft
    for i in range(4):
        ang = i * (math.pi * 0.5)
        add_cyl(bm, math.cos(ang) * 0.34, math.sin(ang) * 0.34, 2.50, 0.12, 0.11, 3.80, segments=10)
    add_cyl(bm, 0.0, 0.0, 4.55, 0.36, 0.64, 0.42, segments=16)
    add_box(bm, 0.0, 0.0, 4.88, 1.32, 1.32, 0.28)

    mat = build_stratified_stone_material("Mat_SculptPillar", wet_floor=False, moss_height=1.2)
    return sculpt_and_bake(
        "SculptPillar", bm, mat, tex_dir, "sculpt_pillar",
        subdiv_levels=2, macro_strength=0.024, chisel_strength=0.012, decimate_ratio=0.25,
        collision_boxes=[(0.0, 0.0, 2.5, 1.0, 1.0, 5.0)],
    )


def create_sculpted_stairs_4m(tex_dir: str):
    """4m wide, 1.2m high stone dais staircase (6 worn sculpted steps)."""
    bm = bmesh.new()
    steps = 6
    total_h = 1.20
    total_d = 2.60
    sh = total_h / steps
    sd = total_d / steps
    for i in range(steps):
        h = (i + 1) * sh
        cy = -total_d * 0.5 + (i + 0.5) * sd
        add_box(bm, 0.0, cy, h * 0.5, 4.0, sd * 1.04, h)
    # Flanking stone cheek walls
    add_box(bm, -2.18, 0.0, 0.72, 0.42, total_d + 0.2, 1.44)
    add_box(bm, 2.18, 0.0, 0.72, 0.42, total_d + 0.2, 1.44)

    mat = build_stratified_stone_material("Mat_SculptStairs", wet_floor=True, moss_height=0.3)
    col_boxes = [(0.0, -total_d * 0.5 + (i + 0.5) * sd, ((i + 1) * sh) * 0.5, 4.0, sd, (i + 1) * sh) for i in range(steps)]
    return sculpt_and_bake(
        "SculptStairs4m", bm, mat, tex_dir, "sculpt_stairs_4m",
        subdiv_levels=3, macro_strength=0.025, chisel_strength=0.012, decimate_ratio=0.22,
        collision_boxes=col_boxes,
    )


def create_smooth_brazier(tex_dir: str):
    """Smooth wrought-iron chalice brazier (open top, zero erratic bar shadows)."""
    bm = bmesh.new()
    # Tapered pedestal & wide shallow bowl
    add_cyl(bm, 0.0, 0.0, 0.08, 0.36, 0.24, 0.16, segments=18)
    add_cyl(bm, 0.0, 0.0, 0.52, 0.14, 0.10, 0.76, segments=14)
    add_cyl(bm, 0.0, 0.0, 0.94, 0.16, 0.48, 0.24, segments=20)
    add_cyl(bm, 0.0, 0.0, 1.08, 0.48, 0.52, 0.08, segments=20)

    mat = build_iron_material("Mat_SmoothBrazier")
    return sculpt_and_bake(
        "SmoothBrazier", bm, mat, tex_dir, "smooth_brazier",
        subdiv_levels=1, macro_strength=0.004, chisel_strength=0.003, decimate_ratio=0.5,
        tex_res=512, metallic=0.86,
        collision_boxes=[(0.0, 0.0, 0.56, 0.90, 0.90, 1.12)],
    )


def export_glb(root_obj, out_path: str):
    ensure_dir(os.path.dirname(out_path))
    bpy.ops.object.select_all(action="DESELECT")
    root_obj.select_set(True)
    for child in root_obj.children:
        child.select_set(True)
    bpy.ops.export_scene.gltf(
        filepath=out_path,
        export_format="GLB",
        use_selection=True,
        export_materials="EXPORT",
        export_apply=True,
    )


def render_sculpt_showcase(assets: dict, preview_path: str):
    ensure_dir(os.path.dirname(preview_path))
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 28
    scene.render.resolution_x = 1440
    scene.render.resolution_y = 810
    scene.render.filepath = preview_path

    saved = {k: (o.location.copy(), o.rotation_euler.copy()) for k, o in assets.items()}

    assets["floor"].location = Vector((0.0, 0.0, 0.0))
    assets["wall"].location = Vector((-4.0, 2.0, 0.0))
    assets["arch"].location = Vector((0.0, 2.0, 0.0))
    assets["vault"].location = Vector((0.0, 0.0, 0.0))
    assets["pillar"].location = Vector((2.6, -1.1, 0.0))
    assets["stairs"].location = Vector((0.0, 5.2, 0.0))
    assets["brazier"].location = Vector((-2.1, -1.2, 0.0))

    bpy.ops.mesh.primitive_plane_add(size=40.0, location=(0.0, 0.0, -0.06))
    bpy.context.active_object.data.materials.append(build_stratified_stone_material("Mat_ShowFloor", wet_floor=True))

    bpy.ops.object.light_add(type="POINT", location=(-2.1, -1.2, 1.45))
    fire = bpy.context.active_object
    fire.data.energy = 320.0
    fire.data.color = (1.0, 0.54, 0.22)
    fire.data.shadow_soft_size = 0.45

    bpy.ops.object.light_add(type="AREA", location=(4.2, -5.8, 4.4))
    moon = bpy.context.active_object
    moon.data.energy = 420.0
    moon.data.color = (0.58, 0.72, 1.0)
    moon.data.size = 5.0
    moon.rotation_euler = (Vector((-0.4, 0.5, 2.0)) - moon.location).to_track_quat("-Z", "Y").to_euler()

    world = bpy.data.worlds.new("SculptWorld")
    scene.world = world
    bg = world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs["Color"].default_value = (0.02, 0.025, 0.035, 1.0)
        bg.inputs["Strength"].default_value = 0.9

    bpy.ops.object.camera_add(location=(2.8, -8.2, 2.5))
    cam = bpy.context.active_object
    cam.data.lens = 30.0
    cam.rotation_euler = (Vector((-0.4, 0.6, 2.2)) - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    bpy.ops.render.render(write_still=True)

    for k, o in assets.items():
        o.location, o.rotation_euler = saved[k]


def main():
    args = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    repo_root = args[0] if len(args) > 0 else os.getcwd()
    preview_path = args[1] if len(args) > 1 else os.path.join(repo_root, "assets", "kits", "sculpt_preview.png")
    only_keys = set(args[2:]) if len(args) > 2 else None

    kits_dir = os.path.join(repo_root, "assets", "kits")
    tex_dir = os.path.join(kits_dir, "_baked_textures_sculpt")

    clear_scene()
    builders = {
        "floor": (create_sculpted_floor_4m, "sculpt_floor_4m.glb"),
        "wall": (create_sculpted_wall_4m, "sculpt_wall_4m.glb"),
        "arch": (create_sculpted_arch_4m, "sculpt_arch_4m.glb"),
        "vault": (create_sculpted_vault_ceiling_4m, "sculpt_vault_4m.glb"),
        "pillar": (create_sculpted_pillar, "sculpt_pillar.glb"),
        "stairs": (create_sculpted_stairs_4m, "sculpt_stairs_4m.glb"),
        "brazier": (create_smooth_brazier, "smooth_brazier.glb"),
    }

    selected = [k for k in builders if only_keys is None or k in only_keys]
    assets = {k: builders[k][0](tex_dir) for k in selected}

    if only_keys is None:
        render_sculpt_showcase(assets, preview_path)

    for k in selected:
        export_glb(assets[k], os.path.join(kits_dir, builders[k][1]))

    print("ASHEN_SCULPT_STUDIO_SUCCESS")


if __name__ == "__main__":
    main()
