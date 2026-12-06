"""
Ashen Spire — Modular Architecture Kit v1 Importer & Dual-Lighting /Game/Maps/L_KitGym Builder
==============================================================================================
1. Imports 3 calibrated 2K Kit v1 PBR texture sets into /Game/Art/Textures/KitV1/
2. Creates 4 untainted M_AshenMaster Material Instances under /Game/Art/Materials/KitV1/:
     - MI_Kit_WallAshlar      (Dark cool slate ashlar + crevice moss, WorldAlignedUV=True)
     - MI_Kit_CarvedTrim      (Lighter smooth chiseled stone + hairline cracks, WorldAlignedUV=True)
     - MI_Kit_FloorFlagstone  (Dark granite flagstones + mossy joints, WorldAlignedUV=True)
     - MI_Kit_MortarGrout     (Dark damp recessed grout bed for physical floor bevel crevices)
3. Imports 3 Forma 400cm modular snapping blocks into /Game/Art/Meshes/KitV1/:
     - SM_Kit_Floor_400
     - SM_Kit_WallBay_400
     - SM_Kit_CornerPillar_400
4. Builds isolated /Game/Maps/L_KitGym (NEVER touches L_MiniDungeon!) with:
     - Bay A: Neutral 6500K Studio Lighting (exact true albedo/roughness/UV check)
     - Bay B: Real Dungeon Torchlight + Brazier + Cool Crypt Fill (enclosed, zero light leak)
5. Flushes async shader/asset compilation and captures 4 full-resolution 1280x720 DX12 Lumen PNGs
   under Saved/QA/KitGym/ for direct inspection.
"""

import os
import unreal
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))  # repo root, resolved from this file

REPO = _REPO
TEX_SRC_DIR = os.path.join(REPO, "ArtSource", "Textures", "Packed", "KitV1")
GLB_SRC_DIR = os.path.join(REPO, "ArtSource", "Exports", "KitV1")
OUT_DIR = os.path.join(REPO, "Saved", "QA", "KitGym")
os.makedirs(OUT_DIR, exist_ok=True)

EAL = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

MAP_PATH = "/Game/Maps/L_KitGym"
TEX_DEST = "/Game/Art/Textures/KitV1"
MAT_DEST = "/Game/Art/Materials/KitV1"
MESH_DEST = "/Game/Art/Meshes/KitV1"


def import_texture(src_path: str, asset_name: str, kind: str):
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing texture file: {src_path}")
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = TEX_DEST
    task.destination_name = asset_name
    task.automated = True
    task.replace_existing = True
    task.save = False
    AT.import_asset_tasks([task])

    tex_path = f"{TEX_DEST}/{asset_name}"
    tex = EAL.load_asset(tex_path)
    if not tex:
        raise RuntimeError(f"Failed to import texture: {tex_path}")
    if kind == "D":
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "N":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        tex.set_editor_property("flip_green_channel", False)
    elif kind == "ARM":
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
    elif kind == "H":
        # Uncompressed 8-bit grayscale eliminates DXT1 4x4 block dithering spikes under Nanite Tessellation!
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_GRAYSCALE)
    EAL.save_loaded_asset(tex, only_if_is_dirty=False)
    print(f"[KIT_TEX] Imported {tex_path} ({kind})")
    return tex


def ensure_ashen_displaced_master(default_set: dict):
    """
    Creates /Game/Art/Materials/M_AshenDisplaced — a dedicated, clean UE 5.8 Nanite Tessellation
    master material for stone floors & masonry walls. Drives real 3D physical stone relief via
    MP_DISPLACEMENT from real heightmaps + gentle world-space macro undulation (zero flat planes,
    zero tile-border seams under World-Aligned UVs).
    """
    mat_path = "/Game/Art/Materials/M_AshenDisplaced"
    if EAL.does_asset_exist(mat_path):
        EAL.delete_asset(mat_path)

    mat = AT.create_asset("M_AshenDisplaced", "/Game/Art/Materials", unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("used_with_nanite", True)
    mat.set_editor_property("enable_tessellation", True)
    mat.set_editor_property("use_material_attributes", True)
    try:
        ds = mat.get_editor_property("displacement_scaling")
        ds.magnitude = 4.2  # 4.2 cm grounded stone slab relief ceiling (chunky real rock, zero spiky noise!)
        ds.center = 0.5
        mat.set_editor_property("displacement_scaling", ds)
    except Exception as exc:
        print(f"[WARN] displacement_scaling: {exc}")

    def mk(cls, x, y):
        return MAT.create_material_expression(mat, cls, x, y)

    def sc(name, val, x, y, grp="01_Surface"):
        e = mk(unreal.MaterialExpressionScalarParameter, x, y)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", float(val))
        e.set_editor_property("group", grp)
        return e

    def vec(name, r, g, b, a, x, y, grp="01_Surface"):
        e = mk(unreal.MaterialExpressionVectorParameter, x, y)
        e.set_editor_property("parameter_name", name)
        e.set_editor_property("default_value", unreal.LinearColor(r, g, b, a))
        e.set_editor_property("group", grp)
        return e

    def c1(val, x, y):
        e = mk(unreal.MaterialExpressionConstant, x, y)
        e.set_editor_property("r", float(val))
        return e

    def op(cls, a, b, x, y, ao="", bo=""):
        e = mk(cls, x, y)
        MAT.connect_material_expressions(a, ao, e, "A")
        MAT.connect_material_expressions(b, bo, e, "B")
        return e

    def lerp(a, b, alpha, x, y, ao="", bo="", alo=""):
        e = mk(unreal.MaterialExpressionLinearInterpolate, x, y)
        MAT.connect_material_expressions(a, ao, e, "A")
        MAT.connect_material_expressions(b, bo, e, "B")
        MAT.connect_material_expressions(alpha, alo, e, "Alpha")
        return e

    def mask(src, r=False, g=False, b=False, x=0, y=0, so=""):
        e = mk(unreal.MaterialExpressionComponentMask, x, y)
        e.set_editor_property("r", r)
        e.set_editor_property("g", g)
        e.set_editor_property("b", b)
        e.set_editor_property("a", False)
        MAT.connect_material_expressions(src, so, e, "")
        return e

    def sat(src, x, y, so=""):
        e = mk(unreal.MaterialExpressionSaturate, x, y)
        MAT.connect_material_expressions(src, so, e, "")
        return e

    # 1. Seamless World-Aligned Box UVs (ExcludeAllShaderOffsets prevents Nanite displacement self-feedback jitter!)
    wpos = mk(unreal.MaterialExpressionWorldPosition, -1600, 0)
    try:
        wpos.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    except Exception:
        pass
    wnorm = mk(unreal.MaterialExpressionVertexNormalWS, -1600, 260)
    uv_scale = sc("WorldUVScaleCm", 220.0, -1600, -120, "00_UV")
    w_sc = op(unreal.MaterialExpressionDivide, wpos, uv_scale, -1380, -40)

    abs_n = mk(unreal.MaterialExpressionAbs, -1380, 260)
    MAT.connect_material_expressions(wnorm, "", abs_n, "")
    nx = mask(abs_n, r=True, x=-1200, y=200)
    ny = mask(abs_n, g=True, x=-1200, y=260)
    nz = mask(abs_n, b=True, x=-1200, y=320)

    uv_xy = mask(w_sc, r=True, g=True, x=-1200, y=-100)
    uv_xz = mask(w_sc, r=True, b=True, x=-1200, y=-20)
    uv_yz = mask(w_sc, g=True, b=True, x=-1200, y=60)

    wall_a = sat(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, nx, ny, -1020, 200), c1(1000.0, -1020, 280), -860, 220), -720, 220)
    wall_uv = lerp(uv_xz, uv_yz, wall_a, -760, 20)
    floor_a = sat(op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, nz, c1(0.65, -1020, 360), -880, 340), c1(1000.0, -880, 420), -740, 360), -600, 360)
    box_uv = lerp(wall_uv, uv_xy, floor_a, -560, 0)

    # 2. Texture Samples (all sharing identical WorldAligned Box UVs -> 1:1 height-to-albedo match!)
    #    Assign real imported default textures so SM6 sampler types (Color / Linear / Normal) validate cleanly!
    t_alb = mk(unreal.MaterialExpressionTextureSampleParameter2D, -320, -320)
    t_alb.set_editor_property("parameter_name", "AlbedoMap")
    t_alb.set_editor_property("texture", default_set["AlbedoMap"])
    t_alb.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    MAT.connect_material_expressions(box_uv, "", t_alb, "UVs")

    t_arm = mk(unreal.MaterialExpressionTextureSampleParameter2D, -320, -40)
    t_arm.set_editor_property("parameter_name", "ARMMap")
    t_arm.set_editor_property("texture", default_set["ARMMap"])
    t_arm.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    MAT.connect_material_expressions(box_uv, "", t_arm, "UVs")

    t_nor = mk(unreal.MaterialExpressionTextureSampleParameter2D, -320, 240)
    t_nor.set_editor_property("parameter_name", "NormalMap")
    t_nor.set_editor_property("texture", default_set["NormalMap"])
    t_nor.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    MAT.connect_material_expressions(box_uv, "", t_nor, "UVs")

    t_h = mk(unreal.MaterialExpressionTextureSampleParameter2D, -320, 520)
    t_h.set_editor_property("parameter_name", "HeightMap")
    t_h.set_editor_property("texture", default_set["HeightMap"])
    t_h.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)
    MAT.connect_material_expressions(box_uv, "", t_h, "UVs")

    # 3. World-Space Macro Noise (smooth ALU gradient -> gentle multi-meter old-floor sag, zero LUT micro-fuzz!)
    macro_scale = sc("MacroHeightScale", 0.0024, -640, 740, "02_Displacement")
    wpos_m = op(unreal.MaterialExpressionMultiply, wpos, macro_scale, -420, 740)
    macro_n = mk(unreal.MaterialExpressionNoise, -220, 740)
    macro_n.set_editor_property("scale", 1.0)
    macro_n.set_editor_property("levels", 1)
    try:
        macro_n.set_editor_property("noise_function", unreal.NoiseFunction.NOISEFUNCTION_GRADIENT_ALU)
    except Exception:
        pass
    macro_n.set_editor_property("output_min", 0.0)
    macro_n.set_editor_property("output_max", 1.0)
    MAT.connect_material_expressions(wpos_m, "", macro_n, "Position")

    # Base Color: Albedo * AlbedoGain * AlbedoTint * MacroVariation
    alb_gain = sc("AlbedoGain", 1.0, -40, -420, "01_Surface")
    alb_tint = vec("AlbedoTint", 1.0, 1.0, 1.0, 1.0, -40, -560, "01_Surface")
    macro_alb_str = sc("MacroVariationStrength", 0.16, -40, -200, "01_Surface")
    macro_alb_mul = lerp(c1(1.0, 140, -240), lerp(c1(0.80, -40, -120), c1(1.20, -40, -60), macro_n, 140, -140), macro_alb_str, 300, -200)
    bc_1 = op(unreal.MaterialExpressionMultiply, t_alb, alb_tint, 140, -420)
    bc_2 = op(unreal.MaterialExpressionMultiply, bc_1, alb_gain, 300, -420)
    bc_final = op(unreal.MaterialExpressionMultiply, bc_2, macro_alb_mul, 460, -340)

    # Roughness, AO, Metallic
    r_scale = sc("RoughnessScale", 1.0, -40, 40, "01_Surface")
    r_bias = sc("RoughnessBias", 0.0, -40, 120, "01_Surface")
    r_raw = op(unreal.MaterialExpressionAdd, op(unreal.MaterialExpressionMultiply, t_arm, r_scale, 160, 0, ao="G"), r_bias, 320, 40)
    r_clamp = mk(unreal.MaterialExpressionClamp, 480, 40)
    MAT.connect_material_expressions(r_raw, "", r_clamp, "")
    MAT.connect_material_expressions(c1(0.08, 320, 120), "", r_clamp, "Min")
    MAT.connect_material_expressions(c1(0.98, 320, 180), "", r_clamp, "Max")

    # Normal strength scaling
    n_int = sc("NormalIntensity", 1.15, -40, 320, "01_Surface")
    n_xy = op(unreal.MaterialExpressionMultiply, mask(t_nor, r=True, g=True, x=-40, y=240), n_int, 160, 260)
    n_z = mask(t_nor, b=True, x=-40, y=400)
    n_app = mk(unreal.MaterialExpressionAppendVector, 320, 300)
    MAT.connect_material_expressions(n_xy, "", n_app, "A")
    MAT.connect_material_expressions(n_z, "", n_app, "B")
    n_norm = mk(unreal.MaterialExpressionNormalize, 480, 300)
    MAT.connect_material_expressions(n_app, "", n_norm, "")

    # 4. Real 3D Nanite Displacement: Saturate(0.5 + (Height.R - 0.5)*HeightStrength + (MacroNoise - 0.5)*MacroHeightStrength)
    h_str = sc("HeightStrength", 0.78, -40, 620, "02_Displacement")
    mh_str = sc("MacroHeightStrength", 0.30, -40, 860, "02_Displacement")
    h_centered = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, t_h, c1(0.5, -40, 540), 140, 540, ao="R"), h_str, 300, 580)
    m_centered = op(unreal.MaterialExpressionMultiply, op(unreal.MaterialExpressionSubtract, macro_n, c1(0.5, -40, 780), 140, 780), mh_str, 300, 820)
    disp_sum = op(unreal.MaterialExpressionAdd, c1(0.5, 300, 480), op(unreal.MaterialExpressionAdd, h_centered, m_centered, 460, 680), 620, 620)
    disp_final = sat(disp_sum, 760, 620)

    # Route through MakeMaterialAttributes (exposes "Displacement" pin directly in UE 5.8 Python!)
    make_attr = mk(unreal.MaterialExpressionMakeMaterialAttributes, 980, 120)
    MAT.connect_material_expressions(bc_final, "", make_attr, "BaseColor")
    MAT.connect_material_expressions(c1(0.0, 760, -120), "", make_attr, "Metallic")
    MAT.connect_material_expressions(r_clamp, "", make_attr, "Roughness")
    MAT.connect_material_expressions(n_norm, "", make_attr, "Normal")
    MAT.connect_material_expressions(t_arm, "R", make_attr, "AmbientOcclusion")
    MAT.connect_material_expressions(disp_final, "", make_attr, "Displacement")
    MAT.connect_material_property(make_attr, "", unreal.MaterialProperty.MP_MATERIAL_ATTRIBUTES)

    MAT.recompile_material(mat)
    EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[KIT_MAT] Built Nanite Tessellation master {mat_path}")
    return mat


def ensure_kit_mi(name: str, master, textures: dict, switches: dict, scalars: dict, vectors: dict):
    mi_path = f"{MAT_DEST}/{name}"
    if EAL.does_asset_exist(mi_path):
        mi = EAL.load_asset(mi_path)
    else:
        mi = AT.create_asset(name, MAT_DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MAT.set_material_instance_parent(mi, master)

    for k, tex in (textures or {}).items():
        if tex:
            MAT.set_material_instance_texture_parameter_value(mi, k, tex)
    for k, val in (switches or {}).items():
        try:
            MAT.set_material_instance_static_switch_parameter_value(mi, k, bool(val))
        except Exception as exc:
            print(f"[WARN] StaticSwitch {k} on {name}: {exc}")
    for k, val in (scalars or {}).items():
        MAT.set_material_instance_scalar_parameter_value(mi, k, float(val))
    for k, col in (vectors or {}).items():
        MAT.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(col[0], col[1], col[2], col[3]))

    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[KIT_MI] Saved {mi_path}")
    return mi


def import_kit_materials():
    master = EAL.load_asset("/Game/Art/Materials/M_AshenMaster")
    if not master:
        raise RuntimeError("Missing /Game/Art/Materials/M_AshenMaster")

    sets = {}
    for base in ("SurvivalWallSlate", "WeatheredTimber", "WeatheredTimber_Rot90", "CarvedTrim", "FloorFlagstone"):
        d = import_texture(os.path.join(TEX_SRC_DIR, f"T_Ashen_Kit_{base}_D.png"), f"T_Ashen_Kit_{base}_D", "D")
        n = import_texture(os.path.join(TEX_SRC_DIR, f"T_Ashen_Kit_{base}_N.png"), f"T_Ashen_Kit_{base}_N", "N")
        arm = import_texture(os.path.join(TEX_SRC_DIR, f"T_Ashen_Kit_{base}_ARM.png"), f"T_Ashen_Kit_{base}_ARM", "ARM")
        entry = {"AlbedoMap": d, "NormalMap": n, "ARMMap": arm}
        h_file = os.path.join(TEX_SRC_DIR, f"T_Ashen_Kit_{base}_H.png")
        if os.path.exists(h_file):
            entry["HeightMap"] = import_texture(h_file, f"T_Ashen_Kit_{base}_H", "H")
        sets[base] = entry

    disp_master = ensure_ashen_displaced_master(sets["FloorFlagstone"])

    # Neutral untainted base params (zero unwanted green moss wash, zero soot crush, zero wet glare!)
    clean_base_scalars = {
        "AlbedoGain": 1.0,
        "Desaturation": 0.0,
        "CreviceDarken": 0.14,
        "RoughnessScale": 1.0,
        "RoughnessBias": 0.0,
        "MetallicMin": 0.0,
        "MetallicMax": 0.0,
        "NormalIntensity": 1.15,
        "MacroVariationStrength": 0.16,
        "MacroNoiseScale": 0.0020,
        "SootStrength": 0.0,
        "DampnessStrength": 0.0,
        "MossStrength": 0.0,
        "FrostStrength": 0.0,
        "GroundGrimeStrength": 0.0,
    }
    neutral_tint = {"AlbedoTint": (1.0, 1.0, 1.0, 1.0)}

    # 1. SurvivalWallSlate: REAL 3D Nanite-Displaced rugged stacked fieldstone/slate wall + dark mossy mortar!
    s_wall_disp = {
        "WorldUVScaleCm": 200.0,
        "AlbedoGain": 1.0,
        "NormalIntensity": 1.25,
        "RoughnessScale": 1.0,
        "RoughnessBias": 0.0,
        "MacroVariationStrength": 0.22,
        "HeightStrength": 0.74,
        "MacroHeightStrength": 0.18,
        "MacroHeightScale": 0.0026,
    }
    mi_wall_slate = ensure_kit_mi("MI_Kit_SurvivalWallSlate", disp_master, sets["SurvivalWallSlate"], {}, s_wall_disp, neutral_tint)

    # 2. WeatheredTimber (+ exact Rot90 lengthwise grain variant for horizontal beams & vertical piers!)
    s_timber = dict(clean_base_scalars, UV_Tiling=1.6, NormalIntensity=1.28, CreviceDarken=0.20, MacroVariationStrength=0.18)
    mi_timber = ensure_kit_mi("MI_Kit_WeatheredTimber", master, sets["WeatheredTimber"], {"UseWorldAlignedUV": False}, s_timber, neutral_tint)
    mi_timber_90 = ensure_kit_mi("MI_Kit_WeatheredTimber_Rot90", master, sets["WeatheredTimber_Rot90"], {"UseWorldAlignedUV": False}, s_timber, neutral_tint)

    # 3. PlinthStone (MI_Kit_CarvedTrim): Rugged dark hewn foundation plinth stone
    s_trim = dict(clean_base_scalars, WorldUVScaleCm=170.0, NormalIntensity=1.20, CreviceDarken=0.18, MacroVariationStrength=0.16)
    mi_trim = ensure_kit_mi("MI_Kit_CarvedTrim", master, sets["CarvedTrim"], {"UseWorldAlignedUV": True}, s_trim, neutral_tint)

    # 4. FloorFlagstone: REAL 3D Nanite-Displaced smooth-crowned granite flagstones + mossy crevices + macro sag!
    s_floor_disp = {
        "WorldUVScaleCm": 210.0,
        "AlbedoGain": 1.0,
        "NormalIntensity": 1.18,
        "RoughnessScale": 1.0,
        "RoughnessBias": 0.0,
        "MacroVariationStrength": 0.18,
        "HeightStrength": 0.62,
        "MacroHeightStrength": 0.22,
        "MacroHeightScale": 0.0024,
    }
    mi_floor = ensure_kit_mi("MI_Kit_FloorFlagstone", disp_master, sets["FloorFlagstone"], {}, s_floor_disp, neutral_tint)

    # Ensure WroughtIron reads as forged dark rusted metal
    mi_iron = EAL.load_asset("/Game/Art/Materials/MI_Ashen_WroughtIron")
    if mi_iron:
        MAT.set_material_instance_scalar_parameter_value(mi_iron, "AlbedoGain", 0.34)
        MAT.set_material_instance_scalar_parameter_value(mi_iron, "RoughnessBias", 0.06)
        MAT.set_material_instance_scalar_parameter_value(mi_iron, "MetallicMin", 0.64)
        MAT.set_material_instance_scalar_parameter_value(mi_iron, "MetallicMax", 0.88)
        MAT.set_material_instance_vector_parameter_value(mi_iron, "AlbedoTint", unreal.LinearColor(0.48, 0.44, 0.40, 1.0))
        MAT.update_material_instance(mi_iron)
        EAL.save_loaded_asset(mi_iron, only_if_is_dirty=False)
    return {
        "MI_Kit_SurvivalWallSlate": mi_wall_slate,
        "MI_Kit_WeatheredTimber_Rot90": mi_timber_90,
        "MI_Kit_WeatheredTimber": mi_timber,
        "MI_Kit_CarvedTrim": mi_trim,
        "MI_Kit_FloorFlagstone": mi_floor,
        "MI_Ashen_WroughtIron": mi_iron,
    }


def import_kit_mesh(src_name: str, asset_name: str, mi_map: dict, enable_nanite: bool = False):
    src_path = os.path.join(GLB_SRC_DIR, src_name)
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing mesh source: {src_path}")
    final_path = f"{MESH_DEST}/{asset_name}"
    if EAL.does_asset_exist(final_path):
        EAL.delete_asset(final_path)

    im = unreal.InterchangeManager.get_interchange_manager_scripted()
    src = im.create_source_data(src_path)

    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    mesh_pipe = pipeline.mesh_pipeline
    mat_pipe = pipeline.material_pipeline
    enum_cls = type(mesh_pipe.get_editor_property("combine_static_meshes_behavior"))
    mesh_pipe.set_editor_property("combine_static_meshes_behavior", enum_cls.ALL)
    mesh_pipe.import_static_meshes = True
    mesh_pipe.build_nanite = bool(enable_nanite)
    try:
        pipeline.common_meshes_properties.recompute_normals = False
        pipeline.common_meshes_properties.recompute_tangents = True
    except Exception:
        pass
    mat_pipe.import_materials = False

    params = unreal.ImportAssetParameters()
    params.is_automated = True
    params.replace_existing = True
    params.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]

    imported = im.import_asset(MESH_DEST, src, params)
    sms = [a for a in imported if isinstance(a, unreal.StaticMesh)]
    if len(sms) != 1:
        raise RuntimeError(f"Expected 1 combined StaticMesh for {asset_name}, got {len(sms)}")
    mesh = sms[0]
    cur_pkg = mesh.get_path_name().split(".")[0]
    if cur_pkg != final_path:
        EAL.rename_asset(cur_pkg, final_path)
        mesh = EAL.load_asset(final_path)

    # Bind KitV1 + canonical MIs by slot name
    bindings = []
    for idx, sm_mat in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(sm_mat.material_slot_name)
        bound = None
        for key, mi_obj in mi_map.items():
            if key in slot and mi_obj is not None:
                bound = mi_obj
                break
        if bound:
            mesh.set_material(idx, bound)
            bindings.append(f"[{idx}] {slot}->{bound.get_name()}")
        else:
            bindings.append(f"[{idx}] {slot}->UNMATCHED")

    # Set clean complex-as-simple collision for exact floor/wall walkability in PIE
    try:
        bs = mesh.get_editor_property("body_setup")
        if bs:
            bs.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    except Exception as exc:
        print(f"[WARN] Collision flag on {asset_name}: {exc}")

    bb = mesh.get_bounding_box()
    sz = (bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z)
    EAL.save_loaded_asset(mesh, only_if_is_dirty=False)
    print(f"[KIT_MESH] {final_path} size=({sz[0]:.1f},{sz[1]:.1f},{sz[2]:.1f}) mats={bindings}")
    return mesh


def spawn_sm(actor_sub, mesh, loc, rot, scale, label, mat_override=None):
    a = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, loc, rot)
    a.set_actor_label(label)
    smc = a.static_mesh_component
    smc.set_mobility(unreal.ComponentMobility.STATIC)
    smc.set_static_mesh(mesh)
    smc.set_world_scale3d(scale)
    if mat_override:
        smc.set_material(0, mat_override)
    return a


def add_rect_light(actor_sub, label, loc, target, intensity_cd, width, height, color_rgb, radius=1800.0, cast_shadows=True, vol_scatter=0.0):
    rot = unreal.MathLibrary.find_look_at_rotation(loc, target)
    a = actor_sub.spawn_actor_from_class(unreal.RectLight, loc, rot)
    a.set_actor_label(label)
    lc = a.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_intensity(float(intensity_cd))
    lc.set_source_width(float(width))
    lc.set_source_height(float(height))
    lc.set_attenuation_radius(float(radius))
    lc.set_light_color(unreal.LinearColor(color_rgb[0], color_rgb[1], color_rgb[2], 1.0))
    lc.set_cast_shadows(cast_shadows)
    lc.set_volumetric_scattering_intensity(float(vol_scatter))
    return a


def add_point_light(actor_sub, label, loc, intensity_cd, radius, color_rgb, source_r=14.0, cast_shadows=True, temperature=None, vol_scatter=1.0):
    a = actor_sub.spawn_actor_from_class(unreal.PointLight, loc, unreal.Rotator(0, 0, 0))
    a.set_actor_label(label)
    lc = a.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity_units(unreal.LightUnits.CANDELAS)
    lc.set_intensity(float(intensity_cd))
    lc.set_attenuation_radius(float(radius))
    lc.set_source_radius(float(source_r))
    lc.set_soft_source_radius(float(source_r * 1.5))
    lc.set_light_color(unreal.LinearColor(color_rgb[0], color_rgb[1], color_rgb[2], 1.0))
    if temperature is not None:
        lc.set_use_temperature(True)
        lc.set_temperature(float(temperature))
    lc.set_cast_shadows(cast_shadows)
    lc.set_volumetric_scattering_intensity(float(vol_scatter))
    return a


def spawn_kit_alcove(actor_sub, sm_floor, sm_wall_stone, sm_timber_bay, sm_pillar, origin_y: float, prefix: str):
    """
    Spawns an identical 800x800 cm visceral survival dungeon L-corner alcove:
      - 2x2 SM_Kit_Floor_400             (seamless 3D Nanite-displaced granite flagstones)
      - 4   SM_Kit_SurvivalWallStone_400 (seamless 3D Nanite-displaced rugged stacked slate walls)
      - 4   SM_Kit_TimberBay_400         (hand-hewn dark oak bracing, 45-deg knee-braces, stone curb & iron straps)
      - 5   SM_Kit_TimberPier_400        (stone-plinth + massive oak corner/seam support posts + iron collars)
    """
    for ix in range(2):
        for iy in range(2):
            spawn_sm(
                actor_sub, sm_floor,
                unreal.Vector(200.0 + ix * 400.0, origin_y + 200.0 + iy * 400.0, 0.0),
                unreal.Rotator(0.0, 0.0, 0.0),
                unreal.Vector(1.0, 1.0, 1.0),
                f"{prefix}_Floor_{ix}_{iy}",
            )

    # Back Wall (X = 0, facing +X)
    for iy in range(2):
        pos = unreal.Vector(0.0, origin_y + 200.0 + iy * 400.0, 0.0)
        rot = unreal.Rotator(0.0, 0.0, 0.0)
        spawn_sm(actor_sub, sm_wall_stone, pos, rot, unreal.Vector(1.0, 1.0, 1.0), f"{prefix}_WallStoneBack_{iy}")
        spawn_sm(actor_sub, sm_timber_bay, pos, rot, unreal.Vector(1.0, 1.0, 1.0), f"{prefix}_TimberBayBack_{iy}")

    # Side Wall (Y = origin_y, facing +Y via Yaw=+90 deg)
    for ix in range(2):
        pos = unreal.Vector(200.0 + ix * 400.0, origin_y, 0.0)
        rot = unreal.Rotator(0.0, 0.0, 90.0)
        spawn_sm(actor_sub, sm_wall_stone, pos, rot, unreal.Vector(1.0, 1.0, 1.0), f"{prefix}_WallStoneSide_{ix}")
        spawn_sm(actor_sub, sm_timber_bay, pos, rot, unreal.Vector(1.0, 1.0, 1.0), f"{prefix}_TimberBaySide_{ix}")

    # Corner + Seam + End Cap Timber-Stone Support Piers
    pillar_pts = [
        (0.0, origin_y, "Corner_0_0"),
        (0.0, origin_y + 400.0, "SeamBack_0_400"),
        (0.0, origin_y + 800.0, "EndBack_0_800"),
        (400.0, origin_y, "SeamSide_400_0"),
        (800.0, origin_y, "EndSide_800_0"),
    ]
    for px, py, tag in pillar_pts:
        spawn_sm(
            actor_sub, sm_pillar,
            unreal.Vector(px, py, 0.0),
            unreal.Rotator(0.0, 0.0, 0.0),
            unreal.Vector(1.0, 1.0, 1.0),
            f"{prefix}_Pier_{tag}",
        )


def build_enclosed_shell(actor_sub, cube_mesh, mi_shell, cx, cy, sx, sy, sz, prefix, open_pos_x=False):
    """Builds a light-tight dark studio/crypt shell; leaves a clean walkable doorway on +X if open_pos_x=True."""
    shell_actors = [
        spawn_sm(actor_sub, cube_mesh, unreal.Vector(cx, cy, -80.0), unreal.Rotator(0, 0, 0), unreal.Vector(sx / 100.0, sy / 100.0, 1.0), f"{prefix}_ShellFloor", mi_shell),
        spawn_sm(actor_sub, cube_mesh, unreal.Vector(cx, cy, sz + 50.0), unreal.Rotator(0, 0, 0), unreal.Vector(sx / 100.0, sy / 100.0, 1.0), f"{prefix}_ShellCeil", mi_shell),
        spawn_sm(actor_sub, cube_mesh, unreal.Vector(cx - sx * 0.5, cy, sz * 0.5), unreal.Rotator(0, 0, 0), unreal.Vector(1.0, sy / 100.0, (sz + 120.0) / 100.0), f"{prefix}_ShellNegX", mi_shell),
        spawn_sm(actor_sub, cube_mesh, unreal.Vector(cx, cy - sy * 0.5, sz * 0.5), unreal.Rotator(0, 0, 0), unreal.Vector(sx / 100.0, 1.0, (sz + 120.0) / 100.0), f"{prefix}_ShellNegY", mi_shell),
        spawn_sm(actor_sub, cube_mesh, unreal.Vector(cx, cy + sy * 0.5, sz * 0.5), unreal.Rotator(0, 0, 0), unreal.Vector(sx / 100.0, 1.0, (sz + 120.0) / 100.0), f"{prefix}_ShellPosY", mi_shell),
    ]
    if not open_pos_x:
        shell_actors.append(
            spawn_sm(actor_sub, cube_mesh, unreal.Vector(cx + sx * 0.5, cy, sz * 0.5), unreal.Rotator(0, 0, 0), unreal.Vector(1.0, sy / 100.0, (sz + 120.0) / 100.0), f"{prefix}_ShellPosX", mi_shell)
        )
    for sa in shell_actors:
        sa.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)


def build_kit_gym_level(sm_floor, sm_wall_stone, sm_timber_bay, sm_pillar):
    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    if EAL.does_asset_exist(MAP_PATH):
        if not level_sub.load_level(MAP_PATH):
            raise RuntimeError(f"Failed to load {MAP_PATH}")
        for existing in list(actor_sub.get_all_level_actors()):
            if existing and existing.get_class().get_name() not in ("WorldSettings", "Brush"):
                actor_sub.destroy_actor(existing)
    else:
        if not level_sub.new_level(MAP_PATH):
            raise RuntimeError(f"Failed to create {MAP_PATH}")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_name() != "L_KitGym":
        raise RuntimeError(f"SAFETY ABORT: active world is '{world.get_name() if world else None}', expected 'L_KitGym'!")

    # Clean GameModeOverride -> GameModeBase (WASD + Mouse Look free inspection, ZERO enemies spawned!)
    ws = world.get_world_settings()
    if ws:
        ws.set_editor_property("default_game_mode", unreal.GameModeBase)

    cube = EAL.load_asset("/Engine/BasicShapes/Cube")
    sphere = EAL.load_asset("/Engine/BasicShapes/Sphere")
    mi_backdrop = EAL.load_asset("/Game/Art/Materials/MI_LookDev_Backdrop")
    mi_grey18 = EAL.load_asset("/Game/Art/Materials/MI_LookDev_CalibGrey18")
    mi_satin = EAL.load_asset("/Game/Art/Materials/MI_LookDev_CalibSatin")
    mi_chrome = EAL.load_asset("/Game/Art/Materials/MI_LookDev_CalibChrome")
    mi_scale = EAL.load_asset("/Game/Art/Materials/MI_LookDev_ScaleBar")
    mi_ceil_dark = EAL.load_asset("/Game/Art/Materials/MI_Ashen_CryptCeiling") or mi_backdrop

    # =========================================================================
    # BAY A: NEUTRAL 6500K STUDIO BAY (Origin X=0..800, Y=0..800)
    # =========================================================================
    build_enclosed_shell(actor_sub, cube, mi_backdrop, 500.0, 500.0, 1500.0, 1500.0, 620.0, "BayA", open_pos_x=True)
    spawn_kit_alcove(actor_sub, sm_floor, sm_wall_stone, sm_timber_bay, sm_pillar, 0.0, "Neutral")

    # 180 cm human scale bar + PBR calibration spheres placed cleanly on the floor
    if mi_scale:
        spawn_sm(actor_sub, cube, unreal.Vector(140.0, 140.0, 90.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.18, 0.18, 1.80), "Neutral_ScaleRef_180cm", mi_scale)
    if mi_grey18 and mi_satin and mi_chrome:
        spawn_sm(actor_sub, sphere, unreal.Vector(160.0, 210.0, 18.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.36, 0.36, 0.36), "Neutral_Calib_Grey18", mi_grey18)
        spawn_sm(actor_sub, sphere, unreal.Vector(160.0, 255.0, 18.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.36, 0.36, 0.36), "Neutral_Calib_Satin", mi_satin)
        spawn_sm(actor_sub, sphere, unreal.Vector(160.0, 300.0, 18.0), unreal.Rotator(0, 0, 0), unreal.Vector(0.36, 0.36, 0.36), "Neutral_Calib_Chrome", mi_chrome)

    # Crisp 6500K Neutral 3-Point Studio Lighting (vol_scatter=0.0 so Bay A stays crystal-clear neutral!)
    target_a = unreal.Vector(180.0, 280.0, 180.0)
    add_rect_light(actor_sub, "Neutral_KeyLight", unreal.Vector(640.0, 580.0, 460.0), target_a, 95.0, 320.0, 240.0, (1.0, 0.99, 0.98), radius=2400.0, cast_shadows=True, vol_scatter=0.0)
    add_rect_light(actor_sub, "Neutral_FillLight", unreal.Vector(520.0, 160.0, 280.0), unreal.Vector(80.0, 540.0, 180.0), 42.0, 380.0, 260.0, (0.95, 0.98, 1.0), radius=2400.0, cast_shadows=False, vol_scatter=0.0)
    add_rect_light(actor_sub, "Neutral_TopSoft", unreal.Vector(340.0, 380.0, 540.0), unreal.Vector(220.0, 320.0, 0.0), 34.0, 420.0, 420.0, (0.98, 0.99, 1.0), radius=2200.0, cast_shadows=False, vol_scatter=0.0)

    # =========================================================================
    # BAY B: VISCERAL SURVIVAL DUNGEON TORCHLIGHT BAY (Origin X=0..800, Y=2400..3200)
    #   True 1800-1900K deep amber firelight + Volumetric Fog + cool dark shadow bounce!
    # =========================================================================
    BAY_B_Y = 2400.0
    build_enclosed_shell(actor_sub, cube, mi_backdrop, 500.0, BAY_B_Y + 500.0, 1500.0, 1500.0, 405.0, "BayB", open_pos_x=True)
    spawn_kit_alcove(actor_sub, sm_floor, sm_wall_stone, sm_timber_bay, sm_pillar, BAY_B_Y, "Torch")

    # Open walkable stone transfer hallway along X = 1200..1600 connecting Bay B (Torchlight) <-> Bay A (Neutral)
    # with staggered light-baffle curtains so you can walk straight between bays while keeping lighting 100% isolated!
    for iy in range(8):
        spawn_sm(actor_sub, sm_floor, unreal.Vector(1000.0, 200.0 + iy * 400.0, 0.0), unreal.Rotator(0, 0, 0), unreal.Vector(1.0, 1.0, 1.0), f"Walkway_Floor_{iy}")
    # Outer dark enclosure along X=1600 + ceiling + two staggered light baffles in the middle (Y=1350 and Y=1850)
    for b_lbl, bloc, bscale in [
        ("Walkway_OuterWall", unreal.Vector(1580.0, 1600.0, 260.0), unreal.Vector(0.6, 36.0, 6.2)),
        ("Walkway_Ceil",      unreal.Vector(1350.0, 1600.0, 520.0), unreal.Vector(6.0, 36.0, 0.6)),
        ("Walkway_Baffle_1",  unreal.Vector(1100.0, 1350.0, 250.0), unreal.Vector(5.2, 0.4, 5.4)),
        ("Walkway_Baffle_2",  unreal.Vector(1420.0, 1850.0, 250.0), unreal.Vector(5.2, 0.4, 5.4)),
    ]:
        ba = spawn_sm(actor_sub, cube, bloc, unreal.Rotator(0, 0, 0), bscale, b_lbl, mi_backdrop)
        ba.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)

    # Clear floating signposts so you immediately see the open passage between Torchlight and Neutral Studio!
    for lbl, txt, loc, rot in [
        ("Sign_ToNeutral", "TO NEUTRAL 6500K STUDIO ->", unreal.Vector(920.0, BAY_B_Y + 620.0, 210.0), unreal.Rotator(0, 0, 180)),
        ("Sign_ToTorch",   "<- TO TORCHLIGHT CRYPT",     unreal.Vector(920.0, 560.0, 210.0),           unreal.Rotator(0, 0, 180)),
    ]:
        ta = actor_sub.spawn_actor_from_class(unreal.TextRenderActor, loc, rot)
        ta.set_actor_label(lbl)
        tc = ta.text_render
        tc.set_text(txt)
        tc.set_world_size(26.0)
        tc.set_text_render_color(unreal.Color(220, 230, 240, 255))

    # Mount dungeon wall sconces flush on the flat +/-23cm oak faces of SM_Kit_TimberPier_400!
    sm_sconce = EAL.load_asset("/Game/Art/Meshes/Props/SM_Crypt_WallSconce_01")
    sm_brazier = EAL.load_asset("/Game/Art/Meshes/Props/SM_Gothic_Brazier_01")
    ns_torch = EAL.load_asset("/Game/Art/VFX/NS_Ashen_Torch_Flame")
    ns_brazier = EAL.load_asset("/Game/Art/VFX/NS_Ashen_Brazier_Fire")

    sconce_locs = [
        (unreal.Vector(23.0, BAY_B_Y + 400.0, 188.0), unreal.Rotator(0, 0, 0), unreal.Vector(1.0, 0.0, 0.0)),
        (unreal.Vector(400.0, BAY_B_Y + 23.0, 188.0), unreal.Rotator(0, 0, 90), unreal.Vector(0.0, 1.0, 0.0)),
    ]
    for idx, (sloc, srot, fwd) in enumerate(sconce_locs):
        if sm_sconce:
            spawn_sm(actor_sub, sm_sconce, sloc, srot, unreal.Vector(1.0, 1.0, 1.0), f"Torch_Sconce_{idx}")
        flame_pos = sloc + fwd * 24.0 + unreal.Vector(0.0, 0.0, 26.0)
        if ns_torch:
            na = actor_sub.spawn_actor_from_class(unreal.NiagaraActor, flame_pos, unreal.Rotator(0, 0, 0))
            na.set_actor_label(f"Torch_FlameVFX_{idx}")
            na.niagara_component.set_asset(ns_torch)
        # TRUE 2600K golden-amber pitch-torch light (pure white LightColor so Temperature does NOT double-multiply to red!)
        add_point_light(
            actor_sub, f"Torch_SconceLight_{idx}",
            flame_pos + fwd * 30.0 + unreal.Vector(0.0, 0.0, 10.0),
            intensity_cd=26.0, radius=820.0, color_rgb=(1.0, 1.0, 1.0),
            source_r=14.0, cast_shadows=True, temperature=2550.0, vol_scatter=1.2,
        )

    brazier_loc = unreal.Vector(310.0, BAY_B_Y + 310.0, 0.0)
    if sm_brazier:
        spawn_sm(actor_sub, sm_brazier, brazier_loc, unreal.Rotator(0, 0, 0), unreal.Vector(1.0, 1.0, 1.0), "Torch_Brazier_0")
    if ns_brazier:
        na_b = actor_sub.spawn_actor_from_class(unreal.NiagaraActor, brazier_loc + unreal.Vector(0, 0, 118.0), unreal.Rotator(0, 0, 0))
        na_b.set_actor_label("Torch_BrazierFireVFX")
        na_b.niagara_component.set_asset(ns_brazier)
    # Warm 2350K golden-orange brazier fire pool + natural subtle volumetric mist halo!
    add_point_light(
        actor_sub, "Torch_BrazierLight",
        brazier_loc + unreal.Vector(0, 0, 146.0),
        intensity_cd=38.0, radius=960.0, color_rgb=(1.0, 1.0, 1.0),
        source_r=20.0, cast_shadows=True, temperature=2350.0, vol_scatter=1.4,
    )

    # Cool subterranean shadow bounce (keeps stone & moss readable in cool dark shadows contrasting golden firelight!)
    add_point_light(
        actor_sub, "Torch_CoolShadowBounce",
        unreal.Vector(540.0, BAY_B_Y + 540.0, 340.0),
        intensity_cd=6.8, radius=1700.0, color_rgb=(0.48, 0.66, 1.0),
        source_r=80.0, cast_shadows=False, temperature=None, vol_scatter=0.25,
    )

    # Real Subterranean Damp Air: ExponentialHeightFog + subtle Volumetric Fog
    fog_actor = actor_sub.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0.0, BAY_B_Y, 120.0), unreal.Rotator(0, 0, 0))
    fog_actor.set_actor_label("KitGym_VolumetricFog")
    fc = fog_actor.component
    fc.set_editor_property("fog_density", 0.011)
    fc.set_editor_property("start_distance", 160.0)
    fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.014, 0.022, 0.036, 1.0))
    fc.set_editor_property("enable_volumetric_fog", True)
    fc.set_editor_property("volumetric_fog_scattering_distribution", 0.58)
    fc.set_editor_property("volumetric_fog_extinction_scale", 1.2)
    fc.set_editor_property("volumetric_fog_albedo", unreal.Color(215, 222, 236, 255))

    def apply_survival_pp(settings_obj):
        settings_obj.set_editor_property("override_auto_exposure_method", True)
        settings_obj.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
        settings_obj.set_editor_property("override_auto_exposure_min_brightness", True)
        settings_obj.set_editor_property("auto_exposure_min_brightness", 1.0)
        settings_obj.set_editor_property("override_auto_exposure_max_brightness", True)
        settings_obj.set_editor_property("auto_exposure_max_brightness", 1.0)
        settings_obj.set_editor_property("override_auto_exposure_bias", True)
        settings_obj.set_editor_property("auto_exposure_bias", 0.0)
        # Cinematic dark-fantasy contrast (deep moody toe kills washed-out UE5 grey!)
        settings_obj.set_editor_property("override_film_slope", True)
        settings_obj.set_editor_property("film_slope", 0.90)
        settings_obj.set_editor_property("override_film_toe", True)
        settings_obj.set_editor_property("film_toe", 0.62)
        settings_obj.set_editor_property("override_ambient_occlusion_intensity", True)
        settings_obj.set_editor_property("ambient_occlusion_intensity", 0.65)
        settings_obj.set_editor_property("override_ambient_occlusion_radius", True)
        settings_obj.set_editor_property("ambient_occlusion_radius", 120.0)
        settings_obj.set_editor_property("override_bloom_intensity", True)
        settings_obj.set_editor_property("bloom_intensity", 0.30)
        settings_obj.set_editor_property("override_vignette_intensity", True)
        settings_obj.set_editor_property("vignette_intensity", 0.24)
        return settings_obj

    ppv = actor_sub.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    ppv.set_actor_label("KitGym_PostProcess_SurvivalLook")
    ppv.set_editor_property("unbound", True)
    ppv.settings = apply_survival_pp(ppv.settings)

    # PlayerStart in Bay B (Torchlight Crypt) at eye height facing the L-corner; fly -Y to enter Bay A (Neutral 6500K)!
    ps_b = actor_sub.spawn_actor_from_class(
        unreal.PlayerStart,
        unreal.Vector(560.0, BAY_B_Y + 560.0, 168.0),
        unreal.MathLibrary.find_look_at_rotation(unreal.Vector(560.0, BAY_B_Y + 560.0, 168.0), unreal.Vector(120.0, BAY_B_Y + 180.0, 175.0)),
    )
    ps_b.set_actor_label("PlayerStart_BayB_Torchlight")

    level_sub.save_current_level()
    print(f"[KIT_GYM] Saved {MAP_PATH}")
    return world


def capture_kit_gym_views(world):
    # Flush all async SM6 shader & asset compilation before DX12 Lumen SceneCapture2D
    unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")
    try:
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
    except Exception as exc:
        print(f"[WARN] FlushAllAssetCompilation: {exc}")

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    rt = unreal.RenderingLibrary.create_render_target2d(world, 1280, 720, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)

    cap = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 168), unreal.Rotator(0, 0, 0))
    cap.set_actor_label("_Temp_KitGymCapture")
    cc = cap.capture_component2d
    cc.set_editor_property("texture_target", rt)
    cc.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cc.set_editor_property("capture_every_frame", False)
    cc.set_editor_property("capture_on_movement", False)
    cc.set_editor_property("always_persist_rendering_state", True)
    cc.set_editor_property("fov_angle", 72.0)

    pps = cc.post_process_settings
    pps.set_editor_property("override_auto_exposure_method", True)
    pps.set_editor_property("auto_exposure_method", unreal.AutoExposureMethod.AEM_HISTOGRAM)
    pps.set_editor_property("override_auto_exposure_min_brightness", True)
    pps.set_editor_property("auto_exposure_min_brightness", 1.0)
    pps.set_editor_property("override_auto_exposure_max_brightness", True)
    pps.set_editor_property("auto_exposure_max_brightness", 1.0)
    pps.set_editor_property("override_auto_exposure_bias", True)
    pps.set_editor_property("auto_exposure_bias", 0.0)
    pps.set_editor_property("override_film_slope", True)
    pps.set_editor_property("film_slope", 0.90)
    pps.set_editor_property("override_film_toe", True)
    pps.set_editor_property("film_toe", 0.62)
    pps.set_editor_property("override_ambient_occlusion_intensity", True)
    pps.set_editor_property("ambient_occlusion_intensity", 0.65)
    pps.set_editor_property("override_ambient_occlusion_radius", True)
    pps.set_editor_property("ambient_occlusion_radius", 120.0)
    pps.set_editor_property("override_bloom_intensity", True)
    pps.set_editor_property("bloom_intensity", 0.30)
    pps.set_editor_property("override_vignette_intensity", True)
    pps.set_editor_property("vignette_intensity", 0.24)
    cc.post_process_settings = pps

    BAY_B_Y = 2400.0
    shots = [
        # 1. Neutral 6500K Wide Eye-Height (full continuous L-corner, 4 wall bays, corner & seam pillars, 2x2 floor, 180cm scale)
        ("01_neutral_wide.png", unreal.Vector(640.0, 640.0, 168.0), unreal.Vector(110.0, 150.0, 180.0)),
        # 2. Neutral 6500K Close-Up on Center of Back Wall Bay #1 + Floor Contact (exposes ashlar vs carved trim vs iron + moss)
        ("02_neutral_closeup.png", unreal.Vector(290.0, 600.0, 195.0), unreal.Vector(16.0, 600.0, 200.0)),
        # 3. Real Dungeon Torchlight Wide Eye-Height (exact same continuous L-corner under warm torches + brazier + cool fill)
        ("03_torchlight_wide.png", unreal.Vector(640.0, BAY_B_Y + 640.0, 168.0), unreal.Vector(110.0, BAY_B_Y + 150.0, 180.0)),
        # 4. Real Dungeon Torchlight Close-Up on Center of Back Wall Bay #1 (upper 80% arch/wall/iron + grazing stone light)
        ("04_torchlight_closeup.png", unreal.Vector(290.0, BAY_B_Y + 600.0, 195.0), unreal.Vector(16.0, BAY_B_Y + 600.0, 200.0)),
        # 5. Direct Close-Up on Seam Pillar + Lower Iron Collar + Sconce Mount (verifies zero buried/Z-fighting geometry!)
        ("05_seam_pillar_closeup.png", unreal.Vector(185.0, BAY_B_Y + 445.0, 130.0), unreal.Vector(36.0, BAY_B_Y + 400.0, 118.0)),
        # 6. Low Grazing-Angle Floor Silhouette Shot (Neutral 6500K, Z=32cm looking across the 400cm tile seam!)
        ("06_floor_grazing_neutral.png", unreal.Vector(580.0, 560.0, 32.0), unreal.Vector(220.0, 260.0, 0.0)),
    ]

    for fname, loc, target in shots:
        try:
            unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
        except Exception:
            pass
        rot = unreal.MathLibrary.find_look_at_rotation(loc, target)
        cap.set_actor_location_and_rotation(loc, rot, False, True)
        # Warm up Lumen GI/Reflections for 8 capture passes before final export
        for _ in range(8):
            cc.capture_scene()
        unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, fname)
        print(f"[KIT_CAPTURE] Wrote {os.path.join(OUT_DIR, fname)}")

    actor_sub.destroy_actor(cap)
    print("KIT_GYM_CAPTURE_PASS")


def main():
    mi_map = import_kit_materials()
    sm_floor = import_kit_mesh("SM_Kit_Floor_400.fbx", "SM_Kit_Floor_400", mi_map, enable_nanite=True)
    sm_wall_stone = import_kit_mesh("SM_Kit_SurvivalWallStone_400.fbx", "SM_Kit_SurvivalWallStone_400", mi_map, enable_nanite=True)
    sm_timber_bay = import_kit_mesh("SM_Kit_TimberBay_400.glb", "SM_Kit_TimberBay_400", mi_map, enable_nanite=False)
    sm_pillar = import_kit_mesh("SM_Kit_TimberPier_400.glb", "SM_Kit_TimberPier_400", mi_map, enable_nanite=False)
    world = build_kit_gym_level(sm_floor, sm_wall_stone, sm_timber_bay, sm_pillar)
    capture_kit_gym_views(world)


main()
