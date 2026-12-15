"""Wave 1 Notch B VFX textures: the deterministic $0 numpy generators (split out of tools/ue5_build_wave1_vfx.py).

Pure numpy + PIL (no `unreal`), so the UE builder runs this under the system python and imports the PNGs it writes.
Noise helpers live in tools/lib/proc_noise.py. Seeds 3801-3805; regenerating gives byte-identical PNGs.

Usage: py -3 tools/pipeline/gen_wave1_vfx_textures.py <out_dir>
"""
from __future__ import annotations

import json
import math
import os
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "lib"))
from proc_noise import fbm, save_png, smoothstep  # noqa: E402

# (asset name, import kind) in generation order; kind in {'SRGB', 'LINEAR', 'NORMAL'}.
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


def _generate_scorch_textures(out_dir: Path) -> tuple[Path, Path]:
    size = 1024
    rng = np.random.default_rng(3801)
    y, x = np.mgrid[0:size, 0:size].astype(np.float32)
    u = (x + 0.5) / size - 0.5
    v = (y + 0.5) / size - 0.5
    r = np.sqrt(u * u + v * v)
    ang = np.arctan2(v, u)

    n_coarse = fbm(size, size, 6, 4, rng, 0.55)
    n_fine = fbm(size, size, 24, 4, rng, 0.52)

    ang_norm = (ang + math.pi) / (2.0 * math.pi)
    ray_1d = np.zeros(size, dtype=np.float32)
    for k, amp in [(9, 0.35), (17, 0.28), (31, 0.22), (53, 0.15)]:
        phase = float(rng.random() * 2.0 * math.pi)
        ray_1d += amp * (0.5 + 0.5 * np.sin(np.linspace(0, 2 * math.pi * k, size, endpoint=False) + phase))
    ray_idx = np.clip((ang_norm * size).astype(np.int32), 0, size - 1)
    rays = ray_1d[ray_idx]

    r_warp = r + (n_coarse - 0.5) * 0.13 + (n_fine - 0.5) * 0.045 - (rays - 0.45) * 0.095
    outer_env = 1.0 - smoothstep(0.32, 0.455, r)
    soot_mask = (1.0 - smoothstep(0.08, 0.40, r_warp)) * outer_env
    fringe_break = smoothstep(0.18, 0.72, n_fine + soot_mask * 0.65)
    alpha = np.clip(soot_mask * (0.55 + 0.45 * fringe_break) * 1.15, 0.0, 1.0)
    alpha = np.where(r >= 0.465, 0.0, alpha)

    core_black = 1.0 - smoothstep(0.02, 0.23, r_warp)
    ash_ring = smoothstep(0.06, 0.16, r_warp) * (1.0 - smoothstep(0.18, 0.30, r_warp))
    ash_speck = ash_ring * smoothstep(0.45, 0.78, n_fine)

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
    veins = 1.0 - smoothstep(0.012, 0.065, crack_field)
    hot_flecks = smoothstep(0.66, 0.88, n_fine)
    ember_center = (1.0 - smoothstep(0.03, 0.24, r_warp)) * outer_env
    ember_mask = np.clip(ember_center * (veins * 0.82 + hot_flecks * 0.62), 0.0, 1.0)
    roughness = np.clip(0.88 + 0.09 * (1.0 - n_fine) * soot_mask, 0.80, 0.98)
    height = np.clip(0.5 - core_black * 0.35 + (n_fine - 0.5) * 0.2, 0.0, 1.0)
    ember_r = np.stack([ember_mask, roughness, height], axis=2)

    p_bc = out_dir / "T_AshenVFX_Scorch_BC_A.png"
    p_er = out_dir / "T_AshenVFX_Scorch_Ember_R.png"
    save_png(bc_a, p_bc)
    save_png(ember_r, p_er)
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

    n_coarse = fbm(size, size, 8, 4, rng, 0.55)
    n_fine = fbm(size, size, 32, 4, rng, 0.55)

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
    core_shatter = (1.0 - smoothstep(0.020, 0.088, r_warp)) * smoothstep(0.32, 0.72, n_fine * 0.65 + depth_buf * 0.75)

    env = 1.0 - smoothstep(0.37, 0.455, r)
    crack_mask = np.clip(depth_buf * (0.92 + 0.28 * n_fine) + core_shatter * 0.90, 0.0, 1.0) * env

    # Razor-clean feathered alpha strictly on fracture veins (zero matte halo bleaching surrounding wet stone!)
    alpha = smoothstep(0.14, 0.42, crack_mask) * env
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
    save_png(bc_a, p_bc)
    save_png(norm_rgb, p_n)
    save_png(orm, p_r)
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
            grain = fbm(tile, tile, 6, 4, rng, 0.55)
            micro = fbm(tile, tile, 18, 3, rng, 0.50)

            sdf, facet_id, facet_shades = _bounded_polygon_sdf(
                tu, tv, rng, n_sides, 0.28, 0.40, aspect_x, aspect_y, grain, 0.032
            )
            alpha = 1.0 - smoothstep(-0.012, 0.010, sdf)
            dome = np.clip(-sdf / 0.30, 0.0, 1.0)
            shade_map = facet_shades[facet_id]
            top_light = np.clip(0.50 - tv * 1.15 - tu * 0.45, 0.08, 1.0)
            bevel = smoothstep(0.02, 0.24, dome)
            # Calibrate in linear space to grounded weathered dark-slate (~0.08-0.17 linear) -> encode sRGB
            tile_base = float(rng.uniform(0.075, 0.155))
            facet_mod = (0.48 + 0.78 * top_light * shade_map) * (0.74 + 0.36 * bevel)
            lin_lum = tile_base * facet_mod + (micro - 0.5) * 0.028
            edge_rim = (1.0 - smoothstep(0.0, 0.040, -sdf)) * smoothstep(0.55, 0.92, top_light) * 0.028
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
    save_png(sheet, p)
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
            wx = fbm(tile, tile, 4, 4, rng, 0.55) - 0.5
            wy = fbm(tile, tile, 4, 4, rng, 0.55) - 0.5
            n1 = fbm(tile, tile, 6, 4, rng, 0.56)
            n2 = fbm(tile, tile, 16, 3, rng, 0.52)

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
            env = 1.0 - smoothstep(0.35, 0.465, r_tile)
            billow = np.clip(density * (0.44 + 1.05 * n1) * (0.68 + 0.50 * n2) * env, 0.0, 1.0)
            alpha = np.clip(smoothstep(0.06, 0.50, billow), 0.0, 1.0)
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
    save_png(sheet, p)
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
            grain = fbm(tile, tile, 6, 3, rng, 0.55)

            sdf, _, _ = _bounded_polygon_sdf(
                tu, tv, rng, n_sides, 0.25, 0.39, aspect_x, aspect_y, grain, 0.025
            )
            alpha = 1.0 - smoothstep(-0.02, 0.025, sdf)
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
    save_png(sheet, p)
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


def main() -> int:
    if len(sys.argv) != 2:
        print("usage: gen_wave1_vfx_textures.py <out_dir>", file=sys.stderr)
        return 2
    out = Path(sys.argv[1])
    res = generate_procedural_textures(out)
    missing = [n for n, _ in TEXTURE_SPECS if n not in res or not res[n][0].is_file()]
    if missing:
        print(f"WAVE1_VFX_TEXTURES_FAIL missing={missing}", file=sys.stderr)
        return 1
    (out / "textures.json").write_text(json.dumps([list(s) for s in TEXTURE_SPECS]), encoding="utf-8")
    print(f"WAVE1_VFX_TEXTURES_OK count={len(res)} dir={out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
