"""Retarget curated Exouch 1P Sword clips onto SK_Ashen_MetaHuman for Split-Rig Arms1P.

Expects temporary staged Exouch source assets under Content/SwordAnimationPack/
(staged from $env:ASHEN_FAB_VAULT before launch and deleted right after exit so zero
vendor mannequin/demo assets remain in Content/).

Outputs clean SK_Ashen_MetaHuman AnimSequences under:
  /Game/Art/Animations/JohnAshenSpire/FirstPerson/A_John_1P_Exouch_*

Fail-closed checks:
  - Every requested source clip loads and retargets cleanly onto SK_Ashen_MetaHuman.
  - retarget_source_asset = MHC_JohnAshenSpire_Body (prevents +30cm MetaHuman height drift).
  - force_root_lock = True, enable_root_motion = False.
  - Logs camera-space hand_r/hand_l/blade_up metrics at (-17, 0, -178) for framing verification.
"""
from __future__ import annotations

import json
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

JOHN_BODY_PATH = "/Game/MetaHumans/JohnAshenSpire/MHC_JohnAshenSpire_Body.MHC_JohnAshenSpire_Body"
JOHN_SKEL_PATH = "/Game/MetaHumans/Common/SK_Ashen_MetaHuman.SK_Ashen_MetaHuman"
JOHN_IKRIG_PATH = "/Game/MetaHumans/Common/Rigs/IK_Ashen_MetaHuman.IK_Ashen_MetaHuman"

SRC_ROOT = "/Game/" + "SwordAnimationPack"  # temporary staging folder deleted after retarget
EXOUCH_MANNY_MESH = f"{SRC_ROOT}/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"
EXOUCH_ARMS_MESH = f"{SRC_ROOT}/Characters/FirstPersonArms/Character/Mesh/SK_Mannequin_Arms.SK_Mannequin_Arms"

TEMP_RIG_PKG = f"{SRC_ROOT}/_TempRigs"
OUT_PKG = "/Game/Art/Animations/JohnAshenSpire/FirstPerson"
REPORT_PATH = repo_path("Saved", "QA", "Exouch1P", "exouch_retarget_report.json")

ARMS_OFFSET_CM = (-17.0, 0.0, -178.0)

# (source_asset_pkg, output_name)
UE5_CLIPS = [
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Swings/Right/Swing_RightTop_Full",    "A_John_1P_Exouch_L1_SlashRL"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Swings/Left/Swing_LeftTop_Full",       "A_John_1P_Exouch_L2_SlashLR"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Swings/Right/Swing_RightMid_Full",     "A_John_1P_Exouch_L3_SweepRL"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Swings/Right/Swing_RightBottom_Full",  "A_John_1P_Exouch_H1_HeavySweepRL"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Stabs/Stab_Right_Full",                "A_John_1P_Exouch_H2_HeavyStab"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Swings/Left/Swing_LeftMid_Full",       "A_John_1P_Exouch_H3_HeavySweepLR"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Stabs/Stab_Left_Full",                 "A_John_1P_Exouch_PushAttack_Stab"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Defence/Defend_Mid_Start",             "A_John_1P_Exouch_BlockStart"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Defence/Defend_Mid_Loop",              "A_John_1P_Exouch_BlockLoop"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Defence/Defend_Mid_Hit_V1",            "A_John_1P_Exouch_BlockHit_01"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Defence/Defend_Mid_Hit_V2",            "A_John_1P_Exouch_BlockHit_02"),
    (f"{SRC_ROOT}/Animations/UE5_MannequinRetartged/Defence/Defend_Top_Start",             "A_John_1P_Exouch_ParrySnap"),
]

UE4_IDLE_SRC = f"{SRC_ROOT}/Animations/UE4_Mannequin/Sword_Idle"
UE4_IDLE_OUT = "A_John_1P_Exouch_GuardIdle"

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
    print(f"[EXOUCH_IKRIG] {name}: auto={ok} root={ctrl.get_retarget_root()} chains={chains}")
    return rig


def _build_arms_only_ikrig(name: str, pkg_dir: str, skm) -> unreal.IKRigDefinition:
    pkg = f"{pkg_dir}/{name}"
    if eal.does_asset_exist(pkg):
        eal.delete_asset(pkg)
    eal.make_directory(pkg_dir)
    rig = at.create_asset(name, pkg_dir, unreal.IKRigDefinition, unreal.IKRigDefinitionFactory())
    ctrl = unreal.IKRigController.get_controller(rig)
    ctrl.set_skeletal_mesh(skm)
    ok = ctrl.apply_auto_generated_retarget_definition()
    chains = [str(c.chain_name) for c in ctrl.get_retarget_chains()]
    # If auto-def missed arms chains on the arms-only mesh, add explicit clavicle/arm/finger chains
    if "RightArm" not in chains:
        try:
            ctrl.set_retarget_root("root")
        except Exception:
            pass
        for cname, start_b, end_b in [
            ("LeftClavicle",  "clavicle_l", "clavicle_l"),
            ("LeftArm",       "upperarm_l", "hand_l"),
            ("RightClavicle", "clavicle_r", "clavicle_r"),
            ("RightArm",      "upperarm_r", "hand_r"),
        ]:
            try:
                ctrl.add_retarget_chain(cname, start_b, end_b, "")
            except Exception as ex:
                print(f"[EXOUCH_ARMS_WARN] chain {cname}: {ex}")
        chains = [str(c.chain_name) for c in ctrl.get_retarget_chains()]
    print(f"[EXOUCH_ARMS_IKRIG] {name}: auto={ok} root={ctrl.get_retarget_root()} chains={chains}")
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
    print(f"[EXOUCH_RTG] {name}: ops={ctrl.get_num_retarget_ops()}")
    return rtg


def _retarget_one(src_pkg: str, out_name: str, src_skm, john_skm, john_skel, rtg):
    ad = eal.find_asset_data(src_pkg)
    if not ad or not ad.is_valid():
        raise RuntimeError(f"Missing staged Exouch source clip: {src_pkg}")
    src_anim = ad.get_asset()
    if not isinstance(src_anim, unreal.AnimSequence):
        raise RuntimeError(f"Source asset is not AnimSequence: {src_pkg}")

    out_pkg = f"{OUT_PKG}/{out_name}"
    if eal.does_asset_exist(out_pkg):
        eal.delete_asset(out_pkg)

    # Retarget into a clean temp subfolder first, then rename to exact canonical name
    stage_dir = f"{OUT_PKG}/_RetargetTmp"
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

    # Critical for 6'4" MetaHuman 1P parity: set retarget_source_asset + lock root
    seq.set_editor_property("retarget_source_asset", john_skm)
    seq.set_editor_property("force_root_lock", True)
    seq.set_editor_property("enable_root_motion", False)
    eal.save_loaded_asset(seq, only_if_is_dirty=False)
    return seq


def _audit_clips(clips: dict, john_skm) -> dict:
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    ox, oy, oz = ARMS_OFFSET_CM
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor,
        unreal.Vector(ox, oy, oz),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    if not actor:
        raise RuntimeError("Failed to spawn audit SkeletalMeshActor")
    builder = unreal.AshenPillar2AssetBuilder
    audit = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(john_skm)
        comp.set_world_location_and_rotation(
            unreal.Vector(ox, oy, oz),
            unreal.Rotator(0.0, 0.0, -90.0),
            False,
            True,
        )
        for name, seq in clips.items():
            dur = float(seq.get_play_length())
            samples = {}
            for label, frac in [("t0", 0.0), ("t25", 0.25), ("t50", 0.50), ("t75", 0.75), ("t100", 1.0)]:
                builder.pose_skeletal_mesh_at_time(comp, seq, dur * frac)
                wr = comp.get_socket_transform("weapon_r_socket", unreal.RelativeTransformSpace.RTS_WORLD)
                hl = comp.get_socket_transform("hand_l", unreal.RelativeTransformSpace.RTS_WORLD)
                bu = wr.rotation.get_axis_z()
                samples[label] = {
                    "hand_r": [round(float(wr.translation.x), 1), round(float(wr.translation.y), 1), round(float(wr.translation.z), 1)],
                    "hand_l": [round(float(hl.translation.x), 1), round(float(hl.translation.y), 1), round(float(hl.translation.z), 1)],
                    "blade_up": [round(float(bu.x), 2), round(float(bu.y), 2), round(float(bu.z), 2)],
                }
            audit[name] = {"duration_s": round(dur, 4), "samples": samples}
            s0 = samples["t0"]["hand_r"]
            s5 = samples["t50"]["hand_r"]
            print(f"[EXOUCH_AUDIT] {name:34s} len={dur:.3f}s t0_handR={s0} t50_handR={s5} t50_bladeUp={samples['t50']['blade_up']}")
    finally:
        actor_sub.destroy_actor(actor)
    return audit


def main() -> None:
    john_skm = unreal.load_asset(JOHN_BODY_PATH)
    john_skel = unreal.load_asset(JOHN_SKEL_PATH)
    john_rig = unreal.load_asset(JOHN_IKRIG_PATH)
    manny_skm = unreal.load_asset(EXOUCH_MANNY_MESH)
    if not john_skm or not john_skel or not john_rig:
        raise RuntimeError("Missing John MetaHuman mesh/skeleton/IKRig")
    if not manny_skm:
        raise RuntimeError(f"Missing staged Exouch Manny mesh: {EXOUCH_MANNY_MESH}")

    manny_rig = _ensure_auto_ikrig("IK_Exouch_Manny", TEMP_RIG_PKG, manny_skm)
    rtg_manny = _ensure_retargeter("RTG_ExouchManny_To_John", TEMP_RIG_PKG, manny_rig, john_rig)

    eal.make_directory(OUT_PKG)
    clips = {}
    for src_pkg, out_name in UE5_CLIPS:
        clips[out_name] = _retarget_one(src_pkg, out_name, manny_skm, john_skm, john_skel, rtg_manny)

    # Also attempt UE4 arms-only Sword_Idle retarget
    idle_error = None
    arms_skm = unreal.load_asset(EXOUCH_ARMS_MESH)
    if arms_skm and eal.does_asset_exist(UE4_IDLE_SRC):
        try:
            arms_rig = _build_arms_only_ikrig("IK_Exouch_Arms", TEMP_RIG_PKG, arms_skm)
            rtg_arms = _ensure_retargeter("RTG_ExouchArms_To_John", TEMP_RIG_PKG, arms_rig, john_rig)
            clips[UE4_IDLE_OUT] = _retarget_one(UE4_IDLE_SRC, UE4_IDLE_OUT, arms_skm, john_skm, john_skel, rtg_arms)
        except Exception as ex:
            idle_error = str(ex)
            print(f"[EXOUCH_IDLE_WARN] UE4 arms Sword_Idle retarget failed: {ex}")

    audit = _audit_clips(clips, john_skm)
    REPORT_PATH.parent.mkdir(parents=True, exist_ok=True)
    REPORT_PATH.write_text(json.dumps({"clips": audit, "idle_error": idle_error}, indent=2) + "\n", encoding="utf-8")
    print(f"EXOUCH_RETARGET_OK count={len(clips)} report={REPORT_PATH}")


if __name__ == "__main__":
    main()
