"""Retarget curated feral Fab vault clips (SoerGame MonsterAnims + SwordCombatAnimations + AniBearlee
crouched combat locomotion/defense) onto SKM_Monster_Goblin_Floor1's skeleton with a baked Skaven
predatory hunch in the Target Retarget Pose, then build:
  - Config/Animation/Goblin_MontageTimings.json (single timing source of truth)
  - Saved/QA/Goblin/goblin_retarget_report.json (root disp, 44 cm cleaver blade-tip peaks, pelvis/head Z, foot-slide)
  - /Game/Art/Animations/Goblin/BS_Goblin_CombatLocomotion
  - /Game/Art/Animations/Goblin/Montages/AM_Goblin_*
  - /Game/Art/Animations/Goblin/ABP_Ashen_Goblin
  - /Game/Data/AI/VP_Ashen_Goblin_Floor1 & DA_Archetype_GoblinSwarmer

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

GOBLIN_MESH_PATH = "/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1.SKM_Monster_Goblin_Floor1"

JOHN_MESH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
JOHN_COMBAT = "/Game/Art/Animations/JohnAshenSpire/Combat"
JOHN_LOCO = "/Game/Art/Animations/JohnAshenSpire/Locomotion"

# Temporary Fab vault staged roots (copied from $env:ASHEN_FAB_VAULT before run and deleted in finally)
MONSTER_ROOT = "/Game/" + "MonsterAnims"
MONSTER_MESH = f"{MONSTER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

SOER_ROOT = "/Game/" + "SwordCombatAnimations"
SOER_MESH = f"{SOER_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

KNIGHT_ROOT = "/Game/" + "KnightAnimation"
KNIGHT_MESH = f"{KNIGHT_ROOT}/Demo/DemoCharacters/Rig_Knight_Base.Rig_Knight_Base"

FREE_IDLE_ROOT = "/Game/" + "Free_Idle_Animation_Pack_anim"
FREE_IDLE_MESH = f"{FREE_IDLE_ROOT}/Demo/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"

MOTIFECT_FANTASY_ROOT = "/Game/" + "Fab/Motifect_Fantasy___Magic_Motion_Pack"
MOTIFECT_INJURED_ROOT = "/Game/" + "Fab/Motifect_Injured___Exhausted_Motion_Pack"

TEMP_RIG_PKG = f"{MONSTER_ROOT}/_TempGoblinRigs"
OUT_PKG = "/Game/Art/Animations/Goblin"
REPORT_PATH = str(repo_path("Saved", "QA", "Goblin", "goblin_retarget_report.json"))
TIMINGS_CONFIG_PATH = str(repo_path("Config", "Animation", "Goblin_MontageTimings.json"))

CLEAVER_BLADE_LEN_CM = 44.0

# Curated Floor 1 Goblin clip set (Attempt #2 — zero invisible-shield loco, zero unarmed zombie swings):
#   - JohnAshenSpire: shieldless 1H weapon-ready combat idle + 8-dir shieldless walk/run (hunched forward in retarget pose!)
#   - KnightAnimation: crisp 1H melee weapon slashes (BasicAttack_01/02/03), crouched sprint DashAttack,
#     guard loop, parry recoil, 4-way hit reacts, kneeling groggy posture break
#   - SwordCombatAnimations: forward weapon lunge (95cm baked windup) + fast feral quick-stab
#   - MonsterAnims: feral battle screech (with animated jaw opening) & cowering morale-break flee
JOHN_CLIPS = [
    (f"{JOHN_COMBAT}/A_John_Combat_Idle_01",            "A_Goblin_Idle",       False),
    (f"{JOHN_COMBAT}/A_John_Combat_Slash_01",           "A_Goblin_SlashRight", False),
    (f"{JOHN_COMBAT}/A_John_Combat_Slash_02",           "A_Goblin_SlashLeft",  False),
    (f"{JOHN_COMBAT}/A_John_Combat_Slash_03",           "A_Goblin_Overhead",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_F",         "A_Goblin_Walk_F",     False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_FL",        "A_Goblin_Walk_FL",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_FR",        "A_Goblin_Walk_FR",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_LL",        "A_Goblin_Walk_L",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_RL",        "A_Goblin_Walk_R",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_B",         "A_Goblin_Walk_B",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_BL",        "A_Goblin_Walk_BL",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Walk_Loop_BR",        "A_Goblin_Walk_BR",  False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_F",          "A_Goblin_Run_F",    False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_FL",         "A_Goblin_Run_FL",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_FR",         "A_Goblin_Run_FR",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_LL",         "A_Goblin_Run_L",    False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_RL",         "A_Goblin_Run_R",    False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_B",          "A_Goblin_Run_B",    False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_BL",         "A_Goblin_Run_BL",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Run_Loop_BR",         "A_Goblin_Run_BR",   False),
    (f"{JOHN_LOCO}/A_John_Neutral_Crouch_Idle_Loop",    "A_Goblin_Ambient_Crouch",     False),
    (f"{JOHN_LOCO}/A_John_Neutral_Stand_Idle_Break_v01","A_Goblin_Ambient_StandBreak", False),
]

MONSTER_CLIPS = [
    (f"{MONSTER_ROOT}/Animations/AS_Scream",                       "A_Goblin_Shout",              False),
    (f"{MONSTER_ROOT}/Animations/InPlace/AS_Frightened_MonsterPL", "A_Goblin_Flee",               False),
    (f"{MONSTER_ROOT}/Animations/AS_LoiokAround",                  "A_Goblin_Ambient_LookAround", False),
    (f"{MONSTER_ROOT}/Animations/AS_MonstrRest",                   "A_Goblin_Ambient_Rest",       False),
]

FREE_IDLE_CLIPS = [
    (f"{FREE_IDLE_ROOT}/Animation/A_Looter_idle_look_around",      "A_Goblin_Ambient_Looter",     False),
    (f"{FREE_IDLE_ROOT}/Animation/A_Thief_suspicious_idle",        "A_Goblin_Ambient_Thief",      False),
    (f"{FREE_IDLE_ROOT}/Animation/A_Dagger_holding_idle",          "A_Goblin_Ambient_Dagger",     False),
    (f"{FREE_IDLE_ROOT}/Animation/A_Old_man_idle",                 "A_Goblin_Ambient_Hunched",    False),
]

AMBIENT_CLIP_NAMES = {
    "A_Goblin_Ambient_Crouch",
    "A_Goblin_Ambient_StandBreak",
    "A_Goblin_Ambient_LookAround",
    "A_Goblin_Ambient_Rest",
    "A_Goblin_Ambient_Looter",
    "A_Goblin_Ambient_Thief",
    "A_Goblin_Ambient_Dagger",
    "A_Goblin_Ambient_Hunched",
}

SOER_CLIPS = [
    (f"{SOER_ROOT}/Animations/AS_LungeForward",                    "A_Goblin_Thrust",         True),
    (f"{SOER_ROOT}/Animations/AS_KnifeStrike",                     "A_Goblin_ShivStab",       True),
    (f"{SOER_ROOT}/Animations/AS_LightAttack",                     "A_Goblin_SlashRight_Alt", False),
    (f"{SOER_ROOT}/Animations/AS_HitFromInside",                   "A_Goblin_SlashLeft_Alt",  False),
    (f"{SOER_ROOT}/Animations/AS_Heavyttack",                      "A_Goblin_Overhead_Alt",   False),
    (f"{SOER_ROOT}/Animations/AS_AttackInJump",                    "A_Goblin_LeapAttack",     True),
]

# Motifect clips carry their own per-clip SkeletalMesh + Skeleton + AnimSequence
MOTIFECT_CLIPS = [
    (f"{MOTIFECT_FANTASY_ROOT}/beast_pounce.beast_pounce",
     f"{MOTIFECT_FANTASY_ROOT}/beast_pounce_Anim",                 "A_Goblin_BeastPounce",    True),
    (f"{MOTIFECT_INJURED_ROOT}/drag_self_forward.drag_self_forward",
     f"{MOTIFECT_INJURED_ROOT}/drag_self_forward_Anim",            "A_Goblin_LegCrawl",       False),
    (f"{MOTIFECT_FANTASY_ROOT}/cast_fireball.cast_fireball",
     f"{MOTIFECT_FANTASY_ROOT}/cast_fireball_Anim",                "A_Goblin_CastFireball",   False),
    (f"{MOTIFECT_FANTASY_ROOT}/cast_dark_summon.cast_dark_summon",
     f"{MOTIFECT_FANTASY_ROOT}/cast_dark_summon_Anim",             "A_Goblin_ShamanRally",    False),
]

SHAMAN_CLIP_NAMES = {
    "A_Goblin_CastFireball",
    "A_Goblin_ShamanRally",
}

KNIGHT_CLIPS = [
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Skill_DashAttack",          "A_Goblin_DashAttack",   True),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Guard_Loop",                "A_Goblin_Guard_Loop",   False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Parrying",                  "A_Goblin_Parry",        False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Front",           "A_Goblin_Hit_Front",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Back",            "A_Goblin_Hit_Back",     False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Left",            "A_Goblin_Hit_Left",     False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Hit_Stand_Right",           "A_Goblin_Hit_Right",    False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Start",              "A_Goblin_Groggy_Start", False),
    (f"{KNIGHT_ROOT}/CoreAssets/Animations/Anim_Knight_Combat_Groggy_Loop",               "A_Goblin_Groggy_Loop",  False),
]

# Jaw-open animation profiles (max negative Roll degrees around jaw local X, opening between t0..t1 fraction of clip)
JAW_PROFILES = {
    "A_Goblin_Shout":        (0.14, 0.78, -14.0),
    "A_Goblin_Overhead":     (0.18, 0.62, -10.0),
    "A_Goblin_Overhead_Alt": (0.16, 0.60, -11.0),
    "A_Goblin_ShivStab":     (0.14, 0.55,  -9.0),
    "A_Goblin_DashAttack":   (0.12, 0.58, -11.0),
    "A_Goblin_LeapAttack":   (0.10, 0.62, -12.0),
    "A_Goblin_BeastPounce":  (0.08, 0.65, -14.0),
    "A_Goblin_Hit_Front":    (0.05, 0.45,  -9.0),
    "A_Goblin_Groggy_Start": (0.10, 0.65, -10.0),
    "A_Goblin_CastFireball": (0.28, 0.72, -13.0),
    "A_Goblin_ShamanRally":  (0.18, 0.76, -15.0),
}

ATTACK_NAMES = {
    "A_Goblin_SlashRight",
    "A_Goblin_SlashLeft",
    "A_Goblin_Overhead",
    "A_Goblin_Thrust",
    "A_Goblin_ShivStab",
    "A_Goblin_DashAttack",
    "A_Goblin_SlashRight_Alt",
    "A_Goblin_SlashLeft_Alt",
    "A_Goblin_Overhead_Alt",
    "A_Goblin_LeapAttack",
    "A_Goblin_BeastPounce",
}

CROUCHED_OR_KNEEL_CLIPS = {
    "A_Goblin_Groggy_Start",
    "A_Goblin_Groggy_Loop",
    "A_Goblin_ShivStab",
    "A_Goblin_DashAttack",
    "A_Goblin_LeapAttack",
    "A_Goblin_BeastPounce",
    "A_Goblin_Flee",
    "A_Goblin_Ambient_Crouch",
    "A_Goblin_Ambient_Thief",
    "A_Goblin_Ambient_Rest",
    "A_Goblin_Ambient_Looter",
}

PRONE_CRAWL_CLIPS = {
    "A_Goblin_LegCrawl",
}

SEATED_FLOOR_CLIPS = {
    "A_Goblin_Ambient_Rest",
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
    # Guarantee a non-root pelvis/hips retarget root (preserve auto-detected Hips on Motifect; fix root->pelvis on UE5 rigs)
    cur_root = str(ctrl.get_retarget_root()).lower()
    if cur_root in ("", "none", "root"):
        for cand in ("pelvis", "hips", "mixamorig:hips"):
            if ctrl.set_retarget_root(cand):
                break
    final_root = str(ctrl.get_retarget_root()).lower()
    if final_root in ("", "none", "root"):
        raise RuntimeError(f"[GOBLIN_IKRIG] {name}: failed to assign pelvis/hips retarget root (got '{final_root}')")
    chains = [str(c.chain_name) for c in ctrl.get_retarget_chains()]
    unreal.log(f"[GOBLIN_IKRIG] {name}: auto={ok} root={ctrl.get_retarget_root()} chains={chains}")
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

    # Apply true forward Skaven predatory hunch in Target Retarget Pose (spine curved FORWARD, head lifted eyes-forward).
    # Verified empirically on SKM_Monster_Goblin_Floor1 in UE 5.9:
    #   - Roll (1st arg of unreal.Rotator(roll, pitch, yaw)) rotates around local +X = (+1,0,0) (LEFT) -> pure forward/back pitch (|head_lat| < 1cm!).
    #   - Positive Roll on spine_01..03 increases forward hunch (+head_fwd); negative Roll on neck_01/head lifts eyes forward.
    if not hasattr(ctrl, "set_rotation_offset_for_retarget_pose_bone"):
        raise RuntimeError(f"[GOBLIN_RTG] IKRetargeterController missing set_rotation_offset_for_retarget_pose_bone on {name}")
    pose_offsets = [
        ("spine_01", unreal.Rotator(+5.0, 0.0, 0.0).quaternion()),
        ("spine_02", unreal.Rotator(+6.0, 0.0, 0.0).quaternion()),
        ("spine_03", unreal.Rotator(+5.0, 0.0, 0.0).quaternion()),
        ("neck_01",  unreal.Rotator(-7.0, 0.0, 0.0).quaternion()),
        ("head",     unreal.Rotator(-6.0, 0.0, 0.0).quaternion()),
    ]
    for bname, q in pose_offsets:
        ctrl.set_rotation_offset_for_retarget_pose_bone(bname, q, unreal.RetargetSourceOrTarget.TARGET)
    hunch_applied = True

    op_names = [str(ctrl.get_op_name(i)) for i in range(ctrl.get_num_retarget_ops())]
    unreal.log(f"[GOBLIN_RTG] {name}: ops={op_names} hunch_applied={hunch_applied}")
    return rtg


def _retarget_one(src_pkg: str, out_name: str, want_rm: bool, src_skm, gob_skm, gob_skel, rtg):
    ad = eal.find_asset_data(src_pkg)
    if not ad or not ad.is_valid():
        raise RuntimeError(f"Missing staged Goblin source clip: {src_pkg}")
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
        target_mesh=gob_skm,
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
    if seq.get_skeleton() != gob_skel:
        raise RuntimeError(f"Skeleton mismatch on {out_pkg}: {seq.get_skeleton()} != {gob_skel}")

    seq.set_editor_property("retarget_source_asset", gob_skm)
    if want_rm:
        seq.set_editor_property("enable_root_motion", True)
        seq.set_editor_property("force_root_lock", False)
        seq.set_editor_property("root_motion_root_lock", unreal.RootMotionRootLock.ANIM_FIRST_FRAME)
    else:
        seq.set_editor_property("enable_root_motion", False)
        seq.set_editor_property("force_root_lock", True)

    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


FINGER_BONES = [
    f"{fname}_{idx:02d}_{side}"
    for side in ("r", "l")
    for fname in ("thumb", "index", "middle", "ring", "pinky")
    for idx in (1, 2, 3)
]


def _bake_combat_hand_grip(clips: dict, gob_skm) -> None:
    """Copy clenched right-hand cleaver grip + left-hand feral claw from A_Goblin_HandPose_Combat onto all
    Goblin clips so fingers stay tightly wrapped around the weapon in raw AnimSequences, Persona, reels, and PIE."""
    handpose = unreal.load_asset(f"{OUT_PKG}/A_Goblin_HandPose_Combat.A_Goblin_HandPose_Combat")
    if not isinstance(handpose, unreal.AnimSequence):
        raise RuntimeError("Missing A_Goblin_HandPose_Combat for finger grip bake")

    # Sample exact parent-relative transforms for all 30 finger bones from A_Goblin_HandPose_Combat @ t=0.0
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    finger_rel = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(gob_skm)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, handpose, 0.0)
        for bn in FINGER_BONES:
            parent_bn = comp.get_parent_bone(bn)
            t_b = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            t_p = comp.get_socket_transform(parent_bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            finger_rel[bn] = unreal.MathLibrary.make_relative_transform(t_b, t_p)
    finally:
        actor_sub.destroy_actor(actor)

    for cname, seq in clips.items():
        if cname in ("A_Goblin_Flee", "A_Goblin_LegCrawl"):
            continue
        n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
        if n_keys < 2:
            continue
        ctrl = seq.controller
        ctrl.open_bracket("BakeGoblinHandGrip")
        try:
            for bn, t_rel in finger_rel.items():
                if hasattr(ctrl, "add_bone_curve"):
                    ctrl.add_bone_curve(bn)
                elif hasattr(ctrl, "add_bone_track"):
                    ctrl.add_bone_track(bn)
                pos_k = [t_rel.translation] * n_keys
                rot_k = [t_rel.rotation] * n_keys
                scl_k = [unreal.Vector(1.0, 1.0, 1.0)] * n_keys
                ctrl.set_bone_track_keys(bn, pos_k, rot_k, scl_k)
        finally:
            ctrl.close_bracket()
        eal.save_loaded_asset(seq, only_if_is_dirty=False)
    unreal.log(f"[GOBLIN_GRIP] Baked clenched cleaver fist + feral claw ({len(FINGER_BONES)} finger bones) onto {len(clips) - 1} clips")


def _bake_jaw_opening(seq: unreal.AnimSequence, gob_skm, t0_frac: float, t1_frac: float, max_open_roll_deg: float):
    """Animate the Goblin's `jaw` bone open smoothly during screeches/heavy swings and back to closed scowl."""
    # Read exact ref-pose local transform of jaw relative to head
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(gob_skm)
        t_head = comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_COMPONENT)
        t_jaw = comp.get_socket_transform("jaw", unreal.RelativeTransformSpace.RTS_COMPONENT)
        t_rel = unreal.MathLibrary.make_relative_transform(t_jaw, t_head)
    finally:
        actor_sub.destroy_actor(actor)

    ctrl = seq.controller
    n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
    if n_keys < 2:
        return

    ref_pos = t_rel.translation
    ref_rot = t_rel.rotation
    ref_scl = unreal.Vector(1.0, 1.0, 1.0)

    pos_keys = []
    rot_keys = []
    scl_keys = []
    for k in range(n_keys):
        frac = float(k) / float(max(1, n_keys - 1))
        if frac <= t0_frac or frac >= t1_frac:
            env = 0.0
        else:
            # Smooth raised-cosine / sine bell curve over [t0_frac, t1_frac]
            u = (frac - t0_frac) / max(1e-4, t1_frac - t0_frac)
            env = math.sin(math.pi * u) ** 0.75
        delta_q = unreal.Rotator(max_open_roll_deg * env, 0.0, 0.0).quaternion()
        q_k = ref_rot * delta_q
        pos_keys.append(ref_pos)
        rot_keys.append(q_k)
        scl_keys.append(ref_scl)

    ctrl.open_bracket("BakeGoblinJawTrack")
    try:
        if hasattr(ctrl, "add_bone_curve"):
            ctrl.add_bone_curve("jaw")
        elif hasattr(ctrl, "add_bone_track"):
            ctrl.add_bone_track("jaw")
        ctrl.set_bone_track_keys("jaw", pos_keys, rot_keys, scl_keys)
    finally:
        ctrl.close_bracket()
    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    unreal.log(f"[GOBLIN_JAW] Baked jaw track onto {seq.get_name()}: keys={n_keys} peak_roll={max_open_roll_deg:+.1f}deg [{t0_frac:.2f}..{t1_frac:.2f}]")


def _stabilize_idle_head_gaze(seq: unreal.AnimSequence, gob_skm) -> None:
    """Lock neck_01 & head in A_Goblin_Idle to its forward-facing ref pose (with hunched upward gaze) so goblins never
    look around left/right during combat."""
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    locked_rel = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(gob_skm)
        # Sample frame 0 of A_Goblin_Run_F (verified straight-ahead gaze: yaw=[0.7..8.0], pitch=[-8.5..10.7])
        run_seq = unreal.load_asset(f"{OUT_PKG}/A_Goblin_Run_F.A_Goblin_Run_F")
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
    ctrl.open_bracket("StabilizeGoblinIdleGaze")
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
    unreal.log(f"[GOBLIN_GAZE] Stabilized neck_01/head gaze on {seq.get_name()} (keys={n_keys})")


def _measure_and_audit(clips: dict, gob_skm) -> dict:
    """Measure root travel, 44 cm cleaver blade-tip speed windows, Goblin grounded heights, and stance foot-slide."""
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
        comp.set_skeletal_mesh_asset(gob_skm)
        comp.set_world_location_and_rotation(
            unreal.Vector(0.0, 0.0, 0.0),
            unreal.Rotator(0.0, 0.0, -90.0),
            False,
            True,
        )
        for name, seq in clips.items():
            dur = float(seq.get_play_length())
            rm = bool(seq.get_editor_property("enable_root_motion"))
            t0 = unreal.AnimationLibrary.extract_root_track_transform(seq, 0.0)
            t1 = unreal.AnimationLibrary.extract_root_track_transform(seq, dur)
            dx = float(t1.translation.x - t0.translation.x)
            dy = float(t1.translation.y - t0.translation.y)
            dz = float(t1.translation.z - t0.translation.z)
            root_disp_cm = round(math.sqrt(dx * dx + dy * dy + dz * dz), 2)

            entry = {
                "duration_s": round(dur, 4),
                "enable_root_motion": rm,
                "root_disp_cm": root_disp_cm,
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
                    wr = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD)
                    tip = wr.translation + wr.rotation.get_axis_z() * CLEAVER_BLADE_LEN_CM
                    tips.append((float(tip.x), float(tip.y), float(tip.z)))
                    times.append(t)

                speeds = []
                for i in range(len(tips) - 1):
                    ddx = tips[i + 1][0] - tips[i][0]
                    ddy = tips[i + 1][1] - tips[i][1]
                    ddz = tips[i + 1][2] - tips[i][2]
                    spd = math.sqrt(ddx * ddx + ddy * ddy + ddz * ddz) / max(1e-4, dt)
                    speeds.append((0.5 * (times[i] + times[i + 1]), spd))

                primary_candidates = [s for s in speeds if 0.08 * dur <= s[0] <= 0.72 * dur]
                peak_t, peak_spd = max(primary_candidates, key=lambda x: x[1])
                thresh = peak_spd * 0.48
                peak_idx = next(idx for idx, s in enumerate(speeds) if s[0] == peak_t)
                a_start = peak_idx
                while a_start > 0 and speeds[a_start - 1][1] >= thresh:
                    a_start -= 1
                a_end = peak_idx
                while a_end + 1 < len(speeds) and speeds[a_end + 1][1] >= thresh:
                    a_end += 1

                active_start = max(0.18, round(speeds[a_start][0], 3))
                active_end = min(dur - 0.10, round(max(active_start + 0.14, speeds[a_end][0] + dt), 3))
                recovery_end = min(dur, round(active_end + 0.45, 3))
                tr_w = unreal.AnimationLibrary.extract_root_track_transform(seq, active_start)
                tr_a = unreal.AnimationLibrary.extract_root_track_transform(seq, active_end)
                tr_r = unreal.AnimationLibrary.extract_root_track_transform(seq, recovery_end)
                def _seg(a, b):
                    v = b.translation - a.translation
                    return round(math.sqrt(float(v.x * v.x + v.y * v.y + v.z * v.z)), 1)
                entry.update({
                    "peak_tip_speed_cms": round(peak_spd, 1),
                    "peak_tip_time_s": round(peak_t, 3),
                    "measured_active_start_s": active_start,
                    "measured_active_end_s": active_end,
                    "measured_recovery_end_s": recovery_end,
                    "root_disp_windup_cm": _seg(t0, tr_w),
                    "root_disp_active_cm": _seg(tr_w, tr_a),
                    "root_disp_recovery_cm": _seg(tr_a, tr_r),
                })
                unreal.log(
                    f"[GOBLIN_ATK] {name:24s} dur={dur:.3f}s rm={rm} root={root_disp_cm:5.1f}cm "
                    f"(W={entry['root_disp_windup_cm']} A={entry['root_disp_active_cm']} R={entry['root_disp_recovery_cm']}) "
                    f"peak={peak_t:.3f}s ({peak_spd:.0f}cm/s) active=[{active_start:.3f}..{active_end:.3f}]"
                )
            else:
                unreal.log(f"[GOBLIN_CLIP] {name:24s} dur={dur:.3f}s rm={rm} root={root_disp_cm:5.1f}cm")

            # Goblin-calibrated multi-frame grounded height (5 samples across full clip, or across played montage window
            # [0..recovery_end] for attack clips), forward-hunch direction & foot-slide audit
            audit_end = float(entry.get("measured_recovery_end_s", dur)) if name in ATTACK_NAMES else dur
            sample_fracs = (0.05, 0.25, 0.50, 0.75, 0.95)
            min_pz = 9999.0
            min_hz = 9999.0
            min_fz = 9999.0
            for sf in sample_fracs:
                builder.pose_skeletal_mesh_at_time(comp, seq, audit_end * sf)
                s_pz = float(comp.get_socket_transform("pelvis", unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                s_hz = float(comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                s_flz = float(comp.get_socket_transform("foot_l", unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                s_frz = float(comp.get_socket_transform("foot_r", unreal.RelativeTransformSpace.RTS_WORLD).translation.z)
                min_pz = min(min_pz, s_pz)
                min_hz = min(min_hz, s_hz)
                min_fz = min(min_fz, min(s_flz, s_frz))
            pz = round(min_pz, 1)
            hz = round(min_hz, 1)
            flz = round(min_fz, 1)
            frz = flz

            builder.pose_skeletal_mesh_at_time(comp, seq, min(0.10, dur * 0.5))
            tp = comp.get_socket_transform("pelvis", unreal.RelativeTransformSpace.RTS_COMPONENT).translation
            th = comp.get_socket_transform("head", unreal.RelativeTransformSpace.RTS_COMPONENT).translation
            head_fwd_cm = round(float(th.y - tp.y), 1)
            head_lat_cm = round(float(th.x - tp.x), 1)
            entry["pose_min_z_cm"] = {"pelvis": pz, "head": hz, "min_foot": flz}
            entry["hunch_cm"] = {"head_fwd": head_fwd_cm, "head_lat": head_lat_cm}
            if name in ("A_Goblin_Idle", "A_Goblin_Walk_F", "A_Goblin_Run_F"):
                unreal.log(f"[GOBLIN_HUNCH] {name:16s} head_fwd={head_fwd_cm:+.1f}cm head_lat={head_lat_cm:+.1f}cm min_pelvis_z={pz} min_head_z={hz}")
                if head_fwd_cm < 8.0 or abs(head_lat_cm) > 12.0:
                    raise RuntimeError(
                        f"GOBLIN_HUNCH_AXIS_FAIL {name}: head_fwd={head_fwd_cm:+.1f}cm (want >=+8.0) head_lat={head_lat_cm:+.1f}cm (want |lat|<=12.0)"
                    )

            # Measure max planted-foot horizontal step over 12 samples (left foot, informative metric)
            if name in ("A_Goblin_Idle", "A_Goblin_Walk_F", "A_Goblin_Run_F"):
                prev_fl = None
                max_slide = 0.0
                n_samp = 12
                for k in range(n_samp):
                    tk = (dur * k) / float(n_samp)
                    builder.pose_skeletal_mesh_at_time(comp, seq, tk)
                    fl = comp.get_socket_transform("foot_l", unreal.RelativeTransformSpace.RTS_WORLD).translation
                    if prev_fl is not None and fl.z < 14.0 and prev_fl.z < 14.0:
                        dxy = math.hypot(float(fl.x - prev_fl.x), float(fl.y - prev_fl.y))
                        max_slide = max(max_slide, dxy)
                    prev_fl = fl
                entry["planted_foot_max_step_cm"] = round(max_slide, 2)

            if name in PRONE_CRAWL_CLIPS:
                if pz < 4.0 or hz < 10.0 or min(flz, frz) < -20.0:
                    raise RuntimeError(
                        f"GOBLIN_GROUNDED_FAIL prone {name}: pelvis={pz} head={hz} feet=({flz},{frz}) "
                        f"(expected multi-frame min pelvis>=4, head>=10, feet>=-20)"
                    )
            elif name in SEATED_FLOOR_CLIPS:
                if pz < 6.0 or hz < 40.0 or min(flz, frz) < -15.0:
                    raise RuntimeError(
                        f"GOBLIN_GROUNDED_FAIL seated {name}: pelvis={pz} head={hz} feet=({flz},{frz}) "
                        f"(expected multi-frame min pelvis>=6, head>=40, feet>=-15)"
                    )
            elif name in CROUCHED_OR_KNEEL_CLIPS:
                if pz < 22.0 or hz < 38.0 or min(flz, frz) < -15.0:
                    raise RuntimeError(
                        f"GOBLIN_GROUNDED_FAIL crouched {name}: pelvis={pz} head={hz} feet=({flz},{frz}) "
                        f"(expected multi-frame min pelvis>=22, head>=38, feet>=-15)"
                    )
            else:
                if pz < 35.0 or hz < 72.0 or min(flz, frz) < -15.0:
                    raise RuntimeError(
                        f"GOBLIN_GROUNDED_FAIL upright {name}: pelvis={pz} head={hz} feet=({flz},{frz}) "
                        f"(expected multi-frame min pelvis>=35, head>=72, feet>=-15)"
                    )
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
            "blend_in_s": 0.12,
            "blend_out_s": 0.30,
        }

    def react_entry(mname: str, cname: str, bin_s=0.08, bout_s=0.18):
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
        atk_entry("AM_Goblin_SlashRight",     "A_Goblin_SlashRight",     False),
        atk_entry("AM_Goblin_SlashRight_Alt", "A_Goblin_SlashRight_Alt", False),
        atk_entry("AM_Goblin_SlashLeft",      "A_Goblin_SlashLeft",      False),
        atk_entry("AM_Goblin_SlashLeft_Alt",  "A_Goblin_SlashLeft_Alt",  False),
        atk_entry("AM_Goblin_Overhead",       "A_Goblin_Overhead",       False),
        atk_entry("AM_Goblin_Overhead_Alt",   "A_Goblin_Overhead_Alt",   False),
        atk_entry("AM_Goblin_Thrust",         "A_Goblin_Thrust",         True),
        atk_entry("AM_Goblin_ShivStab",       "A_Goblin_ShivStab",       True),
        atk_entry("AM_Goblin_DashAttack",     "A_Goblin_DashAttack",     True),
        atk_entry("AM_Goblin_LeapAttack",     "A_Goblin_LeapAttack",     True),
        atk_entry("AM_Goblin_BeastPounce",    "A_Goblin_BeastPounce",    True),
        react_entry("AM_Goblin_Hit_Front",    "A_Goblin_Hit_Front",    0.06, 0.16),
        react_entry("AM_Goblin_Hit_Back",     "A_Goblin_Hit_Back",     0.06, 0.16),
        react_entry("AM_Goblin_Hit_Left",     "A_Goblin_Hit_Left",     0.06, 0.16),
        react_entry("AM_Goblin_Hit_Right",    "A_Goblin_Hit_Right",    0.06, 0.16),
        react_entry("AM_Goblin_Parry",        "A_Goblin_Parry",        0.06, 0.18),
        react_entry("AM_Goblin_Groggy_Start", "A_Goblin_Groggy_Start", 0.10, 0.15),
        react_entry("AM_Goblin_Shout",        "A_Goblin_Shout",        0.12, 0.24),
        react_entry("AM_Goblin_CastFireball", "A_Goblin_CastFireball", 0.12, 0.22),
        react_entry("AM_Goblin_ShamanRally",  "A_Goblin_ShamanRally",  0.14, 0.26),
    ]
    os.makedirs(os.path.dirname(TIMINGS_CONFIG_PATH), exist_ok=True)
    with open(TIMINGS_CONFIG_PATH, "w", encoding="utf-8") as f:
        json.dump(
            {
                "$schema_note": "Machine-generated single source of truth for Floor 1 Goblin AnimMontage notify windows (emitted by tools/ue5_retarget_goblin_anims.py; consumed by UAshenEnemyAnimBuilder::BuildGoblinAnimFoundation).",
                "montages": montages,
            },
            f,
            indent=2,
        )
    unreal.log(f"[GOBLIN_TIMINGS] Wrote {len(montages)} montage specs to {TIMINGS_CONFIG_PATH}")


def _ground_clip_to_floor(seq: unreal.AnimSequence, gob_skm, target_foot_z_cm: float = 7.2) -> None:
    """Shift pelvis translation in root-local space (handling root's +90 deg Roll on SKM_Monster_Goblin_Floor1)
    so min(foot_l.z, foot_r.z) sits cleanly at target_foot_z_cm (matching A_Goblin_Idle's ~7.3 cm ankle Z)."""
    dur = float(seq.get_play_length())
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    probe = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0))
    try:
        pcomp = probe.skeletal_mesh_component
        pcomp.set_skeletal_mesh_asset(gob_skm)
        min_f = 9999.0
        q_root = unreal.Quat(0.0, 0.0, 0.0, 1.0)
        for sf in (0.05, 0.25, 0.50, 0.75, 0.95):
            unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(pcomp, seq, dur * sf)
            if sf == 0.05:
                q_root = pcomp.get_socket_transform(unreal.Name("root"), unreal.RelativeTransformSpace.RTS_COMPONENT).rotation
            fl_z = float(pcomp.get_socket_transform(unreal.Name("foot_l"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
            fr_z = float(pcomp.get_socket_transform(unreal.Name("foot_r"), unreal.RelativeTransformSpace.RTS_COMPONENT).translation.z)
            min_f = min(min_f, fl_z, fr_z)
    finally:
        actor_sub.destroy_actor(probe)

    dz_comp = target_foot_z_cm - min_f
    if abs(dz_comp) < 2.0:
        return
    # Transform component +Z delta into root-local space (root Roll=+90 deg maps +Z_comp -> -Y_local!)
    delta_local = unreal.MathLibrary.quat_unrotate_vector(q_root, unreal.Vector(0.0, 0.0, dz_comp))
    n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
    if n_keys < 2:
        raise RuntimeError(f"_ground_clip_to_floor: invalid key count {n_keys} on {seq.get_name()}")
    pos_keys = []
    rot_keys = []
    scl_keys = []
    for k in range(n_keys):
        t = (dur * float(k)) / float(max(1, n_keys - 1))
        xf = unreal.AnimationLibrary.get_bone_pose_for_time(seq, "pelvis", t, False)
        pos_keys.append(xf.translation + delta_local)
        rot_keys.append(xf.rotation)
        scl_keys.append(xf.scale3d)
    ctrl = seq.controller
    ctrl.open_bracket("GroundGoblinShamanClip")
    try:
        ctrl.set_bone_track_keys("pelvis", pos_keys, rot_keys, scl_keys)
    finally:
        ctrl.close_bracket()
    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    unreal.log(
        f"[GOBLIN_SHAMAN_GROUND] {seq.get_name()}: min_foot_z={min_f:.1f} -> dz_comp={dz_comp:+.1f}cm "
        f"pelvis_local_delta=({delta_local.x:+.1f},{delta_local.y:+.1f},{delta_local.z:+.1f}) keys={n_keys}"
    )


def _postprocess_shaman_clips(clips: dict, gob_skm) -> None:
    """Trim Motifect shaman takes to crisp cast/rally windows and ground pelvis cleanly onto floor."""
    if "A_Goblin_CastFireball" in clips:
        seq = clips["A_Goblin_CastFireball"]
        if float(seq.get_play_length()) > 3.0:
            if not unreal.AshenEnemyAnimBuilder.trim_anim_sequence_window(seq, 1.00, 3.30):
                raise RuntimeError("Failed trimming A_Goblin_CastFireball window")
        _ground_clip_to_floor(seq, gob_skm, 7.2)
    if "A_Goblin_ShamanRally" in clips:
        seq = clips["A_Goblin_ShamanRally"]
        if float(seq.get_play_length()) > 3.2:
            if not unreal.AshenEnemyAnimBuilder.trim_anim_sequence_window(seq, 6.20, 8.70):
                raise RuntimeError("Failed trimming A_Goblin_ShamanRally window")
        _ground_clip_to_floor(seq, gob_skm, 7.2)


def main() -> None:
    gob_skm = unreal.load_asset(GOBLIN_MESH_PATH)
    if not isinstance(gob_skm, unreal.SkeletalMesh) or not gob_skm.skeleton:
        raise RuntimeError(f"Missing Goblin SkeletalMesh/Skeleton: {GOBLIN_MESH_PATH}")
    gob_skel = gob_skm.skeleton

    ambient_audit_only = os.environ.get("ASHEN_GOBLIN_AMBIENT_AUDIT_ONLY", "0") == "1"
    ambient_only = os.environ.get("ASHEN_GOBLIN_AMBIENT_ONLY", "0") == "1"
    shaman_only = os.environ.get("ASHEN_GOBLIN_SHAMAN_CLIPS_ONLY", "0") == "1"
    post_only = os.environ.get("ASHEN_GOBLIN_POST_ONLY", "0") == "1"
    clips = {}
    if shaman_only:
        shaman_temp_rig_pkg = f"{MOTIFECT_FANTASY_ROOT}/_TempGoblinShamanRigs"
        try:
            gob_rig = _ensure_auto_ikrig("IK_Goblin_Floor1", shaman_temp_rig_pkg, gob_skm)
            eal.make_directory(OUT_PKG)
            for idx, (m_mesh_path, src_pkg, out_name, want_rm) in enumerate(MOTIFECT_CLIPS):
                if out_name not in SHAMAN_CLIP_NAMES:
                    continue
                m_skm = unreal.load_asset(m_mesh_path)
                if not m_skm:
                    raise RuntimeError(f"Missing Motifect Shaman source mesh: {m_mesh_path}")
                m_rig = _ensure_auto_ikrig(f"IK_Motifect_Shaman_{idx}_Src", shaman_temp_rig_pkg, m_skm)
                rtg_m = _ensure_retargeter(f"RTG_Motifect_Shaman_{idx}_To_Goblin", shaman_temp_rig_pkg, m_rig, gob_rig)
                seq = _retarget_one(src_pkg, out_name, want_rm, m_skm, gob_skm, gob_skel, rtg_m)
                clips[out_name] = seq
            _postprocess_shaman_clips(clips, gob_skm)
            _bake_combat_hand_grip(clips, gob_skm)
            for cname, (f0, f1, peak_deg) in JAW_PROFILES.items():
                if cname in clips:
                    _bake_jaw_opening(clips[cname], gob_skm, f0, f1, peak_deg)
            report = _measure_and_audit(clips, gob_skm)
            for cname, info in report.items():
                unreal.log(f"[GOBLIN_SHAMAN_AUDIT] {cname:26s} dur={info['duration_s']:.2f}s min_z={info['pose_min_z_cm']} hunch={info['hunch_cm']}")
        finally:
            if eal.does_directory_exist(shaman_temp_rig_pkg):
                eal.delete_directory(shaman_temp_rig_pkg)
        unreal.log(f"GOBLIN_SHAMAN_CLIPS_OK clips={len(clips)}")
        return
    if ambient_audit_only:
        for out_name in sorted(AMBIENT_CLIP_NAMES):
            seq = unreal.load_asset(f"{OUT_PKG}/{out_name}.{out_name}")
            if not isinstance(seq, unreal.AnimSequence):
                raise RuntimeError(f"AMBIENT_AUDIT missing clip: {OUT_PKG}/{out_name}")
            clips[out_name] = seq
        report = _measure_and_audit(clips, gob_skm)
        for cname, info in report.items():
            unreal.log(f"[GOBLIN_AMBIENT_AUDIT] {cname:28s} dur={info['duration_s']:.2f}s min_z={info['pose_min_z_cm']} hunch={info['hunch_cm']}")
        unreal.log(f"GOBLIN_AMBIENT_AUDIT_OK clips={len(clips)}")
        return
    elif ambient_only:
        john_skm = unreal.load_asset(JOHN_MESH)
        monster_skm = unreal.load_asset(MONSTER_MESH)
        free_idle_skm = unreal.load_asset(FREE_IDLE_MESH)
        if not john_skm or not monster_skm or not free_idle_skm:
            raise RuntimeError(f"Missing ambient source mesh(es): john={john_skm} monster={monster_skm} free_idle={free_idle_skm}")

        gob_rig = _ensure_auto_ikrig("IK_Goblin_Floor1", TEMP_RIG_PKG, gob_skm)
        john_rig = _ensure_auto_ikrig("IK_John_Src", TEMP_RIG_PKG, john_skm)
        monster_rig = _ensure_auto_ikrig("IK_MonsterAnims_Src", TEMP_RIG_PKG, monster_skm)
        free_idle_rig = _ensure_auto_ikrig("IK_FreeIdle_Src", TEMP_RIG_PKG, free_idle_skm)

        rtg_john = _ensure_retargeter("RTG_John_To_Goblin", TEMP_RIG_PKG, john_rig, gob_rig)
        rtg_monster = _ensure_retargeter("RTG_Monster_To_Goblin", TEMP_RIG_PKG, monster_rig, gob_rig)
        rtg_free_idle = _ensure_retargeter("RTG_FreeIdle_To_Goblin", TEMP_RIG_PKG, free_idle_rig, gob_rig)

        eal.make_directory(OUT_PKG)
        for src_pkg, out_name, want_rm in JOHN_CLIPS:
            if out_name in AMBIENT_CLIP_NAMES:
                clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, john_skm, gob_skm, gob_skel, rtg_john)
        for src_pkg, out_name, want_rm in MONSTER_CLIPS:
            if out_name in AMBIENT_CLIP_NAMES:
                clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, monster_skm, gob_skm, gob_skel, rtg_monster)
        for src_pkg, out_name, want_rm in FREE_IDLE_CLIPS:
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, free_idle_skm, gob_skm, gob_skel, rtg_free_idle)

        _bake_combat_hand_grip(clips, gob_skm)
        report = _measure_and_audit(clips, gob_skm)
        for cname, info in report.items():
            unreal.log(f"[GOBLIN_AMBIENT_AUDIT] {cname:28s} dur={info['duration_s']:.2f}s min_z={info['pose_min_z_cm']} hunch={info['hunch_cm']}")
        if eal.does_directory_exist(TEMP_RIG_PKG):
            eal.delete_directory(TEMP_RIG_PKG)
        unreal.log(f"GOBLIN_AMBIENT_RETARGET_OK clips={len(clips)}")
        return
    elif post_only:
        all_names = [out_name for _, out_name, _ in (JOHN_CLIPS + MONSTER_CLIPS + FREE_IDLE_CLIPS + SOER_CLIPS + KNIGHT_CLIPS)]
        all_names += [out_name for _, _, out_name, _ in MOTIFECT_CLIPS]
        for out_name in all_names:
            seq = unreal.load_asset(f"{OUT_PKG}/{out_name}.{out_name}")
            if not isinstance(seq, unreal.AnimSequence):
                raise RuntimeError(f"POST_ONLY missing retargeted clip: {OUT_PKG}/{out_name}")
            clips[out_name] = seq
    else:
        john_skm = unreal.load_asset(JOHN_MESH)
        monster_skm = unreal.load_asset(MONSTER_MESH)
        free_idle_skm = unreal.load_asset(FREE_IDLE_MESH)
        soer_skm = unreal.load_asset(SOER_MESH)
        knight_skm = unreal.load_asset(KNIGHT_MESH)
        if not john_skm or not monster_skm or not free_idle_skm or not soer_skm or not knight_skm:
            raise RuntimeError(f"Missing source mesh(es): john={john_skm} monster={monster_skm} free_idle={free_idle_skm} soer={soer_skm} knight={knight_skm}")

        gob_rig = _ensure_auto_ikrig("IK_Goblin_Floor1", TEMP_RIG_PKG, gob_skm)
        john_rig = _ensure_auto_ikrig("IK_John_Src", TEMP_RIG_PKG, john_skm)
        monster_rig = _ensure_auto_ikrig("IK_MonsterAnims_Src", TEMP_RIG_PKG, monster_skm)
        free_idle_rig = _ensure_auto_ikrig("IK_FreeIdle_Src", TEMP_RIG_PKG, free_idle_skm)
        soer_rig = _ensure_auto_ikrig("IK_SoerSword_Src", TEMP_RIG_PKG, soer_skm)
        knight_rig = _ensure_auto_ikrig("IK_Knight_Src", TEMP_RIG_PKG, knight_skm)

        rtg_john = _ensure_retargeter("RTG_John_To_Goblin", TEMP_RIG_PKG, john_rig, gob_rig)
        rtg_monster = _ensure_retargeter("RTG_Monster_To_Goblin", TEMP_RIG_PKG, monster_rig, gob_rig)
        rtg_free_idle = _ensure_retargeter("RTG_FreeIdle_To_Goblin", TEMP_RIG_PKG, free_idle_rig, gob_rig)
        rtg_soer = _ensure_retargeter("RTG_Soer_To_Goblin", TEMP_RIG_PKG, soer_rig, gob_rig)
        rtg_knight = _ensure_retargeter("RTG_Knight_To_Goblin", TEMP_RIG_PKG, knight_rig, gob_rig)

        eal.make_directory(OUT_PKG)
        for src_pkg, out_name, want_rm in JOHN_CLIPS:
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, john_skm, gob_skm, gob_skel, rtg_john)
        for src_pkg, out_name, want_rm in MONSTER_CLIPS:
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, monster_skm, gob_skm, gob_skel, rtg_monster)
        for src_pkg, out_name, want_rm in FREE_IDLE_CLIPS:
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, free_idle_skm, gob_skm, gob_skel, rtg_free_idle)
        for src_pkg, out_name, want_rm in SOER_CLIPS:
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, soer_skm, gob_skm, gob_skel, rtg_soer)
        for src_pkg, out_name, want_rm in KNIGHT_CLIPS:
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, knight_skm, gob_skm, gob_skel, rtg_knight)
        for idx, (m_mesh_path, src_pkg, out_name, want_rm) in enumerate(MOTIFECT_CLIPS):
            m_skm = unreal.load_asset(m_mesh_path)
            if not m_skm:
                raise RuntimeError(f"Missing Motifect source mesh: {m_mesh_path}")
            m_rig = _ensure_auto_ikrig(f"IK_Motifect_{idx}_Src", TEMP_RIG_PKG, m_skm)
            rtg_m = _ensure_retargeter(f"RTG_Motifect_{idx}_To_Goblin", TEMP_RIG_PKG, m_rig, gob_rig)
            clips[out_name] = _retarget_one(src_pkg, out_name, want_rm, m_skm, gob_skm, gob_skel, rtg_m)

    # Trim multi-move / long-lead-in vault takes to their crisp strike windows so ComputeSyncedPlayRate stays well within 0.25x..3.0x!
    if float(clips["A_Goblin_ShivStab"].get_play_length()) > 2.2:
        if not unreal.AshenEnemyAnimBuilder.trim_anim_sequence_window(clips["A_Goblin_ShivStab"], 4.95, 6.45):
            raise RuntimeError("Failed trimming A_Goblin_ShivStab strike window")
    if float(clips["A_Goblin_BeastPounce"].get_play_length()) > 2.4:
        if not unreal.AshenEnemyAnimBuilder.trim_anim_sequence_window(clips["A_Goblin_BeastPounce"], 1.35, 3.15):
            raise RuntimeError("Failed trimming A_Goblin_BeastPounce strike window")
    if float(clips["A_Goblin_LegCrawl"].get_play_length()) > 4.0:
        if not unreal.AshenEnemyAnimBuilder.trim_anim_sequence_window(clips["A_Goblin_LegCrawl"], 0.50, 3.50):
            raise RuntimeError("Failed trimming A_Goblin_LegCrawl loop window")
        if not unreal.AshenEnemyAnimBuilder.offset_bone_track_z(clips["A_Goblin_LegCrawl"], "pelvis", -40.0):
            raise RuntimeError("Failed grounding A_Goblin_LegCrawl pelvis Z")
    _postprocess_shaman_clips(clips, gob_skm)

    # Bake clenched cleaver fist + feral claw fingers onto all combat/loco clips
    _bake_combat_hand_grip(clips, gob_skm)

    # Stabilize A_Goblin_Idle neck_01/head so goblins stay eyes-locked forward in combat instead of looking around
    if "A_Goblin_Idle" in clips:
        _stabilize_idle_head_gaze(clips["A_Goblin_Idle"], gob_skm)

    # Animate `jaw` bone open on Shout, heavy attacks, and stagger/hit clips (stays closed fierce scowl on idle/loco!)
    for cname, (f0, f1, peak_deg) in JAW_PROFILES.items():
        if cname in clips:
            _bake_jaw_opening(clips[cname], gob_skm, f0, f1, peak_deg)

    # Bake smooth Windup-only lunges/leaps onto Thrust, ShivStab, DashAttack, LeapAttack & BeastPounce!
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_Goblin_Thrust"], 0.08, 0.56, 95.0):
        raise RuntimeError("Failed baking Windup root-motion lunge onto A_Goblin_Thrust")
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_Goblin_ShivStab"], 0.08, 0.54, 85.0):
        raise RuntimeError("Failed baking Windup root-motion lunge onto A_Goblin_ShivStab")
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_Goblin_DashAttack"], 0.08, 0.58, 160.0):
        raise RuntimeError("Failed baking Windup root-motion leap onto A_Goblin_DashAttack")
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_Goblin_LeapAttack"], 0.08, 0.58, 165.0):
        raise RuntimeError("Failed baking Windup root-motion leap onto A_Goblin_LeapAttack")
    if not unreal.AshenEnemyAnimBuilder.bake_windup_root_motion_lunge(clips["A_Goblin_BeastPounce"], 0.08, 0.58, 175.0):
        raise RuntimeError("Failed baking Windup root-motion leap onto A_Goblin_BeastPounce")

    report = _measure_and_audit(clips, gob_skm)
    _write_timings_json(report)

    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    # Clean up temporary retarget rig assets inside staged vendor folder
    if eal.does_directory_exist(TEMP_RIG_PKG):
        eal.delete_directory(TEMP_RIG_PKG)

    # Build Goblin BlendSpace, Montages, ABP_Ashen_Goblin, VisualProfile & Archetype!
    if not unreal.AshenEnemyAnimBuilder.build_goblin_anim_foundation():
        raise RuntimeError("BuildGoblinAnimFoundation FAILED")
    if not unreal.AshenEnemyAIBuilder.build_enemy_archetypes():
        raise RuntimeError("BuildEnemyArchetypes FAILED")

    unreal.log(f"GOBLIN_RETARGET_AND_BUILD_ALL_OK clips={len(clips)}")


if __name__ == "__main__":
    main()
