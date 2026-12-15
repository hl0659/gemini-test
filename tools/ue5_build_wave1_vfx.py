"""Wave 1 #7 (Item 38): Notch B Combat VFX Asset Authoring Pipeline.

Deterministic $0 authoring pipeline (no C++ edits, no .umap edits, no M_AshenMaster/M_AshenCharacter edits).
Generates procedural Notch B PBR textures (numpy + PIL), imports them into UE 5.9, builds
Deferred Decal + Niagara Sprite materials, and constructs/compiles 6 multi-emitter Notch B
Niagara systems via UE 5.9's NiagaraToolset_System API:

  Niagara Systems (/Game/Art/VFX/Niagara/):
    - NS_Ashen_Fireball_Trail       (warm 2400K flame + dark charcoal soot + ember sparks)
    - NS_Ashen_Fireball_Impact      (concussive fireburst + billowing soot + scatter embers)
    - NS_Ashen_Cinderball_Trail     (smoked crimson-ember + dirty ash-soot + jagged cinders)
    - NS_Ashen_Cinderball_Impact    (punchy cinder burst + dense ash puff + flying cinders)
    - NS_Ashen_Shaman_Cast          (smoked ember-amber/crimson ritual flame + soot + cinders, zero magenta)
    - NS_Ashen_GroundSlam_Impact    (dark-slate rock chunks w/ collision + damp-stone dust + shockwave gravel)

  Deferred Decal Materials (/Game/Art/VFX/Materials/):
    - M_Decal_Scorch_Mark           (radial soot-blackened stone + cooling ember center rim, matte roughness)
    - M_Decal_GroundSlam_Crack      (radial shattered-stone fractures + normal relief + recessed AO)

  Sprite Materials (/Game/Art/VFX/Materials/):
    - M_AshenVFX_NotchB_Flame       (4K 8x8 Mantaflow flipbook w/ warm blackbody ramp + DepthFade)
    - M_AshenVFX_NotchB_SootSmoke   (4x4 self-shadowed billowing charcoal soot puffs + DepthFade)
    - M_AshenVFX_StoneDust          (4x4 lit volumetric weathered limestone-slate stone dust + DepthFade)
    - M_AshenVFX_RockChunk          (4x4 Masked DefaultLit jagged dark-slate stone fragments)
    - M_AshenVFX_CinderFleck        (4x4 jagged glowing ember shards)

Usage (headless, zero visible UE windows):
  UnrealEditor-Cmd.exe AshenSpire.uproject -ExecutePythonScript=tools/ue5_build_wave1_vfx.py
      -Unattended -NoSplash -NoSound -NullRHI -RenderOffscreen -stdout -FullStdOutLogOutput
"""
from __future__ import annotations

import json
import math
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ashen_paths import REPO_ROOT, repo_path  # noqa: E402

try:
    import numpy as np
    from PIL import Image
    HAS_NUMPY_PIL = True
except ImportError:
    np = None
    Image = None
    HAS_NUMPY_PIL = False

TEX_PKG = "/Game/Art/VFX/Textures"
MAT_PKG = "/Game/Art/VFX/Materials"
NIA_PKG = "/Game/Art/VFX/Niagara"

MANTAFLOW_FIRE_TEX = "/Game/Art/Textures/VFX/T_Ashen_VFX_TorchFire_4K_8x8"
MANTAFLOW_SMOKE_TEX = "/Game/Art/Textures/VFX/T_Ashen_VFX_TorchSmoke_2K_8x8"

TPL_FOUNTAIN = "/Niagara/DefaultAssets/Templates/Emitters/Fountain"
TPL_OMNI_BURST = "/Niagara/DefaultAssets/Templates/Emitters/OmnidirectionalBurst"
TPL_DIR_BURST = "/Niagara/DefaultAssets/Templates/Emitters/DirectionalBurst"

MOD_CURL_NOISE = "/Niagara/Modules/Update/Forces/V2/CurlNoiseForce"
MOD_SCALE_SIZE = "/Niagara/Modules/Update/Size/ScaleSpriteSize"
MOD_SPRITE_ROT_RATE = "/Niagara/Modules/Update/Orientation/SpriteRotationRate"
MOD_COLLISION = "/Niagara/Modules/Collision/Collision"


# ---------------------------------------------------------------------------
# 1. Deterministic $0 Procedural Notch B Texture Suite (numpy + PIL)
# ---------------------------------------------------------------------------
def _smoothstep(edge0: float, edge1: float, x: np.ndarray) -> np.ndarray:
    t = np.clip((x - edge0) / max(1e-6, (edge1 - edge0)), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def _value_noise_2d(h: int, w: int, freq_y: int, freq_x: int, rng: np.random.Generator) -> np.ndarray:
    grid = rng.random((freq_y, freq_x), dtype=np.float32)
    ys = np.linspace(0.0, freq_y, h, endpoint=False, dtype=np.float32)
    xs = np.linspace(0.0, freq_x, w, endpoint=False, dtype=np.float32)
    yi = np.floor(ys).astype(np.int32)
    xi = np.floor(xs).astype(np.int32)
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


def _fbm(h: int, w: int, base_freq: int, octaves: int, rng: np.random.Generator, persistence: float = 0.52) -> np.ndarray:
    acc = np.zeros((h, w), dtype=np.float32)
    amp = 1.0
    norm = 0.0
    freq = base_freq
    for _ in range(octaves):
        acc += amp * _value_noise_2d(h, w, freq, freq, rng)
        norm += amp
        amp *= persistence
        freq *= 2
    return acc / max(1e-6, norm)


def _save_png(arr_01: np.ndarray, path: Path) -> None:
    arr = np.clip(arr_01 * 255.0 + 0.5, 0.0, 255.0).astype(np.uint8)
    mode = "RGBA" if arr.shape[2] == 4 else "RGB"
    Image.fromarray(arr, mode=mode).save(path, compress_level=6)


def _generate_scorch_textures(out_dir: Path) -> tuple[Path, Path]:
    size = 1024
    rng = np.random.default_rng(3801)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    u = (x + 0.5) / size - 0.5
    v = (y + 0.5) / size - 0.5
    r = np.sqrt(u * u + v * v)
    ang = np.arctan2(v, u)

    n_coarse = _fbm(size, size, 6, 4, rng, 0.55)
    n_fine = _fbm(size, size, 24, 4, rng, 0.52)

    ang_norm = (ang + math.pi) / (2.0 * math.pi)
    ray_1d = np.zeros(size, dtype=np.float32)
    for k, amp in [(9, 0.35), (17, 0.28), (31, 0.22), (53, 0.15)]:
        phase = float(rng.random() * 2.0 * math.pi)
        ray_1d += amp * (0.5 + 0.5 * np.sin(np.linspace(0, 2 * math.pi * k, size, endpoint=False) + phase))
    ray_idx = np.clip((ang_norm * size).astype(np.int32), 0, size - 1)
    rays = ray_1d[ray_idx]

    r_warp = r + (n_coarse - 0.5) * 0.13 + (n_fine - 0.5) * 0.045 - (rays - 0.45) * 0.095
    outer_env = 1.0 - _smoothstep(0.32, 0.455, r)
    soot_mask = (1.0 - _smoothstep(0.08, 0.40, r_warp)) * outer_env
    fringe_break = _smoothstep(0.18, 0.72, n_fine + soot_mask * 0.65)
    alpha = np.clip(soot_mask * (0.55 + 0.45 * fringe_break) * 1.15, 0.0, 1.0)
    alpha = np.where(r >= 0.465, 0.0, alpha)

    core_black = 1.0 - _smoothstep(0.02, 0.23, r_warp)
    ash_ring = _smoothstep(0.06, 0.16, r_warp) * (1.0 - _smoothstep(0.18, 0.30, r_warp))
    ash_speck = ash_ring * _smoothstep(0.45, 0.78, n_fine)

    col_soot = np.array([0.040, 0.034, 0.030], dtype=np.float32)
    col_char = np.array([0.095, 0.078, 0.068], dtype=np.float32)
    col_ash = np.array([0.26, 0.24, 0.21], dtype=np.float32)

    bc = (
        col_char[None, None, :] * (1.0 - core_black[:, :, None])
        + col_soot[None, None, :] * core_black[:, :, None]
    )
    bc = bc * (0.80 + 0.35 * n_fine[:, :, None])
    bc = bc * (1.0 - ash_speck[:, :, None] * 0.55) + col_ash[None, None, :] * (ash_speck[:, :, None] * 0.55)
    bc_a = np.concatenate([np.clip(bc, 0.0, 1.0), alpha[:, :, None]], axis=2)

    crack_field = np.abs(n_coarse * 2.0 - 1.0)
    veins = 1.0 - _smoothstep(0.012, 0.065, crack_field)
    hot_flecks = _smoothstep(0.66, 0.88, n_fine)
    ember_center = (1.0 - _smoothstep(0.03, 0.24, r_warp)) * outer_env
    ember_mask = np.clip(ember_center * (veins * 0.82 + hot_flecks * 0.62), 0.0, 1.0)
    roughness = np.clip(0.88 + 0.09 * (1.0 - n_fine) * soot_mask, 0.80, 0.98)
    height = np.clip(0.5 - core_black * 0.35 + (n_fine - 0.5) * 0.2, 0.0, 1.0)
    ember_r = np.stack([ember_mask, roughness, height], axis=2)

    p_bc = out_dir / "T_AshenVFX_Scorch_BC_A.png"
    p_er = out_dir / "T_AshenVFX_Scorch_Ember_R.png"
    _save_png(bc_a, p_bc)
    _save_png(ember_r, p_er)
    return p_bc, p_er


def _rasterize_segment_dist(
    gx: np.ndarray,
    gy: np.ndarray,
    x0: float,
    y0: float,
    x1: float,
    y1: float,
    w0: float,
    w1: float,
    depth_buf: np.ndarray,
    lip_buf: np.ndarray,
) -> None:
    dx = x1 - x0
    dy = y1 - y0
    seg_len2 = dx * dx + dy * dy
    if seg_len2 < 1e-8:
        return
    pad = max(w0, w1) * 4.5 + 0.02
    xmin = max(0, int((min(x0, x1) - pad) * depth_buf.shape[1]))
    xmax = min(depth_buf.shape[1], int((max(x0, x1) + pad) * depth_buf.shape[1]) + 2)
    ymin = max(0, int((min(y0, y1) - pad) * depth_buf.shape[0]))
    ymax = min(depth_buf.shape[0], int((max(y0, y1) + pad) * depth_buf.shape[0]) + 2)
    if xmin >= xmax or ymin >= ymax:
        return

    px = gx[ymin:ymax, xmin:xmax]
    py = gy[ymin:ymax, xmin:xmax]
    t = np.clip(((px - x0) * dx + (py - y0) * dy) / seg_len2, 0.0, 1.0)
    cx = x0 + t * dx
    cy = y0 + t * dy
    dist = np.sqrt((px - cx) ** 2 + (py - cy) ** 2)
    w = w0 * (1.0 - t) + w1 * t

    groove = np.clip(1.0 - dist / np.maximum(w, 1e-5), 0.0, 1.0) ** 1.35
    lip_band = np.exp(-((dist - w * 1.45) / np.maximum(w * 0.95, 1e-5)) ** 2) * np.clip(w / 0.012, 0.35, 1.0)

    depth_buf[ymin:ymax, xmin:xmax] = np.maximum(depth_buf[ymin:ymax, xmin:xmax], groove)
    lip_buf[ymin:ymax, xmin:xmax] = np.maximum(lip_buf[ymin:ymax, xmin:xmax], lip_band)


def _generate_crack_textures(out_dir: Path) -> tuple[Path, Path, Path]:
    size = 1024
    rng = np.random.default_rng(3802)
    ys, xs = np.mgrid[0:size, 0:size].astype(np.float32)
    gx = (xs + 0.5) / size
    gy = (ys + 0.5) / size
    u = gx - 0.5
    v = gy - 0.5
    r = np.sqrt(u * u + v * v)

    n_coarse = _fbm(size, size, 8, 4, rng, 0.55)
    n_fine = _fbm(size, size, 32, 4, rng, 0.55)

    depth_buf = np.zeros((size, size), dtype=np.float32)
    lip_buf = np.zeros((size, size), dtype=np.float32)

    n_primary = 9
    base_angles = np.linspace(0.0, 2.0 * math.pi, n_primary, endpoint=False) + rng.uniform(-0.22, 0.22, size=n_primary)

    def trace_crack(sx: float, sy: float, angle: float, total_len: float, width_start: float, depth_level: int) -> None:
        steps = 10 if depth_level == 0 else 6
        step_len = total_len / steps
        cx, cy = sx, sy
        cur_ang = angle
        for s in range(steps):
            frac0 = s / steps
            frac1 = (s + 1) / steps
            cur_ang += float(rng.uniform(-0.38, 0.38))
            nx = cx + math.cos(cur_ang) * step_len
            ny = cy + math.sin(cur_ang) * step_len
            dist_c = math.hypot(nx - 0.5, ny - 0.5)
            if dist_c > 0.43:
                scale = 0.43 / max(dist_c, 1e-5)
                nx = 0.5 + (nx - 0.5) * scale
                ny = 0.5 + (ny - 0.5) * scale
            w0 = width_start * (1.0 - 0.80 * frac0)
            w1 = width_start * (1.0 - 0.82 * frac1)
            _rasterize_segment_dist(gx, gy, cx, cy, nx, ny, w0, w1, depth_buf, lip_buf)
            if depth_level == 0 and s in (2, 4, 6) and rng.random() < 0.78:
                side = 1.0 if rng.random() < 0.5 else -1.0
                branch_ang = cur_ang + side * float(rng.uniform(0.45, 0.95))
                trace_crack(nx, ny, branch_ang, total_len * float(rng.uniform(0.28, 0.48)), w1 * 0.82, 1)
            cx, cy = nx, ny

    for ang in base_angles:
        length = float(rng.uniform(0.30, 0.41))
        width = float(rng.uniform(0.014, 0.021))
        trace_crack(0.5 + math.cos(ang) * 0.020, 0.5 + math.sin(ang) * 0.020, float(ang), length, width, 0)

    ring_pts = 18
    ring_angles = np.linspace(0.0, 2.0 * math.pi, ring_pts, endpoint=False) + rng.uniform(-0.08, 0.08, size=ring_pts)
    ring_rad = rng.uniform(0.080, 0.145, size=ring_pts)
    for i in range(ring_pts):
        if rng.random() < 0.28:
            continue
        j = (i + 1) % ring_pts
        x0 = 0.5 + math.cos(ring_angles[i]) * ring_rad[i]
        y0 = 0.5 + math.sin(ring_angles[i]) * ring_rad[i]
        x1 = 0.5 + math.cos(ring_angles[j]) * ring_rad[j]
        y1 = 0.5 + math.sin(ring_angles[j]) * ring_rad[j]
        xm = 0.5 * (x0 + x1) + float(rng.uniform(-0.015, 0.015))
        ym = 0.5 * (y0 + y1) + float(rng.uniform(-0.015, 0.015))
        _rasterize_segment_dist(gx, gy, x0, y0, xm, ym, 0.0055, 0.0060, depth_buf, lip_buf)
        _rasterize_segment_dist(gx, gy, xm, ym, x1, y1, 0.0060, 0.0045, depth_buf, lip_buf)

    # Shattered central impact fissures (jagged fracture veins only — zero hazy grey disc!)
    for i in range(6):
        ang = (i / 6.0) * 2.0 * math.pi + float(rng.uniform(-0.28, 0.28))
        x0 = 0.5 + math.cos(ang) * float(rng.uniform(0.005, 0.025))
        y0 = 0.5 + math.sin(ang) * float(rng.uniform(0.005, 0.025))
        x1 = 0.5 + math.cos(ang + float(rng.uniform(-0.4, 0.4))) * float(rng.uniform(0.065, 0.115))
        y1 = 0.5 + math.sin(ang + float(rng.uniform(-0.4, 0.4))) * float(rng.uniform(0.065, 0.115))
        _rasterize_segment_dist(gx, gy, x0, y0, x1, y1, 0.015, 0.009, depth_buf, lip_buf)

    r_warp = r + (n_coarse - 0.5) * 0.032
    core_shatter = (1.0 - _smoothstep(0.020, 0.088, r_warp)) * _smoothstep(0.32, 0.72, n_fine * 0.65 + depth_buf * 0.75)

    env = 1.0 - _smoothstep(0.37, 0.455, r)
    crack_mask = np.clip(depth_buf * (0.92 + 0.28 * n_fine) + core_shatter * 0.90, 0.0, 1.0) * env

    # Razor-clean feathered alpha strictly on fracture veins (zero matte halo bleaching surrounding wet stone!)
    alpha = _smoothstep(0.14, 0.42, crack_mask) * env
    alpha = np.where(r >= 0.46, 0.0, alpha)

    # Recessed groove-only normal map (subtle crevice depth, strictly zero outside veins so wet stone stays untouched)
    height = np.clip(0.5 - crack_mask * 0.40 + (n_fine - 0.5) * 0.03 * crack_mask, 0.0, 1.0)
    gx_h = np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)
    gy_h = np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)
    strength = 4.0
    nx = -gx_h * strength * alpha
    ny = gy_h * strength * alpha
    nz = np.ones_like(height)
    inv_len = 1.0 / np.sqrt(nx * nx + ny * ny + nz * nz)
    norm_rgb = np.stack([nx * inv_len * 0.5 + 0.5, ny * inv_len * 0.5 + 0.5, nz * inv_len * 0.5 + 0.5], axis=2)

    # Ultra-deep light-trapping fissure charcoal (0.0015-0.008 linear) so veins stay DARKER than wet crypt stone under torchlight!
    lin_crevice = np.array([0.0015, 0.0015, 0.0018], dtype=np.float32)
    lin_edge = np.array([0.0075, 0.0078, 0.0085], dtype=np.float32)
    crev_w = np.clip(crack_mask * 1.55, 0.0, 1.0)[:, :, None]
    lin_bc = (lin_edge[None, None, :] * (1.0 - crev_w) + lin_crevice[None, None, :] * crev_w) * (
        0.85 + 0.30 * n_fine[:, :, None]
    )
    bc_srgb = np.power(np.clip(lin_bc, 0.001, 0.012), 1.0 / 2.2)

    # Crevice AO + high matte roughness (0.94-0.98) so cracks never catch pale specular glare under torchlight
    ao = np.clip(0.85 - crack_mask * 0.45, 0.35, 0.90)
    roughness = np.clip(0.94 + 0.04 * crack_mask, 0.94, 0.98)
    bc_a = np.concatenate([np.clip(bc_srgb, 0.0, 1.0), alpha[:, :, None]], axis=2)
    orm = np.stack([ao, roughness, height], axis=2)

    p_bc = out_dir / "T_AshenVFX_Crack_BC_A.png"
    p_n = out_dir / "T_AshenVFX_Crack_N.png"
    p_r = out_dir / "T_AshenVFX_Crack_R.png"
    _save_png(bc_a, p_bc)
    _save_png(norm_rgb, p_n)
    _save_png(orm, p_r)
    return p_bc, p_n, p_r


def _bounded_polygon_sdf(
    tu: np.ndarray,
    tv: np.ndarray,
    rng: np.random.Generator,
    n_sides: int,
    r_min: float,
    r_max: float,
    aspect_x: float,
    aspect_y: float,
    grain: np.ndarray,
    grain_amp: float,
) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    base = np.linspace(0.0, 2.0 * math.pi, n_sides, endpoint=False)
    angs = base + rng.uniform(-0.22, 0.22, size=n_sides)
    rot = float(rng.uniform(0.0, 2.0 * math.pi))
    verts = []
    for a in angs:
        rad = float(rng.uniform(r_min, r_max))
        vx = math.cos(a) * rad * aspect_x
        vy = math.sin(a) * rad * aspect_y
        rx = vx * math.cos(rot) - vy * math.sin(rot)
        ry = vx * math.sin(rot) + vy * math.cos(rot)
        r_v = math.hypot(rx, ry)
        if r_v > 0.41:
            rx *= 0.41 / r_v
            ry *= 0.41 / r_v
        verts.append((rx, ry))

    sdf = np.full(tu.shape, -1e5, dtype=np.float32)
    facet_id = np.zeros(tu.shape, dtype=np.int32)
    facet_shades = []
    for i in range(n_sides):
        x0, y0 = verts[i]
        x1, y1 = verts[(i + 1) % n_sides]
        ex, ey = x1 - x0, y1 - y0
        elen = max(math.hypot(ex, ey), 1e-6)
        nx, ny = ey / elen, -ex / elen
        if nx * x0 + ny * y0 < 0.0:
            nx, ny = -nx, -ny
        proj = (tu - x0) * nx + (tv - y0) * ny + (grain - 0.5) * grain_amp
        better = proj > sdf
        facet_id = np.where(better, i, facet_id)
        sdf = np.maximum(sdf, proj)
        light_dot = nx * (-0.55) + ny * (-0.75)
        facet_shades.append(0.5 + 0.5 * light_dot)
    return sdf, facet_id, np.array(facet_shades, dtype=np.float32)


def _generate_rock_chunk_sheet(out_dir: Path) -> Path:
    size, tile = 1024, 256
    rng = np.random.default_rng(3803)
    sheet = np.zeros((size, size, 4), dtype=np.float32)
    ty, tx = np.mgrid[0:tile, 0:tile].astype(np.float32)
    tu = (tx + 0.5) / tile - 0.5
    tv = (ty + 0.5) / tile - 0.5

    for row in range(4):
        for col in range(4):
            n_sides = int(rng.integers(6, 10))
            aspect_x = float(rng.uniform(0.75, 1.0))
            aspect_y = float(rng.uniform(0.55, 0.95))
            grain = _fbm(tile, tile, 6, 4, rng, 0.55)
            micro = _fbm(tile, tile, 18, 3, rng, 0.50)

            sdf, facet_id, facet_shades = _bounded_polygon_sdf(
                tu, tv, rng, n_sides, 0.28, 0.40, aspect_x, aspect_y, grain, 0.032
            )
            alpha = 1.0 - _smoothstep(-0.012, 0.010, sdf)
            dome = np.clip(-sdf / 0.30, 0.0, 1.0)
            shade_map = facet_shades[facet_id]
            top_light = np.clip(0.50 - tv * 1.15 - tu * 0.45, 0.08, 1.0)
            bevel = _smoothstep(0.02, 0.24, dome)
            # Calibrate in linear space to grounded weathered dark-slate (~0.08-0.17 linear) -> encode sRGB
            tile_base = float(rng.uniform(0.075, 0.155))
            facet_mod = (0.48 + 0.78 * top_light * shade_map) * (0.74 + 0.36 * bevel)
            lin_lum = tile_base * facet_mod + (micro - 0.5) * 0.028
            edge_rim = (1.0 - _smoothstep(0.0, 0.040, -sdf)) * _smoothstep(0.55, 0.92, top_light) * 0.028
            lin_lum = np.clip(lin_lum + edge_rim, 0.030, 0.195)

            warmth = float(rng.uniform(0.0, 1.0))
            tint = np.array([
                0.93 + 0.12 * warmth,
                0.95 + 0.04 * warmth,
                1.03 - 0.11 * warmth,
            ], dtype=np.float32)
            lin_rgb = np.clip(lin_lum[:, :, None] * tint[None, None, :], 0.028, 0.20)
            rgb = np.power(lin_rgb, 1.0 / 2.2)

            y0, y1 = row * tile, (row + 1) * tile
            x0, x1 = col * tile, (col + 1) * tile
            sheet[y0:y1, x0:x1, :3] = rgb
            sheet[y0:y1, x0:x1, 3] = alpha

    p = out_dir / "T_AshenVFX_RockChunk_4x4.png"
    _save_png(sheet, p)
    return p


def _generate_dust_billow_sheet(out_dir: Path) -> Path:
    size, tile = 1024, 256
    rng = np.random.default_rng(3804)
    sheet = np.zeros((size, size, 4), dtype=np.float32)
    ty, tx = np.mgrid[0:tile, 0:tile].astype(np.float32)
    tu = (tx + 0.5) / tile - 0.5
    tv = (ty + 0.5) / tile - 0.5
    r_tile = np.sqrt(tu * tu + tv * tv)

    for row in range(4):
        for col in range(4):
            wx = _fbm(tile, tile, 4, 4, rng, 0.55) - 0.5
            wy = _fbm(tile, tile, 4, 4, rng, 0.55) - 0.5
            n1 = _fbm(tile, tile, 6, 4, rng, 0.56)
            n2 = _fbm(tile, tile, 16, 3, rng, 0.52)

            density = np.zeros((tile, tile), dtype=np.float32)
            lit_sum = np.zeros((tile, tile), dtype=np.float32)
            w_sum = np.full((tile, tile), 1e-4, dtype=np.float32)
            for li in range(6):
                ang = (li / 6.0) * 2.0 * math.pi + float(rng.uniform(-0.35, 0.35))
                off_r = 0.0 if li == 0 else float(rng.uniform(0.08, 0.18))
                cx = math.cos(ang) * off_r
                cy = math.sin(ang) * off_r * 0.85
                rad = float(rng.uniform(0.17, 0.25)) if li > 0 else float(rng.uniform(0.23, 0.29))
                du = (tu - cx) + wx * 0.14
                dv = (tv - cy) + wy * 0.14
                rl = np.sqrt(du * du + dv * dv)
                lobe = np.clip(1.0 - rl / rad, 0.0, 1.0) ** 1.35
                l_lit = np.clip(0.55 - dv / max(rad, 1e-4) * 0.65, 0.10, 1.0)
                w = lobe * lobe
                lit_sum += l_lit * w
                w_sum += w
                density = np.maximum(density, lobe)

            lobe_top = lit_sum / w_sum
            env = 1.0 - _smoothstep(0.35, 0.465, r_tile)
            billow = np.clip(density * (0.44 + 1.05 * n1) * (0.68 + 0.50 * n2) * env, 0.0, 1.0)
            alpha = np.clip(_smoothstep(0.06, 0.50, billow), 0.0, 1.0)
            alpha = np.where(r_tile >= 0.47, 0.0, alpha)

            global_top = np.clip(0.52 - tv * 1.45, 0.08, 1.0)
            lit = 0.55 * lobe_top + 0.45 * global_top
            crevice = 0.60 + 0.40 * n2
            shade = np.clip(0.16 + 0.74 * lit * crevice, 0.10, 0.96)

            y0, y1 = row * tile, (row + 1) * tile
            x0, x1 = col * tile, (col + 1) * tile
            sheet[y0:y1, x0:x1, 0] = shade
            sheet[y0:y1, x0:x1, 1] = shade * 0.98
            sheet[y0:y1, x0:x1, 2] = shade * 0.95
            sheet[y0:y1, x0:x1, 3] = alpha

    p = out_dir / "T_AshenVFX_DustBillow_4x4.png"
    _save_png(sheet, p)
    return p


def _generate_cinder_fleck_sheet(out_dir: Path) -> Path:
    size, tile = 512, 128
    rng = np.random.default_rng(3805)
    sheet = np.zeros((size, size, 4), dtype=np.float32)
    ty, tx = np.mgrid[0:tile, 0:tile].astype(np.float32)
    tu = (tx + 0.5) / tile - 0.5
    tv = (ty + 0.5) / tile - 0.5

    for row in range(4):
        for col in range(4):
            n_sides = int(rng.integers(5, 8))
            aspect_x = float(rng.uniform(0.75, 1.0))
            aspect_y = float(rng.uniform(0.32, 0.58))
            grain = _fbm(tile, tile, 6, 3, rng, 0.55)

            sdf, _, _ = _bounded_polygon_sdf(
                tu, tv, rng, n_sides, 0.25, 0.39, aspect_x, aspect_y, grain, 0.025
            )
            alpha = 1.0 - _smoothstep(-0.02, 0.025, sdf)
            hot_core = np.clip(-sdf / 0.20, 0.0, 1.0) ** 0.72
            r_ch = np.clip(0.68 + 0.32 * hot_core, 0.0, 1.0)
            g_ch = np.clip(0.20 + 0.74 * (hot_core ** 1.35), 0.0, 1.0)
            b_ch = np.clip(0.03 + 0.38 * (hot_core ** 2.4), 0.0, 1.0)

            y0, y1 = row * tile, (row + 1) * tile
            x0, x1 = col * tile, (col + 1) * tile
            sheet[y0:y1, x0:x1, 0] = r_ch
            sheet[y0:y1, x0:x1, 1] = g_ch
            sheet[y0:y1, x0:x1, 2] = b_ch
            sheet[y0:y1, x0:x1, 3] = alpha

    p = out_dir / "T_AshenVFX_CinderFleck_4x4.png"
    _save_png(sheet, p)
    return p


def generate_procedural_textures(out_dir: Path) -> dict[str, tuple[Path, str]]:
    """Return {asset_name: (png_path, kind)} where kind in {'SRGB', 'LINEAR', 'NORMAL'}."""
    out_dir.mkdir(parents=True, exist_ok=True)
    p_scorch_bc, p_scorch_er = _generate_scorch_textures(out_dir)
    p_crack_bc, p_crack_n, p_crack_r = _generate_crack_textures(out_dir)
    p_rock = _generate_rock_chunk_sheet(out_dir)
    p_dust = _generate_dust_billow_sheet(out_dir)
    p_cinder = _generate_cinder_fleck_sheet(out_dir)
    return {
        "T_AshenVFX_Scorch_BC_A": (p_scorch_bc, "SRGB"),
        "T_AshenVFX_Scorch_Ember_R": (p_scorch_er, "LINEAR"),
        "T_AshenVFX_Crack_BC_A": (p_crack_bc, "SRGB"),
        "T_AshenVFX_Crack_N": (p_crack_n, "NORMAL"),
        "T_AshenVFX_Crack_R": (p_crack_r, "LINEAR"),
        "T_AshenVFX_RockChunk_4x4": (p_rock, "SRGB"),
        "T_AshenVFX_DustBillow_4x4": (p_dust, "SRGB"),
        "T_AshenVFX_CinderFleck_4x4": (p_cinder, "SRGB"),
    }


# ---------------------------------------------------------------------------
# 2. UE 5.9 Import + Material Authoring
# ---------------------------------------------------------------------------
def _make_custom_input(unreal, name: str):
    ci = unreal.CustomInput()
    ci.set_editor_property("input_name", name)
    return ci


def _import_textures_to_ue(unreal, tex_map: dict[str, tuple[Path, str]]) -> dict[str, object]:
    eal = unreal.EditorAssetLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()
    eal.make_directory(TEX_PKG)
    loaded = {}
    for asset_name, (png_path, kind) in tex_map.items():
        task = unreal.AssetImportTask()
        task.filename = str(png_path)
        task.destination_path = TEX_PKG
        task.destination_name = asset_name
        task.replace_existing = True
        task.replace_existing_settings = True
        task.automated = True
        task.save = False
        at.import_asset_tasks([task])

        pkg = f"{TEX_PKG}/{asset_name}"
        tex = eal.load_asset(pkg)
        if not isinstance(tex, unreal.Texture2D):
            raise RuntimeError(f"Failed importing texture {pkg} from {png_path}")
        if kind == "NORMAL":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        elif kind == "LINEAR":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
        else:
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
            tex.set_editor_property("srgb", True)
        tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
        tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        eal.save_loaded_asset(tex, only_if_is_dirty=False)
        loaded[asset_name] = tex
        unreal.log(f"[WAVE1_VFX] Imported texture {pkg} ({kind})")
    return loaded


def _recreate_material(unreal, name: str):
    eal = unreal.EditorAssetLibrary
    at = unreal.AssetToolsHelpers.get_asset_tools()
    mat_lib = unreal.MaterialEditingLibrary
    eal.make_directory(MAT_PKG)
    pkg = f"{MAT_PKG}/{name}"
    mat = eal.load_asset(pkg) if eal.does_asset_exist(pkg) else None
    if not isinstance(mat, unreal.Material):
        mat = at.create_asset(name, MAT_PKG, unreal.Material, unreal.MaterialFactoryNew())
    mat_lib.delete_all_material_expressions(mat)
    return mat, pkg


def _build_decal_scorch_mark(unreal, tex_bc, tex_er):
    mat_lib = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary
    mat, pkg = _recreate_material(unreal, "M_Decal_Scorch_Mark")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def add(cls, x, y):
        return mat_lib.create_material_expression(mat, cls, x, y)

    n_bc = add(unreal.MaterialExpressionTextureSample, -620, -240)
    n_bc.texture = tex_bc
    n_bc.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR

    n_er = add(unreal.MaterialExpressionTextureSample, -620, 120)
    n_er.texture = tex_er
    n_er.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS

    n_life = add(unreal.MaterialExpressionDecalLifetimeOpacity, -620, 400)

    p_op = add(unreal.MaterialExpressionScalarParameter, -380, 320)
    p_op.set_editor_property("parameter_name", "OpacityScale")
    p_op.set_editor_property("default_value", 0.94)

    p_em_int = add(unreal.MaterialExpressionScalarParameter, -380, 120)
    p_em_int.set_editor_property("parameter_name", "EmberGlowIntensity")
    p_em_int.set_editor_property("default_value", 4.5)

    p_em_col = add(unreal.MaterialExpressionVectorParameter, -380, -40)
    p_em_col.set_editor_property("parameter_name", "EmberColor")
    p_em_col.set_editor_property("default_value", unreal.LinearColor(1.0, 0.30, 0.04, 1.0))

    # Opacity = BC.A * OpacityScale * DecalLifetimeOpacity
    m_op1 = add(unreal.MaterialExpressionMultiply, -140, 260)
    mat_lib.connect_material_expressions(n_bc, "A", m_op1, "A")
    mat_lib.connect_material_expressions(p_op, "", m_op1, "B")
    m_op2 = add(unreal.MaterialExpressionMultiply, 40, 280)
    mat_lib.connect_material_expressions(m_op1, "", m_op2, "A")
    mat_lib.connect_material_expressions(n_life, "", m_op2, "B")

    # Emissive = ER.R * EmberColor * EmberGlowIntensity * DecalLifetimeOpacity
    m_em1 = add(unreal.MaterialExpressionMultiply, -140, 20)
    mat_lib.connect_material_expressions(n_er, "R", m_em1, "A")
    mat_lib.connect_material_expressions(p_em_col, "", m_em1, "B")
    m_em2 = add(unreal.MaterialExpressionMultiply, 20, 40)
    mat_lib.connect_material_expressions(m_em1, "", m_em2, "A")
    mat_lib.connect_material_expressions(p_em_int, "", m_em2, "B")
    m_em3 = add(unreal.MaterialExpressionMultiply, 180, 80)
    mat_lib.connect_material_expressions(m_em2, "", m_em3, "A")
    mat_lib.connect_material_expressions(n_life, "", m_em3, "B")

    mat_lib.connect_material_property(n_bc, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    mat_lib.connect_material_property(n_er, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mat_lib.connect_material_property(m_em3, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mat_lib.connect_material_property(m_op2, "", unreal.MaterialProperty.MP_OPACITY)

    mat_lib.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[WAVE1_VFX] Built Deferred Decal {pkg}")
    return mat


def _build_decal_groundslam_crack(unreal, tex_bc, tex_n, tex_r):
    mat_lib = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary
    mat, pkg = _recreate_material(unreal, "M_Decal_GroundSlam_Crack")
    mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    def add(cls, x, y):
        return mat_lib.create_material_expression(mat, cls, x, y)

    n_bc = add(unreal.MaterialExpressionTextureSample, -620, -280)
    n_bc.texture = tex_bc
    n_bc.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_COLOR

    n_norm = add(unreal.MaterialExpressionTextureSample, -620, -20)
    n_norm.texture = tex_n
    n_norm.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL

    n_orm = add(unreal.MaterialExpressionTextureSample, -620, 240)
    n_orm.texture = tex_r
    n_orm.sampler_type = unreal.MaterialSamplerType.SAMPLERTYPE_MASKS

    n_life = add(unreal.MaterialExpressionDecalLifetimeOpacity, -620, 460)

    p_op = add(unreal.MaterialExpressionScalarParameter, -380, 420)
    p_op.set_editor_property("parameter_name", "OpacityScale")
    p_op.set_editor_property("default_value", 0.98)

    p_spec = add(unreal.MaterialExpressionScalarParameter, -380, 140)
    p_spec.set_editor_property("parameter_name", "Specular")
    p_spec.set_editor_property("default_value", 0.05)

    # Darken recessed fracture crevices with AO channel so cracks read deep shadow-charcoal (0.02-0.04) under torchlight
    m_bc_ao = add(unreal.MaterialExpressionMultiply, -240, -200)
    mat_lib.connect_material_expressions(n_bc, "RGB", m_bc_ao, "A")
    mat_lib.connect_material_expressions(n_orm, "R", m_bc_ao, "B")

    m_op1 = add(unreal.MaterialExpressionMultiply, -140, 360)
    mat_lib.connect_material_expressions(n_bc, "A", m_op1, "A")
    mat_lib.connect_material_expressions(p_op, "", m_op1, "B")
    m_op2 = add(unreal.MaterialExpressionMultiply, 40, 380)
    mat_lib.connect_material_expressions(m_op1, "", m_op2, "A")
    mat_lib.connect_material_expressions(n_life, "", m_op2, "B")

    mat_lib.connect_material_property(m_bc_ao, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mat_lib.connect_material_property(n_norm, "RGB", unreal.MaterialProperty.MP_NORMAL)
    mat_lib.connect_material_property(n_orm, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    mat_lib.connect_material_property(p_spec, "", unreal.MaterialProperty.MP_SPECULAR)
    mat_lib.connect_material_property(m_op2, "", unreal.MaterialProperty.MP_OPACITY)

    mat_lib.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[WAVE1_VFX] Built Deferred Decal {pkg}")
    return mat


def _build_notchb_flame_material(unreal):
    """Notch B 8x8 Mantaflow flipbook flame material (Additive Unlit w/ warm 2200-2800K blackbody ramp + DepthFade)."""
    mat_lib = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary
    tex_fire = eal.load_asset(MANTAFLOW_FIRE_TEX)
    if not isinstance(tex_fire, unreal.Texture2D):
        raise RuntimeError(f"Missing Mantaflow fire flipbook: {MANTAFLOW_FIRE_TEX}")

    mat, pkg = _recreate_material(unreal, "M_AshenVFX_NotchB_Flame")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_niagara_sprites", True)
    mat.set_editor_property("used_with_particle_sprites", True)

    def add(cls, x, y):
        return mat_lib.create_material_expression(mat, cls, x, y)

    t_obj = add(unreal.MaterialExpressionTextureObject, -760, -240)
    t_obj.set_editor_property("texture", tex_fire)
    t_obj.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    n_uv = add(unreal.MaterialExpressionTextureCoordinate, -760, -80)
    n_age = add(unreal.MaterialExpressionParticleRelativeTime, -760, 40)
    n_rnd = add(unreal.MaterialExpressionParticleRandom, -760, 140)
    n_pcol = add(unreal.MaterialExpressionParticleColor, -760, 260)

    hlsl = """
float frameF = frac(Age * 0.72 + Rnd) * 64.0;
float f0 = floor(frameF);
float f1 = fmod(f0 + 1.0, 64.0);
float blend = frac(frameF);

float2 tileUV = UV;
if (Rnd > 0.5) { tileUV.x = 1.0 - tileUV.x; }
tileUV = clamp(tileUV, 0.015, 0.985);

float2 c0 = float2(fmod(f0, 8.0), floor(f0 / 8.0));
float2 c1 = float2(fmod(f1, 8.0), floor(f1 / 8.0));
float4 s0 = Texture2DSample(FireTex, FireTexSampler, (c0 + tileUV) / 8.0);
float4 s1 = Texture2DSample(FireTex, FireTexSampler, (c1 + tileUV) / 8.0);
float4 c = lerp(s0, s1, blend);

// Soft radial envelope prevents any quad edge visibility
float2 d = UV - 0.5;
float radEnv = 1.0 - smoothstep(0.30, 0.48, length(d));

float lum = saturate(max(c.r, max(c.g, c.b))) * radEnv;
float f = saturate((lum - 0.03) / 0.80);
float core = pow(f, 1.12);

// Notch B dark-fantasy blackbody ramp (2200-2800K: deep ember red -> burnt orange -> warm golden core, zero neon white-out)
float3 cDeep   = float3(0.70, 0.04,  0.002);
float3 cOuter  = float3(1.00, 0.20,  0.012);
float3 cMid    = float3(1.00, 0.48,  0.050);
float3 cCore   = float3(1.15, 0.84,  0.32);

float3 ramp = lerp(cDeep, cOuter, smoothstep(0.02, 0.26, f));
ramp = lerp(ramp, cMid,  smoothstep(0.24, 0.60, f));
ramp = lerp(ramp, cCore, smoothstep(0.60, 0.94, f));

// Physical-camera calibrated additive emission (matches M_Ashen_TorchFire_OptFlow 7.8-9.5 range)
float3 em = ramp * PCol * (core * PAlpha * 9.5);
return float4(em, saturate(f * PAlpha));
""".strip()

    custom = add(unreal.MaterialExpressionCustom, -320, -40)
    custom.set_editor_property("description", "NotchB_MantaflowFlame8x8")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("code", hlsl)
    custom.set_editor_property("inputs", [_make_custom_input(unreal, n) for n in ("FireTex", "UV", "Age", "Rnd", "PCol", "PAlpha")])
    mat_lib.connect_material_expressions(t_obj, "", custom, "FireTex")
    mat_lib.connect_material_expressions(n_uv, "", custom, "UV")
    mat_lib.connect_material_expressions(n_age, "", custom, "Age")
    mat_lib.connect_material_expressions(n_rnd, "", custom, "Rnd")
    mat_lib.connect_material_expressions(n_pcol, "RGB", custom, "PCol")
    mat_lib.connect_material_expressions(n_pcol, "A", custom, "PAlpha")

    rgb_m = add(unreal.MaterialExpressionComponentMask, 20, -100)
    rgb_m.set_editor_property("r", True); rgb_m.set_editor_property("g", True); rgb_m.set_editor_property("b", True); rgb_m.set_editor_property("a", False)
    mat_lib.connect_material_expressions(custom, "", rgb_m, "")

    one_c = add(unreal.MaterialExpressionConstant, 20, 80)
    one_c.set_editor_property("r", 1.0)
    df = add(unreal.MaterialExpressionDepthFade, 160, 80)
    df.set_editor_property("fade_distance_default", 10.0)
    mat_lib.connect_material_expressions(one_c, "", df, "Opacity")

    mul_em = add(unreal.MaterialExpressionMultiply, 320, -40)
    mat_lib.connect_material_expressions(rgb_m, "", mul_em, "A")
    mat_lib.connect_material_expressions(df, "", mul_em, "B")
    mat_lib.connect_material_property(mul_em, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mat_lib.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[WAVE1_VFX] Built Sprite Material {pkg}")
    return mat


def _build_4x4_sprite_material(unreal, name: str, tex, mode: str):
    """Build 4x4 random-tile Niagara sprite material: mode in {'SOOT_SMOKE', 'STONE_DUST', 'ROCK_CHUNK', 'CINDER_FLECK'}."""
    mat_lib = unreal.MaterialEditingLibrary
    eal = unreal.EditorAssetLibrary
    mat, pkg = _recreate_material(unreal, name)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("used_with_niagara_sprites", True)
    mat.set_editor_property("used_with_particle_sprites", True)

    if mode == "ROCK_CHUNK":
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        mat.set_editor_property("opacity_mask_clip_value", 0.45)
    elif mode == "CINDER_FLECK":
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    elif mode == "STONE_DUST":
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        tlm = getattr(unreal.TranslucencyLightingMode, "TLM_VOLUMETRIC_NONDIRECTIONAL", None) or getattr(
            unreal.TranslucencyLightingMode, "TLM_VOLUMETRIC_DIRECTIONAL", None
        )
        if tlm is not None:
            mat.set_editor_property("translucency_lighting_mode", tlm)
    else:
        mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)

    def add(cls, x, y):
        return mat_lib.create_material_expression(mat, cls, x, y)

    t_obj = add(unreal.MaterialExpressionTextureObject, -740, -200)
    t_obj.set_editor_property("texture", tex)
    t_obj.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    n_uv = add(unreal.MaterialExpressionTextureCoordinate, -740, -40)
    n_rnd = add(unreal.MaterialExpressionParticleRandom, -740, 80)
    n_pcol = add(unreal.MaterialExpressionParticleColor, -740, 200)

    if mode == "ROCK_CHUNK":
        hlsl = """
float idx = floor(frac(Rnd) * 16.0);
float2 cell = float2(fmod(idx, 4.0), floor(idx / 4.0));
float2 tileUV = clamp(UV, 0.015, 0.985);
float4 s = Texture2DSample(SheetTex, SheetTexSampler, (cell + tileUV) / 4.0);
float vary = 0.80 + 0.36 * frac(Rnd * 17.31);
return float4(s.rgb * PCol * vary, s.a);
""".strip()
    elif mode == "CINDER_FLECK":
        hlsl = """
float idx = floor(frac(Rnd) * 16.0);
float2 cell = float2(fmod(idx, 4.0), floor(idx / 4.0));
float2 tileUV = clamp(UV, 0.02, 0.98);
float4 s = Texture2DSample(SheetTex, SheetTexSampler, (cell + tileUV) / 4.0);
float3 em = s.rgb * PCol * (s.a * PAlpha * 11.5);
return float4(em, saturate(s.a * PAlpha));
""".strip()
    elif mode == "STONE_DUST":
        hlsl = """
float idx = floor(frac(Rnd) * 16.0);
float2 cell = float2(fmod(idx, 4.0), floor(idx / 4.0));
float2 tileUV = UV;
if (frac(Rnd * 7.31) > 0.5) { tileUV.x = 1.0 - tileUV.x; }
tileUV = clamp(tileUV, 0.015, 0.985);
float4 s = Texture2DSample(SheetTex, SheetTexSampler, (cell + tileUV) / 4.0);
// Lift linear billow shading floor so lit limestone-slate dust never collapses to pitch-black ink
float3 billow = lerp(float3(0.55, 0.54, 0.52), float3(1.0, 1.0, 1.0), s.rgb);
float3 col = billow * PCol;
float alpha = saturate(s.a * PAlpha);
return float4(col, alpha);
""".strip()
    else:  # SOOT_SMOKE
        hlsl = """
float idx = floor(frac(Rnd) * 16.0);
float2 cell = float2(fmod(idx, 4.0), floor(idx / 4.0));
float2 tileUV = UV;
if (frac(Rnd * 7.31) > 0.5) { tileUV.x = 1.0 - tileUV.x; }
tileUV = clamp(tileUV, 0.015, 0.985);
float4 s = Texture2DSample(SheetTex, SheetTexSampler, (cell + tileUV) / 4.0);
// Preserve volumetric top-lit / bottom-shadowed billow contrast
float3 col = s.rgb * PCol;
float alpha = saturate(s.a * PAlpha);
return float4(col, alpha);
""".strip()

    custom = add(unreal.MaterialExpressionCustom, -320, -20)
    custom.set_editor_property("description", f"Sheet4x4_{mode}")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT4)
    custom.set_editor_property("code", hlsl)
    custom.set_editor_property("inputs", [_make_custom_input(unreal, n) for n in ("SheetTex", "UV", "Rnd", "PCol", "PAlpha")])
    mat_lib.connect_material_expressions(t_obj, "", custom, "SheetTex")
    mat_lib.connect_material_expressions(n_uv, "", custom, "UV")
    mat_lib.connect_material_expressions(n_rnd, "", custom, "Rnd")
    mat_lib.connect_material_expressions(n_pcol, "RGB", custom, "PCol")
    mat_lib.connect_material_expressions(n_pcol, "A", custom, "PAlpha")

    rgb_m = add(unreal.MaterialExpressionComponentMask, 20, -100)
    rgb_m.set_editor_property("r", True); rgb_m.set_editor_property("g", True); rgb_m.set_editor_property("b", True); rgb_m.set_editor_property("a", False)
    mat_lib.connect_material_expressions(custom, "", rgb_m, "")

    a_m = add(unreal.MaterialExpressionComponentMask, 20, 80)
    a_m.set_editor_property("r", False); a_m.set_editor_property("g", False); a_m.set_editor_property("b", False); a_m.set_editor_property("a", True)
    mat_lib.connect_material_expressions(custom, "", a_m, "")

    if mode == "ROCK_CHUNK":
        c_rough = add(unreal.MaterialExpressionConstant, 20, 220)
        c_rough.set_editor_property("r", 0.88)
        c_spec = add(unreal.MaterialExpressionConstant, 20, 300)
        c_spec.set_editor_property("r", 0.16)
        mat_lib.connect_material_property(rgb_m, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mat_lib.connect_material_property(c_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mat_lib.connect_material_property(c_spec, "", unreal.MaterialProperty.MP_SPECULAR)
        mat_lib.connect_material_property(a_m, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    elif mode == "STONE_DUST":
        c_rough = add(unreal.MaterialExpressionConstant, 20, 220)
        c_rough.set_editor_property("r", 0.94)
        c_spec = add(unreal.MaterialExpressionConstant, 20, 300)
        c_spec.set_editor_property("r", 0.06)
        df = add(unreal.MaterialExpressionDepthFade, 220, 100)
        df.set_editor_property("fade_distance_default", 18.0)
        mat_lib.connect_material_expressions(a_m, "", df, "Opacity")
        mat_lib.connect_material_property(rgb_m, "", unreal.MaterialProperty.MP_BASE_COLOR)
        mat_lib.connect_material_property(c_rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
        mat_lib.connect_material_property(c_spec, "", unreal.MaterialProperty.MP_SPECULAR)
        mat_lib.connect_material_property(df, "", unreal.MaterialProperty.MP_OPACITY)
    elif mode == "SOOT_SMOKE":
        df = add(unreal.MaterialExpressionDepthFade, 220, 100)
        df.set_editor_property("fade_distance_default", 14.0)
        mat_lib.connect_material_expressions(a_m, "", df, "Opacity")
        mat_lib.connect_material_property(rgb_m, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        mat_lib.connect_material_property(df, "", unreal.MaterialProperty.MP_OPACITY)
    else:  # CINDER_FLECK (Additive)
        mat_lib.connect_material_property(rgb_m, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)

    mat_lib.recompile_material(mat)
    eal.save_loaded_asset(mat, only_if_is_dirty=False)
    unreal.log(f"[WAVE1_VFX] Built Sprite Material {pkg} ({mode})")
    return mat


# ---------------------------------------------------------------------------
# 3. UE 5.9 NiagaraToolset_System Authoring Helpers
# ---------------------------------------------------------------------------
class NiagaraBuilder:
    """Ergonomic wrapper around UE 5.9 ToolsetRegistry (NiagaraToolsets.NiagaraToolset_System)."""

    TOOLSET = "NiagaraToolsets.NiagaraToolset_System"

    def __init__(self, unreal):
        self.unreal = unreal
        self.reg = unreal.ToolsetRegistry
        self.cdo = unreal.NiagaraToolset_System.get_default_object()
        self.eal = unreal.EditorAssetLibrary
        if not self.reg.is_toolset_registered(self.TOOLSET):
            raise RuntimeError(f"Required UE 5.9 toolset not registered: {self.TOOLSET}")

    def _exec(self, tool_name: str, payload: dict):
        res = self.reg.execute_tool(self.TOOLSET, tool_name, json.dumps(payload))
        if not res.is_complete:
            raise RuntimeError(f"Tool {tool_name} did not complete synchronously")
        if res.error:
            raise RuntimeError(f"Tool {tool_name} failed: {res.error}")
        parsed = json.loads(res.value) if res.value else {}
        return parsed.get("returnValue")

    @staticmethod
    def _ref(system_path: str, emitter_name: str = "", script_name: str = "", module_name: str = "", input_stack=None, renderer_index: int = -1) -> dict:
        d: dict = {"System": system_path}
        if emitter_name:
            d["EmitterName"] = emitter_name
        if script_name:
            d["ScriptName"] = script_name
        if module_name:
            d["ModuleName"] = module_name
        if input_stack is not None:
            d["InputNameStack"] = list(input_stack)
        if renderer_index >= 0:
            d["RendererIndex"] = renderer_index
        return d

    def create_empty_system(self, asset_name: str, base_template_system_path: str = "/Game/Art/VFX/NS_Ashen_Torch_Embers"):
        self.eal.make_directory(NIA_PKG)
        full_pkg = f"{NIA_PKG}/{asset_name}"
        system = self.eal.load_asset(full_pkg) if self.eal.does_asset_exist(full_pkg) else None
        if not isinstance(system, self.unreal.NiagaraSystem):
            tpl = self.eal.load_asset(base_template_system_path)
            if not isinstance(tpl, self.unreal.NiagaraSystem):
                raise RuntimeError(f"Missing base Niagara template system: {base_template_system_path}")
            system = self.cdo.call_method("CreateNiagaraSystem", args=(asset_name, NIA_PKG, tpl))
        if not isinstance(system, self.unreal.NiagaraSystem):
            raise RuntimeError(f"CreateNiagaraSystem failed for {full_pkg}")
        sys_path = system.get_path_name()
        summary = self._exec("GetSystemSummary", {"System": sys_path})
        for em in list(summary.get("emitters", [])):
            self._exec("RemoveEmitter", {"EmitterRef": self._ref(sys_path, emitter_name=em["emitterName"])})
        return system, full_pkg

    def add_emitter(self, system, template_emitter_path: str, emitter_name: str):
        tpl = self.eal.load_asset(template_emitter_path)
        if not isinstance(tpl, self.unreal.NiagaraEmitter):
            raise RuntimeError(f"Missing template emitter: {template_emitter_path}")
        topo = self._exec(
            "AddEmitter",
            {"System": system.get_path_name(), "TemplateEmitter": tpl.get_path_name(), "EmitterName": emitter_name},
        )
        return str(topo["emitterName"]), topo

    def add_module(self, system, emitter_name: str, script_name: str, module_path: str):
        mod_asset = self.eal.load_asset(module_path)
        if not isinstance(mod_asset, self.unreal.NiagaraScript):
            raise RuntimeError(f"Missing Niagara module script: {module_path}")
        topo = self._exec(
            "AddModule",
            {
                "ModuleLocationRef": self._ref(system.get_path_name(), emitter_name=emitter_name, script_name=script_name),
                "ModuleAsset": mod_asset.get_path_name(),
            },
        )
        return str(topo["moduleName"]), topo

    def set_emitter_props(self, system, emitter_name: str, updates: dict):
        ref = self._ref(system.get_path_name(), emitter_name=emitter_name)
        cur = self._exec("GetEmitterData", {"EmitterRef": ref})
        raw = cur.get("propertyValues", "{}") if isinstance(cur, dict) else "{}"
        data = json.loads(raw) if raw else {}
        data.update(updates)
        self._exec("SetEmitterData", {"EmitterRef": ref, "EmitterData": {"PropertyValues": json.dumps(data)}})

    def set_renderer_material(self, system, emitter_name: str, mat_obj, alignment: str = "Unaligned", facing: str = "FaceCamera", sort_order_hint: int = 0):
        ref = self._ref(system.get_path_name(), emitter_name=emitter_name, renderer_index=0)
        cur = self._exec("GetRendererData", {"RendererRef": ref})
        raw = cur.get("propertyValues", "{}") if isinstance(cur, dict) else "{}"
        data = json.loads(raw) if raw else {}
        data["Material"] = {"refPath": mat_obj.get_path_name()}
        data["Alignment"] = alignment
        data["FacingMode"] = facing
        data["SubImageSize"] = {"x": 1, "y": 1}
        data["bSubImageBlend"] = False
        data["SortOrderHint"] = int(sort_order_hint)
        self._exec("SetRendererData", {"RendererRef": ref, "RendererData": {"PropertyValues": json.dumps(data)}})

    @staticmethod
    def _make_json_value(val) -> dict:
        if isinstance(val, bool):
            return {"struct": {"refPath": "/Script/Niagara.NiagaraBool"}, "value": {"value": -1 if val else 0}}
        if isinstance(val, int):
            return {"struct": {"refPath": "/Script/Niagara.NiagaraInt32"}, "value": {"value": int(val)}}
        if isinstance(val, float):
            return {"struct": {"refPath": "/Script/Niagara.NiagaraFloat"}, "value": {"value": float(val)}}
        if isinstance(val, tuple) and len(val) == 2:
            return {"struct": {"refPath": "/Script/CoreUObject.Vector2f"}, "value": {"x": float(val[0]), "y": float(val[1])}}
        if isinstance(val, tuple) and len(val) == 3:
            return {"struct": {"refPath": "/Script/CoreUObject.Vector3f"}, "value": {"x": float(val[0]), "y": float(val[1]), "z": float(val[2])}}
        if isinstance(val, tuple) and len(val) == 4:
            return {
                "struct": {"refPath": "/Script/CoreUObject.LinearColor"},
                "value": {"r": float(val[0]), "g": float(val[1]), "b": float(val[2]), "a": float(val[3])},
            }
        raise TypeError(f"Unsupported Niagara input value: {val!r}")

    def set_input(self, system, emitter_name: str, script_name: str, module_name: str, input_stack: list[str], value):
        ref = self._ref(system.get_path_name(), emitter_name=emitter_name, script_name=script_name, module_name=module_name, input_stack=input_stack)
        return self._exec("SetStackInputData", {"StackInputRef": ref, "InputData": self._make_json_value(value)})

    def set_hlsl_input(self, system, emitter_name: str, script_name: str, module_name: str, input_stack: list[str], expr: str):
        ref = self._ref(system.get_path_name(), emitter_name=emitter_name, script_name=script_name, module_name=module_name, input_stack=input_stack)
        payload = {
            "struct": {"refPath": "/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression"},
            "value": {"hlslExpression": expr},
        }
        return self._exec("SetStackInputData", {"StackInputRef": ref, "InputData": payload})

    def set_enum_input(self, system, emitter_name: str, script_name: str, module_name: str, input_stack: list[str], display_or_name: str):
        ref = self._ref(system.get_path_name(), emitter_name=emitter_name, script_name=script_name, module_name=module_name, input_stack=input_stack)
        topo = self._exec("GetStackInputTopology", {"StackInputRef": ref})
        if not topo or not topo.get("bIsEditable", False):
            return None
        cur = self._exec("GetStackInputData", {"StackInputRef": ref})
        cur_val = (cur or {}).get("value", {})
        if display_or_name.lower() in (str(cur_val.get("displayName", "")).lower(), str(cur_val.get("enumName", "")).lower()):
            return cur
        schema = self._exec("GetStackInputSchema", {"StackInputRef": ref})
        chosen = None
        for e in schema.get("enumEntries", []):
            ename = str(e.get("name", ""))
            edisp = str(e.get("displayName", ""))
            if display_or_name.lower() in (ename.lower(), edisp.lower()) or ename.lower().endswith(display_or_name.lower()):
                chosen = (ename, edisp)
                break
        if not chosen:
            raise RuntimeError(f"Enum '{display_or_name}' not found on {emitter_name}/{module_name}/{input_stack}; entries={schema.get('enumEntries')}")
        payload = {
            "struct": {"refPath": "/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum"},
            "value": {"enum": cur_val.get("enum"), "enumName": chosen[0], "displayName": chosen[1]},
        }
        return self._exec("SetStackInputData", {"StackInputRef": ref, "InputData": payload})

    def find_module_name(self, system, emitter_name: str, script_attr: str, prefix: str) -> str | None:
        topo = self._exec("GetEmitterTopology", {"EmitterRef": self._ref(system.get_path_name(), emitter_name=emitter_name)})
        # JSON keys are camelCase (emitterUpdateScript, particleSpawnScript, particleUpdateScript)
        parts = script_attr.split("_")
        camel = parts[0] + "".join(p.capitalize() for p in parts[1:])
        stack = topo.get(camel, {})
        for m in stack.get("modules", []):
            mname = str(m.get("moduleName", ""))
            if mname == prefix or mname.startswith(prefix):
                return mname
        return None

    def configure_common_emitter(
        self,
        system,
        template_path: str,
        emitter_name: str,
        material,
        *,
        looping: bool,
        spawn_rate_or_count: float,
        lifetime: tuple[float, float],
        size: tuple[float, float],
        color: tuple[float, float, float, float],
        speed: tuple[float, float],
        sphere_radius: float = 8.0,
        cone_angle: float | None = None,
        inner_cone_angle: float | None = None,
        cone_axis: tuple[float, float, float] | None = None,
        gravity_z: float = 0.0,
        drag: float = 1.5,
        curl_strength: float = 0.0,
        curl_freq: float = 3.0,
        rotation_rate_deg: float = 0.0,
        enable_collision: bool = False,
        local_space: bool = False,
        sort_order_hint: int = 0,
    ) -> str:
        ename, _ = self.add_emitter(system, template_path, emitter_name)
        self.set_emitter_props(system, ename, {"bLocalSpace": bool(local_space)})
        self.set_renderer_material(system, ename, material, alignment="Unaligned", facing="FaceCamera", sort_order_hint=sort_order_hint)

        # EmitterState: looping vs one-shot
        self.set_enum_input(system, ename, "EmitterUpdateScript", "EmitterState", ["Loop Behavior"], "Infinite" if looping else "Once")
        if not looping:
            self.set_input(system, ename, "EmitterUpdateScript", "EmitterState", ["Loop Duration"], float(max(lifetime[1] + 0.35, 1.0)))

        # Spawn module (SpawnRate for Fountain, SpawnBurst_Instantaneous for bursts)
        spawn_rate_mod = self.find_module_name(system, ename, "emitter_update_script", "SpawnRate")
        spawn_burst_mod = self.find_module_name(system, ename, "emitter_update_script", "SpawnBurst")
        if spawn_rate_mod:
            self.set_input(system, ename, "EmitterUpdateScript", spawn_rate_mod, ["SpawnRate"], float(spawn_rate_or_count))
        elif spawn_burst_mod:
            self.set_input(system, ename, "EmitterUpdateScript", spawn_burst_mod, ["Spawn Count"], int(round(spawn_rate_or_count)))

        # InitializeParticle: lifetime, color, uniform sprite size
        init_mod = self.find_module_name(system, ename, "particle_spawn_script", "InitializeParticle")
        if init_mod:
            self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Lifetime Min"], float(lifetime[0]))
            self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Lifetime Max"], float(lifetime[1]))
            self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Color"], color)
            try:
                self.set_enum_input(system, ename, "ParticleSpawnScript", init_mod, ["Sprite Size Mode"], "Random Uniform")
            except Exception:
                pass
            try:
                self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Uniform Sprite Size Min"], float(size[0]))
                self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Uniform Sprite Size Max"], float(size[1]))
            except Exception:
                self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Sprite Size Min"], (float(size[0]), float(size[0])))
                self.set_input(system, ename, "ParticleSpawnScript", init_mod, ["Sprite Size Max"], (float(size[1]), float(size[1])))

        # ShapeLocation sphere radius
        shape_mod = self.find_module_name(system, ename, "particle_spawn_script", "ShapeLocation")
        if shape_mod and sphere_radius > 0.0:
            try:
                self.set_input(system, ename, "ParticleSpawnScript", shape_mod, ["Sphere Radius"], float(sphere_radius))
            except Exception as exc:
                self.unreal.log_warning(f"[WAVE1_VFX] {ename} ShapeLocation.Sphere Radius skipped: {exc}")

        # AddVelocity: edit native RandomRangeFloat sub-inputs directly (never overwrite dynamic input nodes!)
        vel_mod = self.find_module_name(system, ename, "particle_spawn_script", "AddVelocity")
        if vel_mod:
            self.set_input(system, ename, "ParticleSpawnScript", vel_mod, ["Velocity Speed", "Minimum"], float(speed[0]))
            self.set_input(system, ename, "ParticleSpawnScript", vel_mod, ["Velocity Speed", "Maximum"], float(speed[1]))
            if cone_angle is not None:
                try:
                    self.set_input(system, ename, "ParticleSpawnScript", vel_mod, ["Cone Angle"], float(cone_angle))
                except Exception as exc:
                    self.unreal.log_warning(f"[WAVE1_VFX] {ename} Cone Angle skipped: {exc}")
            if inner_cone_angle is not None:
                try:
                    self.set_input(system, ename, "ParticleSpawnScript", vel_mod, ["Inner Cone Angle"], float(inner_cone_angle))
                except Exception as exc:
                    self.unreal.log_warning(f"[WAVE1_VFX] {ename} Inner Cone Angle skipped: {exc}")
            if cone_axis is not None:
                try:
                    self.set_input(system, ename, "ParticleSpawnScript", vel_mod, ["Cone Axis"], cone_axis)
                except Exception as exc:
                    self.unreal.log_warning(f"[WAVE1_VFX] {ename} Cone Axis skipped: {exc}")

        # GravityForce & Drag (keep template's native ScaleColor FloatFromCurve intact — zero EdGraph pin orphans!)
        grav_mod = self.find_module_name(system, ename, "particle_update_script", "GravityForce")
        if grav_mod:
            self.set_input(system, ename, "ParticleUpdateScript", grav_mod, ["Gravity"], (0.0, 0.0, float(gravity_z)))
        drag_mod = self.find_module_name(system, ename, "particle_update_script", "Drag")
        if drag_mod:
            self.set_input(system, ename, "ParticleUpdateScript", drag_mod, ["Drag"], float(drag))

        # Disable DirectionalBurst's ScaleSpriteSizeBySpeed so rock chunks & dust puffs stay chunky
        speed_scale_mod = self.find_module_name(system, ename, "particle_update_script", "ScaleSpriteSizeBySpeed")
        if speed_scale_mod:
            self._exec(
                "SetModuleEnabled",
                {
                    "ModuleRef": self._ref(
                        system.get_path_name(),
                        emitter_name=ename,
                        script_name="ParticleUpdateScript",
                        module_name=speed_scale_mod,
                    ),
                    "bEnabled": False,
                },
            )

        # Optional CurlNoiseForce for organic fire/soot turbulence
        if curl_strength > 0.0:
            cn_mod, _ = self.add_module(system, ename, "ParticleUpdateScript", MOD_CURL_NOISE)
            try:
                self.set_input(system, ename, "ParticleUpdateScript", cn_mod, ["Noise Strength"], float(curl_strength))
                self.set_input(system, ename, "ParticleUpdateScript", cn_mod, ["Noise Frequency"], float(curl_freq))
            except Exception as exc:
                self.unreal.log_warning(f"[WAVE1_VFX] {ename} CurlNoise params note: {exc}")

        # Optional SpriteRotationRate for tumbling rock chunks & curling puffs (plain scalar, zero dynamic overwrite)
        if abs(rotation_rate_deg) > 0.1:
            rot_mod, _ = self.add_module(system, ename, "ParticleUpdateScript", MOD_SPRITE_ROT_RATE)
            try:
                self.set_input(system, ename, "ParticleUpdateScript", rot_mod, ["Rotation Rate"], float(rotation_rate_deg))
            except Exception as exc:
                self.unreal.log_warning(f"[WAVE1_VFX] {ename} SpriteRotationRate skipped: {exc}")

        # Optional Collision for bouncing GroundSlam rock chunks
        if enable_collision:
            col_mod, _ = self.add_module(system, ename, "ParticleUpdateScript", MOD_COLLISION)
            try:
                self.set_input(system, ename, "ParticleUpdateScript", col_mod, ["Restitution"], 0.36)
                self.set_input(system, ename, "ParticleUpdateScript", col_mod, ["Friction"], 0.55)
            except Exception as exc:
                self.unreal.log_warning(f"[WAVE1_VFX] {ename} Collision params note: {exc}")

        return ename

    def compile_and_save(self, system, full_pkg: str) -> None:
        # Auto-apply any Fix-style stack ordering issues (e.g., moving CurlNoiseForce/Collision above SolveForcesAndVelocity)
        for _ in range(4):
            issues_res = self.cdo.call_method("GetStackIssues", args=(system,))
            if not issues_res:
                break
            issues_val = issues_res.get_editor_property("value")
            applied_any = False
            for iss in issues_val.get_editor_property("issues"):
                fixes = iss.get_editor_property("fixes")
                for fx in fixes:
                    if fx.get_editor_property("style") == self.unreal.NiagaraExt_StackIssueFixStyle.FIX:
                        iid = str(iss.get_editor_property("issue_id"))
                        fid = str(fx.get_editor_property("fix_id"))
                        desc = str(fx.get_editor_property("description"))
                        self.cdo.call_method("ApplyStackIssueFix", args=(system, iid, fid))
                        self.unreal.log(f"[WAVE1_VFX] Auto-applied stack fix on {full_pkg}: {desc}")
                        applied_any = True
                        break
                if applied_any:
                    break
            if not applied_any:
                break

        compile_res = self.cdo.call_method("GetSystemCompileState", args=(system,))
        if compile_res:
            state = compile_res.get_editor_property("value")
            if state.get_editor_property("has_errors"):
                msgs = []
                for sc in state.get_editor_property("scripts"):
                    err = str(sc.get_editor_property("error_summary"))
                    if err:
                        msgs.append(f"{sc.get_editor_property('emitter_name')}.{sc.get_editor_property('script_name')}: {err}")
                raise RuntimeError(f"Niagara compile FAILED for {full_pkg}: {'; '.join(msgs)}")
        self.eal.save_loaded_asset(system, only_if_is_dirty=False)
        self.unreal.log(f"[WAVE1_VFX] Compiled & saved NiagaraSystem {full_pkg}")


def build_all_niagara_systems(unreal, mats: dict[str, object]) -> list[str]:
    nb = NiagaraBuilder(unreal)
    built = []

    mat_flame = mats["M_AshenVFX_NotchB_Flame"]
    mat_smoke = mats["M_AshenVFX_NotchB_SootSmoke"]
    mat_stone_dust = mats["M_AshenVFX_StoneDust"]
    mat_rock = mats["M_AshenVFX_RockChunk"]
    mat_cinder = mats["M_AshenVFX_CinderFleck"]

    # 1. NS_Ashen_Fireball_Trail — cohesive local-space leading flame head (~18-24 cm 2400-2800K) + continuous
    #    overlapping flame & charcoal-soot ribbon (zero beaded gaps!) + trailing orange-gold embers
    sys_fb_trail, pkg = nb.create_empty_system("NS_Ashen_Fireball_Trail")
    nb.configure_common_emitter(
        sys_fb_trail, TPL_FOUNTAIN, "SootPlume", mat_smoke,
        looping=True, spawn_rate_or_count=96.0, lifetime=(0.36, 0.62), size=(26.0, 44.0),
        color=(0.14, 0.12, 0.11, 0.18), speed=(8.0, 26.0), sphere_radius=6.0,
        cone_angle=180.0, gravity_z=46.0, drag=1.9, curl_strength=88.0, curl_freq=2.8,
        rotation_rate_deg=55.0, sort_order_hint=0,
    )
    nb.configure_common_emitter(
        sys_fb_trail, TPL_FOUNTAIN, "FlameBody", mat_flame,
        looping=True, spawn_rate_or_count=165.0, lifetime=(0.15, 0.26), size=(22.0, 36.0),
        color=(6.40, 2.75, 0.36, 0.98), speed=(6.0, 24.0), sphere_radius=4.5,
        cone_angle=180.0, gravity_z=40.0, drag=2.5, curl_strength=68.0, curl_freq=4.0,
        sort_order_hint=10,
    )
    nb.configure_common_emitter(
        sys_fb_trail, TPL_FOUNTAIN, "LeadingFlameCore", mat_flame,
        looping=True, spawn_rate_or_count=86.0, lifetime=(0.13, 0.21), size=(22.0, 30.0),
        color=(7.80, 3.45, 0.44, 1.0), speed=(4.0, 14.0), sphere_radius=2.8,
        cone_angle=180.0, gravity_z=12.0, drag=4.5, curl_strength=28.0, curl_freq=4.5,
        local_space=True, sort_order_hint=15,
    )
    nb.configure_common_emitter(
        sys_fb_trail, TPL_FOUNTAIN, "EmberSparks", mat_cinder,
        looping=True, spawn_rate_or_count=72.0, lifetime=(0.28, 0.60), size=(3.6, 6.8),
        color=(5.60, 2.35, 0.36, 0.98), speed=(38.0, 125.0), sphere_radius=9.0,
        cone_angle=180.0, gravity_z=-240.0, drag=1.5, curl_strength=95.0, curl_freq=5.0,
        rotation_rate_deg=180.0, sort_order_hint=20,
    )
    nb.compile_and_save(sys_fb_trail, pkg)
    built.append(pkg)

    # 2. NS_Ashen_Fireball_Impact — concussive fireburst + dark billowing soot puff + scattering hot embers (0.8-1.2s)
    sys_fb_imp, pkg = nb.create_empty_system("NS_Ashen_Fireball_Impact")
    nb.configure_common_emitter(
        sys_fb_imp, TPL_OMNI_BURST, "SootBillow", mat_smoke,
        looping=False, spawn_rate_or_count=20, lifetime=(0.68, 1.15), size=(54.0, 90.0),
        color=(0.11, 0.095, 0.088, 0.48), speed=(85.0, 240.0), sphere_radius=18.0,
        gravity_z=68.0, drag=3.2, curl_strength=130.0, curl_freq=2.2,
        rotation_rate_deg=60.0, sort_order_hint=0,
    )
    nb.configure_common_emitter(
        sys_fb_imp, TPL_OMNI_BURST, "FireBurst", mat_flame,
        looping=False, spawn_rate_or_count=38, lifetime=(0.28, 0.54), size=(48.0, 86.0),
        color=(3.50, 1.45, 0.30, 0.98), speed=(110.0, 320.0), sphere_radius=14.0,
        gravity_z=95.0, drag=4.2, curl_strength=120.0, curl_freq=3.2,
        sort_order_hint=10,
    )
    nb.configure_common_emitter(
        sys_fb_imp, TPL_OMNI_BURST, "ScatterEmbers", mat_cinder,
        looping=False, spawn_rate_or_count=60, lifetime=(0.45, 0.98), size=(3.8, 7.6),
        color=(3.80, 1.55, 0.30, 0.98), speed=(220.0, 560.0), sphere_radius=12.0,
        gravity_z=-740.0, drag=1.7, curl_strength=85.0, curl_freq=4.5,
        rotation_rate_deg=240.0, sort_order_hint=20,
    )
    nb.compile_and_save(sys_fb_imp, pkg)
    built.append(pkg)

    # 3. NS_Ashen_Cinderball_Trail — fierce local-space smoked ember-crimson head + continuous ash-soot & crimson
    #    flame wake (zero beaded gaps, zero magenta!) + jagged cinder flecks
    sys_cb_trail, pkg = nb.create_empty_system("NS_Ashen_Cinderball_Trail")
    nb.configure_common_emitter(
        sys_cb_trail, TPL_FOUNTAIN, "AshSootTrail", mat_smoke,
        looping=True, spawn_rate_or_count=102.0, lifetime=(0.38, 0.66), size=(24.0, 40.0),
        color=(0.12, 0.105, 0.10, 0.20), speed=(8.0, 28.0), sphere_radius=5.5,
        cone_angle=180.0, gravity_z=34.0, drag=1.7, curl_strength=96.0, curl_freq=3.0,
        rotation_rate_deg=68.0, sort_order_hint=0,
    )
    nb.configure_common_emitter(
        sys_cb_trail, TPL_FOUNTAIN, "CinderCore", mat_flame,
        looping=True, spawn_rate_or_count=155.0, lifetime=(0.14, 0.24), size=(19.0, 32.0),
        color=(7.40, 1.18, 0.10, 0.98), speed=(8.0, 24.0), sphere_radius=4.2,
        cone_angle=180.0, gravity_z=28.0, drag=2.6, curl_strength=88.0, curl_freq=4.6,
        sort_order_hint=10,
    )
    nb.configure_common_emitter(
        sys_cb_trail, TPL_FOUNTAIN, "LeadingCinderCore", mat_flame,
        looping=True, spawn_rate_or_count=84.0, lifetime=(0.12, 0.19), size=(20.0, 28.0),
        color=(9.60, 1.55, 0.12, 1.0), speed=(4.0, 14.0), sphere_radius=2.5,
        cone_angle=180.0, gravity_z=10.0, drag=4.5, curl_strength=34.0, curl_freq=4.8,
        local_space=True, sort_order_hint=15,
    )
    nb.configure_common_emitter(
        sys_cb_trail, TPL_FOUNTAIN, "JaggedCinders", mat_cinder,
        looping=True, spawn_rate_or_count=76.0, lifetime=(0.28, 0.56), size=(4.0, 7.4),
        color=(6.20, 1.15, 0.14, 0.98), speed=(42.0, 138.0), sphere_radius=8.5,
        cone_angle=180.0, gravity_z=-210.0, drag=1.4, curl_strength=115.0, curl_freq=5.2,
        rotation_rate_deg=260.0, sort_order_hint=20,
    )
    nb.compile_and_save(sys_cb_trail, pkg)
    built.append(pkg)

    # 4. NS_Ashen_Cinderball_Impact — punchy cinder burst + dense ash-soot puff + flying hot cinders
    sys_cb_imp, pkg = nb.create_empty_system("NS_Ashen_Cinderball_Impact")
    nb.configure_common_emitter(
        sys_cb_imp, TPL_OMNI_BURST, "DenseAshPuff", mat_smoke,
        looping=False, spawn_rate_or_count=22, lifetime=(0.66, 1.12), size=(46.0, 80.0),
        color=(0.098, 0.086, 0.084, 0.52), speed=(75.0, 225.0), sphere_radius=15.0,
        gravity_z=52.0, drag=3.0, curl_strength=135.0, curl_freq=2.5,
        rotation_rate_deg=65.0, sort_order_hint=0,
    )
    nb.configure_common_emitter(
        sys_cb_imp, TPL_OMNI_BURST, "CinderBurst", mat_flame,
        looping=False, spawn_rate_or_count=34, lifetime=(0.24, 0.46), size=(40.0, 72.0),
        color=(3.80, 0.65, 0.12, 0.98), speed=(100.0, 290.0), sphere_radius=12.0,
        gravity_z=75.0, drag=4.4, curl_strength=130.0, curl_freq=3.8,
        sort_order_hint=10,
    )
    nb.configure_common_emitter(
        sys_cb_imp, TPL_OMNI_BURST, "FlyingCinders", mat_cinder,
        looping=False, spawn_rate_or_count=64, lifetime=(0.42, 0.92), size=(4.0, 7.8),
        color=(4.00, 0.78, 0.15, 0.98), speed=(240.0, 580.0), sphere_radius=10.0,
        gravity_z=-780.0, drag=1.6, curl_strength=95.0, curl_freq=4.8,
        rotation_rate_deg=280.0, sort_order_hint=20,
    )
    nb.compile_and_save(sys_cb_imp, pkg)
    built.append(pkg)

    # 5. NS_Ashen_Shaman_Cast — smoked ember-amber / muted ritual cinder-crimson flame + soot wisps + crackling cinders (zero magenta!)
    sys_shaman, pkg = nb.create_empty_system("NS_Ashen_Shaman_Cast")
    nb.configure_common_emitter(
        sys_shaman, TPL_FOUNTAIN, "SootWisps", mat_smoke,
        looping=True, spawn_rate_or_count=16.0, lifetime=(0.50, 0.88), size=(20.0, 34.0),
        color=(0.11, 0.095, 0.090, 0.38), speed=(14.0, 44.0), sphere_radius=10.0,
        cone_angle=52.0, cone_axis=(0.0, 0.0, 1.0), gravity_z=46.0, drag=1.7,
        curl_strength=95.0, curl_freq=2.8, rotation_rate_deg=48.0, sort_order_hint=0,
    )
    nb.configure_common_emitter(
        sys_shaman, TPL_FOUNTAIN, "RitualFlame", mat_flame,
        looping=True, spawn_rate_or_count=44.0, lifetime=(0.24, 0.42), size=(20.0, 36.0),
        color=(3.30, 0.95, 0.18, 0.96), speed=(18.0, 54.0), sphere_radius=8.0,
        cone_angle=42.0, cone_axis=(0.0, 0.0, 1.0), gravity_z=58.0, drag=1.9,
        curl_strength=80.0, curl_freq=4.2, sort_order_hint=10,
    )
    nb.configure_common_emitter(
        sys_shaman, TPL_FOUNTAIN, "CracklingCinders", mat_cinder,
        looping=True, spawn_rate_or_count=38.0, lifetime=(0.34, 0.72), size=(3.2, 6.2),
        color=(3.60, 1.08, 0.22, 0.98), speed=(42.0, 135.0), sphere_radius=13.0,
        cone_angle=95.0, cone_axis=(0.0, 0.0, 1.0), gravity_z=36.0, drag=1.8,
        curl_strength=135.0, curl_freq=5.2, rotation_rate_deg=220.0, sort_order_hint=20,
    )
    nb.compile_and_save(sys_shaman, pkg)
    built.append(pkg)

    # 6. NS_Ashen_GroundSlam_Impact — violent frame-0 weathered dark-slate flying rock chunks (gravity + bounce),
    #    lit warm weathered limestone-slate dust cloud (catches torchlight in crypts, natural stone dust in studio),
    #    and outward shockwave splinter ring!
    sys_slam, pkg = nb.create_empty_system("NS_Ashen_GroundSlam_Impact")
    nb.configure_common_emitter(
        sys_slam, TPL_DIR_BURST, "LowDustBurst", mat_stone_dust,
        looping=False, spawn_rate_or_count=26, lifetime=(0.72, 1.28), size=(56.0, 96.0),
        color=(0.30, 0.28, 0.25, 0.48), speed=(245.0, 520.0), sphere_radius=44.0,
        cone_angle=86.0, inner_cone_angle=58.0, cone_axis=(0.0, 0.0, 1.0),
        gravity_z=-95.0, drag=3.2, curl_strength=115.0, curl_freq=2.4,
        rotation_rate_deg=72.0, sort_order_hint=0,
    )
    nb.configure_common_emitter(
        sys_slam, TPL_DIR_BURST, "RockChunks", mat_rock,
        looping=False, spawn_rate_or_count=44, lifetime=(0.85, 1.45), size=(9.5, 19.0),
        color=(0.96, 0.95, 0.94, 1.0), speed=(320.0, 680.0), sphere_radius=34.0,
        cone_angle=64.0, inner_cone_angle=16.0, cone_axis=(0.0, 0.0, 1.0),
        gravity_z=-1480.0, drag=0.32, rotation_rate_deg=260.0, enable_collision=True,
    )
    nb.configure_common_emitter(
        sys_slam, TPL_DIR_BURST, "ShockwaveDebrisRing", mat_rock,
        looping=False, spawn_rate_or_count=48, lifetime=(0.40, 0.78), size=(4.5, 10.0),
        color=(0.88, 0.86, 0.84, 1.0), speed=(460.0, 820.0), sphere_radius=28.0,
        cone_angle=86.0, inner_cone_angle=70.0, cone_axis=(0.0, 0.0, 1.0),
        gravity_z=-1280.0, drag=0.75, rotation_rate_deg=320.0, enable_collision=True,
    )
    nb.compile_and_save(sys_slam, pkg)
    built.append(pkg)

    return built


TEXTURE_SPECS = (
    ("T_AshenVFX_Scorch_BC_A", "SRGB"),
    ("T_AshenVFX_Scorch_Ember_R", "LINEAR"),
    ("T_AshenVFX_Crack_BC_A", "SRGB"),
    ("T_AshenVFX_Crack_N", "NORMAL"),
    ("T_AshenVFX_Crack_R", "LINEAR"),
    ("T_AshenVFX_RockChunk_4x4", "SRGB"),
    ("T_AshenVFX_DustBillow_4x4", "SRGB"),
    ("T_AshenVFX_CinderFleck_4x4", "SRGB"),
)


def ensure_procedural_textures(out_dir: Path) -> dict[str, tuple[Path, str]]:
    """Generate textures in-process when numpy+PIL are available, else via system python."""
    out_dir.mkdir(parents=True, exist_ok=True)
    if HAS_NUMPY_PIL:
        return generate_procedural_textures(out_dir)
    py_exe = shutil.which("python") or shutil.which("python3")
    if not py_exe:
        raise RuntimeError("System python with numpy+PIL not found on PATH for procedural texture generation.")
    script_path = Path(__file__).resolve()
    res = subprocess.run(
        [py_exe, str(script_path), "--generate-textures", str(out_dir)],
        capture_output=True,
        text=True,
        check=False,
    )
    if res.returncode != 0:
        raise RuntimeError(f"Texture generator failed (exit {res.returncode}): {res.stderr or res.stdout}")
    tex_map: dict[str, tuple[Path, str]] = {}
    for name, kind in TEXTURE_SPECS:
        p = out_dir / f"{name}.png"
        if not p.is_file():
            raise RuntimeError(f"Expected generated texture missing: {p}")
        tex_map[name] = (p, kind)
    return tex_map


def main() -> int:
    if len(sys.argv) >= 3 and sys.argv[1] == "--generate-textures":
        out = Path(sys.argv[2])
        res = generate_procedural_textures(out)
        print(f"WAVE1_VFX_TEXTURES_OK count={len(res)} dir={out}")
        return 0

    import unreal

    tmp_tex_dir = repo_path("Saved", "Temp", "Wave1VFX_TexBuild")
    if tmp_tex_dir.exists():
        shutil.rmtree(tmp_tex_dir)
    try:
        tex_map = ensure_procedural_textures(tmp_tex_dir)
        textures = _import_textures_to_ue(unreal, tex_map)

        decal_scorch = _build_decal_scorch_mark(
            unreal, textures["T_AshenVFX_Scorch_BC_A"], textures["T_AshenVFX_Scorch_Ember_R"]
        )
        decal_crack = _build_decal_groundslam_crack(
            unreal,
            textures["T_AshenVFX_Crack_BC_A"],
            textures["T_AshenVFX_Crack_N"],
            textures["T_AshenVFX_Crack_R"],
        )

        mats = {
            "M_AshenVFX_NotchB_Flame": _build_notchb_flame_material(unreal),
            "M_AshenVFX_NotchB_SootSmoke": _build_4x4_sprite_material(
                unreal, "M_AshenVFX_NotchB_SootSmoke", textures["T_AshenVFX_DustBillow_4x4"], "SOOT_SMOKE"
            ),
            "M_AshenVFX_StoneDust": _build_4x4_sprite_material(
                unreal, "M_AshenVFX_StoneDust", textures["T_AshenVFX_DustBillow_4x4"], "STONE_DUST"
            ),
            "M_AshenVFX_RockChunk": _build_4x4_sprite_material(
                unreal, "M_AshenVFX_RockChunk", textures["T_AshenVFX_RockChunk_4x4"], "ROCK_CHUNK"
            ),
            "M_AshenVFX_CinderFleck": _build_4x4_sprite_material(
                unreal, "M_AshenVFX_CinderFleck", textures["T_AshenVFX_CinderFleck_4x4"], "CINDER_FLECK"
            ),
        }

        systems = build_all_niagara_systems(unreal, mats)

        # Verify every expected asset exists and loads cleanly (fail-closed!)
        expected = [
            f"{TEX_PKG}/{n}" for n in tex_map
        ] + [
            f"{MAT_PKG}/M_Decal_Scorch_Mark",
            f"{MAT_PKG}/M_Decal_GroundSlam_Crack",
            f"{MAT_PKG}/M_AshenVFX_NotchB_Flame",
            f"{MAT_PKG}/M_AshenVFX_NotchB_SootSmoke",
            f"{MAT_PKG}/M_AshenVFX_StoneDust",
            f"{MAT_PKG}/M_AshenVFX_RockChunk",
            f"{MAT_PKG}/M_AshenVFX_CinderFleck",
        ] + systems
        missing = [p for p in expected if not unreal.EditorAssetLibrary.does_asset_exist(p)]
        if missing:
            raise RuntimeError(f"Missing expected Wave 1 VFX assets: {missing}")

        unreal.log(
            f"WAVE1_VFX_BUILD_OK textures={len(textures)} decals=2 sprite_mats={len(mats)} niagara={len(systems)}"
        )
        return 0
    finally:
        if tmp_tex_dir.exists():
            shutil.rmtree(tmp_tex_dir, ignore_errors=True)


if __name__ == "__main__":
    raise SystemExit(main())
