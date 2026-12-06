#!/usr/bin/env python3
"""
Ashen Spire — Headless Unreal Insights CLI Profiler & Frame-Pacing Gate
-----------------------------------------------------------------------
Parses UE 5.8 `.utrace` captures via `UnrealInsights.exe -NoUI -AutoQuit`
into CSV timing stats and validates against our RTX 4080 100–120+ FPS budget
(target <= 8.33 ms / 120 FPS, hard gate <= 10.0 ms / 100 FPS).

Usage:
  python tools/pipeline/profile_insights.py --trace Saved/Profiling/gauntlet.utrace
"""

from __future__ import annotations

import argparse
import csv
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from ashen_paths import unreal_insights_exe  # noqa: E402  (UE5_ROOT env var)

DEFAULT_INSIGHTS_EXE = unreal_insights_exe() if os.environ.get("UE5_ROOT") else None


def parse_timer_stats(csv_path: Path) -> list[dict]:
    if not csv_path.exists():
        return []
    rows = []
    with open(csv_path, "r", encoding="utf-8-sig", newline="") as f:
        reader = csv.DictReader(f)
        for r in reader:
            name = r.get("Name") or r.get("TimerName") or ""
            incl_avg = r.get("InclAvg") or r.get("InclusiveAvg") or r.get("Avg") or "0"
            incl_max = r.get("InclMax") or r.get("InclusiveMax") or r.get("Max") or "0"
            try:
                avg_ms = float(incl_avg) * (1000.0 if float(incl_avg) < 0.5 else 1.0)
                max_ms = float(incl_max) * (1000.0 if float(incl_max) < 0.5 else 1.0)
            except ValueError:
                continue
            rows.append({"name": name, "avg_ms": round(avg_ms, 3), "max_ms": round(max_ms, 3)})
    rows.sort(key=lambda x: x["avg_ms"], reverse=True)
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description="Headless Unreal Insights .utrace -> JSON perf report")
    ap.add_argument("--trace", type=Path, required=True, help="Path to .utrace capture")
    ap.add_argument("--insights-exe", type=Path, default=DEFAULT_INSIGHTS_EXE)
    ap.add_argument("--target-ms", type=float, default=8.33, help="Target frame time ms (8.33 = 120 FPS)")
    ap.add_argument("--max-ms", type=float, default=10.0, help="Hard ceiling frame time ms (10.0 = 100 FPS)")
    ap.add_argument("--top", type=int, default=15, help="Top N hottest timers to include")
    args = ap.parse_args()

    if args.insights_exe is None or not args.insights_exe.exists():
        print(json.dumps({"status": "FAIL", "error": f"UnrealInsights.exe not found at {args.insights_exe}"}))
        return 1
    if not args.trace.exists():
        print(json.dumps({"status": "FAIL", "error": f"Trace file not found: {args.trace}"}))
        return 1

    with tempfile.TemporaryDirectory(prefix="ashen_insights_") as td:
        out_dir = Path(td)
        timers_csv = out_dir / "timers.csv"
        threads_csv = out_dir / "threads.csv"
        rsp = out_dir / "export.rsp"
        rsp.write_text(
            f'TimingInsights.ExportThreads "{threads_csv}"\n'
            f'TimingInsights.ExportTimerStatistics "{timers_csv}"\n',
            encoding="utf-8",
        )

        cmd = [
            str(args.insights_exe),
            f"-OpenTraceFile={args.trace.resolve()}",
            "-NoUI",
            "-AutoQuit",
            f"-ExecOnAnalysisCompleteCmd=@={rsp}",
        ]
        proc = subprocess.run(cmd, capture_output=True, text=True, timeout=180)
        timers = parse_timer_stats(timers_csv)
        top_timers = timers[: args.top]

        # Extract headline frame timer if present
        frame_row = next((t for t in timers if t["name"].lower() in {"frametime", "frame", "gamethread"}), None)
        verdict = "PASS"
        if proc.returncode != 0:
            verdict = "FAIL"
        elif frame_row and frame_row["avg_ms"] > args.max_ms:
            verdict = "FAIL"

        print(json.dumps({
            "status": verdict,
            "trace": str(args.trace),
            "exit_code": proc.returncode,
            "budget_target_ms": args.target_ms,
            "budget_hard_max_ms": args.max_ms,
            "headline_frame": frame_row,
            "top_timers": top_timers,
        }, indent=2))
        return 0 if verdict == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main())
