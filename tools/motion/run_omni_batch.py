#!/usr/bin/env python3
"""
Ashen Spire — Local .env Wrapper for Gemini Omni 1.2 Flash Video Batches
========================================================================
Loads GEMINI_API_KEY exclusively from the gitignored workspace `.env` file
(never modifying global Windows environment variables) and invokes the official
gemini-omni-flash-api `generate_video.py` script.
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
from pathlib import Path
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO_ROOT = Path(_REPO)
sys.path.insert(0, os.path.join(_REPO, "tools"))
from ashen_paths import hidden_popen_kwargs  # noqa: E402  (every launch hidden: check_repo rule hidden-launch)
ENV_FILE = REPO_ROOT / ".env"
# Lives in the Gemini CLI plugin folder under the user's home (not in this repo).
OMNI_SCRIPT = (Path.home() / ".gemini" / "config" / "plugins" / "gemini-api" / "skills" / "gemini-omni-flash-api"
               / "scripts" / "video" / "generate_video.py")


def load_env_key() -> str:
    if not ENV_FILE.exists():
        raise FileNotFoundError(f"Missing gitignored .env file at {ENV_FILE}")
    for raw in ENV_FILE.read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("GEMINI_API_KEY="):
            return line.split("=", 1)[1].strip().strip('"').strip("'")
    raise KeyError(f"GEMINI_API_KEY not found in {ENV_FILE}")


def main() -> int:
    ap = argparse.ArgumentParser(description="Run Gemini Omni 1.2 Flash batch using gitignored .env key")
    ap.add_argument("--batch", type=Path, required=True)
    ap.add_argument("--concurrency", type=int, default=3)
    args = ap.parse_args()

    api_key = load_env_key()
    env = os.environ.copy()
    env["GEMINI_API_KEY"] = api_key
    env["PYTHONUTF8"] = "1"

    cmd = [
        sys.executable,
        str(OMNI_SCRIPT),
        "--batch",
        str(args.batch.resolve()),
        "--concurrency",
        str(args.concurrency),
    ]
    proc = subprocess.run(cmd, env=env, **hidden_popen_kwargs())
    return proc.returncode


if __name__ == "__main__":
    sys.exit(main())
