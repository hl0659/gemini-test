"""Audit MHC_JohnAshenSpire_FullBody skeleton, fingers, materials, & sockets;
set up project-local /Game/MetaHumans/Common/SK_Ashen_MetaHuman compatible with SK_Mannequin;
and capture a real DX12 Lumen 4-view studio sheet of John AshenSpire (6'4" / 193 cm).
"""
import json
import math
import os
import sys
import unreal

sys.path.insert(0, r"e:\AshenSpire\tools\lib")
import ue5_gym_common as gym

OUT_DIR = r"e:\AshenSpire\Saved\QA\JohnAshenSpire"
os.makedirs(OUT_DIR, exist_ok=True)
AUDIT_JSON = os.path.join(OUT_DIR, "john_rig_audit.json")

FULLBODY_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_FullBody"
BODY_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body"
HEAD_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head"
MANNY_SKEL_PATH = "/Game/Characters/Mannequins/Meshes/SK_Mannequin"
LOCAL_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman"
MI_SKIN_PATH = "/Game/MetaHumans/JohnAshenSpire/MI_JohnAshenSpire_Skin"


def main():
    report = {
        "bones_total": 0,
        "finger_bones": [],
        "manny_overlap_count": 0,
        "manny_missing_bones": [],
        "materials": [],
        "compatible_skeleton_added": False,
        "sockets_installed": [],
        "captures": [],
        "errors": [],
    }

    full_skm = unreal.EditorAssetLibrary.load_asset(FULLBODY_PATH)
    if not full_skm:
        raise RuntimeError(f"Missing {FULLBODY_PATH}")

    eal = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.load_level("/Game/Maps/L_LookDevStudio")
    editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    world = editor_sub.get_editor_world()

    # Duplicate engine metahuman_base_skel to project-local SK_Ashen_MetaHuman so we can safely
    # add SK_Mannequin compatibility + our RPG sockets (10 rings, bracelets, earrings, scabbards, weapons)
    orig_skel = full_skm.get_editor_property("skeleton")
    if unreal.EditorAssetLibrary.does_asset_exist(LOCAL_SKEL_PATH):
        local_skel = unreal.EditorAssetLibrary.load_asset(LOCAL_SKEL_PATH)
    else:
        unreal.EditorAssetLibrary.make_directory("/Game/MetaHumans/Common")
        local_skel = unreal.EditorAssetLibrary.duplicate_asset(orig_skel.get_path_name(), LOCAL_SKEL_PATH)

    if local_skel:
        # Assign project-local skeleton to FullBody & Body meshes via our C++ helper
        for p in (FULLBODY_PATH, BODY_PATH):
            m = unreal.EditorAssetLibrary.load_asset(p)
            if m:
                ok = unreal.AshenPillar2AssetBuilder.assign_skeletal_mesh_skeleton(m, local_skel)
                if not ok:
                    report["errors"].append(f"assign_skeletal_mesh_skeleton({p}) returned False")
                unreal.EditorAssetLibrary.save_loaded_asset(m, only_if_is_dirty=False)

        # Assign project-local MetaHuman PhysicsAsset for full ragdoll, knockdown & PhysicsControl!
        local_pa_path = "/Game/MetaHumans/Common/PA_Ashen_MetaHuman"
        if unreal.EditorAssetLibrary.does_asset_exist(local_pa_path):
            local_pa = unreal.EditorAssetLibrary.load_asset(local_pa_path)
        else:
            src_pa = "/MetaHumanCharacter/Body/IdentityTemplate/PHYS_Body"
            if not unreal.EditorAssetLibrary.does_asset_exist(src_pa):
                src_pa = "/Game/Characters/Mannequins/Rigs/PA_Mannequin"
            local_pa = unreal.EditorAssetLibrary.duplicate_asset(src_pa, local_pa_path)
        if local_pa:
            unreal.EditorAssetLibrary.save_loaded_asset(local_pa, only_if_is_dirty=False)
            full_skm.set_editor_property("physics_asset", local_pa)
            unreal.EditorAssetLibrary.save_loaded_asset(full_skm, only_if_is_dirty=False)
            report["physics_asset"] = local_pa.get_path_name()

        # Register SK_Mannequin as a compatible skeleton on SK_Ashen_MetaHuman (and vice-versa!)
        manny_skel = unreal.EditorAssetLibrary.load_asset(MANNY_SKEL_PATH)
        if manny_skel:
            try:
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
                report["compatible_skeleton_added"] = True
            except Exception as ex:
                report["errors"].append(f"compatible_skeleton: {ex}")

        # Install canonical sockets on FullBody SkeletalMesh via C++ helper
        if hasattr(unreal, "AshenPillar2AssetBuilder") and hasattr(unreal.AshenPillar2AssetBuilder, "upsert_skeletal_mesh_socket"):
            socket_defs = [
                # Core combat weapons (matching Manny contract)
                ("weapon_r_socket", "hand_r", (0.0, 0.0, 0.0), (0.0, 22.0, 0.0)),
                ("shield_l_socket", "lowerarm_l", (10.0, 0.0, 6.0), (0.0, 0.0, 0.0)),
                # Holsters (hip + back)
                ("scabbard_hip_l", "pelvis", (-12.0, -16.0, -6.0), (0.0, -35.0, 0.0)),
                ("scabbard_back", "spine_04", (-14.0, 0.0, 8.0), (0.0, 0.0, -38.0)),
                ("shield_back", "spine_04", (-16.0, 0.0, 4.0), (0.0, 0.0, 0.0)),
                # 10 individual ring sockets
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
                # Bracelets, Earrings, Amulet
                ("bracelet_l", "lowerarm_twist_02_l", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
                ("bracelet_r", "lowerarm_twist_02_r", (0.0, 0.0, 0.0), (0.0, 0.0, 0.0)),
                ("earring_l", "head", (0.0, 8.2, 2.0), (0.0, 0.0, 0.0)),
                ("earring_r", "head", (0.0, -8.2, 2.0), (0.0, 0.0, 0.0)),
                ("amulet_socket", "spine_05", (11.0, 0.0, 2.0), (0.0, 0.0, 0.0)),
            ]
            for sname, bname, loc, rot in socket_defs:
                ok = unreal.AshenPillar2AssetBuilder.upsert_skeletal_mesh_socket(
                    full_skm, sname, bname,
                    unreal.Vector(*loc), unreal.Rotator(*rot), unreal.Vector(1.0, 1.0, 1.0)
                )
                if ok:
                    report["sockets_installed"].append(sname)
            unreal.EditorAssetLibrary.save_loaded_asset(full_skm, only_if_is_dirty=False)
        unreal.EditorAssetLibrary.save_loaded_asset(local_skel, only_if_is_dirty=False)

    # Inspect materials currently on FullBody
    mats = full_skm.get_editor_property("materials")
    for i, m in enumerate(mats):
        mi = m.material_interface
        report["materials"].append({
            "slot": str(m.material_slot_name),
            "material": mi.get_path_name() if mi else None,
        })

    # Spawn John AshenSpire in neutral studio to inspect bone list + render 4 turnaround views
    # Temporarily hide existing studio specimen actors near origin so John stands in an empty studio
    hidden_actors = []
    for act in eal.get_all_level_actors():
        lbl = act.get_actor_label()
        if "JohnPreview" in lbl:
            eal.destroy_actor(act)
            continue
        if isinstance(act, (unreal.SkeletalMeshActor, unreal.StaticMeshActor)):
            loc = act.get_actor_location()
            # Keep floor/backdrop/scale-bar far away, hide center hero specimen (e.g. HighlandTroll)
            if abs(loc.x) < 180.0 and abs(loc.y) < 180.0 and ("Floor" not in lbl and "Backdrop" not in lbl and "Wall" not in lbl and "Ground" not in lbl and "Stage" not in lbl and "Plane" not in lbl):
                act.set_actor_hidden_in_game(True)
                act.set_is_temporarily_hidden_in_editor(True)
                hidden_actors.append(act)

    actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
    actor.set_actor_label("JohnPreview_FullBody")
    smc = actor.skeletal_mesh_component
    smc.set_skeletal_mesh_asset(full_skm)

    # Enumerate exact bone names on John AshenSpire
    num_bones = smc.get_num_bones()
    bone_names = [str(smc.get_bone_name(i)) for i in range(num_bones)]
    report["bones_total"] = num_bones
    report["finger_bones"] = [
        b for b in bone_names
        if any(f in b.lower() for f in ("thumb", "index", "middle", "ring", "pinky"))
    ]
    core_manny = [
        "root", "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05",
        "neck_01", "neck_02", "head",
        "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l",
        "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
        "thigh_l", "calf_l", "foot_l", "ball_l",
        "thigh_r", "calf_r", "foot_r", "ball_r",
    ]
    bset = set(bone_names)
    report["manny_overlap_count"] = sum(1 for b in core_manny if b in bset)
    report["manny_missing_bones"] = [b for b in core_manny if b not in bset]

    # Also spawn SKM_Manny_Simple beside him at Y=+110 cm for an exact 6'4" (193cm) vs 5'11" (180cm) height comparison!
    manny_skm = unreal.EditorAssetLibrary.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple")
    manny_actor = None
    if manny_skm:
        manny_actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(105.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, 0.0))
        manny_actor.set_actor_label("JohnPreview_MannyScaleRef")
        manny_actor.skeletal_mesh_component.set_skeletal_mesh_asset(manny_skm)

    # Flush shader/asset compilation before capturing
    if hasattr(unreal, "AshenPillar2AssetBuilder"):
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()

    # Find studio PostProcessVolume so we capture in true neutral 6500K studio exposure
    studio_pp = None
    for act in eal.get_all_level_actors():
        if isinstance(act, unreal.PostProcessVolume):
            studio_pp = act
            break

    # Capture 4 crisp DX12 Lumen studio views: Head-to-Toe Front (+Scale vs Manny), 3/4 Hero, Side Profile, Face/Chest Closeup
    # Note: MetaHuman/Manny meshes face +Y in local space (X is right/left)
    shots = [
        ("01_front_scale_vs_manny.png", unreal.Vector(52.0, 560.0, 102.0), unreal.Vector(52.0, 0.0, 96.0)),
        ("02_three_quarter_hero.png", unreal.Vector(-280.0, 390.0, 115.0), unreal.Vector(0.0, 0.0, 98.0)),
        ("03_side_profile.png", unreal.Vector(-460.0, 0.0, 102.0), unreal.Vector(0.0, 0.0, 96.0)),
        ("04_face_chest_closeup.png", unreal.Vector(-45.0, 195.0, 162.0), unreal.Vector(0.0, 0.0, 154.0)),
    ]
    gym.capture_shots(world, OUT_DIR, shots, fov=36.0, pass_token="JOHN_CAPTURE_PASS", pp_volume=studio_pp, run_health=False)
    report["captures"] = [os.path.join(OUT_DIR, s[0]) for s in shots]

    # Also verify exact 1st-Person Look-Down view (FOV=92, ONLY 'head' hidden, eye +18 cm ahead of mesh center at Z=178 cm)
    if manny_actor:
        manny_actor.set_actor_hidden_in_game(True)
        manny_actor.set_is_temporarily_hidden_in_editor(True)
    smc.hide_bone_by_name("head", unreal.PhysBodyOp.PBO_NONE)
    fp_shots = [
        ("05_fp_lookdown_check.png", unreal.Vector(0.0, 18.0, 178.0), unreal.Vector(0.0, 46.0, 58.0)),
    ]
    gym.capture_shots(world, OUT_DIR, fp_shots, fov=92.0, pass_token="JOHN_FP_LOOKDOWN_PASS", pp_volume=studio_pp, run_health=False)
    smc.un_hide_bone_by_name("head")
    report["captures"].append(os.path.join(OUT_DIR, "05_fp_lookdown_check.png"))

    # Clean up temporary preview actors and restore studio actors
    eal.destroy_actor(actor)
    if manny_actor:
        eal.destroy_actor(manny_actor)
    for act in hidden_actors:
        act.set_actor_hidden_in_game(False)
        act.set_is_temporarily_hidden_in_editor(False)

    with open(AUDIT_JSON, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("JOHN_AUDIT_PASS")


if __name__ == "__main__":
    main()
