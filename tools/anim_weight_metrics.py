#!/usr/bin/env python3
"""Animation weight / readability metrics ("floaty" detection), WARN-only. Pure numpy, no UE imports.

Graded per sampled clip by tools/anim_slop_metrics.py grade_set (same samples, same runner:
python tools/visual_harness.py --anim-audit). Shared helpers (quaternions, velocity, stance split, sample checks)
come from anim_slop_metrics. Thresholds: Config/QA/anim_slop_thresholds.json weight_metrics.weight_classes
(null = INFO, measured only). Planted-defect tests: tools/test_anim_weight_metrics.py.
"""
from __future__ import annotations

import json
import math
import re
import subprocess
from pathlib import Path
from typing import Dict, List, Optional, Sequence

from ashen_paths import hidden_popen_kwargs

import numpy as np

from anim_slop_metrics import (NA, PASS, WARN, SampleError, _arr, _fmt, _unit, attack_tracks, central_velocity,
                               compose_ref_component, longest_run, qconj, qmul, qrot, stance_segments)
# "Floaty" / readability signals (task: tools/anim-weight-metrics). Every threshold lives in
# anim_slop_thresholds.json weight_metrics.weight_classes.<light|medium|heavy> and is null until Tychus sets it:
# null -> verdict INFO (measured, never warns). A set value -> PASS/WARN only. Weight metrics never FAIL a run.
# Lengths are divided by L (pelvis height in the reference pose), times are ms, so a troll and a goblin compare.

INFO = "INFO"
G_CM_S2 = 980.665
WEIGHT_ORDER = ["hang_float", "attack_planted", "stride_speed", "anticipation_impact", "attack_facing",
                "impact_height", "telegraph_visibility", "weight_transfer", "one_p_impact"]
# metric -> [(threshold key, value key, "min" | "max")]
WEIGHT_THRESHOLD_MAP = {
    "hang_float": [("pelvis_hang_ms_max", "hang_ms", "max"), ("pelvis_vacc_peak_per_L_s2_min", "pelvis_vacc_peak_per_L_s2", "min"),
                   ("root_vacc_peak_per_L_s2_min", "root_vacc_peak_per_L_s2", "min"),
                   ("bob_amplitude_per_L_min", "bob_amplitude_per_L", "min"), ("bob_amplitude_per_L_max", "bob_amplitude_per_L", "max"),
                   ("bobs_per_stride_min", "bobs_per_stride", "min"), ("bobs_per_stride_max", "bobs_per_stride", "max")],
    "attack_planted": [("planted_feet_mean_min", "planted_feet_mean", "min"), ("planted_slide_per_L_max", "planted_slide_per_L", "max")],
    "stride_speed": [("root_vs_stride_speed_ratio_min", "speed_ratio", "min"), ("root_vs_stride_speed_ratio_max", "speed_ratio", "max")],
    "anticipation_impact": [("windup_to_active_ratio_min", "windup_to_active", "min"), ("windup_to_active_ratio_max", "windup_to_active", "max"),
                            ("head_peak_speed_per_L_s_min", "head_peak_speed_per_L_s", "min"),
                            ("head_time_to_peak_ms_max", "time_to_peak_ms", "max"),
                            ("impact_decel_per_L_s2_min", "impact_decel_per_L_s2", "min"),
                            ("followthrough_ms_min", "followthrough_ms", "min"), ("followthrough_ms_max", "followthrough_ms", "max"),
                            ("recovery_ms_min", "recovery_ms", "min")],
    "attack_facing": [("root_facing_deg_max", "root_facing_deg", "max"), ("chest_facing_deg_max", "chest_facing_deg", "max")],
    "impact_height": [("impact_height_frac_min", "impact_height_frac", "min"),
                      ("impact_below_player_band_cm_max", "below_player_band_cm", "max")],
    "telegraph_visibility": [("windup_visible_frac_min", "windup_visible_frac", "min")],
    "weight_transfer": [("pelvis_toward_target_per_L_min", "pelvis_toward_target_per_L", "min")],
    "one_p_impact": [("hand_dip_per_L_min", "hand_dip_per_L", "min")],
}
# The one number shown per metric in the weight table (the rest are in the JSON `values`).
WEIGHT_PRIMARY = {"hang_float": "hang_ms", "attack_planted": "planted_feet_mean", "stride_speed": "speed_ratio",
                  "anticipation_impact": "windup_to_active", "attack_facing": "chest_facing_deg",
                  "impact_height": "impact_height_frac", "telegraph_visibility": "windup_visible_frac",
                  "weight_transfer": "pelvis_toward_target_per_L", "one_p_impact": "hand_dip_per_L"}


def _wres(metric: str, values: dict, detail: str, th_class: Optional[dict], flags: Sequence[str] = (),
          skip: Optional[Dict[str, str]] = None) -> dict:
    """skip: threshold key -> reason. A skipped key is reported, never graded (kind scope or data exemption)."""
    vals = {k: (None if v is None else round(float(v), 3)) for k, v in values.items()}
    for k, v in vals.items():
        if v is not None and not math.isfinite(v):
            raise SampleError(f"weight metric {metric} value {k} is non-finite")
    verdict, broke = INFO, []
    skipped = []
    for key, vkey, side in WEIGHT_THRESHOLD_MAP.get(metric, []):
        lim = (th_class or {}).get(metric, {}).get(key)
        if lim is None or vals.get(vkey) is None:
            continue
        if skip and key in skip:
            skipped.append(f"{key} not graded ({skip[key]})")
            continue
        verdict = PASS if verdict == INFO else verdict
        if (side == "min" and vals[vkey] < lim) or (side == "max" and vals[vkey] > lim):
            verdict = WARN
            broke.append(f"{vkey} {vals[vkey]} {'<' if side == 'min' else '>'} {key} {lim}")
    prim = vals.get(WEIGHT_PRIMARY[metric])
    return {"metric": metric, "verdict": verdict, "value": prim, "values": vals, "flags": list(flags),
            "detail": detail + (("; " + "; ".join(skipped)) if skipped else "") + (("; WARN: " + "; ".join(broke)) if broke else "")}


# Locomotion direction from the clip name suffix (_F, _BL, _LL, ...). No suffix (Flee, Combat_Walk_01) = forward.
LOCO_DIR_RE = re.compile(r"_(F|FL|FR|B|BL|BR|L|R|LL|RL)$")
HANG_ATTACK_KEYS = ("pelvis_hang_ms_max", "pelvis_vacc_peak_per_L_s2_min", "root_vacc_peak_per_L_s2_min")


def clip_basename(clip: str) -> str:
    return str(clip).rsplit("/", 1)[-1].split(".", 1)[0]


def loco_direction(name: str) -> str:
    m = LOCO_DIR_RE.search(clip_basename(name))
    return m.group(1) if m else "F"


def _wna(metric: str, why: str) -> dict:
    return {"metric": metric, "verdict": NA, "value": None, "values": {}, "flags": [], "detail": why}


def second_derivative(z: np.ndarray, fps: float, window: int, loop: bool) -> np.ndarray:
    """Least-squares quadratic fit over `window` frames (Savitzky-Golay, order 2) -> d2z/dt2 per frame.
    A plain 3-point difference on 60 FPS samples of 30 FPS keys is spiky; the fit window smooths that."""
    m = max(1, int(window) // 2)
    n = len(z)
    if n < 2 * m + 1:
        return np.zeros(n)
    k = np.arange(-m, m + 1, dtype=np.float64)
    c = np.linalg.pinv(np.stack([np.ones_like(k), k, k * k], axis=1))[2] * 2.0 * fps * fps
    if loop:  # sampled loops repeat frame 0 as the last frame
        zz = np.concatenate([z[-m - 1:-1], z, z[1:m + 1]])
        return np.array([float(np.dot(c, zz[i:i + 2 * m + 1])) for i in range(n)])
    mid = np.array([float(np.dot(c, z[i - m:i + m + 1])) for i in range(m, n - m)])
    return np.concatenate([np.full(m, mid[0]), mid, np.full(m, mid[-1])])


def _horiz_angle_deg(a: np.ndarray, b: np.ndarray) -> float:
    a2, b2 = np.array([a[0], a[1]]), np.array([b[0], b[1]])
    na, nb = float(np.linalg.norm(a2)), float(np.linalg.norm(b2))
    if na < 1e-9 or nb < 1e-9:
        return 90.0  # pointing straight up/down: no horizontal facing
    return float(np.degrees(np.arccos(np.clip(np.dot(a2 / na, b2 / nb), -1.0, 1.0))))


def segment_distance(p1: np.ndarray, q1: np.ndarray, p2: np.ndarray, q2: np.ndarray) -> float:
    """Closest distance between segments p1-q1 and p2-q2 (Ericson, Real-Time Collision Detection 5.1.9)."""
    d1, d2, r = q1 - p1, q2 - p2, p1 - p2
    a, e, f = float(np.dot(d1, d1)), float(np.dot(d2, d2)), float(np.dot(d2, r))
    if a <= 1e-12 and e <= 1e-12:
        return float(np.linalg.norm(r))
    if a <= 1e-12:
        s, t = 0.0, float(np.clip(f / e, 0.0, 1.0))
    else:
        c = float(np.dot(d1, r))
        if e <= 1e-12:
            s, t = float(np.clip(-c / a, 0.0, 1.0)), 0.0
        else:
            b = float(np.dot(d1, d2))
            den = a * e - b * b
            s = float(np.clip((b * f - c * e) / den, 0.0, 1.0)) if den > 1e-12 else 0.0
            t = (b * s + f) / e
            if t < 0.0:
                s, t = float(np.clip(-c / a, 0.0, 1.0)), 0.0
            elif t > 1.0:
                s, t = float(np.clip((b - c) / a, 0.0, 1.0)), 1.0
    return float(np.linalg.norm((p1 + d1 * s) - (p2 + d2 * t)))


def phases_from_timings(times: Sequence[float], entry: dict) -> List[str]:
    w, a, r = float(entry["windup_end_s"]), float(entry["active_end_s"]), float(entry["recovery_end_s"])
    if not (0.0 < w < a <= r):
        raise SampleError(f"montage timings not ordered 0 < windup {w} < active {a} <= recovery {r}")
    return ["Windup" if t < w else "Active" if t < a else "Recovery" if t < r else "Tail" for t in times]


def phases_auto(speed: np.ndarray, frac: float) -> List[str]:
    """No authored timings: Active = the contiguous run around the peak weapon-head speed with speed >= frac * peak."""
    p = int(np.argmax(speed))
    lim = frac * float(speed[p])
    lo = p
    while lo > 0 and speed[lo - 1] >= lim:
        lo -= 1
    hi = p
    while hi + 1 < len(speed) and speed[hi + 1] >= lim:
        hi += 1
    return ["Windup" if i < lo else "Active" if i <= hi else "Recovery" for i in range(len(speed))]


def parse_ground_speeds(cpp_text: str) -> Dict[str, Optional[float]]:
    # Interim (report-only): C4 moves these speeds to data; switch this reader to that data then.
    """Blend-space sample specs in the enemy anim builder: { TEXT("/Game/...clip"), dirDeg, speed }. A clip listed at
    two different speeds maps to None (ambiguous). Python cannot read UBlendSpace sample data, so this reads the
    one place that writes it."""
    out: Dict[str, Optional[float]] = {}
    for m in re.finditer(r'\{\s*TEXT\("(/Game/[^"]+)"\)\s*,\s*(-?[\d.]+)f?\s*,\s*(-?[\d.]+)f?\s*\}', cpp_text):
        clip, speed = m.group(1), float(m.group(3))
        out[clip] = speed if clip not in out or out[clip] == speed else None
    return out


def foot_backward_speed(xy: np.ndarray, h: np.ndarray, fps: float) -> Optional[float]:
    """Travel speed implied by one in-place foot = stride length x cadence, without a stance-height threshold.
    The foot oscillates along its principal horizontal axis; while planted it moves backward at the travel speed.
    Backward = the direction the foot moves while it is in the lower half of its height range. Returns the mean
    speed over the frames moving backward (total backward excursion / time spent moving backward)."""
    c = xy - xy.mean(axis=0)
    if float(np.abs(c).max()) < 1e-6:
        return None
    _, _, vt = np.linalg.svd(c, full_matrices=False)
    sproj = c @ vt[0]
    ds = central_velocity(sproj[:, None], fps)[:, 0]
    low = h <= float(np.median(h))
    if float(ds[low].mean()) > 0:
        ds = -ds
    back = ds < 0
    return float(np.abs(ds[back]).mean()) if back.any() else None


def _stride_period_s(h: Dict[str, np.ndarray], loop: bool, frac: float, fps: float) -> Optional[float]:
    dur = (len(next(iter(h.values()))) - 1) / fps
    counts = [len(stance_segments(z, frac, loop)) for z in h.values()]
    strides = float(np.mean(counts)) if counts else 0.0
    return dur / strides if strides >= 1.0 and dur > 0 else None


def grade_weight(doc: dict, wctx: dict) -> List[dict]:
    """Weight/readability metrics for one sampled clip. wctx keys: roles, limbs, view, weight_class, weapon_tags,
    top_z_cm, player_ref, timings (clip path -> montage entry), ground_speeds, th (thresholds file)."""
    th = wctx["th"]
    wm = th["weight_metrics"]
    mp = wm["_builder_measurement_params"]
    thc = wm["weight_classes"].get(wctx.get("weight_class") or "", None)
    fps = float(doc["fps"])
    where = str(doc.get("name"))
    bones, parents = list(doc["bones"]), list(doc["parents"])
    roles = wctx["roles"]

    def bi(role: str) -> int:
        b = roles.get(role) if isinstance(roles, dict) else None
        if not b or b not in bones:
            raise SampleError(f"{where}: weight role '{role}' -> bone '{b}' not in skeleton")
        return bones.index(b)

    nb = len(bones)
    pos = _arr(doc, "pos", (nb, 3), where)
    quat = _unit(_arr(doc, "quat", (nb, 4), where))
    ref_pos, ref_q = compose_ref_component(parents, _arr(doc, "ref_local_pos", (3,), where), _arr(doc, "ref_local_quat", (4,), where))
    ip = bi("pelvis")
    L = float(ref_pos[ip, 2])
    if L < 5.0:
        raise SampleError(f"{where}: pelvis reference height {L:.1f} cm is not a usable size unit")
    n = len(pos)
    kind, loop = doc.get("kind"), bool(doc.get("loop"))
    view = wctx.get("view", "3p")
    out: List[dict] = []
    skip1p = wm.get("one_p_skipped", {})
    is_attack = kind in ("attack", "attack3p")
    base = clip_basename(doc.get("clip") or doc.get("name") or "")
    exempt = {k: "exempt clip (weight_metrics.exempt_clips)" for k, names in (wm.get("exempt_clips") or {}).items()
              if not k.startswith("_") and base in names}

    # ---------------- phases + weapon head track (attacks)
    phases, head, grip, phase_src = None, None, None, None
    if kind == "attack":
        tr = attack_tracks(doc)
        head, grip, phases, phase_src = tr["tip"], tr["hand"], list(tr["phase"]), "combo node"
    elif kind == "attack3p":
        wpn = doc.get("weapon")
        if isinstance(wpn, dict):
            head = _arr(wpn, "head", (3,), where + ".weapon")
            grip = _arr(wpn, "grip", (3,), where + ".weapon")
            if len(head) != n or len(grip) != n:
                raise SampleError(f"{where}: weapon track length differs from pose frames")
        entry = (wctx.get("timings") or {}).get(doc.get("clip", ""))
        if entry is not None:
            phases, phase_src = phases_from_timings(doc.get("anim_time_s", []), entry), "montage timings"
        elif head is not None:
            phases = phases_auto(np.linalg.norm(central_velocity(head, fps), axis=-1),
                                 th["edge_leads_swing"]["active_speed_fraction_of_peak"])
            phase_src = "auto (peak head speed)"
        if phases is not None and len(phases) != n:
            raise SampleError(f"{where}: phase labels ({len(phases)}) != frames ({n})")
    win = [i for i, p in enumerate(phases or []) if p == "Windup"]
    act = [i for i, p in enumerate(phases or []) if p == "Active"]
    impact = None
    if head is not None and act:
        speed = np.linalg.norm(central_velocity(head, fps), axis=-1)
        impact = act[int(np.argmax(speed[act]))]

    # ---------------- 1. hang and float
    if view == "1p":
        out.append(_wna("hang_float", "1P: " + skip1p.get("hang_float", "")))
    else:
        root_i = bones.index(roles.get("root", "root")) if roles.get("root", "root") in bones else 0
        pz, rz = pos[:, ip, 2], pos[:, root_i, 2]
        win_f = int(mp["acc_fit_window_frames"])
        az, raz = second_derivative(pz, fps, win_f, loop), second_derivative(rz, fps, win_f, loop)
        rest = float(np.median(pz))
        hang = (pz > rest) & (np.abs(az) < float(mp["hang_acc_band_g"]) * G_CM_S2)
        vals = {"hang_ms": longest_run(hang) * 1000.0 / fps, "hang_frac": float(hang.mean()),
                "pelvis_vacc_peak_per_L_s2": float(np.abs(az).max()) / L, "pelvis_vacc_peak_g": float(np.abs(az).max()) / G_CM_S2,
                "root_vacc_peak_per_L_s2": float(np.abs(raz).max()) / L, "bob_amplitude_per_L": None, "bobs_per_stride": None}
        det = f"L={L:.1f} cm; rest = clip median pelvis Z {rest:.1f} cm"
        if kind in ("walk", "run"):
            h = {limb: pos[:, bones.index(limb), 2] - ref_pos[bones.index(limb), 2] for limb in wctx["limbs"] if limb in bones}
            T = _stride_period_s(h, loop, th["foot_contact"]["_builder_stance_split_fraction"], fps) if h else None
            vals["bob_amplitude_per_L"] = (float(pz.max()) - float(pz.min())) / 2.0 / L
            if T:
                zz = (pz[:-1] if loop else pz) - float(np.mean(pz))
                spec = np.abs(np.fft.rfft(zz))
                freqs = np.fft.rfftfreq(len(zz), d=1.0 / fps)
                f_bob = float(freqs[1 + int(np.argmax(spec[1:]))]) if len(spec) > 1 else 0.0
                vals["bobs_per_stride"] = f_bob * T
                det += f"; stride {T * 1000:.0f} ms, bob {f_bob:.2f} Hz"
        skip = dict(exempt)
        if not is_attack:
            skip.update({k: "hang/vacc limits are for attacks" for k in HANG_ATTACK_KEYS})
        out.append(_wres("hang_float", vals, det, thc, skip=skip))

    # ---------------- 2. planted contact during attacks
    if view == "1p":
        out.append(_wna("attack_planted", "1P: " + skip1p.get("attack_planted", "")))
    elif kind != "attack3p" or not (win or act):
        out.append(_wna("attack_planted", "not an attack with phases" if kind == "attack3p" else f"not an attack ({kind})"))
    else:
        band = float(th["planted_foot_slide"]["planted_height_cm"])
        idx = win + act
        limbs = [l for l in wctx["limbs"] if l in bones]
        if not limbs:
            raise SampleError(f"{where}: no limb bones configured for attack_planted")
        planted = np.stack([pos[idx, bones.index(l), 2] - ref_pos[bones.index(l), 2] <= band for l in limbs], axis=1)
        count = planted.sum(axis=1)
        slide = 0.0
        for j, l in enumerate(limbs):
            xy = pos[idx, bones.index(l), :2]
            i = 0
            while i < len(idx):
                if not planted[i, j]:
                    i += 1
                    continue
                k = i
                while k + 1 < len(idx) and planted[k + 1, j] and idx[k + 1] == idx[k] + 1:
                    k += 1
                slide = max(slide, float(np.linalg.norm(xy[i:k + 1] - xy[i], axis=-1).max()))
                i = k + 1
        vals = {"planted_feet_mean": float(count.mean()), "planted_feet_min": float(count.min()),
                "all_planted_frac": float((count == len(limbs)).mean()), "planted_slide_per_L": slide / L, "planted_slide_cm": slide}
        out.append(_wres("attack_planted", vals, f"{len(limbs)} feet, band <= {band:g} cm, windup+active {len(idx)} frames ({phase_src})", thc,
                         ["no_foot_planted"] if count.min() == 0 else [], skip=exempt))

    # ---------------- 3. root speed vs stride
    if view == "1p":
        out.append(_wna("stride_speed", "1P: " + skip1p.get("stride_speed", "")))
    elif kind not in ("walk", "run"):
        out.append(_wna("stride_speed", f"not locomotion ({kind})"))
    else:
        root_i = bones.index(roles.get("root", "root")) if roles.get("root", "root") in bones else 0
        # Root change vs its reference pose only (root bones often carry a fixed axis-conversion rotation).
        rq = _unit(qmul(quat[:, root_i], np.broadcast_to(qconj(ref_q[root_i]), quat[:, root_i].shape)))
        frac = th["foot_contact"]["_builder_stance_split_fraction"]
        h, speeds = {}, []
        for limb in wctx["limbs"]:
            if limb not in bones:
                continue
            j = bones.index(limb)
            rel = qrot(qconj(rq), pos[:, j] - pos[:, root_i])  # root-relative: root motion clips and in-place agree
            h[limb] = pos[:, j, 2] - ref_pos[j, 2]
            sv = foot_backward_speed(rel[:, :2], h[limb], fps)
            if sv is not None:
                speeds.append(sv)
        v_feet = float(np.mean(speeds)) if speeds else 0.0
        T = _stride_period_s(h, loop, frac, fps)
        dur = (n - 1) / fps
        disp = float(np.linalg.norm(pos[-1, root_i, :2] - pos[0, root_i, :2]))
        gs = (wctx.get("ground_speeds") or {}).get(doc.get("clip", ""))
        if disp > 1.0:
            v_root, src = disp / dur, "root motion"
        elif gs:
            v_root, src = float(gs), "blend-space ground speed"
        else:
            v_root, src = None, None
        flags = []
        ratio = None
        if v_root is not None and v_feet > 1.0:
            ratio = v_root / v_feet
        elif v_root is not None:
            flags.append("feet_do_not_travel")
        vals = {"speed_ratio": ratio, "root_speed_per_L_s": None if v_root is None else v_root / L,
                "stride_speed_per_L_s": v_feet / L, "stride_length_per_L": None if not T else v_feet * T / L,
                "cadence_strides_per_s": None if not T else 1.0 / T, "root_speed_cm_s": v_root, "stride_speed_cm_s": v_feet}
        det = (f"root {('-' if v_root is None else f'{v_root:.0f}')} cm/s ({src or 'no source: in-place clip not in a blend space'}), "
               f"feet {v_feet:.0f} cm/s (mean backward foot speed = stride length x cadence)")
        skip = dict(exempt)
        d = loco_direction(doc.get("clip") or doc.get("name") or "")
        if d != "F":
            skip.update({k: f"direction {d}: forward clips only" for k, _, _ in WEIGHT_THRESHOLD_MAP["stride_speed"]})
        out.append(_wres("stride_speed", vals, det, thc, flags, skip=skip))

    # ---------------- 4. anticipation and impact
    if not is_attack:
        out.append(_wna("anticipation_impact", f"not an attack ({kind})"))
    elif head is None or not act or not win:
        out.append(_wna("anticipation_impact", "no weapon head track or no Windup/Active phases"))
    else:
        speed = np.linalg.norm(central_velocity(head, fps), axis=-1)
        peak = float(speed[impact])
        k = max(1, int(round(float(mp["decel_window_ms"]) / 1000.0 * fps)))
        after = float(speed[min(impact + k, n - 1)])
        decel = (peak - after) / (min(k, n - 1 - impact) / fps) if impact < n - 1 else 0.0
        lim = float(mp["followthrough_speed_fraction_of_peak"]) * peak
        settle = next((i for i in range(impact + 1, n) if speed[i] < lim), None)
        rec = sum(1 for p in phases if p == "Recovery")
        vals = {"windup_ms": len(win) * 1000.0 / fps, "active_ms": len(act) * 1000.0 / fps,
                "windup_to_active": len(win) / len(act), "head_peak_speed_per_L_s": peak / L, "head_peak_speed_cm_s": peak,
                "time_to_peak_ms": (impact - act[0]) * 1000.0 / fps, "impact_decel_per_L_s2": decel / L,
                "followthrough_ms": ((settle if settle is not None else n - 1) - impact) * 1000.0 / fps,
                "recovery_ms": rec * 1000.0 / fps}
        out.append(_wres("anticipation_impact", vals, f"phases from {phase_src}; impact frame {impact} (peak head speed in Active)", thc,
                         [] if settle is not None else ["head_never_settles"], skip=exempt))

    # ---------------- 5-8: 3P attack readability
    fwd = np.asarray(roles.get("forward_cs", [1.0, 0.0, 0.0]) if isinstance(roles, dict) else [1.0, 0.0, 0.0], dtype=np.float64)
    fwd_h = np.array([fwd[0], fwd[1], 0.0])
    fwd_h /= max(float(np.linalg.norm(fwd_h)), 1e-9)
    ready = view != "1p" and kind == "attack3p" and impact is not None and win
    for metric in ("attack_facing", "impact_height", "telegraph_visibility", "weight_transfer"):
        if view == "1p":
            out.append(_wna(metric, "1P: " + skip1p.get(metric, "")))
        elif not ready:
            out.append(_wna(metric, f"not a 3P attack with weapon + phases ({kind})"))
            continue
        else:
            continue
    if ready:
        root_i = bones.index(roles.get("root", "root")) if roles.get("root", "root") in bones else 0
        res = {}
        # 5. facing: peak turn away from the target over the whole wind-up + active window (not only at impact)
        ang, at_imp, peak_f = {}, {}, {}
        for role in ("root", "chest"):
            j = root_i if role == "root" else bi("chest")
            a = [_horiz_angle_deg(qrot(qmul(quat[f, j], qconj(ref_q[j])), fwd), fwd_h) for f in win + act]
            k = int(np.argmax(a))
            ang[role], peak_f[role] = a[k], (win + act)[k]
            at_imp[role] = _horiz_angle_deg(qrot(qmul(quat[impact, j], qconj(ref_q[j])), fwd), fwd_h)
        flags = ["facing_away"] if ang["chest"] > 90.0 or ang["root"] > 90.0 else []
        res["attack_facing"] = _wres("attack_facing", {"root_facing_deg": ang["root"], "chest_facing_deg": ang["chest"],
                                                       "root_facing_at_impact_deg": at_imp["root"],
                                                       "chest_facing_at_impact_deg": at_imp["chest"]},
                                     f"peak over wind-up+active ({len(win) + len(act)} frames; chest peak frame {peak_f['chest']}, "
                                     f"root peak frame {peak_f['root']}, impact {impact}); target = actor forward {fwd.tolist()} "
                                     f"(in-place clip)", thc, flags, skip=exempt)
        # 6. impact height
        pr = wctx.get("player_ref") or {}
        z = float(head[impact, 2])
        # Creature height: mesh bounds top, or the head bone if higher (split-head meshes such as the MetaHuman body).
        H = max(float(wctx.get("top_z_cm") or 0.0), float(ref_pos[bi("head"), 2]))
        vals = {"impact_height_cm": z, "impact_height_frac": z / H, "below_player_band_cm": None, "above_player_band_cm": None}
        flags = []
        det = f"head Z {z:.0f} cm of creature height {H:.0f} cm"
        if pr.get("chest_z_cm") is not None:
            vals["below_player_band_cm"] = max(0.0, pr["chest_z_cm"] - z)
            vals["above_player_band_cm"] = max(0.0, z - pr["top_z_cm"])
            det += f"; player chest-to-head band {pr['chest_z_cm']:.0f}-{pr['top_z_cm']:.0f} cm"
            if z < pr["chest_z_cm"]:
                flags.append("below_player_chest")
        if z < L and set(wctx.get("weapon_tags") or []) & {"heavy", "overhead"}:
            flags.append("below_waist_heavy_weapon")
        res["impact_height"] = _wres("impact_height", vals, det, thc, flags, skip=exempt)
        # 7. telegraph visibility through the wind-up (torso capsule occluder)
        if pr.get("eye_z_cm") is None or grip is None:
            res["telegraph_visibility"] = _wna("telegraph_visibility", "player reference (eye height) not sampled")
        else:
            sh = [bones.index(b) for b in roles.get("shoulders", []) if b in bones]
            if len(sh) != 2:
                raise SampleError(f"{where}: weight role 'shoulders' needs two bones in the skeleton")
            radius = 0.5 * float(np.linalg.norm(ref_pos[sh[0]] - ref_pos[sh[1]]))
            inn = bi("neck")
            eye = pos[win[0], root_i] * np.array([1.0, 1.0, 0.0]) + fwd_h * float(mp["telegraph_viewer_distance_cm"])
            eye[2] = float(pr["eye_z_cm"])
            vis_h = vis_g = vis_b = 0
            for f in win:
                a_, b_ = pos[f, ip], pos[f, inn]
                hv = segment_distance(eye, head[f], a_, b_) >= radius
                gv = segment_distance(eye, grip[f], a_, b_) >= radius
                vis_h += hv
                vis_g += gv
                vis_b += hv and gv
            nw = float(len(win))
            res["telegraph_visibility"] = _wres(
                "telegraph_visibility", {"windup_visible_frac": vis_b / nw, "head_visible_frac": vis_h / nw, "grip_visible_frac": vis_g / nw},
                f"viewer {mp['telegraph_viewer_distance_cm']:g} cm in front at eye Z {pr['eye_z_cm']:.0f} cm; torso capsule r {radius:.1f} cm; "
                f"{len(win)} wind-up frames", thc, ["weapon_hidden_most_of_windup"] if vis_b / nw < 0.5 else [], skip=exempt)
        # 8. weight transfer
        d0 = float(np.dot(pos[impact, ip] - pos[win[0], ip], fwd_h))
        d1 = float(np.dot(pos[impact, ip] - pos[win[-1], ip], fwd_h))
        res["weight_transfer"] = _wres("weight_transfer", {"pelvis_toward_target_per_L": d0 / L, "pelvis_toward_target_cm": d0,
                                                            "apex_to_impact_per_L": d1 / L},
                                       f"pelvis shift toward target: wind-up start -> impact {d0:+.1f} cm, apex -> impact {d1:+.1f} cm", thc,
                                       ["weight_moves_away_from_target"] if d0 < 0 else [], skip=exempt)
        out += [res[m] for m in ("attack_facing", "impact_height", "telegraph_visibility", "weight_transfer")]

    # ---------------- 1P: hand dip at impact (camera dip is N/A: the camera rides the capsule)
    if view == "1p":
        if kind == "attack" and impact is not None:
            end = max((i for i, p in enumerate(phases) if p in ("Active", "Recovery")), default=n - 1)
            hz = grip[:, 2]
            dip = float(hz[impact] - hz[impact:end + 1].min())
            out.append(_wres("one_p_impact", {"hand_dip_per_L": dip / L, "hand_dip_cm": dip, "camera_dip_cm": None},
                             f"hand Z drop after impact frame {impact} (1P camera space); camera dip N/A: "
                             + skip1p.get("camera_dip", ""), thc, skip=exempt))
        else:
            out.append(_wna("one_p_impact", "1P clip without combo-node phases"))
    else:
        out.append(_wna("one_p_impact", "3P clip"))
    order = {m: i for i, m in enumerate(WEIGHT_ORDER)}
    return sorted(out, key=lambda r: order[r["metric"]])


# ----------------------------------------------------------------------------- set context
def read_repo_text(repo_root: Path, rel: str, git_ref: Optional[str] = None) -> str:
    """A repo file, or (git_ref set) the same file on another branch via `git show` (read-only)."""
    if not git_ref:
        return (repo_root / rel).read_text(encoding="utf-8")
    proc = subprocess.run(["git", "show", f"{git_ref}:{rel}"], cwd=repo_root, capture_output=True, text=True, check=False,
                          **hidden_popen_kwargs())
    if proc.returncode != 0:
        raise SampleError(f"git show {git_ref}:{rel} failed: {proc.stderr.strip()}")
    return proc.stdout


def weight_context(repo_root: Path, set_cfg: dict, man: dict, th: dict, limbs: Sequence[str]) -> dict:
    ref = set_cfg.get("config_git_ref")
    timings = {}
    if set_cfg.get("montage_timings"):
        for m in json.loads(read_repo_text(repo_root, set_cfg["montage_timings"], ref)).get("montages", []):
            if m.get("is_attack"):
                timings[m["clip"]] = m
    speeds = parse_ground_speeds(read_repo_text(repo_root, set_cfg["ground_speed_source"], ref)) \
        if set_cfg.get("ground_speed_source") else {}
    player = None
    pr = man.get("player_reference")
    pcfg = th["weight_metrics"].get("player_reference", {})
    if isinstance(pr, dict) and pr.get("bones"):
        ppos, _ = compose_ref_component(pr["parents"], np.asarray(pr["ref_local_pos"], dtype=np.float64),
                                        np.asarray(pr["ref_local_quat"], dtype=np.float64))
        for key in ("chest_bone", "head_bone"):
            if pcfg.get(key) not in pr["bones"]:
                raise SampleError(f"player reference bone {pcfg.get(key)} not in {pr.get('mesh')}")
        player = {"chest_z_cm": float(ppos[pr["bones"].index(pcfg["chest_bone"]), 2]),
                  "eye_z_cm": float(ppos[pr["bones"].index(pcfg["head_bone"]), 2])}
        player["top_z_cm"] = player["eye_z_cm"]  # band top = head bone (the body mesh has no head: bounds top is the neck)
    return {"roles": set_cfg["roles"], "limbs": list(limbs), "view": set_cfg.get("view", "3p"),
            "weight_class": set_cfg.get("weight_class"), "weapon_tags": list(set_cfg.get("weapon_tags", [])),
            "top_z_cm": (man.get("ref_pose_floor") or {}).get("top_z_cm"), "player_ref": player,
            "timings": timings, "ground_speeds": speeds, "th": th}


# ----------------------------------------------------------------------------- weight reports (Markdown)
def format_weight_table(set_results: Sequence[dict]) -> List[str]:
    """Part 2: one row per clip, the primary value of every weight metric (+ flags). INFO = measured, no threshold."""
    head = [f"{m} ({WEIGHT_PRIMARY[m]})" for m in WEIGHT_ORDER]
    lines = ["| Set | Clip | Kind | Label | Class | " + " | ".join(head) + " | Flags |",
             "|---|---|---|---|---|" + "---|" * len(WEIGHT_ORDER) + "---|"]
    for sr in set_results:
        for c in sr["clips"]:
            by = {w["metric"]: w for w in c.get("weight", [])}
            cells, flags = [], []
            for m in WEIGHT_ORDER:
                w = by.get(m)
                if w is None or w["verdict"] == NA:
                    cells.append("n/a")
                    continue
                cells.append(_fmt(w["value"]) + ("" if w["verdict"] == INFO else f" {w['verdict']}"))
                flags += w["flags"]
            lines.append(f"| {sr['set']} | `{c['name']}` | {c['kind']} | {c.get('calibration', '-')} | "
                         f"{c.get('weight_class') or '-'} | " + " | ".join(cells) + f" | {', '.join(sorted(set(flags))) or '-'} |")
    return lines


def weight_summary(set_results: Sequence[dict], group_key: str = "calibration") -> List[str]:
    """Per weight value: min / median / max (n) per group (calibration label or weight class). Feeds Tychus's thresholds."""
    groups: Dict[str, Dict[str, List[float]]] = {}
    for sr in set_results:
        for c in sr["clips"]:
            g = str(c.get(group_key) or "-")
            for w in c.get("weight", []):
                if w["verdict"] == NA:
                    continue
                fam = ""
                if w["metric"] == "hang_float":  # idles hang by design; compare like with like
                    fam = "[locomotion]" if c["kind"] in ("walk", "run") else "[attack]" if c["kind"] in ("attack", "attack3p") \
                        else "[idle/other]"
                for k, v in w["values"].items():
                    if v is not None:
                        groups.setdefault(f"{w['metric']}{fam}.{k}", {}).setdefault(g, []).append(float(v))
    names = sorted({g for d in groups.values() for g in d})
    lines = ["| Metric value | " + " | ".join(f"{g}: min / median / max (n)" for g in names) + " |",
             "|---|" + "---|" * len(names)]
    order = {m: i for i, m in enumerate(WEIGHT_ORDER)}
    for key in sorted(groups, key=lambda k: (order.get(k.split(".")[0].split("[")[0], 99), k)):
        cells = []
        for g in names:
            v = groups[key].get(g)
            cells.append("-" if not v else f"{_fmt(min(v))} / {_fmt(float(np.median(v)))} / {_fmt(max(v))} ({len(v)})")
        lines.append(f"| {key} | " + " | ".join(cells) + " |")
    return lines
