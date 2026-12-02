"""
Ashen Spire — Reusable Blender 5.2 PBR Material & Cycles Baking Library
Designed to scale across 100 Tower biomes by parameterizing stone, grime, wetness, wood, and metal presets.
Bakes Ambient Occlusion cavity darkening directly into Albedo alongside Roughness and Tangent-Space Normals.
"""

import os
import bpy


def ensure_dir(path: str):
    os.makedirs(path, exist_ok=True)


def _wire_ao_cavity(nt, color_socket, ao_distance=0.35, ao_strength=0.65):
    """Multiplies procedural Ambient Occlusion cavity shadowing into base color."""
    ao = nt.nodes.new("ShaderNodeAmbientOcclusion")
    ao.samples = 8
    ao.inputs["Distance"].default_value = ao_distance

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.25
    ramp.color_ramp.elements[0].color = (1.0 - ao_strength, 1.0 - ao_strength, 1.0 - ao_strength, 1.0)
    ramp.color_ramp.elements[1].position = 0.92
    ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(ao.outputs["AO"], ramp.inputs["Fac"])

    mult = nt.nodes.new("ShaderNodeMix")
    mult.data_type = "RGBA"
    mult.blend_type = "MULTIPLY"
    mult.inputs["Factor"].default_value = 1.0
    nt.links.new(color_socket, mult.inputs["A"])
    nt.links.new(ramp.outputs["Color"], mult.inputs["B"])
    return mult.outputs["Result"]


def build_fen_stone_material(
    name="Mat_FenStone",
    dark_col=(0.045, 0.048, 0.055),
    light_col=(0.155, 0.162, 0.175),
    moss_col=(0.045, 0.088, 0.036),
    moss_height=1.15,
    wet_puddles=False,
):
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = 0.0
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")

    vor = nt.nodes.new("ShaderNodeTexVoronoi")
    vor.feature = "DISTANCE_TO_EDGE"
    vor.inputs["Scale"].default_value = 3.1
    vor.inputs["Randomness"].default_value = 0.88
    nt.links.new(tex_coord.outputs["Object"], vor.inputs["Vector"])

    macro = nt.nodes.new("ShaderNodeTexNoise")
    macro.inputs["Scale"].default_value = 4.5
    macro.inputs["Detail"].default_value = 9.0
    macro.inputs["Roughness"].default_value = 0.72
    nt.links.new(tex_coord.outputs["Object"], macro.inputs["Vector"])

    grain = nt.nodes.new("ShaderNodeTexNoise")
    grain.inputs["Scale"].default_value = 38.0
    grain.inputs["Detail"].default_value = 8.0
    grain.inputs["Roughness"].default_value = 0.75
    nt.links.new(tex_coord.outputs["Object"], grain.inputs["Vector"])

    crack_ramp = nt.nodes.new("ShaderNodeValToRGB")
    crack_ramp.color_ramp.elements[0].position = 0.0
    crack_ramp.color_ramp.elements[0].color = (0.015, 0.017, 0.020, 1.0)
    crack_ramp.color_ramp.elements[1].position = 0.075
    crack_ramp.color_ramp.elements[1].color = (*light_col, 1.0)
    nt.links.new(vor.outputs["Distance"], crack_ramp.inputs["Fac"])

    tone_ramp = nt.nodes.new("ShaderNodeValToRGB")
    tone_ramp.color_ramp.elements[0].position = 0.25
    tone_ramp.color_ramp.elements[0].color = (*dark_col, 1.0)
    tone_ramp.color_ramp.elements[1].position = 0.80
    tone_ramp.color_ramp.elements[1].color = (*light_col, 1.0)
    nt.links.new(macro.outputs["Fac"], tone_ramp.inputs["Fac"])

    stone_mix = nt.nodes.new("ShaderNodeMix")
    stone_mix.data_type = "RGBA"
    stone_mix.inputs["Factor"].default_value = 0.60
    nt.links.new(crack_ramp.outputs["Color"], stone_mix.inputs["A"])
    nt.links.new(tone_ramp.outputs["Color"], stone_mix.inputs["B"])

    # Height + noise moss blend
    sep_xyz = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tex_coord.outputs["Object"], sep_xyz.inputs["Vector"])

    moss_h = nt.nodes.new("ShaderNodeMapRange")
    moss_h.inputs["From Min"].default_value = 0.02
    moss_h.inputs["From Max"].default_value = moss_height
    moss_h.inputs["To Min"].default_value = 0.70
    moss_h.inputs["To Max"].default_value = 0.0
    moss_h.clamp = True
    nt.links.new(sep_xyz.outputs["Z"], moss_h.inputs["Value"])

    moss_mask = nt.nodes.new("ShaderNodeMath")
    moss_mask.operation = "MULTIPLY"
    nt.links.new(moss_h.outputs["Result"], moss_mask.inputs[0])
    nt.links.new(macro.outputs["Fac"], moss_mask.inputs[1])

    moss_mix = nt.nodes.new("ShaderNodeMix")
    moss_mix.data_type = "RGBA"
    moss_mix.inputs["B"].default_value = (*moss_col, 1.0)
    nt.links.new(moss_mask.outputs["Value"], moss_mix.inputs["Factor"])
    nt.links.new(stone_mix.outputs["Result"], moss_mix.inputs["A"])

    ao_col = _wire_ao_cavity(nt, moss_mix.outputs["Result"], ao_distance=0.45, ao_strength=0.72)

    if wet_puddles:
        # Darken damp puddle basins on flagstones
        puddle_ramp = nt.nodes.new("ShaderNodeValToRGB")
        puddle_ramp.color_ramp.elements[0].position = 0.36
        puddle_ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
        puddle_ramp.color_ramp.elements[1].position = 0.50
        puddle_ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1.0)
        nt.links.new(macro.outputs["Fac"], puddle_ramp.inputs["Fac"])

        wet_tint = nt.nodes.new("ShaderNodeMix")
        wet_tint.data_type = "RGBA"
        wet_tint.inputs["A"].default_value = (0.025, 0.028, 0.032, 1.0)
        nt.links.new(puddle_ramp.outputs["Color"], wet_tint.inputs["Factor"])
        nt.links.new(ao_col, wet_tint.inputs["B"])
        nt.links.new(wet_tint.outputs["Result"], bsdf.inputs["Base Color"])

        rough_range = nt.nodes.new("ShaderNodeMapRange")
        rough_range.inputs["To Min"].default_value = 0.12  # Wet glossy stone
        rough_range.inputs["To Max"].default_value = 0.90  # Dry rough slate
        nt.links.new(puddle_ramp.outputs["Color"], rough_range.inputs["Value"])
        nt.links.new(rough_range.outputs["Result"], bsdf.inputs["Roughness"])
    else:
        nt.links.new(ao_col, bsdf.inputs["Base Color"])
        rough_range = nt.nodes.new("ShaderNodeMapRange")
        rough_range.inputs["To Min"].default_value = 0.58
        rough_range.inputs["To Max"].default_value = 0.95
        nt.links.new(grain.outputs["Fac"], rough_range.inputs["Value"])
        nt.links.new(rough_range.outputs["Result"], bsdf.inputs["Roughness"])

    bump1 = nt.nodes.new("ShaderNodeBump")
    bump1.inputs["Strength"].default_value = 0.42
    bump1.inputs["Distance"].default_value = 0.02
    nt.links.new(grain.outputs["Fac"], bump1.inputs["Height"])

    bump2 = nt.nodes.new("ShaderNodeBump")
    bump2.inputs["Strength"].default_value = 0.65
    bump2.inputs["Distance"].default_value = 0.045
    nt.links.new(vor.outputs["Distance"], bump2.inputs["Height"])
    nt.links.new(bump1.outputs["Normal"], bump2.inputs["Normal"])
    nt.links.new(bump2.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def build_wood_material(name="Mat_AgedOak"):
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = 0.0
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    mapping = nt.nodes.new("ShaderNodeMapping")
    mapping.inputs["Scale"].default_value = (1.5, 10.0, 1.5)  # Stretched grain
    nt.links.new(tex_coord.outputs["Object"], mapping.inputs["Vector"])

    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 12.0
    noise.inputs["Detail"].default_value = 10.0
    noise.inputs["Distortion"].default_value = 1.6
    nt.links.new(mapping.outputs["Vector"], noise.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.28
    ramp.color_ramp.elements[0].color = (0.045, 0.028, 0.018, 1.0)
    ramp.color_ramp.elements[1].position = 0.78
    ramp.color_ramp.elements[1].color = (0.145, 0.095, 0.055, 1.0)
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])

    ao_col = _wire_ao_cavity(nt, ramp.outputs["Color"], ao_distance=0.25, ao_strength=0.65)
    nt.links.new(ao_col, bsdf.inputs["Base Color"])

    rough = nt.nodes.new("ShaderNodeMapRange")
    rough.inputs["To Min"].default_value = 0.62
    rough.inputs["To Max"].default_value = 0.88
    nt.links.new(noise.outputs["Fac"], rough.inputs["Value"])
    nt.links.new(rough.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.36
    bump.inputs["Distance"].default_value = 0.015
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def build_metal_material(name: str, col_dark, col_bright, metallic=0.92, rough_min=0.20, rough_max=0.45, scale=28.0, bump_strength=0.18):
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = metallic
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = scale
    noise.inputs["Detail"].default_value = 8.0
    nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])

    col_mix = nt.nodes.new("ShaderNodeMix")
    col_mix.data_type = "RGBA"
    col_mix.inputs["A"].default_value = (*col_dark, 1.0)
    col_mix.inputs["B"].default_value = (*col_bright, 1.0)
    nt.links.new(noise.outputs["Fac"], col_mix.inputs["Factor"])

    ao_col = _wire_ao_cavity(nt, col_mix.outputs["Result"], ao_distance=0.20, ao_strength=0.60)
    nt.links.new(ao_col, bsdf.inputs["Base Color"])

    rough = nt.nodes.new("ShaderNodeMapRange")
    rough.inputs["To Min"].default_value = rough_min
    rough.inputs["To Max"].default_value = rough_max
    nt.links.new(noise.outputs["Fac"], rough.inputs["Value"])
    nt.links.new(rough.outputs["Result"], bsdf.inputs["Roughness"])

    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = bump_strength
    bump.inputs["Distance"].default_value = 0.010
    nt.links.new(noise.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return mat


def build_ember_material(name="Mat_GlowingEmbers"):
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Base Color"].default_value = (0.04, 0.02, 0.015, 1.0)
    bsdf.inputs["Roughness"].default_value = 0.90

    tex_coord = nt.nodes.new("ShaderNodeTexCoord")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 18.0
    noise.inputs["Detail"].default_value = 6.0
    nt.links.new(tex_coord.outputs["Object"], noise.inputs["Vector"])

    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.42
    ramp.color_ramp.elements[0].color = (0.0, 0.0, 0.0, 1.0)
    ramp.color_ramp.elements[1].position = 0.72
    ramp.color_ramp.elements[1].color = (1.0, 0.28, 0.03, 1.0)
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])

    nt.links.new(ramp.outputs["Color"], bsdf.inputs["Emission Color"])
    bsdf.inputs["Emission Strength"].default_value = 4.5
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
    return mat


def bake_pbr_maps(obj, tex_dir: str, prefix: str, res=1024):
    """Bakes procedural shader graph (including AO cavity darkening) into Albedo, Roughness, and Normal PNGs."""
    ensure_dir(tex_dir)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 16
    scene.cycles.use_denoising = False
    scene.render.bake.margin = 8
    scene.render.bake.normal_space = "TANGENT"

    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    saved_metallics = []
    for slot in obj.material_slots:
        mat = slot.material
        if not mat:
            continue
        for node in mat.node_tree.nodes:
            if node.type == "BSDF_PRINCIPLED":
                inp = node.inputs["Metallic"]
                saved_metallics.append((inp, inp.default_value))
                inp.default_value = 0.0

    def bake_channel(bake_type: str, suffix: str, colorspace: str, color_only=False):
        img_name = f"{prefix}_{suffix}"
        img = bpy.data.images.new(img_name, width=res, height=res, alpha=False)
        img.colorspace_settings.name = colorspace

        tex_nodes = []
        for slot in obj.material_slots:
            mat = slot.material
            if not mat:
                continue
            node = mat.node_tree.nodes.new("ShaderNodeTexImage")
            node.image = img
            mat.node_tree.nodes.active = node
            tex_nodes.append((mat, node))

        scene.render.bake.use_pass_direct = not color_only
        scene.render.bake.use_pass_indirect = not color_only
        scene.render.bake.use_pass_color = True
        bpy.ops.object.bake(type=bake_type)

        out_path = os.path.join(tex_dir, f"{img_name}.png")
        img.filepath_raw = out_path
        img.file_format = "PNG"
        img.save()

        for mat, node in tex_nodes:
            mat.node_tree.nodes.remove(node)
        return out_path

    albedo_path = bake_channel("DIFFUSE", "albedo", "sRGB", color_only=True)
    for inp, val in saved_metallics:
        inp.default_value = val

    rough_path = bake_channel("ROUGHNESS", "roughness", "Non-Color")
    normal_path = bake_channel("NORMAL", "normal", "Non-Color")
    return albedo_path, rough_path, normal_path


def make_baked_material(name: str, albedo_path: str, rough_path: str, normal_path: str, metallic=0.0, emission_color=None, emission_strength=0.0):
    mat = bpy.data.materials.new(name=name)
    nt = mat.node_tree
    nt.nodes.clear()

    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    bsdf.inputs["Metallic"].default_value = metallic
    if emission_color is not None:
        bsdf.inputs["Emission Color"].default_value = (*emission_color, 1.0)
        bsdf.inputs["Emission Strength"].default_value = emission_strength
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    def add_img(path, colorspace):
        n = nt.nodes.new("ShaderNodeTexImage")
        img = bpy.data.images.load(path, check_existing=True)
        img.colorspace_settings.name = colorspace
        n.image = img
        return n

    tex_alb = add_img(albedo_path, "sRGB")
    tex_rgh = add_img(rough_path, "Non-Color")
    tex_nrm = add_img(normal_path, "Non-Color")
    norm_map = nt.nodes.new("ShaderNodeNormalMap")

    nt.links.new(tex_alb.outputs["Color"], bsdf.inputs["Base Color"])
    nt.links.new(tex_rgh.outputs["Color"], bsdf.inputs["Roughness"])
    nt.links.new(tex_nrm.outputs["Color"], norm_map.inputs["Color"])
    nt.links.new(norm_map.outputs["Normal"], bsdf.inputs["Normal"])
    return mat
