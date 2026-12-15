"""Shared UE 5.9 animation pose-layer helpers (finger-grip baking, etc.).

Public module extracted from tools/ue5_retarget_goblin_anims.py so both the retargeter and
tools/ue5_import_goblin_skitter_loco.py share one canonical implementation without private cross-imports.
"""
from __future__ import annotations

from typing import Iterable

import unreal

GOBLIN_FINGER_BONES = [
    f"{fname}_{idx:02d}_{side}"
    for side in ("r", "l")
    for fname in ("thumb", "index", "middle", "ring", "pinky")
    for idx in (1, 2, 3)
]

DEFAULT_GOBLIN_HANDPOSE_ASSET = "/Game/Art/Animations/Goblin/A_Goblin_HandPose_Combat.A_Goblin_HandPose_Combat"


def bake_combat_hand_grip(
    clips: dict,
    skm,
    *,
    handpose_asset_path: str = DEFAULT_GOBLIN_HANDPOSE_ASSET,
    finger_bones: Iterable[str] = GOBLIN_FINGER_BONES,
    skip_clips: Iterable[str] = ("A_Goblin_Flee", "A_Goblin_LegCrawl"),
) -> None:
    """Copy clenched right-hand weapon grip + left-hand feral claw from `handpose_asset_path` onto clips."""
    handpose = unreal.load_asset(handpose_asset_path)
    if not isinstance(handpose, unreal.AnimSequence):
        raise RuntimeError(f"Missing hand-pose AnimSequence for finger grip bake: {handpose_asset_path}")

    bone_list = list(finger_bones)
    skip_set = set(skip_clips)

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor,
        unreal.Vector(0.0, 0.0, 0.0),
        unreal.Rotator(0.0, 0.0, 0.0),
    )
    finger_rel = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, handpose, 0.0)
        for bn in bone_list:
            parent_bn = comp.get_parent_bone(bn)
            t_b = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            t_p = comp.get_socket_transform(parent_bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            finger_rel[bn] = unreal.MathLibrary.make_relative_transform(t_b, t_p)
    finally:
        actor_sub.destroy_actor(actor)

    baked = 0
    for cname, seq in clips.items():
        if cname in skip_set:
            continue
        n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
        if n_keys < 2:
            continue
        ctrl = seq.controller
        ctrl.open_bracket("BakeCombatHandGrip")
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
        unreal.EditorAssetLibrary.save_loaded_asset(seq, only_if_is_dirty=False)
        baked += 1
    unreal.log(f"[GOBLIN_GRIP] Baked clenched cleaver fist + feral claw ({len(bone_list)} finger bones) onto {baked} clips")
