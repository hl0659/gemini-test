#!/usr/bin/env python3
"""Planted-defect tests for the WARN-only weight metrics (tools/anim_weight_metrics.py grade_weight) and the
report-only audit mode (python tools/visual_harness.py --anim-audit).

Thresholds in Config/QA/anim_slop_thresholds.json are null on purpose (Tychus sets them later), so each test
1) checks the real file grades every metric INFO (never WARN/FAIL), and 2) sets one test-only threshold between the
clean and the defect value: the clean synthetic clip must PASS and the planted defect must WARN. A metric that cannot
tell its defect from the clean clip fails here. Pure Python + numpy; no UE. Run: python tools/test_anim_weight_metrics.py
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
import anim_weight_metrics as awm  # noqa: E402
import visual_harness as vh  # noqa: E402

TH = json.loads((REPO / "Config" / "QA" / "anim_slop_thresholds.json").read_text(encoding="utf-8"))
FPS = int(TH["baseline_fps"])
# Metric logic is tested against a copy with every class threshold nulled and no exemptions, so the synthetic
# clean/defect pairs do not depend on the real (lane-gate) values; the real values get their own checks.
TH_NULL = copy.deepcopy(TH)
for _cls in TH_NULL["weight_metrics"]["weight_classes"].values():
    for _m in _cls.values():
        for _k in _m:
            _m[_k] = None
TH_NULL["weight_metrics"]["exempt_clips"] = {}
CHECKS: list[str] = []
FAILURES: list[str] = []

BONES = ["root", "pelvis", "spine_03", "neck_01", "head", "upperarm_l", "upperarm_r", "foot_l", "foot_r"]
REF = {"root": (0, 0, 0), "pelvis": (0, 0, 100), "spine_03": (0, 0, 140), "neck_01": (0, 0, 160), "head": (0, 0, 170),
       "upperarm_l": (20, 0, 150), "upperarm_r": (-20, 0, 150), "foot_l": (10, 0, 10), "foot_r": (-10, 0, 10)}
ROLES = {"pelvis": "pelvis", "chest": "spine_03", "neck": "neck_01", "head": "head",
         "shoulders": ["upperarm_l", "upperarm_r"], "forward_cs": [0.0, 1.0, 0.0]}
L = 100.0  # pelvis reference height of the synthetic biped
GP = "/" + "Game"  # synthetic asset paths (not real assets; split so check_repo does not resolve them)


def check(name: str, cond: bool, detail: str = "") -> None:
    CHECKS.append(name)
    if not cond:
        FAILURES.append(f"{name}: {detail}")


def yaw_quat(deg: float) -> list:
    h = math.radians(deg) / 2.0
    return [0.0, 0.0, math.sin(h), math.cos(h)]


def biped(kind: str, frames: int, name: str = "synthetic", loop: bool = False, pos_fn=None, chest_yaw=None,
          head=None, grip=None) -> dict:
    """Synthetic biped in component space (+Y forward, Z up). pos_fn(frame, bone) -> xyz overrides the ref pose."""
    pos = np.array([[REF[b] for b in BONES] for _ in range(frames)], dtype=np.float64)
    if pos_fn:
        for f in range(frames):
            for i, b in enumerate(BONES):
                v = pos_fn(f, b)
                if v is not None:
                    pos[f, i] = v
    quat = np.zeros((frames, len(BONES), 4))
    quat[..., 3] = 1.0
    if chest_yaw is not None:
        for f in range(frames):
            quat[f, BONES.index("spine_03")] = yaw_quat(chest_yaw(f))
    doc = {"schema": 1, "name": name, "clip": f"{GP}/Test/{name}", "fps": FPS, "kind": kind, "loop": loop,
           "frame_count": frames, "bones": BONES, "parents": [-1] + [0] * (len(BONES) - 1),
           "ref_local_pos": [list(REF[b]) for b in BONES], "ref_local_quat": [[0, 0, 0, 1]] * len(BONES),
           "pos": pos.tolist(), "quat": quat.tolist(), "anim_time_s": [f / FPS for f in range(frames)],
           "tags": {"cut_frames": [], "hitstop_frames": []}}
    if head is not None:
        doc["weapon"] = {"head": [list(head(f)) for f in range(frames)], "grip": [list(grip(f)) for f in range(frames)]}
    return doc


TIMING = {"windup_end_s": 0.5, "active_end_s": 0.7, "recovery_end_s": 1.2}  # 30 windup, 12 active frames at 60 FPS


def strike(f: int, low: bool = False, behind: bool = False) -> tuple:
    """Weapon head: raised during wind-up, sweeps down through the target line during Active, then stops."""
    if behind and f < 30:
        return (0.0, -40.0, 130.0)  # hidden behind the torso as seen from the front
    if f < 30:
        return (60.0, 0.0, 200.0)
    t = min(1.0, (f - 30) / 12.0)
    z_end = 30.0 if low else 150.0
    return (60.0 - 60.0 * t, 80.0 * t, 200.0 + (z_end - 200.0) * t)


def grip_at(f: int, behind: bool = False) -> tuple:
    return (0.0, -35.0, 125.0) if behind and f < 30 else (30.0, 20.0, 120.0)


def ctx(**kw) -> dict:
    c = {"roles": ROLES, "limbs": ["foot_l", "foot_r"], "view": "3p", "weight_class": "medium", "weapon_tags": [],
         "top_z_cm": 180.0, "player_ref": {"chest_z_cm": 140.0, "eye_z_cm": 170.0, "top_z_cm": 170.0},
         "timings": {}, "ground_speeds": {}, "th": TH_NULL}
    c.update(kw)
    return c


def with_threshold(metric: str, key: str, value: float) -> dict:
    th = copy.deepcopy(TH_NULL)
    th["weight_metrics"]["weight_classes"]["medium"][metric][key] = value
    return th


def wres(doc: dict, c: dict, metric: str) -> dict:
    return next(r for r in awm.grade_weight(doc, c) if r["metric"] == metric)


def planted(name: str, metric: str, key: str, limit: float, clean: dict, defect: dict, c: dict, flag: str = "") -> None:
    """Real (null) thresholds -> INFO for both; test threshold -> clean PASS, defect WARN."""
    rc, rd = wres(clean, c, metric), wres(defect, c, metric)
    check(f"{name}_null_threshold_is_info", rc["verdict"] == awm.INFO and rd["verdict"] == awm.INFO, f"{rc['verdict']} {rd['verdict']}")
    c2 = dict(c, th=with_threshold(metric, key, limit))
    rc, rd = wres(clean, c2, metric), wres(defect, c2, metric)
    check(f"{name}_clean_passes", rc["verdict"] == asm.PASS, f"{rc['verdict']} {rc['values']}")
    check(f"{name}_defect_warns", rd["verdict"] == asm.WARN, f"{rd['verdict']} {rd['values']}")
    if flag:
        check(f"{name}_defect_flag_{flag}", flag in rd["flags"] and flag not in rc["flags"], f"{rc['flags']} {rd['flags']}")


# ----------------------------------------------------------------------------- one test per metric

def test_hang_float() -> None:
    n = 121

    def bob(f, b):  # steady 2 Hz bob: never hangs
        return (0.0, 0.0, 100.0 + 5.0 * math.sin(2 * math.pi * 2.0 * f / FPS)) if b == "pelvis" else None

    def hang(f, b):  # quick rise, then floats 0.6 s at the top, then drops
        if b != "pelvis":
            return None
        z = 100.0 + 10.0 * min(1.0, f / 10.0) if f < 60 else 110.0 - 10.0 * min(1.0, (f - 60) / 10.0)
        return (0.0, 0.0, z)
    planted("hang_float", "hang_float", "pelvis_hang_ms_max", 300.0,
            biped("attack3p", n, pos_fn=bob), biped("attack3p", n, pos_fn=hang), ctx())
    # Hang/vacc limits are attack limits: the same float on a non-attack clip is reported, not graded.
    r = wres(biped("other", n, pos_fn=hang), ctx(th=with_threshold("hang_float", "pelvis_hang_ms_max", 300.0)), "hang_float")
    check("hang_limit_not_applied_to_non_attack", r["verdict"] == awm.INFO and "not graded" in r["detail"], str(r))


def test_attack_planted() -> None:
    c = ctx(timings={GP + "/Test/atk": TIMING})
    lift = lambda f, b: (REF[b][0], 0.0, 25.0) if b.startswith("foot") else None  # both feet off the floor
    planted("attack_planted", "attack_planted", "planted_feet_mean_min", 1.0,
            biped("attack3p", 73, "atk", head=strike, grip=grip_at),
            biped("attack3p", 73, "atk", pos_fn=lift, head=strike, grip=grip_at), c, flag="no_foot_planted")


def walk_doc(foot_speed: float, name: str = "walk") -> dict:
    """In-place walk, 1 s stride: each foot moves back at foot_speed for 60% of the cycle, swings forward 40%."""
    n, T = 61, 60

    def fn(f, b):
        if not b.startswith("foot"):
            return None
        ph = (f / T + (0.0 if b == "foot_l" else 0.5)) % 1.0
        span = foot_speed * 0.6
        if ph < 0.6:
            y, z = span / 2 - foot_speed * ph, 10.0
        else:
            s = (ph - 0.6) / 0.4
            y, z = -span / 2 + span * (0.5 - 0.5 * math.cos(math.pi * s)), 10.0 + 12.0 * math.sin(math.pi * s)
        return (REF[b][0], y, z)
    return biped("walk", n, name, loop=True, pos_fn=fn)


def test_stride_speed() -> None:
    c = ctx(ground_speeds={GP + "/Test/walk": 150.0})
    clean, defect = walk_doc(150.0), walk_doc(50.0)
    r = wres(clean, c, "stride_speed")
    check("stride_speed_clean_ratio_near_1", r["values"]["speed_ratio"] is not None and abs(r["values"]["speed_ratio"] - 1.0) < 0.1,
          str(r["values"]))
    planted("stride_speed_skate", "stride_speed", "root_vs_stride_speed_ratio_max", 1.5, clean, defect, c)
    # Back/side clips are reported, not graded (forward walk/run only).
    side = walk_doc(50.0, "A_Walk_BL")
    r = wres(side, dict(c, ground_speeds={GP + "/Test/A_Walk_BL": 150.0},
                        th=with_threshold("stride_speed", "root_vs_stride_speed_ratio_max", 1.5)), "stride_speed")
    check("stride_speed_side_clip_not_graded", r["verdict"] == awm.INFO and r["values"]["speed_ratio"] > 1.5
          and "forward clips only" in r["detail"], str(r))
    check("loco_direction_from_name", [awm.loco_direction(x) for x in ("A_Run_F", "A_Run_BL", "A_Walk_Loop_LL", "A_Goblin_Flee")]
          == ["F", "BL", "LL", "F"])


def test_anticipation() -> None:
    c = ctx(timings={GP + "/Test/atk": TIMING})
    c_short = ctx(timings={GP + "/Test/atk": {"windup_end_s": 0.05, "active_end_s": 0.25, "recovery_end_s": 0.6}})
    clean = biped("attack3p", 73, "atk", head=strike, grip=grip_at)
    r = wres(clean, c, "anticipation_impact")
    check("anticipation_ratio_from_timings", abs(r["values"]["windup_to_active"] - 30 / 12) < 1e-6, str(r["values"]))
    # Same motion, telegraph cut to 3 frames: wind-up shorter than the strike.
    early = biped("attack3p", 73, "atk", head=lambda f: strike(f + 27), grip=grip_at)
    rc = wres(clean, dict(c, th=with_threshold("anticipation_impact", "windup_to_active_ratio_min", 1.0)), "anticipation_impact")
    rd = wres(early, dict(c_short, th=with_threshold("anticipation_impact", "windup_to_active_ratio_min", 1.0)), "anticipation_impact")
    check("anticipation_clean_passes", rc["verdict"] == asm.PASS, str(rc))
    check("anticipation_no_windup_warns", rd["verdict"] == asm.WARN, str(rd))
    check("anticipation_null_is_info", r["verdict"] == awm.INFO, r["verdict"])


def test_facing() -> None:
    c = ctx(timings={GP + "/Test/atk": TIMING})
    planted("attack_facing", "attack_facing", "chest_facing_deg_max", 60.0,
            biped("attack3p", 73, "atk", head=strike, grip=grip_at),
            biped("attack3p", 73, "atk", chest_yaw=lambda f: 160.0, head=strike, grip=grip_at), c, flag="facing_away")
    # Planted defect: turns 150 deg away in the middle of the wind-up (frames 10-20), square again at impact.
    mid = biped("attack3p", 73, "atk", chest_yaw=lambda f: 150.0 if 10 <= f <= 20 else 0.0, head=strike, grip=grip_at)
    r = wres(mid, dict(c, th=with_threshold("attack_facing", "chest_facing_deg_max", 60.0)), "attack_facing")
    check("facing_turn_mid_windup_warns", r["verdict"] == asm.WARN and abs(r["values"]["chest_facing_deg"] - 150.0) < 1.0
          and r["values"]["chest_facing_at_impact_deg"] < 1.0, str(r))


def test_exemption() -> None:
    """A clip listed in weight_metrics.exempt_clips for a threshold key is reported, not graded on that key only."""
    c = ctx(timings={GP + "/Test/atk": TIMING})
    lift = lambda f, b: (REF[b][0], 0.0, 25.0) if b.startswith("foot") else None
    doc = biped("attack3p", 73, "atk", pos_fn=lift, head=strike, grip=grip_at)
    th = with_threshold("attack_planted", "planted_feet_mean_min", 1.0)
    th["weight_metrics"]["exempt_clips"] = {"planted_feet_mean_min": ["atk"]}
    r = wres(doc, dict(c, th=th), "attack_planted")
    check("exempt_clip_not_graded_on_that_key", r["verdict"] == awm.INFO and "exempt clip" in r["detail"], str(r))
    th["weight_metrics"]["exempt_clips"] = {"planted_feet_mean_min": ["other_clip"]}
    check("non_exempt_clip_still_warns", wres(doc, dict(c, th=th), "attack_planted")["verdict"] == asm.WARN)


def test_impact_height() -> None:
    c = ctx(timings={GP + "/Test/atk": TIMING}, weapon_tags=["heavy", "overhead"])
    planted("impact_height", "impact_height", "impact_height_frac_min", 0.5,
            biped("attack3p", 73, "atk", head=strike, grip=grip_at),
            biped("attack3p", 73, "atk", head=lambda f: strike(f, low=True), grip=grip_at), c, flag="below_waist_heavy_weapon")


def test_telegraph() -> None:
    c = ctx(timings={GP + "/Test/atk": TIMING})
    planted("telegraph", "telegraph_visibility", "windup_visible_frac_min", 0.5,
            biped("attack3p", 73, "atk", head=strike, grip=grip_at),
            biped("attack3p", 73, "atk", head=lambda f: strike(f, behind=True), grip=lambda f: grip_at(f, behind=True)), c,
            flag="weapon_hidden_most_of_windup")
    d = awm.segment_distance(np.array([0.0, 250, 170]), np.array([0.0, -40, 130]), np.array([0.0, 0, 100]), np.array([0.0, 0, 160]))
    check("segment_distance_through_capsule_is_zero", d < 1e-6, str(d))


def test_weight_transfer() -> None:
    c = ctx(timings={GP + "/Test/atk": TIMING})
    step = lambda sign: (lambda f, b: (0.0, sign * 20.0 * min(1.0, f / 42.0), 100.0) if b == "pelvis" else None)
    planted("weight_transfer", "weight_transfer", "pelvis_toward_target_per_L_min", 0.0,
            biped("attack3p", 73, "atk", pos_fn=step(+1), head=strike, grip=grip_at),
            biped("attack3p", 73, "atk", pos_fn=step(-1), head=strike, grip=grip_at), c, flag="weight_moves_away_from_target")


def one_p_doc(dip_cm: float) -> dict:
    phases = ["Windup"] * 20 + ["Active"] * 10 + ["Recovery"] * 20
    n = len(phases)
    hand, up = [], []
    for i in range(n):
        y = -40.0 + 80.0 * min(1.0, max(0.0, (i - 20) / 10.0))
        z = -20.0 - (dip_cm * min(1.0, (i - 29) / 6.0) if i > 29 else 0.0)
        hand.append([40.0, y, z])
        up.append([1.0, 0.0, 0.0])
    doc = biped("attack", n, "one_p")
    doc.update({"phase": phases, "attack": {"vector": "SlashRight", "blade_length_cm": 76.0},
                "cam": {"hand": hand, "blade_up": up, "blade_edge": [[0.0, 1.0, 0.0]] * n, "blade_flat": [[0.0, 0.0, 1.0]] * n}})
    return doc


def test_one_p() -> None:
    c = ctx(view="1p")
    planted("one_p_hand_dip", "one_p_impact", "hand_dip_per_L_min", 0.05, one_p_doc(12.0), one_p_doc(0.0), c)
    rs = {r["metric"]: r for r in awm.grade_weight(one_p_doc(12.0), c)}
    check("one_p_skips_3p_metrics", all(rs[m]["verdict"] == asm.NA and rs[m]["detail"].startswith("1P:")
                                        for m in ("hang_float", "attack_planted", "stride_speed", "attack_facing",
                                                  "impact_height", "telegraph_visibility", "weight_transfer")), str(rs))
    check("one_p_measures_anticipation", rs["anticipation_impact"]["verdict"] == awm.INFO, str(rs["anticipation_impact"]))
    check("one_p_camera_dip_na", rs["one_p_impact"]["values"]["camera_dip_cm"] is None)


# ----------------------------------------------------------------------------- plumbing

def test_helpers_and_fail_closed() -> None:
    walk, odd = GP + "/A/Walk", GP + "/A/Odd"
    speeds = awm.parse_ground_speeds(f'{{ TEXT("{walk}"), 0.f, 180.f }},\n{{ TEXT("{walk}"), 45.f, 180.f }},'
                                     f'{{ TEXT("{odd}"), 0.f, 100.f }}, {{ TEXT("{odd}"), 90.f, 200.f }}')
    check("ground_speed_parse", speeds.get(walk) == 180.0, str(speeds))
    check("ground_speed_ambiguous_is_none", odd in speeds and speeds[odd] is None, str(speeds))
    try:
        awm.phases_from_timings([0.0, 0.1], {"windup_end_s": 0.5, "active_end_s": 0.4, "recovery_end_s": 1.0})
        check("timings_out_of_order_errors", False, "no SampleError")
    except asm.SampleError:
        check("timings_out_of_order_errors", True)
    bad = biped("attack3p", 73, "atk", head=strike, grip=grip_at)
    try:
        awm.grade_weight(bad, ctx(roles=dict(ROLES, chest="spine_99"), timings={GP + "/Test/atk": TIMING}))
        check("missing_role_bone_errors", False, "no SampleError")
    except asm.SampleError:
        check("missing_role_bone_errors", True)
    worst = [biped("attack3p", 73, "atk", chest_yaw=lambda f: 170.0, pos_fn=lambda f, b: (REF[b][0], 0, 40.0) if b.startswith("foot") else None,
                   head=lambda f: strike(f, low=True, behind=True), grip=lambda f: grip_at(f, behind=True))]
    for cls in TH["weight_metrics"]["weight_classes"]:
        verdicts = {r["verdict"] for d in worst
                    for r in awm.grade_weight(d, ctx(th=TH, weight_class=cls, timings={GP + "/Test/atk": TIMING}))}
        check(f"weight_metrics_never_fail_with_real_thresholds_{cls}", asm.FAIL not in verdicts and asm.WARN in verdicts, str(verdicts))
    # Tychus round 1b: everything set except root vertical accel (PIE phase B) and 1P hand dip outside medium.
    nulls = sorted((c, k) for c, cls in TH["weight_metrics"]["weight_classes"].items() for m in cls.values() for k, v in m.items()
                   if v is None)
    want = sorted([(c, "root_vacc_peak_per_L_s2_min") for c in ("heavy", "light", "medium")]
                  + [("heavy", "hand_dip_per_L_min"), ("light", "hand_dip_per_L_min")])
    check("weight_thresholds_null_only_where_tychus_left_them", nulls == want, str(nulls))
    ex = TH["weight_metrics"]["exempt_clips"]
    check("exempt_clips_keys_are_threshold_keys", all(k in {k for ks in awm.WEIGHT_THRESHOLD_MAP.values() for k, _, _ in ks}
                                                      for k in ex if not k.startswith("_")), str(list(ex)))
    keys = {(m, k) for m, ks in awm.WEIGHT_THRESHOLD_MAP.items() for k, _, _ in ks}
    for cls, block in TH["weight_metrics"]["weight_classes"].items():
        have = {(m, k) for m, ks in block.items() for k in ks}
        check(f"threshold_keys_match_code_{cls}", have == keys, f"missing {keys - have}, extra {have - keys}")


def _write(root: Path, name: str, docs: list, expected: list) -> None:
    d = root / name
    d.mkdir(parents=True)
    man = {"set": name, "expected": expected, "sampled": [], "errors": [],
           "ref_pose_floor": {"lowest_z_cm": 0.0, "top_z_cm": 180.0, "source": "synthetic"}}
    for doc in docs:
        (d / f"{doc['name']}.json").write_text(json.dumps(doc), encoding="utf-8")
        man["sampled"].append({"name": doc["name"], "file": f"{doc['name']}.json"})
    (d / "manifest.json").write_text(json.dumps(man), encoding="utf-8")


def test_audit_mode() -> None:
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        skate = walk_doc(50.0)
        skate["name"] = "skate"
        # Slop FAIL: one foot hovers 7 cm above its reference height all clip.
        hover = walk_doc(150.0)
        hover["name"] = "hover"
        p = np.array(hover["pos"])
        p[:, BONES.index("foot_r"), 2] += 7.0
        hover["pos"] = p.tolist()
        _write(tmp / "s", "audit_ok", [skate, hover], ["skate", "hover"])
        _write(tmp / "s", "audit_missing", [skate], ["skate", "ghost"])
        base = {"source": "synthetic", "roles": ROLES, "limbs": ["foot_l", "foot_r"], "weight_class": "medium",
                "calibration_label": "known_bad"}
        presets = {"presets": [], "anim_slop": {"default_sets": [], "audit_sets": ["audit_ok"],
                                                "sets": {"audit_ok": base, "audit_missing": base}}}
        pp = tmp / "presets.json"
        pp.write_text(json.dumps(presets), encoding="utf-8")
        out = tmp / "qa"
        out.mkdir()
        (out / vh.WEIGHT_TABLE).write_text("STALE", encoding="utf-8")

        def run(extra: list) -> int:
            return vh.main(["--anim-audit", "--presets", str(pp), "--anim-sample-dir", str(tmp / "s"), "--audit-dir", str(out)] + extra)
        rc = run([])
        audit = (out / vh.AUDIT_TABLE).read_text(encoding="utf-8") if (out / vh.AUDIT_TABLE).is_file() else ""
        weight = (out / vh.WEIGHT_TABLE).read_text(encoding="utf-8") if (out / vh.WEIGHT_TABLE).is_file() else ""
        check("audit_exit0_despite_slop_fail", rc == 0 and "**FAIL**" in audit, f"rc={rc}")
        check("audit_table_has_threshold_column", "| Threshold |" in audit and "foot_contact" in audit)
        check("audit_weight_table_rewritten", "STALE" not in weight and "`skate`" in weight and "known_bad" in weight)
        check("audit_weight_summary_by_label", "## Summary by calibration label" in weight and "stride_speed.stride_speed_per_L_s" in weight)
        check("audit_exit1_on_missing_clip", run(["--anim-sets", "audit_missing"]) == 1)


def main() -> int:
    tests = (test_hang_float, test_attack_planted, test_stride_speed, test_anticipation, test_facing, test_exemption, test_impact_height,
             test_telegraph, test_weight_transfer, test_one_p, test_helpers_and_fail_closed, test_audit_mode)
    for t in tests:
        try:
            t()
        except Exception as exc:  # a crashing test is a failure, never a skip
            FAILURES.append(f"{t.__name__} raised {type(exc).__name__}: {exc}")
    if FAILURES or not CHECKS:
        print(f"[ANIM_WEIGHT_TESTS] FAIL - {len(FAILURES)} of {len(CHECKS)} checks failed:")
        for f in FAILURES:
            print(f"  - {f}")
        return 1
    print(f"[ANIM_WEIGHT_TESTS] OK - {len(CHECKS)}/{len(CHECKS)} checks passed (every weight metric warns on its planted defect)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
