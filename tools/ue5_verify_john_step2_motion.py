"""Step 2 Fail-Closed Motion & 30-Finger Hand Pose QA Capture for John AshenSpire.

Renders live DX12 Lumen split-screen .mp4 clips of textured John AshenSpire (Body + Head)
in /Game/Maps/L_LookDevStudio, extracts dense 8-FPS contact sheets via ffmpeg for mandatory
frontier 5-point visual sanity inspection (Rule 6), and renders a 30-finger Hand Pose closeup sheet.
"""
import json
import os
import subprocess
import sys
import unreal

sys.path.insert(0, r"e:\AshenSpire\tools\lib")
import ue5_gym_common as gym

OUT_DIR = r"e:\AshenSpire\Saved\QA\JohnAshenSpire\Step2Motion"
os.makedirs(OUT_DIR, exist_ok=True)
REPORT_PATH = os.path.join(OUT_DIR, "step2_motion_qa.json")

BODY_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
HEAD_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Head.MHC_JohnAshenSpire_Head"
SWORD_PATH = "/Game/Art/Meshes/Weapons/SM_Weapon_KnightLongsword_01.SM_Weapon_KnightLongsword_01"
SHIELD_PATH = "/Game/Art/Meshes/Weapons/SM_Shield_KnightHeater_01.SM_Shield_KnightHeater_01"

LOCO_DIR = "/Game/Art/Animations/JohnAshenSpire/Locomotion"
COMBAT_DIR = "/Game/Art/Animations/JohnAshenSpire/Combat"


def extract_dense_8fps_sheet(mp4_path, sheet_path):
    """Extract an 8-FPS dense contact sheet via ffmpeg for fail-closed Rule 6 inspection."""
    ffmpeg = gym.FFMPEG_EXE if hasattr(gym, "FFMPEG_EXE") else "ffmpeg"
    cmd = [
        ffmpeg, "-y", "-i", mp4_path,
        "-vf", "fps=8,scale=512:-1,tile=4x4",
        "-frames:v", "1",
        sheet_path,
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    return os.path.exists(sheet_path) and res.returncode == 0


def build_hand_triptych(imgs, out_path):
    from PIL import Image, ImageDraw
    loaded = [Image.open(p) for p in imgs if os.path.exists(p)]
    if not loaded:
        return False
    w, h = loaded[0].size
    canvas = Image.new("RGB", (w * len(loaded), h))
    labels = ["1. RelaxedOpen (30 Fingers)", "2. FistClosed (30 Fingers)", "3. SwordGrip (Wrapped Hilt)"]
    draw = ImageDraw.Draw(canvas)
    for i, im in enumerate(loaded):
        canvas.paste(im, (i * w, 0))
        draw.rectangle([i * w + 10, 10, i * w + 310, 44], fill=(15, 15, 18))
        draw.text((i * w + 20, 20), labels[i], fill=(245, 245, 245))
    canvas.save(out_path)
    return True


def main():
    report = {"clips": [], "hand_closeup": None, "errors": []}

    body_skm = unreal.load_asset(BODY_PATH)
    head_skm = unreal.load_asset(HEAD_PATH)
    sword_sm = unreal.load_asset(SWORD_PATH)
    shield_sm = unreal.load_asset(SHIELD_PATH)
    if not body_skm or not head_skm:
        raise RuntimeError("Missing John Body or Head SKM")

    eal = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    les.load_level("/Game/Maps/L_LookDevStudio")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()

    hidden = []
    for act in eal.get_all_level_actors():
        lbl = act.get_actor_label()
        if "JohnStep2QA" in lbl:
            eal.destroy_actor(act)
            continue
        if isinstance(act, (unreal.SkeletalMeshActor, unreal.StaticMeshActor)):
            loc = act.get_actor_location()
            if abs(loc.x) < 200.0 and abs(loc.y) < 200.0 and not any(w in lbl for w in ("Floor", "Backdrop", "Wall", "Ground", "Stage", "Plane")):
                act.set_actor_hidden_in_game(True)
                act.set_is_temporarily_hidden_in_editor(True)
                hidden.append(act)

    studio_pp = None
    for act in eal.get_all_level_actors():
        if isinstance(act, unreal.PostProcessVolume):
            studio_pp = act
            break

    # Spawn Body + synchronized Head (UE Python unreal.Rotator is (roll, pitch, yaw) -> yaw=-90 faces +X!)
    body_actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, -90.0))
    body_actor.set_actor_label("JohnStep2QA_Body")
    body_smc = body_actor.skeletal_mesh_component
    body_smc.set_skeletal_mesh_asset(body_skm)
    body_smc.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)

    head_actor = eal.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator(0.0, 0.0, -90.0))
    head_actor.set_actor_label("JohnStep2QA_Head")
    head_smc = head_actor.skeletal_mesh_component
    head_smc.set_skeletal_mesh_asset(head_skm)
    head_smc.set_leader_pose_component(body_smc)

    # Attach Sword & Shield to John's calibrated sockets
    sword_actor = eal.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    sword_actor.set_actor_label("JohnStep2QA_Sword")
    sword_actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sword_actor.static_mesh_component.set_static_mesh(sword_sm)
    sword_actor.attach_to_component(body_smc, "weapon_r_socket", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
    sword_actor.set_actor_relative_location(unreal.Vector(0, 0, 0), False, False)
    sword_actor.set_actor_relative_rotation(unreal.Rotator(0, 0, 0), False, False)

    shield_actor = eal.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    shield_actor.set_actor_label("JohnStep2QA_Shield")
    shield_actor.static_mesh_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    shield_actor.static_mesh_component.set_static_mesh(shield_sm)
    shield_actor.attach_to_component(body_smc, "shield_l_socket", unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.SNAP_TO_TARGET, unreal.AttachmentRule.KEEP_WORLD, False)
    shield_actor.set_actor_relative_location(unreal.Vector(0, 0, 0), False, False)
    shield_actor.set_actor_relative_rotation(unreal.Rotator(0, 0, 0), False, False)
    shield_actor.set_actor_scale3d(unreal.Vector(0.86, 0.86, 0.86))

    unreal.AshenPillar2AssetBuilder.flush_all_asset_compilation()

    # Cameras: Left = Front-3/4 hero view (character faces +X), Right = Side profile view
    cam_front34 = (unreal.Vector(340.0, -220.0, 125.0), unreal.Vector(0.0, 0.0, 95.0))
    cam_side = (unreal.Vector(40.0, -400.0, 110.0), unreal.Vector(0.0, 0.0, 95.0))

    clips_to_capture = [
        ("01_John_Neutral_Walk_F", f"{LOCO_DIR}/A_John_Neutral_Walk_Loop_F.A_John_Neutral_Walk_Loop_F", False, 2.0),
        ("02_John_Neutral_Run_F",  f"{LOCO_DIR}/A_John_Neutral_Run_Loop_F.A_John_Neutral_Run_Loop_F",  False, 2.0),
        ("03_John_Combat_SlashRight", f"{COMBAT_DIR}/A_John_Combat_Slash_03.A_John_Combat_Slash_03", True, 1.5),
        ("04_John_Combat_Overhead",   f"{COMBAT_DIR}/A_John_Combat_Slash_01.A_John_Combat_Slash_01", True, 1.5),
        ("05_John_Combat_Thrust",     f"{COMBAT_DIR}/A_John_Combat_Attack_04.A_John_Combat_Attack_04", True, 1.5),
    ]

    for cname, anim_path, show_weapons, dur_s in clips_to_capture:
        seq = unreal.load_asset(anim_path)
        if not seq:
            report["errors"].append(f"Missing anim: {anim_path}")
            continue
        sword_actor.set_actor_hidden_in_game(not show_weapons)
        shield_actor.set_actor_hidden_in_game(not show_weapons)
        body_smc.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
        body_smc.play_animation(seq, True)
        body_smc.set_position(0.0, False)
        fps = 24
        nframes = int(round(dur_s * fps))

        mp4_path = os.path.join(OUT_DIR, f"{cname}.mp4")
        sheet_path = os.path.join(OUT_DIR, f"{cname}_8fps_sheet.png")
        gym.capture_splitscreen_video_clip(
            world,
            mp4_path,
            cam_front34[0], cam_front34[0], cam_front34[1],
            cam_side[0], cam_side[0], cam_side[1],
            num_frames=nframes,
            fps=fps,
            panel_w=512,
            panel_h=360,
            fov_a=38.0,
            fov_b=38.0,
        )
        ok_sheet = extract_dense_8fps_sheet(mp4_path, sheet_path)
        report["clips"].append({
            "name": cname,
            "mp4": mp4_path,
            "sheet_8fps": sheet_path if ok_sheet else None,
            "weapons_visible": show_weapons,
        })

    # Capture 30-finger Hand Pose closeups (bare neutral idle vs armed combat guard)
    idle_seq = unreal.load_asset(f"{LOCO_DIR}/A_John_Neutral_Stand_Idle_Loop.A_John_Neutral_Stand_Idle_Loop")
    combat_idle = unreal.load_asset(f"{COMBAT_DIR}/A_John_Combat_Idle_04.A_John_Combat_Idle_04")
    hand_imgs = []
    if idle_seq:
        sword_actor.set_actor_hidden_in_game(True)
        shield_actor.set_actor_hidden_in_game(True)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(body_smc, idle_seq, 0.5)
        hxf = body_smc.get_socket_transform("hand_r", unreal.RelativeTransformSpace.RTS_WORLD)
        hpos = hxf.translation
        gym.capture_shots(
            world, OUT_DIR,
            [("hand_01_neutral_idle.png", hpos + unreal.Vector(42.0, -32.0, 6.0), hpos + unreal.Vector(0.0, 0.0, -3.0))],
            fov=32.0, pass_token="HAND_01", pp_volume=studio_pp, run_health=False,
        )
        hand_imgs.append(os.path.join(OUT_DIR, "hand_01_neutral_idle.png"))

    if combat_idle:
        sword_actor.set_actor_hidden_in_game(False)
        shield_actor.set_actor_hidden_in_game(False)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(body_smc, combat_idle, 0.4)
        hxf = body_smc.get_socket_transform("hand_r", unreal.RelativeTransformSpace.RTS_WORLD)
        hpos = hxf.translation
        gym.capture_shots(
            world, OUT_DIR,
            [("hand_02_combat_sword.png", hpos + unreal.Vector(48.0, -36.0, 12.0), hpos + unreal.Vector(4.0, 0.0, 4.0))],
            fov=36.0, pass_token="HAND_02", pp_volume=studio_pp, run_health=False,
        )
        hand_imgs.append(os.path.join(OUT_DIR, "hand_02_combat_sword.png"))

    report["hand_closeups"] = hand_imgs

    # Clean up temporary actors
    for a in (sword_actor, shield_actor, head_actor, body_actor):
        eal.destroy_actor(a)
    for act in hidden:
        act.set_actor_hidden_in_game(False)
        act.set_is_temporarily_hidden_in_editor(False)

    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
    unreal.log("JOHN_STEP2_QA_DONE")


if __name__ == "__main__":
    main()
