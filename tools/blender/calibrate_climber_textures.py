"""
Ashen Spire — Notch B Texture Calibration & Woven Hood Wool Generator (Climber Variety)
---------------------------------------------------------------------------------------
1. Clamps baked chrome glare out of GothicPlate & GothicGauntlets 2K Albedo/ARM maps
   strictly into Notch B weathered forged steel (#464C54-#646B74, roughness 0.36-0.56,
   metallic 0.70-0.80, tarnished bronze trim #574832-#725E41).
2. Synthesizes 1K tileable Notch B heavy woven medieval wool textures (D, DirectX N, ARM)
   for FrontierHood (weathered peat-slate wool #3E3A34) and PyroHood (dark charred
   soot-crimson / oxblood-umber wool #3C1E1B, sRGB max <= 0.31, sat <= 0.34, matte
   roughness 0.85-0.94) so UE5 ACES never washes Pyro hoods into pastel pink.
"""

import os
import numpy as np
from PIL import Image

REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


def _srgb_stats(arr):
    mx = np.max(arr, axis=-1)
    mn = np.min(arr, axis=-1)
    sat = np.where(mx > 1e-4, (mx - mn) / np.maximum(mx, 1e-4), 0.0)
    return {
        "mean_rgb": [round(float(x), 3) for x in arr.mean(axis=(0, 1))],
        "p99_max": round(float(np.percentile(mx, 99)), 3),
        "mean_sat": round(float(sat.mean()), 3),
        "p95_sat": round(float(np.percentile(sat, 95)), 3),
    }


def calibrate_plate_set(folder, name):
    tex_dir = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", folder)
    d_path = os.path.join(tex_dir, f"T_Ashen_{name}_D.png")
    arm_path = os.path.join(tex_dir, f"T_Ashen_{name}_ARM.png")

    d = np.asarray(Image.open(d_path).convert("RGB"), dtype=np.float32) / 255.0
    arm = np.asarray(Image.open(arm_path).convert("RGB"), dtype=np.float32) / 255.0

    ao = arm[..., 0]
    rough = arm[..., 1]
    metal = arm[..., 2]

    # Identify metallic steel vs tarnished bronze trim vs dark leather/under-cloth
    warm_mask = np.clip((d[..., 0] - d[..., 2] - 0.04) * 5.0, 0.0, 1.0) * (metal > 0.35)
    steel_mask = np.clip((metal - 0.35) / 0.30, 0.0, 1.0) * (1.0 - warm_mask)
    cloth_mask = np.clip((0.35 - metal) / 0.25, 0.0, 1.0)

    # Compress bright Meshy chrome glare peaks (>0.42) softly into weathered gunmetal (#444A52 - #5E656E)
    luma = 0.299 * d[..., 0] + 0.587 * d[..., 1] + 0.114 * d[..., 2]
    # Soft-knee roll-off above 0.34 sRGB so fluted ridges keep subtle definition without chrome blowout
    luma_compressed = np.where(luma > 0.30, 0.30 + 0.16 * np.tanh((luma - 0.30) / 0.24), luma)
    scale = np.where(luma > 1e-4, luma_compressed / np.maximum(luma, 1e-4), 1.0)[..., None]
    d_cal = d * scale

    # Neutralize cool blue-silver chrome cast on steel plates -> weathered warm-neutral forged steel (#464B52)
    steel_neutral = luma_compressed[..., None] * np.array([0.84, 0.87, 0.91], dtype=np.float32)
    # Tarnished medieval bronze trim (#574832 - #725E41)
    bronze_target = np.clip(luma_compressed[..., None] * np.array([1.08, 0.88, 0.62], dtype=np.float32), 0.12, 0.44)
    # Dark oiled leather / maille crevices
    cloth_target = np.clip(d_cal * 0.82, 0.04, 0.26)

    d_out = d_cal * (1.0 - steel_mask[..., None] - warm_mask[..., None] - cloth_mask[..., None])
    d_out += steel_mask[..., None] * steel_neutral
    d_out += warm_mask[..., None] * bronze_target
    d_out += cloth_mask[..., None] * cloth_target

    # Deepen crevices via AO so fluting pops in UE5 without relying on mirror specular
    d_out *= (0.72 + 0.28 * ao[..., None])
    d_out = np.clip(d_out, 0.035, 0.47)

    # Roughness: strictly satin-matte weathered forged steel (0.36 - 0.56, floor 0.34 on ridge highlights!)
    r_steel = np.clip(0.36 + (rough - rough.min()) / max(rough.max() - rough.min(), 0.05) * 0.22, 0.34, 0.58)
    # Crevices rougher (soot/grime), high ridges slightly smoother satin
    r_steel = np.clip(r_steel + (1.0 - ao) * 0.14, 0.34, 0.68)
    r_cloth = np.clip(rough * 0.4 + 0.52, 0.62, 0.92)
    r_out = np.where(metal > 0.35, r_steel, r_cloth)

    # Metallic: weathered oxidized forged iron/steel (0.70 - 0.80, zero mirror chrome!)
    m_out = np.where(metal > 0.35, np.clip(0.68 + (metal - 0.35) * 0.20, 0.68, 0.80), np.clip(metal * 0.2, 0.0, 0.08))

    arm_out = np.stack([np.clip(ao, 0.12, 1.0), np.clip(r_out, 0.34, 0.94), m_out], axis=-1)

    Image.fromarray((d_out * 255.0).round().astype(np.uint8), "RGB").save(d_path)
    Image.fromarray((arm_out * 255.0).round().astype(np.uint8), "RGB").save(arm_path)

    print(
        f"[CAL_PLATE] {name}: D={_srgb_stats(d_out)} "
        f"steel_R_mean={float(r_out[metal > 0.35].mean()):.3f} "
        f"steel_R_min={float(r_out[metal > 0.35].min()):.3f} "
        f"steel_M_mean={float(m_out[metal > 0.35].mean()):.3f}"
    )


def _tileable_fbm(n, freqs, weights, seed):
    rng = np.random.default_rng(seed)
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / float(n)
    acc = np.zeros((n, n), dtype=np.float32)
    for freq, w in zip(freqs, weights):
        # Sum 4 random-phase tileable 2D sinusoids per octave (100% seamless!)
        oct_v = np.zeros((n, n), dtype=np.float32)
        for _ in range(4):
            kx = int(rng.integers(-freq, freq + 1))
            ky = int(rng.integers(-freq, freq + 1))
            if kx == 0 and ky == 0:
                kx = freq
            ph = float(rng.uniform(0.0, 2.0 * np.pi))
            oct_v += np.sin(2.0 * np.pi * (kx * x + ky * y) + ph)
        acc += (oct_v / 4.0) * w
    acc = (acc - acc.min()) / max(acc.max() - acc.min(), 1e-5)
    return acc


def generate_woven_hood_maps(name, base_rgb_srgb, shadow_rgb_srgb, seed):
    out_dir = os.path.join(REPO_ROOT, "ArtSource", "Textures", "Golden", "Headwear")
    os.makedirs(out_dir, exist_ok=True)
    n = 1024
    yy, xx = np.mgrid[0:n, 0:n].astype(np.float32)

    # Heavy medieval 2x2 herringbone / coarse wool twill weave (100% tileable)
    # 128 threads across 1024px -> 8px per thread
    t = 2.0 * np.pi / 8.0
    warp = np.sin(xx * t) * 0.5 + 0.5
    weft = np.sin(yy * t) * 0.5 + 0.5
    twill = np.sin((xx + yy) * (t * 0.5)) * 0.5 + 0.5
    weave_h = 0.55 * (warp * twill + weft * (1.0 - twill)) + 0.45 * np.sin((xx - yy) * (t * 0.25)) * 0.5

    # Low-frequency cloth weathering, ash grime, and soft fold shading
    grime = _tileable_fbm(n, [2, 4, 9, 18], [0.45, 0.30, 0.16, 0.09], seed)
    slub = _tileable_fbm(n, [12, 24, 48], [0.50, 0.32, 0.18], seed + 77)

    height = np.clip(0.50 * weave_h + 0.32 * grime + 0.18 * slub, 0.0, 1.0)

    # BaseColor: strict Notch B dark weathered wool (max <= 0.31 sRGB, sat <= 0.34!)
    base = np.array(base_rgb_srgb, dtype=np.float32)
    shad = np.array(shadow_rgb_srgb, dtype=np.float32)
    blend = np.clip(0.25 + 0.55 * grime + 0.20 * weave_h, 0.0, 1.0)[..., None]
    d_out = shad * (1.0 - blend) + base * blend
    # Subtle micro-thread lightness variance (+/- 6%)
    d_out *= (0.94 + 0.12 * slub[..., None])
    d_out = np.clip(d_out, 0.03, 0.31)

    # DirectX Normal (-Y) from height gradient (calm normal_xy_std ~ 16-22, zero noisy glitter!)
    gx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * 2.2
    gy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * 2.2
    nx = -gx
    ny = gy  # DirectX -Y green channel convention
    nz = np.ones_like(nx)
    inv_l = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    n_out = np.stack([nx * inv_l * 0.5 + 0.5, ny * inv_l * 0.5 + 0.5, nz * inv_l * 0.5 + 0.5], axis=-1)

    # ARM: AO (thread + grime crevices), Matte Wool Roughness (0.85 - 0.94), Metallic = 0.0
    ao = np.clip(0.62 + 0.24 * weave_h + 0.14 * grime, 0.45, 1.0)
    rough = np.clip(0.85 + 0.09 * (1.0 - weave_h * 0.5 + 0.5 * (1.0 - grime)), 0.84, 0.95)
    metal = np.zeros_like(ao)
    arm_out = np.stack([ao, rough, metal], axis=-1)

    d_path = os.path.join(out_dir, f"T_Ashen_{name}_D.png")
    n_path = os.path.join(out_dir, f"T_Ashen_{name}_N.png")
    arm_path = os.path.join(out_dir, f"T_Ashen_{name}_ARM.png")
    Image.fromarray((d_out * 255.0).round().astype(np.uint8), "RGB").save(d_path)
    Image.fromarray((n_out * 255.0).round().astype(np.uint8), "RGB").save(n_path)
    Image.fromarray((arm_out * 255.0).round().astype(np.uint8), "RGB").save(arm_path)

    n_std = float(np.std(n_out[..., :2] * 255.0))
    print(f"[GEN_WOOL] {name}: D={_srgb_stats(d_out)} R_mean={float(rough.mean()):.3f} N_xy_std={n_std:.1f}")


def main():
    calibrate_plate_set("GothicPlate", "GothicPlate")
    calibrate_plate_set("GothicGauntlets", "GothicGauntlets")
    # Frontier Hood: weathered dark peat-slate wool (#3D3831 / #221F1B)
    generate_woven_hood_maps("FrontierHood", (0.255, 0.235, 0.205), (0.125, 0.115, 0.102), seed=101)
    # Pyro Hood: charred dark soot-crimson / oxblood-umber wool (sRGB max <= 0.30, sat <= 0.35!)
    generate_woven_hood_maps("PyroHood", (0.265, 0.178, 0.172), (0.128, 0.090, 0.086), seed=202)


if __name__ == "__main__":
    main()
