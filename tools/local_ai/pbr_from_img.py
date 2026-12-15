#!/usr/bin/env python3
"""
Ashen Spire — Local RTX 4080 Image-to-PBR CLI (Ubisoft CHORD)
-------------------------------------------------------------
Decomposes any reference photo or concept image into physically consistent
5-map SVBRDF PBR textures (BaseColor, Normal, Roughness, Metalness, Height)
locally on the RTX 4080 via Ubisoft CHORD, and optionally packs them directly
into UE 5.8 Lumen-calibrated `_D/_N(DirectX)/_ARM` textures via pack_pbr.py.

Usage:
  tools/local_ai/.venv/Scripts/python.exe tools/local_ai/pbr_from_img.py \
      --input-dir ArtSource/ConceptPBR/DarkStone \
      --out-dir ArtSource/Textures/CHORD_Out \
      --pack-name DarkGothicStone \
      --preset stone_ashlar
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs, local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

CHORD_REPO = local_ai_repos() / "chord"
PACK_PBR = Path(__file__).resolve().parents[1] / "pipeline" / "pack_pbr.py"
PIPELINE_PY = Path(__file__).resolve().parents[1] / "pipeline" / ".venv" / "Scripts" / "python.exe"


def main() -> int:
    ap = argparse.ArgumentParser(description="Ubisoft CHORD local RTX 4080 Image -> 5-map PBR CLI")
    ap.add_argument("--input-dir", type=Path, required=True, help="Directory of input images (.png/.jpg)")
    ap.add_argument("--out-dir", type=Path, required=True, help="Output directory for CHORD SVBRDF maps")
    ap.add_argument("--pack-name", type=str, default="", help="Optional: also pack first result with pack_pbr.py")
    ap.add_argument("--preset", type=str, default="raw", help="pack_pbr.py preset if --pack-name is given")
    ap.add_argument("--size", type=int, default=2048, help="Output resolution for pack_pbr.py")
    args = ap.parse_args()

    if not CHORD_REPO.exists():
        print(json.dumps({"status": "FAIL", "error": f"CHORD repo missing at {CHORD_REPO}"}))
        return 1

    args.out_dir.mkdir(parents=True, exist_ok=True)
    cmd = [
        sys.executable,
        str(CHORD_REPO / "test.py"),
        "--input-dir", str(args.input_dir.resolve()),
        "--output-dir", str(args.out_dir.resolve()),
        "--config-path", str(CHORD_REPO / "config" / "chord.yaml"),
    ]
    proc = subprocess.run(cmd, cwd=str(CHORD_REPO), capture_output=True, text=True, **hidden_popen_kwargs())
    if proc.returncode != 0:
        print(json.dumps({
            "status": "FAIL",
            "exit_code": proc.returncode,
            "stderr_tail": proc.stderr[-800:],
        }, indent=2))
        return 1

    packed = None
    if args.pack_name:
        subdirs = [p for p in sorted(args.out_dir.iterdir()) if p.is_dir()]
        target = subdirs[0] if subdirs else args.out_dir
        pack_out = args.out_dir / f"Packed_{args.pack_name}"
        py_bin = str(PIPELINE_PY) if PIPELINE_PY.exists() else sys.executable
        p_proc = subprocess.run(
            [
                py_bin,
                str(PACK_PBR),
                "--in-dir", str(target),
                "--out-dir", str(pack_out),
                "--name", args.pack_name,
                "--preset", args.preset,
                "--normal-format", "opengl",
                "--size", str(args.size),
            ],
            capture_output=True,
            text=True, **hidden_popen_kwargs()
        )
        packed = json.loads(p_proc.stdout) if p_proc.returncode == 0 else {"error": p_proc.stderr[-400:]}

    print(json.dumps({
        "status": "PASS",
        "chord_out": str(args.out_dir),
        "packed": packed,
    }, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
