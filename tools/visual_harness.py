#!/usr/bin/env python3
"""
Ashen Spire — Tier 1 Unattended Visual Harness (AGENTS.md).

Responsibilities:
  1. Optionally invoke UnrealEditor-Cmd to run `AshenPIE.VisualHarnessTier1` (real PIE, Mutable on).
  2. Fail closed if any preset PNG from Config/QA/visual_harness_presets.json is missing/empty
     or if visual_harness_measurements.json is missing/malformed/has NaNs.
  3. Compute pure-numpy separable 11x11 Gaussian perceptual SSIM (Wang et al.) against an
     optional read-only Hayden-approved reference directory (NEVER auto-approves or writes refs).
  4. Stitch a labeled contact sheet PNG and emit a concise one-page Markdown morning report.

Dependencies: Python stdlib + numpy + Pillow (no scipy or external packages). Zero machine-specific paths.
"""

from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np
from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[1]
DEFAULT_PRESETS = REPO_ROOT / "Config" / "QA" / "visual_harness_presets.json"


# ---------------------------------------------------------------------------
# Pure-NumPy Separable Gaussian Perceptual SSIM (Wang et al., valid windows)
# ---------------------------------------------------------------------------

def _gaussian_kernel_1d(size: int = 11, sigma: float = 1.5) -> np.ndarray:
    coords = np.arange(size, dtype=np.float64) - (size - 1) * 0.5
    k = np.exp(-(coords * coords) / (2.0 * sigma * sigma))
    k /= np.sum(k)
    return k


def _convolve2d_separable_valid(arr: np.ndarray, kernel_1d: np.ndarray) -> np.ndarray:
    """Separable 2D valid convolution using pure NumPy sliding windows (no scipy)."""
    k = len(kernel_1d)
    if arr.shape[0] < k or arr.shape[1] < k:
        raise ValueError(f"Image too small ({arr.shape}) for {k}x{k} SSIM window")
    # Horizontal pass -> (H, W - k + 1)
    h_win = np.lib.stride_tricks.sliding_window_view(arr, k, axis=1)
    horiz = np.tensordot(h_win, kernel_1d, axes=([-1], [0]))
    # Vertical pass -> (H - k + 1, W - k + 1)
    v_win = np.lib.stride_tricks.sliding_window_view(horiz, k, axis=0)
    return np.tensordot(v_win, kernel_1d, axes=([-1], [0]))


def image_to_luma_f64(img_path: Path) -> np.ndarray:
    with Image.open(img_path) as im:
        rgb = np.asarray(im.convert("RGB"), dtype=np.float64)
    return 0.299 * rgb[:, :, 0] + 0.587 * rgb[:, :, 1] + 0.114 * rgb[:, :, 2]


def compute_ssim_arrays(img_a: np.ndarray, img_b: np.ndarray, win_size: int = 11, sigma: float = 1.5) -> float:
    """
    Computes mean perceptual SSIM on two float64 2D luminance images [0..255].
    Fails closed (ValueError) if shapes differ. Never resizes.
    """
    if img_a.shape != img_b.shape:
        raise ValueError(f"SSIM image dimension mismatch: candidate={img_a.shape} vs ref={img_b.shape}")
    if img_a.ndim != 2:
        raise ValueError(f"SSIM expects 2D luminance arrays, got ndim={img_a.ndim}")

    k1d = _gaussian_kernel_1d(win_size, sigma)
    c1 = (0.01 * 255.0) ** 2
    c2 = (0.03 * 255.0) ** 2

    mu1 = _convolve2d_separable_valid(img_a, k1d)
    mu2 = _convolve2d_separable_valid(img_b, k1d)

    mu1_sq = mu1 * mu1
    mu2_sq = mu2 * mu2
    mu1_mu2 = mu1 * mu2

    sigma1_sq = np.maximum(0.0, _convolve2d_separable_valid(img_a * img_a, k1d) - mu1_sq)
    sigma2_sq = np.maximum(0.0, _convolve2d_separable_valid(img_b * img_b, k1d) - mu2_sq)
    sigma12 = _convolve2d_separable_valid(img_a * img_b, k1d) - mu1_mu2

    num = (2.0 * mu1_mu2 + c1) * (2.0 * sigma12 + c2)
    den = (mu1_sq + mu2_sq + c1) * (sigma1_sq + sigma2_sq + c2)
    ssim_map = num / den
    val = float(np.mean(ssim_map))
    if not math.isfinite(val):
        raise ValueError("Non-finite SSIM computed")
    return val


def compute_ssim_files(candidate_path: Path, reference_path: Path) -> float:
    return compute_ssim_arrays(image_to_luma_f64(candidate_path), image_to_luma_f64(reference_path))


# ---------------------------------------------------------------------------
# Contact Sheet + One-Page Morning Report Generator
# ---------------------------------------------------------------------------

def build_contact_sheet(
    presets: Sequence[dict],
    output_dir: Path,
    measurements_by_id: Dict[str, dict],
    ssim_by_id: Dict[str, Optional[float]],
    sheet_path: Path,
) -> Path:
    tile_w, tile_h = 640, 360
    header_h = 34
    cols = 2
    rows = max(1, math.ceil(len(presets) / cols))
    gap = 12
    canvas_w = cols * tile_w + (cols + 1) * gap
    canvas_h = rows * (tile_h + header_h) + (rows + 1) * gap + 40

    sheet = Image.new("RGB", (canvas_w, canvas_h), (16, 20, 26))
    draw = ImageDraw.Draw(sheet)
    font_title = ImageFont.load_default(size=18)
    font_label = ImageFont.load_default(size=13)

    draw.text((gap, 10), "Ashen Spire - Tier 1 Visual Harness Contact Sheet (Real PIE)", fill=(235, 240, 248), font=font_title)

    for idx, preset in enumerate(presets):
        pid = preset["id"]
        shot_path = output_dir / preset["filename"]
        col = idx % cols
        row = idx // cols
        x0 = gap + col * (tile_w + gap)
        y0 = 40 + gap + row * (tile_h + header_h + gap)

        meas = measurements_by_id.get(pid, {})
        clr = meas.get("camera_clearance_signed_cm")
        arm_d = meas.get("arm_vs_cam_pitch_deg")
        ssim_v = ssim_by_id.get(pid)

        parts = [pid]
        if clr is not None:
            parts.append(f"clr={clr:.1f}cm")
        if arm_d is not None and preset.get("camera_mode") == "1p":
            parts.append(f"arm-cam={arm_d:+.1f}deg")
        if ssim_v is not None:
            parts.append(f"SSIM={ssim_v:.4f}")
        label = " | ".join(parts)

        draw.rectangle([x0, y0, x0 + tile_w, y0 + header_h], fill=(28, 34, 44))
        draw.text((x0 + 8, y0 + 9), label, fill=(225, 232, 242), font=font_label)

        with Image.open(shot_path) as im:
            resized = im.convert("RGB").resize((tile_w, tile_h), Image.Resampling.LANCZOS)
            sheet.paste(resized, (x0, y0 + header_h))

    sheet_path.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(sheet_path)
    return sheet_path


def grade_visual_harness(
    presets_path: Path,
    output_dir: Path,
    ref_dir: Optional[Path] = None,
    ssim_threshold: Optional[float] = None,
) -> Tuple[bool, List[str], Dict[str, object]]:
    """
    Grades a Tier 1 Visual Harness output directory fail-closed.
    Returns (ok, errors, report_data). Writes contact sheet + morning report markdown when shots exist.
    """
    errors: List[str] = []
    if not presets_path.is_file():
        return False, [f"Presets file missing: {presets_path}"], {}

    cfg = json.loads(presets_path.read_text(encoding="utf-8"))
    presets = cfg.get("presets", [])
    if not presets:
        return False, ["Presets manifest contains zero presets"], {}

    threshold = ssim_threshold if ssim_threshold is not None else float(cfg.get("ssim_flag_threshold_placeholder", 0.95))

    # 1. Verify EVERY preset screenshot exists and is a readable non-empty image (fail closed!)
    for p in presets:
        shot = output_dir / p["filename"]
        if not shot.is_file() or shot.stat().st_size == 0:
            errors.append(f"Missing or empty preset shot: {shot}")
            continue
        try:
            with Image.open(shot) as im:
                if im.width <= 0 or im.height <= 0:
                    errors.append(f"Zero-dimension preset shot: {shot}")
        except Exception as exc:
            errors.append(f"Corrupt preset shot {shot}: {exc}")

    # 2. Load and validate measurements JSON
    meas_path = output_dir / "visual_harness_measurements.json"
    measurements_by_id: Dict[str, dict] = {}
    meas_doc: dict = {}
    if not meas_path.is_file():
        errors.append(f"Missing measurements JSON: {meas_path}")
    else:
        try:
            meas_doc = json.loads(meas_path.read_text(encoding="utf-8"))
            for row in meas_doc.get("presets", []):
                pid = row.get("id")
                if pid:
                    measurements_by_id[pid] = row
        except Exception as exc:
            errors.append(f"Malformed measurements JSON {meas_path}: {exc}")

    for p in presets:
        pid = p["id"]
        if pid not in measurements_by_id:
            errors.append(f"Missing measurement row for preset '{pid}'")
            continue
        row = measurements_by_id[pid]
        for key in ("camera_clearance_signed_cm", "camera_pitch_deg", "arm_world_pitch_deg", "arm_vs_cam_pitch_deg"):
            val = row.get(key)
            if val is None or not isinstance(val, (int, float)) or not math.isfinite(val):
                errors.append(f"Invalid/NaN measurement '{key}' on preset '{pid}': {val}")

    # 3. Compute perceptual SSIM diffs against optional read-only reference directory
    ssim_by_id: Dict[str, Optional[float]] = {}
    ssim_flags: List[str] = []
    if ref_dir is not None and not errors:
        for p in presets:
            pid = p["id"]
            ref_img = ref_dir / p["filename"]
            cand_img = output_dir / p["filename"]
            if not ref_img.is_file():
                ssim_by_id[pid] = None
                ssim_flags.append(f"{pid}: NO_REFERENCE (needs Hayden promotion)")
                continue
            try:
                score = compute_ssim_files(cand_img, ref_img)
                ssim_by_id[pid] = score
                if score < threshold:
                    ssim_flags.append(f"{pid}: CHANGED (SSIM={score:.4f} < {threshold:.2f}, needs Hayden)")
            except Exception as exc:
                errors.append(f"SSIM comparison failed for '{pid}': {exc}")
                ssim_by_id[pid] = None
    else:
        for p in presets:
            ssim_by_id[p["id"]] = None

    if errors:
        return False, errors, {"errors": errors}

    # 4. Stitch contact sheet & write one-page Markdown report
    sheet_path = output_dir / "visual_harness_contact_sheet.png"
    build_contact_sheet(presets, output_dir, measurements_by_id, ssim_by_id, sheet_path)

    report_path = output_dir / "visual_harness_report.md"
    lines = [
        "# Tier 1 Visual Harness Report",
        "",
        f"- **Map:** `{cfg.get('map', 'unknown')}` | **Presets:** `{len(presets)}/{len(presets)}` captured | **Mutable active:** `{meas_doc.get('mutable_active', 'unknown')}`",
        f"- **Contact sheet:** `{sheet_path.name}`",
        f"- **Reference dir:** `{ref_dir}`" if ref_dir else "- **Reference dir:** none (no Hayden-approved baseline supplied; SSIM skipped)",
        "",
        "## Raw Measurements (No Invented Arm Threshold)",
        "",
        "| Preset | Mode | Cam Pitch | Arm World Pitch | Arm vs Cam Delta | Signed Clearance | Inside Rays | SSIM vs Ref | Status |",
        "|---|---|---:|---:|---:|---:|---:|---:|---|",
    ]
    for p in presets:
        pid = p["id"]
        m = measurements_by_id[pid]
        s = ssim_by_id.get(pid)
        ssim_str = f"{s:.4f}" if s is not None else "n/a"
        if s is None:
            status = "Unverified (no ref)"
        elif s < threshold:
            status = "CHANGED - needs Hayden"
        else:
            status = "Within tolerance (needs Hayden for new visuals)"
        lines.append(
            f"| `{pid}` | `{p.get('camera_mode')}` | {m['camera_pitch_deg']:.1f} deg | "
            f"{m['arm_world_pitch_deg']:.1f} deg | {m['arm_vs_cam_pitch_deg']:+.1f} deg | "
            f"{m['camera_clearance_signed_cm']:.2f} cm | {m.get('inside_mesh_rays', 'n/a')}/26 | "
            f"{ssim_str} | {status} |"
        )

    lines.extend([
        "",
        "## Golden-Diff Flags",
        *(["- " + f for f in ssim_flags] if ssim_flags else ["- None (or no reference dir provided)."]),
        "",
        "## Not Checked",
        "- Visual taste/aesthetics (only Hayden signs off as `Hayden-approved` in live PIE).",
        "- AI critic (Tier 3 disabled by default per `AGENTS.md`).",
        "",
    ])
    report_path.write_text("\n".join(lines), encoding="utf-8")

    return True, [], {
        "presets_count": len(presets),
        "contact_sheet": str(sheet_path),
        "report_md": str(report_path),
        "measurements": measurements_by_id,
        "ssim": ssim_by_id,
        "ssim_flags": ssim_flags,
    }


def run_ue_harness() -> int:
    """Invokes UnrealEditor-Cmd to run AshenPIE.VisualHarnessTier1 using central UE5_ROOT config."""
    ue5_root = os.environ.get("UE5_ROOT")
    if not ue5_root:
        # Resolve from tools/AshenEnv.ps1 via PowerShell if not already exported
        probe = subprocess.run(
            ["powershell", "-NoProfile", "-Command", ". ./tools/AshenEnv.ps1; Get-AshenEditorCmd"],
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
            check=False,
        )
        editor_cmd = probe.stdout.strip().splitlines()[-1] if probe.returncode == 0 and probe.stdout.strip() else ""
    else:
        editor_cmd = str(Path(ue5_root) / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe")

    if not editor_cmd or not Path(editor_cmd).is_file():
        print(f"[VISUAL_HARNESS] FAIL: UnrealEditor-Cmd.exe not found (resolved: '{editor_cmd}')", file=sys.stderr)
        return 1

    uproj = REPO_ROOT / "AshenSpire.uproject"
    log_path = REPO_ROOT / "Saved" / "Logs" / "visual_harness_tier1.log"
    if log_path.exists():
        log_path.unlink()

    cmd = [
        editor_cmd,
        str(uproj),
        "-unattended",
        "-nop4",
        "-nosplash",
        "-NoSound",
        "-NoVerifyGC",
        "-ResX=1280",
        "-ResY=720",
        "-ExecCmds=Automation RunTests AshenPIE.VisualHarnessTier1;Quit",
        f"-AbsLog={log_path}",
    ]
    proc = subprocess.run(cmd, cwd=REPO_ROOT, check=False)
    if proc.returncode != 0:
        print(f"[VISUAL_HARNESS] FAIL: UnrealEditor-Cmd exited {proc.returncode} (see {log_path})", file=sys.stderr)
        return proc.returncode
    return 0


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Ashen Spire Tier 1 Unattended Visual Harness")
    parser.add_argument("--presets", type=Path, default=DEFAULT_PRESETS)
    parser.add_argument("--output-dir", type=Path, default=REPO_ROOT / "Saved" / "QA" / "VisualHarness")
    parser.add_argument("--ref-dir", type=Path, default=None, help="Optional read-only Hayden-approved reference PNG dir")
    parser.add_argument("--ssim-threshold", type=float, default=None)
    parser.add_argument("--run-ue", action="store_true", help="Run AshenPIE.VisualHarnessTier1 via UnrealEditor-Cmd first")
    args = parser.parse_args(argv)

    if args.run_ue:
        rc = run_ue_harness()
        if rc != 0:
            return rc

    ok, errors, data = grade_visual_harness(
        presets_path=args.presets,
        output_dir=args.output_dir,
        ref_dir=args.ref_dir,
        ssim_threshold=args.ssim_threshold,
    )
    if not ok:
        print(f"[VISUAL_HARNESS] FAIL ({len(errors)} error(s)):", file=sys.stderr)
        for e in errors:
            print(f"  - {e}", file=sys.stderr)
        return 1

    print(
        f"[VISUAL_HARNESS] Checked - {data['presets_count']} presets graded, "
        f"flags={len(data['ssim_flags'])}, sheet={data['contact_sheet']}, report={data['report_md']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
