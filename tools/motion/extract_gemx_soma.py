#!/usr/bin/env python3
"""
Ashen Spire — Local RTX 4080 NVIDIA GEM-X -> Canonical SOMA .npz Extractor
==========================================================================
1. Runs NVIDIA GEM-X `gem-infer motion-video` with `--camera-mode static` and
   `--postprocess` (Contact/IK ground alignment + smoothing) on one or more
   studio `.mp4` videos.
2. Evaluates exact IEEE float32 SOMA v0.3.3 forward kinematics via
   `SomaFixedGs1BodyAdapter` to obtain world-space 4x4 joint transforms and
   canonical bind-pose world 4x4 transforms.
3. Converts SOMA coordinates (Left=+X, Up=+Y, Fwd=+Z) into Ashen/Blender
   character coordinates (Right=+X, Fwd=+Y, Up=+Z) using the exact det=+1
   proper rotation C = [[-1,0,0],[0,0,1],[0,1,0]] and writes `<stem>_soma.npz`
   preserving ALL 77 SOMA joints (body + fingers + toes) for both Phase 2C
   (Rival Knight) and Phase 2D (canonical Mutable humanoid).
"""

from __future__ import annotations

import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

import numpy as np
import torch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))  # tools/
from ashen_paths import hidden_popen_kwargs, local_ai_repos  # noqa: E402  (ASHEN_LOCAL_AI_REPOS env var)

GEMX_ROOT = local_ai_repos() / "gem-x"
GEMX_CONFIG = GEMX_ROOT / "weights" / "body_video_native77.yaml"
SOMA_ASSETS = GEMX_ROOT / "assets" / "soma"
GEM_INFER = Path(sys.executable).parent / "gem-infer.exe"

# Exact det=+1 orthogonal basis change from SOMA (Left=+X, Up=+Y, Fwd=+Z)
# to Ashen/Blender (Right=+X, Fwd=+Y, Up=+Z):
#   x_ashen = -x_soma, y_ashen = +z_soma, z_ashen = +y_soma
C_SOMA_TO_ASHEN = np.array(
    [
        [-1.0, 0.0, 0.0, 0.0],
        [ 0.0, 0.0, 1.0, 0.0],
        [ 0.0, 1.0, 0.0, 0.0],
        [ 0.0, 0.0, 0.0, 1.0],
    ],
    dtype=np.float32,
)
C_INV = C_SOMA_TO_ASHEN.T  # Orthogonal: C^-1 = C^T


def convert_mats_soma_to_ashen(mats: np.ndarray) -> np.ndarray:
    """Similarity transform M_ashen = C @ M_soma @ C^T (preserves det=+1 rotations)."""
    return (C_SOMA_TO_ASHEN @ mats) @ C_INV


def run_gemx_infer(video_path: Path, pt_path: Path, camera_mode: str = "static", force: bool = False) -> None:
    if pt_path.exists() and not force:
        print(f"[GEM-X] Reusing existing {pt_path.name}", flush=True)
        return
    pt_path.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        str(GEM_INFER),
        "motion-video",
        "--task", "body",
        "--input", str(video_path.resolve()),
        "--config", str(GEMX_CONFIG.resolve()),
        "--camera-mode", camera_mode,
        "--postprocess",
        "--soma-assets", str(SOMA_ASSETS.resolve()),
        "--device", "cuda",
        "--output", str(pt_path.resolve()),
    ]
    print(f"[GEM-X] Inferring {video_path.name} -> {pt_path.name} (camera={camera_mode}, postprocess=ON)...", flush=True)
    t0 = time.time()
    proc = subprocess.run(cmd, cwd=str(GEMX_ROOT), **hidden_popen_kwargs())
    if proc.returncode != 0:
        raise RuntimeError(f"gem-infer failed ({proc.returncode}) on {video_path.name}")
    print(f"[GEM-X] Done {video_path.name} in {time.time() - t0:.1f}s", flush=True)


def export_soma_npz(pt_path: Path, npz_path: Path, adapter=None):
    from gem.common.soma import SomaFixedGs1BodyAdapter, SomaRuntimeConfig

    if adapter is None:
        adapter = SomaFixedGs1BodyAdapter(
            SomaRuntimeConfig(
                data_root=SOMA_ASSETS,
                device="cuda",
                lod="xlo",
                mode="warp",
                apply_correctives=False,
                enable_procedural_transforms=True,
                procedural_reference="runtime",
            )
        )

    prev_tf32 = torch.backends.cuda.matmul.allow_tf32
    torch.backends.cuda.matmul.allow_tf32 = False
    try:
        data = torch.load(str(pt_path), map_location="cuda", weights_only=False)
        params = data["pred_soma_params_global"]
        with torch.inference_mode():
            out = adapter(
                global_orient=params["global_orient"],
                body_pose=params["body_pose"],
                transl=params["transl"],
                identity_coeffs=params["identity_coeffs"],
                scale_params=params["scale_params"],
                pose2rot=True,
                return_joints_only=False,
            )
            rt = adapter.runtime
            all_names = list(rt.public_joint_names)
            all_parents = [int(p) for p in rt.public_joint_parent_ids.cpu().tolist()]

            # Canonical neutral bind pose world transforms
            rt.prepare_identity(
                identity_coeffs=torch.zeros(1, rt.identity_model.num_identity_coeffs, device="cuda"),
                scale_params=torch.zeros(1, len(rt.scale_param_names), device="cuda"),
            )
            bind_mats = rt.public_bind_transforms_world().detach().cpu().numpy()
            if bind_mats.ndim == 4:
                bind_mats = bind_mats[0]  # (78, 4, 4)

            # Frame world transforms
            world_mats = out["transforms"]
            if world_mats is None:
                raise RuntimeError("SomaFixedGs1BodyAdapter returned transforms=None")
            world_mats = world_mats[0].detach().cpu().numpy()  # (T, J, 4, 4)
            joints = out["joints"][0].detach().cpu().numpy()   # (T, 77, 3)

            # Align joint counts (public_joint_names has 78 incl. Root; pose output has 77 or 78)
            J = world_mats.shape[1]
            if J == len(all_names) - 1:
                names = all_names[1:]
                parents = [p - 1 for p in all_parents[1:]]
                bind_mats = bind_mats[1:]
            else:
                names = all_names[:J]
                parents = all_parents[:J]
                bind_mats = bind_mats[:J]

            # Convert both bind_world and world_mats into Ashen/Blender coords (Right=+X, Fwd=+Y, Up=+Z)
            bind_ashen = convert_mats_soma_to_ashen(bind_mats.astype(np.float32))
            world_ashen = convert_mats_soma_to_ashen(world_mats.astype(np.float32))

            logits = data.get("static_conf_logits")
            if logits is not None:
                contacts = torch.sigmoid(logits[0].float()).detach().cpu().numpy().astype(np.float32)
            else:
                contacts = np.zeros((world_ashen.shape[0], 6), dtype=np.float32)

            fps = float(data.get("fps", 30.0))
            if "timeline" in data and isinstance(data["timeline"], dict) and "fps" in data["timeline"]:
                fps = float(data["timeline"]["fps"])

            npz_path.parent.mkdir(parents=True, exist_ok=True)
            np.savez_compressed(
                str(npz_path),
                fps=np.array(fps, dtype=np.float32),
                joint_names=np.array(names, dtype=object),
                parents=np.array(parents, dtype=np.int32),
                bind_world=bind_ashen,
                world_mats=world_ashen,
                foot_contacts=contacts,
            )

            # Quick motion summary for diagnostics
            hips_idx = names.index("Hips")
            hips_xy = world_ashen[:, hips_idx, :2, 3]
            travel_xy = float(np.linalg.norm(hips_xy[-1] - hips_xy[0]))
            path_len = float(np.linalg.norm(np.diff(hips_xy, axis=0), axis=-1).sum())
            min_z = float(world_ashen[:, :, 2, 3].min())
            max_z = float(world_ashen[:, :, 2, 3].max())
            info = {
                "npz": str(npz_path),
                "frames": int(world_ashen.shape[0]),
                "fps": fps,
                "duration_s": round(world_ashen.shape[0] / max(1.0, fps), 2),
                "joints": int(J),
                "hips_net_travel_m": round(travel_xy, 3),
                "hips_path_len_m": round(path_len, 3),
                "z_range_m": [round(min_z, 3), round(max_z, 3)],
            }
            print(f"[SOMA-NPZ] {json.dumps(info)}", flush=True)
            return adapter, info
    finally:
        torch.backends.cuda.matmul.allow_tf32 = prev_tf32


def main() -> int:
    ap = argparse.ArgumentParser(description="Run GEM-X on studio videos and export canonical SOMA .npz")
    ap.add_argument("--video", type=Path, nargs="+", required=True)
    ap.add_argument("--out-dir", type=Path, required=True)
    ap.add_argument("--camera-mode", type=str, default="static")
    ap.add_argument("--force", action="store_true")
    args = ap.parse_args()

    adapter = None
    results = []
    for vid in args.video:
        stem = vid.stem
        pt_path = args.out_dir / f"{stem}_gemx.pt"
        npz_path = args.out_dir / f"{stem}_soma.npz"
        run_gemx_infer(vid, pt_path, camera_mode=args.camera_mode, force=args.force)
        adapter, info = export_soma_npz(pt_path, npz_path, adapter=adapter)
        results.append(info)

    summary_path = args.out_dir / "gemx_extraction_summary.json"
    summary_path.write_text(json.dumps(results, indent=2), encoding="utf-8")
    print(f"[DONE] Extracted {len(results)} clips -> {summary_path}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
