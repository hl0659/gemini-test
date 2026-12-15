"""The one place Python tools get machine paths from (PowerShell runners use tools/AshenEnv.ps1).

Repo paths are resolved from this file's location (or ASHEN_REPO_ROOT if a host app hides __file__).
Machine paths come only from environment variables, set once per PC:
  UE5_ROOT     UE 5.9 install folder (contains Engine/)
  BLENDER_EXE  full path to blender.exe
Missing variables raise with a clear message instead of guessing a drive letter.

Use from any script under tools/ (any depth):
    import os, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "<..>"))
    from ashen_paths import REPO_ROOT, repo_path
"""
import os
import subprocess
from pathlib import Path

REPO_ROOT = Path(os.environ.get("ASHEN_REPO_ROOT") or Path(__file__).resolve().parents[1])


def repo_path(*parts: str) -> Path:
    """Path inside the repo, e.g. repo_path("Saved", "QA", "KitGym")."""
    return REPO_ROOT.joinpath(*parts)


def _env_path(name: str, hint: str) -> Path:
    value = os.environ.get(name)
    if not value:
        raise RuntimeError(f"{name} is not set. Set it to {hint} (setx {name} <path>), then reopen the shell.")
    return Path(value)


def ue5_root() -> Path:
    return _env_path("UE5_ROOT", "your UE 5.9 install folder (the one containing Engine/)")


def blender_exe() -> Path:
    return _env_path("BLENDER_EXE", "the full path of blender.exe")


def unreal_insights_exe() -> Path:
    return ue5_root() / "Engine" / "Binaries" / "Win64" / "UnrealInsights.exe"


def local_ai_repos() -> Path:
    """Folder holding cloned local-AI tool repos (kimodo, chord, gem-x, riganything, tangoflux...)."""
    return _env_path("ASHEN_LOCAL_AI_REPOS", "the folder holding the cloned local-AI tool repos")


def ue_polite_kwargs() -> dict:
    """subprocess.run/Popen kwargs that start an Unreal process at BelowNormal priority (Windows), so Hayden can use
    the PC while agents run UE. Same rule and ASHEN_UE_PRIORITY override (Normal | BelowNormal | Idle) as
    Invoke-AshenPolite in tools/AshenEnv.ps1. Children (ShaderCompileWorker etc.) inherit it unless UE sets their own."""
    prio = os.environ.get("ASHEN_UE_PRIORITY") or "BelowNormal"
    flags = {"Normal": 0x00000020, "BelowNormal": 0x00004000, "Idle": 0x00000040}  # *_PRIORITY_CLASS values
    if prio not in flags:
        raise RuntimeError(f"ASHEN_UE_PRIORITY='{prio}' is not Normal, BelowNormal or Idle.")
    return {"creationflags": flags[prio]} if os.name == "nt" else {}


def ue_pie_window_args() -> list:
    """Reset the saved PIE window size and return the matching -ini: override, so offscreen PIE captures come out at
    the windowed 1280x722. The one implementation is Reset-AshenPieWindowSize in tools/AshenEnv.ps1."""
    r = subprocess.run(["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command",
                        ". ./tools/AshenEnv.ps1; Reset-AshenPieWindowSize"],
                       cwd=REPO_ROOT, capture_output=True, text=True, check=False)
    arg = r.stdout.strip().splitlines()[-1].strip() if r.returncode == 0 and r.stdout.strip() else ""
    if not arg.startswith("-ini:"):
        raise RuntimeError(f"Reset-AshenPieWindowSize failed (rc={r.returncode}): {r.stderr.strip()}")
    return [arg]


def fab_vault_root() -> Path:
    """External UE 5.9 Fab staging project root (AshenFabVault, outside git)."""
    return _env_path("ASHEN_FAB_VAULT", "your external AshenFabVault UE 5.9 project folder")
