"""Write foot-down sync markers on a creature's locomotion clips from Config/Animation/<Id>_Locomotion.json.

The JSON is the only source: `sync_markers` maps each limb to a marker name (e.g. foot_l -> Foot_L_Down),
`sync_marker_track` names the notify track, and each clip's `foot_down_s` lists the plant times (s) per limb.
Sync markers make the locomotion blend space blend samples by foot phase instead of normalized time (no blend
slide). Changes no animation keys. Idempotent: old markers with these names are removed before writing.

Args (JSON list in env ASHEN_SCRIPT_ARGS, as tools/run_ue_python.ps1 passes them; else the script's argv):
  --creature <Id>          reads Config/Animation/<Id>_Locomotion.json (required)
  --mode apply|verify      verify reads back and checks markers without saving (default apply)
Direct use:
  set ASHEN_SCRIPT_ARGS=["--creature","Goblin"]
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_apply_locomotion_markers.py
      -Unattended -NoSplash -NoSound -NullRHI
Fails closed (exception, no OK line) on a missing clip, a time outside the clip, or a read-back mismatch.
Success line: LOCO_MARKERS_OK creature=<Id> mode=<mode> clips=<n> markers=<m>
"""
from __future__ import annotations

import argparse
import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path  # noqa: E402

TOL_S = 1e-3


def _args() -> argparse.Namespace:
    ap = argparse.ArgumentParser(prog="ue5_apply_locomotion_markers.py")
    ap.add_argument("--creature", required=True)
    ap.add_argument("--mode", choices=("apply", "verify"), default="apply")
    raw = os.environ.get("ASHEN_SCRIPT_ARGS")
    return ap.parse_args(json.loads(raw) if raw else sys.argv[1:])


def _existing(seq, names: set[str]) -> list[tuple[str, float]]:
    out = []
    for m in unreal.AnimationLibrary.get_animation_sync_markers(seq):
        n = str(m.get_editor_property("marker_name"))
        if n in names:
            out.append((n, float(m.get_editor_property("time"))))
    return sorted(out, key=lambda x: (x[1], x[0]))


def _wanted(entry: dict, markers: dict, length: float, where: str) -> list[tuple[str, float]]:
    fd = entry.get("foot_down_s")
    if not isinstance(fd, dict) or set(fd) != set(markers):
        raise RuntimeError(f"{where}: foot_down_s must have exactly {sorted(markers)}")
    out = []
    for limb, times in fd.items():
        if not times:
            raise RuntimeError(f"{where}: no foot-down times for {limb}")
        for t in times:
            if not (0.0 <= float(t) <= length + TOL_S):
                raise RuntimeError(f"{where}: {limb} time {t} outside clip length {length:.4f}")
            out.append((markers[limb], min(float(t), length)))
    return sorted(out, key=lambda x: (x[1], x[0]))


def main() -> None:
    args = _args()
    cfg_path = repo_path("Config", "Animation", f"{args.creature}_Locomotion.json")
    if not cfg_path.is_file():
        raise RuntimeError(f"Missing locomotion data {cfg_path}")
    cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
    markers = cfg.get("sync_markers")
    track = cfg.get("sync_marker_track")
    if not isinstance(markers, dict) or not markers or not track:
        raise RuntimeError(f"{cfg_path}: needs sync_markers (limb -> marker name) and sync_marker_track")
    names = set(markers.values())
    clips = {n: e for n, e in cfg["clips"].items() if e.get("foot_down_s") is not None}
    if not clips:
        raise RuntimeError(f"{cfg_path}: no clip has foot_down_s")
    total = 0
    for name, entry in sorted(clips.items()):
        path = f"{cfg['clip_dir']}/{name}"
        seq = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(seq, unreal.AnimSequence):
            raise RuntimeError(f"Missing or non-AnimSequence clip: {path}")
        length = float(unreal.AnimationLibrary.get_sequence_length(seq))
        want = _wanted(entry, markers, length, name)
        if args.mode == "apply":
            for marker in names:
                unreal.AnimationLibrary.remove_animation_sync_markers_by_name(seq, marker)
            if not unreal.AnimationLibrary.is_valid_anim_notify_track_name(seq, track):
                unreal.AnimationLibrary.add_animation_notify_track(seq, track)
            for marker, t in want:
                unreal.AnimationLibrary.add_animation_sync_marker(seq, marker, t, track)
        have = _existing(seq, names)
        if len(have) != len(want) or any(a[0] != b[0] or abs(a[1] - b[1]) > TOL_S for a, b in zip(have, want)):
            raise RuntimeError(f"{name}: markers {have} != wanted {want}")
        if args.mode == "apply" and not unreal.EditorAssetLibrary.save_loaded_asset(seq, only_if_is_dirty=False):
            raise RuntimeError(f"Failed to save {path}")
        unreal.log(f"[LOCO_MARKERS] {args.creature}/{name} {args.mode} {len(want)} markers: "
                   + ", ".join(f"{m}@{t:.3f}" for m, t in want))
        total += len(want)
    unreal.log(f"LOCO_MARKERS_OK creature={args.creature} mode={args.mode} clips={len(clips)} markers={total}")


if __name__ == "__main__":
    main()
