#!/usr/bin/env python3
"""
Ashen Spire — Deterministic PBR Calibrator & UE 5.9 ARM Packer (Notch B 60/30/10)
---------------------------------------------------------------------------------
Converts raw PBR texture sets (Meshy, Material Maker, CHORD, Poly Haven, Cycles Golden bakes)
into UE 5.9 Lumen-calibrated textures for M_AshenMaster / M_AshenCharacter:
  - T_Ashen_<Name>_D.png   (sRGB Base Color, Layer 1 calibrated + subtle curvature/cavity)
  - T_Ashen_<Name>_N.png   (DirectX Tangent-Space Normal, auto-flips OpenGL +Y -> -Y, bilateral calmed)
  - T_Ashen_<Name>_ARM.png (Linear packed: R=AO, G=Roughness, B=Metallic)
  - T_Ashen_<Name>_E.png   (Optional thresholded sRGB Emissive mask when --emissive is provided)

Single source of truth for Layer 1 material bounds:
  Config/LookDev/Floor1_ArtDirection_Presets.json -> layer1_pbr_anchors

Usage:
  python tools/pipeline/pack_pbr.py \
      --in-dir ArtSource/Meshy/starter_gambeson_v1 \
      --out-dir Saved/QA/StarterGambeson_NotchB \
      --name StarterGambeson \
      --preset woven_cloth \
      --style notch_b \
      --normal-format directx \
      --size 2048
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Optional

import numpy as np

try:
    from PIL import Image
except ImportError:
    Image = None


REPO_ROOT = Path(__file__).resolve().parents[2]
DEFAULT_ANCHORS_JSON = REPO_ROOT / "Config" / "LookDev" / "Floor1_ArtDirection_Presets.json"

# Maps pack_pbr preset names to canonical keys in Floor1_ArtDirection_Presets.json -> layer1_pbr_anchors
PRESET_TO_ANCHOR: dict[str, Optional[str]] = {
    "raw": None,
    "forged_steel": "forged_steel",
    "wrought_iron": "wrought_iron",
    "aged_bronze": "aged_bronze",
    "highland_slate": "highland_slate",
    "subterranean_stone": "subterranean_stone",
    "stone_ashlar": "highland_slate",
    "sunlit_limestone": "highland_slate",
    "weathered_timber": "weathered_timber",
    "aged_oak": "weathered_timber",
    "worn_leather": "worn_leather",
    "highland_turf": "highland_turf",
    "mossy_foliage": "highland_turf",
    "woven_cloth": "woven_cloth",
    "creature_tissue": "creature_tissue",
    "monster_organic": "creature_tissue",
}

# Fallback / tuning parameters; Layer 1 sRGB luma, roughness, and metallic bounds are
# overridden from Config/LookDev/Floor1_ArtDirection_Presets.json whenever mapped above.
PRESETS: dict[str, dict] = {
    "raw": {
        "albedo_gain": 1.0,
        "albedo_sat": 1.0,
        "albedo_min_luma": 0.0,
        "albedo_max_luma": 0.85,
        "hsv_sat_max": 1.0,
        "roughness_scale": 1.0,
        "roughness_bias": 0.0,
        "roughness_min": 0.04,
        "roughness_max": 1.0,
        "metallic_scale": 1.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 1.0,
        "normal_micro_attenuation": 0.42,
        "normal_target_max_xy_std": 40.0,
    },
    "creature_tissue": {
        # Golden Cycles baked creature hide/bone/fur — untainted gain, Layer 1 calibrated
        "albedo_gain": 1.0,
        "albedo_sat": 0.96,
        "albedo_min_luma": 0.19,
        "albedo_max_luma": 0.43,
        "hsv_sat_max": 0.35,
        "roughness_scale": 1.0,
        "roughness_bias": 0.0,
        "roughness_min": 0.44,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.48,
        "normal_target_max_xy_std": 38.0,
    },
    "monster_organic": {
        # Legacy alias for creature_tissue; prefer --preset creature_tissue + bake_meshy_golden.py
        "albedo_gain": 0.96,
        "albedo_sat": 0.94,
        "albedo_min_luma": 0.19,
        "albedo_max_luma": 0.43,
        "hsv_sat_max": 0.35,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.44,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.48,
        "normal_target_max_xy_std": 38.0,
    },
    "forged_steel": {
        "albedo_gain": 0.82,
        "albedo_sat": 0.45,
        "albedo_min_luma": 0.28,
        "albedo_max_luma": 0.44,
        "hsv_sat_max": 0.16,
        "roughness_scale": 0.85,
        "roughness_bias": 0.0,
        "roughness_min": 0.24,
        "roughness_max": 0.52,
        "metallic_scale": 1.0,
        "metallic_bias": 0.10,
        "metallic_floor": 0.62,
        "metallic_max": 0.85,
        "normal_micro_attenuation": 0.40,
        "normal_target_max_xy_std": 36.0,
    },
    "wrought_iron": {
        "albedo_gain": 0.74,
        "albedo_sat": 0.35,
        "albedo_min_luma": 0.16,
        "albedo_max_luma": 0.26,
        "hsv_sat_max": 0.14,
        "roughness_scale": 0.92,
        "roughness_bias": 0.04,
        "roughness_min": 0.38,
        "roughness_max": 0.74,
        "metallic_scale": 1.0,
        "metallic_bias": 0.10,
        "metallic_floor": 0.72,
        "metallic_max": 0.88,
        "normal_micro_attenuation": 0.42,
        "normal_target_max_xy_std": 38.0,
    },
    "aged_bronze": {
        "albedo_gain": 0.85,
        "albedo_sat": 0.82,
        "albedo_min_luma": 0.34,
        "albedo_max_luma": 0.50,
        "hsv_sat_max": 0.42,
        "roughness_scale": 0.88,
        "roughness_bias": 0.02,
        "roughness_min": 0.26,
        "roughness_max": 0.58,
        "metallic_scale": 1.0,
        "metallic_bias": 0.08,
        "metallic_floor": 0.75,
        "metallic_max": 0.90,
        "normal_micro_attenuation": 0.38,
        "normal_target_max_xy_std": 36.0,
    },
    "worn_leather": {
        "albedo_gain": 0.86,
        "albedo_sat": 0.86,
        "albedo_min_luma": 0.16,
        "albedo_max_luma": 0.30,
        "hsv_sat_max": 0.40,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.48,
        "roughness_max": 0.84,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.46,
        "normal_target_max_xy_std": 38.0,
    },
    "highland_slate": {
        "albedo_gain": 0.92,
        "albedo_sat": 0.85,
        "albedo_min_luma": 0.22,
        "albedo_max_luma": 0.38,
        "hsv_sat_max": 0.18,
        "roughness_scale": 1.0,
        "roughness_bias": 0.03,
        "roughness_min": 0.62,
        "roughness_max": 0.94,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.52,
        "normal_target_max_xy_std": 36.0,
    },
    "subterranean_stone": {
        "albedo_gain": 0.88,
        "albedo_sat": 0.82,
        "albedo_min_luma": 0.15,
        "albedo_max_luma": 0.26,
        "hsv_sat_max": 0.18,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.66,
        "roughness_max": 0.92,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.52,
        "normal_target_max_xy_std": 36.0,
    },
    "stone_ashlar": {
        "albedo_gain": 0.90,
        "albedo_sat": 0.82,
        "albedo_min_luma": 0.22,
        "albedo_max_luma": 0.38,
        "hsv_sat_max": 0.18,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.62,
        "roughness_max": 0.94,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.52,
        "normal_target_max_xy_std": 36.0,
    },
    "sunlit_limestone": {
        "albedo_gain": 0.94,
        "albedo_sat": 0.90,
        "albedo_min_luma": 0.22,
        "albedo_max_luma": 0.38,
        "hsv_sat_max": 0.18,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.62,
        "roughness_max": 0.94,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.50,
        "normal_target_max_xy_std": 36.0,
    },
    "weathered_timber": {
        "albedo_gain": 0.92,
        "albedo_sat": 0.90,
        "albedo_min_luma": 0.20,
        "albedo_max_luma": 0.36,
        "hsv_sat_max": 0.38,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.50,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.45,
        "normal_target_max_xy_std": 38.0,
    },
    "aged_oak": {
        "albedo_gain": 0.88,
        "albedo_sat": 0.86,
        "albedo_min_luma": 0.20,
        "albedo_max_luma": 0.36,
        "hsv_sat_max": 0.38,
        "roughness_scale": 1.0,
        "roughness_bias": 0.02,
        "roughness_min": 0.50,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.45,
        "normal_target_max_xy_std": 38.0,
    },
    "highland_turf": {
        "albedo_gain": 0.92,
        "albedo_sat": 0.88,
        "albedo_min_luma": 0.18,
        "albedo_max_luma": 0.34,
        "hsv_sat_max": 0.42,
        "roughness_scale": 1.0,
        "roughness_bias": 0.0,
        "roughness_min": 0.54,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.48,
        "normal_target_max_xy_std": 38.0,
    },
    "mossy_foliage": {
        "albedo_gain": 0.92,
        "albedo_sat": 0.88,
        "albedo_min_luma": 0.18,
        "albedo_max_luma": 0.34,
        "hsv_sat_max": 0.42,
        "roughness_scale": 1.0,
        "roughness_bias": 0.0,
        "roughness_min": 0.54,
        "roughness_max": 0.88,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.48,
        "normal_target_max_xy_std": 38.0,
    },
    "woven_cloth": {
        "albedo_gain": 0.96,
        "albedo_sat": 0.94,
        "albedo_min_luma": 0.22,
        "albedo_max_luma": 0.54,
        "hsv_sat_max": 0.48,
        "roughness_scale": 1.0,
        "roughness_bias": 0.04,
        "roughness_min": 0.78,
        "roughness_max": 0.96,
        "metallic_scale": 0.0,
        "metallic_bias": 0.0,
        "metallic_floor": 0.0,
        "metallic_max": 0.0,
        "normal_micro_attenuation": 0.50,
        "normal_target_max_xy_std": 36.0,
    },
}

MAP_PATTERNS = {
    "albedo": ["_albedo", "_basecolor", "_base_color", "_diffuse", "_diff", "_col", "_color", "_d."],
    "normal": ["_normal_dx", "_normal_gl", "_normal", "_nor_dx", "_nor_gl", "_nor", "_nrm", "_n."],
    "roughness": ["_roughness", "_rough", "_rgh"],
    "metallic": ["_metallic", "_metalness", "_metal", "_met"],
    "ao": ["_ao", "_ambient_occlusion", "_occlusion", "_occ"],
    "arm": ["_arm", "_orm"],
    "emissive": ["_emissive", "_emission", "_emit", "_e."],
}


def load_layer1_anchors(anchors_path: Optional[Path] = None) -> dict[str, dict]:
    """Load single-source-of-truth Layer 1 PBR bounds from Floor1_ArtDirection_Presets.json."""
    path = Path(anchors_path) if anchors_path else DEFAULT_ANCHORS_JSON
    if not path.is_file():
        return {}
    data = json.loads(path.read_text(encoding="utf-8"))
    anchors = data.get("layer1_pbr_anchors", {})
    return anchors if isinstance(anchors, dict) else {}


def resolve_preset_config(
    preset_name: str,
    material_class: Optional[str] = None,
    anchors_path: Optional[Path] = None,
) -> dict:
    """Merge base preset parameters with canonical Layer 1 JSON bounds."""
    if preset_name not in PRESETS:
        raise ValueError(f"Unknown preset '{preset_name}'. Valid: {sorted(PRESETS.keys())}")
    cfg = dict(PRESETS[preset_name])
    anchor_key = material_class if material_class else PRESET_TO_ANCHOR.get(preset_name)
    anchors = load_layer1_anchors(anchors_path)
    cfg["material_class"] = anchor_key
    if anchor_key and anchor_key in anchors:
        a = anchors[anchor_key]
        cfg["albedo_min_luma"] = float(a.get("srgb_luma_min", cfg.get("albedo_min_luma", 0.0)))
        cfg["albedo_max_luma"] = float(a.get("srgb_luma_max", cfg.get("albedo_max_luma", 0.85)))
        cfg["hsv_sat_max"] = float(a.get("hsv_sat_max", cfg.get("hsv_sat_max", 1.0)))
        cfg["roughness_min"] = float(a.get("roughness_min", cfg["roughness_min"]))
        cfg["roughness_max"] = float(a.get("roughness_max", cfg["roughness_max"]))
        cfg["metallic_min"] = float(a.get("metallic_min", cfg.get("metallic_floor", 0.0)))
        cfg["metallic_max"] = float(a.get("metallic_max", cfg.get("metallic_max", 1.0)))
        if cfg["metallic_max"] <= 0.01:
            cfg["metallic_scale"] = 0.0
            cfg["metallic_bias"] = 0.0
            cfg["metallic_floor"] = 0.0
        else:
            cfg["metallic_floor"] = float(a.get("metallic_min", cfg.get("metallic_floor", 0.0)))
    return cfg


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


def _require_pil() -> None:
    if Image is None:
        raise RuntimeError("Pillow (PIL) is required for image file I/O")


def load_rgb(path: Path, size: Optional[int]) -> np.ndarray:
    _require_pil()
    img = Image.open(path).convert("RGB")
    if size and (img.width != size or img.height != size):
        img = img.resize((size, size), Image.Resampling.LANCZOS)
    return np.asarray(img, dtype=np.float32) / 255.0


def load_gray(path: Optional[Path], target_hw: tuple[int, int], default_val: float) -> np.ndarray:
    if path is None:
        return np.full(target_hw, default_val, dtype=np.float32)
    _require_pil()
    img = Image.open(path).convert("L")
    if (img.height, img.width) != target_hw:
        img = img.resize((target_hw[1], target_hw[0]), Image.Resampling.LANCZOS)
    return np.asarray(img, dtype=np.float32) / 255.0


def save_rgb(arr: np.ndarray, path: Path) -> None:
    _require_pil()
    u8 = np.clip(np.round(arr * 255.0), 0, 255).astype(np.uint8)
    Image.fromarray(u8, mode="RGB").save(path, format="PNG")


def srgb_to_linear(c: np.ndarray | float) -> np.ndarray:
    arr = np.asarray(c, dtype=np.float32)
    return np.where(arr <= 0.04045, arr / 12.92, np.power(np.clip((arr + 0.055) / 1.055, 0.0, 1.0), 2.4))


def linear_to_srgb(c: np.ndarray | float) -> np.ndarray:
    arr = np.clip(np.asarray(c, dtype=np.float32), 0.0, 1.0)
    return np.where(arr <= 0.0031308, arr * 12.92, 1.055 * np.power(arr, 1.0 / 2.4) - 0.055)


def compute_luma(rgb: np.ndarray) -> np.ndarray:
    return 0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]


def compute_normal_xy_std(nrm_01: np.ndarray, valid_mask: Optional[np.ndarray] = None) -> float:
    """Compute Gate 1 normal_xy_std in 8-bit units (0..255), matching bake_meshy_golden.py."""
    u = np.clip(nrm_01[..., :2] * 255.0, 0.0, 255.0).astype(np.float32)
    if valid_mask is not None and valid_mask.any():
        u = u[valid_mask]
    else:
        u = u.reshape(-1, 2)
    return float(np.sqrt(u[..., 0].var() + u[..., 1].var()))


def _box_blur_3x3(arr: np.ndarray) -> np.ndarray:
    p = np.pad(arr, ((1, 1), (1, 1)), mode="edge")
    return (
        p[0:-2, 0:-2] + p[0:-2, 1:-1] + p[0:-2, 2:]
        + p[1:-1, 0:-2] + p[1:-1, 1:-1] + p[1:-1, 2:]
        + p[2:, 0:-2] + p[2:, 1:-1] + p[2:, 2:]
    ) * (1.0 / 9.0)


def _bilateral_xy_pass(
    nx: np.ndarray,
    ny: np.ndarray,
    radius: int = 2,
    sigma_s: float = 1.4,
    sigma_r: float = 0.22,
) -> tuple[np.ndarray, np.ndarray]:
    """Pure-numpy edge-preserving 2D bilateral filter on tangent-space normal XY."""
    h, w = nx.shape
    px = np.pad(nx, ((radius, radius), (radius, radius)), mode="edge")
    py = np.pad(ny, ((radius, radius), (radius, radius)), mode="edge")

    inv_2s2 = 1.0 / (2.0 * sigma_s * sigma_s)
    inv_2r2 = 1.0 / (2.0 * sigma_r * sigma_r)

    acc_x = np.zeros((h, w), dtype=np.float32)
    acc_y = np.zeros((h, w), dtype=np.float32)
    acc_w = np.zeros((h, w), dtype=np.float32)

    for dy in range(-radius, radius + 1):
        y0 = radius + dy
        y1 = y0 + h
        for dx in range(-radius, radius + 1):
            x0 = radius + dx
            x1 = x0 + w
            ws = float(np.exp(-(dx * dx + dy * dy) * inv_2s2))
            sx = px[y0:y1, x0:x1]
            sy = py[y0:y1, x0:x1]
            diff_sq = (sx - nx) * (sx - nx) + (sy - ny) * (sy - ny)
            w_tot = ws * np.exp(-diff_sq * inv_2r2)
            acc_x += w_tot * sx
            acc_y += w_tot * sy
            acc_w += w_tot

    inv_w = 1.0 / np.maximum(acc_w, 1e-6)
    return acc_x * inv_w, acc_y * inv_w


def calm_normals_notch_b(
    nrm_dx: np.ndarray,
    valid_mask: Optional[np.ndarray] = None,
    micro_attenuation: float = 0.48,
    sigma_s: float = 1.6,
    sigma_r: float = 0.35,
    target_max_xy_std: float = 40.0,
) -> tuple[np.ndarray, dict]:
    """
    Notch B 60/30/10 Stage 1: Edge-preserving bilateral micro-normal calming.
    Attenuates finest 1-3 px photogrammetry/Meshy grit by ~35-55% while preserving
    chiseled 30% macro bevels and enforcing Gate 1 normal_xy_std <= 42.
    """
    nx = np.clip(nrm_dx[..., 0] * 2.0 - 1.0, -1.0, 1.0).astype(np.float32)
    ny = np.clip(nrm_dx[..., 1] * 2.0 - 1.0, -1.0, 1.0).astype(np.float32)

    xy_std_before = compute_normal_xy_std(nrm_dx, valid_mask)
    mask = valid_mask if (valid_mask is not None and valid_mask.any()) else None
    hf_in_map = np.abs(nx - _box_blur_3x3(nx)) + np.abs(ny - _box_blur_3x3(ny))
    hf_in = float(hf_in_map[mask].mean() if mask is not None else hf_in_map.mean())
    atten = float(np.clip(micro_attenuation, 0.0, 0.85))

    bx, by = _bilateral_xy_pass(nx, ny, radius=2, sigma_s=sigma_s, sigma_r=sigma_r)
    nx_out = bx + (1.0 - atten) * (nx - bx)
    ny_out = by + (1.0 - atten) * (ny - by)

    def _pack_norm(x: np.ndarray, y: np.ndarray) -> np.ndarray:
        mag2 = x * x + y * y
        # Prevent invalid XY > 0.995 before sqrt
        over = mag2 > 0.99
        if np.any(over):
            inv_m = np.where(over, 0.995 / np.sqrt(np.maximum(mag2, 1e-6)), 1.0)
            x = x * inv_m
            y = y * inv_m
            mag2 = x * x + y * y
        z = np.sqrt(np.clip(1.0 - mag2, 1e-4, 1.0))
        out = np.empty_like(nrm_dx, dtype=np.float32)
        out[..., 0] = np.clip(x * 0.5 + 0.5, 0.0, 1.0)
        out[..., 1] = np.clip(y * 0.5 + 0.5, 0.0, 1.0)
        out[..., 2] = np.clip(z * 0.5 + 0.5, 0.5, 1.0)
        return out

    packed = _pack_norm(nx_out, ny_out)
    xy_std_after = compute_normal_xy_std(packed, valid_mask)

    # If raw scan/Meshy normal noise still exceeds Notch B ceiling, run one wider bilateral pass
    # and gently damp residual tangent amplitude so normal_xy_std lands cleanly inside [18, 42].
    second_pass = False
    gain_damped = 1.0
    if xy_std_after > target_max_xy_std and xy_std_after > 1e-4:
        second_pass = True
        bx2, by2 = _bilateral_xy_pass(nx_out, ny_out, radius=2, sigma_s=sigma_s * 1.35, sigma_r=sigma_r * 1.15)
        nx_out = bx2 + (1.0 - min(0.75, atten + 0.15)) * (nx_out - bx2)
        ny_out = by2 + (1.0 - min(0.75, atten + 0.15)) * (ny_out - by2)
        packed = _pack_norm(nx_out, ny_out)
        xy_std_after = compute_normal_xy_std(packed, valid_mask)

    if xy_std_after > target_max_xy_std and xy_std_after > 1e-4:
        gain_damped = float(np.clip(target_max_xy_std / xy_std_after, 0.50, 1.0))
        nx_out = nx_out * gain_damped
        ny_out = ny_out * gain_damped
        packed = _pack_norm(nx_out, ny_out)
        xy_std_after = compute_normal_xy_std(packed, valid_mask)

    hf_out_map = np.abs(nx_out - _box_blur_3x3(nx_out)) + np.abs(ny_out - _box_blur_3x3(ny_out))
    hf_out = float(hf_out_map[mask].mean() if mask is not None else hf_out_map.mean())
    hf_drop_pct = (1.0 - hf_out / max(hf_in, 1e-6)) * 100.0 if hf_in > 1e-6 else 0.0

    return packed, {
        "normal_xy_std_before": round(xy_std_before, 2),
        "normal_xy_std_after": round(xy_std_after, 2),
        "normal_hf_drop_pct": round(hf_drop_pct, 1),
        "normal_second_bilateral_pass": second_pass,
        "normal_gain_damped": round(gain_damped, 4),
    }


def compute_curvature_cavity(
    nrm_dx: np.ndarray,
    ao: np.ndarray,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """
    Notch B Stage 2 helper: Derive tangent-space curvature & AO cavity masks from DirectX -Y normal.
    In DirectX image coordinates (col=+X right, row=+Y down), divergence dNx/dcol + dNy/drow is
    positive on convex ridges and negative in concave crevices.
    """
    nx = (nrm_dx[..., 0] * 2.0 - 1.0).astype(np.float32)
    ny = (nrm_dx[..., 1] * 2.0 - 1.0).astype(np.float32)

    pnx = np.pad(nx, ((0, 0), (1, 1)), mode="edge")
    pny = np.pad(ny, ((1, 1), (0, 0)), mode="edge")
    dnx_dx = 0.5 * (pnx[:, 2:] - pnx[:, :-2])
    dny_dy = 0.5 * (pny[2:, :] - pny[:-2, :])

    div = dnx_dx + dny_dy
    div_smooth = 0.45 * div + 0.55 * _box_blur_3x3(div)
    curv = np.tanh(div_smooth * 2.2).astype(np.float32)

    ridge = np.clip(np.maximum(0.0, curv) * (0.35 + 0.65 * ao), 0.0, 1.0).astype(np.float32)
    cavity = np.clip((1.0 - ao) * 0.70 + np.maximum(0.0, -curv) * 0.50, 0.0, 1.0).astype(np.float32)
    return curv, ridge, cavity


def apply_curvature_cavity_albedo(
    rgb_srgb: np.ndarray,
    ridge: np.ndarray,
    cavity: np.ndarray,
    edge_wear_strength: float = 0.06,
    crevice_darken_strength: float = 0.14,
) -> np.ndarray:
    """
    Notch B Stage 2: Subtle oil-painted warm edge wear (+4-8% convex ridges) and cool-pigment
    crevice darkening (-10-18% concave crevices). Strictly naturalistic, never comic ink outlines.
    """
    lin = srgb_to_linear(rgb_srgb)
    ew = float(np.clip(edge_wear_strength, 0.0, 0.10))
    cd = float(np.clip(crevice_darken_strength, 0.0, 0.20))

    # Subtle warm highlight lift on exposed convex bevels
    warm_wear = np.array([1.04, 1.02, 0.96], dtype=np.float32)[None, None, :]
    lin = lin * (1.0 + ridge[..., None] * ew * warm_wear)

    # Cool Prussian-slate/umber shadow pigment bias in crevices (never black outline)
    cool_pigment = np.array([0.84, 0.88, 0.96], dtype=np.float32)[None, None, :]
    dark_factor = np.clip(1.0 - cavity[..., None] * cd, 1.0 - cd, 1.0)
    # Shift hue gently cool as crevice deepens
    crevice_tint = 1.0 - cavity[..., None] * (1.0 - cool_pigment) * 0.35
    lin = np.clip(lin * dark_factor * crevice_tint, 0.0, 1.0)
    return linear_to_srgb(lin)


def calibrate_albedo(
    rgb_srgb: np.ndarray,
    cfg: dict,
    valid_mask: Optional[np.ndarray] = None,
) -> tuple[np.ndarray, dict]:
    """
    Calibrate albedo saturation/gain and enforce Layer 1 sRGB luminance ceiling & floor
    apples-to-apples (fixes linear-vs-sRGB comparison bug).
    """
    mask = valid_mask if (valid_mask is not None and valid_mask.any()) else None
    srgb_luma_before_map = compute_luma(rgb_srgb)
    mean_srgb_before = float(srgb_luma_before_map[mask].mean() if mask is not None else srgb_luma_before_map.mean())

    lin = srgb_to_linear(rgb_srgb)
    luma_lin = compute_luma(lin)
    mean_lin_before = float(luma_lin[mask].mean() if mask is not None else luma_lin.mean())

    # Saturation & gain in linear space
    lin = luma_lin[..., None] + (lin - luma_lin[..., None]) * float(cfg.get("albedo_sat", 1.0))
    lin = np.clip(lin * float(cfg.get("albedo_gain", 1.0)), 0.0, 1.0)

    # Optional Layer 1 HSV saturation ceiling (prevents neon/candy hues)
    hsv_sat_max = float(cfg.get("hsv_sat_max", 1.0))
    if hsv_sat_max < 0.99:
        tmp_srgb = linear_to_srgb(lin)
        cmax = tmp_srgb.max(axis=-1)
        cmin = tmp_srgb.min(axis=-1)
        sat = np.where(cmax > 1e-4, (cmax - cmin) / np.maximum(cmax, 1e-4), 0.0)
        mean_sat = float(sat[mask].mean() if mask is not None else sat.mean())
        if mean_sat > hsv_sat_max and mean_sat > 1e-5:
            sat_scale = hsv_sat_max / mean_sat
            luma_now = compute_luma(lin)
            lin = np.clip(luma_now[..., None] + (lin - luma_now[..., None]) * sat_scale, 0.0, 1.0)

    # Apples-to-apples sRGB luminance ceiling & floor (from Layer 1 anchors)
    srgb_max = float(cfg.get("albedo_max_luma", 0.85))
    srgb_min = float(cfg.get("albedo_min_luma", 0.0))

    clamped = False
    lifted = False
    out_srgb = linear_to_srgb(lin)
    srgb_luma_map = compute_luma(out_srgb)
    mean_srgb_after = float(srgb_luma_map[mask].mean() if mask is not None else srgb_luma_map.mean())

    # 2-pass linear scaling guarantees exact convergence on mean sRGB luminance even on high-contrast maps
    if mean_srgb_after > srgb_max and mean_srgb_after > 1e-5:
        for _ in range(3):
            if mean_srgb_after <= srgb_max + 1e-4:
                break
            lin_target = float(srgb_to_linear(srgb_max))
            lin_cur = max(float(srgb_to_linear(mean_srgb_after)), 1e-6)
            scale = lin_target / lin_cur
            lin = np.clip(lin * scale, 0.0, 1.0)
            out_srgb = linear_to_srgb(lin)
            srgb_luma_map = compute_luma(out_srgb)
            mean_srgb_after = float(srgb_luma_map[mask].mean() if mask is not None else srgb_luma_map.mean())
        clamped = True
    elif srgb_min > 0.0 and 0.01 < mean_srgb_after < srgb_min:
        for _ in range(3):
            if mean_srgb_after >= srgb_min - 1e-4:
                break
            lin_target = float(srgb_to_linear(srgb_min))
            lin_cur = max(float(srgb_to_linear(mean_srgb_after)), 1e-6)
            scale = min(3.0, lin_target / lin_cur)
            lin = np.clip(lin * scale, 0.0, 1.0)
            out_srgb = linear_to_srgb(lin)
            srgb_luma_map = compute_luma(out_srgb)
            mean_srgb_after = float(srgb_luma_map[mask].mean() if mask is not None else srgb_luma_map.mean())
        lifted = True

    luma_lin_after = compute_luma(lin)
    mean_lin_after = float(luma_lin_after[mask].mean() if mask is not None else luma_lin_after.mean())

    return out_srgb, {
        "mean_srgb_luma_before": round(mean_srgb_before, 4),
        "mean_srgb_luma_after": round(mean_srgb_after, 4),
        "srgb_luma_min": round(srgb_min, 4),
        "srgb_luma_max": round(srgb_max, 4),
        "mean_linear_luma_before": round(mean_lin_before, 4),
        "mean_linear_luma_after": round(mean_lin_after, 4),
        "ceiling_clamped": clamped,
        "floor_lifted": lifted,
    }


def calibrate_arm_notch_b(
    ao: np.ndarray,
    rough: np.ndarray,
    metal: np.ndarray,
    cfg: dict,
    ridge: Optional[np.ndarray] = None,
    cavity: Optional[np.ndarray] = None,
    valid_mask: Optional[np.ndarray] = None,
    has_metal_input: bool = True,
    style: str = "notch_b",
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """
    Notch B Stage 3: Grouped roughness contrast curve clamped strictly to Layer 1 class bands
    (preserving internal variation when shifting glossy bakes into matte bands) + stray-metallic
    suppression on non-metals.
    """
    mask = valid_mask if (valid_mask is not None and valid_mask.any()) else None
    r_min = float(cfg["roughness_min"])
    r_max = float(cfg["roughness_max"])
    span = max(r_max - r_min, 1e-4)

    ao_out = np.clip(ao.astype(np.float32), 0.0, 1.0)
    r = (rough.astype(np.float32) * float(cfg.get("roughness_scale", 1.0)) + float(cfg.get("roughness_bias", 0.0)))

    if style == "notch_b":
        # Reinforce fine normal-derived crevices in AO without washing out Cycles AO
        if cavity is not None:
            extra_cav = np.clip(cavity - (1.0 - ao_out) * 0.70, 0.0, 1.0)
            ao_out = np.clip(ao_out * (1.0 - 0.12 * extra_cav), 0.0, 1.0)

        # If source roughness distribution falls outside the Layer 1 class band (e.g. glossy 0.67
        # Meshy cloth that belongs in 0.78-0.96 matte linen), remap smoothly into the class band
        # so broad matte planes keep fold/seam variation rather than clipping flat to r_min.
        r_vals = r[mask] if mask is not None else r.ravel()
        r_mean = float(r_vals.mean())
        p05 = float(np.percentile(r_vals, 5))
        p95 = float(np.percentile(r_vals, 95))
        if r_mean < r_min + 0.15 * span or r_mean > r_max - 0.15 * span or p05 < r_min - 0.05 or p95 > r_max + 0.05:
            p02 = float(np.percentile(r_vals, 2))
            p98 = float(np.percentile(r_vals, 98))
            src_span = p98 - p02
            if src_span > 1e-3:
                t = np.clip((r - p02) / src_span, 0.0, 1.0)
                r = (r_min + 0.08 * span) + t * (0.84 * span)
            else:
                r = np.full_like(r, r_min + 0.50 * span)

        # Subtle physical crevice/ridge roughness separation (crevices matte, rubbed ridges crisper)
        if cavity is not None:
            r = r + cavity * (0.06 * span / 0.25)
        if ridge is not None:
            r = r - ridge * (0.035 * span / 0.25)

        # Grouped roughness S-curve contrast around class midpoint (broad matte planes vs wear highlights)
        u = np.clip((r - r_min) / span, 0.0, 1.0)
        smooth_u = u * u * (3.0 - 2.0 * u)
        u_grouped = u + 0.30 * (smooth_u - u)
        r = r_min + u_grouped * span

    r_out = np.clip(r, r_min, r_max).astype(np.float32)

    # Metallic calibration & strict stray-metallic suppression on non-metals
    m_max_cfg = float(cfg.get("metallic_max", 1.0))
    if m_max_cfg <= 0.01:
        # Non-metal Layer 1 class (cloth, leather, stone, timber, turf, creature hide)
        m_out = np.zeros_like(metal, dtype=np.float32)
    else:
        m = np.clip(
            metal.astype(np.float32) * float(cfg.get("metallic_scale", 1.0)) + float(cfg.get("metallic_bias", 0.0)),
            0.0,
            1.0,
        )
        m_floor = float(cfg.get("metallic_floor", 0.0))
        if m_floor > 0.0:
            if not has_metal_input:
                m = np.full_like(m, m_floor, dtype=np.float32)
            else:
                m = np.where(m > 0.25, np.maximum(m, m_floor), np.where(m < 0.08, 0.0, m))
        m_out = np.clip(m, 0.0, m_max_cfg).astype(np.float32)

    return ao_out, r_out, m_out


def normalize_emissive_mask(emissive_srgb: np.ndarray, threshold: float = 0.04) -> np.ndarray:
    """Threshold dark compression floor to pure black while preserving clean emissive color cores."""
    em = np.clip(emissive_srgb.astype(np.float32), 0.0, 1.0)
    peak = em.max(axis=-1)
    # Soft knee ramp from threshold to threshold * 2.5 to avoid jagged binary fringes
    gain = np.clip((peak - threshold) / max(threshold * 1.5, 1e-4), 0.0, 1.0)
    out = np.where(peak[..., None] < threshold, 0.0, em * gain[..., None])
    return np.clip(out, 0.0, 1.0).astype(np.float32)


def apply_notch_b_maps(
    albedo_srgb: np.ndarray,
    normal_dx: np.ndarray,
    ao: np.ndarray,
    rough: np.ndarray,
    metal: np.ndarray,
    cfg: dict,
    valid_mask: Optional[np.ndarray] = None,
    has_metal_input: bool = True,
    style: str = "notch_b",
) -> tuple[np.ndarray, np.ndarray, np.ndarray, np.ndarray, np.ndarray, dict]:
    """
    Shared pure-numpy entry point used by both pack_pbr.py CLI and bake_meshy_golden.py --notch-b.
    Runs Notch B 60/30/10 normal calming, curvature/cavity pigment pass, Layer 1 sRGB albedo
    calibration, grouped roughness clamping, and stray-metallic suppression.
    """
    nrm_out = normal_dx.astype(np.float32)
    nrm_stats: dict = {
        "normal_xy_std_before": round(compute_normal_xy_std(nrm_out, valid_mask), 2),
        "normal_xy_std_after": round(compute_normal_xy_std(nrm_out, valid_mask), 2),
    }
    ridge = None
    cavity = None
    albedo_work = albedo_srgb.astype(np.float32)

    if style == "notch_b":
        nrm_out, nrm_stats = calm_normals_notch_b(
            nrm_out,
            valid_mask=valid_mask,
            micro_attenuation=float(cfg.get("normal_micro_attenuation", 0.45)),
            target_max_xy_std=float(cfg.get("normal_target_max_xy_std", 40.0)),
        )
        _, ridge, cavity = compute_curvature_cavity(nrm_out, ao.astype(np.float32))
        albedo_work = apply_curvature_cavity_albedo(albedo_work, ridge, cavity)

    albedo_out, luma_stats = calibrate_albedo(albedo_work, cfg, valid_mask=valid_mask)
    ao_out, rough_out, metal_out = calibrate_arm_notch_b(
        ao,
        rough,
        metal,
        cfg,
        ridge=ridge,
        cavity=cavity,
        valid_mask=valid_mask,
        has_metal_input=has_metal_input,
        style=style,
    )

    mask = valid_mask if (valid_mask is not None and valid_mask.any()) else None
    r_v = rough_out[mask] if mask is not None else rough_out.ravel()
    m_v = metal_out[mask] if mask is not None else metal_out.ravel()
    ao_v = ao_out[mask] if mask is not None else ao_out.ravel()

    stats = {
        **luma_stats,
        **nrm_stats,
        "mean_ao": round(float(ao_v.mean()), 4),
        "mean_roughness": round(float(r_v.mean()), 4),
        "std_roughness": round(float(r_v.std()), 4),
        "mean_metallic": round(float(m_v.mean()), 4),
        "metallic_max": int(np.round(m_v.max() * 255.0)),
    }
    return albedo_out, nrm_out, ao_out, rough_out, metal_out, stats


def main() -> int:
    ap = argparse.ArgumentParser(description="Ashen Spire UE 5.9 PBR Calibrator & ARM Packer (Notch B 60/30/10)")
    ap.add_argument("--in-dir", type=Path, help="Input directory to auto-discover PBR maps")
    ap.add_argument("--out-dir", type=Path, required=True, help="Output directory for packed UE5 textures")
    ap.add_argument("--name", type=str, required=True, help="Asset texture suffix (outputs T_Ashen_<Name>_D/N/ARM.png)")
    ap.add_argument("--preset", choices=sorted(PRESETS.keys()), default="raw", help="Lumen calibration preset")
    ap.add_argument("--material-class", type=str, default=None,
                    help="Explicit Layer 1 anchor key from Floor1_ArtDirection_Presets.json (overrides preset anchor mapping)")
    ap.add_argument("--style", choices=["notch_b", "legacy"], default="notch_b",
                    help="Stylization pass: notch_b (default 60/30/10 calming+cavity+grouped roughness) or legacy")
    ap.add_argument("--anchors-json", type=Path, default=None,
                    help="Optional path to Floor1_ArtDirection_Presets.json")
    ap.add_argument("--normal-format", choices=["auto", "opengl", "directx"], default="auto",
                    help="Source normal Y orientation (UE5 expects directx; opengl flips G channel)")
    ap.add_argument("--size", type=int, default=2048, help="Target square resolution (0 = keep source)")
    ap.add_argument("--albedo", type=Path)
    ap.add_argument("--normal", type=Path)
    ap.add_argument("--roughness", type=Path)
    ap.add_argument("--metallic", type=Path)
    ap.add_argument("--ao", type=Path)
    ap.add_argument("--arm", type=Path)
    ap.add_argument("--emissive", type=Path, help="Optional emissive mask image (outputs T_Ashen_<Name>_E.png)")
    args = ap.parse_args()

    in_dir = args.in_dir
    albedo_p = args.albedo or (find_map(in_dir, "albedo") if in_dir else None)
    normal_p = args.normal or (find_map(in_dir, "normal") if in_dir else None)
    arm_p = args.arm or (find_map(in_dir, "arm") if in_dir else None)
    rough_p = args.roughness or (find_map(in_dir, "roughness") if in_dir else None)
    metal_p = args.metallic or (find_map(in_dir, "metallic") if in_dir else None)
    ao_p = args.ao or (find_map(in_dir, "ao") if in_dir else None)
    emissive_p = args.emissive or (find_map(in_dir, "emissive") if in_dir else None)

    if albedo_p is None:
        print(json.dumps({"status": "FAIL", "error": "No albedo/basecolor texture found"}))
        return 1

    size = args.size if args.size > 0 else None
    cfg = resolve_preset_config(args.preset, material_class=args.material_class, anchors_path=args.anchors_json)
    args.out_dir.mkdir(parents=True, exist_ok=True)

    albedo_raw = load_rgb(albedo_p, size)
    h, w, _ = albedo_raw.shape

    # Normal map (flip G if OpenGL -> DirectX for UE 5.9)
    flipped_normal = False
    if normal_p is not None:
        nrm = load_rgb(normal_p, size)
        lname = normal_p.name.lower()
        if args.normal_format == "opengl" or (
            args.normal_format == "auto" and ("_dx" not in lname and "directx" not in lname)
        ):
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
        has_metal_input = True
    else:
        ao = load_gray(ao_p, (h, w), 1.0)
        rough = load_gray(rough_p, (h, w), 0.55)
        metal = load_gray(metal_p, (h, w), 0.0)
        has_metal_input = (metal_p is not None or arm_p is not None)

    # Auto-detect valid UV texels when normal map has empty flat UV gutters (prevents gutter from skewing percentiles)
    valid_mask = None
    if normal_p is not None:
        non_flat = (
            np.abs(nrm[..., 0] - 0.5) + np.abs(nrm[..., 1] - 0.5) + np.abs(nrm[..., 2] - 1.0)
        ) > 0.015
        cov = float(non_flat.mean())
        if 0.10 < cov < 0.995:
            valid_mask = non_flat

    albedo_cal, nrm_out, ao_out, rough_out, metal_out, stats = apply_notch_b_maps(
        albedo_raw,
        nrm,
        ao,
        rough,
        metal,
        cfg,
        valid_mask=valid_mask,
        has_metal_input=has_metal_input,
        style=args.style,
    )
    arm_out = np.stack([ao_out, rough_out, metal_out], axis=-1)

    prefix = f"T_Ashen_{args.name}"
    out_d = args.out_dir / f"{prefix}_D.png"
    out_n = args.out_dir / f"{prefix}_N.png"
    out_arm = args.out_dir / f"{prefix}_ARM.png"

    save_rgb(albedo_cal, out_d)
    save_rgb(nrm_out, out_n)
    save_rgb(arm_out, out_arm)

    outputs = {
        "D": str(out_d),
        "N": str(out_n),
        "ARM": str(out_arm),
    }

    if emissive_p is not None:
        em_raw = load_rgb(emissive_p, size)
        em_out = normalize_emissive_mask(em_raw)
        out_e = args.out_dir / f"{prefix}_E.png"
        save_rgb(em_out, out_e)
        outputs["E"] = str(out_e)
        stats["emissive_active_pct"] = round(float((em_out.max(axis=-1) > 0.01).mean() * 100.0), 3)

    report = {
        "status": "PASS",
        "preset": args.preset,
        "material_class": cfg.get("material_class"),
        "style": args.style,
        "resolution": [w, h],
        "normal_flipped_to_directx": flipped_normal,
        "inputs": {
            "albedo": str(albedo_p),
            "normal": str(normal_p) if normal_p else None,
            "roughness": str(rough_p) if rough_p else None,
            "metallic": str(metal_p) if metal_p else None,
            "ao": str(ao_p) if ao_p else None,
            "arm": str(arm_p) if arm_p else None,
            "emissive": str(emissive_p) if emissive_p else None,
        },
        "outputs": outputs,
        "stats": stats,
    }
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
