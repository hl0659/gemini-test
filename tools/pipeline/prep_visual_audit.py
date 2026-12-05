"""
Ashen Spire — Unbiased Visual QA Prep, Zoom-Crop Generator & Receipt Gate
=========================================================================
Prepares raw UE5 / Blender screenshots for a ZERO-CONTEXT Blind Visual Critic:
  1. Computes deterministic SHA-256 hashes + exposure/clipping/black-crush health
     for every input screenshot (binding any verdict to exact pixels).
  2. Strips leading/biased words ("fix", "fixed", "pass", "good", "clean", "v2", etc.)
     into strictly neutral shot IDs (SHOT_01, SHOT_02, ...) so the critic receives
     zero author hints.
  3. Generates high-resolution zoomed detail crops so multimodal vision encoders
     cannot blur small contact-zone defects (finger-vs-hilt air gaps, glove seams,
     shield straps through sleeves, scabbard-vs-hand clipping, cloak shoulder crumple,
     1P camera lens occlusion, or 1P bottom-edge weapon/shield cutoff).
  4. Writes a neutral manifest (`audit_manifest.json`) and receipt verifier
     (`--record-verdict` / `--verify-receipt`) enforcing Fail-Closed PIE handoffs.

Usage:
  # Prepare audit bundle for Blind Critic
  python tools/pipeline/prep_visual_audit.py prep \
      --input Saved/QA/WhiteLight \
      --out Saved/QA/WhiteLight/_blind_audit

  # Record a Blind Critic verdict JSON and enforce zero-blocker exit code
  python tools/pipeline/prep_visual_audit.py verify \
      --audit-dir Saved/QA/WhiteLight/_blind_audit \
      --verdict-json Saved/QA/WhiteLight/_blind_audit/blind_qa_verdict.json
"""

import argparse
import glob
import hashlib
import json
import os
import re
import sys
from datetime import datetime, timezone
from typing import Dict, List, Tuple

import numpy as np
from PIL import Image, ImageDraw


def sha256_file(path: str) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def analyze_exposure(img: Image.Image) -> Dict[str, float]:
    arr = np.asarray(img.convert("RGB"), dtype=np.float32) / 255.0
    luma = 0.2126 * arr[:, :, 0] + 0.7152 * arr[:, :, 1] + 0.0722 * arr[:, :, 2]
    return {
        "mean_luma": round(float(luma.mean()), 4),
        "p50_luma": round(float(np.percentile(luma, 50)), 4),
        "p95_luma": round(float(np.percentile(luma, 95)), 4),
        "pct_clipped_white": round(float((luma >= 0.985).mean() * 100.0), 2),
        "pct_crushed_black": round(float((luma <= 0.012).mean() * 100.0), 2),
    }


def classify_view_neutral(filename: str) -> str:
    """Map filename to a strictly neutral camera category (zero fix/claim hints)."""
    low = filename.lower()
    if re.search(r"(^|[_\-])1p([_\-\.]|$)", low) or "firstperson" in low or "fp_" in low:
        if "lookdown" in low or "look_down" in low:
            return "1P_LookDown"
        if "swing" in low or "attack" in low or "block" in low or "bash" in low:
            return "1P_Action"
        return "1P_View"
    if "closeup" in low or "close_up" in low or "detail" in low:
        return "3P_Closeup"
    if "strip" in low or "motion" in low or "turn" in low or "run" in low or "walk" in low:
        return "3P_Motion"
    return "3P_Full"


def detect_subject_bbox(img: Image.Image) -> Tuple[int, int, int, int]:
    """
    Detect non-background subject bounding box for studio/neutral shots by comparing
    against the border median color. Falls back to full frame if scene is complex.
    """
    arr = np.asarray(img.convert("RGB"), dtype=np.float32)
    h, w, _ = arr.shape
    border = np.concatenate(
        [
            arr[: max(8, h // 25), :, :].reshape(-1, 3),
            arr[:, : max(8, w // 25), :].reshape(-1, 3),
            arr[:, -max(8, w // 25) :, :].reshape(-1, 3),
        ],
        axis=0,
    )
    bg_med = np.median(border, axis=0)
    bg_std = float(np.std(border))
    if bg_std > 48.0:
        # Complex/non-studio background — don't crop aggressively
        return (0, 0, w, h)

    dist = np.linalg.norm(arr - bg_med[None, None, :], axis=2)
    mask = dist > max(18.0, bg_std * 1.8)
    ys, xs = np.where(mask)
    if len(xs) < (w * h * 0.01):
        return (0, 0, w, h)

    x0, x1 = int(xs.min()), int(xs.max())
    y0, y1 = int(ys.min()), int(ys.max())
    pad_x = int((x1 - x0) * 0.08) + 12
    pad_y = int((y1 - y0) * 0.05) + 12
    return (
        max(0, x0 - pad_x),
        max(0, y0 - pad_y),
        min(w, x1 + pad_x),
        min(h, y1 + pad_y),
    )


def safe_crop(img: Image.Image, box: Tuple[int, int, int, int], min_dim: int = 512) -> Image.Image:
    w, h = img.size
    x0 = max(0, min(w - 2, int(box[0])))
    y0 = max(0, min(h - 2, int(box[1])))
    x1 = max(x0 + 2, min(w, int(box[2])))
    y1 = max(y0 + 2, min(h, int(box[3])))
    crop = img.crop((x0, y0, x1, y1))
    cw, ch = crop.size
    longest = max(cw, ch)
    if longest < min_dim:
        scale = min_dim / float(longest)
        crop = crop.resize((int(round(cw * scale)), int(round(ch * scale))), Image.Resampling.LANCZOS)
    return crop


def draw_framing_ruler(img: Image.Image) -> Image.Image:
    """
    Overlay ultra-thin 10% edge ticks (non-occluding) on a copy of 1P frames so
    screen coverage % (e.g. bottom-left shield cutoff or lens intrusion) is obvious.
    """
    out = img.copy()
    draw = ImageDraw.Draw(out)
    w, h = out.size
    for pct in range(10, 100, 10):
        x = int(w * pct / 100.0)
        y = int(h * pct / 100.0)
        # Edge ticks only (8 px long) — never covers scene pixels
        draw.line([(x, 0), (x, 8)], fill=(255, 40, 40), width=1)
        draw.line([(x, h - 9), (x, h - 1)], fill=(255, 40, 40), width=1)
        draw.line([(0, y), (8, y)], fill=(255, 40, 40), width=1)
        draw.line([(w - 9, y), (w - 1, y)], fill=(255, 40, 40), width=1)
    # Center crosshair (tiny 10px open gap)
    cx, cy = w // 2, h // 2
    draw.line([(cx - 12, cy), (cx - 4, cy)], fill=(255, 40, 40), width=1)
    draw.line([(cx + 4, cy), (cx + 12, cy)], fill=(255, 40, 40), width=1)
    draw.line([(cx, cy - 12), (cx, cy - 4)], fill=(255, 40, 40), width=1)
    draw.line([(cx, cy + 4), (cx, cy + 12)], fill=(255, 40, 40), width=1)
    return out


def make_labeled_grid(panels: List[Tuple[str, Image.Image]], cols: int = 2, cell_w: int = 640, cell_h: int = 480) -> Image.Image:
    rows = (len(panels) + cols - 1) // cols
    banner_h = 26
    canvas = Image.new("RGB", (cols * cell_w, rows * (cell_h + banner_h)), (24, 24, 28))
    draw = ImageDraw.Draw(canvas)
    for idx, (label, im) in enumerate(panels):
        r = idx // cols
        c = idx % cols
        ox = c * cell_w
        oy = r * (cell_h + banner_h)
        # Fit preserving aspect ratio
        iw, ih = im.size
        scale = min(cell_w / float(iw), cell_h / float(ih))
        nw, nh = max(1, int(round(iw * scale))), max(1, int(round(ih * scale)))
        resized = im.resize((nw, nh), Image.Resampling.LANCZOS)
        canvas.paste(resized, (ox + (cell_w - nw) // 2, oy + banner_h + (cell_h - nh) // 2))
        draw.rectangle([(ox, oy), (ox + cell_w - 1, oy + banner_h - 1)], fill=(38, 38, 44))
        draw.text((ox + 8, oy + 6), label, fill=(235, 235, 240))
    return canvas


def build_crops_for_shot(img: Image.Image, shot_id: str, view_type: str, crops_dir: str) -> List[str]:
    """
    Generate zoomed detail crops tailored to view_type so small contact-zone defects
    are rendered huge and unmistakable to the Blind Critic.
    """
    w, h = img.size
    saved: List[str] = []

    if view_type.startswith("1P"):
        # Full ruled frame + 4 high-res detail zones (left/shield, right/weapon-grip, upper-center/lens, lower-center)
        ruled = draw_framing_ruler(img)
        ruled_path = os.path.join(crops_dir, f"{shot_id}_00_full_ruled.png")
        ruled.save(ruled_path)
        saved.append(ruled_path)

        panels = [
            (f"{shot_id} BOTTOM-LEFT (Shield / Offhand)", safe_crop(img, (0, int(h * 0.42), int(w * 0.52), h))),
            (f"{shot_id} BOTTOM-RIGHT (Weapon / Hand Grip)", safe_crop(img, (int(w * 0.42), int(h * 0.35), w, h))),
            (f"{shot_id} CENTER-UPPER (Lens / Occlusion)", safe_crop(img, (int(w * 0.18), 0, int(w * 0.82), int(h * 0.65)))),
            (f"{shot_id} CENTER-LOWER (Torso / Collar / Hilt)", safe_crop(img, (int(w * 0.15), int(h * 0.35), int(w * 0.85), h))),
        ]
        grid = make_labeled_grid(panels, cols=2, cell_w=720, cell_h=540)
        grid_path = os.path.join(crops_dir, f"{shot_id}_01_zoom_zones.png")
        grid.save(grid_path)
        saved.append(grid_path)
        return saved

    if view_type == "3P_Closeup":
        # Keep full 1:1 shot + 2x2 overlapping quadrant zooms so finger seams / straps / clipping are huge
        full_path = os.path.join(crops_dir, f"{shot_id}_00_full.png")
        img.save(full_path)
        saved.append(full_path)

        panels = [
            (f"{shot_id} ZOOM TOP-LEFT", safe_crop(img, (int(w * 0.05), int(h * 0.05), int(w * 0.58), int(h * 0.58)))),
            (f"{shot_id} ZOOM TOP-RIGHT", safe_crop(img, (int(w * 0.42), int(h * 0.05), int(w * 0.95), int(h * 0.58)))),
            (f"{shot_id} ZOOM BOTTOM-LEFT", safe_crop(img, (int(w * 0.05), int(h * 0.42), int(w * 0.58), int(h * 0.95)))),
            (f"{shot_id} ZOOM BOTTOM-RIGHT", safe_crop(img, (int(w * 0.42), int(h * 0.42), int(w * 0.95), int(h * 0.95)))),
        ]
        grid = make_labeled_grid(panels, cols=2, cell_w=720, cell_h=540)
        grid_path = os.path.join(crops_dir, f"{shot_id}_01_quad_zoom.png")
        grid.save(grid_path)
        saved.append(grid_path)
        return saved

    # 3P_Full or 3P_Motion: keep full frame + tight subject-bounded upper/mid/lower detail strip
    full_path = os.path.join(crops_dir, f"{shot_id}_00_full.png")
    img.save(full_path)
    saved.append(full_path)

    x0, y0, x1, y1 = detect_subject_bbox(img)
    sw, sh = x1 - x0, y1 - y0
    panels = [
        (f"{shot_id} SUBJECT TIGHT", safe_crop(img, (x0, y0, x1, y1))),
        (f"{shot_id} UPPER (Head / Shoulders / Cloak)", safe_crop(img, (x0, y0, x1, y0 + int(sh * 0.44)))),
        (f"{shot_id} MID (Torso / Hands / Waist / Scabbard)", safe_crop(img, (x0, y0 + int(sh * 0.28), x1, y0 + int(sh * 0.72)))),
        (f"{shot_id} LOWER (Hem / Legs / Boots)", safe_crop(img, (x0, y0 + int(sh * 0.58), x1, y1))),
    ]
    grid = make_labeled_grid(panels, cols=2, cell_w=720, cell_h=540)
    grid_path = os.path.join(crops_dir, f"{shot_id}_01_body_zooms.png")
    grid.save(grid_path)
    saved.append(grid_path)
    return saved


def cmd_prep(args: argparse.Namespace) -> int:
    in_path = os.path.abspath(args.input)
    if os.path.isdir(in_path):
        raw_pngs = sorted(glob.glob(os.path.join(in_path, "*.png")))
    else:
        raw_pngs = sorted(glob.glob(in_path))

    # Exclude any previously generated audit sheets inside the folder
    raw_pngs = [p for p in raw_pngs if "_blind_audit" not in p.replace("\\", "/")]
    if not raw_pngs:
        print(f"[PREP_AUDIT] FAIL: No .png files found at {in_path}")
        return 2

    out_dir = os.path.abspath(args.out)
    crops_dir = os.path.join(out_dir, "views")
    os.makedirs(crops_dir, exist_ok=True)

    shots = []
    warnings = []
    neutral_lines = []

    for idx, fp in enumerate(raw_pngs, start=1):
        shot_id = f"SHOT_{idx:02d}"
        fname = os.path.basename(fp)
        view_type = args.mode if args.mode != "auto" else classify_view_neutral(fname)
        img = Image.open(fp).convert("RGB")
        exp = analyze_exposure(img)
        if exp["pct_clipped_white"] > 12.0:
            warnings.append(f"{shot_id}: high highlight clipping ({exp['pct_clipped_white']}%)")
        if exp["mean_luma"] < 0.01:
            warnings.append(f"{shot_id}: pitch-black frame (mean_luma={exp['mean_luma']})")

        crop_paths = build_crops_for_shot(img, shot_id, view_type, crops_dir)
        shots.append(
            {
                "shot_id": shot_id,
                "view_type": view_type,
                "source_filename": fname,
                "source_path": os.path.abspath(fp),
                "source_sha256": sha256_file(fp),
                "resolution": [img.size[0], img.size[1]],
                "exposure": exp,
                "critic_images": crop_paths,
            }
        )
        neutral_lines.append(f"{shot_id} ({view_type}):")
        for cp in crop_paths:
            neutral_lines.append(f"  - {cp}")

    manifest = {
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "input_dir": in_path,
        "shot_count": len(shots),
        "exposure_warnings": warnings,
        "shots": shots,
    }
    manifest_path = os.path.join(out_dir, "audit_manifest.json")
    with open(manifest_path, "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=2)

    # Zero-hint list ONLY (no source filenames that could leak intent like "Fixed" or "Gambeson")
    critic_list_path = os.path.join(out_dir, "blind_critic_inputs.txt")
    with open(critic_list_path, "w", encoding="utf-8") as f:
        f.write("\n".join(neutral_lines) + "\n")

    print(f"[PREP_AUDIT] READY: {len(shots)} shots -> {out_dir}")
    print(f"  Manifest:      {manifest_path}")
    print(f"  Critic Inputs: {critic_list_path}")
    if warnings:
        for w in warnings:
            print(f"  [EXP_WARN] {w}")
    return 0


def cmd_verify(args: argparse.Namespace) -> int:
    audit_dir = os.path.abspath(args.audit_dir)
    manifest_path = os.path.join(audit_dir, "audit_manifest.json")
    verdict_path = os.path.abspath(args.verdict_json)

    if not os.path.exists(manifest_path):
        print(f"[VERIFY_AUDIT] FAIL: Missing manifest {manifest_path}")
        return 2
    if not os.path.exists(verdict_path):
        print(f"[VERIFY_AUDIT] FAIL: Missing Blind Critic verdict {verdict_path}")
        return 2

    with open(manifest_path, "r", encoding="utf-8") as f:
        manifest = json.load(f)
    with open(verdict_path, "r", encoding="utf-8") as f:
        verdict = json.load(f)

    # 1. Verify every raw input screenshot still matches its audited SHA-256 hash
    stale = []
    for s in manifest.get("shots", []):
        sp = s["source_path"]
        if not os.path.exists(sp):
            stale.append(f"{s['shot_id']}: source missing ({sp})")
        elif sha256_file(sp) != s["source_sha256"]:
            stale.append(f"{s['shot_id']}: source changed AFTER audit ({s['source_filename']})")

    # 2. Verify every shot_id was actually inspected by the Blind Critic
    expected_ids = {s["shot_id"] for s in manifest.get("shots", [])}
    inspected_ids = {r.get("shot_id") for r in verdict.get("shot_reviews", [])}
    missing_ids = sorted(expected_ids - inspected_ids)

    blockers = []
    minors = []
    for r in verdict.get("shot_reviews", []):
        sid = r.get("shot_id", "?")
        for d in r.get("defects", []):
            sev = str(d.get("severity", "BLOCKER")).upper()
            entry = f"{sid} [{sev}] ({d.get('location', '?')}): {d.get('description', '')}"
            if sev == "BLOCKER":
                blockers.append(entry)
            else:
                minors.append(entry)

    v_status = str(verdict.get("verdict", "FAIL")).upper()
    passed = (
        not stale
        and not missing_ids
        and len(blockers) == 0
        and v_status == "PASS"
    )

    print(f"[VERIFY_AUDIT] {'PASS' if passed else 'FAIL'} | shots={len(expected_ids)} | blockers={len(blockers)} | minors={len(minors)}")
    for st in stale:
        print(f"  [STALE] {st}")
    for mid in missing_ids:
        print(f"  [UNINSPECTED] {mid} missing from Blind Critic review")
    for b in blockers:
        print(f"  [BLOCKER] {b}")
    for m in minors:
        print(f"  [MINOR] {m}")

    return 0 if passed else 1


def cmd_stitch_strip(args: argparse.Namespace) -> int:
    """
    Stitch sequential frames (e.g. strip_01_rest.png .. strip_06_settled.png) into
    a crisp labeled temporal contact strip AND compute rest-vs-settled delta!
    """
    frames = sorted(glob.glob(os.path.abspath(args.pattern)))
    if len(frames) < 2:
        print(f"[STITCH_STRIP] FAIL: Need >=2 frames matching {args.pattern}, found {len(frames)}")
        return 2

    panels = []
    lumas = []
    for idx, fp in enumerate(frames, start=1):
        im = Image.open(fp).convert("RGB")
        # Neutral frame label ONLY (F1..FN — strips biased words while showing sequence order)
        panels.append((f"FRAME {idx:02d}/{len(frames):02d}", im))
        arr = np.asarray(im, dtype=np.float32) / 255.0
        lumas.append(0.2126 * arr[:, :, 0] + 0.7152 * arr[:, :, 1] + 0.0722 * arr[:, :, 2])

    cols = args.cols if args.cols > 0 else min(3, len(panels))
    strip = make_labeled_grid(panels, cols=cols, cell_w=640, cell_h=400)
    out_path = os.path.abspath(args.out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    strip.save(out_path)

    # Frame-to-frame motion telemetry
    deltas = [float(np.abs(lumas[i] - lumas[i - 1]).mean()) for i in range(1, len(lumas))]
    settle_delta = float(np.abs(lumas[-1] - lumas[-2]).mean())
    print(f"[STITCH_STRIP] OK: {len(frames)} frames -> {out_path} | mean_delta={np.mean(deltas):.5f} | end_settle_delta={settle_delta:.5f}")

    if args.delete_sources:
        for fp in frames:
            os.remove(fp)
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Ashen Spire Unbiased Visual QA Prep & Receipt Gate")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p_prep = sub.add_parser("prep", help="Generate zero-hint zoom crops and manifest for Blind Critic")
    p_prep.add_argument("--input", required=True, help="Directory of PNG screenshots or glob pattern")
    p_prep.add_argument("--out", required=True, help="Output directory for audit bundle")
    p_prep.add_argument("--mode", default="auto", choices=["auto", "3P_Full", "3P_Closeup", "3P_Motion", "1P_View"])
    p_prep.set_defaults(func=cmd_prep)

    p_stitch = sub.add_parser("stitch-strip", help="Stitch sequential motion/cloth frames into a labeled temporal strip")
    p_stitch.add_argument("--pattern", required=True, help="Glob pattern of sequential PNG frames")
    p_stitch.add_argument("--out", required=True, help="Output strip PNG path")
    p_stitch.add_argument("--cols", type=int, default=3, help="Columns in temporal strip grid")
    p_stitch.add_argument("--delete-sources", action="store_true", help="Remove raw strip_*.png after stitching")
    p_stitch.set_defaults(func=cmd_stitch_strip)

    p_ver = sub.add_parser("verify", help="Verify Blind Critic receipt against current screenshot hashes")
    p_ver.add_argument("--audit-dir", required=True, help="Audit bundle directory containing audit_manifest.json")
    p_ver.add_argument("--verdict-json", required=True, help="Blind Critic JSON verdict file")
    p_ver.set_defaults(func=cmd_verify)

    args = ap.parse_args()
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
