"""
Ashen Spire — Dedicated Lightweight Character & Monster PBR Master Material
===========================================================================
Creates /Game/Art/Materials/M_AshenCharacter (~65 PS instructions, used_with_skeletal_mesh=True,
used_with_nanite=False, zero WorldPosition/Noise/WorldAlignedUV overhead) and reparents + calibrates
all Stage 2 character & Floor 1 monster Material Instances for L_MiniDungeon's dark-fantasy EV100:
  - MI_Ashen_AshHound
  - MI_Ashen_HighlandTroll
  - MI_Ashen_VaultGuardian
  - MI_Ashen_RivalArmor
  - MI_Ashen_RivalPyroArmor
  - MI_Ashen_FP_Gauntlet
"""

import os
import unreal

EAL = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()


def build_ashen_character_master():
    mat_path = "/Game/Art/Materials/M_AshenCharacter"
    if EAL.does_asset_exist(mat_path):
        mat = EAL.load_asset(mat_path)
        MAT.delete_all_material_expressions(mat)
    else:
        mat = AT.create_asset("M_AshenCharacter", "/Game/Art/Materials", unreal.Material, unreal.MaterialFactoryNew())

    mat.set_editor_property("used_with_skeletal_mesh", True)
    mat.set_editor_property("used_with_nanite", False)
    mat.set_editor_property("two_sided", False)

    def_d = EAL.load_asset("/Game/Art/Textures/T_Ashen_HighlandTroll_D")
    def_n = EAL.load_asset("/Game/Art/Textures/T_Ashen_HighlandTroll_N")
    def_arm = EAL.load_asset("/Game/Art/Textures/T_Ashen_HighlandTroll_ARM")

    def scalar(name, val, x, y, grp="01_Surface"):
        n = MAT.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", float(val))
        n.set_editor_property("group", grp)
        return n

    def vec(name, r, g, b, x, y, grp="01_Surface"):
        n = MAT.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", unreal.LinearColor(r, g, b, 1.0))
        n.set_editor_property("group", grp)
        return n

    def const1(val, x, y):
        n = MAT.create_material_expression(mat, unreal.MaterialExpressionConstant, x, y)
        n.set_editor_property("r", float(val))
        return n

    def const3(r, g, b, x, y):
        n = MAT.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, x, y)
        n.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
        return n

    # UV0 * UV_Tiling
    uv0 = MAT.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 120)
    uv_tile = scalar("UV_Tiling", 1.0, -1100, 220, "00_UV")
    uv_mul = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, -900, 140)
    MAT.connect_material_expressions(uv0, "", uv_mul, "A")
    MAT.connect_material_expressions(uv_tile, "", uv_mul, "B")

    # 3 Texture Parameters
    ts_d = MAT.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, -160)
    ts_d.set_editor_property("parameter_name", "AlbedoMap")
    ts_d.set_editor_property("group", "00_Textures")
    if def_d:
        ts_d.texture = def_d
    MAT.connect_material_expressions(uv_mul, "", ts_d, "UVs")

    ts_arm = MAT.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 120)
    ts_arm.set_editor_property("parameter_name", "ARMMap")
    ts_arm.set_editor_property("group", "00_Textures")
    ts_arm.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS
    if def_arm:
        ts_arm.texture = def_arm
    MAT.connect_material_expressions(uv_mul, "", ts_arm, "UVs")

    ts_n = MAT.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 420)
    ts_n.set_editor_property("parameter_name", "NormalMap")
    ts_n.set_editor_property("group", "00_Textures")
    ts_n.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if def_n:
        ts_n.texture = def_n
    MAT.connect_material_expressions(uv_mul, "", ts_n, "UVs")

    # BaseColor: Albedo * AlbedoTint * AlbedoGain -> Desaturation -> CreviceDarken + optional CreviceTintColor
    tint = vec("AlbedoTint", 1.0, 1.0, 1.0, -480, -300)
    mul_tint = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, -320, -200)
    MAT.connect_material_expressions(ts_d, "RGB", mul_tint, "A")
    MAT.connect_material_expressions(tint, "", mul_tint, "B")

    # Clean Gain=1.0 default for Notch B Cycles Golden bakes (legacy MIs still explicitly override their own gain)
    gain = scalar("AlbedoGain", 1.0, -320, -80)
    mul_gain = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, -160, -180)
    MAT.connect_material_expressions(mul_tint, "", mul_gain, "A")
    MAT.connect_material_expressions(gain, "", mul_gain, "B")

    desat_amt = scalar("Desaturation", 0.0, -160, -40)
    desat = MAT.create_material_expression(mat, unreal.MaterialExpressionDesaturation, 0, -180)
    MAT.connect_material_expressions(mul_gain, "", desat, "")
    MAT.connect_material_expressions(desat_amt, "", desat, "Fraction")

    crevice = scalar("CreviceDarken", 0.22, -160, 40)
    ao_lerp_bc = MAT.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 40, 20)
    MAT.connect_material_expressions(const1(1.0, -140, 100), "", ao_lerp_bc, "A")
    MAT.connect_material_expressions(ts_arm, "R", ao_lerp_bc, "B")
    MAT.connect_material_expressions(crevice, "", ao_lerp_bc, "Alpha")

    bc_creviced = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, 200, -140)
    MAT.connect_material_expressions(desat, "", bc_creviced, "A")
    MAT.connect_material_expressions(ao_lerp_bc, "", bc_creviced, "B")

    # Optional Notch B chromatic crevice tint (default strength 0.0 preserves legacy MIs 100%)
    crev_tint_col = vec("CreviceTintColor", 0.055, 0.085, 0.115, 200, -320, "02_NotchB")
    crev_tint_str = scalar("CreviceTintStrength", 0.0, 200, -240, "02_NotchB")
    inv_ao = MAT.create_material_expression(mat, unreal.MaterialExpressionOneMinus, 200, -40)
    MAT.connect_material_expressions(ts_arm, "R", inv_ao, "")
    crev_tint_a = MAT.create_material_expression(mat, unreal.MaterialExpressionSaturate, 360, -200)
    crev_tint_mul = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, 320, -120)
    MAT.connect_material_expressions(inv_ao, "", crev_tint_mul, "A")
    MAT.connect_material_expressions(crev_tint_str, "", crev_tint_mul, "B")
    MAT.connect_material_expressions(crev_tint_mul, "", crev_tint_a, "")
    bc_final = MAT.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 480, -160)
    MAT.connect_material_expressions(bc_creviced, "", bc_final, "A")
    MAT.connect_material_expressions(crev_tint_col, "", bc_final, "B")
    MAT.connect_material_expressions(crev_tint_a, "", bc_final, "Alpha")

    # Roughness: Clamp(((ARM.G * RoughnessScale + RoughnessBias) - 0.55) * RoughnessContrast + 0.55, 0.06, 0.96)
    r_scale = scalar("RoughnessScale", 1.0, -420, 180)
    r_bias = scalar("RoughnessBias", 0.0, -260, 260)
    r_contrast = scalar("RoughnessContrast", 1.0, -100, 280, "02_NotchB")
    r_mul = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, -260, 160)
    MAT.connect_material_expressions(ts_arm, "G", r_mul, "A")
    MAT.connect_material_expressions(r_scale, "", r_mul, "B")
    r_add = MAT.create_material_expression(mat, unreal.MaterialExpressionAdd, -100, 180)
    MAT.connect_material_expressions(r_mul, "", r_add, "A")
    MAT.connect_material_expressions(r_bias, "", r_add, "B")
    r_sub_mid = MAT.create_material_expression(mat, unreal.MaterialExpressionSubtract, 40, 180)
    MAT.connect_material_expressions(r_add, "", r_sub_mid, "A")
    MAT.connect_material_expressions(const1(0.55, -80, 240), "", r_sub_mid, "B")
    r_mul_con = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, 180, 180)
    MAT.connect_material_expressions(r_sub_mid, "", r_mul_con, "A")
    MAT.connect_material_expressions(r_contrast, "", r_mul_con, "B")
    r_add_mid = MAT.create_material_expression(mat, unreal.MaterialExpressionAdd, 320, 180)
    MAT.connect_material_expressions(r_mul_con, "", r_add_mid, "A")
    MAT.connect_material_expressions(const1(0.55, 180, 250), "", r_add_mid, "B")
    r_clamp = MAT.create_material_expression(mat, unreal.MaterialExpressionClamp, 460, 180)
    MAT.connect_material_expressions(r_add_mid, "", r_clamp, "")
    MAT.connect_material_expressions(const1(0.06, 320, 250), "", r_clamp, "Min")
    MAT.connect_material_expressions(const1(0.96, 320, 310), "", r_clamp, "Max")

    # Metallic: Lerp(MetallicMin, MetallicMax, ARM.B)
    m_min = scalar("MetallicMin", 0.0, -260, 340)
    m_max = scalar("MetallicMax", 1.0, -260, 410)
    m_lerp = MAT.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 80, 340)
    MAT.connect_material_expressions(m_min, "", m_lerp, "A")
    MAT.connect_material_expressions(m_max, "", m_lerp, "B")
    MAT.connect_material_expressions(ts_arm, "B", m_lerp, "Alpha")

    # AO: Lerp(1.0, ARM.R, AOStrength)
    ao_str = scalar("AOStrength", 0.85, -260, 490)
    ao_lerp = MAT.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 80, 470)
    MAT.connect_material_expressions(const1(1.0, -100, 470), "", ao_lerp, "A")
    MAT.connect_material_expressions(ts_arm, "R", ao_lerp, "B")
    MAT.connect_material_expressions(ao_str, "", ao_lerp, "Alpha")

    # Normal: Lerp((0,0,1), NormalMap, NormalIntensity)
    n_int = scalar("NormalIntensity", 1.0, -260, 620)
    n_lerp = MAT.create_material_expression(mat, unreal.MaterialExpressionLinearInterpolate, 80, 590)
    MAT.connect_material_expressions(const3(0.0, 0.0, 1.0, -100, 560), "", n_lerp, "A")
    MAT.connect_material_expressions(ts_n, "RGB", n_lerp, "B")
    MAT.connect_material_expressions(n_int, "", n_lerp, "Alpha")

    # Optional Emissive Mask StaticSwitch (for glowing eyes, runes, crystals; zero cost when False)
    ts_em = MAT.create_material_expression(mat, unreal.MaterialExpressionTextureSampleParameter2D, -700, 740)
    ts_em.set_editor_property("parameter_name", "EmissiveMap")
    ts_em.set_editor_property("group", "03_Emissive")
    if def_d:
        ts_em.texture = def_d
    MAT.connect_material_expressions(uv_mul, "", ts_em, "UVs")

    em_col = vec("EmissiveColor", 1.0, 1.0, 1.0, -420, 820, "03_Emissive")
    em_int = scalar("EmissiveIntensity", 2.5, -240, 900, "03_Emissive")
    em_mul_c = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, -240, 760)
    MAT.connect_material_expressions(ts_em, "RGB", em_mul_c, "A")
    MAT.connect_material_expressions(em_col, "", em_mul_c, "B")
    em_mul_i = MAT.create_material_expression(mat, unreal.MaterialExpressionMultiply, -60, 780)
    MAT.connect_material_expressions(em_mul_c, "", em_mul_i, "A")
    MAT.connect_material_expressions(em_int, "", em_mul_i, "B")

    em_switch = MAT.create_material_expression(mat, unreal.MaterialExpressionStaticSwitchParameter, 200, 780)
    em_switch.set_editor_property("parameter_name", "UseEmissiveMask")
    em_switch.set_editor_property("default_value", False)
    em_switch.set_editor_property("group", "03_Emissive")
    MAT.connect_material_expressions(em_mul_i, "", em_switch, "True")
    MAT.connect_material_expressions(const3(0.0, 0.0, 0.0, -60, 900), "", em_switch, "False")

    MAT.connect_material_property(bc_final, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MAT.connect_material_property(r_clamp, "", unreal.MaterialProperty.MP_ROUGHNESS)
    MAT.connect_material_property(m_lerp, "", unreal.MaterialProperty.MP_METALLIC)
    MAT.connect_material_property(ao_lerp, "", unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)
    MAT.connect_material_property(n_lerp, "", unreal.MaterialProperty.MP_NORMAL)
    MAT.connect_material_property(em_switch, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    MAT.recompile_material(mat)
    EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[CHAR_MAT] Built and saved {mat_path} (used_with_skeletal_mesh=True, used_with_nanite=False)")
    return mat


def configure_char_mi(master, mi_name, tex_d_path, tex_n_path, tex_arm_path, tint, gain, rough_scale, rough_bias, metal_max, desat=0.04, crevice=0.25, norm_int=1.0):
    mi_path = f"/Game/Art/Materials/{mi_name}"
    mi = EAL.load_asset(mi_path)
    if not mi:
        mi = AT.create_asset(mi_name, "/Game/Art/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())

    MAT.set_material_instance_parent(mi, master)
    MAT.clear_all_material_instance_parameters(mi)

    td = EAL.load_asset(tex_d_path)
    tn = EAL.load_asset(tex_n_path)
    ta = EAL.load_asset(tex_arm_path)
    if td:
        MAT.set_material_instance_texture_parameter_value(mi, "AlbedoMap", td)
    if tn:
        MAT.set_material_instance_texture_parameter_value(mi, "NormalMap", tn)
    if ta:
        MAT.set_material_instance_texture_parameter_value(mi, "ARMMap", ta)

    MAT.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
    MAT.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", gain)
    MAT.set_material_instance_scalar_parameter_value(mi, "Desaturation", desat)
    MAT.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", crevice)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", rough_scale)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", rough_bias)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMax", metal_max)
    MAT.set_material_instance_scalar_parameter_value(mi, "AOStrength", 0.85)
    MAT.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", norm_int)

    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[CHAR_MI] Configured {mi_path} gain={gain} tint={tint} metal_max={metal_max}")


def configure_golden_notch_b_mi(
    master,
    mi_path,
    tex_d_path,
    tex_n_path,
    tex_arm_path,
    tex_e_path=None,
    emissive_color=(1.0, 1.0, 1.0),
    emissive_intensity=3.0,
    metal_max=1.0,
    crevice=0.22,
    crevice_tint_strength=0.18,
    rough_contrast=1.08,
    norm_int=0.92,
):
    """Creates/updates an untainted Gain=1.0 Notch B MI for Cycles Golden character/monster bakes."""
    mi = EAL.load_asset(mi_path)
    if not mi:
        pkg, name = mi_path.rsplit("/", 1)
        mi = AT.create_asset(name, pkg, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())

    MAT.set_material_instance_parent(mi, master)
    MAT.clear_all_material_instance_parameters(mi)

    for param, path in (("AlbedoMap", tex_d_path), ("NormalMap", tex_n_path), ("ARMMap", tex_arm_path)):
        tex = EAL.load_asset(path) if path else None
        if tex:
            MAT.set_material_instance_texture_parameter_value(mi, param, tex)

    MAT.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    MAT.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "Desaturation", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", crevice)
    MAT.set_material_instance_scalar_parameter_value(mi, "CreviceTintStrength", crevice_tint_strength)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessContrast", rough_contrast)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMax", metal_max)
    MAT.set_material_instance_scalar_parameter_value(mi, "AOStrength", 0.90)
    MAT.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", norm_int)

    if tex_e_path:
        te = EAL.load_asset(tex_e_path)
        if te:
            MAT.set_material_instance_static_switch_parameter_value(mi, "UseEmissiveMask", True)
            MAT.set_material_instance_texture_parameter_value(mi, "EmissiveMap", te)
            MAT.set_material_instance_vector_parameter_value(
                mi, "EmissiveColor", unreal.LinearColor(emissive_color[0], emissive_color[1], emissive_color[2], 1.0)
            )
            MAT.set_material_instance_scalar_parameter_value(mi, "EmissiveIntensity", float(emissive_intensity))

    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[CHAR_MI_GOLDEN] Configured untainted {mi_path} gain=1.0 emissive={bool(tex_e_path)}")
    return mi


def main():
    master = build_ashen_character_master()
    if os.environ.get("ASHEN_CHAR_MASTER_ONLY", "0") == "1":
        print("CHAR_MATERIALS_MASTER_ONLY_PASS")
        return

    # 3 Floor 1 Native Monsters (calibrated for L_MiniDungeon dark-fantasy EV100 — zero white blowout!)
    configure_char_mi(
        master, "MI_Ashen_AshHound",
        "/Game/Art/Textures/T_Ashen_AshHound_D",
        "/Game/Art/Textures/T_Ashen_AshHound_N",
        "/Game/Art/Textures/T_Ashen_AshHound_ARM",
        tint=(0.76, 0.66, 0.56), gain=0.42, rough_scale=1.0, rough_bias=0.10, metal_max=0.05, desat=0.04, crevice=0.28,
    )
    configure_char_mi(
        master, "MI_Ashen_HighlandTroll",
        "/Game/Art/Textures/T_Ashen_HighlandTroll_D",
        "/Game/Art/Textures/T_Ashen_HighlandTroll_N",
        "/Game/Art/Textures/T_Ashen_HighlandTroll_ARM",
        tint=(0.56, 0.48, 0.40), gain=0.19, rough_scale=1.0, rough_bias=0.28, metal_max=0.08, desat=0.04, crevice=0.38,
    )
    configure_char_mi(
        master, "MI_Ashen_VaultGuardian",
        "/Game/Art/Textures/T_Ashen_VaultGuardian_D",
        "/Game/Art/Textures/T_Ashen_VaultGuardian_N",
        "/Game/Art/Textures/T_Ashen_VaultGuardian_ARM",
        tint=(0.78, 0.77, 0.72), gain=0.44, rough_scale=0.95, rough_bias=0.06, metal_max=0.62, desat=0.05, crevice=0.30,
    )

    # Rival Climbers + FP Gauntlet (weathered dark-fantasy forged steel — RoughnessBias +0.22 prevents chrome sky-reflection blowout!)
    configure_char_mi(
        master, "MI_Ashen_RivalArmor",
        "/Game/Art/Textures/T_Ashen_EnemyKnightMeshy_D",
        "/Game/Art/Textures/T_Ashen_EnemyKnightMeshy_N",
        "/Game/Art/Textures/T_Ashen_EnemyKnightMeshy_ARM",
        tint=(0.76, 0.78, 0.82), gain=0.52, rough_scale=0.95, rough_bias=0.22, metal_max=0.68, desat=0.06, crevice=0.26,
    )
    configure_char_mi(
        master, "MI_Ashen_RivalPyroArmor",
        "/Game/Art/Textures/T_Ashen_EnemyKnightMeshy_D",
        "/Game/Art/Textures/T_Ashen_EnemyKnightMeshy_N",
        "/Game/Art/Textures/T_Ashen_EnemyKnightMeshy_ARM",
        tint=(0.72, 0.018, 0.055), gain=0.72, rough_scale=0.96, rough_bias=0.34, metal_max=0.20, desat=0.0, crevice=0.34,
    )
    configure_char_mi(
        master, "MI_Ashen_FP_Gauntlet",
        "/Game/Art/Textures/T_Ashen_GauntletMeshy_D",
        "/Game/Art/Textures/T_Ashen_GauntletMeshy_N",
        "/Game/Art/Textures/T_Ashen_GauntletMeshy_ARM",
        tint=(0.78, 0.80, 0.84), gain=0.54, rough_scale=0.95, rough_bias=0.20, metal_max=0.72, desat=0.04, crevice=0.24,
    )

    # Pure zero-red electric cyan on MI_Ashen_SoulWisp (EmissiveIntensity=4.2) so ACES renders vivid glowing arcane cyan!
    soul_mi = EAL.load_asset("/Game/Art/Materials/MI_Ashen_SoulWisp")
    if soul_mi:
        MAT.set_material_instance_vector_parameter_value(soul_mi, "EmberColor", unreal.LinearColor(0.0, 0.72, 1.0, 1.0))
        MAT.set_material_instance_scalar_parameter_value(soul_mi, "EmissiveIntensity", 4.2)
        MAT.update_material_instance(soul_mi)
        EAL.save_loaded_asset(soul_mi, only_if_is_dirty=False)
        print("[CHAR_MI] Calibrated MI_Ashen_SoulWisp EmberColor=(0.0,0.72,1.0) EmissiveIntensity=4.2")

    # Calibrate MI_Ashen_Ember_Crimson to blazing fiery orange-red (14.0 intensity -> clearly visible fiery ember glow against blackened iron!)
    crimson_mi = EAL.load_asset("/Game/Art/Materials/MI_Ashen_Ember_Crimson")
    if crimson_mi:
        MAT.set_material_instance_vector_parameter_value(crimson_mi, "EmberColor", unreal.LinearColor(1.0, 0.24, 0.02, 1.0))
        MAT.set_material_instance_scalar_parameter_value(crimson_mi, "EmissiveIntensity", 14.0)
        MAT.update_material_instance(crimson_mi)
        EAL.save_loaded_asset(crimson_mi, only_if_is_dirty=False)
        print("[CHAR_MI] Calibrated MI_Ashen_Ember_Crimson EmissiveIntensity=14.0")
    warm_mi = EAL.load_asset("/Game/Art/Materials/MI_Ashen_Ember_Warm")
    if warm_mi:
        MAT.set_material_instance_vector_parameter_value(warm_mi, "EmberColor", unreal.LinearColor(1.0, 0.26, 0.02, 1.0))
        MAT.set_material_instance_scalar_parameter_value(warm_mi, "EmissiveIntensity", 5.8)
        MAT.update_material_instance(warm_mi)
        EAL.save_loaded_asset(warm_mi, only_if_is_dirty=False)
        print("[CHAR_MI] Calibrated MI_Ashen_Ember_Warm EmissiveIntensity=5.8")

    # Also inspect head bone local/world rotation on SKM_Enemy_Swordsman so MaskHood & KnightCrest sit dead-straight!
    skm_riv = EAL.load_asset("/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman")
    anim_riv = EAL.load_asset("/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard")
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    level_sub.load_level("/Game/Maps/L_MiniDungeon")
    sa = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    sa.skeletal_mesh_component.set_skinned_asset_and_update(skm_riv, True)
    if anim_riv:
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(sa.skeletal_mesh_component, anim_riv, 0.2)
    h_xf = sa.skeletal_mesh_component.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_COMPONENT)
    w_xf = sa.skeletal_mesh_component.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_COMPONENT)
    print(f"[CHAR_SOCK] SKM_Enemy_Swordsman head_comp_pos=({h_xf.translation.x:.1f},{h_xf.translation.y:.1f},{h_xf.translation.z:.1f}) rot={h_xf.rotation.rotator()}")
    print(f"[CHAR_SOCK] SKM_Enemy_Swordsman weapon_r_comp_pos=({w_xf.translation.x:.1f},{w_xf.translation.y:.1f},{w_xf.translation.z:.1f}) rot={w_xf.rotation.rotator()}")
    actor_sub.destroy_actor(sa)
    print("CHAR_MATERIALS_PASS")


main()
