"""Animation slop gate, phase A: headless per-frame clip sampler (UE side, read-only).

Samples every clip of one `anim_slop` set from Config/QA/visual_harness_presets.json at the baseline FPS from
Config/QA/anim_slop_thresholds.json and writes one JSON per clip plus manifest.json to
Saved/QA/AnimSlop/<set>/. The pure-Python grader (tools/anim_slop_metrics.py) reads those files.

Weight metrics (same grader) also need: the held weapon's grip + head track in component space (weapon mesh and
socket from the set's `visual_profile`, else `weapon_mesh` + `weapon_socket`; head = far end of the mesh bounds
along socket +Z), the reference-pose top Z (creature height), and the player's reference pose (the chest-to-head
band). Montage phase windows and blend-space ground speeds are read by the grader, not here.

Never saves an asset. Weapon combo sets reuse the 1P camera rig and phase-locked anim-time mirror from
tools/ue5_export_1p_swing_path.py (one source for the camera-space convention), sampled in game time.

Launched by `python tools/visual_harness.py --anim-slop --run-ue` (one harness). Environment:
  ASHEN_SLOP_SET      set name (required)
  ASHEN_SLOP_OUT_DIR  output folder for this set (required; wiped first)
"""
from __future__ import annotations

import json
import math
import os
import shutil
import sys
import traceback
from pathlib import Path

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path  # noqa: E402
import ue5_export_1p_swing_path as swing  # noqa: E402  (camera rig + phase mirror; main() is not run)
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "lib"))
import locomotion_measure  # noqa: E402  (clip list for sets with clips_from_locomotion)
from anim_clip_sets import resolve_clips  # noqa: E402  (same clip list as the grader)

PRESETS = repo_path("Config", "QA", "visual_harness_presets.json")
THRESHOLDS = repo_path("Config", "QA", "anim_slop_thresholds.json")


def _r(v: float, nd: int = 4) -> float:
    f = float(v)
    if not math.isfinite(f):
        raise RuntimeError(f"Non-finite sample value {v}")
    return round(f, nd)


def _vec(v) -> list:
    return [_r(v.x), _r(v.y), _r(v.z)]


def _quat(q) -> list:
    return [_r(q.x, 6), _r(q.y, 6), _r(q.z, 6), _r(q.w, 6)]


def _enum_name(e) -> str:
    raw = getattr(e, "name", None) or str(e).split(".")[-1].split(":")[0].strip("<> ")
    return "".join(p.capitalize() for p in str(raw).split("_"))


def _skeleton_info(comp) -> dict:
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
        "ref_local_pos": [_vec(t.translation) for t in ref_local],
        "ref_local_quat": [_quat(t.rotation) for t in ref_local],
    }


def _sample_pose(comp, names: list[str]) -> tuple[list, list]:
    pos, quat = [], []
    for b in names:
        t = comp.get_socket_transform(b, unreal.RelativeTransformSpace.RTS_COMPONENT)
        pos.append(_vec(t.translation))
        quat.append(_quat(t.rotation))
    return pos, quat


def _load_anim(path: str):
    seq = unreal.EditorAssetLibrary.load_asset(path)
    if not isinstance(seq, unreal.AnimSequence):
        raise RuntimeError(f"Missing or non-AnimSequence clip: {path}")
    return seq


def _spawn(mesh, loc, yaw):
    actor_sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, loc, unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
    if actor is None:
        raise RuntimeError("Failed to spawn transient SkeletalMeshActor")
    comp = actor.skeletal_mesh_component
    comp.set_skeletal_mesh_asset(mesh)
    comp.set_world_location_and_rotation(loc, unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw), False, True)
    return actor_sub, actor, comp


def _resolve_weapon(cfg: dict, comp):
    """Held weapon for weight metrics: (StaticMesh, socket, head point in socket space). None if the set has none."""
    vp_path, mesh, socket = cfg.get("visual_profile"), None, None
    if vp_path:
        vp = unreal.EditorAssetLibrary.load_asset(vp_path)
        if vp is None:
            raise RuntimeError(f"Missing visual profile {vp_path}")
        mesh = vp.get_editor_property("primary_weapon_mesh")
        socket = str(vp.get_editor_property("weapon_socket_name"))
        if mesh is not None and not isinstance(mesh, unreal.StaticMesh):
            mesh = unreal.load_asset(str(mesh))
    elif cfg.get("weapon_mesh"):
        mesh = unreal.EditorAssetLibrary.load_asset(cfg["weapon_mesh"])
        socket = cfg.get("weapon_socket", "")
    else:
        return None
    if not isinstance(mesh, unreal.StaticMesh):
        raise RuntimeError(f"Set weapon mesh missing or not a StaticMesh ({vp_path or cfg.get('weapon_mesh')})")
    if not socket or not comp.does_socket_exist(socket):
        raise RuntimeError(f"Weapon socket '{socket}' missing on {cfg['mesh']}")
    bb = mesh.get_bounding_box()
    ext = [float(bb.max.x - bb.min.x), float(bb.max.y - bb.min.y), float(bb.max.z - bb.min.z)]
    if ext[2] < max(ext[0], ext[1]):
        raise RuntimeError(f"Weapon {mesh.get_path_name()} long axis is not socket +Z (bounds extents {ext})")
    head = [(float(bb.min.x) + float(bb.max.x)) / 2.0, (float(bb.min.y) + float(bb.max.y)) / 2.0, float(bb.max.z)]
    return {"mesh": mesh.get_path_name(), "socket": socket, "head_local_cm": [_r(v) for v in head],
            "bounds_extent_cm": [_r(v) for v in ext]}


def _weapon_pose(comp, weapon: dict) -> tuple[list, list]:
    t = comp.get_socket_transform(weapon["socket"], unreal.RelativeTransformSpace.RTS_COMPONENT)
    head = t.transform_location(unreal.Vector(*weapon["head_local_cm"]))
    return _vec(t.translation), _vec(head)


def _player_reference(actor_sub, mesh_path: str) -> dict:
    """Reference pose of the player body (chest-to-head band and eye height for the weight metrics)."""
    mesh = unreal.EditorAssetLibrary.load_asset(mesh_path)
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(f"Missing player reference SkeletalMesh {mesh_path}")
    actor = actor_sub.spawn_actor_from_class(unreal.SkeletalMeshActor, unreal.Vector(0.0, 0.0, -5000.0),
                                             unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
    try:
        actor.skeletal_mesh_component.set_skeletal_mesh_asset(mesh)
        info = _skeleton_info(actor.skeletal_mesh_component)
    finally:
        actor_sub.destroy_actor(actor)
    b = mesh.get_imported_bounds()
    info.update({"mesh": mesh_path, "lowest_z_cm": _r(float(b.origin.z) - float(b.box_extent.z)),
                 "top_z_cm": _r(float(b.origin.z) + float(b.box_extent.z))})
    return info


def _sample_plain_clip(comp, skel, seq, fps: int, weapon=None) -> dict:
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
        p, q = _sample_pose(comp, skel["bones"])
        frames_pos.append(p)
        frames_quat.append(q)
        times.append(_r(t, 5))
        if weapon:
            g, h = _weapon_pose(comp, weapon)
            grip.append(g)
            head.append(h)
    out = {"play_length_s": _r(play_len, 5), "anim_time_s": times, "pos": frames_pos, "quat": frames_quat,
           "root_motion_enabled": bool(seq.get_editor_property("enable_root_motion"))}
    if weapon:
        out["weapon"] = {**weapon, "grip": grip, "head": head}
    return out


def _sample_combo_node(comp, skel, node, seq, fps: int, blade_len: float, socket: str) -> dict:
    w = float(node.get_editor_property("windup_time"))
    a = float(node.get_editor_property("active_time"))
    r = float(node.get_editor_property("recovery_time"))
    heavy = bool(node.get_editor_property("is_heavy_node"))
    hold = float(node.get_editor_property("heavy_apex_hold_seconds"))
    play_len = float(seq.get_play_length())
    total = w + a + r
    n = int(math.ceil(total * fps - 1e-6)) + 1
    builder = unreal.AshenPillar2AssetBuilder
    out = {"phase": [], "anim_time_s": [], "pos": [], "quat": [],
           "cam": {"hand": [], "blade_up": [], "blade_edge": [], "blade_flat": []}}
    for i in range(n):
        tg = min(i / fps, total)
        if tg < w:
            phase, alpha = "Windup", tg / max(w, 1e-6)
        elif tg < w + a:
            phase, alpha = "Active", (tg - w) / max(a, 1e-6)
        else:
            phase, alpha = "Recovery", (tg - w - a) / max(r, 1e-6)
        t = max(0.0, min(play_len, swing._phase_anim_time(phase, alpha, w, a, r, play_len, is_heavy=heavy, hold_sec=hold)))
        builder.pose_skeletal_mesh_at_time(comp, seq, t)
        p, q = _sample_pose(comp, skel["bones"])
        out["pos"].append(p)
        out["quat"].append(q)
        out["phase"].append(phase)
        out["anim_time_s"].append(_r(t, 5))
        st = comp.get_socket_transform(socket, unreal.RelativeTransformSpace.RTS_WORLD)
        out["cam"]["hand"].append(_vec(st.translation))
        out["cam"]["blade_up"].append(_vec(st.rotation.get_axis_z()))
        out["cam"]["blade_edge"].append(_vec(st.rotation.get_axis_x()))
        out["cam"]["blade_flat"].append(_vec(st.rotation.get_axis_y()))
    out.update({
        "play_length_s": _r(play_len, 5),
        "attack": {
            "node_id": str(node.get_editor_property("node_id")),
            "display_name": str(node.get_editor_property("display_name")),
            "vector": _enum_name(node.get_editor_property("swing_vector")),
            "is_heavy": heavy,
            "windup_s": _r(w), "active_s": _r(a), "recovery_s": _r(r), "heavy_apex_hold_s": _r(hold),
            "blade_length_cm": _r(blade_len),
            "socket": socket,
        },
    })
    return out


def _write(out_dir: Path, name: str, doc: dict) -> str:
    path = out_dir / f"{name}.json"
    path.write_text(json.dumps(doc, separators=(",", ":")), encoding="utf-8")
    return path.name


def main() -> None:
    set_name = os.environ.get("ASHEN_SLOP_SET", "")
    out_dir = Path(os.environ.get("ASHEN_SLOP_OUT_DIR", ""))
    if not set_name or not str(out_dir):
        raise RuntimeError("ASHEN_SLOP_SET and ASHEN_SLOP_OUT_DIR are required")
    presets = json.loads(PRESETS.read_text(encoding="utf-8"))
    fps = int(json.loads(THRESHOLDS.read_text(encoding="utf-8"))["baseline_fps"])
    cfg = presets["anim_slop"]["sets"].get(set_name)
    if cfg is None:
        raise RuntimeError(f"Unknown anim_slop set '{set_name}'")
    if out_dir.exists():
        shutil.rmtree(out_dir)
    out_dir.mkdir(parents=True)

    mesh = unreal.EditorAssetLibrary.load_asset(cfg["mesh"])
    if not isinstance(mesh, unreal.SkeletalMesh):
        raise RuntimeError(f"Missing SkeletalMesh {cfg['mesh']}")
    manifest = {"set": set_name, "source": cfg["source"], "mesh": cfg["mesh"], "fps": fps, "expected": [], "sampled": [], "errors": []}
    # Reference-pose lowest vertex = min Z of the mesh's imported bounds (built from ref-pose vertices at import).
    b = mesh.get_imported_bounds()
    manifest["ref_pose_floor"] = {"lowest_z_cm": _r(float(b.origin.z) - float(b.box_extent.z)),
                                  "top_z_cm": _r(float(b.origin.z) + float(b.box_extent.z)),
                                  "source": "SkeletalMesh.get_imported_bounds() min/max Z (reference-pose vertices)"}
    player_mesh = json.loads(THRESHOLDS.read_text(encoding="utf-8")).get("weight_metrics", {}).get("player_reference", {}).get("mesh")

    if cfg["source"] == "weapon_combo":
        weapon = unreal.EditorAssetLibrary.load_asset(cfg["weapon_da"])
        if not isinstance(weapon, unreal.WeaponDataAsset):
            raise RuntimeError(f"Missing WeaponDataAsset {cfg['weapon_da']}")
        ox, oy, oz = swing.DEFAULT_ARMS_OFFSET
        actor_sub, actor, comp = _spawn(mesh, unreal.Vector(ox, oy, oz), -90.0)
        jobs = [(str(nd.get_editor_property("node_id")), nd) for nd in weapon.get_editor_property("combo_nodes")]
        manifest["weapon_da"] = cfg["weapon_da"]
        manifest["camera_rig"] = {"arms_offset_cm": list(swing.DEFAULT_ARMS_OFFSET), "mesh_yaw_deg": -90.0}
    else:
        actor_sub, actor, comp = _spawn(mesh, unreal.Vector(0.0, 0.0, 0.0), 0.0)
        if cfg.get("clips_from_locomotion"):  # clip list comes from Config/Animation/<Id>_Locomotion.json (one source)
            loco = repo_path("Config", "Animation", f"{cfg['clips_from_locomotion']}_Locomotion.json")
            clips = locomotion_measure.sampler_clips(json.loads(loco.read_text(encoding="utf-8")))
        else:
            clips = resolve_clips(repo_path(), cfg)
        jobs = [(c["path"].rsplit("/", 1)[-1], c) for c in clips]
    held_weapon = None
    manifest["expected"] = [j[0] for j in jobs]
    if not jobs:
        raise RuntimeError(f"Set '{set_name}' has zero clips")

    try:
        skel = _skeleton_info(comp)
        mesh_skel = mesh.skeleton
        if player_mesh:
            manifest["player_reference"] = _player_reference(actor_sub, player_mesh)
        if cfg["source"] != "weapon_combo":
            held_weapon = _resolve_weapon(cfg, comp)
            manifest["weapon"] = held_weapon
        for name, job in jobs:
            try:
                if cfg["source"] == "weapon_combo":
                    seq = job.get_editor_property("anim_override1p")
                    if seq is None:
                        raise RuntimeError(f"ComboNode '{name}' has no AnimOverride1P")
                    if not isinstance(seq, unreal.AnimSequence):
                        seq = unreal.load_asset(str(seq))
                    clip_path = seq.get_path_name()
                    if seq.get_skeleton() != mesh_skel:
                        raise RuntimeError(f"Skeleton mismatch for {name}")
                    body = _sample_combo_node(comp, skel, job, seq, fps, float(weapon.get_editor_property("blade_length_cm")),
                                              swing.SOCKET_NAME)
                    kind, loop = "attack", False
                else:
                    seq = _load_anim(job["path"])
                    clip_path = job["path"]
                    if seq.get_skeleton() != mesh_skel:
                        raise RuntimeError(f"Skeleton mismatch for {name}")
                    body = _sample_plain_clip(comp, skel, seq, fps, held_weapon)
                    kind, loop = job["kind"], bool(job["loop"])
                doc = {"schema": 1, "set": set_name, "name": name, "clip": clip_path, "mesh": cfg["mesh"], "fps": fps,
                       "kind": kind, "loop": loop, "frame_count": len(body["pos"]),
                       "tags": {"cut_frames": [], "hitstop_frames": []}, **skel, **body}
                manifest["sampled"].append({"name": name, "file": _write(out_dir, name, doc), "frames": doc["frame_count"]})
                unreal.log(f"[ANIM_SLOP_SAMPLE] {set_name}/{name} frames={doc['frame_count']} kind={kind}")
            except Exception as exc:  # recorded per clip; the grader fails the run on any entry here
                manifest["errors"].append({"name": name, "error": str(exc)})
                unreal.log_error(f"[ANIM_SLOP_SAMPLE] {set_name}/{name} FAILED: {exc}")
    finally:
        actor_sub.destroy_actor(actor)
        (out_dir / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")

    status = "OK" if not manifest["errors"] and len(manifest["sampled"]) == len(manifest["expected"]) else "INCOMPLETE"
    unreal.log(f"ANIM_SLOP_SAMPLE_{status} set={set_name} sampled={len(manifest['sampled'])}/{len(manifest['expected'])}")


if __name__ == "__main__":
    try:
        main()
    except Exception:
        unreal.log_error("ANIM_SLOP_SAMPLE_FATAL " + traceback.format_exc().replace("\n", " | "))
        raise
