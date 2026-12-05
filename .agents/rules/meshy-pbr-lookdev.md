---
trigger: glob
globs: "tools/blender/**, tools/forma/**, tools/pipeline/**, tools/ue5_*, ArtSource/**"
description: Technical PBR baking and Controlled UE 5.8 Look-Dev Studio constraints for Ashen Spire asset pipelines.
---

# Ashen Spire — Meshy PBR & Look-Dev Technical Rules

1. **Always Bake High-to-Low Before Decimating Meshy Sculpts:**
   - Never run a plain Blender `DECIMATE` on a high-poly Meshy mesh without baking **High-to-Low Tangent-Space Normal (DirectX `-Y`)**, **Cycles Raytraced AO**, and untainted **Albedo / Roughness / Metallic** via `tools/blender/bake_meshy_golden.py` (`--low auto` preserves `0.00 mm` alignment and Meshy's continuous UV charts via `delimit={'UV'}`).
   - Never route Meshy creatures through `tools/pipeline/pack_pbr.py --preset monster_organic` (legacy path writes flat `AO=255` and crushes albedo into clay).
2. **Grade Assets in Neutral Studio First — Never in a Torchlit Dungeon:**
   - Always import and visually grade hero PBR assets inside `/Game/Maps/L_LookDevStudio` via `tools/run_lookdev_studio.ps1` with **untainted PBR** (`AlbedoGain = 1.0`, `AlbedoTint = (1,1,1)`, `RoughnessBias = 0.0`, `AOStrength = 1.0`, `NormalIntensity = 1.0`).
   - Never hack `AlbedoGain < 0.8` or warm brown tints onto characters to compensate for dungeon lighting—fix the dungeon's own exposure/lighting separately.
3. **Mandatory Two-Stage Gate:**
   - **Gate 1 (Blender, before UE5 opens):** `*_bake_qa.json` must pass `ray_miss_pct < 1.0%`, `ao_std >= 12.0`, `normal_xy_std >= 18.0`, `roughness` in `[0.25, 0.85]`, `albedo_mean >= 0.12`. Inspect `*_pbr_maps.png` and `*_studio_blender.png` directly before launching UE5.
   - **Gate 2 (UE 5.8 Controlled Studio):** `run_lookdev_studio.ps1` must pass `LOOKDEV_STUDIO_ALL_PASS` (`mean_luma` in `[12, 225]` across all 6 angles including Warm Torchlight Check). Inspect `Saved/QA/<Name>_ue5_studio_sheet.png` directly against the Meshy reference.
