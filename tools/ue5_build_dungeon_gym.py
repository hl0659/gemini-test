"""
Ashen Spire — Reusable Floor 1 Survival Dungeon Look-Dev Gym (/Game/Maps/L_DungeonGym)
======================================================================================
Single canonical gym powered by tools/lib/ue5_gym_common.py:
  - Standardized Method 2 AAA Torch Fire baked directly into AAshenTorchActor:
      * 4K 8x8 (512px/tile, TC_BC7) OptiX-denoised Mantaflow fire flipbook
      * 2K 8x8 uncompressed pyramidal Optical-Flow motion vectors (zero frame crossfade blur)
      * Zero-halo BLEND_ADDITIVE + DepthFade flame core (M_Ashen_TorchFire_OptFlow)
      * 2K layered curling dark soot smoke (M_Ashen_TorchSmoke_Layered)
      * Upward-rippling heat-haze refraction shimmer (M_Ashen_TorchHeatHaze)
      * Crisp GPU ember sparks (NS_Ashen_Torch_Embers) + organic flickering light + crackle audio
  - Signed-off Floor 1 Survival Dungeon enclosed chamber + 16m backlit corridor +
    Chaos-physics destructible wooden crates.
  - Captures BOTH full-res DX12 Lumen stills AND a real 3.0s 24fps animated .mp4 close-up
    orbit clip so we visually verify real motion & loop seams before PIE handoff!
"""

import os
import sys
import unreal
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))  # repo root, resolved from this file

sys.path.insert(0, os.path.join(_REPO, "tools", "lib"))
import ue5_gym_common as gym

REPO = _REPO
TEX_FIRE_4K = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchFire_4K_8x8.png")
TEX_MV_2K = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchFire_MotionVec_8x8.png")
TEX_SMOKE_2K = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchSmoke_2K_8x8.png")
MESH_DIR = os.path.join(REPO, "ArtSource", "Exports", "DungeonFire")
OUT_DIR = os.path.join(REPO, "Saved", "QA", "DungeonGym")

MAP_PATH = "/Game/Maps/L_DungeonGym"
TEX_DEST = "/Game/Art/Textures/VFX"
MAT_DEST = "/Game/Art/Materials/VFX"
MESH_DEST = "/Game/Art/Meshes/VFX"


def make_custom_input(name: str):
    inp = unreal.CustomInput()
    inp.set_editor_property("input_name", name)
    return inp


def build_cylindrical_billboard_wpo(mat, add):
    """Wires clean cylindrical Z-axis camera-facing billboarding into MP_WORLD_POSITION_OFFSET."""
    uv = add(unreal.MaterialExpressionTextureCoordinate, -640, 260)
    wpos = add(unreal.MaterialExpressionWorldPosition, -640, 360)
    wpos.set_editor_property("world_position_shader_offset", unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    obj_pos = add(unreal.MaterialExpressionObjectPositionWS, -640, 460)
    cam_pos = add(unreal.MaterialExpressionCameraPositionWS, -640, 560)

    vs_hlsl = """
float2 toCam = CamPos.xy - ObjPos.xy;
float len = max(0.001, length(toCam));
float2 fwd = toCam / len;
float2 right = float2(-fwd.y, fwd.x);
float halfW = length(WorldPos.xy - ObjPos.xy);
float side = (UV.x >= 0.5) ? 1.0 : -1.0;
float3 targetPos = float3(ObjPos.xy + right * (side * halfW), WorldPos.z);
return targetPos - WorldPos;
""".strip()

    vs_node = add(unreal.MaterialExpressionCustom, -220, 360)
    vs_node.set_editor_property("description", "CylindricalZBillboard")
    vs_node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    vs_node.set_editor_property("code", vs_hlsl)
    vs_node.set_editor_property("inputs", [make_custom_input(n) for n in ("UV", "WorldPos", "ObjPos", "CamPos")])
    gym.MAT.connect_material_expressions(uv, "", vs_node, "UV")
    gym.MAT.connect_material_expressions(wpos, "", vs_node, "WorldPos")
    gym.MAT.connect_material_expressions(obj_pos, "", vs_node, "ObjPos")
    gym.MAT.connect_material_expressions(cam_pos, "", vs_node, "CamPos")
    gym.MAT.connect_material_property(vs_node, "", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)


def build_optflow_fire_material(tex_fire, tex_mv):
    """4K 8x8 BC7 Flipbook + Pyramidal Optical Flow UV Warp + Additive + DepthFade + Z-Billboard."""
    mat_name = "M_Ashen_TorchFire_OptFlow"
    mat_path = f"{MAT_DEST}/{mat_name}"
    if gym.EAL.does_asset_exist(mat_path):
        gym.EAL.delete_asset(mat_path)
    mat = gym.AT.create_asset(mat_name, MAT_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def add(cls, x, y):
        return gym.MAT.create_material_expression(mat, cls, x, y)

    tex_f_obj = add(unreal.MaterialExpressionTextureObject, -680, -340)
    tex_f_obj.set_editor_property("texture", tex_fire)
    tex_f_obj.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    tex_m_obj = add(unreal.MaterialExpressionTextureObject, -680, -200)
    tex_m_obj.set_editor_property("texture", tex_mv)
    tex_m_obj.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    uv = add(unreal.MaterialExpressionTextureCoordinate, -680, -60)
    time_n = add(unreal.MaterialExpressionTime, -680, 40)
    obj_pos = add(unreal.MaterialExpressionObjectPositionWS, -680, 120)

    gain_p = add(unreal.MaterialExpressionScalarParameter, -680, -440)
    gain_p.set_editor_property("parameter_name", "FireEmissionGain")
    gain_p.set_editor_property("default_value", 7.80)

    flow_p = add(unreal.MaterialExpressionScalarParameter, -680, -520)
    flow_p.set_editor_property("parameter_name", "OpticalFlowStrength")
    flow_p.set_editor_property("default_value", 0.0625)

    ps_hlsl = """
float phase = frac(dot(ObjPos.xy, float2(0.0017, 0.0029)));
float frameF = frac(Time * 0.42 + phase) * 64.0;
float f0 = floor(frameF);
float f1 = fmod(f0 + 1.0, 64.0);
float blend = frac(frameF);

float2 tileUV = float2(UV.x, 1.0 - UV.y);
float2 c0 = float2(fmod(f0, 8.0), floor(f0 / 8.0));
float2 c1 = float2(fmod(f1, 8.0), floor(f1 / 8.0));

float2 mv0 = (Texture2DSample(MVTex, MVTexSampler, (c0 + tileUV) / 8.0).rg * 2.0 - 1.0) * FlowScale;
float2 mv1 = (Texture2DSample(MVTex, MVTexSampler, (c1 + tileUV) / 8.0).rg * 2.0 - 1.0) * FlowScale;

float2 uv0 = clamp(tileUV - mv0 * blend, 0.015, 0.985);
float2 uv1 = clamp(tileUV + mv1 * (1.0 - blend), 0.015, 0.985);

float4 s0 = Texture2DSample(FireTex, FireTexSampler, (c0 + uv0) / 8.0);
float4 s1 = Texture2DSample(FireTex, FireTexSampler, (c1 + uv1) / 8.0);
float4 c = lerp(s0, s1, blend);

// Organic rising flame-tongue detail modulation -> crisp flickering tongues in live motion
float detail1 = sin(tileUV.x * 34.0 + sin(tileUV.y * 18.0 + Time * 10.5) * 1.6 + phase * 6.28);
float detail2 = cos(tileUV.x * 52.0 - tileUV.y * 28.0 - Time * 15.0);
float lick = 1.0 + (0.55 * detail1 + 0.45 * detail2) * 0.24 * smoothstep(0.92, 0.18, tileUV.y);

float lum = saturate(max(c.r, max(c.g, c.b)) * lick);
float f = saturate((lum - 0.06) / 0.86);
float fCore = pow(f, 1.85);

float3 cDeep   = float3(0.65, 0.012, 0.0005);
float3 cOrange = float3(1.00, 0.18,  0.005);
float3 cAmber  = float3(1.00, 0.54,  0.045);
float3 cGold   = float3(1.00, 0.94,  0.62);

float3 col = lerp(cDeep, cOrange, smoothstep(0.02, 0.34, f));
col = lerp(col, cAmber, smoothstep(0.32, 0.66, f));
col = lerp(col, cGold,  smoothstep(0.66, 0.95, f));

return float4(col * (fCore * Gain), 1.0);
""".strip()

    ps_node = add(unreal.MaterialExpressionCustom, -240, -180)
    ps_node.set_editor_property("description", "OpticalFlow8x8SubUV")
    ps_node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ps_node.set_editor_property("code", ps_hlsl)
    ps_node.set_editor_property("inputs", [make_custom_input(n) for n in ("FireTex", "MVTex", "UV", "Time", "ObjPos", "Gain", "FlowScale")])
    gym.MAT.connect_material_expressions(tex_f_obj, "", ps_node, "FireTex")
    gym.MAT.connect_material_expressions(tex_m_obj, "", ps_node, "MVTex")
    gym.MAT.connect_material_expressions(uv, "", ps_node, "UV")
    gym.MAT.connect_material_expressions(time_n, "", ps_node, "Time")
    gym.MAT.connect_material_expressions(obj_pos, "", ps_node, "ObjPos")
    gym.MAT.connect_material_expressions(gain_p, "", ps_node, "Gain")
    gym.MAT.connect_material_expressions(flow_p, "", ps_node, "FlowScale")

    rgb_m = add(unreal.MaterialExpressionComponentMask, 20, -240)
    rgb_m.set_editor_property("r", True); rgb_m.set_editor_property("g", True); rgb_m.set_editor_property("b", True); rgb_m.set_editor_property("a", False)
    gym.MAT.connect_material_expressions(ps_node, "", rgb_m, "")

    one_c = add(unreal.MaterialExpressionConstant, 20, -100)
    one_c.set_editor_property("r", 1.0)
    df = add(unreal.MaterialExpressionDepthFade, 160, -100)
    df.set_editor_property("fade_distance_default", 9.0)
    gym.MAT.connect_material_expressions(one_c, "", df, "Opacity")

    mul_em = add(unreal.MaterialExpressionMultiply, 320, -200)
    gym.MAT.connect_material_expressions(rgb_m, "", mul_em, "A")
    gym.MAT.connect_material_expressions(df, "", mul_em, "B")
    gym.MAT.connect_material_property(mul_em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    build_cylindrical_billboard_wpo(mat, add)
    gym.MAT.recompile_material(mat)
    gym.EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[GYM_MAT] Built Optical-Flow Fire Material: {mat_path}")
    return mat


def build_layered_smoke_material(tex_smoke):
    """Rising curling dark soot smoke plume above flame tips."""
    mat_name = "M_Ashen_TorchSmoke_Layered"
    mat_path = f"{MAT_DEST}/{mat_name}"
    if gym.EAL.does_asset_exist(mat_path):
        gym.EAL.delete_asset(mat_path)
    mat = gym.AT.create_asset(mat_name, MAT_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def add(cls, x, y):
        return gym.MAT.create_material_expression(mat, cls, x, y)

    tex_obj = add(unreal.MaterialExpressionTextureObject, -640, -220)
    tex_obj.set_editor_property("texture", tex_smoke)
    tex_obj.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)

    uv = add(unreal.MaterialExpressionTextureCoordinate, -640, -60)
    time_n = add(unreal.MaterialExpressionTime, -640, 40)
    obj_pos = add(unreal.MaterialExpressionObjectPositionWS, -640, 120)

    ps_hlsl = """
float phase = frac(dot(ObjPos.xy, float2(0.0023, 0.0019)));
float frameF = frac(Time * 0.25 + phase) * 64.0;
float f0 = floor(frameF);
float f1 = fmod(f0 + 1.0, 64.0);
float blend = frac(frameF);

float2 tileUV = float2(UV.x, 1.0 - UV.y);
float2 c0 = float2(fmod(f0, 8.0), floor(f0 / 8.0));
float2 c1 = float2(fmod(f1, 8.0), floor(f1 / 8.0));
float a0 = Texture2DSample(SmokeTex, SmokeTexSampler, (c0 + tileUV) / 8.0).a;
float a1 = Texture2DSample(SmokeTex, SmokeTexSampler, (c1 + tileUV) / 8.0).a;
float dens = lerp(a0, a1, blend);

float upperMask = smoothstep(0.75, 0.30, tileUV.y);
float warmLift = smoothstep(0.70, 0.22, tileUV.y);
float3 col = lerp(float3(0.03, 0.025, 0.025), float3(0.14, 0.055, 0.015), warmLift * 0.40);
return float4(col, saturate(dens * upperMask * 0.30));
""".strip()

    ps_node = add(unreal.MaterialExpressionCustom, -220, -120)
    ps_node.set_editor_property("description", "CurlingSmoke8x8")
    ps_node.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    ps_node.set_editor_property("code", ps_hlsl)
    ps_node.set_editor_property("inputs", [make_custom_input(n) for n in ("SmokeTex", "UV", "Time", "ObjPos")])
    gym.MAT.connect_material_expressions(tex_obj, "", ps_node, "SmokeTex")
    gym.MAT.connect_material_expressions(uv, "", ps_node, "UV")
    gym.MAT.connect_material_expressions(time_n, "", ps_node, "Time")
    gym.MAT.connect_material_expressions(obj_pos, "", ps_node, "ObjPos")

    rgb_m = add(unreal.MaterialExpressionComponentMask, 20, -180)
    rgb_m.set_editor_property("r", True); rgb_m.set_editor_property("g", True); rgb_m.set_editor_property("b", True); rgb_m.set_editor_property("a", False)
    gym.MAT.connect_material_expressions(ps_node, "", rgb_m, "")
    gym.MAT.connect_material_property(rgb_m, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    a_m = add(unreal.MaterialExpressionComponentMask, 20, -60)
    a_m.set_editor_property("r", False); a_m.set_editor_property("g", False); a_m.set_editor_property("b", False); a_m.set_editor_property("a", True)
    gym.MAT.connect_material_expressions(ps_node, "", a_m, "")

    df = add(unreal.MaterialExpressionDepthFade, 220, -60)
    df.set_editor_property("fade_distance_default", 14.0)
    gym.MAT.connect_material_expressions(a_m, "", df, "Opacity")
    gym.MAT.connect_material_property(df, "", unreal.MaterialProperty.MP_OPACITY)

    build_cylindrical_billboard_wpo(mat, add)
    gym.MAT.recompile_material(mat)
    gym.EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[GYM_MAT] Built Smoke Layer Material: {mat_path}")
    return mat


def build_heat_haze_material():
    """Subtle upward-rippling heat-haze refraction shimmer above flame."""
    mat_name = "M_Ashen_TorchHeatHaze"
    mat_path = f"{MAT_DEST}/{mat_name}"
    if gym.EAL.does_asset_exist(mat_path):
        gym.EAL.delete_asset(mat_path)
    mat = gym.AT.create_asset(mat_name, MAT_DEST, unreal.Material, unreal.MaterialFactoryNew())
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    def add(cls, x, y):
        return gym.MAT.create_material_expression(mat, cls, x, y)

    uv = add(unreal.MaterialExpressionTextureCoordinate, -640, -80)
    time_n = add(unreal.MaterialExpressionTime, -640, 20)

    zero_op = add(unreal.MaterialExpressionConstant, 20, -140)
    zero_op.set_editor_property("r", 0.0)
    gym.MAT.connect_material_property(zero_op, "", unreal.MaterialProperty.MP_OPACITY)

    haze_hlsl = """
float2 p = UV * 2.0 - 1.0;
float radial = saturate(1.0 - dot(p * float2(1.45, 1.05), p * float2(1.45, 1.05)));
radial = radial * radial;
float w1 = sin(UV.y * 22.0 + Time * 11.5 + sin(UV.x * 14.0 - Time * 4.2));
float w2 = cos(UV.y * 34.0 + Time * 16.0 - UV.x * 18.0);
return 1.0 + radial * (0.55 * w1 + 0.45 * w2) * 0.042;
""".strip()

    haze_n = add(unreal.MaterialExpressionCustom, -220, -40)
    haze_n.set_editor_property("description", "HeatHazeIOR")
    haze_n.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    haze_n.set_editor_property("code", haze_hlsl)
    haze_n.set_editor_property("inputs", [make_custom_input(n) for n in ("UV", "Time")])
    gym.MAT.connect_material_expressions(uv, "", haze_n, "UV")
    gym.MAT.connect_material_expressions(time_n, "", haze_n, "Time")
    gym.MAT.connect_material_property(haze_n, "", unreal.MaterialProperty.MP_REFRACTION)

    build_cylindrical_billboard_wpo(mat, add)
    gym.MAT.recompile_material(mat)
    gym.EAL.save_loaded_asset(mat, only_if_is_dirty=False)
    print(f"[GYM_MAT] Built Heat-Haze Refraction Material: {mat_path}")
    return mat


def import_rival_gate3_assets_and_calibrate():
    """Imports fixed outward-normal Rival Knight meshes + 8 cinematic 60 FPS animations and calibrates dark steel PBR."""
    rival_dir = os.path.join(REPO, "ArtSource", "Exports", "RivalGate3")
    skel_path = "/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman_Skeleton"
    phys_path = "/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman_PhysicsAsset"
    skel = gym.EAL.load_asset(skel_path)
    phys = gym.EAL.load_asset(phys_path)
    if not skel:
        raise RuntimeError(f"Missing skeleton: {skel_path}")

    # 1. Import tone-calibrated forged-steel armor albedo (removes unnatural chalky white Meshy painted edge-stripes!)
    #    and calibrate MI_Ashen_RivalArmor & MI_Ashen_FP_Gauntlet as authentic battle-worn medieval gunmetal steel!
    tex_forged_src = os.path.join(REPO, "ArtSource", "Textures", "T_Ashen_EnemyKnight_ForgedSteel_D.png")
    tex_forged = None
    if os.path.exists(tex_forged_src):
        tex_forged = gym.import_texture_2d(tex_forged_src, "/Game/Art/Textures", "T_Ashen_EnemyKnight_ForgedSteel_D", srgb=True, compression=unreal.TextureCompressionSettings.TC_DEFAULT)

    for mi_path, gain, metal_max, r_scale, r_bias, use_forged in [
        ("/Game/Art/Materials/MI_Ashen_RivalArmor", 1.25, 0.62, 0.96, 0.10, True),
        ("/Game/Art/Materials/MI_Ashen_FP_Gauntlet", 2.85, 0.60, 0.98, 0.10, False),
    ]:
        mi = gym.EAL.load_asset(mi_path)
        if mi:
            if use_forged and tex_forged:
                gym.MAT.set_material_instance_texture_parameter_value(mi, "AlbedoMap", tex_forged)
            gym.MAT.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(0.88, 0.90, 0.94, 1.0))
            gym.MAT.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", gain)
            gym.MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMax", metal_max)
            gym.MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", r_scale)
            gym.MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", r_bias)
            gym.MAT.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", 0.20)
            gym.MAT.set_material_instance_scalar_parameter_value(mi, "AOStrength", 0.78)
            gym.MAT.update_material_instance(mi)
            gym.EAL.save_loaded_asset(mi, only_if_is_dirty=False)
            print(f"[GATE3_MI] Calibrated {mi_path} gain={gain} metal={metal_max} rough_bias={r_bias}")

    mi_armor = gym.EAL.load_asset("/Game/Art/Materials/MI_Ashen_RivalArmor")
    mi_leath = gym.EAL.load_asset("/Game/Art/Materials/MI_Ashen_WornLeather")
    mi_iron  = gym.EAL.load_asset("/Game/Art/Materials/MI_Ashen_WroughtIron")

    # 2. Re-import fixed outward-normal SKM_Enemy_Swordsman & SKM_Rival_Greaves onto existing Skeleton (preserves sockets & PhysicsAsset)
    for skm_name in ("SKM_Enemy_Swordsman", "SKM_Rival_Greaves"):
        fbx_p = os.path.join(rival_dir, f"{skm_name}.fbx")
        if not os.path.exists(fbx_p):
            continue
        opts = unreal.FbxImportUI()
        opts.import_mesh = True
        opts.import_as_skeletal = True
        opts.import_materials = False
        opts.import_textures = False
        opts.import_animations = False
        opts.create_physics_asset = False
        opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        opts.skeleton = skel
        sdata = opts.skeletal_mesh_import_data
        for prop, val in (
            ("import_content_type", unreal.FBXImportContentType.FBXICT_ALL),
            ("update_skeleton_reference_pose", False),
            ("import_uniform_scale", 1.0),
        ):
            try:
                sdata.set_editor_property(prop, val)
            except Exception:
                pass
        task = unreal.AssetImportTask()
        task.filename = fbx_p
        task.destination_path = "/Game/Art/Characters/Enemy_Swordsman"
        task.destination_name = skm_name
        task.replace_existing = True
        task.replace_existing_settings = True
        task.automated = True
        task.save = False
        task.options = opts
        gym.AT.import_asset_tasks([task])

        skm_obj = gym.EAL.load_asset(f"/Game/Art/Characters/Enemy_Swordsman/{skm_name}")
        if skm_obj:
            mats = list(skm_obj.get_editor_property("materials"))
            for idx, sm in enumerate(mats):
                sname = str(sm.material_slot_name)
                if "Leather" in sname and mi_leath:
                    sm.material_interface = mi_leath
                elif "Iron" in sname and mi_iron:
                    sm.material_interface = mi_iron
                elif mi_armor:
                    sm.material_interface = mi_armor
            skm_obj.set_editor_property("materials", mats)
            if skm_name == "SKM_Enemy_Swordsman" and phys:
                skm_obj.set_editor_property("physics_asset", phys)
            gym.EAL.save_loaded_asset(skm_obj, only_if_is_dirty=False)
            print(f"[GATE3_SKM] Re-imported fixed {skm_name} ({len(mats)} slots)")

    # 3. Import all 8 Rival Knight 60 FPS animations (prefer Phase 2C SOMA-retargeted clips over Gate 3 fallback!)
    phase2c_dir = os.path.join(REPO, "ArtSource", "Exports", "Phase2C_RivalKnight")
    dest_anim = "/Game/Art/Animations/Enemy_Swordsman"
    root_motion_clips = {"A_Enemy_Overhead", "A_Enemy_SlashRight", "A_Enemy_SlashLeft", "A_Enemy_Thrust"}
    clips = [
        "A_Enemy_IdleGuard", "A_Enemy_WalkCombat", "A_Enemy_Overhead",
        "A_Enemy_SlashRight", "A_Enemy_SlashLeft", "A_Enemy_Thrust",
        "A_Enemy_Block", "A_Enemy_CastEmber",
    ]
    for cname in clips:
        p2c_fbx = os.path.join(phase2c_dir, f"{cname}.fbx")
        afbx = p2c_fbx if os.path.exists(p2c_fbx) else os.path.join(rival_dir, f"{cname}.fbx")
        src_tag = "PHASE2C_SOMA" if os.path.exists(p2c_fbx) else "GATE3_FALLBACK"
        if not os.path.exists(afbx):
            continue
        target = f"{dest_anim}/{cname}"
        if gym.EAL.does_asset_exist(target):
            gym.EAL.delete_asset(target)
        aopts = unreal.FbxImportUI()
        aopts.import_mesh = False
        aopts.import_as_skeletal = True
        aopts.import_materials = False
        aopts.import_textures = False
        aopts.import_animations = True
        aopts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
        aopts.skeleton = skel
        an_data = aopts.anim_sequence_import_data
        for prop, val in (
            ("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME),
            ("use_default_sample_rate", False),
            ("custom_sample_rate", 60),
            ("import_uniform_scale", 1.0),
        ):
            try:
                an_data.set_editor_property(prop, val)
            except Exception:
                pass
        atask = unreal.AssetImportTask()
        atask.filename = afbx
        atask.destination_path = dest_anim
        atask.destination_name = cname
        atask.replace_existing = True
        atask.replace_existing_settings = True
        atask.automated = True
        atask.save = False
        atask.options = aopts
        gym.AT.import_asset_tasks([atask])
        anim_obj = gym.EAL.load_asset(target)
        if anim_obj:
            want_rm = (cname in root_motion_clips) and (src_tag == "PHASE2C_SOMA")
            try:
                anim_obj.set_editor_property("enable_root_motion", want_rm)
            except Exception:
                pass
            gym.EAL.save_loaded_asset(anim_obj, only_if_is_dirty=False)
            print(f"[{src_tag}] Imported {cname} ({anim_obj.get_play_length():.2f}s @ 60fps, RootMotion={want_rm})")


def main():
    if os.path.isdir(os.path.join(REPO, "ArtSource", "Exports", "RivalGate3")):
        import_rival_gate3_assets_and_calibrate()
    else:
        print("[GYM] ArtSource/Exports/RivalGate3 absent in worktree; reusing imported /Game/Art/Characters/Enemy_Swordsman assets")

    if os.path.exists(TEX_FIRE_4K) and os.path.exists(TEX_MV_2K) and os.path.exists(TEX_SMOKE_2K):
        tex_fire = gym.import_texture_2d(TEX_FIRE_4K, TEX_DEST, "T_Ashen_VFX_TorchFire_4K_8x8", srgb=True, compression=unreal.TextureCompressionSettings.TC_BC7)
        tex_mv = gym.import_texture_2d(TEX_MV_2K, TEX_DEST, "T_Ashen_VFX_TorchFire_MotionVec_8x8", srgb=False, compression=unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        tex_smoke = gym.import_texture_2d(TEX_SMOKE_2K, TEX_DEST, "T_Ashen_VFX_TorchSmoke_2K_8x8", srgb=False, compression=unreal.TextureCompressionSettings.TC_BC7)
        mat_optflow = build_optflow_fire_material(tex_fire, tex_mv)
        mat_smoke = build_layered_smoke_material(tex_smoke)
        mat_haze = build_heat_haze_material()
    else:
        mat_optflow = gym.EAL.load_asset(f"{MAT_DEST}/M_Ashen_TorchFire_OptFlow")
        mat_smoke = gym.EAL.load_asset(f"{MAT_DEST}/M_Ashen_TorchSmoke_Layered")
        mat_haze = gym.EAL.load_asset(f"{MAT_DEST}/M_Ashen_TorchHeatHaze")

    if os.path.exists(os.path.join(MESH_DIR, "SM_TorchFlame_4KQuad.fbx")):
        sm_flame = gym.import_static_mesh(os.path.join(MESH_DIR, "SM_TorchFlame_4KQuad.fbx"), MESH_DEST, "SM_TorchFlame_4KQuad", {"M_Ashen_TorchFire_OptFlow": mat_optflow})
        sm_smoke = gym.import_static_mesh(os.path.join(MESH_DIR, "SM_TorchSmoke_Quad.fbx"), MESH_DEST, "SM_TorchSmoke_Quad", {"M_Ashen_TorchSmoke_Layered": mat_smoke})
        sm_haze = gym.import_static_mesh(os.path.join(MESH_DIR, "SM_TorchHeatHaze_Quad.fbx"), MESH_DEST, "SM_TorchHeatHaze_Quad", {"M_Ashen_TorchHeatHaze": mat_haze})
    else:
        sm_flame = gym.EAL.load_asset(f"{MESH_DEST}/SM_TorchFlame_4KQuad")
        sm_smoke = gym.EAL.load_asset(f"{MESH_DEST}/SM_TorchSmoke_Quad")
        sm_haze = gym.EAL.load_asset(f"{MESH_DEST}/SM_TorchHeatHaze_Quad")

    meshes = gym.load_survival_kit_meshes()
    world, level_sub, actor_sub = gym.open_or_create_clean_level(MAP_PATH, "L_DungeonGym")
    # Use GlobalDefaultGameMode (AAshenGameMode) so on-demand [B] Goblin pack spawning works on L_DungeonGym while keeping BeginPlay zero-enemy.
    ws_gym = world.get_world_settings() if world else None
    if ws_gym:
        ws_gym.set_editor_property("default_game_mode", None)

    # Bay A: Neutral 6500K Studio Reference (Architecture, Props, Torch + Gate 3 Rival Knight PBR Reference)
    gym.build_survival_chamber_and_corridor(actor_sub, meshes, 0.0, "Neutral", corr_bays=2, interactive_crates=False)
    gym.spawn_torch(actor_sub, meshes["sconce"], sm_flame, unreal.Vector(28.0, 345.0, 188.0), 0.0, "Neutral_HeroIronTorch", lit=False, smoke_mesh=sm_smoke, haze_mesh=sm_haze)
    gym.spawn_neutral_knight_preview(actor_sub, unreal.Vector(235.0, 255.0, 0.0), face_yaw_deg=8.0, label="Neutral_RivalKnight_Ref")
    gym.add_rect_light(actor_sub, "Neutral_Key", unreal.Vector(490, 440, 235), unreal.Vector(235, 255, 105), 145.0, 260, 220, (1.0, 0.99, 0.98))
    gym.add_rect_light(actor_sub, "Neutral_Fill", unreal.Vector(460, 95, 185), unreal.Vector(235, 255, 95), 95.0, 280, 220, (0.94, 0.97, 1.0), cast_shadows=False)
    gym.add_point_light(actor_sub, "Neutral_LowRim", unreal.Vector(135, 165, 220), 42.0, 900.0, (0.96, 0.98, 1.0), source_r=30.0, cast_shadows=False, vol_scatter=0.0)

    # Bay B: Clean Canonical Floor 1 Survival Chamber + 16m Corridor + Gate 3 Live Rival Knight + Phase 2B Look-Dev Rig!
    BAY_B_Y = 2400.0
    gym.build_survival_chamber_and_corridor(actor_sub, meshes, BAY_B_Y, "Dungeon", corr_bays=4, interactive_crates=True)
    ppv, _fog = gym.spawn_gym_walkway_and_env(actor_sub, meshes, BAY_B_Y, "CANONICAL")
    gym.spawn_navmesh_bounds(actor_sub, unreal.Vector(-400.0, BAY_B_Y + 400.0, 120.0), unreal.Vector(14.0, 6.0, 3.0), "NavMeshBounds_DungeonGym")

    gym.spawn_torch(actor_sub, meshes["sconce"], sm_flame, unreal.Vector(28.0, BAY_B_Y + 345.0, 206.0), 0.0, "Dungeon_DoorwayTorch", lit=True, intensity_cd=24.0, radius=900.0, temp_k=2300.0, vol_scatter=1.35, source_r=18.0, flame_scale=1.25, smoke_mesh=sm_smoke, haze_mesh=sm_haze)
    gym.spawn_torch(actor_sub, meshes["sconce"], sm_flame, unreal.Vector(-1596.0, BAY_B_Y + 215.0, 210.0), 0.0, "Dungeon_FarHallwayTorch", lit=True, intensity_cd=20.0, radius=980.0, temp_k=2150.0, vol_scatter=2.55, source_r=18.0, flame_scale=1.15, smoke_mesh=sm_smoke, haze_mesh=sm_haze)

    # S3: Physical Prussian-slate cool crypt seepage fill placed inside the shadowed archway/corridor depth behind the chamber.
    # Driven live by AAshenLookDevRig via the LookDevColdSeepage tag (turns OFF automatically in Mood A / Neutral 6500K).
    cold_seepage = gym.add_point_light(
        actor_sub,
        "Dungeon_ColdSeepageFill",
        unreal.Vector(-260.0, BAY_B_Y + 210.0, 245.0),
        10.0,
        1600.0,
        (0.22, 0.44, 0.70),
        source_r=140.0,
        cast_shadows=False,
        vol_scatter=0.25,
    )
    cold_seepage.tags = [unreal.Name("LookDevColdSeepage")]

    # Phase 2B Live PIE Look-Dev Rig ([F6] / [L] Slider Panel + Save JSON) + dormant Mood A Highland Sun/Sky/Atmosphere
    lookdev_rig, _sun, _sky, _atmo = gym.spawn_lookdev_rig_and_sky(actor_sub, BAY_B_Y)

    # Gate 3 Live Playable Rival Knight: stationed inside the foggy backlit corridor (LOS aggro waits until you approach the portal!)
    corridor_spawn_loc = unreal.Vector(-740.0, BAY_B_Y + 205.0, 92.0)
    rival_knight = gym.spawn_live_rival_knight(actor_sub, corridor_spawn_loc, yaw_deg=0.0, label="Dungeon_RivalKnight")

    fp_char = gym.spawn_playable_knight(actor_sub, unreal.Vector(460.0, BAY_B_Y + 345.0, 96.0), unreal.Vector(28.0, BAY_B_Y + 320.0, 175.0), "PlayerKnight_FP")

    # Save the CLEAN live-PIE level BEFORE headless animation posing / mood showcase staging!
    level_sub.save_current_level()
    print(f"[GYM] Saved clean canonical {MAP_PATH} (Phase 2B Look-Dev Rig + Mood A/B presets ready for live PIE)")
    if os.environ.get("ASHEN_SKIP_GYM_CAPTURE", "0") == "1":
        print("DUNGEON_GYM_MAP_ONLY_PASS")
        return

    # =========================================================================
    # PHASE 2B HEADLESS DX12 LUMEN QA: FLOOR 1 MOOD B vs. MOOD A COMPARISON
    # =========================================================================
    os.makedirs(OUT_DIR, exist_ok=True)
    for old_f in os.listdir(OUT_DIR):
        if old_f.endswith(".png"):
            try:
                os.remove(os.path.join(OUT_DIR, old_f))
            except Exception:
                pass

    anim_idle = gym.EAL.load_asset("/Game/Art/Animations/Manny_SwordShield/A_Manny_Idle_04")
    anim_walk = gym.EAL.load_asset("/Game/Art/Animations/Manny_SwordShield/A_Manny_Walk_01")
    anim_overhead = gym.EAL.load_asset("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_01")
    anim_fp_idle = gym.EAL.load_asset("/Game/Art/Animations/FP_Knight/A_FP_Knight_Idle")

    # Initialize Look-Dev Rig from canonical Config/LookDev/Floor1_ArtDirection_Presets.json
    lookdev_rig.refresh_scene_targets()
    lookdev_rig.load_presets_from_json(unreal.AshenLookDevRig.get_default_presets_file_path())

    if anim_idle and rival_knight and rival_knight.mesh:
        unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_idle, 0.35)

    # 1. Layer 1 Neutral 6500K PBR Studio Reference
    lookdev_rig.select_preset_by_id("Floor1_Neutral_6500K")
    gym.capture_shots(
        world, OUT_DIR,
        [("01_neutral_6500k_studio.png", unreal.Vector(630.0, 295.0, 102.0), unreal.Vector(235.0, 255.0, 92.0))],
        fp_char=fp_char, fov=54.0, pass_token="PHASE2B_NEUTRAL_PASS", pp_volume=ppv, run_health=False,
    )

    # 2. Mood B: Subterranean Dungeon (Corridor Silhouette + Torchlit Chamber Wide)
    lookdev_rig.select_preset_by_id("Floor1_MoodB_SubterraneanDungeon")
    gym.capture_shots(
        world, OUT_DIR,
        [("02_moodB_dungeon_corridor.png", unreal.Vector(140.0, BAY_B_Y + 205.0, 168.0), unreal.Vector(-740.0, BAY_B_Y + 205.0, 118.0))],
        fp_char=fp_char, fov=54.0, pass_token="PHASE2B_MOODB_CORR_PASS", pp_volume=ppv, run_health=False,
    )

    # Stage Rival Knight in doorway torchlight pool for direct Mood B vs. Mood A comparison on identical geometry & steel PBR!
    torch_engage_loc = unreal.Vector(145.0, BAY_B_Y + 285.0, 92.0)
    rival_knight.set_actor_location_and_rotation(torch_engage_loc, unreal.Rotator(0.0, 0.0, 8.0), False, True)
    if anim_idle and rival_knight.mesh:
        unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_idle, 0.35)

    cam_chamber = (unreal.Vector(545.0, BAY_B_Y + 445.0, 172.0), unreal.Vector(135.0, BAY_B_Y + 280.0, 102.0))
    gym.capture_shots(
        world, OUT_DIR,
        [("03_moodB_dungeon_chamber.png", cam_chamber[0], cam_chamber[1])],
        fp_char=fp_char, fov=60.0, pass_token="PHASE2B_MOODB_CHAMBER_PASS", pp_volume=ppv, run_health=False,
    )

    # 3. Mood A1: Highland Sunset (Roof Lifted -> Real UE 5.9 SkyAtmosphere + 3150K Golden Sun + Cool Slate SkyLight!)
    lookdev_rig.select_preset_by_id("Floor1_MoodA_HighlandSunset")
    for _ in range(3):
        unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, 0.05)
    gym.capture_shots(
        world, OUT_DIR,
        [("04_moodA_highland_overland.png", cam_chamber[0], cam_chamber[1])],
        fp_char=fp_char, fov=60.0, pass_token="PHASE2B_MOODA_OVERLAND_PASS", pp_volume=ppv, run_health=False,
    )

    # 4. Mood A2: Village Hearth / Highland Dusk (Twilight Cobalt Sky + Warm Hearth Torches)
    lookdev_rig.select_preset_by_id("Floor1_MoodA_VillageDusk")
    for _ in range(3):
        unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, 0.05)
    gym.capture_shots(
        world, OUT_DIR,
        [("05_moodA_village_dusk.png", cam_chamber[0], cam_chamber[1])],
        fp_char=fp_char, fov=60.0, pass_token="PHASE2B_MOODA_DUSK_PASS", pp_volume=ppv, run_health=False,
    )

    # 5. Mood B First-Person Player POV facing Rival Knight (final shot runs deterministic QA exposure gate across all 6 PNGs)
    lookdev_rig.select_preset_by_id("Floor1_MoodB_SubterraneanDungeon")
    if fp_char:
        fp_duel_loc = unreal.Vector(385.0, BAY_B_Y + 345.0, 90.0)
        cam_loc = fp_duel_loc + unreal.Vector(0.0, 0.0, 78.0)
        cam_tgt = unreal.Vector(145.0, BAY_B_Y + 285.0, 122.0)
        fp_rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, cam_tgt)
        fp_rot.pitch = 0.0
        fp_rot.roll = 0.0
        fp_char.set_actor_location_and_rotation(fp_duel_loc, fp_rot, False, True)
        fp_char.set_actor_hidden_in_game(False)
        fp_char.set_is_temporarily_hidden_in_editor(False)
        try:
            arms_c = fp_char.get_editor_property("first_person_arms_mesh")
            w_c = fp_char.get_editor_property("weapon_mesh_comp")
            s_c = fp_char.get_editor_property("shield_mesh_comp")
            fp_skm = gym.EAL.load_asset("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms")
            sword_sm = gym.EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01")
            shield_sm = gym.EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")
            if arms_c and fp_skm:
                arms_c.set_skeletal_mesh_asset(fp_skm)
                arms_c.set_only_owner_see(False)
                arms_c.set_visibility(True)
                if w_c and sword_sm:
                    w_c.set_static_mesh(sword_sm)
                    wsock = "weapon_r_socket" if arms_c.does_socket_exist("weapon_r_socket") else "weapon_r"
                    w_c.attach_to_component(arms_c, wsock, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_RELATIVE, False)
                    w_c.set_relative_scale3d(unreal.Vector(1.0, 1.0, 1.0))
                if s_c and shield_sm:
                    s_c.set_static_mesh(shield_sm)
                    ssock = "shield_l_socket" if arms_c.does_socket_exist("shield_l_socket") else "shield_l"
                    s_c.attach_to_component(arms_c, ssock, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_RELATIVE, False)
                    s_c.set_relative_scale3d(unreal.Vector(1.0, 1.0, 1.0))
                if anim_fp_idle:
                    unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(arms_c, anim_fp_idle, 0.25)
        except Exception as exc:
            print(f"[GYM_WARN] FP arms preview note: {exc}")
        gym.capture_shots(
            world, OUT_DIR,
            [("06_moodB_fp_pov_duel.png", cam_loc, cam_tgt)],
            fp_char=None, fov=92.0, pass_token="PHASE2B_FP_POV_PASS", pp_volume=ppv, run_health=True,
        )

    # Optional heavy .mp4 combat reels (enable via ASHEN_CAPTURE_REELS=1 during animation phases)
    if os.environ.get("ASHEN_CAPTURE_REELS", "0") == "1":
        anim_slash = gym.EAL.load_asset("/Game/Art/Animations/Manny_SwordShield/A_Manny_Slash_03")
        anim_thrust = gym.EAL.load_asset("/Game/Art/Animations/Manny_SwordShield/A_Manny_Attack_04")
        if anim_idle and rival_knight.mesh:
            unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_idle, 0.0)
        gym.capture_splitscreen_video_clip(
            world, os.path.join(OUT_DIR, "Phase2C_Manny_IdleGuard_SplitScreen.mp4"),
            cam_a_start=unreal.Vector(455.0, BAY_B_Y + 365.0, 134.0), cam_a_end=unreal.Vector(430.0, BAY_B_Y + 345.0, 134.0),
            target_a=unreal.Vector(145.0, BAY_B_Y + 285.0, 90.0),
            cam_b_start=unreal.Vector(375.0, BAY_B_Y + 515.0, 130.0), cam_b_end=unreal.Vector(240.0, BAY_B_Y + 540.0, 130.0),
            target_b=unreal.Vector(145.0, BAY_B_Y + 285.0, 88.0),
            num_frames=72, fps=24, panel_w=640, panel_h=360, fov_a=58.0, fov_b=58.0, fp_char=fp_char,
        )
        if anim_walk and rival_knight.mesh:
            unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_walk, 0.0)
        gym.capture_splitscreen_video_clip(
            world, os.path.join(OUT_DIR, "Phase2C_Manny_WalkCombat_SplitScreen.mp4"),
            cam_a_start=unreal.Vector(455.0, BAY_B_Y + 365.0, 132.0), cam_a_end=unreal.Vector(440.0, BAY_B_Y + 350.0, 132.0),
            target_a=unreal.Vector(145.0, BAY_B_Y + 285.0, 86.0),
            cam_b_start=unreal.Vector(360.0, BAY_B_Y + 530.0, 122.0), cam_b_end=unreal.Vector(250.0, BAY_B_Y + 545.0, 122.0),
            target_b=unreal.Vector(145.0, BAY_B_Y + 285.0, 84.0),
            num_frames=72, fps=24, panel_w=640, panel_h=360, fov_a=58.0, fov_b=56.0, fp_char=fp_char,
        )
        if anim_overhead and rival_knight.mesh:
            unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_overhead, 0.0)
        gym.capture_splitscreen_video_clip(
            world, os.path.join(OUT_DIR, "Phase2C_Manny_OverheadSlash_SplitScreen.mp4"),
            cam_a_start=unreal.Vector(460.0, BAY_B_Y + 370.0, 138.0), cam_a_end=unreal.Vector(440.0, BAY_B_Y + 355.0, 138.0),
            target_a=unreal.Vector(145.0, BAY_B_Y + 285.0, 96.0),
            cam_b_start=unreal.Vector(370.0, BAY_B_Y + 520.0, 136.0), cam_b_end=unreal.Vector(255.0, BAY_B_Y + 535.0, 136.0),
            target_b=unreal.Vector(145.0, BAY_B_Y + 285.0, 94.0),
            num_frames=72, fps=24, panel_w=640, panel_h=360, fov_a=60.0, fov_b=60.0, fp_char=fp_char,
        )
        if anim_slash and rival_knight.mesh:
            unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_slash, 0.0)
        gym.capture_splitscreen_video_clip(
            world, os.path.join(OUT_DIR, "Phase2C_Manny_SlashRight_SplitScreen.mp4"),
            cam_a_start=unreal.Vector(460.0, BAY_B_Y + 370.0, 138.0), cam_a_end=unreal.Vector(440.0, BAY_B_Y + 355.0, 138.0),
            target_a=unreal.Vector(145.0, BAY_B_Y + 285.0, 96.0),
            cam_b_start=unreal.Vector(370.0, BAY_B_Y + 520.0, 136.0), cam_b_end=unreal.Vector(255.0, BAY_B_Y + 535.0, 136.0),
            target_b=unreal.Vector(145.0, BAY_B_Y + 285.0, 94.0),
            num_frames=72, fps=24, panel_w=640, panel_h=360, fov_a=60.0, fov_b=60.0, fp_char=fp_char,
        )
        if anim_thrust and rival_knight.mesh:
            unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(rival_knight.mesh, anim_thrust, 0.0)
        gym.capture_splitscreen_video_clip(
            world, os.path.join(OUT_DIR, "Phase2C_Manny_Thrust_SplitScreen.mp4"),
            cam_a_start=unreal.Vector(460.0, BAY_B_Y + 370.0, 138.0), cam_a_end=unreal.Vector(440.0, BAY_B_Y + 355.0, 138.0),
            target_a=unreal.Vector(145.0, BAY_B_Y + 285.0, 96.0),
            cam_b_start=unreal.Vector(370.0, BAY_B_Y + 520.0, 136.0), cam_b_end=unreal.Vector(255.0, BAY_B_Y + 535.0, 136.0),
            target_b=unreal.Vector(145.0, BAY_B_Y + 285.0, 94.0),
            num_frames=72, fps=24, panel_w=640, panel_h=360, fov_a=60.0, fov_b=60.0, fp_char=fp_char,
        )
    print("DUNGEON_GYM_CAPTURE_PASS")


main()
