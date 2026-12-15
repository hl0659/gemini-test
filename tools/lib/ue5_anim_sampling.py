"""Shared UE 5.9 animation clip sampling helpers for anim-slop grading and candidate importers.

Public module extracted from tools/ue5_sample_anim_clips.py so tools/ue5_sample_anim_clips.py and
tools/ue5_import_goblin_skitter_loco.py share one canonical sampler without private cross-imports.
"""
from __future__ import annotations

import json
import math
from pathlib import Path

import unreal


def round_finite(v: float, nd: int = 4) -> float:
    f = float(v)
    if not math.isfinite(f):
        raise RuntimeError(f"Non-finite sample value {v}")
    return round(f, nd)


def vec_to_list(v) -> list[float]:
    return [round_finite(v.x), round_finite(v.y), round_finite(v.z)]


def quat_to_list(q) -> list[float]:
    return [round_finite(q.x, 6), round_finite(q.y, 6), round_finite(q.z, 6), round_finite(q.w, 6)]


def skeleton_info(comp) -> dict:
    n = int(comp.get_num_bones())
    if n <= 0:
        raise RuntimeError("Mesh has zero bones")
    names = [str(comp.get_bone_name(i)) for i in range(n)]
    index = {b: i for i, b in enumerate(names)}
    parents = []
    for b in names:
        p = str(comp.get_parent_bone(b))
        parents.append(index.get(p, -1) if p not in ("None", "") else -1)
    ref_local = [comp.get_ref_pose_transform(i) for i in range(n)]
    return {
        "bones": names,
        "parents": parents,
        "ref_local_pos": [vec_to_list(t.translation) for t in ref_local],
        "ref_local_quat": [quat_to_list(t.rotation) for t in ref_local],
    }


def sample_pose(comp, names: list[str]) -> tuple[list, list]:
    pos, quat = [], []
    for b in names:
        t = comp.get_socket_transform(b, unreal.RelativeTransformSpace.RTS_COMPONENT)
        pos.append(vec_to_list(t.translation))
        quat.append(quat_to_list(t.rotation))
    return pos, quat


def spawn_skeletal_mesh(mesh, loc, yaw: float):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(
        unreal.SkeletalMeshActor,
        loc,
        unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0),
    )
    if actor is None:
        raise RuntimeError("Failed to spawn transient SkeletalMeshActor")
    comp = actor.skeletal_mesh_component
    comp.set_skeletal_mesh_asset(mesh)
    comp.set_world_location_and_rotation(loc, unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False, True)
    return actor_sub, actor, comp


def weapon_pose(comp, weapon: dict) -> tuple[list, list]:
    """Held weapon grip (socket origin) and head point in component space; weapon = {socket, head_local_cm}."""
    t = comp.get_socket_transform(weapon["socket"], unreal.RelativeTransformSpace.RTS_COMPONENT)
    head = t.transform_location(unreal.Vector(*weapon["head_local_cm"]))
    return vec_to_list(t.translation), vec_to_list(head)


def sample_plain_clip(comp, skel: dict, seq, fps: int, weapon: dict | None = None) -> dict:
    play_len = float(seq.get_play_length())
    if play_len <= 1e-4:
        raise RuntimeError(f"Invalid play length {play_len}")
    n = int(math.ceil(play_len * fps - 1e-6)) + 1
    frames_pos, frames_quat, times = [], [], []
    grip, head = [], []
    builder = unreal.AshenPillar2AssetBuilder
    for i in range(n):
        t = min(i / fps, play_len)
        builder.pose_skeletal_mesh_at_time(comp, seq, t)
        p, q = sample_pose(comp, skel["bones"])
        frames_pos.append(p)
        frames_quat.append(q)
        times.append(round_finite(t, 5))
        if weapon:
            g, h = weapon_pose(comp, weapon)
            grip.append(g)
            head.append(h)
    out = {
        "play_length_s": round_finite(play_len, 5),
        "anim_time_s": times,
        "pos": frames_pos,
        "quat": frames_quat,
        "root_motion_enabled": bool(seq.get_editor_property("enable_root_motion")),
    }
    if weapon:
        out["weapon"] = {**weapon, "grip": grip, "head": head}
    return out


def write_sample_json(out_dir: Path, name: str, doc: dict) -> str:
    path = out_dir / f"{name}.json"
    path.write_text(json.dumps(doc, separators=(",", ":")), encoding="utf-8")
    return path.name
