"""Finalize Fab 1P animations (Motifect Kick, Exouch GuardIdle alignment, Exouch Push) and build Fab SFX/VFX assets.

Runs inside UnrealEditor-Cmd.exe (-Run=PythonScript -NullRHI -Unattended -NoSplash):
  1. Imports ArtSource/Exports/Anims/Fab1P/A_John_1P_Kick.fbx -> /Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Kick
  2. Aligns A_John_1P_Exouch_GuardIdle pelvis offset so hand_r at t=0 matches Exouch UE5 swings (zero blend pop)
  3. Synthesizes A_John_1P_Exouch_Push from A_John_1P_Exouch_BlockLoop (forward block-guard shove, 0.60s)
  4. Builds 6 randomized SoundCues under /Game/Audio/Combat/Fab/ from the migrated cplomedia WAVs
  5. Verifies migrated CGHOW NS_Sparks08 and Vefects NS_Blood_Splat_Directional_01_Floor_Once load cleanly (0 missing deps)
"""
from __future__ import annotations

import json
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

JOHN_BODY_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
JOHN_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman.SK_Ashen_MetaHuman"
FP_PKG = "/Game/Art/Animations/JohnAshenSpire/FirstPerson"
KICK_FBX = repo_path("ArtSource", "Exports", "Anims", "Fab1P", "A_John_1P_Kick.fbx")
SFX_CUE_PKG = "/Game/Audio/Combat/Fab"
REPORT_PATH = repo_path("Saved", "QA", "Exouch1P", "fab_setup_report.json")

SOUND_CUE_SPECS = {
    "SC_Ashen_Fab_SwingLight": (
        0.92, 1.08, 0.90, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade004",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade005",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade009",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade014",
        ],
    ),
    "SC_Ashen_Fab_SwingHeavy": (
        0.84, 0.96, 0.95, 1.08,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade053",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade060",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade061",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwingingBlade062",
        ],
    ),
    "SC_Ashen_Fab_ParryClash": (
        0.94, 1.08, 0.95, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash003",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_SwordBladesClash005",
        ],
    ),
    "SC_Ashen_Fab_HitArmor": (
        0.92, 1.06, 0.92, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingArmor003",
        ],
    ),
    "SC_Ashen_Fab_BlockThud": (
        0.92, 1.06, 0.90, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield005",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_HittingAShield006",
        ],
    ),
    "SC_Ashen_Fab_SwordDraw": (
        0.95, 1.05, 0.92, 1.05,
        [
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawingTheSword001",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawingTheSword002",
            "/Game/cplomedia_UltimateMedievalWeapons/WAV/WAV_DrawingTheSword003",
        ],
    ),
}

VFX_CHECKS = [
    "/Game/Sparks_Embers/Niagara/NS_Sparks08",
    "/Game/Vefects/VFX_Free_Blood/VFX/Particles/Once/NS_Blood_Splat_Directional_01_Floor_Once",
]

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()


def _import_motifect_kick(john_skm, john_skel):
    if not KICK_FBX.is_file():
        raise RuntimeError(f"Missing Motifect kick FBX: {KICK_FBX}")
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", False)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("skeleton", john_skel)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_ANIMATION)
    ui.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    ui.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
    ui.anim_sequence_import_data.set_editor_property("do_not_import_curve_with_zero", False)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(KICK_FBX))
    task.set_editor_property("destination_path", FP_PKG)
    task.set_editor_property("destination_name", "A_John_1P_Kick")
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", ui)
    at.import_asset_tasks([task])

    seq = unreal.load_asset(f"{FP_PKG}/A_John_1P_Kick")
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError("Failed importing A_John_1P_Kick")
    seq.set_editor_property("retarget_source_asset", john_skm)
    seq.set_editor_property("force_root_lock", True)
    seq.set_editor_property("enable_root_motion", False)
    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    print(f"[FAB_SETUP] Imported A_John_1P_Kick len={seq.get_play_length():.3f}s")
    return {"name": "A_John_1P_Kick", "len": round(float(seq.get_play_length()), 4)}


def _measure_hand_r(seq, john_skm, t: float) -> list[float]:
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(-17.0, 0.0, -178.0), unreal.Rotator(0.0, 0.0, 0.0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(john_skm)
        comp.set_world_location_and_rotation(unreal.Vector(-17.0, 0.0, -178.0), unreal.Rotator(0.0, 0.0, -90.0), False, True)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, seq, t)
        tf = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD)
        return [float(tf.translation.x), float(tf.translation.y), float(tf.translation.z)]
    finally:
        actor_sub.destroy_actor(actor)


def _capture_unretargeted_frame0(seq, bone_names):
    """Temporarily clear retarget_source_asset so get_bone_pose_for_frame reads exact raw local bone keys."""
    prev_rsa = seq.get_editor_property("retarget_source_asset")
    seq.set_editor_property("retarget_source_asset", None)
    try:
        out = {}
        for bn in bone_names:
            tf = unreal.AnimationLibrary.get_bone_pose_for_frame(seq, bn, 0, False)
            out[bn] = (None, tf.translation, tf.rotation, tf.scale3d)
        return out
    finally:
        seq.set_editor_property("retarget_source_asset", prev_rsa)


def _align_exouch_guard_idle(john_skm):
    """Build seamless 2.0s A_John_1P_Exouch_GuardIdle anchored to Exouch UE5 L1 frame 0 (0.00cm jump)."""
    src_pkg = f"{FP_PKG}/A_John_1P_Exouch_L1_SlashRL"
    dst_pkg = f"{FP_PKG}/A_John_1P_Exouch_GuardIdle"
    if not eal.does_asset_exist(src_pkg):
        raise RuntimeError(f"Missing {src_pkg}")
    if eal.does_asset_exist(dst_pkg):
        eal.delete_asset(dst_pkg)
    if not eal.duplicate_asset(src_pkg, dst_pkg):
        raise RuntimeError(f"Failed duplicating {src_pkg} -> {dst_pkg}")

    idle_seq = unreal.load_asset(dst_pkg)
    l1_seq = unreal.load_asset(src_pkg)
    if not isinstance(idle_seq, unreal.AnimSequence) or not isinstance(l1_seq, unreal.AnimSequence):
        raise RuntimeError("Missing A_John_1P_Exouch_GuardIdle or A_John_1P_Exouch_L1_SlashRL")

    h_l1 = _measure_hand_r(l1_seq, john_skm, 0.0)
    ctrl = idle_seq.controller
    n_target = 61  # 2.00 s seamless breathing loop @ 30 fps
    bone_names = list(unreal.AnimationLibrary.get_animation_track_names(idle_seq))
    base_raw = _capture_unretargeted_frame0(idle_seq, bone_names)

    pelv_n = unreal.Name("pelvis")
    spine2_n = unreal.Name("spine_02")
    clav_r_n = unreal.Name("clavicle_r")

    ctrl.open_bracket("Build seamless Exouch GuardIdle breathing loop from L1 frame 0")
    ctrl.set_number_of_frames(unreal.FrameNumber(n_target - 1))
    for bn in bone_names:
        _, p0, q0, s0 = base_raw[bn]
        pos_keys, rot_keys, scl_keys = [], [], []
        for k in range(n_target):
            # Exact sin(0) == sin(2*pi) == 0 -> frame 0 and last frame match L1 frame 0 identically
            phase = (k / float(n_target - 1)) * 2.0 * math.pi
            breath = math.sin(phase)
            p = unreal.Vector(p0.x, p0.y, p0.z)
            q = unreal.Quat(q0.x, q0.y, q0.z, q0.w)
            if bn == pelv_n:
                p = p + unreal.Vector(0.0, 0.0, 0.45 * breath)
            elif bn == spine2_n:
                dq = unreal.Rotator(0.0, 0.0, 0.55 * breath).quaternion()
                q = q * dq
                q.normalize()
            elif bn == clav_r_n:
                dq = unreal.Rotator(0.0, 0.65 * breath, 0.0).quaternion()
                q = q * dq
                q.normalize()
            pos_keys.append(p)
            rot_keys.append(q)
            scl_keys.append(s0)
        ctrl.set_bone_track_keys(bn, pos_keys, rot_keys, scl_keys)
    ctrl.close_bracket()

    idle_seq.set_editor_property("retarget_source_asset", john_skm)
    idle_seq.set_editor_property("force_root_lock", True)
    idle_seq.set_editor_property("enable_root_motion", False)
    eal.save_loaded_asset(idle_seq, only_if_is_dirty=False)

    h_after = _measure_hand_r(idle_seq, john_skm, 0.0)
    err = math.sqrt(sum((a - b) ** 2 for a, b in zip(h_after, h_l1)))
    print(f"[FAB_SETUP] Built seamless A_John_1P_Exouch_GuardIdle len={idle_seq.get_play_length():.3f}s hand_r={[round(v,2) for v in h_after]} err={err:.3f}cm")
    if err > 0.25:
        raise RuntimeError(f"GuardIdle frame 0 drifted from L1 frame 0 by {err:.2f} cm")
    return {"len": round(float(idle_seq.get_play_length()), 4), "hand_r_t0": [round(v, 2) for v in h_after], "err_cm": round(err, 4)}


def _build_exouch_push(john_skm):
    """Synthesize A_John_1P_Exouch_Push directly from A_John_1P_Exouch_BlockLoop (block guard shoved forward)."""
    src_pkg = f"{FP_PKG}/A_John_1P_Exouch_BlockLoop"
    dst_pkg = f"{FP_PKG}/A_John_1P_Exouch_Push"
    if not eal.does_asset_exist(src_pkg):
        raise RuntimeError(f"Missing {src_pkg}")
    if eal.does_asset_exist(dst_pkg):
        eal.delete_asset(dst_pkg)
    if not eal.duplicate_asset(src_pkg, dst_pkg):
        raise RuntimeError(f"Failed duplicating {src_pkg} -> {dst_pkg}")

    seq = unreal.load_asset(dst_pkg)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Failed loading {dst_pkg}")

    # Trim to 18 frames @ 30fps = 0.60s (matches Push node 0.17 + 0.14 + 0.30 = 0.61s)
    ctrl = seq.controller
    n_target = 19  # frames 0..18 -> 0.60s
    bone_names = list(unreal.AnimationLibrary.get_animation_track_names(seq))

    # Capture frame 0 raw track transforms for all tracks from BlockLoop (zero retarget double-offset!)
    base_raw = _capture_unretargeted_frame0(seq, bone_names)

    # Smooth push envelope over 19 frames (u = 0..1):
    #   Windup [0.00..0.28]: pull guard back slightly (-3.5 cm)
    #   Active [0.28..0.52]: punch forward hard (+13 cm pelvis + forward clavicle/upperarm/lowerarm drive = ~24 cm shove!)
    #   Recovery [0.52..1.00]: settle cleanly back to block guard
    def push_curve(u: float) -> float:
        if u < 0.28:
            t = u / 0.28
            return -0.22 * math.sin(t * math.pi * 0.5)
        if u < 0.52:
            t = (u - 0.28) / 0.24
            s = t * t * (3.0 - 2.0 * t)
            return -0.22 + 1.22 * s
        t = (u - 0.52) / 0.48
        s = t * t * (3.0 - 2.0 * t)
        return 1.0 - s

    ctrl.open_bracket("Synthesize Exouch Block-Push")
    ctrl.set_number_of_frames(unreal.FrameNumber(n_target - 1))

    pelv_n = unreal.Name("pelvis")
    arm_boosts = {
        unreal.Name("spine_02"):   unreal.Rotator(0.0, 0.0, -5.0),
        unreal.Name("clavicle_r"): unreal.Rotator(0.0, -6.0, -6.0),
        unreal.Name("clavicle_l"): unreal.Rotator(0.0, -6.0, 6.0),
        unreal.Name("upperarm_r"): unreal.Rotator(0.0, -16.0, -8.0),
        unreal.Name("lowerarm_r"): unreal.Rotator(0.0, 22.0, 0.0),
        unreal.Name("upperarm_l"): unreal.Rotator(0.0, -14.0, 6.0),
    }

    for bn in bone_names:
        _, p0, q0, s0 = base_raw[bn]
        pos_keys, rot_keys, scl_keys = [], [], []
        for k in range(n_target):
            u = k / float(n_target - 1)
            w = push_curve(u)
            p = unreal.Vector(p0.x, p0.y, p0.z)
            q = unreal.Quat(q0.x, q0.y, q0.z, q0.w)
            if bn == pelv_n:
                # Character +Y = camera +X forward (keep <= 13 cm so SampleSequencePose 14 cm clamp never clips!)
                p = p + unreal.Vector(0.0, 12.5 * w, 2.0 * max(0.0, w))
            elif bn in arm_boosts:
                dr = arm_boosts[bn]
                dq = unreal.Rotator(dr.roll * w, dr.pitch * w, dr.yaw * w).quaternion()
                q = q * dq
                q.normalize()
            pos_keys.append(p)
            rot_keys.append(q)
            scl_keys.append(s0)
        ctrl.set_bone_track_keys(bn, pos_keys, rot_keys, scl_keys)

    ctrl.close_bracket()
    seq.set_editor_property("retarget_source_asset", john_skm)
    seq.set_editor_property("force_root_lock", True)
    seq.set_editor_property("enable_root_motion", False)
    eal.save_loaded_asset(seq, only_if_is_dirty=False)

    h0 = _measure_hand_r(seq, john_skm, 0.0)
    h_peak = _measure_hand_r(seq, john_skm, 0.30)
    shove_fwd_cm = h_peak[0] - h0[0]
    print(f"[FAB_SETUP] Built A_John_1P_Exouch_Push len={seq.get_play_length():.3f}s h0={[round(v,1) for v in h0]} h_peak={[round(v,1) for v in h_peak]} shove_fwd={shove_fwd_cm:.1f}cm")
    if shove_fwd_cm < 8.0:
        raise RuntimeError(f"A_John_1P_Exouch_Push forward shove too small: {shove_fwd_cm:.1f} cm")
    return {"len": round(float(seq.get_play_length()), 4), "shove_fwd_cm": round(shove_fwd_cm, 2)}


def _build_sound_cues():
    eal.make_directory(SFX_CUE_PKG)
    built = {}
    for cue_name, (pmin, pmax, vmin, vmax, wav_pkgs) in SOUND_CUE_SPECS.items():
        cue_pkg = f"{SFX_CUE_PKG}/{cue_name}"
        if eal.does_asset_exist(cue_pkg):
            eal.delete_asset(cue_pkg)
        cue = at.create_asset(cue_name, SFX_CUE_PKG, unreal.SoundCue, unreal.SoundCueFactoryNew())
        if not isinstance(cue, unreal.SoundCue):
            raise RuntimeError(f"Failed creating SoundCue {cue_pkg}")

        mod = unreal.new_object(unreal.SoundNodeModulator, outer=cue)
        mod.set_editor_property("pitch_min", pmin)
        mod.set_editor_property("pitch_max", pmax)
        mod.set_editor_property("volume_min", vmin)
        mod.set_editor_property("volume_max", vmax)

        rnd = unreal.new_object(unreal.SoundNodeRandom, outer=cue)
        players = []
        weights = []
        for wp in wav_pkgs:
            sw = unreal.load_asset(wp)
            if not isinstance(sw, unreal.SoundWave):
                raise RuntimeError(f"Missing migrated cplomedia SoundWave: {wp}")
            pl = unreal.new_object(unreal.SoundNodeWavePlayer, outer=cue)
            pl.set_editor_property("sound_wave", sw)
            pl.set_editor_property("looping", False)
            players.append(pl)
            weights.append(1.0)

        rnd.set_editor_property("child_nodes", players)
        rnd.set_editor_property("weights", weights)
        mod.set_editor_property("child_nodes", [rnd])
        cue.set_editor_property("first_node", mod)
        eal.save_loaded_asset(cue, only_if_is_dirty=False)
        built[cue_name] = len(players)
        print(f"[FAB_SETUP] Built SoundCue {cue_pkg} ({len(players)} WAVs)")
    return built


def _verify_vfx():
    ar = unreal.AssetRegistryHelpers.get_asset_registry()
    dep_opts = unreal.AssetRegistryDependencyOptions(
        include_soft_package_references=True,
        include_hard_package_references=True,
    )
    res = {}
    for pkg in VFX_CHECKS:
        obj = unreal.load_asset(pkg)
        if not isinstance(obj, unreal.NiagaraSystem):
            raise RuntimeError(f"Failed loading migrated NiagaraSystem: {pkg}")
        deps = [str(d) for d in ar.get_dependencies(pkg, dep_opts) if str(d).startswith("/Game/")]
        missing = [d for d in deps if not eal.does_asset_exist(d)]
        if missing:
            raise RuntimeError(f"Migrated VFX {pkg} has missing dependencies: {missing}")
        res[pkg] = {"loaded": True, "game_deps": len(deps), "missing": missing}
        print(f"[FAB_SETUP] Verified NiagaraSystem {pkg} (game_deps={len(deps)}, missing=0)")
    return res


def main() -> None:
    john_skm = unreal.load_asset(JOHN_BODY_PATH)
    john_skel = unreal.load_asset(JOHN_SKEL_PATH)
    if not john_skm or not john_skel:
        raise RuntimeError("Missing John MetaHuman mesh/skeleton")

    report = {
        "kick": _import_motifect_kick(john_skm, john_skel),
        "guard_idle_align": _align_exouch_guard_idle(john_skm),
        "push": _build_exouch_push(john_skm),
        "sound_cues": _build_sound_cues(),
        "vfx": _verify_vfx(),
    }
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(f"FAB_SETUP_OK report={REPORT_PATH}")


if __name__ == "__main__":
    main()
