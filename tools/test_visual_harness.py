#!/usr/bin/env python3
"""
Fail-closed self-tests for tools/visual_harness.py (Tier 1 Unattended Visual Harness).

Proves:
  1. Pure-numpy separable 11x11 Gaussian SSIM == 1.0 on identical images and drops cleanly on noise/shift.
  2. SSIM fails closed on mismatched image dimensions (never resizes).
  3. Harness fails closed (non-zero / ok=False) when ANY preset PNG is missing.
  4. Harness fails closed when a measurement is NaN or missing.
  5. Harness flags SSIM regression as 'CHANGED' without modifying the read-only reference directory.
"""

from __future__ import annotations

import json
import sys
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import visual_harness as vh


def _make_pattern_image(path: Path, w: int = 128, h: int = 96, shift: int = 0, noise_std: float = 0.0) -> None:
    rng = np.random.default_rng(1337)
    yy, xx = np.mgrid[0:h, 0:w]
    r = ((xx + shift) * 2 + yy) % 256
    g = ((xx * 3 + yy * 2) % 256)
    b = ((xx + yy * 4) % 256)
    arr = np.stack([r, g, b], axis=-1).astype(np.float64)
    if noise_std > 0.0:
        arr = np.clip(arr + rng.normal(0.0, noise_std, size=arr.shape), 0.0, 255.0)
    Image.fromarray(arr.astype(np.uint8), mode="RGB").save(path)


def _write_fake_presets(path: Path) -> None:
    cfg = {
        "schema_version": 1,
        "map": "/Game/Maps/L_DungeonGym",
        "ssim_flag_threshold_placeholder": 0.95,
        "presets": [
            {"id": "p1", "filename": "p1.png", "camera_mode": "1p"},
            {"id": "p2", "filename": "p2.png", "camera_mode": "external"},
        ],
    }
    path.write_text(json.dumps(cfg, indent=2), encoding="utf-8")


def _write_fake_measurements(path: Path, bad_nan: bool = False) -> None:
    doc = {
        "mutable_active": True,
        "presets": [
            {
                "id": "p1",
                "camera_clearance_signed_cm": float("nan") if bad_nan else 19.5,
                "inside_mesh_rays": 1,
                "camera_pitch_deg": -60.0,
                "arm_world_pitch_deg": -4.2,
                "arm_vs_cam_pitch_deg": 55.8,
            },
            {
                "id": "p2",
                "camera_clearance_signed_cm": 180.0,
                "inside_mesh_rays": 0,
                "camera_pitch_deg": 0.0,
                "arm_world_pitch_deg": -3.0,
                "arm_vs_cam_pitch_deg": -3.0,
            },
        ],
    }
    path.write_text(json.dumps(doc, indent=2, allow_nan=True), encoding="utf-8")


def main() -> int:
    caught = 0
    with tempfile.TemporaryDirectory() as tmp_str:
        tmp = Path(tmp_str)
        presets_path = tmp / "presets.json"
        _write_fake_presets(presets_path)

        # 1. Pure-numpy SSIM sanity checks
        img_a = tmp / "a.png"
        img_b = tmp / "b.png"
        img_noisy = tmp / "noisy.png"
        img_small = tmp / "small.png"
        _make_pattern_image(img_a, 128, 96)
        _make_pattern_image(img_b, 128, 96)
        _make_pattern_image(img_noisy, 128, 96, noise_std=35.0)
        _make_pattern_image(img_small, 64, 48)

        ssim_same = vh.compute_ssim_files(img_a, img_b)
        assert abs(ssim_same - 1.0) < 1e-6, f"Identical SSIM should be 1.0, got {ssim_same}"
        ssim_diff = vh.compute_ssim_files(img_a, img_noisy)
        assert ssim_diff < 0.85, f"Noisy SSIM should drop well below 0.85, got {ssim_diff}"
        caught += 1

        # 2. Dimension mismatch fails closed
        dim_failed = False
        try:
            vh.compute_ssim_files(img_a, img_small)
        except ValueError:
            dim_failed = True
        assert dim_failed, "SSIM failed to reject mismatched image dimensions"
        caught += 1

        # 3. Missing shot PNG fails closed
        out_missing = tmp / "out_missing"
        out_missing.mkdir()
        _make_pattern_image(out_missing / "p1.png")
        _write_fake_measurements(out_missing / "visual_harness_measurements.json")
        ok, errs, _ = vh.grade_visual_harness(presets_path, out_missing)
        assert not ok and any("Missing or empty preset shot" in e for e in errs), f"Failed to catch missing shot: {errs}"
        caught += 1

        # 4. NaN measurement fails closed
        out_nan = tmp / "out_nan"
        out_nan.mkdir()
        _make_pattern_image(out_nan / "p1.png")
        _make_pattern_image(out_nan / "p2.png")
        _write_fake_measurements(out_nan / "visual_harness_measurements.json", bad_nan=True)
        ok, errs, _ = vh.grade_visual_harness(presets_path, out_nan)
        assert not ok and any("Invalid/NaN measurement" in e for e in errs), f"Failed to catch NaN measurement: {errs}"
        caught += 1

        # 5. Clean run with reference dir: identical p1 passes tolerance, noisy p2 flagged CHANGED, ref dir untouched
        out_ok = tmp / "out_ok"
        ref_dir = tmp / "refs"
        out_ok.mkdir()
        ref_dir.mkdir()
        _make_pattern_image(out_ok / "p1.png")
        _make_pattern_image(out_ok / "p2.png", noise_std=35.0)
        _write_fake_measurements(out_ok / "visual_harness_measurements.json")
        _make_pattern_image(ref_dir / "p1.png")
        _make_pattern_image(ref_dir / "p2.png")
        ref_p2_bytes_before = (ref_dir / "p2.png").read_bytes()

        ok, errs, data = vh.grade_visual_harness(presets_path, out_ok, ref_dir=ref_dir)
        assert ok, f"Valid harness grading unexpectedly failed: {errs}"
        assert any("p2: CHANGED" in f for f in data["ssim_flags"]), f"Expected p2 CHANGED flag: {data['ssim_flags']}"
        assert (ref_dir / "p2.png").read_bytes() == ref_p2_bytes_before, "Reference image was mutated!"
        assert Path(data["contact_sheet"]).is_file() and Path(data["report_md"]).is_file()
        caught += 1

    print(
        f"[VISUAL_HARNESS_TESTS] OK - {caught}/5 checks passed "
        f"(ssim_same={ssim_same:.4f}, ssim_noisy={ssim_diff:.4f}, missing-shot & NaN & dim-mismatch all failed closed)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
