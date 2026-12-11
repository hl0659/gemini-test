"""Retarget curated heavy-brute Fab vault clips (SoerGame MonsterAnims + SwordCombatAnimations +
KnightAnimation + JohnAshenSpire 8-dir locomotion) onto SKM_Monster_HighlandTroll's 54-bone skeleton,
bake tight maul closed-fist grip + animated tusked roar jaw + grounded Windup-only forward lunges,
and build:
  - Config/Animation/HighlandTroll_MontageTimings.json
  - Saved/QA/HighlandTroll/troll_retarget_report.json
  - /Game/Art/Animations/HighlandTroll/BS_HighlandTroll_CombatLocomotion
  - /Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_*
  - /Game/Art/Animations/HighlandTroll/ABP_Ashen_HighlandTroll
  - /Game/Data/AI/VP_Ashen_HighlandTroll, DA_Archetype_HeavyBrute, DA_LootTable_HighlandTroll

Expects temporary staged folders Content/MonsterAnims/, Content/SwordCombatAnimations/, and
Content/KnightAnimation/ (copied from $env:ASHEN_FAB_VAULT before launch and deleted right after exit).
"""
from __future__ import annotations

import json
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

TROLL_MESH_PATH = "/Game/Art/Characters/Monsters/SKM_Monster_HighlandTroll/SKM_Monster_HighlandTroll.SKM_Monster_HighlandTroll"

JOHN_MESH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
JOHN_COMBAT = "/Game/Art/Animations/JohnAshenSpire/Combat"
JOHN_LOCO = "/Game/Art/Animations/JohnAshenSpire/Locomotion"

MONSTER_ROOT = "/Game/" + "MonsterAnims"
MONSTER_MESH = f"{MONSTER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

SOER_ROOT = "/Game/" + "SwordCombatAnimations"
SOER_MESH = f"{SOER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

KNIGHT_ROOT = "/Game/" + "KnightAnimation"
KNIGHT_MESH = f"{KNIGHT_ROOT}/Demo/DemoCharacters/Rig_Knight_Base.Rig_Knight_Base"

TEMP_RIG_PKG = f"{MONSTER_ROOT}/_TempTrollRigs"
OUT_PKG = "/Game/Art/Animations/HighlandTroll"
REPORT_PATH = str(repo_path("Saved", "QA", "HighlandTroll", "troll_retarget_report.json"))
TIMINGS_CONFIG_PATH = str(repo_path("Config", "Animation", "HighlandTroll_MontageTimings.json"))

MAUL_LEN_CM = 148.0

JOHN_CLIPS = [
    (f"{JOHN_COMBAT}/A_John_Combat_Idle_01",     "A_HighlandTroll_Idle",    False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_F",  "A_HighlandTroll_Walk_F",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_FL", "A_HighlandTroll_Walk_FL", False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_FR", "A_HighlandTroll_Walk_FR", False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_LL", "A_HighlandTroll_Walk_L",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_RL", "A_HighlandTroll_Walk_R",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_B",  "A_HighlandTroll_Walk_B",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_BL", "A_HighlandTroll_Walk_BL", False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_BR", "A_HighlandTroll_Walk_BR", False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_F",   "A_HighlandTroll_Run_F",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_FL",  "A_HighlandTroll_Run_FL",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_FR",  "A_HighlandTroll_Run_FR",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_LL",  "A_HighlandTroll_Run_L",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_RL",  "A_HighlandTroll_Run_R",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_B",   "A_HighlandTroll_Run_B",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_BL",  "A_HighlandTroll_Run_BL",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_BR",  "A_HighlandTroll_Run_BR",  False),
]

MONSTER_CLIPS = [
    (f"{MONSTER_ROOT}/Animations/AS_HitTheGroundR",  "A_HighlandTroll_Overhead",           False),
    (f"{MONSTER_ROOT}/Animations/AS_AttackRightHand","A_HighlandTroll_SlashRight",         False),
    (f"{MONSTER_ROOT}/Animations/AS_AttckLeftHand",  "A_HighlandTroll_SlashLeft",          False),
    (f"{MONSTER_ROOT}/Animations/AS_Scream",         "A_HighlandTroll_Shout",              False),
    (f"{MONSTER_ROOT}/Animations/AS_MonstrRest",     "A_HighlandTroll_Ambient_Rest",       False),
    (f"{MONSTER_ROOT}/Animations/AS_LoiokAround",    "A_HighlandTroll_Ambient_LookAround", False),
]

SOER_CLIPS = [
    (f"{SOER_ROOT}/Animations/AS_Heavyttack",        "A_HighlandTroll_Overhead_Alt",   False),
    (f"{SOER_ROOT}/Animations/AS_LightAttack",       "A_HighlandTroll_SlashRight_Alt", False),
    (f"{SOER_ROOT}/Animations/AS_LungeForward",      "A_HighlandTroll_Thrust",         True),
    (f"{SOER_ROOT}/Animations/AS_LungeForward",      "A_HighlandTroll_DashAttack",     True),
]

KNIGHT_CLIPS = [
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Guard_Loop",       "A_HighlandTroll_Guard_Loop",  False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Parrying",         "A_HighlandTroll_Parry",       False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Front",  "A_HighlandTroll_Hit_Front",   False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Back",   "A_HighlandTroll_Hit_Back",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Left",   "A_HighlandTroll_Hit_Left",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Right",  "A_HighlandTroll_Hit_Right",   False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Start",     "A_HighlandTroll_Groggy_Start",False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Loop",      "A_HighlandTroll_Groggy_Loop", False),
]

JAW_PROFILES = {
    "A_HighlandTroll_Shout":        (0.14, 0.78, -15.0),
    "A_HighlandTroll_Overhead":     (0.12, 0.62, -13.0),
    "A_HighlandTroll_Overhead_Alt": (0.14, 0.62, -12.0),
    "A_HighlandTroll_DashAttack":   (0.10, 0.60, -13.0),
    "A_HighlandTroll_SlashRight":   (0.16, 0.56, -10.0),
    "A_HighlandTroll_SlashLeft":    (0.16, 0.56, -10.0),
    "A_HighlandTroll_Hit_Front":    (0.06, 0.45, -10.0),
    "A_HighlandTroll_Groggy_Start": (0.10, 0.65, -11.0),
}

ATTACK_NAMES = {
    "A_HighlandTroll_SlashRight",
    "A_HighlandTroll_SlashRight_Alt",
    "A_HighlandTroll_SlashLeft",
    "A_HighlandTroll_Overhead",
    "A_HighlandTroll_Overhead_Alt",
    "A_HighlandTroll_Thrust",
    "A_HighlandTroll_DashAttack",
}

FINGER_BONES = [
    f"{fname}_{idx:02d}_{side}"
    for side in ("r", "l")
    for fname in ("thumb", "index", "middle", "ring", "pinky")
    for idx in (1, 2, 3)
]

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
    cur_root = str(ctrl.get_retarget_root()).lower()
    if cur_root in ("", "none", "root"):
        for cand in ("pelvis", "hips", "mixamorig:hips"):
            if ctrl.set_retarget_root(cand):
                break
    final_root = str(ctrl.get_retarget_root()).lower()
    if final_root in ("", "none", "root"):
        raise RuntimeError(f"[TROLL_IKRIG] {name}: failed to assign pelvis retarget root")
    unreal.log(f"[TROLL_IKRIG] {name}: auto={ok} root={ctrl.get_retarget_root()}")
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

    # Heavy brooding cave-troll forward shoulder lean (subtler than Skaven goblin hunch so 232 cm chest stays imposing)
    pose_offsets = [
        ("spine_01", unreal.Rotator(+3.0, 0.0, 0.0).quaternion()),
        ("spine_02", unreal.Rotator(+4.0, 0.0, 0.0).quaternion()),
        ("spine_03", unreal.Rotator(+3.0, 0.0, 0.0).quaternion()),
        ("neck_01",  unreal.Rotator(-5.0, 0.0, 0.0).quaternion()),
        ("head",     unreal.Rotator(-4.0, 0.0, 0.0).quaternion()),
    ]
    for bname, q in pose_offsets:
        ctrl.set_rotation_offset_for_retarget_pose_bone(bname, q, unreal.RetargetSourceOrTarget.TARGET)
    return rtg


def _retarget_one(src_pkg: str, out_name: str, want_rm: bool, src_skm, troll_skm, troll_skel, rtg):
    ad = eal.find_asset_data(src_pkg)
    if not ad or not ad.is_valid():
        raise RuntimeError(f"Missing staged Troll source clip: {src_pkg}")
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
        target_mesh=troll_skm,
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
    if seq.get_skeleton() != troll_skel:
        raise RuntimeError(f"Skeleton mismatch on {out_pkg}")

    seq.set_editor_property("retarget_source_asset", troll_skm)
    if want_rm:
        seq.set_editor_property("enable_root_motion", True)
        seq.set_editor_property("force_root_lock", False)
        seq.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
    else:
        seq.set_editor_property("enable_root_motion", False)
        seq.set_editor_property("force_root_lock", True)

    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


def _bake_combat_hand_grip(clips: dict, troll_skm) -> None:
    handpose = unreal.load_asset(f"{OUT_PKG}/A_HighlandTroll_HandPose_Combat.A_HighlandTroll_HandPose_Combat")
    if not isinstance(handpose, unreal.AnimSequence):
        raise RuntimeError("Missing A_HighlandTroll_HandPose_Combat for finger grip bake")

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    finger_rel = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, handpose, 0.0)
        for bn in FINGER_BONES:
            parent_bn = comp.get_parent_bone(bn)
            t_b = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            t_p = comp.get_socket_transform(parent_bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            finger_rel[bn] = unreal.MathLibrary.make_relative_transform(t_b, t_p)
    finally:
        actor_sub.destroy_actor(actor)

    for cname, seq in clips.items():
        n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
        if n_keys < 2:
            continue
        ctrl = seq.controller
        ctrl.open_bracket("BakeTrollHandGrip")
        try:
            for bn, t_rel in finger_rel.items():
                if hasattr(ctrl, "add_bone_curve"):
                    ctrl.add_bone_curve(bn)
                elif hasattr(ctrl, "add_bone_track"):
                    ctrl.add_bone_track(bn)
                ctrl.set_bone_track_keys(
                    bn,
                    [t_rel.translation] * n_keys,
                    [t_rel.rotation] * n_keys,
                    [unreal.Vector(1.0, 1.0, 1.0)] * n_keys,
                )
        finally:
            ctrl.close_bracket()
        eal.save_loaded_asset(seq, only_if_is_dirty=False)
    unreal.log(f"[TROLL_GRIP] Baked clenched maul fist ({len(FINGER_BONES)} finger bones) onto {len(clips)} clips")


def _bake_jaw_opening(seq: unreal.AnimSequence, troll_skm, t0_frac: float, t1_frac: float, max_open_roll_deg: float):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)
        t_head = comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_COMPONENT)
        t_jaw = comp.get_socket_transform("jaw", unreal.RelativeTransformSpace.RTS_COMPONENT)
        t_rel = unreal.MathLibrary.make_relative_transform(t_jaw, t_head)
    finally:
        actor_sub.destroy_actor(actor)

    ctrl = seq.controller
    n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
    if n_keys < 2:
        return

    pos_keys, rot_keys, scl_keys = [], [], []
    for k in range(n_keys):
        frac = float(k) / float(max(1, n_keys - 1))
        if frac <= t0_frac or frac >= t1_frac:
            env = 0.0
        else:
            u = (frac - t0_frac) / max(1e-4, t1_frac - t0_frac)
            env = math.sin(math.pi * u) ** 0.75
        delta_q = unreal.Rotator(max_open_roll_deg * env, 0.0, 0.0).quaternion()
        pos_keys.append(t_rel.translation)
        rot_keys.append(t_rel.rotation * delta_q)
        scl_keys.append(unreal.Vector(1.0, 1.0, 1.0))

    ctrl.open_bracket("BakeTrollJawTrack")
    try:
        if hasattr(ctrl, "add_bone_curve"):
            ctrl.add_bone_curve("jaw")
        elif hasattr(ctrl, "add_bone_track"):
            ctrl.add_bone_track("jaw")
        ctrl.set_bone_track_keys("jaw", pos_keys, rot_keys, scl_keys)
    finally:
        ctrl.close_bracket()
    eal.save_loaded_asset(seq, only_if_is_dirty=False)


def _stabilize_idle_head_gaze(seq: unreal.AnimSequence, troll_skm) -> None:
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    locked_rel = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)
        run_seq = unreal.load_asset(f"{OUT_PKG}/A_HighlandTroll_Run_F.A_HighlandTroll_Run_F")
        if isinstance(run_seq, unreal.AnimSequence):
            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, run_seq, 0.0)
        for bn in ("neck_01", "head"):
            pbn = comp.get_parent_bone(bn)
            tb = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            tp = comp.get_socket_transform(pbn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            locked_rel[bn] = unreal.MathLibrary.make_relative_transform(tb, tp)
    finally:
        actor_sub.destroy_actor(actor)

    n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
    if n_keys < 2:
        return
    ctrl = seq.controller
    ctrl.open_bracket("StabilizeTrollIdleGaze")
    try:
        for bn, t_rel in locked_rel.items():
            if hasattr(ctrl, "add_bone_curve"):
                ctrl.add_bone_curve(bn)
            elif hasattr(ctrl, "add_bone_track"):
                ctrl.add_bone_track(bn)
            ctrl.set_bone_track_keys(
                bn,
                [t_rel.translation] * n_keys,
                [t_rel.rotation] * n_keys,
                [unreal.Vector(1.0, 1.0, 1.0)] * n_keys,
            )
    finally:
        ctrl.close_bracket()
    eal.save_loaded_asset(seq, only_if_is_dirty=False)


def _measure_and_audit(clips: dict, troll_skm) -> dict:
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    builder = unreal.AshenPillar2AssetBuilder
    report = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)
        comp.set_world_location_and_rotation(unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, -90.0), False, True)
        for name, seq in clips.items():
            dur = float(seq.get_play_length())
            rm = bool(seq.get_editor_property("enable_root_motion"))
            t0 = unreal.AnimationLibrary.extract_root_track_transform(seq, 0.0)
            t1 = unreal.AnimationLibrary.extract_root_track_transform(seq, dur)
            dx = float(t1.translation.x - t0.translation.x)
            dy = float(t1.translation.y - t0.translation.y)
            dz = float(t1.translation.z - t0.translation.z)
            entry = {
                "duration_s": round(dur, 4),
                "enable_root_motion": rm,
                "root_disp_cm": round(math.sqrt(dx * dx + dy * dy + dz * dz), 2),
                "root_vec_cm": [round(dx, 2), round(dy, 2), round(dz, 2)],
            }
            if name in ATTACK_NAMES:
                steps = max(24, int(round(dur / 0.025)))
                dt = dur / float(steps)
                tips = []
                times = []
                for i in range(steps + 1):
                    t = min(dur, i * dt)
                    builder.pose_skeletal_mesh_at_time(comp, seq, t)
                    w_xf = comp.get_socket_transform(unreal.Name("weapon_r_socket"), unreal.RelativeTransformSpace.RTS_WORLD)
                    tip = w_xf.transform_location(unreal.Vector(0.0, 0.0, MAUL_LEN_CM))
                    tips.append((float(tip.x), float(tip.y), float(tip.z)))
                    times.append(t)
                speeds = []
                for i in range(1, len(tips)):
                    p0, p1 = tips[i - 1], tips[i]
                    d = math.sqrt((p1[0] - p0[0]) ** 2 + (p1[1] - p0[1]) ** 2 + (p1[2] - p0[2]) ** 2)
                    speeds.append((times[i], d / max(1e-4, dt)))
                peak_i = max(range(len(speeds)), key=lambda idx: speeds[idx][1])
                peak_t, peak_v = speeds[peak_i]
                thresh = peak_v * 0.48
                # Expand strictly contiguously around the fastest maul-swing peak so windup lifts never merge into active!
                lo_i = peak_i
                while lo_i > 0 and speeds[lo_i - 1][1] >= thresh and (peak_t - speeds[lo_i - 1][0]) <= 0.18:
                    lo_i -= 1
                hi_i = peak_i
                while hi_i + 1 < len(speeds) and speeds[hi_i + 1][1] >= thresh and (speeds[hi_i + 1][0] - peak_t) <= 0.18:
                    hi_i += 1
                a_start = max(0.22, speeds[lo_i][0])
                a_end = min(dur - 0.14, speeds[hi_i][0])
                if a_end - a_start < 0.16:
                    a_start = max(0.22, peak_t - 0.09)
                    a_end = min(dur - 0.12, peak_t + 0.09)
                if a_end - a_start > 0.36:
                    mid = 0.5 * (a_start + a_end)
                    a_start = max(0.22, mid - 0.18)
                    a_end = min(dur - 0.12, mid + 0.18)
                if a_start >= a_end:
                    a_start = dur * 0.36
                    a_end = min(dur - 0.12, a_start + 0.24)
                entry["peak_maul_speed_cms"] = round(peak_v, 1)
                entry["measured_active_start_s"] = round(a_start, 3)
                entry["measured_active_end_s"] = round(a_end, 3)
                entry["measured_recovery_end_s"] = round(max(a_end + 0.10, dur - 0.04), 3)
            report[name] = entry
    finally:
        actor_sub.destroy_actor(actor)
    return report


def _write_timings_json(report: dict) -> None:
    def atk_entry(mname: str, cname: str, warp: bool):
        r = report[cname]
        return {
            "name": mname,
            "clip": f"{OUT_PKG}/{cname}",
            "is_attack": True,
            "motion_warp_windup": warp,
            "windup_end_s": r["measured_active_start_s"],
            "active_end_s": r["measured_active_end_s"],
            "recovery_end_s": r["measured_recovery_end_s"],
            "blend_in_s": 0.14,
            "blend_out_s": 0.34,
        }

    def react_entry(mname: str, cname: str, bin_s=0.08, bout_s=0.20):
        return {
            "name": mname,
            "clip": f"{OUT_PKG}/{cname}",
            "is_attack": False,
            "motion_warp_windup": False,
            "windup_end_s": 0.0,
            "active_end_s": 0.0,
            "recovery_end_s": 0.0,
            "blend_in_s": bin_s,
            "blend_out_s": bout_s,
        }

    montages = [
        atk_entry("AM_HighlandTroll_SlashRight",     "A_HighlandTroll_SlashRight",     False),
        atk_entry("AM_HighlandTroll_SlashRight_Alt", "A_HighlandTroll_SlashRight_Alt", False),
        atk_entry("AM_HighlandTroll_SlashLeft",      "A_HighlandTroll_SlashLeft",      False),
        atk_entry("AM_HighlandTroll_Overhead",       "A_HighlandTroll_Overhead",       False),
        atk_entry("AM_HighlandTroll_Overhead_Alt",   "A_HighlandTroll_Overhead_Alt",   False),
        atk_entry("AM_HighlandTroll_Thrust",         "A_HighlandTroll_Thrust",         True),
        atk_entry("AM_HighlandTroll_DashAttack",     "A_HighlandTroll_DashAttack",     True),
        react_entry("AM_HighlandTroll_Hit_Front",    "A_HighlandTroll_Hit_Front",    0.06, 0.18),
        react_entry("AM_HighlandTroll_Hit_Back",     "A_HighlandTroll_Hit_Back",     0.06, 0.18),
        react_entry("AM_HighlandTroll_Hit_Left",     "A_HighlandTroll_Hit_Left",     0.06, 0.18),
        react_entry("AM_HighlandTroll_Hit_Right",    "A_HighlandTroll_Hit_Right",    0.06, 0.18),
        react_entry("AM_HighlandTroll_Parry",        "A_HighlandTroll_Parry",        0.08, 0.22),
        react_entry("AM_HighlandTroll_Groggy_Start", "A_HighlandTroll_Groggy_Start", 0.12, 0.18),
        react_entry("AM_HighlandTroll_Shout",        "A_HighlandTroll_Shout",        0.14, 0.28),
    ]
    os.makedirs(os.path.dirname(TIMINGS_CONFIG_PATH), exist_ok=True)
    with open(TIMINGS_CONFIG_PATH, "w", encoding="utf-8") as f:
        json.dump(
            {
                "$schema_note": "Machine-generated single source of truth for Floor 1 Highland Troll AnimMontage notify windows (emitted by tools/ue5_retarget_troll_anims.py; consumed by UAshenEnemyAnimBuilder::BuildHighlandTrollAnimFoundation).",
                "montages": montages,
            },
            f,
            indent=2,
        )
    unreal.log(f"[TROLL_TIMINGS] Wrote {len(montages)} montage specs to {TIMINGS_CONFIG_PATH}")


def main() -> None:
    troll_skm = unreal.load_asset(TROLL_MESH_PATH)
    if not isinstance(troll_skm, unreal.SkeletalMesh) or not troll_skm.skeleton:
        raise RuntimeError(f"Missing Highland Troll SkeletalMesh/Skeleton: {TROLL_MESH_PATH}")
    troll_skel = troll_skm.skeleton

    if os.environ.get("ASHEN_TROLL_TIMINGS_ONLY") == "1":
        clips = {}
        for _, out_name, _ in JOHN_CLIPS + MONSTER_CLIPS + SOER_CLIPS + KNIGHT_CLIPS:
            seq = unreal.load_asset(f"{OUT_PKG}/{out_name}.{out_name}")
            if not isinstance(seq, unreal.AnimSequence):
                raise RuntimeError(f"Missing on-disk clip for timings-only rebuild: {OUT_PKG}/{out_name}")
            clips[out_name] = seq
        report = _measure_and_audit(clips, troll_skm)
        _write_timings_json(report)
        os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
        with open(REPORT_PATH, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=2)
        if not unreal.AshenEnemyAnimBuilder.build_highland_troll_anim_foundation():
            raise RuntimeError("BuildHighlandTrollAnimFoundation failed!")
        unreal.log("=== TROLL_TIMINGS_ONLY_REBUILD_DONE ===")
        return

    john_skm = unreal.load_asset(JOHN_MESH)
    monster_skm = unreal.load_asset(MONSTER_MESH)
    soer_skm = unreal.load_asset(SOER_MESH)
    knight_skm = unreal.load_asset(KNIGHT_MESH)
    if not john_skm or not monster_skm or not soer_skm or not knight_skm:
        raise RuntimeError(f"Missing source mesh(es): john={john_skm} monster={monster_skm} soer={soer_skm} knight={knight_skm}")

    troll_rig = _ensure_auto_ikrig("IK_HighlandTroll", TEMP_RIG_PKG, troll_skm)
    john_rig = _ensure_auto_ikrig("IK_John_Src", TEMP_RIG_PKG, john_skm)
    monster_rig = _ensure_auto_ikrig("IK_MonsterAnims_Src", TEMP_RIG_PKG, monster_skm)
    soer_rig = _ensure_auto_ikrig("IK_SoerSword_Src", TEMP_RIG_PKG, soer_skm)
    knight_rig = _ensure_auto_ikrig("IK_Knight_Src", TEMP_RIG_PKG, knight_skm)

    rtg_john = _ensure_retargeter("RTG_John_To_Troll", TEMP_RIG_PKG, john_rig, troll_rig)
    rtg_monster = _ensure_retargeter("RTG_Monster_To_Troll", TEMP_RIG_PKG, monster_rig, troll_rig)
    rtg_soer = _ensure_retargeter("RTG_Soer_To_Troll", TEMP_RIG_PKG, soer_rig, troll_rig)
    rtg_knight = _ensure_retargeter("RTG_Knight_To_Troll", TEMP_RIG_PKG, knight_rig, troll_rig)

    eal.make_directory(OUT_PKG)
    clips = {}
    for src_pkg, out_name, want_rm in JOHN_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, john_skm, troll_skm, troll_skel, rtg_john)
    for src_pkg, out_name, want_rm in MONSTER_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, monster_skm, troll_skm, troll_skel, rtg_monster)
    for src_pkg, out_name, want_rm in SOER_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, soer_skm, troll_skm, troll_skel, rtg_soer)
    for src_pkg, out_name, want_rm in KNIGHT_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, knight_skm, troll_skm, troll_skel, rtg_knight)

    # Bake tight closed-fist maul grip + brute left claw onto all clips
    _bake_combat_hand_grip(clips, troll_skm)

    # Stabilize idle gaze straight ahead
    if "A_HighlandTroll_Idle" in clips:
        _stabilize_idle_head_gaze(clips["A_HighlandTroll_Idle"], troll_skm)

    # Animate tusked jaw open on roar, heavy slams, and hit reacts
    for cname, (f0, f1, peak_deg) in JAW_PROFILES.items():
        if cname in clips:
            _bake_jaw_opening(clips[cname], troll_skm, f0, f1, peak_deg)

    # Bake grounded Windup-only forward root-motion lunges onto Thrust (105 cm) & DashAttack (165 cm)
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_HighlandTroll_Thrust"], 0.10, 0.56, 105.0):
        raise RuntimeError("Failed baking Windup root-motion lunge onto A_HighlandTroll_Thrust")
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_HighlandTroll_DashAttack"], 0.08, 0.58, 165.0):
        raise RuntimeError("Failed baking Windup root-motion lunge onto A_HighlandTroll_DashAttack")

    report = _measure_and_audit(clips, troll_skm)
    _write_timings_json(report)

    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    if eal.does_directory_exist(TEMP_RIG_PKG):
        eal.delete_directory(TEMP_RIG_PKG)

    # Build Troll BlendSpace, Montages, ABP_Ashen_HighlandTroll, VisualProfile, LootTable & Archetypes!
    if not unreal.AshenEnemyAnimBuilder.build_highland_troll_anim_foundation():
        raise RuntimeError("BuildHighlandTrollAnimFoundation FAILED")
    if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
        raise RuntimeError("BuildEnemyArchetypes FAILED")

    unreal.log(f"TROLL_RETARGET_AND_BUILD_ALL_OK clips={len(clips)}")


if __name__ == "__main__":
    main()
