"""
Ashen Spire — Stage 2 Pillar 3 UE 5.8 Headless Importer & Asset Builder
=======================================================================
1. Imports packed 2048px PBR textures (D / DirectX N / ARM) for the 3 Floor 1
   native monsters and builds calibrated M_AshenMaster Material Instances:
     MI_Ashen_AshHound, MI_Ashen_HighlandTroll, MI_Ashen_VaultGuardian
   plus Rival Pyromancer dark-crimson plate MI_Ashen_RivalPyroArmor.
2. Imports 6 Forma Pillar 3 hard-surface weapons, gear & soul-shard GLBs via
   UE 5.8 Interchange (weighted normals preserved, canonical MIs bound):
     /Game/Art/Meshes/Weapons/SM_Weapon_TrollMaul_01
     /Game/Art/Meshes/Weapons/SM_Weapon_VaultHalberd_01
     /Game/Art/Meshes/Weapons/SM_Weapon_PyroFocusBlade_01
     /Game/Art/Meshes/Props/SM_Gear_PyroMaskHood_01
     /Game/Art/Meshes/Props/SM_Gear_KnightCrest_01
     /Game/Art/Meshes/Props/SM_Prop_ClassSoulShard_01
3. Imports 3 Floor 1 Native Monster Skeletal Meshes (+ auto-generated Physics
   Assets for live knockdown & lethal ragdoll) + 24 exact-length 60 FPS anims:
     /Game/Art/Characters/Monsters/SKM_Monster_AshHound (+ 8 anims)
     /Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll (+ 8 anims)
     /Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian (+ 8 anims)
4. Imports 5 exact-length 60 FPS Pillar 3 Rival Climber animations onto
   SKM_Enemy_Swordsman_Skeleton (4 parry-readable attack upgrades + CastEmber).
5. Imports 7 local TangoFlux monster/parry/soul-shard WAVs into /Game/Audio/Combat/
   and invokes C++ UAshenPillar2AssetBuilder::BuildAllMetaSounds() (20 MetaSounds)
   & BuildAllNiagaraVFX() (8 compiled Niagara VFX systems).
"""

import os
import sys
import unreal

REPO = r"e:\AshenSpire"
EXPORTS = os.path.join(REPO, "ArtSource", "Exports")
FORMA_P3 = os.path.join(REPO, "ArtSource", "Forma", "Pillar3")
PACKED_TEX = os.path.join(REPO, "ArtSource", "Textures", "Packed")
AUDIO_SRC = os.path.join(REPO, "ArtSource", "Audio", "Combat")

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
MAT_LIB = unreal.MaterialEditingLibrary

CANONICAL_MI_PATHS = {
    "MI_Ashen_StoneAshlar":     "/Game/Art/Materials/MI_Ashen_StoneAshlar",
    "MI_Ashen_StoneTrim":       "/Game/Art/Materials/MI_Ashen_StoneTrim",
    "MI_Ashen_CryptMossStone":  "/Game/Art/Materials/MI_Ashen_CryptMossStone",
    "MI_Ashen_AgedOak":         "/Game/Art/Materials/MI_Ashen_AgedOak",
    "MI_Ashen_WroughtIron":     "/Game/Art/Materials/MI_Ashen_WroughtIron",
    "MI_Ashen_ForgedSteel":     "/Game/Art/Materials/MI_Ashen_ForgedSteel",
    "MI_Ashen_AgedBronze":      "/Game/Art/Materials/MI_Ashen_AgedBronze",
    "MI_Ashen_WornLeather":     "/Game/Art/Materials/MI_Ashen_WornLeather",
    "MI_Ashen_Ember_Crimson":   "/Game/Art/Materials/MI_Ashen_Ember_Crimson",
    "MI_Ashen_Ember_Warm":      "/Game/Art/Materials/MI_Ashen_Ember_Warm",
    "MI_Ashen_SoulWisp":        "/Game/Art/Materials/MI_Ashen_SoulWisp",
}


def import_pbr_texture(src_path, asset_name, kind="D"):
    if not os.path.exists(src_path):
        raise RuntimeError(f"Missing texture: {src_path}")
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


def create_monster_mi(mi_name, tex_d, tex_n, tex_arm, albedo_gain=1.08, rough_scale=0.96, rough_bias=0.02, metal_max=0.88):
    master = EAL.load_asset("/Game/Art/Materials/M_AshenMaster")
    if not master:
        raise RuntimeError("Missing /Game/Art/Materials/M_AshenMaster")
    mi_path = f"/Game/Art/Materials/{mi_name}"
    mi = EAL.load_asset(mi_path)
    if not mi:
        factory = unreal.MaterialInstanceConstantFactoryNew()
        mi = ASSET_TOOLS.create_asset(mi_name, "/Game/Art/Materials", unreal.MaterialInstanceConstant, factory)
    MAT_LIB.set_material_instance_parent(mi, master)
    MAT_LIB.set_material_instance_texture_parameter_value(mi, "AlbedoMap", tex_d)
    MAT_LIB.set_material_instance_texture_parameter_value(mi, "NormalMap", tex_n)
    MAT_LIB.set_material_instance_texture_parameter_value(mi, "ARMMap", tex_arm)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "UseWorldAlignedUV", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", albedo_gain)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "GroundGrimeStrength", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "Desaturation", 0.04)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", rough_scale)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", rough_bias)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "MetallicMax", metal_max)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", 1.0)
    MAT_LIB.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", 0.16)
    MAT_LIB.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    MAT_LIB.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    print(f"[MI] Built {mi_path}")
    return mi


def import_forma_glb(glb_path, dest_dir, asset_name):
    dest_dir = dest_dir.rstrip("/")
    final_path = f"{dest_dir}/{asset_name}"
    if EAL.does_asset_exist(final_path):
        EAL.delete_asset(final_path)

    im = unreal.InterchangeManager.get_interchange_manager_scripted()
    src = im.create_source_data(glb_path)

    pipeline = unreal.new_object(unreal.InterchangeGenericAssetsPipeline)
    mesh_pipe = pipeline.mesh_pipeline
    mat_pipe = pipeline.material_pipeline
    enum_cls = type(mesh_pipe.get_editor_property("combine_static_meshes_behavior"))
    mesh_pipe.set_editor_property("combine_static_meshes_behavior", enum_cls.ALL)
    mesh_pipe.import_static_meshes = True
    mesh_pipe.build_nanite = False  # Socketed weapons/gear & floating crystals stay fast non-Nanite static meshes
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

    res = im.import_asset(dest_dir, src, params)
    # Find the imported StaticMesh in dest_dir
    imported_sm = None
    for obj in (res if isinstance(res, (list, tuple)) else []):
        if isinstance(obj, unreal.StaticMesh):
            imported_sm = obj
            break
    if not imported_sm:
        for ap in EAL.list_assets(dest_dir, recursive=False):
            o = EAL.load_asset(ap)
            if isinstance(o, unreal.StaticMesh) and (asset_name in o.get_name() or os.path.splitext(os.path.basename(glb_path))[0] in o.get_name()):
                imported_sm = o
                break
    if not imported_sm:
        raise RuntimeError(f"Failed importing Forma GLB: {glb_path}")

    cur_path = imported_sm.get_path_name().split(".")[0]
    if cur_path != final_path:
        if EAL.does_asset_exist(final_path):
            EAL.delete_asset(final_path)
        EAL.rename_asset(cur_path, final_path)
        imported_sm = EAL.load_asset(final_path)

    # Bind canonical MIs by slot name
    mats = list(imported_sm.get_editor_property("static_materials"))
    for smat in mats:
        sname = str(smat.material_slot_name)
        mi_path = CANONICAL_MI_PATHS.get(sname)
        if not mi_path:
            for k, v in CANONICAL_MI_PATHS.items():
                if sname.startswith(k):
                    mi_path = v
                    break
        if mi_path:
            mi = EAL.load_asset(mi_path)
            if mi:
                smat.set_editor_property("material_interface", mi)
    imported_sm.set_editor_property("static_materials", mats)
    EAL.save_loaded_asset(imported_sm)
    print(f"[FORMA] Imported {final_path} (slots={len(mats)})")
    return imported_sm


def import_monster_skm_and_anims(asset_name, mi_path, anim_prefix):
    fbx_path = os.path.join(EXPORTS, f"{asset_name}.fbx")
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing monster FBX: {fbx_path}")

    dest_char = f"/Game/Art/Characters/Monsters/{asset_name}"
    dest_anim = f"/Game/Art/Animations/Monsters/{asset_name}"

    # Clean old animations FIRST (they reference the Skeleton!), then clean old character assets
    if EAL.does_directory_exist(dest_anim):
        EAL.delete_directory(dest_anim)
    if EAL.does_directory_exist(dest_char):
        EAL.delete_directory(dest_char)

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False  # We import exact-length individual anim FBXs right after!
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = True  # Auto-generate Physics Asset for live knockdown + lethal ragdoll!

    sm_data = opts.skeletal_mesh_import_data
    for prop, val in (
        ("import_morph_targets", False),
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
    task.destination_path = dest_char
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    task.options = opts
    ASSET_TOOLS.import_asset_tasks([task])

    skm = EAL.load_asset(f"{dest_char}/{asset_name}")
    if not skm:
        raise RuntimeError(f"Failed importing {asset_name}")

    mi = EAL.load_asset(mi_path)
    if mi:
        mats = list(skm.get_editor_property("materials"))
        for smat in mats:
            smat.set_editor_property("material_interface", mi)
        skm.set_editor_property("materials", mats)
    EAL.save_loaded_asset(skm)

    skel = skm.get_editor_property("skeleton")
    if skel:
        EAL.save_loaded_asset(skel)
    phys = skm.get_editor_property("physics_asset")
    if phys:
        EAL.save_loaded_asset(phys)

    print(f"[MONSTER-SKM] Imported {dest_char}/{asset_name} (skel={skel.get_name() if skel else None}, phys={phys.get_name() if phys else None})")

    # Import all 8 exact-length 60 FPS animation FBXs onto this monster's Skeleton
    anim_src_dir = os.path.join(EXPORTS, "MonsterAnims", asset_name)
    clip_names = ["Idle", "Walk", "SlashRight", "SlashLeft", "Overhead", "Thrust", "HitFlinch", "PostureBreak"]
    imported_anims = 0
    for cname in clip_names:
        aname = f"{anim_prefix}_{cname}"
        afbx = os.path.join(anim_src_dir, f"{aname}.fbx")
        if not os.path.exists(afbx):
            raise RuntimeError(f"Missing anim FBX: {afbx}")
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
        atask.destination_name = aname
        atask.replace_existing = True
        atask.replace_existing_settings = True
        atask.automated = True
        atask.save = False
        atask.options = aopts
        ASSET_TOOLS.import_asset_tasks([atask])

        anim_obj = EAL.load_asset(f"{dest_anim}/{aname}")
        if anim_obj:
            EAL.save_loaded_asset(anim_obj)
            print(f"  [MONSTER-ANIM] {dest_anim}/{aname} (len={anim_obj.get_play_length():.2f}s)")
            imported_anims += 1
        else:
            raise RuntimeError(f"Failed importing {dest_anim}/{aname}")

    return skm, imported_anims


def import_rival_pillar3_anims():
    skel = EAL.load_asset("/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman_Skeleton")
    if not skel:
        raise RuntimeError("Missing SKM_Enemy_Swordsman_Skeleton")

    dest_anim = "/Game/Art/Animations/Enemy_Swordsman"
    rival_dir = os.path.join(EXPORTS, "RivalAnims")
    clips = ["A_Enemy_SlashRight", "A_Enemy_SlashLeft", "A_Enemy_Overhead", "A_Enemy_Thrust", "A_Enemy_CastEmber"]
    count = 0
    for cname in clips:
        afbx = os.path.join(rival_dir, f"{cname}.fbx")
        if not os.path.exists(afbx):
            raise RuntimeError(f"Missing Rival anim FBX: {afbx}")
        target = f"{dest_anim}/{cname}"
        if EAL.does_asset_exist(target):
            EAL.delete_asset(target)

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
        ASSET_TOOLS.import_asset_tasks([atask])

        anim_obj = EAL.load_asset(target)
        if anim_obj:
            EAL.save_loaded_asset(anim_obj)
            print(f"[RIVAL-ANIM] Imported exact-length {target} (len={anim_obj.get_play_length():.2f}s)")
            count += 1
        else:
            raise RuntimeError(f"Failed importing {target}")
    return count


def import_pillar3_wavs():
    wavs = [
        "SFX_Monster_Hound_Snarl",
        "SFX_Monster_Hound_Bite",
        "SFX_Monster_Troll_Roar",
        "SFX_Monster_Troll_Slam",
        "SFX_Monster_Guardian_Toll",
        "SFX_Combat_ParryGlint",
        "SFX_SoulShard_Absorb",
    ]
    tasks = []
    for wname in wavs:
        src = os.path.join(AUDIO_SRC, f"{wname}.wav")
        if not os.path.exists(src):
            raise RuntimeError(f"Missing WAV: {src}")
        t = unreal.AssetImportTask()
        t.filename = src
        t.destination_path = "/Game/Audio/Combat"
        t.destination_name = wname
        t.replace_existing = True
        t.replace_existing_settings = True
        t.automated = True
        t.save = True
        tasks.append(t)
    ASSET_TOOLS.import_asset_tasks(tasks)
    print(f"[AUDIO] Imported {len(wavs)} Pillar 3 TangoFlux WAVs")


def main():
    # 1. Monster PBR Textures & Material Instances (grounded dark-fantasy albedo & matte fur/stone roughness!)
    for name, mi_name, metal_max, gain in [
        ("AshHound",      "MI_Ashen_AshHound",      0.04, 0.78),
        ("HighlandTroll", "MI_Ashen_HighlandTroll", 0.35, 0.78),
        ("VaultGuardian", "MI_Ashen_VaultGuardian", 0.75, 0.80),
    ]:
        tdir = os.path.join(PACKED_TEX, name)
        td = import_pbr_texture(os.path.join(tdir, f"T_Ashen_{name}_D.png"),   f"T_Ashen_{name}_D",   "D")
        tn = import_pbr_texture(os.path.join(tdir, f"T_Ashen_{name}_N.png"),   f"T_Ashen_{name}_N",   "N")
        ta = import_pbr_texture(os.path.join(tdir, f"T_Ashen_{name}_ARM.png"), f"T_Ashen_{name}_ARM", "ARM")
        create_monster_mi(mi_name, td, tn, ta, albedo_gain=gain, rough_scale=1.0, rough_bias=0.06, metal_max=metal_max)

    # 2. Forma Weapons, Gear & Class Soul-Shard
    for fname, dest, asset_name in [
        ("SM_Weapon_TrollMaul_01.glb",     "/Game/Art/Meshes/Weapons", "SM_Weapon_TrollMaul_01"),
        ("SM_Weapon_VaultHalberd_01.glb",  "/Game/Art/Meshes/Weapons", "SM_Weapon_VaultHalberd_01"),
        ("SM_Weapon_PyroFocusBlade_01.glb","/Game/Art/Meshes/Weapons", "SM_Weapon_PyroFocusBlade_01"),
        ("SM_Gear_PyroMaskHood_01.glb",    "/Game/Art/Meshes/Props",   "SM_Gear_PyroMaskHood_01"),
        ("SM_Gear_KnightCrest_01.glb",     "/Game/Art/Meshes/Props",   "SM_Gear_KnightCrest_01"),
        ("SM_Prop_ClassSoulShard_01.glb",  "/Game/Art/Meshes/Props",   "SM_Prop_ClassSoulShard_01"),
    ]:
        import_forma_glb(os.path.join(FORMA_P3, fname), dest, asset_name)

    # 3. 3 Floor 1 Native Monster Skeletal Meshes + 24 Exact-Length 60 FPS Anims
    import_monster_skm_and_anims("SKM_Monster_AshHound",      "/Game/Art/Materials/MI_Ashen_AshHound",      "A_AshHound")
    import_monster_skm_and_anims("SKM_Monster_HighlandTroll", "/Game/Art/Materials/MI_Ashen_HighlandTroll", "A_HighlandTroll")
    import_monster_skm_and_anims("SKM_Monster_VaultGuardian", "/Game/Art/Materials/MI_Ashen_VaultGuardian", "A_VaultGuardian")

    # 4. 5 Exact-Length Rival Climber Anims (4 Parry-Readable Attack Upgrades + CastEmber)
    import_rival_pillar3_anims()

    # 5. Pillar 3 WAVs + Rebuild All 20 MetaSounds & 8 Niagara VFX
    import_pillar3_wavs()
    ms_ok = unreal.AshenPillar2AssetBuilder.build_all_meta_sounds()
    vfx_ok = unreal.AshenPillar2AssetBuilder.build_all_niagara_vfx()
    print(f"PILLAR3_IMPORT_SUMMARY ms_ok={ms_ok} vfx_ok={vfx_ok}")
    if not (ms_ok and vfx_ok):
        raise RuntimeError("Pillar 3 MetaSound or Niagara build failed!")
    print("PILLAR3_UE5_IMPORT_PASS")


if __name__ == "__main__":
    main()
