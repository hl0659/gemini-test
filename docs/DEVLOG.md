# Ashen Spire — Development Log (Active Window)

> Keeps the **most recent 2–3 sessions** only (~4–6 KB cap). Older entries live in `docs/DEVLOG_ARCHIVE.md`.

---

## 2026-12-03 — Session 5: Agent-Native Pipeline Upgrade (EngineWire 0.6.0, Material Maker MCP, CoACD/PBR/Insights CLIs & Blender Shared Libs)

### What Changed
- **EngineWire `v0.6.0` UE 5.8 MCP Plugin (`Plugins/EngineWire/`):** Downloaded official `EngineWire-plugin-0.6.0.zip`, enabled as Editor-only plugin in `AshenSpire.uproject`, configured `[/Script/EngineWire.EngineWireSettings]` (`bEnableNativeMCP=True`, `NativeMCPPort=3000`, `ListenPorts=8090,8091`) in `Config/DefaultGame.ini`, compiled cleanly against UE 5.8, and wired `unreal-engine` (`npx -y unreal-engine-mcp-server`) into `~/.gemini/config/mcp_config.json`.
- **Material Maker MCP `v0.11.0` (`e:\Tools\Tool-MaterialMaker-MCP` + `e:\Tools\material-maker` + `E:\Tools\godot\Godot_v4.7.2-stable_win64_console.exe`):** Cloned Material Maker (with `steam_appid.txt = 4110830`), built Godot class cache via `--headless --import --quit`, installed `mm-mcp` venv, and wired `material-maker` into `~/.gemini/config/mcp_config.json` (outputs to `ArtSource/MaterialMaker/`).
- **In-Repo Agent Pipeline CLI Toolkit (`tools/pipeline/` + `tools/run_checks.ps1`):**
  - `tools/pipeline/pack_pbr.py` — Deterministic OpenGL→DirectX normal flip, `ARM` channel packing, and dark-fantasy Lumen albedo calibration (`forged_steel`, `wrought_iron`, `aged_bronze`, `worn_leather`, `stone_ashlar`, `aged_oak`).
  - `tools/pipeline/make_ucx.py` — Headless SIGGRAPH **CoACD** convex collision hull generator (`UCX_<Name>_01..NN`) + `pymeshlab`/`xatlas` cleanup & UV unwrap.
  - `tools/pipeline/socket_contract.json` — Canonical UE 5.8 coordinate, pivot, scale, and socket facing contract (`shield_l_socket` front = `+Y`).
  - `tools/pipeline/fetch_cc0.py` — Zero-auth Poly Haven CC0 texture & HDRI search/downloader.
  - `tools/pipeline/profile_insights.py` — Headless `UnrealInsights.exe -NoUI -AutoQuit` `.utrace` CSV parser & 100–120+ FPS budget gate.
  - `tools/run_checks.ps1` — One-command quiet Cold UBT Build + `Automation RunTests AshenCombat` runner.
- **Shared Blender Library (`tools/blender/lib/`):** Extracted `ue5_fbx_export.py` (enforces 1:1 cm + `60 FPS` restore), `rigid_armor.py` (rigid plate binding & contract audit), and `socket_preview.py` (mounted weapon/shield orientation render).
- **C++ Code Intelligence & Docs:** Generated `compile_commands.json` (`744 KB`) via UBT `-mode=GenerateClangDatabase`, verified `clangd 23.1.7` (`C:\Program Files\LLVM\bin\clangd.exe`), updated `.gitignore`, `docs/CODEBASE_MAP.md`, `docs/TECH_BLUEPRINT.md`, and `docs/ASSET_SPEC.md`.
- **Gaea 3.0 Swarm Terrain CLI (`tools/pipeline/gaea_build.py`):** Verified `C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe` (`3.0.0.2820`) and built a headless JSON-reporting wrapper for Milestone 2 Landscape heightmaps & erosion/slope splatmaps (avoided Hayba 0.4.2's UE 5.9 plugin conflict since `hayba-bake-terrain` was removed upstream).
- **Local RTX 4080 AI Worker (`tools/local_ai/.venv`, PyTorch `2.14.1+cu126`):** Verified Hugging Face auth (`mottzzy`) with HTTP 200 access to all 7 gated/open repos (`declare-lab/TangoFlux`, `stabilityai/stable-audio-open-1.0`, `Ubisoft/ubisoft-laforge-chord`, `meta-llama/Meta-Llama-3-8B-Instruct`, `nvidia/Kimodo-SOMA-RP-v1`, `Isabellaliu/RigAnything`, `hkchengrex/MMAudio`), cloned all 5 inference repos into `e:\Tools\local_ai_repos\`, and built 4 unified headless CLIs (`sfx_gen.py`, `pbr_from_img.py`, `auto_rig.py`, `motion_gen.py`).

### How It Was Verified
- **EngineWire 0.6.0 + AshenSpire Cold UBT Build & Tests (`tools/run_checks.ps1`):** `AshenSpireEditor Win64 Development` succeeded in `154.93s` (`0` errors) and `Automation RunTests AshenCombat` passed **6/6** tests (`Success`). Live `unreal-engine` (EngineWire) and `material-maker` (55-material cookbook) MCP servers verified responsive in chat.
- **Material Maker MCP (`smoke/smoke_mcp.py`):** `SMOKE PASS` — rendered 4 PBR maps (`albedo`, `heightmap`, `normal`, `orm`) via `Godot_v4.7.2-stable_win64_console.exe`.
- **Pipeline CLI Smoke Tests:** `fetch_cc0.py search`, `make_ucx.py` (8 clean CoACD `UCX_*` hulls on concave test mesh), and `pack_pbr.py` (`forged_steel` preset calibrated bright tan luma `0.506 → 0.2935` + DirectX flip) all returned `PASS`.
- **RTX 4080 Live GPU Inference Smoke Test (`sfx_gen.py --engine tangoflux`):** Generated 3-second 44.1 kHz stereo `ArtSource/Audio/SFX_Smoke_SteelParry.wav` (`529,244 bytes`) in **`1.5s`** (`19.32 it/s`) on NVIDIA GeForce RTX 4080.
- **Clang DB & `clangd`:** UBT generated `e:\AshenSpire\compile_commands.json` (`744,688 bytes`) in `9.02s`; `clangd 23.1.7` verified on disk.

### Exact Next Step
1. Open UE 5.8 (`AshenSpire.uproject`) so EngineWire's live editor bridge (`MCP :3000`) is connected.
2. Immediately use the upgraded agent-native pipeline (EngineWire live Lumen PIE screenshots + `pack_pbr.py` + `rigid_armor.py` + `socket_preview.py`) to knock out the 3 Milestone 1 PIE fixes (`SM_Shield_KnightHeater_01` 180° flip, `SKM_FP_KnightArms` dark forged steel + clean grip, and `SKM_Enemy_Swordsman` modular Meshy armor), then move into combat foley (`sfx_gen.py` → MetaSounds), the **Predator / Armored Beast** (`RigAnything`), and the 3 Sensory Stat proofs (`Sight`, `Hearing`, `Perception`).

---

## 2026-12-03 — Session 6: Milestone 1 Live-PIE Visual Polish Complete (Shield Flip, FP Gauntlets & Modular Meshy Enemy Knight)

### What Changed
- **Fixed `SM_Shield_KnightHeater_01` `180°` Z-Axis Inversion (`tools/blender/build_knight_shield.py`, `tools/blender/lib/socket_preview.py`):**
  - Rotated the Meshy heater shield + `UCX_*` collision `180°` around `Z` to match `socket_contract.json` (`+Y` embossed front face outward, `-Y` leather enarmes/cushions inward), synced preview mount rotations in `render_fp_motion_reel.py`, `build_fp_knight_arms_anims.py`, and `build_enemy_swordsman.py`, and updated `socket_preview.py` to strip `UCX_*` meshes and auto-scale the wearer proxy.
- **Fixed `SKM_FP_KnightArms` Finger Spiking, Palm Crumpling & `WorldGridMaterial` Slot 0 (`tools/blender/build_fp_knight_arms_anims.py`, `tools/pipeline/pack_pbr.py`, `tools/ue5_import_m1_polish.py`):**
  - Measured actual `fp_gauntlet_v1` finger/thumb `Z_raw` geometry (previously `z > 0.044` stole the upper half of the index finger onto `thumb_03` and hard nearest-segment assignment spiked fingers under a `159°` extra curl). Replaced with exact measured `RAW_FINGER_CHAINS`, strict `Z`-lane partitioning, smooth 2-bone phalanx blending, and realistic moderate grip curl (`24–36°`) matching the sculpt's natural rest curve.
  - Calibrated 2K `T_Ashen_GauntletMeshy_D/N(DX)/ARM` via `pack_pbr.py --preset forged_steel` (`luma 0.0509 → 0.0295`) and fixed UE 5.8 Python `FSkeletalMaterial` value-copy mutation (`set_editor_property("materials", new_mats)`) so slot 0 actually binds `/Game/Art/Materials/MI_Ashen_FP_Gauntlet` instead of `WorldGridMaterial`.
- **Finished `SKM_Enemy_Swordsman` Modular Meshy Rival Climber Armor (`tools/blender/build_enemy_swordsman.py`, `Source/AshenCombat/Private/AshenDuelWaveDataAsset.cpp`):**
  - Calibrated 2K `T_Ashen_EnemyKnightMeshy_D/N(DX)/ARM` (`forged_steel` preset) into `/Game/Art/Materials/MI_Ashen_RivalArmor`.
  - Added connected-island pruning (`_keep_largest_islands`), compact `< 13 cm` cuff-only capping (eliminating jagged concave armpit/thigh saddle caps), recessed `0.76×` dark-iron (`MI_Ashen_WroughtIron`) maille undersuit, and `--skip-reel` fast iteration flag.
  - Exported & live-imported `SKM_Enemy_Swordsman`, all 5 modular slots (`SKM_Rival_BaseBody`/`Helm`/`Cuirass`/`Arms`/`Greaves` directly in `/Game/Art/Characters/Enemy_Swordsman/` where `AshenEnemyCharacter.cpp` binds `SetLeaderPoseComponent`), 10× `60 FPS` `A_Enemy_*` anims, and Meshy dismemberment chunks (`SM_Enemy_SeveredHelm_01`, `SM_Enemy_SeveredArmR_01`).
  - Updated Wave 1 (`AshenDuelWaveDataAsset.cpp`) `bShowHelm = true` (Live Coding compiled in `761 ms`) so modular Wave 1 Squire renders with full helm until a dedicated bare-head/coif mesh exists.

### How It Was Verified
- Ephemeral `flash` Visual QA verified **5/5 PASS** on live UE 5.8 Lumen PIE screenshot (`Saved/Screenshots/WindowsEditor/pie_m1_verified_all.png`, `1526×862`, `0` shaders compiling, captured via EngineWire `control_editor.play` + `control_editor.screenshot` with enemy at ~2.2 m): player shield concave straps facing player, player dark-steel FP gauntlet gripping Longsword cleanly with zero spiking, enemy wearing full dark-steel modular Gothic plate armor, enemy shield embossed trefoil facing outward toward player, zero neck clipping or floating shards.

### Exact Next Step
Choose the next Milestone 1 vertical slice push:
1. **Combat Foley & Audio Juice (`sfx_gen.py` → UE 5.8 MetaSounds):** Generate `$0` RTX 4080 steel parry ring, sword clash, slash whooshes, shield thud, armor hit/dismemberment, and stone footsteps, wire into MetaSounds + `AshenCombatComponent`/`AshenEnemyCharacter` (also feeds `Hearing` sensory stat!).
2. **3 First-Person Sensory Stat Proofs (`Sight`, `Hearing`, `Perception`):** Toggleable zoom + darkvision rim highlight (`Sight`), `UAISense_Hearing` acoustic ripple / proximity cue (`Hearing`), and extended parry window + deterministic unseen-threat danger sense (`Perception`).
3. **Enemy Archetype #2 — Predator / Armored Beast:** Non-humanoid combat rhythm (lunges, weak-point positioning, Meshy + `RigAnything`).
4. **Unreal Insights Frame-Pacing Profile (`profile_insights.py`):** Lock 100–120+ FPS budget on RTX 4080.

---

## 2026-12-03 — Session 7: Strategic Course Correction (Vermintide Branching Flow Combat, 4-Slot Skill Loadout & 4-Stage Solo+AI Workflow)

### What Changed
- **Production & Sustainability Reset (`AGENTS.md`, `docs/ROADMAP.md`, `docs/ASSET_SPEC.md`):**
  - Adopted the **4-Stage Onion-Layer Solo+AI Workflow** (`Stage 1: Ugly Playable Skeleton [FEEL / GREYBOX]` → `Stage 2: Vertical Slice [VISUAL POLISH]` → `Stage 3: Content Production` → `Stage 4: Shipping Polish`).
  - Added **Tooling Freeze** (no new MCPs/AI models/wrappers unless blocked), **Playtest Test Cards** (`Judge ONLY` vs. `Intentionally Rough`), and a **Visual Parking Lot** in `docs/ROADMAP.md` so visual blemishes never derail Stage 1 feel/loop sprints.
  - Updated `docs/ASSET_SPEC.md` with the **Sustainable Original Art Policy**: fast greybox proxies in Stage 1; single-mesh bespoke silhouettes + auto-rigging for unique Stage 2+ monsters; canonical humanoid body + rigid socket gear for humanoids (avoiding repetitive 70 KB Meshy geometry-slicing scripts).
- **Combat & Class Re-Picture (`docs/DESIGN_BIBLE.md` — Living / Playtest-Driven):**
  - Pivoted from Mordhau 4-vector scroll-wheel fencing to **Vermintide 2 / Darktide-style Flow Combat** with data-driven **Branching Weapon Combo Graphs** (`UWeaponDataAsset` `ComboNodes` with explicit `NextLightIndex` / `NextHeavyIndex` / `-1` reset edges + `PushAttack` entry node), `RMB` Block/Timed Parry, `RMB+LMB` Push/Shield Bash, crisp Dodge-Step, and AAA C++ FP Procedural Kinesthetics ("life in the hands": sway/weight, sprint tuck, landing dip, hitstop, plus Stage 2 weapon inspects & idle shield shifts).
  - Locked the **4-Slot Active Skill Loadout** (`Q`/`E` = 2 Main Class skills, `R` = 1 Subclass skill, `F` = 1 unique Main+Subclass Combo skill), keeping specific named skills and fine design details explicitly flexible / TBD until user-approved and playtested.
- **Housekeeping:** Archived Session 4 to `docs/DEVLOG_ARCHIVE.md` to keep `docs/DEVLOG.md` compact (Sessions 5–7).

### How It Was Verified
- Reviewed all updated canonical docs (`AGENTS.md`, `docs/DESIGN_BIBLE.md`, `docs/ROADMAP.md`, `docs/ASSET_SPEC.md`, `docs/DEVLOG.md`) for consistency, preserved exact Meshy balance (`2,995` remaining), and ensured zero unapproved example skills were written as canon.

### Exact Next Step (Stage 1 `[FEEL / GREYBOX]` — Sprint 1)
1. Refactor `UWeaponDataAsset`, `AshenCombatComponent`, and `AshenCharacter` from 4-vector Mordhau controls to the **Vermintide Branching Combo Graph** (`LMB` light combo, `LMB` hold branching heavy or reset, `RMB` block/timed parry, `RMB+LMB` Push/Shield Bash → Push-Attack, Sprint, Directional Dodge-Step) + update `AshenCombatTests.cpp`.
2. Add the reusable **C++ FP Procedural Kinesthetics Rig** (weapon-weighted mouse sway, walk/strafe banking, sprint tuck, jump/land dip, hitstop, camera punch) + fast functional hit/parry/bash/footstep audio via `sfx_gen.py`.
3. Build the **4-Slot GAS Skill Framework** (`Q`/`E`/`R`/`F`) and wire user-chosen draft Knight skills, then build the rough greybox **Mini-Dungeon Loop** for the Stage 1 Fun Gate playtest.
