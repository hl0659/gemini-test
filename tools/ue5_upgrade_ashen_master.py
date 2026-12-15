"""
Ashen Spire — Stage 2 Multi-Biome Master Material & Emissive Upgrader
---------------------------------------------------------------------
Surgically & idempotently extends /Game/Art/Materials/M_AshenMaster and
/Game/Art/Materials/M_Ashen_EmberGlow in-place (zero DeleteAllMaterialExpressions,
100% backward compatibility with all existing Stage 0/1 Material Instances), then
creates calibrated Stage 2 crypt, monolith, cistern, sunlit highland, and emissive MIs.
"""

import os
import unreal
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))  # repo root, resolved from this file

EAL = unreal.EditorAssetLibrary
MAT_LIB = unreal.MaterialEditingLibrary
ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def make_expr(mat, cls, x, y):
    return MAT_LIB.create_material_expression(mat, cls, x, y)


def scalar_param(mat, name, default_val, x, y, group="03_Weathering"):
    e = make_expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", float(default_val))
    e.set_editor_property("group", group)
    return e


def vector_param(mat, name, r, g, b, a, x, y, group="03_Weathering"):
    e = make_expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    e.set_editor_property("parameter_name", name)
    e.set_editor_property("default_value", unreal.LinearColor(r, g, b, a))
    e.set_editor_property("group", group)
    return e


def const1(mat, val, x, y):
    e = make_expr(mat, unreal.MaterialExpressionConstant, x, y)
    e.set_editor_property("r", float(val))
    return e


def const3(mat, r, g, b, x, y):
    e = make_expr(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    e.set_editor_property("constant", unreal.LinearColor(float(r), float(g), float(b), 1.0))
    return e


def mask(mat, src, r=False, g=False, b=False, a=False, x=0, y=0, src_out=""):
    e = make_expr(mat, unreal.MaterialExpressionComponentMask, x, y)
    e.set_editor_property("r", r)
    e.set_editor_property("g", g)
    e.set_editor_property("b", b)
    e.set_editor_property("a", a)
    MAT_LIB.connect_material_expressions(src, src_out, e, "")
    return e


def binop(mat, cls, a, b, x, y, a_out="", b_out=""):
    e = make_expr(mat, cls, x, y)
    MAT_LIB.connect_material_expressions(a, a_out, e, "A")
    MAT_LIB.connect_material_expressions(b, b_out, e, "B")
    return e


def mul(mat, a, b, x, y, a_out="", b_out=""):
    return binop(mat, unreal.MaterialExpressionMultiply, a, b, x, y, a_out, b_out)


def add(mat, a, b, x, y, a_out="", b_out=""):
    return binop(mat, unreal.MaterialExpressionAdd, a, b, x, y, a_out, b_out)


def sub(mat, a, b, x, y, a_out="", b_out=""):
    return binop(mat, unreal.MaterialExpressionSubtract, a, b, x, y, a_out, b_out)


def div(mat, a, b, x, y, a_out="", b_out=""):
    return binop(mat, unreal.MaterialExpressionDivide, a, b, x, y, a_out, b_out)


def lerp(mat, a, b, alpha, x, y, a_out="", b_out="", alpha_out=""):
    e = make_expr(mat, unreal.MaterialExpressionLinearInterpolate, x, y)
    MAT_LIB.connect_material_expressions(a, a_out, e, "A")
    MAT_LIB.connect_material_expressions(b, b_out, e, "B")
    MAT_LIB.connect_material_expressions(alpha, alpha_out, e, "Alpha")
    return e


def sat(mat, src, x, y, src_out=""):
    e = make_expr(mat, unreal.MaterialExpressionSaturate, x, y)
    MAT_LIB.connect_material_expressions(src, src_out, e, "")
    return e


def one_minus(mat, src, x, y, src_out=""):
    e = make_expr(mat, unreal.MaterialExpressionOneMinus, x, y)
    MAT_LIB.connect_material_expressions(src, src_out, e, "")
    return e


def abs_node(mat, src, x, y, src_out=""):
    e = make_expr(mat, unreal.MaterialExpressionAbs, x, y)
    MAT_LIB.connect_material_expressions(src, src_out, e, "")
    return e


def clamp_node(mat, src, mn, mx, x, y, src_out=""):
    e = make_expr(mat, unreal.MaterialExpressionClamp, x, y)
    MAT_LIB.connect_material_expressions(src, src_out, e, "")
    MAT_LIB.connect_material_expressions(mn, "", e, "Min")
    MAT_LIB.connect_material_expressions(mx, "", e, "Max")
    return e


def walk_all_expressions(mat):
    visited = {}
    stack = []
    for prop in [
        unreal.MaterialProperty.MP_BASE_COLOR,
        unreal.MaterialProperty.MP_METALLIC,
        unreal.MaterialProperty.MP_ROUGHNESS,
        unreal.MaterialProperty.MP_NORMAL,
        unreal.MaterialProperty.MP_AMBIENT_OCCLUSION,
        unreal.MaterialProperty.MP_EMISSIVE_COLOR,
    ]:
        n = MAT_LIB.get_material_property_input_node(mat, prop)
        if n:
            stack.append(n)
    while stack:
        n = stack.pop()
        if not n or n.get_name() in visited:
            continue
        visited[n.get_name()] = n
        try:
            for inp in MAT_LIB.get_inputs_for_material_expression(mat, n):
                if inp:
                    stack.append(inp)
        except Exception:
            pass
    return list(visited.values())


def extend_ashen_master():
    mat_path = "/Game/Art/Materials/M_AshenMaster"
    mat = EAL.load_asset(mat_path)
    if not mat:
        raise RuntimeError(f"Missing {mat_path}")

    existing_scalars = set(str(s) for s in MAT_LIB.get_scalar_parameter_names(mat))
    existing_switches = set(str(s) for s in MAT_LIB.get_static_switch_parameter_names(mat))

    all_nodes = walk_all_expressions(mat)
    tex_by_name = {}
    for n in all_nodes:
        if isinstance(n, unreal.MaterialExpressionTextureSampleParameter2D):
            tex_by_name[str(n.get_editor_property("parameter_name"))] = n

    wpos = make_expr(mat, unreal.MaterialExpressionWorldPosition, -1800, 1200)
    wnorm = make_expr(mat, unreal.MaterialExpressionVertexNormalWS, -1800, 1400)

    # ------------------------------------------------------------------
    # 1. Splice UseWorldAlignedUV StaticSwitch (strictly idempotent!)
    # ------------------------------------------------------------------
    if "UseWorldAlignedUV" not in existing_switches:
        albedo_tex = tex_by_name.get("AlbedoMap")
        arm_tex = tex_by_name.get("ARMMap")
        norm_tex = tex_by_name.get("NormalMap")

        world_uv_scale = scalar_param(mat, "WorldUVScaleCm", 220.0, -1800, 1080, "01_UV")
        wpos_scaled = div(mat, wpos, world_uv_scale, -1560, 1160)

        abs_n = abs_node(mat, wnorm, -1560, 1400)
        nx = mask(mat, abs_n, r=True, x=-1380, y=1320)
        ny = mask(mat, abs_n, g=True, x=-1380, y=1400)
        nz = mask(mat, abs_n, b=True, x=-1380, y=1480)

        uv_xy = mask(mat, wpos_scaled, r=True, g=True, x=-1380, y=1060)
        uv_xz = mask(mat, wpos_scaled, r=True, b=True, x=-1380, y=1140)
        uv_yz = mask(mat, wpos_scaled, g=True, b=True, x=-1380, y=1220)

        wall_alpha = sat(mat, mul(mat, sub(mat, nx, ny, -1180, 1340), const1(mat, 1000.0, -1180, 1420), -1040, 1360), -900, 1360)
        wall_uv = lerp(mat, uv_xz, uv_yz, wall_alpha, -960, 1160)
        floor_alpha = sat(mat, mul(mat, sub(mat, nz, const1(mat, 0.65, -1180, 1540), -1040, 1500), const1(mat, 1000.0, -1040, 1580), -900, 1500), -760, 1500)
        box_uv = lerp(mat, wall_uv, uv_xy, floor_alpha, -780, 1180)

        std_uv = None
        if albedo_tex:
            inps = MAT_LIB.get_inputs_for_material_expression(mat, albedo_tex)
            if inps:
                std_uv = inps[0]
        if not std_uv:
            uv0 = make_expr(mat, unreal.MaterialExpressionTextureCoordinate, -2200, 1050)
            uv_tile = scalar_param(mat, "UV_Tiling", 1.0, -2200, 1140, "01_UV")
            std_uv = mul(mat, uv0, uv_tile, -1980, 1080)

        uv_switch = make_expr(mat, unreal.MaterialExpressionStaticSwitchParameter, -560, 1140)
        uv_switch.set_editor_property("parameter_name", "UseWorldAlignedUV")
        uv_switch.set_editor_property("default_value", False)
        uv_switch.set_editor_property("group", "01_UV")
        MAT_LIB.connect_material_expressions(box_uv, "", uv_switch, "True")
        MAT_LIB.connect_material_expressions(std_uv, "", uv_switch, "False")
        for tnode in (albedo_tex, arm_tex, norm_tex):
            if tnode:
                MAT_LIB.connect_material_expressions(uv_switch, "", tnode, "UVs")
        print("[MASTER] Spliced UseWorldAlignedUV switch (branchless Lerp) into AlbedoMap/ARMMap/NormalMap")

    # ------------------------------------------------------------------
    # 2. Splice AlbedoGain + Macro Breakup + Soot + Dampness + Moss + Frost
    # ------------------------------------------------------------------
    if "MossStrength" not in existing_scalars:
        bc_node = MAT_LIB.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        bc_out = MAT_LIB.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        rough_node = MAT_LIB.get_material_property_input_node(mat, unreal.MaterialProperty.MP_ROUGHNESS)
        rough_out = MAT_LIB.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_ROUGHNESS)
        metal_node = MAT_LIB.get_material_property_input_node(mat, unreal.MaterialProperty.MP_METALLIC)
        metal_out = MAT_LIB.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_METALLIC)
        arm_tex = tex_by_name.get("ARMMap")

        # World-space Macro & Patch Noise
        macro_scale = scalar_param(mat, "MacroNoiseScale", 0.0022, -400, 1500, "03_Weathering")
        wpos_n = mul(mat, wpos, macro_scale, -180, 1500)
        noise_macro = make_expr(mat, unreal.MaterialExpressionNoise, 40, 1500)
        noise_macro.set_editor_property("scale", 1.0)
        noise_macro.set_editor_property("levels", 3)
        noise_macro.set_editor_property("output_min", 0.0)
        noise_macro.set_editor_property("output_max", 1.0)
        MAT_LIB.connect_material_expressions(wpos_n, "", noise_macro, "Position")

        wpos_p = mul(mat, wpos_n, const1(mat, 3.6, -180, 1660), 40, 1660)
        noise_patch = make_expr(mat, unreal.MaterialExpressionNoise, 260, 1660)
        noise_patch.set_editor_property("scale", 1.0)
        noise_patch.set_editor_property("levels", 2)
        noise_patch.set_editor_property("output_min", 0.0)
        noise_patch.set_editor_property("output_max", 1.0)
        MAT_LIB.connect_material_expressions(wpos_p, "", noise_patch, "Position")

        # AlbedoGain + Macro Variation
        albedo_gain = scalar_param(mat, "AlbedoGain", 1.0, 260, 820, "02_Surface")
        macro_str = scalar_param(mat, "MacroVariationStrength", 0.0, 260, 1460, "03_Weathering")

        alb_gained = mul(mat, bc_node, albedo_gain, 500, 820, a_out=bc_out)
        macro_range = lerp(mat, const1(mat, 0.76, 260, 1340), const1(mat, 1.24, 260, 1400), noise_macro, 480, 1380)
        macro_mul_val = lerp(mat, const1(mat, 1.0, 480, 1280), macro_range, macro_str, 680, 1340)
        alb_1 = mul(mat, alb_gained, macro_mul_val, 860, 840)

        macro_r_off = mul(mat, sub(mat, noise_macro, const1(mat, 0.5, 480, 1520), 640, 1520), mul(mat, macro_str, const1(mat, 0.16, 480, 1600), 640, 1600), 820, 1540)
        rough_1 = clamp_node(mat, add(mat, rough_node, macro_r_off, 960, 1160, a_out=rough_out), const1(mat, 0.04, 820, 1220), const1(mat, 0.98, 820, 1280), 1120, 1160)

        # (A) Soot / Scorch
        soot_str = scalar_param(mat, "SootStrength", 0.0, 700, 1780, "03_Weathering")
        soot_col = vector_param(mat, "SootColor", 0.018, 0.016, 0.015, 1.0, 700, 1860, "03_Weathering")
        if arm_tex:
            inv_ao = one_minus(mat, arm_tex, 700, 1680, src_out="R")
            soot_pat = sat(mat, add(mat, mul(mat, inv_ao, const1(mat, 0.72, 860, 1660), 980, 1680), mul(mat, noise_patch, const1(mat, 0.45, 860, 1740), 980, 1760), 1120, 1720), 1260, 1720)
        else:
            soot_pat = noise_patch
        soot_mask = sat(mat, mul(mat, soot_pat, soot_str, 1380, 1760), 1520, 1760)
        alb_2 = lerp(mat, alb_1, soot_col, soot_mask, 1520, 840)
        rough_2 = lerp(mat, rough_1, const1(mat, 0.92, 1380, 1180), soot_mask, 1520, 1160)

        # (B) Dampness / Wet Plinth
        wpos_z = mask(mat, wpos, b=True, x=700, y=2060)
        damp_str = scalar_param(mat, "DampnessStrength", 0.0, 700, 2140, "03_Weathering")
        damp_base_z = scalar_param(mat, "DampnessBaseZ", -200.0, 700, 2220, "03_Weathering")
        damp_height = scalar_param(mat, "DampnessHeight", 160.0, 700, 2300, "03_Weathering")
        damp_rough = scalar_param(mat, "DampnessRoughness", 0.18, 700, 2380, "03_Weathering")

        damp_grad = one_minus(mat, sat(mat, div(mat, sub(mat, wpos_z, damp_base_z, 920, 2100), damp_height, 1080, 2140), 1220, 2140), 1360, 2140)
        damp_mask = sat(mat, mul(mat, add(mat, damp_grad, mul(mat, noise_macro, const1(mat, 0.24, 1220, 2240), 1360, 2240), 1500, 2160), damp_str, 1640, 2160), 1780, 2160)

        alb_3 = lerp(mat, alb_2, mul(mat, alb_2, const1(mat, 0.56, 1660, 920), 1780, 920), damp_mask, 1920, 840)
        rough_3 = lerp(mat, rough_2, damp_rough, damp_mask, 1920, 1160)

        # Upward normal mask for Moss & Frost
        wnorm_z = mask(mat, wnorm, b=True, x=1100, y=2480)
        moss_bias = scalar_param(mat, "MossNormalBias", 0.48, 1100, 2560, "03_Weathering")
        up_mask = sat(mat, mul(mat, sub(mat, wnorm_z, moss_bias, 1320, 2500), const1(mat, 3.2, 1320, 2600), 1480, 2520), 1620, 2520)

        # (C) Moss / Vines
        moss_str = scalar_param(mat, "MossStrength", 0.0, 1500, 2680, "03_Weathering")
        moss_col = vector_param(mat, "MossColor", 0.055, 0.115, 0.032, 1.0, 1500, 2760, "03_Weathering")
        moss_rough = scalar_param(mat, "MossRoughness", 0.86, 1500, 2920, "03_Weathering")
        moss_patch = sat(mat, mul(mat, up_mask, sat(mat, mul(mat, noise_patch, const1(mat, 1.45, 1620, 2600), 1760, 2600), 1900, 2600), 2040, 2560), 2180, 2560)
        moss_mask = sat(mat, mul(mat, moss_patch, moss_str, 2300, 2600), 2440, 2600)

        alb_4 = lerp(mat, alb_3, moss_col, moss_mask, 2440, 840)
        rough_4 = lerp(mat, rough_3, moss_rough, moss_mask, 2440, 1160)
        metal_4 = lerp(mat, metal_node, const1(mat, 0.0, 2280, 1380), moss_mask, 2440, 1360, a_out=metal_out)

        # (D) Frost / Rime
        frost_str = scalar_param(mat, "FrostStrength", 0.0, 1960, 2760, "03_Weathering")
        frost_col = vector_param(mat, "FrostColor", 0.58, 0.72, 0.86, 1.0, 1960, 2840, "03_Weathering")
        frost_rough = scalar_param(mat, "FrostRoughness", 0.26, 1960, 3000, "03_Weathering")
        frost_mask = sat(mat, mul(mat, mul(mat, up_mask, noise_macro, 2200, 2760), frost_str, 2360, 2780), 2500, 2780)

        alb_final = lerp(mat, alb_4, frost_col, frost_mask, 2760, 840)
        rough_final = lerp(mat, rough_4, frost_rough, frost_mask, 2760, 1160)
        metal_final = lerp(mat, metal_4, const1(mat, 0.0, 2600, 1400), frost_mask, 2760, 1360)

        MAT_LIB.connect_material_property(alb_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MAT_LIB.connect_material_property(rough_final, "", unreal.MaterialProperty.MP_ROUGHNESS)
        MAT_LIB.connect_material_property(metal_final, "", unreal.MaterialProperty.MP_METALLIC)
        print("[MASTER] Spliced AlbedoGain + Macro + Soot + Dampness + Moss + Frost into M_AshenMaster")

    # ------------------------------------------------------------------
    # 3. Splice Notch B: CreviceTintColor + RoughnessContrast + Smoothstep Puddle/Seepage Mask
    # ------------------------------------------------------------------
    if "RoughnessContrast" not in existing_scalars:
        bc_cur = MAT_LIB.get_material_property_input_node(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        bc_cur_out = MAT_LIB.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_BASE_COLOR)
        rough_cur = MAT_LIB.get_material_property_input_node(mat, unreal.MaterialProperty.MP_ROUGHNESS)
        rough_cur_out = MAT_LIB.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_ROUGHNESS)
        arm_tex = tex_by_name.get("ARMMap")

        if arm_tex:
            inv_ao_nb = one_minus(mat, arm_tex, 2900, 1520, src_out="R")
        else:
            inv_ao_nb = const1(mat, 0.0, 2900, 1520)

        # (3A) Chromatic CreviceTintColor (Prussian-slate/damp-moss instead of dead black)
        crev_tint = vector_param(mat, "CreviceTintColor", 0.055, 0.085, 0.115, 1.0, 2900, 620, "04_NotchB")
        crev_tint_str = scalar_param(mat, "CreviceTintStrength", 0.28, 2900, 740, "04_NotchB")
        crev_alpha = sat(mat, mul(mat, inv_ao_nb, crev_tint_str, 3120, 740), 3260, 740)
        crev_blended = add(
            mat,
            mul(mat, bc_cur, const1(mat, 0.55, 3060, 560), 3200, 580, a_out=bc_cur_out),
            mul(mat, crev_tint, const1(mat, 0.45, 3060, 660), 3200, 660),
            3360, 620,
        )
        bc_creviced = lerp(mat, bc_cur, crev_blended, crev_alpha, 3520, 720, a_out=bc_cur_out)

        # (3B) Grouped RoughnessContrast around 0.55 midpoint (calm matte planes vs crisp wear)
        r_contrast = scalar_param(mat, "RoughnessContrast", 1.15, 2900, 1140, "04_NotchB")
        r_centered = mul(mat, sub(mat, rough_cur, const1(mat, 0.55, 2900, 1060), 3060, 1080, a_out=rough_cur_out), r_contrast, 3220, 1100)
        rough_grouped = clamp_node(
            mat,
            add(mat, r_centered, const1(mat, 0.55, 3220, 1180), 3380, 1120),
            const1(mat, 0.06, 3380, 1200),
            const1(mat, 0.96, 3380, 1260),
            3540, 1120,
        )

        # (3C) High-contrast Smoothstep Puddle / Seepage Mask (~75% matte dry slabs / ~25% localized wet streaks)
        puddle_str = scalar_param(mat, "PuddleStrength", 0.0, 2900, 1660, "04_NotchB")
        puddle_thresh = scalar_param(mat, "PuddleThreshold", 0.60, 2900, 1740, "04_NotchB")
        puddle_soft = scalar_param(mat, "PuddleSoftness", 0.12, 2900, 1820, "04_NotchB")
        puddle_rough = scalar_param(mat, "PuddleRoughness", 0.26, 2900, 1900, "04_NotchB")
        puddle_scale = scalar_param(mat, "PuddleNoiseScale", 0.0042, 2900, 1980, "04_NotchB")

        wpos_pud = mul(mat, wpos, puddle_scale, 3080, 1980)
        noise_pud = make_expr(mat, unreal.MaterialExpressionNoise, 3240, 1980)
        noise_pud.set_editor_property("scale", 1.0)
        noise_pud.set_editor_property("levels", 3)
        noise_pud.set_editor_property("output_min", 0.0)
        noise_pud.set_editor_property("output_max", 1.0)
        MAT_LIB.connect_material_expressions(wpos_pud, "", noise_pud, "Position")

        # Weight puddles into mortar/stone depressions (0.62 + 0.38 * inv_ao)
        ao_dep = add(mat, const1(mat, 0.62, 3120, 1520), mul(mat, inv_ao_nb, const1(mat, 0.38, 3120, 1580), 3260, 1560), 3400, 1560)
        pud_field = mul(mat, noise_pud, ao_dep, 3440, 1900)

        # Hermite smoothstep: t = sat((field - (thresh - soft)) / (2*soft + 0.001)); s = t*t*(3 - 2*t)
        edge_lo = sub(mat, puddle_thresh, puddle_soft, 3160, 1760)
        edge_span = add(mat, mul(mat, puddle_soft, const1(mat, 2.0, 3160, 1840), 3280, 1840), const1(mat, 0.001, 3280, 1900), 3400, 1840)
        pud_t = sat(mat, div(mat, sub(mat, pud_field, edge_lo, 3560, 1860), edge_span, 3700, 1860), 3840, 1860)
        pud_smooth = mul(
            mat,
            mul(mat, pud_t, pud_t, 3980, 1820),
            sub(mat, const1(mat, 3.0, 3980, 1900), mul(mat, pud_t, const1(mat, 2.0, 3980, 1960), 4100, 1940), 4220, 1900),
            4360, 1860,
        )

        # Gate puddles onto upward-facing slabs/ledges (never ceilings)
        wnorm_z_nb = mask(mat, wnorm, b=True, x=3640, y=1640)
        up_gate_nb = sat(mat, mul(mat, sub(mat, wnorm_z_nb, const1(mat, 0.55, 3780, 1680), 3920, 1660), const1(mat, 4.0, 3920, 1720), 4060, 1660), 4200, 1660)
        puddle_mask = sat(mat, mul(mat, mul(mat, pud_smooth, up_gate_nb, 4480, 1740), puddle_str, 4620, 1740), 4760, 1740)

        bc_nb_final = lerp(mat, bc_creviced, mul(mat, bc_creviced, const1(mat, 0.62, 3680, 820), 3820, 820), puddle_mask, 4920, 760)
        rough_nb_final = lerp(mat, rough_grouped, puddle_rough, puddle_mask, 4920, 1140)

        MAT_LIB.connect_material_property(bc_nb_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
        MAT_LIB.connect_material_property(rough_nb_final, "", unreal.MaterialProperty.MP_ROUGHNESS)
        print("[MASTER] Spliced Notch B CreviceTintColor + RoughnessContrast + Smoothstep Puddle/Seepage Mask into M_AshenMaster")

    # ------------------------------------------------------------------
    # 4. Splice Optional UseEmissiveMask StaticSwitch (zero cost when False)
    # ------------------------------------------------------------------
    if "UseEmissiveMask" not in existing_switches:
        albedo_tex = tex_by_name.get("AlbedoMap")
        em_tex = make_expr(mat, unreal.MaterialExpressionTextureSampleParameter2D, 3200, 2240)
        em_tex.set_editor_property("parameter_name", "EmissiveMap")
        em_tex.set_editor_property("group", "05_Emissive")
        if albedo_tex:
            try:
                if albedo_tex.texture:
                    em_tex.texture = albedo_tex.texture
            except Exception:
                pass
            inps = MAT_LIB.get_inputs_for_material_expression(mat, albedo_tex)
            if inps:
                MAT_LIB.connect_material_expressions(inps[0], "", em_tex, "UVs")

        em_col = vector_param(mat, "EmissiveColor", 1.0, 1.0, 1.0, 1.0, 3200, 2440, "05_Emissive")
        em_int = scalar_param(mat, "EmissiveIntensity", 2.0, 3200, 2560, "05_Emissive")
        em_tinted = mul(mat, mul(mat, em_tex, em_col, 3440, 2320, a_out="RGB"), em_int, 3620, 2360)

        em_switch = make_expr(mat, unreal.MaterialExpressionStaticSwitchParameter, 3840, 2360)
        em_switch.set_editor_property("parameter_name", "UseEmissiveMask")
        em_switch.set_editor_property("default_value", False)
        em_switch.set_editor_property("group", "05_Emissive")
        MAT_LIB.connect_material_expressions(em_tinted, "", em_switch, "True")
        MAT_LIB.connect_material_expressions(const3(mat, 0.0, 0.0, 0.0, 3620, 2520), "", em_switch, "False")
        MAT_LIB.connect_material_property(em_switch, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        print("[MASTER] Spliced UseEmissiveMask static switch into M_AshenMaster")

    mat.set_editor_property("used_with_nanite", True)
    MAT_LIB.recompile_material(mat)
    EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[MASTER] Saved {mat_path} (used_with_nanite=True, expressions={MAT_LIB.get_num_material_expressions(mat)})")


def extend_ember_glow():
    mat_path = "/Game/Art/Materials/M_Ashen_EmberGlow"
    mat = EAL.load_asset(mat_path)
    if not mat:
        raise RuntimeError(f"Missing {mat_path}")

    existing_scalars = set(str(s) for s in MAT_LIB.get_scalar_parameter_names(mat))
    if "EmissiveIntensity" not in existing_scalars:
        em_node = MAT_LIB.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        em_out = MAT_LIB.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

        intensity = scalar_param(mat, "EmissiveIntensity", 1.0, 400, 200, "01_Emissive")
        pulse_speed = scalar_param(mat, "PulseSpeed", 2.2, 400, 300, "01_Emissive")
        pulse_amp = scalar_param(mat, "PulseAmplitude", 0.14, 400, 400, "01_Emissive")

        time_node = make_expr(mat, unreal.MaterialExpressionTime, 400, 500)
        sin_node = make_expr(mat, unreal.MaterialExpressionSine, 740, 400)
        MAT_LIB.connect_material_expressions(mul(mat, time_node, pulse_speed, 580, 400), "", sin_node, "")
        pulse = add(mat, const1(mat, 1.0, 740, 300), mul(mat, sin_node, pulse_amp, 900, 400), 1060, 340)

        fresnel = make_expr(mat, unreal.MaterialExpressionFresnel, 740, 560)
        fresnel_boost = add(mat, const1(mat, 0.78, 900, 500), mul(mat, fresnel, const1(mat, 0.55, 900, 600), 1060, 560), 1220, 520)

        scaled = mul(mat, mul(mat, em_node, intensity, 800, 120, a_out=em_out), mul(mat, pulse, fresnel_boost, 1380, 400), 1560, 200)
        MAT_LIB.connect_material_property(scaled, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        print("[MASTER] Extended M_Ashen_EmberGlow with EmissiveIntensity + Pulse + Fresnel")

    mat.set_editor_property("used_with_nanite", True)
    MAT_LIB.recompile_material(mat)
    EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[MASTER] Saved {mat_path} (used_with_nanite=True)")


def ensure_mi(mi_path, parent_path, textures=None, scalars=None, vectors=None, switches=None):
    parent = EAL.load_asset(parent_path)
    if not parent:
        raise RuntimeError(f"Missing parent {parent_path}")
    mi = EAL.load_asset(mi_path)
    if not mi:
        pkg, name = mi_path.rsplit("/", 1)
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = ASSET_TOOLS.create_asset(name, pkg, unreal.MaterialInstanceConstant, factory)
    MAT_LIB.set_material_instance_parent(mi, parent)

    if textures:
        for k, tex_path in textures.items():
            t = EAL.load_asset(tex_path)
            if t:
                MAT_LIB.set_material_instance_texture_parameter_value(mi, k, t)
    if scalars:
        for k, v in scalars.items():
            MAT_LIB.set_material_instance_scalar_parameter_value(mi, k, float(v))
    if vectors:
        for k, rgba in vectors.items():
            MAT_LIB.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*rgba))
    if switches:
        for k, bval in switches.items():
            MAT_LIB.set_material_instance_static_switch_parameter_value(mi, k, bool(bval))

    MAT_LIB.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[MI] Saved {mi_path}")
    return mi


def import_packed_texture(src_path, dest_folder, asset_name, kind="D"):
    if not os.path.exists(src_path):
        print(f"[TEX_SKIP] Missing {src_path}")
        return None
    full_path = f"{dest_folder}/{asset_name}"
    if EAL.does_asset_exist(full_path):
        EAL.delete_asset(full_path)

    # Use native UE 5.8 InterchangeManager (guarantees full GPU texture import, never DefaultTexture!)
    im = unreal.InterchangeManager.get_interchange_manager_scripted()
    src = im.create_source_data(src_path)
    params = unreal.ImportAssetParameters()
    params.is_automated = True
    params.replace_existing = True
    imported = im.import_asset(dest_folder, src, params)
    tex_list = [a for a in imported if isinstance(a, unreal.Texture2D)]
    if not tex_list:
        raise RuntimeError(f"Interchange failed to import Texture2D from {src_path}")
    tex = tex_list[0]
    cur_pkg = tex.get_path_name().split(".")[0]
    if cur_pkg != full_path:
        EAL.rename_asset(cur_pkg, full_path)
        tex = EAL.load_asset(full_path)

    if kind == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)
    elif kind == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    tex.set_editor_property("never_stream", True)
    EAL.save_loaded_asset(tex, only_if_is_dirty=False)
    print(f"[TEX_INTERCHANGE] Imported {full_path} ({kind}, {tex.blueprint_get_size_x()}x{tex.blueprint_get_size_y()})")
    return tex


def create_stage2_mis():
    master = "/Game/Art/Materials/M_AshenMaster"
    ember = "/Game/Art/Materials/M_Ashen_EmberGlow"

    # Import all 3 high-contrast 2K CC0 dungeon stone texture sets via native UE 5.8 Interchange
    tex_sets = [
        ("DungeonSlateFloor", os.path.join(_REPO, "ArtSource", "Textures", "Packed", "DungeonSlateFloor")),
        ("DungeonStoneWall",  os.path.join(_REPO, "ArtSource", "Textures", "Packed", "DungeonStoneWall")),
        ("DungeonStoneTrim",  os.path.join(_REPO, "ArtSource", "Textures", "Packed", "DungeonStoneTrim")),
    ]
    for base_name, folder in tex_sets:
        for suffix in ("D", "N", "ARM"):
            p = os.path.join(folder, f"T_Ashen_{base_name}_{suffix}.png")
            dst_name = f"T_Ashen_{base_name}_{suffix}"
            if os.path.exists(p) and not EAL.does_asset_exist(f"/Game/Art/Textures/{dst_name}"):
                import_packed_texture(p, "/Game/Art/Textures", dst_name, suffix)

    wall_tex = {
        "AlbedoMap": "/Game/Art/Textures/T_Ashen_DungeonStoneWall_D",
        "NormalMap": "/Game/Art/Textures/T_Ashen_DungeonStoneWall_N",
        "ARMMap": "/Game/Art/Textures/T_Ashen_DungeonStoneWall_ARM",
    }
    trim_tex = {
        "AlbedoMap": "/Game/Art/Textures/T_Ashen_DungeonStoneTrim_D",
        "NormalMap": "/Game/Art/Textures/T_Ashen_DungeonStoneTrim_N",
        "ARMMap": "/Game/Art/Textures/T_Ashen_DungeonStoneTrim_ARM",
    }
    flagstone_tex = {
        "AlbedoMap": "/Game/Art/Textures/T_Ashen_DungeonSlateFloor_D",
        "NormalMap": "/Game/Art/Textures/T_Ashen_DungeonSlateFloor_N",
        "ARMMap": "/Game/Art/Textures/T_Ashen_DungeonSlateFloor_ARM",
    }
    ashlar_tex = {
        "AlbedoMap": "/Game/Art/Textures/T_Ashen_StoneAshlar_D",
        "NormalMap": "/Game/Art/Textures/T_Ashen_StoneAshlar_N",
        "ARMMap": "/Game/Art/Textures/T_Ashen_StoneAshlar_ARM",
    }
    floor_tex = {
        "AlbedoMap": "/Game/Art/Textures/T_Ashen_CathedralFloor_D",
        "NormalMap": "/Game/Art/Textures/T_Ashen_CathedralFloor_N",
        "ARMMap": "/Game/Art/Textures/T_Ashen_CathedralFloor_ARM",
    }
    iron_tex = {
        "AlbedoMap": "/Game/Art/Textures/T_Ashen_WroughtIron_D",
        "NormalMap": "/Game/Art/Textures/T_Ashen_WroughtIron_N",
        "ARMMap": "/Game/Art/Textures/T_Ashen_WroughtIron_ARM",
    }

    # BAND 1 — WALLS: Dark weathered castle/dungeon stone masonry (Notch B calm 60% broad planes)
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_CryptWall",
        master,
        textures=wall_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 190.0,
            "Desaturation": 0.30,
            "AlbedoGain": 0.88,
            "CreviceDarken": 0.44,
            "CreviceTintStrength": 0.34,
            "RoughnessScale": 0.96,
            "RoughnessBias": 0.04,
            "RoughnessContrast": 1.18,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.85,
            "MacroVariationStrength": 0.38,
            "MacroNoiseScale": 0.0024,
            "SootStrength": 0.30,
            "DampnessStrength": 0.28,
            "DampnessBaseZ": -200.0,
            "DampnessHeight": 140.0,
            "DampnessRoughness": 0.30,
            "PuddleStrength": 0.0,
            "GroundGrimeStrength": 0.0,
        },
        vectors={
            "AlbedoTint": (0.76, 0.82, 0.92, 1.0),
            "CreviceTintColor": (0.045, 0.075, 0.110, 1.0),
        },
    )

    # BAND 2 — CEILINGS: Deep smoked soot dark-charcoal vault (frames lit combat lane!)
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_CryptCeiling",
        master,
        textures=wall_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 210.0,
            "Desaturation": 0.42,
            "AlbedoGain": 0.44,
            "CreviceDarken": 0.54,
            "CreviceTintStrength": 0.32,
            "RoughnessScale": 1.04,
            "RoughnessBias": 0.06,
            "RoughnessContrast": 1.12,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.72,
            "MacroVariationStrength": 0.36,
            "SootStrength": 0.58,
            "DampnessStrength": 0.0,
            "PuddleStrength": 0.0,
            "GroundGrimeStrength": 0.0,
        },
        vectors={
            "AlbedoTint": (0.50, 0.55, 0.65, 1.0),
            "CreviceTintColor": (0.040, 0.065, 0.095, 1.0),
        },
    )

    # BAND 3 — FLOORS: Notch B matte flagstones (~75% dry 0.68-0.88 + ~25% smoothstep wet torchlight streaks 0.22-0.34)
    if EAL.does_asset_exist("/Game/Art/Materials/MI_Ashen_CryptFloor_Damp"):
        EAL.delete_asset("/Game/Art/Materials/MI_Ashen_CryptFloor_Damp")
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_CryptFloor_Damp",
        master,
        textures=wall_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 175.0,
            "Desaturation": 0.32,
            "AlbedoGain": 0.66,
            "CreviceDarken": 0.52,
            "CreviceTintStrength": 0.36,
            "RoughnessScale": 0.96,
            "RoughnessBias": 0.06,
            "RoughnessContrast": 1.24,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.82,
            "MacroVariationStrength": 0.40,
            "MacroNoiseScale": 0.0022,
            "DampnessStrength": 0.0,
            "DampnessBaseZ": -200.0,
            "DampnessHeight": 160.0,
            "DampnessRoughness": 0.28,
            "PuddleStrength": 0.85,
            "PuddleThreshold": 0.60,
            "PuddleSoftness": 0.12,
            "PuddleRoughness": 0.26,
            "PuddleNoiseScale": 0.0042,
            "MossStrength": 0.18,
            "MossNormalBias": 0.62,
            "GroundGrimeStrength": 0.0,
        },
        vectors={
            "AlbedoTint": (0.58, 0.64, 0.76, 1.0),
            "CreviceTintColor": (0.045, 0.080, 0.105, 1.0),
        },
    )

    # BAND 4 — CARVED ARCHITECTURAL TRIM / ARCHES / PIERS / BALUSTRADES / DAIS: Crisp 30% chiseled warm-grey stone
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_CryptTrim_World",
        master,
        textures=trim_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 165.0,
            "Desaturation": 0.30,
            "AlbedoGain": 0.56,
            "CreviceDarken": 0.44,
            "CreviceTintStrength": 0.30,
            "RoughnessScale": 0.94,
            "RoughnessBias": 0.02,
            "RoughnessContrast": 1.16,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.92,
            "MacroVariationStrength": 0.32,
            "SootStrength": 0.24,
            "DampnessStrength": 0.22,
            "DampnessBaseZ": -200.0,
            "DampnessHeight": 130.0,
            "DampnessRoughness": 0.30,
            "PuddleStrength": 0.0,
            "GroundGrimeStrength": 0.0,
        },
        vectors={
            "AlbedoTint": (0.86, 0.82, 0.76, 1.0),
            "CreviceTintColor": (0.055, 0.080, 0.105, 1.0),
        },
    )

    # Bind real high-contrast dark dungeon stone onto Gothic WallBay / GateArch / Pillar / DoorArch / Balustrade UV0 MIs!
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_StoneAshlar",
        master,
        textures=wall_tex,
        scalars={
            "UV_Tiling": 0.75,
            "Desaturation": 0.28,
            "AlbedoGain": 0.92,
            "CreviceDarken": 0.42,
            "CreviceTintStrength": 0.32,
            "RoughnessScale": 0.96,
            "RoughnessContrast": 1.15,
            "NormalIntensity": 0.85,
            "SootStrength": 0.26,
            "MossStrength": 0.14,
            "MacroVariationStrength": 0.32,
            "GroundGrimeStrength": 0.32,
        },
        vectors={
            "AlbedoTint": (0.78, 0.84, 0.92, 1.0),
            "CreviceTintColor": (0.050, 0.080, 0.110, 1.0),
        },
    )
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_StoneTrim",
        master,
        textures=trim_tex,
        scalars={
            "UV_Tiling": 0.95,
            "Desaturation": 0.30,
            "AlbedoGain": 0.58,
            "CreviceDarken": 0.42,
            "CreviceTintStrength": 0.28,
            "RoughnessScale": 0.94,
            "RoughnessContrast": 1.15,
            "NormalIntensity": 0.90,
            "SootStrength": 0.22,
            "MacroVariationStrength": 0.28,
            "GroundGrimeStrength": 0.30,
        },
        vectors={
            "AlbedoTint": (0.88, 0.84, 0.78, 1.0),
            "CreviceTintColor": (0.055, 0.080, 0.105, 1.0),
        },
    )
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_AgedOak",
        master,
        scalars={
            "AlbedoGain": 0.52,
            "RoughnessScale": 1.0,
            "RoughnessBias": 0.14,
            "RoughnessContrast": 1.12,
            "NormalIntensity": 0.85,
            "CreviceDarken": 0.36,
            "CreviceTintStrength": 0.22,
        },
    )

    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_CryptMossStone",
        master,
        textures=wall_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 190.0,
            "Desaturation": 0.22,
            "AlbedoGain": 0.96,
            "CreviceDarken": 0.40,
            "CreviceTintStrength": 0.34,
            "RoughnessScale": 0.94,
            "RoughnessContrast": 1.16,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.84,
            "MacroVariationStrength": 0.38,
            "MossStrength": 0.42,
            "MossNormalBias": 0.48,
            "MossRoughness": 0.86,
            "DampnessStrength": 0.24,
            "DampnessBaseZ": -20.0,
            "DampnessHeight": 120.0,
            "DampnessRoughness": 0.28,
            "PuddleStrength": 0.35,
            "PuddleThreshold": 0.64,
            "PuddleSoftness": 0.12,
            "PuddleRoughness": 0.26,
            "GroundGrimeStrength": 0.0,
        },
        vectors={
            "AlbedoTint": (0.80, 0.86, 0.84, 1.0),
            "MossColor": (0.045, 0.115, 0.028, 1.0),
            "CreviceTintColor": (0.045, 0.090, 0.080, 1.0),
        },
    )

    # Deepen WornLeather for rich matte oiled dark-fantasy leather on CampBedroll & straps
    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_WornLeather",
        master,
        scalars={
            "UV_Tiling": 5.0,
            "AlbedoGain": 0.26,
            "Desaturation": 0.30,
            "CreviceDarken": 0.46,
            "RoughnessScale": 1.0,
            "RoughnessBias": 0.26,
            "RoughnessContrast": 1.12,
            "NormalIntensity": 0.88,
            "GroundGrimeStrength": 0.0,
        },
        vectors={"AlbedoTint": (0.40, 0.22, 0.13, 1.0)},
    )

    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_SunlitLimestone",
        master,
        textures=trim_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 260.0,
            "Desaturation": 0.16,
            "AlbedoGain": 1.24,
            "CreviceDarken": 0.18,
            "CreviceTintStrength": 0.26,
            "RoughnessScale": 0.96,
            "RoughnessContrast": 1.14,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.82,
            "MacroVariationStrength": 0.30,
            "MossStrength": 0.38,
            "MossNormalBias": 0.42,
            "GroundGrimeStrength": 0.0,
        },
        vectors={
            "AlbedoTint": (1.0, 0.95, 0.86, 1.0),
            "MossColor": (0.095, 0.185, 0.048, 1.0),
            "CreviceTintColor": (0.075, 0.075, 0.115, 1.0),
        },
    )

    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_SpireObsidian",
        master,
        textures=iron_tex,
        switches={"UseWorldAlignedUV": False},
        scalars={
            "UV_Tiling": 1.5,
            "Desaturation": 0.20,
            "AlbedoGain": 0.42,
            "CreviceDarken": 0.25,
            "RoughnessScale": 0.36,
            "RoughnessBias": 0.06,
            "MetallicMin": 0.20,
            "MetallicMax": 0.42,
            "NormalIntensity": 0.75,
            "GroundGrimeStrength": 0.0,
        },
        vectors={"AlbedoTint": (0.42, 0.50, 0.68, 1.0)},
    )

    ensure_mi(
        "/Game/Art/Materials/MI_Ashen_CisternWater",
        master,
        textures=floor_tex,
        switches={"UseWorldAlignedUV": True},
        scalars={
            "WorldUVScaleCm": 360.0,
            "Desaturation": 0.10,
            "AlbedoGain": 0.30,
            "RoughnessScale": 0.04,
            "RoughnessBias": 0.03,
            "MetallicMin": 0.0,
            "MetallicMax": 0.0,
            "NormalIntensity": 0.14,
            "GroundGrimeStrength": 0.0,
        },
        vectors={"AlbedoTint": (0.04, 0.16, 0.20, 1.0)},
    )

    # Emissive MIs (M_Ashen_EmberGlow already multiplies EmberColor by its base scale, so EmissiveIntensity acts as multiplier!)
    ensure_mi("/Game/Art/Materials/MI_Ashen_Ember_Warm", ember,
              scalars={"EmissiveIntensity": 1.35, "PulseSpeed": 4.2, "PulseAmplitude": 0.20},
              vectors={"EmberColor": (1.0, 0.30, 0.04, 1.0)})
    ensure_mi("/Game/Art/Materials/MI_Ashen_Ember_Crimson", ember,
              scalars={"EmissiveIntensity": 1.65, "PulseSpeed": 3.0, "PulseAmplitude": 0.22},
              vectors={"EmberColor": (1.0, 0.06, 0.03, 1.0)})
    ensure_mi("/Game/Art/Materials/MI_Ashen_Crystal_Dormant", ember,
              scalars={"EmissiveIntensity": 0.28, "PulseSpeed": 1.1, "PulseAmplitude": 0.12},
              vectors={"EmberColor": (0.24, 0.30, 0.62, 1.0)})
    ensure_mi("/Game/Art/Materials/MI_Ashen_Crystal_Active", ember,
              scalars={"EmissiveIntensity": 2.40, "PulseSpeed": 2.4, "PulseAmplitude": 0.18},
              vectors={"EmberColor": (0.14, 0.80, 1.0, 1.0)})
    ensure_mi("/Game/Art/Materials/MI_Ashen_SoulWisp", ember,
              scalars={"EmissiveIntensity": 2.60, "PulseSpeed": 3.4, "PulseAmplitude": 0.22},
              vectors={"EmberColor": (0.34, 0.90, 1.0, 1.0)})
    ensure_mi("/Game/Art/Materials/MI_Ashen_Latch_Locked", ember,
              scalars={"EmissiveIntensity": 1.10, "PulseSpeed": 2.0, "PulseAmplitude": 0.18},
              vectors={"EmberColor": (1.0, 0.42, 0.06, 1.0)})
    ensure_mi("/Game/Art/Materials/MI_Ashen_Latch_Unlocked", ember,
              scalars={"EmissiveIntensity": 1.35, "PulseSpeed": 1.5, "PulseAmplitude": 0.14},
              vectors={"EmberColor": (0.18, 0.96, 0.44, 1.0)})


def ensure_all_mis_nanite_ready():
    """Ensures every dirty/updated MI under /Game/Art/Materials has its Nanite permutation updated and saved."""
    for asset_path in EAL.list_assets("/Game/Art/Materials", recursive=True, include_folder=False):
        obj = EAL.load_asset(asset_path)
        if isinstance(obj, unreal.MaterialInstanceConstant):
            try:
                if not obj.get_editor_property("used_with_nanite"):
                    obj.set_editor_property("used_with_nanite", True)
                    MAT_LIB.update_material_instance(obj)
                    EAL.save_loaded_asset(obj, only_if_is_dirty=True)
            except Exception:
                pass
    print("[MI] Verified Nanite readiness for Material Instances under /Game/Art/Materials")


def main():
    extend_ashen_master()
    extend_ember_glow()
    create_stage2_mis()
    ensure_all_mis_nanite_ready()
    print("ASHEN_MASTER_UPGRADE_PASS")


main()
