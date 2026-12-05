"""UE 5.9 MetaHuman Core Data skin/texture upgrade for John AshenSpire.

1. Loads /Game/Characters/MetaHumans/MHC_JohnAshenSpire.
2. Commits grounded Highland warrior MetaHuman skin settings (no top underwear, weathered skin tone/roughness).
3. Runs MetaHumanCharacterExportBlueprintLibrary.export_materials + export_geometry (now backed by Core Data
   TextureSynthesis & BodyTextures) and binds synthesized skin/eye/teeth materials onto MHC_JohnAshenSpire_FullBody.
4. Re-applies SK_Ashen_MetaHuman, PA_Ashen_MetaHuman, SK_Mannequin compatibility, and all 20 RPG sockets.
5. Captures real DX12 Lumen studio stills in Saved/QA/JohnAshenSpire/Skin/ for direct visual inspection.
"""
import json
import os
import sys
import unreal

sys.path.insert(0, r"e:\AshenSpire\tools\lib")
import ue5_gym_common as gym

OUT_DIR = r"e:\AshenSpire\Saved\QA\JohnAshenSpire\Skin"
os.makedirs(OUT_DIR, exist_ok=True)
REPORT_PATH = os.path.join(OUT_DIR, "john_skin_report.json")

MH_OBJ_PATH = "/Game/Characters/MetaHumans/MHC_JohnAshenSpire.MHC_JohnAshenSpire"
EXPORT_PATH = "/Game/MetaHumans/JohnAshenSpire"
FULLBODY_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_FullBody"
BODY_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_Body"
LOCAL_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"
LOCAL_PA_PATH = "/Game/MetaHumans/Common/PA_Ashen_MetaHuman"
MANNY_SKEL_PATH = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"


def reapply_local_rig_and_sockets(report):
    full_skm = unreal.EditorAssetLibrary.load_asset(FULLBODY_PATH)
    if not full_skm:
        report["errors"].append(f"Missing {FULLBODY_PATH}")
        return None

    local_skel = unreal.EditorAssetLibrary.load_asset(LOCAL_SKEL_PATH)
    if not local_skel:
        orig_skel = full_skm.get_editor_property("skeleton")
        unreal.EditorAssetLibrary.make_directory("/Game/MetaHumans/Common")
        local_skel = unreal.EditorAssetLibrary.duplicate_asset(orig_skel.get_path_name(), LOCAL_SKEL_PATH)

    if local_skel:
        for p in (FULLBODY_PATH, BODY_PATH):
            m = unreal.EditorAssetLibrary.load_asset(p)
            if m:
                ok = unreal.AshenPillar2AssetBuilder.assign_skeletal_mesh_skeleton(m, local_skel)
                if not ok:
                    report["errors"].append(f"assign_skeletal_mesh_skeleton({p}) failed")
                unreal.EditorAssetLibrary.save_loaded_asset(m, only_if_is_dirty=False)

        local_pa = unreal.EditorAssetLibrary.load_asset(LOCAL_PA_PATH)
        if local_pa:
            full_skm.set_editor_property("physics_asset", local_pa)

        manny_skel = unreal.EditorAssetLibrary.load_asset(MANNY_SKEL_PATH)
        if manny_skel:
            compat = list(local_skel.get_editor_property("compatible_skeletons"))
            if manny_skel not in compat:
                compat.append(manny_skel)
                local_skel.set_editor_property("compatible_skeletons", compat)
            mcompat = list(manny_skel.get_editor_property("compatible_skeletons"))
            if local_skel not in mcompat:
                mcompat.append(local_skel)
                manny_skel.set_editor_property("compatible_skeletons", mcompat)
            unreal.EditorAssetLibrary.save_loaded_asset(local_skel, only_if_is_dirty=False)
            unreal.EditorAssetLibrary.save_loaded_asset(manny_skel, only_if_is_dirty=False)

        socket_defs = [
            ("weapon_r_socket", "hand_r", (0.0, 0.0, 0.0), (0.0, 22.0, 0.0)),
            ("shield_l_socket", "lowerarm_l", (10.0, 0.0, 6.0), (0.0, 0.0, 0.0)),
            ("scabbard_hip_l", "pelvis", (-12.0, -16.0, -6.0), (0.0, -35.0, 0.0)),
            ("scabbard_back", "spine_04", (-14.0, 0.0, 8.0), (0.0, 0.0, -38.0)),
            ("shield_back", "spine_04", (-16.0, 0.0, 4.0), (0.0, 0.0, 0.0)),
            ("ring_thumb_l", "thumb_02_l", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_index_l", "index_01_l", (1.2, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_middle_l", "middle_01_l", (1.2, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_ring_l", "ring_01_l", (1.2, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_pinky_l", "pinky_01_l", (1.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_thumb_r", "thumb_02_r", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_index_r", "index_01_r", (-1.2, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_middle_r", "middle_01_r", (-1.2, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_ring_r", "ring_01_r", (-1.2, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("ring_pinky_r", "pinky_01_r", (-1.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("bracelet_l", "lowerarm_twist_02_l", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("bracelet_r", "lowerarm_twist_02_r", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
            ("earring_l", "head", (0.0, 8.2, 2.0), (0.0, 0.0, 0.0)),
            ("earring_r", "head", (0.0, -8.2, 2.0), (0.0, 0.0, 0.0)),
            ("amulet_socket", "spine_05", (11.0, 0.0, 2.0), (0.0, 0.0, 0.0)),
        ]
        for sname, bname, loc, rot in socket_defs:
            unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
                full_skm, sname, bname,
                unreal.Vector(*loc), unreal.Rotator(*rot), unreal.Vector(1.0, 1.0, 1.0)
            )
        report["sockets_reapplied"] = len(socket_defs)
        unreal.EditorAssetLibrary.save_loaded_asset(full_skm, only_if_is_dirty=False)
    return full_skm


def main():
    report = {
        "skin_commit": None,
        "materials_export": None,
        "geometry_export": None,
        "exported_assets": [],
        "fullbody_materials_before": [],
        "fullbody_materials_after": [],
        "captures": [],
        "errors": [],
    }

    sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)
    character = unreal.load_asset(MH_OBJ_PATH)
    if not character:
        raise RuntimeError(f"Missing {MH_OBJ_PATH}")

    full_before = unreal.EditorAssetLibrary.load_asset(FULLBODY_PATH)
    if full_before:
        for m in full_before.get_editor_property("materials"):
            report["fullbody_materials_before"].append({
                "slot": str(m.material_slot_name),
                "mat": m.material_interface.get_path_name() if m.material_interface else None,
            })

    if not sub.try_add_object_to_edit(character):
        raise RuntimeError("try_add_object_to_edit failed on MHC_JohnAshenSpire")

    try:
        # 1. Switch from CLAY to EDITABLE so UE 5.9 Core Data TextureSynthesis runs!
        character.preview_material_type = unreal.MetaHumanCharacterSkinPreviewMaterial.EDITABLE

        # Configure grounded Highland warrior skin settings (male bare-chest, weathered tone/roughness)
        skin_settings = character.get_editor_property("skin_settings")
        skin_props = skin_settings.get_editor_property("skin")
        skin_props.set_editor_property("u", 0.36)                    # Fair-to-medium northern Highland warrior skin
        skin_props.set_editor_property("v", 0.42)                    # Warm-neutral weathered undertone
        skin_props.set_editor_property("show_top_underwear", False)  # Male bare chest (keeps lower briefs)
        skin_props.set_editor_property("body_texture_index", 1)
        skin_props.set_editor_property("face_texture_index", 1)
        skin_props.set_editor_property("roughness", 1.08)            # Matte-satin grounded skin (avoid oily gloss)
        skin_settings.set_editor_property("skin", skin_props)

        try:
            sub.commit_skin_settings(character, skin_settings)
            report["skin_commit"] = "OK"
        except Exception as ex:
            report["skin_commit"] = f"ERR: {ex}"
            report["errors"].append(f"commit_skin_settings: {ex}")

        # Assemble preview so synthesized face/body textures are generated locally before export
        try:
            if hasattr(sub, "assemble_for_preview"):
                sub.assemble_for_preview(character)
                report["assemble_for_preview"] = "OK"
        except Exception as ex:
            report["assemble_for_preview"] = f"SKIP: {ex}"

        unreal.EditorAssetLibrary.save_loaded_asset(character, only_if_is_dirty=False)

        # 2. Export Materials (now backed by Core Data BodyTextures + TextureSynthesis!)
        try:
            mat_params = unreal.MetaHumanMaterialsExportParams()
            mat_params.project_path = EXPORT_PATH
            mat_params.apply_as_overrides = False
            unreal.MetaHumanCharacterExportBlueprintLibrary.export_materials(character, mat_params)
            report["materials_export"] = "OK"
        except Exception as ex:
            report["materials_export"] = f"FAILED: {ex}"
            report["errors"].append(f"export_materials: {ex}")

        # 3. Re-export Geometry so exported SkeletalMeshes bind any synthesized materials cleanly
        try:
            geo_params = unreal.MetaHumanGeometryExportParams()
            geo_params.project_path = EXPORT_PATH
            geo_params.head_skeletal_mesh = True
            geo_params.body_skeletal_mesh = True
            geo_params.full_body_skeletal_mesh = True
            geo_params.overwrite_existing_assets = True
            unreal.MetaHumanCharacterExportBlueprintLibrary.export_geometry(character, geo_params)
            report["geometry_export"] = "OK"
        except Exception as ex:
            report["geometry_export"] = f"FAILED: {ex}"
            report["errors"].append(f"export_geometry: {ex}")

        # 4. Also check if full OPTIMIZED MetaHuman assembly succeeds locally
        try:
            can_build = bool(sub.can_build_meta_human(character)) if hasattr(sub, "can_build_meta_human") else False
            report["can_build_meta_human"] = can_build
            if can_build:
                build_params = unreal.MetaHumanCharacterEditorBuildParameters()
                build_params.pipeline_type = unreal.MetaHumanDefaultPipelineType.OPTIMIZED
                build_params.pipeline_quality = unreal.MetaHumanQualityLevel.MEDIUM
                build_params.absolute_build_path = "/Game/MetaHumans/JohnAshenSpire_Assembled"
                build_params.common_folder_path = "/Game/MetaHumans/Common"
                build_params.enable_wardrobe_item_validation = False
                sub.build_meta_human(character=character, params=build_params)
                report["build_meta_human"] = "OK"
        except Exception as ex:
            report["build_meta_human"] = f"SKIP: {ex}"
    finally:
        if sub.is_object_added_for_editing(character):
            sub.remove_object_to_edit(character)

    # List exported assets in /Game/MetaHumans/JohnAshenSpire
    if unreal.EditorAssetLibrary.does_directory_exist(EXPORT_PATH):
        report["exported_assets"] = sorted(unreal.EditorAssetLibrary.list_assets(EXPORT_PATH, recursive=True))

    # Re-apply SK_Ashen_MetaHuman + PA_Ashen_MetaHuman + 20 RPG sockets
    full_skm = reapply_local_rig_and_sockets(report)

    # Check if exported material instances exist and inspect slots on FullBody
    if full_skm:
        # Collect any exported materials from EXPORT_PATH or JohnAshenSpire_Assembled
        exported_mats = {}
        for scan_dir in (EXPORT_PATH, "/Game/MetaHumans/JohnAshenSpire_Assembled"):
            if unreal.EditorAssetLibrary.does_directory_exist(scan_dir):
                for ap in unreal.EditorAssetLibrary.list_assets(scan_dir, recursive=True):
                    obj = unreal.EditorAssetLibrary.load_asset(ap)
                    if isinstance(obj, unreal.MaterialInterface):
                        exported_mats[os.path.basename(ap).split(".")[0].lower()] = obj
        report["exported_material_assets"] = sorted(list(exported_mats.keys()))

        # Ensure a real MetaHuman Core Data skin MaterialInstanceConstant exists for John's FullBody mesh
        skin_mi_path = f"{EXPORT_PATH}/MI_JohnAshenSpire_Skin"
        parent_skin = None
        for cand in (
            "/MetaHumanCharacter/Materials/MI_Skin_Body_MHC",
            "/MetaHumanCharacter/Lookdev_UHM/Skin/Materials/MI_skin_unified_MH_body_preset",
            "/MetaHumanCharacter/Lookdev_UHM/Skin/Materials/Baked/MI_Body_Baked",
        ):
            if unreal.EditorAssetLibrary.does_asset_exist(cand):
                parent_skin = unreal.EditorAssetLibrary.load_asset(cand)
                if parent_skin:
                    break

        skin_mi = unreal.EditorAssetLibrary.load_asset(skin_mi_path) if unreal.EditorAssetLibrary.does_asset_exist(skin_mi_path) else None
        if not skin_mi and parent_skin:
            asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
            skin_mi = asset_tools.create_asset(
                "MI_JohnAshenSpire_Skin",
                EXPORT_PATH,
                unreal.MaterialInstanceConstant,
                unreal.MaterialInstanceConstantFactoryNew(),
            )
        if skin_mi and parent_skin:
            skin_mi.set_editor_property("parent", parent_skin)
            # Log available parameters on parent_skin for diagnostics and tune subtle Highland warrior skin tone
            mel = unreal.MaterialEditingLibrary
            scalar_names = [str(n) for n in mel.get_scalar_parameter_names(skin_mi)]
            tex_names = [str(n) for n in mel.get_texture_parameter_names(skin_mi)]
            report["skin_mi_parent"] = parent_skin.get_path_name()
            report["skin_mi_scalars"] = scalar_names[:30]
            report["skin_mi_textures"] = tex_names[:30]

            # Bind real Core Data BodyTextures if the parent exposes body albedo/normal/cavity params
            body_bc = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/T_Skin_V1_Body_BC")
            chest_bc = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/T_Skin_V1_Chest_BC")
            body_n = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/SurfaceDetail/T_Chr0005_Body_N")
            body_ca = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/SurfaceDetail/T_Chr0005_Body_Ca")
            chest_n = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/SurfaceDetail/T_Chr0005_Chest_N")
            chest_ca = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/SurfaceDetail/T_Chr0005_Chest_Ca")

            for tn in tex_names:
                tl = tn.lower()
                if "chest" in tl and ("color" in tl or "albedo" in tl or "base" in tl or "bc" in tl) and chest_bc:
                    mel.set_material_instance_texture_parameter_value(skin_mi, tn, chest_bc)
                elif ("color" in tl or "albedo" in tl or "base" in tl or "bc" in tl) and "body" in tl and body_bc:
                    mel.set_material_instance_texture_parameter_value(skin_mi, tn, body_bc)
                elif "chest" in tl and ("normal" in tl or tl.endswith("_n")) and chest_n:
                    mel.set_material_instance_texture_parameter_value(skin_mi, tn, chest_n)
                elif ("normal" in tl or tl.endswith("_n")) and "body" in tl and body_n:
                    mel.set_material_instance_texture_parameter_value(skin_mi, tn, body_n)
                elif "chest" in tl and ("cavity" in tl or "ca" in tl) and chest_ca:
                    mel.set_material_instance_texture_parameter_value(skin_mi, tn, chest_ca)
                elif ("cavity" in tl or "ca" in tl) and "body" in tl and body_ca:
                    mel.set_material_instance_texture_parameter_value(skin_mi, tn, body_ca)

            for sn in scalar_names:
                sl = sn.lower()
                if "showtopunderwear" in sl or "top_underwear" in sl or "bra" in sl:
                    mel.set_material_instance_scalar_parameter_value(skin_mi, sn, 0.0)
                elif "roughness" in sl and "scale" in sl:
                    mel.set_material_instance_scalar_parameter_value(skin_mi, sn, 1.08)

            mel.update_material_instance(skin_mi)
            unreal.EditorAssetLibrary.save_loaded_asset(skin_mi, only_if_is_dirty=False)

        mats = list(full_skm.get_editor_property("materials"))
        changed_slot = False
        for m in mats:
            sname = str(m.material_slot_name)
            cur = m.material_interface
            cur_path = cur.get_path_name() if cur else ""
            if "clay" in cur_path.lower() or "default" in cur_path.lower() or not cur:
                # Prefer any exported body MI first, otherwise our Core Data MI_JohnAshenSpire_Skin!
                chosen = None
                sl = sname.lower()
                for k, mi_obj in exported_mats.items():
                    if ("body" in sl and "body" in k) or ("head" in sl and "head" in k):
                        chosen = mi_obj
                        break
                if not chosen and skin_mi:
                    chosen = skin_mi
                if chosen:
                    m.material_interface = chosen
                    changed_slot = True
            report["fullbody_materials_after"].append({
                "slot": sname,
                "mat": m.material_interface.get_path_name() if m.material_interface else None,
            })
        if changed_slot:
            full_skm.set_editor_property("materials", mats)
            unreal.EditorAssetLibrary.save_loaded_asset(full_skm, only_if_is_dirty=False)

        # Save all exported assets cleanly
        for ap in report["exported_assets"]:
            obj = unreal.EditorAssetLibrary.load_asset(ap)
            if obj:
                unreal.EditorAssetLibrary.save_loaded_asset(obj, only_if_is_dirty=False)

    # Capture real DX12 Lumen studio stills in /Game/Maps/L_LookDevStudio
    if full_skm:
        eal = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        les.load_level("/Game/Maps/L_LookDevStudio")
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

        hidden = []
        for act in eal.get_all_level_actors():
            lbl = act.get_actor_label()
            if "JohnSkinPreview" in lbl:
                eal.destroy_actor(act)
                continue
            if isinstance(act, (unreal.SkeletalMeshActor, unreal.StaticMeshActor)):
                loc = act.get_actor_location()
                if abs(loc.x) < 180.0 and abs(loc.y) < 180.0 and not any(w in lbl for w in ("Floor", "Backdrop", "Wall", "Ground", "Stage", "Plane")):
                    act.set_actor_hidden_in_game(True)
                    act.set_is_temporarily_hidden_in_editor(True)
                    hidden.append(act)

        actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
        actor.set_actor_label("JohnSkinPreview")
        actor.skeletal_mesh_component.set_skeletal_mesh_asset(full_skm)

        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()

        studio_pp = None
        for act in eal.get_all_level_actors():
            if isinstance(act, unreal.PostProcessVolume):
                studio_pp = act
                break

        shots = [
            ("01_front_textured.png", unreal.Vector(0.0, 480.0, 102.0), unreal.Vector(0.0, 0.0, 96.0)),
            ("02_three_quarter_textured.png", unreal.Vector(-250.0, 360.0, 115.0), unreal.Vector(0.0, 0.0, 98.0)),
            ("03_face_chest_closeup.png", unreal.Vector(-35.0, 175.0, 162.0), unreal.Vector(0.0, 0.0, 152.0)),
        ]
        gym.capture_shots(world, OUT_DIR, shots, fov=36.0, pass_token="JOHN_SKIN_CAPTURE_PASS", pp_volume=studio_pp, run_health=False)
        report["captures"] = [os.path.join(OUT_DIR, s[0]) for s in shots]

        eal.destroy_actor(actor)
        for act in hidden:
            act.set_actor_hidden_in_game(False)
            act.set_is_temporarily_hidden_in_editor(False)

    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("JOHN_SKIN_UPGRADE_DONE")


if __name__ == "__main__":
    main()
