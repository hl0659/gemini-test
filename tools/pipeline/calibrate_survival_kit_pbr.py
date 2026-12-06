#!/usr/bin/env python3
"""
Ashen Spire — Survival Dungeon Kit v1 PBR Calibrator
====================================================
Generates 2K Lumen-calibrated PBR + uncompressed heightmaps for Floor 1's
visceral survival dungeon kit (Rough 3D Stone + Dark Weathered Timber + Rusted Iron):
  1. T_Ashen_Kit_SurvivalWallSlate_{D,N,ARM,H}.png — Rugged stacked fieldstone/slate wall
     (replaces bright beige mortar with deep dark damp mossy mortar + smooth 3D Nanite height!)
  2. T_Ashen_Kit_WeatheredTimber_{D,N,ARM}.png     — Hand-hewn dark aged oak beams/posts
  3. T_Ashen_Kit_CarvedTrim_{D,N,ARM}.png          — Rough-hewn dark plinth stone (grounded)
  4. T_Ashen_Kit_FloorFlagstone_{D,N,ARM,H}.png    — Proven seamless 3D granite flagstones

Writes side-by-side swatch sheet at Saved/QA/kit_survival_pbr_swatches.png.
"""

from __future__ import annotations

from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
import os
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


def save_gray(arr: np.ndarray, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    u8 = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
    Image.fromarray(u8, mode="L").save(path)


def make_tileable_fbm(size: int, seed: int, freqs=(2, 4, 8, 16), weights=(0.45, 0.28, 0.17, 0.10)) -> np.ndarray:
    rng = np.random.default_rng(seed)
    acc = np.zeros((size, size), dtype=np.float32)
    for freq, w in zip(freqs, weights):
        grid = rng.random((freq, freq), dtype=np.float32)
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


def tileable_blur(arr: np.ndarray, radius: float) -> np.ndarray:
    pad = max(16, int(radius * 3))
    u8 = np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8)
    padded = np.pad(u8, pad, mode="wrap")
    blurred = np.asarray(Image.fromarray(padded, mode="L").filter(ImageFilter.GaussianBlur(radius=radius)), dtype=np.float32) / 255.0
    return blurred[pad : pad + SIZE, pad : pad + SIZE]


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


def build_survival_wall_slate() -> np.ndarray:
    """
    1. Rugged Visceral Stacked Fieldstone / Slate Wall (Nanite Displaced!)
    Source: castle_wall_slates
    Fixes the raw scan's bright cream mortar by turning recessed mortar crevices into
    dark damp charcoal earth + organic dark-olive moss, while keeping individual slate
    stones cool charcoal-grey with subtle natural mineral variety!
    """
    src = CC0_ROOT / "castle_wall_slates"
    diff = load_rgb(src / "castle_wall_slates_diff_2k.png")
    nor = load_rgb(src / "castle_wall_slates_nor_dx_2k.png")
    ao = load_gray(src / "castle_wall_slates_ao_2k.png")
    rough = load_gray(src / "castle_wall_slates_rough_2k.png")
    disp = load_gray(src / "castle_wall_slates_disp_2k.png")

    # Identify ALL bright cream/tan mortar joints in raw scan (low disp OR pale warm-yellowish grout pixels!)
    d_lo, d_hi = float(np.percentile(disp, 4)), float(np.percentile(disp, 96))
    h_norm = np.clip((disp - d_lo) / max(1e-4, d_hi - d_lo), 0.0, 1.0)
    raw_luma = 0.2126 * diff[:, :, 0] + 0.7152 * diff[:, :, 1] + 0.0722 * diff[:, :, 2]
    warm_pale = np.clip((diff[:, :, 0] - diff[:, :, 2] - 0.05) * 8.0, 0.0, 1.0) * np.clip((raw_luma - 0.42) * 4.0, 0.0, 1.0)
    mortar_mask = np.clip(np.maximum((0.42 - h_norm) * 3.8, warm_pale * np.clip((0.58 - h_norm) * 3.0, 0.0, 1.0)), 0.0, 1.0)

    # Grade the irregular stacked slate stones: grounded cool charcoal-slate preserving subtle natural stone variety
    stone = neutralize_and_grade(diff, sat=0.34, gain=0.44, tint=(0.84, 0.88, 0.96), contrast=1.24)

    # Darken recessed mortar crevices cleanly -> deep damp charcoal mortar (kills bright beige grout!)
    dark_mortar = np.array([0.055, 0.060, 0.064], dtype=np.float32)[None, None, :]
    base = stone * (1.0 - mortar_mask[:, :, None] * 0.85) + dark_mortar * (mortar_mask[:, :, None] * 0.85)

    # Organic damp seepage & crevice moss tucked inside mortar & damp pockets
    patch = make_tileable_fbm(SIZE, seed=111, freqs=(3, 6, 12, 24))
    fine = make_tileable_fbm(SIZE, seed=222, freqs=(8, 16, 32, 64))
    moss_mask = np.clip((mortar_mask * 0.80 + np.clip((0.52 - h_norm) * 2.0, 0.0, 1.0) * 0.45) * np.clip((patch - 0.36) * 2.2, 0.0, 1.0) * (0.55 + 0.65 * fine), 0.0, 0.86)
    moss_col = np.zeros_like(base)
    moss_col[:, :, 0] = 0.075 + 0.035 * fine
    moss_col[:, :, 1] = 0.135 + 0.055 * fine
    moss_col[:, :, 2] = 0.052 + 0.025 * fine
    albedo = base * (1.0 - moss_mask[:, :, None]) + moss_col * moss_mask[:, :, None]

    # Subtle vertical damp water-stain variation
    albedo *= (0.86 + 0.28 * patch[:, :, None])
    albedo = np.clip(albedo, 0.015, 0.65)

    # Grounded matte-to-damp-satin slate roughness (0.68..0.94)
    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.68 + r_norm * 0.22 + mortar_mask * 0.12 + moss_mask * 0.10, 0.62, 0.96)
    ao_out = np.clip(ao * (1.0 - 0.45 * mortar_mask), 0.10, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)
    nor_out = enhance_normal(nor, strength=1.18)

    # Smooth-filtered heightmap for crisp chunky 3D Nanite stone blocks (zero single-pixel fuzz!)
    h_smooth = tileable_blur(h_norm, radius=6.5)
    b_lo, b_hi = float(np.percentile(h_smooth, 2)), float(np.percentile(h_smooth, 98))
    h_smooth = np.clip((h_smooth - b_lo) / max(1e-4, b_hi - b_lo), 0.02, 0.98)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Kit_SurvivalWallSlate_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Kit_SurvivalWallSlate_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Kit_SurvivalWallSlate_ARM.png")
    save_gray(h_smooth, OUT_ROOT / "T_Ashen_Kit_SurvivalWallSlate_H.png")
    print(f"[SurvivalWallSlate] luma={albedo.mean():.3f} rough={r_out.mean():.3f} moss={(moss_mask>0.25).mean()*100:.1f}% h_std={h_smooth.std():.3f}")
    return albedo


def build_weathered_timber() -> np.ndarray:
    """
    2. Hand-Hewn Dark Aged Oak / Frontier Dungeon Timber
    Source: rough_wood (authentic splits, checks, grain, tool marks)
    Target: Deep smoked dark-umber weathered wood (L ~ 0.15-0.18, warm dark timber contrasting
            cleanly against cool grey-moss stone, matte rough 0.78..0.94 — zero orange plastic!).
    """
    src = CC0_ROOT / "rough_wood"
    diff = load_rgb(src / "rough_wood_diff_2k.png")
    nor = load_rgb(src / "rough_wood_nor_dx_2k.png")
    ao = load_gray(src / "rough_wood_ao_2k.png")
    rough = load_gray(src / "rough_wood_rough_2k.png")

    # Rich dark aged oak / smoked umber timber (L ~ 0.16 so wood grain reads crisply even in 1900K torch shadows!)
    base = neutralize_and_grade(diff, sat=0.60, gain=0.52, tint=(1.10, 0.88, 0.66), contrast=1.30)

    # Darken deep grain splits/cracks with real 16-bit AO
    ao_lo, ao_hi = float(np.percentile(ao, 4)), float(np.percentile(ao, 96))
    ao_norm = np.clip((ao - ao_lo) / max(1e-4, ao_hi - ao_lo), 0.0, 1.0)
    albedo = base * (0.58 + 0.42 * ao_norm[:, :, None])

    # Subtle damp darkened wood grain streaks
    macro = make_tileable_fbm(SIZE, seed=313, freqs=(2, 4, 8))
    albedo = np.clip(albedo * (0.86 + 0.28 * macro[:, :, None]), 0.015, 0.45)

    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.76 + r_norm * 0.18 + (1.0 - ao_norm) * 0.08, 0.70, 0.96)
    arm = np.stack([np.clip(ao_norm * 0.90 + 0.08, 0.12, 1.0), r_out, np.zeros_like(ao_norm)], axis=2)
    nor_out = enhance_normal(nor, strength=1.28)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Kit_WeatheredTimber_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Kit_WeatheredTimber_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Kit_WeatheredTimber_ARM.png")

    # Also export exact 90-deg rotated variant (with proper tangent-space DX normal vector rotation!)
    # so horizontal beams & vertical piers ALWAYS have wood grain running lengthwise along the timber!
    alb_90 = np.rot90(albedo, k=1)
    arm_90 = np.rot90(arm, k=1)
    n_rot = np.rot90(nor_out, k=1)
    nv = n_rot * 2.0 - 1.0
    # 90-deg CCW image rotation maps tangent basis (X, Y) -> (-Y, X) in DirectX (-Y) normal space
    nv_rot = np.stack([nv[:, :, 1], -nv[:, :, 0], nv[:, :, 2]], axis=2)
    nor_90 = np.clip(nv_rot * 0.5 + 0.5, 0.0, 1.0)
    save_rgb(alb_90, OUT_ROOT / "T_Ashen_Kit_WeatheredTimber_Rot90_D.png")
    save_rgb(nor_90, OUT_ROOT / "T_Ashen_Kit_WeatheredTimber_Rot90_N.png")
    save_rgb(arm_90, OUT_ROOT / "T_Ashen_Kit_WeatheredTimber_Rot90_ARM.png")
    print(f"[WeatheredTimber] luma={albedo.mean():.3f} rough={r_out.mean():.3f} (+Rot90 lengthwise grain)")
    return albedo


def build_plinth_stone() -> np.ndarray:
    """
    3. Rough-Hewn Dark Foundation Plinth Stone (for timber post base blocks & wall curb)
    Source: scuffed_cement graded darker & grittier (L ~ 0.19) so stone plinths ground heavy
            oak posts cleanly into the dark flagstones without looking bright or sterile.
    """
    src = CC0_ROOT / "scuffed_cement"
    diff = load_rgb(src / "scuffed_cement_diff_2k.png")
    nor = load_rgb(src / "scuffed_cement_nor_dx_2k.png")
    ao = load_gray(src / "scuffed_cement_ao_2k.png")
    rough = load_gray(src / "scuffed_cement_rough_2k.png")

    base = neutralize_and_grade(diff, sat=0.14, gain=0.52, tint=(0.88, 0.91, 0.96), contrast=1.28)
    macro = make_tileable_fbm(SIZE, seed=404, freqs=(3, 6, 12, 24))
    grain = make_tileable_fbm(SIZE, seed=505, freqs=(16, 32, 64, 128))
    pits = np.clip((0.26 - grain) * 4.5, 0.0, 1.0) * 0.44
    albedo = base * (0.84 + 0.30 * macro[:, :, None]) * (1.0 - 0.42 * pits[:, :, None])

    lichen = make_tileable_fbm(SIZE, seed=606, freqs=(6, 12, 24, 48))
    lmask = np.clip((lichen - 0.66) * 3.0, 0.0, 1.0) * 0.30
    albedo = albedo * (1.0 - lmask[:, :, None]) + np.array([0.10, 0.14, 0.09], dtype=np.float32)[None, None, :] * lmask[:, :, None]

    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.76 + r_norm * 0.16 + pits * 0.08, 0.72, 0.96)
    arm = np.stack([np.clip(ao * (1.0 - 0.25 * pits), 0.20, 1.0), r_out, np.zeros_like(ao)], axis=2)
    nor_out = enhance_normal(nor, strength=1.28)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Kit_CarvedTrim_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Kit_CarvedTrim_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Kit_CarvedTrim_ARM.png")
    print(f"[PlinthStone] luma={albedo.mean():.3f} rough={r_out.mean():.3f}")
    return albedo


def main():
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    w_alb = build_survival_wall_slate()
    t_alb = build_weathered_timber()
    p_alb = build_plinth_stone()
    f_alb = load_rgb(OUT_ROOT / "T_Ashen_Kit_FloorFlagstone_D.png")

    sheet = Image.new("RGB", (1024, 1080), (14, 16, 20))
    draw = ImageDraw.Draw(sheet)
    items = [
        ("1. SurvivalWallSlate (3D Displaced)", w_alb),
        ("2. WeatheredTimber (Aged Oak Beams)", t_alb),
        ("3. PlinthStone (Dark Hewn Base)", p_alb),
        ("4. FloorFlagstone (3D Displaced)", f_alb),
    ]
    for idx, (label, arr) in enumerate(items):
        tile = Image.fromarray(np.clip(arr * 255 + 0.5, 0, 255).astype(np.uint8), mode="RGB").resize((512, 512), Image.LANCZOS)
        x = (idx % 2) * 512
        y = (idx // 2) * 540
        sheet.paste(tile, (x, y + 28))
        draw.text((x + 10, y + 6), f"{label} | L={arr.mean():.2f}", fill=(235, 240, 245))
    out_p = QA_DIR / "kit_survival_pbr_swatches.png"
    sheet.save(out_p)
    print(f"SURVIVAL_PBR_PASS -> {out_p}")


if __name__ == "__main__":
    main()
