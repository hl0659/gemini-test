#!/usr/bin/env python3
"""Animation slop gate, phase A: pure metric math (numpy only, no UE imports).

Grades per-frame clip samples written by tools/ue5_sample_anim_clips.py against
Config/QA/anim_slop_thresholds.json. Every number comes from that file. Unit-tested on synthetic tracks by
tools/test_anim_slop_metrics.py (each metric must fail on a planted defect and pass on a clean track).

Verdicts: PASS (inside accept band), WARN (between accept and reject: needs a human), FAIL (reject band),
N/A (metric does not apply to this clip, with the reason). Any FAIL, missing clip, or NaN fails the run.

Spaces: bone `pos`/`quat` are component space (quat = x, y, z, w). Attack `cam.*` arrays are 1P camera space in
UE axes (+X forward, +Y right, +Z up); label axes use the task names x = right, y = forward, z = up.
"""
from __future__ import annotations

import json
import math
from pathlib import Path
from typing import Dict, List, Optional, Sequence

import numpy as np

from anim_clip_sets import resolve_clips

PASS, WARN, FAIL, NA = "PASS", "WARN", "FAIL", "N/A"
METRIC_ORDER = ["edge_lead", "flat_facing", "direction", "windup_plane", "foot_contact", "foot_slide",
                "rotation_snap", "loop_seam"]
# Hand-to-grip drift is phase B: 1P sword clips carry no finger animation (the grip pose is layered at runtime by the
# AnimInstance hand-pose sequence) and the weapon socket is rigid on hand_r, so nothing offline can vary.


class SampleError(ValueError):
    """Malformed, incomplete or non-finite sample data. Always fails the run."""


# ----------------------------------------------------------------------------- quaternion helpers (x, y, z, w)

def qmul(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    x1, y1, z1, w1 = np.moveaxis(a, -1, 0)
    x2, y2, z2, w2 = np.moveaxis(b, -1, 0)
    return np.stack([w1 * x2 + x1 * w2 + y1 * z2 - z1 * y2,
                     w1 * y2 - x1 * z2 + y1 * w2 + z1 * x2,
                     w1 * z2 + x1 * y2 - y1 * x2 + z1 * w2,
                     w1 * w2 - x1 * x2 - y1 * y2 - z1 * z2], axis=-1)


def qconj(q: np.ndarray) -> np.ndarray:
    return q * np.array([-1.0, -1.0, -1.0, 1.0])


def qrot(q: np.ndarray, v: np.ndarray) -> np.ndarray:
    u, w = q[..., :3], q[..., 3:4]
    return v + 2.0 * np.cross(u, np.cross(u, v) + w * v)


def qangle_deg(a: np.ndarray, b: np.ndarray) -> np.ndarray:
    """Smallest rotation angle between unit quaternions (sign-invariant)."""
    d = np.abs(np.sum(_unit(a) * _unit(b), axis=-1))
    return np.degrees(2.0 * np.arccos(np.clip(d, -1.0, 1.0)))


def _unit(v: np.ndarray) -> np.ndarray:
    n = np.linalg.norm(v, axis=-1, keepdims=True)
    return v / np.maximum(n, 1e-12)


def compose_ref_component(parents: Sequence[int], lpos: np.ndarray, lquat: np.ndarray):
    """Reference pose local transforms -> component space (parents precede children in UE bone order)."""
    cpos, cquat = np.zeros_like(lpos), np.zeros_like(lquat)
    for i, p in enumerate(parents):
        if p < 0:
            cpos[i], cquat[i] = lpos[i], lquat[i]
        else:
            if p >= i:
                raise SampleError(f"Bone {i} parent {p} does not precede it")
            cquat[i] = qmul(cquat[p], lquat[i])
            cpos[i] = cpos[p] + qrot(cquat[p], lpos[i])
    return cpos, _unit(cquat)


def local_rotations(parents: Sequence[int], quat: np.ndarray) -> np.ndarray:
    """Component-space quats [F, B, 4] -> parent-relative quats."""
    out = quat.copy()
    for i, p in enumerate(parents):
        if p >= 0:
            out[:, i] = qmul(qconj(quat[:, p]), quat[:, i])
    return out


def ue_to_label_xyz(v: np.ndarray) -> np.ndarray:
    """UE camera space (fwd, right, up) -> task label space (x = right, y = forward, z = up)."""
    return np.stack([v[..., 1], v[..., 0], v[..., 2]], axis=-1)


# ----------------------------------------------------------------------------- small helpers

def longest_run(mask: Sequence[bool]) -> int:
    best = cur = 0
    for m in mask:
        cur = cur + 1 if m else 0
        best = max(best, cur)
    return best


def _res(metric: str, verdict: str, value: Optional[float], threshold: str, detail: str = "") -> dict:
    return {"metric": metric, "verdict": verdict,
            "value": None if value is None else round(float(value), 3), "threshold": threshold, "detail": detail}


def _band(value: float, accept: Optional[float], reject: Optional[float]) -> str:
    if reject is not None and value > reject:
        return FAIL
    if accept is None or value <= accept:
        return PASS
    return WARN


def _arr(doc: dict, key: str, shape_tail: tuple, where: str) -> np.ndarray:
    if key not in doc:
        raise SampleError(f"{where}: missing '{key}'")
    try:
        a = np.asarray(doc[key], dtype=np.float64)
    except (TypeError, ValueError) as exc:
        raise SampleError(f"{where}: '{key}' is not numeric ({exc})") from exc
    if a.ndim != 1 + len(shape_tail) or tuple(a.shape[1:]) != shape_tail:
        raise SampleError(f"{where}: '{key}' has shape {a.shape}, expected (*, {shape_tail})")
    if not np.all(np.isfinite(a)):
        raise SampleError(f"{where}: '{key}' contains NaN/Inf")
    return a


def central_velocity(p: np.ndarray, fps: float) -> np.ndarray:
    v = np.zeros_like(p)
    if len(p) >= 3:
        v[1:-1] = (p[2:] - p[:-2]) * (fps / 2.0)
    if len(p) >= 2:
        v[0] = (p[1] - p[0]) * fps
        v[-1] = (p[-1] - p[-2]) * fps
    return v


# ----------------------------------------------------------------------------- attack (1P blade) metrics

def attack_tracks(doc: dict) -> dict:
    cam = doc.get("cam")
    if not isinstance(cam, dict):
        raise SampleError(f"{doc.get('name')}: attack clip has no 'cam' block")
    where = f"{doc.get('name')}.cam"
    tr = {k: _arr(cam, k, (3,), where) for k in ("hand", "blade_up", "blade_edge", "blade_flat")}
    n = len(tr["hand"])
    if any(len(v) != n for v in tr.values()) or len(doc.get("phase", [])) != n:
        raise SampleError(f"{doc.get('name')}: cam/phase arrays differ in length")
    blade_len = float(doc["attack"]["blade_length_cm"])
    if not math.isfinite(blade_len) or blade_len <= 0:
        raise SampleError(f"{doc.get('name')}: invalid blade_length_cm {blade_len}")
    tr["tip"] = tr["hand"] + _unit(tr["blade_up"]) * blade_len
    tr["phase"] = list(doc["phase"])
    return tr


def active_window(tr: dict, fps: float, frac: float):
    """Indices of Active-phase frames whose tip speed >= frac * peak Active tip speed."""
    active = np.array([p == "Active" for p in tr["phase"]])
    if not active.any():
        raise SampleError("No Active-phase frames sampled")
    vel = central_velocity(tr["tip"], fps)
    speed = np.linalg.norm(vel, axis=-1)
    peak = float(speed[active].max())
    win = np.where(active & (speed >= frac * peak))[0]
    return win, vel, peak


def metric_edge_lead(tr: dict, vector: str, fps: float, cfg: dict) -> dict:
    name = "edge_lead"
    if vector in cfg["exempt_vectors"]:
        return _res(name, NA, None, "", f"exempt vector {vector}")
    win, vel, _ = active_window(tr, fps, cfg["active_speed_fraction_of_peak"])
    v = vel[win]
    e = _unit(tr["blade_edge"][win])
    f = _unit(tr["blade_flat"][win])
    # Angle between tip velocity (blade-axis component removed) and the edge line; either edge may lead.
    ang = np.degrees(np.arctan2(np.abs(np.sum(v * f, -1)), np.abs(np.sum(v * e, -1))))
    med, peak = float(np.median(ang)), float(ang.max())
    full = np.zeros(len(tr["phase"]), dtype=bool)
    full[win[ang > cfg["reject_run_deg"]]] = True
    run = longest_run(full)
    thr = (f"accept median<={cfg['accept_median_deg']:g} & peak<={cfg['accept_peak_deg']:g}; "
           f"reject peak>{cfg['reject_peak_deg']:g} or >{cfg['reject_run_deg']:g} for {cfg['reject_run_frames']}+ frames")
    if peak > cfg["reject_peak_deg"] or run >= cfg["reject_run_frames"]:
        verdict = FAIL
    elif med <= cfg["accept_median_deg"] and peak <= cfg["accept_peak_deg"]:
        verdict = PASS
    else:
        verdict = WARN
    out = _res(name, verdict, peak, thr, f"median {med:.1f} deg, peak {peak:.1f} deg, run>{cfg['reject_run_deg']:g}: "
                                        f"{run} frames, window {len(win)} frames")
    # Per-frame window data (label space: x right, y forward, z up) so the harness can draw a frame strip.
    lab = lambda a: [round(float(x), 2) for x in ue_to_label_xyz(a)]
    out["frames"] = [{"frame": int(i), "angle_deg": round(float(g), 1), "hilt": lab(tr["hand"][i]), "tip": lab(tr["tip"][i]),
                      "edge": lab(_unit(tr["blade_edge"][i])), "vel": lab(vel[i])} for i, g in zip(win, ang)]
    return out


def metric_flat_facing(tr: dict, vector: str, fps: float, cfg: dict, frac: float) -> dict:
    name = "flat_facing"
    if vector not in cfg["applies_to_vectors"]:
        return _res(name, NA, None, "", f"not an active slash ({vector})")
    win, _, _ = active_window(tr, fps, frac)
    dots = np.abs(_unit(tr["blade_flat"][win])[:, 0])  # cam forward = UE +X
    full = np.zeros(len(tr["phase"]), dtype=bool)
    full[win[dots > cfg["reject_abs_dot"]]] = True
    run = longest_run(full)
    mx = float(dots.max())
    thr = f"accept <= {cfg['accept_max_abs_dot']:.2f}; reject > {cfg['reject_abs_dot']:.2f} for {cfg['reject_run_frames']}+ frames"
    verdict = FAIL if run >= cfg["reject_run_frames"] else (PASS if mx <= cfg["accept_max_abs_dot"] else WARN)
    return _res(name, verdict, mx, thr, f"max |dot| {mx:.3f}, run>{cfg['reject_abs_dot']:.2f}: {run} frames")


def metric_direction(tr: dict, vector: str, cfg: dict) -> dict:
    """vector = the node's label (enum, or a per-set label override such as SlashLeftDown)."""
    name = "direction"
    label = cfg["label_vectors_xyz"].get(vector)
    if label is None:
        return _res(name, NA, None, "", f"no label vector for {vector}")
    idx = [i for i, p in enumerate(tr["phase"]) if p == "Active"]
    if len(idx) < 2:
        raise SampleError("direction: fewer than 2 Active frames")
    d3 = ue_to_label_xyz(tr["tip"][idx[-1]] - tr["tip"][idx[0]])
    lab = np.asarray(label, dtype=np.float64)
    screen = vector in cfg["screen_plane_vectors"]
    d = d3 * np.array([1.0, 0.0, 1.0]) if screen else d3  # screen plane (x, z): forward y dropped
    if screen:
        lab = lab * np.array([1.0, 0.0, 1.0])
    lab = lab / max(float(np.linalg.norm(lab)), 1e-12)
    norm = float(np.linalg.norm(d))
    thr = f"accept <= {cfg['accept_deg']:g} deg of label; reject wrong sign or > {cfg['reject_deg']:g} deg"
    if norm < 1e-6:
        return _res(name, FAIL, None, thr, "tip did not move during Active")
    ang = float(np.degrees(np.arccos(np.clip(np.dot(d / norm, lab), -1.0, 1.0))))
    axis = int(np.argmax(np.abs(lab)))
    sign_ok = np.sign(d[axis]) == np.sign(lab[axis])
    detail = (f"tip disp xyz=({d3[0]:+.1f}, {d3[1]:+.1f}, {d3[2]:+.1f}) cm vs label {vector}"
              f" ({'screen plane x,z' if screen else '3D'})")
    lateral_bad = False
    if vector == "Thrust":
        lat = abs(d[0]) / max(abs(d[1]), 1e-6)
        lateral_bad = lat >= cfg["thrust_max_lateral_fraction"]
        detail += f", lateral {lat:.2f}"
    if not sign_ok or ang > cfg["reject_deg"] or lateral_bad:
        verdict = FAIL
    elif ang <= cfg["accept_deg"]:
        verdict = PASS
    else:
        verdict = WARN
    return _res(name, verdict, ang, thr, detail + ("" if sign_ok else ", WRONG SIGN"))


def metric_windup_plane(tr: dict, vector: str, fps: float, cfg: dict, frac: float) -> dict:
    name = "windup_plane"
    if vector not in cfg["applies_to_vectors"]:
        return _res(name, NA, None, "", f"not graded for {vector}")
    wind = [i for i, p in enumerate(tr["phase"]) if p == "Windup"]
    if not wind:
        raise SampleError("windup_plane: no Windup frames")
    k = wind[-1]
    win, _, _ = active_window(tr, fps, frac)
    pts = np.concatenate([tr["hand"][win], tr["tip"][win]], axis=0)
    _, _, vt = np.linalg.svd(pts - pts.mean(axis=0))
    strike_n = vt[-1]
    if k + 1 >= len(tr["phase"]) or tr["phase"][k + 1] != "Active":
        raise SampleError("windup_plane: last Windup frame is not followed by an Active frame")
    release = tr["tip"][k + 1] - tr["tip"][k]
    rn = float(np.linalg.norm(release))
    if rn < 1e-6:
        raise SampleError(f"windup_plane: tip does not move from wind-up frame {k} to the first Active frame")
    # Angle between the release motion vector and the strike plane (90 deg minus its angle to the plane normal).
    ang = float(np.degrees(np.arcsin(np.clip(abs(np.dot(release / rn, strike_n)), 0.0, 1.0))))
    apex = float(np.degrees(np.arccos(np.clip(abs(np.dot(strike_n, _unit(tr["blade_flat"][k]))), 0.0, 1.0))))
    side = cfg["start_side"][vector]
    tip = ue_to_label_xyz(tr["tip"][k])
    ax = "xyz".index(side["axis"])
    side_ok = np.sign(tip[ax]) == side["sign"]
    thr = (f"start side {'+' if side['sign'] > 0 else '-'}{side['axis']} (hard); release vs strike plane accept <= "
           f"{cfg['accept_deg']:g}, reject > {cfg['reject_deg']:g} deg; apex blade normal WARN > {cfg['apex_blade_normal_warn_deg']:g}")
    if not side_ok or ang > cfg["reject_deg"]:
        verdict = FAIL
    elif ang > cfg["accept_deg"] or apex > cfg["apex_blade_normal_warn_deg"]:
        verdict = WARN
    else:
        verdict = PASS
    return _res(name, verdict, ang, thr, f"wind-up frame {k}: tip {side['axis']}={tip[ax]:+.1f} cm "
                                        f"({'ok' if side_ok else 'WRONG SIDE'}), release {ang:.1f} deg off strike plane "
                                        f"({rn:.1f} cm step), apex blade normal {apex:.1f} deg")


# ----------------------------------------------------------------------------- locomotion / contact metrics

def stance_segments(z: np.ndarray, frac: float, loop: bool) -> List[np.ndarray]:
    """Split a limb height track into stance phases: runs of frames below min + frac * (max - min)."""
    lo, hi = float(z.min()), float(z.max())
    below = z <= lo + frac * (hi - lo) if hi - lo > 1e-6 else np.ones(len(z), dtype=bool)
    segs, cur = [], []
    for i, b in enumerate(below):
        if b:
            cur.append(i)
        elif cur:
            segs.append(cur)
            cur = []
    if cur:
        segs.append(cur)
    if loop and len(segs) > 1 and segs[0][0] == 0 and segs[-1][-1] == len(z) - 1:
        segs[0] = segs.pop() + segs[0]
    return [np.asarray(s) for s in segs]


def metric_foot_contact(h: Dict[str, np.ndarray], kind: str, loop: bool, cfg: dict,
                        rest_z: Optional[Dict[str, float]] = None) -> dict:
    """h: limb -> contact height track (cm above the limb's reference-pose height). rest_z is for the detail only."""
    name = "foot_contact"
    worst_limb, worst_val, parts = None, 0.0, []
    if kind in ("idle", "turn"):
        acc, rej = cfg["planted_accept_cm"], cfg["planted_reject_cm"]
        for limb, z in h.items():
            v = float(z.min())
            parts.append(f"{limb} {v:+.1f}")
            if worst_limb is None or abs(v) > abs(worst_val):
                worst_limb, worst_val = limb, v
    else:
        acc, rej = cfg["locomotion_accept_cm"], cfg["locomotion_reject_cm"]
        for limb, z in h.items():
            lows = [float(z[s].min()) for s in stance_segments(z, cfg["_builder_stance_split_fraction"], loop)]
            v = max(lows, key=abs)
            parts.append(f"{limb} {v:+.1f} ({len(lows)} strides)")
            if worst_limb is None or abs(v) > abs(worst_val):
                worst_limb, worst_val = limb, v
    verdict = _band(abs(worst_val), acc, rej)
    word = "sink" if worst_val < 0 else "float"
    raw = ""
    if rest_z:
        raw = " (raw floor Z min: " + ", ".join(f"{l} {float(h[l].min()) + rest_z[l]:+.2f}" for l in h) + ")"
    return _res(name, verdict, worst_val, f"accept +/-{acc:g}, reject > {rej:g} cm",
                f"worst {worst_limb} {worst_val:+.1f} cm {word} vs ref pose; " + ", ".join(parts) + raw)


def fit_ground_motion(xy: Dict[str, np.ndarray], planted: Dict[str, np.ndarray], fps: float) -> np.ndarray:
    """Least-squares rigid 2D ground motion (vx, vy, yaw rate) from all planted limb samples.

    In-place locomotion moves planted limbs backwards (and around, when turning) at the travel speed, which the
    clip does not record. A rigid fit over every planted sample models that travel; what is left is slide.
    """
    rows, rhs = [], []
    for limb, p in xy.items():
        v = central_velocity(p, fps)
        for i in np.where(planted[limb])[0]:
            x, y = p[i]
            rows += [[1.0, 0.0, -y], [0.0, 1.0, x]]
            rhs += [v[i, 0], v[i, 1]]
    if len(rows) < 3:
        return np.zeros(3)
    sol, *_ = np.linalg.lstsq(np.asarray(rows), np.asarray(rhs), rcond=None)
    return sol


def metric_foot_slide(h: Dict[str, np.ndarray], xy: Dict[str, np.ndarray], kind: str, fps: float, cfg: dict,
                      in_place: bool = False) -> dict:
    """Top-level accept/reject are the PIE (phase B) limits. An offline in-place walk/run clip has no real travel,
    so the ground fit stands in for it; those clips use the `offline_in_place` limits when the file has them."""
    name = "foot_slide"
    acc, rej = cfg["accept_cm"].get(kind), cfg["reject_cm"].get(kind)
    src = kind
    off = cfg.get("offline_in_place") if in_place and kind in ("walk", "run") else None
    if off:
        acc, rej = off["accept_cm"].get(kind, acc), off["reject_cm"].get(kind, rej)
        src = f"{kind}, offline in-place"
    thr = f"accept <= {acc if acc is not None else '-'}, reject > {rej if rej is not None else '-'} cm ({src})"
    planted = {limb: h[limb] <= cfg["planted_height_cm"] for limb in h}
    g = fit_ground_motion(xy, planted, fps) if kind in ("walk", "run") else np.zeros(3)
    worst, worst_limb, spans = 0.0, None, 0
    for limb in h:
        p = xy[limb]
        resid_v = central_velocity(p, fps) - (g[:2] + g[2] * np.stack([-p[:, 1], p[:, 0]], axis=-1))
        mask = planted[limb]
        i = 0
        while i < len(mask):
            if not mask[i]:
                i += 1
                continue
            j = i
            while j + 1 < len(mask) and mask[j + 1]:
                j += 1
            spans += 1
            # Trapezoid-integrate the residual velocity over the span; slide = farthest excursion from contact start.
            r = np.vstack([np.zeros(2), np.cumsum((resid_v[i + 1:j + 1] + resid_v[i:j]) * (0.5 / fps), axis=0)])
            ex = float(np.linalg.norm(r, axis=-1).max())
            if ex > worst:
                worst, worst_limb = ex, limb
            i = j + 1
    if spans == 0:
        return _res(name, NA, None, thr, f"no limb within {cfg['planted_height_cm']:g} cm of the floor")
    return _res(name, _band(worst, acc, rej), worst, thr,
                f"worst {worst_limb or '-'} {worst:.1f} cm over {spans} planted spans; "
                f"ground fit v=({g[0]:.0f},{g[1]:.0f}) cm/s yaw {math.degrees(g[2]):.0f} deg/s")


def snap_failures(step: np.ndarray, cfg: dict) -> np.ndarray:
    """step [S, B] per-frame rotation steps. A step fails when >= reject AND > ratio x the median of the surrounding
    `local_median_frames` steps (half before, half after, clipped at the clip ends), or when >= the hard cap."""
    half = int(cfg["local_median_frames"]) // 2
    n = len(step)
    local_med = np.zeros_like(step)
    for i in range(n):
        idx = [j for j in range(i - half, i + half + 1) if j != i and 0 <= j < n]
        local_med[i] = np.median(step[idx], axis=0) if idx else 0.0
    spike = (step >= cfg["reject_deg_per_frame"]) & (step > cfg["spike_ratio_to_local_median"] * local_med)
    return spike | (step >= cfg["hard_reject_deg_per_frame"]), local_med


def metric_rotation_snap(local_q: np.ndarray, bones: Sequence[str], tags: dict, cfg: dict) -> dict:
    if len(local_q) < 2:
        raise SampleError("rotation_snap: fewer than 2 frames")
    step = qangle_deg(local_q[1:], local_q[:-1])  # [F-1, B]; step i is frame i -> i+1
    skip = set(tags.get("cut_frames", [])) | set(tags.get("hitstop_frames", []))
    for f in skip:
        if 0 < f <= len(step):
            step[f - 1] = 0.0
    bad, local_med = snap_failures(step, cfg)
    thr = (f"reject >= {cfg['reject_deg_per_frame']:g} deg/frame AND > {cfg['spike_ratio_to_local_median']:g}x local "
           f"median ({cfg['local_median_frames']} frames), or >= {cfg['hard_reject_deg_per_frame']:g}")
    pick = np.where(bad, step, -1.0) if bad.any() else step
    fi, bi = np.unravel_index(int(np.argmax(pick)), step.shape)
    mx = float(step[fi, bi])
    return _res("rotation_snap", FAIL if bad.any() else PASS, mx, thr,
                f"{'worst failing' if bad.any() else 'largest'} step {bones[bi]} frame {fi}->{fi + 1}, local median "
                f"{float(local_med[fi, bi]):.1f}; {int(bad.sum())} failing steps; {len(skip)} tagged frames skipped")


def metric_loop_seam(pos: np.ndarray, local_q: np.ndarray, quat: np.ndarray, bones: Sequence[str], cfg: dict) -> dict:
    def root_rel(f):
        return qrot(np.broadcast_to(qconj(quat[f, 0]), quat[f].shape), pos[f] - pos[f, 0])
    dp = np.linalg.norm(root_rel(-1) - root_rel(0), axis=-1)
    dr = qangle_deg(local_q[-1], local_q[0])
    bp, br = int(np.argmax(dp)), int(np.argmax(dr))
    fail = dp[bp] > cfg["reject_pos_cm"] or dr[br] > cfg["reject_rot_deg"]
    return _res("loop_seam", FAIL if fail else PASS, float(dp[bp]),
                f"reject pos > {cfg['reject_pos_cm']:g} cm or rot > {cfg['reject_rot_deg']:g} deg",
                f"pos {dp[bp]:.2f} cm ({bones[bp]}), rot {dr[br]:.1f} deg ({bones[br]})")


# ----------------------------------------------------------------------------- clip grading

def grade_clip(doc: dict, th: dict, limbs: Sequence[str] = (), label_overrides: Optional[Dict[str, str]] = None) -> dict:
    where = str(doc.get("name", "?"))
    fps = float(doc.get("fps", 0))
    if fps != float(th["baseline_fps"]):
        raise SampleError(f"{where}: sampled at {fps} fps, thresholds are at {th['baseline_fps']} fps")
    bones = list(doc.get("bones", []))
    parents = list(doc.get("parents", []))
    if not bones or len(parents) != len(bones):
        raise SampleError(f"{where}: bones/parents missing or mismatched")
    nb = len(bones)
    pos = _arr(doc, "pos", (nb, 3), where)
    quat = _unit(_arr(doc, "quat", (nb, 4), where))
    if len(pos) != len(quat) or len(pos) < 2 or len(pos) != int(doc.get("frame_count", -1)):
        raise SampleError(f"{where}: frame count mismatch (pos={len(pos)}, quat={len(quat)}, frame_count={doc.get('frame_count')})")
    kind, loop = doc.get("kind"), bool(doc.get("loop"))
    local_q = local_rotations(parents, quat)
    results: List[dict] = []

    if kind == "attack":
        tr = attack_tracks(doc)
        vec = str(doc["attack"]["vector"])
        frac = th["edge_leads_swing"]["active_speed_fraction_of_peak"]
        results.append(metric_edge_lead(tr, vec, fps, th["edge_leads_swing"]))
        results.append(metric_flat_facing(tr, vec, fps, th["blade_flat_facing_camera"], frac))
        dir_label = (label_overrides or {}).get(where, vec)
        results.append(metric_direction(tr, dir_label, th["swing_direction_matches_label"]))
        results.append(metric_windup_plane(tr, vec, fps, th["windup_matches_swing_plane"], frac))

    if kind in ("idle", "turn", "walk", "run"):
        if not limbs:
            raise SampleError(f"{where}: {kind} clip but no limbs configured")
        ref_pos, _ = compose_ref_component(parents, _arr(doc, "ref_local_pos", (3,), where),
                                           _arr(doc, "ref_local_quat", (4,), where))
        h, xy, rest = {}, {}, {}
        for limb in limbs:
            if limb not in bones:
                raise SampleError(f"{where}: limb bone '{limb}' not in skeleton")
            i = bones.index(limb)
            rest[limb] = float(ref_pos[i, 2])
            h[limb] = pos[:, i, 2] - rest[limb]
            xy[limb] = pos[:, i, :2]
        results.append(metric_foot_contact(h, kind, loop, th["foot_contact"], rest))
        # In place = the root bone does not travel (net horizontal move <= 1 cm over the clip).
        root = next((i for i, pi in enumerate(parents) if pi < 0), 0)
        in_place = float(np.linalg.norm(pos[-1, root, :2] - pos[0, root, :2])) <= 1.0
        results.append(metric_foot_slide(h, xy, kind, fps, th["planted_foot_slide"], in_place))

    results.append(metric_rotation_snap(local_q, bones, doc.get("tags", {}), th["rotation_snap"]))
    if loop and kind in th["loop_seam"]["kinds"]:
        results.append(metric_loop_seam(pos, local_q, quat, bones, th["loop_seam"]))

    for r in results:
        if r["value"] is not None and not math.isfinite(r["value"]):
            raise SampleError(f"{where}: metric {r['metric']} produced a non-finite value")
    verdict = FAIL if any(r["verdict"] == FAIL for r in results) else (WARN if any(r["verdict"] == WARN for r in results) else PASS)
    label = kind
    if kind == "attack":
        label = doc["attack"]["vector"]
        if (label_overrides or {}).get(where, label) != label:
            label = f"{label}->{label_overrides[where]}"
    return {"name": where, "clip": doc.get("clip", ""), "kind": kind, "label": label, "frames": len(pos),
            "verdict": verdict, "results": results}


# ----------------------------------------------------------------------------- set grading (files on disk)

def load_limbs(repo_root: Path, set_cfg: dict) -> List[str]:
    rel = set_cfg.get("limbs_from_rig_profile")
    if not rel:
        return list(set_cfg.get("limbs", []))
    audit = json.loads((repo_root / rel).read_text(encoding="utf-8")).get("audit", {})
    return list(audit.get("front_paws", [])) + list(audit.get("rear_paws", []))


def grade_set(repo_root: Path, set_name: str, set_cfg: dict, sample_dir: Path, th: dict) -> dict:
    """Grade every clip of one set. Returns {set, clips, errors}; errors are run-fatal."""
    errors: List[str] = []
    clips: List[dict] = []
    man_path = sample_dir / "manifest.json"
    if not man_path.is_file():
        return {"set": set_name, "clips": [], "errors": [f"{set_name}: sampler manifest missing ({man_path})"]}
    man = json.loads(man_path.read_text(encoding="utf-8"))
    for e in man.get("errors", []):
        errors.append(f"{set_name}/{e.get('name')}: sampler error: {e.get('error')}")
    expected = list(man.get("expected", []))
    if set_cfg.get("source") == "clips":
        try:
            cfg_names = [c["path"].rsplit("/", 1)[-1] for c in resolve_clips(repo_root, set_cfg)]
        except (ValueError, OSError) as exc:
            cfg_names = []
            errors.append(f"{set_name}: clip list: {exc}")
        if cfg_names != expected:
            errors.append(f"{set_name}: sampler expected list {expected} != presets clip list {cfg_names}")
    if not expected:
        errors.append(f"{set_name}: zero clips expected")
    floor = man.get("ref_pose_floor")
    lim = th["reference_pose_floor"]["max_abs_lowest_point_cm"]
    if not isinstance(floor, dict) or not isinstance(floor.get("lowest_z_cm"), (int, float)) \
            or not math.isfinite(floor["lowest_z_cm"]):
        return {"set": set_name, "clips": [], "errors": errors + [f"{set_name}: manifest has no valid ref_pose_floor.lowest_z_cm"]}
    if abs(floor["lowest_z_cm"]) > lim:
        return {"set": set_name, "clips": [], "errors": errors + [
            f"{set_name}: reference pose lowest point Z={floor['lowest_z_cm']:+.2f} cm ({floor.get('source', '?')}) is outside "
            f"+/-{lim:g} cm of the floor; contact metrics would be meaningless"]}
    sampled = {s["name"]: s["file"] for s in man.get("sampled", [])}
    limbs = load_limbs(repo_root, set_cfg)
    overrides = dict(set_cfg.get("label_overrides", {}))
    unknown = sorted(set(overrides) - set(expected))
    if unknown:
        errors.append(f"{set_name}: label_overrides name clips that are not in the set: {unknown}")
    wctx = None
    if isinstance(set_cfg.get("roles"), dict) and "weight_metrics" in th:
        import anim_weight_metrics as awm  # weight metrics live in their own module (WARN-only)
        try:
            wctx = awm.weight_context(repo_root, set_cfg, man, th, limbs)
        except (SampleError, KeyError, ValueError, OSError) as exc:
            errors.append(f"{set_name}: weight metrics context: {exc}")
    for name in expected:
        f = sample_dir / sampled.get(name, f"{name}.json")
        if name not in sampled or not f.is_file():
            errors.append(f"{set_name}/{name}: clip sample missing ({f.name})")
            continue
        try:
            doc = json.loads(f.read_text(encoding="utf-8"))
            clip = grade_clip(doc, th, limbs, overrides)
            clip["calibration"] = dict(set_cfg.get("calibration_label_by_kind", {})).get(
                clip["kind"], set_cfg.get("calibration_label", "unlabeled"))
            clip["weight_class"] = set_cfg.get("weight_class")
            if wctx is not None:
                clip["weight"] = awm.grade_weight(doc, wctx)
            clips.append(clip)
        except (SampleError, KeyError, ValueError) as exc:
            errors.append(f"{set_name}/{name}: {exc}")
    return {"set": set_name, "clips": clips, "errors": errors, "ref_pose_floor": floor}


def format_table(set_result: dict) -> List[str]:
    lines = [f"### `{set_result['set']}`", "",
             "| Clip | Label | " + " | ".join(METRIC_ORDER) + " | Verdict |",
             "|---|---|" + "---|" * len(METRIC_ORDER) + "---|"]
    for c in set_result["clips"]:
        by = {r["metric"]: r for r in c["results"]}
        cells = []
        for m in METRIC_ORDER:
            r = by.get(m)
            if r is None or r["verdict"] == NA:
                cells.append("n/a")
            else:
                cells.append(f"{r['verdict']} {r['value'] if r['value'] is not None else '-'}")
        lines.append(f"| `{c['name']}` | {c['label']} | " + " | ".join(cells) + f" | **{c['verdict']}** |")
    lines.append("")
    lines.append("Thresholds and detail (non-PASS only):")
    for c in set_result["clips"]:
        for r in c["results"]:
            if r["verdict"] in (FAIL, WARN):
                lines.append(f"- `{c['name']}` {r['metric']} **{r['verdict']}** {r['value']} ({r['threshold']}): {r['detail']}")
    for e in set_result["errors"]:
        lines.append(f"- ERROR: {e}")
    lines.append("")
    return lines


# ----------------------------------------------------------------------------- audit report (Markdown)

def _fmt(v) -> str:
    return "-" if v is None else (f"{v:.3g}" if isinstance(v, float) and abs(v) < 1000 else f"{v:.0f}" if isinstance(v, float) else str(v))


def format_audit_table(set_results: Sequence[dict]) -> List[str]:
    """Part 1: one row per clip x graded metric: value next to its threshold, verdict. Report-only."""
    lines = ["| Set | Clip | Kind | Metric | Value | Threshold | Verdict | Detail |", "|---|---|---|---|---|---|---|---|"]
    for sr in set_results:
        for c in sr["clips"]:
            for r in c["results"]:
                if r["verdict"] == NA:
                    continue
                det = r["detail"].replace("|", "/")
                lines.append(f"| {sr['set']} | `{c['name']}` | {c['label']} | {r['metric']} | {_fmt(r['value'])} | "
                             f"{r['threshold']} | **{r['verdict']}** | {det} |")
    return lines

