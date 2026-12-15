"""Capture UE 5.9 DX12 Lumen animation showcase of Floor 1 Goblin (with Cleaver in weapon_r_socket)
inside /Game/Maps/L_CombatTestRoom:
  - Saved/QA/Goblin/Goblin_Anim_ContactSheet.png (2x3 key-phase contact sheet)
  - Saved/QA/Goblin/Goblin_Floor1_MotionReel.mp4 (30 FPS H.264 showcase reel via ffmpeg)

Run via:
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_capture_goblin_reel.py -RenderOffScreen -NoTextureStreaming -Unattended -NoSplash -NoSound
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import hidden_popen_kwargs, repo_path

OUT_DIR = str(repo_path("Saved", "QA", "Goblin"))
FRAMES_DIR = os.path.join(OUT_DIR, "_reel_frames")
SHEET_DIR = os.path.join(OUT_DIR, "_sheet_frames")

GOBLIN_SKM = "/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1.SKM_Monster_Goblin_Floor1"
GOBLIN_MI = "/Game/Art/Characters/Monsters/Goblin_Floor1/MI_Ashen_Goblin_Floor1.MI_Ashen_Goblin_Floor1"
CHAR_MASTER_MAT = "/Game/Art/Materials/M_AshenCharacter.M_AshenCharacter"
CLEAVER_SM = "/Game/Art/Meshes/Weapons/SM_Weapon_GoblinCleaver_01.SM_Weapon_GoblinCleaver_01"
KNIGHT_SKM = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
KNIGHT_IDLE = "/Game/Art/Animations/JohnAshenSpire/Combat/A_John_Combat_Idle_01.A_John_Combat_Idle_01"
HAND_POSE = "/Game/Art/Animations/Goblin/A_Goblin_HandPose_Combat.A_Goblin_HandPose_Combat"

# Each segment: (label, anim_path, t0, t1, closeup_face)
REEL_SEGMENTS = [
    ("IDLE",       "/Game/Art/Animations/Goblin/A_Goblin_Idle.A_Goblin_Idle",             0.00, 1.35, False),
    ("WALK_F",     "/Game/Art/Animations/Goblin/A_Goblin_Walk_F.A_Goblin_Walk_F",         0.00, 1.20, False),
    ("RUN_F",      "/Game/Art/Animations/Goblin/A_Goblin_Run_F.A_Goblin_Run_F",           0.00, 0.90, False),
    ("SLASH_R",    "/Game/Art/Animations/Goblin/A_Goblin_SlashRight.A_Goblin_SlashRight", 0.00, 1.05, False),
    ("SLASH_L",    "/Game/Art/Animations/Goblin/A_Goblin_SlashLeft.A_Goblin_SlashLeft",   0.00, 0.95, False),
    ("OVERHEAD",   "/Game/Art/Animations/Goblin/A_Goblin_Overhead.A_Goblin_Overhead",     0.00, 1.15, False),
    ("THRUST",     "/Game/Art/Animations/Goblin/A_Goblin_Thrust.A_Goblin_Thrust",         0.05, 1.15, False),
    ("DASH_ATK",   "/Game/Art/Animations/Goblin/A_Goblin_DashAttack.A_Goblin_DashAttack", 0.00, 1.20, False),
    ("SHOUT_JAW",  "/Game/Art/Animations/Goblin/A_Goblin_Shout.A_Goblin_Shout",           0.25, 1.75, True),
]

# Each shot: (name, anim_path, t_sec, cam_mode: "scale" | "body" | "face")
SHEET_SHOTS = [
    ("01_scale_vs_knight", "/Game/Art/Animations/Goblin/A_Goblin_Idle.A_Goblin_Idle",             0.20, "scale"),
    ("02_hunched_walk",    "/Game/Art/Animations/Goblin/A_Goblin_Walk_F.A_Goblin_Walk_F",         0.35, "body"),
    ("03_feral_run",       "/Game/Art/Animations/Goblin/A_Goblin_Run_F.A_Goblin_Run_F",           0.25, "body"),
    ("04_slash_right",     "/Game/Art/Animations/Goblin/A_Goblin_SlashRight.A_Goblin_SlashRight", 0.38, "body"),
    ("05_overhead_chop",   "/Game/Art/Animations/Goblin/A_Goblin_Overhead.A_Goblin_Overhead",     0.52, "body"),
    ("06_shout_jaw",       "/Game/Art/Animations/Goblin/A_Goblin_Shout.A_Goblin_Shout",           1.55, "face"),
]


def _setup_capture(world, width: int, height: int):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    cap_actor = actor_sub.spawn_actor_from_class(unreal.SceneCapture2D, unreal.Vector(0, 0, 100), unreal.Rotator(0, 0, 0))
    cap = cap_actor.capture_component2d
    rt = unreal.RenderingLibrary.create_render_target2d(world, width, height, unreal.TextureRenderTargetFormat.RTF_RGBA8_SRGB)
    cap.texture_target = rt
    cap.capture_source = unreal.SceneCaptureSource.SCS_FINAL_TONE_CURVE_HDR
    cap.fov_angle = 44.0
    cap.set_editor_property("capture_every_frame", False)
    cap.set_editor_property("capture_on_movement", False)
    return cap_actor, cap, rt


def _aim_cam(cap_actor, cam_loc: unreal.Vector, look_at: unreal.Vector):
    rot = unreal.MathLibrary.find_look_at_rotation(cam_loc, look_at)
    cap_actor.set_actor_location_and_rotation(cam_loc, rot, False, True)


def _export_rt(world, rt, out_dir: str, fname: str):
    unreal.RenderingLibrary.export_render_target(world, rt, out_dir, fname)


def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    for d in (FRAMES_DIR, SHEET_DIR):
        if os.path.exists(d):
            shutil.rmtree(d)
        os.makedirs(d, exist_ok=True)

    level_sub = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not level_sub.load_level("/Game/Maps/L_CombatTestRoom"):
        raise RuntimeError("Failed loading /Game/Maps/L_CombatTestRoom")

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    builder = unreal.AshenPillar2AssetBuilder

    gob_skm = unreal.load_asset(GOBLIN_SKM)
    gob_mi = unreal.load_asset(GOBLIN_MI)
    char_master = unreal.load_asset(CHAR_MASTER_MAT)
    cleaver_sm = unreal.load_asset(CLEAVER_SM)
    knight_skm = unreal.load_asset(KNIGHT_SKM)
    knight_idle = unreal.load_asset(KNIGHT_IDLE)
    if not gob_skm or not cleaver_sm or not gob_mi:
        raise RuntimeError("Missing Goblin SKM, MI_Ashen_Goblin_Floor1, or Cleaver SM")

    # Guarantee M_AshenCharacter has bUsedWithSkeletalMesh=True so SkeletalMeshes never fall back to WorldGridMaterial
    if isinstance(char_master, unreal.Material) and not bool(char_master.get_editor_property("used_with_skeletal_mesh")):
        char_master.set_editor_property("used_with_skeletal_mesh", True)
        unreal.MaterialEditingLibrary.recompile_material(char_master)
        unreal.EditorAssetLibrary.save_loaded_asset(char_master, only_if_is_dirty=False)
        unreal.log("[GOBLIN_REEL] Enabled bUsedWithSkeletalMesh on M_AshenCharacter")

    # Open arena floor center in L_CombatTestRoom (well-lit neutral 1.0x exposure hall)
    # Note: UE Python unreal.Rotator(roll, pitch, yaw)! Yaw=+90 rotates mesh +Y front -> -X (facing camera at X=575).
    base_loc = unreal.Vector(820.0, 0.0, 0.0)
    gob_actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, base_loc, unreal.Rotator(0.0, 0.0, 90.0))
    gob_comp = gob_actor.skeletal_mesh_component
    gob_comp.set_skeletal_mesh_asset(gob_skm)
    gob_comp.set_material(0, gob_mi)

    # Attach Cleaver cleanly to weapon_r_socket (must be MOVABLE to attach to a SkeletalMeshComponent!)
    weap_actor = actor_sub.spawn_actor_from_class(unreal.StaticMeshActor, base_loc, unreal.Rotator(0.0, 0.0, 0.0))
    weap_comp = weap_actor.static_mesh_component
    weap_comp.set_mobility(unreal.ComponentMobility.MOVABLE)
    weap_comp.set_static_mesh(cleaver_sm)
    weap_actor.attach_to_component(
        gob_comp,
        "weapon_r_socket",
        unreal.AttachmentRule.SNAP_TO_TARGET,
        unreal.AttachmentRule.SNAP_TO_TARGET,
        unreal.AttachmentRule.KEEP_WORLD,
        False,
    )

    # Scale reference 193cm Knight beside Goblin (only shown in shot 01)
    knight_actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, base_loc + unreal.Vector(0.0, 125.0, 0.0), unreal.Rotator(0.0, 0.0, 90.0))
    knight_comp = knight_actor.skeletal_mesh_component
    if knight_skm:
        knight_comp.set_skeletal_mesh_asset(knight_skm)
        if knight_idle:
            builder.pose_skeletal_mesh_at_time(knight_comp, knight_idle, 0.1)

    cap_actor, cap, rt = _setup_capture(world, 720, 540)

    # Flush AFTER spawning meshes & assigning materials + run 3 warm-up captures so SkeletalMesh PBR shaders compile 100%
    idle_seq = unreal.load_asset("/Game/Art/Animations/Goblin/A_Goblin_Idle.A_Goblin_Idle")
    if idle_seq:
        builder.pose_skeletal_mesh_at_time(gob_comp, idle_seq, 0.2)
        weap_actor.set_actor_transform(gob_comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD), False, True)
    _aim_cam(cap_actor, base_loc + unreal.Vector(-230.0, -95.0, 102.0), base_loc + unreal.Vector(0.0, 0.0, 72.0))
    for _ in range(3):
        builder.flush_all_asset_compilation()
        cap.capture_scene()

    try:
        # 1. Capture 6-panel key-phase sheet
        for shot_name, anim_path, t_sec, cam_mode in SHEET_SHOTS:
            seq = unreal.load_asset(anim_path)
            if not seq:
                raise RuntimeError(f"Missing anim: {anim_path}")
            show_knight = (cam_mode == "scale")
            knight_actor.set_actor_hidden_in_game(not show_knight)
            knight_comp.set_visibility(show_knight, True)
            builder.pose_skeletal_mesh_at_time(gob_comp, seq, min(float(seq.get_play_length()), t_sec))
            weap_actor.set_actor_transform(gob_comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD), False, True)
            if cam_mode == "scale":
                _aim_cam(cap_actor, base_loc + unreal.Vector(-305.0, 75.0, 115.0), base_loc + unreal.Vector(0.0, 58.0, 82.0))
            elif cam_mode == "face":
                head_w = gob_comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_WORLD).translation
                _aim_cam(cap_actor, head_w + unreal.Vector(-72.0, -28.0, 6.0), head_w + unreal.Vector(0.0, 0.0, 4.0))
            else:
                _aim_cam(cap_actor, base_loc + unreal.Vector(-230.0, -95.0, 102.0), base_loc + unreal.Vector(0.0, 0.0, 72.0))
            cap.capture_scene()
            _export_rt(world, rt, SHEET_DIR, f"{shot_name}.png")

        # 2. Capture 30 FPS continuous motion reel frames
        knight_comp.set_visibility(False, True)
        fps = 30.0
        frame_idx = 0
        for label, anim_path, t0, t1, closeup_face in REEL_SEGMENTS:
            seq = unreal.load_asset(anim_path)
            if not seq:
                raise RuntimeError(f"Missing reel anim: {anim_path}")
            dur = float(seq.get_play_length())
            t_end = min(dur, t1)
            n_frames = max(1, int(round((t_end - t0) * fps)))
            for k in range(n_frames):
                t = t0 + (k / fps)
                builder.pose_skeletal_mesh_at_time(gob_comp, seq, min(dur, t))
                weap_actor.set_actor_transform(gob_comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD), False, True)
                if closeup_face:
                    head_w = gob_comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_WORLD).translation
                    _aim_cam(cap_actor, head_w + unreal.Vector(-88.0, -34.0, 6.0), head_w + unreal.Vector(0.0, 0.0, 3.0))
                else:
                    _aim_cam(cap_actor, base_loc + unreal.Vector(-245.0, -105.0, 106.0), base_loc + unreal.Vector(0.0, 0.0, 72.0))
                cap.capture_scene()
                _export_rt(world, rt, FRAMES_DIR, f"f_{frame_idx:04d}.png")
                frame_idx += 1
        unreal.log(f"[GOBLIN_REEL] Captured {frame_idx} frames @ 30 FPS")
    finally:
        for a in (cap_actor, weap_actor, gob_actor, knight_actor):
            if a:
                actor_sub.destroy_actor(a)

    # Stitch 2x3 contact sheet via Pillow/numpy or ffmpeg
    ffmpeg_exe = shutil.which("ffmpeg")
    if not ffmpeg_exe:
        raise RuntimeError("ffmpeg not found on PATH for motion reel stitching")

    sheet_out = os.path.join(OUT_DIR, "Goblin_Anim_ContactSheet.png")
    sheet_inputs = []
    for shot_name, _, _, _ in SHEET_SHOTS:
        sheet_inputs.extend(["-i", os.path.join(SHEET_DIR, f"{shot_name}.png")])
    fc = (
        "[0:v][1:v][2:v]hstack=inputs=3[top];"
        "[3:v][4:v][5:v]hstack=inputs=3[bot];"
        "[top][bot]vstack=inputs=2[v]"
    )
    subprocess.run([ffmpeg_exe, "-y", *sheet_inputs, "-filter_complex", fc, "-map", "[v]", sheet_out], check=True, **hidden_popen_kwargs())

    mp4_out = os.path.join(OUT_DIR, "Goblin_Floor1_MotionReel.mp4")
    subprocess.run(
        [
            ffmpeg_exe, "-y", "-framerate", "30",
            "-i", os.path.join(FRAMES_DIR, "f_%04d.png"),
            "-c:v", "libx264", "-pix_fmt", "yuv420p", "-crf", "20", "-movflags", "+faststart",
            mp4_out,
        ],
        check=True, **hidden_popen_kwargs()
    )
    shutil.rmtree(FRAMES_DIR, ignore_errors=True)
    shutil.rmtree(SHEET_DIR, ignore_errors=True)
    unreal.log(f"GOBLIN_REEL_ALL_OK sheet={sheet_out} mp4={mp4_out}")


if __name__ == "__main__":
    main()
