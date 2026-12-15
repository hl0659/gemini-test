"""Shared deterministic procedural-noise helpers (numpy + PIL) for the $0 texture generators.

One home for the value noise / fBm / smoothstep / PNG writer that the VFX texture generators use
(tools/pipeline/gen_wave1_vfx_textures.py, tools/pipeline/gen_fire_noise_textures.py). Pure numpy: no `unreal` import,
so it runs under the system python. Outputs are bit-exact with the code it replaced (Kael S2, fix/fireball-look).
"""
from __future__ import annotations

from pathlib import Path

import numpy as np
from PIL import Image


def smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / max(1e-6, (edge1 - edge0)), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def value_noise_2d(h: int, w: int, freq_y: int, freq_x: int, rng: np.random.Generator, quintic: bool = False) -> np.ndarray:
    """Periodic 2D value noise on [0, 1] over a (freq_y x freq_x) random lattice, tiling at the image edges.

    quintic=False: cubic fade with float64 cell fractions (Wave 1 VFX textures).
    quintic=True:  quintic fade with float32 cell fractions (fire noise textures).
    """
    grid = rng.random((freq_y, freq_x), dtype=np.float32)
    ys = np.linspace(0.0, freq_y, h, endpoint=False, dtype=np.float32)
    xs = np.linspace(0.0, freq_x, w, endpoint=False, dtype=np.float32)
    yi = np.floor(ys).astype(np.int32)
    xi = np.floor(xs).astype(np.int32)
    if quintic:
        yf = ys - np.floor(ys)
        xf = xs - np.floor(xs)
        sy = yf * yf * yf * (yf * (yf * 6.0 - 15.0) + 10.0)
        sx = xf * xf * xf * (xf * (xf * 6.0 - 15.0) + 10.0)
    else:
        yf = ys - yi
        xf = xs - xi
        sy = yf * yf * (3.0 - 2.0 * yf)
        sx = xf * xf * (3.0 - 2.0 * xf)
    y0 = yi % freq_y
    y1 = (yi + 1) % freq_y
    x0 = xi % freq_x
    x1 = (xi + 1) % freq_x

    v00 = grid[y0[:, None], x0[None, :]]
    v10 = grid[y0[:, None], x1[None, :]]
    v01 = grid[y1[:, None], x0[None, :]]
    v11 = grid[y1[:, None], x1[None, :]]
    top = v00 * (1.0 - sx[None, :]) + v10 * sx[None, :]
    bot = v01 * (1.0 - sx[None, :]) + v11 * sx[None, :]
    return top * (1.0 - sy[:, None]) + bot * sy[:, None]


def fbm(h: int, w: int, base_freq: int, octaves: int, rng: np.random.Generator, persistence: float = 0.52) -> np.ndarray:
    """Square-lattice fBm: octave k has frequency base_freq * 2^k and weight persistence^k, normalised to [0, 1]."""
    acc = np.zeros((h, w), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    freq = base_freq
    for _ in range(octaves):
        acc += amp * value_noise_2d(h, w, freq, freq, rng)
        norm += amp
        amp *= persistence
        freq *= 2
    return acc / max(1e-6, norm)


def fbm_weighted(size: int, octaves: list, seed: int) -> np.ndarray:
    """Quintic fBm over explicit (period_x, period_y, weight) octaves from a fresh rng(seed)."""
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    w_sum = 0.0
    for px, py, weight in octaves:
        acc += value_noise_2d(size, size, py, px, rng, quintic=True) * weight
        w_sum += weight
    acc /= max(1e-6, w_sum)
    return acc


def save_png(arr_01: np.ndarray, path: Path) -> None:
    """Writes an (h, w, 3|4) float [0, 1] array as an 8-bit RGB/RGBA PNG."""
    arr = np.clip(arr_01 * 255.0 + 0.5, 0.0, 255.0).astype(np.uint8)
    mode = "RGBA" if arr.shape[2] == 4 else "RGB"
    Image.fromarray(arr, mode=mode).save(path, compress_level=6)
