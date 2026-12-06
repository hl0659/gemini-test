"""
Generates 3 seamless 512x512 procedural VFX textures for realistic dark-fantasy torch fire:
  1. T_Ashen_VFX_FireNoise_A.png — Multi-octave domain-warped turbulent billowing fire FBM (seamless)
  2. T_Ashen_VFX_FireNoise_B.png — High-frequency licking/wispy flame tendrils & edge breakup (seamless)
  3. T_Ashen_VFX_CoalEmberMask.png — Dark charred coal crust (85% black) with sharp glowing ember fissures
"""

import os
import numpy as np
from PIL import Image
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

OUT_DIR = os.path.join(_REPO, "ArtSource", "Textures", "VFX")
os.makedirs(OUT_DIR, exist_ok=True)


def tileable_value_noise(size: int, period_x: int, period_y: int, rng: np.random.Generator) -> np.ndarray:
    """Smooth quintic-interpolated 2D periodic value noise on [0, 1]."""
    grid = rng.random((period_y, period_x), dtype=np.float32)
    ys = np.linspace(0.0, period_y, size, endpoint=False, dtype=np.float32)
    xs = np.linspace(0.0, period_x, size, endpoint=False, dtype=np.float32)
    x0 = np.floor(xs).astype(np.int32) % period_x
    y0 = np.floor(ys).astype(np.int32) % period_y
    x1 = (x0 + 1) % period_x
    y1 = (y0 + 1) % period_y
    fx = xs - np.floor(xs)
    fy = ys - np.floor(ys)
    # Quintic smoothstep
    ux = fx * fx * fx * (fx * (fx * 6.0 - 15.0) + 10.0)
    uy = fy * fy * fy * (fy * (fy * 6.0 - 15.0) + 10.0)

    v00 = grid[np.ix_(y0, x0)]
    v10 = grid[np.ix_(y0, x1)]
    v01 = grid[np.ix_(y1, x0)]
    v11 = grid[np.ix_(y1, x1)]
    nx0 = v00 * (1.0 - ux[None, :]) + v10 * ux[None, :]
    nx1 = v01 * (1.0 - ux[None, :]) + v11 * ux[None, :]
    return nx0 * (1.0 - uy[:, None]) + nx1 * uy[:, None]


def fbm_periodic(size: int, octaves: list, seed: int) -> np.ndarray:
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    w_sum = 0.0
    for px, py, weight in octaves:
        acc += tileable_value_noise(size, px, py, rng) * weight
        w_sum += weight
    acc /= max(1e-6, w_sum)
    return acc


def domain_warp(img: np.ndarray, dx: np.ndarray, dy: np.ndarray, amp_px: float) -> np.ndarray:
    h, w = img.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    sx = (xx + (dx - 0.5) * amp_px) % w
    sy = (yy + (dy - 0.5) * amp_px) % h
    x0 = np.floor(sx).astype(np.int32) % w
    y0 = np.floor(sy).astype(np.int32) % h
    x1 = (x0 + 1) % w
    y1 = (y0 + 1) % h
    fx = sx - np.floor(sx)
    fy = sy - np.floor(sy)
    v00 = img[y0, x0]
    v10 = img[y0, x1]
    v01 = img[y1, x0]
    v11 = img[y1, x1]
    return (v00 * (1 - fx) + v10 * fx) * (1 - fy) + (v01 * (1 - fx) + v11 * fx) * fy


def normalize_contrast(arr: np.ndarray, lo_pct=2.0, hi_pct=98.0, gamma=1.0) -> np.ndarray:
    lo = np.percentile(arr, lo_pct)
    hi = np.percentile(arr, hi_pct)
    out = np.clip((arr - lo) / max(1e-6, hi - lo), 0.0, 1.0)
    if gamma != 1.0:
        out = np.power(out, gamma)
    return (out * 255.0).astype(np.uint8)


def main():
    N = 512

    # 1. FireNoise_A: vertically stretched billowing turbulent fire body (domain-warped FBM)
    base_a = fbm_periodic(N, [(6, 4, 1.0), (12, 8, 0.58), (24, 16, 0.34), (48, 32, 0.18)], seed=101)
    warp_x = fbm_periodic(N, [(4, 4, 1.0), (8, 8, 0.5)], seed=202)
    warp_y = fbm_periodic(N, [(4, 4, 1.0), (8, 8, 0.5)], seed=303)
    warped_a = domain_warp(base_a, warp_x, warp_y, amp_px=52.0)
    # Add subtle ridged flame curls
    ridged = 1.0 - np.abs(warped_a * 2.0 - 1.0)
    fire_a = 0.62 * warped_a + 0.38 * (ridged ** 1.35)
    img_a = normalize_contrast(fire_a, 3.0, 97.0, gamma=1.05)
    p_a = os.path.join(OUT_DIR, "T_Ashen_VFX_FireNoise_A.png")
    Image.fromarray(img_a, mode="L").save(p_a)

    # 2. FireNoise_B: sharper high-frequency licking flame tongues & wisps
    base_b = fbm_periodic(N, [(10, 6, 1.0), (20, 12, 0.65), (40, 24, 0.42), (80, 48, 0.22)], seed=404)
    warp_bx = fbm_periodic(N, [(6, 6, 1.0), (12, 12, 0.5)], seed=505)
    warp_by = fbm_periodic(N, [(6, 6, 1.0), (12, 12, 0.5)], seed=606)
    warped_b = domain_warp(base_b, warp_bx, warp_by, amp_px=38.0)
    img_b = normalize_contrast(warped_b, 4.0, 96.0, gamma=1.15)
    p_b = os.path.join(OUT_DIR, "T_Ashen_VFX_FireNoise_B.png")
    Image.fromarray(img_b, mode="L").save(p_b)

    # 3. CoalEmberMask: jagged glowing ember fissures between blackened charred coal chunks!
    # Periodic Voronoi cell border cracks -> 85% black crust, 15% intense hot cracks
    rng = np.random.default_rng(707)
    n_pts = 42
    pts_x = rng.random(n_pts, dtype=np.float32) * N
    pts_y = rng.random(n_pts, dtype=np.float32) * N
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32)
    d1 = np.full((N, N), 1e9, dtype=np.float32)
    d2 = np.full((N, N), 1e9, dtype=np.float32)
    for px, py in zip(pts_x, pts_y):
        dx = np.abs(xx - px)
        dx = np.minimum(dx, N - dx)
        dy = np.abs(yy - py)
        dy = np.minimum(dy, N - dy)
        dist = np.sqrt(dx * dx + dy * dy)
        m1 = dist < d1
        d2 = np.where(m1, d1, np.minimum(d2, dist))
        d1 = np.where(m1, dist, d1)
    edge = d2 - d1  # 0 right on fissure cracks between coal chunks!
    cracks = np.clip(1.0 - edge / 9.5, 0.0, 1.0) ** 2.6
    # Modulate crack intensity with coarse noise so some pockets glow brighter than others
    heat_mod = fbm_periodic(N, [(4, 4, 1.0), (8, 8, 0.5)], seed=808)
    ember_mask = np.clip(cracks * (0.35 + 1.15 * heat_mod), 0.0, 1.0)
    p_c = os.path.join(OUT_DIR, "T_Ashen_VFX_CoalEmberMask.png")
    Image.fromarray((ember_mask * 255.0).astype(np.uint8), mode="L").save(p_c)

    print(f"[VFX_NOISE_PASS] Wrote {p_a}, {p_b}, {p_c}")


if __name__ == "__main__":
    main()
