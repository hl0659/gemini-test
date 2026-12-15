"""Import authored Goblin Idle, 8-dir Skitter Walk, and 8-dir Bounding Run FBX clips into UE 5.9
and sample every imported AnimSequence at 60 FPS for fail-closed anim_slop_metrics verification.

Run headless via UnrealEditor-Cmd (-NullRHI -Unattended -NoSplash -NoSound):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_import_goblin_skitter_loco.py -Unattended -NoSplash -NullRHI -NoSound
"""
from __future__ import annotations

import json
import math
import os
import shutil
import sys
from pathlib import Path

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path  # noqa: E402

GOBLIN_MESH = "/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1"
GOBLIN_ANIM_DIR = "/Game/Art/Animations/Goblin"
FBX_DIR = repo_path("Saved", "QA", "GoblinLoco", "fbx")
SAMPLE_DIR = repo_path("Saved", "QA", "GoblinLoco", "candidate_samples")

CLIP_SPECS = [
    ("A_Goblin_Idle", "idle", True, 120),
    ("A_Goblin_Walk_F", "walk", True, 28),
    ("A_Goblin_Walk_FL", "walk", True, 28),
    ("A_Goblin_Walk_FR", "walk", True, 28),
    ("A_Goblin_Walk_L", "walk", True, 28),
    ("A_Goblin_Walk_R", "walk", True, 28),
    ("A_Goblin_Walk_B", "walk", True, 28),
    ("A_Goblin_Walk_BL", "walk", True, 28),
    ("A_Goblin_Walk_BR", "walk", True, 28),
    ("A_Goblin_Run_F", "run", True, 26),
    ("A_Goblin_Run_FL", "run", True, 26),
    ("A_Goblin_Run_FR", "run", True, 26),
    ("A_Goblin_Run_L", "run", True, 26),
    ("A_Goblin_Run_R", "run", True, 26),
    ("A_Goblin_Run_B", "run", True, 26),
    ("A_Goblin_Run_BL", "run", True, 26),
    ("A_Goblin_Run_BR", "run", True, 26),
]


def _r(v: float, nd: int = 4) -> float:
    return round(float(v), nd)


def _vec(v) -> list:
    return [_r(v.x), _r(v.y), _r(v.z)]


def _quat(q) -> list:
    return [_r(q.x, 6), _r(q.y, 6), _r(q.z, 6), _r(q.w, 6)]


def _import_anim_fbx(fbx_path: Path, asset_name: str, intervals: int, skm, skel):
    if not fbx_path.is_file():
        raise RuntimeError(f"Missing authored Goblin FBX: {fbx_path}")

    eal = unreal.EditorAssetLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()
    eal.make_directory(GOBLIN_ANIM_DIR)

    opts = unreal.FbxImportUI()
    opts.import_mesh = False
    opts.import_as_skeletal = True
    opts.import_animations = True
    opts.import_materials = False
    opts.import_textures = False
    opts.skeleton = skel
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    opts.anim_sequence_import_data.set_editor_property(
        "animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_SET_RANGE
    )
    opts.anim_sequence_import_data.set_editor_property(
        "frame_import_range", unreal.Int32Interval(min=0, max=intervals)
    )
    opts.anim_sequence_import_data.set_editor_property("use_default_sample_rate", False)
    opts.anim_sequence_import_data.set_editor_property("custom_sample_rate", 60)
    opts.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    opts.anim_sequence_import_data.set_editor_property("remove_redundant_keys", False)
    opts.anim_sequence_import_data.set_editor_property("convert_scene", True)

    task = unreal.AssetImportTask()
    task.filename = str(fbx_path)
    task.destination_path = GOBLIN_ANIM_DIR
    task.destination_name = asset_name
    task.replace_existing = True
    task.automated = True
    task.save = True
    task.options = opts
    at.import_asset_tasks([task])

    pkg = f"{GOBLIN_ANIM_DIR}/{asset_name}"
    seq = eal.load_asset(pkg)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Failed importing AnimSequence: {pkg}")
    if seq.get_skeleton() != skel:
        raise RuntimeError(f"Skeleton mismatch on {pkg}: {seq.get_skeleton()} != {skel}")

    seq.set_editor_property("retarget_source_asset", skm)
    seq.set_editor_property("enable_root_motion", False)
    seq.set_editor_property("force_root_lock", True)
    if not eal.save_loaded_asset(seq, only_if_is_dirty=False):
        raise RuntimeError(f"Failed saving AnimSequence: {pkg}")
    unreal.log(f"[GOBLIN_LOCO_IMPORT] {asset_name:18s} len={seq.get_play_length():.4f}s")
    return seq


def _sample_all(skm, clips: dict) -> None:
    if SAMPLE_DIR.exists():
        shutil.rmtree(SAMPLE_DIR)
    SAMPLE_DIR.mkdir(parents=True, exist_ok=True)

    b = skm.get_imported_bounds()
    lowest_z = float(b.origin.z) - float(b.box_extent.z)
    fps = 60

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0)
    )
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        n = int(comp.get_num_bones())
        names = [str(comp.get_bone_name(i)) for i in range(n)]
        index = {bn: i for i, bn in enumerate(names)}
        parents = []
        for bn in names:
            p = str(comp.get_parent_bone(bn))
            parents.append(index.get(p, -1) if p not in ("None", "") else -1)
        ref_local = [comp.get_ref_pose_transform(i) for i in range(n)]
        skel_info = {
            "bones": names,
            "parents": parents,
            "ref_local_pos": [_vec(t.translation) for t in ref_local],
            "ref_local_quat": [_quat(t.rotation) for t in ref_local],
        }

        manifest = {
            "set": "goblin_loco_candidate",
            "source": "clips",
            "mesh": GOBLIN_MESH,
            "fps": fps,
            "ref_pose_floor": {"lowest_z_cm": _r(lowest_z), "source": "SkeletalMesh.get_imported_bounds() min Z"},
            "expected": [c[0] for c in CLIP_SPECS],
            "sampled": [],
            "errors": [],
        }

        builder = unreal.AshenPillar2AssetBuilder
        for name, kind, loop, _ in CLIP_SPECS:
            seq = clips[name]
            play_len = float(seq.get_play_length())
            nf = int(math.ceil(play_len * fps - 1e-6)) + 1
            frames_pos, frames_quat, times = [], [], []
            for fi in range(nf):
                t = min(fi / fps, play_len)
                builder.pose_skeletal_mesh_at_time(comp, seq, t)
                p, q = [], []
                for bn in names:
                    xf = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
                    p.append(_vec(xf.translation))
                    q.append(_quat(xf.rotation))
                frames_pos.append(p)
                frames_quat.append(q)
                times.append(_r(t, 5))
            doc = {
                "schema": 1,
                "set": "goblin_loco_candidate",
                "name": name,
                "clip": f"{GOBLIN_ANIM_DIR}/{name}",
                "mesh": GOBLIN_MESH,
                "fps": fps,
                "kind": kind,
                "loop": loop,
                "frame_count": nf,
                "play_length_s": _r(play_len, 5),
                "anim_time_s": times,
                "pos": frames_pos,
                "quat": frames_quat,
                "root_motion_enabled": bool(seq.get_editor_property("enable_root_motion")),
                "tags": {"cut_frames": [], "hitstop_frames": []},
                **skel_info,
            }
            (SAMPLE_DIR / f"{name}.json").write_text(json.dumps(doc, separators=(",", ":")), encoding="utf-8")
            manifest["sampled"].append({"name": name, "file": f"{name}.json", "frames": nf})

        (SAMPLE_DIR / "manifest.json").write_text(json.dumps(manifest, indent=2), encoding="utf-8")
        unreal.log(f"GOBLIN_LOCO_IMPORT_AND_SAMPLE_OK clips={len(manifest['sampled'])}/{len(CLIP_SPECS)}")
    finally:
        actor_sub.destroy_actor(actor)


FINGER_BONES = [
    f"{fname}_{idx:02d}_{side}"
    for side in ("r", "l")
    for fname in ("thumb", "index", "middle", "ring", "pinky")
    for idx in (1, 2, 3)
]


def _bake_combat_hand_grip(clips: dict, skm) -> None:
    """Copy canonical clenched right-hand cleaver fist + left feral claw from A_Goblin_HandPose_Combat
    onto every imported clip so fingers stay tightly wrapped around the cleaver grip in UE5."""
    eal = unreal.EditorAssetLibrary
    handpose = eal.load_asset(f"{GOBLIN_ANIM_DIR}/A_Goblin_HandPose_Combat")
    if not isinstance(handpose, unreal.AnimSequence):
        raise RuntimeError(f"Missing {GOBLIN_ANIM_DIR}/A_Goblin_HandPose_Combat for finger grip bake")

    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0), unreal.Rotator(0, 0, 0)
    )
    finger_rel = {}
    try:
        comp = actor.skeletal_mesh_component
        comp.set_skeletal_mesh_asset(skm)
        unreal.AshenPillar2AssetBuilder.pose_skeletal_mesh_at_time(comp, handpose, 0.0)
        for bn in FINGER_BONES:
            parent_bn = comp.get_parent_bone(bn)
            tb = comp.get_socket_transform(bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            tp = comp.get_socket_transform(parent_bn, unreal.RelativeTransformSpace.RTS_COMPONENT)
            finger_rel[bn] = unreal.MathLibrary.make_relative_transform(tb, tp)
    finally:
        actor_sub.destroy_actor(actor)

    for cname, seq in clips.items():
        n_keys = int(unreal.AnimationLibrary.get_num_frames(seq))
        if n_keys < 2:
            continue
        ctrl = seq.controller
        ctrl.open_bracket("BakeGoblinSkitterHandGrip")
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
        if not eal.save_loaded_asset(seq, only_if_is_dirty=False):
            raise RuntimeError(f"Failed saving hand-grip-baked clip: {cname}")
    unreal.log(f"[GOBLIN_LOCO_GRIP] Baked canonical 30-finger cleaver fist + claw onto {len(clips)} clips")


def main() -> None:
    skm = unreal.EditorAssetLibrary.load_asset(GOBLIN_MESH)
    if not isinstance(skm, unreal.SkeletalMesh) or not skm.skeleton:
        raise RuntimeError(f"Missing Goblin SkeletalMesh/Skeleton: {GOBLIN_MESH}")
    skel = skm.skeleton

    clips = {}
    for name, _, _, intervals in CLIP_SPECS:
        clips[name] = _import_anim_fbx(FBX_DIR / f"{name}.fbx", name, intervals, skm, skel)
    _bake_combat_hand_grip(clips, skm)
    _sample_all(skm, clips)


if __name__ == "__main__":
    main()
