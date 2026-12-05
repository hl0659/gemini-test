"""
Ashen Spire — Step 3 Visual Verification & Rule 6 Dense 8-FPS Motion Contact Sheet
----------------------------------------------------------------------------------
Spawns real AAshenCharacter + AAshenEnemyCharacter (or SkeletalMeshActors driven by our
compiled UE 5.9 Mutable CO_Ashen_Hero_Base + Chaos Cloth Cloak + Physical Forma Scabbard)
inside /Game/Maps/L_LookDevStudio and /Game/Maps/L_DungeonGym, captures:
  1. Step3_Final_AB_Full.png & Step3_Final_AB_Closeup.png (Neutral 6500K DX12 Studio A/B)
  2. Step3_ArmoredRun_SplitScreen.mp4 + 8-FPS dense contact sheet (Rule 6 verification!)
  3. Step3_ArmoredSlash_SplitScreen.mp4 + 8-FPS dense contact sheet (Rule 6 verification!)
"""
import os
import sys
import time
import subprocess
import unreal

sys.path.insert(0, r"e:\AshenSpire\tools\lib")
import ue5_gym_common as gym

OUT_DIR = r"e:\AshenSpire\Saved\QA\Step3"
os.makedirs(OUT_DIR, exist_ok=True)


def make_8fps_sheet(mp4_path, out_png):
    if not os.path.exists(mp4_path):
        return
    cmd = [
        "ffmpeg", "-y", "-i", mp4_path,
        "-vf", "fps=8,scale=640:-1,tile=4x4",
        "-frames:v", "1",
        out_png
    ]
    subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=False)


def main():
    # 1. Load Neutral 6500K Look-Dev Studio for authoritative calibrated A/B + Mutable proof
    unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/L_LookDevStudio")
    world = unreal.EditorLevelLibrary.get_editor_world()
    subsys = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

    pp_vol = None
    for a in list(subsys.get_all_level_actors()):
        if isinstance(a, unreal.PostProcessVolume):
            pp_vol = a
        elif isinstance(a, unreal.SkeletalMeshActor) or any(k in a.get_actor_label() for k in ("Troll", "Guardian", "Hound", "Hero", "Target", "Enemy")):
            subsys.destroy_actor(a)

    # 0. Calibrate MI_Ashen_StarterGambeson_Meshy to Floor 1 Color & Value Bible (warm bone-linen sleeves, grounded slate-olive quilting)
    gamb_mi = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterMeshy/MI_Ashen_StarterGambeson_Meshy")
    if gamb_mi:
        mel = unreal.MaterialEditingLibrary
        mel.set_material_instance_vector_parameter_value(gamb_mi, "AlbedoTint", unreal.LinearColor(0.90, 0.85, 0.76, 1.0))
        mel.set_material_instance_scalar_parameter_value(gamb_mi, "AlbedoGain", 0.48)
        mel.set_material_instance_scalar_parameter_value(gamb_mi, "CreviceDarken", 0.32)
        mel.set_material_instance_scalar_parameter_value(gamb_mi, "AOStrength", 1.0)
        mel.set_material_instance_scalar_parameter_value(gamb_mi, "RoughnessBias", 0.08)
        mel.set_material_instance_scalar_parameter_value(gamb_mi, "Desaturation", 0.14)
        mel.update_material_instance(gamb_mi)
        unreal.EditorAssetLibrary.save_loaded_asset(gamb_mi, False)

    co = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/Mutable/CO_Ashen_Hero_Base")
    if co and not co.is_compiled():
        unreal.CustomizableObjectEditorFunctionLibrary.compile_customizable_object_synchronously(
            co,
            unreal.CustomizableObjectOptimizationLevel.NONE,
            unreal.CustomizableObjectTextureCompression.FAST,
            False
        )
    unreal.log(f"STUDIO_CO_STATUS: valid={co is not None} compiled={co.is_compiled() if co else False}")
    john_body = unreal.EditorAssetLibrary.load_asset("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body")
    john_head = unreal.EditorAssetLibrary.load_asset("/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head")
    skm_gamb  = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterMeshy/SKM_Gear_Meshy_Gambeson_John")
    skm_rog_c = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Chest_John")
    skm_pants = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Pants_John")
    skm_boots = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Boots_John")
    skm_glov  = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Gloves_John")
    skm_shld  = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Shoulders_John")
    skm_cloak = unreal.EditorAssetLibrary.load_asset("/Game/Art/Gear/StarterROG/SKM_Gear_ROG_Cloak_John")
    sm_scab   = unreal.EditorAssetLibrary.load_asset("/Game/Art/Meshes/Weapons/SM_Gear_StarterScabbard_01")
    sm_sword  = unreal.EditorAssetLibrary.load_asset("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01")
    idle_anim = unreal.EditorAssetLibrary.load_asset("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Neutral_Stand_Idle_Loop")
    block_anim = unreal.EditorAssetLibrary.load_asset("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_BlockIdle")
    run_anim  = unreal.EditorAssetLibrary.load_asset("/Game/Art/Animations/JohnAshenSpire/Locomotion/A_John_Relaxed_Run_Loop_F")
    slash_anim = unreal.EditorAssetLibrary.load_asset("/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Slash_03")

    def spawn_mutable_or_modular_john(loc, yaw, chest_opt, with_shoulders, with_cloak, sheathed, label, anim_seq=None, anim_t=0.35):
        b_act = subsys.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
        b_act.set_actor_label(f"{label}_Body")
        bc = b_act.skeletal_mesh_component
        bc.set_skeletal_mesh_asset(john_body)

        used_mutable = False
        if co and co.is_compiled():
            inst = co.create_instance()
            if inst:
                inst.set_int_parameter_selected_option("Chest", chest_opt)
                inst.set_int_parameter_selected_option("Legs", "ROG_Pants")
                inst.set_int_parameter_selected_option("Feet", "ROG_Boots")
                inst.set_int_parameter_selected_option("Hands", "ROG_Gloves")
                inst.set_int_parameter_selected_option("Shoulders", "ROG_Shoulders" if with_shoulders else "None")
                inst.update_skeletal_mesh_async(True, True)
                # Pump both wall-clock async UE::Tasks background worker AND CoreTicker so Mutable finishes cleanly!
                gen_mesh = None
                for step_i in range(60):
                    time.sleep(0.025)
                    unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, 0.025)
                    cand = None
                    try:
                        cand = inst.get_skeletal_mesh_component_skeletal_mesh("Body")
                    except Exception:
                        pass
                    if not cand:
                        try:
                            cand = inst.get_component_mesh_skeletal_mesh("Body")
                        except Exception:
                            pass
                    if cand and cand != john_body:
                        gen_mesh = cand
                        unreal.log(f"STUDIO_MUTABLE_USED: {label} step={step_i} mesh={gen_mesh.get_name()} mats={gen_mesh.get_num_materials()}")
                        break
                if gen_mesh and gen_mesh != john_body:
                    bc.set_skeletal_mesh_asset(gen_mesh)
                    used_mutable = True
                else:
                    unreal.log_warning(f"STUDIO_MUTABLE_FALLBACK: {label} has_any={inst.has_any_skeletal_mesh()} comps={inst.get_component_names()}")

        if not used_mutable:
            # Modular LeaderPose assembly
            chest_skm = skm_gamb if chest_opt == "Meshy_Gambeson" else skm_rog_c
            slots = [skm_pants, skm_boots, chest_skm, skm_glov]
            if with_shoulders:
                slots.append(skm_shld)
            for g in slots:
                if not g:
                    continue
                ga = subsys.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
                ga.set_actor_label(f"{label}_{g.get_name()}")
                gc = ga.skeletal_mesh_component
                gc.set_skeletal_mesh_asset(g)
                gc.set_leader_pose_component(bc)

        if anim_seq:
            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(bc, anim_seq, anim_t)

        # Head driven by C++ UAshenMetaHumanHeadAnimInstance (CopyPoseFromMesh -> Face_Archetype_Skeleton stays welded during Slash!)
        h_act = subsys.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
        h_act.set_actor_label(f"{label}_Head")
        hc = h_act.skeletal_mesh_component
        hc.set_skeletal_mesh_asset(john_head)
        h_act.attach_to_component(bc, unreal.Name(), unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
        hc.set_leader_pose_component(None)
        hc.set_update_animation_in_editor(True)
        hc.set_animation_mode(unreal.AnimationMode.ANIMATION_BLUEPRINT)
        hc.set_anim_instance_class(unreal.AshenMetaHumanHeadAnimInstance.static_class())
        if hasattr(hc, "init_anim"):
            hc.init_anim(True)

        # Dedicated Chaos Cloth Cloak
        if with_cloak and skm_cloak:
            ca = subsys.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
            ca.set_actor_label(f"{label}_ChaosCloak")
            cc = ca.skeletal_mesh_component
            cc.set_skeletal_mesh_asset(skm_cloak)
            cc.set_leader_pose_component(bc, True)

        # Physical Forma Hip Scabbard + optional sheathed sword (MOVABLE mobility required for StaticMeshActor attach!)
        if sm_scab:
            sa = subsys.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
            sa.set_actor_label(f"{label}_HipScabbard")
            sa.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            sa.static_mesh_component.set_static_mesh(sm_scab)
            sa.attach_to_component(bc, "scabbard_hip_l", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
            sa.set_actor_relative_location(unreal.Vector(0.0, 0.0, 0.0), False, False)
            sa.set_actor_relative_rotation(unreal.Rotator(0.0, 0.0, 0.0), False, False)
            if sheathed and sm_sword:
                sw = subsys.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*loc), unreal.Rotator(0.0, 0.0, yaw))
                sw.set_actor_label(f"{label}_SheathedSword")
                sw.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
                sw.static_mesh_component.set_static_mesh(sm_sword)
                sw.attach_to_component(sa.static_mesh_component, unreal.Name(), unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
                sw.set_actor_relative_location(unreal.Vector(0.0, 0.0, 14.8), False, False)
                sw.set_actor_relative_rotation(unreal.Rotator(0.0, 180.0, 0.0), False, False)

        if anim_seq:
            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(bc, anim_seq, anim_t)
            hc.set_update_animation_in_editor(True)
            hc.tick_animation(0.016, False) if hasattr(hc, "tick_animation") else None

        return bc

    # Left (Y=-72): Calibrated ROG Scout Set + Shoulders + Chaos Cloth Cloak + Sheathed Forma Scabbard
    spawn_mutable_or_modular_john((0, -72, 0), -90.0, "ROG_ScoutTunic", True,  True,  True,  "CalibA_ROG", idle_anim, 0.35)
    # Center (Y=+18): Tailored Meshy Quilted Gambeson + Chaos Cloth Cloak + Sheathed Forma Scabbard + Drawn Heater Shield check!
    bc_hero = spawn_mutable_or_modular_john((0, +18, 0), -90.0, "Meshy_Gambeson", False, True,  True,  "CalibB_Meshy_Front", idle_anim, 0.35)
    # Right (Y=+108): Combat Guard pose (facing +X) showing upright Heater Shield + forearm through strap + hand on handle + outer-left Hip Scabbard!
    bc_side = spawn_mutable_or_modular_john((0, +108, 0), -90.0, "Meshy_Gambeson", False, True, True, "CalibB_Meshy_Back", block_anim or idle_anim, 0.25)
    sm_shield_prev = unreal.EditorAssetLibrary.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")
    if sm_shield_prev and bc_side:
        sh_prev = subsys.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, +108, 0), unreal.Rotator(0, 0, -90))
        sh_prev.set_actor_label("CalibB_Meshy_Back_ShieldCheck")
        sh_prev.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        sh_prev.static_mesh_component.set_static_mesh(sm_shield_prev)
        sh_prev.attach_to_component(bc_side, "shield_l_socket", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
        sh_prev.set_actor_relative_scale3d(unreal.Vector(0.86, 0.86, 0.86))

    # Thorough shader/texture/Mutable warmup (eliminates checkerboard shader compile on Shot 1!)
    for _ in range(3):
        unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
        unreal.AshenPillar2AssetBuilder.advance_world_for_video_capture(world, 0.05)
    gym.capture_shots(world, OUT_DIR, [("_warmup_discard.png", (420, +18, 108), (0, +18, 96))], fov=44.0, pp_volume=pp_vol, run_health=False)
    unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
    if os.path.exists(os.path.join(OUT_DIR, "_warmup_discard.png")):
        os.remove(os.path.join(OUT_DIR, "_warmup_discard.png"))

    shots = [
        ("Step3_Final_AB_Full.png",            (430, +18, 106),  (0, +18, 96)),
        ("Step3_Final_AB_Closeup.png",         (165, -27, 138),  (0, -27, 128)),
        ("Step3_Shield_Scabbard_Closeup.png",  (250, +170, 122), (45, +115, 108)),
        ("Step3_Shield_RearStrap_Closeup.png", (-30, +210, 132), (75, +135, 120)),
        ("Step3_Scabbard_LeftSide_Closeup.png",(55, -80, 96),    (0, +18, 86)),
    ]
    gym.capture_shots(world, OUT_DIR, shots, fov=44.0, pp_volume=pp_vol, run_health=False, pass_token="STEP3_STUDIO_AB_PASS")

    # 2. Capture 8-FPS Dense Motion Contact Sheets on Armored Hero (Run + Slash) for Rule 6 verification!
    # Destroy static Studio A/B actors and spawn one clean motion hero (identical to verified _test_head_render setup!)
    for a in list(subsys.get_all_level_actors()):
        lbl = a.get_actor_label()
        if lbl.startswith("CalibA_ROG") or lbl.startswith("CalibB_Meshy"):
            subsys.destroy_actor(a)

    bc_hero = spawn_mutable_or_modular_john((0, 0, 0), -90.0, "Meshy_Gambeson", False, True, True, "MotionHero", anim_seq=None)
    unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()

    if run_anim:
        unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(bc_hero, run_anim, 0.0)
        mp4_run = os.path.join(OUT_DIR, "Step3_ArmoredRun_SplitScreen.mp4")
        gym.capture_splitscreen_video_clip(
            world, mp4_run,
            unreal.Vector(345, 0, 114), unreal.Vector(345, 0, 114), unreal.Vector(0, 0, 102),
            unreal.Vector(0, 345, 114), unreal.Vector(0, 345, 114), unreal.Vector(0, 0, 102),
            num_frames=48, fps=24, panel_w=640, panel_h=360, fov_a=44.0, fov_b=44.0
        )
        make_8fps_sheet(mp4_run, os.path.join(OUT_DIR, "Step3_ArmoredRun_8fps_Sheet.png"))

    if slash_anim:
        # Remove sheathed sword from scabbard while longsword is drawn in right hand!
        for a in list(subsys.get_all_level_actors()):
            if a.get_actor_label() == "MotionHero_SheathedSword":
                subsys.destroy_actor(a)
        # Equip drawn sword on weapon_r_socket & shield on shield_l_socket
        sm_shield = unreal.EditorAssetLibrary.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")
        if sm_sword:
            sw_drawn = subsys.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, -90))
            sw_drawn.set_actor_label("Hero_DrawnSword")
            sw_drawn.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            sw_drawn.static_mesh_component.set_static_mesh(sm_sword)
            sw_drawn.attach_to_component(bc_hero, "weapon_r_socket", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
        if sm_shield:
            sh_drawn = subsys.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, -90))
            sh_drawn.set_actor_label("Hero_DrawnShield")
            sh_drawn.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
            sh_drawn.static_mesh_component.set_static_mesh(sm_shield)
            sh_drawn.attach_to_component(bc_hero, "shield_l_socket", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
            sh_drawn.set_actor_relative_scale3d(unreal.Vector(0.86, 0.86, 0.86))

        unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(bc_hero, slash_anim, 0.0)
        mp4_slash = os.path.join(OUT_DIR, "Step3_ArmoredSlash_SplitScreen.mp4")
        gym.capture_splitscreen_video_clip(
            world, mp4_slash,
            unreal.Vector(345, 0, 118), unreal.Vector(345, 0, 118), unreal.Vector(0, 0, 104),
            unreal.Vector(0, 345, 118), unreal.Vector(0, 345, 118), unreal.Vector(0, 0, 104),
            num_frames=48, fps=24, panel_w=640, panel_h=360, fov_a=44.0, fov_b=44.0
        )
        make_8fps_sheet(mp4_slash, os.path.join(OUT_DIR, "Step3_ArmoredSlash_8fps_Sheet.png"))

    print("STEP3_VISUAL_VERIFY_ALL_DONE", flush=True)


if __name__ == "__main__":
    main()
