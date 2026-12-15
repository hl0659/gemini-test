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
import re
import subprocess
from pathlib import Path
from typing import Dict, List, Optional, Sequence

import numpy as np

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


def metric_foot_slide(h: Dict[str, np.ndarray], xy: Dict[str, np.ndarray], kind: str, fps: float, cfg: dict) -> dict:
    name = "foot_slide"
    acc, rej = cfg["accept_cm"].get(kind), cfg["reject_cm"].get(kind)
    thr = f"accept <= {acc if acc is not None else '-'}, reject > {rej if rej is not None else '-'} cm ({kind})"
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
        results.append(metric_foot_slide(h, xy, kind, fps, th["planted_foot_slide"]))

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
        cfg_names = [c["path"].rsplit("/", 1)[-1] for c in set_cfg.get("clips", [])]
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
        try:
            wctx = weight_context(repo_root, set_cfg, man, th, limbs)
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
                clip["weight"] = grade_weight(doc, wctx)
            clips.append(clip)
        except (SampleError, KeyError, ValueError) as exc:
            errors.append(f"{set_name}/{name}: {exc}")
    return {"set": set_name, "clips": clips, "errors": errors, "ref_pose_floor": floor}


def read_repo_text(repo_root: Path, rel: str, git_ref: Optional[str] = None) -> str:
    """A repo file, or (git_ref set) the same file on another branch via `git show` (read-only)."""
    if not git_ref:
        return (repo_root / rel).read_text(encoding="utf-8")
    proc = subprocess.run(["git", "show", f"{git_ref}:{rel}"], cwd=repo_root, capture_output=True, text=True, check=False)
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


# ============================================================================= weight metrics (WARN-only)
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


def _wres(metric: str, values: dict, detail: str, th_class: Optional[dict], flags: Sequence[str] = ()) -> dict:
    vals = {k: (None if v is None else round(float(v), 3)) for k, v in values.items()}
    for k, v in vals.items():
        if v is not None and not math.isfinite(v):
            raise SampleError(f"weight metric {metric} value {k} is non-finite")
    verdict, broke = INFO, []
    for key, vkey, side in WEIGHT_THRESHOLD_MAP.get(metric, []):
        lim = (th_class or {}).get(metric, {}).get(key)
        if lim is None or vals.get(vkey) is None:
            continue
        verdict = PASS if verdict == INFO else verdict
        if (side == "min" and vals[vkey] < lim) or (side == "max" and vals[vkey] > lim):
            verdict = WARN
            broke.append(f"{vkey} {vals[vkey]} {'<' if side == 'min' else '>'} {key} {lim}")
    prim = vals.get(WEIGHT_PRIMARY[metric])
    return {"metric": metric, "verdict": verdict, "value": prim, "values": vals, "flags": list(flags),
            "detail": detail + (("; WARN: " + "; ".join(broke)) if broke else "")}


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
        out.append(_wres("hang_float", vals, det, thc))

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
                         ["no_foot_planted"] if count.min() == 0 else []))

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
        out.append(_wres("stride_speed", vals, det, thc, flags))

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
                         [] if settle is not None else ["head_never_settles"]))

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
        # 5. facing at impact
        ang = {}
        for role in ("root", "chest"):
            j = root_i if role == "root" else bi("chest")
            f = qrot(qmul(quat[impact, j], qconj(ref_q[j])), fwd)
            ang[role] = _horiz_angle_deg(f, fwd_h)
        flags = ["facing_away"] if ang["chest"] > 90.0 or ang["root"] > 90.0 else []
        res["attack_facing"] = _wres("attack_facing", {"root_facing_deg": ang["root"], "chest_facing_deg": ang["chest"]},
                                     f"impact frame {impact}; target = actor forward {fwd.tolist()} (in-place clip)", thc, flags)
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
        res["impact_height"] = _wres("impact_height", vals, det, thc, flags)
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
                f"{len(win)} wind-up frames", thc, ["weapon_hidden_most_of_windup"] if vis_b / nw < 0.5 else [])
        # 8. weight transfer
        d0 = float(np.dot(pos[impact, ip] - pos[win[0], ip], fwd_h))
        d1 = float(np.dot(pos[impact, ip] - pos[win[-1], ip], fwd_h))
        res["weight_transfer"] = _wres("weight_transfer", {"pelvis_toward_target_per_L": d0 / L, "pelvis_toward_target_cm": d0,
                                                            "apex_to_impact_per_L": d1 / L},
                                       f"pelvis shift toward target: wind-up start -> impact {d0:+.1f} cm, apex -> impact {d1:+.1f} cm", thc,
                                       ["weight_moves_away_from_target"] if d0 < 0 else [])
        out += [res[m] for m in ("attack_facing", "impact_height", "telegraph_visibility", "weight_transfer")]

    # ---------------- 1P: hand dip at impact (camera dip is N/A: the camera rides the capsule)
    if view == "1p":
        if kind == "attack" and impact is not None:
            end = max((i for i, p in enumerate(phases) if p in ("Active", "Recovery")), default=n - 1)
            hz = grip[:, 2]
            dip = float(hz[impact] - hz[impact:end + 1].min())
            out.append(_wres("one_p_impact", {"hand_dip_per_L": dip / L, "hand_dip_cm": dip, "camera_dip_cm": None},
                             f"hand Z drop after impact frame {impact} (1P camera space); camera dip N/A: "
                             + skip1p.get("camera_dip", ""), thc))
        else:
            out.append(_wna("one_p_impact", "1P clip without combo-node phases"))
    else:
        out.append(_wna("one_p_impact", "3P clip"))
    order = {m: i for i, m in enumerate(WEIGHT_ORDER)}
    return sorted(out, key=lambda r: order[r["metric"]])


# ----------------------------------------------------------------------------- audit + weight reports (Markdown)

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
