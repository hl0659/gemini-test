#!/usr/bin/env python3
"""
Ashen Spire — Visceral Survival Dungeon Decay PBR Calibrator
============================================================
Generates 2K Lumen-calibrated PBR + uncompressed heightmaps for:
  1. T_Ashen_Dungeon_WetBedrock_{D,N,ARM,H}.png — Fractured dark damp cavern cliff rock
  2. T_Ashen_Dungeon_WetMud_{D,N,ARM,H}.png     — Dark glistening subterranean mud & embedded gravel

Writes swatch preview to Saved/QA/dungeon_decay_pbr_swatches.png.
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
    Image.fromarray(np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="RGB").save(path)


def save_gray(arr: np.ndarray, path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.clip(arr * 255.0 + 0.5, 0, 255).astype(np.uint8), mode="L").save(path)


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
    return np.clip(graded, 0.012, 0.80)


def enhance_normal(nor_rgb: np.ndarray, strength: float = 1.0) -> np.ndarray:
    n = nor_rgb * 2.0 - 1.0
    n[:, :, 0] *= strength
    n[:, :, 1] *= strength
    length = np.sqrt(np.maximum(1e-6, n[:, :, 0] ** 2 + n[:, :, 1] ** 2 + n[:, :, 2] ** 2))
    n /= length[:, :, None]
    return np.clip(n * 0.5 + 0.5, 0.0, 1.0)


def build_wet_bedrock() -> np.ndarray:
    src = CC0_ROOT / "rock_face_03"
    diff = load_rgb(src / "rock_face_03_diff_2k.png")
    nor = load_rgb(src / "rock_face_03_nor_dx_2k.png")
    ao = load_gray(src / "rock_face_03_ao_2k.png")
    rough = load_gray(src / "rock_face_03_rough_2k.png")
    disp = load_gray(src / "rock_face_03_disp_2k.png")

    # Deep cold dark-slate fractured cavern bedrock with damp crevices
    base = neutralize_and_grade(diff, sat=0.22, gain=0.40, tint=(0.76, 0.84, 0.96), contrast=1.35)
    d_lo, d_hi = float(np.percentile(disp, 4)), float(np.percentile(disp, 96))
    h_norm = np.clip((disp - d_lo) / max(1e-4, d_hi - d_lo), 0.0, 1.0)

    # Damp seepage in rock fractures (slightly darker + slicker mineral sheen ONLY in deep cracks!)
    crevice = np.clip((0.42 - h_norm) * 2.8, 0.0, 1.0)
    albedo = base * (1.0 - 0.35 * crevice[:, :, None])
    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.64 + r_norm * 0.24 - crevice * 0.22, 0.38, 0.94)
    ao_out = np.clip(ao * 0.92 + 0.04, 0.10, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)
    nor_out = enhance_normal(nor, strength=1.28)

    h_smooth = tileable_blur(h_norm, radius=7.0)
    b_lo, b_hi = float(np.percentile(h_smooth, 2)), float(np.percentile(h_smooth, 98))
    h_smooth = np.clip((h_smooth - b_lo) / max(1e-4, b_hi - b_lo), 0.02, 0.98)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Dungeon_WetBedrock_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Dungeon_WetBedrock_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Dungeon_WetBedrock_ARM.png")
    save_gray(h_smooth, OUT_ROOT / "T_Ashen_Dungeon_WetBedrock_H.png")
    print(f"[WetBedrock] luma={albedo.mean():.3f} rough={r_out.mean():.3f} h_std={h_smooth.std():.3f}")
    return albedo


def build_wet_mud() -> np.ndarray:
    src = CC0_ROOT / "brown_mud_rocks_01"
    diff = load_rgb(src / "brown_mud_rocks_01_diff_2k.png")
    nor = load_rgb(src / "brown_mud_rocks_01_nor_dx_2k.png")
    ao = load_gray(src / "brown_mud_rocks_01_ao_2k.png")
    rough = load_gray(src / "brown_mud_rocks_01_rough_2k.png")
    disp = load_gray(src / "brown_mud_rocks_01_disp_2k.png")

    d_lo, d_hi = float(np.percentile(disp, 4)), float(np.percentile(disp, 96))
    h_norm = np.clip((disp - d_lo) / max(1e-4, d_hi - d_lo), 0.0, 1.0)

    # Dark earthy subterranean silt/mud + gravel (L ~ 0.095 so pebbles & damp texture stay readable in low torchlight!)
    albedo = neutralize_and_grade(diff, sat=0.38, gain=0.40, tint=(0.86, 0.80, 0.72), contrast=1.28)

    # Low mud pools are slicker/wetter (roughness ~0.26..0.38) while embedded gravel/pebbles stay matte (~0.78)!
    puddle = np.clip((0.40 - h_norm) * 3.0, 0.0, 1.0)
    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.68 + r_norm * 0.22 - puddle * 0.42, 0.24, 0.92)
    ao_out = np.clip(ao * 0.90 + 0.06, 0.12, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)
    nor_out = enhance_normal(nor, strength=1.20)

    h_smooth = tileable_blur(h_norm, radius=6.5)
    b_lo, b_hi = float(np.percentile(h_smooth, 2)), float(np.percentile(h_smooth, 98))
    h_smooth = np.clip((h_smooth - b_lo) / max(1e-4, b_hi - b_lo), 0.02, 0.98)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Dungeon_WetMud_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Dungeon_WetMud_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Dungeon_WetMud_ARM.png")
    save_gray(h_smooth, OUT_ROOT / "T_Ashen_Dungeon_WetMud_H.png")
    print(f"[WetMud] luma={albedo.mean():.3f} rough={r_out.mean():.3f} h_std={h_smooth.std():.3f}")
    return albedo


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


def build_worn_dungeon_floor() -> np.ndarray:
    """
    Heavily worn, cracked, chipped, and partially sunken dungeon flagstones!
    Takes rock_tile_floor and physically fractures stones with deep branching cracks,
    eroded missing-slab pits, and heavy ancient wear so it reads unmistakably as
    broken dungeon stonework instead of intact dirty pavers!
    """
    src = CC0_ROOT / "rock_tile_floor"
    diff = load_rgb(src / "rock_tile_floor_diff_2k.png")
    nor = load_rgb(src / "rock_tile_floor_nor_dx_2k.png")
    ao = load_gray(src / "rock_tile_floor_ao_2k.png")
    rough = load_gray(src / "rock_tile_floor_rough_2k.png")
    disp = load_gray(src / "rock_tile_floor_disp_2k.png")

    d_lo, d_hi = float(np.percentile(disp, 2)), float(np.percentile(disp, 98))
    h_norm = np.clip((disp - d_lo) / max(1e-4, d_hi - d_lo), 0.0, 1.0)

    # 1. Deep branching fracture cracks slicing straight across individual slabs
    f1 = make_tileable_fbm(SIZE, seed=901, freqs=(4, 8, 16, 32))
    f2 = make_tileable_fbm(SIZE, seed=902, freqs=(6, 12, 24, 48))
    crack_a = np.clip(1.0 - np.abs(f1 - 0.50) * 26.0, 0.0, 1.0)
    crack_b = np.clip(1.0 - np.abs(f2 - 0.50) * 32.0, 0.0, 1.0)
    crack_patch = np.clip((make_tileable_fbm(SIZE, seed=903, freqs=(2, 4, 8)) - 0.30) * 2.2, 0.0, 1.0)
    cracks = np.clip(np.maximum(crack_a, crack_b * 0.85) * (0.45 + 0.55 * crack_patch), 0.0, 1.0)

    # 2. Missing / shattered sunken slab hollows (entire broken corners & eroded pits drop to earth level!)
    pit_n = make_tileable_fbm(SIZE, seed=904, freqs=(3, 6, 12))
    eroded_pits = np.clip((0.36 - pit_n) * 3.6, 0.0, 1.0)
    # Uneven slab tilt/wear (some stones worn smoother & lower, others jagged & higher)
    wear_n = make_tileable_fbm(SIZE, seed=905, freqs=(4, 8, 16))

    # Grounded weathered dark slate stone with deep crevice/crack darkening & dirt staining
    stone = neutralize_and_grade(diff, sat=0.22, gain=0.44, tint=(0.82, 0.85, 0.90), contrast=1.32)
    # Gritty mineral stain & scuffing across worn stone faces
    stone *= (0.76 + 0.42 * wear_n[:, :, None])
    # Dark muddy earth fills deep cracks & eroded pits
    dirt_col = np.array([0.045, 0.042, 0.036], dtype=np.float32)[None, None, :]
    crack_dirt = np.clip(cracks * 0.92 + eroded_pits * 0.78, 0.0, 0.95)
    albedo = stone * (1.0 - crack_dirt[:, :, None]) + dirt_col * crack_dirt[:, :, None]

    # Subtle dark damp moss tucked inside surviving joints & cracks
    moss_n = make_tileable_fbm(SIZE, seed=906, freqs=(6, 12, 24))
    joint = np.clip((0.38 - h_norm) * 3.2, 0.0, 1.0)
    moss_m = np.clip((joint * 0.70 + cracks * 0.50) * np.clip((moss_n - 0.48) * 2.4, 0.0, 1.0), 0.0, 0.65)
    moss_col = np.array([0.070, 0.110, 0.052], dtype=np.float32)[None, None, :]
    albedo = albedo * (1.0 - moss_m[:, :, None]) + moss_col * moss_m[:, :, None]

    # Etch sharp physical crack walls + eroded pit rims directly into the DirectX normal map!
    nor_out = enhance_normal(nor, strength=1.28)
    etch = np.clip(cracks * 0.9 + eroded_pits * 0.45, 0.0, 1.0)
    gx = np.roll(etch, -1, axis=1) - np.roll(etch, 1, axis=1)
    gy = np.roll(etch, -1, axis=0) - np.roll(etch, 1, axis=0)
    nv = nor_out * 2.0 - 1.0
    nv[:, :, 0] += gx * 1.65
    nv[:, :, 1] -= gy * 1.65
    nlen = np.sqrt(np.maximum(1e-6, (nv ** 2).sum(axis=2, keepdims=True)))
    nor_out = np.clip((nv / nlen) * 0.5 + 0.5, 0.0, 1.0)

    # Heightmap: smooth chunky stones physically split by deep cracks & sunken missing-slab pits!
    h_carved = np.clip(h_norm * (0.72 + 0.28 * wear_n) - cracks * 0.48 - eroded_pits * 0.65, 0.0, 1.0)
    h_smooth = tileable_blur(h_carved, radius=8.5)
    b_lo, b_hi = float(np.percentile(h_smooth, 2)), float(np.percentile(h_smooth, 98))
    h_smooth = np.clip((h_smooth - b_lo) / max(1e-4, b_hi - b_lo), 0.02, 0.98)

    r_norm = (rough - float(rough.min())) / max(1e-4, float(rough.max() - rough.min()))
    r_out = np.clip(0.64 + r_norm * 0.24 + cracks * 0.12 - eroded_pits * 0.22, 0.36, 0.95)
    ao_out = np.clip(ao * (1.0 - 0.62 * cracks) * (1.0 - 0.38 * eroded_pits), 0.08, 1.0)
    arm = np.stack([ao_out, r_out, np.zeros_like(ao_out)], axis=2)

    save_rgb(albedo, OUT_ROOT / "T_Ashen_Dungeon_WornFloor_D.png")
    save_rgb(nor_out, OUT_ROOT / "T_Ashen_Dungeon_WornFloor_N.png")
    save_rgb(arm, OUT_ROOT / "T_Ashen_Dungeon_WornFloor_ARM.png")
    save_gray(h_smooth, OUT_ROOT / "T_Ashen_Dungeon_WornFloor_H.png")
    print(f"[WornFloor] luma={albedo.mean():.3f} rough={r_out.mean():.3f} cracks={(cracks>0.2).mean()*100:.1f}% pits={(eroded_pits>0.3).mean()*100:.1f}% h_std={h_smooth.std():.3f}")
    return albedo


def main():
    OUT_ROOT.mkdir(parents=True, exist_ok=True)
    QA_DIR.mkdir(parents=True, exist_ok=True)
    r_alb = build_wet_bedrock()
    m_alb = build_wet_mud()
    w_alb = build_worn_dungeon_floor()

    sheet = Image.new("RGB", (1536, 540), (14, 16, 20))
    draw = ImageDraw.Draw(sheet)
    for i, (label, arr) in enumerate([
        ("1. WetBedrock (Fractured Cliff)", r_alb),
        ("2. WetMud (Dungeon Silt/Gravel)", m_alb),
        ("3. WornFloor (Cracked & Eroded Slabs)", w_alb),
    ]):
        tile = Image.fromarray(np.clip(arr * 255 + 0.5, 0, 255).astype(np.uint8), mode="RGB").resize((512, 512), Image.LANCZOS)
        sheet.paste(tile, (i * 512, 28))
        draw.text((i * 512 + 10, 6), f"{label} | L={arr.mean():.2f}", fill=(235, 240, 245))
    out_p = QA_DIR / "dungeon_decay_pbr_swatches.png"
    sheet.save(out_p)
    print(f"DECAY_PBR_PASS -> {out_p}")


if __name__ == "__main__":
    main()
