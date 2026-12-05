"""Re-export user-sculpted /Game/Characters/MetaHumans/MHC_JohnAshenSpire into gameplay Body + Head meshes,
preserving photorealistic MetaHuman skin/iris materials, SK_Ashen_MetaHuman, PA_Ashen_MetaHuman,
and all 20 RPG sockets (including palm-seated weapon_r_socket & shield_l_socket).
"""
import math
import unreal

MH_OBJ_PATH = "/Game/Characters/MetaHumans/MHC_JohnAshenSpire.MHC_JohnAshenSpire"
EXPORT_PATH = "/Game/MetaHumans/JohnAshenSpire"
BODY_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_Body"
HEAD_PATH = f"{EXPORT_PATH}/MHC_JohnAshenSpire_Head"
LOCAL_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"
LOCAL_PA_PATH = "/Game/MetaHumans/Common/PA_Ashen_MetaHuman"


def main():
    sub = unreal.get_editor_subsystem(unreal.MetaHumanCharacterEditorSubsystem)
    character = unreal.load_asset(MH_OBJ_PATH)
    if not character:
        raise RuntimeError(f"Missing {MH_OBJ_PATH}")
    if not sub.try_add_object_to_edit(character):
        raise RuntimeError("Close MHC_JohnAshenSpire editor tab first (or save & close Unreal Editor) before syncing!")

    try:
        geo_params = unreal.MetaHumanGeometryExportParams()
        geo_params.project_path = EXPORT_PATH
        geo_params.head_skeletal_mesh = True
        geo_params.body_skeletal_mesh = True
        geo_params.full_body_skeletal_mesh = True
        geo_params.overwrite_existing_assets = True
        unreal.MetaHumanCharacterExportBlueprintLibrary.export_geometry(character, geo_params)
    finally:
        if sub.is_object_added_for_editing(character):
            sub.remove_object_to_edit(character)

    eal = unreal.EditorAssetLibrary
    body_skm = eal.load_asset(BODY_PATH)
    head_skm = eal.load_asset(HEAD_PATH)
    local_skel = eal.load_asset(LOCAL_SKEL_PATH)
    local_pa = eal.load_asset(LOCAL_PA_PATH)

    # Re-apply SK_Ashen_MetaHuman + PA_Ashen_MetaHuman + all 20 RPG sockets
    if body_skm and local_skel:
        unreal.AshenPillar2AssetBuilder.assign_skeletal_mesh_skeleton(body_skm, local_skel)
        if local_pa:
            body_skm.set_editor_property("physics_asset", local_pa)

        ang = math.radians(22.0)
        ca, sa = math.cos(ang), math.sin(ang)
        wep_rot = unreal.MathLibrary.make_rotation_from_axes(
            unreal.Vector(-ca, 0.0, -sa),
            unreal.Vector(0.0, -1.0, 0.0),
            unreal.Vector(-sa, 0.0, ca),
        )
        sh_rot = unreal.MathLibrary.make_rotation_from_axes(
            unreal.Vector(1.0, 0.0, 0.0),
            unreal.Vector(0.0, 0.0, -1.0),
            unreal.Vector(0.0, 1.0, 0.0),
        )
        unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(body_skm, "weapon_r_socket", "hand_r", unreal.Vector(-9.8, 4.2, -0.4), wep_rot, unreal.Vector(1, 1, 1))
        unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(body_skm, "shield_l_socket", "lowerarm_l", unreal.Vector(13.2, 0.0, 7.8), sh_rot, unreal.Vector(1, 1, 1))

        extra_sockets = [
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
        for sname, bname, loc, rot in extra_sockets:
            unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
                body_skm, sname, bname, unreal.Vector(*loc), unreal.Rotator(*rot), unreal.Vector(1, 1, 1)
            )

        body_mi = eal.load_asset(f"{EXPORT_PATH}/MI_JohnAshenSpire_Skin")
        if body_mi:
            bmats = list(body_skm.get_editor_property("materials"))
            for m in bmats:
                m.material_interface = body_mi
            body_skm.set_editor_property("materials", bmats)
        eal.save_loaded_asset(body_skm, only_if_is_dirty=False)

    # Re-apply photorealistic Head/Eye/Teeth materials
    if head_skm:
        head_mi = eal.load_asset(f"{EXPORT_PATH}/MI_JohnAshenSpire_HeadSkin")
        mat_eye_l = eal.load_asset("/MetaHumanCharacter/Materials/MI_Eye_Left_MHC")
        mat_eye_r = eal.load_asset("/MetaHumanCharacter/Materials/MI_Eye_Right_MHC")
        mat_teeth = eal.load_asset("/MetaHumanCharacter/Lookdev_UHM/Teeth/Materials/MI_teeth_unified_MH_preset")
        mat_lacrimal = eal.load_asset("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/MI_eye_lacrimal_fluid_unified")
        mat_eye_occ = eal.load_asset("/MetaHumanCharacter/Lookdev_UHM/Eye/Materials/MI_eye_occlusion_unified")
        mat_lashes = eal.load_asset("/MetaHumanCharacter/Materials/MI_Eyelashes_HigherLODs")
        hmats = list(head_skm.get_editor_property("materials"))
        for m in hmats:
            sl = str(m.material_slot_name).lower()
            if "head" in sl and head_mi:
                m.material_interface = head_mi
            elif "eyeleft" in sl and mat_eye_l:
                m.material_interface = mat_eye_l
            elif "eyeright" in sl and mat_eye_r:
                m.material_interface = mat_eye_r
            elif "teeth" in sl and mat_teeth:
                m.material_interface = mat_teeth
            elif ("saliva" in sl or "edge" in sl or "lacrimal" in sl or "cartilage" in sl) and mat_lacrimal:
                m.material_interface = mat_lacrimal
            elif ("shell" in sl or "occlusion" in sl) and mat_eye_occ:
                m.material_interface = mat_eye_occ
            elif "lash" in sl and mat_lashes:
                m.material_interface = mat_lashes
        head_skm.set_editor_property("materials", hmats)
        eal.save_loaded_asset(head_skm, only_if_is_dirty=False)

    unreal.log("JOHN_SYNC_FROM_MHC_PASS")


if __name__ == "__main__":
    main()
