#!/usr/bin/env python3
"""Tests for tools/lib/locomotion_measure.py and tools/measure_locomotion.py on synthetic clips (pure Python + numpy, no UE).

A synthetic in-place gait: each foot is planted (Z = 0, sliding backward relative to the root at a known speed) for half
the cycle and swings (raised arc) for the other half, the two feet half a cycle apart. The measurement must recover the
speed and the foot-down frames, exclude the duplicated loop frame, fail closed on bad dumps, and --check must exit 1 on
drift. Run: python tools/test_locomotion_measure.py
"""
from __future__ import annotations

import json
import sys
import tempfile
from pathlib import Path

import numpy as np

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS))
sys.path.insert(0, str(TOOLS / "lib"))
import locomotion_measure as lm  # noqa: E402
import measure_locomotion as ml  # noqa: E402

FPS = 30.0
BAND = 2.5
FAILURES: list[str] = []
CHECKS = 0


def check(cond: bool, what: str) -> None:
    global CHECKS
    CHECKS += 1
    if not cond:
        FAILURES.append(what)


def gait(speed: float = 300.0, frames: int = 24, loop: bool = True, phase_r: int = 12, name: str = "Synthetic") -> dict:
    """Planted on frames [phase, phase + frames/2), Z = 0 and moving backward at `speed`; swing arc otherwise.
    With loop=True the dump has frames + 1 samples (last duplicates frame 0), like the UE sampler."""
    n = frames + (1 if loop else 0)
    half = frames // 2
    pos = np.zeros((n, 3, 3))
    for f in range(n):
        i = f % frames
        pos[f, 0] = (0.0, 0.0, 90.0)  # root, in place
        for b, ph in ((1, 0), (2, phase_r)):
            k = (i - ph) % frames
            if k < half:  # stance: slide back linearly at `speed`
                x, z = (half / 2 - k) * speed / FPS, 0.0
            else:  # swing: return forward on a raised arc (well above the band)
                s = (k - half) / half
                x, z = (-half / 2 + s * half) * speed / FPS, 10.0 + 20.0 * np.sin(np.pi * s)
            pos[f, b] = (x, 15.0 if b == 1 else -15.0, z)
    return {"name": name, "fps": FPS, "loop": loop, "bones": ["root", "foot_l", "foot_r"], "pos": pos.tolist()}


def expect_error(fn, what: str) -> None:
    try:
        fn()
    except lm.MeasureError:
        check(True, what)
        return
    check(False, f"{what}: no MeasureError")


def test_measure() -> None:
    m = lm.measure_clip(gait(300.0), ["foot_l", "foot_r"], BAND)
    check(abs(m["speed_cm_s"] - 300.0) <= 0.5, f"speed 300 recovered (got {m['speed_cm_s']})")
    check(m["foot_down_s"] == {"foot_l": [0.0], "foot_r": [round(12 / FPS, 4)]}, f"foot-down frames 0/12 (got {m['foot_down_s']})")
    m2 = lm.measure_clip(gait(450.0, phase_r=8), ["foot_l", "foot_r"], BAND)
    check(abs(m2["speed_cm_s"] - 450.0) <= 0.5, f"speed 450 recovered (got {m2['speed_cm_s']})")
    check(m2["foot_down_s"]["foot_r"] == [round(8 / FPS, 4)], f"foot_r down at frame 8 (got {m2['foot_down_s']})")
    # Non-looping dump: same answer, no duplicate frame to drop.
    m3 = lm.measure_clip(gait(300.0, loop=False), ["foot_l", "foot_r"], BAND)
    check(m3["foot_down_s"]["foot_l"] == [0.0], f"non-loop foot_l down at 0 (got {m3['foot_down_s']})")


def test_loop_frame_excluded() -> None:
    # Duplicate end frame planted while the frame before it is not: counted as a second foot-down unless excluded.
    d = gait(300.0, phase_r=12)
    pos = np.asarray(d["pos"])
    pos[-2, 1, 2] = 25.0  # foot_l raised on the frame before the duplicate
    d["pos"] = pos.tolist()
    check(lm.foot_down_times(d, "foot_l", BAND) == [0.0], "loop: duplicate last frame not counted as a foot-down")
    d["loop"] = False
    got = lm.foot_down_times(d, "foot_l", BAND)
    check(got == [round(24 / FPS, 4)], f"same dump without loop reads the last frame as the foot-down (got {got})")


def test_fail_closed() -> None:
    d = gait()
    d["bones"] = ["root", "ball_l", "foot_r"]
    expect_error(lambda: lm.measure_clip(d, ["foot_l"], BAND), "missing bone -> MeasureError")
    d = gait()
    d["pos"][3][1][0] = float("nan")
    expect_error(lambda: lm.measure_clip(d, ["foot_l"], BAND), "NaN -> MeasureError")
    d = gait()
    d["pos"] = d["pos"][:2]
    expect_error(lambda: lm.measure_clip(d, ["foot_l"], BAND), "<3 frames -> MeasureError")
    d = gait(loop=False)
    pos = np.asarray(d["pos"])
    pos[:, 1, 2] = 0.0  # always planted: never *enters* the band
    d["pos"] = pos.tolist()
    expect_error(lambda: lm.foot_down_times(d, "foot_l", BAND), "never plants -> MeasureError")
    expect_error(lambda: lm.measure_clip(gait(), [], BAND), "no limbs -> MeasureError")


def test_sampler_clips() -> None:
    base = "/Game/Art/Animations/Goblin"
    loco = {"clip_dir": base, "clips": {"A_Goblin_Idle": {"speed_cm_s": 0}, "A_Goblin_Run_F": {"speed_cm_s": 400.0}}}
    got = lm.sampler_clips(loco)
    check(got == [{"path": f"{base}/A_Goblin_Idle", "kind": "idle", "loop": True},
                  {"path": f"{base}/A_Goblin_Run_F", "kind": "walk", "loop": True}],
          f"sampler_clips (got {got})")
    expect_error(lambda: lm.sampler_clips({"clips": {}}), "sampler_clips without clip_dir/clips -> MeasureError")


def write_samples(tmp: Path, docs: dict) -> None:
    sampled = []
    for n, d in docs.items():
        (tmp / f"{n}.json").write_text(json.dumps(d), encoding="utf-8")
        sampled.append({"name": n, "file": f"{n}.json"})
    (tmp / "manifest.json").write_text(json.dumps({"sampled": sampled, "errors": []}), encoding="utf-8")


def test_cli_check() -> None:
    """--check against the real Goblin JSON with synthetic dumps: exit 1 on drift, 1 on a missing clip. Never writes."""
    path = REPO / "Config" / "Animation" / "Goblin_Locomotion.json"
    before = path.read_bytes()
    loco = json.loads(before)
    moving = {n: c for n, c in loco["clips"].items() if c.get("foot_down_s") is not None}
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        write_samples(tmp, {n: gait(100.0, name=n) for n in moving})  # 100 cm/s: far from every JSON speed
        check(ml.main(["--creature", "Goblin", "--check", "--samples", str(tmp)]) == 1, "--check exits 1 on speed drift")
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        write_samples(tmp, {n: gait(100.0, name=n) for n in list(moving)[:-1]})
        check(ml.main(["--creature", "Goblin", "--check", "--samples", str(tmp)]) == 1, "--check exits 1 on a missing clip")
    with tempfile.TemporaryDirectory() as td:
        check(ml.main(["--creature", "Goblin", "--check", "--samples", td]) == 1, "--check exits 1 without a manifest")
    check(ml.main(["--creature", "NoSuchCreature", "--check"]) == 1, "--check exits 1 on a missing creature JSON")
    check(path.read_bytes() == before, "--check never rewrites the JSON")
    # compare(): inside tolerance passes, outside fails, foot-down off by a frame fails.
    old = {"speed_cm_s": 488.0, "foot_down_s": {"foot_l": [0.0], "foot_r": [0.2167]}}
    check(ml.compare("c", old, {"speed_cm_s": 492.0, "foot_down_s": old["foot_down_s"]}, FPS) == [], "4 cm/s at 488 within 1%")
    check(ml.compare("c", old, {"speed_cm_s": 494.0, "foot_down_s": old["foot_down_s"]}, FPS) != [], "6 cm/s at 488 is drift")
    check(ml.compare("c", old, {"speed_cm_s": 488.0, "foot_down_s": {"foot_l": [0.0], "foot_r": [0.25]}}, FPS) != [],
          "foot-down one frame late is drift")


if __name__ == "__main__":
    for t in (test_measure, test_loop_frame_excluded, test_fail_closed, test_sampler_clips, test_cli_check):
        t()
    for f in FAILURES:
        print(f"FAIL: {f}")
    if FAILURES or CHECKS == 0:
        print(f"LOCOMOTION_MEASURE_TESTS_FAIL failures={len(FAILURES)} checks={CHECKS}")
        sys.exit(1)
    print(f"LOCOMOTION_MEASURE_TESTS_OK checks={CHECKS}")
