#!/usr/bin/env python3
"""
Ashen Spire — Headless Unreal Insights CLI Profiler & Frame-Pacing Gate
-----------------------------------------------------------------------
Parses UE 5.9 `.utrace` captures via `UnrealInsights.exe -NoUI -AutoQuit`
into per-frame Game Frames timing events + steady-state timer statistics,
and validates against our RTX 4080 100–120+ FPS budget
(target <= 8.33 ms / 120 FPS, hard gate <= 10.0 ms / 100 FPS).

Usage:
  python tools/pipeline/profile_insights.py --trace Saved/Profiling/standalone_dungeon_gym.utrace
"""

from __future__ import annotations

import argparse
import csv
import json
import math
import os
import statistics
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ashen_paths import hidden_popen_kwargs, unreal_insights_exe  # noqa: E402  (UE5_ROOT env var)

DEFAULT_INSIGHTS_EXE = unreal_insights_exe() if os.environ.get("UE5_ROOT") else None


def parse_game_frames(csv_path: Path, warmup_sec: float) -> tuple[dict | None, tuple[float, float] | None]:
    """Parse ExportTimingEvents for 'Game Frames' -> (stats dict, (steady_start_s, steady_end_s))."""
    if not csv_path.exists():
        return None, None
    frames: list[tuple[float, float, float]] = []
    with open(csv_path, "r", encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f):
            try:
                s = float(r["StartTime"])
                e = float(r["EndTime"])
            except (KeyError, ValueError):
                continue
            if math.isfinite(s) and math.isfinite(e) and e > s:
                frames.append((s, e, (e - s) * 1000.0))
    if not frames:
        return None, None

    t0 = frames[0][0]
    steady = [f for f in frames if (f[0] - t0) >= warmup_sec]
    if len(steady) < 10:
        steady = frames
    durs = [f[2] for f in steady]
    durs_sorted = sorted(durs)
    n = len(durs_sorted)
    avg_ms = statistics.mean(durs)
    stats = {
        "total_frames": len(frames),
        "steady_frames": n,
        "warmup_sec": warmup_sec,
        "avg_ms": round(avg_ms, 3),
        "avg_fps": round(1000.0 / avg_ms, 1) if avg_ms > 0 else 0.0,
        "med_ms": round(statistics.median(durs), 3),
        "p95_ms": round(durs_sorted[min(n - 1, int(n * 0.95))], 3),
        "p99_ms": round(durs_sorted[min(n - 1, int(n * 0.99))], 3),
        "min_ms": round(durs_sorted[0], 3),
        "max_ms": round(durs_sorted[-1], 3),
    }
    return stats, (steady[0][0], steady[-1][1])


def parse_timer_stats(csv_path: Path) -> list[dict]:
    if not csv_path.exists():
        return []
    rows = []
    with open(csv_path, "r", encoding="utf-8-sig", newline="") as f:
        for r in csv.DictReader(f):
            name = r.get("Name") or r.get("TimerName") or ""
            incl_avg = r.get("I.Avg") or r.get("InclAvg") or r.get("InclusiveAvg") or r.get("Avg") or ""
            incl_max = r.get("I.Max") or r.get("InclMax") or r.get("InclusiveMax") or r.get("Max") or ""
            incl_med = r.get("I.Med") or r.get("InclMed") or ""
            incl_tot = r.get("Incl") or ""
            if not name or not incl_avg:
                continue
            try:
                avg_ms = float(incl_avg) * 1000.0
                max_ms = float(incl_max) * 1000.0 if incl_max else 0.0
                med_ms = float(incl_med) * 1000.0 if incl_med else 0.0
                total_s = float(incl_tot) if incl_tot else 0.0
                cnt = int(r.get("Count") or 0)
            except ValueError:
                continue
            rows.append({
                "name": name,
                "count": cnt,
                "total_s": round(total_s, 3),
                "avg_ms": round(avg_ms, 3),
                "med_ms": round(med_ms, 3),
                "max_ms": round(max_ms, 3),
            })
    rows.sort(key=lambda x: x["total_s"], reverse=True)
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description="Headless Unreal Insights .utrace -> JSON perf report")
    ap.add_argument("--trace", type=Path, required=True, help="Path to .utrace capture")
    ap.add_argument("--insights-exe", type=Path, default=DEFAULT_INSIGHTS_EXE)
    ap.add_argument("--target-ms", type=float, default=8.33, help="Target frame time ms (8.33 = 120 FPS)")
    ap.add_argument("--max-ms", type=float, default=10.0, help="Hard ceiling frame time ms (10.0 = 100 FPS)")
    ap.add_argument("--warmup-sec", type=float, default=3.0, help="Warm-up seconds to skip for steady-state stats")
    ap.add_argument("--top", type=int, default=15, help="Top N hottest steady-state timers to include")
    args = ap.parse_args()

    if args.insights_exe is None or not args.insights_exe.exists():
        print(json.dumps({"status": "FAIL", "error": f"UnrealInsights.exe not found at {args.insights_exe}"}))
        return 1
    if not args.trace.exists():
        print(json.dumps({"status": "FAIL", "error": f"Trace file not found: {args.trace}"}))
        return 1

    with tempfile.TemporaryDirectory(prefix="ashen_insights_") as td:
        out_dir = Path(td)
        frames_csv = out_dir / "game_frames.csv"
        timers_csv = out_dir / "timers.csv"
        rsp1 = out_dir / "export_frames.rsp"
        # UE 5.9 UnrealInsights treats quotes around output paths in .rsp files literally.
        rsp1.write_text(
            f'TimingInsights.ExportTimingEvents {frames_csv} -threads="Game Frames"\n',
            encoding="utf-8",
        )
        proc1 = subprocess.run(
            [
                str(args.insights_exe),
                f"-OpenTraceFile={args.trace.resolve()}",
                "-NoUI",
                "-AutoQuit",
                f"-ExecOnAnalysisCompleteCmd=@={rsp1}",
            ],
            capture_output=True,
            text=True,
            timeout=180, **hidden_popen_kwargs()
        )
        frame_stats, steady_win = parse_game_frames(frames_csv, args.warmup_sec)

        timers: list[dict] = []
        proc2_rc = 0
        if steady_win is not None:
            s_t, e_t = steady_win
            rsp2 = out_dir / "export_timers.rsp"
            rsp2.write_text(
                f"TimingInsights.ExportTimerStatistics {timers_csv} -startTime={s_t:.3f} -endTime={e_t:.3f}\n",
                encoding="utf-8",
            )
            proc2 = subprocess.run(
                [
                    str(args.insights_exe),
                    f"-OpenTraceFile={args.trace.resolve()}",
                    "-NoUI",
                    "-AutoQuit",
                    f"-ExecOnAnalysisCompleteCmd=@={rsp2}",
                ],
                capture_output=True,
                text=True,
                timeout=180, **hidden_popen_kwargs()
            )
            proc2_rc = proc2.returncode
            timers = parse_timer_stats(timers_csv)

        # Fail closed on missing frames, empty timers, non-zero exit, or budget breach (AGENTS.md honesty rule 4)
        verdict = "PASS"
        if proc1.returncode != 0 or proc2_rc != 0 or frame_stats is None or not timers:
            verdict = "FAIL"
        elif frame_stats["avg_ms"] > args.max_ms:
            verdict = "FAIL"

        print(json.dumps({
            "status": verdict,
            "trace": str(args.trace),
            "exit_code": proc1.returncode or proc2_rc,
            "budget_target_ms": args.target_ms,
            "budget_hard_max_ms": args.max_ms,
            "headline_frame": frame_stats,
            "top_timers": timers[: args.top],
        }, indent=2))
        return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
