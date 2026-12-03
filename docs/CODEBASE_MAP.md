# Ashen Spire — Compact Codebase & Asset Map

> Quick-reference index so agents jump straight to the right file & line range without blind exploration or reading UE5 engine source.

---

## 1. Engine & Build Commands
- **Engine:** UE 5.8 at `D:\UE5\UE_5.8` | **Blender:** `C:\Program Files\Blender Foundation\Blender 5.2\blender.exe`
- **MCP Servers (`~/.gemini/config/mcp_config.json`):**
  - **EngineWire (`unreal-engine`, v0.6.0):** Project plugin `Plugins/EngineWire`, Native HTTP `http://127.0.0.1:3000/mcp` + `npx -y unreal-engine-mcp-server` stdio gateway (`unreal` single search-first tool: PIE input/screenshots, Niagara, MetaSounds, StateTree, PCG, materials).
  - **UE 5.8 Native MCP (`unreal-mcp`):** `http://127.0.0.1:8000/mcp`
  - **Material Maker MCP (`material-maker`, v0.11.0):** `e:\Tools\Tool-MaterialMaker-MCP` + `e:\Tools\material-maker` + `E:\Tools\godot\Godot_v4.7.2-stable_win64_console.exe` → outputs to `ArtSource/MaterialMaker/`.
- **One-Command Build + Test Check:** `powershell -NoProfile -ExecutionPolicy Bypass -File e:\AshenSpire\tools\run_checks.ps1` (Cold UBT build + `Automation RunTests AshenCombat`, quiet PASS/FAIL summary).
- **Clang Database (for `clangd`):** `& "D:\UE5\UE_5.8\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe" -mode=GenerateClangDatabase -project="e:\AshenSpire\AshenSpire.uproject" AshenSpireEditor Win64 Development -OutputDir="e:\AshenSpire"`
- **Live Coding (when Editor is open):** UE Native MCP `LiveCodingToolset` (note: header/UPROPERTY additions require a cold build on next Editor restart).

---

## 2. C++ Modules (`Source/`)
- `AshenCore`, `AshenWorld`, `AshenEditor`: module skeletons (`*Module.h/.cpp`).
- **`AshenCombat` (`Source/AshenCombat/`):**
  - `AshenGameplayTags.h/.cpp` — Native combat state, 4-vector attack, and sensory tags.
  - `AshenAttributeSet.h/.cpp` — 10 core stats (`Strength`, `Agility`, `Dexterity`, `Vitality`, `Endurance`, `Intelligence`, `Willpower`, `Sight`, `Hearing`, `Perception`), vitals (`Health`/`Stamina`/`Mana`/`Posture` + regen), deterministic scaling.
  - `WeaponDataAsset.h/.cpp` — `UWeaponDataAsset`, `EAshenAttackVector`, `FAshenAttackProfile` (windup/active/recovery/hitstop/reach/posture synced 1:1 to 60 FPS anims).
  - `AshenCombatComponent.h/.cpp` (~893 lines) — Combat phase state machine (`EAshenCombatPhase`), bidirectional `ReceiveMeleeHit()` (`EAshenHitOutcome`: Timed Parry, Steel Clash, Shield Block, Kick Guard-Break, 2.25× Riposte, Lethal), swept blade traces, stamina/posture regen.
  - `AshenCharacter.h/.cpp` (~674 lines) — First-Person Knight (`168 cm` eye height), `FirstPersonArmsMesh`, Pure-Mouse 4-Vector EnhancedInput (`LMB` chevron slash/heavy, `WheelUp` thrust, `WheelDown` overhead, `RMB` parry/block, `MMB` feint, `C` kick, `LAlt` dodge, `G` duel respawn).
  - `AshenEnemyCharacter.h/.cpp` (~813 lines) — GAS + CombatComponent enemy duelist, 10× 60 FPS anims, directional flinch, posture break, lethal Physics Asset ragdoll + head/sword-arm dismemberment (`HideBoneByName` + flying severed static meshes), `RespawnForNewDuel()`.
  - `AshenAIController.h/.cpp` (~374 lines) — StateTree-ready (`UStateTreeAIComponent`) tactical duelist AI (`EAshenDuelAIState`), approach/circling/reactive block/telegraphed attacks, direct steering fallback when NavMesh is unbuilt.
  - `AshenAnimInstance.h/.cpp` (~387 lines) — Custom `UAshenAnimInstance` + `FAshenAnimInstanceProxy` slot evaluation.
  - `AshenDuelWaveDataAsset.h/.cpp` — `UAshenDuelWaveDataAsset` / `FAshenDuelWaveConfig` wave configs.
  - `AshenGameMode.h/.cpp` — Gauntlet state (`EAshenGauntletState`), enemy auto-spawn, duel reset.
  - `AshenHUD.h/.cpp` — Diegetic chevron reticle, parry flash, HP/Stamina/Posture bars, projected enemy bars & parry-tell banners.
  - `Private/Tests/AshenCombatTests.cpp` — C++ unit/automation tests for combat rules.

---

## 3. UE 5.8 Content Paths (`/Game/`)
- **Maps:** `/Game/Maps/L_CombatGauntlet` (default), `/Game/Maps/L_LookDevGallery`
- **Materials:** `/Game/Art/Materials/M_AshenMaster`, `M_Ashen_EmberGlow`, and MIs: `MI_Ashen_StoneAshlar`, `MI_Ashen_StoneTrim`, `MI_Ashen_CathedralFloor`, `MI_Ashen_AgedOak`, `MI_Ashen_WroughtIron`, `MI_Ashen_ForgedSteel`, `MI_Ashen_AgedBronze`, `MI_Ashen_WornLeather`, `MI_Ashen_ShieldFace` (2K Meshy shield PBR), `MI_Ashen_FP_Gauntlet` (2K Meshy FP gauntlet PBR)
- **Architecture & Props:** `/Game/Art/Meshes/Architecture/` (`SM_Gothic_WallBay_01`, `SM_Gothic_Pillar_01`, `SM_Gothic_GateArch_01`), `/Game/Art/Meshes/Props/` (`SM_Prop_GothicPew_01`, `SM_Gothic_Brazier_01`), `/Game/Art/Meshes/Weapons/` (`SM_Weapon_KnightLongsword_01`, `SM_Shield_KnightHeater_01`), `/Game/Art/Meshes/Dismemberment/` (`SM_Enemy_SeveredHelm_01`, `SM_Enemy_SeveredArmR_01`)
- **Characters & Anims (all 60.00 FPS):**
  - `/Game/Art/Characters/FP_Knight/SKM_FP_KnightArms` (+ `_Skeleton`) + 7 clips in `/Game/Art/Animations/FP_Knight/A_FP_Knight_*`
  - `/Game/Art/Characters/Enemy_Swordsman/SKM_Enemy_Swordsman` (+ `_Skeleton`, `_PhysicsAsset`) + 10 clips in `/Game/Art/Animations/Enemy_Swordsman/A_Enemy_*`

---

## 4. Tooling (`tools/`)
- **Pipeline CLI Toolkit (`tools/pipeline/`, venv at `tools/pipeline/.venv`):**
  - `tools/pipeline/pack_pbr.py` — Deterministic OpenGL→DirectX normal flip, `ARM` packing (`R=AO, G=Rough, B=Metal`), and dark-fantasy Lumen albedo calibration (`forged_steel`, `wrought_iron`, `aged_bronze`, `worn_leather`, `stone_ashlar`, `aged_oak`).
  - `tools/pipeline/make_ucx.py` — Headless SIGGRAPH **CoACD** convex collision hull generator (`UCX_<Name>_01..NN`) + optional `pymeshlab` cleanup/decimation & `xatlas` UV unwrap.
  - `tools/pipeline/socket_contract.json` — Canonical UE 5.8 coordinate, pivot, scale, and socket axis contract (`weapon_r_socket`, `shield_l_socket` front=`+Y`, architecture, characters).
  - `tools/pipeline/fetch_cc0.py` — Zero-auth Poly Haven CC0 texture & HDRI search/downloader.
  - `tools/pipeline/profile_insights.py` — Headless `UnrealInsights.exe -NoUI -AutoQuit` `.utrace` CSV parser & 100–120+ FPS frame-pacing gate.
  - `tools/pipeline/gaea_build.py` — Headless **Gaea 3.0 Swarm** (`C:\Program Files\QuadSpinner\Gaea 3\Gaea.Swarm.exe`) CLI terrain builder for Milestone 2 Landscape heightmaps & splatmaps.
  - `tools/run_checks.ps1` — Quiet Cold UBT Build + `Automation RunTests AshenCombat` runner.
- **Local RTX 4080 AI Worker CLIs (`tools/local_ai/`, CUDA PyTorch 3.11 venv at `tools/local_ai/.venv`, repos at `e:\Tools\local_ai_repos\`):**
  - `tools/local_ai/sfx_gen.py` — Local `$0` 44.1 kHz `.wav` foley generator (`--engine tangoflux|stable_audio|mmaudio`) for UE 5.8 MetaSounds & `Hearing` cues.
  - `tools/local_ai/pbr_from_img.py` — Ubisoft **CHORD** image → 5-map SVBRDF PBR decomposer (optionally auto-pipes through `pack_pbr.py`).
  - `tools/local_ai/auto_rig.py` — **RigAnything** template-free creature/monster auto-rigger.
  - `tools/local_ai/motion_gen.py` — **NVIDIA Kimodo** text-to-motion (`TEXT_ENCODER_DEVICE=cpu` → <3 GB VRAM on RTX 4080) for UE 5.8 IK Retargeter.
- **Forma Hard-Surface Pipeline (`forma-3d` globally installed on PATH):**
  - `tools/forma/import_forma_to_ue5.py` — Reusable headless UE 5.8 Interchange `.glb` importer (`CombineStaticMeshesBehavior.ALL`, preserves Forma Weighted Normals, auto-binds `/Game/Art/Materials/MI_Ashen_*`).
  - `tools/forma/build_knight_longsword.forma` — Verified reference `Forma-Pipe` template (`units("cm")`, 1:1 cm grip pivot, LSCM UVs).
- **Blender QA Gate & Shared Libs (Rigs, Anims, Meshy Cleanup):**
  - `tools/blender/lib/ue5_fbx_export.py` — Canonical 1:1 cm FBX static/skeletal exporter (always restores `60 FPS` before export).
  - `tools/blender/lib/rigid_armor.py` — Rigid 1-bone / per-island plate armor binding + `socket_contract.json` orientation audit.
  - `tools/blender/lib/socket_preview.py` — Mounted `weapon_r_socket` / `shield_l_socket` preview renderer with wearer proxy + RGB axes.
  - `tools/blender/ashen_normalize_qa.py` — cm scale, pivot, normals, UVs, `MI_*`, `UCX_*`, FBX export, JSON report, 4-view PNG sheet.
  - `tools/blender/render_fp_motion_reel.py` — 1280×360 @ 60 FPS split-screen `.mp4` + keyphase sheet.
- **Asset Builders:** `tools/blender/build_*.py` (note: `build_fp_knight_arms_anims.py` is 60 KB and `build_enemy_swordsman.py` is 74 KB — **always grep + read line ranges**, never dump whole file).
- **Automated Verification:** `.\tools\run_checks.ps1` (`Automation RunTests AshenCombat` — 6/6 deterministic tests in `AshenCombatTests.cpp`).

---

## 5. Known UE 5.8 & Blender Gotchas (Do Not Re-Discover!)
- **GAS AttributeSet Registration:** Always call `AbilitySystemComponent->AddAttributeSetSubobject(AttributeSet.Get())` explicitly before setting base attributes.
- **Blender → UE 5.8 Skeletal FBX:** Set `scale_length = 0.01`, scale mesh/bones/loc-curves `100×` (`apply_unit_scale=True`), and **restore `scene.render.fps = 60` (`fps_base = 1.0`) immediately before `export_scene.fbx`** (importing preview FBXs silently resets FPS to `24`).
- **Bone Hiding & Dismemberment:** Use `USkeletalMeshComponent::HideBoneByName(BoneName, PBO_Term)` (terminates physics body cleanly) + spawn severed static mesh — no need to read UE5's `SkeletalMeshComponent.cpp` engine source.
- **Modular Armor Sharing:** Use `USkeletalMeshComponent::SetLeaderPoseComponent(MasterMesh)` on the shared humanoid skeleton.
- **UE 5.8 Interchange `.glb` Import (Forma):** `combine_static_meshes` is deprecated and raises `DeprecationWarning` as an error in Python — use `mesh_pipe.set_editor_property("combine_static_meshes_behavior", enum_cls.ALL)`, `pipeline.common_meshes_properties.recompute_normals = False`, and `params.override_pipelines = [unreal.SoftObjectPath(pipeline.get_path_name())]`. Note: `forma-3d eval --scene --render` only renders the last part in `0.4.4`; verify final PBR in UE 5.8 or Blender.
