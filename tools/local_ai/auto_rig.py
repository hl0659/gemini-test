#!/usr/bin/env python3
"""
Ashen Spire — Local RTX 4080 Template-Free Auto-Rigger CLI (RigAnything)
------------------------------------------------------------------------
Automatically predicts skeleton hierarchies & skinning weights for arbitrary
3D meshes (creatures, beasts, quadrupeds, multi-limbed bosses, humanoids)
on the RTX 4080 using Isabellaliu/RigAnything checkpoints.

Usage:
  tools/local_ai/.venv/Scripts/python.exe tools/local_ai/auto_rig.py \
      --mesh ArtSource/Meshy/armored_beast_v1/mesh.glb \
      --simplify 1 \
      --faces 8192
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs, local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

RIG_REPO = local_ai_repos() / "riganything"


def ensure_checkpoints() -> Path:
    ckpt_dir = RIG_REPO / "ckpt"
    if ckpt_dir.exists() and any(ckpt_dir.rglob("*.pth")) or any(ckpt_dir.rglob("*.pt")) or any(ckpt_dir.rglob("*.safetensors")):
        return ckpt_dir
    from huggingface_hub import snapshot_download
    ckpt_dir.mkdir(parents=True, exist_ok=True)
    snapshot_download(repo_id="Isabellaliu/RigAnything", local_dir=str(ckpt_dir))
    return ckpt_dir


def main() -> int:
    ap = argparse.ArgumentParser(description="RigAnything local RTX 4080 auto-rigging wrapper")
    ap.add_argument("--mesh", type=Path, required=True, help="Input .glb/.obj mesh")
    ap.add_argument("--simplify", type=int, default=1, choices=[0, 1])
    ap.add_argument("--faces", type=int, default=8192)
    args = ap.parse_args()

    if not RIG_REPO.exists():
        print(json.dumps({"status": "FAIL", "error": f"RigAnything repo missing at {RIG_REPO}"}))
        return 1

    ckpt_dir = ensure_checkpoints()
    cmd = [
        sys.executable,
        str(RIG_REPO / "inference.py"),
        "--config", str(RIG_REPO / "config.yaml"),
        "--load", str(ckpt_dir / "riganything_ckpt.pt"),
        "--mesh_path", str(args.mesh.resolve()),
    ]
    proc = subprocess.run(cmd, cwd=str(RIG_REPO), capture_output=True, text=True, **hidden_popen_kwargs())
    print(json.dumps({
        "status": "PASS" if proc.returncode == 0 else "FAIL",
        "exit_code": proc.returncode,
        "mesh": str(args.mesh),
        "log_tail": "\n".join(((proc.stdout or "") + "\n" + (proc.stderr or "")).splitlines()[-20:]),
    }, indent=2))
    return 0 if proc.returncode == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
