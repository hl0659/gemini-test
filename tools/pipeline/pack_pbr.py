#!/usr/bin/env python3
"""
Ashen Spire — Deterministic PBR Calibrator & UE 5.8 ARM Packer
--------------------------------------------------------------
Converts raw PBR texture sets (Meshy, Material Maker, CHORD, Poly Haven) into
UE 5.8 Lumen-calibrated textures for M_AshenMaster:
  - T_Ashen_<Name>_D.png   (sRGB Base Color, calibrated for dark-fantasy albedo)
  - T_Ashen_<Name>_N.png   (DirectX Tangent-Space Normal, auto-flips OpenGL +Y -> -Y)
  - T_Ashen_<Name>_ARM.png (Linear packed: R=AO, G=Roughness, B=Metallic)

Usage:
  tools/pipeline/.venv/Scripts/python.exe tools/pipeline/pack_pbr.py \
      --in-dir ArtSource/Meshy/fp_gauntlet_v1 \
      --out-dir ArtSource/Textures/Packed/FP_Gauntlet \
      --name FP_Gauntlet \
      --preset forged_steel \
      --normal-format opengl \
      --size 2048
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Optional

import numpy as np
from PIL import Image


# Grounded photorealistic UE 5.8 PBR calibration presets across biomes
# (both grim dungeon/Spire interiors and sunlit Floor 1 highlands/villages)
PRESETS = {
    "raw": {
        "albedo_gain": 1.0,
        "albedo_sat": 1.0,
        "albedo_max_luma": 0.85,
        "roughness_scale": 1.0,
        "roughness_bias": 0.0,
        "roughness_min": 0.04,
        "roughness_max": 1.0,
        "metallic_scale": 1.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "monster_organic": {
        # DEPRECATED for Meshy creatures (writes flat AO=255 and darkens albedo — caused Pillar 3 clay look).
        # Use tools/blender/bake_meshy_golden.py (.agents/skills/ashen-lookdev-bake/SKILL.md) instead!
        "albedo_gain": 0.86,
        "albedo_sat": 0.92,
        "albedo_max_luma": 0.48,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.34,
        "roughness_max": 0.95,
        "metallic_scale": 1.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "forged_steel": {
        # Prevents Meshy steel/gauntlets from rendering as bright tan clay under UE 5.8 Lumen
        "albedo_gain": 0.58,
        "albedo_sat": 0.35,
        "albedo_max_luma": 0.34,
        "roughness_scale": 0.78,
        "roughness_bias": 0.02,
        "roughness_min": 0.18,
        "roughness_max": 0.62,
        "metallic_scale": 1.0,
        "metallic_bias": 0.15,
        "metallic_floor": 0.78,
    },
    "wrought_iron": {
        "albedo_gain": 0.42,
        "albedo_sat": 0.25,
        "albedo_max_luma": 0.24,
        "roughness_scale": 0.90,
        "roughness_bias": 0.05,
        "roughness_min": 0.35,
        "roughness_max": 0.78,
        "metallic_scale": 1.0,
        "metallic_bias": 0.10,
        "metallic_floor": 0.72,
    },
    "aged_bronze": {
        "albedo_gain": 0.68,
        "albedo_sat": 0.75,
        "albedo_max_luma": 0.38,
        "roughness_scale": 0.85,
        "roughness_bias": 0.02,
        "roughness_min": 0.22,
        "roughness_max": 0.68,
        "metallic_scale": 1.0,
        "metallic_bias": 0.10,
        "metallic_floor": 0.75,
    },
    "worn_leather": {
        "albedo_gain": 0.65,
        "albedo_sat": 0.80,
        "albedo_max_luma": 0.26,
        "roughness_scale": 1.0,
        "roughness_bias": 0.05,
        "roughness_min": 0.45,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "stone_ashlar": {
        "albedo_gain": 0.72,
        "albedo_sat": 0.70,
        "albedo_max_luma": 0.36,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.55,
        "roughness_max": 0.96,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "aged_oak": {
        "albedo_gain": 0.70,
        "albedo_sat": 0.82,
        "albedo_max_luma": 0.30,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.42,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    # --- Sunlit Overworld / Village / Spire City Presets (Wide Fantasy Spectrum) ---
    "sunlit_limestone": {
        # Warm natural highland & Spire City masonry (avoids dark-crypt clamping while preventing blown-out white)
        "albedo_gain": 0.92,
        "albedo_sat": 0.92,
        "albedo_max_luma": 0.62,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.52,
        "roughness_max": 0.95,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "weathered_timber": {
        # Sun-bleached village beams, docks, carts, and camp wood
        "albedo_gain": 0.88,
        "albedo_sat": 0.90,
        "albedo_max_luma": 0.46,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.48,
        "roughness_max": 0.90,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "mossy_foliage": {
        # Grounded Limgrave/Skyrim highland moss, grass, and canopy without neon-green oversaturation
        "albedo_gain": 0.90,
        "albedo_sat": 0.88,
        "albedo_max_luma": 0.48,
        "roughness_scale": 1.0,
        "roughness_bias": 0.0,
        "roughness_min": 0.45,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
    "woven_cloth": {
        # Starter tunics, banners, cloaks, and merchant tents
        "albedo_gain": 0.92,
        "albedo_sat": 0.94,
        "albedo_max_luma": 0.64,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.68,
        "roughness_max": 0.96,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
    },
}

MAP_PATTERNS = {
    "albedo": ["_albedo", "_basecolor", "_base_color", "_diffuse", "_diff", "_col", "_color", "_d."],
    "normal": ["_normal_dx", "_normal_gl", "_normal", "_nor_dx", "_nor_gl", "_nor", "_nrm", "_n."],
    "roughness": ["_roughness", "_rough", "_rgh"],
    "metallic": ["_metallic", "_metalness", "_metal", "_met"],
    "ao": ["_ao", "_ambient_occlusion", "_occlusion", "_occ"],
    "arm": ["_arm", "_orm"],
}


def find_map(in_dir: Path, kind: str) -> Optional[Path]:
    exts = {".png", ".jpg", ".jpeg", ".tga", ".tif", ".tiff", ".webp"}
    candidates = [p for p in in_dir.rglob("*") if p.is_file() and p.suffix.lower() in exts]
    patterns = MAP_PATTERNS[kind]
    for pat in patterns:
        for p in sorted(candidates):
            lname = p.name.lower()
            if pat in lname:
                return p
    return None


def load_rgb(path: Path, size: Optional[int]) -> np.ndarray:
    img = Image.open(path).convert("RGB")
    if size and (img.width != size or img.height != size):
        img = img.resize((size, size), Image.Resampling.LANCZOS)
    return np.asarray(img, dtype=np.float32) / 255.0


def load_gray(path: Optional[Path], target_hw: tuple[int, int], default_val: float) -> np.ndarray:
    if path is None:
        return np.full(target_hw, default_val, dtype=np.float32)
    img = Image.open(path).convert("L")
    if (img.height, img.width) != target_hw:
        img = img.resize((target_hw[1], target_hw[0]), Image.Resampling.LANCZOS)
    return np.asarray(img, dtype=np.float32) / 255.0


def srgb_to_linear(c: np.ndarray) -> np.ndarray:
    return np.where(c <= 0.04045, c / 12.92, np.power(np.clip((c + 0.055) / 1.055, 0.0, 1.0), 2.4))


def linear_to_srgb(c: np.ndarray) -> np.ndarray:
    c = np.clip(c, 0.0, 1.0)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * np.power(c, 1.0 / 2.4) - 0.055)


def calibrate_albedo(rgb_srgb: np.ndarray, cfg: dict) -> tuple[np.ndarray, dict]:
    lin = srgb_to_linear(rgb_srgb)
    # Apply saturation adjustment in linear space
    luma = 0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]
    mean_before = float(luma.mean())
    lin = luma[..., None] + (lin - luma[..., None]) * cfg["albedo_sat"]
    lin = np.clip(lin * cfg["albedo_gain"], 0.0, 1.0)

    # Enforce dark-fantasy max mean luminance ceiling if still too bright
    luma_after = 0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]
    mean_after = float(luma_after.mean())
    max_luma = cfg["albedo_max_luma"]
    clamped = False
    if mean_after > max_luma and mean_after > 1e-5:
        scale = max_luma / mean_after
        lin = np.clip(lin * scale, 0.0, 1.0)
        mean_after = float((0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]).mean())
        clamped = True

    out_srgb = linear_to_srgb(lin)
    return out_srgb, {
        "mean_linear_luma_before": round(mean_before, 4),
        "mean_linear_luma_after": round(mean_after, 4),
        "ceiling_clamped": clamped,
    }


def save_rgb(arr: np.ndarray, path: Path) -> None:
    u8 = np.clip(np.round(arr * 255.0), 0, 255).astype(np.uint8)
    Image.fromarray(u8, mode="RGB").save(path, format="PNG")


def main() -> int:
    ap = argparse.ArgumentParser(description="Ashen Spire UE 5.8 PBR Calibrator & ARM Packer")
    ap.add_argument("--in-dir", type=Path, help="Input directory to auto-discover PBR maps")
    ap.add_argument("--out-dir", type=Path, required=True, help="Output directory for packed UE5 textures")
    ap.add_argument("--name", type=str, required=True, help="Asset texture suffix (outputs T_Ashen_<Name>_D/N/ARM.png)")
    ap.add_argument("--preset", choices=sorted(PRESETS.keys()), default="raw", help="Lumen calibration preset")
    ap.add_argument("--normal-format", choices=["auto", "opengl", "directx"], default="auto",
                    help="Source normal Y orientation (UE5 expects directx; opengl flips G channel)")
    ap.add_argument("--size", type=int, default=2048, help="Target square resolution (0 = keep source)")
    ap.add_argument("--albedo", type=Path)
    ap.add_argument("--normal", type=Path)
    ap.add_argument("--roughness", type=Path)
    ap.add_argument("--metallic", type=Path)
    ap.add_argument("--ao", type=Path)
    args = ap.parse_args()

    in_dir = args.in_dir
    albedo_p = args.albedo or (find_map(in_dir, "albedo") if in_dir else None)
    normal_p = args.normal or (find_map(in_dir, "normal") if in_dir else None)
    arm_p = find_map(in_dir, "arm") if in_dir else None
    rough_p = args.roughness or (find_map(in_dir, "roughness") if in_dir else None)
    metal_p = args.metallic or (find_map(in_dir, "metallic") if in_dir else None)
    ao_p = args.ao or (find_map(in_dir, "ao") if in_dir else None)

    if albedo_p is None:
        print(json.dumps({"status": "FAIL", "error": "No albedo/basecolor texture found"}))
        return 1

    size = args.size if args.size > 0 else None
    cfg = PRESETS[args.preset]
    args.out_dir.mkdir(parents=True, exist_ok=True)

    albedo_raw = load_rgb(albedo_p, size)
    h, w, _ = albedo_raw.shape
    albedo_cal, luma_stats = calibrate_albedo(albedo_raw, cfg)

    # Normal map (flip G if OpenGL -> DirectX for UE 5.8)
    flipped_normal = False
    if normal_p is not None:
        nrm = load_rgb(normal_p, size)
        lname = normal_p.name.lower()
        if args.normal_format == "opengl" or (args.normal_format == "auto" and ("_dx" not in lname and "directx" not in lname)):
            nrm[..., 1] = 1.0 - nrm[..., 1]
            flipped_normal = True
    else:
        nrm = np.zeros((h, w, 3), dtype=np.float32)
        nrm[..., 0] = 0.5
        nrm[..., 1] = 0.5
        nrm[..., 2] = 1.0

    # ARM channels
    if arm_p is not None and rough_p is None and metal_p is None and ao_p is None:
        arm_src = load_rgb(arm_p, size)
        ao = arm_src[..., 0]
        rough = arm_src[..., 1]
        metal = arm_src[..., 2]
    else:
        ao = load_gray(ao_p, (h, w), 1.0)
        rough = load_gray(rough_p, (h, w), 0.55)
        metal = load_gray(metal_p, (h, w), 0.0)

    rough = np.clip(rough * cfg["roughness_scale"] + cfg["roughness_bias"], cfg["roughness_min"], cfg["roughness_max"])
    metal = np.clip(metal * cfg["metallic_scale"] + cfg["metallic_bias"], 0.0, 1.0)
    if cfg["metallic_floor"] > 0.0:
        # Lift metallic regions (or whole sheet when metal mask absent) cleanly for steel/iron/bronze
        if metal_p is None and arm_p is None:
            metal = np.full((h, w), cfg["metallic_floor"], dtype=np.float32)
        else:
            metal = np.where(metal > 0.25, np.maximum(metal, cfg["metallic_floor"]), metal)

    arm = np.stack([ao, rough, metal], axis=-1)

    prefix = f"T_Ashen_{args.name}"
    out_d = args.out_dir / f"{prefix}_D.png"
    out_n = args.out_dir / f"{prefix}_N.png"
    out_arm = args.out_dir / f"{prefix}_ARM.png"

    save_rgb(albedo_cal, out_d)
    save_rgb(nrm, out_n)
    save_rgb(arm, out_arm)

    report = {
        "status": "PASS",
        "preset": args.preset,
        "resolution": [w, h],
        "normal_flipped_to_directx": flipped_normal,
        "inputs": {
            "albedo": str(albedo_p),
            "normal": str(normal_p) if normal_p else None,
            "roughness": str(rough_p) if rough_p else None,
            "metallic": str(metal_p) if metal_p else None,
            "ao": str(ao_p) if ao_p else None,
            "arm": str(arm_p) if arm_p else None,
        },
        "outputs": {
            "D": str(out_d),
            "N": str(out_n),
            "ARM": str(out_arm),
        },
        "stats": {
            **luma_stats,
            "mean_ao": round(float(ao.mean()), 4),
            "mean_roughness": round(float(rough.mean()), 4),
            "mean_metallic": round(float(metal.mean()), 4),
        },
    }
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
