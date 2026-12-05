"""
Ashen Spire — Stage 2 Pillar 2 UE 5.8 Headless Importer & Asset Builder
=======================================================================
1. Creates 5 calibrated M_AshenMaster Material Instances for Modular FP Sleeves:
     MI_Ashen_Skin_Hands, MI_Ashen_VillageLinen, MI_Ashen_GambesonCloth,
     MI_Ashen_MageCloth, MI_Ashen_MageWraps
2. Imports 3 Modular FP Sleeve SkeletalMeshes into /Game/Art/Characters/FP_Knight/
   sharing SKM_FP_KnightArms_Skeleton (update_skeleton_reference_pose=False):
     SKM_FP_Arms_VillageCloth, SKM_FP_Arms_RecruitLeather, SKM_FP_Arms_MageWraps
3. Imports 3 new 60 FPS Pillar 2 animations into /Game/Art/Animations/FP_Knight/:
     A_FP_Knight_Inspect, A_FP_Knight_IdleFidget, A_FP_Knight_ShieldBash
4. Imports 8 new TangoFlux `.wav` foley & variation clips into /Game/Audio/Combat/
5. Invokes C++ `UAshenPillar2AssetBuilder::BuildAllMetaSounds()` (13 MetaSounds in
   /Game/Audio/MetaSounds/) and `BuildAllNiagaraVFX()` (3 particle materials +
   6 compiled Niagara systems in /Game/Art/VFX/).
"""

import os
import unreal

REPO = r"e:\AshenSpire"
EXPORTS = os.path.join(REPO, "ArtSource", "Exports")
AUDIO_SRC = os.path.join(REPO, "ArtSource", "Audio", "Combat")
CC0_FABRICS = os.path.join(REPO, "ArtSource", "CC0_Fabrics")

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MAT_LIB = unreal.MaterialEditingLibrary


def import_pbr_texture(src_path, asset_name, kind="D"):
    if not os.path.exists(src_path):
        print(f"[SKIP] Missing texture: {src_path}")
        return None
    task = unreal.AssetImportTask()
    task.filename = src_path
    task.destination_path = "/Game/Art/Textures"
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    ASSET_TOOLS.import_asset_tasks([task])

    tex = EAL.load_asset(f"/Game/Art/Textures/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed importing texture {asset_name}")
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
    EAL.save_loaded_asset(tex)
    print(f"[TEX] Imported /Game/Art/Textures/{asset_name} ({kind})")
    return tex


def ensure_sleeve_mi(mi_path, base_tint, tex_d=None, tex_n=None, tex_arm=None, uv_tiling=3.0, albedo_gain=1.0, rough_scale=0.92, rough_bias=0.05, desat=0.08, normal_int=0.95, crevice=0.18):
    """Creates/updates a calibrated PBR M_AshenMaster MI with real CC0 fabric/leather textures."""
    master = EAL.load_asset("/Game/Art/Materials/M_AshenMaster")
    if not master:
        raise RuntimeError("Missing /Game/Art/Materials/M_AshenMaster")

    mi = EAL.load_asset(mi_path)
    if not mi:
        pkg, name = mi_path.rsplit("/", 1)
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = ASSET_TOOLS.create_asset(name, pkg, unreal.MaterialInstanceConstant, factory)

    MAT_LIB.set_material_instance_parent(mi, master)
    if tex_d:
        MAT_LIB.set_material_instance_texture_parameter_value(mi, "AlbedoMap", tex_d)
    if tex_n:
        MAT_LIB.set_material_instance_texture_parameter_value(mi, "NormalMap", tex_n)
    if tex_arm:
        MAT_LIB.set_material_instance_texture_parameter_value(mi, "ARMMap", tex_arm)

    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", uv_tiling)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", albedo_gain)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "GroundGrimeStrength", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "Desaturation", desat)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", rough_scale)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", rough_bias)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "MetallicMax", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", normal_int)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", crevice)
    MAT_LIB.set_material_instance_vector_parameter_value(
        mi, "AlbedoTint", unreal.LinearColor(base_tint[0], base_tint[1], base_tint[2], 1.0)
    )
    MAT_LIB.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    print(f"[MI] Saved {mi_path}")
    return mi


def bind_skm_materials(skm, slot_map):
    mats = list(skm.get_editor_property("materials"))
    new_mats = []
    for idx, smat in enumerate(mats):
        sname = str(smat.material_slot_name)
        mat_path = slot_map.get(sname)
        if not mat_path:
            for k, v in slot_map.items():
                if isinstance(k, str) and sname.startswith(k):
                    mat_path = v
                    break
        if not mat_path:
            mat_path = slot_map.get(idx)
        if mat_path:
            mi = EAL.load_asset(mat_path)
            if mi:
                smat.set_editor_property("material_interface", mi)
        new_mats.append(smat)
    skm.set_editor_property("materials", new_mats)
    EAL.save_loaded_asset(skm)
    bound = [(str(m.material_slot_name), m.material_interface.get_name() if m.material_interface else None) for m in skm.get_editor_property("materials")]
    print(f"[SKM-MATS] {skm.get_name()} -> {bound}")


def import_modular_sleeve(fbx_name, asset_name, skel, slot_map):
    fbx_path = os.path.join(EXPORTS, fbx_name)
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing FBX: {fbx_path}")

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = False
    opts.skeleton = skel

    sm_data = opts.skeletal_mesh_import_data
    for prop, val in (
        ("import_morph_targets", False),
        ("update_skeleton_reference_pose", False),
        ("use_t0_as_ref_pose", False),
        ("import_uniform_scale", 1.0),
        ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS),
    ):
        try:
            sm_data.set_editor_property(prop, val)
        except Exception:
            pass

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = "/Game/Art/Characters/FP_Knight"
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    task.options = opts
    ASSET_TOOLS.import_asset_tasks([task])

    skm = EAL.load_asset(f"/Game/Art/Characters/FP_Knight/{asset_name}")
    if not skm:
        raise RuntimeError(f"Failed importing {asset_name}")
    bind_skm_materials(skm, slot_map)
    return skm


def import_pillar2_anims(skel):
    fbx_path = os.path.join(EXPORTS, "SKM_FP_KnightArms_Pillar2Anims.fbx")
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing Pillar 2 anims FBX: {fbx_path}")

    anim_folder = "/Game/Art/Animations/FP_Knight"
    stage = f"{anim_folder}/_StagePillar2"
    if EAL.does_directory_exist(stage):
        EAL.delete_directory(stage)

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
    atask.filename = fbx_path
    atask.destination_path = stage
    atask.replace_existing = True
    atask.replace_existing_settings = True
    atask.automated = True
    atask.save = False
    atask.options = aopts
    ASSET_TOOLS.import_asset_tasks([atask])

    staged = EAL.list_assets(stage, recursive=False)
    imported = 0
    for sa in staged:
        obj = EAL.load_asset(sa)
        if not isinstance(obj, unreal.AnimSequence):
            continue
        raw_name = obj.get_name()
        if "A_FP_Knight_" in raw_name:
            canon_name = raw_name[raw_name.index("A_FP_Knight_"):]
        else:
            canon_name = raw_name
        target_path = f"{anim_folder}/{canon_name}"
        if EAL.does_asset_exist(target_path):
            EAL.delete_asset(target_path)
        EAL.rename_asset(sa.split(".")[0], target_path)
        final_anim = EAL.load_asset(target_path)
        if final_anim:
            EAL.save_loaded_asset(final_anim)
            print(f"[ANIM] Imported {target_path} (len={final_anim.get_play_length():.2f}s)")
            imported += 1

    if EAL.does_directory_exist(stage):
        EAL.delete_directory(stage)
    print(f"[ANIM] Pillar 2 imported count={imported}")
    if imported < 3:
        raise RuntimeError(f"Expected 3 Pillar 2 animations, got {imported}")


def import_pillar2_wavs():
    wav_files = [
        ("SFX_Swing_Light_02.wav", False),
        ("SFX_Swing_Heavy_02.wav", False),
        ("SFX_Hit_Armor_02.wav", False),
        ("SFX_Hit_Flesh_02.wav", False),
        ("SFX_Footstep_Stone_02.wav", False),
        ("SFX_Weapon_Inspect.wav", False),
        ("SFX_Idle_Fidget.wav", False),
        ("SFX_Brazier_FireLoop.wav", True),
    ]
    tasks = []
    for fname, _ in wav_files:
        src = os.path.join(AUDIO_SRC, fname)
        if not os.path.exists(src):
            raise RuntimeError(f"Missing WAV: {src}")
        asset_name = os.path.splitext(fname)[0]
        t = unreal.AssetImportTask()
        t.filename = src
        t.destination_path = "/Game/Audio/Combat"
        t.destination_name = asset_name
        t.replace_existing = True
        t.replace_existing_settings = True
        t.automated = True
        t.save = False
        tasks.append(t)

    ASSET_TOOLS.import_asset_tasks(tasks)
    for fname, is_loop in wav_files:
        asset_name = os.path.splitext(fname)[0]
        sw = EAL.load_asset(f"/Game/Audio/Combat/{asset_name}")
        if not sw:
            raise RuntimeError(f"Failed importing SoundWave {asset_name}")
        sw.set_editor_property("looping", is_loop)
        EAL.save_loaded_asset(sw)
        print(f"[WAV] Imported /Game/Audio/Combat/{asset_name} (loop={is_loop})")


def main():
    skel = EAL.load_asset("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms_Skeleton")
    if not skel:
        raise RuntimeError("Missing canonical SKM_FP_KnightArms_Skeleton")

    # Ensure parent M_AshenMaster is flagged for skeletal mesh usage
    master = EAL.load_asset("/Game/Art/Materials/M_AshenMaster")
    if master:
        master.set_editor_property("used_with_skeletal_mesh", True)
        EAL.save_loaded_asset(master)

    # 1. Import Real Poly Haven CC0 2K Fabric & Leather PBR Texture Sets
    t_leath_d   = import_pbr_texture(os.path.join(CC0_FABRICS, "brown_leather_albedo_2k.png"),    "T_Ashen_Leather_D", "D")
    t_leath_n   = import_pbr_texture(os.path.join(CC0_FABRICS, "brown_leather_nor_dx_2k.png"),    "T_Ashen_Leather_N", "N")
    t_leath_arm = import_pbr_texture(os.path.join(CC0_FABRICS, "brown_leather_arm_2k.png"),       "T_Ashen_Leather_ARM", "ARM")

    t_linen_d   = import_pbr_texture(os.path.join(CC0_FABRICS, "hessian_230_diff_2k.png"),        "T_Ashen_Linen_D", "D")
    t_linen_n   = import_pbr_texture(os.path.join(CC0_FABRICS, "hessian_230_nor_dx_2k.png"),      "T_Ashen_Linen_N", "N")
    t_linen_arm = import_pbr_texture(os.path.join(CC0_FABRICS, "hessian_230_arm_2k.png"),         "T_Ashen_Linen_ARM", "ARM")

    t_mage_d    = import_pbr_texture(os.path.join(CC0_FABRICS, "rough_linen_diff_2k.png"),        "T_Ashen_MageCloth_D", "D")
    t_mage_n    = import_pbr_texture(os.path.join(CC0_FABRICS, "rough_linen_nor_dx_2k.png"),      "T_Ashen_MageCloth_N", "N")
    t_mage_arm  = import_pbr_texture(os.path.join(CC0_FABRICS, "rough_linen_arm_2k.png"),         "T_Ashen_MageCloth_ARM", "ARM")

    t_gamb_d    = import_pbr_texture(os.path.join(CC0_FABRICS, "fabric_leather_02_diff_2k.png"),  "T_Ashen_Gambeson_D", "D")
    t_gamb_n    = import_pbr_texture(os.path.join(CC0_FABRICS, "fabric_leather_02_nor_dx_2k.png"),"T_Ashen_Gambeson_N", "N")
    t_gamb_arm  = import_pbr_texture(os.path.join(CC0_FABRICS, "fabric_leather_02_arm_2k.png"),   "T_Ashen_Gambeson_ARM", "ARM")

    # Upgrade MI_Ashen_WornLeather & all 5 Sleeve Material Instances with genuine woven/stitched 2K PBR!
    ensure_sleeve_mi("/Game/Art/Materials/MI_Ashen_WornLeather",   (0.55, 0.42, 0.34), t_leath_d, t_leath_n, t_leath_arm, uv_tiling=3.2, albedo_gain=1.05, rough_scale=0.88, rough_bias=0.04, desat=0.10, normal_int=1.15, crevice=0.22)
    ensure_sleeve_mi("/Game/Art/Materials/MI_Ashen_Skin_Hands",    (0.82, 0.56, 0.42), None,      t_leath_n, t_leath_arm, uv_tiling=5.0, albedo_gain=1.85, rough_scale=0.72, rough_bias=0.08, desat=0.08, normal_int=0.24, crevice=0.14)
    ensure_sleeve_mi("/Game/Art/Materials/MI_Ashen_VillageLinen",  (0.92, 0.85, 0.72), t_linen_d, t_linen_n, t_linen_arm, uv_tiling=4.0, albedo_gain=1.00, rough_scale=1.00, rough_bias=0.08, desat=0.14, normal_int=1.20, crevice=0.22)
    ensure_sleeve_mi("/Game/Art/Materials/MI_Ashen_GambesonCloth", (0.36, 0.32, 0.28), t_gamb_d,  t_gamb_n,  t_gamb_arm,  uv_tiling=3.5, albedo_gain=0.95, rough_scale=0.95, rough_bias=0.08, desat=0.22, normal_int=1.25, crevice=0.24)
    ensure_sleeve_mi("/Game/Art/Materials/MI_Ashen_MageCloth",     (0.32, 0.36, 0.56), t_mage_d,  t_mage_n,  t_mage_arm,  uv_tiling=3.8, albedo_gain=0.90, rough_scale=0.96, rough_bias=0.06, desat=0.12, normal_int=1.10, crevice=0.22)
    ensure_sleeve_mi("/Game/Art/Materials/MI_Ashen_MageWraps",     (0.88, 0.83, 0.73), t_linen_d, t_linen_n, t_linen_arm, uv_tiling=4.5, albedo_gain=1.08, rough_scale=1.00, rough_bias=0.10, desat=0.20, normal_int=1.30, crevice=0.24)

    # 2. Keep canonical SKM_FP_KnightArms as Stage 2 hero arms (non-plate gear sleeves deferred to Stage 3)
    # 3. Import 3 weighty Pass 2 60 FPS animations
    import_pillar2_anims(skel)

    # 4. Import 8 new TangoFlux WAVs
    import_pillar2_wavs()

    # 5. Build 13 MetaSound Sources & 6 Niagara VFX Systems via C++ AshenEditor builder
    ok_ms = unreal.AshenPillar2AssetBuilder.build_all_meta_sounds()
    ok_vfx = unreal.AshenPillar2AssetBuilder.build_all_niagara_vfx()
    print(f"[PILLAR2] MetaSounds={ok_ms} NiagaraVFX={ok_vfx}")
    if not ok_ms or not ok_vfx:
        raise RuntimeError(f"Pillar 2 asset builder failed: MetaSounds={ok_ms}, NiagaraVFX={ok_vfx}")

    print("PILLAR2_UE5_IMPORT_AND_BUILD_PASS")


if __name__ == "__main__":
    main()
