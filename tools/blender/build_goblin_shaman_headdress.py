#!/usr/bin/env python3
"""
Ashen Spire — $0 Goblin Shaman Ritual Skull-Headdress Builder & Cycles PBR Baker (Blender 5.2)
----------------------------------------------------------------------------------------------
Authors a grounded dark-fantasy Notch B ritual bone-skull headdress with sweeping notched
antler-horn crown, snug Goblin-head-fitted weathered leather brow-band & crown harness,
and rigidly bolted bone fang/fetish charms + tarnished bronze wire rings (zero dangling strips).

Coordinate & Socket Contract:
  - Scene units: 1 Blender unit = 1 cm (METRIC scale_length=0.01, matching SKM_Monster_Goblin_Floor1)
  - Local origin (0, 0, 0) = Goblin rest-pose cranium anchor (0.0, -2.0, 141.5) cm
  - Forward = -Y (in Blender, exports to UE5 via export_static_mesh_fbx), Up = +Z, Left = +X
  - Attached on SKM_Monster_Goblin_Floor1 via `head_accessory_socket` in tools/pipeline/socket_contract.json

Outputs:
  - ArtSource/Exports/Props/SM_Prop_GoblinShamanHeaddress_01.fbx (low-poly + UCX_ hull)
  - ArtSource/Textures/Props/GoblinShamanHeaddress/T_GoblinShamanHeaddress_{D,N,ARM}.png (2048px)
  - ArtSource/QA/GoblinShamanHeaddress_bake_qa.json (fail-closed PBR + skull-fit gate)
  - ArtSource/QA/GoblinShamanHeaddress_pbr_maps.png (Albedo / Normal / Roughness / AO preview)
  - <qa-dir>/blender_gate1_sheet.png (Front, 3/4, Side, Back turnaround fitted on Goblin head)
"""
from __future__ import annotations

import argparse
import json
import math
import os
import sys
from pathlib import Path

import bmesh
import bpy
import numpy as np
from mathutils import Euler, Matrix, Vector
from mathutils.bvhtree import BVHTree

_TOOLS_BLENDER = os.path.dirname(os.path.abspath(__file__))
_TOOLS_DIR = os.path.dirname(_TOOLS_BLENDER)
if _TOOLS_BLENDER not in sys.path:
    sys.path.insert(0, _TOOLS_BLENDER)
if _TOOLS_DIR not in sys.path:
    sys.path.insert(0, _TOOLS_DIR)

from ashen_paths import repo_path
from lib.ue5_fbx_export import enforce_ue5_scene_units_and_fps, export_static_mesh_fbx

# Canonical Goblin rest-pose skull anchor in Blender cm (Front=-Y, Left=+X, Up=+Z)
SKULL_ANCHOR_CM = Vector((0.0, -2.0, 141.5))

OUT_FBX = repo_path("ArtSource", "Exports", "Props", "SM_Prop_GoblinShamanHeaddress_01.fbx")
OUT_TEX_DIR = repo_path("ArtSource", "Textures", "Props", "GoblinShamanHeaddress")
OUT_QA_DIR = repo_path("ArtSource", "QA")
DEFAULT_GOBLIN_RIG = repo_path("ArtSource", "Exports", "Goblin", "Goblin_Floor1_MasterRig.blend")

TEX_RES = 2048
MAT_IDX_LEATHER = 0
MAT_IDX_BONE = 1
MAT_IDX_HORN = 2
MAT_IDX_BRONZE = 3
MAT_IDX_CAVITY = 4


def _parse_args() -> argparse.Namespace:
    argv = sys.argv[sys.argv.index("--") + 1 :] if "--" in sys.argv else []
    p = argparse.ArgumentParser(description="Build Goblin Shaman ritual skull-headdress + 2K Cycles PBR bake")
    p.add_argument("--goblin-rig", type=str, default=str(DEFAULT_GOBLIN_RIG), help="Optional Goblin .blend or .fbx for exact skull fit & Gate 1 turnaround")
    p.add_argument("--qa-dir", type=str, default=str(OUT_QA_DIR), help="Directory for blender_gate1_sheet.png")
    p.add_argument("--tex-res", type=int, default=TEX_RES, help="Baked PBR texture resolution (default 2048)")
    p.add_argument("--samples", type=int, default=32, help="Cycles bake samples (default 32)")
    return p.parse_args(argv)


# ---------------------------------------------------------------------------
# Skull Contour Sampler (exact Goblin BVH when rig available + measured fallback)
# ---------------------------------------------------------------------------
class SkullContour:
    """Provides exact Goblin skull surface radius in headdress-local cm (origin at SKULL_ANCHOR_CM)."""

    def __init__(self, goblin_obj: bpy.types.Object | None):
        self.goblin_obj = goblin_obj
        self.bvh: BVHTree | None = None
        self.ear_pts_local: list[Vector] = []
        if goblin_obj is not None:
            depsgraph = bpy.context.evaluated_depsgraph_get()
            eval_obj = goblin_obj.evaluated_get(depsgraph)
            me = eval_obj.to_mesh()
            mw = goblin_obj.matrix_world.copy()
            # Build BVH of cranium vertices ONLY (exclude protruding ear tips |x| > 10.6 so straps hug skull cleanly)
            bm = bmesh.new()
            bm.from_mesh(me)
            bm.transform(mw)
            # Translate into headdress-local coordinates
            bm.transform(Matrix.Translation(-SKULL_ANCHOR_CM))
            # Separate ear vertices for clearance auditing
            for v in bm.verts:
                if abs(v.co.x) >= 9.6 and -8.0 <= v.co.y <= 9.0 and -9.5 <= v.co.z <= 3.5:
                    self.ear_pts_local.append(v.co.copy())
            # Strip far ear geometry (>10.55 cm lateral) from the skull-fit BVH so raycasts hit temple bone, not ear lobes
            ear_verts = [v for v in bm.verts if abs(v.co.x) > 10.55 or v.co.z < -12.0]
            if ear_verts:
                bmesh.ops.delete(bm, geom=ear_verts, context="VERTS")
            bmesh.ops.triangulate(bm, faces=bm.faces[:])
            self.bvh = BVHTree.FromBMesh(bm)
            bm.free()
            eval_obj.to_mesh_clear()

    def surface_radius(self, theta: float, z_local: float) -> float:
        """Ray from (0, 0, z_local) along (sin(theta), -cos(theta), 0); theta=0 is front (-Y), pi/2 is left (+X)."""
        dx = math.sin(theta)
        dy = -math.cos(theta)
        if self.bvh is not None:
            # Cast from outside inward so we always hit the outer skin surface cleanly
            outer_origin = Vector((dx * 26.0, dy * 26.0, z_local))
            inward_dir = Vector((-dx, -dy, 0.0))
            loc, _nrm, _idx, _dist = self.bvh.ray_cast(outer_origin, inward_dir, 26.0)
            if loc is not None:
                r = math.hypot(loc.x, loc.y)
                if 3.5 <= r <= 15.5:
                    return r
        # Measured Goblin Floor 1 cranium fallback (matches Goblin_Floor1_MasterRig.blend within ~2 mm)
        z_norm = max(-1.0, min(1.0, (z_local - 0.5) / 8.2))
        dome = math.sqrt(max(0.05, 1.0 - 0.72 * max(0.0, z_norm) ** 2.1))
        rx = 10.35 * dome
        ry_front = 12.6 * dome
        ry_back = 12.3 * dome
        ry = ry_front if math.cos(theta) >= 0.0 else ry_back
        return 1.0 / math.hypot(math.sin(theta) / max(1e-3, rx), math.cos(theta) / max(1e-3, ry))

    def crown_z(self, x_local: float, y_local: float) -> float:
        """Top surface Z of Goblin skull at (x_local, y_local) in headdress-local cm."""
        if self.bvh is not None:
            origin = Vector((x_local, y_local, 22.0))
            loc, _nrm, _idx, _dist = self.bvh.ray_cast(origin, Vector((0.0, 0.0, -1.0)), 30.0)
            if loc is not None and -4.0 <= loc.z <= 12.0:
                return float(loc.z)
        # Smooth ellipsoid fallback matching top crown Z_local=+8.45 cm
        u = (x_local / 10.2) ** 2 + ((y_local + 0.4) / 12.4) ** 2
        return 8.45 * math.sqrt(max(0.0, 1.0 - min(0.98, u)))


# ---------------------------------------------------------------------------
# Procedural BMesh Geometry Primitives (clean quads, watertight, solid)
# ---------------------------------------------------------------------------
def _orthonormal_frame(tangent: Vector, up_hint: Vector = Vector((0.0, 0.0, 1.0))) -> tuple[Vector, Vector, Vector]:
    t = tangent.normalized()
    if abs(t.dot(up_hint)) > 0.96:
        up_hint = Vector((1.0, 0.0, 0.0))
    n = up_hint.cross(t).normalized()
    b = t.cross(n).normalized()
    return t, n, b


def _add_lofted_tube(
    bm: bmesh.types.BMesh,
    centers: list[Vector],
    radii: list[tuple[float, float]],
    n_seg: int,
    mat_idx: int,
    cap_start: bool = True,
    cap_end: bool = True,
    ring_amp: float = 0.0,
    ring_freq: float = 0.0,
    flute_amp: float = 0.0,
    flute_n: int = 5,
    notch_specs: list[tuple[float, float, float, float]] | None = None,
    twist_rad: float = 0.0,
) -> list[list[bmesh.types.BMVert]]:
    """Build a watertight lofted organic tube/horn/fang along `centers` with elliptical cross-section,
    sculpted growth rings, subtle longitudinal flutes, and optional battle notches."""
    n_pts = len(centers)
    rings: list[list[bmesh.types.BMVert]] = []
    prev_n = None

    for i, c in enumerate(centers):
        t_frac = i / max(1, n_pts - 1)
        if i == 0:
            tang = (centers[1] - centers[0]).normalized()
        elif i == n_pts - 1:
            tang = (centers[-1] - centers[-2]).normalized()
        else:
            tang = (centers[i + 1] - centers[i - 1]).normalized()

        if prev_n is None:
            _, n_vec, b_vec = _orthonormal_frame(tang)
        else:
            # Parallel transport frame prevents twisting artifacts along curved horns
            n_vec = prev_n - tang * prev_n.dot(tang)
            if n_vec.length < 1e-4:
                _, n_vec, _ = _orthonormal_frame(tang)
            else:
                n_vec.normalize()
            b_vec = tang.cross(n_vec).normalized()
        prev_n = n_vec

        rx, ry = radii[i]
        # Circumferential growth rings concentrated on lower/mid shaft (fade smoothly near tips)
        ring_fade = max(0.0, 1.0 - max(0.0, (t_frac - 0.62) / 0.34))
        ring_mod = 1.0 + ring_amp * ring_fade * math.sin(t_frac * ring_freq * 2.0 * math.pi)
        ang_twist = twist_rad * t_frac

        ring: list[bmesh.types.BMVert] = []
        for s in range(n_seg):
            a = 2.0 * math.pi * s / n_seg + ang_twist
            flute = 1.0 + flute_amp * math.cos(flute_n * a + 0.4)
            # Optional carved battle notches: (t_center, t_width, angle_rad, depth_frac)
            notch_scale = 1.0
            if notch_specs:
                for tc, tw, ang0, depth in notch_specs:
                    dt = abs(t_frac - tc) / max(1e-4, tw)
                    if dt < 1.0:
                        da = abs(math.atan2(math.sin(a - ang0), math.cos(a - ang0)))
                        if da < 1.05:
                            w = (1.0 - dt * dt) * math.cos(da * math.pi / 2.1)
                            notch_scale *= max(0.45, 1.0 - depth * w)

            ux = math.cos(a) * rx * ring_mod * flute * notch_scale
            uy = math.sin(a) * ry * ring_mod * flute * notch_scale
            pos = c + n_vec * ux + b_vec * uy
            ring.append(bm.verts.new(pos))
        rings.append(ring)

    for i in range(n_pts - 1):
        r0 = rings[i]
        r1 = rings[i + 1]
        for s in range(n_seg):
            sn = (s + 1) % n_seg
            try:
                f = bm.faces.new((r0[s], r0[sn], r1[sn], r1[s]))
                f.material_index = mat_idx
                f.smooth = True
            except ValueError:
                pass

    if cap_start:
        c0 = sum((v.co for v in rings[0]), Vector()) / n_seg
        vc = bm.verts.new(c0)
        for s in range(n_seg):
            sn = (s + 1) % n_seg
            try:
                f = bm.faces.new((rings[0][sn], rings[0][s], vc))
                f.material_index = mat_idx
                f.smooth = True
            except ValueError:
                pass
    if cap_end:
        # Tapered solid tip cap
        t_end = (centers[-1] - centers[-2]).normalized()
        c1 = sum((v.co for v in rings[-1]), Vector()) / n_seg + t_end * (radii[-1][0] * 0.55)
        vc = bm.verts.new(c1)
        for s in range(n_seg):
            sn = (s + 1) % n_seg
            try:
                f = bm.faces.new((rings[-1][s], rings[-1][sn], vc))
                f.material_index = mat_idx
                f.smooth = True
            except ValueError:
                pass
    return rings


def _add_bronze_ring(
    bm: bmesh.types.BMesh,
    center: Vector,
    axis: Vector,
    major_r: float,
    minor_r: float,
    n_major: int = 18,
    n_minor: int = 8,
    mat_idx: int = MAT_IDX_BRONZE,
    aspect_y: float = 1.0,
) -> None:
    """Add a forged, slightly hammered tarnished bronze binding ring."""
    t, n_vec, b_vec = _orthonormal_frame(axis)
    rings: list[list[bmesh.types.BMVert]] = []
    for i in range(n_major):
        a = 2.0 * math.pi * i / n_major
        # Subtle hand-forged organic irregularity (not machine-CAD perfect)
        wob = 1.0 + 0.03 * math.sin(3.0 * a + 0.7)
        radial = (n_vec * math.cos(a) + b_vec * (math.sin(a) * aspect_y))
        rc = center + radial * (major_r * wob)
        rad_dir = radial.normalized()
        ring = []
        for j in range(n_minor):
            b = 2.0 * math.pi * j / n_minor
            p = rc + rad_dir * (math.cos(b) * minor_r) + t * (math.sin(b) * minor_r * 1.15)
            ring.append(bm.verts.new(p))
        rings.append(ring)

    for i in range(n_major):
        r0 = rings[i]
        r1 = rings[(i + 1) % n_major]
        for j in range(n_minor):
            jn = (j + 1) % n_minor
            try:
                f = bm.faces.new((r0[j], r1[j], r1[jn], r0[jn]))
                f.material_index = mat_idx
                f.smooth = True
            except ValueError:
                pass


def _add_rivet_stud(
    bm: bmesh.types.BMesh,
    pos: Vector,
    normal: Vector,
    radius: float = 0.52,
    height: float = 0.38,
    mat_idx: int = MAT_IDX_BRONZE,
) -> None:
    """Add a hammered domed bronze rivet seated flush onto leather straps."""
    n = normal.normalized()
    _, u, v = _orthonormal_frame(n)
    n_seg = 10
    base_ring = []
    mid_ring = []
    for i in range(n_seg):
        a = 2.0 * math.pi * i / n_seg
        d = u * math.cos(a) + v * math.sin(a)
        base_ring.append(bm.verts.new(pos - n * 0.12 + d * radius))
        mid_ring.append(bm.verts.new(pos + n * (height * 0.55) + d * (radius * 0.78)))
    apex = bm.verts.new(pos + n * height)
    for i in range(n_seg):
        inext = (i + 1) % n_seg
        f1 = bm.faces.new((base_ring[i], base_ring[inext], mid_ring[inext], mid_ring[i]))
        f1.material_index = mat_idx
        f1.smooth = True
        f2 = bm.faces.new((mid_ring[i], mid_ring[inext], apex))
        f2.material_index = mat_idx
        f2.smooth = True


# ---------------------------------------------------------------------------
# 1. Fitted Weathered Leather Brow-Band & Cross-Crown Harness
# ---------------------------------------------------------------------------
def _build_leather_brow_band_and_harness(bm: bmesh.types.BMesh, skull: SkullContour) -> None:
    n_theta = 36
    # Vertical cross-section profile of leather brow-band (closed loop of 8 vertices around inner/outer bevels)
    # (frac_h in [0..1], extra_r_out_cm, is_inner)
    sec_profile = [
        (0.06, 0.05, True),
        (0.94, 0.05, True),
        (1.00, 0.42, False),
        (0.86, 0.88, False),
        (0.65, 1.02, False),
        (0.35, 1.04, False),
        (0.14, 0.90, False),
        (0.00, 0.44, False),
    ]
    n_sec = len(sec_profile)

    rings: list[list[bmesh.types.BMVert]] = []
    rivet_anchors: list[tuple[Vector, Vector]] = []

    for i in range(n_theta):
        theta = 2.0 * math.pi * i / n_theta  # 0=-Y front, pi/2=+X left, pi=+Y back
        c_front = math.cos(theta)  # +1 front, -1 back
        s_side = abs(math.sin(theta))  # +1 temples/ears

        # Arch cleanly ABOVE brow ridge (Z_local=+0.3..+5.0 in front), OVER ear roots (Z_local=+1.2..+4.9 on sides),
        # and snugly around occiput (Z_local=-1.2..+3.1 in back) -> 0 ear clip, 0 eye obstruction!
        z_bot = 0.25 * max(0.0, c_front) + 1.15 * (s_side ** 1.6) - 1.15 * max(0.0, -c_front)
        band_h = 4.65 * max(0.0, c_front) + 3.65 * (s_side ** 1.4) + 3.85 * max(0.0, -c_front)
        # Extra sculpted leather ridge thickness in front & rear cinch
        thick_scale = 1.0 + 0.18 * max(0.0, c_front) ** 2 + 0.12 * max(0.0, -c_front) ** 3

        dx, dy = math.sin(theta), -math.cos(theta)
        ring: list[bmesh.types.BMVert] = []
        for frac_h, extra_r, is_inner in sec_profile:
            z = z_bot + frac_h * band_h
            r_skull = skull.surface_radius(theta, z)
            # Subtle hand-cut weathered leather edge ripple (30% detail)
            ripple = 0.0 if is_inner else (0.07 * math.sin(6.0 * theta + 0.3) + 0.04 * math.cos(11.0 * theta))
            # Inner face sits snug at +0.12 cm outside skin (0 clipping, 0 visible gap!)
            r = r_skull + (0.12 if is_inner else (0.12 + extra_r * thick_scale + ripple))
            ring.append(bm.verts.new(Vector((dx * r, dy * r, z))))
        rings.append(ring)

        # Record rivet positions along temples & rear strap
        if i in (4, 7, 11, 14, 18, 22, 25, 29, 32):
            z_mid = z_bot + 0.50 * band_h
            r_out = skull.surface_radius(theta, z_mid) + 0.12 + 1.03 * thick_scale
            rivet_anchors.append((Vector((dx * r_out, dy * r_out, z_mid)), Vector((dx, dy, 0.08))))

    for i in range(n_theta):
        r0 = rings[i]
        r1 = rings[(i + 1) % n_theta]
        for s in range(n_sec):
            sn = (s + 1) % n_sec
            f = bm.faces.new((r0[s], r1[s], r1[sn], r0[sn]))
            f.material_index = MAT_IDX_LEATHER
            f.smooth = True

    # Rear cinch overlap leather patch at occiput (theta = pi, +Y back)
    cinch_pts = []
    for k in range(7):
        u = -1.0 + 2.0 * k / 6.0  # -1..+1 across back
        theta = math.pi + u * 0.28
        z_mid = -1.15 + 0.50 * 3.85
        r_out = skull.surface_radius(theta, z_mid) + 1.25
        cinch_pts.append(Vector((math.sin(theta) * r_out, -math.cos(theta) * r_out, z_mid)))
    _add_lofted_tube(
        bm,
        cinch_pts,
        [(0.45, 2.35) for _ in cinch_pts],
        n_seg=10,
        mat_idx=MAT_IDX_LEATHER,
    )

    # Rivets around brow-band
    for pos, nrm in rivet_anchors:
        _add_rivet_stud(bm, pos, nrm, radius=0.52, height=0.38, mat_idx=MAT_IDX_BRONZE)

    # Cross-crown leather straps hugging the Goblin cranium dome tightly (sagittal + coronal)
    def add_crown_strap(pts_xy: list[tuple[float, float]], half_w: float, thick: float, z_boost: float = 0.0) -> None:
        strap_rings: list[list[bmesh.types.BMVert]] = []
        n_p = len(pts_xy)
        pts_3d = [Vector((x, y, skull.crown_z(x, y) + 0.14 + z_boost)) for x, y in pts_xy]
        for idx, p in enumerate(pts_3d):
            if idx == 0:
                tang = (pts_3d[1] - pts_3d[0]).normalized()
            elif idx == n_p - 1:
                tang = (pts_3d[-1] - pts_3d[-2]).normalized()
            else:
                tang = (pts_3d[idx + 1] - pts_3d[idx - 1]).normalized()
            # Outward surface normal roughly pointing away from skull center (0, 0, -2)
            out_n = (p - Vector((0.0, 0.0, -2.5))).normalized()
            side = tang.cross(out_n).normalized()
            out_n = side.cross(tang).normalized()
            # Taper width slightly near ends where strap tucks into brow-band
            t_end = min(idx, n_p - 1 - idx) / 2.5
            w = half_w * (0.85 + 0.15 * min(1.0, t_end))
            # 6-point beveled strap cross section
            sec = [
                p - side * w - out_n * 0.10,
                p + side * w - out_n * 0.10,
                p + side * (w * 0.92) + out_n * (thick * 0.72),
                p + side * (w * 0.45) + out_n * thick,
                p - side * (w * 0.45) + out_n * thick,
                p - side * (w * 0.92) + out_n * (thick * 0.72),
            ]
            strap_rings.append([bm.verts.new(v) for v in sec])

        for idx in range(n_p - 1):
            r0, r1 = strap_rings[idx], strap_rings[idx + 1]
            for s in range(6):
                sn = (s + 1) % 6
                f = bm.faces.new((r0[s], r0[sn], r1[sn], r1[s]))
                f.material_index = MAT_IDX_LEATHER
                f.smooth = True
        for end_ring, flip in ((strap_rings[0], True), (strap_rings[-1], False)):
            verts = list(reversed(end_ring)) if flip else end_ring
            try:
                f = bm.faces.new(verts)
                f.material_index = MAT_IDX_LEATHER
            except ValueError:
                pass

    # Sagittal strap (front brow Y=-11.2 over crown to occiput Y=+10.6)
    sag_xy = [(0.0, -11.2 + 21.8 * k / 18.0) for k in range(19)]
    add_crown_strap(sag_xy, half_w=1.55, thick=0.72, z_boost=0.05)

    # Coronal strap (left temple X=+9.2 over crown to right temple X=-9.2 at Y=-1.0)
    cor_xy = [(9.2 - 18.4 * k / 16.0, -1.0) for k in range(17)]
    add_crown_strap(cor_xy, half_w=1.40, thick=0.68, z_boost=0.22)

    # Tarnished bronze crown ring & boss clamping the strap intersection on top of skull
    crown_top = Vector((0.0, -1.0, skull.crown_z(0.0, -1.0) + 0.95))
    _add_bronze_ring(bm, crown_top, Vector((0.0, 0.0, 1.0)), major_r=2.05, minor_r=0.45, mat_idx=MAT_IDX_BRONZE)
    _add_rivet_stud(bm, crown_top + Vector((0.0, 0.0, 0.15)), Vector((0.0, 0.0, 1.0)), radius=0.85, height=0.62, mat_idx=MAT_IDX_BRONZE)


# ---------------------------------------------------------------------------
# 2. Central Ritual Beast-Skull Totem Crest (Sculpted Cranium, Deep Orbits, Snout)
# ---------------------------------------------------------------------------
def _build_ritual_skull_crest(bm: bmesh.types.BMesh, skull: SkullContour) -> tuple[Vector, Vector]:
    """Build a bold, dark-fantasy horned-ram/dire-beast ritual skull perched on the forehead brow-band.
    Paints smooth per-vertex CavityMask (eye orbits, nasal aperture, brow suture) for organic sculpted shading,
    and conforms back-of-skull vertices cleanly outside the Goblin cranium BVH (0.0 mm clip, 0.0 mm gap).
    Returns (left_horn_base_pos, right_horn_base_pos) in headdress-local cm."""
    # Skull pivot nests tightly against the front-upper forehead (hugged flush in side profile, pitched 11 deg forward)
    r_brow = skull.surface_radius(0.0, 4.2)
    pivot = Vector((0.0, -(r_brow + 1.05), 7.95))
    rot_pitch = Matrix.Rotation(math.radians(-11.0), 3, "X")

    cav_layer = bm.verts.layers.float.get("cavity_mask") or bm.verts.layers.float.new("cavity_mask")

    def to_local(p_s: Vector) -> Vector:
        p = pivot + rot_pitch @ p_s
        # Conform back-of-skull vertices cleanly outside the Goblin cranium so there is ZERO skull clipping!
        if skull.bvh is not None and p.z <= 10.5:
            loc, nrm, _idx, _dist = skull.bvh.find_nearest(p)
            if loc is not None:
                signed = (p - loc).dot(nrm)
                if signed < 0.14:
                    p = loc + nrm * 0.14
        return p

    # Sculpted parametric beast skull shell (closed high-detail quad sphere deformed into anatomical skull planes):
    nu = 32
    nv = 22
    grid: list[list[bmesh.types.BMVert]] = []

    for iv in range(1, nv):
        phi = math.pi * iv / nv  # 0 = top-back crown (+Z), pi = lower snout (-Z)
        row: list[bmesh.types.BMVert] = []
        for iu in range(nu):
            ang = 2.0 * math.pi * iu / nu  # 0 = front (-Y), pi/2 = left (+X)
            sx = math.sin(phi) * math.sin(ang)
            sy = -math.sin(phi) * math.cos(ang)  # -1 = face front, +1 = back resting on forehead
            sz = math.cos(phi)  # +1 = top cranium, -1 = snout/jaw tip

            # Base proportions: broader upper cranium, tapering decisively into fierce beast snout
            taper_snout = 0.56 + 0.44 * max(0.0, min(1.0, (sz + 0.72) / 1.15))
            x = sx * 6.55 * taper_snout
            y = sy * (5.20 if sy < 0.0 else 3.20)
            z = sz * 6.95

            # Forward-jutting snout elongation on front-lower face
            front_w = max(0.0, -sy)
            if sz < 0.15:
                snout_push = (0.15 - sz) * front_w ** 1.5
                y -= 2.35 * snout_push
                x *= 1.0 - 0.24 * snout_push

            # Sculpted supraorbital brow ridge (bold V-shaped menacing arch above eye sockets!)
            brow_z = 0.24 - 0.10 * abs(sx)
            brow_d = math.exp(-((sz - brow_z) / 0.14) ** 2) * math.exp(-((abs(sx) - 0.42) / 0.34) ** 2) * (front_w ** 1.4)
            y -= 1.45 * brow_d
            z += 0.52 * brow_d

            # Prominent temporal zygomatic cheekbone arches sweeping back-outward
            cheek_d = math.exp(-((sz + 0.12) / 0.16) ** 2) * math.exp(-((abs(sx) - 0.78) / 0.22) ** 2) * max(0.0, 0.7 - sy)
            x += math.copysign(1.15 * cheek_d, x) if abs(x) > 0.01 else 0.0
            y -= 0.55 * cheek_d

            # Sharp sagittal cranial crest ridge on top-center
            crest_d = math.exp(-(sx / 0.16) ** 2) * max(0.0, sz - 0.22) ** 1.2
            z += 0.85 * crest_d

            # Horn-pedicle bosses on upper temples (strong bony sockets where main horns emerge!)
            ped_d = math.exp(-((abs(sx) - 0.56) / 0.20) ** 2) * math.exp(-((sz - 0.56) / 0.20) ** 2) * max(0.0, 0.55 - sy)
            x += math.copysign(1.05 * ped_d, x) if abs(x) > 0.01 else 0.0
            z += 0.95 * ped_d

            # Deeply recessed EYE ORBITS (smooth organic oval sockets — darkened smoothly via vertex CavityMask!)
            eye_u = (abs(sx) - 0.43) / 0.22
            eye_v = (sz - 0.02) / 0.18
            eye_r2 = eye_u * eye_u + eye_v * eye_v
            eye_cav = math.exp(-eye_r2 * 1.75) * (front_w ** 1.5)
            if eye_cav > 0.02:
                y += 3.15 * eye_cav
                z -= 0.18 * eye_cav

            # Recessed NASAL CAVITY (smooth piriform aperture on lower snout)
            nose_u = sx / 0.18
            nose_v = (sz + 0.44) / 0.21
            nose_cav = math.exp(-(nose_u * nose_u + nose_v * nose_v) * 1.95) * (front_w ** 1.8)
            if nose_cav > 0.02:
                y += 2.45 * nose_cav

            # Subtle central brow suture & weathered bone chip
            suture = 0.24 * math.exp(-(sx / 0.05) ** 2) * max(0.0, sz - 0.18) * front_w
            y += suture
            chip = 0.48 * math.exp(-((sx - 0.34) / 0.09) ** 2 - ((sz - 0.28) / 0.08) ** 2) * front_w
            y += chip

            v_bm = bm.verts.new(to_local(Vector((x, y, z))))
            # Smooth organic darkening inside eye sockets, nasal cavity, and brow suture (zero blocky edges!)
            raw_cav = max(eye_cav * 1.15, nose_cav * 1.15, suture * 1.6)
            t_cav = max(0.0, min(1.0, (raw_cav - 0.22) / 0.42))
            v_bm[cav_layer] = t_cav * t_cav * (3.0 - 2.0 * t_cav)
            row.append(v_bm)
        grid.append(row)

    top_pole = bm.verts.new(to_local(Vector((0.0, 0.0, 7.60))))
    bot_pole = bm.verts.new(to_local(Vector((0.0, -3.55, -6.55))))
    top_pole[cav_layer] = 0.0
    bot_pole[cav_layer] = 0.0

    for iu in range(nu):
        inext = (iu + 1) % nu
        f_top = bm.faces.new((top_pole, grid[0][iu], grid[0][inext]))
        f_top.material_index = MAT_IDX_BONE
        f_top.smooth = True
        f_bot = bm.faces.new((bot_pole, grid[-1][inext], grid[-1][iu]))
        f_bot.material_index = MAT_IDX_BONE
        f_bot.smooth = True

    for iv in range(len(grid) - 1):
        for iu in range(nu):
            inext = (iu + 1) % nu
            f = bm.faces.new((grid[iv][iu], grid[iv + 1][iu], grid[iv + 1][inext], grid[iv][inext]))
            f.material_index = MAT_IDX_BONE
            f.smooth = True

    # 4 Carved Upper Jaw Fangs anchored solidly along snout rim (zero dangling, thick bone fangs)
    for x_f, len_f, r_f in ((-2.0, 2.3, 0.55), (-0.85, 1.65, 0.42), (0.85, 1.65, 0.42), (2.0, 2.3, 0.55)):
        pts_f = [
            to_local(Vector((x_f, -4.35, -5.25))),
            to_local(Vector((x_f * 1.04, -4.75, -5.25 - len_f * 0.55))),
            to_local(Vector((x_f * 0.98, -4.45, -5.25 - len_f))),
        ]
        _add_lofted_tube(bm, pts_f, [(r_f, r_f * 0.85), (r_f * 0.65, r_f * 0.6), (r_f * 0.14, r_f * 0.14)], n_seg=8, mat_idx=MAT_IDX_BONE)

    # Criss-cross weathered leather lashing straps + tarnished bronze rings securing skull cheeks to brow-band
    for side in (-1.0, 1.0):
        lash_pts = [
            to_local(Vector((side * 5.8, -1.8, -1.0))),
            to_local(Vector((side * 6.5, 0.6, -2.0))),
            Vector((side * 7.8, -(r_brow - 1.5), 3.4)),
            Vector((side * 9.5, -(r_brow - 5.2), 3.0)),
        ]
        _add_lofted_tube(bm, lash_pts, [(0.42, 0.72), (0.42, 0.75), (0.40, 0.70), (0.36, 0.62)], n_seg=8, mat_idx=MAT_IDX_LEATHER)
        ring_c = to_local(Vector((side * 5.9, -1.2, -1.2)))
        _add_bronze_ring(bm, ring_c, Vector((side * 0.35, -0.85, 0.35)), major_r=1.18, minor_r=0.32, mat_idx=MAT_IDX_BRONZE)

    # Horn base anchor points directly on sculpted bony horn pedicles
    left_ped = to_local(Vector((4.15, -0.45, 4.45)))
    right_ped = to_local(Vector((-4.15, -0.45, 4.45)))
    return left_ped, right_ped


# ---------------------------------------------------------------------------
# 3. Sweeping Asymmetrical Notched Antler-Horn Crown (15m Hero Silhouette!)
# ---------------------------------------------------------------------------
def _eval_catmull_rom(ctrl: list[Vector], n_samples: int) -> list[Vector]:
    pts = [ctrl[0]] + ctrl + [ctrl[-1]]
    out: list[Vector] = []
    n_seg = len(ctrl) - 1
    for i in range(n_samples):
        u = (i / max(1, n_samples - 1)) * n_seg
        seg = min(n_seg - 1, int(u))
        t = u - seg
        p0, p1, p2, p3 = pts[seg], pts[seg + 1], pts[seg + 2], pts[seg + 3]
        t2, t3 = t * t, t * t * t
        pos = 0.5 * (
            (2.0 * p1)
            + (-p0 + p2) * t
            + (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2
            + (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3
        )
        out.append(pos)
    return out


def _build_antler_horn_crown(bm: bmesh.types.BMesh, left_base: Vector, right_base: Vector) -> None:
    # LEFT PRIMARY HORN (taller ceremonial sweep + 2 forked antler tines + battle notch)
    left_ctrl = [
        left_base + Vector((-0.6, 0.5, -0.6)),
        left_base + Vector((4.8, -1.2, 4.4)),
        left_base + Vector((10.6, 0.2, 10.2)),
        left_base + Vector((14.6, 3.2, 16.4)),
        left_base + Vector((15.0, 5.8, 22.6)),
        left_base + Vector((12.0, 5.4, 27.2)),
    ]
    left_pts = _eval_catmull_rom(left_ctrl, 20)
    left_rad = [
        (2.45 * (1.0 - 0.88 * (k / 19.0) ** 0.85), 2.15 * (1.0 - 0.88 * (k / 19.0) ** 0.85))
        for k in range(20)
    ]
    _add_lofted_tube(
        bm,
        left_pts,
        left_rad,
        n_seg=12,
        mat_idx=MAT_IDX_HORN,
        ring_amp=0.11,
        ring_freq=9.5,
        flute_amp=0.06,
        flute_n=5,
        notch_specs=[(0.56, 0.07, 0.3, 0.34), (0.76, 0.06, -0.5, 0.28)],
        twist_rad=0.55,
    )

    # Left Forward Brow Tine (sweeps boldly forward-upward for 3/4 & side profile drama!)
    l_tine1_anchor = left_pts[5]
    l_tine1_ctrl = [
        l_tine1_anchor,
        l_tine1_anchor + Vector((1.6, -3.4, 2.4)),
        l_tine1_anchor + Vector((2.6, -6.2, 6.2)),
        l_tine1_anchor + Vector((1.8, -7.0, 9.8)),
    ]
    l_t1_pts = _eval_catmull_rom(l_tine1_ctrl, 10)
    l_t1_rad = [(1.35 * (1.0 - 0.86 * (k / 9.0)), 1.20 * (1.0 - 0.86 * (k / 9.0))) for k in range(10)]
    _add_lofted_tube(bm, l_t1_pts, l_t1_rad, n_seg=8, mat_idx=MAT_IDX_HORN, ring_amp=0.08, ring_freq=5.0)

    # Left Upper Outer Crown Fork
    l_tine2_anchor = left_pts[11]
    l_tine2_ctrl = [
        l_tine2_anchor,
        l_tine2_anchor + Vector((3.2, 1.2, 2.8)),
        l_tine2_anchor + Vector((6.0, 3.0, 6.6)),
        l_tine2_anchor + Vector((7.2, 4.4, 10.4)),
    ]
    l_t2_pts = _eval_catmull_rom(l_tine2_ctrl, 10)
    l_t2_rad = [(1.18 * (1.0 - 0.85 * (k / 9.0)), 1.05 * (1.0 - 0.85 * (k / 9.0))) for k in range(10)]
    _add_lofted_tube(bm, l_t2_pts, l_t2_rad, n_seg=8, mat_idx=MAT_IDX_HORN, ring_amp=0.07, ring_freq=4.5)

    # RIGHT PRIMARY HORN (asymmetrical wider tribal flare + blunted battle-broken outer fork + bronze collar wrap!)
    right_ctrl = [
        right_base + Vector((0.6, 0.5, -0.6)),
        right_base + Vector((-5.2, -1.0, 3.9)),
        right_base + Vector((-11.2, 0.6, 9.2)),
        right_base + Vector((-15.4, 3.6, 15.0)),
        right_base + Vector((-15.8, 6.4, 21.0)),
        right_base + Vector((-13.0, 6.2, 25.2)),
    ]
    right_pts = _eval_catmull_rom(right_ctrl, 20)
    right_rad = [
        (2.45 * (1.0 - 0.86 * (k / 19.0) ** 0.85), 2.15 * (1.0 - 0.86 * (k / 19.0) ** 0.85))
        for k in range(20)
    ]
    _add_lofted_tube(
        bm,
        right_pts,
        right_rad,
        n_seg=12,
        mat_idx=MAT_IDX_HORN,
        ring_amp=0.11,
        ring_freq=9.5,
        flute_amp=0.06,
        flute_n=5,
        notch_specs=[(0.42, 0.07, -0.4, 0.32), (0.68, 0.08, 0.6, 0.36)],
        twist_rad=-0.50,
    )

    # Right Forward Brow Tine
    r_tine1_anchor = right_pts[5]
    r_tine1_ctrl = [
        r_tine1_anchor,
        r_tine1_anchor + Vector((-1.8, -3.2, 2.2)),
        r_tine1_anchor + Vector((-3.2, -5.8, 5.6)),
        r_tine1_anchor + Vector((-2.4, -6.6, 8.8)),
    ]
    r_t1_pts = _eval_catmull_rom(r_tine1_ctrl, 10)
    r_t1_rad = [(1.32 * (1.0 - 0.85 * (k / 9.0)), 1.18 * (1.0 - 0.85 * (k / 9.0))) for k in range(10)]
    _add_lofted_tube(bm, r_t1_pts, r_t1_rad, n_seg=8, mat_idx=MAT_IDX_HORN, ring_amp=0.08, ring_freq=4.5)

    # Right Upper Outer Fork (blunted/broken battle tip -> authentic asymmetric silhouette!)
    r_tine2_anchor = right_pts[11]
    r_tine2_ctrl = [
        r_tine2_anchor,
        r_tine2_anchor + Vector((-3.4, 1.4, 2.2)),
        r_tine2_anchor + Vector((-5.8, 3.0, 4.8)),
        r_tine2_anchor + Vector((-6.8, 3.8, 6.6)),
    ]
    r_t2_pts = _eval_catmull_rom(r_tine2_ctrl, 9)
    r_t2_rad = [(1.22 * (1.0 - 0.45 * (k / 8.0)), 1.08 * (1.0 - 0.45 * (k / 8.0))) for k in range(9)]
    _add_lofted_tube(bm, r_t2_pts, r_t2_rad, n_seg=8, mat_idx=MAT_IDX_HORN, ring_amp=0.08, ring_freq=3.5)

    # Leather wraps & Tarnished Bronze Collar Rings binding horn roots and mid-beam trophies
    for pts, idx_ring, r_maj in (
        (left_pts, 1, 2.55),
        (left_pts, 2, 2.40),
        (right_pts, 1, 2.55),
        (right_pts, 2, 2.40),
        (right_pts, 9, 1.76),
        (left_pts, 9, 1.70),
    ):
        axis = (pts[idx_ring + 1] - pts[idx_ring - 1]).normalized()
        _add_bronze_ring(bm, pts[idx_ring], axis, major_r=r_maj, minor_r=0.38, n_major=14, n_minor=6, mat_idx=MAT_IDX_BRONZE)

    # Tight leather grip-wrap on Right Horn mid-beam (echoes Shaman Staff's leather bindings!)
    wrap_pts = right_pts[7:10]
    wrap_rad = [(right_rad[k][0] + 0.34, right_rad[k][1] + 0.34) for k in range(7, 10)]
    _add_lofted_tube(bm, wrap_pts, wrap_rad, n_seg=10, mat_idx=MAT_IDX_LEATHER, ring_amp=0.10, ring_freq=3.5)


# ---------------------------------------------------------------------------
# 4. Solid Bolted Fetish Charms, Temple Fangs & Rear Spine Crest (Zero Dangling!)
# ---------------------------------------------------------------------------
def _build_bolted_fetish_charms(bm: bmesh.types.BMesh, skull: SkullContour) -> None:
    # A. Paired Curved Temple Fang/Tusk Trophies bolted flush onto left & right brow-band temples
    for side in (-1.0, 1.0):
        for idx_f, (theta_deg, z_off, length, flare_z) in enumerate((
            (58.0, 3.2, 6.8, 3.4),
            (84.0, 3.6, 5.6, 4.2),
        )):
            theta = math.radians(theta_deg * side)
            r_band = skull.surface_radius(theta, z_off) + 0.95
            base = Vector((math.sin(theta) * r_band, -math.cos(theta) * r_band, z_off))
            out_dir = Vector((math.sin(theta), -math.cos(theta), 0.0)).normalized()
            fwd_dir = Vector((side * 0.35, -0.92, 0.15)).normalized()

            # Bolted leather collar + bronze clasp securing fang to brow-band (rigid, flush!)
            _add_bronze_ring(bm, base + out_dir * 0.35, (out_dir * 0.45 + fwd_dir * 0.55 + Vector((0, 0, 0.45))).normalized(),
                             major_r=0.95, minor_r=0.28, mat_idx=MAT_IDX_BRONZE)

            # Curved bone tusk curving outward-forward-UPWARD (stays high above ears & eyes!)
            ctrl = [
                base - out_dir * 0.35,
                base + out_dir * 1.45 + fwd_dir * (length * 0.25) + Vector((0, 0, flare_z * 0.25)),
                base + out_dir * 2.35 + fwd_dir * (length * 0.65) + Vector((0, 0, flare_z * 0.72)),
                base + out_dir * 1.85 + fwd_dir * length + Vector((0, 0, flare_z * 1.15)),
            ]
            f_pts = _eval_catmull_rom(ctrl, 10)
            r0 = 0.82 - idx_f * 0.10
            f_rad = [(r0 * (1.0 - 0.85 * (k / 9.0)), r0 * 0.84 * (1.0 - 0.85 * (k / 9.0))) for k in range(10)]
            _add_lofted_tube(bm, f_pts, f_rad, n_seg=10, mat_idx=MAT_IDX_BONE, ring_amp=0.05, ring_freq=3.0)

    # B. Compact Jagged Bone Crest Spines bolted along sagittal crown strap (awesome side & back silhouette!)
    for y_pos, h_spine, tilt_y in ((-3.5, 5.6, 0.35), (1.8, 6.4, 0.52), (6.6, 5.2, 0.68)):
        z_base = skull.crown_z(0.0, y_pos) + 0.55
        base = Vector((0.0, y_pos, z_base))
        ctrl = [
            base - Vector((0.0, 0.0, 0.35)),
            base + Vector((0.0, tilt_y * 1.5, h_spine * 0.45)),
            base + Vector((0.0, tilt_y * 3.4, h_spine)),
        ]
        s_pts = _eval_catmull_rom(ctrl, 8)
        s_rad = [(0.92 * (1.0 - 0.82 * (k / 7.0)), 1.35 * (1.0 - 0.82 * (k / 7.0))) for k in range(8)]
        _add_lofted_tube(bm, s_pts, s_rad, n_seg=10, mat_idx=MAT_IDX_BONE, ring_amp=0.06, ring_freq=3.0)
        _add_bronze_ring(bm, base + Vector((0.0, 0.2, 0.45)), Vector((0.0, tilt_y, 1.0)), major_r=1.18, minor_r=0.28, mat_idx=MAT_IDX_BRONZE)

    # C. Compact Forward Brow Horn-Spurs flanking the central skull bridge (locks in silhouette from all angles)
    for side in (-1.0, 1.0):
        base = Vector((side * 5.8, -11.4, 5.2))
        ctrl = [
            base,
            base + Vector((side * 2.4, -2.4, 2.0)),
            base + Vector((side * 4.0, -4.0, 5.4)),
        ]
        sp_pts = _eval_catmull_rom(ctrl, 9)
        sp_rad = [(1.05 * (1.0 - 0.84 * (k / 8.0)), 0.92 * (1.0 - 0.84 * (k / 8.0))) for k in range(9)]
        _add_lofted_tube(bm, sp_pts, sp_rad, n_seg=10, mat_idx=MAT_IDX_HORN, ring_amp=0.08, ring_freq=4.0)


# ---------------------------------------------------------------------------
# Notch B Procedural Cycles Materials (strictly calibrated PBR bands!)
# ---------------------------------------------------------------------------
def _srgb_to_linear(hex_str: str) -> tuple[float, float, float, float]:
    h = hex_str.lstrip("#")
    vals = [int(h[i : i + 2], 16) / 255.0 for i in (0, 2, 4)]
    lin = [((c + 0.055) / 1.055) ** 2.4 if c > 0.04045 else c / 12.92 for c in vals]
    return (lin[0], lin[1], lin[2], 1.0)


def _make_notch_b_materials() -> list[bpy.types.Material]:
    """Build 5 Notch B procedural Cycles materials for baking into one unified 2K PBR texture set.
    Strict PBR bands:
      - Leather: sRGB #29211B..#45372B, Rough 0.48..0.78, Metal 0.0
      - Bone:    sRGB #5A5247..#6E6659, Rough 0.55..0.82, Metal 0.0
      - Horn:    dark weathered root #3B332B -> bleached bone tip #6B6254, Rough 0.54..0.80, Metal 0.0
      - Bronze:  tarnished bronze #5C4932..#7B6240, Rough 0.30..0.58, Metal 0.88
      - Cavity:  deep charred soot #1F1A16 inside skull eye/nose cavities, Rough 0.85, Metal 0.0
    """
    mats: list[bpy.types.Material] = []

    def new_mat(name: str):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        nt = m.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
        nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])
        texcoord = nt.nodes.new("ShaderNodeTexCoord")
        return m, nt, bsdf, texcoord

    # 0: Worn Dark Leather (#29211B .. #45372B, Rough 0.52..0.76, Metal 0.0)
    m_l, nt, bsdf, tc = new_mat("Mat_ShamanLeather")
    n1 = nt.nodes.new("ShaderNodeTexNoise")
    n1.inputs["Scale"].default_value = 0.35
    n1.inputs["Detail"].default_value = 4.5
    n1.inputs["Roughness"].default_value = 0.58
    nt.links.new(tc.outputs["Object"], n1.inputs["Vector"])

    n_grain = nt.nodes.new("ShaderNodeTexVoronoi")
    n_grain.inputs["Scale"].default_value = 2.6
    nt.links.new(tc.outputs["Object"], n_grain.inputs["Vector"])

    mix_col = nt.nodes.new("ShaderNodeMix")
    mix_col.data_type = "RGBA"
    mix_col.inputs[6].default_value = _srgb_to_linear("#2B221B")
    mix_col.inputs[7].default_value = _srgb_to_linear("#44362A")
    nt.links.new(n1.outputs["Fac"], mix_col.inputs[0])
    nt.links.new(mix_col.outputs[2], bsdf.inputs["Base Color"])

    mr_l = nt.nodes.new("ShaderNodeMapRange")
    mr_l.inputs["From Min"].default_value = 0.2
    mr_l.inputs["From Max"].default_value = 0.8
    mr_l.inputs["To Min"].default_value = 0.52
    mr_l.inputs["To Max"].default_value = 0.76
    nt.links.new(n1.outputs["Fac"], mr_l.inputs["Value"])
    nt.links.new(mr_l.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.0

    # Tactile leather pebble + crease bump (calibrated in cm so normal_xy_std hits 20..36 <= 42)
    b_mix = nt.nodes.new("ShaderNodeMath")
    b_mix.operation = "MULTIPLY_ADD"
    b_mix.inputs[1].default_value = 0.45
    nt.links.new(n_grain.outputs["Distance"], b_mix.inputs[0])
    nt.links.new(n1.outputs["Fac"], b_mix.inputs[2])
    bump_l = nt.nodes.new("ShaderNodeBump")
    bump_l.inputs["Strength"].default_value = 0.65
    bump_l.inputs["Distance"].default_value = 0.42
    nt.links.new(b_mix.outputs["Value"], bump_l.inputs["Height"])
    nt.links.new(bump_l.outputs["Normal"], bsdf.inputs["Normal"])
    mats.append(m_l)

    # 1: Weathered Ritual Bone (#5A5247 .. #6E6659, Rough 0.58..0.80, Metal 0.0)
    m_b, nt, bsdf, tc = new_mat("Mat_ShamanBone")
    n_b1 = nt.nodes.new("ShaderNodeTexNoise")
    n_b1.inputs["Scale"].default_value = 0.22
    n_b1.inputs["Detail"].default_value = 3.5
    n_b1.inputs["Roughness"].default_value = 0.50
    nt.links.new(tc.outputs["Object"], n_b1.inputs["Vector"])

    # Subtle directional bone grain (stretched along Z)
    mp_b = nt.nodes.new("ShaderNodeMapping")
    mp_b.inputs["Scale"].default_value = (1.0, 1.0, 0.28)
    nt.links.new(tc.outputs["Object"], mp_b.inputs["Vector"])
    n_b2 = nt.nodes.new("ShaderNodeTexNoise")
    n_b2.inputs["Scale"].default_value = 0.75
    n_b2.inputs["Detail"].default_value = 3.5
    nt.links.new(mp_b.outputs["Vector"], n_b2.inputs["Vector"])

    mix_b = nt.nodes.new("ShaderNodeMix")
    mix_b.data_type = "RGBA"
    mix_b.inputs[6].default_value = _srgb_to_linear("#5B5348")
    mix_b.inputs[7].default_value = _srgb_to_linear("#726A5C")
    nt.links.new(n_b1.outputs["Fac"], mix_b.inputs[0])

    # Smooth vertex-attribute CavityMask darkens recessed eye sockets, nasal cavity & brow suture organically!
    attr_cav = nt.nodes.new("ShaderNodeAttribute")
    attr_cav.attribute_name = "cavity_mask"
    mix_cav = nt.nodes.new("ShaderNodeMix")
    mix_cav.data_type = "RGBA"
    mix_cav.inputs[7].default_value = _srgb_to_linear("#1E1915")
    nt.links.new(attr_cav.outputs["Fac"], mix_cav.inputs[0])
    nt.links.new(mix_b.outputs[2], mix_cav.inputs[6])
    nt.links.new(mix_cav.outputs[2], bsdf.inputs["Base Color"])

    mr_b = nt.nodes.new("ShaderNodeMapRange")
    mr_b.inputs["From Min"].default_value = 0.2
    mr_b.inputs["From Max"].default_value = 0.8
    mr_b.inputs["To Min"].default_value = 0.58
    mr_b.inputs["To Max"].default_value = 0.80
    nt.links.new(n_b1.outputs["Fac"], mr_b.inputs["Value"])
    mix_r_cav = nt.nodes.new("ShaderNodeMix")
    mix_r_cav.data_type = "FLOAT"
    mix_r_cav.inputs[3].default_value = 0.86
    nt.links.new(attr_cav.outputs["Fac"], mix_r_cav.inputs[0])
    nt.links.new(mr_b.outputs["Result"], mix_r_cav.inputs[2])
    nt.links.new(mix_r_cav.outputs[0], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.0

    bump_b = nt.nodes.new("ShaderNodeBump")
    bump_b.inputs["Strength"].default_value = 0.58
    bump_b.inputs["Distance"].default_value = 0.38
    nt.links.new(n_b2.outputs["Fac"], bump_b.inputs["Height"])
    nt.links.new(bump_b.outputs["Normal"], bsdf.inputs["Normal"])
    mats.append(m_b)

    # 2: Weathered Antler-Horn (root-to-tip tonal gradient: warm weathered umber #4C443A -> aged bone tip #6F6759)
    m_h, nt, bsdf, tc = new_mat("Mat_ShamanHorn")
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    nt.links.new(tc.outputs["Object"], sep.inputs["Vector"])
    mr_z = nt.nodes.new("ShaderNodeMapRange")
    mr_z.inputs["From Min"].default_value = 10.0
    mr_z.inputs["From Max"].default_value = 34.0
    mr_z.inputs["To Min"].default_value = 0.0
    mr_z.inputs["To Max"].default_value = 1.0
    nt.links.new(sep.outputs["Z"], mr_z.inputs["Value"])

    n_h = nt.nodes.new("ShaderNodeTexNoise")
    n_h.inputs["Scale"].default_value = 0.30
    n_h.inputs["Detail"].default_value = 4.0
    nt.links.new(tc.outputs["Object"], n_h.inputs["Vector"])

    # Combine height gradient + organic mottle
    add_h = nt.nodes.new("ShaderNodeMath")
    add_h.operation = "MULTIPLY_ADD"
    add_h.inputs[1].default_value = 0.65
    nt.links.new(mr_z.outputs["Result"], add_h.inputs[0])
    mul_n = nt.nodes.new("ShaderNodeMath")
    mul_n.operation = "MULTIPLY"
    mul_n.inputs[1].default_value = 0.35
    nt.links.new(n_h.outputs["Fac"], mul_n.inputs[0])
    nt.links.new(mul_n.outputs["Value"], add_h.inputs[2])

    mix_h = nt.nodes.new("ShaderNodeMix")
    mix_h.data_type = "RGBA"
    mix_h.inputs[6].default_value = _srgb_to_linear("#4E463C")
    mix_h.inputs[7].default_value = _srgb_to_linear("#70685A")
    nt.links.new(add_h.outputs["Value"], mix_h.inputs[0])
    nt.links.new(mix_h.outputs[2], bsdf.inputs["Base Color"])

    mr_hr = nt.nodes.new("ShaderNodeMapRange")
    mr_hr.inputs["From Min"].default_value = 0.0
    mr_hr.inputs["From Max"].default_value = 1.0
    mr_hr.inputs["To Min"].default_value = 0.78
    mr_hr.inputs["To Max"].default_value = 0.56
    nt.links.new(mr_z.outputs["Result"], mr_hr.inputs["Value"])
    nt.links.new(mr_hr.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.0

    # Longitudinal horn ridges + growth striations bump (clean chiseled Notch B feel)
    mp_h = nt.nodes.new("ShaderNodeMapping")
    mp_h.inputs["Scale"].default_value = (1.1, 1.1, 0.30)
    nt.links.new(tc.outputs["Object"], mp_h.inputs["Vector"])
    n_h2 = nt.nodes.new("ShaderNodeTexNoise")
    n_h2.inputs["Scale"].default_value = 0.70
    n_h2.inputs["Detail"].default_value = 4.0
    nt.links.new(mp_h.outputs["Vector"], n_h2.inputs["Vector"])
    bump_h = nt.nodes.new("ShaderNodeBump")
    bump_h.inputs["Strength"].default_value = 0.72
    bump_h.inputs["Distance"].default_value = 0.48
    nt.links.new(n_h2.outputs["Fac"], bump_h.inputs["Height"])
    nt.links.new(bump_h.outputs["Normal"], bsdf.inputs["Normal"])
    mats.append(m_h)

    # 3: Tarnished Bronze / Iron Wire Rings & Rivets (Rough 0.34..0.54, Metal 0.88)
    m_z, nt, bsdf, tc = new_mat("Mat_ShamanBronze")
    n_z = nt.nodes.new("ShaderNodeTexNoise")
    n_z.inputs["Scale"].default_value = 0.85
    n_z.inputs["Detail"].default_value = 4.0
    nt.links.new(tc.outputs["Object"], n_z.inputs["Vector"])

    mix_z = nt.nodes.new("ShaderNodeMix")
    mix_z.data_type = "RGBA"
    mix_z.inputs[6].default_value = _srgb_to_linear("#5E4B33")
    mix_z.inputs[7].default_value = _srgb_to_linear("#846A46")
    nt.links.new(n_z.outputs["Fac"], mix_z.inputs[0])
    nt.links.new(mix_z.outputs[2], bsdf.inputs["Base Color"])

    mr_zr = nt.nodes.new("ShaderNodeMapRange")
    mr_zr.inputs["From Min"].default_value = 0.2
    mr_zr.inputs["From Max"].default_value = 0.8
    mr_zr.inputs["To Min"].default_value = 0.34
    mr_zr.inputs["To Max"].default_value = 0.54
    nt.links.new(n_z.outputs["Fac"], mr_zr.inputs["Value"])
    nt.links.new(mr_zr.outputs["Result"], bsdf.inputs["Roughness"])
    bsdf.inputs["Metallic"].default_value = 0.88

    bump_z = nt.nodes.new("ShaderNodeBump")
    bump_z.inputs["Strength"].default_value = 0.45
    bump_z.inputs["Distance"].default_value = 0.28
    nt.links.new(n_z.outputs["Fac"], bump_z.inputs["Height"])
    nt.links.new(bump_z.outputs["Normal"], bsdf.inputs["Normal"])
    mats.append(m_z)

    # 4: Deep Soot Skull Cavity (Eye sockets & nasal cavity — rich dark contrast at 15m!)
    m_c, nt, bsdf, _tc = new_mat("Mat_ShamanCavity")
    bsdf.inputs["Base Color"].default_value = _srgb_to_linear("#231E1A")
    bsdf.inputs["Roughness"].default_value = 0.84
    bsdf.inputs["Metallic"].default_value = 0.0
    mats.append(m_c)

    return mats


# ---------------------------------------------------------------------------
# Cycles 2K PBR Baking (DirectX -Y Normal, ARM, Albedo) + Mechanical Gate
# ---------------------------------------------------------------------------
def _configure_cycles(samples: int = 32) -> None:
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = samples
    scene.cycles.use_adaptive_sampling = False
    scene.cycles.use_denoising = False
    scene.cycles.max_bounces = 4
    # Enable GPU if available, fall back cleanly to CPU
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        for dev_type in ("OPTIX", "CUDA", "HIP"):
            try:
                prefs.compute_device_type = dev_type
                prefs.get_devices()
                gpus = [d for d in prefs.devices if d.type != "CPU"]
                if gpus:
                    for d in prefs.devices:
                        d.use = d.type != "CPU"
                    scene.cycles.device = "GPU"
                    return
            except Exception:
                continue
    except Exception:
        pass
    scene.cycles.device = "CPU"


def _img_to_np(img: bpy.types.Image) -> np.ndarray:
    w, h = int(img.size[0]), int(img.size[1])
    arr = np.empty(w * h * 4, dtype=np.float32)
    img.pixels.foreach_get(arr)
    return arr.reshape((h, w, 4))


def _save_np_png(arr: np.ndarray, out_path: Path, is_srgb: bool) -> None:
    out_path.parent.mkdir(parents=True, exist_ok=True)
    h, w, _ = arr.shape
    img = bpy.data.images.new(out_path.name, width=w, height=h, alpha=False, float_buffer=False)
    img.colorspace_settings.name = "sRGB" if is_srgb else "Non-Color"
    rgba = np.ones((h, w, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(arr[:, :, :3], 0.0, 1.0)
    img.pixels.foreach_set(rgba.ravel())
    img.filepath_raw = str(out_path)
    img.file_format = "PNG"
    img.save()
    bpy.data.images.remove(img)


def _bake_pass_self(
    obj: bpy.types.Object,
    bake_type: str,
    res: int,
    is_srgb: bool,
    margin: int = 16,
    use_selected_to_active: bool = False,
    src_obj: bpy.types.Object | None = None,
    cage_extrusion: float = 0.6,
) -> np.ndarray:
    img = bpy.data.images.new(f"Bake_{bake_type}", width=res, height=res, alpha=False, float_buffer=True)
    img.colorspace_settings.name = "sRGB" if is_srgb else "Non-Color"

    # Attach temporary bake target image node to every material on `obj`
    temp_nodes = []
    for mat in obj.data.materials:
        if mat and mat.use_nodes:
            nt = mat.node_tree
            node = nt.nodes.new("ShaderNodeTexImage")
            node.image = img
            for n in nt.nodes:
                n.select = False
            node.select = True
            nt.nodes.active = node
            temp_nodes.append((nt, node))

    bpy.ops.object.select_all(action="DESELECT")
    if use_selected_to_active and src_obj is not None:
        src_obj.select_set(True)
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj

    scene = bpy.context.scene
    scene.render.bake.use_selected_to_active = use_selected_to_active
    scene.render.bake.cage_extrusion = cage_extrusion
    scene.render.bake.max_ray_distance = cage_extrusion * 3.0
    scene.render.bake.margin = margin
    scene.render.bake.margin_type = "EXTEND"
    scene.render.bake.use_clear = True

    if bake_type == "DIFFUSE":
        scene.render.bake.use_pass_direct = False
        scene.render.bake.use_pass_indirect = False
        scene.render.bake.use_pass_color = True
        bpy.ops.object.bake(type="DIFFUSE")
    elif bake_type == "NORMAL":
        scene.render.bake.normal_space = "TANGENT"
        scene.render.bake.normal_r = "POS_X"
        scene.render.bake.normal_g = "NEG_Y"  # DirectX -Y for UE 5.9 TC_Normalmap!
        scene.render.bake.normal_b = "POS_Z"
        bpy.ops.object.bake(type="NORMAL")
    elif bake_type == "ROUGHNESS":
        bpy.ops.object.bake(type="ROUGHNESS")
    elif bake_type == "AO":
        bpy.ops.object.bake(type="AO")
    elif bake_type == "EMIT":
        bpy.ops.object.bake(type="EMIT")

    arr = _img_to_np(img)
    for nt, node in temp_nodes:
        nt.nodes.remove(node)
    bpy.data.images.remove(img)
    return arr


def _bake_metallic_mask(low_obj: bpy.types.Object, res: int) -> np.ndarray:
    """Bake exact binary/scalar metallic mask (0.0 on bone/horn/leather/cavity, 0.88 on bronze only).
    Swaps material slots IN-PLACE without calling .clear() so polygon material_index is 100% preserved!"""
    saved_mats = list(low_obj.data.materials)
    emit_mats = []
    for idx, _m in enumerate(saved_mats):
        em = bpy.data.materials.new(f"EmitMetal_{idx}")
        em.use_nodes = True
        nt = em.node_tree
        nt.nodes.clear()
        out = nt.nodes.new("ShaderNodeOutputMaterial")
        emit = nt.nodes.new("ShaderNodeEmission")
        val = 0.88 if idx == MAT_IDX_BRONZE else 0.0
        emit.inputs["Color"].default_value = (val, val, val, 1.0)
        emit.inputs["Strength"].default_value = 1.0
        nt.links.new(emit.outputs["Emission"], out.inputs["Surface"])
        emit_mats.append(em)

    for i, em in enumerate(emit_mats):
        low_obj.data.materials[i] = em
    arr = _bake_pass_self(low_obj, "EMIT", res, is_srgb=False, margin=12)

    for i, m in enumerate(saved_mats):
        low_obj.data.materials[i] = m
    for em in emit_mats:
        bpy.data.materials.remove(em)
    return arr


def _bake_uv_coverage_mask(low_obj: bpy.types.Object, res: int) -> np.ndarray:
    """Bake white UV island mask on black background so PBR QA stats evaluate strictly on valid texels.
    Swaps material slots IN-PLACE so polygon material_index is preserved!"""
    saved_mats = list(low_obj.data.materials)
    em = bpy.data.materials.new("EmitCov")
    em.use_nodes = True
    nt = em.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    emit = nt.nodes.new("ShaderNodeEmission")
    emit.inputs["Color"].default_value = (1.0, 1.0, 1.0, 1.0)
    nt.links.new(emit.outputs["Emission"], out.inputs["Surface"])

    for i in range(len(saved_mats)):
        low_obj.data.materials[i] = em
    arr = _bake_pass_self(low_obj, "EMIT", res, is_srgb=False, margin=0)

    for i, m in enumerate(saved_mats):
        low_obj.data.materials[i] = m
    bpy.data.materials.remove(em)
    return arr[:, :, 0] > 0.5


def _save_pbr_maps_sheet(d_srgb: np.ndarray, n_dx: np.ndarray, arm: np.ndarray, out_path: Path) -> None:
    """Save 2x2 visual inspection sheet: [Albedo | DX Normal / Roughness | AO] at 1024x1024."""
    h, w, _ = d_srgb.shape
    step = max(1, h // 512)
    ds = d_srgb[::step, ::step, :3]
    ns = n_dx[::step, ::step, :3]
    rs = np.repeat(arm[::step, ::step, 1:2], 3, axis=2)
    ao = np.repeat(arm[::step, ::step, 0:1], 3, axis=2)
    hh, ww, _ = ds.shape
    grid = np.zeros((hh * 2, ww * 2, 4), dtype=np.float32)
    # Blender image arrays have row 0 at bottom!
    grid[hh:, :ww, :3] = ds
    grid[hh:, ww:, :3] = ns
    grid[:hh, :ww, :3] = rs
    grid[:hh, ww:, :3] = ao
    grid[:, :, 3] = 1.0
    _save_np_png(grid, out_path, is_srgb=True)


# ---------------------------------------------------------------------------
# Convex UCX Collision Hull
# ---------------------------------------------------------------------------
def _build_convex_ucx(src_obj: bpy.types.Object, name: str) -> bpy.types.Object:
    bm = bmesh.new()
    for v in src_obj.data.vertices:
        bm.verts.new(v.co)
    bm.verts.ensure_lookup_table()
    bmesh.ops.convex_hull(bm, input=list(bm.verts))
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    ucx = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(ucx)
    return ucx


# ---------------------------------------------------------------------------
# Skull Clearance & Fit Audit (Mechanical Gate!)
# ---------------------------------------------------------------------------
def _audit_skull_fit(headdress_obj: bpy.types.Object, skull: SkullContour) -> dict:
    if skull.bvh is None:
        return {"rig_loaded": False}
    # Sample inner brow-band vertices (near Z in [-1.5, 5.2], radius < 13.5 cm)
    min_signed_cm = 999.0
    pen_count = 0
    checked = 0
    for v in headdress_obj.data.vertices:
        p = v.co
        if -2.0 <= p.z <= 9.5 and math.hypot(p.x, p.y) < 14.0:
            loc, nrm, _idx, dist = skull.bvh.find_nearest(p)
            if loc is not None:
                # Positive = outside skull, negative = inside skull
                signed = (p - loc).dot(nrm)
                if signed < min_signed_cm:
                    min_signed_cm = float(signed)
                if signed < -0.25:
                    pen_count += 1
                checked += 1

    # Check ear clearance against headdress BVH
    bm_h = bmesh.new()
    bm_h.from_mesh(headdress_obj.data)
    bmesh.ops.triangulate(bm_h, faces=bm_h.faces[:])
    hd_bvh = BVHTree.FromBMesh(bm_h)
    bm_h.free()
    min_ear_dist = 999.0
    for ep in skull.ear_pts_local:
        loc, _n, _i, dist = hd_bvh.find_nearest(ep)
        if loc is not None and dist < min_ear_dist:
            min_ear_dist = float(dist)

    return {
        "rig_loaded": True,
        "checked_inner_verts": checked,
        "min_signed_clearance_cm": round(min_signed_cm, 3),
        "deep_clip_verts_lt_neg2_5mm": pen_count,
        "min_ear_clearance_cm": round(min_ear_dist, 3),
    }


# ---------------------------------------------------------------------------
# Blender Gate 1 Turnaround Renderer (Front, 3/4, Side, Back on Goblin Head!)
# ---------------------------------------------------------------------------
def _render_gate1_turnaround(
    headdress_obj: bpy.types.Object,
    goblin_obj: bpy.types.Object | None,
    d_path: Path,
    n_path: Path,
    arm_path: Path,
    out_sheet_path: Path,
) -> None:
    """Render 2x2 close-up turnaround (Front, 3/4 Front-Right, Side, Back) of the baked headdress
    fitted directly on the real Goblin head in Cycles!"""
    # Replace headdress material with single baked PBR material so Gate 1 verifies the ACTUAL baked textures!
    mat = bpy.data.materials.new("MI_Ashen_GoblinShamanHeaddress")
    mat.use_nodes = True
    nt = mat.node_tree
    nt.nodes.clear()
    out = nt.nodes.new("ShaderNodeOutputMaterial")
    bsdf = nt.nodes.new("ShaderNodeBsdfPrincipled")
    nt.links.new(bsdf.outputs["BSDF"], out.inputs["Surface"])

    tex_d = nt.nodes.new("ShaderNodeTexImage")
    tex_d.image = bpy.data.images.load(str(d_path))
    tex_d.image.colorspace_settings.name = "sRGB"

    tex_arm = nt.nodes.new("ShaderNodeTexImage")
    tex_arm.image = bpy.data.images.load(str(arm_path))
    tex_arm.image.colorspace_settings.name = "Non-Color"
    sep_arm = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex_arm.outputs["Color"], sep_arm.inputs["Color"])

    # Multiply Albedo by subtle AO for preview realism (mirrors M_AshenCharacter CreviceDarken)
    mix_ao = nt.nodes.new("ShaderNodeMix")
    mix_ao.data_type = "RGBA"
    mix_ao.blend_type = "MULTIPLY"
    mix_ao.inputs[0].default_value = 0.25
    nt.links.new(tex_d.outputs["Color"], mix_ao.inputs[6])
    nt.links.new(sep_arm.outputs["Red"], mix_ao.inputs[7])
    nt.links.new(mix_ao.outputs[2], bsdf.inputs["Base Color"])

    nt.links.new(sep_arm.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep_arm.outputs["Blue"], bsdf.inputs["Metallic"])

    tex_n = nt.nodes.new("ShaderNodeTexImage")
    tex_n.image = bpy.data.images.load(str(n_path))
    tex_n.image.colorspace_settings.name = "Non-Color"
    # Flip G back to OpenGL +Y for Cycles rendering since T_*_N.png is DirectX -Y for UE5!
    sep_n = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(tex_n.outputs["Color"], sep_n.inputs["Color"])
    inv_g = nt.nodes.new("ShaderNodeMath")
    inv_g.operation = "SUBTRACT"
    inv_g.inputs[0].default_value = 1.0
    nt.links.new(sep_n.outputs["Green"], inv_g.inputs[1])
    comb_n = nt.nodes.new("ShaderNodeCombineColor")
    nt.links.new(sep_n.outputs["Red"], comb_n.inputs["Red"])
    nt.links.new(inv_g.outputs["Value"], comb_n.inputs["Green"])
    nt.links.new(sep_n.outputs["Blue"], comb_n.inputs["Blue"])
    nmap = nt.nodes.new("ShaderNodeNormalMap")
    nmap.inputs["Strength"].default_value = 1.0
    nt.links.new(comb_n.outputs["Color"], nmap.inputs["Color"])
    nt.links.new(nmap.outputs["Normal"], bsdf.inputs["Normal"])

    headdress_obj.data.materials.clear()
    headdress_obj.data.materials.append(mat)
    # Position headdress directly on Goblin head in world cm
    headdress_obj.location = SKULL_ANCHOR_CM.copy()
    headdress_obj.rotation_euler = (0.0, 0.0, 0.0)

    # Ensure Goblin mesh is visible & nicely shaded if loaded
    if goblin_obj is not None:
        goblin_obj.hide_render = False
        goblin_obj.hide_viewport = False
        # Give Goblin a clean earthy dark-goblin matte material if missing textures
        if not goblin_obj.data.materials:
            gm = bpy.data.materials.new("GoblinSkinRef")
            gm.use_nodes = True
            gb = gm.node_tree.nodes.get("Principled BSDF")
            gb.inputs["Base Color"].default_value = _srgb_to_linear("#685A4B")
            gb.inputs["Roughness"].default_value = 0.72
            goblin_obj.data.materials.append(gm)

    # Studio lighting (Neutral 6500K key/fill + warm torch rim so bone/horn silhouette pops!)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 640
    scene.render.resolution_y = 640
    scene.view_settings.view_transform = "AgX" if "AgX" in [i.identifier for i in scene.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
    scene.view_settings.exposure = 0.35

    if not scene.world:
        scene.world = bpy.data.worlds.new("StudioWorld")
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes.get("Background")
    if bg:
        bg.inputs[0].default_value = (0.045, 0.048, 0.055, 1.0)
        bg.inputs[1].default_value = 1.0

    target = SKULL_ANCHOR_CM + Vector((0.0, 0.0, 12.8))

    # Remove old lights/cams
    for o in list(bpy.data.objects):
        if o.type in ("LIGHT", "CAMERA"):
            bpy.data.objects.remove(o, do_unlink=True)

    for lname, offset, energy, size, col in (
        ("Key", Vector((65.0, -95.0, 72.0)), 75000.0, 48.0, (1.0, 0.97, 0.93)),
        ("Fill", Vector((-85.0, -70.0, 32.0)), 32000.0, 65.0, (0.86, 0.92, 1.0)),
        ("RimWarm", Vector((-35.0, 92.0, 56.0)), 58000.0, 42.0, (1.0, 0.72, 0.42)),
    ):
        ld = bpy.data.lights.new(lname, type="AREA")
        ld.energy = energy
        ld.size = size
        ld.color = col
        lo = bpy.data.objects.new(lname, ld)
        scene.collection.objects.link(lo)
        lo.location = target + offset
        lo.rotation_euler = (target - lo.location).to_track_quat("-Z", "Y").to_euler()

    cam_d = bpy.data.cameras.new("Gate1Cam")
    cam_d.lens = 64.0
    cam_d.clip_start = 1.0
    cam_d.clip_end = 1000.0
    cam = bpy.data.objects.new("Gate1Cam", cam_d)
    scene.collection.objects.link(cam)
    scene.camera = cam

    dist = 118.0
    views = [
        ("front", 0.0, 6.0),
        ("three_quarter", 42.0, 10.0),
        ("side", 90.0, 5.0),
        ("back", 180.0, 10.0),
    ]
    panels: list[np.ndarray] = []
    tmp_dir = out_sheet_path.parent / "_tmp_gate1"
    tmp_dir.mkdir(parents=True, exist_ok=True)
    for vname, yaw_deg, elev_deg in views:
        yr = math.radians(yaw_deg)
        er = math.radians(elev_deg)
        # yaw=0 -> front (-Y), yaw=90 -> left (+X), yaw=180 -> back (+Y)
        cx = math.sin(yr) * math.cos(er) * dist
        cy = -math.cos(yr) * math.cos(er) * dist
        cz = math.sin(er) * dist
        cam.location = target + Vector((cx, cy, cz))
        cam.rotation_euler = (target - cam.location).to_track_quat("-Z", "Y").to_euler()
        p_path = tmp_dir / f"{vname}.png"
        scene.render.filepath = str(p_path)
        bpy.ops.render.render(write_still=True)
        im = bpy.data.images.load(str(p_path), check_existing=False)
        panels.append(_img_to_np(im))
        bpy.data.images.remove(im)

    # Assemble 2x2 contact sheet: Top=[Front | 3/4], Bottom=[Side | Back]
    ph, pw, _ = panels[0].shape
    sheet = np.zeros((ph * 2, pw * 2, 4), dtype=np.float32)
    sheet[ph:, :pw] = panels[0]
    sheet[ph:, pw:] = panels[1]
    sheet[:ph, :pw] = panels[2]
    sheet[:ph, pw:] = panels[3]
    out_sheet_path.parent.mkdir(parents=True, exist_ok=True)
    _save_np_png(sheet, out_sheet_path, is_srgb=True)

    # Clean up temporary per-angle frames
    for p in tmp_dir.glob("*.png"):
        try:
            p.unlink()
        except OSError:
            pass
    try:
        tmp_dir.rmdir()
    except OSError:
        pass


# ---------------------------------------------------------------------------
# Main Pipeline
# ---------------------------------------------------------------------------
def main() -> None:
    args = _parse_args()
    qa_dir = Path(args.qa_dir)
    qa_dir.mkdir(parents=True, exist_ok=True)
    OUT_QA_DIR.mkdir(parents=True, exist_ok=True)
    OUT_TEX_DIR.mkdir(parents=True, exist_ok=True)

    # Load optional Goblin rig/mesh for exact skull contour fitting & Gate 1 turnaround
    goblin_obj = None
    rig_path = Path(args.goblin_rig)
    if rig_path.exists() and rig_path.suffix.lower() == ".blend":
        bpy.ops.wm.open_mainfile(filepath=str(rig_path))
        meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        if meshes:
            goblin_obj = max(meshes, key=lambda o: len(o.data.vertices))
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        if rig_path.exists() and rig_path.suffix.lower() == ".fbx":
            bpy.ops.import_scene.fbx(filepath=str(rig_path))
            meshes = [o for o in bpy.data.objects if o.type == "MESH"]
            if meshes:
                goblin_obj = max(meshes, key=lambda o: len(o.data.vertices))

    enforce_ue5_scene_units_and_fps(60)
    skull = SkullContour(goblin_obj)

    # Hide Goblin temporarily during headdress Cycles baking so Goblin doesn't cast bogus AO onto inner strap faces
    if goblin_obj is not None:
        goblin_obj.hide_render = True
        goblin_obj.hide_viewport = True

    # Build sculpted ritual headdress geometry in headdress-local cm (origin = SKULL_ANCHOR_CM)
    bm = bmesh.new()
    _build_leather_brow_band_and_harness(bm, skull)
    left_ped, right_ped = _build_ritual_skull_crest(bm, skull)
    _build_antler_horn_crown(bm, left_ped, right_ped)
    _build_bolted_fetish_charms(bm, skull)

    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)

    # Create mesh and append 5 Notch B material slots BEFORE bm.to_mesh() so material_index is 100% preserved!
    me = bpy.data.meshes.new("SM_Prop_GoblinShamanHeaddress_01")
    bake_mats = _make_notch_b_materials()
    for m in bake_mats:
        me.materials.append(m)
    bm.to_mesh(me)
    bm.free()

    hd_obj = bpy.data.objects.new("SM_Prop_GoblinShamanHeaddress_01", me)
    bpy.context.scene.collection.objects.link(hd_obj)
    for p in hd_obj.data.polygons:
        p.use_smooth = True

    # Clean non-overlapping UV unwrap on clean QUADS first (continuous UV charts, zero triangle confetti!),
    # then triangulate in Edit mode preserving UVs and material_index!
    bpy.ops.object.select_all(action="DESELECT")
    hd_obj.select_set(True)
    bpy.context.view_layer.objects.active = hd_obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(74.0), island_margin=0.008, area_weight=0.0, scale_to_bounds=True)
    bpy.ops.mesh.quads_convert_to_tris()
    bpy.ops.object.mode_set(mode="OBJECT")

    # Audit skull fit BEFORE baking/export
    fit_stats = _audit_skull_fit(hd_obj, skull)

    # Bake 2K Cycles PBR textures (Albedo, DirectX -Y Normal, Roughness, Metallic, AO)
    _configure_cycles(samples=args.samples)
    res = int(args.tex_res)

    # Set Cycles AO world distance = 14 cm (rich localized crevices without blackening)
    if not bpy.context.scene.world:
        bpy.context.scene.world = bpy.data.worlds.new("BakeWorld")
    bpy.context.scene.world.light_settings.distance = 14.0

    cov_mask = _bake_uv_coverage_mask(hd_obj, res)

    # Zero Metallic temporarily during DIFFUSE bake so Cycles bakes true Base Color for bronze instead of (1-Metallic) black!
    saved_metals = []
    for m in bake_mats:
        bsdf = next((n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if bsdf:
            saved_metals.append((bsdf, float(bsdf.inputs["Metallic"].default_value)))
            bsdf.inputs["Metallic"].default_value = 0.0
    diff_lin = _bake_pass_self(hd_obj, "DIFFUSE", res, is_srgb=False, margin=16)
    for bsdf, mv in saved_metals:
        bsdf.inputs["Metallic"].default_value = mv

    norm_dx = _bake_pass_self(hd_obj, "NORMAL", res, is_srgb=False, margin=16)
    rough = _bake_pass_self(hd_obj, "ROUGHNESS", res, is_srgb=False, margin=16)
    ao = _bake_pass_self(hd_obj, "AO", res, is_srgb=False, margin=16)
    metal = _bake_metallic_mask(hd_obj, res)

    # Convert linear Cycles DIFFUSE color bake to sRGB for PNG storage
    c = np.clip(diff_lin[:, :, :3], 0.0, 1.0)
    diff_srgb = np.where(c <= 0.0031308, c * 12.92, 1.055 * (c ** (1.0 / 2.4)) - 0.055)
    diff_out = np.ones((res, res, 4), dtype=np.float32)
    diff_out[:, :, :3] = diff_srgb

    # Pack ARM: R = AO, G = Roughness, B = Metallic
    arm = np.ones((res, res, 4), dtype=np.float32)
    arm[:, :, 0] = np.clip(ao[:, :, 0], 0.0, 1.0)
    arm[:, :, 1] = np.clip(rough[:, :, 0], 0.0, 1.0)
    arm[:, :, 2] = np.clip(metal[:, :, 0], 0.0, 1.0)

    d_path = OUT_TEX_DIR / "T_GoblinShamanHeaddress_D.png"
    n_path = OUT_TEX_DIR / "T_GoblinShamanHeaddress_N.png"
    arm_path = OUT_TEX_DIR / "T_GoblinShamanHeaddress_ARM.png"
    _save_np_png(diff_out, d_path, is_srgb=True)
    _save_np_png(norm_dx, n_path, is_srgb=False)
    _save_np_png(arm, arm_path, is_srgb=False)

    # Save 2x2 PBR texture preview sheet
    pbr_sheet_path = OUT_QA_DIR / "GoblinShamanHeaddress_pbr_maps.png"
    _save_pbr_maps_sheet(diff_out, norm_dx, arm, pbr_sheet_path)

    # Mechanical PBR Health Gate (evaluated strictly on covered UV texels)
    n_xy_std = float(0.5 * (np.std(norm_dx[cov_mask, 0] * 255.0) + np.std(norm_dx[cov_mask, 1] * 255.0)))
    ao_std = float(np.std(arm[cov_mask, 0] * 255.0))
    ao_p05 = float(np.percentile(arm[cov_mask, 0] * 255.0, 5.0))
    rough_mean = float(np.mean(arm[cov_mask, 1]))
    albedo_mean = float(np.mean(diff_srgb[cov_mask]))
    metal_vals = arm[cov_mask, 2]
    metal_pct = float(np.mean(metal_vals > 0.5) * 100.0)
    stray_mid_metal_pct = float(np.mean((metal_vals > 0.05) & (metal_vals < 0.75)) * 100.0)

    # Replace 5 bake material slots with 1 clean unified UE5 material slot for game mesh export
    ue_mat = bpy.data.materials.new("MI_Ashen_GoblinShamanHeaddress")
    hd_obj.data.materials.clear()
    hd_obj.data.materials.append(ue_mat)
    for p in hd_obj.data.polygons:
        p.material_index = 0

    ucx = _build_convex_ucx(hd_obj, "UCX_SM_Prop_GoblinShamanHeaddress_01")

    # Export clean 1:1 cm UE5 StaticMesh FBX (mesh + convex UCX_)
    export_static_mesh_fbx(OUT_FBX, [hd_obj, ucx], use_tangent_space=True)

    # Remove UCX before rendering Gate 1 turnaround
    bpy.data.objects.remove(ucx, do_unlink=True)

    # Render Gate 1 close-up turnaround fitted on the Goblin head!
    gate1_sheet_path = qa_dir / "blender_gate1_sheet.png"
    _render_gate1_turnaround(hd_obj, goblin_obj, d_path, n_path, arm_path, gate1_sheet_path)
    # Also mirror a copy into ArtSource/QA/ for local traceability
    if qa_dir.resolve() != OUT_QA_DIR.resolve():
        import shutil
        shutil.copy2(gate1_sheet_path, OUT_QA_DIR / "GoblinShamanHeaddress_gate1_sheet.png")

    # Geometry & bounding box metrics
    xs = [v.co.x for v in hd_obj.data.vertices]
    ys = [v.co.y for v in hd_obj.data.vertices]
    zs = [v.co.z for v in hd_obj.data.vertices]
    tris = len(hd_obj.data.polygons)

    gate_pass = (
        tris <= 12000
        and 10.0 <= n_xy_std <= 42.0
        and ao_std >= 10.0
        and 0.35 <= rough_mean <= 0.85
        and albedo_mean >= 0.14
        and metal_pct >= 1.5
        and stray_mid_metal_pct < 1.5
        and (not fit_stats.get("rig_loaded") or fit_stats.get("deep_clip_verts_lt_neg2_5mm", 0) == 0)
    )

    qa_report = {
        "asset": "SM_Prop_GoblinShamanHeaddress_01",
        "tris": tris,
        "bbox_cm": [round(max(xs) - min(xs), 2), round(max(ys) - min(ys), 2), round(max(zs) - min(zs), 2)],
        "z_range_local_cm": [round(min(zs), 2), round(max(zs), 2)],
        "skull_anchor_blender_cm": [SKULL_ANCHOR_CM.x, SKULL_ANCHOR_CM.y, SKULL_ANCHOR_CM.z],
        "normal_xy_std": round(n_xy_std, 2),
        "ao_std": round(ao_std, 2),
        "ao_p05": round(ao_p05, 1),
        "roughness_mean": round(rough_mean, 3),
        "albedo_mean_srgb": round(albedo_mean, 3),
        "metal_area_pct": round(metal_pct, 2),
        "stray_mid_metal_pct": round(stray_mid_metal_pct, 3),
        "skull_fit": fit_stats,
        "gate_pass": gate_pass,
    }
    qa_json_path = OUT_QA_DIR / "GoblinShamanHeaddress_bake_qa.json"
    with open(qa_json_path, "w", encoding="utf-8") as f:
        json.dump(qa_report, f, indent=2)

    print(
        f"SHAMAN_HEADDRESS_BUILD_DONE gate_pass={gate_pass} tris={tris} "
        f"bbox_cm=({qa_report['bbox_cm'][0]}x{qa_report['bbox_cm'][1]}x{qa_report['bbox_cm'][2]}) "
        f"normal_xy_std={n_xy_std:.2f} ao_std={ao_std:.2f} rough_mean={rough_mean:.3f} "
        f"albedo_mean={albedo_mean:.3f} fit={fit_stats}"
    )
    if not gate_pass:
        raise RuntimeError(f"SHAMAN_HEADDRESS_GATE_FAIL: {json.dumps(qa_report)}")


if __name__ == "__main__":
    main()
