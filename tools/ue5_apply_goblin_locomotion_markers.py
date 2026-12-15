"""Write foot-down sync markers on the goblin locomotion clips from Config/Animation/Goblin_Locomotion.json.

The JSON is the only source: each clip's `foot_down_s` lists the times (seconds) where foot_l / foot_r plant.
This script writes them as sync markers `Foot_L_Down` / `Foot_R_Down` on one notify track (`FootSync`), so
BS_Goblin_CombatLocomotion blends walk/run samples by foot phase instead of normalized time (no blend slide).
It changes no animation keys. Idempotent: old markers with these names are removed before writing.

Headless, standalone (callable again after replacement clips land at the same paths):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_apply_goblin_locomotion_markers.py
      -Unattended -NoSplash -NoSound -NullRHI
Env ASHEN_MARKERS_MODE=verify reads back and checks markers without saving (fails if any are missing/wrong).
Fails closed (exception -> non-zero exit, no OK line) on a missing clip, a time outside the clip, or a read-back
mismatch. Success line: GOBLIN_LOCO_MARKERS_OK mode=<mode> clips=<n> markers=<m>
"""
from __future__ import annotations

import json
import os
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path  # noqa: E402

CONFIG = repo_path("Config", "Animation", "Goblin_Locomotion.json")
TRACK = "FootSync"
MARKER = {"foot_l": "Foot_L_Down", "foot_r": "Foot_R_Down"}
TOL_S = 1e-3


def _existing(seq) -> list[tuple[str, float]]:
    out = []
    for m in unreal.AnimationLibrary.get_animation_sync_markers(seq):
        out.append((str(m.get_editor_property("marker_name")), float(m.get_editor_property("time"))))
    return out


def _wanted(entry: dict, length: float, where: str) -> list[tuple[str, float]]:
    fd = entry.get("foot_down_s")
    if not isinstance(fd, dict) or set(fd) != set(MARKER):
        raise RuntimeError(f"{where}: foot_down_s must have exactly {sorted(MARKER)}")
    out = []
    for foot, times in fd.items():
        if not times:
            raise RuntimeError(f"{where}: no foot-down times for {foot}")
        for t in times:
            if not (0.0 <= float(t) <= length + TOL_S):
                raise RuntimeError(f"{where}: {foot} time {t} outside clip length {length:.4f}")
            out.append((MARKER[foot], min(float(t), length)))
    return sorted(out, key=lambda x: (x[1], x[0]))


def main() -> None:
    mode = os.environ.get("ASHEN_MARKERS_MODE", "apply")
    if mode not in ("apply", "verify"):
        raise RuntimeError(f"ASHEN_MARKERS_MODE must be apply or verify, not {mode}")
    cfg = json.loads(CONFIG.read_text(encoding="utf-8"))
    base = cfg["clip_dir"]
    clips = {n: e for n, e in cfg["clips"].items() if e.get("foot_down_s") is not None}
    if not clips:
        raise RuntimeError(f"{CONFIG}: no clip has foot_down_s")
    total = 0
    for name, entry in sorted(clips.items()):
        path = f"{base}/{name}"
        seq = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(seq, unreal.AnimSequence):
            raise RuntimeError(f"Missing or non-AnimSequence clip: {path}")
        length = float(unreal.AnimationLibrary.get_sequence_length(seq))
        want = _wanted(entry, length, name)
        if mode == "apply":
            for marker in MARKER.values():
                unreal.AnimationLibrary.remove_animation_sync_markers_by_name(seq, marker)
            if not unreal.AnimationLibrary.is_valid_anim_notify_track_name(seq, TRACK):
                unreal.AnimationLibrary.add_animation_notify_track(seq, TRACK)
            for marker, t in want:
                unreal.AnimationLibrary.add_animation_sync_marker(seq, marker, t, TRACK)
        have = sorted([m for m in _existing(seq) if m[0] in MARKER.values()], key=lambda x: (x[1], x[0]))
        if len(have) != len(want) or any(a[0] != b[0] or abs(a[1] - b[1]) > TOL_S for a, b in zip(have, want)):
            raise RuntimeError(f"{name}: markers {have} != wanted {want}")
        if mode == "apply" and not unreal.EditorAssetLibrary.save_loaded_asset(seq, only_if_is_dirty=False):
            raise RuntimeError(f"Failed to save {path}")
        unreal.log(f"[GOBLIN_LOCO_MARKERS] {name} {mode} {len(want)} markers: "
                   + ", ".join(f"{m}@{t:.3f}" for m, t in want))
        total += len(want)
    unreal.log(f"GOBLIN_LOCO_MARKERS_OK mode={mode} clips={len(clips)} markers={total}")


if __name__ == "__main__":
    main()
