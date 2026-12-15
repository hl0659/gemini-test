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


CREATE_NO_WINDOW = 0x08000000
DETACHED_PROCESS = 0x00000008


def hidden_popen_kwargs(detached: bool = False) -> dict:
    """subprocess.run/Popen/check_output kwargs every tools/ launch must use (check_repo rule hidden-launch): the child
    gets no visible console window (CREATE_NO_WINDOW), so nothing flashes or steals focus while Hayden uses the PC.
    Python passes our std handles explicitly, so captured or inherited output still works. detached=True also drops
    the console entirely (for background processes such as tools/window_watch.py).
    Usage: subprocess.run(cmd, check=True, **hidden_popen_kwargs())"""
    if os.name != "nt":
        return {}
    flags = CREATE_NO_WINDOW | (DETACHED_PROCESS if detached else 0)
    if detached:
        flags &= ~CREATE_NO_WINDOW  # DETACHED_PROCESS and CREATE_NO_WINDOW are mutually exclusive in CreateProcess
    return {"creationflags": flags}


def ue_polite_kwargs() -> dict:
    """subprocess.run/Popen kwargs that start an Unreal process hidden (CREATE_NO_WINDOW) at BelowNormal priority
    (Windows), so Hayden can use the PC while agents run UE. Same rule and ASHEN_UE_PRIORITY override
    (Normal | BelowNormal | Idle) as Invoke-AshenPolite in tools/AshenEnv.ps1. Children (ShaderCompileWorker etc.)
    inherit the priority unless UE sets their own."""
    prio = os.environ.get("ASHEN_UE_PRIORITY") or "BelowNormal"
    flags = {"Normal": 0x00000020, "BelowNormal": 0x00004000, "Idle": 0x00000040}  # *_PRIORITY_CLASS values
    if prio not in flags:
        raise RuntimeError(f"ASHEN_UE_PRIORITY='{prio}' is not Normal, BelowNormal or Idle.")
    return {"creationflags": flags[prio] | CREATE_NO_WINDOW} if os.name == "nt" else {}


def fab_vault_root() -> Path:
    """External UE 5.9 Fab staging project root (AshenFabVault, outside git)."""
    return _env_path("ASHEN_FAB_VAULT", "your external AshenFabVault UE 5.9 project folder")
