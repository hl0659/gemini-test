"""Export owned Fab cplomedia Combat SFX SoundWaves from Content/Audio/Combat/Fab to Saved/QA/VT2/sfx_src/.

Clean-clone companion to `tools/build_vt2_sfx_pack.py` (AGENTS.md Rule 9):
allows regenerating ArtSource/Audio/VT2/SFX_VT2_*.wav on any machine without local Fab cache.

Usage:
  UnrealEditor-Cmd.exe AshenSpire.uproject -Run=PythonScript -NullRHI -NoSound -Unattended -NoSplash ^
    -Script="tools/ue5_export_vt2_sfx_sources.py"
"""
from __future__ import annotations

import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path

SRC_PKG_DIR = "/Game/Audio/Combat/Fab"
OUT_DIR = repo_path("Saved", "QA", "VT2", "sfx_src")


def main() -> None:
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    eal = unreal.EditorAssetLibrary
    assets = eal.list_assets(SRC_PKG_DIR, recursive=False, include_folder=False)
    exported = 0
    for asset_path in sorted(assets):
        base = asset_path.split("/")[-1].split(".")[0]
        if not base.startswith("WAV_"):
            continue
        obj = eal.load_asset(asset_path)
        if not isinstance(obj, unreal.SoundWave):
            continue
        task = unreal.AssetExportTask()
        task.object = obj
        task.filename = str(OUT_DIR / f"{base}.wav")
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        if not unreal.Exporter.run_asset_export_task(task):
            raise RuntimeError(f"Failed exporting SoundWave {asset_path} -> {task.filename}")
        exported += 1
    if exported == 0:
        raise RuntimeError(f"No WAV_* SoundWaves exported from {SRC_PKG_DIR}")
    unreal.log(f"VT2_SFX_SOURCES_EXPORTED={exported} out={OUT_DIR}")


if __name__ == "__main__":
    main()
