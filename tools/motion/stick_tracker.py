#!/usr/bin/env python3
"""Ashen Spire — Single-Camera Colored-Tip Stick Tracker (2D HSV -> 3D Sword Axis).

Tracks a bright colored marker (e.g., green balloon or neon tape) on the tip of a physical
sword-prop stick across full-res webcam frames, then lifts the 2D tip pixel to a 3D blade
direction unit vector using GEM-X's 3D `RightHand` joint position, camera intrinsics `K`,
and the measured grip-to-tip length `L` (ray-sphere intersection with temporal + wrist
disambiguation).
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from pathlib import Path

import cv2
import numpy as np


@dataclass
class StickColorSpec:
    """HSV target color for the stick tip marker (OpenCV H in [0..179], S/V in [0..255])."""
    h: int = 62          # Bright green balloon default
    s: int = 165
    v: int = 165
    dh: int = 18         # Hue half-width
    s_min: int = 65
    v_min: int = 55
    min_area_px: int = 24
    max_area_px: int = 12000


def sample_hsv_patch(frame_bgr: np.ndarray, x: int, y: int, radius: int = 6) -> StickColorSpec:
    """Sample median HSV color in a small patch around (x, y) for 1-click marker calibration."""
    h_img, w_img = frame_bgr.shape[:2]
    x0, x1 = max(0, x - radius), min(w_img, x + radius + 1)
    y0, y1 = max(0, y - radius), min(h_img, y + radius + 1)
    patch = frame_bgr[y0:y1, x0:x1]
    hsv = cv2.cvtColor(patch, cv2.COLOR_BGR2HSV).reshape(-1, 3)
    # Circular median-ish mean for Hue (mod 180)
    ang = hsv[:, 0].astype(np.float64) * (2.0 * math.pi / 180.0)
    h_mean = int(round((math.atan2(float(np.sin(ang).mean()), float(np.cos(ang).mean())) % (2.0 * math.pi)) * (180.0 / (2.0 * math.pi)))) % 180
    s_med = int(np.median(hsv[:, 1]))
    v_med = int(np.median(hsv[:, 2]))
    return StickColorSpec(
        h=h_mean,
        s=s_med,
        v=v_med,
        dh=18,
        s_min=max(45, int(s_med * 0.45)),
        v_min=max(40, int(v_med * 0.40)),
    )


def build_hsv_mask(frame_bgr: np.ndarray, spec: StickColorSpec) -> np.ndarray:
    """Threshold BGR frame for the target HSV marker color (handles red hue wrap-around)."""
    hsv = cv2.cvtColor(frame_bgr, cv2.COLOR_BGR2HSV)
    lo_h = spec.h - spec.dh
    hi_h = spec.h + spec.dh
    if lo_h >= 0 and hi_h <= 179:
        mask = cv2.inRange(hsv, (lo_h, spec.s_min, spec.v_min), (hi_h, 255, 255))
    elif lo_h < 0:
        m1 = cv2.inRange(hsv, (0, spec.s_min, spec.v_min), (hi_h, 255, 255))
        m2 = cv2.inRange(hsv, (180 + lo_h, spec.s_min, spec.v_min), (179, 255, 255))
        mask = cv2.bitwise_or(m1, m2)
    else:
        m1 = cv2.inRange(hsv, (lo_h, spec.s_min, spec.v_min), (179, 255, 255))
        m2 = cv2.inRange(hsv, (0, spec.s_min, spec.v_min), (hi_h - 180, 255, 255))
        mask = cv2.bitwise_or(m1, m2)

    kernel = cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (5, 5))
    mask = cv2.morphologyEx(mask, cv2.MORPH_OPEN, kernel)
    mask = cv2.morphologyEx(mask, cv2.MORPH_CLOSE, kernel)
    return mask


def detect_marker_2d(
    frame_bgr: np.ndarray,
    spec: StickColorSpec,
    hand_uv: tuple[float, float] | None = None,
    max_hand_dist_px: float | None = None,
    prev_uv: tuple[float, float] | None = None,
) -> tuple[float, float, float, float]:
    """Find the best stick-tip blob in a frame.

    Returns (u, v, radius_px, confidence in [0..1]). If none found, returns (0, 0, 0, 0).
    """
    mask = build_hsv_mask(frame_bgr, spec)
    contours, _ = cv2.findContours(mask, cv2.RETR_EXTERNAL, cv2.CHAIN_APPROX_SIMPLE)
    if not contours:
        return 0.0, 0.0, 0.0, 0.0

    hsv = cv2.cvtColor(frame_bgr, cv2.COLOR_BGR2HSV)
    best_score = -1e9
    best = (0.0, 0.0, 0.0, 0.0)

    for cnt in contours:
        area = float(cv2.contourArea(cnt))
        if area < spec.min_area_px or area > spec.max_area_px:
            continue
        M = cv2.moments(cnt)
        if M["m00"] < 1e-5:
            continue
        u = float(M["m10"] / M["m00"])
        v = float(M["m01"] / M["m00"])
        rad = math.sqrt(area / math.pi)

        if hand_uv is not None and max_hand_dist_px is not None:
            d_hand = math.hypot(u - hand_uv[0], v - hand_uv[1])
            if d_hand > max_hand_dist_px:
                continue

        # Score: prefer rich saturation + hue match + reasonable compactness + continuity with prev frame
        x, y, bw, bh = cv2.boundingRect(cnt)
        roi_h = hsv[y:y + bh, x:x + bw, 0]
        roi_s = hsv[y:y + bh, x:x + bw, 1]
        roi_m = mask[y:y + bh, x:x + bw] > 0
        if not np.any(roi_m):
            continue
        sat_score = float(roi_s[roi_m].mean()) / 255.0
        dh_err = np.abs(roi_h[roi_m].astype(np.float32) - float(spec.h))
        dh_err = np.minimum(dh_err, 180.0 - dh_err)
        hue_score = max(0.0, 1.0 - float(dh_err.mean()) / max(1.0, float(spec.dh)))

        perim = max(1.0, float(cv2.arcLength(cnt, True)))
        circ = min(1.0, (4.0 * math.pi * area) / (perim * perim))
        size_score = min(1.0, area / 450.0)

        cont_bonus = 0.0
        if prev_uv is not None:
            d_prev = math.hypot(u - prev_uv[0], v - prev_uv[1])
            cont_bonus = max(0.0, 0.45 * (1.0 - d_prev / 220.0))

        score = 0.40 * hue_score + 0.30 * sat_score + 0.15 * circ + 0.15 * size_score + cont_bonus
        if score > best_score:
            best_score = score
            conf = float(min(1.0, max(0.25, 0.55 * hue_score + 0.45 * sat_score)))
            best = (u, v, rad, conf)

    return best


def lift_stick_ray_to_3d(
    uv: tuple[float, float],
    K: np.ndarray,
    hand_cam: np.ndarray,
    stick_len_m: float,
    prior_dir_cam: np.ndarray,
    prev_dir_cam: np.ndarray | None = None,
) -> np.ndarray:
    """Intersect 2D camera ray through (u, v) with sphere(hand_cam, stick_len_m) -> unit blade dir."""
    fx, fy, cx, cy = float(K[0, 0]), float(K[1, 1]), float(K[0, 2]), float(K[1, 2])
    r = np.array([(uv[0] - cx) / max(1.0, fx), (uv[1] - cy) / max(1.0, fy), 1.0], dtype=np.float64)
    r /= np.linalg.norm(r)

    H = hand_cam.astype(np.float64)
    b = float(np.dot(r, H))
    h2 = float(np.dot(H, H))
    d_perp2 = max(0.0, h2 - b * b)
    L = max(0.20, float(stick_len_m))

    if d_perp2 >= L * L:
        # Closest point on ray to hand (ray slightly outside sphere due to monocular depth scale)
        p = max(0.2, b) * r
        v = p - H
        n = np.linalg.norm(v)
        return (v / n) if n > 1e-6 else prior_dir_cam.copy()

    disc = math.sqrt(L * L - d_perp2)
    cands = []
    for s in (b - disc, b + disc):
        if s > 0.15:
            v = (s * r) - H
            n = np.linalg.norm(v)
            if n > 1e-6:
                cands.append(v / n)
    if not cands:
        return prior_dir_cam.copy()
    if len(cands) == 1:
        return cands[0]

    # Disambiguate near vs far sphere intersection using temporal continuity + GEM-X wrist prior
    best_v = cands[0]
    best_s = -1e9
    for v in cands:
        s = 0.40 * float(np.dot(v, prior_dir_cam))
        if prev_dir_cam is not None:
            s += 0.60 * float(np.dot(v, prev_dir_cam))
        if s > best_s:
            best_s = s
            best_v = v
    return best_v


def track_stick_video(
    video_path: Path,
    spec: StickColorSpec,
    stick_len_m: float,
    K_seq: np.ndarray,
    hand_mats_incam: np.ndarray,
    hand_mats_global: np.ndarray,
    index1_pos_incam: np.ndarray,
    pinky1_pos_incam: np.ndarray,
    c_soma_to_ashen: np.ndarray,
) -> dict[str, np.ndarray]:
    """Track colored stick tip across a video and lift to Ashen-world 3D blade directions.

    Args:
      K_seq:             (T, 3, 3) camera intrinsics from GEM-X conditions.K_fullimg
      hand_mats_incam:   (T, 4, 4) SOMA RightHand world transforms in camera coordinates
      hand_mats_global:  (T, 4, 4) SOMA RightHand world transforms in global SOMA coordinates
      index1_pos_incam:  (T, 3)    SOMA RightHandIndex1 camera-space position (for rough blade-up prior)
      pinky1_pos_incam:  (T, 3)    SOMA RightHandPinky1 camera-space position
      c_soma_to_ashen:   (4, 4)    SOMA -> Ashen basis transform

    Returns dict with:
      stick_uv:         (T, 2) float32 pixel positions
      stick_conf:       (T,)   float32 confidence [0..1]
      stick_dir_ashen:  (T, 3) float32 unit 3D blade-up vectors in Ashen coords
      stick_dir_cam:    (T, 3) float32 unit 3D blade-up vectors in camera coords
    """
    T = hand_mats_incam.shape[0]
    uvs = np.zeros((T, 2), dtype=np.float32)
    confs = np.zeros((T,), dtype=np.float32)
    dirs_cam = np.zeros((T, 3), dtype=np.float64)
    dirs_ashen = np.zeros((T, 3), dtype=np.float64)
    C3 = c_soma_to_ashen[:3, :3].astype(np.float64)

    cap = cv2.VideoCapture(str(video_path))
    prev_uv = None
    prev_dir_cam = None

    for t in range(T):
        ok, frame = cap.read()
        if not ok:
            break
        Kt = K_seq[min(t, len(K_seq) - 1)]
        H_cam = hand_mats_incam[t, :3, 3].astype(np.float64)
        hz = max(0.25, float(H_cam[2]))
        hand_u = float(Kt[0, 0] * H_cam[0] / hz + Kt[0, 2])
        hand_v = float(Kt[1, 1] * H_cam[1] / hz + Kt[1, 2])

        # Rough blade-up prior from GEM-X hand: in a hammer/sword grip, blade points from pinky toward index/thumb!
        prior = (index1_pos_incam[t] - pinky1_pos_incam[t]).astype(np.float64)
        pn = np.linalg.norm(prior)
        prior = (prior / pn) if pn > 1e-5 else np.array([0.0, -1.0, 0.0], dtype=np.float64)

        max_px = 1.38 * max(0.30, stick_len_m) * float(Kt[0, 0]) / hz
        u, v, _rad, conf = detect_marker_2d(
            frame, spec,
            hand_uv=(hand_u, hand_v),
            max_hand_dist_px=max_px,
            prev_uv=prev_uv,
        )
        if conf > 0.0:
            uvs[t] = (u, v)
            confs[t] = conf
            prev_uv = (u, v)
            d_cam = lift_stick_ray_to_3d((u, v), Kt, H_cam, stick_len_m, prior, prev_dir_cam)
            prev_dir_cam = d_cam
            dirs_cam[t] = d_cam
        else:
            dirs_cam[t] = prev_dir_cam if prev_dir_cam is not None else prior

        # Map camera-space blade direction -> SOMA global -> Ashen coords via RightHand's rigid cam->global rotation
        R_cam_to_glob = hand_mats_global[t, :3, :3].astype(np.float64) @ hand_mats_incam[t, :3, :3].astype(np.float64).T
        d_ashen = C3 @ (R_cam_to_glob @ dirs_cam[t])
        dn = np.linalg.norm(d_ashen)
        dirs_ashen[t] = (d_ashen / dn) if dn > 1e-6 else np.array([0.0, 0.0, 1.0])

    cap.release()

    # Fill brief 1-4 frame occlusion/motion-blur gaps cleanly via linear interpolation + normalize
    valid = np.where(confs > 0.0)[0]
    if len(valid) >= 2:
        for i in range(len(valid) - 1):
            a, b = int(valid[i]), int(valid[i + 1])
            if 1 < (b - a) <= 8:
                for k in range(a + 1, b):
                    alpha = (k - a) / float(b - a)
                    v_interp = (1.0 - alpha) * dirs_ashen[a] + alpha * dirs_ashen[b]
                    vn = np.linalg.norm(v_interp)
                    if vn > 1e-5:
                        dirs_ashen[k] = v_interp / vn
                        confs[k] = 0.5 * min(confs[a], confs[b])
                        uvs[k] = (1.0 - alpha) * uvs[a] + alpha * uvs[b]

    # Very light Gaussian temporal filter (sigma=0.6) to remove 1-pixel jitter without dulling whip snaps
    if T >= 5 and len(valid) >= 3:
        k_w = np.array([0.15, 0.70, 0.15], dtype=np.float64)
        padded = np.pad(dirs_ashen, [(1, 1), (0, 0)], mode="edge")
        sm = k_w[0] * padded[:-2] + k_w[1] * padded[1:-1] + k_w[2] * padded[2:]
        sm /= np.maximum(np.linalg.norm(sm, axis=-1, keepdims=True), 1e-8)
        dirs_ashen = sm

    return {
        "stick_uv": uvs,
        "stick_conf": confs,
        "stick_dir_ashen": dirs_ashen.astype(np.float32),
        "stick_dir_cam": dirs_cam.astype(np.float32),
    }
