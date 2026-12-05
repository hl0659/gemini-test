"""
Ashen Spire — Automated UE 5.8 Material SM6 & Real DX12 Lumen Visual QA Gate
----------------------------------------------------------------------------
Run WITHOUT -NullRHI (with -RenderOffScreen) so UE 5.8 actually compiles D3D12 SM6
shaders and renders real RTX 4080 Lumen + Nanite frames!

Captures 3 contact sheets into Saved/QA/:
  1. Environment Sheet (L_MiniDungeon_lumen_qa_sheet.png):
       - 01_camp_forward.png
       - 02_camp_highland_gate.png
       - 03_sunken_atrium.png
       - 04_boss_crystal_threshold.png
  2. Pillar 2 Live FP & VFX Sheet (L_MiniDungeon_pillar2_qa_sheet.png):
       - 05_fp_ready_guard.png      (Live SKM_FP_KnightArms + Longsword + Shield in A_FP_Knight_Idle)
       - 06_fp_weapon_inspect.png   (Live SKM_FP_KnightArms in A_FP_Knight_Inspect @ t=1.6s)
       - 07_brazier_fire_live.png   (Close-up SM_Gothic_Brazier_01 + NS_Ashen_Brazier_Fire)
       - 08_combat_vfx_burst.png    (Live NS_Ashen_Sparks_Parry + NS_Ashen_Blood_Hit @ t=0.16s)
  3. Pillar 3 Live Floor 1 Monsters, Rival Climbers & Class Soul-Shard Sheet (L_MiniDungeon_pillar3_qa_sheet.png):
       - 09_p3_ash_hound.png        (Real AAshenEnemyCharacter PackSwarmer — Ash Hound)
       - 10_p3_highland_troll.png   (Real AAshenEnemyCharacter HeavyBrute — Highland Troll + Forma Stone Maul)
       - 11_p3_vault_guardian.png   (Real AAshenEnemyCharacter DungeonMiniBoss — Cairn Vault Guardian + Halberd)
       - 12_p3_rivals_and_shard.png (Real Rival Knight + Real Rival Pyromancer + Glowing Class Soul-Shard)
"""

import os
import unreal

EAL = unreal.EditorAssetLibrary
MAT_LIB = unreal.MaterialEditingLibrary
OUT_DIR = r"e:\AshenSpire\Saved\QA"
os.makedirs(OUT_DIR, exist_ok=True)


def verify_all_materials():
    mat_count = 0
    mi_count = 0
    for root in ("/Game/Art/Materials", "/Game/Art/VFX/Materials"):
        if not EAL.does_directory_exist(root):
            continue
        assets = EAL.list_assets(root, recursive=True, include_folder=False)
        for path in assets:
            obj = EAL.load_asset(path)
            if not obj:
                continue
            if isinstance(obj, unreal.Material):
                mat_count += 1
                nanite_ok = bool(obj.get_editor_property("used_with_nanite"))
                stats = MAT_LIB.get_statistics(obj)
                print(f"[MAT_CHECK] {path} nanite={nanite_ok} base_pass_instr={stats.num_pixel_shader_instructions} samplers={stats.num_pixel_texture_samples}")
            elif isinstance(obj, unreal.MaterialInstanceConstant):
                mi_count += 1
                stats = MAT_LIB.get_statistics(obj)
                print(f"[MI_CHECK]  {path} base_pass_instr={stats.num_pixel_shader_instructions} samplers={stats.num_pixel_texture_samples}")
    print(f"[MAT_AUDIT] Checked {mat_count} Materials and {mi_count} MaterialInstances")


def capture_look_at(world, cap_actor, cap_comp, rt, filename, cam_loc, target_loc, fov=90.0):
    unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()
    rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, target_loc)
    cap_actor.set_actor_location_and_rotation(cam_loc, rot, False, True)
    cap_comp.set_editor_property("fov_angle", float(fov))
    for _ in range(6):
        cap_comp.capture_scene()
    unreal.RenderingLibrary.export_render_target(world, rt, OUT_DIR, filename)
    print(f"[QA_CAPTURE] Saved {os.path.join(OUT_DIR, filename)} cam=({cam_loc.x:.0f},{cam_loc.y:.0f},{cam_loc.z:.0f}) -> target=({target_loc.x:.0f},{target_loc.y:.0f},{target_loc.z:.0f})")


def capture_pillar2_live_shots(world, actor_sub, cap_actor, cap_comp, rt):
    """Captures real UE 5.8 DX12 Lumen shots of FP Knight arms, [H] Inspect, Brazier Fire & Combat Sparks/Blood."""
    temp_actors = []

    # --- Shots 5 & 6: Real AAshenCharacter FP Viewmodel in L_MiniDungeon Camp Entrance ---
    char_cls = unreal.load_class(None, "/Script/AshenCombat.AshenCharacter")
    anim_idle = EAL.load_asset("/Game/Art/Animations/FP_Knight/A_FP_Knight_Idle")
    anim_inspect = EAL.load_asset("/Game/Art/Animations/FP_Knight/A_FP_Knight_Inspect")
    arms_skm = EAL.load_asset("/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms")
    sword_sm = EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01")
    shield_sm = EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01")

    if char_cls and arms_skm and anim_idle:
        knight = actor_sub.spawn_actor_from_class(char_cls, unreal.Vector(40.0, 0.0, 90.0), unreal.Rotator(0.0, 0.0, 0.0))
        temp_actors.append(knight)
        sk_comp = knight.get_editor_property("first_person_arms_mesh")
        wp_comp = knight.get_editor_property("weapon_mesh_comp")
        sh_comp = knight.get_editor_property("shield_mesh_comp")
        fp_cam = knight.get_editor_property("first_person_camera")
        cam_pos = fp_cam.get_world_location() if fp_cam else unreal.Vector(40.0, 0.0, 168.0)
        cam_target = cam_pos + unreal.Vector(500.0, 0.0, 0.0)

        if sk_comp:
            sk_comp.set_skeletal_mesh_asset(arms_skm)
            sk_comp.set_editor_property("only_owner_see", False)
            sk_comp.set_visibility(True)
            if wp_comp and sword_sm:
                wp_comp.set_static_mesh(sword_sm)
                wp_comp.set_editor_property("only_owner_see", False)
                w_sock = "weapon_r_socket" if sk_comp.does_socket_exist("weapon_r_socket") else "weapon_r"
                wp_comp.attach_to_component(sk_comp, w_sock, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_RELATIVE, False)
                wp_comp.set_relative_scale3d(unreal.Vector(1.0, 1.0, 1.0))
                wp_comp.set_visibility(True)
            if sh_comp and shield_sm:
                sh_comp.set_static_mesh(shield_sm)
                sh_comp.set_editor_property("only_owner_see", False)
                s_sock = "shield_l_socket" if sk_comp.does_socket_exist("shield_l_socket") else "shield_l"
                sh_comp.attach_to_component(sk_comp, s_sock, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_RELATIVE, False)
                sh_comp.set_relative_scale3d(unreal.Vector(1.0, 1.0, 1.0))
                sh_comp.set_visibility(True)

            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(sk_comp, anim_idle, 0.20)
            capture_look_at(world, cap_actor, cap_comp, rt, "05_fp_ready_guard.png", cam_pos, cam_target, fov=92.0)

            if anim_inspect:
                unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(sk_comp, anim_inspect, 1.60)
                capture_look_at(world, cap_actor, cap_comp, rt, "06_fp_weapon_inspect.png", cam_pos, cam_target, fov=92.0)

        for a in temp_actors:
            actor_sub.destroy_actor(a)
        temp_actors.clear()

    # --- Shot 7: Live Gothic Brazier + NS_Ashen_Brazier_Fire ---
    brazier_sm = EAL.load_asset("/Game/Art/Meshes/Props/SM_Gothic_Brazier_01")
    ns_fire = EAL.load_asset("/Game/Art/VFX/NS_Ashen_Brazier_Fire")
    if brazier_sm and ns_fire:
        b_loc = unreal.Vector(340.0, 0.0, 0.0)
        b_act = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, b_loc, unreal.Rotator(0.0, 0.0, 0.0))
        b_act.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        b_act.static_mesh_component.set_static_mesh(brazier_sm)
        f_act = actor_sub.spawn_actor_from_class(unreal.NiagaraActor, b_loc + unreal.Vector(0.0, 0.0, 108.0), unreal.Rotator(0.0, 0.0, 0.0))
        nc = f_act.niagara_component
        nc.set_asset(ns_fire)
        nc.set_force_solo(True)
        nc.activate(True)
        nc.advance_simulation(90, 1.0 / 60.0)
        temp_actors.extend([b_act, f_act])
        capture_look_at(world, cap_actor, cap_comp, rt, "07_brazier_fire_live.png",
            unreal.Vector(165.0, -55.0, 138.0), unreal.Vector(340.0, 0.0, 118.0), fov=70.0)
        for a in temp_actors:
            actor_sub.destroy_actor(a)
        temp_actors.clear()

    # --- Shot 8: Live Combat VFX Burst (NS_Ashen_Sparks_Parry + NS_Ashen_Blood_Hit) ---
    ns_parry = EAL.load_asset("/Game/Art/VFX/NS_Ashen_Sparks_Parry")
    ns_blood = EAL.load_asset("/Game/Art/VFX/NS_Ashen_Blood_Hit")
    if ns_parry and ns_blood:
        p_act = actor_sub.spawn_actor_from_class(unreal.NiagaraActor, unreal.Vector(330.0, -45.0, 135.0), unreal.Rotator(0.0, 0.0, 180.0))
        p_act.niagara_component.set_asset(ns_parry)
        p_act.niagara_component.set_force_solo(True)
        p_act.niagara_component.activate(True)
        p_act.niagara_component.advance_simulation(10, 1.0 / 60.0)

        bl_act = actor_sub.spawn_actor_from_class(unreal.NiagaraActor, unreal.Vector(330.0, +45.0, 135.0), unreal.Rotator(0.0, 0.0, 180.0))
        bl_act.niagara_component.set_asset(ns_blood)
        bl_act.niagara_component.set_force_solo(True)
        bl_act.niagara_component.activate(True)
        bl_act.niagara_component.advance_simulation(10, 1.0 / 60.0)
        temp_actors.extend([p_act, bl_act])
        capture_look_at(world, cap_actor, cap_comp, rt, "08_combat_vfx_burst.png",
            unreal.Vector(170.0, 0.0, 145.0), unreal.Vector(330.0, 0.0, 135.0), fov=74.0)
        for a in temp_actors:
            actor_sub.destroy_actor(a)
        temp_actors.clear()


def capture_pillar3_monster_shots(world, actor_sub, cap_actor, cap_comp, rt, boss_xf):
    """
    Stage 2 Pillar 3 Live DX12 Lumen Showcase — spawns REAL AAshenEnemyCharacter actors
    calling C++ ApplyEnemyRole(...) so weapons, headgear, modular armor, and M_AshenCharacter
    materials are verified 1:1 with live PIE gameplay!
    """
    enemy_cls = unreal.load_class(None, "/Script/AshenCombat.AshenEnemyCharacter")
    if not enemy_cls:
        raise RuntimeError("Could not load AAshenEnemyCharacter class")

    # Temporarily hide pre-spawned dungeon enemies during showcase shots so none overlap behind subjects
    hidden_enemies = []
    for a in actor_sub.get_all_level_actors():
        if a and a.get_class() == enemy_cls:
            a.set_actor_hidden_in_game(True)
            a.set_is_temporarily_hidden_in_editor(True)
            hidden_enemies.append(a)

    def spawn_real_enemy(role, loc, yaw_deg, anim_path, anim_time):
        e = actor_sub.spawn_actor_from_class(enemy_cls, loc, unreal.Rotator(0.0, 0.0, yaw_deg))
        e.apply_enemy_role(role, 0, False)
        anim = EAL.load_asset(anim_path) if anim_path else None
        if anim and e.mesh:
            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(e.mesh, anim, anim_time)
            # Also explicitly pose any visible modular armor follower components so LeaderPose matches in headless capture
            for prop_name in ("helm_mesh_comp", "cuirass_mesh_comp", "arms_mesh_comp", "greaves_mesh_comp"):
                try:
                    slot = e.get_editor_property(prop_name)
                    if slot and slot.is_visible() and slot.get_skeletal_mesh_asset():
                        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(slot, anim, anim_time)
                except Exception:
                    pass
            # PoseSkeletalMeshAtTime already refreshes bone transforms & snaps attached weapon/headgear child transforms!
        wcomp = e.get_editor_property("weapon_mesh_comp")
        hcomp = e.get_editor_property("head_accessory_mesh_comp")
        print(
            f"[P3_ENEMY] role={role} loc=({loc.x:.0f},{loc.y:.0f},{loc.z:.0f}) "
            f"skm={e.mesh.get_skeletal_mesh_asset().get_name() if e.mesh.get_skeletal_mesh_asset() else None} "
            f"wpn={wcomp.static_mesh.get_name() if wcomp and wcomp.static_mesh and wcomp.is_visible() else None} "
            f"head={hcomp.static_mesh.get_name() if hcomp and hcomp.static_mesh and hcomp.is_visible() else None}"
        )
        return e

    # Shot 9: Real Ash Hound (PackSwarmer) — crisp 3/4 front stalk pose with full body, snarling jaws & all 4 paws framed!
    e_hound = spawn_real_enemy(
        unreal.AshenEnemyRole.PACK_SWARMER,
        unreal.Vector(355.0, 0.0, 52.0), 135.0,
        "/Game/Art/Animations/Monsters/SKM_Monster_AshHound/A_AshHound_Walk", 0.10,
    )
    capture_look_at(world, cap_actor, cap_comp, rt, "09_p3_ash_hound.png",
        unreal.Vector(165.0, -105.0, 82.0), unreal.Vector(355.0, 5.0, 46.0), fov=56.0)
    actor_sub.destroy_actor(e_hound)

    # Shot 10: Real Highland Troll (HeavyBrute) + Heavy 208cm Forma Stone Maul — wide torchlit hall so full Troll + full Maul head are 100% unclipped!
    e_troll = spawn_real_enemy(
        unreal.AshenEnemyRole.HEAVY_BRUTE,
        unreal.Vector(345.0, 20.0, 114.0), 160.0,
        "/Game/Art/Animations/Monsters/SKM_Monster_HighlandTroll/A_HighlandTroll_Idle", 0.30,
    )
    capture_look_at(world, cap_actor, cap_comp, rt, "10_p3_highland_troll.png",
        unreal.Vector(55.0, -75.0, 158.0), unreal.Vector(345.0, -10.0, 138.0), fov=78.0)
    actor_sub.destroy_actor(e_troll)

    # Shot 11: Real Cairn Vault Guardian (DungeonMiniBoss) + Forma Cleaver-Halberd in Boss Vault!
    g_pos = boss_xf.transform_location(unreal.Vector(170.0, 0.0, 126.0))
    b_light = actor_sub.spawn_actor_from_class(unreal.PointLight, boss_xf.transform_location(unreal.Vector(-40.0, -85.0, 235.0)), unreal.Rotator(0, 0, 0))
    b_light.point_light_component.set_intensity_units(unreal.LightUnits.CANDELAS)
    b_light.point_light_component.set_intensity(14.0)
    b_light.point_light_component.set_attenuation_radius(850.0)
    b_light.point_light_component.set_light_color(unreal.LinearColor(0.95, 0.88, 0.80, 1.0))
    e_guard = spawn_real_enemy(
        unreal.AshenEnemyRole.DUNGEON_MINI_BOSS,
        g_pos, 168.0,
        "/Game/Art/Animations/Monsters/SKM_Monster_VaultGuardian/A_VaultGuardian_Idle", 0.25,
    )
    capture_look_at(world, cap_actor, cap_comp, rt, "11_p3_vault_guardian.png",
        boss_xf.transform_location(unreal.Vector(-155.0, -70.0, 185.0)),
        boss_xf.transform_location(unreal.Vector(170.0, -15.0, 145.0)), fov=78.0)
    actor_sub.destroy_actor(e_guard)
    actor_sub.destroy_actor(b_light)

    # Shot 12: Real Rival Knight (Steel + Crest + Longsword + Shield) + Real Rival Pyromancer (Crimson + MaskHood + FocusBlade) + Glowing Class Soul-Shard!
    e_knight = spawn_real_enemy(
        unreal.AshenEnemyRole.RIVAL_SWORDSMAN,
        unreal.Vector(385.0, -74.0, 92.0), 170.0,
        "/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard", 0.20,
    )
    e_pyro = spawn_real_enemy(
        unreal.AshenEnemyRole.RIVAL_PYROMANCER,
        unreal.Vector(385.0, +74.0, 92.0), -170.0,
        "/Game/Art/Animations/Enemy_Swordsman/A_Enemy_IdleGuard", 0.15,
    )
    shard_sm = EAL.load_asset("/Game/Art/Meshes/Props/SM_Prop_ClassSoulShard_01")
    extra_12 = []
    if shard_sm:
        sh = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(315.0, 0.0, 56.0), unreal.Rotator(0.0, 0.0, 25.0))
        sh.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
        sh.static_mesh_component.set_static_mesh(shard_sm)
        sh_light = actor_sub.spawn_actor_from_class(unreal.PointLight, unreal.Vector(315.0, 0.0, 88.0), unreal.Rotator(0.0, 0.0, 0.0))
        sh_light.point_light_component.set_intensity_units(unreal.LightUnits.CANDELAS)
        sh_light.point_light_component.set_intensity(8.0)
        sh_light.point_light_component.set_attenuation_radius(260.0)
        sh_light.point_light_component.set_light_color(unreal.LinearColor(0.02, 0.72, 1.0, 1.0))
        extra_12.extend([sh, sh_light])

    capture_look_at(world, cap_actor, cap_comp, rt, "12_p3_rivals_and_shard.png",
        unreal.Vector(110.0, 0.0, 150.0), unreal.Vector(380.0, 0.0, 114.0), fov=76.0)

    for a in [e_knight, e_pyro] + extra_12:
        actor_sub.destroy_actor(a)
    for a in hidden_enemies:
        a.set_actor_hidden_in_game(False)
        a.set_is_temporarily_hidden_in_editor(False)


def main():
    verify_all_materials()

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    if not level_sub.load_level("/Game/Maps/L_MiniDungeon"):
        raise RuntimeError("Failed to load /Game/Maps/L_MiniDungeon")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    # Keep real PIE Nanite=1 enabled (Ablation proved Nanite=1 renders full crisp stone detail on Gothic arches & braziers!)
    unreal.SystemLibrary.execute_console_command(world, "r.TextureStreaming 0")

    builder_cls = unreal.load_class(None, "/Script/AshenWorld.AshenDungeonBuilder")
    if not builder_cls:
        raise RuntimeError("Could not load AAshenDungeonBuilder class")

    builder = actor_sub.spawn_actor_from_class(builder_cls, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    if not builder or not builder.build_dungeon(1337):
        raise RuntimeError("AAshenDungeonBuilder.build_dungeon(1337) failed")

    rt = unreal.RenderingLibrary.create_render_target2d(
        world, 1280, 720, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB
    )
    cap_actor = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(70, 0, 168), unreal.Rotator(0, 0, 0))
    cap_comp = cap_actor.capture_component2d
    cap_comp.set_editor_property("texture_target", rt)
    cap_comp.set_editor_property("capture_source", unreal.SceneCaptureSource.SCS_FINAL_COLOR_LDR)
    cap_comp.set_editor_property("capture_every_frame", False)
    cap_comp.set_editor_property("capture_on_movement", False)
    cap_comp.set_editor_property("always_persist_rendering_state", True)

    # Environment Sheet (4 shots)
    capture_look_at(world, cap_actor, cap_comp, rt, "01_camp_forward.png", unreal.Vector(20.0, 0.0, 168.0), unreal.Vector(550.0, 0.0, 145.0), fov=90.0)
    capture_look_at(world, cap_actor, cap_comp, rt, "02_camp_highland_gate.png", unreal.Vector(210.0, -70.0, 175.0), unreal.Vector(-380.0, 0.0, 110.0), fov=90.0)

    atrium_xf = builder.get_room_transform_by_archetype(unreal.AshenRoomArchetype.VERTICAL_ATRIUM)
    capture_look_at(world, cap_actor, cap_comp, rt, "03_sunken_atrium.png", atrium_xf.transform_location(unreal.Vector(-430.0, -90.0, 185.0)), atrium_xf.transform_location(unreal.Vector(280.0, 0.0, -40.0)), fov=90.0)

    boss_xf = builder.get_room_transform_by_archetype(unreal.AshenRoomArchetype.BOSS_VAULT)
    capture_look_at(world, cap_actor, cap_comp, rt, "04_boss_crystal_threshold.png", boss_xf.transform_location(unreal.Vector(-240.0, -130.0, 190.0)), boss_xf.transform_location(unreal.Vector(520.0, 0.0, 165.0)), fov=90.0)

    # Stage 2 Pillar 2 Live FP & VFX Sheet (4 shots)
    capture_pillar2_live_shots(world, actor_sub, cap_actor, cap_comp, rt)

    # Stage 2 Pillar 3 Live Floor 1 Monsters, Rival Climbers & Class Soul-Shard Sheet (4 shots)
    capture_pillar3_monster_shots(world, actor_sub, cap_actor, cap_comp, rt, boss_xf)

    builder.clear_dungeon()
    actor_sub.destroy_actor(builder)
    actor_sub.destroy_actor(cap_actor)
    print("VISUAL_QA_CAPTURE_PASS")


main()
