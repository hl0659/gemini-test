#!/usr/bin/env python3
"""Planted-defect tests for the animation slop gate (tools/anim_slop_metrics.py + visual_harness.py --anim-slop).

Every metric must FAIL on a synthetic track carrying its defect and PASS on the clean track, using the real
Config/QA/anim_slop_thresholds.json. Also checks fail-closed paths (NaN, wrong FPS, missing clip, harness exit code).
Pure Python + numpy; no UE. Run: python tools/test_anim_slop_metrics.py
"""
from __future__ import annotations

import copy
import json
import math
import sys
import tempfile
from pathlib import Path

import numpy as np

TOOLS = Path(__file__).resolve().parent
REPO = TOOLS.parent
sys.path.insert(0, str(TOOLS))
import anim_slop_metrics as asm  # noqa: E402
import visual_harness as vh  # noqa: E402

TH = json.loads((REPO / "Config" / "QA" / "anim_slop_thresholds.json").read_text(encoding="utf-8"))
FPS = int(TH["baseline_fps"])
GRIP = [-6.307, 3.658, -1.991]
CHECKS: list[str] = []
FAILURES: list[str] = []


def check(name: str, cond: bool, detail: str = "") -> None:
    CHECKS.append(name)
    if not cond:
        FAILURES.append(f"{name}: {detail}")


def verdict(clip: dict, metric: str) -> str:
    for r in clip["results"]:
        if r["metric"] == metric:
            return r["verdict"]
    return "MISSING"


def expect(name: str, doc: dict, metric: str, want: str, limbs=(), grip=GRIP) -> dict:
    clip = asm.grade_clip(doc, TH, limbs, grip)
    got = verdict(clip, metric)
    detail = [r for r in clip["results"] if r["metric"] == metric]
    check(name, got == want, f"{metric} expected {want}, got {got} {detail}")
    return clip


def expect_error(name: str, fn) -> None:
    try:
        fn()
    except asm.SampleError:
        check(name, True)
        return
    check(name, False, "expected SampleError")


# ----------------------------------------------------------------------------- synthetic builders

def quat_from_axes(x: np.ndarray, y: np.ndarray, z: np.ndarray) -> np.ndarray:
    m = np.stack([x, y, z], axis=-1)  # columns = local axes in parent space
    t = np.trace(m)
    if t > 0:
        s = math.sqrt(t + 1.0) * 2
        return np.array([(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, 0.25 * s])
    i = int(np.argmax(np.diag(m)))
    j, k = (i + 1) % 3, (i + 2) % 3
    s = math.sqrt(1.0 + m[i, i] - m[j, j] - m[k, k]) * 2
    q = np.zeros(4)
    q[i] = 0.25 * s
    q[j] = (m[j, i] + m[i, j]) / s
    q[k] = (m[k, i] + m[i, k]) / s
    q[3] = (m[k, j] - m[j, k]) / s
    return q


def roll(axis: np.ndarray, v: np.ndarray, deg: float) -> np.ndarray:
    a = math.radians(deg)
    return v * math.cos(a) + np.cross(axis, v) * math.sin(a) + axis * np.dot(axis, v) * (1 - math.cos(a))


def attack_doc(vector: str = "SlashRight", n_w: int = 12, n_a: int = 8, n_r: int = 10, mode: str = "arc",
               roll_active_deg: float = 0.0, roll_windup_deg: float = 0.0, windup_theta_deg: float = -60.0,
               grip_offset=(0.0, 0.0, 0.0), active_drop_cm: float = 0.0) -> dict:
    """Synthetic 1P swing in UE camera space (+X fwd, +Y right, +Z up). 'arc' = horizontal L->R sweep with the edge
    leading and the flat facing up; 'flat' = blade held vertical and dragged L->R (flat faces the camera)."""
    phases = ["Windup"] * n_w + ["Active"] * n_a + ["Recovery"] * n_r
    hand_p = np.array([20.0, 0.0, -20.0])
    tr = {k: [] for k in ("hand", "blade_up", "blade_edge", "blade_flat", "hand_bone_pos", "hand_bone_quat")}
    quats = []
    for i, ph in enumerate(phases):
        if ph == "Windup":
            a = i / max(n_w - 1, 1)
            theta = -30.0 + (windup_theta_deg + 30.0) * a
            r = roll_windup_deg * a
        elif ph == "Active":
            a = (i - n_w + 1) / n_a
            theta = windup_theta_deg + (60.0 - windup_theta_deg) * a
            r = roll_active_deg
        else:
            a = (i - n_w - n_a + 1) / n_r
            theta = 60.0 - 30.0 * a
            r = roll_active_deg * (1 - a)
        if mode == "flat":
            y = -40.0 + 80.0 * (i / (len(phases) - 1))
            hand = np.array([50.0, y, -10.0])
            up, edge = np.array([0.0, 0.0, 1.0]), np.array([0.0, 1.0, 0.0])
        else:
            t = math.radians(theta)
            drop = active_drop_cm * (0.0 if ph == "Windup" else (a if ph == "Active" else 1.0))
            hand = hand_p - np.array([0.0, 0.0, drop])
            up = np.array([math.cos(t), math.sin(t), 0.0])
            edge = np.array([-math.sin(t), math.cos(t), 0.0])
        edge = roll(up, edge, r)
        flat = np.cross(up, edge)
        q = quat_from_axes(edge, flat, up)
        sock = hand + np.asarray(grip_offset)
        tr["hand"].append(sock.tolist())
        tr["blade_up"].append(up.tolist())
        tr["blade_edge"].append(edge.tolist())
        tr["blade_flat"].append(flat.tolist())
        tr["hand_bone_quat"].append(q.tolist())
        tr["hand_bone_pos"].append((hand - asm.qrot(q, np.asarray(GRIP))).tolist())
        quats.append([[0, 0, 0, 1], q.tolist()])
    n = len(phases)
    return {"schema": 1, "name": f"synthetic_{vector}", "fps": FPS, "kind": "attack", "loop": False, "frame_count": n,
            "bones": ["root", "hand_r"], "parents": [-1, 0],
            "ref_local_pos": [[0, 0, 0], [0, 0, 0]], "ref_local_quat": [[0, 0, 0, 1], [0, 0, 0, 1]],
            "pos": [[[0, 0, 0], tr["hand_bone_pos"][i]] for i in range(n)], "quat": quats, "phase": phases,
            "tags": {"cut_frames": [], "hitstop_frames": []}, "cam": tr,
            "attack": {"vector": vector, "blade_length_cm": 76.0}}


LIMBS = ["foot_fl", "foot_fr", "foot_bl", "foot_br"]
REST = {"foot_fl": (15.0, 35.0, 2.0), "foot_fr": (-15.0, 35.0, 2.0), "foot_bl": (15.0, -45.0, 6.0), "foot_br": (-15.0, -45.0, 6.0)}


def legs_doc(kind: str, frames: int = 61, stance_offset_cm=None, slide_extra_cms=None, phase_shift=None) -> dict:
    """Quadruped-ish limbs. Idle: feet still at rest height. Walk/run: in-place cycle, stance moves backwards at a
    constant speed (one period = frames - 1, so the last frame equals the first)."""
    stance_offset_cm = stance_offset_cm or {}
    slide_extra_cms = slide_extra_cms or {}
    phase_shift = phase_shift or {"foot_fl": 0.0, "foot_fr": 0.5, "foot_bl": 0.5, "foot_br": 0.0}
    bones = ["root"] + LIMBS
    pos = np.zeros((frames, len(bones), 3))
    period = frames - 1
    for b, limb in enumerate(LIMBS, start=1):
        x0, y0, rz = REST[limb]
        off = stance_offset_cm.get(limb, 0.0)
        for f in range(frames):
            if kind in ("idle", "turn"):
                pos[f, b] = (x0, y0 + slide_extra_cms.get(limb, 0.0) * f / FPS, rz + off)
                continue
            ph = (f / period + phase_shift[limb]) % 1.0
            stance = 0.6
            if ph < stance:
                s = ph / stance
                y = y0 + 20.0 - 40.0 * s + slide_extra_cms.get(limb, 0.0) * (s * stance * period / FPS)
                z = rz + off
            else:
                s = (ph - stance) / (1 - stance)
                y = y0 - 20.0 + 40.0 * (0.5 - 0.5 * math.cos(math.pi * s))
                if limb in slide_extra_cms:
                    y += slide_extra_cms[limb] * stance * period / FPS * (0.5 + 0.5 * math.cos(math.pi * s))
                z = rz + off + 12.0 * math.sin(math.pi * s)
            pos[f, b] = (x0, y, z)
    quat = np.zeros((frames, len(bones), 4))
    quat[..., 3] = 1.0
    ref = [[0, 0, 0]] + [list(REST[l]) for l in LIMBS]
    return {"schema": 1, "name": f"synthetic_{kind}", "fps": FPS, "kind": kind, "loop": kind != "turn",
            "frame_count": frames, "bones": bones, "parents": [-1, 0, 0, 0, 0],
            "ref_local_pos": ref, "ref_local_quat": [[0, 0, 0, 1]] * len(bones),
            "pos": pos.tolist(), "quat": quat.tolist(), "tags": {"cut_frames": [], "hitstop_frames": []}}


# ----------------------------------------------------------------------------- tests

def test_attack_metrics() -> None:
    clean = asm.grade_clip(attack_doc(), TH, (), GRIP)
    for m in ("edge_lead", "flat_facing", "direction", "windup_plane", "rotation_snap", "grip_drift"):
        check(f"clean_attack_{m}_passes", verdict(clean, m) == "PASS", str(clean["results"]))
    check("clean_attack_clip_passes", clean["verdict"] == "PASS", str(clean["results"]))

    expect("edge_lead_fails_on_rolled_blade", attack_doc(roll_active_deg=50.0), "edge_lead", "FAIL")
    expect("edge_lead_exempt_on_push", attack_doc(vector="Push", roll_active_deg=50.0), "edge_lead", "N/A")
    expect("flat_facing_fails_when_flat_faces_camera", attack_doc(mode="flat"), "flat_facing", "FAIL")
    expect("direction_fails_on_wrong_label", attack_doc(vector="SlashLeft"), "direction", "FAIL")
    expect("direction_fails_on_steep_diagonal", attack_doc(active_drop_cm=150.0), "direction", "FAIL")
    expect("direction_warns_between_bands", attack_doc(active_drop_cm=80.0), "direction", "WARN")
    expect("direction_fails_on_overhead_label", attack_doc(vector="Overhead"), "direction", "FAIL")
    expect("windup_fails_on_wrong_start_side", attack_doc(windup_theta_deg=20.0), "windup_plane", "FAIL")
    expect("windup_fails_on_plane_mismatch", attack_doc(roll_windup_deg=60.0), "windup_plane", "FAIL")
    expect("grip_drift_fails_at_2cm", attack_doc(grip_offset=(0.0, 2.0, 0.0)), "grip_drift", "FAIL")
    expect("grip_drift_passes_at_1cm", attack_doc(grip_offset=(0.0, 1.0, 0.0)), "grip_drift", "PASS")


def test_snap() -> None:
    doc = legs_doc("idle")
    expect("snap_clean_idle_passes", doc, "rotation_snap", "PASS", LIMBS)
    bad = copy.deepcopy(doc)
    q30 = [0.0, 0.0, math.sin(math.radians(15)), math.cos(math.radians(15))]
    for f in range(30, 61):
        bad["quat"][f][2] = q30
    expect("snap_fails_on_30deg_step", bad, "rotation_snap", "FAIL", LIMBS)
    bad["tags"]["cut_frames"] = [30]
    expect("snap_skips_tagged_cut_frame", bad, "rotation_snap", "PASS", LIMBS)
    small = copy.deepcopy(doc)
    q20 = [0.0, 0.0, math.sin(math.radians(10)), math.cos(math.radians(10))]
    for f in range(30, 61):
        small["quat"][f][2] = q20
    expect("snap_passes_20deg_step", small, "rotation_snap", "PASS", LIMBS)


def test_contact_and_slide() -> None:
    expect("contact_idle_clean_passes", legs_doc("idle"), "foot_contact", "PASS", LIMBS)
    expect("contact_idle_fails_on_3cm_sink", legs_doc("idle", stance_offset_cm={"foot_fl": -3.0}), "foot_contact", "FAIL", LIMBS)
    expect("contact_idle_warns_on_1p8cm", legs_doc("idle", stance_offset_cm={"foot_fl": -1.8}), "foot_contact", "WARN", LIMBS)
    for kind in ("walk", "run"):
        expect(f"contact_{kind}_clean_passes", legs_doc(kind), "foot_contact", "PASS", LIMBS)
        expect(f"contact_{kind}_fails_on_6p9cm_hover", legs_doc(kind, stance_offset_cm={"foot_fr": 6.9}), "foot_contact", "FAIL", LIMBS)
        expect(f"contact_{kind}_fails_on_3cm_sink", legs_doc(kind, stance_offset_cm={"foot_bl": -3.0}), "foot_contact", "FAIL", LIMBS)
    expect("slide_walk_clean_passes", legs_doc("walk"), "foot_slide", "PASS", LIMBS)
    expect("slide_walk_fails_on_one_skating_foot", legs_doc("walk", slide_extra_cms={"foot_fl": 40.0}), "foot_slide", "FAIL", LIMBS)
    expect("slide_run_fails_on_skating_foot", legs_doc("run", frames=34, slide_extra_cms={"foot_fl": 120.0}), "foot_slide", "FAIL", LIMBS)
    expect("slide_idle_clean_passes", legs_doc("idle"), "foot_slide", "PASS", LIMBS)
    expect("slide_idle_warns_on_5cm_drift", legs_doc("idle", slide_extra_cms={"foot_fl": 5.0}), "foot_slide", "WARN", LIMBS)


def test_loop_seam() -> None:
    expect("seam_clean_walk_passes", legs_doc("walk"), "loop_seam", "PASS", LIMBS)
    bad = legs_doc("walk")
    bad["pos"][-1][1][1] += 4.0
    expect("seam_fails_on_4cm_pop", bad, "loop_seam", "FAIL", LIMBS)
    rot = legs_doc("idle")
    rot["quat"][-1][1] = [0.0, 0.0, math.sin(math.radians(7.5)), math.cos(math.radians(7.5))]
    expect("seam_fails_on_15deg_pop", rot, "loop_seam", "FAIL", LIMBS)


def test_fail_closed() -> None:
    nan = legs_doc("idle")
    nan["pos"][5][1][2] = float("nan")
    expect_error("nan_sample_raises", lambda: asm.grade_clip(nan, TH, LIMBS, None))
    fps = legs_doc("idle")
    fps["fps"] = 30
    expect_error("wrong_fps_raises", lambda: asm.grade_clip(fps, TH, LIMBS, None))
    expect_error("missing_limb_raises", lambda: asm.grade_clip(legs_doc("idle"), TH, ["no_such_bone"], None))
    short = legs_doc("idle")
    short["frame_count"] = 99
    expect_error("frame_count_mismatch_raises", lambda: asm.grade_clip(short, TH, LIMBS, None))


def _write_set(root: Path, name: str, docs: list, expected: list) -> None:
    d = root / name
    d.mkdir(parents=True)
    man = {"set": name, "expected": expected, "sampled": [], "errors": []}
    for doc in docs:
        (d / f"{doc['name']}.json").write_text(json.dumps(doc), encoding="utf-8")
        man["sampled"].append({"name": doc["name"], "file": f"{doc['name']}.json"})
    (d / "manifest.json").write_text(json.dumps(man), encoding="utf-8")


def test_harness_exit_codes() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        good_walk = legs_doc("walk")
        good_walk["name"] = "good_walk"
        hover = legs_doc("run", stance_offset_cm={"foot_fr": 6.9})
        hover["name"] = "hover_run"
        _write_set(tmp / "samples", "ok_set", [good_walk], ["good_walk"])
        _write_set(tmp / "samples", "bad_set", [hover], ["hover_run"])
        _write_set(tmp / "samples", "missing_set", [good_walk], ["good_walk", "absent_clip"])
        limbs_src = {"limbs": LIMBS, "source": "synthetic"}
        presets = {"presets": [], "anim_slop": {"default_sets": ["ok_set"], "sets": {
            "ok_set": limbs_src, "bad_set": limbs_src, "missing_set": limbs_src}}}
        p = tmp / "presets.json"
        p.write_text(json.dumps(presets), encoding="utf-8")
        out = tmp / "out"

        def run(sets: str) -> int:
            return vh.main(["--anim-slop-only", "--presets", str(p), "--output-dir", str(out),
                            "--anim-sample-dir", str(tmp / "samples"), "--anim-sets", sets])

        rc_ok = run("ok_set")
        report = (out / "visual_harness_report.md").read_text(encoding="utf-8")
        check("harness_exit0_on_clean_set", rc_ok == 0, f"rc={rc_ok}")
        check("harness_report_has_anim_section", vh.ANIM_REPORT_HEADING in report and "good_walk" in report)
        rc_bad = run("bad_set")
        check("harness_exit1_on_fail", rc_bad == 1, f"rc={rc_bad}")
        check("harness_report_replaced_not_stale", "good_walk" not in (out / "visual_harness_report.md").read_text(encoding="utf-8"))
        check("harness_exit1_on_missing_clip", run("missing_set") == 1)
        check("harness_exit1_on_unknown_set", run("no_such_set") == 1)


def main() -> int:
    for t in (test_attack_metrics, test_snap, test_contact_and_slide, test_loop_seam, test_fail_closed, test_harness_exit_codes):
        try:
            t()
        except Exception as exc:  # a crashing test is a failure, never a skip
            FAILURES.append(f"{t.__name__} raised {type(exc).__name__}: {exc}")
    if FAILURES or not CHECKS:
        print(f"[ANIM_SLOP_TESTS] FAIL - {len(FAILURES)} of {len(CHECKS)} checks failed:")
        for f in FAILURES:
            print(f"  - {f}")
        return 1
    print(f"[ANIM_SLOP_TESTS] OK - {len(CHECKS)}/{len(CHECKS)} checks passed (every metric fails its planted defect)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
