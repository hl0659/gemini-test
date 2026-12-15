---
name: ashen-lookdev-bake
description: >-
  Run the proven Ashen Spire Meshy High-to-Low GPU Cycles PBR bake, Notch B
  60/30/10 PBR calming/calibration pass, mechanical PBR health gate, Blender
  Gate 1 verification, and Controlled UE 5.9 Look-Dev Studio
  (/Game/Maps/L_LookDevStudio) import and 6-view capture. Use whenever
  converting a high-poly Meshy sculpt (monster, boss, sculpted prop/helm) into
  a game-ready UE 5.9 asset and verifying its PBR look-dev.
---

# Ashen Spire — Golden Meshy High-to-Low Look-Dev Pipeline

Converts a 2M+ triangle textured Meshy High-Poly sculpt into a clean `18k–30k` game-ready UE 5.9 asset with **zero clay degradation, zero shader hacks, 0.00% bake ray misses, and Notch B 60/30/10 PBR calibration**—verified through a strict 2-stage mechanical + visual gate.

## Prerequisites
- User has approved the asset in the active task manifest.
- Source high-poly textured Meshy `.fbx` (with sidecar or packed diffuse/normal/roughness/metallic textures) is saved under `ArtSource/Meshy/<asset>/`.
- Know the asset's target real-world height in meters (`--height-m`: e.g. `0.94` for pack quadruped, `1.80` for human, `2.32` for brute, `2.68` for mini-boss), target triangle budget (`--auto-low-tris`: `18000` for pack swarmers, `28000` for large brutes/bosses), and Layer 1 material class (`--material-class`: e.g. `creature_tissue`, `woven_cloth`, `worn_leather`, `forged_steel`, `wrought_iron`).
- Run commands from the repository root with central tool paths (`tools/AshenEnv.ps1` sets `$env:BLENDER_EXE` and `$env:UE5_ROOT`; never hardcode drive-letter paths).

## Step 1 — GPU Cycles High-to-Low Bake & Blender Gate 1
Run `tools/blender/bake_meshy_golden.py` using `--low auto` (derives a `0.00 mm` co-located low-poly directly from `--high` while preserving continuous UV charts via `delimit={'UV'}`). Scale `--ao-dist` and `--cage-extrusion` roughly with creature height (`0.16 m / 0.012 m` for ~1 m creatures; `0.28 m / 0.022 m` for ~2.3 m brutes). Pass `--notch-b --material-class <class>` to run the Notch B bilateral micro-normal calming, cavity/curvature tint, class roughness grouping, and stray-metallic suppression post-bake pass:

```powershell
. .\tools\AshenEnv.ps1
& $env:BLENDER_EXE --background --python tools\blender\bake_meshy_golden.py -- `
  --high "<RepoRelativePathToHighPoly.fbx>" `
  --low auto `
  --auto-low-tris 20000 `
  --name "<AssetName>" `
  --height-m 1.80 `
  --rot-z 180 `
  --ao-dist 0.22 `
  --cage-extrusion 0.018 `
  --max-ray-dist 0.05 `
  --notch-b `
  --material-class creature_tissue
```

### Verify Gate 1 (BEFORE Opening UE 5.9)
1. **Mechanical Check:** Confirm `GOLDEN_BAKE_DONE gate_pass=True` in stdout and `ArtSource/QA/<AssetName>_bake_qa.json`:
   - `ray_miss_pct < 1.0%` (target `0.00%`)
   - `ao_std >= 12.0` and `ao_p05 < 180`
   - `normal_xy_std` in `[18.0, 42.0]` (Notch B 60/30/10 ceiling: calm broad planes, crisp secondary chiseling, no raw photogrammetry grit)
   - `roughness_mean` within the active Layer 1 class roughness band from `Config/LookDev/Floor1_ArtDirection_Presets.json` (e.g. `woven_cloth` in `[0.78, 0.96]`, `creature_tissue` in `[0.44, 0.88]`; default `[0.25, 0.92]` when no class is given) and non-metal classes report `metallic_max <= 16` (target `0`)
   - `albedo_mean >= 0.12` and within Layer 1 sRGB bounds
2. **Direct Frontier Visual Inspection:** Call `read_file` directly on BOTH:
   - `ArtSource/QA/<AssetName>_pbr_maps.png` — verify continuous UV charts (no confetti triangles), rich crevice AO, clean lavender-blue DX normal detail without high-frequency grit, matte/grouped roughness, zero black miss holes.
   - `ArtSource/QA/<AssetName>_studio_blender.png` — verify crisp silhouette, surface detail, and color fidelity against the Meshy reference.
   - **STOP if Gate 1 has defects.** Fix cage/UV/alignment or Notch B class settings in Blender before touching UE 5.9.

## Step 2 — Import & Controlled UE 5.9 Look-Dev Studio (Gate 2)
Run `tools/run_lookdev_studio.ps1` (resolves `$env:UE5_ROOT` via `tools/AshenEnv.ps1`) to import the mesh (`build_nanite=False`, `IMPORT_NORMALS_AND_TANGENTS`), import the 3 baked 2048px textures (`D` sRGB, `N` DirectX `-Y` `TC_Normalmap`, `ARM` `TC_Masks`), bind an **untainted** `MI_Ashen_<AssetName>` (`AlbedoGain=1.0`, `AlbedoTint=(1,1,1)`, `RoughnessBias=0.0`), save `/Game/Maps/L_LookDevStudio`, and render all 6 DX12 Lumen studio angles:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tools\run_lookdev_studio.ps1 -Name "<AssetName>"
```

### Verify Gate 2 (Authoritative UE 5.9 Check)
1. **Mechanical Check:** Confirm `LOOKDEV_STUDIO_ALL_PASS` (zero shader compile errors, all 6 panels within exposure sanity gate `mean_luma` in `[12, 225]`).
2. **Direct Frontier Visual Inspection:** Call `read_file` directly on `Saved/QA/<AssetName>_ue5_studio_sheet.png`:
   - Check Panels 1–5 (Neutral 6500K studio + 180 cm scale bar + PBR calibration spheres) side-by-side against the Meshy reference.
   - Check Panel 6 (Warm Torchlight Check) to verify the exact same untainted PBR material holds up under dungeon firelight without dark-crushing or clay tinting.
3. **Handoff:** Present the studio contact sheet (copy to artifact directory before embedding in a review artifact) with a 2-line Test Card (`Judge ONLY:` / `Intentionally Rough:`) and let the user sign off before moving to rigging/animation or batching additional assets.
