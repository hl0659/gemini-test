"""
Ashen Spire — Multi-Scale Pyramidal Optical Flow (Motion Vector) Baker for Flipbooks
====================================================================================
Computes dense per-pixel 2D motion vectors (u, v) between consecutive frames f[i] -> f[i+1]
(wrapping cleanly from f[63] -> f[0] for seamless loops) using a 3-level coarse-to-fine
Gaussian pyramid + iterative Horn-Schunck regularization in pure NumPy + SciPy.

Output:
  - ArtSource/Textures/VFX/T_Ashen_VFX_TorchFire_MotionVec_8x8.png (2048x2048 linear RGBA)
      R = 0.5 + clamp(du / MAX_FLOW_PX, -1, 1) * 0.5   (horizontal flow, +X right)
      G = 0.5 + clamp(dv / MAX_FLOW_PX, -1, 1) * 0.5   (vertical flow, +Y down in image UV)
      B = 0.5
      A = 1.0
  - Saved/QA/TorchFire_OptFlow_strip.png (4-frame diagnostic visualization)
"""

import glob
import os
import numpy as np
from PIL import Image
from scipy import ndimage
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO = _REPO
IN_DIR = os.path.join(REPO, "Saved", "Scratch", "FireLoopFrames")
OUT_MV = os.path.join(REPO, "ArtSource", "Textures", "VFX", "T_Ashen_VFX_TorchFire_MotionVec_8x8.png")
OUT_QA = os.path.join(REPO, "Saved", "QA", "TorchFire_OptFlow_strip.png")

TILE = 256
GRID = 8
MAX_FLOW_PX = 16.0  # In 256px tile space -> +/- 0.0625 UV per frame (plenty for 24fps torch fire!)


def warp_image(img: np.ndarray, u: np.ndarray, v: np.ndarray) -> np.ndarray:
    h, w = img.shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    coords = np.array([yy + v, xx + u])
    return ndimage.map_coordinates(img, coords, order=1, mode="nearest")


def pyramidal_horn_schunck(i0: np.ndarray, i1: np.ndarray, levels=3, alpha=0.06, iters=28):
    """Coarse-to-fine dense optical flow from i0 -> i1 in pixel units."""
    # Build Gaussian pyramids (fine -> coarse)
    p0 = [ndimage.gaussian_filter(i0, sigma=1.0)]
    p1 = [ndimage.gaussian_filter(i1, sigma=1.0)]
    for _ in range(levels - 1):
        p0.append(ndimage.zoom(ndimage.gaussian_filter(p0[-1], sigma=1.2), 0.5, order=1))
        p1.append(ndimage.zoom(ndimage.gaussian_filter(p1[-1], sigma=1.2), 0.5, order=1))

    u = np.zeros_like(p0[-1], dtype=np.float32)
    v = np.zeros_like(p0[-1], dtype=np.float32)

    avg_k = np.array([[1 / 12, 1 / 6, 1 / 12],
                      [1 / 6,  0.0,   1 / 6],
                      [1 / 12, 1 / 6, 1 / 12]], dtype=np.float32)

    for lvl in reversed(range(levels)):
        a0 = p0[lvl]
        a1 = p1[lvl]
        if lvl < levels - 1:
            scale_y = a0.shape[0] / float(u.shape[0])
            scale_x = a0.shape[1] / float(u.shape[1])
            u = ndimage.zoom(u, (scale_y, scale_x), order=1) * scale_x
            v = ndimage.zoom(v, (scale_y, scale_x), order=1) * scale_y

        # Warp a1 back towards a0 using current flow estimate, solve residual du, dv
        w1 = warp_image(a1, u, v)
        ix = 0.5 * (ndimage.sobel(a0, axis=1) + ndimage.sobel(w1, axis=1)) / 8.0
        iy = 0.5 * (ndimage.sobel(a0, axis=0) + ndimage.sobel(w1, axis=0)) / 8.0
        it = w1 - a0

        du = np.zeros_like(a0, dtype=np.float32)
        dv = np.zeros_like(a0, dtype=np.float32)
        denom = alpha * alpha + ix * ix + iy * iy

        for _ in range(iters):
            du_avg = ndimage.convolve(du, avg_k, mode="nearest")
            dv_avg = ndimage.convolve(dv, avg_k, mode="nearest")
            num = ix * du_avg + iy * dv_avg + it
            du = du_avg - ix * (num / denom)
            dv = dv_avg - iy * (num / denom)

        u = np.clip(u + du, -MAX_FLOW_PX, MAX_FLOW_PX)
        v = np.clip(v + dv, -MAX_FLOW_PX, MAX_FLOW_PX)

    # Gentle final spatial smoothing so optical-flow warping never introduces pixel tears
    u = ndimage.gaussian_filter(u, sigma=2.2)
    v = ndimage.gaussian_filter(v, sigma=2.2)
    return u, v


def main():
    files = sorted(glob.glob(os.path.join(IN_DIR, "loop_*.png")))
    if len(files) != 64:
        raise RuntimeError(f"Expected 64 loop frames in {IN_DIR}, found {len(files)}")

    lums = []
    masks = []
    for fp in files:
        arr = np.asarray(Image.open(fp).convert("RGBA"), dtype=np.float32) / 255.0
        # Weighted luminance emphasizing bright fiery eddies + alpha silhouette
        lum = 0.45 * arr[:, :, 0] + 0.35 * arr[:, :, 1] + 0.20 * arr[:, :, 3]
        lums.append(lum)
        masks.append(np.clip(arr[:, :, 3] * 2.5, 0.0, 1.0))

    atlas = np.zeros((TILE * GRID, TILE * GRID, 4), dtype=np.uint8)
    atlas[:, :, 0] = 128
    atlas[:, :, 1] = 128
    atlas[:, :, 2] = 128
    atlas[:, :, 3] = 255

    qa_strip = np.zeros((TILE, TILE * 4, 3), dtype=np.uint8)
    qa_frames = {0: 0, 16: 1, 32: 2, 48: 3}

    max_mag = 0.0
    for i in range(64):
        j = (i + 1) % 64
        u, v = pyramidal_horn_schunck(lums[i], lums[j], levels=3, alpha=0.055, iters=28)
        # Mask out empty background so zero-alpha regions stay cleanly neutral (0.5, 0.5)
        w_mask = ndimage.gaussian_filter(np.maximum(masks[i], masks[j]), sigma=4.0)
        u *= w_mask
        v *= w_mask

        mag = float(np.sqrt(u * u + v * v).max())
        max_mag = max(max_mag, mag)

        r_ch = np.clip(0.5 + (u / MAX_FLOW_PX) * 0.5, 0.0, 1.0)
        g_ch = np.clip(0.5 + (v / MAX_FLOW_PX) * 0.5, 0.0, 1.0)

        row, col = i // GRID, i % GRID
        tile_rgb = np.stack([
            np.round(r_ch * 255.0).astype(np.uint8),
            np.round(g_ch * 255.0).astype(np.uint8),
            np.full((TILE, TILE), 128, dtype=np.uint8),
        ], axis=2)
        atlas[row * TILE:(row + 1) * TILE, col * TILE:(col + 1) * TILE, :3] = tile_rgb

        if i in qa_frames:
            si = qa_frames[i]
            qa_strip[:, si * TILE:(si + 1) * TILE, :] = tile_rgb

    Image.fromarray(atlas, mode="RGBA").save(OUT_MV)
    Image.fromarray(qa_strip, mode="RGB").save(OUT_QA)
    print(f"[OPTFLOW] Saved 2K 8x8 motion-vector sheet: {OUT_MV} (max_flow={max_mag:.2f}px / {MAX_FLOW_PX:.1f}px)")
    print(f"[OPTFLOW] Saved QA strip: {OUT_QA}")
    print("OPTFLOW_BAKE_PASS")


if __name__ == "__main__":
    main()
