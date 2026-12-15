"""Thin data-driven UE 5.9 importer for authored Floor 1 Goblin Idle, 8-dir Skitter Walk, and
8-dir Bounding Run FBX clips (`Saved/QA/GoblinLoco/fbx/` -> `/Game/Art/Animations/Goblin/`).

Reuses:
  - `tools/lib/ue5_anim_import.py::import_fbx_anim_sequence` for FBX import + root-lock + save
  - `tools/ue5_retarget_goblin_anims.py::_bake_combat_hand_grip` for the canonical 30-finger cleaver fist + claw
  - `tools/ue5_sample_anim_clips.py` (`_spawn`, `_skeleton_info`, `_sample_plain_clip`, `_write`, `_r`)
    for optional 60 FPS candidate sampling (official gate runs via `python tools/visual_harness.py --anim-slop --run-ue`).

Run headless via UnrealEditor-Cmd (-NullRHI -Unattended -NoSplash -NoSound):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_import_goblin_skitter_loco.py -Unattended -NoSplash -NullRHI -NoSound
"""
from __future__ import annotations

import json
import os
import shutil
import sys

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import repo_path  # noqa: E402
from lib.ue5_anim_import import import_fbx_anim_sequence  # noqa: E402
from ue5_retarget_goblin_anims import _bake_combat_hand_grip  # noqa: E402
import ue5_sample_anim_clips as anim_sampler  # noqa: E402

GOBLIN_MESH = "/Game/Art/Characters/Monsters/Goblin_Floor1/SKM_Monster_Goblin_Floor1"
GOBLIN_ANIM_DIR = "/Game/Art/Animations/Goblin"
FBX_DIR = repo_path("Saved", "QA", "GoblinLoco", "fbx")
SAMPLE_DIR = repo_path("Saved", "QA", "GoblinLoco", "candidate_samples")
FPS = 60

# (asset_name, anim_slop_kind, is_loop, expected_60fps_intervals)
CLIP_SPECS = [
    ("A_Goblin_Idle", "idle", True, 120),
    ("A_Goblin_Walk_F", "walk", True, 28),
    ("A_Goblin_Walk_FL", "walk", True, 28),
    ("A_Goblin_Walk_FR", "walk", True, 28),
    ("A_Goblin_Walk_L", "walk", True, 28),
    ("A_Goblin_Walk_R", "walk", True, 28),
    ("A_Goblin_Walk_B", "walk", True, 28),
    ("A_Goblin_Walk_BL", "walk", True, 28),
    ("A_Goblin_Walk_BR", "walk", True, 28),
    ("A_Goblin_Run_F", "run", True, 26),
    ("A_Goblin_Run_FL", "run", True, 26),
    ("A_Goblin_Run_FR", "run", True, 26),
    ("A_Goblin_Run_L", "run", True, 26),
    ("A_Goblin_Run_R", "run", True, 26),
    ("A_Goblin_Run_B", "run", True, 26),
    ("A_Goblin_Run_BL", "run", True, 26),
    ("A_Goblin_Run_BR", "run", True, 26),
]


def _sample_candidate_set(skm, clips: dict) -> None:
    """Emit candidate 60 FPS clip samples reusing tools/ue5_sample_anim_clips.py helpers."""
    if SAMPLE_DIR.exists():
        shutil.rmtree(SAMPLE_DIR)
    SAMPLE_DIR.mkdir(parents=True, exist_ok=True)

    bounds = skm.get_imported_bounds()
    lowest_z = float(bounds.origin.z) - float(bounds.box_extent.z)
    manifest = {
        "set": "goblin_loco_candidate",
        "source": "clips",
        "mesh": GOBLIN_MESH,
        "fps": FPS,
        "ref_pose_floor": {
            "lowest_z_cm": anim_sampler._r(lowest_z),
            "source": "SkeletalMesh.get_imported_bounds() min Z",
        },
        "expected": [name for name, _, _, _ in CLIP_SPECS],
        "sampled": [],
        "errors": [],
    }

    actor_sub, actor, comp = anim_sampler._spawn(skm, unreal.Vector(0.0, 0.0, 0.0), 0.0)
    try:
        skel_info = anim_sampler._skeleton_info(comp)
        for name, kind, loop, _ in CLIP_SPECS:
            body = anim_sampler._sample_plain_clip(comp, skel_info, clips[name], FPS)
            doc = {
                "schema": 1,
                "set": "goblin_loco_candidate",
                "name": name,
                "clip": f"{GOBLIN_ANIM_DIR}/{name}",
                "mesh": GOBLIN_MESH,
                "fps": FPS,
                "kind": kind,
                "loop": loop,
                "frame_count": len(body["pos"]),
                "tags": {"cut_frames": [], "hitstop_frames": []},
                **skel_info,
                **body,
            }
            fname = anim_sampler._write(SAMPLE_DIR, name, doc)
            manifest["sampled"].append({"name": name, "file": fname, "frames": doc["frame_count"]})
        (SAMPLE_DIR / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        unreal.log(f"GOBLIN_LOCO_IMPORT_AND_SAMPLE_OK clips={len(manifest['sampled'])}/{len(CLIP_SPECS)}")
    finally:
        actor_sub.destroy_actor(actor)


def main() -> None:
    skm = unreal.EditorAssetLibrary.load_asset(GOBLIN_MESH)
    if not isinstance(skm, unreal.SkeletalMesh) or not skm.skeleton:
        raise RuntimeError(f"Missing Goblin SkeletalMesh/Skeleton: {GOBLIN_MESH}")
    skel = skm.skeleton

    clips = {}
    for name, _, _, intervals in CLIP_SPECS:
        seq = import_fbx_anim_sequence(
            FBX_DIR / f"{name}.fbx",
            GOBLIN_ANIM_DIR,
            name,
            skel,
            retarget_source_mesh=skm,
            sample_rate=FPS,
            frame_range=(0, intervals),
            enable_root_motion=False,
            force_root_lock=True,
            convert_scene=True,
        )
        unreal.log(f"[GOBLIN_LOCO_IMPORT] {name:18s} len={seq.get_play_length():.4f}s")
        clips[name] = seq

    _bake_combat_hand_grip(clips, skm)
    _sample_candidate_set(skm, clips)


if __name__ == "__main__":
    main()
