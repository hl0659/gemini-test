#!/usr/bin/env python3
"""
Ashen Spire — Local RTX 4080 Text-to-3D Motion CLI (NVIDIA Kimodo)
------------------------------------------------------------------
Runs NVIDIA Kimodo locally on a 16 GB RTX 4080 by automatically setting
`TEXT_ENCODER_DEVICE=cpu` (drops GPU VRAM from ~17 GB down to <3 GB),
exporting humanoid locomotion & combat base motion clips for UE 5.8 IK Retargeter.

Usage:
  tools/local_ai/.venv/Scripts/python.exe tools/local_ai/motion_gen.py \
      --prompt "armored medieval swordsman walks forward in combat guard and swings a heavy horizontal slash" \
      --duration 3.5 \
      --out ArtSource/Motion/kimodo_slash_01
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs, local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

KIMODO_REPO = local_ai_repos() / "kimodo"


def main() -> int:
    ap = argparse.ArgumentParser(description="NVIDIA Kimodo local RTX 4080 text-to-motion wrapper")
    ap.add_argument("--prompt", type=str, required=True)
    ap.add_argument("--duration", type=float, default=3.5)
    ap.add_argument("--model", type=str, default="Kimodo-SOMA-RP-v1")
    ap.add_argument("--seed", type=int, default=42)
    ap.add_argument("--out", type=Path, required=True)
    args = ap.parse_args()

    if not KIMODO_REPO.exists():
        print(json.dumps({"status": "FAIL", "error": f"Kimodo repo missing at {KIMODO_REPO}"}))
        return 1

    env = os.environ.copy()
    # Critical RTX 4080 (16 GB) optimization: offload Llama-3 text encoder to CPU RAM (<3 GB VRAM)
    env["TEXT_ENCODER_DEVICE"] = "cpu"
    args.out.mkdir(parents=True, exist_ok=True)

    cmd = [
        sys.executable,
        "-m", "kimodo.scripts.generate",
        "--model", args.model,
        "--duration", str(args.duration),
        "--seed", str(args.seed),
        "--output", str(args.out.resolve()),
        "--bvh",
        "--bvh_standard_tpose",
        args.prompt,
    ]
    proc = subprocess.run(cmd, cwd=str(KIMODO_REPO), env=env, capture_output=True, text=True, **hidden_popen_kwargs())
    print(json.dumps({
        "status": "PASS" if proc.returncode == 0 else "FAIL",
        "exit_code": proc.returncode,
        "model": args.model,
        "text_encoder_device": "cpu",
        "output": str(args.out),
        "log_tail": "\n".join(((proc.stdout or "") + "\n" + (proc.stderr or "")).splitlines()[-20:]),
    }, indent=2))
    return 0 if proc.returncode == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
