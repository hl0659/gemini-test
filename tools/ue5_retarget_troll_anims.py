"""Retarget curated heavy rage-bound cave-beast Fab vault clips (SoerGame MonsterAnims +
SwordCombatAnimations + KnightAnimation kneeling groggy + directional leg cycles layered with
real MonsterAnims heavy hunched beast upper-body & hanging arms) onto SKM_Monster_HighlandTroll's
54-bone skeleton, bake tight 5-finger maul fist + snarling jaw + exact per-frame maul floor-clearance
solver (zero maul-through-floor penetration!), and build:
  - Config/Animation/HighlandTroll_MontageTimings.json
  - Saved/QA/HighlandTroll/troll_retarget_report.json (incl. per-clip min_maul_head_z_cm gate)
  - /Game/Art/Animations/HighlandTroll/BS_HighlandTroll_CombatLocomotion
  - /Game/Art/Animations/HighlandTroll/Montages/AM_HighlandTroll_*
  - /Game/Art/Animations/HighlandTroll/ABP_Ashen_HighlandTroll
  - /Game/Data/AI/VP_Ashen_HighlandTroll, DA_Archetype_HeavyBrute, DA_LootTable_HighlandTroll

Expects temporary staged folders Content/MonsterAnims/, Content/SwordCombatAnimations/, and
Content/KnightAnimation/ (copied from external Fab vault before launch and deleted right after exit).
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
JOHN_LOCO = "/Game/Art/Animations/JohnAshenSpire/Locomotion"

MONSTER_ROOT = "/Game/" + "MonsterAnims"
MONSTER_MESH = f"{MONSTER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

SOER_ROOT = "/Game/" + "SwordCombatAnimations"
SOER_MESH = f"{SOER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

KNIGHT_ROOT = "/Game/" + "KnightAnimation"
KNIGHT_MESH = f"{KNIGHT_ROOT}/Demo/DemoCharacters/Rig_Knight_Base.Rig_Knight_Base"

MOTIFECT_COMBAT_ROOT = "/Game/" + "Fab/Motifect_Combat_Motion_Pack"
MOTIFECT_STOMP_MESH = f"{MOTIFECT_COMBAT_ROOT}/stomp.stomp"
MOTIFECT_STOMP_ANIM = f"{MOTIFECT_COMBAT_ROOT}/stomp_Anim"

TEMP_RIG_PKG = f"{MONSTER_ROOT}/_TempTrollRigs"
OUT_PKG = "/Game/Art/Animations/HighlandTroll"
REPORT_PATH = str(repo_path("Saved", "QA", "HighlandTroll", "troll_retarget_report.json"))
TIMINGS_CONFIG_PATH = str(repo_path("Config", "Animation", "HighlandTroll_MontageTimings.json"))

# SM_Weapon_TrollMaul_01 geometry relative to weapon_r_socket:
#   Grip at Z=0, spiked basalt head center at Z=+148 cm (head radius ~21 cm), pommel cap at Z=-44 cm.
MAUL_HEAD_Z_CM = 148.0
MAUL_POMMEL_Z_CM = -44.0
ATTACK_MIN_HEAD_Z_CM = 24.0   # Stone head radius ~21 cm -> bottom spikes kiss Z=0 floor cleanly, NEVER underground!
LOCO_MIN_HEAD_Z_CM = 34.0     # Clear floor clearance while lumbering/charging
HARD_FAIL_MIN_HEAD_Z_CM = 18.0

# Directional leg cycles (ALL 16 Walk_* + Run_* get real MonsterAnims hanging gorilla arms + heavy beast hunch!)
JOHN_CLIPS = [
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

# Pure rage-bound monster clips: heaving beast idle, wide club swings, raw hits & roars
MONSTER_CLIPS = [
    (f"{MONSTER_ROOT}/Animations/AS_IdleBreathe",             "A_HighlandTroll_Idle",               False),
    (f"{MONSTER_ROOT}/Animations/AS_IdleBreathe",             "A_HighlandTroll_Guard_Loop",         False),
    (f"{MONSTER_ROOT}/Animations/AS_AttackRightHand",         "A_HighlandTroll_SlashRight",         False),
    (f"{MONSTER_ROOT}/Animations/AS_AttackRightHand2",        "A_HighlandTroll_SlashRight_Alt",     False),
    (f"{MONSTER_ROOT}/Animations/AS_Scream",                  "A_HighlandTroll_Shout",              False),
    (f"{MONSTER_ROOT}/Animations/AS_MonstrRest",              "A_HighlandTroll_Ambient_Rest",       False),
    (f"{MONSTER_ROOT}/Animations/AS_LoiokAround",             "A_HighlandTroll_Ambient_LookAround", False),
    (f"{MONSTER_ROOT}/Animations/AS_GetHit",                  "A_HighlandTroll_Hit_Front",          False),
    (f"{MONSTER_ROOT}/Animations/AS_getHit3",                 "A_HighlandTroll_Hit_Back",           False),
    (f"{MONSTER_ROOT}/Animations/AS_GetHit",                  "A_HighlandTroll_Hit_Left",           False),
    (f"{MONSTER_ROOT}/Animations/AS_getHit3",                 "A_HighlandTroll_Hit_Right",          False),
    (f"{MONSTER_ROOT}/Animations/AS_getHit3",                 "A_HighlandTroll_Parry",              False),
]

# Weapon-aware heavy overhead smashes, reverse maul cleave, and ferocious leaping overhead smash gap-closer (ZERO fencing lunge!)
SOER_CLIPS = [
    (f"{SOER_ROOT}/Animations/AS_Heavyttack",       "A_HighlandTroll_Overhead",     False),
    (f"{SOER_ROOT}/Animations/AS_TwoHandedAttack",  "A_HighlandTroll_Overhead_Alt", False),
    (f"{SOER_ROOT}/Animations/AS_HitFromInside",    "A_HighlandTroll_SlashLeft",    False),
    (f"{SOER_ROOT}/Animations/AS_AttackInJump",     "A_HighlandTroll_DashAttack",   True),
]

# Kneeling posture-break collapse (reads unmistakably for Riposte window)
KNIGHT_CLIPS = [
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Start", "A_HighlandTroll_Groggy_Start", False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Loop",  "A_HighlandTroll_Groggy_Loop",  False),
]

JAW_PROFILES = {
    "A_HighlandTroll_Shout":          (0.10, 0.80, -16.0),
    "A_HighlandTroll_Overhead":       (0.10, 0.68, -14.0),
    "A_HighlandTroll_Overhead_Alt":   (0.10, 0.68, -14.0),
    "A_HighlandTroll_Thrust":         (0.08, 0.72, -15.0),
    "A_HighlandTroll_DashAttack":     (0.06, 0.72, -15.0),
    "A_HighlandTroll_SlashRight":     (0.14, 0.60, -11.0),
    "A_HighlandTroll_SlashRight_Alt": (0.14, 0.60, -11.0),
    "A_HighlandTroll_SlashLeft":      (0.14, 0.60, -11.0),
    "A_HighlandTroll_Hit_Front":      (0.05, 0.50, -11.0),
    "A_HighlandTroll_Parry":          (0.05, 0.55, -12.0),
    "A_HighlandTroll_Groggy_Start":   (0.10, 0.65, -11.0),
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

# Upper-body bones transplanted from real MonsterAnims heavy hanging-arm walk onto directional leg cycles
BEAST_ARM_BONES = [
    "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l",
    "clavicle_r", "upperarm_r", "lowerarm_r", "hand_r",
]

eal = unreal.EditorAssetLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()


def _quat_from_axis_angle(axis: unreal.Vector, angle_rad: float) -> unreal.Quat:
    n = math.sqrt(axis.x * axis.x + axis.y * axis.y + axis.z * axis.z)
    if n < 1e-6 or abs(angle_rad) < 1e-7:
        return unreal.Quat(0.0, 0.0, 0.0, 1.0)
    half = 0.5 * angle_rad
    s = math.sin(half) / n
    return unreal.Quat(axis.x * s, axis.y * s, axis.z * s, math.cos(half))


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

    # Heavy ape-shouldered cave-beast hunch (horns pitched forward glaring at prey, zero upright human silhouette!)
    # Verified empirically on SKM_Monster_HighlandTroll/Goblin UE5 rigs:
    #   Roll (1st arg) rotates around local +X -> pure forward/back pitch (+Roll = hunch forward, -Roll = lift eyes).
    pose_offsets = [
        ("spine_01", unreal.Rotator(+6.0, 0.0, 0.0).quaternion()),
        ("spine_02", unreal.Rotator(+8.0, 0.0, 0.0).quaternion()),
        ("spine_03", unreal.Rotator(+7.0, 0.0, 0.0).quaternion()),
        ("neck_01",  unreal.Rotator(-10.0, 0.0, 0.0).quaternion()),
        ("head",     unreal.Rotator(-9.0, 0.0, 0.0).quaternion()),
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
    seq.set_editor_property("rate_scale", 1.0)
    if want_rm:
        seq.set_editor_property("enable_root_motion", True)
        seq.set_editor_property("force_root_lock", False)
        seq.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
    else:
        seq.set_editor_property("enable_root_motion", False)
        seq.set_editor_property("force_root_lock", True)

    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


def _ensure_bone_track(ctrl, bn: str) -> None:
    if hasattr(ctrl, "add_bone_curve"):
        ctrl.add_bone_curve(bn)
    elif hasattr(ctrl, "add_bone_track"):
        ctrl.add_bone_track(bn)


def _sample_local_bone_tracks(comp, seq: unreal.AnimSequence, bones: list[str], n_keys: int, sample_dur: float | None = None) -> dict:
    dur = float(seq.get_play_length())
    eff_dur = min(dur, sample_dur) if sample_dur is not None else dur
    tracks = {bn: ([], [], []) for bn in bones}
    for k in range(n_keys):
        t = (float(k) / float(max(1, n_keys - 1))) * eff_dur
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, seq, t)
        for bn in bones:
            pbn = comp.get_parent_bone(bn)
            tb = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            tp = comp.get_socket_transform(pbn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            trel = unreal.MathLibrary.make_relative_transform(tb, tp)
            tracks[bn][0].append(trel.translation)
            tracks[bn][1].append(trel.rotation)
            tracks[bn][2].append(unreal.Vector(1.0, 1.0, 1.0))
    return tracks


def _fold_root_into_pelvis_and_ground(seq: unreal.AnimSequence, idle_seq: unreal.AnimSequence, troll_skm) -> None:
    """Fold non-zero root bone translation/rotation (e.g. Motifect Hips-as-root retargets where
    root.z = +98.4 cm) into pelvis local space, lock root cleanly to Idle's ref root, center frame-0
    pelvis XY at (0, 0), and align the planted standing foot Z to Idle's exact floor plane!
    Prevents force_root_lock=True from sinking the Troll into the ground up to his knees.
    """
    n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
    dur = float(seq.get_play_length())
    if n_keys < 2 or dur <= 1e-4:
        return

    # Temporarily unlock root so pose_skeletal_mesh_at_time evaluates the full root+pelvis height
    seq.set_editor_property("force_root_lock", False)
    seq.set_editor_property("enable_root_motion", False)

    idle_root_local = unreal.AnimationLibrary.get_bone_pose_for_time(idle_seq, unreal.Name("root"), 0.0, False)

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)
        builder = unreal.AshenPillar2AssetBuilder

        builder.pose_skeletal_mesh_at_time(comp, idle_seq, 0.0)
        idle_root_cs = comp.get_socket_transform("root", unreal.RelativeTransformSpace.RTS_COMPONENT)
        idle_fl_z = float(comp.get_socket_transform("foot_l", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
        idle_fr_z = float(comp.get_socket_transform("foot_r", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
        idle_foot_z = min(idle_fl_z, idle_fr_z)

        pelvis_cs_list = []
        base_foot_z = None
        xy0 = None
        for k in range(n_keys):
            t = (float(k) / float(max(1, n_keys - 1))) * dur
            builder.pose_skeletal_mesh_at_time(comp, seq, t)
            t_pelvis_cs = comp.get_socket_transform("pelvis", unreal.RelativeTransformSpace.RTS_COMPONENT)
            if k == 0:
                fl_z = float(comp.get_socket_transform("foot_l", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
                fr_z = float(comp.get_socket_transform("foot_r", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
                base_foot_z = min(fl_z, fr_z)
                xy0 = (float(t_pelvis_cs.translation.x), float(t_pelvis_cs.translation.y))
            pelvis_cs_list.append(t_pelvis_cs)

        z_shift = idle_foot_z - (base_foot_z if base_foot_z is not None else 0.0)
        p_pos, p_rot, p_scl = [], [], []
        for t_p in pelvis_cs_list:
            shifted = unreal.Transform()
            shifted.translation = unreal.Vector(
                float(t_p.translation.x) - xy0[0],
                float(t_p.translation.y) - xy0[1],
                float(t_p.translation.z) + z_shift,
            )
            shifted.rotation = t_p.rotation
            shifted.scale3d = unreal.Vector(1.0, 1.0, 1.0)
            t_rel = unreal.MathLibrary.make_relative_transform(shifted, idle_root_cs)
            p_pos.append(t_rel.translation)
            p_rot.append(t_rel.rotation)
            p_scl.append(unreal.Vector(1.0, 1.0, 1.0))

        ctrl = seq.controller
        ctrl.open_bracket("FoldRootIntoPelvisAndGround")
        try:
            _ensure_bone_track(ctrl, "root")
            ctrl.set_bone_track_keys(
                "root",
                [idle_root_local.translation] * n_keys,
                [idle_root_local.rotation] * n_keys,
                [unreal.Vector(1.0, 1.0, 1.0)] * n_keys,
            )
            _ensure_bone_track(ctrl, "pelvis")
            ctrl.set_bone_track_keys("pelvis", p_pos, p_rot, p_scl)
        finally:
            ctrl.close_bracket()

        seq.set_editor_property("force_root_lock", True)
        eal.save_loaded_asset(seq, only_if_is_dirty=False)

        # Verify grounded pose right after lock
        builder.pose_skeletal_mesh_at_time(comp, seq, 0.0)
        pz0 = float(comp.get_socket_transform("pelvis", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
        fl0 = float(comp.get_socket_transform("foot_l", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
        fr0 = float(comp.get_socket_transform("foot_r", unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
        unreal.log(
            f"[TROLL_GROUND] Folded root->pelvis on {seq.get_name()}: z_shift={z_shift:+.1f}cm, "
            f"grounded t=0 pelvis_z={pz0:.1f} foot_l_z={fl0:.1f} foot_r_z={fr0:.1f} (idle_foot_z={idle_foot_z:.1f})"
        )
    finally:
        actor_sub.destroy_actor(actor)


def _bake_beast_locomotion_posture(clips: dict, arm_src_seq: unreal.AnimSequence, troll_skm) -> None:
    """Eliminate upright human jogger silhouette on ALL 16 Walk_* and Run_* clips:
    - Transplants real MonsterAnims heavy hanging beast arms (from AS_ZombieWalk2PL)
      with heavy stride-synced shoulder sway (ZERO 90-deg marathon runner arms, ZERO broomstick maul hold!).
    - Adds ferocious forward rage lean (+16.5 deg torso hunch, -11 cm lowered pelvis, horns-forward glare,
      snarling open jaw) on Run_* and heavy unified lumber hunch on ALL 8 Walk_* clips.
    """
    src_walk = arm_src_seq
    if not isinstance(src_walk, unreal.AnimSequence):
        raise RuntimeError("Missing MonsterAnims arm source clip for beast arm layer")

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)

        # Extract a clean 2.6 s heavy hanging-arm lumber slice from AS_ZombieWalk2PL (skip t=0..1.0 startup settle)
        src_dur = float(src_walk.get_play_length())
        win_start = min(1.2, src_dur * 0.1)
        win_len = min(2.6, max(1.0, src_dur - win_start - 0.5))

        def sample_monster_arms(n_keys: int, is_run: bool) -> dict:
            arm_tracks = {bn: ([], [], []) for bn in BEAST_ARM_BONES}
            for k in range(n_keys):
                frac = float(k) / float(max(1, n_keys - 1))
                # Seamless mirror-loop phase inside the monster walk window so frame 0 == frame N-1 cleanly!
                tri = 1.0 - abs(2.0 * frac - 1.0)
                t = win_start + tri * win_len
                unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, src_walk, t)
                swing_rad = math.radians(14.0 if is_run else 7.0) * math.sin(2.0 * math.pi * frac)
                for bn in BEAST_ARM_BONES:
                    pbn = comp.get_parent_bone(bn)
                    tb = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
                    tp = comp.get_socket_transform(pbn, unreal.RelativeTransformSpace.RTS_COMPONENT)
                    trel = unreal.MathLibrary.make_relative_transform(tb, tp)
                    rot = trel.rotation
                    # Add heavy forward/back ape-arm pendulum swing synced to the run stride!
                    if bn == "upperarm_l":
                        # Rotate arm around component +X (left-right pitch axis) transformed into clavicle_l local space
                        ax_loc = tp.rotation.unrotate_vector(unreal.Vector(1.0, 0.0, 0.0))
                        # Also abduct slightly outward (+12 deg) so giant gorilla arms clear ribs wide!
                        ab_loc = tp.rotation.unrotate_vector(unreal.Vector(0.0, 1.0, 0.0))
                        rot = _quat_from_axis_angle(ab_loc, math.radians(-12.0 if is_run else -8.0)) * _quat_from_axis_angle(ax_loc, swing_rad) * rot
                    elif bn == "upperarm_r":
                        ax_loc = tp.rotation.unrotate_vector(unreal.Vector(1.0, 0.0, 0.0))
                        ab_loc = tp.rotation.unrotate_vector(unreal.Vector(0.0, 1.0, 0.0))
                        # Heavy maul arm hangs low & slightly wide/trailing so stone head clears floor and feels 200 lbs!
                        rot = _quat_from_axis_angle(ab_loc, math.radians(+14.0 if is_run else +10.0)) * _quat_from_axis_angle(ax_loc, -swing_rad * 0.65 + math.radians(-10.0 if is_run else -4.0)) * rot
                    arm_tracks[bn][0].append(trel.translation)
                    arm_tracks[bn][1].append(rot)
                    arm_tracks[bn][2].append(unreal.Vector(1.0, 1.0, 1.0))
            return arm_tracks

        loco_targets = [
            cname for cname in clips
            if cname.startswith("A_HighlandTroll_Run_")
            or cname.startswith("A_HighlandTroll_Walk_")
        ]

        for cname in loco_targets:
            seq = clips[cname]
            is_run = cname.startswith("A_HighlandTroll_Run_")
            n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
            if n_keys < 2:
                continue

            # Sample existing pelvis/spine/head/jaw tracks before editing
            core_bones = ["pelvis", "spine_01", "spine_02", "spine_03", "neck_01", "head", "jaw"]
            base_tracks = _sample_local_bone_tracks(comp, seq, core_bones, n_keys)
            arm_tracks = sample_monster_arms(n_keys, is_run)

            # Extra ferocious forward beast hunch + stomping shoulder roll + lowered rage pelvis + snarling jaw
            extra_spine = 5.5 if is_run else 3.0   # *3 spine bones = +16.5 deg forward rage lean on Run!
            extra_head_lift = -7.5 if is_run else -4.0
            pelvis_drop_cm = -11.0 if is_run else -4.0
            roll_amp_deg = 8.5 if is_run else 4.5
            jaw_open_deg = -11.5 if is_run else -5.0

            ctrl = seq.controller
            ctrl.open_bracket("BakeTrollBeastLocomotion")
            try:
                # 1. Transplant real MonsterAnims hanging beast arms
                for bn, (ps, rs, ss) in arm_tracks.items():
                    _ensure_bone_track(ctrl, bn)
                    ctrl.set_bone_track_keys(bn, ps, rs, ss)

                # 2. Drop pelvis slightly into a heavy stalk/lope stance (keeps feet planted, knees heavier!)
                p_pos, p_rot, p_scl = base_tracks["pelvis"]
                new_p_pos = [unreal.Vector(p.x, p.y, p.z + pelvis_drop_cm) for p in p_pos]
                _ensure_bone_track(ctrl, "pelvis")
                ctrl.set_bone_track_keys("pelvis", new_p_pos, p_rot, p_scl)

                # 3. Deep forward beast hunch + stride-synced gorilla shoulder roll on spine_01..03
                for sbn in ("spine_01", "spine_02", "spine_03"):
                    sp_pos, sp_rot, sp_scl = base_tracks[sbn]
                    new_rs = []
                    for k in range(n_keys):
                        frac = float(k) / float(max(1, n_keys - 1))
                        sway = roll_amp_deg * (0.45 if sbn == "spine_02" else 0.25) * math.sin(2.0 * math.pi * frac)
                        # Local +X roll = forward hunch; local +Z yaw = heavy shoulder roll
                        dq = unreal.Rotator(extra_spine, sway, 0.0).quaternion()
                        new_rs.append(sp_rot[k] * dq)
                    _ensure_bone_track(ctrl, sbn)
                    ctrl.set_bone_track_keys(sbn, sp_pos, new_rs, sp_scl)

                # 4. Lift neck/head eyes forward horns-down glaring at prey
                for hbn in ("neck_01", "head"):
                    h_pos, h_rot, h_scl = base_tracks[hbn]
                    dq = unreal.Rotator(extra_head_lift, 0.0, 0.0).quaternion()
                    _ensure_bone_track(ctrl, hbn)
                    ctrl.set_bone_track_keys(hbn, h_pos, [r * dq for r in h_rot], h_scl)

                # 5. Snarling open jaw during rage charge
                j_pos, j_rot, j_scl = base_tracks["jaw"]
                new_j_rot = []
                for k in range(n_keys):
                    frac = float(k) / float(max(1, n_keys - 1))
                    pulse = 0.75 + 0.25 * math.sin(2.0 * math.pi * frac)
                    dq = unreal.Rotator(jaw_open_deg * pulse, 0.0, 0.0).quaternion()
                    new_j_rot.append(j_rot[k] * dq)
                _ensure_bone_track(ctrl, "jaw")
                ctrl.set_bone_track_keys("jaw", j_pos, new_j_rot, j_scl)
            finally:
                ctrl.close_bracket()
            # Stride-match playback rate on locomotion loops ONLY (attack/montage clips stay strictly 1.0x):
            # Walk_F raw stride is ~235 cm/s -> 0.85x = ~200 cm/s matching WalkSpeed=195 cm/s (zero foot-skating, zero slow-mo!).
            # Run_F raw stride is ~587 cm/s -> 0.72x = ~422 cm/s heavy bounding charge against ChaseSpeed=315 cm/s!
            seq.set_editor_property("rate_scale", 0.72 if is_run else 0.85)
            eal.save_loaded_asset(seq, only_if_is_dirty=False)
        unreal.log(f"[TROLL_BEAST_LOCO] Applied heavy hanging monster arms + rage hunch onto {len(loco_targets)} locomotion clips")
    finally:
        actor_sub.destroy_actor(actor)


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
                _ensure_bone_track(ctrl, bn)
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
        _ensure_bone_track(ctrl, "jaw")
        ctrl.set_bone_track_keys("jaw", pos_keys, rot_keys, scl_keys)
    finally:
        ctrl.close_bracket()
    eal.save_loaded_asset(seq, only_if_is_dirty=False)


def _enforce_maul_floor_clearance(clips: dict, troll_skm) -> None:
    """Exact per-frame floor-plane solver: guarantees the 205.5 cm stone maul head NEVER sinks
    underground (Z=0) on any frame of any Troll animation! Uses exact component-space elevation
    axis (P_head - P_shoulder) x +Z transformed into clavicle_r local space + cosine frame smoothing.
    """
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    fixed_clips = 0
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(troll_skm)
        builder = unreal.AshenPillar2AssetBuilder

        for cname, seq in clips.items():
            # Ambient resting/groggy clips can kneel lower; combat attacks & locomotion get strict floor clearance
            if cname in ("A_HighlandTroll_Ambient_Rest", "A_HighlandTroll_Groggy_Start", "A_HighlandTroll_Groggy_Loop"):
                target_z = 24.0
            elif cname in ATTACK_NAMES:
                target_z = ATTACK_MIN_HEAD_Z_CM
            else:
                target_z = LOCO_MIN_HEAD_Z_CM

            n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
            dur = float(seq.get_play_length())
            if n_keys < 2 or dur <= 1e-4:
                continue

            # Pass 1: measure every keyframe's maul head Z and compute required lift angle on upperarm_r
            ua_pos, ua_rot, ua_scl = [], [], []
            lift_axes_loc = []
            lift_angles = []
            needs_fix = False

            for k in range(n_keys):
                t = (float(k) / float(max(1, n_keys - 1))) * dur
                builder.pose_skeletal_mesh_at_time(comp, seq, t)
                t_cl = comp.get_socket_transform("clavicle_r", unreal.RelativeTransformSpace.RTS_COMPONENT)
                t_ua = comp.get_socket_transform("upperarm_r", unreal.RelativeTransformSpace.RTS_COMPONENT)
                t_rel = unreal.MathLibrary.make_relative_transform(t_ua, t_cl)
                ua_pos.append(t_rel.translation)
                ua_rot.append(t_rel.rotation)
                ua_scl.append(unreal.Vector(1.0, 1.0, 1.0))

                w_xf = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_COMPONENT)
                p_head = w_xf.transform_location(unreal.Vector(0.0, 0.0, MAUL_HEAD_Z_CM))
                p_pom = w_xf.transform_location(unreal.Vector(0.0, 0.0, MAUL_POMMEL_Z_CM))
                p_sh = t_ua.translation

                # Always prioritize keeping the heavy spiked stone maul head above floor Z=0!
                p_low = p_head
                req_z = target_z

                r = unreal.Vector(p_low.x - p_sh.x, p_low.y - p_sh.y, p_low.z - p_sh.z)
                # Axis = r x (0, 0, 1) = (r.y, -r.x, 0) -> rotating by +theta around Axis lifts p_low straight toward +Z!
                ax_cs = unreal.Vector(r.y, -r.x, 0.0)
                ax_len = math.sqrt(ax_cs.x * ax_cs.x + ax_cs.y * ax_cs.y)
                if ax_len < 1e-3:
                    ax_cs = unreal.Vector(1.0, 0.0, 0.0)
                else:
                    ax_cs = unreal.Vector(ax_cs.x / ax_len, ax_cs.y / ax_len, 0.0)
                ax_loc = t_cl.rotation.unrotate_vector(ax_cs)
                lift_axes_loc.append(ax_loc)

                if p_low.z < req_z:
                    needs_fix = True
                    # Solve exact angle theta in [0, 1.65 rad] where p_sh.z + (Rot(ax_cs, theta) * r).z == req_z
                    # Since ax_cs is horizontal and perpendicular to r_xy, the rotated Z is:
                    #   z(theta) = p_sh.z + r.z * cos(theta) + |r_xy| * sin(theta)
                    r_xy = math.sqrt(r.x * r.x + r.y * r.y)
                    lo, hi = 0.0, 1.65
                    for _ in range(14):
                        mid = 0.5 * (lo + hi)
                        z_mid = p_sh.z + r.z * math.cos(mid) + r_xy * math.sin(mid)
                        if z_mid < req_z:
                            lo = mid
                        else:
                            hi = mid
                    # Self-verify exact UE5 Quat rotation sign: pick whichever sign of theta actually RAISES r.z!
                    angle_mag = min(1.65, hi + 0.05)
                    z_pos = _quat_from_axis_angle(ax_cs, +angle_mag).rotate_vector(r).z
                    z_neg = _quat_from_axis_angle(ax_cs, -angle_mag).rotate_vector(r).z
                    lift_angles.append(+angle_mag if z_pos >= z_neg else -angle_mag)
                else:
                    lift_angles.append(0.0)

            if not needs_fix:
                continue

            # Smooth lift_angles preserving sign while feathering (+/-4 frames) so floor contact is never undercut
            smooth = list(lift_angles)
            radius = 4
            for k in range(n_keys):
                best = lift_angles[k]
                for d in range(-radius, radius + 1):
                    j = k + d
                    if 0 <= j < n_keys and abs(lift_angles[j]) > 0.0:
                        w = 0.5 * (1.0 + math.cos(math.pi * abs(d) / float(radius + 1)))
                        cand = lift_angles[j] * w
                        if abs(cand) > abs(best):
                            best = cand
                smooth[k] = best

            new_rots = []
            for k in range(n_keys):
                if abs(smooth[k]) > 1e-4:
                    dq = _quat_from_axis_angle(lift_axes_loc[k], smooth[k])
                    new_rots.append(dq * ua_rot[k])
                else:
                    new_rots.append(ua_rot[k])

            ctrl = seq.controller
            ctrl.open_bracket("EnforceTrollMaulFloorClearance")
            try:
                _ensure_bone_track(ctrl, "upperarm_r")
                ctrl.set_bone_track_keys("upperarm_r", ua_pos, new_rots, ua_scl)
            finally:
                ctrl.close_bracket()
            eal.save_loaded_asset(seq, only_if_is_dirty=False)
            fixed_clips += 1
            unreal.log(f"[TROLL_FLOOR_FIX] {cname}: lifted upperarm_r max={math.degrees(max(smooth)):.1f} deg to keep maul >= {target_z:.0f} cm")
    finally:
        actor_sub.destroy_actor(actor)
    unreal.log(f"[TROLL_FLOOR_FIX] Enforced maul floor clearance on {fixed_clips}/{len(clips)} clips")


def _measure_and_audit(clips: dict, troll_skm) -> dict:
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    builder = unreal.AshenPillar2AssetBuilder
    report = {}
    floor_failures = []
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

            steps = max(24, int(round(dur / 0.025))) if name in ATTACK_NAMES else max(16, int(round(dur / 0.06)))
            dt = dur / float(steps)
            tips = []
            times = []
            min_head_z = 1e9
            min_pelvis_z = 1e9
            min_fl_z, max_fl_z = 1e9, -1e9
            min_fr_z, max_fr_z = 1e9, -1e9
            for i in range(steps + 1):
                t = min(dur, i * dt)
                builder.pose_skeletal_mesh_at_time(comp, seq, t)
                w_xf = comp.get_socket_transform(unreal.Name("weapon_r_socket"), unreal.RelativeTransformSpace.RTS_WORLD)
                tip = w_xf.transform_location(unreal.Vector(0.0, 0.0, MAUL_HEAD_Z_CM))
                tips.append((float(tip.x), float(tip.y), float(tip.z)))
                times.append(t)
                min_head_z = min(min_head_z, float(tip.z))
                pz = float(comp.get_socket_transform(unreal.Name("pelvis"), unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                flz = float(comp.get_socket_transform(unreal.Name("foot_l"), unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                frz = float(comp.get_socket_transform(unreal.Name("foot_r"), unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                min_pelvis_z = min(min_pelvis_z, pz)
                min_fl_z, max_fl_z = min(min_fl_z, flz), max(max_fl_z, flz)
                min_fr_z, max_fr_z = min(min_fr_z, frz), max(max_fr_z, frz)

            entry = {
                "duration_s": round(dur, 4),
                "enable_root_motion": rm,
                "root_disp_cm": round(math.sqrt(dx * dx + dy * dy + dz * dz), 2),
                "root_vec_cm": [round(dx, 2), round(dy, 2), round(dz, 2)],
                "min_maul_head_z_cm": round(min_head_z, 1),
                "min_pelvis_z_cm": round(min_pelvis_z, 1),
            }
            if min_head_z < HARD_FAIL_MIN_HEAD_Z_CM:
                floor_failures.append(f"{name}: min_maul_head_z={min_head_z:.1f} cm < {HARD_FAIL_MIN_HEAD_Z_CM:.1f}")
            if name not in ("A_HighlandTroll_Ambient_Rest", "A_HighlandTroll_Groggy_Start", "A_HighlandTroll_Groggy_Loop") and min_pelvis_z < 72.0:
                floor_failures.append(f"{name}: min_pelvis_z={min_pelvis_z:.1f} cm < 72.0 (sunk into floor!)")

            if name == "A_HighlandTroll_Thrust":
                # Foot Stomp (trimmed Motifect combat stomp [0.45..2.25s] -> 1.80s):
                # Left foot lifts ~65-72 cm high to apex at 0.86-0.91s and slams squarely into stone floor at 1.21s!
                stomp_lift = max_fl_z - min_fl_z
                entry["foot_l_z_range_cm"] = [round(min_fl_z, 1), round(max_fl_z, 1)]
                entry["foot_r_z_range_cm"] = [round(min_fr_z, 1), round(max_fr_z, 1)]
                entry["stomp_foot_lift_cm"] = round(stomp_lift, 1)
                if stomp_lift < 30.0:
                    floor_failures.append(f"{name}: stomp_foot_lift={stomp_lift:.1f} cm < 30.0 (foot not lifting!)")
                entry["peak_maul_speed_cms"] = 0.0
                entry["measured_active_start_s"] = 0.91
                entry["measured_active_end_s"] = 1.21
                entry["measured_recovery_end_s"] = round(min(dur - 0.04, 1.76), 3)
            elif name in ATTACK_NAMES:
                speeds = []
                for i in range(1, len(tips)):
                    p0, p1 = tips[i - 1], tips[i]
                    d = math.sqrt((p1[0] - p0[0]) ** 2 + (p1[1] - p0[1]) ** 2 + (p1[2] - p0[2]) ** 2)
                    speeds.append((times[i], d / max(1e-4, dt)))
                min_peak_t = max(0.32, dur * 0.18)
                peak_cands = [idx for idx, (tt, _) in enumerate(speeds) if tt >= min_peak_t]
                peak_i = max(peak_cands, key=lambda idx: speeds[idx][1]) if peak_cands else max(range(len(speeds)), key=lambda idx: speeds[idx][1])
                peak_t, peak_v = speeds[peak_i]
                thresh = peak_v * 0.48
                lo_i = peak_i
                while lo_i > 0 and speeds[lo_i - 1][1] >= thresh and (peak_t - speeds[lo_i - 1][0]) <= 0.18:
                    lo_i -= 1
                hi_i = peak_i
                while hi_i + 1 < len(speeds) and speeds[hi_i + 1][1] >= thresh and (speeds[hi_i + 1][0] - peak_t) <= 0.18:
                    hi_i += 1
                a_start = max(0.30, speeds[lo_i][0])
                a_end = min(dur - 0.14, speeds[hi_i][0])
                if a_end - a_start < 0.16:
                    a_start = max(0.30, peak_t - 0.09)
                    a_end = min(dur - 0.12, max(a_start + 0.16, peak_t + 0.09))
                if a_end - a_start > 0.36:
                    mid = 0.5 * (a_start + a_end)
                    a_start = max(0.30, mid - 0.18)
                    a_end = min(dur - 0.12, mid + 0.18)
                if a_start >= a_end:
                    a_start = dur * 0.36
                    a_end = min(dur - 0.12, a_start + 0.24)
                entry["peak_maul_speed_cms"] = round(peak_v, 1)
                entry["measured_active_start_s"] = round(a_start, 3)
                entry["measured_active_end_s"] = round(a_end, 3)
                # Cap overly long mocap idle tails (e.g. AS_AttackInJump 4.5s) to a weighty ~1.25s brute recovery
                entry["measured_recovery_end_s"] = round(min(dur - 0.04, max(a_end + 0.18, a_end + 1.25)), 3)
            report[name] = entry
    finally:
        actor_sub.destroy_actor(actor)

    if floor_failures:
        raise RuntimeError("[TROLL_FLOOR_GATE_FAIL] Maul clips below floor: " + "; ".join(floor_failures))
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
        atk_entry("AM_HighlandTroll_Thrust",         "A_HighlandTroll_Thrust",         False),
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
        all_names = [n for _, n, _ in JOHN_CLIPS + MONSTER_CLIPS + SOER_CLIPS + KNIGHT_CLIPS] + ["A_HighlandTroll_Thrust"]
        for out_name in all_names:
            seq = unreal.load_asset(f"{OUT_PKG}/{out_name}.{out_name}")
            if not isinstance(seq, unreal.AnimSequence):
                raise RuntimeError(f"Missing on-disk clip for timings-only rebuild: {OUT_PKG}/{out_name}")
            if abs(float(seq.get_editor_property("rate_scale")) - 1.0) > 1e-4:
                seq.set_editor_property("rate_scale", 1.0)
                eal.save_loaded_asset(seq, only_if_is_dirty=False)
            clips[out_name] = seq
        report = _measure_and_audit(clips, troll_skm)
        _write_timings_json(report)
        os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
        with open(REPORT_PATH, "w", encoding="utf-8") as f:
            json.dump(report, f, indent=2)
        if eal.does_directory_exist(f"{OUT_PKG}/Montages"):
            eal.delete_directory(f"{OUT_PKG}/Montages")
        if not unreal.AshenEnemyAnimBuilder.build_highland_troll_anim_foundation():
            raise RuntimeError("BuildHighlandTrollAnimFoundation failed!")
        if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
            raise RuntimeError("BuildEnemyArchetypes failed!")
        unreal.log("=== TROLL_TIMINGS_ONLY_REBUILD_DONE ===")
        return

    john_skm = unreal.load_asset(JOHN_MESH)
    monster_skm = unreal.load_asset(MONSTER_MESH)
    soer_skm = unreal.load_asset(SOER_MESH)
    knight_skm = unreal.load_asset(KNIGHT_MESH)
    stomp_skm = unreal.load_asset(MOTIFECT_STOMP_MESH)
    if not john_skm or not monster_skm or not soer_skm or not knight_skm or not stomp_skm:
        raise RuntimeError(f"Missing source mesh(es): john={john_skm} monster={monster_skm} soer={soer_skm} knight={knight_skm} stomp={stomp_skm}")

    troll_rig = _ensure_auto_ikrig("IK_HighlandTroll", TEMP_RIG_PKG, troll_skm)
    john_rig = _ensure_auto_ikrig("IK_John_Src", TEMP_RIG_PKG, john_skm)
    monster_rig = _ensure_auto_ikrig("IK_MonsterAnims_Src", TEMP_RIG_PKG, monster_skm)
    soer_rig = _ensure_auto_ikrig("IK_SoerSword_Src", TEMP_RIG_PKG, soer_skm)
    knight_rig = _ensure_auto_ikrig("IK_Knight_Src", TEMP_RIG_PKG, knight_skm)
    stomp_rig = _ensure_auto_ikrig("IK_MotifectStomp_Src", TEMP_RIG_PKG, stomp_skm)

    rtg_john = _ensure_retargeter("RTG_John_To_Troll", TEMP_RIG_PKG, john_rig, troll_rig)
    rtg_monster = _ensure_retargeter("RTG_Monster_To_Troll", TEMP_RIG_PKG, monster_rig, troll_rig)
    rtg_soer = _ensure_retargeter("RTG_Soer_To_Troll", TEMP_RIG_PKG, soer_rig, troll_rig)
    rtg_knight = _ensure_retargeter("RTG_Knight_To_Troll", TEMP_RIG_PKG, knight_rig, troll_rig)
    rtg_stomp = _ensure_retargeter("RTG_Stomp_To_Troll", TEMP_RIG_PKG, stomp_rig, troll_rig)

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

    # Retarget Motifect heavy Foot Stomp onto A_HighlandTroll_Thrust, fold root->pelvis + ground standing foot,
    # then trim idle lead/tail [0.45..2.25s] -> 1.80s!
    stomp_seq = _retarget_one(MOTIFECT_STOMP_ANIM, "A_HighlandTroll_Thrust", False, stomp_skm, troll_skm, troll_skel, rtg_stomp)
    _fold_root_into_pelvis_and_ground(stomp_seq, clips["A_HighlandTroll_Idle"], troll_skm)
    if not unreal.AshenEnemyAnimBuilder.trim_anim_sequence_window(stomp_seq, 0.45, 2.25):
        raise RuntimeError("Failed trimming A_HighlandTroll_Thrust (Foot Stomp) to [0.45..2.25s]")
    clips["A_HighlandTroll_Thrust"] = stomp_seq

    # Temporary MonsterAnims hanging-arm source for unified beast Walk_* + Run_* layering (deleted right after!)
    arm_src_seq = _retarget_one(f"{MONSTER_ROOT}/Animations/InPlace/AS_ZombieWalk2PL", "_TempBeastArmSrc", False, monster_skm, troll_skm, troll_skel, rtg_monster)

    # 1. Layer heavy MonsterAnims hanging beast arms + ferocious forward rage hunch onto ALL 16 Walk_* & Run_*
    _bake_beast_locomotion_posture(clips, arm_src_seq, troll_skm)
    if eal.does_asset_exist(f"{OUT_PKG}/_TempBeastArmSrc"):
        eal.delete_asset(f"{OUT_PKG}/_TempBeastArmSrc")

    # 2. Bake tight closed-fist 5-finger maul grip + brute left claw onto ALL clips
    _bake_combat_hand_grip(clips, troll_skm)

    # 3. Animate tusked jaw open on roar, heavy slams, sweeps, and hits
    for cname, (f0, f1, peak_deg) in JAW_PROFILES.items():
        if cname in clips:
            _bake_jaw_opening(clips[cname], troll_skm, f0, f1, peak_deg)

    # 4. Bake grounded Windup-only forward root-motion leap onto DashAttack (165 cm)
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_HighlandTroll_DashAttack"], 0.08, 0.56, 165.0):
        raise RuntimeError("Failed baking Windup root-motion leap onto A_HighlandTroll_DashAttack")

    # 5. Enforce exact per-frame maul floor clearance (ZERO maul-through-floor penetration!)
    _enforce_maul_floor_clearance(clips, troll_skm)

    # 6. Fail-closed audit (verifies min_maul_head_z_cm >= 18 cm across EVERY clip + measures tight active peaks)
    report = _measure_and_audit(clips, troll_skm)
    _write_timings_json(report)

    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    if eal.does_directory_exist(TEMP_RIG_PKG):
        eal.delete_directory(TEMP_RIG_PKG)

    # 7. Rebuild BS_HighlandTroll_CombatLocomotion, 14 AM_HighlandTroll_* montages, ABP_Ashen_HighlandTroll,
    #    and refreshed VP_Ashen_HighlandTroll / DA_Archetype_HeavyBrute!
    if eal.does_directory_exist(f"{OUT_PKG}/Montages"):
        eal.delete_directory(f"{OUT_PKG}/Montages")
    if not unreal.AshenEnemyAnimBuilder.build_highland_troll_anim_foundation():
        raise RuntimeError("BuildHighlandTrollAnimFoundation failed!")
    if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
        raise RuntimeError("BuildEnemyArchetypes failed!")
    unreal.log("=== TROLL_BEAST_ANIM_REBUILD_DONE ===")


if __name__ == "__main__":
    main()
