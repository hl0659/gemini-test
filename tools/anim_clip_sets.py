#!/usr/bin/env python3
"""Clip lists for the animation slop gate / weight audit, resolved from content folders (stdlib only).

Used by both tools/ue5_sample_anim_clips.py (UE Python) and tools/anim_slop_metrics.py (grader), so the sampler
and the grader always agree on which clips a set has. A set in Config/QA/visual_harness_presets.json anim_slop.sets
lists clips either explicitly ("clips": [{path, kind, loop}], e.g. ash_hound) or by folder:

  "clip_dirs": ["/Game/Art/Animations/Goblin"]   every A_*.uasset directly in the folder (not recursive)
  "exclude_regex" / "include_regex"              optional filters on the asset name
  "kind": "other"                                optional: one kind for the whole set (e.g. 1P extras)
  "extra_attacks": [names]                       attacks without montage timings (explicit exceptions)
  "locomotion_loops": true                       walk/run clips loop even without "_Loop" in the name
  "config_git_ref": "<ref>"                      list the folder (and read montage timings) from that ref via git

Kind and loop come from the name convention below; attacks are the montage-timing entries with is_attack (plus
extra_attacks). New clips dropped into a folder are picked up without editing the presets.
"""
from __future__ import annotations

import json
import re
import subprocess
from pathlib import Path
from typing import Dict, List, Optional

from ashen_paths import hidden_popen_kwargs

WALK = re.compile(r"_Walk(_|$)|Walk_Loop|Crouch_Loop")
RUN = re.compile(r"_Run(_|$)|Run_Loop|Sprint_Loop|_Flee")
TURN = re.compile(r"Turn_0")
IDLE = re.compile(r"_Idle$|Idle_Loop|Guard_Loop|Groggy_Loop")
NOT_CLIPS = re.compile(r"HandPose|_Grip_")  # single-pose grip/hand assets, not motion


def _git(repo_root: Path, *args: str) -> str:
    proc = subprocess.run(["git", *args], cwd=repo_root, capture_output=True, text=True, check=False,
                          **hidden_popen_kwargs())
    if proc.returncode != 0:
        raise ValueError(f"git {' '.join(args)} failed: {proc.stderr.strip()}")
    return proc.stdout


def _content_dir(game_dir: str) -> str:
    if not game_dir.startswith("/Game/"):
        raise ValueError(f"clip_dirs entry must start with /Game/: {game_dir}")
    return "Content/" + game_dir[len("/Game/"):].strip("/")


def _list_names(repo_root: Path, game_dir: str, git_ref: Optional[str]) -> List[str]:
    rel = _content_dir(game_dir)
    if git_ref:
        files = _git(repo_root, "ls-tree", "--name-only", git_ref, rel + "/").split()
        names = [Path(f).stem for f in files if f.endswith(".uasset")]
    else:
        folder = repo_root / rel
        if not folder.is_dir():
            raise ValueError(f"clip folder missing: {rel}")
        names = [p.stem for p in folder.glob("*.uasset")]
    return sorted(n for n in names if n.startswith("A_"))


def attack_names(repo_root: Path, set_cfg: dict) -> set:
    names = set(set_cfg.get("extra_attacks", []))
    rel = set_cfg.get("montage_timings")
    if rel:
        ref = set_cfg.get("config_git_ref")
        text = _git(repo_root, "show", f"{ref}:{rel}") if ref else (repo_root / rel).read_text(encoding="utf-8")
        names |= {m["clip"].rsplit("/", 1)[-1] for m in json.loads(text).get("montages", []) if m.get("is_attack")}
    return names


def kind_and_loop(name: str, attacks: set, locomotion_loops: bool) -> tuple:
    if name in attacks:
        return "attack3p", False
    if WALK.search(name):
        return "walk", "_Loop" in name or locomotion_loops
    if RUN.search(name):
        return "run", "_Loop" in name or locomotion_loops
    if TURN.search(name):
        return "turn", False
    if IDLE.search(name):
        return "idle", True
    return "other", False


def resolve_clips(repo_root: Path, set_cfg: dict) -> List[Dict[str, object]]:
    """[{path, kind, loop}] for a clip set, in folder order then name order."""
    out: List[Dict[str, object]] = [dict(c) for c in set_cfg.get("clips", [])]
    dirs = set_cfg.get("clip_dirs", [])
    if not dirs:
        return out
    attacks = attack_names(repo_root, set_cfg)
    inc = re.compile(set_cfg["include_regex"]) if set_cfg.get("include_regex") else None
    exc = re.compile(set_cfg["exclude_regex"]) if set_cfg.get("exclude_regex") else None
    seen = {c["path"] for c in out}
    for d in dirs:
        for n in _list_names(repo_root, d, set_cfg.get("config_git_ref")):
            if NOT_CLIPS.search(n) or (inc and not inc.search(n)) or (exc and exc.search(n)):
                continue
            path = f"{d.rstrip('/')}/{n}"
            if path in seen:
                continue
            kind, loop = kind_and_loop(n, attacks, bool(set_cfg.get("locomotion_loops")))
            if set_cfg.get("kind"):
                kind, loop = set_cfg["kind"], False
            out.append({"path": path, "kind": kind, "loop": bool(loop)})
            seen.add(path)
    return out
