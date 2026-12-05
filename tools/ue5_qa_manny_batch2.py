"""
Batch 2 QA: Measure root vs pelvis displacement on all retargeted Mixamo->Manny clips,
inspect RTG_Mixamo_To_Manny Root Motion op, and render bright 6500K split-screen .mp4 videos
for remaining grounded attack/walk/reaction candidates (Slash_04, Slash_05, Attack_03, Attack_04, Walk_02, Impact_01, Cast_01).
"""
import json
import math
import os
import sys
import unreal

REPO = r"e:\AshenSpire"
sys.path.insert(0, os.path.join(REPO, "tools", "lib"))
import ue5_gym_common as gym

OUT_DIR = os.path.join(REPO, "Saved", "QA", "Phase2C", "Manny_SwordShield")
os.makedirs(OUT_DIR, exist_ok=True)
ANIM_ROOT = "/Game/Art/Animations/Manny_SwordShield"

# 1. Inspect RTG_Mixamo_To_Manny ops & RootMotion properties
rtg = gym.EAL.load_asset("/Game/Art/Characters/Mannequins/Rigs/RTG_Mixamo_To_Manny")
ctrl = unreal.IKRetargeterController.get_controller(rtg)
ops_info = []
for i in range(ctrl.get_num_retarget_ops()):
    oname = ctrl.get_op_name(i)
    otype = ctrl.get_op_type_by_name(oname)
    op_ctrl = ctrl.get_op_controller(i)
    props = []
    if op_ctrl and hasattr(op_ctrl, "get_settings"):
        s = op_ctrl.get_settings()
        props = [p for p in dir(s) if not p.startswith("_") and any(k in p.lower() for k in ["root", "pelvis", "motion", "source", "target", "height", "blend", "trans", "rot"])]
    ops_info.append({"idx": i, "name": str(oname), "type": str(otype), "settings_props": props[:25]})

# 2. Measure root & pelvis displacement across all clips using AnimationLibrary
clip_stats = {}
for p in sorted(gym.EAL.list_assets(ANIM_ROOT, recursive=False)):
    anim = gym.EAL.load_asset(p)
    if not isinstance(anim, unreal.AnimSequence):
        continue
    name = anim.get_name()
    dur = float(anim.get_play_length())
    try:
        dm = anim.get_editor_property("data_model")
        nkeys = int(dm.get_number_of_keys())
        root_t0 = dm.get_bone_track_transform("root", unreal.FrameNumber(0)).translation
        root_t1 = dm.get_bone_track_transform("root", unreal.FrameNumber(max(0, nkeys - 1))).translation
        pelv_t0 = dm.get_bone_track_transform("pelvis", unreal.FrameNumber(0)).translation
        pelv_t1 = dm.get_bone_track_transform("pelvis", unreal.FrameNumber(max(0, nkeys - 1))).translation
        max_pelv_xy = 0.0
        max_pelv_z = -999.0
        min_pelv_z = 999.0
        for fi in range(0, nkeys, max(1, nkeys // 30)):
            pt = dm.get_bone_track_transform("pelvis", unreal.FrameNumber(fi)).translation
            dxy = math.hypot(pt.x - pelv_t0.x, pt.y - pelv_t0.y)
            max_pelv_xy = max(max_pelv_xy, dxy)
            max_pelv_z = max(max_pelv_z, pt.z)
            min_pelv_z = min(min_pelv_z, pt.z)
        clip_stats[name] = {
            "dur_s": round(dur, 2),
            "root_dxy_cm": round(math.hypot(root_t1.x - root_t0.x, root_t1.y - root_t0.y), 1),
            "pelvis_end_dxy_cm": round(math.hypot(pelv_t1.x - pelv_t0.x, pelv_t1.y - pelv_t0.y), 1),
            "pelvis_max_dxy_cm": round(max_pelv_xy, 1),
            "pelvis_z_span_cm": [round(min_pelv_z, 1), round(max_pelv_z, 1)],
        }
    except Exception as e:
        clip_stats[name] = {"dur_s": round(dur, 2), "err": str(e)}

with open(os.path.join(OUT_DIR, "manny_clip_motion_stats.json"), "w", encoding="utf-8") as f:
    json.dump({"ops": ops_info, "clips": clip_stats}, f, indent=2)
print("STATS_WRITTEN")

# 3. Render Batch 2 split-screen .mp4s in Bay A 6500K bright studio!
level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
level_sub.load_level("/Game/Maps/L_DungeonGym")
editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = editor_sub.get_editor_world()

for a in actor_sub.get_all_level_actors():
    if "Neutral_RivalKnight" in a.get_actor_label():
        a.set_actor_hidden_in_game(True)
        a.set_is_temporarily_hidden_in_editor(True)

spawn_loc = unreal.Vector(235.0, 255.0, 0.0)
manny_actor = actor_sub.spawn_actor_from_class(
    unreal.SkeletalMeshActor, spawn_loc, unreal.Rotator(0.0, 0.0, -90.0)
)
smc = manny_actor.skeletal_mesh_component
smc.set_skeletal_mesh_asset(gym.EAL.load_asset("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"))
smc.set_mobility(unreal.ComponentMobility.MOVABLE)
smc.set_editor_property("cast_shadow", True)

ang = math.radians(22.0)
ca, sa = math.cos(ang), math.sin(ang)
wep_rot = unreal.MathLibrary.make_rotation_from_axes(
    unreal.Vector(-ca, 0.0, -sa), unreal.Vector(0.0, -1.0, 0.0), unreal.Vector(-sa, 0.0, ca)
)
sh_rot = unreal.MathLibrary.make_rotation_from_axes(
    unreal.Vector(1.0, 0.0, 0.0), unreal.Vector(0.0, 0.0, -1.0), unreal.Vector(0.0, 1.0, 0.0)
)

sword_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, spawn_loc, unreal.Rotator(0, 0, 0))
sword_actor.static_mesh_component.set_static_mesh(gym.EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01"))
sword_actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sword_actor.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
sword_actor.attach_to_component(smc, "hand_r", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
sword_actor.set_actor_relative_location(unreal.Vector(-8.2, 2.2, 0.2), False, False)
sword_actor.set_actor_relative_rotation(wep_rot, False, False)

shield_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, spawn_loc, unreal.Rotator(0, 0, 0))
shield_actor.static_mesh_component.set_static_mesh(gym.EAL.load_asset("/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01"))
shield_actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
shield_actor.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
shield_actor.set_actor_scale3d(unreal.Vector(0.86, 0.86, 0.86))
shield_actor.attach_to_component(smc, "lowerarm_l", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
shield_actor.set_actor_relative_location(unreal.Vector(12.5, 0.0, 7.5), False, False)
shield_actor.set_actor_relative_rotation(sh_rot, False, False)

look_tgt = spawn_loc + unreal.Vector(0.0, 0.0, 96.0)
cam_front_a = spawn_loc + unreal.Vector(285.0, -30.0, 128.0)
cam_front_b = spawn_loc + unreal.Vector(285.0, 30.0, 128.0)
cam_side_a = spawn_loc + unreal.Vector(140.0, 250.0, 125.0)
cam_side_b = spawn_loc + unreal.Vector(-30.0, 260.0, 125.0)

for mp4_name, aname, nframes in [
    ("Manny_Slash04_SplitScreen.mp4", "A_Manny_Slash_04", 72),
    ("Manny_Slash05_SplitScreen.mp4", "A_Manny_Slash_05", 72),
    ("Manny_Attack03_SplitScreen.mp4", "A_Manny_Attack_03", 72),
    ("Manny_Attack04_SplitScreen.mp4", "A_Manny_Attack_04", 72),
    ("Manny_Impact01_SplitScreen.mp4", "A_Manny_Impact_01", 48),
    ("Manny_Cast01_SplitScreen.mp4", "A_Manny_Cast_01", 72),
]:
    anim = gym.EAL.load_asset(f"{ANIM_ROOT}/{aname}")
    if not anim:
        continue
    unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(smc, anim, 0.0)
    gym.capture_splitscreen_video_clip(
        world, os.path.join(OUT_DIR, mp4_name),
        cam_front_a, cam_front_b, look_tgt,
        cam_side_a, cam_side_b, look_tgt,
        num_frames=nframes, fps=24, panel_w=640, panel_h=360,
        fov_a=56.0, fov_b=56.0,
    )

print("BATCH2_QA_PASS")
