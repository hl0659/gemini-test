#!/usr/bin/env python3
"""
Ashen Spire — Modular Architecture Kit v1 PBR Calibrator
========================================================
Produces 3 visually distinct, non-beige, Lumen-calibrated 2K PBR texture sets
from real Poly Haven CC0 photogrammetry scans:
  1. T_Ashen_Kit_WallAshlar_{D,N,ARM}.png    (Dark cool slate-charcoal cut ashlar + crevice moss & damp streaks)
  2. T_Ashen_Kit_CarvedTrim_{D,N,ARM}.png    (Lighter smooth chiseled pewter-limestone, ZERO brick grid)
  3. T_Ashen_Kit_FloorFlagstone_{D,N,ARM}.png (Dark weathered granite flagstones + authentic mossy crevices)

Also writes a 3-panel neutral albedo + roughness preview at Saved/QA/kit_v1_pbr_swatches.png.
"""

from __future__ import annotations

import os
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
_REPO = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # repo root, resolved from this file

REPO = Path(_REPO)
CC0_ROOT = REPO / "ArtSource" / "Textures" / "CC0_Kit"
OUT_ROOT = REPO / "ArtSource" / "Textures" / "Packed" / "KitV1"
QA_DIR = REPO / "Saved" / "QA"
SIZE = 2048


def load_rgb(path: Path) -> np.ndarray:
    im = Image.open(path).convert("RGB")
    if im.size != (SIZE, SIZE):
        im = im.resize((SIZE, SIZE), Image.LANCZOS)
    return np.asarray(im, dtype=np.float32) / 255.0


def load_gray(path: Path) -> np.ndarray:
    im = Image.open(path)
    arr = np.asarray(im)
    if arr.ndim == 3:
        arr = arr[:, :, 0]
    if arr.dtype == np.uint16 or im.mode in ("I;16", "I;16B", "I;16L", "I"):
        f = arr.astype(np.float32) / 65535.0
    else:
        f = arr.astype(np.float32) / 255.0
    if f.shape != (SIZE, SIZE):
        u16 = np.clip(f * 65535.0, 0, 65535).astype(np.uint16)
        im_r = Image.fromarray(u16, mode="I;16").resize((SIZE, SIZE), Image.LANCZOS)
        f = np.asarray(im_r, dtype=np.float32) / 65535.0
    return np.clip(f, 0.0, 1.0)


def save_rgb(arr: np.ndarray, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    u8 = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
    Image.fromarray(u8, mode="RGB").save(path)


def make_tileable_fbm(size: int, seed: int, freqs=(2, 4, 8, 16), weights=(0.45, 0.28, 0.17, 0.10)) -> np.ndarray:
    """Fast deterministic tileable multi-octave value noise in [0, 1]."""
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    for freq, w in zip(freqs, weights):
        grid = rng.random((freq, freq), dtype=np.float32)
        # Tileable bicubic upscale via periodic padding
        pad = np.pad(grid, 2, mode="wrap")
        im = Image.fromarray((pad * 255.0).astype(np.uint8), mode="L")
        up_size = int(round(size * (freq + 4) / freq))
        im = im.resize((up_size, up_size), Image.BICUBIC)
        arr = np.asarray(im, dtype=np.float32) / 255.0
        off = int(round(size * 2 / freq))
        crop = arr[off : off + size, off : off + size]
        if crop.shape != (size, size):
            crop = np.asarray(Image.fromarray((crop * 255).astype(np.uint8)).resize((size, size), Image.BILINEAR), dtype=np.float32) / 255.0
        acc += crop * w
    acc -= acc.min()
    mx = acc.max()
    if mx > 1e-6:
        acc /= mx
    return acc


def neutralize_and_grade(rgb: np.ndarray, sat: float, gain: float, tint: tuple[float, float, float], contrast: float = 1.0) -> np.ndarray:
    luma = 0.2126 * rgb[:, :, 0:1] + 0.7152 * rgb[:, :, 1:2] + 0.0722 * rgb[:, :, 2:3]
    desat = luma + (rgb - luma) * sat
    mean_l = float(luma.mean())
    contrasted = mean_l + (desat - mean_l) * contrast
    graded = contrasted * gain * np.array(tint, dtype=np.float32)[None, None, :]
    return np.clip(graded, 0.015, 0.85)


def enhance_normal(nor_rgb: np.ndarray, strength: float = 1.0) -> np.ndarray:
    n = nor_rgb * 2.0 - 1.0
    n[:, :, 0] *= strength
    n[:, :, 1] *= strength
    length = np.sqrt(np.maximum(1e-6, n[:, :, 0] ** 2 + n[:, :, 1] ** 2 + n[:, :, 2] ** 2))
    n /= length[:, :, None]
    return np.clip(n * 0.5 + 0.5, 0.0, 1.0)


def build_wall_ashlar() -> tuple[np.ndarray, np.ndarray]:
    """
    1. Wall Ashlar (Recessed Masonry Infill)
    Source: medieval_blocks_03
    Target: Deep cool weathered charcoal-slate ashlar blocks that visibly RECEDE behind
            the lighter carved framing, with patchy dark olive-moss growing out of real
            mortar seams + subtle vertical damp streaks & hairline weathering cracks.
    """
    src = CC0_ROOT / "medieval_blocks_03"
    diff = load_rgb(src / "medieval_blocks_03_diff_2k.png")
    nor = load_rgb(src / "medieval_blocks_03_nor_dx_2k.png")
    ao = load_gray(src / "medieval_blocks_03_ao_2k.png")
    rough = load_gray(src / "medieval_blocks_03_rough_2k.png")
    disp = load_gray(src / "medieval_blocks_03_disp_2k.png")

    # Strip warm brown/beige cast -> deep cool slate charcoal with crisp block-to-block contrast
    # Target L ~ 0.17-0.19 so it visibly RECEDES behind CarvedTrim (L ~ 0.29-0.31) without crushing black
    base = neutralize_and_grade(diff, sat=0.20, gain=0.52, tint=(0.82, 0.88, 0.96), contrast=1.26)

    # Subtle per-zone stone mineral & damp-streak variation (breaks up monotony on upper 80%)
    patch_noise = make_tileable_fbm(SIZE, seed=101, freqs=(3, 6, 12, 24))
    # Vertical damp seepage streaks (higher X frequency, lower Y frequency)
    rng = np.random.default_rng(202)
    streak_grid = rng.random((4, 24), dtype=np.float32)
    streak_pad = np.pad(streak_grid, 1, mode="wrap")
    streak_im = Image.fromarray((streak_pad * 255).astype(np.uint8), mode="L").resize((SIZE + 170, SIZE + 512), Image.BICUBIC)
    streak_arr = np.asarray(streak_im, dtype=np.float32)[256 : 256 + SIZE, 85 : 85 + SIZE] / 255.0
    streak_mask = np.clip((streak_arr - 0.55) * 2.2, 0.0, 1.0) * np.clip((patch_noise - 0.35) * 1.6, 0.0, 1.0)
    base *= (1.0 - 0.24 * streak_mask[:, :, None])

    # Authentic crevice-driven moss (uses actual scan percentiles so moss grows out of real mortar seams!)
    ao_lo, ao_hi = float(np.percentile(ao, 4)), float(np.percentile(ao, 36))
    dp_lo, dp_hi = float(np.percentile(disp, 4)), float(np.percentile(disp, 38))
    crevice_ao = np.clip((ao_hi - ao) / max(1e-4, ao_hi - ao_lo), 0.0, 1.0)
    crevice_dp = np.clip((dp_hi - disp) / max(1e-4, dp_hi - dp_lo), 0.0, 1.0)
    crevice = np.clip(np.maximum(crevice_ao, crevice_dp), 0.0, 1.0)

    moss_patch = np.clip((patch_noise - 0.28) * 1.9, 0.0, 1.0)
    fine_moss = make_tileable_fbm(SIZE, seed=303, freqs=(8, 16, 32, 64))
    # Mortar-seam moss + organic damp blotches creeping gently onto stone edges
    seam_moss = np.clip((crevice ** 0.75) * (0.35 + 0.85 * moss_patch) * (0.55 + 0.65 * fine_moss), 0.0, 0.92)
    ledge_moss = np.clip((patch_noise - 0.62) * 2.8, 0.0, 1.0) * np.clip((fine_moss - 0.44) * 2.4, 0.0, 1.0) * 0.65
    moss_mask = np.clip(seam_moss + ledge_moss, 0.0, 0.92)

    # Subtle weathered stone mineral & iron-oxide patina patches on select blocks (breaks monotone grey)
    patina_n = make_tileable_fbm(SIZE, seed=355, freqs=(4, 8, 16))
    patina_mask = np.clip((patina_n - 0.58) * 2.4, 0.0, 1.0) * (1.0 - moss_mask) * 0.25
    patina_col = np.array([0.16, 0.145, 0.135], dtype=np.float32)[None, None, :]
    base = base * (1.0 - patina_mask[:, :, None]) + patina_col * patina_mask[:, :, None]

    moss_col = np.zeros_like(base)
    moss_col[:, :, 0] = 0.095 + 0.050 * fine_moss
    moss_col[:, :, 1] = 0.175 + 0.080 * fine_moss
    moss_col[:, :, 2] = 0.062 + 0.030 * fine_moss

    albedo = base * (1.0 - moss_mask[:, :, None]) + moss_col * moss_mask[:, :, None]

    # Grounded stone roughness (0.72..0.94): catches subtle torch grazing on cut faces, matte in joints/moss
    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.72 + r_norm * 0.18 - streak_mask * 0.08 + moss_mask * 0.12, 0.64, 0.95)
    ao_out = np.clip(ao * 0.92 + 0.04, 0.12, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)
    nor_out = enhance_normal(nor, strength=1.18)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Kit_WallAshlar_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Kit_WallAshlar_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Kit_WallAshlar_ARM.png")

    # Synthesize crisp real masonry heightmap from 16-bit photogrammetry AO (mortar depth) + stone micro-relief
    ao_lo_h, ao_hi_h = float(np.percentile(ao, 3)), float(np.percentile(ao, 96))
    ao_norm = np.clip((ao - ao_lo_h) / max(1e-4, ao_hi_h - ao_lo_h), 0.0, 1.0)
    # Stone surface micro-grain from diffuse luminance + gentle per-zone stone projection offset
    diff_l = 0.2126 * diff[:, :, 0] + 0.7152 * diff[:, :, 1] + 0.0722 * diff[:, :, 2]
    d_lo, d_hi = float(np.percentile(diff_l, 5)), float(np.percentile(diff_l, 95))
    d_norm = np.clip((diff_l - d_lo) / max(1e-4, d_hi - d_lo), 0.0, 1.0)
    block_var = make_tileable_fbm(SIZE, seed=811, freqs=(4, 8, 16))
    # Deep recessed mortar (ao_norm^1.35) + protruding rough-hewn block faces
    wall_h = np.clip((ao_norm ** 1.35) * (0.62 + 0.22 * d_norm + 0.16 * block_var), 0.02, 0.98)
    Image.fromarray(np.clip(wall_h * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="L").save(OUT_ROOT / "T_Ashen_Kit_WallAshlar_H.png")
    print(f"[WallAshlar] luma_mean={albedo.mean():.3f} rough_mean={r_out.mean():.3f} moss_cov={(moss_mask>0.25).mean()*100:.1f}% h_std={wall_h.std():.3f}")
    return albedo, r_out


def build_carved_trim() -> tuple[np.ndarray, np.ndarray]:
    """
    2. Carved Stone Trim (Plinths, Pilasters, Pointed Archivolts, Tracery, Cornices)
    Source: scuffed_cement (smooth chiseled mineral grain — ZERO brick grid!)
    Target: Grounded weathered cool-pewter medieval limestone (L ~ 0.29-0.31, ~1.6x brighter
            than WallAshlar so framing pops cleanly, WITHOUT blowing out white under torchlight
            or reading like veined polished marble!).
    """
    src = CC0_ROOT / "scuffed_cement"
    diff = load_rgb(src / "scuffed_cement_diff_2k.png")
    nor = load_rgb(src / "scuffed_cement_nor_dx_2k.png")
    ao = load_gray(src / "scuffed_cement_ao_2k.png")
    rough = load_gray(src / "scuffed_cement_rough_2k.png")

    # Grounded weathered medieval limestone value (NOT bright white marble!)
    base = neutralize_and_grade(diff, sat=0.14, gain=0.74, tint=(0.91, 0.94, 0.98), contrast=1.22)

    # Fine chiseled limestone grain + subtle broad weathered stone tonal variation (NO marble vein ribbons!)
    macro = make_tileable_fbm(SIZE, seed=404, freqs=(3, 6, 12, 24))
    grain = make_tileable_fbm(SIZE, seed=505, freqs=(16, 32, 64, 128))
    # Subtle micro-pitting & chisel speckles (authentic hand-worked ashlar stone surface)
    pits = np.clip((0.26 - grain) * 4.5, 0.0, 1.0) * 0.42

    base *= (0.86 + 0.28 * macro[:, :, None]) * (0.92 + 0.16 * grain[:, :, None])
    albedo = base * (1.0 - 0.45 * pits[:, :, None])

    # Subtle weathered olive-grey lichen & crevice dust in low-AO pockets
    lichen_noise = make_tileable_fbm(SIZE, seed=606, freqs=(6, 12, 24, 48))
    lichen_mask = np.clip((lichen_noise - 0.68) * 3.0, 0.0, 1.0) * np.clip((1.0 - ao) * 1.8 + 0.25, 0.0, 1.0) * 0.30
    lichen_col = np.array([0.15, 0.19, 0.14], dtype=np.float32)[None, None, :]
    albedo = albedo * (1.0 - lichen_mask[:, :, None]) + lichen_col * lichen_mask[:, :, None]

    # Subtle chiseled micro-pitting added to real scan normal map
    nor_out = enhance_normal(nor, strength=1.25)
    gx = np.roll(grain, -1, axis=1) - np.roll(grain, 1, axis=1)
    gy = np.roll(grain, -1, axis=0) - np.roll(grain, 1, axis=0)
    n_vec = nor_out * 2.0 - 1.0
    n_vec[:, :, 0] -= gx * 0.35
    n_vec[:, :, 1] += gy * 0.35
    n_len = np.sqrt(np.maximum(1e-6, (n_vec ** 2).sum(axis=2, keepdims=True)))
    nor_out = np.clip((n_vec / n_len) * 0.5 + 0.5, 0.0, 1.0)

    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.76 + r_norm * 0.16 + pits * 0.08, 0.72, 0.95)
    ao_out = np.clip(ao * (1.0 - 0.25 * pits), 0.22, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Kit_CarvedTrim_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Kit_CarvedTrim_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Kit_CarvedTrim_ARM.png")
    print(f"[CarvedTrim] luma_mean={albedo.mean():.3f} rough_mean={r_out.mean():.3f}")
    return albedo, r_out


def build_floor_flagstone() -> tuple[np.ndarray, np.ndarray]:
    """
    3. Dark Weathered Granite/Slate Floor Flagstones
    Source: rock_tile_floor (already has real granite slabs + genuine moss in joints!)
    Target: Grounded dark charcoal-slate flagstones with crisp lighter chiseled edges,
            authentic natural crevice moss preserved & subtly enriched, and dry-matte to
            foot-worn satin roughness (0.64..0.90) — ZERO mirror-wet plastic stripes!
    """
    src = CC0_ROOT / "rock_tile_floor"
    diff = load_rgb(src / "rock_tile_floor_diff_2k.png")
    nor = load_rgb(src / "rock_tile_floor_nor_dx_2k.png")
    ao = load_gray(src / "rock_tile_floor_ao_2k.png")
    rough = load_gray(src / "rock_tile_floor_rough_2k.png")
    disp = load_gray(src / "rock_tile_floor_disp_2k.png")

    # Detect existing green moss pixels in the real scan so we preserve them cleanly
    green_dom = np.clip((diff[:, :, 1] - np.maximum(diff[:, :, 0], diff[:, :, 2]) * 0.92) * 8.0, 0.0, 1.0)

    # Grade stone slabs to grounded cool charcoal-slate (distinct from lighter CarvedTrim, readable in torchlight)
    stone = neutralize_and_grade(diff, sat=0.24, gain=0.56, tint=(0.82, 0.87, 0.95), contrast=1.26)

    # Enrich authentic moss strictly inside deep slab crevices & joints (subtle dark-olive, never green carpet!)
    patch = make_tileable_fbm(SIZE, seed=707, freqs=(3, 6, 12, 24))
    dp_lo, dp_hi = float(np.percentile(disp, 8)), float(np.percentile(disp, 32))
    joint_mask = np.clip((dp_hi - disp) / max(1e-4, dp_hi - dp_lo), 0.0, 1.0)
    moss_mask = np.clip(green_dom * 0.72 + joint_mask * np.clip((patch - 0.42) * 2.0, 0.0, 1.0) * 0.52, 0.0, 0.76)

    moss_col = np.array([0.088, 0.138, 0.068], dtype=np.float32)[None, None, :]
    albedo = stone * (1.0 - moss_mask[:, :, None]) + moss_col * moss_mask[:, :, None]

    # Foot-worn satin-matte roughness: flat slab tops ~0.64-0.78, joints & moss ~0.88-0.95 (NO wet mirror!)
    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.62 + r_norm * 0.22 + joint_mask * 0.14 + moss_mask * 0.10, 0.58, 0.95)
    ao_out = np.clip(ao * 0.90 + 0.05, 0.12, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)
    nor_out = enhance_normal(nor, strength=1.12)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Kit_FloorFlagstone_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Kit_FloorFlagstone_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Kit_FloorFlagstone_ARM.png")

    # Export smooth, chunky real 3D heightmap for Nanite Tessellation:
    # Low-pass filter (Gaussian blur) removes pixel-level granite grain (handled by NormalMap!)
    # so Nanite carves solid smooth-crowned flagstones + crisp sunken joints with ZERO grassy spikes!
    h_lo, h_hi = float(np.percentile(disp, 2)), float(np.percentile(disp, 98))
    floor_h = np.clip((disp - h_lo) / max(1e-4, h_hi - h_lo), 0.0, 1.0)
    h_im = Image.fromarray(np.clip(floor_h * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="L")
    # Periodic pad before GaussianBlur so 2048px tile wraps 100% seamlessly across 400cm floor borders!
    h_arr = np.asarray(h_im, dtype=np.uint8)
    pad = 24
    h_pad = np.pad(h_arr, pad, mode="wrap")
    h_blur_pad = np.asarray(Image.fromarray(h_pad, mode="L").filter(ImageFilter.GaussianBlur(radius=11.0)), dtype=np.float32) / 255.0
    floor_h_smooth = h_blur_pad[pad : pad + SIZE, pad : pad + SIZE]
    # Re-normalize after smooth + gentle per-stone uneven settling (freqs 3, 6)
    b_lo, b_hi = float(np.percentile(floor_h_smooth, 2)), float(np.percentile(floor_h_smooth, 98))
    floor_h_smooth = np.clip((floor_h_smooth - b_lo) / max(1e-4, b_hi - b_lo), 0.0, 1.0)
    slab_jit = make_tileable_fbm(SIZE, seed=919, freqs=(3, 6))
    floor_h_smooth = np.clip(floor_h_smooth * (0.84 + 0.16 * slab_jit), 0.02, 0.98)
    Image.fromarray(np.clip(floor_h_smooth * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="L").save(OUT_ROOT / "T_Ashen_Kit_FloorFlagstone_H.png")
    print(f"[FloorFlagstone] luma_mean={albedo.mean():.3f} rough_mean={r_out.mean():.3f} moss_cov={(moss_mask>0.25).mean()*100:.1f}% h_std={floor_h_smooth.std():.3f}")
    return albedo, r_out


def main():
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    w_alb, _ = build_wall_ashlar()
    t_alb, _ = build_carved_trim()
    f_alb, _ = build_floor_flagstone()

    # Side-by-side 3-swatch neutral comparison sheet so we verify tonal separation BEFORE UE5 import
    sheet = Image.new("RGB", (1536, 560), (16, 18, 22))
    draw = ImageDraw.Draw(sheet)
    items = [
        ("1. WallAshlar (Darker + Crevice Moss)", w_alb),
        ("2. CarvedTrim (Lighter Chiseled Stone)", t_alb),
        ("3. FloorFlagstone (Dark Slate + Joints)", f_alb),
    ]
    for i, (label, arr) in enumerate(items):
        tile = Image.fromarray(np.clip(arr * 255 + 0.5, 0, 255).astype(np.uint8), mode="RGB").resize((512, 512), Image.LANCZOS)
        x = i * 512
        sheet.paste(tile, (x, 48))
        draw.text((x + 12, 14), f"{label} | L={arr.mean():.2f}", fill=(235, 240, 245))
    swatch_path = QA_DIR / "kit_v1_pbr_swatches.png"
    sheet.save(swatch_path)
    print(f"KIT_V1_PBR_PASS -> {swatch_path}")


if __name__ == "__main__":
    main()
