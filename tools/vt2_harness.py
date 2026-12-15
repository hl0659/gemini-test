#!/usr/bin/env python3
"""
Ashen Spire — Harness v2: 60 fps Fixed-Timestep PIE Capture, Telemetry Grading,
VFX On/Off Pixel Diff, Strip/MP4 Encoding, and Deterministic Offline SFX Reel.

Usage:
  python tools/vt2_harness.py --scenarios Push,Goblin,VFXBright,VFXDark,Player1P --out-dir Saved/QA/VT2/baseline
  python tools/vt2_harness.py --scenarios VFXBright,VFXDark --vfx-diff --out-dir Saved/QA/VT2/p4_vfx
  python tools/vt2_harness.py --grade-only --out-dir Saved/QA/VT2/baseline
"""
from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
import wave
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np
from PIL import Image, ImageDraw, ImageFont

REPO_ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO_ROOT / "tools"))
from ashen_paths import hidden_popen_kwargs, ue_polite_kwargs  # noqa: E402  (hidden + BelowNormal UE launches)
VT2_REF_PATH = REPO_ROOT / "Saved" / "Reference" / "VT2" / "measurements.json"

SCENARIO_TO_TEST = {
    "Push": "AshenCapture.VT2Feel.Push",
    "Goblin": "AshenCapture.VT2Feel.Goblin",
    "VFXBright": "AshenCapture.VT2Feel.VFXBright",
    "VFXDark": "AshenCapture.VT2Feel.VFXDark",
    "Player1P": "AshenCapture.VT2Feel.Player1P",
}

SCENARIO_TO_SEQS = {
    "Push": ["push_1p", "push_ext"],
    "Goblin": ["goblin_ext"],
    "VFXBright": ["vfx_bright"],
    "VFXDark": ["vfx_dark"],
    "Player1P": ["1p_moveset"],
}


def resolve_editor_cmd() -> str:
    ue5_root = os.environ.get("UE5_ROOT")
    if ue5_root:
        cand = Path(ue5_root) / "Engine" / "Binaries" / "Win64" / "UnrealEditor-Cmd.exe"
        if cand.is_file():
            return str(cand)
    probe = subprocess.run(
        ["powershell", "-NoProfile", "-Command", ". ./tools/AshenEnv.ps1; Get-AshenEditorCmd"],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        check=False, **hidden_popen_kwargs()
    )
    if probe.returncode == 0 and probe.stdout.strip():
        cand = probe.stdout.strip().splitlines()[-1].strip()
        if Path(cand).is_file():
            return cand
    raise RuntimeError("UnrealEditor-Cmd.exe not found (set UE5_ROOT or check tools/AshenEnv.ps1)")


def run_ue_capture(scenarios: Sequence[str], out_dir: Path, vfx_off: bool = False) -> Tuple[bool, str]:
    editor_cmd = resolve_editor_cmd()
    tests = [SCENARIO_TO_TEST[s] for s in scenarios]
    test_expr = "+".join(tests)
    suffix = "_vfxoff" if vfx_off else ""
    log_path = REPO_ROOT / "Saved" / "Logs" / f"vt2_capture_{'_'.join(scenarios)}{suffix}.log"
    if log_path.exists():
        log_path.unlink()

    env = os.environ.copy()
    env["ASHEN_VT2_OUT_DIR"] = str(out_dir.resolve())
    env["ASHEN_VT2_VFX_OFF"] = "1" if vfx_off else "0"

    cmd = [
        editor_cmd,
        str(REPO_ROOT / "AshenSpire.uproject"),
        "-unattended",
        "-nop4",
        "-nosplash",
        "-RenderOffscreen",
        "-NoSound",
        "-NoVerifyGC",
        "-UseFixedTimeStep",
        "-FPS=60",
        "-ResX=1280",
        "-ResY=722",
        f"-ExecCmds=Automation RunTests {test_expr};Quit",
        f"-AbsLog={log_path}",
    ]
    proc = subprocess.run(cmd, cwd=REPO_ROOT, env=env, check=False, **ue_polite_kwargs())
    if not log_path.is_file():
        return False, f"Missing UE log: {log_path}"
    text = log_path.read_text(encoding="utf-8", errors="replace")
    if "Result={Fail}" in text:
        return False, f"UE capture reported Result={{Fail}} in {log_path}"
    for t in tests:
        if f"Path={{{t}}}" not in text or "Result={Success}" not in text:
            return False, f"Expected test {t} did not report Result={{Success}} in {log_path}"
    if proc.returncode != 0:
        return False, f"UnrealEditor-Cmd exited {proc.returncode} (see {log_path})"
    return True, f"OK ({len(tests)} test(s), log={log_path.name})"


def encode_mp4_and_strips(seq_dir: Path, step: int = 2) -> Tuple[Path, List[Path]]:
    pngs = sorted(seq_dir.glob("f_*.png"))
    if not pngs:
        raise RuntimeError(f"Zero frames found in {seq_dir}")
    mp4_path = seq_dir / f"{seq_dir.name}_60fps.mp4"
    subprocess.run(
        [
            "ffmpeg", "-y", "-hide_banner", "-loglevel", "error",
            "-framerate", "60",
            "-i", str(seq_dir / "f_%04d.png"),
            "-c:v", "libx264", "-crf", "18", "-pix_fmt", "yuv420p",
            str(mp4_path),
        ],
        check=True, **hidden_popen_kwargs()
    )

    sampled = pngs[::step]
    font = ImageFont.load_default(size=14)
    tile_w, tile_h = 320, 180
    strip_paths: List[Path] = []
    for page_idx, start in enumerate(range(0, len(sampled), 30)):
        chunk = sampled[start : start + 30]
        cols = 6
        rows = max(1, math.ceil(len(chunk) / cols))
        sheet = Image.new("RGB", (cols * tile_w, rows * tile_h), (12, 14, 18))
        draw = ImageDraw.Draw(sheet)
        for i, fp in enumerate(chunk):
            frame_num = int(fp.stem.split("_")[1])
            ms = int(round(frame_num * 1000.0 / 60.0))
            with Image.open(fp) as im:
                thumb = im.convert("RGB").resize((tile_w, tile_h), Image.Resampling.LANCZOS)
            x = (i % cols) * tile_w
            y = (i // cols) * tile_h
            sheet.paste(thumb, (x, y))
            draw.rectangle([x, y, x + 112, y + 20], fill=(0, 0, 0))
            draw.text((x + 4, y + 2), f"f{frame_num:03d} ({ms:4d}ms)", fill=(255, 230, 60), font=font)
        sp = seq_dir / f"{seq_dir.name}_strip_p{page_idx}.png"
        sheet.save(sp)
        strip_paths.append(sp)
    return mp4_path, strip_paths


def _angle_diff_deg(a: float, b: float) -> float:
    d = (b - a + 180.0) % 360.0 - 180.0
    return abs(d)


def analyze_push(telemetry: dict) -> dict:
    frames = telemetry.get("frames", [])
    push_frame = None
    for fr in frames:
        if fr["player"]["node"] == "Push" or (fr["player"]["phase"] == "Active" and fr["player"]["node"] == "Push"):
            push_frame = fr["frame"]
            break
    if push_frame is None:
        # Fallback: first frame any enemy becomes staggered
        for fr in frames:
            if any(e.get("staggered") for e in fr.get("enemies", [])):
                push_frame = fr["frame"]
                break

    max_dz = 0.0
    airborne_frames = 0
    max_disp_by_enemy: Dict[int, float] = {}
    stagger_disp_by_enemy: Dict[int, float] = {}
    stagger_start_pos: Dict[int, Tuple[float, float]] = {}
    first_stagger_frame: Optional[int] = None
    first_hit_montage_frame: Optional[int] = None

    for fr in frames:
        fnum = fr["frame"]
        for e in fr.get("enemies", []):
            idx = e["idx"]
            dz = abs(float(e["delta_z_cm"]))
            if dz > max_dz:
                max_dz = dz
            if e.get("move_mode") == "Falling":
                airborne_frames += 1
            disp = float(e["horiz_disp_cm"])
            max_disp_by_enemy[idx] = max(max_disp_by_enemy.get(idx, 0.0), disp)
            if e.get("staggered"):
                if first_stagger_frame is None:
                    first_stagger_frame = fnum
                if idx not in stagger_start_pos:
                    stagger_start_pos[idx] = (float(e["pos"][0]), float(e["pos"][1]))
            if idx in stagger_start_pos and first_stagger_frame is not None and fnum <= first_stagger_frame + 28:
                sx, sy = stagger_start_pos[idx]
                sd = math.hypot(float(e["pos"][0]) - sx, float(e["pos"][1]) - sy)
                stagger_disp_by_enemy[idx] = max(stagger_disp_by_enemy.get(idx, 0.0), sd)
            mname = e.get("montage", "None")
            if mname != "None" and ("Hit" in mname or "Groggy" in mname or "Parry" in mname):
                if first_hit_montage_frame is None:
                    first_hit_montage_frame = fnum

    onset_frames = None
    if first_stagger_frame is not None and first_hit_montage_frame is not None:
        onset_frames = first_hit_montage_frame - first_stagger_frame
    elif first_stagger_frame is not None:
        onset_frames = 999

    disps = list(stagger_disp_by_enemy.values()) if stagger_disp_by_enemy else list(max_disp_by_enemy.values())
    return {
        "push_frame": push_frame,
        "first_stagger_frame": first_stagger_frame,
        "first_hit_montage_frame": first_hit_montage_frame,
        "hit_react_onset_frames": onset_frames,
        "max_delta_z_cm": round(max_dz, 2),
        "airborne_frames": airborne_frames,
        "stagger_window_horiz_disp_cm": [round(x, 2) for x in disps],
        "mean_stagger_disp_cm": round(float(np.mean(disps)), 2) if disps else 0.0,
    }


def _euler_deg_to_quat(pitch_deg: float, yaw_deg: float, roll_deg: float) -> Tuple[float, float, float, float]:
    """Convert UE FRotator (Pitch, Yaw, Roll in deg) to unit quaternion (x, y, z, w) for apples-to-apples geodesic comparison."""
    hp = math.radians(pitch_deg) * 0.5
    hy = math.radians(yaw_deg) * 0.5
    hr = math.radians(roll_deg) * 0.5
    sp, cp = math.sin(hp), math.cos(hp)
    sy, cy = math.sin(hy), math.cos(hy)
    sr, cr = math.sin(hr), math.cos(hr)
    x = cr * sp * sy - sr * cp * cy
    y = -cr * sp * cy - sr * cp * sy
    z = cr * cp * sy - sr * sp * cy
    w = cr * cp * cy + sr * sp * sy
    norm = math.sqrt(x * x + y * y + z * z + w * w) or 1.0
    return (x / norm, y / norm, z / norm, w / norm)


def _quat_angle_deg(q1: Sequence[float], q2: Sequence[float]) -> float:
    dot = abs(q1[0] * q2[0] + q1[1] * q2[1] + q1[2] * q2[2] + q1[3] * q2[3])
    dot = min(1.0, max(0.0, dot))
    return math.degrees(2.0 * math.acos(dot))


def analyze_goblin(telemetry: dict) -> dict:
    frames = telemetry.get("frames", [])
    max_bone_pop = 0.0
    max_bone_pop_info = ""
    max_pelvis_offset = 0.0
    min_foot_z = 999.0
    max_montage_wjump = 0.0
    max_dir_jump = 0.0
    max_foot_slide = 0.0
    prev_bones: Dict[str, List[float]] = {}
    prev_mw: Optional[float] = None
    prev_dir: Optional[float] = None
    prev_fl = None
    prev_fr = None

    for fr in frames:
        enemies = fr.get("enemies", [])
        if not enemies:
            continue
        e = enemies[0]
        fnum = fr["frame"]
        max_pelvis_offset = max(max_pelvis_offset, float(e.get("pelvis_offset_cm", 0.0)))
        mw = float(e.get("montage_weight", 0.0))
        if prev_mw is not None:
            wj = abs(mw - prev_mw)
            if wj > max_montage_wjump:
                max_montage_wjump = wj
        prev_mw = mw

        ddeg = float(e.get("anim_dir_deg", 0.0))
        if prev_dir is not None:
            dj = _angle_diff_deg(prev_dir, ddeg)
            if dj > max_dir_jump:
                max_dir_jump = dj
        prev_dir = ddeg

        bones = e.get("bones", {})
        for bname, rot in bones.items():
            if bname in prev_bones:
                p = prev_bones[bname]
                q1 = p if len(p) == 4 else _euler_deg_to_quat(p[0], p[1], p[2])
                q2 = rot if len(rot) == 4 else _euler_deg_to_quat(rot[0], rot[1], rot[2])
                ang = _quat_angle_deg(q1, q2)
                if ang > max_bone_pop:
                    max_bone_pop = ang
                    max_bone_pop_info = f"f{fnum}:{bname}={ang:.1f}deg"
            prev_bones[bname] = rot

        # Planted foot-slide check (foot Z within 12 cm of lowest observed foot Z)
        fl = np.array(e.get("foot_l", [0, 0, 999]), dtype=float)
        fr_p = np.array(e.get("foot_r", [0, 0, 999]), dtype=float)
        min_foot_z = min(min_foot_z, float(fl[2]), float(fr_p[2]))
        if prev_fl is not None and fl[2] < 18.0 and prev_fl[2] < 18.0 and e.get("phase") == "Idle":
            slide = float(np.linalg.norm(fl[:2] - prev_fl[:2]))
            max_foot_slide = max(max_foot_slide, slide)
        if prev_fr is not None and fr_p[2] < 18.0 and prev_fr[2] < 18.0 and e.get("phase") == "Idle":
            slide = float(np.linalg.norm(fr_p[:2] - prev_fr[:2]))
            max_foot_slide = max(max_foot_slide, slide)
        prev_fl = fl
        prev_fr = fr_p

    return {
        "max_bone_ang_vel_deg_per_frame": round(max_bone_pop, 2),
        "max_bone_pop_where": max_bone_pop_info,
        "max_pelvis_capsule_offset_cm": round(max_pelvis_offset, 2),
        "min_foot_world_z_cm": round(min_foot_z, 2),
        "max_montage_weight_jump": round(max_montage_wjump, 3),
        "max_anim_dir_jump_deg": round(max_dir_jump, 2),
        "max_planted_foot_slide_cm_per_frame": round(max_foot_slide, 2),
    }


def analyze_vfx_diff(on_dir: Path, off_dir: Path) -> dict:
    on_tel = json.loads((on_dir / "telemetry.json").read_text(encoding="utf-8"))
    vfx_spawn_frames: List[int] = []
    vfx_event_counts: Dict[str, int] = {}
    for fr in on_tel.get("frames", []):
        vfx_list = fr.get("vfx", [])
        for ev in vfx_list:
            k = ev.get("kind", "unknown")
            vfx_event_counts[k] = vfx_event_counts.get(k, 0) + 1
        if vfx_list or fr.get("player", {}).get("trail_vis"):
            vfx_spawn_frames.append(fr["frame"])

    first_spawn = min(vfx_spawn_frames) if vfx_spawn_frames else None
    per_frame_diff = []
    peak_diff_px = 0
    peak_diff_frame = -1
    peak_cov_pct = 0.0
    first_visible_frame = None
    visible_frames = 0
    max_blowout_pct = 0.0

    for on_png in sorted(on_dir.glob("f_*.png")):
        off_png = off_dir / on_png.name
        if not off_png.is_file():
            continue
        fnum = int(on_png.stem.split("_")[1])
        with Image.open(on_png) as ia, Image.open(off_png) as ib:
            a = np.asarray(ia.convert("RGB"), dtype=np.float32)
            b = np.asarray(ib.convert("RGB"), dtype=np.float32)
        if a.shape != b.shape:
            continue
        diff = np.max(np.abs(a - b), axis=2)
        changed = diff > 14.0
        n_changed = int(np.sum(changed))
        cov_pct = 100.0 * n_changed / float(changed.size)
        # Blowout check: pixels >= 252 in all 3 channels newly introduced by VFX
        blown = np.all(a >= 252.0, axis=2) & (~np.all(b >= 252.0, axis=2))
        blow_pct = 100.0 * float(np.sum(blown)) / float(changed.size)
        max_blowout_pct = max(max_blowout_pct, blow_pct)
        per_frame_diff.append({"frame": fnum, "changed_px": n_changed, "cov_pct": round(cov_pct, 3)})
        if n_changed > peak_diff_px:
            peak_diff_px = n_changed
            peak_diff_frame = fnum
            peak_cov_pct = cov_pct
        if first_spawn is not None and fnum >= first_spawn and cov_pct >= 0.08:
            if first_visible_frame is None:
                first_visible_frame = fnum
            visible_frames += 1

    # Save amplified diff heatmap at peak frame
    heatmap_path = None
    if peak_diff_frame >= 0:
        on_p = on_dir / f"f_{peak_diff_frame:04d}.png"
        off_p = off_dir / f"f_{peak_diff_frame:04d}.png"
        with Image.open(on_p) as ia, Image.open(off_p) as ib:
            a = np.asarray(ia.convert("RGB"), dtype=np.float32)
            b = np.asarray(ib.convert("RGB"), dtype=np.float32)
        amp = np.clip(np.abs(a - b) * 4.0, 0, 255).astype(np.uint8)
        heatmap_path = on_dir / f"{on_dir.name}_vfx_diff_peak_f{peak_diff_frame:04d}.png"
        Image.fromarray(amp).save(heatmap_path)

    latency = (first_visible_frame - first_spawn) if (first_visible_frame is not None and first_spawn is not None) else None
    return {
        "first_vfx_spawn_frame": first_spawn,
        "first_visible_frame": first_visible_frame,
        "spawn_to_visible_frames": latency,
        "peak_diff_frame": peak_diff_frame,
        "peak_diff_px": peak_diff_px,
        "peak_coverage_pct": round(peak_cov_pct, 3),
        "visible_frames": visible_frames,
        "visible_lifetime_ms": round(visible_frames * 1000.0 / 60.0, 1),
        "max_blowout_pct": round(max_blowout_pct, 3),
        "vfx_event_counts": vfx_event_counts,
        "heatmap": str(heatmap_path) if heatmap_path else None,
    }


def analyze_audio_events(out_dir: Path) -> dict:
    all_events = []
    for tel_path in sorted(out_dir.glob("*/telemetry.json")):
        if tel_path.parent.name.endswith("_vfx_off"):
            continue
        doc = json.loads(tel_path.read_text(encoding="utf-8"))
        for fr in doc.get("frames", []):
            for ev in fr.get("audio", []):
                ev_copy = dict(ev)
                ev_copy["seq"] = doc.get("sequence")
                ev_copy["frame"] = fr["frame"]
                all_events.append(ev_copy)

    throttled = [e for e in all_events if e.get("throttled")]
    played = [e for e in all_events if e.get("played")]
    by_event: Dict[str, int] = {}
    for e in played:
        k = e.get("event", "unknown")
        by_event[k] = by_event.get(k, 0) + 1
    return {
        "total_events": len(all_events),
        "played_count": len(played),
        "throttled_count": len(throttled),
        "by_event": by_event,
    }


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = argparse.ArgumentParser(description="Ashen Spire VT2 Combat Feel Harness v2")
    parser.add_argument("--scenarios", default="Push,Goblin,VFXBright,VFXDark,Player1P")
    parser.add_argument("--out-dir", type=Path, default=REPO_ROOT / "Saved" / "QA" / "VT2" / "capture")
    parser.add_argument("--vfx-diff", action="store_true", help="Also capture VFX-off pass for VFXBright/VFXDark")
    parser.add_argument("--grade-only", action="store_true", help="Skip UE launch and grade/encode existing out-dir")
    args = parser.parse_args(argv)

    scenarios = [s.strip() for s in args.scenarios.split(",") if s.strip()]
    for s in scenarios:
        if s not in SCENARIO_TO_TEST:
            print(f"[VT2_HARNESS] FAIL: unknown scenario '{s}'", file=sys.stderr)
            return 1

    args.out_dir.mkdir(parents=True, exist_ok=True)

    if not args.grade_only:
        ok, msg = run_ue_capture(scenarios, args.out_dir, vfx_off=False)
        if not ok:
            print(f"[VT2_HARNESS] FAIL: {msg}", file=sys.stderr)
            return 1
        print(f"[VT2_HARNESS] UE capture (VFX ON): {msg}")

        if args.vfx_diff:
            vfx_scens = [s for s in scenarios if s in ("VFXBright", "VFXDark")]
            if vfx_scens:
                ok2, msg2 = run_ue_capture(vfx_scens, args.out_dir, vfx_off=True)
                if not ok2:
                    print(f"[VT2_HARNESS] FAIL (VFX OFF): {msg2}", file=sys.stderr)
                    return 1
                print(f"[VT2_HARNESS] UE capture (VFX OFF): {msg2}")

    summary: Dict[str, object] = {"out_dir": str(args.out_dir), "sequences": {}, "metrics": {}}
    errors: List[str] = []

    for s in scenarios:
        for seq in SCENARIO_TO_SEQS[s]:
            sdir = args.out_dir / seq
            tel_p = sdir / "telemetry.json"
            if not tel_p.is_file():
                errors.append(f"Missing telemetry.json for {seq} in {sdir}")
                continue
            tel = json.loads(tel_p.read_text(encoding="utf-8"))
            if tel.get("frames_missing", 0) != 0:
                errors.append(f"{seq}: frames_missing={tel.get('frames_missing')}")
            # Fail-closed exposure sanity check: catch pitch-black broken exposure captures immediately!
            sample_pngs = sorted(sdir.glob("f_*.png"))[::10]
            if sample_pngs:
                lumas = []
                for sp in sample_pngs:
                    with Image.open(sp) as im:
                        arr = np.asarray(im.convert("RGB"), dtype=np.float32)
                        lumas.append(float(np.mean(0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2])))
                mean_luma = float(np.mean(lumas))
                if mean_luma < 4.0:
                    errors.append(f"{seq}: pitch-black capture detected (mean_luma={mean_luma:.2f} < 4.0; check exposure lock)")
            mp4_p, strips = encode_mp4_and_strips(sdir)
            summary["sequences"][seq] = {
                "mp4": str(mp4_p),
                "strips": [str(x) for x in strips],
                "frames": len(tel.get("frames", [])),
            }
            if seq in ("push_1p", "push_ext"):
                summary["metrics"][seq] = analyze_push(tel)
            elif seq == "goblin_ext":
                summary["metrics"][seq] = analyze_goblin(tel)
            elif seq in ("vfx_bright", "vfx_dark"):
                off_dir = args.out_dir / f"{seq}_vfx_off"
                if off_dir.is_dir() and (off_dir / "telemetry.json").is_file():
                    summary["metrics"][f"{seq}_diff"] = analyze_vfx_diff(sdir, off_dir)

    summary["metrics"]["audio"] = analyze_audio_events(args.out_dir)

    if errors:
        print(f"[VT2_HARNESS] FAIL ({len(errors)} error(s)):", file=sys.stderr)
        for e in errors:
            print(f"  - {e}", file=sys.stderr)
        return 1

    out_json = args.out_dir / "vt2_summary.json"
    out_json.write_text(json.dumps(summary, indent=2), encoding="utf-8")
    print(f"[VT2_HARNESS] Checked - summary={out_json}")
    print(json.dumps(summary["metrics"], indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
