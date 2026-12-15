"""Locomotion clip measurement (pure Python + numpy, no UE): what a creature's feet carry, and when they plant.

Input: one clip dump from tools/ue5_sample_anim_clips.py (component-space `pos` [frames][bones][xyz] in cm, `bones`,
`fps`, `loop`). Used by tools/measure_locomotion.py to write/check Config/Animation/<Id>_Locomotion.json.

Definitions (one place; anim_slop_metrics' weight metrics should import these later instead of foot_backward_speed):
- Planted band: a limb is planted on frames where its Z is within `band_cm` of its own lowest Z in the clip
  (band = Config/QA/anim_slop_thresholds.json planted_foot_slide.planted_height_cm).
- Planted speed (cm/s): median horizontal speed of the limb relative to the root bone over its planted frames
  (central differences). In an in-place clip a planted foot moves backward at the travel speed, so this is the
  capsule speed at which the foot does not slide. Clip speed = mean over the limbs.
- Foot-down times (s): first frame of each planted run (frame i planted, frame i-1 not; cyclic). For looping clips
  the last frame duplicates frame 0 and is excluded.
"""
from __future__ import annotations

from typing import Dict, List, Sequence

# numpy is imported inside the measuring functions: UE's embedded Python (tools/ue5_sample_anim_clips.py imports
# sampler_clips from here) has no numpy.


class MeasureError(ValueError):
    pass


def central_velocity(p, fps: float):
    """Same convention as tools/anim_slop_metrics.py: central differences, one-sided at the ends."""
    import numpy as np
    v = np.zeros_like(p, dtype=np.float64)
    if len(p) >= 3:
        v[1:-1] = (p[2:] - p[:-2]) * (fps / 2.0)
    if len(p) >= 2:
        v[0] = (p[1] - p[0]) * fps
        v[-1] = (p[-1] - p[-2]) * fps
    return v


def _tracks(doc: dict, limb: str, root: str):
    import numpy as np
    bones = list(doc.get("bones", []))
    for b in (limb, root):
        if b not in bones:
            raise MeasureError(f"{doc.get('name', '?')}: bone '{b}' not in dump")
    pos = np.asarray(doc["pos"], dtype=np.float64)
    if pos.ndim != 3 or pos.shape[1] != len(bones) or pos.shape[2] != 3 or len(pos) < 3:
        raise MeasureError(f"{doc.get('name', '?')}: pos must be [frames>=3][{len(bones)}][3], got {pos.shape}")
    if not np.isfinite(pos).all():
        raise MeasureError(f"{doc.get('name', '?')}: non-finite positions")
    i, r = bones.index(limb), bones.index(root)
    return pos[:, i, 2], pos[:, i, :2] - pos[:, r, :2]


def planted_mask(z, band_cm: float):
    return z <= float(z.min()) + band_cm


def planted_speed(doc: dict, limb: str, band_cm: float, root: str = "root") -> float:
    import numpy as np
    z, xy = _tracks(doc, limb, root)
    sp = np.linalg.norm(central_velocity(xy, float(doc["fps"])), axis=1)
    return float(np.median(sp[planted_mask(z, band_cm)]))


def foot_down_times(doc: dict, limb: str, band_cm: float, root: str = "root") -> List[float]:
    z, _ = _tracks(doc, limb, root)
    n = len(z) - 1 if doc.get("loop") else len(z)
    st = planted_mask(z[:n], band_cm)
    fps = float(doc["fps"])
    out = [round(i / fps, 4) for i in range(n) if st[i] and not st[i - 1]]
    if not out:
        raise MeasureError(f"{doc.get('name', '?')}: {limb} never plants (no entry into the {band_cm:g} cm band)")
    return out


def measure_clip(doc: dict, limbs: Sequence[str], band_cm: float, root: str = "root") -> Dict[str, object]:
    """{'speed_cm_s': mean planted speed over limbs (1 dp), 'foot_down_s': {limb: [times]}}."""
    if not limbs:
        raise MeasureError("no limbs")
    import numpy as np
    speeds = [planted_speed(doc, l, band_cm, root) for l in limbs]
    return {"speed_cm_s": round(float(np.mean(speeds)), 1),
            "foot_down_s": {l: foot_down_times(doc, l, band_cm, root) for l in limbs}}


def sampler_clips(loco: dict) -> List[dict]:
    """Clip list for tools/ue5_sample_anim_clips.py from a <Id>_Locomotion.json (single source of the clip set):
    every clip under `clips`, looping; kind 'idle' at speed 0, else 'walk'."""
    base, clips = loco.get("clip_dir"), loco.get("clips")
    if not base or not isinstance(clips, dict) or not clips:
        raise MeasureError("locomotion data needs clip_dir and a non-empty clips object")
    return [{"path": f"{base}/{n}", "kind": "idle" if not c.get("speed_cm_s") else "walk", "loop": True}
            for n, c in clips.items()]
