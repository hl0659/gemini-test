"""
Ashen Spire — Deterministic Exposure, Clipping & Temporal Motion Health Gate
============================================================================
Analyzes either:
  - A directory of captured still PNGs (--stills <dir>)
  - A sequence of video frames (--frames <dir>) for an animated .mp4 clip

Outputs compact JSON telemetry + deterministic PASS/WARN/FAIL checks:
  - Exposure/Luminance: mean_luma, p50_luma, p95_luma, p99_luma, pct_clipped_white, pct_crushed_black
  - Temporal Motion (video mode): min_frame_delta, mean_frame_delta, frozen_frame_count,
    longest_freeze_run, loop_seam_delta -> catches frozen animations / dead shaders automatically!
"""

import argparse
import glob
import json
import os
import sys
import numpy as np
from PIL import Image


def load_luma(path: str) -> np.ndarray:
    arr = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32) / 255.0
    return 0.2126 * arr[:, :, 0] + 0.7152 * arr[:, :, 1] + 0.0722 * arr[:, :, 2]


def analyze_stills(stills_dir: str) -> dict:
    pngs = sorted(glob.glob(os.path.join(stills_dir, "*.png")))
    shots = {}
    warnings = []
    for fp in pngs:
        name = os.path.basename(fp)
        luma = load_luma(fp)
        mean_l = float(luma.mean())
        p50 = float(np.percentile(luma, 50))
        p95 = float(np.percentile(luma, 95))
        p99 = float(np.percentile(luma, 99))
        clipped = float((luma >= 0.985).mean() * 100.0)
        crushed = float((luma <= 0.012).mean() * 100.0)
        shots[name] = {
            "mean_luma": round(mean_l, 4),
            "p50_luma": round(p50, 4),
            "p95_luma": round(p95, 4),
            "p99_luma": round(p99, 4),
            "pct_clipped_white": round(clipped, 2),
            "pct_crushed_black": round(crushed, 2),
        }
        if clipped > 6.0:
            warnings.append(f"{name}: highlight clipping {clipped:.1f}% (>6%)")
        if mean_l < 0.004:
            warnings.append(f"{name}: nearly pitch-black frame (mean_luma={mean_l:.4f})")
    return {"mode": "stills", "count": len(pngs), "shots": shots, "warnings": warnings, "gate_pass": len(pngs) > 0}


def analyze_video_frames(frames_dir: str, pattern: str = "f_*.png", freeze_thresh: float = 0.0004) -> dict:
    pngs = sorted(glob.glob(os.path.join(frames_dir, pattern)))
    if len(pngs) < 2:
        return {"mode": "video", "count": len(pngs), "gate_pass": False, "warnings": ["Too few frames for motion analysis"]}

    lumas = [load_luma(p) for p in pngs]
    deltas = []
    p99_deltas = []
    frozen_frames = 0
    cur_run = 0
    longest_run = 0

    for i in range(1, len(lumas)):
        diff = np.abs(lumas[i] - lumas[i - 1])
        d_mean = float(diff.mean())
        d_p99 = float(np.percentile(diff, 99))
        deltas.append(d_mean)
        p99_deltas.append(d_p99)
        if d_mean < freeze_thresh and d_p99 < freeze_thresh * 8.0:
            frozen_frames += 1
            cur_run += 1
            longest_run = max(longest_run, cur_run)
        else:
            cur_run = 0

    seam_delta = float(np.abs(lumas[-1] - lumas[0]).mean())
    mid = lumas[len(lumas) // 2]
    mean_l = float(mid.mean())
    p99_l = float(np.percentile(mid, 99))
    clipped = float((mid >= 0.985).mean() * 100.0)
    crushed = float((mid <= 0.012).mean() * 100.0)

    warnings = []
    if longest_run >= 4:
        warnings.append(f"FROZEN_ANIMATION: {longest_run} consecutive static frames detected")
    if clipped > 8.0:
        warnings.append(f"HIGHLIGHT_CLIP: {clipped:.1f}% pixels >= 0.985 luma")

    return {
        "mode": "video",
        "frame_count": len(pngs),
        "mid_frame_exposure": {
            "mean_luma": round(mean_l, 4),
            "p99_luma": round(p99_l, 4),
            "pct_clipped_white": round(clipped, 2),
            "pct_crushed_black": round(crushed, 2),
        },
        "temporal_motion": {
            "min_frame_delta": round(min(deltas), 5),
            "mean_frame_delta": round(float(np.mean(deltas)), 5),
            "mean_p99_delta": round(float(np.mean(p99_deltas)), 5),
            "frozen_frame_count": frozen_frames,
            "longest_freeze_run": longest_run,
            "loop_seam_delta": round(seam_delta, 5),
        },
        "warnings": warnings,
        "gate_pass": longest_run < 4,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stills", help="Directory of still PNG captures")
    ap.add_argument("--frames", help="Directory of sequential video frames")
    ap.add_argument("--pattern", default="f_*.png", help="Glob pattern for video frames")
    ap.add_argument("--out", required=True, help="Output JSON report path")
    args = ap.parse_args()

    if args.frames:
        report = analyze_video_frames(args.frames, args.pattern)
    elif args.stills:
        report = analyze_stills(args.stills)
    else:
        raise RuntimeError("Specify either --stills or --frames")

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    status = "PASS" if report.get("gate_pass") else "FAIL"
    print(f"[QA_HEALTH] {status} -> {args.out} (warnings={len(report.get('warnings', []))})")
    for w in report.get("warnings", []):
        print(f"  [QA_WARN] {w}")
    if not report.get("gate_pass"):
        sys.exit(2)


if __name__ == "__main__":
    main()
