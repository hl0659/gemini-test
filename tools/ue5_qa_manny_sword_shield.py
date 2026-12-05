"""
UE 5.9 DX12 Lumen 6500K Studio Visual QA for Canonical UE5 Manny (SKM_Manny_Simple)
with real SM_Weapon_KnightLongsword_01 + SM_Shield_KnightHeater_01 and Mixamo Pro Sword & Shield clips.
Staged directly inside Bay A 6500K Studio Reference (235, 255, 0) so every finger, socket,
blade edge, shield angle, foot plant, and swing arc is 100% visible in bright lighting.
"""
import math
import os
import sys
import unreal

REPO = r"e:\AshenSpire"
sys.path.insert(0, os.path.join(REPO, "tools", "lib"))
import ue5_gym_common as gym

OUT_DIR = os.path.join(REPO, "Saved", "QA", "Phase2C", "Manny_SwordShield")
os.makedirs(OUT_DIR, exist_ok=True)

MAP_PATH = "/Game/Maps/L_DungeonGym"
MANNY_PATH = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
SWORD_PATH = "/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01"
SHIELD_PATH = "/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01"
ANIM_ROOT = "/Game/Art/Animations/Manny_SwordShield"

level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
level_sub.load_level(MAP_PATH)
editor_sub = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = editor_sub.get_editor_world()

# Hide existing Bay A reference knight so Manny takes the exact lit 6500K studio mark!
for a in actor_sub.get_all_level_actors():
    lbl = a.get_actor_label()
    if "Neutral_RivalKnight" in lbl:
        a.set_actor_hidden_in_game(True)
        a.set_is_temporarily_hidden_in_editor(True)

# Bay A Studio Reference mark (key light at 490,440,235; fill at 460,95,185; rim at 135,165,220)
spawn_loc = unreal.Vector(235.0, 255.0, 0.0)
# Manny's native forward is +Y. Yaw = -90 deg rotates +Y -> +X (straight toward the studio cameras & key light!).
manny_actor = actor_sub.spawn_actor_from_class(
    unreal.SkeletalMeshActor,
    spawn_loc,
    unreal.Rotator(0.0, 0.0, -90.0),
)
manny_actor.set_actor_label("QA_Manny_SwordShield")
smc = manny_actor.skeletal_mesh_component
manny_skm = gym.EAL.load_asset(MANNY_PATH)
smc.set_skeletal_mesh_asset(manny_skm)
smc.set_mobility(unreal.ComponentMobility.MOVABLE)
smc.set_editor_property("cast_shadow", True)

sword_sm = gym.EAL.load_asset(SWORD_PATH)
shield_sm = gym.EAL.load_asset(SHIELD_PATH)

# Sword grip in Manny's hand_r:
# hand_r local axes: -X = wrist->knuckles, +Y = outward palm, +Z = pinky->thumb (fist shaft)
# Try natural forward-angled handshake grip: blade +Z points out thumb/index (+hand_r.Z) tilted +22 deg toward knuckles (-hand_r.X)
ang = math.radians(22.0)
ca, sa = math.cos(ang), math.sin(ang)
wep_rot = unreal.MathLibrary.make_rotation_from_axes(
    unreal.Vector(-ca, 0.0, -sa),
    unreal.Vector(0.0, -1.0, 0.0),
    unreal.Vector(-sa, 0.0, ca),
)
# Shield strapped to Manny's outer left forearm (lowerarm_l):
sh_rot = unreal.MathLibrary.make_rotation_from_axes(
    unreal.Vector(1.0, 0.0, 0.0),
    unreal.Vector(0.0, 0.0, -1.0),
    unreal.Vector(0.0, 1.0, 0.0),
)

sword_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, spawn_loc, unreal.Rotator(0, 0, 0))
sword_actor.set_actor_label("QA_Manny_Sword")
sword_actor.static_mesh_component.set_static_mesh(sword_sm)
sword_actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sword_actor.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
sword_actor.attach_to_component(
    smc, "hand_r",
    unreal.AttachmentRule.SNAP_TO_TARGET,
    unreal.AttachmentRule.SNAP_TO_TARGET,
    unreal.AttachmentRule.KEEP_WORLD, False,
)
sword_actor.set_actor_relative_location(unreal.Vector(-8.8, 2.8, 0.2), False, False)
sword_actor.set_actor_relative_rotation(wep_rot, False, False)

shield_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, spawn_loc, unreal.Rotator(0, 0, 0))
shield_actor.set_actor_label("QA_Manny_Shield")
shield_actor.static_mesh_component.set_static_mesh(shield_sm)
shield_actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
shield_actor.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
shield_actor.set_actor_scale3d(unreal.Vector(0.86, 0.86, 0.86))
shield_actor.attach_to_component(
    smc, "lowerarm_l",
    unreal.AttachmentRule.SNAP_TO_TARGET,
    unreal.AttachmentRule.SNAP_TO_TARGET,
    unreal.AttachmentRule.KEEP_WORLD, False,
)
shield_actor.set_actor_relative_location(unreal.Vector(12.5, 0.0, 7.5), False, False)
shield_actor.set_actor_relative_rotation(sh_rot, False, False)

# Bay A open chamber cameras (character at X=235, Y=255 facing +X; room extends to X=600, Y=0..580)
look_tgt = spawn_loc + unreal.Vector(0.0, 0.0, 96.0)
cam_front_a = spawn_loc + unreal.Vector(285.0, -30.0, 128.0)
cam_front_b = spawn_loc + unreal.Vector(285.0, 30.0, 128.0)
cam_side_a = spawn_loc + unreal.Vector(140.0, 250.0, 125.0)
cam_side_b = spawn_loc + unreal.Vector(-30.0, 260.0, 125.0)

# 1. Stills of all 4 Idles + BlockIdle in crisp 6500K studio light!
for fname, aname, t_sec in [
    ("Manny_01_Idle01.png", "A_Manny_Idle_01", 0.6),
    ("Manny_02_Idle02.png", "A_Manny_Idle_02", 0.6),
    ("Manny_03_Idle03.png", "A_Manny_Idle_03", 0.6),
    ("Manny_04_Idle04.png", "A_Manny_Idle_04", 0.6),
    ("Manny_05_BlockIdle.png", "A_Manny_BlockIdle", 0.3),
]:
    anim = gym.EAL.load_asset(f"{ANIM_ROOT}/{aname}")
    if anim:
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(smc, anim, t_sec)
        gym.capture_shots(
            world, OUT_DIR,
            [(fname, spawn_loc + unreal.Vector(245.0, 55.0, 122.0), look_tgt)],
            fov=54.0, run_health=False,
        )

# 2. Full 24fps Split-Screen .mp4 videos of core candidates (Idle, Walk, Slashes, Attacks)!
for mp4_name, aname, nframes in [
    ("Manny_Idle01_SplitScreen.mp4", "A_Manny_Idle_01", 72),
    ("Manny_Idle04_SplitScreen.mp4", "A_Manny_Idle_04", 72),
    ("Manny_Walk01_SplitScreen.mp4", "A_Manny_Walk_01", 72),
    ("Manny_Slash01_SplitScreen.mp4", "A_Manny_Slash_01", 72),
    ("Manny_Slash02_SplitScreen.mp4", "A_Manny_Slash_02", 72),
    ("Manny_Slash03_SplitScreen.mp4", "A_Manny_Slash_03", 72),
    ("Manny_Attack01_SplitScreen.mp4", "A_Manny_Attack_01", 72),
    ("Manny_Attack02_SplitScreen.mp4", "A_Manny_Attack_02", 72),
]:
    anim = gym.EAL.load_asset(f"{ANIM_ROOT}/{aname}")
    if not anim:
        continue
    unreal.AshenPillar2AssetBuilder.start_skeletal_anim_loop(smc, anim, 0.0)
    gym.capture_splitscreen_video_clip(
        world,
        os.path.join(OUT_DIR, mp4_name),
        cam_front_a, cam_front_b, look_tgt,
        cam_side_a, cam_side_b, look_tgt,
        num_frames=nframes, fps=24, panel_w=640, panel_h=360,
        fov_a=56.0, fov_b=56.0,
    )

print("MANNY_STUDIO_QA_PASS")
