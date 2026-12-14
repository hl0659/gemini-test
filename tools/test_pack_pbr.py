#!/usr/bin/env python3
"""Deterministic unit tests for tools/pipeline/pack_pbr.py (Notch B 60/30/10 PBR pass)."""

from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

REPO_ROOT = Path(__file__).resolve().parents[1]
PIPELINE_DIR = REPO_ROOT / "tools" / "pipeline"
if str(PIPELINE_DIR) not in sys.path:
    sys.path.insert(0, str(PIPELINE_DIR))

import pack_pbr  # noqa: E402


class TestPackPbrNotchB(unittest.TestCase):
    def test_layer1_single_source_of_truth(self) -> None:
        anchors = pack_pbr.load_layer1_anchors()
        self.assertIn("woven_cloth", anchors)
        self.assertIn("creature_tissue", anchors)

        cloth_cfg = pack_pbr.resolve_preset_config("woven_cloth")
        self.assertAlmostEqual(cloth_cfg["albedo_max_luma"], 0.54, places=3)
        self.assertAlmostEqual(cloth_cfg["albedo_min_luma"], 0.22, places=3)
        self.assertAlmostEqual(cloth_cfg["roughness_min"], 0.78, places=3)
        self.assertAlmostEqual(cloth_cfg["roughness_max"], 0.96, places=3)
        self.assertEqual(cloth_cfg["metallic_max"], 0.0)

        creature_cfg = pack_pbr.resolve_preset_config("creature_tissue")
        self.assertAlmostEqual(creature_cfg["albedo_max_luma"], 0.43, places=3)
        self.assertAlmostEqual(creature_cfg["roughness_min"], 0.44, places=3)
        self.assertAlmostEqual(creature_cfg["roughness_max"], 0.88, places=3)

    def test_srgb_vs_linear_ceiling_catches_bright_cloth(self) -> None:
        # sRGB 0.75 has linear luma ~0.522 — the old buggy linear-vs-sRGB check let this pass unclamped!
        bright_cloth = np.full((64, 64, 3), 0.75, dtype=np.float32)
        cfg = pack_pbr.resolve_preset_config("woven_cloth")
        out_srgb, stats = pack_pbr.calibrate_albedo(bright_cloth, cfg)

        self.assertTrue(stats["ceiling_clamped"], "Bright 0.75 sRGB cloth must be clamped against 0.54 sRGB ceiling")
        self.assertLessEqual(stats["mean_srgb_luma_after"], 0.541)
        out_luma = float(pack_pbr.compute_luma(out_srgb).mean())
        self.assertLessEqual(out_luma, 0.541)
        self.assertGreaterEqual(out_luma, 0.45)

    def test_bilateral_normal_calming_reduces_noise_and_preserves_macro_edge(self) -> None:
        rng = np.random.default_rng(42)
        h, w = 128, 128
        nx = np.zeros((h, w), dtype=np.float32)
        ny = np.zeros((h, w), dtype=np.float32)

        # Strong 30% macro bevel step edge down the center (left tilts -0.45, right tilts +0.45)
        nx[:, : w // 2] = -0.45
        nx[:, w // 2 :] = +0.45

        # Add raw Meshy-like 1-3 px high-frequency micro-grit on top (pushes xy_std > 55)
        noise_x = rng.normal(0.0, 0.34, size=(h, w)).astype(np.float32)
        noise_y = rng.normal(0.0, 0.34, size=(h, w)).astype(np.float32)
        nx_noisy = np.clip(nx + noise_x, -0.92, 0.92)
        ny_noisy = np.clip(ny + noise_y, -0.92, 0.92)
        nz_noisy = np.sqrt(np.clip(1.0 - nx_noisy * nx_noisy - ny_noisy * ny_noisy, 1e-4, 1.0))

        nrm_in = np.stack([nx_noisy * 0.5 + 0.5, ny_noisy * 0.5 + 0.5, nz_noisy * 0.5 + 0.5], axis=-1)
        nrm_out, stats = pack_pbr.calm_normals_notch_b(nrm_in, micro_attenuation=0.50, target_max_xy_std=40.0)

        # Gate 1 ceiling check: dropped from noisy (>55) into [18, 42]
        self.assertGreater(stats["normal_xy_std_before"], 50.0)
        self.assertLessEqual(stats["normal_xy_std_after"], 42.0)
        self.assertGreaterEqual(stats["normal_xy_std_after"], 18.0)

        # High-frequency noise variance on the left flat plane drops significantly
        left_in = (nrm_in[:, 8 : w // 2 - 8, 0] * 2.0 - 1.0)
        left_out = (nrm_out[:, 8 : w // 2 - 8, 0] * 2.0 - 1.0)
        self.assertLess(float(left_out.std()), float(left_in.std()) * 0.72)

        # Macro bevel step across the center remains crisp (strong opposite sign jump preserved!)
        step_before = float((nrm_in[:, w // 2 + 2, 0] - nrm_in[:, w // 2 - 3, 0]).mean())
        step_after = float((nrm_out[:, w // 2 + 2, 0] - nrm_out[:, w // 2 - 3, 0]).mean())
        self.assertGreater(step_after, step_before * 0.55)

    def test_linen_roughness_matte_and_stray_metallic_suppressed(self) -> None:
        rng = np.random.default_rng(7)
        h, w = 64, 64
        # Reproduce StarterGambeson_Meshy failure mode: glossy roughness ~0.675 + stray metal specks (244/255)
        albedo = np.full((h, w, 3), 0.42, dtype=np.float32)
        nrm = np.zeros((h, w, 3), dtype=np.float32)
        nrm[..., 0] = 0.5
        nrm[..., 1] = 0.5
        nrm[..., 2] = 1.0
        ao = np.clip(rng.normal(0.82, 0.10, size=(h, w)).astype(np.float32), 0.25, 1.0)
        rough = np.clip(rng.normal(0.675, 0.056, size=(h, w)).astype(np.float32), 0.45, 0.85)
        metal = np.zeros((h, w), dtype=np.float32)
        metal[10:14, 10:14] = 244.0 / 255.0  # stray Meshy metal specks

        cfg = pack_pbr.resolve_preset_config("woven_cloth")
        _, _, _, r_out, m_out, stats = pack_pbr.apply_notch_b_maps(
            albedo, nrm, ao, rough, metal, cfg, style="notch_b"
        )

        self.assertGreaterEqual(float(r_out.min()), 0.78 - 1e-4)
        self.assertLessEqual(float(r_out.max()), 0.96 + 1e-4)
        self.assertGreaterEqual(stats["mean_roughness"], 0.78)
        self.assertGreaterEqual(stats["std_roughness"], 0.03, "Remapping must preserve quilted fold variation")
        self.assertEqual(stats["metallic_max"], 0, "Non-metal cloth must suppress all stray metallic specks")
        self.assertEqual(float(m_out.max()), 0.0)

    def test_curvature_cavity_and_emissive_cli(self) -> None:
        with tempfile.TemporaryDirectory() as td:
            in_dir = Path(td) / "in"
            out_dir = Path(td) / "out"
            in_dir.mkdir()

            # Synthetic 64x64 albedo, normal with a convex ridge, ARM, and noisy emissive mask
            d = np.full((64, 64, 3), 120, dtype=np.uint8)
            n = np.zeros((64, 64, 3), dtype=np.uint8)
            n[..., 0] = 128
            n[..., 1] = 128
            n[..., 2] = 255
            # Vertical convex ridge at col 32: left slopes left (64), right slopes right (192)
            n[:, 26:32, 0] = 72
            n[:, 32:38, 0] = 184

            arm = np.zeros((64, 64, 3), dtype=np.uint8)
            arm[..., 0] = 220
            arm[..., 1] = 170  # ~0.667 glossy
            arm[..., 2] = 200  # stray metal

            em = np.full((64, 64, 3), 5, dtype=np.uint8)  # compression noise floor (< 0.04)
            em[28:36, 28:36] = (230, 80, 20)  # glowing amber core

            Image.fromarray(d).save(in_dir / "T_Test_D.png")
            Image.fromarray(n).save(in_dir / "T_Test_N.png")
            Image.fromarray(arm).save(in_dir / "T_Test_ARM.png")
            Image.fromarray(em).save(in_dir / "T_Test_Emissive.png")

            proc = subprocess.run(
                [
                    sys.executable,
                    str(PIPELINE_DIR / "pack_pbr.py"),
                    "--in-dir", str(in_dir),
                    "--out-dir", str(out_dir),
                    "--name", "UnitProp",
                    "--preset", "woven_cloth",
                    "--normal-format", "directx",
                    "--size", "64",
                ],
                capture_output=True,
                text=True,
                check=True,
            )
            rep = json.loads(proc.stdout)
            self.assertEqual(rep["status"], "PASS")
            self.assertEqual(rep["style"], "notch_b")
            self.assertIn("E", rep["outputs"])
            self.assertTrue((out_dir / "T_Ashen_UnitProp_E.png").is_file())
            self.assertEqual(rep["stats"]["metallic_max"], 0)
            self.assertGreaterEqual(rep["stats"]["mean_roughness"], 0.78)

            em_out = np.asarray(Image.open(out_dir / "T_Ashen_UnitProp_E.png").convert("RGB"))
            self.assertEqual(int(em_out[0, 0].max()), 0, "Background compression noise must clamp to exact black")
            self.assertGreater(int(em_out[32, 32, 0]), 200, "Emissive core must stay bright")

    def test_bake_meshy_golden_notch_b_requires_material_class(self) -> None:
        # S4: bake_meshy_golden.py --notch-b without --material-class must fail loud (non-zero exit)
        blender_dir = REPO_ROOT / "tools" / "blender"
        proc = subprocess.run(
            [
                sys.executable,
                "-c",
                f"import sys; sys.path.insert(0, {str(blender_dir)!r}); import bake_meshy_golden; "
                "sys.argv = ['blender', '--', '--high', 'dummy.fbx', '--notch-b']; "
                "bake_meshy_golden.parse_args()",
            ],
            capture_output=True,
            text=True,
        )
        self.assertNotEqual(proc.returncode, 0, "--notch-b without --material-class must exit non-zero")
        self.assertIn("--material-class", proc.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
