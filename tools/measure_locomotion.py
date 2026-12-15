#!/usr/bin/env python3
"""Measure a creature's locomotion clips and write or check Config/Animation/<Id>_Locomotion.json.

  python tools/measure_locomotion.py --creature Goblin --check [--run-ue]
  python tools/measure_locomotion.py --creature Goblin --write [--run-ue]

Samples come from tools/ue5_sample_anim_clips.py (preset set `<id>_locomotion` in Config/QA/visual_harness_presets.json,
whose clip list is read from the same JSON). --run-ue samples headless (-NullRHI) first; otherwise the existing dump
in --samples (default Saved/QA/AnimSlop/<id>_locomotion) is used. Measurement: tools/lib/locomotion_measure.py.

Measured: every clip whose foot_down_s is not null (moving clips): speed_cm_s and foot_down_s per limb (limbs = keys of
sync_markers). --check fails (exit 1) when a speed differs by more than max(SPEED_TOL_CM_S, SPEED_TOL_FRAC x value),
or a foot-down list differs in count or by more than half a frame; also on any missing clip or sampler error.
Success line: MEASURE_LOCOMOTION_OK creature=<Id> mode=<write|check> clips=<n>
"""
from __future__ import annotations

import argparse
import json
import sys
from collections import OrderedDict
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "lib"))
from ashen_paths import REPO_ROOT  # noqa: E402
import locomotion_measure as lm  # noqa: E402

SPEED_TOL_CM_S = 1.0
SPEED_TOL_FRAC = 0.01


def load_samples(sample_dir: Path, names: list[str]) -> dict:
    man_path = sample_dir / "manifest.json"
    if not man_path.is_file():
        raise lm.MeasureError(f"sampler manifest missing: {man_path} (run with --run-ue)")
    man = json.loads(man_path.read_text(encoding="utf-8"))
    if man.get("errors"):
        raise lm.MeasureError(f"sampler errors: {man['errors']}")
    files = {s["name"]: sample_dir / s["file"] for s in man.get("sampled", [])}
    missing = [n for n in names if n not in files or not files[n].is_file()]
    if missing:
        raise lm.MeasureError(f"clips not sampled: {missing}")
    return {n: json.loads(files[n].read_text(encoding="utf-8")) for n in names}


def compare(name: str, old: dict, new: dict, fps: float) -> list[str]:
    errs = []
    a, b = float(old.get("speed_cm_s") or 0.0), float(new["speed_cm_s"])
    tol = max(SPEED_TOL_CM_S, SPEED_TOL_FRAC * abs(b))
    if abs(a - b) > tol:
        errs.append(f"{name}: speed_cm_s JSON {a} vs clip {b} (tolerance {tol:.2f})")
    ofd = old.get("foot_down_s") or {}
    for limb, times in new["foot_down_s"].items():
        ot = ofd.get(limb) or []
        if len(ot) != len(times) or any(abs(x - y) > 0.5 / fps for x, y in zip(ot, times)):
            errs.append(f"{name}: {limb} foot_down_s JSON {ot} vs clip {times}")
    return errs


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--creature", required=True)
    mode = ap.add_mutually_exclusive_group(required=True)
    mode.add_argument("--write", action="store_true")
    mode.add_argument("--check", action="store_true")
    ap.add_argument("--run-ue", action="store_true", help="sample the clips headless first")
    ap.add_argument("--samples", type=Path)
    args = ap.parse_args(argv)

    cid = args.creature
    set_name = f"{cid.lower()}_locomotion"
    path = REPO_ROOT / "Config" / "Animation" / f"{cid}_Locomotion.json"
    sample_dir = args.samples or (REPO_ROOT / "Saved" / "QA" / "AnimSlop" / set_name)
    try:
        if not path.is_file():
            raise lm.MeasureError(f"missing {path}")
        loco = json.loads(path.read_text(encoding="utf-8"), object_pairs_hook=OrderedDict)
        limbs = list((loco.get("sync_markers") or {}).keys())
        band = float(json.loads((REPO_ROOT / "Config" / "QA" / "anim_slop_thresholds.json").read_text(encoding="utf-8"))
                     ["planted_foot_slide"]["planted_height_cm"])
        moving = [n for n, c in loco["clips"].items() if c.get("foot_down_s") is not None]
        if not limbs or not moving:
            raise lm.MeasureError(f"{path.name}: needs sync_markers limbs and clips with foot_down_s")
        if args.run_ue:
            from visual_harness import run_ue_anim_sampler
            ok, msg = run_ue_anim_sampler(set_name, sample_dir)
            print(f"[MEASURE_LOCOMOTION] {msg}")
            if not ok:
                return 1
        docs = load_samples(sample_dir, moving)
        errs, root = [], loco.get("root_bone", "root")
        for n in moving:
            new = lm.measure_clip(docs[n], limbs, band, root)
            if args.write:
                loco["clips"][n]["speed_cm_s"] = new["speed_cm_s"]
                loco["clips"][n]["foot_down_s"] = new["foot_down_s"]
            else:
                errs += compare(n, loco["clips"][n], new, float(docs[n]["fps"]))
            print(f"[MEASURE_LOCOMOTION] {n} speed {new['speed_cm_s']} cm/s foot_down {new['foot_down_s']}")
    except (lm.MeasureError, KeyError, ValueError, OSError) as exc:
        print(f"[MEASURE_LOCOMOTION] FAIL: {exc}", file=sys.stderr)
        return 1
    if errs:
        for e in errs:
            print(f"[MEASURE_LOCOMOTION] DRIFT {e}", file=sys.stderr)
        print(f"[MEASURE_LOCOMOTION] FAIL creature={cid} drift={len(errs)}", file=sys.stderr)
        return 1
    if args.write:
        path.write_text(json.dumps(loco, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(f"MEASURE_LOCOMOTION_OK creature={cid} mode={'write' if args.write else 'check'} clips={len(moving)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
