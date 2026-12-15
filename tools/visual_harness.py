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
  5. (--anim-slop) Animation slop gate, phase A: sample clips headless (tools/ue5_sample_anim_clips.py), grade them
     with tools/anim_slop_metrics.py against Config/QA/anim_slop_thresholds.json, and merge the per-clip table into
     the same morning report. Any FAIL, missing clip or NaN exits non-zero.
  6. (--anim-audit) Report-only audit of every clip in presets anim_slop.audit_sets: the slop gate table (value next
     to threshold, PASS/WARN/FAIL) plus the WARN-only weight metrics and their per-label summary, written to
     Saved/QA/anim_audit_table.md and Saved/QA/anim_weight_table.md. A FAIL verdict does not fail the run; a missing
     clip, sampler error, NaN or zero clips still does (exit 1).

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
sys.path.insert(0, str(REPO_ROOT / "tools"))
from ashen_paths import hidden_popen_kwargs, ue_polite_kwargs  # noqa: E402  (hidden + BelowNormal UE launches)
DEFAULT_PRESETS = REPO_ROOT / "Config" / "QA" / "visual_harness_presets.json"
DEFAULT_ANIM_THRESHOLDS = REPO_ROOT / "Config" / "QA" / "anim_slop_thresholds.json"
ANIM_SAMPLER = REPO_ROOT / "tools" / "ue5_sample_anim_clips.py"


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

def _fit_preserve_aspect(im: Image.Image, box_w: int, box_h: int) -> Image.Image:
    src = im.convert("RGB")
    scale = min(box_w / max(1, src.width), box_h / max(1, src.height))
    nw = max(1, int(round(src.width * scale)))
    nh = max(1, int(round(src.height * scale)))
    resized = src.resize((nw, nh), Image.Resampling.LANCZOS)
    canvas = Image.new("RGB", (box_w, box_h), (10, 12, 16))
    canvas.paste(resized, ((box_w - nw) // 2, (box_h - nh) // 2))
    return canvas


def build_contact_sheet(
    presets: Sequence[dict],
    output_dir: Path,
    measurements_by_id: Dict[str, dict],
    ssim_by_id: Dict[str, Optional[float]],
    sheet_path: Path,
    ref_dir: Optional[Path] = None,
) -> Path:
    tile_w, tile_h = 640, 360
    header_h = 34
    gap = 12
    font_title = ImageFont.load_default(size=18)
    font_label = ImageFont.load_default(size=13)

    if ref_dir is not None:
        # AGENTS.md format: before (Reference) | after (Candidate) per preset row
        rows = max(1, len(presets))
        canvas_w = 2 * tile_w + 3 * gap
        canvas_h = rows * (tile_h + header_h) + (rows + 1) * gap + 40
        sheet = Image.new("RGB", (canvas_w, canvas_h), (16, 20, 26))
        draw = ImageDraw.Draw(sheet)
        draw.text((gap, 10), "Ashen Spire - Tier 1 Visual Harness (BEFORE Reference | AFTER Candidate)", fill=(235, 240, 248), font=font_title)

        for idx, preset in enumerate(presets):
            pid = preset["id"]
            shot_path = output_dir / preset["filename"]
            ref_path = ref_dir / preset["filename"]
            y0 = 40 + gap + idx * (tile_h + header_h + gap)
            meas = measurements_by_id.get(pid, {})
            clr = meas.get("camera_clearance_signed_cm")
            arm_d = meas.get("arm_vs_cam_pitch_deg")
            ssim_v = ssim_by_id.get(pid)

            left_x = gap
            right_x = gap * 2 + tile_w
            draw.rectangle([left_x, y0, left_x + tile_w, y0 + header_h], fill=(28, 34, 44))
            draw.text((left_x + 8, y0 + 9), f"BEFORE (Ref): {pid}", fill=(190, 205, 220), font=font_label)
            if ref_path.is_file():
                with Image.open(ref_path) as im_ref:
                    sheet.paste(_fit_preserve_aspect(im_ref, tile_w, tile_h), (left_x, y0 + header_h))
            else:
                draw.rectangle([left_x, y0 + header_h, left_x + tile_w, y0 + header_h + tile_h], fill=(24, 24, 30))
                draw.text((left_x + 20, y0 + header_h + 20), "NO REFERENCE PROMOTED", fill=(240, 180, 80), font=font_label)

            parts = [f"AFTER: {pid}"]
            if clr is not None:
                parts.append(f"clr={clr:.1f}cm")
            if arm_d is not None and preset.get("camera_mode") == "1p":
                parts.append(f"arm_cam={arm_d:+.1f}deg")
            if ssim_v is not None:
                parts.append(f"SSIM={ssim_v:.4f}")
            draw.rectangle([right_x, y0, right_x + tile_w, y0 + header_h], fill=(28, 34, 44))
            draw.text((right_x + 8, y0 + 9), " | ".join(parts), fill=(225, 232, 242), font=font_label)
            with Image.open(shot_path) as im_cand:
                sheet.paste(_fit_preserve_aspect(im_cand, tile_w, tile_h), (right_x, y0 + header_h))
    else:
        cols = 2
        rows = max(1, math.ceil(len(presets) / cols))
        canvas_w = cols * tile_w + (cols + 1) * gap
        canvas_h = rows * (tile_h + header_h) + (rows + 1) * gap + 40
        sheet = Image.new("RGB", (canvas_w, canvas_h), (16, 20, 26))
        draw = ImageDraw.Draw(sheet)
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

            parts = [pid]
            if clr is not None:
                parts.append(f"clr={clr:.1f}cm")
            if arm_d is not None and preset.get("camera_mode") == "1p":
                parts.append(f"arm_cam={arm_d:+.1f}deg")
            draw.rectangle([x0, y0, x0 + tile_w, y0 + header_h], fill=(28, 34, 44))
            draw.text((x0 + 8, y0 + 9), " | ".join(parts), fill=(225, 232, 242), font=font_label)
            with Image.open(shot_path) as im:
                sheet.paste(_fit_preserve_aspect(im, tile_w, tile_h), (x0, y0 + header_h))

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

    # 0. Validate optional reference directory fail-closed (never silently accept typo or output_dir == ref_dir)
    if ref_dir is not None:
        if not ref_dir.is_dir():
            errors.append(f"Reference directory does not exist: {ref_dir}")
        elif output_dir.exists() and ref_dir.resolve() == output_dir.resolve():
            errors.append(f"Reference directory must be distinct from output_dir (ref={ref_dir})")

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
            if meas_doc.get("mutable_active") is not True:
                errors.append(f"Mutable runtime was not active (mutable_active={meas_doc.get('mutable_active')})")
            if meas_doc.get("shots_missing", 0) != 0:
                errors.append(f"Measurements JSON reports shots_missing={meas_doc.get('shots_missing')}")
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
            if val is None or isinstance(val, bool) or not isinstance(val, (int, float)) or not math.isfinite(val):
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
    build_contact_sheet(presets, output_dir, measurements_by_id, ssim_by_id, sheet_path, ref_dir=ref_dir)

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


def verify_ue_harness_log(log_path: Path) -> Tuple[bool, str]:
    """Fail-closed UE automation log verification (UnrealEditor-Cmd can exit 0 even on test failure)."""
    if not log_path.is_file():
        return False, f"UE automation log missing: {log_path}"
    text = log_path.read_text(encoding="utf-8", errors="replace")
    if "Result={Fail}" in text:
        return False, f"AshenPIE.VisualHarnessTier1 reported Result={{Fail}} in {log_path}"
    if "Result={Success}" not in text or "Path={AshenPIE.VisualHarnessTier1}" not in text:
        return False, f"AshenPIE.VisualHarnessTier1 did not report Result={{Success}} in {log_path}"
    return True, "Result={Success}"


def _resolve_editor_cmd() -> str:
    ue5_root = os.environ.get("UE5_ROOT")
    if ue5_root:
        return str(Path(ue5_root) / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe")
    probe = subprocess.run(
        ["powershell", "-NoProfile", "-Command", ". ./tools/AshenEnv.ps1; Get-AshenEditorCmd"],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        check=False, **hidden_popen_kwargs()
    )
    return probe.stdout.strip().splitlines()[-1] if probe.returncode == 0 and probe.stdout.strip() else ""


def run_ue_harness(output_dir: Path) -> int:
    """Wipes output_dir BEFORE launch, runs AshenPIE.VisualHarnessTier1, and verifies Result={Success} in the log."""
    # Wipe stale outputs BEFORE launching UE so an early UE failure can NEVER be graded against old files!
    if output_dir.is_dir():
        for old in output_dir.iterdir():
            if old.is_file():
                old.unlink()

    editor_cmd = _resolve_editor_cmd()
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
        "-RenderOffscreen",
        "-NoSound",
        "-NoVerifyGC",
        "-ResX=1280",
        "-ResY=722",
        "-ExecCmds=Automation RunTests AshenPIE.VisualHarnessTier1;Quit",
        f"-AbsLog={log_path}",
    ]
    proc = subprocess.run(cmd, cwd=REPO_ROOT, check=False, **ue_polite_kwargs())
    ok_log, reason = verify_ue_harness_log(log_path)
    if proc.returncode != 0 or not ok_log:
        print(f"[VISUAL_HARNESS] FAIL: UE run failed (rc={proc.returncode}, log={reason})", file=sys.stderr)
        return 1
    return 0


# ---------------------------------------------------------------------------
# Animation slop gate, phase A (offline clip metrics; math lives in tools/anim_slop_metrics.py)
# ---------------------------------------------------------------------------

ANIM_REPORT_HEADING = "## Animation Slop Gate (phase A, offline clip metrics)"


def run_ue_anim_sampler(set_name: str, sample_dir: Path) -> Tuple[bool, str]:
    """Sample one anim_slop set headless (-NullRHI). The sampler wipes sample_dir itself; we wipe it first too."""
    if sample_dir.is_dir():
        import shutil
        shutil.rmtree(sample_dir)
    editor_cmd = _resolve_editor_cmd()
    if not editor_cmd or not Path(editor_cmd).is_file():
        return False, f"UnrealEditor-Cmd.exe not found (resolved: '{editor_cmd}')"
    log_path = REPO_ROOT / "Saved" / "Logs" / f"anim_slop_sample_{set_name}.log"
    log_path.parent.mkdir(parents=True, exist_ok=True)
    if log_path.exists():
        log_path.unlink()
    env = dict(os.environ, ASHEN_SLOP_SET=set_name, ASHEN_SLOP_OUT_DIR=str(sample_dir.resolve()))
    cmd = [editor_cmd, str(REPO_ROOT / "AshenSpire.uproject"), f"-ExecutePythonScript={ANIM_SAMPLER}",
           "-Unattended", "-NoSplash", "-NoSound", "-NullRHI", f"-AbsLog={log_path}"]
    proc = subprocess.run(cmd, cwd=REPO_ROOT, env=env, check=False, **ue_polite_kwargs())
    text = log_path.read_text(encoding="utf-8", errors="replace") if log_path.is_file() else ""
    marker = f"ANIM_SLOP_SAMPLE_OK set={set_name} "
    if proc.returncode != 0 or marker not in text:
        return False, f"sampler for '{set_name}' failed (rc={proc.returncode}, marker '{marker.strip()}' {'found' if marker in text else 'missing'}, log={log_path})"
    return True, marker.strip()


def grade_anim_slop(presets_path: Path, thresholds_path: Path, sample_root: Path, sets: Sequence[str]) -> Dict[str, object]:
    """Grade the requested anim_slop sets. Returns {sets, errors, fail_count, warn_count, clip_count}."""
    import anim_slop_metrics as asm

    cfg = json.loads(presets_path.read_text(encoding="utf-8")).get("anim_slop")
    if not cfg:
        return {"sets": [], "errors": [f"No 'anim_slop' block in {presets_path}"], "fail_count": 0, "warn_count": 0, "clip_count": 0}
    th = json.loads(thresholds_path.read_text(encoding="utf-8"))
    results, errors = [], []
    for name in sets:
        set_cfg = cfg["sets"].get(name)
        if set_cfg is None:
            errors.append(f"Unknown anim_slop set '{name}'")
            continue
        r = asm.grade_set(REPO_ROOT, name, set_cfg, sample_root / name, th)
        results.append(r)
        errors.extend(r["errors"])
    clips = [c for r in results for c in r["clips"]]
    return {
        "sets": results,
        "errors": errors,
        "clip_count": len(clips),
        "fail_count": sum(1 for c in clips if c["verdict"] == asm.FAIL),
        "warn_count": sum(1 for c in clips if c["verdict"] == asm.WARN),
    }


def write_anim_slop_report(report_path: Path, data: Dict[str, object], thresholds_path: Path, pie_graded: bool) -> None:
    """Merge the anim-slop section into the one-page morning report (creates the page if PIE grading did not run)."""
    import anim_slop_metrics as asm

    if report_path.is_file() and pie_graded:
        lines = report_path.read_text(encoding="utf-8").rstrip("\n").split("\n") + [""]
    else:
        lines = ["# Tier 1 Visual Harness Report", "",
                 "- **PIE shots:** not graded in this invocation (`--anim-slop-only`).", ""]
    lines += [ANIM_REPORT_HEADING, "",
              f"- **Thresholds:** `{thresholds_path.relative_to(REPO_ROOT) if thresholds_path.is_relative_to(REPO_ROOT) else thresholds_path}`"
              f" | **Clips:** {data['clip_count']} | **FAIL:** {data['fail_count']} | **WARN:** {data['warn_count']}"
              f" | **Errors:** {len(data['errors'])}",
              "- Cells: verdict + measured value (deg, |dot|, or cm). WARN = between accept and reject, needs a human.", ""]
    for r in data["sets"]:
        lines += asm.format_table(r)
    for name in data.get("edge_lead_strips", []):
        lines.append(f"- Edge-lead frame strip (schematic, not a render): `{name}`")
    for e in data["errors"]:
        if not any(e in r["errors"] for r in data["sets"]):
            lines.append(f"- ERROR: {e}")
    weight_sets = [r for r in data["sets"] if any(c.get("weight") for c in r["clips"])]
    if weight_sets:
        import anim_weight_metrics as awm
        lines += ["", "### Weight metrics (WARN-only, thresholds null = INFO)", ""] + awm.format_weight_table(weight_sets)
    lines += ["", "### Anim gate not checked",
              "- Phase B runtime checks (crab-slide, crosshair occlusion, camera near-plane): not built yet.",
              "- Foot slide against the real in-game capsule speed (offline clips carry no travel speed).",
              "- Hand-to-grip drift: phase B (1P clips have no finger animation; the grip pose is layered at runtime).", ""]
    report_path.parent.mkdir(parents=True, exist_ok=True)
    report_path.write_text("\n".join(lines), encoding="utf-8")


def write_edge_lead_strips(data: Dict[str, object], output_dir: Path) -> List[Path]:
    """For every clip whose edge_lead FAILs, draw its active-window frames as a schematic strip (screen plane x/z:
    blade hilt->tip, edge direction, tip velocity). Drawn from sampled camera-space data; not a render."""
    paths: List[Path] = []
    font = ImageFont.load_default(size=13)
    for r in data["sets"]:
        for c in r["clips"]:
            res = next((x for x in c["results"] if x["metric"] == "edge_lead" and x["verdict"] == "FAIL"), None)
            if not res or not res.get("frames"):
                continue
            frames = res["frames"]
            pts = np.array([[f["hilt"][0], f["hilt"][2]] for f in frames] + [[f["tip"][0], f["tip"][2]] for f in frames])
            lo, hi = pts.min(axis=0) - 20.0, pts.max(axis=0) + 20.0
            span = float(max(hi - lo))
            tile, head = 240, 44
            img = Image.new("RGB", (tile * len(frames), tile + head), (16, 20, 26))
            d = ImageDraw.Draw(img)
            d.text((8, 4), f"{r['set']}/{c['name']} edge_lead {res['verdict']} ({res['threshold']})", fill=(235, 240, 248), font=font)
            d.text((8, 22), "Schematic from sampled 1P camera-space data (screen x right, z up), not a render. "
                            "White = blade, orange = edge dir, cyan = tip velocity.", fill=(170, 180, 195), font=font)

            def to_px(x, z, ox):
                return (ox + (x - lo[0]) / span * (tile - 20) + 10, head + tile - 10 - (z - lo[1]) / span * (tile - 20))
            for n, f in enumerate(frames):
                ox = n * tile
                d.rectangle([ox, head, ox + tile - 1, head + tile - 1], outline=(50, 58, 70))
                hx, hy = to_px(f["hilt"][0], f["hilt"][2], ox)
                tx, ty = to_px(f["tip"][0], f["tip"][2], ox)
                d.line([hx, hy, tx, ty], fill=(240, 240, 240), width=3)
                mx, my = (hx + tx) / 2, (hy + ty) / 2
                d.line([mx, my, mx + f["edge"][0] * 30, my - f["edge"][2] * 30], fill=(255, 150, 40), width=3)
                vx, vz = f["vel"][0], f["vel"][2]
                vn = max(math.hypot(vx, vz), 1e-6)
                d.line([tx, ty, tx + vx / vn * 40, ty - vz / vn * 40], fill=(60, 220, 240), width=3)
                col = (255, 90, 90) if f["angle_deg"] > 30 else (220, 225, 235)
                d.text((ox + 6, head + 4), f"frame {f['frame']}  edge {f['angle_deg']:.1f} deg", fill=col, font=font)
            path = output_dir / f"anim_slop_edge_strip_{r['set']}_{c['name']}.png"
            output_dir.mkdir(parents=True, exist_ok=True)
            img.save(path)
            paths.append(path)
    return paths


AUDIT_TABLE = "anim_audit_table.md"
WEIGHT_TABLE = "anim_weight_table.md"
WEIGHT_JSON = "anim_weight_results.json"


def run_anim_audit(args) -> int:
    """Part 1 + Part 2 of the weight-metrics task: report-only. Exit 1 only on errors / missing clips / zero clips."""
    import anim_slop_metrics as asm
    import anim_weight_metrics as awm

    out = args.audit_dir
    for stale in (AUDIT_TABLE, WEIGHT_TABLE, WEIGHT_JSON):
        if (out / stale).exists():
            (out / stale).unlink()
    presets_cfg = json.loads(args.presets.read_text(encoding="utf-8")).get("anim_slop", {})
    sets = [s.strip() for s in args.anim_sets.split(",") if s.strip()] or list(presets_cfg.get("audit_sets", []))
    if not sets:
        print("[ANIM_AUDIT] FAIL: no audit sets", file=sys.stderr)
        return 1
    if args.run_ue:
        for name in sets:
            ok, msg = run_ue_anim_sampler(name, args.anim_sample_dir / name)
            print(f"[ANIM_AUDIT] {msg}", file=sys.stderr if not ok else sys.stdout)
            if not ok:
                return 1
    result = grade_anim_slop(args.presets, args.anim_thresholds, args.anim_sample_dir, sets)
    labels = {}
    for r in result["sets"]:
        for c in r["clips"]:
            labels.setdefault(c.get("calibration", "-"), set()).add(r["set"])
    head = [f"- Sets: {', '.join(sets)} | clips {result['clip_count']} | FAIL {result['fail_count']} | WARN {result['warn_count']}"
            f" | errors {len(result['errors'])}", f"- Thresholds: `{args.anim_thresholds.name}` (unchanged by the audit)"]
    errs = [f"- ERROR: {e}" for e in result["errors"]]
    out.mkdir(parents=True, exist_ok=True)
    (out / AUDIT_TABLE).write_text("\n".join(
        ["# Animation slop gate: full audit (report-only)", ""] + head + errs + [""] + asm.format_audit_table(result["sets"])) + "\n",
        encoding="utf-8")
    (out / WEIGHT_TABLE).write_text("\n".join(
        ["# Weight metrics (WARN-only; every threshold null = INFO)", ""] + head + errs
        + ["- Calibration labels: " + "; ".join(f"{k} = {', '.join(sorted(v))}" for k, v in sorted(labels.items())),
           "- Units: lengths / L (reference-pose pelvis height), times ms. Primary value per metric below; all values in "
           f"`{WEIGHT_JSON}`.", "", "## Per clip", ""] + awm.format_weight_table(result["sets"])
        + ["", "## Summary by calibration label", ""] + awm.weight_summary(result["sets"], "calibration")
        + ["", "## Summary by weight class", ""] + awm.weight_summary(result["sets"], "weight_class")) + "\n", encoding="utf-8")
    (out / WEIGHT_JSON).write_text(json.dumps(result, indent=1) + "\n", encoding="utf-8")
    for e in result["errors"]:
        print(f"[ANIM_AUDIT] ERROR {e}", file=sys.stderr)
    summary = (f"sets={len(sets)} clips={result['clip_count']} slop_fail={result['fail_count']} slop_warn={result['warn_count']} "
               f"errors={len(result['errors'])} audit={out / AUDIT_TABLE} weight={out / WEIGHT_TABLE}")
    if result["errors"] or result["clip_count"] == 0:
        print(f"[ANIM_AUDIT] FAIL - {summary}", file=sys.stderr)
        return 1
    print(f"[ANIM_AUDIT] Checked (report-only) - {summary}")
    return 0


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Ashen Spire Tier 1 Unattended Visual Harness")
    parser.add_argument("--presets", type=Path, default=DEFAULT_PRESETS)
    parser.add_argument("--output-dir", type=Path, default=REPO_ROOT / "Saved" / "QA" / "VisualHarness")
    parser.add_argument("--ref-dir", type=Path, default=None, help="Optional read-only Hayden-approved reference PNG dir")
    parser.add_argument("--ssim-threshold", type=float, default=None)
    parser.add_argument("--run-ue", action="store_true", help="Run UE first (PIE harness and/or headless anim sampler)")
    parser.add_argument("--anim-slop", action="store_true", help="Also grade animation clips (slop gate, phase A)")
    parser.add_argument("--anim-slop-only", action="store_true", help="Grade animation clips only; skip PIE shots")
    parser.add_argument("--anim-sets", default="", help="Comma list of anim_slop sets (default: presets default_sets)")
    parser.add_argument("--anim-thresholds", type=Path, default=DEFAULT_ANIM_THRESHOLDS)
    parser.add_argument("--anim-sample-dir", type=Path, default=REPO_ROOT / "Saved" / "QA" / "AnimSlop")
    parser.add_argument("--anim-audit", action="store_true",
                        help="Report-only audit of anim_slop.audit_sets (+ weight metrics); FAIL verdicts do not fail the run")
    parser.add_argument("--audit-dir", type=Path, default=REPO_ROOT / "Saved" / "QA")
    args = parser.parse_args(argv)
    if args.anim_audit:
        return run_anim_audit(args)
    anim = args.anim_slop or args.anim_slop_only
    report_path = args.output_dir / "visual_harness_report.md"

    data: Dict[str, object] = {}
    if not args.anim_slop_only:
        if args.run_ue:
            rc = run_ue_harness(args.output_dir)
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
    if not anim:
        return 0

    # Stale outputs must not be graded or read as this run's report (Honesty rule 4).
    anim_json = args.output_dir / "anim_slop_results.json"
    for stale in ([anim_json] + ([report_path] if args.anim_slop_only else [])):
        if stale.exists():
            stale.unlink()
    presets_cfg = json.loads(args.presets.read_text(encoding="utf-8")).get("anim_slop", {})
    sets = [s.strip() for s in args.anim_sets.split(",") if s.strip()] or list(presets_cfg.get("default_sets", []))
    if not sets:
        print("[ANIM_SLOP] FAIL: no anim_slop sets selected", file=sys.stderr)
        return 1
    if args.run_ue:
        for name in sets:
            ok, msg = run_ue_anim_sampler(name, args.anim_sample_dir / name)
            print(f"[ANIM_SLOP] {msg}", file=sys.stderr if not ok else sys.stdout)
            if not ok:
                return 1

    result = grade_anim_slop(args.presets, args.anim_thresholds, args.anim_sample_dir, sets)
    for old in args.output_dir.glob("anim_slop_edge_strip_*.png") if args.output_dir.is_dir() else []:
        old.unlink()
    strips = write_edge_lead_strips(result, args.output_dir)
    result["edge_lead_strips"] = [p.name for p in strips]
    write_anim_slop_report(report_path, result, args.anim_thresholds, pie_graded=not args.anim_slop_only)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    anim_json.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    for e in result["errors"]:
        print(f"[ANIM_SLOP] ERROR {e}", file=sys.stderr)
    for r in result["sets"]:
        for c in r["clips"]:
            bad = [f"{x['metric']}={x['value']}" for x in c["results"] if x["verdict"] in ("FAIL", "WARN")]
            print(f"[ANIM_SLOP] {c['verdict']:4s} {r['set']}/{c['name']} ({c['label']}) {' '.join(bad)}")
    summary = (f"sets={len(sets)} clips={result['clip_count']} fail={result['fail_count']} "
               f"warn={result['warn_count']} errors={len(result['errors'])} report={report_path}")
    if result["errors"] or result["fail_count"] or result["clip_count"] == 0:
        print(f"[ANIM_SLOP] FAIL - {summary}", file=sys.stderr)
        return 1
    print(f"[ANIM_SLOP] Checked - {summary}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
