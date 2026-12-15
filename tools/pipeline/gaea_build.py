#!/usr/bin/env python3
"""
Ashen Spire — Gaea 3.0 Swarm Headless Terrain Builder CLI
---------------------------------------------------------
Drives QuadSpinner Gaea 3 (`Gaea.Swarm.exe`) headlessly to cook `.terrain`
graphs into UE 5.8 Landscape heightmaps (.r16/.raw/.png/.exr) and biome
erosion/slope/flow splatmaps for Milestone 2 Floor Overworlds & PCG.

Usage:
  python tools/pipeline/gaea_build.py \
      --terrain ArtSource/Terrain/Floor01_Highlands.terrain \
      --out ArtSource/Terrain/Out/Floor01 \
      --resolution 2048 \
      --seed 1042
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)

_PROGRAM_FILES = Path(os.environ.get("ProgramFiles", ""))
DEFAULT_SWARM_CANDIDATES = [
    _PROGRAM_FILES / "QuadSpinner" / "Gaea 3" / "Gaea.Swarm.exe",
    _PROGRAM_FILES / "QuadSpinner" / "Gaea 2" / "Gaea.Swarm.exe",
]


def find_swarm(override: Path | None) -> Path | None:
    if override and override.exists():
        return override
    for cand in DEFAULT_SWARM_CANDIDATES:
        if cand.exists():
            return cand
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description="Headless Gaea Swarm CLI builder for UE 5.8 Landscape + PCG")
    ap.add_argument("--terrain", type=Path, required=True, help="Input .terrain graph file")
    ap.add_argument("--out", type=Path, required=True, help="Output directory for cooked heightmaps & masks")
    ap.add_argument("--resolution", type=int, default=2048, help="Build resolution (512, 1024, 2048, 4096)")
    ap.add_argument("--seed", type=int, default=0, help="Mutation seed (0 = use graph default)")
    ap.add_argument("--profile", type=str, default="", help="Optional named Gaea build profile")
    ap.add_argument("--region", type=str, default="", help="Optional named region")
    ap.add_argument("--var", action="append", default=[], help="Variable override key=value (repeatable)")
    ap.add_argument("--ignore-cache", action="store_true")
    ap.add_argument("--swarm-exe", type=Path, default=None)
    args = ap.parse_args()

    swarm = find_swarm(args.swarm_exe)
    if swarm is None:
        print(json.dumps({"status": "FAIL", "error": "Gaea.Swarm.exe not found in QuadSpinner install folders"}))
        return 1
    if not args.terrain.exists():
        print(json.dumps({"status": "FAIL", "error": f"Terrain file not found: {args.terrain}"}))
        return 1

    args.out.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(swarm),
        "--Filename", str(args.terrain.resolve()),
        "--BuildPath", str(args.out.resolve()),
        "--Resolution", str(args.resolution),
        "--Silent",
    ]
    if args.seed:
        cmd += ["--Seed", str(args.seed)]
    if args.profile:
        cmd += ["--Profile", args.profile]
    if args.region:
        cmd += ["--Region", args.region]
    if args.ignore_cache:
        cmd.append("--IgnoreCache")
    for kv in args.var:
        cmd += ["--V", kv]

    proc = subprocess.run(cmd, capture_output=True, text=True, timeout=600, **hidden_popen_kwargs())
    exts = {".r16", ".raw", ".png", ".exr", ".tif", ".tiff", ".obj", ".fbx"}
    outputs = sorted(str(p) for p in args.out.rglob("*") if p.is_file() and p.suffix.lower() in exts)

    ok = proc.returncode == 0 and len(outputs) > 0
    print(json.dumps({
        "status": "PASS" if ok else "FAIL",
        "swarm_exe": str(swarm),
        "exit_code": proc.returncode,
        "resolution": args.resolution,
        "seed": args.seed,
        "output_count": len(outputs),
        "outputs": outputs,
        "log_tail": "\n".join(((proc.stdout or "") + "\n" + (proc.stderr or "")).splitlines()[-15:]),
    }, indent=2))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
