#!/usr/bin/env python3
"""
Ashen Spire — Local RTX 4080 NVIDIA Kimodo-SOMA-RP-v1 Batch Motion Generator
============================================================================
Loads NVIDIA `Kimodo-SOMA-RP-v1` ONCE with `TEXT_ENCODER_DEVICE=cpu` (<3 GB VRAM
on RTX 4080), generates one or more humanoid combat/locomotion motions with
Kimodo's built-in foot-skating post-processing enabled, and exports BOTH:
  1. Canonical Ashen-coord 77-joint SOMA `.npz` (`<name>_soma.npz`) compatible
     1:1 with `tools/blender/retarget_soma_to_knight.py` (and future Phase 2D
     full-finger Mutable humanoid rigs!)
  2. Standard T-pose `.bvh` archive (`<name>.bvh`).
"""

from __future__ import annotations

import argparse
import json
import os
import sys
import time
from pathlib import Path
from typing import Any

# Offload Llama-3-8B text encoder to CPU RAM BEFORE importing kimodo/torch!
os.environ["TEXT_ENCODER_DEVICE"] = "cpu"
os.environ["HF_HUB_DISABLE_SYMLINKS_WARNING"] = "1"

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

KIMODO_REPO = local_ai_repos() / "kimodo"
if str(KIMODO_REPO) not in sys.path:
    sys.path.insert(0, str(KIMODO_REPO))

from kimodo import load_model  # noqa: E402
from kimodo.exports.bvh import save_motion_bvh  # noqa: E402
from kimodo.skeleton import SOMASkeleton30, global_rots_to_local_rots  # noqa: E402
from kimodo.tools import seed_everything  # noqa: E402

# Exact det=+1 basis change from SOMA (Left=+X, Up=+Y, Fwd=+Z)
# to Ashen/Blender (Right=+X, Fwd=+Y, Up=+Z):
C_SOMA_TO_ASHEN = np.array(
    [
        [-1.0, 0.0, 0.0, 0.0],
        [ 0.0, 0.0, 1.0, 0.0],
        [ 0.0, 1.0, 0.0, 0.0],
        [ 0.0, 0.0, 0.0, 1.0],
    ],
    dtype=np.float32,
)
C_INV = C_SOMA_TO_ASHEN.T


def convert_mats_soma_to_ashen(mats: np.ndarray) -> np.ndarray:
    return (C_SOMA_TO_ASHEN @ mats) @ C_INV


def build_bind_world_ashen(skel77) -> tuple[list[str], list[int], np.ndarray]:
    names = list(skel77.bone_order_names)
    parents = [-1 if skel77.bone_parents[n] is None else int(skel77.bone_index[skel77.bone_parents[n]]) for n in names]
    nj = skel77.neutral_joints.detach().cpu().numpy().astype(np.float32)  # (77, 3), Hips at (0,0,0)
    # Shift neutral_joints up so lowest foot/toe sits at Y=0 in SOMA space
    floor_y = float(nj[:, 1].min())
    nj_grounded = nj.copy()
    nj_grounded[:, 1] -= floor_y

    J = len(names)
    bind_soma = np.repeat(np.eye(4, dtype=np.float32)[None, :, :], J, axis=0)
    bind_soma[:, :3, 3] = nj_grounded
    bind_ashen = convert_mats_soma_to_ashen(bind_soma)
    return names, parents, bind_ashen


def main() -> int:
    ap = argparse.ArgumentParser(description="Batch generate Kimodo-SOMA-RP-v1 knight motions locally")
    ap.add_argument("--manifest", type=Path, required=True)
    ap.add_argument("--model", type=str, default="Kimodo-SOMA-RP-v1")
    ap.add_argument("--steps", type=int, default=100)
    ap.add_argument("--force", action="store_true")
    args = ap.parse_args()

    jobs: list[dict[str, Any]] = json.loads(args.manifest.read_text(encoding="utf-8"))
    device = "cuda:0" if torch.cuda.is_available() else "cpu"

    t_load = time.time()
    print(f"[KIMODO] Loading {args.model} on {device} (TEXT_ENCODER_DEVICE=cpu)...", flush=True)
    model, resolved = load_model(args.model, device=device, default_family="Kimodo", return_resolved_name=True)
    print(f"[KIMODO] Loaded {resolved} (fps={model.fps}) in {time.time() - t_load:.1f}s", flush=True)

    skel = model.skeleton
    skel77 = skel.somaskel77.to(device) if isinstance(skel, SOMASkeleton30) else skel
    names, parents, bind_ashen = build_bind_world_ashen(skel77)

    results = []
    for job in jobs:
        name = job["name"]
        prompt = job["prompt"]
        duration = float(job["duration"])
        seed = int(job.get("seed", 42))
        out_dir = Path(job["out_dir"])
        out_dir.mkdir(parents=True, exist_ok=True)
        npz_path = out_dir / f"{name}_soma.npz"
        bvh_path = out_dir / f"{name}.bvh"

        if npz_path.exists() and not args.force:
            print(f"[KIMODO] Reusing existing {npz_path.name}", flush=True)
            results.append({"name": name, "npz": str(npz_path), "reused": True})
            continue

        t0 = time.time()
        seed_everything(seed)
        num_frames = [max(15, int(round(duration * model.fps)))]
        print(f"[KIMODO] Generating {name} ({duration:.2f}s = {num_frames[0]}f, seed={seed})...", flush=True)
        try:
            import motion_correction  # noqa: F401
            use_pp = True
        except ImportError:
            use_pp = False
        out = model(
            [prompt],
            num_frames,
            constraint_lst=[],
            num_denoising_steps=int(job.get("steps", args.steps)),
            num_samples=1,
            multi_prompt=True,
            post_processing=use_pp,
            return_numpy=True,
        )

        posed_joints = out["posed_joints"][0].astype(np.float32)       # (T, 77, 3)
        global_rots = out["global_rot_mats"][0].astype(np.float32)     # (T, 77, 3, 3)
        contacts = out.get("foot_contacts")
        if contacts is not None:
            contacts = contacts[0].astype(np.float32)
        else:
            contacts = np.zeros((posed_joints.shape[0], 6), dtype=np.float32)

        T, J = posed_joints.shape[:2]
        world_soma = np.repeat(np.eye(4, dtype=np.float32)[None, None, :, :], T, axis=0)
        world_soma = np.repeat(world_soma, J, axis=1)
        world_soma[:, :, :3, :3] = global_rots
        world_soma[:, :, :3, 3] = posed_joints
        world_ashen = convert_mats_soma_to_ashen(world_soma)

        np.savez_compressed(
            str(npz_path),
            fps=np.array(float(model.fps), dtype=np.float32),
            joint_names=np.array(names, dtype=object),
            parents=np.array(parents, dtype=np.int32),
            bind_world=bind_ashen,
            world_mats=world_ashen,
            foot_contacts=contacts,
        )

        # Optional archival BVH (skip cleanly if bvhio not installed)
        bvh_saved = None
        try:
            import bvhio  # noqa: F401
            j_pos_t = torch.from_numpy(posed_joints).to(device)
            j_rot_t = torch.from_numpy(global_rots).to(device)
            local_rot_mats = global_rots_to_local_rots(j_rot_t, skel77)
            root_positions = j_pos_t[:, skel77.root_idx, :]
            save_motion_bvh(
                str(bvh_path),
                local_rot_mats,
                root_positions,
                skeleton=skel77,
                fps=model.fps,
                standard_tpose=True,
            )
            bvh_saved = str(bvh_path)
        except ImportError:
            pass

        hips_idx = names.index("Hips")
        hips_xy = world_ashen[:, hips_idx, :2, 3]
        net_travel = float(np.linalg.norm(hips_xy[-1] - hips_xy[0]))
        path_len = float(np.linalg.norm(np.diff(hips_xy, axis=0), axis=-1).sum())
        info = {
            "name": name,
            "npz": str(npz_path),
            "bvh": bvh_saved,
            "frames": int(T),
            "fps": float(model.fps),
            "elapsed_s": round(time.time() - t0, 1),
            "hips_net_travel_m": round(net_travel, 3),
            "hips_path_len_m": round(path_len, 3),
            "z_range_m": [round(float(world_ashen[:, :, 2, 3].min()), 3), round(float(world_ashen[:, :, 2, 3].max()), 3)],
        }
        print(f"[KIMODO] DONE {json.dumps(info)}", flush=True)
        results.append(info)

    summary_path = Path(jobs[0]["out_dir"]) / "kimodo_summary.json"
    summary_path.write_text(json.dumps(results, indent=2), encoding="utf-8")
    print(f"[KIMODO ALL DONE] {len(results)} clips -> {summary_path}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
