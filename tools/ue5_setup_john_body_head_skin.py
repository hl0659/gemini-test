"""Configure real MetaHuman Core Data skin, head, eye, and teeth materials on John AshenSpire
(MHC_JohnAshenSpire_Body + MHC_JohnAshenSpire_Head) and verify in real DX12 Lumen Studio.
"""
import json
import os
import sys
import unreal

sys.path.insert(0, r"e:\AshenSpire\tools\lib")
import ue5_gym_common as gym

OUT_DIR = r"e:\AshenSpire\Saved\QA\JohnAshenSpire\SkinV3"
os.makedirs(OUT_DIR, exist_ok=True)
REPORT_PATH = os.path.join(OUT_DIR, "john_body_head_report.json")

EXPORT_PATH = "/Game/MetaHumans/JohnAshenSpire"
BODY_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_Body"
HEAD_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_Head"
FULLBODY_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_FullBody"
LOCAL_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"
LOCAL_PA_PATH = "/Game/MetaHumans/Common/PA_Ashen_MetaHuman"


def ensure_mi(name, parent_path):
    pkg = f"{EXPORT_PATH}/{name}"
    parent = unreal.EditorAssetLibrary.load_asset(parent_path)
    if not parent:
        return None
    mi = unreal.EditorAssetLibrary.load_asset(pkg) if unreal.EditorAssetLibrary.does_asset_exist(pkg) else None
    if not mi:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, EXPORT_PATH, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()
        )
    mi.set_editor_property("parent", parent)
    return mi


def main():
    report = {
        "body_slots": [],
        "head_slots": [],
        "head_skeleton": None,
        "body_skeleton": None,
        "char_texture_props": {},
        "body_mi_set": [],
        "head_mi_set": [],
        "captures": [],
        "errors": [],
    }

    # Check if MHC_JohnAshenSpire has synthesized face textures stored as properties/subobjects
    char = unreal.load_asset("/Game/Characters/MetaHumans/MHC_JohnAshenSpire.MHC_JohnAshenSpire")
    if char:
        for prop in ("synthesized_face_textures", "internal_collection", "skin_settings", "eyes_settings"):
            try:
                v = char.get_editor_property(prop)
                report["char_texture_props"][prop] = str(v)[:300]
            except Exception:
                pass
        # Also list any Texture2D subobjects inside MHC_JohnAshenSpire package
        try:
            sub_texs = []
            for p in unreal.EditorAssetLibrary.list_assets("/Game/Characters/MetaHumans", recursive=True):
                sub_texs.append(p)
            report["char_dir_assets"] = sub_texs
        except Exception:
            pass

    body_skm = unreal.EditorAssetLibrary.load_asset(BODY_PATH)
    head_skm = unreal.EditorAssetLibrary.load_asset(HEAD_PATH)
    full_skm = unreal.EditorAssetLibrary.load_asset(FULLBODY_PATH)
    local_skel = unreal.EditorAssetLibrary.load_asset(LOCAL_SKEL_PATH)
    local_pa = unreal.EditorAssetLibrary.load_asset(LOCAL_PA_PATH)

    if not body_skm or not head_skm:
        raise RuntimeError("Missing MHC_JohnAshenSpire_Body or Head")

    report["body_skeleton"] = body_skm.get_editor_property("skeleton").get_path_name() if body_skm.get_editor_property("skeleton") else None
    report["head_skeleton"] = head_skm.get_editor_property("skeleton").get_path_name() if head_skm.get_editor_property("skeleton") else None
    report["body_slots"] = [str(m.material_slot_name) for m in body_skm.get_editor_property("materials")]
    report["head_slots"] = [str(m.material_slot_name) for m in head_skm.get_editor_property("materials")]

    # Ensure Body mesh has SK_Ashen_MetaHuman + PA_Ashen_MetaHuman + all 20 RPG sockets!
    if local_skel:
        unreal.AshenPillar2AssetBuilder.assign_skeletal_mesh_skeleton(body_skm, local_skel)
        if local_pa:
            body_skm.set_editor_property("physics_asset", local_pa)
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
                body_skm, sname, bname,
                unreal.Vector(*loc), unreal.Rotator(*rot), unreal.Vector(1.0, 1.0, 1.0)
            )
        # Also make Head's Face_Archetype_Skeleton compatible with SK_Ashen_MetaHuman if needed
        head_skel = head_skm.get_editor_property("skeleton")
        if head_skel and head_skel != local_skel:
            compat = list(local_skel.get_editor_property("compatible_skeletons"))
            if head_skel not in compat:
                compat.append(head_skel)
                local_skel.set_editor_property("compatible_skeletons", compat)
                unreal.EditorAssetLibrary.save_loaded_asset(local_skel, only_if_is_dirty=False)

    # 1. Build MI_JohnAshenSpire_Skin from MI_Body_Baked with real photorealistic male MetaHuman body textures
    mel = unreal.MaterialEditingLibrary
    body_mi = ensure_mi("MI_JohnAshenSpire_Skin", "/MetaHumanCharacter/Lookdev_UHM/Skin/Materials/Baked/MI_Body_Baked")
    if body_mi:
        tex_names = [str(n) for n in mel.get_texture_parameter_names(body_mi)]
        scalar_names = [str(n) for n in mel.get_scalar_parameter_names(body_mi)]

        body_bc = unreal.EditorAssetLibrary.load_asset(f"{EXPORT_PATH}/Textures/T_Body_BaseColor")
        if not body_bc:
            body_bc = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/T_Skin_V1_Body_BC")
        body_n = unreal.EditorAssetLibrary.load_asset(f"{EXPORT_PATH}/Textures/T_Body_Normal")
        if not body_n:
            body_n = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Optional/BodyTextures/SurfaceDetail/T_Chr0005_Body_N")

        tex_map = {
            "Basecolor Baked": body_bc,
            "Basecolor Original": body_bc,
            "Normal Baked": body_n,
            "Normal Original": body_n,
            "Normal LOD Baked": body_n,
        }
        for tn, tobj in tex_map.items():
            if tn in tex_names and tobj:
                mel.set_material_instance_texture_parameter_value(body_mi, tn, tobj)
                report["body_mi_set"].append(f"{tn}={tobj.get_name()}")

        mel.update_material_instance(body_mi)
        unreal.EditorAssetLibrary.save_loaded_asset(body_mi, only_if_is_dirty=False)

        # Assign to MHC_JohnAshenSpire_Body
        bmats = list(body_skm.get_editor_property("materials"))
        for m in bmats:
            m.material_interface = body_mi
        body_skm.set_editor_property("materials", bmats)
        unreal.EditorAssetLibrary.save_loaded_asset(body_skm, only_if_is_dirty=False)

        # Also update FullBody fallback with same clean body_mi
        if full_skm:
            fmats = list(full_skm.get_editor_property("materials"))
            for m in fmats:
                m.material_interface = body_mi
            full_skm.set_editor_property("materials", fmats)
            unreal.EditorAssetLibrary.save_loaded_asset(full_skm, only_if_is_dirty=False)

    # 2. Build Head materials: use MI_Body_Baked as parent for HeadSkin too so it never pops to grey at LOD2+!
    head_mi = ensure_mi("MI_JohnAshenSpire_HeadSkin", "/MetaHumanCharacter/Lookdev_UHM/Skin/Materials/Baked/MI_Body_Baked")
    if head_mi:
        htex_names = [str(n) for n in mel.get_texture_parameter_names(head_mi)]
        head_bc = unreal.EditorAssetLibrary.load_asset(f"{EXPORT_PATH}/Textures/T_HeadLOD1_BaseColor")
        head_n = unreal.EditorAssetLibrary.load_asset(f"{EXPORT_PATH}/Textures/T_HeadLOD1_Normal")
        head_map = {
            "Basecolor Baked": head_bc,
            "Basecolor Original": head_bc,
            "Normal Baked": head_n,
            "Normal Original": head_n,
            "Normal LOD Baked": head_n,
        }
        for tn, tobj in head_map.items():
            if tn in htex_names and tobj:
                mel.set_material_instance_texture_parameter_value(head_mi, tn, tobj)
                report["head_mi_set"].append(f"HeadSkin.{tn}={tobj.get_name()}")
        mel.update_material_instance(head_mi)
        unreal.EditorAssetLibrary.save_loaded_asset(head_mi, only_if_is_dirty=False)

    # Use live procedural MetaHuman iris materials (NOT blank unbaked MI_EyeL_Baked!)
    mat_eye_l = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Materials/MI_Eye_Left_MHC")
    if not mat_eye_l:
        mat_eye_l = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/MI_eye_eyeball_unified_MH_preset_left")
    mat_eye_r = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Materials/MI_Eye_Right_MHC")
    if not mat_eye_r:
        mat_eye_r = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/MI_eye_eyeball_unified_MH_preset_left_right")
    mat_teeth = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Lookdev_UHM/Teeth/Materials/MI_teeth_unified_MH_preset")
    if not mat_teeth:
        mat_teeth = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Lookdev_UHM/Teeth/Materials/Baked/MI_Teeth_Baked")
    mat_lacrimal = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/MI_eye_lacrimal_fluid_unified")
    mat_eye_occ = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/MI_eye_occlusion_unified")
    mat_lashes = unreal.EditorAssetLibrary.load_asset("/MetaHumanCharacter/Materials/MI_Eyelashes_HigherLODs")

    hmats = list(head_skm.get_editor_property("materials"))
    for m in hmats:
        sl = str(m.material_slot_name).lower()
        chosen = None
        if "head" in sl and head_mi:
            chosen = head_mi
        elif "eyeleft" in sl or ("eye" in sl and "_l" in sl):
            chosen = mat_eye_l
        elif "eyeright" in sl or ("eye" in sl and "_r" in sl):
            chosen = mat_eye_r
        elif "teeth" in sl:
            chosen = mat_teeth
        elif "saliva" in sl or "edge" in sl or "lacrimal" in sl or "cartilage" in sl:
            chosen = mat_lacrimal
        elif "shell" in sl or "occlusion" in sl:
            chosen = mat_eye_occ
        elif "lash" in sl:
            chosen = mat_lashes
        if chosen:
            m.material_interface = chosen
            report["head_mi_set"].append(f"{m.material_slot_name} -> {chosen.get_name()}")
    head_skm.set_editor_property("materials", hmats)
    unreal.EditorAssetLibrary.save_loaded_asset(head_skm, only_if_is_dirty=False)

    # 3. Render assembled Body + Head (Head following Body via SetLeaderPoseComponent) in L_LookDevStudio!
    eal = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.load_level("/Game/Maps/L_LookDevStudio")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    hidden = []
    for act in eal.get_all_level_actors():
        lbl = act.get_actor_label()
        if "JohnBodyHeadPreview" in lbl:
            eal.destroy_actor(act)
            continue
        if isinstance(act, (unreal.SkeletalMeshActor, unreal.StaticMeshActor)):
            loc = act.get_actor_location()
            if abs(loc.x) < 180.0 and abs(loc.y) < 180.0 and not any(w in lbl for w in ("Floor", "Backdrop", "Wall", "Ground", "Stage", "Plane")):
                act.set_actor_hidden_in_game(True)
                act.set_is_temporarily_hidden_in_editor(True)
                hidden.append(act)

    body_actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    body_actor.set_actor_label("JohnBodyHeadPreview_Body")
    body_actor.skeletal_mesh_component.set_skeletal_mesh_asset(body_skm)

    head_actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    head_actor.set_actor_label("JohnBodyHeadPreview_Head")
    head_actor.skeletal_mesh_component.set_skeletal_mesh_asset(head_skm)
    head_actor.skeletal_mesh_component.set_leader_pose_component(body_actor.skeletal_mesh_component)

    unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()

    studio_pp = None
    for act in eal.get_all_level_actors():
        if isinstance(act, unreal.PostProcessVolume):
            studio_pp = act
            break

    shots = [
        ("01_front_body_head.png", unreal.Vector(0.0, 480.0, 102.0), unreal.Vector(0.0, 0.0, 96.0)),
        ("02_three_quarter_body_head.png", unreal.Vector(-250.0, 360.0, 115.0), unreal.Vector(0.0, 0.0, 98.0)),
        ("03_face_chest_closeup.png", unreal.Vector(-35.0, 175.0, 162.0), unreal.Vector(0.0, 0.0, 152.0)),
    ]
    gym.capture_shots(world, OUT_DIR, shots, fov=36.0, pass_token="JOHN_BODYHEAD_CAPTURE_PASS", pp_volume=studio_pp, run_health=False)
    report["captures"] = [os.path.join(OUT_DIR, s[0]) for s in shots]

    eal.destroy_actor(head_actor)
    eal.destroy_actor(body_actor)
    for act in hidden:
        act.set_actor_hidden_in_game(False)
        act.set_is_temporarily_hidden_in_editor(False)

    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("JOHN_BODYHEAD_DONE")


if __name__ == "__main__":
    main()
