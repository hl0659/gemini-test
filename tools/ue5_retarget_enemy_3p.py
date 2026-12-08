"""Retarget curated AniBearlee (KnightAnimation) + SoerGame (SwordCombatAnimations) 3P sword clips
onto SK_Ashen_MetaHuman for A2 Enemy Animation Foundation.

Expects temporary staged source folders under Content/KnightAnimation/ and Content/SwordCombatAnimations/
(copied from $env:ASHEN_FAB_VAULT before launch and deleted immediately after exit so zero vendor
mannequin/demo assets remain in git).

Outputs clean SK_Ashen_MetaHuman AnimSequences under:
  /Game/Art/Animations/Enemy3P/A_Enemy3P_*

Fail-closed checks:
  - Every requested source clip loads and retargets cleanly onto SK_Ashen_MetaHuman.
  - retarget_source_asset = MHC_JohnAshenSpire_Body (prevents +30cm MetaHuman height drift).
  - Locomotion/guard/hit/groggy/shout clips: force_root_lock=True, enable_root_motion=False.
  - Attack clips: enable_root_motion preserved from source (root-motion attacks keep force_root_lock=False
    and enable_root_motion=True so CMC + MotionWarping drive grounded lunges).
  - Measures root translation and blade-tip velocity curve across every attack clip and writes
    Saved/QA/Enemy3P/enemy3p_retarget_report.json so AnimMontage notify windows are data-measured.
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
JOHN_IKRIG_PATH = "/Game/MetaHumans/Common/Rigs/IK_Ashen_MetaHuman.IK_Ashen_MetaHuman"

KNIGHT_ROOT = "/Game/" + "KnightAnimation"
KNIGHT_MESH = f"{KNIGHT_ROOT}/Demo/DemoCharacters/Rig_Knight_Base.Rig_Knight_Base"
KNIGHT_IKRIG = f"{KNIGHT_ROOT}/Demo/DemoCharacters/IK_Knight.IK_Knight"

SOER_ROOT = "/Game/" + "SwordCombatAnimations"
SOER_MESH = f"{SOER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

TEMP_RIG_PKG = f"{KNIGHT_ROOT}/_TempRigs"
OUT_PKG = "/Game/Art/Animations/Enemy3P"
REPORT_PATH = repo_path("Saved", "QA", "Enemy3P", "enemy3p_retarget_report.json")

# (source_asset_pkg, output_name, want_root_motion)
KNIGHT_CLIPS = [
    # Idle + 8-dir Combat Walk + 8-dir Combat Run (all in-place)
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Idle",                      "A_Enemy3P_Idle",         False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_Front",            "A_Enemy3P_Walk_F",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_FrontLeftFront",   "A_Enemy3P_Walk_FL",      False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_FrontRight",       "A_Enemy3P_Walk_FR",      False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_Left",             "A_Enemy3P_Walk_L",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_Right",            "A_Enemy3P_Walk_R",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_Back",             "A_Enemy3P_Walk_B",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_BackLeft",         "A_Enemy3P_Walk_BL",      False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoWalk_BackRightBack",    "A_Enemy3P_Walk_BR",      False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_Front",             "A_Enemy3P_Run_F",        False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_LeftFront",         "A_Enemy3P_Run_FL",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_RightFront",        "A_Enemy3P_Run_FR",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_Left",              "A_Enemy3P_Run_L",        False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_Right",             "A_Enemy3P_Run_R",        False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_Back",              "A_Enemy3P_Run_B",        False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_LeftBack",          "A_Enemy3P_Run_BL",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_LocoRun_RightBack",         "A_Enemy3P_Run_BR",       False),
    # Attacks (root motion enabled on source clips)
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_BasicAttack_01",            "A_Enemy3P_SlashRight",   True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_BasicAttack_02",            "A_Enemy3P_SlashLeft",    True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_BasicAttack_03",            "A_Enemy3P_Overhead",     True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Skill_Stab",                "A_Enemy3P_Thrust",       True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_BasicAttack_05",            "A_Enemy3P_HeavySlash",   True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Skill_DashAttack",          "A_Enemy3P_DashAttack",   True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Skill_Smash",               "A_Enemy3P_HeavySmash",   False),
    # Defense / Hit Reacts / Posture Break / Shout (in-place)
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Guard_Start",               "A_Enemy3P_Guard_Start",  False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Guard_Loop",                "A_Enemy3P_Guard_Loop",   False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Guard_End",                 "A_Enemy3P_Guard_End",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Parrying",                  "A_Enemy3P_Parry",        False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Front",           "A_Enemy3P_Hit_Front",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Back",            "A_Enemy3P_Hit_Back",     False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Left",            "A_Enemy3P_Hit_Left",     False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Right",           "A_Enemy3P_Hit_Right",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Start",              "A_Enemy3P_Groggy_Start", False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Loop",               "A_Enemy3P_Groggy_Loop",  False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_End",                "A_Enemy3P_Groggy_End",   False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Skill_Shouting",            "A_Enemy3P_Shout",        False),
]

SOER_CLIPS = [
    (f"{SOER_ROOT}/Animations/AS_Heavyttack",    "A_Enemy3P_Soer_HeavyAttack",  False),
    (f"{SOER_ROOT}/Animations/AS_LungeForward",  "A_Enemy3P_Soer_LungeForward", False),
]

ATTACK_NAMES = {
    "A_Enemy3P_SlashRight",
    "A_Enemy3P_SlashLeft",
    "A_Enemy3P_Overhead",
    "A_Enemy3P_Thrust",
    "A_Enemy3P_HeavySlash",
    "A_Enemy3P_DashAttack",
    "A_Enemy3P_HeavySmash",
    "A_Enemy3P_Soer_HeavyAttack",
    "A_Enemy3P_Soer_LungeForward",
}

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()


def _ensure_auto_ikrig(name: str, pkg_dir: str, skm) -> unreal.IKRigDefinition:
    pkg = f"{pkg_dir}/{name}"
    if eal.does_asset_exist(pkg):
        eal.delete_asset(pkg)
    eal.make_directory(pkg_dir)
    rig = at.create_asset(name, pkg_dir, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    ctrl.set_skeletal_mesh(skm)
    ok = ctrl.apply_auto_generated_retarget_definition()
    chains = [str(c.chain_name) for c in ctrl.get_retarget_chains()]
    unreal.log(f"[ENEMY3P_IKRIG] {name}: auto={ok} root={ctrl.get_retarget_root()} chains={chains}")
    return rig


def _ensure_retargeter(name: str, pkg_dir: str, src_rig, dst_rig) -> unreal.IKRetargeter:
    pkg = f"{pkg_dir}/{name}"
    if eal.does_asset_exist(pkg):
        eal.delete_asset(pkg)
    eal.make_directory(pkg_dir)
    rtg = at.create_asset(name, pkg_dir, unreal.IKRetargeter, unreal.IKRetargetFactory())
    ctrl = unreal.IKRetargeterController.get_controller(rtg)
    if hasattr(ctrl, "remove_all_ops"):
        ctrl.remove_all_ops()
    ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    ctrl.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    ctrl.add_default_ops()
    ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.SOURCE, src_rig)
    ctrl.assign_ik_rig_to_all_ops(unreal.RetargetSourceOrTarget.TARGET, dst_rig)
    ctrl.auto_map_chains(unreal.AutoMapChainType.FUZZY, True)
    ctrl.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)
    # Log ops so we know whether RootMotionOp is present
    op_names = []
    for i in range(ctrl.get_num_retarget_ops()):
        op_names.append(str(ctrl.get_op_name(i)))
    unreal.log(f"[ENEMY3P_RTG] {name}: ops={op_names}")
    return rtg


def _retarget_one(src_pkg: str, out_name: str, want_rm: bool, src_skm, john_skm, john_skel, rtg):
    ad = eal.find_asset_data(src_pkg)
    if not ad or not ad.is_valid():
        raise RuntimeError(f"Missing staged 3P source clip: {src_pkg}")
    src_anim = ad.get_asset()
    if not isinstance(src_anim, unreal.AnimSequence):
        raise RuntimeError(f"Source asset is not AnimSequence: {src_pkg}")

    out_pkg = f"{OUT_PKG}/{out_name}"
    if eal.does_asset_exist(out_pkg):
        eal.delete_asset(out_pkg)

    stage_dir = f"{OUT_PKG}/_RetargetTmp"
    if eal.does_directory_exist(stage_dir):
        eal.delete_directory(stage_dir)
    eal.make_directory(stage_dir)

    res = unreal.IKRetargetBatchOperation.duplicate_and_retarget(
        assets_to_retarget=[ad],
        source_mesh=src_skm,
        target_mesh=john_skm,
        ik_retarget_asset=rtg,
        search="",
        replace="",
        prefix="",
        suffix="",
        target_path=stage_dir,
        use_source_path=False,
        include_referenced_assets=False,
        overwrite_existing_files=True,
    )
    if not res:
        raise RuntimeError(f"IKRetargetBatchOperation returned empty for {src_pkg}")

    gen_pkg = str(res[0].package_name)
    if not eal.rename_asset(gen_pkg, out_pkg):
        raise RuntimeError(f"Failed renaming {gen_pkg} -> {out_pkg}")
    eal.delete_directory(stage_dir)

    seq = unreal.load_asset(out_pkg)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Failed loading retargeted AnimSequence: {out_pkg}")
    if seq.get_skeleton() != john_skel:
        raise RuntimeError(f"Skeleton mismatch on {out_pkg}: {seq.get_skeleton()} != {john_skel}")

    # Critical for 6'4" MetaHuman parity: always set retarget_source_asset
    seq.set_editor_property("retarget_source_asset", john_skm)
    if want_rm:
        seq.set_editor_property("enable_root_motion", True)
        seq.set_editor_property("force_root_lock", False)
        seq.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
    else:
        seq.set_editor_property("enable_root_motion", False)
        seq.set_editor_property("force_root_lock", True)

    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


def _measure_root_and_strike(clips: dict, john_skm) -> dict:
    """Measure exact root displacement and weapon_r_socket blade-tip speed curve for every clip."""
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor,
        unreal.Vector(0.0, 0.0, 0.0),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    if not actor:
        raise RuntimeError("Failed to spawn audit SkeletalMeshActor")
    builder = unreal.AshenPillar2AssetBuilder
    report = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(john_skm)
        comp.set_world_location_and_rotation(
            unreal.Vector(0.0, 0.0, 0.0),
            unreal.Rotator(0.0, 0.0, -90.0),
            False,
            True,
        )
        for name, seq in clips.items():
            dur = float(seq.get_play_length())
            rm = bool(seq.get_editor_property("enable_root_motion"))
            # Measure root displacement via AnimationLibrary.extract_root_track_transform if available
            root_disp_cm = 0.0
            root_vec = [0.0, 0.0, 0.0]
            try:
                t0 = unreal.AnimationLibrary.extract_root_track_transform(seq, 0.0)
                t1 = unreal.AnimationLibrary.extract_root_track_transform(seq, dur)
                dx = float(t1.translation.x - t0.translation.x)
                dy = float(t1.translation.y - t0.translation.y)
                dz = float(t1.translation.z - t0.translation.z)
                root_vec = [round(dx, 2), round(dy, 2), round(dz, 2)]
                root_disp_cm = round(math.sqrt(dx * dx + dy * dy + dz * dz), 2)
            except Exception as ex:
                unreal.log_warning(f"[ENEMY3P_RM_WARN] {name}: {ex}")

            entry = {
                "duration_s": round(dur, 4),
                "enable_root_motion": rm,
                "root_disp_cm": root_disp_cm,
                "root_vec_cm": root_vec,
            }

            if name in ATTACK_NAMES:
                # Sample blade tip (+92cm along socket +Z) every ~25ms to find true swing arc & peak speed
                steps = max(24, int(round(dur / 0.025)))
                dt = dur / float(steps)
                tips = []
                times = []
                for i in range(steps + 1):
                    t = min(dur, i * dt)
                    builder.pose_skeletal_mesh_at_time(comp, seq, t)
                    wr = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD)
                    tip = wr.translation + wr.rotation.get_axis_z() * 92.0
                    tips.append((float(tip.x), float(tip.y), float(tip.z)))
                    times.append(t)

                speeds = []
                for i in range(len(tips) - 1):
                    dx = tips[i + 1][0] - tips[i][0]
                    dy = tips[i + 1][1] - tips[i][1]
                    dz = tips[i + 1][2] - tips[i][2]
                    spd = math.sqrt(dx * dx + dy * dy + dz * dz) / max(1e-4, dt)
                    speeds.append((0.5 * (times[i] + times[i + 1]), spd))

                # Ignore tail recovery spikes after 75% of clip length when finding primary strike peak
                primary_candidates = [s for s in speeds if 0.08 * dur <= s[0] <= 0.72 * dur]
                peak_t, peak_spd = max(primary_candidates, key=lambda x: x[1])
                thresh = peak_spd * 0.48
                # Walk backward/forward from peak_t to find contiguous active swing window
                peak_idx = next(idx for idx, s in enumerate(speeds) if s[0] == peak_t)
                a_start = peak_idx
                while a_start > 0 and speeds[a_start - 1][1] >= thresh:
                    a_start -= 1
                a_end = peak_idx
                while a_end + 1 < len(speeds) and speeds[a_end + 1][1] >= thresh:
                    a_end += 1

                active_start = max(0.18, round(speeds[a_start][0], 3))
                active_end = min(dur - 0.10, round(max(active_start + 0.14, speeds[a_end][0] + dt), 3))
                entry.update({
                    "peak_tip_speed_cms": round(peak_spd, 1),
                    "peak_tip_time_s": round(peak_t, 3),
                    "measured_active_start_s": active_start,
                    "measured_active_end_s": active_end,
                    "peak_tip_pos_cm": [round(v, 1) for v in tips[peak_idx]],
                })
                unreal.log(
                    f"[ENEMY3P_ATK] {name:28s} dur={dur:.3f}s rm={rm} root={root_disp_cm:5.1f}cm "
                    f"peak={peak_t:.3f}s ({peak_spd:.0f}cm/s) active=[{active_start:.3f}..{active_end:.3f}]"
                )
            else:
                unreal.log(f"[ENEMY3P_CLIP] {name:28s} dur={dur:.3f}s rm={rm} root={root_disp_cm:5.1f}cm")

            # Fail-closed grounded pose height audit at t=0.10s (catches pelvis-at-Z=0 floor-sink regressions!)
            builder.pose_skeletal_mesh_at_time(comp, seq, min(0.10, dur * 0.5))
            pz = round(float(comp.get_socket_transform("pelvis", unreal.RelativeTransformSpace.RTS_WORLD).translation.z), 1)
            hz = round(float(comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_WORLD).translation.z), 1)
            flz = round(float(comp.get_socket_transform("foot_l", unreal.RelativeTransformSpace.RTS_WORLD).translation.z), 1)
            frz = round(float(comp.get_socket_transform("foot_r", unreal.RelativeTransformSpace.RTS_WORLD).translation.z), 1)
            entry["pose_z_cm"] = {"pelvis": pz, "head": hz, "foot_l": flz, "foot_r": frz}

            standing_check = (name == "A_Enemy3P_Idle" or name.startswith("A_Enemy3P_Walk_") or name.startswith("A_Enemy3P_Run_")
                              or name in ("A_Enemy3P_SlashRight", "A_Enemy3P_SlashLeft", "A_Enemy3P_Overhead", "A_Enemy3P_Guard_Loop"))
            if standing_check and (pz < 55.0 or hz < 120.0 or min(flz, frz) < -15.0):
                raise RuntimeError(
                    f"GROUNDED_POSE_FAIL on {name}: pelvis_z={pz}cm head_z={hz}cm foot_l_z={flz}cm foot_r_z={frz}cm "
                    f"(expected pelvis>=55, head>=120, feet>=-15)"
                )

            report[name] = entry
    finally:
        actor_sub.destroy_actor(actor)
    return report


def main() -> None:
    john_skm = unreal.load_asset(JOHN_BODY_PATH)
    john_skel = unreal.load_asset(JOHN_SKEL_PATH)
    john_rig = unreal.load_asset(JOHN_IKRIG_PATH)
    knight_skm = unreal.load_asset(KNIGHT_MESH)
    knight_rig = unreal.load_asset(KNIGHT_IKRIG)
    soer_skm = unreal.load_asset(SOER_MESH)

    if not john_skm or not john_skel or not john_rig:
        raise RuntimeError("Missing John MetaHuman mesh/skeleton/IKRig")
    if not knight_skm:
        raise RuntimeError(f"Missing staged AniBearlee mesh: {KNIGHT_MESH}")
    if not soer_skm:
        raise RuntimeError(f"Missing staged SoerGame mesh: {SOER_MESH}")

    # Always generate a clean UE 5.9 auto IKRig for Rig_Knight_Base so PelvisMotionOp gets the real pelvis
    # (legacy vendor IK_Knight pins pelvis Z to ~1 cm under UE 5.9 op-stack retargeting!).
    knight_rig = _ensure_auto_ikrig("IK_AniBearlee_Auto", TEMP_RIG_PKG, knight_skm)
    kctrl = unreal.IKRigController.get_controller(knight_rig)
    kroot = str(kctrl.get_retarget_root())
    kchains = [str(c.chain_name) for c in kctrl.get_retarget_chains()]
    unreal.log(f"[ENEMY3P_KNIGHT_AUTO] root={kroot} chains={kchains}")
    if kroot.lower() in ("none", "", "root") or len(kchains) < 5:
        # Fallback: copy vendor IK_Knight and fix its retarget root to pelvis if needed
        unreal.log_warning(f"[ENEMY3P_KNIGHT_FALLBACK] Auto IKRig insufficient (root={kroot} chains={len(kchains)}); trying vendor IK_Knight")
        vendor_rig = unreal.load_asset(KNIGHT_IKRIG)
        if not vendor_rig:
            raise RuntimeError("Neither auto IKRig nor vendor IK_Knight available")
        vctrl = unreal.IKRigController.get_controller(vendor_rig)
        vroot = str(vctrl.get_retarget_root())
        unreal.log(f"[ENEMY3P_KNIGHT_VENDOR] root={vroot} chains={[str(c.chain_name) for c in vctrl.get_retarget_chains()]}")
        knight_rig = vendor_rig

    soer_rig = _ensure_auto_ikrig("IK_SoerGame_Manny", TEMP_RIG_PKG, soer_skm)
    rtg_knight = _ensure_retargeter("RTG_AniBearlee_To_John", TEMP_RIG_PKG, knight_rig, john_rig)
    rtg_soer = _ensure_retargeter("RTG_SoerManny_To_John", TEMP_RIG_PKG, soer_rig, john_rig)

    eal.make_directory(OUT_PKG)
    clips = {}
    for src_pkg, out_name, want_rm in KNIGHT_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, knight_skm, john_skm, john_skel, rtg_knight)
    for src_pkg, out_name, want_rm in SOER_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, soer_skm, john_skm, john_skel, rtg_soer)

    report = _measure_root_and_strike(clips, john_skm)
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps({"clips": report}, indent=2) + "\n", encoding="utf-8")
    unreal.log(f"ENEMY3P_RETARGET_OK count={len(clips)} report={REPORT_PATH}")


if __name__ == "__main__":
    main()
