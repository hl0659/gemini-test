"""
Ashen Spire — Overnight Visual Cleanup & Golden Monster/Dungeon UE 5.8 Importer
===============================================================================
1. Fixes L_MiniDungeon stone/floor/shield visual defects:
     - Kills swamp-green floor wash (MossStrength=0.0 on MI_Ashen_CryptFloor_Damp, 0.06 on CryptMossStone)
     - Kills chalky off-white wall/arch blowout (SunlitLimestone 1.42->0.56, CryptWall 0.88->0.46, StoneAshlar 0.92->0.48)
     - Grounds Rival Knight shield & Pyromancer armor (no neon-white chrome reflection blowout)
2. Imports Golden High-to-Low Baked PBR textures (2048px D/N/ARM) for ALL 3 Floor 1 monsters
   (AshHound, HighlandTroll, VaultGuardian) and configures untainted M_AshenCharacter MIs
   (AlbedoGain=1.0, Tint=(1,1,1), RoughnessBias=0.0, AOStrength=1.0, NormalIntensity=1.0).
3. Imports Golden Rigged SKM_Monster_HighlandTroll (squeezed fist + weapon_r_socket + 8 Mixamo anims)
   and SKM_Monster_AshHound (40-bone quadruped + 8 anims) and regenerates Monster PhysicsAssets.
4. Re-imports heavy brute-scale Forma SM_Weapon_TrollMaul_01.glb (208 cm, 10.4 cm grip).
5. Imports 4 local $0 capped Severed Monster Debris meshes into /Game/Art/Meshes/Dismemberment/.
"""

import os
import unreal

REPO = r"e:\AshenSpire"
EAL = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()

CANONICAL_MI_PATHS = {
    "MI_Ashen_CryptWall":       "/Game/Art/Materials/MI_Ashen_CryptWall",
    "MI_Ashen_StoneAshlar":     "/Game/Art/Materials/MI_Ashen_StoneAshlar",
    "MI_Ashen_StoneTrim":       "/Game/Art/Materials/MI_Ashen_StoneTrim",
    "MI_Ashen_CryptMossStone":  "/Game/Art/Materials/MI_Ashen_CryptMossStone",
    "MI_Ashen_AgedOak":         "/Game/Art/Materials/MI_Ashen_AgedOak",
    "MI_Ashen_WroughtIron":     "/Game/Art/Materials/MI_Ashen_WroughtIron",
    "MI_Ashen_ForgedSteel":     "/Game/Art/Materials/MI_Ashen_ForgedSteel",
    "MI_Ashen_AgedBronze":      "/Game/Art/Materials/MI_Ashen_AgedBronze",
    "MI_Ashen_WornLeather":     "/Game/Art/Materials/MI_Ashen_WornLeather",
}


def update_mi_params(mi_path, scalars=None, vectors=None):
    if not EAL.does_asset_exist(mi_path):
        print(f"[WARN] Missing MI: {mi_path}")
        return
    mi = EAL.load_asset(mi_path)
    if not mi:
        return
    for k, v in (scalars or {}).items():
        MAT.set_material_instance_scalar_parameter_value(mi, k, float(v))
    for k, v in (vectors or {}).items():
        MAT.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(v[0], v[1], v[2], v[3]))
    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[MI_FIX] Updated {mi_path}")


def fix_dungeon_and_rival_materials():
    # 1. Kill swamp-green floor wash -> cool wet dark castle slate flagstones
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_CryptFloor_Damp",
        scalars={
            "AlbedoGain": 0.42,
            "Desaturation": 0.40,
            "CreviceDarken": 0.56,
            "RoughnessScale": 0.88,
            "RoughnessBias": 0.04,
            "DampnessStrength": 0.55,
            "DampnessRoughness": 0.34,
            "MossStrength": 0.0,
        },
        vectors={"AlbedoTint": (0.58, 0.62, 0.68, 1.0)},
    )
    # 2. Kill chalky off-white walls & arches -> grounded weathered dark castle stone
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_CryptWall",
        scalars={
            "AlbedoGain": 0.46,
            "Desaturation": 0.36,
            "CreviceDarken": 0.54,
            "RoughnessScale": 0.98,
            "RoughnessBias": 0.04,
            "SootStrength": 0.38,
            "DampnessRoughness": 0.32,
            "MossStrength": 0.0,
        },
        vectors={"AlbedoTint": (0.68, 0.72, 0.78, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_StoneAshlar",
        scalars={
            "AlbedoGain": 0.48,
            "Desaturation": 0.34,
            "CreviceDarken": 0.50,
            "RoughnessScale": 0.96,
            "SootStrength": 0.34,
            "MossStrength": 0.0,
        },
        vectors={"AlbedoTint": (0.68, 0.72, 0.78, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_SunlitLimestone",
        scalars={
            "AlbedoGain": 0.56,
            "Desaturation": 0.24,
            "CreviceDarken": 0.38,
            "RoughnessScale": 0.96,
            "MossStrength": 0.05,
        },
        vectors={"AlbedoTint": (0.72, 0.70, 0.66, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_CryptMossStone",
        scalars={
            "AlbedoGain": 0.48,
            "Desaturation": 0.32,
            "CreviceDarken": 0.50,
            "MossStrength": 0.06,
            "DampnessRoughness": 0.34,
        },
        vectors={"AlbedoTint": (0.64, 0.68, 0.72, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_CryptTrim_World",
        scalars={"AlbedoGain": 0.28, "Desaturation": 0.38, "CreviceDarken": 0.56, "RoughnessScale": 0.96, "MossStrength": 0.0},
        vectors={"AlbedoTint": (0.64, 0.66, 0.70, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_StoneTrim",
        scalars={"AlbedoGain": 0.28, "Desaturation": 0.38, "CreviceDarken": 0.56, "RoughnessScale": 0.96, "MossStrength": 0.0},
        vectors={"AlbedoTint": (0.64, 0.66, 0.70, 1.0)},
    )
    # 2b. Ground Wrought Iron (braziers, sconces, arch straps, maul bands), Worn Leather & Aged Oak (bedroll, pews, hafts)
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_WroughtIron",
        scalars={"AlbedoGain": 0.20, "Desaturation": 0.35, "CreviceDarken": 0.55, "RoughnessScale": 0.84, "RoughnessBias": 0.14, "MetallicMin": 0.55, "MetallicMax": 0.88, "MossStrength": 0.0},
        vectors={"AlbedoTint": (0.30, 0.32, 0.36, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_WornLeather",
        scalars={"AlbedoGain": 0.22, "Desaturation": 0.28, "CreviceDarken": 0.52, "RoughnessScale": 1.0, "RoughnessBias": 0.26, "MetallicMin": 0.0, "MetallicMax": 0.0},
        vectors={"AlbedoTint": (0.32, 0.17, 0.11, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_AgedOak",
        scalars={"AlbedoGain": 0.24, "Desaturation": 0.24, "CreviceDarken": 0.48, "RoughnessScale": 1.0, "RoughnessBias": 0.20, "MetallicMin": 0.0, "MetallicMax": 0.0},
        vectors={"AlbedoTint": (0.34, 0.22, 0.14, 1.0)},
    )

    # 2c. Disable Nanite on low-poly Forma Architecture & Props (eliminates sawtooth cluster spikes in SceneCapture2D & Lumen!)
    sm_sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    brazier_ember = EAL.load_asset("/Game/Art/Materials/MI_Ashen_Ember_Warm")
    nanite_cleaned = 0
    for folder in ("/Game/Art/Meshes/Architecture", "/Game/Art/Meshes/Props"):
        for ap in EAL.list_assets(folder, recursive=True, include_folder=False):
            sm = EAL.load_asset(ap)
            if not isinstance(sm, unreal.StaticMesh):
                continue
            ns = sm.get_editor_property("nanite_settings")
            if ns.get_editor_property("enabled"):
                ns.set_editor_property("enabled", False)
                sm_sub.set_nanite_settings(sm, ns, apply_changes=True)
                nanite_cleaned += 1
            if "SM_Gothic_Brazier_01" in ap and brazier_ember:
                smats = list(sm.get_editor_property("static_materials"))
                for smat in smats:
                    mi_cur = smat.get_editor_property("material_interface")
                    if mi_cur and mi_cur.get_name() == "M_Ashen_EmberGlow":
                        smat.set_editor_property("material_interface", brazier_ember)
                sm.set_editor_property("static_materials", smats)
            EAL.save_loaded_asset(sm, only_if_is_dirty=False)
    print(f"[NANITE_CLEAN] Disabled Nanite on {nanite_cleaned} low-poly Forma architecture/prop meshes & fixed Brazier coals")

    # 3. Ground Rival Knight Heater Shield & Rival Pyromancer Armor (stop neon-cyan reflection blowout!)
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_ShieldFace",
        scalars={"AlbedoGain": 0.26, "RoughnessScale": 0.95, "RoughnessBias": 0.36, "MetallicMin": 0.15, "MetallicMax": 0.42, "Desaturation": 0.18, "CreviceDarken": 0.45},
        vectors={"AlbedoTint": (0.56, 0.60, 0.66, 1.0)},
    )
    update_mi_params(
        "/Game/Art/Materials/MI_Ashen_RivalPyroArmor",
        scalars={"AlbedoGain": 0.28, "Desaturation": 0.10, "RoughnessScale": 0.95, "RoughnessBias": 0.36, "MetallicMin": 0.16, "MetallicMax": 0.36, "CreviceDarken": 0.46},
        vectors={"AlbedoTint": (0.44, 0.05, 0.04, 1.0)},
    )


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
    AT.import_asset_tasks([task])

    tex = EAL.load_asset(f"/Game/Art/Textures/{asset_name}")
    if not tex:
        raise RuntimeError(f"Failed importing {asset_name}")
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
    EAL.save_loaded_asset(tex, only_if_is_dirty=False)
    print(f"[TEX] Imported /Game/Art/Textures/{asset_name} ({kind})")
    return tex


def configure_untainted_monster_mi(mi_name, tex_d, tex_n, tex_arm, metal_max=1.0):
    master = EAL.load_asset("/Game/Art/Materials/M_AshenCharacter")
    mi_path = f"/Game/Art/Materials/{mi_name}"
    if EAL.does_asset_exist(mi_path):
        mi = EAL.load_asset(mi_path)
    else:
        mi = AT.create_asset(mi_name, "/Game/Art/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MAT.set_material_instance_parent(mi, master)
    MAT.clear_all_material_instance_parameters(mi)
    MAT.set_material_instance_texture_parameter_value(mi, "AlbedoMap", tex_d)
    MAT.set_material_instance_texture_parameter_value(mi, "NormalMap", tex_n)
    MAT.set_material_instance_texture_parameter_value(mi, "ARMMap", tex_arm)
    MAT.set_material_instance_vector_parameter_value(mi, "AlbedoTint", unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
    MAT.set_material_instance_scalar_parameter_value(mi, "UV_Tiling", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "AlbedoGain", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "Desaturation", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "CreviceDarken", 0.24)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessScale", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "RoughnessBias", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMin", 0.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "MetallicMax", float(metal_max))
    MAT.set_material_instance_scalar_parameter_value(mi, "AOStrength", 1.0)
    MAT.set_material_instance_scalar_parameter_value(mi, "NormalIntensity", 1.0)
    MAT.update_material_instance(mi)
    EAL.save_loaded_asset(mi, only_if_is_dirty=False)
    print(f"[MONSTER_MI] Configured untainted {mi_path} (Gain=1.0 Tint=(1,1,1) RoughBias=0.0)")
    return mi


def ensure_severed_flesh_mi():
    mi_path = "/Game/Art/Materials/MI_Ashen_SeveredFlesh"
    master = EAL.load_asset("/Game/Art/Materials/M_LookDev_StudioBase")
    if EAL.does_asset_exist(mi_path):
        mi = EAL.load_asset(mi_path)
    else:
        mi = AT.create_asset("MI_Ashen_SeveredFlesh", "/Game/Art/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if master:
        MAT.set_material_instance_parent(mi, master)
        MAT.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(0.14, 0.015, 0.012, 1.0))
        MAT.set_material_instance_scalar_parameter_value(mi, "Roughness", 0.24)
        MAT.set_material_instance_scalar_parameter_value(mi, "Metallic", 0.0)
        MAT.update_material_instance(mi)
        EAL.save_loaded_asset(mi, only_if_is_dirty=False)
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
    mesh_pipe.build_nanite = False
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
        raise RuntimeError(f"Could not find imported mesh {final_path}")

    cur_path = imported_sm.get_path_name().split(".")[0]
    if cur_path != final_path:
        if EAL.does_asset_exist(final_path):
            EAL.delete_asset(final_path)
        EAL.rename_asset(cur_path, final_path)
        imported_sm = EAL.load_asset(final_path)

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
    EAL.save_loaded_asset(imported_sm, only_if_is_dirty=False)
    print(f"[FORMA] Re-imported heavy {final_path} (slots={len(mats)})")
    return imported_sm


def import_golden_monster_skm_and_anims(short_name, mi_path):
    asset_name = f"SKM_Monster_{short_name}"
    anim_prefix = f"A_{short_name}"
    src_dir = os.path.join(REPO, "ArtSource", "Exports", "GoldenRig", short_name)
    fbx_path = os.path.join(src_dir, f"{asset_name}.fbx")
    anim_src_dir = os.path.join(src_dir, "Anims")
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing Golden SKM FBX: {fbx_path}")

    dest_char = f"/Game/Art/Characters/Monsters/{asset_name}"
    dest_anim = f"/Game/Art/Animations/Monsters/{asset_name}"
    if EAL.does_directory_exist(dest_anim):
        EAL.delete_directory(dest_anim)
    if EAL.does_directory_exist(dest_char):
        EAL.delete_directory(dest_char)

    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_animations = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
    opts.create_physics_asset = True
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
    AT.import_asset_tasks([task])

    skm = EAL.load_asset(f"{dest_char}/{asset_name}")
    if not skm:
        raise RuntimeError(f"Failed importing {asset_name}")

    mi = EAL.load_asset(mi_path)
    if mi:
        mats = list(skm.get_editor_property("materials"))
        for smat in mats:
            smat.set_editor_property("material_interface", mi)
        skm.set_editor_property("materials", mats)
    EAL.save_loaded_asset(skm, only_if_is_dirty=False)

    skel = skm.get_editor_property("skeleton")
    if skel:
        EAL.save_loaded_asset(skel, only_if_is_dirty=False)
    phys = skm.get_editor_property("physics_asset")
    if phys:
        EAL.save_loaded_asset(phys, only_if_is_dirty=False)

    print(f"[GOLDEN_SKM] Imported {dest_char}/{asset_name} (skel={skel.get_name() if skel else None})")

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
        AT.import_asset_tasks([atask])
        aseq = EAL.load_asset(f"{dest_anim}/{aname}")
        if aseq:
            EAL.save_loaded_asset(aseq, only_if_is_dirty=False)
            imported_anims += 1
    print(f"[GOLDEN_ANIMS] Imported {imported_anims}/8 exact-length clips into {dest_anim}")


def import_severed_chunk(fbx_path, asset_name, body_mi_path, flesh_mi):
    if not os.path.exists(fbx_path):
        raise RuntimeError(f"Missing severed chunk FBX: {fbx_path}")
    dest_dir = "/Game/Art/Meshes/Dismemberment"
    opts = unreal.FbxImportUI()
    opts.import_mesh = True
    opts.import_as_skeletal = False
    opts.import_materials = False
    opts.import_textures = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    sm_data = opts.static_mesh_import_data
    sm_data.combine_meshes = True
    sm_data.auto_generate_collision = True
    sm_data.build_nanite = False
    sm_data.normal_import_method = unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS

    task = unreal.AssetImportTask()
    task.filename = fbx_path
    task.destination_path = dest_dir
    task.destination_name = asset_name
    task.replace_existing = True
    task.replace_existing_settings = True
    task.automated = True
    task.save = False
    task.options = opts
    AT.import_asset_tasks([task])

    sm = EAL.load_asset(f"{dest_dir}/{asset_name}")
    if not sm:
        raise RuntimeError(f"Failed importing severed chunk {asset_name}")
    body_mi = EAL.load_asset(body_mi_path)
    mats = list(sm.get_editor_property("static_materials"))
    for idx, smat in enumerate(mats):
        sname = str(smat.material_slot_name)
        if "Flesh" in sname or idx > 0:
            smat.set_editor_property("material_interface", flesh_mi)
        elif body_mi:
            smat.set_editor_property("material_interface", body_mi)
    sm.set_editor_property("static_materials", mats)
    EAL.save_loaded_asset(sm, only_if_is_dirty=False)
    print(f"[SEVERED] Imported {dest_dir}/{asset_name} (slots={len(mats)})")


def main():
    fix_dungeon_and_rival_materials()
    flesh_mi = ensure_severed_flesh_mi()

    # Import Golden Baked PBR textures for ALL 3 Floor 1 Monsters!
    for short, metal_max in [("AshHound", 0.15), ("HighlandTroll", 0.85), ("VaultGuardian", 1.0)]:
        tdir = os.path.join(REPO, "ArtSource", "Textures", "Golden", f"{short}_Golden")
        td = import_pbr_texture(os.path.join(tdir, f"T_Ashen_{short}_Golden_D.png"), f"T_Ashen_{short}_D", "D")
        tn = import_pbr_texture(os.path.join(tdir, f"T_Ashen_{short}_Golden_N.png"), f"T_Ashen_{short}_N", "N")
        ta = import_pbr_texture(os.path.join(tdir, f"T_Ashen_{short}_Golden_ARM.png"), f"T_Ashen_{short}_ARM", "ARM")
        configure_untainted_monster_mi(f"MI_Ashen_{short}", td, tn, ta, metal_max=metal_max)

    # Re-import Golden Rigged AshHound + HighlandTroll & their 8 Meshy animation slots!
    import_golden_monster_skm_and_anims("HighlandTroll", "/Game/Art/Materials/MI_Ashen_HighlandTroll")
    import_golden_monster_skm_and_anims("AshHound", "/Game/Art/Materials/MI_Ashen_AshHound")

    # Upgrade VaultGuardian SkeletalMesh to 28k Golden UV mesh (preserving its existing Skeleton & 8 animations!)
    vg_golden_fbx = os.path.join(REPO, "ArtSource", "Exports", "GoldenRig", "VaultGuardian", "SKM_Monster_VaultGuardian.fbx")
    vg_skm = EAL.load_asset("/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian/SKM_Monster_VaultGuardian")
    if os.path.exists(vg_golden_fbx) and vg_skm:
        vg_skel = vg_skm.get_editor_property("skeleton")
        opts_vg = unreal.FbxImportUI()
        opts_vg.import_mesh = True
        opts_vg.import_as_skeletal = True
        opts_vg.import_materials = False
        opts_vg.import_textures = False
        opts_vg.import_animations = False
        opts_vg.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
        opts_vg.skeleton = vg_skel
        opts_vg.create_physics_asset = False
        sm_vg = opts_vg.skeletal_mesh_import_data
        for prop, val in (
            ("import_morph_targets", False),
            ("use_t0_as_ref_pose", False),
            ("import_uniform_scale", 1.0),
            ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS),
        ):
            try:
                sm_vg.set_editor_property(prop, val)
            except Exception:
                pass
        t_vg = unreal.AssetImportTask()
        t_vg.filename = vg_golden_fbx
        t_vg.destination_path = "/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian"
        t_vg.destination_name = "SKM_Monster_VaultGuardian"
        t_vg.replace_existing = True
        t_vg.replace_existing_settings = True
        t_vg.automated = True
        t_vg.save = False
        t_vg.options = opts_vg
        AT.import_asset_tasks([t_vg])
        vg_skm = EAL.load_asset("/Game/Art/Characters/Monsters/SKM_Monster_VaultGuardian/SKM_Monster_VaultGuardian")
        vg_mi = EAL.load_asset("/Game/Art/Materials/MI_Ashen_VaultGuardian")
        if vg_skm and vg_mi:
            mats = list(vg_skm.get_editor_property("materials"))
            for smat in mats:
                smat.set_editor_property("material_interface", vg_mi)
            vg_skm.set_editor_property("materials", mats)
            EAL.save_loaded_asset(vg_skm, only_if_is_dirty=False)
            print("[GOLDEN_SKM] Re-imported Golden UV SKM_Monster_VaultGuardian preserving Skeleton & bound MI_Ashen_VaultGuardian")

    for roll_test in (-90.0, 90.0):
        v_rot = unreal.Rotator(roll_test, 0.0, 0.0).quaternion().get_axis_z()
        print(f"[MAUL_ROT_CHECK] FRotator(P=0,Y=0,R={roll_test}) +Z -> ({v_rot.x:.2f},{v_rot.y:.2f},{v_rot.z:.2f})")

    # Regenerate clean capsule PhysicsAssets for all 3 monsters!
    phys_built = unreal.AshenPillar2AssetBuilder.ensure_monster_physics_assets()
    print(f"[PHYS] EnsureMonsterPhysicsAssets built={phys_built}/3")

    # Re-import heavy brute-scale Troll Maul GLB
    import_forma_glb(
        os.path.join(REPO, "ArtSource", "Forma", "Pillar3", "SM_Weapon_TrollMaul_01.glb"),
        "/Game/Art/Meshes/Weapons",
        "SM_Weapon_TrollMaul_01",
    )

    # Import 4 local $0 Golden-PBR Severed Monster Debris Chunks
    gr = os.path.join(REPO, "ArtSource", "Exports", "GoldenRig")
    import_severed_chunk(os.path.join(gr, "HighlandTroll", "SM_HighlandTroll_SeveredHead.fbx"), "SM_HighlandTroll_SeveredHead", "/Game/Art/Materials/MI_Ashen_HighlandTroll", flesh_mi)
    import_severed_chunk(os.path.join(gr, "HighlandTroll", "SM_HighlandTroll_SeveredArmR.fbx"), "SM_HighlandTroll_SeveredArmR", "/Game/Art/Materials/MI_Ashen_HighlandTroll", flesh_mi)
    import_severed_chunk(os.path.join(gr, "AshHound", "SM_AshHound_SeveredHead.fbx"), "SM_AshHound_SeveredHead", "/Game/Art/Materials/MI_Ashen_AshHound", flesh_mi)
    import_severed_chunk(os.path.join(gr, "AshHound", "SM_AshHound_SeveredTail.fbx"), "SM_AshHound_SeveredTail", "/Game/Art/Materials/MI_Ashen_AshHound", flesh_mi)

    print("OVERNIGHT_POLISH_UE5_IMPORT_PASS")


main()
