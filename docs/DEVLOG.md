# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–8 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-04 — Session 19: Visual Baseline Gates 1 & 2 — Enclosed Ceiling/Portal (`L_DungeonGym_v3`) + Forged Iron/Wood Props & 16 m Backlit Corridor (`L_DungeonGym_v4`)

### What Changed
- Established a 3-gate Visual Baseline sequence with user alignment (preserving genuinely oppressive early-level darkness to reward future `Perception` / darkvision progression).
- **Gate 1 — Enclosure (`tools/blender/build_dungeon_enclosure_v3.py`, `tools/ue5_build_dungeon_gym_v3.py`, `/Game/Maps/L_DungeonGym_v3`, `$0` Meshy credits):**
  - Sculpted & verified `SM_DungeonV3_Ceiling_400` (`10,906` tris, tileable Voronoi bedrock soffit + sagging cracked transverse megalith vault rib + `MI_DungeonV3_CeilingBedrock`) and `SM_DungeonV3_DoorArch_400` (`13,812` tris, `74 cm` thick crumbling megalith portal, slipped keystone, iron hinge pintles, `0` walkable-core obstructions) with an auto-possessed playable `AAshenCharacter` (`GameModeBase`). **User Live PIE Sign-Off PASSED (2026-12-04).**
- **Gate 2 — Non-Stone Material Baseline, Real 3D Mantaflow Torch Fire Flipbook, Destructible Physics Crates & Lean Iteration Harness (`tools/lib/ue5_gym_common.py`, `tools/blender/sim_torch_fire_flipbook.py`, `tools/ue5_build_dungeon_gym_v6.py`, `/Game/Maps/L_DungeonGym_v6`, `$0` Meshy credits):**
  - Codified 4 Look-Dev & VFX iteration guardrails in `AGENTS.md` and extracted shared gym boilerplate into `tools/lib/ue5_gym_common.py` (shrinking `ue5_build_dungeon_gym_v6.py` from `851 → 154` lines).
  - Replaced procedural scrolling-ribbon fire with a real **Blender 5.2 Mantaflow `res=96` 3D fluid-simulated looping `8×8` (`2048×2048` RGBA) torch fire flipbook** (`T_Ashen_VFX_TorchFire_8x8`) rendered noise-free on RTX 4080 Cycles OptiX (`Emission + Volume Absorption`), driven by **`M_Ashen_TorchFire_Flipbook`** (2 compact HLSL `Custom` nodes: smooth dual-frame SubUV blending + cylindrical Z-axis camera billboarding on 2-tri `SM_DungeonV6_TorchFlameQuad`) mounted on **`AAshenTorchActor`** (`Source/AshenWorld/`) with blackened forged-iron sconce, 9 jagged charred coals (`M_Ashen_CharredCoals`), `NS_Ashen_Torch_Embers`, organic flicker, and soft `16 cm` non-blowout lights (`13.5 cd @ 2040K` doorway, `11.0 cd @ 1950K` spooky far end of `16 m` corridor).
  - Built **`AAshenDestructibleProp`** (`Source/AshenCombat/`, wired into `UAshenCombatComponent` & `AAshenFireballProjectile`) with Chaos `UCX` physics collision on `SM_DungeonV5_WoodenCrate_01` and 4 sculpted splintered oak/iron debris chunks (`SM_DungeonV5_CrateDebris_01..04`) spawning 7 physical splinters on shatter.

### How It Was Verified
- `tools/run_checks.ps1`: **PASS (`17/17` C++ tests**, including `AshenCombat.DestructiblePhysicsPropShatter`).
- `tools/blender/sim_torch_fire_flipbook.py` + `tools/run_dungeon_gym_v6.ps1`: **PASS** (`0` SM6 / `0` save errors; directly verified both the 4-frame fluid motion strip `Saved/QA/TorchFireFlipbook_4frame_strip.png` and 5 DX12 Lumen shots in `Saved/QA/DungeonGymV6/` incl. front & side close-ups). Ready for user live PIE check.

### Exact Next Step
- In a **fresh chat**, review `/Game/Maps/L_DungeonGym_v6` in PIE (relaunching Editor once if needed for `AAshenTorchActor` / `AAshenDestructibleProp` DLLs), sign off on Gate 2, and start **Gate 3** (1 character/creature readability baseline inside this exact torchlit enclosure, built cleanly on `tools/lib/ue5_gym_common.py`).

---

## 2026-12-04 — Session 20: Reusable `/Game/Maps/L_DungeonGym`, Method 2 4K Optical-Flow Torch Pipeline & Live In-Engine UE 5.8 `.mp4` QA

### What Changed
- **Map & Script Consolidation:** Deleted all 5 redundant `Content/Maps/L_DungeonGym_v2..v6.umap` maps and `tools/*_dungeon_gym_v2..v6.*` scripts, consolidating into **one canonical reusable `/Game/Maps/L_DungeonGym`** (`tools/ue5_build_dungeon_gym.py`, `tools/run_dungeon_gym.ps1` on `tools/lib/ue5_gym_common.py`).
- **Side-by-Side Evaluation → Standardized Method 2 (`AAshenTorchActor`):** Evaluated OpenVDB 3D SVT vs. 4K Optical-Flow side-by-side in PIE/DX12, removed the OpenVDB SVT experiment (blobby at `62×62×96` voxel res + GPU PageFault risk), and wired all 4 **Method 2** layers natively into `AAshenTorchActor` (`Source/AshenWorld/`): `SM_TorchFlame_4KQuad` (`T_Ashen_VFX_TorchFire_4K_8x8` 64-sample OptiX-denoised `512px/tile` `TC_BC7` + 2K pyramidal optical-flow `M_Ashen_TorchFire_OptFlow` zero-halo `BLEND_ADDITIVE` + `DepthFade`), `SM_TorchSmoke_Quad` (2K curling dark soot smoke), `SM_TorchHeatHaze_Quad` (upward-rippling `MP_REFRACTION` shimmer), and `NS_Ashen_Torch_Embers` + organic flickering light + crackle audio.
- **4-Part In-Engine Self-Iteration QA Suite (`AshenPillar2AssetBuilder`, `ue5_gym_common.py`, `qa_video_health.py`, `AshenWorldTests.cpp`, `run_pie_verify.ps1`):**
  1. **Skeletal Anim Loop Ticking:** Added `StartSkeletalAnimLoop()` and extended `AdvanceWorldForVideoCapture()` to tick SingleNode `USkeletalMeshComponent` animations alongside shaders, torches, and Niagara VFX.
  2. **Synced Split-Screen `.mp4` Reels:** Added `capture_splitscreen_video_clip()` rendering two synchronized DX12 Lumen views side-by-side (`Saved/QA/DungeonGym/TorchFire_SplitScreen.mp4`: 85 cm Front Close-Up + 3/4 Side Orbit).
  3. **Deterministic Exposure & Temporal Freeze Gate (`tools/pipeline/qa_video_health.py`):** Auto-computes luminance percentiles, highlight clipping (`0.0%`), black crush, and per-frame temporal motion delta (`0` frozen frames) into `*_qa_health.json`.
  4. **Real DX12 Live-PIE Scripted Telemetry (`AshenPIE.LiveDungeonGymSmoke` + `tools/run_pie_verify.ps1`):** Boots `/Game/Maps/L_DungeonGym` in real DX12 PIE (`-Windowed -ResX=960 -ResY=540`), walks player (`222.6 cm`), swings sword at Chaos crate, verifies live torch flicker (`2.148 cd`), and outputs `Saved/QA/PIEVerify/pie_telemetry.json` (`97.4 FPS`, `10.27 ms` avg, `11.79 ms` p95).

### How It Was Verified
- `tools/run_checks.ps1`: **PASS (`17/17` C++ tests)**.
- `tools/run_dungeon_gym.ps1`: **PASS (`0` SM6 errors, `0` save errors)** — watched `TorchFire_SplitScreen.mp4` directly + verified `TorchFire_SplitScreen_qa_health.json` (`0.0%` clipped, `0` frozen frames) and `stills_qa_health.json`.
- `tools/run_pie_verify.ps1`: **PASS** — real DX12 live-PIE telemetry (`97.4 FPS`, `p95=11.79 ms`, `222.6 cm` movement, `2.148 cd` live torch flicker, crate hit confirmed).

### Exact Next Step
- Ready to start **Gate 3** (character/creature visual readability & full in-engine split-screen `.mp4` animation verification inside `/Game/Maps/L_DungeonGym`).


---

## 2026-12-04 — Session 21: Visual Baseline Gate 3 — Rival Knight Readability, Left-Greave Fix, Forged-Steel PBR & Cinematic 60 FPS Animation Polish (`/Game/Maps/L_DungeonGym`)

### What Changed
- **Modular Skeletal Video Capture & Live-PIE Enemy Verification (`AshenPillar2AssetBuilder.cpp`, `AshenWorldTests.cpp`):**
  - Extended `StartSkeletalAnimLoop` & `AdvanceWorldForVideoCapture` to call `UpdateChildTransforms()` and `UpdateFollowerComponent()` on modular `LeaderPose` armor slots (`SKM_Rival_Helm/Cuirass/Arms/Greaves`) so socketed weapons/shields and modular armor animate frame-for-frame in headless DX12 `.mp4` captures.
  - Extended `AshenPIE.LiveDungeonGymSmoke` to assert Gate 3 live `AAshenEnemyCharacter` presence, anim instance, modular visuals, and weapon attachment alongside torches, movement, Chaos crate combat, and frame pacing.
- **Root-Cause Mesh, PBR & Shield Fixes (`tools/blender/polish_rival_knight_gate3.py`, `AshenEnemyCharacter.cpp`, `tools/ue5_build_dungeon_gym.py`, `$0` Meshy credits):**
  - Discovered and fixed inverted (inside-out) face winding on the mirrored left greave of `SKM_Rival_Greaves` & `SKM_Enemy_Swordsman` (`mean_ny: -0.102 → +0.102`), restoring symmetrical fluted Gothic leg plate on both legs (zero backface-culled inner tube).
  - Diagnosed dark steel crush (`T_Ashen_EnemyKnightMeshy_D` `p50=0.023` linear with `0.85` metalness + chalky Meshy edge-paint stripes) and generated tone-calibrated `T_Ashen_EnemyKnight_ForgedSteel_D.png` (`0.25–0.40` sRGB gunmetal steel), recalibrating `MI_Ashen_RivalArmor` (`AlbedoGain=1.25, MetallicMax=0.62, RoughnessBias=+0.10`) and `MI_Ashen_FP_Gauntlet`, easing `film_toe` (`0.68 → 0.56`), and placing `Dungeon_ColdSeepage` on the shield side (`Y=BAY_B_Y+140`) for warm-torch vs. cool-slate rim contrast while keeping the 16 m corridor dark and haunting.
  - Scaled enemy Heater Shield cleanly to `0.86×` and lowered the guard to open up the visor/cuirass silhouette.
- **5-Iteration Cinematic 60 FPS Animation Upgrade (`tools/blender/polish_rival_knight_gate3.py`):**
  - Re-authored all 8 Rival Knight animations at 60 FPS: athletic coiled `GUARD` (`pelvis -8.8 cm`, `44 cm` stance), 4.00s asymmetrical living `A_Enemy_IdleGuard` (2-breath cycle, lateral weight-shift, visor scan, delayed blade/shield poise), 1.20s heavy armored `A_Enemy_WalkCombat` (58 cm stride, 12 cm boot lift, double-support drop, `±14°` opposite thoracic twist, weapon/shield inertia), and 1.60s martial *Oberhau* `A_Enemy_Overhead` (crouch gather → clear high-right Vom Tag hoist → 12f parry poise → bold forward step-lunge diagonal cleave outside the left knee → grounded recovery), plus matching weighted `SlashRight`, `SlashLeft`, `Thrust`, `Block`, and `CastEmber`.
- **Canonical `/Game/Maps/L_DungeonGym` Gate 3 Integration (`tools/lib/ue5_gym_common.py`, `tools/ue5_build_dungeon_gym.py`):**
  - Placed peaceful `Neutral_RivalKnight_Ref` in Bay A (6500K studio) and a real playable `Dungeon_RivalKnight` (`AAshenEnemyCharacter`, LOS aggro, `NavMeshBounds_DungeonGym`) stationed down the foggy backlit corridor in Bay B so the player can inspect the chamber undisturbed and engage him at the doorway/corridor.

### How It Was Verified
- Iterated 5 rounds through `tools/run_dungeon_gym.ps1` (`0` SM6 errors, `0` save errors), directly inspecting all 6 full-res DX12 Lumen stills (`Saved/QA/DungeonGym/01..06_*.png`, `0.0%` highlight clipping) AND watching all 3 synced split-screen `.mp4` reels (`0` frozen frames, `gate_pass: true`).
- `tools/run_pie_verify.ps1`: **PASS** (`115.9 FPS`, `avg=8.63 ms`, `p95=9.83 ms`, `lit_torches=2`, `flicker=4.201 cd`, `moved=208.7 cm`, `crates_damaged=1`, `enemies_valid_visuals=1`).
- `tools/run_checks.ps1`: **PASS (`17/17` C++ tests)**.
- **User Live PIE Feedback & Animation Pipeline Pivot:** User confirmed the Rival Knight still moves and stands like a **robot in a steel suit** because Python-scripted 4–8 keyframe 2-bone IK cannot replicate real human biomechanics (and 1-FPS `.mp4` viewer thumbnails hid the stiff interpolation). Reviewed *Can It Code?*'s AI animation benchmark (`youtube.com/watch?v=7XuwPzNAYts`) and installed **`NVlabs/GEM-X`** + **SOMA v0.3.3** + `yolox_humanart.onnx` locally in `e:\Tools\local_ai_repos\gem-x` (`tools/local_ai/.venv`, `torch 2.14.1+cu126`, RTX 4080, `google-genai>=2.30.1` ready for `gemini-omni-1.2-flash` first-frame-to-video; note local `Kimodo` is currently blocked on gated HF `meta-llama/Meta-Llama-3-8B-Instruct` 403) and rendered the clean neutral-studio start frame `ArtSource/Motion/gemx_test/knight_start.png` (`tools/blender/render_knight_start_frame.py`).
- **UE 5.8 Safety Checkpoint Locked:** Committed working UE 5.8 state at `1d38639` + backup tag `ue5.8-pre-5.9-backup` before upgrading to **UE 5.9 Preview** (user is currently downloading UE 5.9 Preview via Epic Games Launcher for its native Unreal MCP, `GraphDsl`, expanded Python APIs, and Lumen World Cache).

### Exact Next Step (Start Here in Fresh Chat)
1. **Migrate Project UE 5.8 → UE 5.9 Preview** (once `D:\UE5\UE_5.9` finishes installing): update `AshenSpire.uproject`, `Source/*.Target.cs`, and the 6 `tools/*.ps1` runners (`run_checks.ps1`, `run_dungeon_gym.ps1`, `run_pie_verify.ps1`, `run_lookdev_studio.ps1`, `run_kit_gym.ps1`, `verify_visuals.ps1`), enable UE 5.9's new AI/MCP/GraphDsl plugins, check `Plugins/EngineWire` compatibility, rebuild all 4 C++ modules, and verify `run_checks.ps1` (`17/17`) + `run_pie_verify.ps1` pass cleanly on 5.9.
2. **Run the Rival Knight `Start Frame → gemini-omni-1.2-flash → NVlabs/GEM-X → Floor-Clamped & Smoothed Retarget` Test:** Generate locked-camera looping idle + walk/attack videos from `ArtSource/Motion/gemx_test/knight_start.png`, extract 77-joint SOMA 3D motion locally with `GEM-X` (`--postprocess`), retarget onto our humanoid rig with proper T/A-pose rest-offset subtraction, per-frame lowest-foot `Z=0` clamping, and head/chest smoothing, and inspect **dense multi-frame strips + foot-slide metrics** (never relying on 1-FPS `.mp4` thumbnails) before PIE review!
